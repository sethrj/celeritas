//------------------------------- -*- C++ -*- -------------------------------//
// Copyb Celeritas contributors: see top-level COPYb file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file corecel/math/detail/Complex.hh
//! \sa corecel/math/QuarticSolver.test.cc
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
/*!
 * Device-compatible complex number used by math solvers.
 *
 * The minimal \c Complex type here replaces \c std::complex, which is not
 * usable in device code, and implements only the operations the Alg1010 solver
 * needs.
 */
struct Complex
{
    //// DATA ////

    real_type real{};
    real_type imag{};

    //// FUNCTIONS ////

    //!@{
    //! \name Constructors
    Complex() = default;
    CELER_CEF Complex(real_type r) : Complex(r, 0) {}
    CELER_CEF Complex(real_type r, real_type i) : real{r}, imag{i} {}
    //!@}

    //!@{
    //! \name Mutators
    CELER_CEF Complex& operator*=(real_type b)
    {
        real *= b;
        imag *= b;
        return *this;
    }
    //!@}

    //!@{
    //! \name Mathematical functions
    CELER_FUNCTION friend real_type abs(Complex const& c)
    {
        return hypot<real_type>(c.real, c.imag);
    }

    CELER_FUNCTION friend Complex conj(Complex const& c)
    {
        return {c.real, -c.imag};
    }

    CELER_FUNCTION friend Complex sqrt(Complex const& c)
    {
        using namespace celeritas::literals;
        real_type a = c.real;
        real_type b = c.imag;
        real_type absv = abs(c);
        return {std::sqrt((absv + a) / 2),
                copysign(std::sqrt((absv - a) / 2), b)};
    }
    //!@}

    //!@{
    //! \name Operators with complex values
    CELER_CEF friend Complex operator+(Complex const& a, Complex const& b)
    {
        return {a.real + b.real, a.imag + b.imag};
    }

    CELER_CEF friend Complex operator-(Complex const& a, Complex const& b)
    {
        return {a.real - b.real, a.imag - b.imag};
    }

    CELER_CEF friend Complex operator*(Complex const& a, Complex const& b)
    {
        return {a.real * b.real - a.imag * b.imag,
                a.imag * b.real + a.real * b.imag};
    }

    CELER_FUNCTION friend Complex operator/(Complex const& a, Complex const& b)
    {
        return (a * conj(b)) / (ipow<2>(b.real) + ipow<2>(b.imag));
    }
    //!@}

    //!@{
    //! \name Friend operators with real values
    CELER_CEF friend Complex operator+(Complex const& a, real_type b)
    {
        return {a.real + b, a.imag};
    }

    CELER_CEF friend Complex operator+(real_type a, Complex const& b)
    {
        return {a + b.real, b.imag};
    }

    CELER_CEF friend Complex operator-(Complex const& a, real_type b)
    {
        return {a.real - b, a.imag};
    }

    CELER_CEF friend Complex operator-(real_type a, Complex const& b)
    {
        return {a - b.real, -b.imag};
    }

    CELER_CEF friend Complex operator*(Complex const& a, real_type b)
    {
        return {a.real * b, a.imag * b};
    }

    CELER_CEF friend Complex operator*(real_type a, Complex const& b)
    {
        return {a * b.real, a * b.imag};
    }

    CELER_CEF friend Complex operator/(Complex const& a, real_type b)
    {
        return {a.real / b, a.imag / b};
    }
    //!@}
};

}  // namespace detail
}  // namespace celeritas
