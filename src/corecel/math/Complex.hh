//------------------------------- -*- C++ -*- -------------------------------//
// Copyright Celeritas contributors: see top-level COPYRIGHT file for details
// SPDX-License-Identifier: (Apache-2.0 OR MIT)
//---------------------------------------------------------------------------//
//! \file corecel/math/Complex.hh
//! \sa corecel/math/Complex.test.cc
//---------------------------------------------------------------------------//
#pragma once

#include <cmath>
#include <type_traits>

#include "corecel/Macros.hh"
#include "corecel/math/Algorithms.hh"

namespace celeritas
{
/*!
 * Device-compatible complex number used by math solvers.
 *
 * The minimal \c Complex type here provides a device-compatible subset of the
 * \c std::complex interface. It can be default-initialized, initialized from a
 * real value or real and imaginary values, or converted from another
 * \c Complex specialization:
 * \code
   Complex<double> z{3.0, 4.0};
   Complex<float> w = z;
   \endcode
 *
 * As with \c std::complex, real and imaginary components are available through
 * accessor and mutator functions, and the type supports common arithmetic and
 * \c abs, \c conj, and \c sqrt found through argument-dependent lookup:
 * \code
   z.real(5.0);
   auto magnitude = abs(z);
   auto next = 2.0 * z + conj(w);
   \endcode
 *
 * Unlike \c std::complex, the implementation is restricted to floating-point
 * types and only provides the constructors, accessors, arithmetic operators,
 * and mathematical functions needed by the Alg1010 solver. It does not provide
 * stream, polar, trigonometric, exponential, or logarithmic interfaces, and
 * its member functions are device-compatible rather than using the standard
 * library implementation.
 *
 * \tparam T floating point value type
 */
template<class T>
class Complex
{
    static_assert(std::is_floating_point_v<T>,
                  "Complex value type must be floating point");

  public:
    //!@{
    //! \name Type aliases
    using value_type = T;
    //!@}

    //// FUNCTIONS ////

    //!@{
    //! \name Constructors
    CELER_CEF Complex() = default;
    CELER_CEF Complex(T r) : Complex(r, 0) {}
    CELER_CEF Complex(T r, T i) : real_{r}, imag_{i} {}

    template<class U>
    CELER_CEF Complex(Complex<U> const& other)
        : Complex{static_cast<T>(other.real()), static_cast<T>(other.imag())}
    {
    }

    template<class U>
    CELER_CEF Complex& operator=(Complex<U> const& other)
    {
        this->real_ = static_cast<T>(other.real());
        this->imag_ = static_cast<T>(other.imag());
        return *this;
    }
    //!@}

    //!@{
    //! \name Accessors
    CELER_CEF T real() const { return real_; }
    CELER_CEF T imag() const { return imag_; }
    CELER_CEF void real(T value) { real_ = value; }
    CELER_CEF void imag(T value) { imag_ = value; }
    //!@}

    //!@{
    //! \name Mutators
    CELER_CEF Complex& operator*=(T b)
    {
        this->real_ *= b;
        this->imag_ *= b;
        return *this;
    }
    //!@}

    //!@{
    //! \name Mathematical functions
    CELER_FUNCTION friend T abs(Complex const& c)
    {
        return hypot<T>(c.real_, c.imag_);
    }

    CELER_FUNCTION friend Complex conj(Complex const& c)
    {
        return {c.real_, -c.imag_};
    }

    CELER_FUNCTION friend Complex sqrt(Complex const& c)
    {
        T a = c.real_;
        T b = c.imag_;
        T absv = abs(c);
        return {std::sqrt(T{0.5} * (absv + a)),
                copysign(std::sqrt(T{0.5} * (absv - a)), b)};
    }
    //!@}

    //!@{
    //! \name Operators with complex values
    CELER_CEF friend Complex operator+(Complex const& a, Complex const& b)
    {
        return {a.real_ + b.real_, a.imag_ + b.imag_};
    }

    CELER_CEF friend Complex operator-(Complex const& a, Complex const& b)
    {
        return {a.real_ - b.real_, a.imag_ - b.imag_};
    }

    CELER_CEF friend Complex operator*(Complex const& a, Complex const& b)
    {
        return {a.real_ * b.real_ - a.imag_ * b.imag_,
                a.imag_ * b.real_ + a.real_ * b.imag_};
    }

    CELER_FUNCTION friend Complex operator/(Complex const& a, Complex const& b)
    {
        return (a * conj(b)) / (ipow<2>(b.real_) + ipow<2>(b.imag_));
    }
    //!@}

    //!@{
    //! \name Friend operators with real values
    CELER_CEF friend Complex operator+(Complex const& a, T b)
    {
        return {a.real_ + b, a.imag_};
    }

    CELER_CEF friend Complex operator+(T a, Complex const& b)
    {
        return {a + b.real_, b.imag_};
    }

    CELER_CEF friend Complex operator-(Complex const& a, T b)
    {
        return {a.real_ - b, a.imag_};
    }

    CELER_CEF friend Complex operator-(T a, Complex const& b)
    {
        return {a - b.real_, -b.imag_};
    }

    CELER_CEF friend Complex operator*(Complex const& a, T b)
    {
        return {a.real_ * b, a.imag_ * b};
    }

    CELER_CEF friend Complex operator*(T a, Complex const& b)
    {
        return {a * b.real_, a * b.imag_};
    }

    CELER_CEF friend Complex operator/(Complex const& a, T b)
    {
        return {a.real_ / b, a.imag_ / b};
    }
    //!@}

  private:
    T real_{};
    T imag_{};
};

}  // namespace celeritas
