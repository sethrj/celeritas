//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file corecel/data/StoragePolicies.test.cc
//---------------------------------------------------------------------------//
#include "corecel/data/StoragePolicies.hh"

#include "corecel/data/Collection.hh"
#include "corecel/data/CollectionBuilder.hh"

#include "celeritas_test.hh"

namespace celeritas
{
namespace test
{
//---------------------------------------------------------------------------//
namespace
{
struct Inner
{
    int a{0};
    int b{0};
};

//! Composed record with its own ldg overload
struct Outer
{
    Inner inner;
    double value{0};

    CELER_CONSTEXPR_FUNCTION friend Outer ldg(Outer const* o) noexcept
    {
        return *o;
    }
};
}  // namespace

//---------------------------------------------------------------------------//
TEST(StoragePoliciesTest, composed_with_ldg)
{
    Collection<Outer, Ownership::value, MemSpace::host> items;
    auto builder = CollectionBuilder{&items};
    builder.push_back(Outer{{1, 2}, 3.0});
    auto id = builder.push_back(Outer{{4, 5}, 6.0});

    Collection<Outer, Ownership::const_reference, MemSpace::host> cref;
    cref = items;

    // Collection returns a temporary for records with ldg: use the pointer
    Outer const* ptr = cref.data().get() + id.get();
    ConstRefPolicy<Outer> policy{ptr};
    EXPECT_EQ(6.0, policy.get(&Outer::value));
    EXPECT_EQ(5, policy.get(&Outer::inner, &Inner::b));

    // Sub-record shares the pointer
    auto inner = policy.sub(&Outer::inner);
    EXPECT_EQ(4, inner.get(&Inner::a));
    static_assert(sizeof(inner) == sizeof(void*));

    OwningPolicy<Outer> owner{*ptr};
    EXPECT_EQ(5, owner.get(&Outer::inner, &Inner::b));
    EXPECT_EQ(4, owner.sub(&Outer::inner).get(&Inner::a));
}

//---------------------------------------------------------------------------//
}  // namespace test
}  // namespace celeritas
