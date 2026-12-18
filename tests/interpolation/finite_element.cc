// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include <algorithm>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "eckit/geo/Figure.h"
#include "eckit/geo/Grid.h"
#include "eckit/testing/Test.h"

#include "atlas/util/CoordinateEnums.h"

#include "mir/caching/InMemoryMeshCache.h"
#include "mir/param/SimpleParametrisation.h"
#include "mir/repres/Representation.h"
#include "mir/util/Atlas.h"
#include "mir/util/LonLatToXYZ.h"
#include "mir/util/MeshGeneratorParameters.h"
#include "mir/util/Reorder.h"

#include "interpolation.h"


namespace mir::interpolation::tests {


const std::vector<std::string> FINITE_ELEMENT{"linear", "bilinear"};


auto smooth = [](double lat, double lon) { return 10. + lat + 0.1 * lon; };


bool bounded(const data::MIRField& input, const data::MIRField& output, double eps = 1e-9) {
    const auto& in = input.values(0);
    auto min       = *std::min_element(in.begin(), in.end());
    auto max       = *std::max_element(in.begin(), in.end());

    const auto& out = output.values(0);
    return std::all_of(out.begin(), out.end(), [=](double v) { return min - eps <= v && v <= max + eps; });
}


CASE("finite element methods") {
    auto in  = representation("{grid: [5, 5]}");
    auto out = representation("{grid: O16}");


    SECTION("a constant is reproduced") {
        for (const auto& spec : FINITE_ELEMENT) {
            auto result = interpolate(*make(spec), field(in, MIRValuesVector(in->numberOfPoints(), 3.)), *out);

            EXPECT(!result.hasMissing());
            for (const auto& v : result.values(0)) {
                EXPECT(same(v, 3., 1e-9));
            }
        }
    }


    SECTION("results are bounded by the input values") {
        auto input = field(in, smooth);

        for (const auto& spec : FINITE_ELEMENT) {
            auto result = interpolate(*make(spec), input, *out);
            EXPECT(bounded(input, result));
        }
    }


    SECTION("weights are valid (no duplicates, bounded, summing 1)") {
        for (const auto& spec : FINITE_ELEMENT) {
            auto W = matrix(*make(spec), *in, *out);
            EXPECT_EQUAL(W.rows(), out->numberOfPoints());
            EXPECT_EQUAL(W.cols(), in->numberOfPoints());
            EXPECT_NO_THROW(W.validate(spec.c_str(), {true, true, true}));

            // linear: triangles (up to 3 weights per row), bilinear: also quadrilaterals (up to 4)
            size_t maxPerRow = 0;
            for (size_t r = 0; r < W.rows(); ++r) {
                size_t n = 0;
                for (auto it = W.begin(r); it != W.end(r); ++it) {
                    ++n;
                }
                maxPerRow = std::max(maxPerRow, n);
            }
            EXPECT(maxPerRow == (spec == "linear" ? 3 : 4));
        }
    }


    SECTION("output points coinciding with input points") {
        auto subset = representation("{grid: [10, 10], area: [40, 0, -40, 90]}");
        auto input  = field(in, smooth);

        for (const auto& spec : FINITE_ELEMENT) {
            auto result = interpolate(*make(spec), input, *subset);

            size_t i           = 0;
            const auto& points = subset->canonicalGridUnrotated();
            for (auto it = points.cbegin(); it; ++it, ++i) {
                const auto p = std::get<PointLonLat>(*it);
                EXPECT(same(result.values(0)[i], smooth(p.lat(), p.lon()), 1e-6));
            }
        }
    }


    SECTION("the same input and output: identity") {
        auto W = matrix(*make("linear"), *in, *in);

        EXPECT_EQUAL(W.nonZeros(), in->numberOfPoints());
        for (size_t r = 0; r < W.rows(); ++r) {
            EXPECT(weight(W, r, r) == 1.);
        }
    }


    SECTION("output points outside the input domain are missing") {
        auto lam    = representation("{grid: [5, 5], area: [20, 0, -20, 40]}");
        auto result = interpolate(*make("linear"), field(lam, smooth), *out);

        EXPECT(result.hasMissing());
        EXPECT(count_missing(result) < out->numberOfPoints());
    }


    SECTION("input without a known longest element diagonal (computed from the mesh)") {
        auto healpix = representation("{grid: H8}");
        auto input   = field(healpix, smooth);

        auto result = interpolate(*make("linear"), input, *out);
        EXPECT(!result.hasMissing());
        EXPECT(bounded(input, result));
    }


    SECTION("mesh validation") {
        auto input = field(in, smooth);

        for (const auto& spec : FINITE_ELEMENT) {
            auto result = interpolate(*make("{type: " + spec + ", finite-element-validate-mesh: true}"), input, *out);
            EXPECT(bounded(input, result));
        }
    }


    SECTION("projection fail options") {
        auto input = field(in, smooth);

        for (const auto& option : std::vector<std::string>{"increase-epsilon", "missing-value", "failure"}) {
            auto m = make("{type: linear, finite-element-projection-fail: " + option + "}");

            auto result = interpolate(*m, input, *out);
            EXPECT(!result.hasMissing());
            EXPECT(bounded(input, result));

            // the spec, rebuilt
            EXPECT(m->json_str(false).find(R"("finite-element-projection-fail":")" + option + "\"") !=
                   std::string::npos);
            EXPECT(*make(m->json_str()) == *m);
        }
    }


    SECTION("matrix reordering") {
        auto healpix = representation("{grid: H4}");
        auto input   = field(in, smooth);

        // (the matrices are cached differently)
        auto a = interpolate(*make("linear"), input, *healpix);
        auto b = interpolate(*make("{type: linear, finite-element-matrix-reorder-rows: healpix-ring-to-nested, "
                                   "finite-element-matrix-reorder-cols: identity}"),
                             input, *healpix);

        std::unique_ptr<util::Reorder> reorder(
            util::Reorder::build("healpix-ring-to-nested", healpix->numberOfPoints()));
        auto rows = reorder->reorder();

        for (size_t r = 0; r < rows.size(); ++r) {
            EXPECT(same(b.values(0)[rows[r]], a.values(0)[r]));
        }

        std::ostringstream str;
        str << *make("{type: linear, finite-element-matrix-reorder-rows: identity}");
        EXPECT(str.str().find("reorderRows=identity") != std::string::npos);
    }
}


CASE("finite element methods on the input grid's figure") {
    // lambert_azimuthal_equal_area (Europe) on WGS84 (shapeOfTheEarth=5) and on a sphere (shapeOfTheEarth=6)
    auto laea = [](long shapeOfTheEarth) {
        param::SimpleParametrisation param;
        param.set("gridType", "lambert_azimuthal_equal_area");
        param.set("grid", std::vector<double>{100000., 100000.});
        param.set("standardParallelInDegrees", 52.);
        param.set("centralLongitudeInDegrees", 10.);
        param.set("latitudeOfFirstGridPointInDegrees", 66.982143);
        param.set("longitudeOfFirstGridPointInDegrees", -35.034024);
        param.set("Ni", 40L);
        param.set("Nj", 38L);
        param.set("shapeOfTheEarth", shapeOfTheEarth);
        return repres::RepresentationHandle(repres::RepresentationFactory::build(param));
    };

    auto in     = laea(5);
    auto sphere = laea(6);
    auto out    = representation("{grid: [1, 1], area: [60, 0, 45, 20]}");

    const auto& figure = in->canonicalGrid().figure();
    EXPECT(!same(figure.a(), figure.b(), 1.));  // an ellipsoid


    SECTION("mesh nodes in 3D on the figure") {
        util::MIRStatistics statistics;
        util::MeshGeneratorParameters params;
        in->fillMeshGen(params);

        const auto mesh      = caching::InMemoryMeshCache::atlasMesh(statistics, *in, params);
        const auto spherical = caching::InMemoryMeshCache::atlasMesh(statistics, *sphere, params);

        // the grid points in 3D, by the nodes' global index
        const auto p    = in->canonicalGrid().to_xyz();
        const auto glb  = atlas::array::make_view<atlas::gidx_t, 1>(mesh.nodes().global_index());
        const auto xyz  = atlas::array::make_view<double, 2>(mesh.nodes().field("xyz"));
        const auto xyz0 = atlas::array::make_view<double, 2>(spherical.nodes().field("xyz"));
        ASSERT(xyz.shape(0) == xyz0.shape(0));

        double maxDifference = 0.;
        for (atlas::idx_t n = 0; n < xyz.shape(0); ++n) {
            const auto i = static_cast<size_t>(glb(n) - 1);
            ASSERT(i < p[0].size());

            EXPECT(same(xyz(n, atlas::XX), p[0][i], 1e-6));
            EXPECT(same(xyz(n, atlas::YY), p[1][i], 1e-6));
            EXPECT(same(xyz(n, atlas::ZZ), p[2][i], 1e-6));

            maxDifference = std::max(maxDifference, std::abs(xyz(n, atlas::ZZ) - xyz0(n, atlas::ZZ)));
        }

        // not on the sphere (the meshes cached apart)
        EXPECT(maxDifference > 1e3);
    }


    SECTION("a constant is reproduced, results are bounded by the input values") {
        auto input = field(in, smooth);

        const auto& in_values = input.values(0);
        const auto min        = *std::min_element(in_values.begin(), in_values.end());
        const auto max        = *std::max_element(in_values.begin(), in_values.end());

        for (const auto& spec : FINITE_ELEMENT) {
            auto constant = interpolate(*make(spec), field(in, MIRValuesVector(in->numberOfPoints(), 3.)), *out);
            EXPECT(!constant.hasMissing());
            for (const auto& v : constant.values(0)) {
                EXPECT(same(v, 3., 1e-9));
            }

            auto result = interpolate(*make(spec), input, *out);
            EXPECT(!result.hasMissing());
            for (const auto& v : result.values(0)) {
                EXPECT(min - 1e-9 <= v && v <= max + 1e-9);
            }
        }
    }


    SECTION("the same input and output: identity (output points on the figure of the mesh nodes)") {
        for (const auto& spec : FINITE_ELEMENT) {
            auto W = matrix(*make(spec), *in, *in);

            EXPECT_EQUAL(W.nonZeros(), in->numberOfPoints());
            for (size_t r = 0; r < W.rows(); ++r) {
                EXPECT(same(weight(W, r, r), 1., 1e-12));
            }
        }
    }


    SECTION("weights differ from the sphere's, both valid") {
        auto W  = matrix(*make("linear"), *in, *out);
        auto W0 = matrix(*make("linear"), *sphere, *out);
        EXPECT_NO_THROW(W.validate("linear", {true, true, true}));
        EXPECT_NO_THROW(W0.validate("linear", {true, true, true}));

        double maxDifference = 0.;
        for (size_t r = 0; r < W.rows(); ++r) {
            for (auto it = W.begin(r); it != W.end(r); ++it) {
                maxDifference = std::max(maxDifference, std::abs(*it - weight(W0, r, it.col())));
            }
        }
        EXPECT(maxDifference > 1e-6);
    }
}

CASE("finite element mesh nodes of a global grid on its figure, nodes other than grid points (poles) included") {
    auto in            = representation("{grid: O16}");
    const auto& points = in->canonicalGrid();

    util::MIRStatistics statistics;
    util::MeshGeneratorParameters params;
    in->fillMeshGen(params);

    const auto mesh = caching::InMemoryMeshCache::atlasMesh(statistics, *in, params);

    const auto p = points.to_xyz();
    const util::LonLatToXYZ to_xyz(points.figure());

    const auto glb    = atlas::array::make_view<atlas::gidx_t, 1>(mesh.nodes().global_index());
    const auto lonlat = atlas::array::make_view<double, 2>(mesh.nodes().lonlat());
    const auto xyz    = atlas::array::make_view<double, 2>(mesh.nodes().field("xyz"));

    size_t others = 0;
    for (atlas::idx_t n = 0; n < xyz.shape(0); ++n) {
        if (const auto i = static_cast<size_t>(glb(n) - 1); i < points.size()) {
            EXPECT(same(xyz(n, atlas::XX), p[0][i], 1e-6));
            EXPECT(same(xyz(n, atlas::YY), p[1][i], 1e-6));
            EXPECT(same(xyz(n, atlas::ZZ), p[2][i], 1e-6));
            continue;
        }

        // a pole, by its longitude/latitude
        ++others;
        EXPECT(same(std::abs(lonlat(n, atlas::LAT)), 90., 1e-9));

        const auto q = to_xyz(PointLonLat{lonlat(n, atlas::LON), lonlat(n, atlas::LAT)});
        EXPECT(same(xyz(n, atlas::XX), q.X(), 1e-6));
        EXPECT(same(xyz(n, atlas::YY), q.Y(), 1e-6));
        EXPECT(same(xyz(n, atlas::ZZ), q.Z(), 1e-6));
    }

    EXPECT_EQUAL(others, 2);
}

CASE("finite element mesh nodes of a global grid, periodic copies (3d=false) as the points they copy") {
    auto in            = representation("{grid: O16}");
    const auto& points = in->canonicalGrid();

    util::MIRStatistics statistics;
    util::MeshGeneratorParameters params;
    in->fillMeshGen(params);
    params.set("3d", false);

    const auto mesh = caching::InMemoryMeshCache::atlasMesh(statistics, *in, params);
    const auto p    = points.to_xyz();

    const atlas::StructuredGrid grid(in->atlasGrid());
    ASSERT(grid);

    const auto glb    = atlas::array::make_view<atlas::gidx_t, 1>(mesh.nodes().global_index());
    const auto xy     = atlas::array::make_view<double, 2>(mesh.nodes().xy());
    const auto lonlat = atlas::array::make_view<double, 2>(mesh.nodes().lonlat());
    const auto xyz    = atlas::array::make_view<double, 2>(mesh.nodes().field("xyz"));

    size_t copies = 0;
    for (atlas::idx_t n = 0; n < xyz.shape(0); ++n) {
        if (static_cast<size_t>(glb(n) - 1) < points.size() || same(std::abs(lonlat(n, atlas::LAT)), 90., 1e-9)) {
            continue;  // a grid point, or a pole
        }

        // a copy of its row's first point, exactly
        atlas::idx_t j = 0;
        while (j < grid.ny() && grid.y(j) != xy(n, atlas::YY)) {
            ++j;
        }
        ASSERT(j < grid.ny());

        const auto i = static_cast<size_t>(grid.index(0, j));
        EXPECT(xyz(n, atlas::XX) == p[0][i]);
        EXPECT(xyz(n, atlas::YY) == p[1][i]);
        EXPECT(xyz(n, atlas::ZZ) == p[2][i]);
        ++copies;
    }

    // one per row
    EXPECT_EQUAL(copies, static_cast<size_t>(grid.ny()));
}


}  // namespace mir::interpolation::tests


int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
