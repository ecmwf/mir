// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/caching/InMemoryMeshCache.h"

#include <ostream>
#include <variant>
#include <vector>

#include "eckit/geo/Figure.h"
#include "eckit/geo/Grid.h"
#include "eckit/geo/projection/LonLatToXYZ.h"
#include "eckit/geo/projection/ToFromXYZ.h"
#include "eckit/utils/MD5.h"

#include "atlas/util/CoordinateEnums.h"
#include "atlas/util/Topology.h"

#include "mir/method/fe/CalculateCellLongestDiagonal.h"
#include "mir/repres/Representation.h"
#include "mir/util/Exceptions.h"
#include "mir/util/Log.h"
#include "mir/util/MIRStatistics.h"
#include "mir/util/MeshGeneratorParameters.h"
#include "mir/util/Mutex.h"
#include "mir/util/Trace.h"
#include "mir/util/Types.h"


namespace mir::caching {


static util::recursive_mutex local_mutex;

constexpr size_t CAPACITY = 512 * 1024 * 1024;
static InMemoryCache<atlas::Mesh> mesh_cache("mirMesh", CAPACITY, 0, "$MIR_MESH_CACHE_MEMORY_FOOTPRINT");


const InMemoryMeshCache& InMemoryMeshCache::instance() {
    static InMemoryMeshCache cache;
    return cache;
}


atlas::Mesh InMemoryMeshCache::atlasMesh(util::MIRStatistics& statistics, const repres::Representation& repres,
                                         const util::MeshGeneratorParameters& meshGeneratorParams) {
    util::lock_guard<util::recursive_mutex> guard(local_mutex);

    const auto grid    = repres.atlasGrid();
    const auto& points = repres.canonicalGrid();
    const auto& figure = points.figure();

    auto& log = Log::debug();
    trace::ResourceUsage usage_mesh("Mesh for grid " + grid.name() + " (" + grid.uid() + ")");
    auto cacheUse(statistics.cacheUser(mesh_cache));

    // generate signature including the mesh generation settings
    eckit::MD5 md5;
    md5 << grid;
    md5 << meshGeneratorParams;
    md5 << figure.spec_str();

    auto sign(md5.digest());
    auto j = mesh_cache.find(sign);
    if (j != mesh_cache.end()) {
        return *j;
    }

    atlas::Mesh& mesh = mesh_cache[sign];
    ASSERT(!mesh.generated());

    try {
        log << "InMemoryMeshCache: generating mesh using " << meshGeneratorParams << std::endl;

        atlas::MeshGenerator generator(meshGeneratorParams.meshGenerator_, meshGeneratorParams);
        mesh = generator.generate(grid);
        ASSERT(mesh.generated());

        // the connectivity is atlas': its Delaunay mesh generator (of unstructured grids) triangulates the points on
        // its spherical Earth (it has no option of another figure), so on another figure a quadrilateral of nearly
        // cocircular points could be split by the other diagonal than a triangulation on the figure would (known)

        // nodes in 3D on the grid's figure, whatever the mesh generator set (cell centres, searches and projections
        // follow): the grid points by eckit::geo (nodes by their global index), periodic copies of a row's first point
        // as that point, and the other nodes (poles) by their longitude/latitude
        {
            trace::ResourceUsage timer("Mesh: xyz on the figure");

            auto& nodes = mesh.nodes();
            if (!nodes.has_field("xyz")) {
                nodes.add(atlas::Field("xyz", atlas::array::make_datatype<double>(),
                                       atlas::array::make_shape(nodes.size(), 3)));
            }

            const auto glb    = atlas::array::make_view<atlas::gidx_t, 1>(nodes.global_index());
            const auto flags  = atlas::array::make_view<int, 1>(nodes.flags());
            const auto xy     = atlas::array::make_view<double, 2>(nodes.xy());
            const auto lonlat = atlas::array::make_view<double, 2>(nodes.lonlat());
            auto xyz          = atlas::array::make_view<double, 2>(nodes.field("xyz"));

            auto set = [&xyz](atlas::idx_t n, const PointXYZ& q) {
                xyz(n, atlas::XX) = q.X();
                xyz(n, atlas::YY) = q.Y();
                xyz(n, atlas::ZZ) = q.Z();
            };

            // the node of each grid point (if a node)
            constexpr atlas::idx_t none = -1;
            std::vector<atlas::idx_t> node(points.size(), none);
            for (atlas::idx_t n = 0; n < nodes.size(); ++n) {
                ASSERT(glb(n) > 0);
                if (const auto i = static_cast<size_t>(glb(n) - 1); i < points.size()) {
                    node[i] = n;
                }
            }

            // the grid points, point by point as eckit::geo::Grid::to_xyz has them (its own otherwise)
            const eckit::geo::projection::LonLatToXYZ to_xyz(eckit::geo::FigureFactory::build(figure));
            const auto first = points.empty() ? eckit::geo::Point{} : points.first_point();
            if (std::holds_alternative<PointLonLat>(first) || std::holds_alternative<eckit::geo::PointLonLatH>(first) ||
                std::holds_alternative<PointXYZ>(first)) {
                size_t i = 0;
                for (const auto& p : points) {
                    if (const auto n = node.at(i++); n != none) {
                        if (const auto* q = std::get_if<PointXYZ>(&p)) {
                            set(n, *q);
                        }
                        else if (const auto* r = std::get_if<eckit::geo::PointLonLatH>(&p)) {
                            set(n, eckit::geo::projection::ToFromXYZ::to_xyz(figure.a(), figure.b(), r->lonlat(),
                                                                             r->height()));
                        }
                        else {
                            set(n, to_xyz.fwd(std::get<PointLonLat>(p)));
                        }
                    }
                }
            }
            else {
                const auto p = points.to_xyz();
                ASSERT(p.size() == 3 && p[0].size() == points.size());
                for (size_t i = 0; i < points.size(); ++i) {
                    if (const auto n = node[i]; n != none) {
                        set(n, PointXYZ{p[0][i], p[1][i], p[2][i]});
                    }
                }
            }

            // the other nodes: periodic copies of a row's first point (structured grids) as that point, else (poles)
            // by their longitude/latitude
            const atlas::StructuredGrid structured(grid);
            for (atlas::idx_t n = 0; n < nodes.size(); ++n) {
                if (static_cast<size_t>(glb(n) - 1) < points.size()) {
                    continue;
                }

                if (structured && atlas::util::Topology::check(flags(n), atlas::util::Topology::GHOST)) {
                    atlas::idx_t j = 0;
                    while (j < structured.ny() && structured.y(j) != xy(n, atlas::YY)) {
                        ++j;
                    }

                    if (j < structured.ny()) {
                        const auto k = node.at(static_cast<size_t>(structured.index(0, j)));
                        ASSERT(k != none);
                        set(n, PointXYZ{xyz(k, atlas::XX), xyz(k, atlas::YY), xyz(k, atlas::ZZ)});
                        continue;
                    }
                }

                set(n, to_xyz.fwd(PointLonLat{lonlat(n, atlas::LON), lonlat(n, atlas::LAT)}));
            }
        }

        // Calculate barycenters of mesh cells
        if (meshGeneratorParams.meshCellCentres_) {
            trace::ResourceUsage timer("Mesh: BuildCellCentres");
            atlas::mesh::actions::BuildCellCentres()(mesh);
        }

        // Calculate the mesh cells longest diagonal
        if (meshGeneratorParams.meshCellLongestDiagonal_) {
            trace::ResourceUsage usage("CalculateCellLongestDiagonal");
            method::fe::CalculateCellLongestDiagonal()(mesh, grid.domain().global());
        }

        // Calculate node-to-cell ("inverse") connectivity
        if (meshGeneratorParams.meshNodeToCellConnectivity_) {
            trace::ResourceUsage timer("Mesh: BuildNode2CellConnectivity");
            atlas::mesh::actions::BuildNode2CellConnectivity{mesh}();
        }

        // Some information
        log << "Mesh[cells=" << Log::Pretty(mesh.cells().size()) << ",nodes=" << Log::Pretty(mesh.nodes().size()) << ","
            << meshGeneratorParams << "]" << std::endl;

        // Write file(s)
        if (!meshGeneratorParams.fileLonLat_.empty()) {
            atlas::output::PathName path(meshGeneratorParams.fileLonLat_);
            log << "Mesh: writing lonlat to '" << path << "'" << std::endl;
            atlas::output::Gmsh(path, atlas::util::Config("coordinates", "lonlat")("ghost", true)).write(mesh);
        }

        if (!meshGeneratorParams.fileXY_.empty()) {
            atlas::output::PathName path(meshGeneratorParams.fileXY_);
            log << "Mesh: writing xy to '" << path << "'" << std::endl;
            atlas::output::Gmsh(path, atlas::util::Config("coordinates", "xy")("ghost", true)).write(mesh);
        }

        if (!meshGeneratorParams.fileXYZ_.empty()) {
            atlas::output::PathName path(meshGeneratorParams.fileXYZ_);
            log << "Mesh: writing xyz to '" << path << "'" << std::endl;
            atlas::output::Gmsh(path, atlas::util::Config("coordinates", "xyz")("ghost", true)).write(mesh);
        }
    }
    catch (...) {
        // Make sure we don't leave an incomplete entry in the cache
        mesh_cache.erase(sign);
        throw;
    }

    mesh_cache.footprint(sign, InMemoryCacheUsage(mesh.footprint(), 0));

    ASSERT(mesh.generated());
    return mesh;
}


void InMemoryMeshCache::print(std::ostream& s) const {
    s << "InMemoryMeshCache[totalFootprint=" << InMemoryCache<atlas::Mesh>::totalFootprint() << "]";
}


InMemoryMeshCache::InMemoryMeshCache() = default;


}  // namespace mir::caching
