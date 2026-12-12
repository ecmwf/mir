// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include <map>
#include <memory>
#include <string>
#include <vector>

#include "mir/util/Grib.h"

#include "eckit/testing/Test.h"


namespace mir::tests::unit {


CASE("GRIB scanningMode <-> order") {
    static const std::map<std::string, long> modes{
        {"i+j+", 64},    //
        {"i+j-", 0},     //
        {"i-j+", 192},   //
        {"i-j-", 128},   //
        {"i-+j+", 208},  //
        {"i-+j-", 144},  //
        {"i+-j+", 80},   //
        {"i+-j-", 16},   //
        {"j+i+", 96},    //
        {"j+i-", 224},   //
        {"j-i+", 32},    //
        {"j-i-", 160},   //
        {"j-+i+", 48},   //
        {"j-+i-", 176},  //
        {"j+-i+", 112},  //
        {"j+-i-", 240},  //
    };

    for (const auto& [order, scanning_mode] : modes) {
        EXPECT(grib_order_to_scanning_mode(order) == scanning_mode);
        EXPECT(grib_order(order) == order);
    }

    // the default (scanningMode=0), also of the empty order
    EXPECT(grib_order_default() == "i+j-");
    EXPECT(grib_order("") == grib_order_default());

    // unknown orders
    const std::vector<std::string> orders{"", "i+j", "j-", "i+i-", "i+j-+"};
    for (const auto& order : orders) {
        EXPECT_THROWS(grib_order_to_scanning_mode(order));
    }
    EXPECT_THROWS(grib_order("i+-"));
}


CASE("grib_fill_scanning_mode") {
    // the order's scanning flags, the first/last points swapped accordingly (of the bounds as north-west first), and
    // the scanning mode as an extra key
    const std::vector<std::string> orders{"i+j+", "i+j-", "i-j+", "i-j-", "i-+j+", "i-+j-", "i+-j+", "i+-j-",
                                          "j+i+", "j+i-", "j-i+", "j-i-", "j-+i+", "j-+i-", "j+-i+", "j+-i-"};
    for (const auto& order : orders) {
        grib_info info;
        info.grid.latitudeOfFirstGridPointInDegrees  = 90.;
        info.grid.longitudeOfFirstGridPointInDegrees = 0.;
        info.grid.latitudeOfLastGridPointInDegrees   = -90.;
        info.grid.longitudeOfLastGridPointInDegrees  = 359.;

        grib_fill_scanning_mode(info, order);

        const auto mode  = grib_order_to_scanning_mode(order);
        const bool i_neg = (mode & 128) != 0;
        const bool j_pos = (mode & 64) != 0;

        EXPECT(info.grid.iScansNegatively == (i_neg ? 1 : 0));
        EXPECT(info.grid.jScansPositively == (j_pos ? 1 : 0));

        EXPECT(info.grid.longitudeOfFirstGridPointInDegrees == (i_neg ? 359. : 0.));
        EXPECT(info.grid.longitudeOfLastGridPointInDegrees == (i_neg ? 0. : 359.));
        EXPECT(info.grid.latitudeOfFirstGridPointInDegrees == (j_pos ? -90. : 90.));
        EXPECT(info.grid.latitudeOfLastGridPointInDegrees == (j_pos ? 90. : -90.));

        bool found = false;
        for (long k = 0; k < info.packing.extra_settings_count; ++k) {
            const auto& set = info.packing.extra_settings[k];
            if (std::string(set.name) == "scanningMode") {
                EXPECT(set.long_value == mode);
                found = true;
            }
        }
        EXPECT(found);
    }

    EXPECT_THROWS(grib_fill_scanning_mode(*std::make_unique<grib_info>(), "i+j"));
}

}  // namespace mir::tests::unit

int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
