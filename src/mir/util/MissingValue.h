// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include "mir/util/Types.h"


namespace mir::param {
class MIRParametrisation;
}


namespace mir::util {


double missing_value(const param::MIRParametrisation&);


/// The given missing value, or else missing_value(), not in the values (so none is wrongly missing); else the first
/// value above missing_value() not in the values
double unique_missing_value(const MIRValuesVector& values, double missingValue, const param::MIRParametrisation&);


/// The first value from value (up) not in [begin, end), as a missing value no value can be mistaken for
double absent_value(const double* begin, const double* end, double value);


/// Missing values are compared by equality, never true for NaN
/// @return if any NaN was replaced
bool nan_to_missing(MIRValuesVector& values, double missingValue);


}  // namespace mir::util
