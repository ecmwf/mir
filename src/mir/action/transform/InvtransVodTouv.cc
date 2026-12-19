// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/action/transform/InvtransVodTouv.h"

#include <ostream>
#include <vector>

#include "eckit/log/JSON.h"

#include "mir/data/MIRField.h"
#include "mir/repres/sh/SphericalHarmonics.h"
#include "mir/util/Exceptions.h"
#include "mir/util/Log.h"
#include "mir/util/Trace.h"
#include "mir/util/Types.h"
#include "mir/util/Wind.h"


namespace mir::action::transform {


void InvtransVodTouv::json(eckit::JSON& j) const {
    j << "invtrans" << "vod2uv";
}


void InvtransVodTouv::print(std::ostream& out) const {
    out << "invtrans=<vod2uv>";
}


void InvtransVodTouv::sh2grid(data::MIRField& field, const ShToGridded::atlas_trans_t& trans,
                              const param::MIRParametrisation& parametrisation) const {
    trace::Timer mainTimer("InvtransVodTouv::sh2grid");


    // set invtrans options
    atlas::util::Config config;
    config.set(atlas::option::global());

    ASSERT(0 < field.dimensions() && field.dimensions() % 2 == 0);
    size_t F = field.dimensions() / 2;

    auto Ngp = size_t(trans.grid().size());
    ASSERT(Ngp > 0);


    // fields held separately, one pointer each: vo/d alternate in the input; the output is u of each pair, then v of
    // each pair, written into their vectors (saved in alternate order)
    std::vector<MIRValuesVector> output(2 * F, MIRValuesVector(Ngp));
    std::vector<const double*> vo(F);
    std::vector<const double*> d(F);
    std::vector<double*> gp(2 * F);
    for (size_t f = 0; f < F; ++f) {
        // (the transform is given no sizes: it reads a spectrum of its truncation from each pointer)
        repres::sh::SphericalHarmonics::check_spectra_size(field.values(2 * f + 0), size_t(trans.truncation()));
        repres::sh::SphericalHarmonics::check_spectra_size(field.values(2 * f + 1), size_t(trans.truncation()));

        vo[f]     = field.values(2 * f + 0).data();
        d[f]      = field.values(2 * f + 1).data();
        gp[f]     = output[2 * f + 0].data();
        gp[F + f] = output[2 * f + 1].data();
    }


    // inverse transform
    {
        trace::Timer timer("InvtransVodTouv: invtrans");
        trans.invtrans(0, nullptr, int(F), vo.data(), d.data(), gp.data(), config);
    }


    long id_u = 0;
    long id_v = 0;
    util::Wind::paramIds(parametrisation, id_u, id_v);

    for (size_t which = 0; which < 2 * F; ++which) {
        field.update(output[which], which);
        field.metadata(which, "paramId", which % 2 == 0 ? id_u : id_v);
    }
}


}  // namespace mir::action::transform
