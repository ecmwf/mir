// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include <string>

#include "mir/method/MethodWeighted.h"
#include "mir/method/knn/Pick.h"


namespace mir::method::knn {
namespace distance {
class DistanceWeighting;
}
}  // namespace mir::method::knn


namespace mir::method::knn {


class KNearestNeighbours : public MethodWeighted {
public:
    /// Of nearestMethod, unless of the parametrisation (nearest-method)
    KNearestNeighbours(const param::MIRParametrisation&, const std::string& nearestMethod);

    ~KNearestNeighbours() override;

    void hash(eckit::MD5&) const override;

protected:
    void assemble(util::MIRStatistics&, WeightMatrix&, const repres::Representation& in,
                  const repres::Representation& out, const distance::DistanceWeighting&) const;

    void assemble(util::MIRStatistics&, WeightMatrix&, const repres::Representation& in,
                  const repres::Representation& out) const override;

    bool sameAs(const Method&) const override = 0;
    void json(eckit::JSON&) const override;

private:
    void print(std::ostream&) const override;

    const char* type() const override = 0;
    int version() const override;

    virtual const distance::DistanceWeighting& distanceWeighting() const = 0;

    WeightMatrix::Check validateMatrixWeights() const override;

    const Pick pick_;
};


}  // namespace mir::method::knn
