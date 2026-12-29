//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file corecel/math/detail/Complex.hh
//! \brief Device-compatible complex number used by math solvers
//! \sa corecel/math/QuarticSolver.test.cc
//!
//! The minimal \c Complex type here replaces \c std::complex, which is not
//! usable in device code, and implements only the operations the solver needs.
//---------------------------------------------------------------------------//
#pragma once

#include <cmath>

#include "corecel/Macros.hh"
#include "corecel/Types.hh"
#include "corecel/math/Algorithms.hh"

namespace celeritas
{
namespace detail
{
struct Complex
{
    real_type real;
    real_type imag;

    CELER_CEF Complex(real_type r, real_type i) : real{r}, imag{i} {}

    CELER_CEF Complex(real_type r) : Complex(r, 0) {}

    CELER_CEF Complex() : Complex(0, 0) {}

    CELER_FUNCTION friend Complex sqrt(Complex const& c)
    {
        using namespace celeritas::literals;
        real_type a = c.real;
        real_type b = c.imag;
        real_type absv = abs(c);
        return Complex{std::sqrt(0.5_r * (absv + a)),
                       celeritas::copysignr(std::sqrt(0.5_r * (absv - a)), b)};
    }

    CELER_FUNCTION friend real_type abs(Complex const& c)
    {
        return hypot<real_type>(c.real, c.imag);
    }

    CELER_FUNCTION friend Complex conj(Complex const& c)
    {
        return Complex{c.real, -c.imag};
    }

    CELER_CEF Complex operator+(Complex const& other) const
    {
        return Complex{this->real + other.real, this->imag + other.imag};
    }

    CELER_CEF Complex operator-(Complex const& other) const
    {
        return Complex{this->real - other.real, this->imag - other.imag};
    }

    CELER_CEF Complex operator+(real_type other) const
    {
        return Complex{this->real + other, this->imag};
    }

    CELER_CEF Complex operator*(real_type factor_real) const
    {
        return Complex{this->real * factor_real, this->imag * factor_real};
    }

    CELER_CEF Complex operator/(real_type divisor_real) const
    {
        return Complex{this->real / divisor_real, this->imag / divisor_real};
    }

    CELER_FUNCTION Complex operator/(Complex divisor_complex) const
    {
        Complex d = divisor_complex;
        real_type d2 = d.real * d.real + d.imag * d.imag;
        Complex c = conj(d);
        return ((*this) * c) / d2;
    }

    CELER_CEF Complex operator*(Complex const& other) const
    {
        real_type r1 = this->real, i1 = this->imag, r2 = other.real,
                  i2 = other.imag;
        return Complex{r1 * r2 - i1 * i2, i1 * r2 + r1 * i2};
    }

    CELER_CEF Complex& operator*=(real_type right)
    {
        real *= right;
        imag *= right;
        return *this;
    }
};

CELER_CEF Complex operator-(real_type left, Complex const& right)
{
    return Complex{left - right.real, -right.imag};
}

CELER_CEF Complex operator+(real_type left, Complex const& right)
{
    return right + left;
}

CELER_CEF Complex operator*(real_type left, Complex const& right)
{
    return right * left;
}

}  // namespace detail
}  // namespace celeritas
