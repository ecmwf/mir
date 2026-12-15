// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/grib/Packing.h"

#include <memory>
#include <ostream>

#include "eckit/log/JSON.h"

#include "mir/grib/Config.h"
#include "mir/output/GribOutput.h"
#include "mir/param/MIRParametrisation.h"
#include "mir/repres/Representation.h"
#include "mir/util/Exceptions.h"
#include "mir/util/Grib.h"
#include "mir/util/Log.h"


namespace mir::grib {


void check(bool ok, const std::string& message) {
    if (!ok) {
        Log::error() << message << std::endl;
        throw exception::UserError(message);
    }
};


void set_packing_type(grib_handle* h, const std::string& type) {
    auto len = type.length();
    GRIB_CALL(codes_set_string(h, "packingType", type.c_str(), &len));
}


Packing::Packing(const std::string& name, const param::MIRParametrisation& param) :
    bitsPerValue_(0),
    precision_(0),
    definePrecision_(false),
    compatibility_(param),
    gridded_(param.userParametrisation().has("grid") || param.fieldParametrisation().has("gridded")) {
    const auto& user  = param.userParametrisation();
    const auto& field = param.fieldParametrisation();

    ASSERT(!name.empty());
    packing_ = name;
    std::string packing;

    definePacking_ = !field.get("packing", packing) || packing_ != packing || gridded_ != field.has("gridded");
    defineBitsPerValueBeforePacking_ = definePacking_ && packing == "ieee";

    field.get("accuracy", inputBitsPerValue_);

    defineBitsPerValue_ = false;
    if (defineBitsPerValueBeforePacking_) {
        ASSERT(param.get("accuracy", bitsPerValue_));
        defineBitsPerValue_ = true;
    }
    else if (user.get("accuracy", bitsPerValue_)) {
        long accuracy       = 0;
        defineBitsPerValue_ = !field.get("accuracy", accuracy) || bitsPerValue_ != accuracy;
    }

    long edition = 0;
    param.get("edition", edition_ = field.get("edition", edition) ? 0 : 2);

    defineEdition_ = edition_ > 0 && edition_ != edition;
    user_edition_  = user.has("edition");
}


bool Packing::sameAs(const Packing* other) const {
    if (definePacking_ != other->definePacking_ || defineBitsPerValue_ != other->defineBitsPerValue_ ||
        defineEdition_ != other->defineEdition_ || definePrecision_ != other->definePrecision_) {
        return false;
    }

    bool samePacking   = !definePacking_ || packing_ == other->packing_;
    bool sameAccuracy  = !defineBitsPerValue_ || bitsPerValue_ == other->bitsPerValue_;
    bool sameEdition   = !defineEdition_ || edition_ == other->edition_;
    bool sameprecision = !definePrecision_ || precision_ == other->precision_;

    return samePacking && sameAccuracy && sameEdition && sameprecision;
}


bool Packing::printParametrisation(std::ostream& out) const {
    std::string sep;

    if (definePacking_) {
        out << sep << "packing=" << packing_;
        sep = ",";
    }

    if (defineEdition_) {
        out << sep << "edition=" << edition_;
        sep = ",";
    }

    if (defineBitsPerValue_) {
        out << sep << "accuracy=" << bitsPerValue_;
        sep = ",";
    }

    if (definePrecision_) {
        out << sep << "precision=" << precision_;
        sep = ",";
    }

    return !sep.empty();
}


void Packing::fillEdition(grib_info& info) const {
    // the edition, if requested (even if as the input's) or of the packing (e.g. ccsds, GRIB2 only), so the
    // representation fills the keys of the edition encoded
    if ((user_edition_ || defineEdition_) && edition_ != 0) {
        info.packing.editionNumber = edition_;
    }
}


void Packing::json(eckit::JSON& j) const {
    if (definePacking_) {
        j << "packing" << packing_;
    }

    if (defineEdition_) {
        j << "edition" << edition_;
    }

    if (defineBitsPerValue_) {
        j << "accuracy" << bitsPerValue_;
    }

    if (definePrecision_) {
        j << "precision" << precision_;
    }
}


bool Packing::empty() const {
    return !definePacking_ && !defineBitsPerValue_ && !defineEdition_ && !definePrecision_;
}


void Packing::fill(grib_info& info, long pack) const {
    info.packing.packing  = CODES_UTIL_PACKING_SAME_AS_INPUT;
    info.packing.accuracy = CODES_UTIL_ACCURACY_SAME_BITS_PER_VALUES_AS_INPUT;
    // (Representation can set edition, so it isn't reset)

    if (definePacking_) {
        info.packing.packing      = CODES_UTIL_PACKING_USE_PROVIDED;
        info.packing.packing_type = compatibility_.packing_type(pack);
    }

    if (defineBitsPerValue_ && !definePrecision_) {
        info.packing.accuracy     = CODES_UTIL_ACCURACY_USE_PROVIDED_BITS_PER_VALUES;
        info.packing.bitsPerValue = bitsPerValue_;
    }

    if (defineEdition_) {
        info.packing.editionNumber = edition_;
    }

    if (definePrecision_) {
        info.extra_set("precision", precision_);
    }
}


void Packing::setEdition(grib_handle* h) const {
    if (defineEdition_) {
        GRIB_CALL(codes_set_long(h, "edition", edition_));
    }
}


void Packing::set(grib_handle* h, const std::string& type, const MIRValuesVector& values, bool missing) const {
    // Note: order is important, it is not applicable to all packing's.

    // the packing type encoded, as requested or the message's
    auto encoded = type;
    if (!definePacking_) {
        char buffer[64];
        size_t len = sizeof(buffer);
        encoded    = codes_get_string(h, "packingType", buffer, &len) == CODES_SUCCESS ? buffer : "";
    }

    // compressing packings encode the values as simply packed, so they are set before (as ecCodes needs)
    const auto compressing = encoded == "grid_ccsds" || encoded == "grid_jpeg";

    setEdition(h);

    // setBitsPerValue repacks the values, so the message stays consistent when its packing type changes next
    if (defineBitsPerValueBeforePacking_) {
        GRIB_CALL(codes_set_long(h, "setBitsPerValue", bitsPerValue_));
    }

    if (compressing) {
        set_packing_type(h, "grid_simple");
    }
    else if (definePacking_) {
        set_packing_type(h, compatibility_.packing_type(type));
    }

    // the bitmap after repacking (above), which would decode one of the previous geometry, and before the accuracy,
    // which setting the bitmap resets
    GRIB_CALL(codes_set_long(h, "bitmapPresent", missing ? 1L : 0L));

    if (definePrecision_) {
        GRIB_CALL(codes_set_long(h, "precision", precision_));
    }
    else if (defineBitsPerValue_) {
        GRIB_CALL(codes_set_long(h, "bitsPerValue", bitsPerValue_));
    }
    else if (inputBitsPerValue_ > 0 && encoded != "grid_ieee" && encoded != "spectral_ieee") {
        // the accuracy as the input's, kept explicitly (as the legacy path does): setting the geometry can change it
        GRIB_CALL(codes_set_long(h, "bitsPerValue", inputBitsPerValue_));
    }

    GRIB_CALL(codes_set_double_array(h, "values", values.data(), values.size()));

    if (compressing) {
        set_packing_type(h, encoded);
    }
}


namespace packing {


struct ArchivedValue : Packing {
    ArchivedValue(const std::string& name, const param::MIRParametrisation& param) : Packing(name, param) {
        ASSERT(!definePacking_);
    }

    void fill(const repres::Representation*, grib_info& info) const override {
        Packing::fill(info, CODES_UTIL_PACKING_SAME_AS_INPUT);
    }

    void set(const repres::Representation*, grib_handle* handle, const MIRValuesVector& values,
             bool missing) const override {
        Packing::set(handle, "", values, missing);
    }
};


struct CCSDS : Packing {
    CCSDS(const std::string& name, const param::MIRParametrisation& param) : Packing(name, param) {
        edition_       = 2;
        long edition   = 0;
        defineEdition_ = !param.fieldParametrisation().get("edition", edition) || edition_ != edition;
    }

    void fill(const repres::Representation*, grib_info& info) const override {
        Packing::fill(info, CODES_UTIL_PACKING_TYPE_CCSDS);
    }

    void set(const repres::Representation*, grib_handle* handle, const MIRValuesVector& values,
             bool missing) const override {
        Packing::set(handle, "grid_ccsds", values, missing);
    }
};


struct Complex : Packing {
    using Packing::Packing;

    void fill(const repres::Representation*, grib_info& info) const override {
        Packing::fill(info, CODES_UTIL_PACKING_TYPE_SPECTRAL_COMPLEX);
    }

    void set(const repres::Representation*, grib_handle* handle, const MIRValuesVector& values,
             bool missing) const override {
        Packing::set(handle, "spectral_complex", values, missing);
    }
};


struct IEEE : Packing {
    IEEE(const std::string& name, const param::MIRParametrisation& param) : Packing(name, param) {
        constexpr long L32  = 32;
        constexpr long L64  = 64;
        constexpr long L128 = 128;

        // Accuracy set by user, otherwise by field (rounded up to a supported precision)
        long bits = L32;
        param.fieldParametrisation().get("accuracy", bits);

        if (!param.userParametrisation().get("accuracy", bitsPerValue_)) {
            bitsPerValue_ = bits <= L32 ? L32 : bits <= L64 ? L64 : L128;
        }

        definePrecision_ = bitsPerValue_ != bits || definePacking_ || !param.fieldParametrisation().has("accuracy");
        precision_       = bitsPerValue_ == L32 ? 1 : bitsPerValue_ == L64 ? 2 : bitsPerValue_ == L128 ? 3 : 0;

        if (precision_ == 0) {
            std::string msg = "packing=ieee: only supports accuracy=32, 64 and 128";
            Log::error() << msg << std::endl;
            throw exception::UserError(msg);
        }
    }

    void fill(const repres::Representation*, grib_info& info) const override {
        Packing::fill(info, CODES_UTIL_PACKING_TYPE_IEEE);
    }

    void set(const repres::Representation*, grib_handle* handle, const MIRValuesVector& values,
             bool missing) const override {
        Packing::set(handle, gridded() ? "grid_ieee" : "spectral_ieee", values, missing);
    }
};


struct Simple : Packing {
    Simple(const std::string& name, const param::MIRParametrisation& param) : Packing(name, param) {
        if (!gridded()) {
            Log::warning() << "packing=simple: only supports gridded data" << std::endl;

            // a compatibility adjusting spectral simple packing applies to input packed so too
            if (compatibility_.packing_type("spectral_simple") != "spectral_simple") {
                definePacking_ = true;
            }
        }
    }

    void fill(const repres::Representation*, grib_info& info) const override {
        Packing::fill(info, gridded() ? CODES_UTIL_PACKING_TYPE_GRID_SIMPLE : CODES_UTIL_PACKING_TYPE_SPECTRAL_SIMPLE);
    }

    void set(const repres::Representation*, grib_handle* handle, const MIRValuesVector& values,
             bool missing) const override {
        Packing::set(handle, gridded() ? "grid_simple" : "spectral_simple", values, missing);
    }
};


struct SecondOrder : Packing {
    SecondOrder(const std::string& name, const param::MIRParametrisation& param) :
        Packing(name, param), simple_(name, param) {}

    Simple simple_;

    static bool check(const repres::Representation* repres) {
        ASSERT(repres != nullptr);

        auto n = repres->numberOfPoints();
        if (n < 4) {
            Log::warning() << "packing=second-order: does not support less than 4 values, using packing=simple"
                           << std::endl;
            return false;
        }
        return true;
    }

    void fill(const repres::Representation* repres, grib_info& info) const override {
        if (!check(repres)) {
            simple_.fill(repres, info);
            return;
        }

        Packing::fill(info, CODES_UTIL_PACKING_TYPE_GRID_SECOND_ORDER);
    }

    void set(const repres::Representation* repres, grib_handle* handle, const MIRValuesVector& values,
             bool missing) const override {
        simple_.set(repres, handle, values, missing);
        if (!check(repres)) {
            return;
        }

        // from simple packing, unless constant (as codes_grib_util_set_spec), GRIB2 packing the values anew
        if (long constant = 0; codes_get_long(handle, "isConstant", &constant) == CODES_SUCCESS && constant != 0) {
            return;
        }

        set_packing_type(handle, "grid_second_order");

        if (long edition = 0; codes_get_long(handle, "edition", &edition) == CODES_SUCCESS && edition == 2) {
            GRIB_CALL(codes_set_double_array(handle, "values", values.data(), values.size()));
        }
    }
};


}  // namespace packing


Packing* Packing::build(const param::MIRParametrisation& param) {
    const auto& user  = param.userParametrisation();
    const auto& field = param.fieldParametrisation();


    // Defaults
    long edition = 2;
    param.get("edition", edition);

    std::unique_ptr<param::MIRParametrisation> grib_config(output::GribOutput::make_parametrised_config(param));
    ASSERT(grib_config);

    // Check edition conversion
    bool edition_conversion = false;
    grib_config->get("grib-edition-conversion", edition_conversion);

    if (!edition_conversion && !user.has("edition")) {
        long field_edition = 0;
        field.get("edition", field_edition);
        check(field_edition == 0 || field_edition == edition, "GRIB edition conversion is disabled)");
    }


    // Packing
    std::string packing_spectral = "complex";
    std::string packing_gridded  = "ccsds";
    bool packing_always_set      = false;
    grib_config->get("grib-packing-gridded", packing_gridded);
    grib_config->get("grib-packing-spectral", packing_spectral);
    grib_config->get("grib-packing-always-set", packing_always_set);

    ASSERT(field.has("spectral") != field.has("gridded"));
    auto gridded = user.has("grid") || (field.has("gridded"));
    auto packing = packing_always_set                          ? (gridded ? packing_gridded : packing_spectral)
                   : field.has("spectral") && user.has("grid") ? packing_gridded
                                                               : "av";
    user.get("packing", packing);


    // Aliasing
    auto av = packing == "av" || packing == "archived-value";
    if (av) {
        packing = field.has("spectral") ? packing_spectral : packing_gridded;
        field.get("packing", packing);
    }
    else if (packing == "co") {
        packing = "complex";
    }
    else if (packing == "so") {
        packing = "second-order";
    }


    // Instantiate packing method
    if (packing == "ccsds") {
        check(edition_conversion || edition == 2, "GRIB packing=ccsds requires edition conversion (disabled)");
        check(gridded, "GRIB packing=ccsds requires gridded data");
        return new packing::CCSDS(packing, param);
    }

    if (packing == "complex") {
        check(!gridded, "GRIB packing=complex requires spectral data");
        return new packing::Complex(packing, param);
    }

    if (packing == "ieee") {
        return new packing::IEEE(packing, param);
    }

    if (packing.compare(0, 12, "second-order") == 0) {
        check(gridded, "GRIB packing=second-order requires gridded data");
        return new packing::SecondOrder(packing, param);
    }

    if (packing.compare(0, 6, "simple") == 0) {
        return new packing::Simple(packing, param);
    }

    if (av) {
        return new packing::ArchivedValue(packing, param);
    }


    list(Log::error() << "Packing: unknown packing '" << packing << "', choices are: ");
    throw exception::UserError("Packing: unknown packing '" + packing + "'");
}


void Packing::list(std::ostream& out) {
    out << "archived-value, av, ccsds, co, complex, ieee, second-order, simple, so" << std::endl;
}


}  // namespace mir::grib
