/* The program's own functions (common/maths.h) give the same bits on every system: a sum over the
   bits of a million answers each, and the values that have a rule of their own.  No game data. */
#include "common/maths.h"
#include <stdio.h>

static uint64_t g_sum, g_draw;
static void add(double x) { if (x != x) x = 0.0; g_sum = (g_sum ^ os_double_bits(x)) * 0x100000001b3u; g_sum ^= g_sum >> 29; }
/* a number from `from` to `to`, by whole numbers alone until the last step */
static double draw(double from, double to)
{
    g_draw = g_draw * 6364136223846793005u + 1442695040888963407u;
    return from + (to - from) * ((double)(g_draw >> 33) / 2147483648.0);
}

static int g_bad;
static void sum_is(const char *name, uint64_t wanted)
{
    if (g_sum != wanted) { printf("%s: %016llx, not %016llx\n", name, (unsigned long long)g_sum, (unsigned long long)wanted); g_bad++; }
    g_sum = 0; g_draw = 1;
}
static void value_is(const char *name, double x, double wanted)
{
    if (os_double_bits(x) != os_double_bits(wanted) && !(x != x && wanted != wanted)) { printf("%s: %.17g, not %.17g\n", name, x, wanted); g_bad++; }
}

#define ONE(f, from, to, wanted) do { for (int i = 0; i < 1000000; i++) add(f(draw(from, to))); sum_is(#f, wanted); } while (0)
#define TWO(f, a, b, c, d, wanted) do { for (int i = 0; i < 1000000; i++) { const double x = draw(a, b); add(f(x, draw(c, d))); } sum_is(#f, wanted); } while (0)

int main(void)
{
    g_draw = 1;
    ONE(sin, -100.0, 100.0, 0xf8d44d6e2c5f25eeu);
    ONE(cos, -100.0, 100.0, 0x508e829556ae84d2u);
    ONE(tan, -100.0, 100.0, 0x1a3da138e9a31655u);
    ONE(sin, -1e9, 1e9, 0x6fd7303429cb62d7u);
    ONE(atan, -8.0, 8.0, 0x5658e4bc6179df55u);
    ONE(acos, -1.0, 1.0, 0x1921f5b091b04526u);
    ONE(exp, -30.0, 30.0, 0x14caee6bf1c82740u);
    ONE(log, 0.0, 1000.0, 0xdf5a0dd362df2ee5u);
    ONE(exp2, -30.0, 30.0, 0x746e9aa357b3b352u);
    TWO(atan2, -9.0, 9.0, -9.0, 9.0, 0x5f2020cec18a818du);
    TWO(pow, 0.0, 9.0, -90.0, 90.0, 0xff57c760ccf171a5u);
    TWO(hypot, -9.0, 9.0, -9.0, 9.0, 0x0f17f3c9d3b807c5u);

    /* a product and a sum are two operations: joined into one, what is left would not be 0 */
    volatile double a = 1.0 + 1.0 / 134217728.0, b = a * a;
    value_is("a product, then a sum", a * a - b, 0.0);

    const double pi = 3.1415926535897931, inf = HUGE_VAL, none = inf - inf;
    value_is("tan(-0)", tan(-0.0), -0.0);
    value_is("sin(-0)", sin(-0.0), -0.0);
    value_is("cos(0)", cos(0.0), 1.0);
    value_is("sin(inf)", sin(inf), none);
    value_is("atan2(0, -1)", atan2(0.0, -1.0), pi);
    value_is("atan2(-0, -1)", atan2(-0.0, -1.0), -pi);
    value_is("atan2(0, 0)", atan2(0.0, 0.0), 0.0);
    value_is("atan2(1, 0)", atan2(1.0, 0.0), pi / 2.0);
    value_is("acos(1)", acos(1.0), 0.0);
    value_is("acos(-1)", acos(-1.0), pi);
    value_is("acos(1.1)", acos(1.1), none);
    value_is("exp(0)", exp(0.0), 1.0);
    value_is("exp(-800)", exp(-800.0), 0.0);
    value_is("exp(800)", exp(800.0), inf);
    value_is("log(1)", log(1.0), 0.0);
    value_is("log(0)", log(0.0), -inf);
    value_is("log(-1)", log(-1.0), none);
    value_is("pow(0, 0)", pow(0.0, 0.0), 1.0);
    value_is("pow(-0, 0.5)", pow(-0.0, 0.5), 0.0);
    value_is("pow(-2, 3)", pow(-2.0, 3.0), -8.0);
    value_is("pow(-2, 0.3)", pow(-2.0, 0.3), none);
    value_is("pow(2, 10)", pow(2.0, 10.0), 1024.0);
    value_is("pow(2, -1074)", pow(2.0, -1074.0), 4.9406564584124654e-324);
    value_is("exp2(-3)", exp2(-3.0), 0.125);
    value_is("fmin(0, -0)", fmin(0.0, -0.0), -0.0);
    value_is("fmax(-0, 0)", fmax(-0.0, 0.0), 0.0);
    value_is("fmin(1, none)", fmin(1.0, none), 1.0);
    if (!g_bad) printf("the functions of common/maths.h: the same bits as ever\n");
    return g_bad != 0;
}
