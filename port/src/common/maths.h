#ifndef OS_MATHS_H
#define OS_MATHS_H
/*
 * THE SAME ANSWER ON EVERY SYSTEM.  Include this and not <math.h>: the names stay the ones of C.
 *
 * IEEE 754 says to the last bit what + - * / and a square root give, and floor, fmod, lrint and
 * their like are exact.  A sine it leaves to the C library, and each one rounds its own way: macOS,
 * glibc and Windows part in the last bit, sooner or later a car's place is cut to another whole
 * number, and the race is another race.  So the functions that are not exact are the program's
 * own, made of the exact operations alone.
 *
 * The sums are those of FreeBSD's msun (once Sun's fdlibm), the errors under one unit of the
 * last place.  Kept in one header: whoever compiles a game file by itself gets the same numbers.
 * Two things of the build belong to it (CMakeLists.txt): no product and sum joined into one
 * operation, and no sum worked out wider than its type (`long double` is another type on each
 * system: the games' 53-bit sums are written in `double`).
 *
 * A float's function is the double's, rounded: that is what the games' own programs did, whose
 * processor worked a sine out in full and rounded it where it was stored.
 *
 * ====================================================
 * Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
 * Copyright (C) 2004 by Sun Microsystems, Inc. All rights reserved.
 *
 * Developed at SunPro / SunSoft, a Sun Microsystems, Inc. business.
 * Permission to use, copy, modify, and distribute this
 * software is freely granted, provided that this notice
 * is preserved.
 * ====================================================
 */
#include <math.h>
#include <stdint.h>
#include <string.h>

/* (whoever compiles without CMakeLists.txt; gcc knows the option alone) */
#if defined(_MSC_VER)
#pragma fp_contract(off)
#elif defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif
#if defined(__FAST_MATH__)
#error "the sums must be done as they are written: no -ffast-math"
#endif
#if defined(__FLT_EVAL_METHOD__) && __FLT_EVAL_METHOD__ != 0
#error "the sums must be done in their own type: on a 32-bit x86, -msse2 -mfpmath=sse"
#endif

static inline uint64_t os_double_bits(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }
static inline double os_bits_double(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static inline uint32_t os_double_top(double x) { return (uint32_t)(os_double_bits(x) >> 32); }
/* the upper half alone: a number of few digits, whose products are exact */
static inline double os_double_short(double x) { return os_bits_double(os_double_bits(x) & 0xffffffff00000000u); }

/* ---- sine, cosine, tangent ---- */

/* x less its quarter turns, as rest[0] + rest[1], within an eighth of a turn; how many they were */
static inline int os_quarter_turns(double x, double rest[2])
{
    if (!(fabs(x) < 1e5)) x = fmod(x, 6.283185307179586);     /* (no angle of the games: any answer will do that is always the same) */
    double n = x * 6.36619772367581382433e-01 + 6755399441055744.0;
    n -= 6755399441055744.0;                                  /* the nearest whole number */
    /* a quarter turn in pieces of 33 bits, taken off one after another as far as the bits lost ask */
    double r = x - n * 1.57079632673412561417e+00, w = n * 6.07710050650619224932e-11, t;
    const int size = (int)(os_double_top(x) >> 20 & 0x7ff);
    rest[0] = r - w;
    if (size - (int)(os_double_top(rest[0]) >> 20 & 0x7ff) > 16) {
        t = r; w = n * 6.07710050630396597660e-11; r = t - w;
        w = n * 2.02226624879595063154e-21 - ((t - r) - w);
        rest[0] = r - w;
        if (size - (int)(os_double_top(rest[0]) >> 20 & 0x7ff) > 49) {
            t = r; w = n * 2.02226624871116645580e-21; r = t - w;
            w = n * 8.47842766036889956997e-32 - ((t - r) - w);
            rest[0] = r - w;
        }
    }
    rest[1] = (r - rest[0]) - w;
    return n == n ? (int)n : 0;
}

/* within an eighth of a turn, the angle x + y */
static inline double os_sin_near(double x, double y)
{
    const double z = x * x, w = z * z, v = z * x;
    const double r = 8.33333333332248946124e-03 + z * (-1.98412698298579493134e-04 + z * 2.75573137070700676789e-06)
                   + z * w * (-2.50507602534068634195e-08 + z * 1.58969099521155010221e-10);
    return x - ((z * (0.5 * y - v * r) - y) - v * -1.66666666666666324348e-01);
}
static inline double os_cos_near(double x, double y)
{
    const double z = x * x, w = z * z;
    const double r = z * (4.16666666666666019037e-02 + z * (-1.38888888888741095749e-03 + z * 2.48015872894767294178e-05))
                   + w * w * (-2.75573143513906633035e-07 + z * (2.08757232129817482790e-09 + z * -1.13596475577881948265e-11));
    const double half = 0.5 * z, one = 1.0 - half;
    return one + (((1.0 - one) - half) + (z * r - x * y));
}

static inline double os_sin(double x)
{
    double r[2] = { x, 0.0 };
    const int n = fabs(x) < 0.785398163397448 ? 0 : os_quarter_turns(x, r);
    const double s = n & 1 ? os_cos_near(r[0], r[1]) : os_sin_near(r[0], r[1]);
    return n & 2 ? -s : s;
}
static inline double os_cos(double x)
{
    double r[2] = { x, 0.0 };
    const int n = fabs(x) < 0.785398163397448 ? 0 : os_quarter_turns(x, r);
    const double s = n & 1 ? os_sin_near(r[0], r[1]) : os_cos_near(r[0], r[1]);
    return (n + 1) & 2 ? -s : s;
}

static inline double os_tan(double x)
{
    if (x == 0.0) return x;                                               /* (-0 too) */
    double r[2] = { x, 0.0 };
    const int n = fabs(x) < 0.785398163397448 ? 0 : os_quarter_turns(x, r);
    const int odd = n & 1, minus = r[0] < 0.0, big = fabs(r[0]) >= 0.6744;
    double y = r[1];
    x = r[0];
    if (big) {
        if (minus) { x = -x; y = -y; }
        x = (7.85398163397448278999e-01 - x) + (3.06161699786838301793e-17 - y);
        y = 0.0;
    }
    const double z = x * x, w = z * z, cube = z * x;
    const double a = 1.33333333333201242699e-01 + w * (2.18694882948595424599e-02 + w * (3.59207910759131235356e-03
                   + w * (5.88041240820264096874e-04 + w * (7.81794442939557092300e-05 + w * -1.85586374855275456654e-05))));
    const double b = z * (5.39682539762260521377e-02 + w * (8.86323982359930005737e-03 + w * (1.45620945432529025516e-03
                   + w * (2.46463134818469906812e-04 + w * (7.14072491382608190305e-05 + w * 2.59073051863633712884e-05)))));
    const double more = y + z * (cube * (a + b) + y) + cube * 3.33333333333334091986e-01, all = x + more;
    if (big) {
        const double one = odd ? -1.0 : 1.0, v = one - 2.0 * (x + (more - all * all / (all + one)));
        return minus ? -v : v;
    }
    if (!odd) return all;
    const double top = os_double_short(all), low = more - (top - x), t = -1.0 / all, t0 = os_double_short(t);
    return t0 + t * (1.0 + t0 * top + t0 * low);
}

/* ---- and back to an angle ---- */

static inline double os_atan(double x)
{
    static const double hi[4] = { 4.63647609000806093515e-01, 7.85398163397448278999e-01, 9.82793723247329054082e-01, 1.57079632679489655800e+00 };
    static const double lo[4] = { 2.26987774529616870924e-17, 3.06161699786838301793e-17, 1.39033110312309984516e-17, 6.12323399573676603587e-17 };
    const int minus = x < 0.0;
    const double size = fabs(x);
    int from = -1;
    if (x != x) return x;
    if (size >= 73786976294838206464.0) return minus ? -hi[3] : hi[3];     /* 2^66 */
    if (size >= 0.4375) {
        x = size;
        if (x < 0.6875)      { from = 0; x = (2.0 * x - 1.0) / (2.0 + x); }
        else if (x < 1.1875) { from = 1; x = (x - 1.0) / (x + 1.0); }
        else if (x < 2.4375) { from = 2; x = (x - 1.5) / (1.0 + 1.5 * x); }
        else                 { from = 3; x = -1.0 / x; }
    } else if (size < 7.450580596923828125e-09) return x;                  /* 2^-27 */
    const double z = x * x, w = z * z;
    const double a = z * (3.33333333333329318027e-01 + w * (1.42857142725034663711e-01 + w * (9.09088713343650656196e-02
                   + w * (6.66107313738753120669e-02 + w * (4.97687799461593236017e-02 + w * 1.62858201153657823623e-02)))));
    const double b = w * (-1.99999999998764832476e-01 + w * (-1.11111104054623557880e-01 + w * (-7.69187620504482999495e-02
                   + w * (-5.83357013379057348645e-02 + w * -3.65315727442169155270e-02))));
    if (from < 0) return x - x * (a + b);
    const double angle = hi[from] - ((x * (a + b) - lo[from]) - x);
    return minus ? -angle : angle;
}

static inline double os_atan2(double y, double x)
{
    const double pi = 3.1415926535897931160e+00, pi_low = 1.2246467991473531772e-16;
    const int down = signbit(y) != 0, back = signbit(x) != 0;
    if (x != x || y != y) return x + y;
    if (y == 0.0) return back ? (down ? -pi : pi) : y;
    if (x == 0.0) return down ? -pi / 2.0 : pi / 2.0;
    if (isinf(x)) {
        const double a = isinf(y) ? (back ? 3.0 * pi / 4.0 : pi / 4.0) : back ? pi : 0.0;
        return down ? -a : a;
    }
    /* (more than 2^64 times the other: straight up, or nothing) */
    const int apart = (int)(os_double_top(y) >> 20 & 0x7ff) - (int)(os_double_top(x) >> 20 & 0x7ff);
    if (apart > 64) return down ? -pi / 2.0 : pi / 2.0;
    const double a = back && apart < -64 ? 0.0 : os_atan(fabs(y / x));
    if (!back) return down ? -a : a;
    return down ? (a - pi_low) - pi : pi - (a - pi_low);
}

static inline double os_acos_part(double z)
{
    const double p = z * (1.66666666666666657415e-01 + z * (-3.25565818622400915405e-01 + z * (2.01212532134862925881e-01
                   + z * (-4.00555345006794114027e-02 + z * (7.91534994289814532176e-04 + z * 3.47933107596021167570e-05)))));
    const double q = 1.0 + z * (-2.40339491173441421878e+00 + z * (2.02094576023350569471e+00
                   + z * (-6.88283971605453293030e-01 + z * 7.70381505559019352791e-02)));
    return p / q;
}
static inline double os_acos(double x)
{
    const double half_pi = 1.57079632679489655800e+00, low = 6.12323399573676603587e-17;
    if (!(fabs(x) < 1.0)) return x == 1.0 ? 0.0 : x == -1.0 ? 2.0 * half_pi : (x - x) / (x - x);
    if (fabs(x) < 0.5) return half_pi - (x - (low - x * os_acos_part(x * x)));
    const double z = (1.0 - fabs(x)) * 0.5, s = sqrt(z);
    if (x < 0.0) return 2.0 * (half_pi - (s + (os_acos_part(z) * s - low)));
    const double top = os_double_short(s), c = (z - top * top) / (s + top);
    return 2.0 * (top + (os_acos_part(z) * s + c));
}

/* ---- powers ---- */

static inline double os_exp(double x)
{
    if (x != x) return x;
    if (x > 709.782712893383973096) return HUGE_VAL;
    if (x < -745.13321910194110842) return 0.0;
    if (fabs(x) < 3.725290298461914e-09) return 1.0 + x;                   /* 2^-28 */
    double hi = x, lo = 0.0;
    int k = 0;
    if (fabs(x) > 0.34657359027997264) {                                   /* half the logarithm of 2 */
        k = fabs(x) >= 1.0397207708399179 ? (int)(1.44269504088896338700e+00 * x + (x < 0.0 ? -0.5 : 0.5)) : x < 0.0 ? -1 : 1;
        hi = x - k * 6.93147180369123816490e-01;
        lo = k * 1.90821492927058770002e-10;
        x = hi - lo;
    }
    const double z = x * x;
    const double c = x - z * (1.66666666666666019037e-01 + z * (-2.77777777770155933842e-03 + z * (6.61375632143793436117e-05
                   + z * (-1.65339022054652515390e-06 + z * 4.13813679705723846039e-08))));
    const double y = 1.0 + ((x * c / (2.0 - c) - lo) + hi);
    return k ? ldexp(y, k) : y;
}

static inline double os_log(double x)
{
    if (!(x > 0.0) || isinf(x)) return x == 0.0 ? -HUGE_VAL : x > 0.0 || x != x ? x : (x - x) / (x - x);
    int k = 0;
    if (x < 2.2250738585072014e-308) { x *= 18014398509481984.0; k = -54; }
    uint32_t top = os_double_top(x);
    k += (int)(top >> 20) - 1023;
    top &= 0xfffff;
    const uint32_t up = (top + 0x95f64) & 0x100000;                        /* x between the halved root of 2 and the root */
    k += (int)(up >> 20);
    x = os_bits_double((uint64_t)(top | (up ^ 0x3ff00000)) << 32 | (os_double_bits(x) & 0xffffffffu));
    const double f = x - 1.0, s = f / (2.0 + f), z = s * s, w = z * z, half = 0.5 * f * f, dk = (double)k;
    const double a = w * (3.999999999940941908e-01 + w * (2.222219843214978396e-01 + w * 1.531383769920937332e-01));
    const double b = z * (6.666666666666735130e-01 + w * (2.857142874366239149e-01 + w * (1.818357216161805012e-01 + w * 1.479819860511658591e-01)));
    return dk * 6.93147180369123816490e-01 - ((half - (s * (half + (a + b)) + dk * 1.90821492927058770002e-10)) - f);
}

static inline double os_pow(double x, double y)
{
    if (y == 0.0 || x == 1.0) return 1.0;
    if (x != x || y != y) return x + y;
    /* a number below nothing has whole powers alone, and the odd ones are below nothing too */
    const double size = fabs(y);
    const int whole = size >= 4503599627370496.0 || floor(size) == size;
    const int odd = whole && size < 9007199254740992.0 && fmod(size, 2.0) == 1.0;
    double ax = fabs(x);
    if (isinf(y)) return ax == 1.0 ? 1.0 : (ax > 1.0) == (y > 0.0) ? HUGE_VAL : 0.0;
    if (y == 1.0) return x;
    if (y == -1.0) return 1.0 / x;
    if (y == 2.0) return x * x;
    if (y == 0.5 && x > 0.0) return sqrt(x);
    if (ax == 0.0 || isinf(ax) || ax == 1.0) {
        const double z = y < 0.0 ? 1.0 / ax : ax;
        return signbit(x) ? (ax == 1.0 && !whole ? (x - x) / (x - x) : odd ? -z : z) : z;
    }
    if (x < 0.0 && !whole) return (x - x) / (x - x);
    const double sign = x < 0.0 && odd ? -1.0 : 1.0;

    /* t1 + t2 = the logarithm to base 2 of ax, t1 of few digits */
    double t1, t2, t, u, v, z;
    if (size > 2147483648.0) {
        if (size > 18446744073709551616.0 || ax < 0.99999904632568359375 || ax > 1.00000095367431640625)
            return (ax > 1.0) == (y > 0.0) ? sign * HUGE_VAL : sign * 0.0;
        t = ax - 1.0;                                                      /* so near 1 that four terms do */
        const double w = (t * t) * (0.5 - t * (0.3333333333333333333333 - t * 0.25));
        u = 1.44269502162933349609e+00 * t;
        v = t * 1.92596299112661746887e-08 - w * 1.44269504088896338700e+00;
        t1 = os_double_short(u + v);
        t2 = v - (t1 - u);
    } else {
        int n = 0;
        if (ax < 2.2250738585072014e-308) { ax *= 9007199254740992.0; n = -53; }
        uint32_t top = os_double_top(ax);
        n += (int)(top >> 20) - 0x3ff;
        const uint32_t part = top & 0xfffff;
        const int k = part > 0x3988e && part < 0xbb67a;                    /* beside 1 or beside 1.5 */
        top = part | 0x3ff00000;
        if (part >= 0xbb67a) { n++; top -= 0x00100000; }
        ax = os_bits_double((uint64_t)top << 32 | (os_double_bits(ax) & 0xffffffffu));
        const double base = k ? 1.5 : 1.0, base_h = k ? 5.84962487220764160156e-01 : 0.0, base_l = k ? 1.35003920212974897128e-08 : 0.0;
        /* s = (ax - base) / (ax + base) as s_h + s_l */
        u = ax - base;
        v = 1.0 / (ax + base);
        const double s = u * v, s_h = os_double_short(s);
        const double sum_h = os_bits_double((uint64_t)(((top >> 1) | 0x20000000) + 0x00080000 + ((uint32_t)k << 18)) << 32);
        const double sum_l = ax - (sum_h - base);
        const double s_l = v * ((u - s_h * sum_h) - s_h * sum_l);
        double q = s * s;
        double r = q * q * (5.99999999999994648725e-01 + q * (4.28571428578550184252e-01 + q * (3.33333329818377432918e-01
                 + q * (2.72728123808534006489e-01 + q * (2.30660745775561754067e-01 + q * 2.06975017800338417784e-01)))));
        r += s_l * (s_h + s);
        q = s_h * s_h;
        const double l_h = os_double_short(3.0 + q + r), l_l = r - ((l_h - 3.0) - q);
        u = s_h * l_h;
        v = s_l * l_h + l_l * s;
        const double p_h = os_double_short(u + v), p_l = v - (p_h - u);
        const double z_h = 9.61796700954437255859e-01 * p_h;
        const double z_l = -7.02846165095275826516e-09 * p_h + p_l * 9.61796693925975554329e-01 + base_l;
        t = (double)n;
        t1 = os_double_short(((z_h + z_l) + base_h) + t);
        t2 = z_l - (((t1 - t) - base_h) - z_h);
    }

    /* times y, y in two halves as well; then 2 to that */
    const double y1 = os_double_short(y), p_l = (y - y1) * t1 + y * t2;
    double p_h = y1 * t1;
    z = p_l + p_h;
    if (z > 1024.0 || (z == 1024.0 && p_l + 8.0085662595372944372e-17 > z - p_h)) return sign * HUGE_VAL;
    if (z < -1075.0 || (z == -1075.0 && p_l <= z - p_h)) return sign * 0.0;
    int n = 0;
    if (fabs(z) > 0.5) {
        n = (int)(z < 0.0 ? z - 0.5 : z + 0.5);
        p_h -= (double)n;
    }
    t = os_double_short(p_l + p_h);
    u = t * 6.93147182464599609375e-01;
    v = (p_l - (t - p_h)) * 6.93147180559945286227e-01 + t * -1.90465429995776804525e-09;
    z = u + v;
    const double w = v - (z - u);
    t = z * z;
    t1 = z - t * (1.66666666666666019037e-01 + t * (-2.77777777770155933842e-03 + t * (6.61375632143793436117e-05
           + t * (-1.65339022054652515390e-06 + t * 4.13813679705723846039e-08))));
    const double r = (z * t1) / (t1 - 2.0) - (w + z * w);
    return sign * ldexp(1.0 - (r - z), n);
}

/* the length of a line on the ground: the root of the two squares, as the games take it */
static inline double os_hypot(double x, double y) { return sqrt(x * x + y * y); }

/* ---- the lesser and the greater: of +0 and -0 a library may give either ---- */
static inline double os_fmin(double a, double b) { return b != b || a < b || (a == b && signbit(a)) ? a : b; }
static inline double os_fmax(double a, double b) { return b != b || a > b || (a == b && !signbit(a)) ? a : b; }

/* the names of C from here on */
#undef sin
#undef cos
#undef tan
#undef atan
#undef atan2
#undef acos
#undef exp
#undef log
#undef exp2
#undef pow
#undef hypot
#undef fmin
#undef fmax
#undef sinf
#undef cosf
#undef tanf
#undef atanf
#undef atan2f
#undef acosf
#undef expf
#undef logf
#undef powf
#undef hypotf
#undef fminf
#undef fmaxf
#define sin(x)       os_sin(x)
#define cos(x)       os_cos(x)
#define tan(x)       os_tan(x)
#define atan(x)      os_atan(x)
#define atan2(y, x)  os_atan2(y, x)
#define acos(x)      os_acos(x)
#define exp(x)       os_exp(x)
#define log(x)       os_log(x)
#define exp2(x)      os_pow(2.0, x)
#define pow(x, y)    os_pow(x, y)
#define hypot(x, y)  os_hypot(x, y)
#define fmin(a, b)   os_fmin(a, b)
#define fmax(a, b)   os_fmax(a, b)
#define sinf(x)      ((float)os_sin((double)(x)))
#define cosf(x)      ((float)os_cos((double)(x)))
#define tanf(x)      ((float)os_tan((double)(x)))
#define atanf(x)     ((float)os_atan((double)(x)))
#define atan2f(y, x) ((float)os_atan2((double)(y), (double)(x)))
#define acosf(x)     ((float)os_acos((double)(x)))
#define expf(x)      ((float)os_exp((double)(x)))
#define logf(x)      ((float)os_log((double)(x)))
#define powf(x, y)   ((float)os_pow((double)(x), (double)(y)))
#define hypotf(x, y) ((float)os_hypot((double)(x), (double)(y)))
#define fminf(a, b)  ((float)os_fmin((double)(a), (double)(b)))
#define fmaxf(a, b)  ((float)os_fmax((double)(a), (double)(b)))

#endif
