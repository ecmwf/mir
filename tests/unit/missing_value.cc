// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include <cmath>
#include <limits>
#include <vector>

#include "eckit/testing/Test.h"

#include "mir/param/SimpleParametrisation.h"
#include "mir/util/MissingValue.h"
#include "mir/util/Types.h"


namespace mir::tests::unit {


CASE("absent_value") {
    constexpr auto lowest = std::numeric_limits<double>::lowest();
    const auto above      = std::nextafter(lowest, 0.);

    const std::vector<double> none{1., 2.};
    EXPECT(util::absent_value(none.data(), none.data() + none.size(), lowest) == lowest);

    // the first guess is taken (a valid value): the next one up
    const std::vector<double> taken{lowest, 1.};
    EXPECT(util::absent_value(taken.data(), taken.data() + taken.size(), lowest) == above);

    const std::vector<double> both{above, lowest};
    EXPECT(util::absent_value(both.data(), both.data() + both.size(), lowest) == std::nextafter(above, 0.));
}


CASE("unique_missing_value") {
    const param::SimpleParametrisation param;
    constexpr auto lowest = std::numeric_limits<double>::lowest();

    // the given missing value, if not a value
    EXPECT(util::unique_missing_value(MIRValuesVector{1., 2.}, 9999., param) == 9999.);

    // else the default (the lowest double), if not a value
    EXPECT(util::unique_missing_value(MIRValuesVector{9999., 2.}, 9999., param) == lowest);

    // else the first value above it not a value (before, an error)
    EXPECT(util::unique_missing_value(MIRValuesVector{9999., lowest}, 9999., param) == std::nextafter(lowest, 0.));
}


}  // namespace mir::tests::unit


int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
