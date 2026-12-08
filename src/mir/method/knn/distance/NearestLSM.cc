// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#include "mir/method/knn/distance/NearestLSM.h"

#include <sstream>

#include "eckit/log/JSON.h"
#include "eckit/utils/MD5.h"

#include "mir/lsm/LandSeaMasks.h"
#include "mir/method/knn/distance/DistanceWeightingWithLSM.h"
#include "mir/util/Exceptions.h"


namespace mir::method::knn::distance {


NearestLSM::NearestLSM(const param::MIRParametrisation& parametrisation, const lsm::LandSeaMasks& landSeaMasks) :
    DistanceWeightingWithLSM(parametrisation), imask_(landSeaMasks.inputMask()), omask_(landSeaMasks.outputMask()) {
    ASSERT(!imask_.empty());
    ASSERT(!omask_.empty());
}


void NearestLSM::operator()(size_t ip, const PointXYZ& /*unused*/, const eckit::geo::Search::Neighbours& neighbours,
                            std::vector<WeightMatrix::Triplet>& triplets) const {

    ASSERT(!neighbours.empty());
    ASSERT(ip < omask_.size());

    // choose closest neighbour point with the same output mask value
    size_t jp          = 0;
    bool foundSameType = false;

    for (const auto& p : neighbours) {
        jp = p.index;
        ASSERT(jp < imask_.size());

        if (omask_[ip] == imask_[jp]) {
            foundSameType = true;
            break;
        }
    }

    if (!foundSameType) {
        jp = neighbours.front().index;
    }

    triplets.assign(1, {ip, jp, 1.});
}


bool NearestLSM::sameAs(const DistanceWeighting& other) const {
    const auto* o = dynamic_cast<const NearestLSM*>(&other);
    return (o != nullptr);
}


void NearestLSM::json(eckit::JSON& j) const {
    j << type() << "nearest-lsm";
}


void NearestLSM::print(std::ostream& out) const {
    out << "NearestLSM[]";
}


void NearestLSM::hash(eckit::MD5& h) const {
    std::ostringstream s;
    s << *this;
    h.add(s.str());
}


static const DistanceWeightingWithLSMBuilder<NearestLSM> __distance1("nearest-lsm");
static const DistanceWeightingWithLSMBuilder<NearestLSM> __distance2("nearest-lsm-with-lowest-index");


}  // namespace mir::method::knn::distance
