// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/util/MissingValue.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "mir/param/DefaultParametrisation.h"
#include "mir/util/Exceptions.h"


namespace mir::util {


double missing_value(const param::MIRParametrisation& param) {
    double missingValue = 0;
    if (!param.get("missing-value", missingValue)) {
        ASSERT(param::DefaultParametrisation::instance().get("missing-value", missingValue));
    }

    ASSERT(!std::isnan(missingValue));
    return missingValue;
}


double unique_missing_value(const MIRValuesVector& values, double missingValue,
                            const param::MIRParametrisation& param) {
    ASSERT(!values.empty());

    const std::vector<double> candidates{missingValue, missing_value(param)};
    for (const auto& mv : candidates) {
        if (std::find(values.begin(), values.end(), mv) == values.end()) {
            return mv;
        }
    }

    return absent_value(values.data(), values.data() + values.size(), missing_value(param));
}


double absent_value(const double* begin, const double* end, double value) {
    ASSERT(std::isfinite(value));
    while (std::find(begin, end, value) != end) {
        value = std::nextafter(value, std::numeric_limits<double>::infinity());
        ASSERT(std::isfinite(value));
    }
    return value;
}


bool nan_to_missing(MIRValuesVector& values, double missingValue) {
    ASSERT(!std::isnan(missingValue));

    bool replaced = false;
    for (auto& v : values) {
        if (std::isnan(v)) {
            v        = missingValue;
            replaced = true;
        }
    }

    return replaced;
}


}  // namespace mir::util
