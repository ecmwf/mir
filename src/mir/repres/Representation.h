// SPDX-FileCopyrightText: 1996- European Centre for Medium-Range Weather Forecasts (ECMWF)
// SPDX-License-Identifier: Apache-2.0


#pragma once

#include <iosfwd>
#include <memory>
#include <string>
#include <vector>

#include "eckit/memory/Counted.h"

#include "mir/util/IndexMapping.h"
#include "mir/util/Mutex.h"
#include "mir/util/Types.h"


struct grib_info;

namespace atlas {
class Grid;
}

namespace eckit {
class JSON;
namespace geo {
class Grid;
}
namespace spec {
class Custom;
class Spec;
}  // namespace spec
}  // namespace eckit

namespace mir {

namespace param {
class MIRParametrisation;
}


namespace util {
class BoundingBox;
class Domain;
class GridBox;
class MeshGeneratorParameters;
}  // namespace util

namespace api {
class MIRJob;
}

namespace data {
class MIRField;
}

}  // namespace mir


namespace mir::repres {


class Representation : public eckit::Counted {
public:
    // -- Types

    using CustomSpec = eckit::spec::Custom;
    using Spec       = eckit::spec::Spec;

    // -- Exceptions
    // None

    // -- Constructors

    Representation();

    Representation(const Representation&) = delete;
    Representation(Representation&&)      = delete;

    // -- Convertors
    // None

    // -- Operators

    void operator=(const Representation&) = delete;
    void operator=(Representation&&)      = delete;

    // -- Methods

    void fillJob(api::MIRJob&) const;

    /// The grid (eckit::geo), by default built from fillSpec
    /// @note fillSpec (of this or a derived class) must not use grid() or spec(), as the build would re-enter itself
    virtual const eckit::geo::Grid& grid() const;

    /// The grid of the values as held, in the default order if reordered to it (see reorderToCanonical)
    const eckit::geo::Grid& canonicalGrid() const;

    /// The canonical grid in its own frame, the points as before a rotation (if any)
    const eckit::geo::Grid& canonicalGridUnrotated() const;

    const Spec& spec() const;

    virtual const std::string& uniqueName() const;
    virtual bool sameAs(const Representation&) const;

    virtual void validate(const MIRValuesVector&) const;

    virtual void fillGrib(grib_info&) const;
    virtual void fillSpec(CustomSpec&) const;
    virtual void fillMeshGen(util::MeshGeneratorParameters&) const;

    // Return a cropped version
    virtual std::string intersectionOnCrop() const;
    virtual const Representation* croppedRepresentation(const util::BoundingBox&) const;
    virtual util::BoundingBox extendBoundingBox(const util::BoundingBox&) const;
    virtual bool crop(util::BoundingBox&, util::IndexMapping&) const;

    virtual size_t frame(MIRValuesVector&, size_t size, double missingValue) const;

    virtual const Representation* globalise(data::MIRField&) const;

    virtual size_t numberOfPoints() const;
    virtual size_t numberOfValues() const;
    virtual bool getLongestElementDiagonal(double&) const;

    virtual const Representation* truncate(size_t truncation, const MIRValuesVector&, MIRValuesVector&) const;

    virtual atlas::Grid atlasGrid() const;

    // Domain operations
    virtual util::Domain domain() const;
    virtual util::Domain geographicDomain() const;
    virtual const std::string& order() const;
    virtual const util::BoundingBox& boundingBox() const;
    virtual bool isGlobal() const;
    virtual bool isPeriodicWestEast() const;
    virtual bool includesNorthPole() const;
    virtual bool includesSouthPole() const;

    virtual size_t truncation() const;

    virtual void comparison(std::string&) const;

    virtual void reorderToCanonical(MIRValuesVector&) const;
    virtual void reorderFromCanonical(MIRValuesVector&) const;

    virtual std::vector<util::GridBox> gridBoxes() const;

    virtual std::string factory() const;  // Return factory name

    // -- Overridden methods
    // None

    // -- Class members
    // None

    // -- Class methods
    // None

protected:
    // -- Destructor

    ~Representation() override;

    // -- Members
    // None

    // -- Methods

    virtual void json(eckit::JSON&) const;
    virtual void print(std::ostream&) const = 0;
    virtual void makeName(std::ostream&) const;

    /// If the values are held in the default order (eckit::geo::order::Scan::order_default), whatever the grid's
    virtual bool valuesInDefaultOrder() const;

    // -- Overridden methods
    // None

    // -- Class members

    mutable std::string uniqueName_;

    // -- Class methods
    // None

private:
    // -- Members

    mutable std::unique_ptr<const eckit::geo::Grid> grid_;
    mutable std::unique_ptr<const eckit::geo::Grid> canonicalGridOwned_;
    mutable std::unique_ptr<const eckit::geo::Grid> canonicalGridUnrotatedOwned_;
    mutable const eckit::geo::Grid* canonicalGrid_          = nullptr;
    mutable const eckit::geo::Grid* canonicalGridUnrotated_ = nullptr;
    mutable util::recursive_mutex gridMutex_;

    // -- Methods
    // None

    // -- Overridden methods
    // None

    // -- Class members
    // None

    // -- Class methods
    // None

    // -- Friends

    friend std::ostream& operator<<(std::ostream& s, const Representation& p) {
        p.print(s);
        return s;
    }

    friend eckit::JSON& operator<<(eckit::JSON& s, const Representation& p) {
        p.json(s);
        return s;
    }
};


class RepresentationHandle {
    const Representation* representation_;

public:
    RepresentationHandle(const Representation*);
    explicit RepresentationHandle(const RepresentationHandle&);
    ~RepresentationHandle();
    const Representation* operator->() const { return representation_; }
    operator const Representation*() const { return representation_; }
    operator bool() const { return representation_ != nullptr; }

private:
    RepresentationHandle& operator=(const RepresentationHandle&) = delete;
};


class RepresentationFactory {
    std::string name_;
    virtual Representation* make(const param::MIRParametrisation&) = 0;

protected:
    explicit RepresentationFactory(const std::string&);
    virtual ~RepresentationFactory();

public:
    RepresentationFactory(const RepresentationFactory&)            = delete;
    RepresentationFactory(RepresentationFactory&&)                 = delete;
    RepresentationFactory& operator=(const RepresentationFactory&) = delete;
    RepresentationFactory& operator=(RepresentationFactory&&)      = delete;

    // This is 'const' as the representation uses reference counting
    // Represention should always be immutable
    static const Representation* build(const param::MIRParametrisation&);
    static void list(std::ostream&);
};


template <class T>
class RepresentationBuilder : public RepresentationFactory {
    Representation* make(const param::MIRParametrisation& param) override { return new T(param); }

public:
    explicit RepresentationBuilder(const std::string& name) : RepresentationFactory(name) {}
};


}  // namespace mir::repres
