// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/action/area/Area.h"

#include <cmath>
#include <map>
#include <memory>
#include <sstream>
#include <variant>
#include <vector>

#include "eckit/geo/Grid.h"
#include "eckit/log/JSON.h"

#include "mir/config/LibMir.h"
#include "mir/key/Area.h"
#include "mir/param/MIRParametrisation.h"
#include "mir/repres/Representation.h"
#include "mir/util/Exceptions.h"
#include "mir/util/IndexMapping.h"


namespace mir::action {


struct LL {
    double lat_;
    double lon_;
    LL(Latitude lat, Longitude lon) : lat_(lat.value()), lon_(lon.value()) {}
    bool operator<(const LL& other) const {
        // Order must be like natural scanning mode
        if (lat_ == other.lat_) {
            return lon_ < other.lon_;
        }

        return lat_ > other.lat_;
    }
};


Area::Area(const param::MIRParametrisation& param) : Action(param), caching_(LibMir::caching()) {
    ASSERT(key::Area::get(parametrisation().userParametrisation(), bbox_));
    parametrisation().get("caching", caching_);
}


void Area::apply(const repres::Representation& repres, util::BoundingBox& bbox, util::IndexMapping& mapping,
                 bool projection) {
    std::map<LL, size_t> m;

    Latitude n  = 0;
    Latitude s  = 0;
    Longitude e = 0;
    Longitude w = 0;

    bool first = true;

    // points either projected (rotated) or of the grid frame (unrotated)
    const auto& points = projection ? repres.canonicalGrid() : repres.canonicalGridUnrotated();
    for (auto it = points.cbegin(); it; ++it) {
        // a projection can define points that aren't on the Earth's surface (space_view, beyond the visible disc):
        // these are skipped (not finite), the others kept by their index
        const auto& p = std::get<PointLonLat>(*it);
        if (!std::isfinite(p.lat()) || !std::isfinite(p.lon())) {
            continue;
        }

        const PointLatLon point{p};

        if (bbox.contains(point)) {
            const Latitude& lat = point.lat();
            const Longitude lon = point.lon().normalise(bbox.west());

            if (first) {
                n = s = lat;
                e = w = lon;
                first = false;
            }
            else {
                if (n < lat) {
                    n = lat;
                }
                if (s > lat) {
                    s = lat;
                }
                if (e < lon) {
                    e = lon;
                }
                if (w > lon) {
                    w = lon;
                }
            }

            // Make sure we don't visit duplicate points
            ASSERT(m.emplace(LL(lat, lon), it->index()).second);
        }
    }

    // Set mapping (don't support empty results)
    ASSERT_NONEMPTY_AREA("Area", !m.empty());

    mapping.clear();
    mapping.reserve(m.size());
    for (const auto& j : m) {
        mapping.push_back(j.second);
    }

    // Set resulting bounding box
    bbox = util::BoundingBox(n, w, s, e);
}


void Area::json(eckit::JSON& j) const {
    j << "area" << spec_value(bbox_);
}


bool Area::sameAs(const Action& other) const {
    const auto* o = dynamic_cast<const Area*>(&other);
    return (o != nullptr) && (bbox_ == o->bbox_);
}


}  // namespace mir::action
