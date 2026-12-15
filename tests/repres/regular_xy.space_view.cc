// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "eckit/geo/Point.h"
#include "eckit/testing/Test.h"

#include "mir/action/area/Area.h"
#include "mir/data/MIRField.h"

#include "regular_xy.h"
#include "repres.h"


namespace mir::repres::tests {


CASE("space_view (GRIB): points as the scanning, element diagonal") {
    // sectors of GRIB2 space_view (Nr=6.6107, dx=3622), points as the scanning (first, second and last)
    const keys_t sector{{"Nx", 16},      {"Ny", 16},   {"dx", 3622}, {"dy", 3622},   {"Xp", 1856000},
                        {"Yp", 1856000}, {"Xo", 1500}, {"Yo", 1700}, {"Nr", 6610700}};

    struct test_t {
        std::string name;
        keys_t keys;
        points_t points;
    };

    const std::vector<test_t> tests{
        {"shapeOfTheEarth=6",
         {{"shapeOfTheEarth", 6}},
         {{4.223693723, 350.299524805}, {4.223622147, 350.327193534}, {3.815601110, 350.719698129}}},
        {"shapeOfTheEarth=6, iScansNegatively, jScansPositively",
         {{"shapeOfTheEarth", 6}, {"iScansNegatively", 1}, {"jScansPositively", 1}},
         {{-4.223693724, 9.700475199}, {-4.223622148, 9.672806469}, {-3.815601111, 9.280301874}}},
        {"shapeOfTheEarth=5, sub-satellite point",
         {{"shapeOfTheEarth", 5},
          {"longitudeOfSubSatellitePoint", -75000000},
          {"Ny", 12},
          {"dy", 3610},
          {"Xo", 2400},
          {"Yo", 1200}},
         {{18.425011761, 300.905565350}, {18.425558651, 300.936080607}, {18.106822780, 301.327135202}}},
    };

    for (const auto& test : tests) {
        SECTION(test.name) {
            RepresentationHandle repres(representation(message("space_view", sector + test.keys)));

            const auto visited = points(*repres);
            EXPECT_EQUAL(visited.size(), repres->numberOfPoints());

            const std::vector<point_t> cases{visited.front(), visited[1], visited.back()};
            for (size_t i = 0; i < cases.size(); ++i) {
                const auto& p = cases[i];
                const auto& q = test.points[i];

                // longitudes are fractions (mir::Longitude), which approximate (to about 1e-5 degrees)
                EXPECT(std::abs(p.lat - q.lat) < 1e-6);
                EXPECT(std::abs(std::remainder(p.lon - q.lon, 360.)) < 1e-5);
            }

            double d = 0.;
            EXPECT(repres->getLongestElementDiagonal(d));
            EXPECT(d > 0.);

            grib_info info;
            EXPECT_THROWS_AS(repres->fillGrib(info), exception::FunctionalityNotSupported);
        }
    }
}


CASE("space_view (GRIB): element diagonal about the sub-satellite point, of any sector") {
    // the reference element is at the sub-satellite point (Xp, Yp), not at the sector's first grid point (Xo, Yo):
    // the same diagonal for any sector of the disc, about 20 central elements (dx=3622: about 3 km apart)
    const keys_t disc{{"Nx", 16},      {"Ny", 16},      {"dx", 3622},    {"dy", 3622},
                      {"Xp", 1856000}, {"Yp", 1856000}, {"Nr", 6610700}, {"shapeOfTheEarth", 6}};

    const std::vector<keys_t> sectors{
        {{"Xo", 1500}, {"Yo", 1700}},  // near the centre
        {{"Xo", 2400}, {"Yo", 1200}},  // east
        {{"Xo", 0}, {"Yo", 0}},        // the corner of the disc
    };

    std::vector<double> diagonals;
    for (const auto& sector : sectors) {
        RepresentationHandle repres(representation(message("space_view", disc + sector)));

        double d = 0.;
        EXPECT(repres->getLongestElementDiagonal(d));
        EXPECT(std::isfinite(d));
        diagonals.push_back(d);
    }

    for (const auto& d : diagonals) {
        EXPECT(60e3 < d && d < 110e3);
        EXPECT(std::abs(d - diagonals.front()) < 1e-9 * diagonals.front());
    }
}


CASE("space_view (GRIB): points beyond the visible disc") {
    // a projection can define points that aren't on the Earth's surface (space_view, beyond the visible disc): the
    // values are still of all Nx * Ny points, but those points are skipped (not finite), and the values are taken by
    // each point's index (not by a count of the points visited); a sector across the limb (dx=3622: a disc of about
    // 1811 grid lengths about the sub-satellite point)
    const keys_t sector{{"Nx", 16},      {"Ny", 16},  {"dx", 3622}, {"dy", 3622},    {"Xp", 1856000},
                        {"Yp", 1856000}, {"Xo", 568}, {"Yo", 568},  {"Nr", 6610700}, {"shapeOfTheEarth", 6}};

    RepresentationHandle repres(representation(message("space_view", sector)));
    EXPECT_EQUAL(repres->numberOfPoints(), 256);

    size_t valid       = 0;
    const auto visited = points(*repres);
    for (const auto& p : visited) {
        if (std::isfinite(p.lat) && std::isfinite(p.lon)) {
            ++valid;
        }
    }

    // some on the disc, some beyond
    EXPECT(0 < valid && valid < repres->numberOfPoints());
}


CASE("space_view (GRIB): points beyond the visible disc skipped, values by index (globalise)") {
    // the points beyond the visible disc skipped and the values taken by index (see above), when globalising
    const keys_t disc{{"Nx", 16},      {"Ny", 16},      {"dx", 3622},    {"dy", 3622},
                      {"Xp", 1856000}, {"Yp", 1856000}, {"Nr", 6610700}, {"shapeOfTheEarth", 6}};

    auto globalise = [](const RepresentationHandle& repres, data::MIRField& field) {
        MIRValuesVector values(repres->numberOfPoints());
        for (size_t k = 0; k < values.size(); ++k) {
            values[k] = static_cast<double>(k);
        }
        field.update(values, 0);
        return RepresentationHandle(repres->globalise(field));
    };

    // across the limb: the globe as its domain (points beyond the disc don't bound it), nothing to globalise
    RepresentationHandle limb(representation(message("space_view", disc + keys_t{{"Xo", 568}, {"Yo", 568}})));
    data::MIRField limb_field(limb, false, 9999.);
    EXPECT_NO_THROW(globalise(limb, limb_field));

    // on the disc: its points, each value its point's index, then the global grid's points (missing)
    RepresentationHandle sector(representation(message("space_view", disc + keys_t{{"Xo", 1500}, {"Yo", 1700}})));
    const auto n = sector->numberOfPoints();

    data::MIRField field(sector, false, 9999.);
    RepresentationHandle global(globalise(sector, field));
    EXPECT(global != nullptr);

    const auto& v = field.values(0);
    EXPECT_EQUAL(v.size(), global->numberOfPoints());
    EXPECT(n < v.size());

    std::set<double> indices(v.begin(), v.begin() + static_cast<long>(n));
    EXPECT_EQUAL(indices.size(), n);
    EXPECT(*indices.rbegin() < static_cast<double>(n));
}


CASE("space_view (GRIB): points beyond the visible disc skipped, by index (area)") {
    // the points beyond the visible disc skipped and the others kept by index (see above), when cropping
    const keys_t sector{{"Nx", 16},      {"Ny", 16},  {"dx", 3622}, {"dy", 3622},    {"Xp", 1856000},
                        {"Yp", 1856000}, {"Xo", 568}, {"Yo", 568},  {"Nr", 6610700}, {"shapeOfTheEarth", 6}};

    RepresentationHandle repres(representation(message("space_view", sector)));
    const auto n = repres->numberOfPoints();

    size_t valid       = 0;
    const auto visited = points(*repres);
    for (const auto& p : visited) {
        if (std::isfinite(p.lat) && std::isfinite(p.lon)) {
            ++valid;
        }
    }

    // (the area crop, as the crop actions do it)
    struct Crop : action::Area {
        using action::Area::apply;
    };

    util::BoundingBox bbox;  // global
    util::IndexMapping mapping;
    Crop::apply(*repres, bbox, mapping, false);

    EXPECT_EQUAL(mapping.size(), valid);
    for (const auto& index : mapping) {
        EXPECT(index < n);
    }
}

}  // namespace mir::repres::tests


int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
