// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include "mir/method/MethodWeighted.h"


namespace mir::method::voronoi {


class VoronoiMethod : public MethodWeighted {
public:
    explicit VoronoiMethod(const param::MIRParametrisation&);

protected:
    void json(eckit::JSON&) const override;

private:
    void hash(eckit::MD5&) const override;
    void assemble(util::MIRStatistics&, WeightMatrix&, const repres::Representation& in,
                  const repres::Representation& out) const override;
    bool sameAs(const Method&) const override;
    void print(std::ostream&) const override;
    WeightMatrix::Check validateMatrixWeights() const override;
    int version() const override;

    const double distanceTolerance_;
};


}  // namespace mir::method::voronoi
