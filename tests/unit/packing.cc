// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include <map>
#include <memory>
#include <sstream>

#include "eckit/testing/Test.h"

#include "mir/api/MIRJob.h"
#include "mir/grib/Packing.h"
#include "mir/input/MIRInput.h"
#include "mir/param/CombinedParametrisation.h"
#include "mir/param/SimpleParametrisation.h"
#include "mir/util/Exceptions.h"
#include "mir/util/Grib.h"
#include "mir/util/Log.h"


namespace mir::tests::unit {


CASE("Packing") {
    // setup input/output
    std::map<std::string, param::SimpleParametrisation> fields;

#define COMMON "artificialInput:constant,constant:0.,accuracy:16,truncation:1279"
    fields["spectral_complex, edition=1"].set("input", "{" COMMON ",edition:1,packing:complex,spectral:true}");
    fields["spectral_complex, edition=2"].set("input", "{" COMMON ",edition:2,packing:complex,spectral:true}");
    fields["grid_simple, edition=1"].set("input", "{" COMMON ",edition:1,packing:simple,gridded:true}");
    fields["grid_simple, edition=2"].set("input", "{" COMMON ",edition:2,packing:simple,gridded:true}");
    fields["grid_ccsds, edition=2"].set("input", "{" COMMON ",edition:2,packing:ccsds,gridded:true}");
#undef COMMON

    struct Combine {
        Combine(const api::MIRJob& job, const param::MIRParametrisation& field) :
            input(input::MIRInputFactory::build("constant", field)),
            param(new param::CombinedParametrisation(job, input->parametrisation())) {}
        std::unique_ptr<input::MIRInput> input;
        std::unique_ptr<param::MIRParametrisation> param;
    };


    auto check_packing_edition_bits = [](const grib::Packing& pack, const std::string& packing = "", long edition = 0,
                                         long bits = 0, long precision = 0) {
        std::ostringstream str;
        pack.printParametrisation(str);
        const auto calculated = "Packing[" + str.str() + "]";

        auto app = [](const std::string& str, const std::string& key, long value) {
            return value == 0 ? "" : ((str.empty() ? "" : ",") + key + "=" + std::to_string(value));
        };

        std::string expected(packing.empty() ? "" : ("packing=" + packing));
        expected += app(expected, "edition", edition);
        expected += app(expected, "accuracy", bits);
        expected += app(expected, "precision", precision);
        expected = "Packing[" + expected + "]";

        Log::info() << expected << " (expected)\n" << calculated << " (calculated)" << std::endl;
        EXPECT_EQUAL(expected, calculated);
    };


    SECTION("grid=off, packing=off, edition=off, accuracy=off") {
        api::MIRJob job;

        for (const auto& field : fields) {
            std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
            check_packing_edition_bits(*pack);
        }
    }


    SECTION("grid=1/1: modify only spectral->gridded packing, no edition, accuracy") {
        api::MIRJob job;
        job.set("grid", "1/1");

        for (const auto& field : fields) {
            std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
            field.first == "spectral_complex, edition=1"   ? check_packing_edition_bits(*pack, "simple")
            : field.first == "spectral_complex, edition=2" ? check_packing_edition_bits(*pack, "simple")
                                                           : check_packing_edition_bits(*pack);
        }
    }


    SECTION("packing=ccsds") {
        api::MIRJob job;
        job.set("packing", "ccsds");
        EXPECT_THROWS_AS(grib::Packing::build(*Combine(job, fields["grid_simple, edition=1"]).param),
                         exception::UserError);

        job.set("grid", "1/1");
        EXPECT_THROWS_AS(grib::Packing::build(*Combine(job, fields["spectral_complex, edition=1"]).param),
                         exception::UserError);

        // (edition conversion)
        job.set("edition", 2);
        for (const auto& field : fields) {
            std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
            bool same_packing = field.first == "grid_ccsds, edition=2";
            bool same_edition = field.first.back() == '2';
            check_packing_edition_bits(*pack, same_packing ? "" : "ccsds", same_edition ? 0 : 2);
        }
    }


    SECTION("packing=ieee") {
        api::MIRJob job;
        job.set("packing", "ieee");

        for (const auto& field : fields) {
            // std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
            // check_packing_edition_bits(*pack, "ieee", 0, 32, 1);

            for (long accuracy : {31, 32, 33, 63, 64, 65}) {
                job.set("accuracy", accuracy);

                if (accuracy == 32) {
                    std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
                    check_packing_edition_bits(*pack, "ieee", 0, 32, 1);
                    continue;
                }

                if (accuracy == 64) {
                    std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
                    check_packing_edition_bits(*pack, "ieee", 0, 64, 2);
                    continue;
                }

                EXPECT_THROWS_AS(grib::Packing::build(*Combine(job, field.second).param), exception::UserError);
            }
        }
    }


    SECTION("packing=ccsds, edition of the packing (before the representation fills)") {
        // the edition the representation fills its keys for (fillEdition) is the one encoded
        auto edition = [](const grib::Packing& pack) {
            grib_info info;
            info.packing.editionNumber = 0;
            pack.fillEdition(info);
            return info.packing.editionNumber;
        };

        api::MIRJob job;
        job.set("packing", "ccsds");
        job.set("grib-edition-conversion", true);

        // GRIB1 input: GRIB2, as ccsds needs, without the user asking
        std::unique_ptr<grib::Packing> pack(
            grib::Packing::build(*Combine(job, fields["grid_simple, edition=1"]).param));
        EXPECT_EQUAL(edition(*pack), 2L);

        // GRIB2 input: as the input's
        pack.reset(grib::Packing::build(*Combine(job, fields["grid_simple, edition=2"]).param));
        EXPECT_EQUAL(edition(*pack), 0L);

        // as requested, even if as the input's
        job.set("edition", 2);
        pack.reset(grib::Packing::build(*Combine(job, fields["grid_simple, edition=2"]).param));
        EXPECT_EQUAL(edition(*pack), 2L);
    }


    SECTION("grib-packing-always-set=true") {
        api::MIRJob job;
        job.set("grid", "1/1");
        job.set("grib-packing-always-set", true);

        for (const auto& field : fields) {
            Log::info() << "'" << field.first << "'" << std::endl;
            std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));

            bool same_packing = field.first == "grid_simple, edition=1" || field.first == "grid_simple, edition=2";
            check_packing_edition_bits(*pack, same_packing ? "" : "simple");
        }
    }


    SECTION("grib-packing-always-set=true, grib-packing-gridded=ccsds") {
        api::MIRJob job;
        job.set("grid", "1/1");
        job.set("grib-edition-conversion", true);
        job.set("grib-packing-always-set", true);
        job.set("grib-packing-gridded", "ccsds");

        for (const auto& field : fields) {
            Log::info() << "'" << field.first << "'" << std::endl;
            std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));
            bool same_packing = field.first == "grid_ccsds, edition=2";
            bool same_edition = field.first.back() == '2';
            check_packing_edition_bits(*pack, same_packing ? "" : "ccsds", same_edition ? 0 : 2);
        }
    }


    // PGEN-496
    SECTION("grid=?, packing=off, edition=off, accuracy=off, truncation=?") {
        api::MIRJob job;
        job.set("truncation", "none");  // (from RESOL=AV)

        for (const auto* grid : {"N80", "N160"}) {
            job.set("grid", grid);

            for (const auto& field : fields) {
                std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, field.second).param));

                bool field_spectral = field.first.substr(0, 8) == "spectral";
                check_packing_edition_bits(*pack, field_spectral ? "simple" : "");
            }
        }
    }


    SECTION("compatibility=adjust-spectral-packing") {
        // spectral simple packing, requested or as the input's, is encoded as complex; gridded packing is as requested
        param::SimpleParametrisation spectral_simple;
        spectral_simple.set(
            "input",
            "{artificialInput:constant,constant:0.,accuracy:16,truncation:1279,edition:1,packing:simple,"
            "spectral:true}");

        // the packing type encoded (fill), or 0 if the input's
        auto packing_type = [](const grib::Packing& pack) {
            grib_info info;
            pack.fill(nullptr, info);
            return info.packing.packing == CODES_UTIL_PACKING_USE_PROVIDED ? info.packing.packing_type : 0L;
        };

        api::MIRJob job;
        job.set("packing", "simple");

        // without the compatibility, as the input's
        std::unique_ptr<grib::Packing> pack(grib::Packing::build(*Combine(job, spectral_simple).param));
        check_packing_edition_bits(*pack);
        EXPECT_EQUAL(packing_type(*pack), 0L);

        job.set("compatibility", "adjust-spectral-packing");

        // spectral simple packing of the input, as complex
        pack.reset(grib::Packing::build(*Combine(job, spectral_simple).param));
        check_packing_edition_bits(*pack, "simple");
        EXPECT_EQUAL(packing_type(*pack), long(CODES_UTIL_PACKING_TYPE_SPECTRAL_COMPLEX));

        // spectral simple packing requested of other input, as complex
        pack.reset(grib::Packing::build(*Combine(job, fields["spectral_complex, edition=1"]).param));
        check_packing_edition_bits(*pack, "simple");
        EXPECT_EQUAL(packing_type(*pack), long(CODES_UTIL_PACKING_TYPE_SPECTRAL_COMPLEX));

        // gridded simple packing, not adjusted (as the input's)
        pack.reset(grib::Packing::build(*Combine(job, fields["grid_simple, edition=1"]).param));
        check_packing_edition_bits(*pack);
        EXPECT_EQUAL(packing_type(*pack), 0L);
    }
}


}  // namespace mir::tests::unit


int main(int argc, char** argv) {
    return eckit::testing::run_tests(argc, argv);
}
