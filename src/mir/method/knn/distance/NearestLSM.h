// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include "mir/method/knn/distance/DistanceWeightingWithLSM.h"


namespace mir::lsm {
class LandSeaMasks;
}  // namespace mir::lsm


namespace mir::method::knn::distance {


// The first neighbour of the same type (land or sea), or the first: the nearest, the lowest index if as near (of
// searches ordering them so, see nearest-method nclosest-or-nearest); DistanceWeightingFactory can't build it, as it
// requires the land-sea masks of the interpolation method
struct NearestLSM : DistanceWeightingWithLSM {
    NearestLSM(const param::MIRParametrisation&, const lsm::LandSeaMasks&);
    void operator()(size_t ip, const PointXYZ& point, const eckit::geo::Search::Neighbours& neighbours,
                    std::vector<WeightMatrix::Triplet>& triplets) const override;

private:
    bool sameAs(const DistanceWeighting&) const override;
    void json(eckit::JSON&) const override;
    void print(std::ostream&) const override;
    void hash(eckit::MD5&) const override;

    const std::vector<bool>& imask_;
    const std::vector<bool>& omask_;
};


}  // namespace mir::method::knn::distance
