//------------------------------- -*- C++ -*- -------------------------------//
// SPDX-FileCopyrightText: 2020 Alberto G. Orellana and Cristiano De Michele
// SPDX-FileCopyrightText: OpenMC contributors
// SPDX-FileCopyrightText: 2026 Celeritas contributors
// SPDX-License-Identifier: Apache-2.0
//---------------------------------------------------------------------------//
/*!
 * \file corecel/math/Alg1010Solver.hh
 * \brief Quartic solver derived from OpenMC modification of Algorithm 1010
 *
 * This is a port of the OpenMC C++ modification of the original C code, with
 * the following changes for Celeritas:
 * - Types are \c real_type and \c Array instead of \c double and pointers
 * - Complex arithmetic uses the device-compatible \c detail::Complex instead
 *   of \c std::complex
 * - Functions are marked \c CELER_FUNCTION and the solver is a class
 * - The result is filtered to positive real roots in \c operator(), treating
 *   imaginary parts below \c sqrt(eps) times the largest root as zero
 * The numerical method is otherwise intentionally unchanged, so some code
 * paths (e.g. rescaling for extreme coefficients) may be inapplicable to
 * Celeritas use cases and could be removed after further study.
 *
 * OpenMC C++ modification source:
 * https://github.com/openmc-dev/openmc/blob/a8152672be6cf5da38713281f0eb2e86d63663db/src/external/quartic_solver.cpp
 *
 * Original C Source, from publication of Algorithm 1010:
 * https://calgo.acm.org/ (Entry 1010)
 *
 * The original license (BSD) is reproduced in \c doc/licenses/additional.rst .
 *
 * This is used by \c celeritas::Toroid in orange/surf/Toroid.hh and tested in
 * \c test/corecel/math/QuarticSolver.test.cc .
 */
//---------------------------------------------------------------------------//
#pragma once

#include <cmath>
#include <type_traits>

#include "corecel/Assert.hh"
#include "corecel/Constants.hh"
#include "corecel/Macros.hh"
#include "corecel/Types.hh"
#include "corecel/cont/Array.hh"
#include "corecel/cont/Range.hh"
#include "corecel/math/Algorithms.hh"
#include "corecel/math/NumericLimits.hh"
#include "corecel/math/SoftEqual.hh"
#include "corecel/math/detail/Complex.hh"

namespace celeritas
{
/*!
 * Find positive, real roots for quartic functions using Algorithm 1010.
 *
 * The quartic equation
 * \f[
   a x^4 + b x^3 + c x^2 + d x + e = 0
 * \f]
 * has four solutions mathematically, but we only require solutions which are
 * both real and positive.
 *
 * The input argument to an instance of this class is an array \c abcde that
 * corresponds to {a, b, c, d, e}. (The overload using a four-element array
 * \c abcd , for the degenerate case where \f$ e = 0 \f$, is presently only
 * for consistency, and not a direct call to a cubic solver.)
 *
 * The result is an array of 4 real numbers, where each is either a positive
 * valid intersection or the sentinel result \c infinity.
 *
 * This quartic solver uses Algorithm 1010\citep{orellana-alg1010-2020,
 * https://doi.org/10.1145/3386241}, a robust algorithm optimized for both
 * CPU performance and accuracy of solutions.
 *
 * Made referencing an existing implementation in OpenMC.
 */
class Alg1010Solver
{
  public:
    //!@{
    //! \name Type aliases
    using Real4 = Array<real_type, 4>;
    using Real5 = Array<real_type, 5>;
    using result_type = Real4;
    using cmplx_type = detail::Complex;
    using Comp2 = Array<cmplx_type, 2>;
    using Comp3 = Array<cmplx_type, 3>;
    using Comp4 = Array<cmplx_type, 4>;
    //!@}

  public:
    // Default construct
    Alg1010Solver() = default;

    // Base solver, including complex and negative roots
    inline CELER_FUNCTION Comp4 unfiltered_roots(Real5 const& abcde) const;

    // Solver for fully general case
    inline CELER_FUNCTION result_type operator()(Real5 const& abcde) const;

    // Solver for surface case
    inline CELER_FUNCTION result_type operator()(Real4 const& abcd) const;

  private:
    //// STATIC DATA ////

    //! No positive real solution (aka "no intersection")
    static constexpr real_type no_solution_
        = NumericLimits<real_type>::infinity();
    // pow(DBL_MAX, 1.0 / 3.0) / 1.618034
    static constexpr real_type cubic_rescale_fact_
        = std::is_same_v<real_type, double> ? 3.488062113727083e+102
                                            : 4.3147817163436147e+12f;
    // pow(DBL_MAX, 1.0 / 4.0) / 1.618034
    static constexpr real_type quart_rescale_fact_
        = std::is_same_v<real_type, double> ? 7.156344627944542e+76
                                            : 2.654435711486902e+9f;
    static constexpr real_type macheps_ = NumericLimits<real_type>::epsilon();

    //// HELPER FUNCTIONS ////

    inline CELER_FUNCTION real_type solve_cubic_analytic_depressed_handle_inf(
        real_type b, real_type c) const;

    inline CELER_FUNCTION real_type solve_cubic_analytic_depressed(
        real_type b, real_type c) const;

    inline CELER_FUNCTION real_type calc_phi0(Real4 const& abcd,
                                              bool scaled) const;

    inline CELER_FUNCTION real_type calc_err_ldlt(Real3 bcd,
                                                  Real4 d2l123) const;

    inline CELER_FUNCTION real_type calc_err_abcd(Real4 abcd,
                                                  Real4 abcd_q) const;

    inline CELER_FUNCTION real_type calc_err_abcd_cmplx(Real4 abcd,
                                                        Comp4 abcd_q) const;

    inline CELER_FUNCTION real_type calc_err_abc(Real3 abc, Real4 abcd_q) const;

    inline CELER_FUNCTION Real4 newton_raphson(Real4 nr_dcba, Real4 x) const;

    inline CELER_FUNCTION void solve_quadratic(
        real_type a, real_type b, Comp2& roots) const;
};

//---------------------------------------------------------------------------//
// INLINE DEFINITIONS
//---------------------------------------------------------------------------//

CELER_FUNCTION real_type
Alg1010Solver::solve_cubic_analytic_depressed_handle_inf(real_type b,
                                                         real_type c) const
{
    using namespace celeritas::literals;
    using std::cbrt;
    using std::fabs;
    using std::sqrt;

    /* find analytically the dominant root of a depressed cubic x^3+b*x+c
     * where coefficients b and c are large (see sec. 2.2 in the manuscript) */
    real_type q = -b / 3.0_r;
    real_type r = 0.5_r * c;
    if (r == 0_r)
    {
        return (b <= 0_r) ? sqrt(-b) : 0_r;
    }

    real_type kk;
    if (fabs(q) < fabs(r))
    {
        kk = 1.0_r - q * ipow<2>(q / r);
    }
    else
    {
        kk = copysign(1.0_r, q) * (ipow<2>(r / q) / q - 1.0_r);
    }

    if (kk < 0.0_r)
    {
        real_type sqrt_q = sqrt(q);
        real_type theta = std::acos((r / fabs(q)) / sqrt_q);
        if (2.0_r * theta < constants::pi)
            return -2.0_r * sqrt_q * std::cos(theta / 3.0_r);
        else
            return -2.0_r * sqrt_q
                   * std::cos((theta + 2.0_r * constants::pi) / 3.0_r);
    }
    else
    {
        real_type phi_a;
        if (fabs(q) < fabs(r))
            phi_a = -copysign(1.0_r, r) * cbrt(fabs(r) * (1.0_r + sqrt(kk)));
        else
        {
            phi_a = -copysign(1.0_r, r)
                    * cbrt(fabs(r) + sqrt(fabs(q)) * fabs(q) * sqrt(kk));
        }
        real_type phi_b = (phi_a == 0.0_r) ? 0.0_r : q / phi_a;
        return phi_a + phi_b;
    }
}

CELER_FUNCTION real_type Alg1010Solver::solve_cubic_analytic_depressed(
    real_type b, real_type c) const
{
    using namespace celeritas::literals;
    using std::fabs;
    using std::sqrt;

    /* find analytically the dominant root of a depressed cubic x^3+b*x+c
     * (see sec. 2.2 in the manuscript) */
    real_type q = -b / 3.0_r;
    real_type r = 0.5_r * c;
    if (fabs(q) > 1e102_r || fabs(r) > 1e154_r)
    {
        return Alg1010Solver::solve_cubic_analytic_depressed_handle_inf(b, c);
    }
    real_type q3 = ipow<3>(q);
    real_type r2 = ipow<2>(r);
    if (r2 < q3)
    {
        real_type theta = std::acos(r / sqrt(q3));
        real_type sqrt_4q = -2.0_r * sqrt(q);
        if (2.0_r * theta < constants::pi)
            return sqrt_4q * std::cos(theta / 3.0_r);
        else
            return sqrt_4q * std::cos((theta + 2.0_r * constants::pi) / 3.0_r);
    }
    else
    {
        real_type phi_a = -copysign(1.0_r, r)
                          * std::pow(fabs(r) + sqrt(r2 - q3), 1.0_r / 3.0_r);
        real_type phi_b = (phi_a == 0.0_r) ? 0.0_r : q / phi_a;
        return phi_a
               + phi_b; /* this is always largest root even if phi_a=phi_b */
    }
}

CELER_FUNCTION real_type Alg1010Solver::calc_phi0(Real4 const& abcd,
                                                  bool scaled) const
{
    using namespace celeritas::literals;
    using std::fabs;
    using std::sqrt;

    /* find phi0 as the dominant root of the depressed and shifted cubic
     * in eq. (79) (see also the discussion in sec. 2.2 of the manuscript) */
    auto [a, b, c, d] = abcd;
    real_type diskr = 9_r * ipow<2>(a) - 24_r * b;
    /* eq. (87) */
    real_type s;
    if (diskr > 0.0_r)
    {
        diskr = sqrt(diskr);
        s = -2_r * b / (3_r * a + copysign(diskr, a));
    }
    else
    {
        s = -a / 4_r;
    }
    /* eqs. (83) */
    real_type aq = a + 4_r * s;
    real_type bq = b + 3_r * s * (a + 2_r * s);
    real_type cq = c + s * (2_r * b + s * (3_r * a + 4_r * s));
    real_type dq = d + s * (c + s * (b + s * (a + s)));
    real_type gg = ipow<2>(bq) / 9_r;
    real_type hh = aq * cq;

    real_type g = hh - 4_r * dq - 3_r * gg; /* eq. (85) */
    real_type h = (8_r * dq + hh - 2_r * gg) * bq / 3_r - ipow<2>(cq)
                  - dq * ipow<2>(aq); /* eq.
                                  (86)
                                */
    real_type rmax = Alg1010Solver::solve_cubic_analytic_depressed(g, h);
    if (std::isnan(rmax) || std::isinf(rmax))
    {
        rmax = Alg1010Solver::solve_cubic_analytic_depressed_handle_inf(g, h);
        if ((std::isnan(rmax) || std::isinf(rmax)) && scaled)
        {
            // try harder: rescale also the depressed cubic if quartic has been
            // already rescaled
            real_type rfact = Alg1010Solver::cubic_rescale_fact_;
            real_type rfactsq = ipow<2>(rfact);
            real_type ggss = gg / rfactsq;
            real_type hhss = hh / rfactsq;
            real_type dqss = dq / rfactsq;
            real_type aqs = aq / rfact;
            real_type bqs = bq / rfact;
            real_type cqs = cq / rfact;
            ggss = ipow<2>(bqs) / 9.0_r;
            hhss = aqs * cqs;
            g = hhss - 4.0_r * dqss - 3.0_r * ggss;
            h = (8.0_r * dqss + hhss - 2.0_r * ggss) * bqs / 3_r
                - cqs * (cqs / rfact) - (dq / rfact) * ipow<2>(aqs);
            rmax = Alg1010Solver::solve_cubic_analytic_depressed(g, h);
            if (std::isnan(rmax) || std::isinf(rmax))
            {
                rmax = Alg1010Solver::solve_cubic_analytic_depressed_handle_inf(
                    g, h);
            }
            rmax *= rfact;
        }
    }
    /* Newton-Raphson used to refine phi0 (see end of sec. 2.2 in the
     * manuscript)
     */
    real_type x = rmax;
    real_type xsq = ipow<2>(x);
    real_type xxx = x * xsq;
    real_type gx = g * x;
    real_type f = x * (xsq + g) + h;
    real_type maxtt = max(fabs(h), max(fabs(xxx), fabs(gx)));

    if (fabs(f) > Alg1010Solver::macheps_ * maxtt)
    {
        for (int iter = 0; iter < 8; iter++)
        {
            real_type df = 3.0_r * xsq + g;
            if (df == 0_r)
            {
                break;
            }
            real_type xold = x;
            x += -f / df;
            real_type fold = f;
            xsq = ipow<2>(x);
            f = x * (xsq + g) + h;
            if (f == 0_r)
            {
                break;
            }

            if (fabs(f) >= fabs(fold))
            {
                x = xold;
                break;
            }
        }
    }
    return x;
}

CELER_FUNCTION real_type Alg1010Solver::calc_err_ldlt(Real3 bcd,
                                                      Real4 d2l123) const
{
    using namespace celeritas::literals;
    using std::fabs;

    /* Eqs. (29) and (30) in the manuscript */
    auto [b, c, d] = bcd;
    auto [d2, l1, l2, l3] = d2l123;
    real_type sum = (b == 0_r)
                        ? fabs(d2 + ipow<2>(l1) + 2.0_r * l3)
                        : fabs(((d2 + ipow<2>(l1) + 2.0_r * l3) - b) / b);
    sum += (c == 0_r) ? fabs(2.0_r * d2 * l2 + 2.0_r * l1 * l3)
                      : fabs(((2.0_r * d2 * l2 + 2.0_r * l1 * l3) - c) / c);
    sum += (d == 0_r) ? fabs(d2 * ipow<2>(l2) + ipow<2>(l3))
                      : fabs(((d2 * ipow<2>(l2) + ipow<2>(l3)) - d) / d);
    return sum;
}

CELER_FUNCTION real_type Alg1010Solver::calc_err_abcd_cmplx(Real4 abcd,
                                                            Comp4 abcd_q) const
{
    using namespace celeritas::literals;

    /* Eqs. (68) and (69) in the manuscript for complex alpha1 (aq), beta1
     * (bq), alpha2 (cq) and beta2 (dq) */
    auto [a, b, c, d] = abcd;
    auto [aq, bq, cq, dq] = abcd_q;

    real_type sum = (d == 0_r) ? abs(bq * dq) : abs((bq * dq - d) / d);
    sum += (c == 0_r) ? abs(bq * cq + aq * dq)
                      : abs(((bq * cq + aq * dq) - c) / c);
    sum += (b == 0_r) ? abs(bq + aq * cq + dq)
                      : abs(((bq + aq * cq + dq) - b) / b);
    sum += (a == 0_r) ? abs(aq + cq) : abs(((aq + cq) - a) / a);
    return sum;
}

CELER_FUNCTION real_type Alg1010Solver::calc_err_abcd(Real4 abcd,
                                                      Real4 abcd_q) const
{
    using namespace celeritas::literals;
    using std::fabs;

    /* Eqs. (68) and (69) in the manuscript for real alpha1 (aq), beta1 (bq),
     * alpha2 (cq) and beta2 (dq)*/
    auto [a, b, c, d] = abcd;
    auto [aq, bq, cq, dq] = abcd_q;
    real_type sum = (d == 0_r) ? fabs(bq * dq) : fabs((bq * dq - d) / d);
    sum += (c == 0_r) ? fabs(bq * cq + aq * dq)
                      : fabs(((bq * cq + aq * dq) - c) / c);
    sum += (b == 0_r) ? fabs(bq + aq * cq + dq)
                      : fabs(((bq + aq * cq + dq) - b) / b);
    sum += (a == 0_r) ? fabs(aq + cq) : fabs(((aq + cq) - a) / a);
    return sum;
}

CELER_FUNCTION real_type Alg1010Solver::calc_err_abc(Real3 abc,
                                                     Real4 abcd_q) const
{
    using namespace celeritas::literals;
    using std::fabs;

    /* Eqs. (48)-(51) in the manuscript */
    auto [a, b, c] = abc;
    auto [aq, bq, cq, dq] = abcd_q;
    real_type sum = (c == 0_r) ? fabs(bq * cq + aq * dq)
                               : fabs(((bq * cq + aq * dq) - c) / c);
    sum += (b == 0_r) ? fabs(bq + aq * cq + dq)
                      : fabs(((bq + aq * cq + dq) - b) / b);
    sum += (a == 0_r) ? fabs(aq + cq) : fabs(((aq + cq) - a) / a);
    return sum;
}

CELER_FUNCTION auto Alg1010Solver::newton_raphson(Real4 vr_dcba, Real4 x) const
    -> Real4
{
    using namespace celeritas::literals;
    using std::fabs;

    /* Newton-Raphson described in sec. 2.3 of the manuscript for complex
     * coefficients a,b,c,d */
    Real4 xold, dx, fvec, vr = vr_dcba;
    Array<Array<real_type, 4>, 4> Jinv;
    real_type det;

    auto [d, c, b, a] = vr;
    fvec[0] = x[1] * x[3] - d;
    fvec[1] = x[1] * x[2] + x[0] * x[3] - c;
    fvec[2] = x[1] + x[0] * x[2] + x[3] - b;
    fvec[3] = x[0] + x[2] - a;
    real_type errf = 0_r;
    for (int k1 = 0; k1 < 4; k1++)
    {
        errf += (vr[k1] == 0_r) ? fabs(fvec[k1]) : fabs(fvec[k1] / vr[k1]);
    }
    for (int iter = 0; iter < 8; iter++)
    {
        real_type x02 = x[0] - x[2];
        det = x[1] * x[1] + x[1] * (-x[2] * x02 - 2.0_r * x[3])
              + x[3] * (x[0] * x02 + x[3]);
        if (det == 0.0_r)
            break;
        Jinv[0][0] = x02;
        Jinv[0][1] = x[3] - x[1];
        Jinv[0][2] = x[1] * x[2] - x[0] * x[3];
        Jinv[0][3] = -x[1] * Jinv[0][1] - x[0] * Jinv[0][2];
        Jinv[1][0] = x[0] * Jinv[0][0] + Jinv[0][1];
        Jinv[1][1] = -x[1] * Jinv[0][0];
        Jinv[1][2] = -x[1] * Jinv[0][1];
        Jinv[1][3] = -x[1] * Jinv[0][2];
        Jinv[2][0] = -Jinv[0][0];
        Jinv[2][1] = -Jinv[0][1];
        Jinv[2][2] = -Jinv[0][2];
        Jinv[2][3] = Jinv[0][2] * x[2] + Jinv[0][1] * x[3];
        Jinv[3][0] = -x[2] * Jinv[0][0] - Jinv[0][1];
        Jinv[3][1] = Jinv[0][0] * x[3];
        Jinv[3][2] = x[3] * Jinv[0][1];
        Jinv[3][3] = x[3] * Jinv[0][2];
        for (int k1 = 0; k1 < 4; k1++)
        {
            dx[k1] = 0_r;
            for (int k2 = 0; k2 < 4; k2++)
                dx[k1] += Jinv[k1][k2] * fvec[k2];
        }
        for (int k1 = 0; k1 < 4; k1++)
            xold[k1] = x[k1];

        for (int k1 = 0; k1 < 4; k1++)
        {
            x[k1] += -dx[k1] / det;
        }
        fvec[0] = x[1] * x[3] - d;
        fvec[1] = x[1] * x[2] + x[0] * x[3] - c;
        fvec[2] = x[1] + x[0] * x[2] + x[3] - b;
        fvec[3] = x[0] + x[2] - a;
        real_type errfold = errf;
        errf = 0_r;
        for (int k1 = 0; k1 < 4; k1++)
        {
            errf += (vr[k1] == 0_r) ? fabs(fvec[k1]) : fabs(fvec[k1] / vr[k1]);
        }
        if (errf == 0_r)
            break;
        if (errf >= errfold)
        {
            for (int k1 = 0; k1 < 4; k1++)
                x[k1] = xold[k1];
            break;
        }
    }
    return x;
}

CELER_FUNCTION void Alg1010Solver::solve_quadratic(
    real_type a, real_type b, Comp2& roots) const
{
    using namespace celeritas::literals;
    using std::sqrt;

    real_type diskr = ipow<2>(a) - 4_r * b;

    if (diskr >= 0.0_r)
    {
        real_type div = -a - copysign(sqrt(diskr), a);
        real_type zmax = div / 2_r;
        real_type zmin = (zmax == 0.0_r) ? 0.0_r : b / zmax;

        roots[0] = cmplx_type(zmax, 0.0_r);
        roots[1] = cmplx_type(zmin, 0.0_r);
    }
    else
    {
        real_type sqrtd = sqrt(-diskr);
        roots[0] = cmplx_type(-a / 2_r, sqrtd / 2_r);
        roots[1] = cmplx_type(-a / 2_r, -sqrtd / 2_r);
    }
}

/*!
 * Find all four (possibly complex or negative) roots of the quartic.
 *
 * The leading coefficient \c coeff[0] must be nonzero.
 */
CELER_FUNCTION auto Alg1010Solver::unfiltered_roots(Real5 const& coeff) const
    -> Comp4
{
    using namespace celeritas::literals;
    using std::fabs;
    using std::sqrt;
    CELER_EXPECT(coeff[0] != 0_r);

    cmplx_type acx, bcx, ccx, dcx;
    Array<real_type, 12> l2m, d2m, res;
    Real3 errv, aqv, cqv;
    int realcase;

    real_type a = coeff[1] / coeff[0];
    real_type b = coeff[2] / coeff[0];
    real_type c = coeff[3] / coeff[0];
    real_type d = coeff[4] / coeff[0];
    real_type phi0 = Alg1010Solver::calc_phi0({a, b, c, d}, 0);

    // simple polynomial rescaling
    real_type rfact = 1.0_r;
    if (std::isnan(phi0) || std::isinf(phi0))
    {
        rfact = Alg1010Solver::quart_rescale_fact_;
        a /= rfact;
        real_type rfactsq = ipow<2>(rfact);
        b /= rfactsq;
        c /= rfactsq * rfact;
        d /= ipow<2>(rfactsq);
        phi0 = Alg1010Solver::calc_phi0({a, b, c, d}, 1);
    }
    real_type l1 = a / 2_r; /* eq. (16) */
    real_type l3 = b / 6_r + phi0 / 2_r; /* eq. (18) */
    real_type del2 = c - a * l3; /* defined just after eq. (27) */
    int nsol = 0;
    real_type bl311 = 2._r * b / 3._r - phi0 - ipow<2>(l1); /* This is d2 as
                                                    defined in eq. (20)*/
    real_type dml3l3 = d - ipow<2>(l3); /* dml3l3 is d3 as defined in eq. (15)
                                    with d2=0 */

    /* Three possible solutions for d2 and l2 (see eqs. (28) and discussion
     * which follows) */
    Real3 bcd{b, c, d};
    if (bl311 != 0.0_r)
    {
        d2m[nsol] = bl311;
        l2m[nsol] = del2 / (2.0_r * d2m[nsol]);
        res[nsol] = Alg1010Solver::calc_err_ldlt(
            bcd, {d2m[nsol], l1, l2m[nsol], l3});
        nsol++;
    }
    if (del2 != 0_r)
    {
        l2m[nsol] = 2_r * dml3l3 / del2;
        if (l2m[nsol] != 0_r)
        {
            d2m[nsol] = del2 / (2_r * l2m[nsol]);
            res[nsol] = Alg1010Solver::calc_err_ldlt(
                bcd, {d2m[nsol], l1, l2m[nsol], l3});
            nsol++;
        }

        d2m[nsol] = bl311;
        l2m[nsol] = 2.0_r * dml3l3 / del2;
        res[nsol] = Alg1010Solver::calc_err_ldlt(
            bcd, {d2m[nsol], l1, l2m[nsol], l3});
        nsol++;
    }

    real_type l2, d2;
    if (nsol == 0)
    {
        l2 = d2 = 0.0_r;
    }
    else
    {
        /* we select the (d2,l2) pair which minimizes errors */
        real_type resmin;
        int kmin;
        for (int k1 = 0; k1 < nsol; k1++)
        {
            if (k1 == 0 || res[k1] < resmin)
            {
                resmin = res[k1];
                kmin = k1;
            }
        }
        d2 = d2m[kmin];
        l2 = l2m[kmin];
    }
    int whichcase = 0;
    real_type aq, bq, cq, dq;
    if (d2 < 0.0_r)
    {
        /* Case I eqs. (37)-(40) */
        real_type gamma = sqrt(-d2);
        aq = l1 + gamma;
        bq = l3 + gamma * l2;

        cq = l1 - gamma;
        dq = l3 - gamma * l2;
        if (fabs(dq) < fabs(bq))
            dq = d / bq;
        else if (fabs(dq) > fabs(bq))
            bq = d / dq;
        Real3 abc{a, b, c};
        if (fabs(aq) < fabs(cq))
        {
            nsol = 0;
            if (dq != 0_r)
            {
                aqv[nsol] = (c - bq * cq) / dq; /* see eqs. (47) */
                errv[nsol] = Alg1010Solver::calc_err_abc(
                    abc, {aqv[nsol], bq, cq, dq});
                nsol++;
            }
            if (cq != 0_r)
            {
                aqv[nsol] = (b - dq - bq) / cq; /* see eqs. (47) */
                errv[nsol] = Alg1010Solver::calc_err_abc(
                    abc, {aqv[nsol], bq, cq, dq});
                nsol++;
            }
            aqv[nsol] = a - cq; /* see eqs. (47) */
            errv[nsol]
                = Alg1010Solver::calc_err_abc(abc, {aqv[nsol], bq, cq, dq});
            nsol++;
            /* we select the value of aq (i.e. alpha1 in the manuscript) which
             * minimizes errors */
            real_type errmin;
            int kmin;
            for (int k = 0; k < nsol; k++)
            {
                if (k == 0 || errv[k] < errmin)
                {
                    kmin = k;
                    errmin = errv[k];
                }
            }
            aq = aqv[kmin];
        }
        else
        {
            nsol = 0;
            if (bq != 0_r)
            {
                cqv[nsol] = (c - aq * dq) / bq; /* see eqs. (53) */
                errv[nsol] = Alg1010Solver::calc_err_abc(
                    abc, {aq, bq, cqv[nsol], dq});
                nsol++;
            }
            if (aq != 0_r)
            {
                cqv[nsol] = (b - bq - dq) / aq; /* see eqs. (53) */
                errv[nsol] = Alg1010Solver::calc_err_abc(
                    abc, {aq, bq, cqv[nsol], dq});
                nsol++;
            }
            cqv[nsol] = a - aq; /* see eqs. (53) */
            errv[nsol]
                = Alg1010Solver::calc_err_abc(abc, {aq, bq, cqv[nsol], dq});
            nsol++;
            /* we select the value of cq (i.e. alpha2 in the manuscript) which
             * minimizes errors */
            real_type errmin;
            int kmin;
            for (int k = 0; k < nsol; k++)
            {
                if (k == 0 || errv[k] < errmin)
                {
                    kmin = k;
                    errmin = errv[k];
                }
            }
            cq = cqv[kmin];
        }
        realcase = 1;
    }
    else if (d2 > 0_r)
    {
        /* Case II eqs. (53)-(56) */
        real_type gamma = sqrt(d2);
        acx = cmplx_type(l1, gamma);
        bcx = cmplx_type(l3, gamma * l2);
        ccx = conj(acx);
        dcx = conj(bcx);
        realcase = 0;
    }
    else
        realcase = -1;  // d2=0
    /* Case III: d2 is 0 or approximately 0 (in this case check which solution
     * is better) */
    if (realcase == -1
        || (fabs(d2) <= Alg1010Solver::macheps_
                            * (fabs(2_r * b / 3_r) + fabs(phi0) + ipow<2>(l1))))
    {
        Real4 abcd{a, b, c, d};
        real_type d3 = d - ipow<2>(l3);
        real_type err0 = 0.0_r;
        if (realcase == 1)
            err0 = Alg1010Solver::calc_err_abcd(abcd, {aq, bq, cq, dq});
        else if (realcase == 0)
            err0 = Alg1010Solver::calc_err_abcd_cmplx(abcd,
                                                      {acx, bcx, ccx, dcx});
        if (d3 > 0_r)
        {
            /* The alternative factorization would need complex coefficients
             * (d2 ~ 0 with d3 > 0); the original implementation noted that
             * this is never reached, and it was not hit by any test, a toroid
             * intersection, or millions of randomized quartics. Keep the
             * d2 > 0 result computed above. */
            CELER_ASSERT(realcase != -1);
        }
        else
        {
            real_type aq1 = l1;
            real_type bq1 = l3 + sqrt(-d3);
            real_type cq1 = l1;
            real_type dq1 = l3 - sqrt(-d3);
            if (fabs(dq1) < fabs(bq1))
                dq1 = d / bq1;
            else if (fabs(dq1) > fabs(bq1))
                bq1 = d / dq1;
            /* eq. (68) */
            real_type err1
                = Alg1010Solver::calc_err_abcd(abcd, {aq1, bq1, cq1, dq1});
            if (realcase == -1 || err1 < err0)
            {
                whichcase = 1;  // d2 = 0
                aq = aq1;
                bq = bq1;
                cq = cq1;
                dq = dq1;
            }
        }
    }
    Comp4 roots;
    if (whichcase == 1 || realcase == 1)
    {
        /* if alpha1, beta1, alpha2 and beta2 are real first refine
         * the coefficient through a Newton-Raphson */
        Real4 dcba{d, c, b, a};
        Real4 x{aq, bq, cq, dq};
        // Alg1010Solver::NRabcd(a, b, c, d, &aq, &bq, &cq, &dq);
        x = Alg1010Solver::newton_raphson(dcba, x);
        /* finally calculate the roots as roots of p1(x) and p2(x) (see end of
         * sec. 2.1) */
        Comp2 qroots;
        Alg1010Solver::solve_quadratic(x[0], x[1], qroots);
        roots[0] = qroots[0];
        roots[1] = qroots[1];
        Alg1010Solver::solve_quadratic(x[2], x[3], qroots);
        roots[2] = qroots[0];
        roots[3] = qroots[1];
    }
    else
    {
        /* complex coefficients of p1 and p2 (d2 > 0) */
        auto cdiskr = acx * acx * 0.25_r - bcx;
        /* calculate the roots as roots of p1(x) and p2(x) (see end of
         * sec. 2.1)
         */
        auto zx1 = acx * -0.5_r + sqrt(cdiskr);
        auto zx2 = acx * -0.5_r - sqrt(cdiskr);
        auto zxmax = (abs(zx1) > abs(zx2)) ? zx1 : zx2;
        auto zxmin = bcx / zxmax;
        roots[0] = zxmin;
        roots[1] = conj(zxmin);
        roots[2] = zxmax;
        roots[3] = conj(zxmax);
    }
    if (rfact != 1.0_r)
    {
        for (int k = 0; k < 4; k++)
            roots[k] *= rfact;
    }
    return roots;
}

CELER_FUNCTION auto Alg1010Solver::operator()(Real5 const& coeff) const
    -> result_type
{
    using namespace celeritas::literals;
    using std::fabs;

    Comp4 raw_roots = this->unfiltered_roots(coeff);

    result_type real_roots{
        no_solution_, no_solution_, no_solution_, no_solution_};
    // A root of multiplicity m is perturbed by roundoff by about
    // eps^(1/m) times the root scale, so a real double root can come back as
    // a conjugate pair with imaginary part ~ sqrt(eps) * scale. Treat
    // imaginary parts below that as zero. The scale *should be* the largest
    // finite root magnitude, but we assume that the input coefficients are
    // O(1) to avoid a lot of extra computation.
    int ri = 0;
    for (int i : range(4))
    {
        cmplx_type new_root = raw_roots[i];

        if (new_root.real != no_solution_
            && fabs(new_root.imag) < celeritas::sqrt_tol<real_type>
                                         * new_root.real)
        {
            real_roots[ri] = new_root.real;
            ri += 1;
        }
    }
    return real_roots;
}

CELER_FUNCTION auto Alg1010Solver::operator()(Real4 const& coeff) const
    -> result_type
{
    using namespace celeritas::literals;

    auto [a, b, c, d] = coeff;
    return (*this)(Real5{a, b, c, d, 0_r});
}

}  // namespace celeritas
