// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include "mir/method/knn/KNearestNeighbours.h"

#include "mir/method/knn/distance/InverseDistanceWeightingSquared.h"


namespace mir::method::knn {


struct NearestNeighbour final : KNearestNeighbours {
    explicit NearestNeighbour(const param::MIRParametrisation&);

private:
    const char* type() const override;
    bool sameAs(const Method&) const override;
    const distance::DistanceWeighting& distanceWeighting() const override;

    distance::InverseDistanceWeightingSquared distanceWeighting_;
};


}  // namespace mir::method::knn
