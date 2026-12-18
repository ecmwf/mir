// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/input/RawInput.h"

#include <cmath>
#include <ostream>

#include "mir/data/MIRField.h"
#include "mir/repres/Representation.h"
#include "mir/util/Exceptions.h"
#include "mir/util/MissingValue.h"


namespace mir::input {


RawInput::RawInput(const double* const values, size_t count, const param::MIRParametrisation& metadata) :
    values_(values), count_(count), metadata_(metadata), dimensions_(1), calls_(0) {
    ASSERT_MSG(values != nullptr, "RawInput: values != nullptr");
    ASSERT_MSG(count > 0, "RawInput: count > 0");

    long dimensions = 1;
    metadata_.get("dimensions", dimensions);
    ASSERT(dimensions >= 1);

    dimensions_ = static_cast<size_t>(dimensions);
}


bool RawInput::next() {
    return calls_++ == 0;
}


size_t RawInput::dimensions() const {
    return dimensions_;
}


const param::MIRParametrisation& RawInput::parametrisation(size_t which) const {
    ASSERT(which == 0);

    return metadata_;
}


data::MIRField RawInput::field() const {
    double missingValue = 9999.;
    bool hasMissing     = metadata_.get("missing_value", missingValue);

    // TODO support parametrisation for dimensions > 1
    data::MIRField field(metadata_, hasMissing, missingValue);

    repres::RepresentationHandle repres(field.representation());
    auto n = repres->numberOfValues();
    ASSERT_VALUES_SIZE_EQ_ITERATOR_COUNT("RawInput", count_, n);

    // NaN values are missing values (compared by equality, never true for NaN): as a declared missing value, else as
    // a value absent from the values of all dimensions, from the default missing value (the lowest double) up
    auto nanMissingValue =
        hasMissing && !std::isnan(missingValue)
            ? missingValue
            : util::absent_value(values_, values_ + count_ * dimensions(), util::missing_value(metadata_));

    const auto* here = values_;
    for (size_t which = 0; which < dimensions(); ++which, here += count_) {
        MIRValuesVector values(here, here + count_);
        if (util::nan_to_missing(values, nanMissingValue)) {
            field.missingValue(nanMissingValue);
            field.hasMissing(true);
        }

        repres->reorderToCanonical(values);

        field.update(values, which);
    }

    return field;
}


bool RawInput::sameAs(const MIRInput& other) const {
    if (const auto* o = dynamic_cast<const RawInput*>(&other); o != nullptr) {
        if (const auto* metadata = dynamic_cast<const param::SimpleParametrisation*>(&metadata_); metadata != nullptr) {
            return metadata->matchAll(o->metadata_);
        }
    }

    return false;
}


void RawInput::print(std::ostream& out) const {
    out << "RawInput[&values=" << values_ << ",count=" << count_ << ",metadata=" << metadata_ << "]";
}


}  // namespace mir::input
