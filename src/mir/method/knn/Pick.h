// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include <iosfwd>
#include <string>

#include "eckit/geo/Search.h"

#include "mir/util/Types.h"


namespace eckit {
class JSON;
class MD5;
}  // namespace eckit

namespace mir::param {
class MIRParametrisation;
}

namespace mir::repres {
class Representation;
}


namespace mir::method::knn {


/// Neighbours picking method (nearest-method), as searches of eckit::geo::Search
class Pick {
public:
    using Neighbours = eckit::geo::Search::Neighbours;

    enum class Type;

    Pick(const std::string& name, const param::MIRParametrisation&);

    Neighbours pick(const eckit::geo::Search&, const PointXYZ&) const;

    /// Neighbours expected, per point
    size_t n() const;

    /// Of the input, if of the method (longest-element-diagonal-and-nclosest, its search radius)
    Pick for_input(const repres::Representation&) const;

    bool sameAs(const Pick&) const;
    void hash(eckit::MD5&) const;
    void json(eckit::JSON&) const;

    /// Names, of the methods
    static void list(std::ostream&);

private:
    Type type_;
    std::string name_;
    unsigned keys_    = 0;  // parametrisation keys of the method
    size_t nclosest_  = 0;
    double tolerance_ = 0.;
    double distance_  = 0.;

    void print(std::ostream&) const;

    friend std::ostream& operator<<(std::ostream& s, const Pick& p) {
        p.print(s);
        return s;
    }

    friend eckit::JSON& operator<<(eckit::JSON& s, const Pick& p) {
        p.json(s);
        return s;
    }
};


}  // namespace mir::method::knn
