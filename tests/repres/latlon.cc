// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include <string>
#include <vector>

#include "eckit/testing/Test.h"
#include "eckit/types/Fraction.h"

#include "mir/data/MIRField.h"
#include "mir/repres/latlon/RegularLL.h"
#include "mir/util/BoundingBox.h"
#include "mir/util/Increments.h"

#include "repres.h"


namespace mir::repres::tests {


using latlon::LatLon;
using latlon::RegularLL;
using util::BoundingBox;
using util::Increments;


CASE("LatLon: bounds near a grid point (MIR-351)") {
    const Increments one(1, 1);

    auto nj = [](BoundingBox bbox, const Increments& inc, const PointLonLat& reference) {
        size_t ni = 0;
        size_t nj = 0;
        LatLon::correctBoundingBox(bbox, ni, nj, inc, reference);
        return nj;
    };


    SECTION("correctBoundingBox: within the precision of a grid point include it") {
        // latitudes of 30/128 degree, half an increment off the equator (+-80.0390625), encoded to the microdegree
        // (truncated inwards)
        const Increments inc(360. / 1536., 30. / 128.);
        const PointLonLat reference(0, -80.039062);

        EXPECT_EQUAL(nj({80.039062, 0, -80.039062, 359.765625}, inc, reference), 684);

        // ... and further from it don't
        EXPECT_EQUAL(nj({80.039, 0, -80.039062, 359.765625}, inc, reference), 683);

        // within, exactly at and beyond the precision (two microdegrees) of a grid point
        const PointLonLat zero(0, 0);
        EXPECT_EQUAL(nj({11, 0, 10.000001, 359}, one, zero), 2);
        EXPECT_EQUAL(nj({11, 0, 10.000002, 359}, one, zero), 2);
        EXPECT_EQUAL(nj({11, 0, 10.000003, 359}, one, zero), 1);

        // a single latitude, within the precision of a grid point or not
        EXPECT_EQUAL(nj({10.000001, 0, 10.000001, 359}, one, zero), 1);
        EXPECT_EQUAL(nj({10.5, 0, 10.5, 359}, one, zero), 1);
    }


    SECTION("correctBoundingBox, globaliseBoundingBox: not beyond the poles") {
        // latitudes -90.0000003, -89.666667, ... 89.9999997
        const Increments third(1. / 3., 1. / 3.);
        EXPECT_EQUAL(nj({90, 0, -90, 359}, third, PointLonLat(0, 0.333333)), 540);

        const std::vector<PointLonLat> references{
            PointLonLat(0, 0.000001),
            PointLonLat(0, -0.000001),
            PointLonLat(0, -89.999999),
        };
        for (const auto& reference : references) {
            EXPECT_EQUAL(nj({90, 0, -90, 359}, one, reference), 180);

            BoundingBox global;
            LatLon::globaliseBoundingBox(global, one, reference);
            EXPECT_EQUAL(nj(global, one, reference), 180);
        }
    }


    SECTION("extendBoundingBox: contains the original") {
        const RepresentationHandle global(new RegularLL(one));

        const std::vector<BoundingBox> bboxes{{10.000001, 20, -10.000001, 30.000001},
                                              {10.000001, 19.999999, -10.000001, 30},
                                              {9.999999, 20.000001, -9.999999, 29.999999}};
        for (const auto& bbox : bboxes) {
            EXPECT(global->extendBoundingBox(bbox).contains(bbox));
        }

        EXPECT(global->extendBoundingBox(bboxes.front()) == BoundingBox(11, 20, -11, 31));
        EXPECT(global->extendBoundingBox(bboxes.back()) == BoundingBox(10, 20, -10, 30));
    }
}


CASE("LatLon::globaliseBoundingBox") {
    struct test_t {
        std::string name;
        Increments increments;
        BoundingBox area;
        BoundingBox global;
        size_t Ni;
        size_t Nj;
    };

    const std::vector<test_t> tests{
        {"001", Increments{1, 1}, {0, -350, 0, 8}, {90, 0, -90, 359}, 360, 181},
        {"002", Increments{0.5, 0.5}, {0, -350, 0, 9}, {90, 0, -90, 359.5}, 720, 361},
        {"003", Increments{2, 2}, {2, 0, 0, 2}, {90, 0, -90, 358}, 180, 91},
        {"004", Increments{2, 2}, {2.1, 0, 0, 2.1}, {90, 0, -90, 358}, 180, 91},
        {"005", Increments{2, 2}, {3, 1, 1, 3}, {89, 1, -89, 359}, 180, 90},
        {"006",
         Increments{2, 2},
         {37.6025, -114.8907, 27.7626, -105.1875},
         {89.7626, 1.1093, -88.2374, 359.1093},
         180,
         90},
        {"007", Increments{2, 2}, {88, -178, -88, 180}, {90, 0, -90, 358}, 180, 91},
        {"008", Increments{7, 7}, {85, 0, -90, 357}, {85, 0, -90, 357}, 52, 26},  // not periodic
        {"009", Increments{7, 7}, BoundingBox{}, {85, 0, -90, 357}, 52, 26},
        {"010", Increments{4, 4}, BoundingBox{}, {90, 0, -90, 356}, 90, 46},
    };

    for (const auto& test : tests) {
        SECTION(test.name) {
            PointLatLon reference(test.area.south(), test.area.west());

            BoundingBox global(test.area);
            LatLon::globaliseBoundingBox(global, test.increments, reference.lonlat());

            EXPECT(same(global.north(), test.global.north(), 1e-6));
            EXPECT(same(global.west(), test.global.west(), 1e-6));
            EXPECT(same(global.south(), test.global.south(), 1e-6));
            EXPECT(same(global.east(), test.global.east(), 1e-6));

            RepresentationHandle repres(new RegularLL(test.increments, global, reference.lonlat()));
            const auto& ll = dynamic_cast<const RegularLL&>(*repres);

            EXPECT_EQUAL(ll.Ni(), test.Ni);
            EXPECT_EQUAL(ll.Nj(), test.Nj);
        }
    }
}


CASE("LatLon::globalise (towards the poles)") {
    RepresentationHandle repres(new RegularLL(Increments{10, 10}, {40, 0, -40, 350}));
    EXPECT_EQUAL(repres->numberOfPoints(), 36 * 9);

    MIRValuesVector values(36 * 9);
    for (size_t i = 0; i < values.size(); ++i) {
        values[i] = static_cast<double>(i);
    }

    data::MIRField field(repres, false, 9999.);
    field.update(values, 0);

    RepresentationHandle global(repres->globalise(field));
    ASSERT(global);

    EXPECT(global->isGlobal());
    EXPECT_EQUAL(global->numberOfPoints(), 36 * 19);

    // rows north of 40 are missing values (5 rows of 36), followed by the values
    const auto& v = field.values(0);
    EXPECT_EQUAL(v.size(), 36 * 19);
    EXPECT(field.hasMissing());
    EXPECT_EQUAL(v[0], 9999.);
    EXPECT_EQUAL(v[5 * 36 - 1], 9999.);
    EXPECT_EQUAL(v[5 * 36], 0.);
    EXPECT_EQUAL(v[5 * 36 + 36 * 9 - 1], 36. * 9. - 1.);
    EXPECT_EQUAL(v[5 * 36 + 36 * 9], 9999.);

    // already global
    data::MIRField again(global, true, 9999.);
    again.update(field.direct(0), 0);
    EXPECT(global->globalise(again) == nullptr);
}


CASE("LatLon::correctBoundingBox") {
    using eckit::Fraction;

    SECTION("MIR-390: of a bounding box 1/240 off the poles and Greenwich") {
        BoundingBox bbox{double(Fraction(21599, 240)), double(Fraction(1, 240)), double(Fraction(-21599, 240)),
                         double(Fraction(86399, 240))};
        const BoundingBox expected(bbox);
        const Increments inc(Fraction(1, 120), Fraction(1, 120));

        size_t ni = 0;
        size_t nj = 0;
        LatLon::correctBoundingBox(bbox, ni, nj, inc, {bbox.south(), bbox.west()});

        EXPECT(bbox == expected);
        EXPECT_EQUAL(ni, 43200);
        EXPECT_EQUAL(nj, 21600);
    }
}


}  // namespace mir::repres::tests


int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
