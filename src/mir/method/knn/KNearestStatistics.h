// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include <string>

#include "mir/method/knn/KNearestNeighbours.h"
#include "mir/method/knn/distance/NoDistanceWeighting.h"


namespace mir::method::knn {


struct KNearestStatistics final : KNearestNeighbours {
    explicit KNearestStatistics(const param::MIRParametrisation&);

private:
    const char* type() const override;
    bool sameAs(const Method&) const override;
    void json(eckit::JSON&) const override;
    const distance::DistanceWeighting& distanceWeighting() const override;

    distance::NoDistanceWeighting distanceWeighting_;
    std::string interpolationStatistics_;
};


}  // namespace mir::method::knn
