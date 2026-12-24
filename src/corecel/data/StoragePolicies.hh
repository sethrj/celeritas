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
 * \page storage_policies Storage policies: owning and referencing records
 *
 * A class that implements its math once but must work both at setup time and
 * on device is templated on an \c Ownership and stores a \em record in a
 * policy chosen by \c RecordPolicy_t :
 * - \c Ownership::value uses \c OwningPolicy , which stores a copy of the
 *   record. The object is self-contained, copyable, and comparable, so it can
 *   be built on the host, put in a \c std::variant , and exported with
 *   \c record() .
 * - \c Ownership::const_reference uses \c ConstRefPolicy , which is a single
 *   pointer to a record in params data. Each member access is a cached read
 *   through \c ldg , so only the members that the math needs are loaded.
 *
 * Both policies implement <code>get(&Record::member)</code> (a reference for
 * owning, a loaded value for reference) and are constructed from a record.
 * A record that is a composition of other records (a member that is itself a
 * record) can be navigated with <code>get(&Record::sub, &Sub::member)</code>
 * and <code>sub(&Record::sub)</code> , which returns a policy for the
 * sub-record that shares the same pointer. A runtime object can therefore
 * expose component views (a rotation and a translation of a transformation)
 * without storing more than one pointer.
 *
 * Members may have their own \c ldg overload (e.g., \c ItemRange ), which is
 * used when they are loaded. If the \em record type has an \c ldg overload,
 * \c Collection::operator[] returns a temporary rather than a reference, so
 * build the policy from a pointer such as <code>collection.data().get()</code>
 * instead.
 *
 * \par Demonstration: ORANGE transforms
 *
 * \note To be refactored: this demonstration describes the transform data
 * layout that is being introduced in a follow-on change, and will be rewritten
 * as a general guide once more than one class uses these policies.
 *
 * ORANGE transforms store a closed set of polymorphic objects for device use.
 * Each transform with data has a plain record templated on precision, such as
 * \c TranslationRecord<T> or \c TransformationRecord<T> (a rotation record
 * and a translation record). One class template per transform implements the
 * math once, taking the \c Ownership as a parameter. The pattern mirrors the
 * \c DistributionInserter / \c DistributionVisitor pair in
 * \c corecel/random .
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
 *    functor's math loads exactly the members it uses through \c ldg .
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

    //! Access a member of a member (e.g. a composed record) by reference
    template<class M, class N>
    CELER_CONSTEXPR_FUNCTION N const& get(M R::* member, N M::* inner) const
    {
        return (rec_.*member).*inner;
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
 * pointer, and each member access is a cached load via \c ldg . The
 * referenced record must outlive the policy.
 *
 * Construct from a pointer (e.g. \c Collection::data() ) rather than the
 * result of \c Collection::operator[] if the record type has its own \c ldg
 * overload: in that case the collection returns a temporary. Members (such as
 * \c ItemRange ) may always have their own \c ldg . Use \c sub to reference a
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

    //! Load a member of a member by value
    template<class M, class N>
    CELER_CONSTEXPR_FUNCTION N get(M R::* member, N M::* inner) const
    {
        return ldg(ptr_->*member, inner);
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
