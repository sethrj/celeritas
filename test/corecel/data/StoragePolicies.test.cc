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

//! Composed record
struct Outer
{
    Inner inner;
    double value{0};
};
}  // namespace

//---------------------------------------------------------------------------//
TEST(StoragePoliciesTest, composed)
{
    Collection<Outer, Ownership::value, MemSpace::host> items;
    auto builder = CollectionBuilder{&items};
    builder.push_back(Outer{{1, 2}, 3.0});
    auto id = builder.push_back(Outer{{4, 5}, 6.0});

    Collection<Outer, Ownership::const_reference, MemSpace::host> cref;
    cref = items;

    // Construct from a reference or a pointer
    ConstRefPolicy<Outer> policy{cref[id]};
    ConstRefPolicy<Outer> from_ptr{cref.data().get() + id.get()};
    EXPECT_EQ(6.0, policy.get(&Outer::value));
    EXPECT_EQ(6.0, from_ptr.get(&Outer::value));

    // Sub-record shares the pointer
    auto inner = policy.sub(&Outer::inner);
    EXPECT_EQ(4, inner.get(&Inner::a));
    static_assert(sizeof(inner) == sizeof(void*));

    EXPECT_EQ(5, inner.get(&Inner::b));

    OwningPolicy<Outer> owner{cref[id]};
    EXPECT_EQ(6.0, owner.get(&Outer::value));
    EXPECT_EQ(5, owner.sub(&Outer::inner).get(&Inner::b));
    EXPECT_EQ(4, owner.sub(&Outer::inner).get(&Inner::a));
}

//---------------------------------------------------------------------------//
}  // namespace test
}  // namespace celeritas
