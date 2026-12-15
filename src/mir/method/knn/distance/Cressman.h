// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include "mir/method/knn/distance/DistanceWeighting.h"


namespace mir::method::knn::distance {


/**
 * Cressman, George P., An operational objective analysis system. Mon. Wea. Rev., 87, 367-374 (01 Oct 1959),
 * @ref http://dx.doi.org/10.1175/1520-0493(1959)087<0367:AOOAS>2.0.CO;2
 *
 * Neighbours at distance d within the radius of influence r ("distance") weigh ((r^2 - d^2) / (r^2 + d^2))^p, with p
 * >= 1 ("cressman-model-extension-power", default 1), others 0; weights are normalised. An output point without
 * neighbours within the radius takes its nearest neighbour's value (weight 1), so every output point is interpolated:
 * before, it was left missing (no weights), as in the original analysis, where such points keep their first guess.
 */
struct Cressman final : DistanceWeighting {
    explicit Cressman(const param::MIRParametrisation&);
    void operator()(size_t ip, const PointXYZ& point,
                    const std::vector<search::PointSearch::PointValueType>& neighbours,
                    std::vector<WeightMatrix::Triplet>& triplets) const override;

private:
    bool sameAs(const DistanceWeighting&) const override;
    void json(eckit::JSON&) const override;
    void print(std::ostream&) const override;
    void hash(eckit::MD5&) const override;

    const double r_;
    const double r2_;
    double power_;
};


}  // namespace mir::method::knn::distance
