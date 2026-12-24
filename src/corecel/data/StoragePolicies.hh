//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file corecel/data/StoragePolicies.hh
//---------------------------------------------------------------------------//
#pragma once

#include <type_traits>

#include "corecel/Macros.hh"
#include "corecel/Types.hh"

#include "Ldg.hh"

namespace celeritas
{
template<class R>
class ConstRefPolicy;

//---------------------------------------------------------------------------//
/*!
 * \page records Records: fixed-size items in a collection
 *
 * A \em record is a basic unit of the Celeritas data model: a small,
 * fixed-size, trivially copyable struct that describes \em one item (a
 * material, a grid, a volume, a transform). Records are the \c T in
 * <code>Collection<T, W, M></code>, and are referenced by an
 * <code>OpaqueId<Record></code> or <code>ItemId<Record></code>.
 *
 * \section records_rules Rules
 * - A record is plain data with public members and no virtual functions or
 *   owning pointers, so that it can be copied byte-for-byte to the device.
 * - It is independent of ownership and memory space: it never holds a
 *   \c Collection (that would be a collection group), only indices
 *   such as \c ItemRange and \c ItemMap into collections that are stored
 *   alongside it.
 * - Members are usually default-initialized to a null/invalid state, and a
 *   record often defines <code>explicit operator bool</code> to check that it
 *   has been assigned and is internally consistent.
 * - Derived ("computed") quantities may be stored in the record to avoid
 *   recalculating them on device.
 * - A record must not define an \c ldg overload (see \ref ldg ). Its
 *   \em members may (e.g., \c ItemRange ), and are loaded through \c ldg when
 *   the record is accessed through a \c ConstRefPolicy .
 * - A record is not an algorithm. Behavior belongs in a \c View or class
 *   templated on \c Ownership (see \ref storage_policies ), which wraps the
 *   record.
 *
 * Records are distinguished from the other data classes by size and
 * granularity. A \em data struct (\c FooParamsData , \c FooStateData ) is
 * templated on <code>Ownership, MemSpace</code> and aggregates many
 * collections, which hold records and other values; a \em scalars struct
 * holds problem-wide values. A \em record describes a single item within a
 * collection.
 *
 * \section records_survey Survey of records
 *
 * Flat records hold only values and IDs:
 * - \c celeritas::optical::WlsMaterialRecord : two real numbers, per material
 * - \c celeritas::UniformRealDistributionRecord ,
 *   \c celeritas::NormalDistributionRecord ,
 *   \c celeritas::UniformBoxDistributionRecord : parameters for a sampling
 *   distribution (\c IsotropicDistributionRecord is empty)
 * - \c celeritas::TransformRecord (ORANGE): a type-deleted transform, with an
 *   enumeration and an offset into a shared array of reals
 *
 * Records that reference variable-length data store an \c ItemRange or
 * \c ItemMap into a collection owned by the enclosing data struct:
 * - \c celeritas::MaterialRecord , \c celeritas::ElementRecord ,
 *   \c celeritas::IsotopeRecord : each has values calculated at setup, and
 *   materials and elements have an \c ItemRange of components
 * - \c celeritas::NonuniformGridRecord and \c celeritas::UniformGridRecord :
 *   ranges for the values and (optional) spline derivatives; the latter
 *   also nests a \c UniformGridData by value
 * - \c celeritas::VolumeRecord (geocel): a material plus ranges of parent
 *   and child volume instances
 * - \c celeritas::optical::SurfacePhysicsRecord : a range plus an \c ItemMap
 *   from local surface to physics surface
 * - ORANGE unit data: \c celeritas::LocalVolumeRecord ,
 *   \c celeritas::SurfacesRecord , \c celeritas::ConnectivityRecord ,
 *   \c celeritas::OrientedBoundingZoneRecord , and
 *   \c celeritas::detail::BvhTreeRecord
 *
 * Composite records nest other records by value or reference them by
 * \c ItemId :
 * - \c celeritas::XsGridRecord holds a lower and upper
 *   \c UniformGridRecord
 * - \c celeritas::ScintSpectrumRecord holds a range of
 *   \c ScintDistributionRecord , each of which points to an optional
 *   <code>ItemId<NonuniformGridRecord></code>
 * - \c celeritas::SimpleUnitRecord holds a \c SurfacesRecord and
 *   \c BvhTreeRecord by value and \c ItemMap s to other records;
 *   \c RectArrayRecord is its sibling for rectilinear arrays
 * - \c celeritas::TruncatedDistributionRecord is a template that nests an
 *   arbitrary distribution record
 *
 * Accessing records: \c Collection::operator[] returns a const reference.
 * A record that is composed of sub-records can be wrapped by a
 * \c ConstRefPolicy : see \ref storage_policies .
 *
 * \sa \ref collections
 */

//---------------------------------------------------------------------------//
/*!
 * \page storage_policies Storage policies: owning and referencing records
 *
 * A class that implements its algorithms once but must work both at setup time
 and
 * on device is templated on an \c Ownership and stores a \em record in a
 * policy chosen by \c RecordPolicy_t :
 * - \c Ownership::value uses \c OwningPolicy , which stores a copy of the
 *   record. The object is self-contained, copyable, and comparable, so it can
 *   be built on the host, put in a \c std::variant , and exported with
 *   \c record() .
 * - \c Ownership::const_reference uses \c ConstRefPolicy , which is a single
 *   pointer to a record in params data. Each member access is a cached read
 *   through \c ldg , so only the members that the algorithm needs are loaded.
 *
 * Both policies implement <code>get(&Record::member)</code> (a reference for
 * owning, a loaded value for reference) and are constructed from a record.
 * A record that is a composition of other records (a member that is itself a
 * record) is navigated, to any depth, with <code>sub(&Record::sub)</code> ,
 * which returns a policy for the sub-record that shares the same pointer. A
 runtime object can therefore
 * expose component views (a rotation and a translation of a transformation)
 * without storing more than one pointer.
 *
 * Members may have their own \c ldg overload (e.g., \c ItemRange ), which is
 * used when they are loaded. Records themselves must not define \c ldg .
 *
 * \par Demonstration: ORANGE transforms
 *
 * \note To be refactored: this demonstration describes the transform data
 * layout that is being introduced in a follow-on change, and will be rewritten
 * as a general guide once more than one class uses these policies.
 *
 * ORANGE transforms store a closed set of polymorphic objects for device use.
 * Each transform with data has a plain record templated on precision, such as
 * \c TranslationRecord<T> or \c TransformationRecord<T> . One class template
 * per transform implements the algorithms once, taking the \c Ownership as a
 * parameter. This is the canonical example of the pattern: the
 * \c DistributionInserter / \c DistributionVisitor pair in
 * \c corecel/random will eventually be converted to conform to it.
 *
 * -# \em Setup: construction code builds a \c VariantTransform , a
 *    \c std::variant of the owning types. These values can be composed,
 *    inverted, simplified, hashed, compared, and exported through
 *    \c record() . These host-only operations are available only to owning
 *    instantiations.
 * -# \em Insertion: a \c TransformInserter is a visitor of the variant that
 *    copies \c t.record() into the collection of records for that type, then
 *    appends the type and the index within that collection.
 * -# \em Storage: \c TransformParamsData holds the types, the indices, and
 *    one \c Collection of records per transform type. It is copied to the
 *    device along with the rest of the ORANGE params.
 * -# \em Runtime: a \c TransformVisitor switches on the type, constructs the
 *    \c Ownership::const_reference object from a \em reference to the record
 *    in global memory, and calls the functor:
 *    \code
       TransformVisitor visit_transform{params.transforms};
       auto new_pos = visit_transform(
           [&pos](auto&& t) { return t.transform_down(pos); },
           daughter.trans_id);
 *    \endcode
 *    The record is never copied, the object is a single pointer, and the
 *    functor's algorithm loads exactly the members it uses through \c ldg .
 */

//---------------------------------------------------------------------------//
/*!
 * Hold a copy of a record.
 *
 * This is the \c Ownership::value policy for classes that can either own
 * their data (e.g., at setup time, in a \c std::variant ) or reference a
 * record in params data (at runtime). The policy is constructed from a record
 * and implements <code>get(&Record::member)</code> to access a record member
 * by reference.
 *
 * An algorithm class stores the policy and uses nothing else from it:
 * \code
   template<class T, Ownership W>
   class Translation
   {
     public:
       using RecordT = TranslationRecord<T>;

       explicit Translation(RecordPolicy_t<W, RecordT> policy);

       Array<T, 3> transform_up(Array<T, 3> const& pos) const
       {
           return pos + this->translation();
       }

     private:
       RecordPolicy_t<W, RecordT> policy_;

       Array<T, 3> translation() const
       {
           return policy_.get(&RecordT::translation);
       }
   };
 * \endcode
 * With \c Ownership::value (setup, in a \c std::variant ) the policy owns a
 * copy of the record; with \c Ownership::const_reference (runtime) it is one
 * pointer into params data and \c translation() is a cached load.
 */
template<class R>
class OwningPolicy
{
  public:
    //! Copy the record
    explicit CELER_CONSTEXPR_FUNCTION OwningPolicy(R const& r) : rec_{r} {}

    //! Access a record member by reference
    template<class M>
    CELER_CONSTEXPR_FUNCTION M const& get(M R::* member) const
    {
        return rec_.*member;
    }

    //! Reference a sub-record without copying
    template<class M>
    CELER_CONSTEXPR_FUNCTION ConstRefPolicy<M> sub(M R::* member) const
    {
        return ConstRefPolicy<M>{&(rec_.*member)};
    }

    //! Access the whole record
    CELER_CONSTEXPR_FUNCTION R const& record() const { return rec_; }

  private:
    R rec_;
};

//---------------------------------------------------------------------------//
/*!
 * Reference a record in global memory.
 *
 * This is the \c Ownership::const_reference policy: the policy is a single
 * pointer, and each member access through \c get is a cached load via \c ldg .
 * The referenced record must outlive the policy. Use \c sub to reference a
 * composed record that is a member of this one without another pointer.
 */
template<class R>
class ConstRefPolicy
{
  public:
    //! Reference the record
    explicit CELER_CONSTEXPR_FUNCTION ConstRefPolicy(R const& r) : ptr_{&r} {}

    //! Reference a record by pointer (must not be null)
    explicit CELER_CONSTEXPR_FUNCTION ConstRefPolicy(R const* p) : ptr_{p} {}

    //! Load a record member by value
    template<class M>
    CELER_CONSTEXPR_FUNCTION M get(M R::* member) const
    {
        return ldg(*ptr_, member);
    }

    //! Reference a sub-record (shares the pointer)
    template<class M>
    CELER_CONSTEXPR_FUNCTION ConstRefPolicy<M> sub(M R::* member) const
    {
        return ConstRefPolicy<M>{&(ptr_->*member)};
    }

  private:
    R const* ptr_;
};

//---------------------------------------------------------------------------//
/*!
 * Select a record policy by ownership: value or const reference.
 */
template<Ownership W, class R>
struct RecordPolicy;

template<class R>
struct RecordPolicy<Ownership::value, R>
{
    using type = OwningPolicy<R>;
};

template<class R>
struct RecordPolicy<Ownership::const_reference, R>
{
    using type = ConstRefPolicy<R>;
};

template<Ownership W, class R>
using RecordPolicy_t = typename RecordPolicy<W, R>::type;

//---------------------------------------------------------------------------//
}  // namespace celeritas
