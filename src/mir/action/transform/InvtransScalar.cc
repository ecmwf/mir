// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/action/transform/InvtransScalar.h"

#include <ostream>
#include <vector>

#include "eckit/log/JSON.h"

#include "mir/data/MIRField.h"
#include "mir/repres/sh/SphericalHarmonics.h"
#include "mir/util/Exceptions.h"
#include "mir/util/Log.h"
#include "mir/util/Trace.h"
#include "mir/util/Types.h"


namespace mir::action::transform {


void InvtransScalar::json(eckit::JSON& j) const {
    j << "invtrans" << "scalar";
}


void InvtransScalar::print(std::ostream& out) const {
    out << "invtrans=<scalar>";
}


void InvtransScalar::sh2grid(data::MIRField& field, const ShToGridded::atlas_trans_t& trans,
                             const param::MIRParametrisation& /*unused*/) const {
    trace::Timer mainTimer("InvtransScalar::sh2grid");


    // set invtrans options
    atlas::util::Config config;
    config.set(atlas::option::global());

    size_t F = field.dimensions();
    ASSERT(F > 0);

    auto Ngp = size_t(trans.grid().size());
    ASSERT(Ngp > 0);


    // fields held separately, one pointer each: the spectra are read in place, the results written into their vectors
    std::vector<MIRValuesVector> output(F, MIRValuesVector(Ngp));
    std::vector<const double*> spectra(F);
    std::vector<double*> gp(F);
    for (size_t f = 0; f < F; ++f) {
        // (the transform is given no sizes: it reads a spectrum of its truncation from each pointer)
        repres::sh::SphericalHarmonics::check_spectra_size(field.values(f), size_t(trans.truncation()));

        spectra[f] = field.values(f).data();
        gp[f]      = output[f].data();
    }


    // inverse transform
    {
        trace::Timer timer("InvtransScalar: invtrans");
        trans.invtrans(int(F), spectra.data(), gp.data(), config);
    }


    for (size_t f = 0; f < F; ++f) {
        field.update(output[f], f);
    }
}


}  // namespace mir::action::transform
