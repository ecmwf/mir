// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "MIRInput.h"

#include <string>
#include <utility>

#include "eckit/exception/Exceptions.h"
#include "eckit/filesystem/PathName.h"

#include "mir/input/GribDataHandleInput.h"
#include "mir/input/GribFileInput.h"
#include "mir/input/GribMemoryInput.h"
#include "mir/input/GridSpecInput.h"
#include "mir/input/MultiDimensionalGribFileInput.h"
#include "mir/input/MultiDimensionalInput.h"
#include "mir/input/RawInput.h"
#include "mir/util/Exceptions.h"


namespace mir_bridge {


bool MIRInput::next() {
    return input_->next();
}


size_t MIRInput::dimensions() const {
    return input_->dimensions();
}


void MIRInput::append(std::unique_ptr<MIRInput> component) {
    ASSERT(component && component->input_);

    auto* multi = dynamic_cast<mir::input::MultiDimensionalInput*>(input_.get());
    if (multi == nullptr) {
        throw eckit::UserError("MIRInput::append requires an input built by from_components");
    }

    multi->append(component->input_.release());
    components_.push_back(std::move(component));
}


std::unique_ptr<MIRInput> MIRInput::from_data_handle(std::unique_ptr<eckit_bridge::DataHandleWrapper> handle) {
    ASSERT(handle);

    auto wrapper     = std::make_unique<MIRInput>();
    wrapper->handle_ = std::move(handle);
    wrapper->input_  = std::make_unique<mir::input::GribDataHandleInput>(wrapper->handle_->inner());
    return wrapper;
}


std::unique_ptr<MIRInput> MIRInput::from_grib_file(rust::Str path) {
    auto wrapper    = std::make_unique<MIRInput>();
    wrapper->input_ = std::make_unique<mir::input::GribFileInput>(eckit::PathName(std::string(path)));
    return wrapper;
}


std::unique_ptr<MIRInput> MIRInput::from_grib_memory(rust::Slice<const uint8_t> message) {
    auto wrapper      = std::make_unique<MIRInput>();
    wrapper->message_ = std::vector<unsigned char>(message.begin(), message.end());
    wrapper->input_ = std::make_unique<mir::input::GribMemoryInput>(wrapper->message_.data(), wrapper->message_.size());
    return wrapper;
}


std::unique_ptr<MIRInput> MIRInput::from_multi_dimensional_grib_file(rust::Str path, size_t dimensions, size_t skip) {
    auto wrapper    = std::make_unique<MIRInput>();
    wrapper->input_ = std::make_unique<mir::input::MultiDimensionalGribFileInput>(eckit::PathName(std::string(path)),
                                                                                  dimensions, skip);
    return wrapper;
}


std::unique_ptr<MIRInput> MIRInput::from_components() {
    auto wrapper    = std::make_unique<MIRInput>();
    wrapper->input_ = std::make_unique<mir::input::MultiDimensionalInput>();
    return wrapper;
}


std::unique_ptr<MIRInput> MIRInput::from_gridspec(rust::Str gridspec, bool gridded) {
    auto wrapper    = std::make_unique<MIRInput>();
    wrapper->input_ = std::make_unique<mir::input::GridSpecInput>(std::string(gridspec), gridded);
    return wrapper;
}


std::unique_ptr<MIRInput> MIRInput::from_raw(rust::Slice<const double> values, const Parametrisation& metadata) {
    auto wrapper     = std::make_unique<MIRInput>();
    wrapper->values_ = std::vector<double>(values.begin(), values.end());

    // Copied before the input is built: `RawInput`'s constructor reads
    // `dimensions` off the metadata it is handed.
    metadata.copyValuesTo(wrapper->metadata_);

    // `RawInput` takes the count per dimension, and reads that many values for
    // each one, so the slice has to hold them all.
    long dimensions = 1;
    wrapper->metadata_.get("dimensions", dimensions);
    if (dimensions < 1) {
        throw eckit::UserError("MIRInput::from_raw: dimensions must be at least 1, got " + std::to_string(dimensions));
    }
    const auto count = static_cast<size_t>(dimensions);
    if (wrapper->values_.size() % count != 0) {
        throw eckit::UserError("MIRInput::from_raw: " + std::to_string(wrapper->values_.size()) +
                               " values do not split into " + std::to_string(count) + " dimensions");
    }

    wrapper->input_ = std::make_unique<mir::input::RawInput>(wrapper->values_.data(), wrapper->values_.size() / count,
                                                             wrapper->metadata_);
    return wrapper;
}


}  // namespace mir_bridge
