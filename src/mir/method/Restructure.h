// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include "mir/method/MethodWeighted.h"
#include "mir/method/knn/pick/NClosestOrNearest.h"


namespace mir::method {


/**
 * @brief Restructure input values onto output grid, assuming input points are a (small) subset of the output points.
 *
 * Builds a point search on the output (target) grid and, for every input point, picks the nearest output point
 * (nclosest=1, the first of points as near), which receives that input value with unit weight; output points no input
 * point picks are set to missing value. The trigger is the picked output point: an input point whose nearest output
 * point is a pole point (which an input point off the pole can be, if no output point is nearer) assigns its value to
 * all the output points coincident with that pole (e.g. the whole first or last row of a regular lat/lon grid); only
 * the first input point picking a pole does.
 */
class Restructure final : public MethodWeighted {
public:
    explicit Restructure(const param::MIRParametrisation&);

private:
    void hash(eckit::MD5&) const override;
    void assemble(util::MIRStatistics&, WeightMatrix&, const repres::Representation& in,
                  const repres::Representation& out) const override;
    bool sameAs(const Method&) const override;
    void json(eckit::JSON&) const override;
    void print(std::ostream&) const override;
    const char* type() const override;

    knn::pick::NClosestOrNearest pick_;
};


}  // namespace mir::method
