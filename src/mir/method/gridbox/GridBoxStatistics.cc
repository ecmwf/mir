// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/method/gridbox/GridBoxStatistics.h"

#include <algorithm>
#include <forward_list>
#include <ostream>
#include <sstream>
#include <utility>

#include "eckit/geo/Grid.h"
#include "eckit/geo/Search.h"
#include "eckit/log/JSON.h"

#include "mir/method/gridbox/GridBoxMethod.h"
#include "mir/method/solver/Statistics.h"
#include "mir/param/MIRParametrisation.h"
#include "mir/repres/Representation.h"
#include "mir/stats/Field.h"
#include "mir/util/Domain.h"
#include "mir/util/Exceptions.h"
#include "mir/util/GridBox.h"
#include "mir/util/Log.h"
#include "mir/util/LonLatToXYZ.h"
#include "mir/util/Search.h"
#include "mir/util/Trace.h"


namespace mir::method::gridbox {


static const MethodBuilder<GridBoxStatistics> __builder("grid-box-statistics");


GridBoxStatistics::GridBoxStatistics(const param::MIRParametrisation& param) :
    GridBoxMethod(param), interpolationStatistics_("maximum") {
    param.get("interpolation-statistics", interpolationStatistics_);

    setSolver(new solver::Statistics(param, stats::FieldFactory::build(interpolationStatistics_, param)));
}


void GridBoxStatistics::assemble(util::MIRStatistics& /*unused*/, WeightMatrix& W, const repres::Representation& in,
                                 const repres::Representation& out) const {
    auto& log = Log::debug();
    log << "GridBoxStatistics::assemble (input: " << in << ", output: " << out << ")" << std::endl;


    if (!in.domain().contains(out.domain())) {
        std::ostringstream msg;
        msg << "GridBoxStatistics: input must contain output (input:" << in.domain() << ", output:" << out.domain()
            << ")";
        throw exception::UserError(msg.str());
    }

    const Log::Plural boxes("grid box", "grid boxes");
    const Log::Plural points("point");
    log << "GridBoxStatistics: intersect " << Log::Pretty(out.numberOfPoints()) << " from "
        << Log::Pretty(in.numberOfPoints(), boxes) << std::endl;


    // init structure used to fill in sparse matrix
    // TODO: triplets, really? why not writing to the matrix directly?
    std::vector<WeightMatrix::Triplet> weights_triplets;
    eckit::geo::Search::Neighbours closest;


    // set input and output grid boxes
    struct GridBoxes : std::vector<util::GridBox> {
        explicit GridBoxes(const repres::Representation& rep) : vector(rep.gridBoxes()) {
            ASSERT(size() == rep.numberOfPoints());
        }

        double getLongestGridBoxDiagonal() const {
            double R = 0.;
            for (const auto& box : *this) {
                R = std::max(R, box.diagonal());
            }
            ASSERT(R > 0.);
            return R;
        }
    };

    const GridBoxes outBoxes(out);

    const util::LonLatToXYZ point3(in.canonicalGrid().figure(), poleDisplacement(in));
    const auto inLatLons     = in.canonicalGrid().to_latlons();
    const auto& inLatitudes  = inLatLons.first;
    const auto& inLongitudes = inLatLons.second;

    size_t nbFailures = 0;
    std::forward_list<std::pair<size_t, PointLatLon>> failures;


    // set input k-d tree for grid boxes indices
    std::unique_ptr<const eckit::geo::Search> tree;
    {
        trace::ResourceUsage usage("GridBoxStatistics::assemble create k-d tree");
        tree = util::make_search(parametrisation_, in);
    }

    {
        trace::ProgressTimer progress("Containing", outBoxes.size(), boxes);

        const auto R = outBoxes.getLongestGridBoxDiagonal();

        for (size_t i = 0; i < outBoxes.size(); ++i) {
            if (++progress) {
                log << *tree << std::endl;
            }


            // lookup
            const auto& box = outBoxes[i];
            closest         = tree->search_radius(point3(box.centre()), R);
            if (closest.empty()) {
                continue;
            }


            // calculate grid box contains (of the input points, not of their 3D representation, as on any figure)
            std::vector<size_t> js;
            for (auto& c : closest) {
                if (box.contains(PointLonLat{inLongitudes[c.index], inLatitudes[c.index]})) {
                    js.emplace_back(c.index);
                }
            }


            // insert the interpolant weights into the global (sparse) interpolant matrix
            if (!js.empty()) {
                std::sort(js.begin(), js.end());
                const auto weight = 1. / static_cast<double>(js.size());
                for (auto j : js) {
                    weights_triplets.emplace_back(i, j, weight);
                }
            }
            else {
                ++nbFailures;
                failures.emplace_front(i, PointLatLon{box.centre()});
            }
        }
        log << "Contained " << Log::Pretty(weights_triplets.size(), points) << " in "
            << Log::Pretty(outBoxes.size(), boxes) << std::endl;
    }

    if (nbFailures > 0) {
        auto& warning = Log::warning();
        warning << "Failed to contain " << Log::Pretty(nbFailures, boxes);
        size_t count = 0;
        for (const auto& f : failures) {
            warning << "\n\tgrid box " << f.first << " " << f.second;
            if (++count > 10) {
                warning << "\n\t...";
                break;
            }
        }
        warning << std::endl;
    }


    // fill sparse matrix
    ASSERT_NONEMPTY_INTERPOLATION("GridBoxStatistics", !weights_triplets.empty());
    W.setFromTriplets(weights_triplets);
}


const char* GridBoxStatistics::type() const {
    return "grid-box-statistics";
}


int GridBoxStatistics::version() const {
    return 0;
}


void GridBoxStatistics::json(eckit::JSON& j) const {
    GridBoxMethod::json(j);
    j << "interpolation-statistics" << interpolationStatistics_;
}


}  // namespace mir::method::gridbox
