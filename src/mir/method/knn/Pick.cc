// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/method/knn/Pick.h"

#include <algorithm>
#include <map>
#include <ostream>
#include <random>
#include <sstream>
#include <vector>

#include "eckit/log/JSON.h"
#include "eckit/types/FloatCompare.h"
#include "eckit/utils/MD5.h"

#include "mir/param/DefaultParametrisation.h"
#include "mir/param/MIRParametrisation.h"
#include "mir/repres/Representation.h"
#include "mir/util/Exceptions.h"


namespace mir::method::knn {


enum class Pick::Type
{
    NCLOSEST,
    NCLOSEST_OR_NEAREST,
    DISTANCE,
    DISTANCE_AND_NCLOSEST,
    DISTANCE_OR_NCLOSEST,
    LONGEST_ELEMENT_DIAGONAL_AND_NCLOSEST,
    SAMPLE,
    SORTED_SAMPLE,
};


namespace {


// parametrisation keys of a method
constexpr unsigned NCLOSEST  = 1U << 0;
constexpr unsigned DISTANCE  = 1U << 1;
constexpr unsigned TOLERANCE = 1U << 2;


const param::DefaultParametrisation& defaults() {
    return param::DefaultParametrisation::instance();
}


// k nearest, by index if as near as the kth: the same on any platform
Pick::Neighbours nearest(const eckit::geo::Search& search, const PointXYZ& p, size_t k, double tolerance) {
    auto v = search.search_knn_stable(p, k, tolerance);
    if (v.size() > k) {
        v.erase(v.begin() + static_cast<long>(k), v.end());
    }
    return v;
}


// reservoir sampling by index, seeded by the lowest: the same sample of the same neighbours on any platform
Pick::Neighbours sample(Pick::Neighbours v, size_t n) {
    if (v.size() <= n) {
        return v;
    }

    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.index < b.index; });

    std::minstd_rand random(static_cast<std::minstd_rand::result_type>(v.front().index));
    for (size_t i = n; i < v.size(); ++i) {
        if (auto r = random() % (i + 1); r < n) {
            v[r] = v[i];
        }
    }

    v.erase(v.begin() + static_cast<long>(n), v.end());
    return v;
}


struct method_t {
    std::string name;
    Pick::Type type;
    unsigned keys;
};


// by name (nclosest is 1 if not a key)
const std::map<std::string, method_t>& methods() {
    using T = Pick::Type;
    static const std::map<std::string, method_t> METHODS{
        {"nclosest", {"nclosest", T::NCLOSEST, NCLOSEST | TOLERANCE}},
        {"nearest-neighbour-with-lowest-index", {"nearest-neighbour-with-lowest-index", T::NCLOSEST, TOLERANCE}},
        {"nclosest-or-nearest", {"nclosest-or-nearest", T::NCLOSEST_OR_NEAREST, NCLOSEST | TOLERANCE}},
        {"k", {"nclosest-or-nearest", T::NCLOSEST_OR_NEAREST, NCLOSEST | TOLERANCE}},
        {"distance", {"distance", T::DISTANCE, DISTANCE | TOLERANCE}},
        {"distance-and-nclosest", {"distance-and-nclosest", T::DISTANCE_AND_NCLOSEST, NCLOSEST | DISTANCE | TOLERANCE}},
        {"distance-or-nclosest", {"distance-or-nclosest", T::DISTANCE_OR_NCLOSEST, NCLOSEST | DISTANCE | TOLERANCE}},
        {"longest-element-diagonal-and-nclosest",
         {"longest-element-diagonal-and-nclosest", T::LONGEST_ELEMENT_DIAGONAL_AND_NCLOSEST, NCLOSEST | TOLERANCE}},
        {"sample", {"sample", T::SAMPLE, NCLOSEST | DISTANCE | TOLERANCE}},
        {"sorted-sample", {"sorted-sample", T::SORTED_SAMPLE, NCLOSEST | DISTANCE | TOLERANCE}},
    };
    return METHODS;
}


}  // namespace


Pick::Pick(const std::string& name, const param::MIRParametrisation& param) {
    auto it = methods().find(name);
    if (it == methods().end()) {
        std::ostringstream choices;
        list(choices);
        throw exception::SeriousBug("Pick: unknown nearest-method '" + name + "', choices are: " + choices.str());
    }

    name_ = it->second.name;
    type_ = it->second.type;
    keys_ = it->second.keys;

    nclosest_ = (keys_ & NCLOSEST) != 0U ? defaults().get_value<size_t>("nclosest", param) : 1;
    ASSERT(nclosest_ > 0);

    if ((keys_ & DISTANCE) != 0U) {
        distance_ = defaults().get_value<double>("distance", param);
        ASSERT(distance_ > 0.);
    }

    if ((keys_ & TOLERANCE) != 0U) {
        tolerance_ = defaults().get_value<double>("distance-tolerance", param);
        ASSERT(tolerance_ >= 0.);
    }
}


Pick::Neighbours Pick::pick(const eckit::geo::Search& search, const PointXYZ& p) const {
    switch (type_) {
        case Type::NCLOSEST:
            return nearest(search, p, nclosest_, tolerance_);

        case Type::NCLOSEST_OR_NEAREST:
            return search.search_knn_stable(p, nclosest_, tolerance_);

        case Type::DISTANCE:
            return search.search_radius_stable(p, distance_, tolerance_);

        case Type::LONGEST_ELEMENT_DIAGONAL_AND_NCLOSEST:
            ASSERT(distance_ > 0.);  // see for_input()
            [[fallthrough]];

        case Type::DISTANCE_AND_NCLOSEST: {
            // within radius, or as near as it (as search_radius_stable)
            auto v = nearest(search, p, nclosest_, tolerance_);
            v.erase(std::remove_if(v.begin(), v.end(),
                                   [this](const auto& n) { return n.distance - distance_ > tolerance_; }),
                    v.end());
            return v;
        }

        case Type::DISTANCE_OR_NCLOSEST: {
            auto v = search.search_radius_stable(p, distance_, tolerance_);
            return v.size() >= nclosest_ ? v : nearest(search, p, nclosest_, tolerance_);
        }

        case Type::SAMPLE:
            return sample(search.search_radius_stable(p, distance_, tolerance_), nclosest_);

        case Type::SORTED_SAMPLE: {
            // the sample, in the order searched
            auto v = search.search_radius_stable(p, distance_, tolerance_);
            auto s = sample(v, nclosest_);

            std::vector<size_t> sampled;
            for (const auto& n : s) {
                sampled.push_back(n.index);
            }
            std::sort(sampled.begin(), sampled.end());

            v.erase(std::remove_if(v.begin(), v.end(),
                                   [&sampled](const auto& n) {
                                       return !std::binary_search(sampled.begin(), sampled.end(), n.index);
                                   }),
                    v.end());
            return v;
        }
    }

    NOTIMP;
}


size_t Pick::n() const {
    return type_ == Type::DISTANCE ? 4 : nclosest_;  // (distance: can't be estimated)
}


Pick Pick::for_input(const repres::Representation& in) const {
    auto pick = *this;
    if (type_ == Type::LONGEST_ELEMENT_DIAGONAL_AND_NCLOSEST) {
        ASSERT(in.getLongestElementDiagonal(pick.distance_));
        ASSERT(pick.distance_ > 0.);
    }
    return pick;
}


bool Pick::sameAs(const Pick& other) const {
    return name_ == other.name_ && nclosest_ == other.nclosest_ &&
           eckit::types::is_approximately_equal(tolerance_, other.tolerance_) &&
           ((keys_ & DISTANCE) == 0U || eckit::types::is_approximately_equal(distance_, other.distance_));
}


void Pick::hash(eckit::MD5& h) const {
    h << name_ << nclosest_ << tolerance_ << ((keys_ & DISTANCE) != 0U ? distance_ : 0.);
}


void Pick::json(eckit::JSON& j) const {
    j << "nearest-method" << name_;

    if ((keys_ & NCLOSEST) != 0U) {
        defaults().json(j, "nclosest", nclosest_);
    }

    if ((keys_ & DISTANCE) != 0U) {
        defaults().json(j, "distance", distance_);
    }

    if ((keys_ & TOLERANCE) != 0U) {
        defaults().json(j, "distance-tolerance", tolerance_);
    }
}


void Pick::print(std::ostream& out) const {
    out << "Pick[" << name_;

    if ((keys_ & NCLOSEST) != 0U) {
        out << ",nclosest=" << nclosest_;
    }

    if ((keys_ & DISTANCE) != 0U) {
        out << ",distance=" << distance_;
    }

    if ((keys_ & TOLERANCE) != 0U) {
        out << ",distance-tolerance=" << tolerance_;
    }

    out << "]";
}


void Pick::list(std::ostream& out) {
    const char* sep = "";
    for (const auto& m : methods()) {
        out << sep << m.first;
        sep = ", ";
    }
}


}  // namespace mir::method::knn
