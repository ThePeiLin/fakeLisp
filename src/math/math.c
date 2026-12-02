#include <fakeLisp/vm.h>
#include <fakeLisp/zmalloc.h>

#include <threads.h>
#define _USE_MATH_DEFINES
#include <float.h>
#include <math.h>
#include <time.h>

#define TRIM64(X) ((X) & 0xffffffffffffffffu)

static inline uint64_t rotl(uint64_t x, int n) {
    return (x << n) | (TRIM64(x) >> (64 - n));
}

static inline uint64_t next_rand(uint64_t s[4]) {
    uint64_t s0 = s[0];
    uint64_t s1 = s[1];
    uint64_t s2 = s[2] ^ s0;
    uint64_t s3 = s[3] ^ s1;
    uint64_t res = rotl(s1 * 5, 7) * 9;
    s[0] = s0 ^ s3;
    s[1] = s1 ^ s2;
    s[2] = s2 ^ (s1 << 17);
    s[3] = rotl(s3, 45);
    return res;
}

static inline void set_seed(uint64_t s[4], uint64_t n1, uint64_t n2) {
    s[0] = (uint64_t)n1;
    s[1] = 0xff;
    s[2] = (uint64_t)n2;
    s[3] = 0;
    for (int i = 0; i < 16; i++)
        next_rand(s);
}

static int math_srand(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM2(exe, argc, 0, 2);
    FklVMvalue *x = argc > 0 ? FKL_CPROC_GET_ARG(exe, ctx, 0) : NULL;
    FklVMvalue *y = argc > 1 ? FKL_CPROC_GET_ARG(exe, ctx, 1) : NULL;
    int64_t seed1 = 0;
    int64_t seed2 = 0;
    if (x) {
        FKL_CHECK_TYPE(x, fklIsVMint, exe);
        seed1 = fklVMgetInt(x);
        if (y) {
            FKL_CHECK_TYPE(y, fklIsVMint, exe);
            seed2 = fklVMgetInt(y);
        }
        set_seed(exe->rand_state, seed1, seed2);
    } else {
        seed1 = (int64_t)time(NULL);
        seed2 = (int64_t)(uintptr_t)exe;
        set_seed(exe->rand_state, seed1, seed2);
    }
    FKL_CPROC_RETURN(exe,
            ctx,
            fklCreateVMvaluePair(exe,
                    fklMakeVMint(exe, seed1),
                    fklMakeVMint(exe, seed2)));
    return 0;
}

#define FIGS DBL_MANT_DIG
#define SHIFT64_FIG (64 - FIGS)
#define SCALE_FIG (0.5 / ((uint64_t)1 << (FIGS - 1)))
#define INT_TO_DOUBLE(X) ((double)(TRIM64(X) >> SHIFT64_FIG) * SCALE_FIG)

static inline uint64_t project(uint64_t rv, uint64_t n, uint64_t s[4]) {
    if ((n & (n + 1)) == 0)
        return rv & n;
    else {
        uint64_t lim = n;
        lim |= (lim >> 1);
        lim |= (lim >> 2);
        lim |= (lim >> 4);
        lim |= (lim >> 8);
        lim |= (lim >> 16);
        lim |= (lim >> 32);
        FKL_ASSERT((lim & (lim + 1)) == 0 && lim >= n && (lim >> 1) < n);
        while ((rv &= lim) > n)
            rv = next_rand(s);
        return rv;
    }
}

static int math_rand(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM2(exe, argc, 0, 2);
    uint64_t rv;
    int64_t low = 0;
    int64_t up = 0;
    switch (argc) {
    case 0:
        rv = next_rand(exe->rand_state);
        FKL_CPROC_RETURN(exe, ctx, fklCreateVMvalueF64(exe, INT_TO_DOUBLE(rv)));
        return 0;
        break;
    case 1: {
        low = 0;
        FklVMvalue *up_v = FKL_CPROC_GET_ARG(exe, ctx, 0);
        FKL_CHECK_TYPE(up_v, fklIsVMint, exe);
        up = fklVMgetInt(up_v);
        if (up == 0) {
            rv = next_rand(exe->rand_state);
            FKL_CPROC_RETURN(exe, ctx, fklMakeVMint(exe, TRIM64(rv)));
            return 0;
        }
        up -= 1;
    } break;
    case 2: {
        FklVMvalue *low_v = FKL_CPROC_GET_ARG(exe, ctx, 0);
        FklVMvalue *up_v = FKL_CPROC_GET_ARG(exe, ctx, 1);
        FKL_CHECK_TYPE(low_v, fklIsVMint, exe);
        FKL_CHECK_TYPE(up_v, fklIsVMint, exe);
        low = fklVMgetInt(low_v);
        up = fklVMgetInt(up_v);
    } break;
    default:
        FKL_UNREACHABLE();
        break;
    }
    if (low > up)
        FKL_RAISE_BUILTIN_ERROR(FKL_ERR_INVALID_VALUE, exe);
    rv = next_rand(exe->rand_state);
    uint64_t p = project(rv,
            FKL_TYPE_CAST(uint64_t, up) - FKL_TYPE_CAST(uint64_t, low),
            exe->rand_state);
    FKL_CPROC_RETURN(exe, ctx, fklMakeVMint(exe, p + (uint64_t)low));
    return 0;
}

static int math_abs(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, fklIsVMnumber, exe);
    if (FKL_IS_F64(obj)) {
        FKL_CPROC_RETURN(exe,
                ctx,
                fklCreateVMvalueF64(exe, fabs(FKL_VM_F64(obj))));
    } else if (FKL_IS_FIX(obj)) {
        int64_t i = fklAbs(FKL_GET_FIX(obj));
        FKL_CPROC_RETURN(exe,
                ctx,
                i > FKL_FIX_INT_MAX ? fklCreateVMvalueBigIntWithI64(exe, i)
                                    : FKL_MAKE_VM_FIX(i));
    } else {
        FklVMvalue *r = fklCreateVMvalueBigIntWithOther(exe, FKL_VM_BI(obj));
        FKL_VM_BI(r)->num = fklAbs(FKL_VM_BI(r)->num);
        FKL_CPROC_RETURN(exe, ctx, r);
    }
    return 0;
}

static int math_odd_p(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *val = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(val, fklIsVMint, exe);
    int r;
    if (FKL_IS_FIX(val))
        r = FKL_GET_FIX(val) % 2;
    else
        r = fklIsVMbigIntOdd(FKL_VM_BI(val));
    FKL_CPROC_RETURN(exe, ctx, r ? FKL_VM_TRUE : FKL_VM_NIL);
    return 0;
}

static int math_even_p(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *val = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(val, fklIsVMint, exe);
    int r;
    if (FKL_IS_FIX(val))
        r = FKL_GET_FIX(val) % 2 == 0;
    else
        r = fklIsVMbigIntEven(FKL_VM_BI(val));
    FKL_CPROC_RETURN(exe, ctx, r ? FKL_VM_TRUE : FKL_VM_NIL);
    return 0;
}

#define TO_RAD(N) ((N) * (M_PI / 180.0))
#define TO_DEG(N) ((N) * (180.0 / M_PI))

#define SINGLE_ARG_MATH_FUNC(NAME, FUNC)                                       \
    static int math_##NAME(FKL_CPROC_ARGL) {                                   \
        FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);                                 \
        FklVMvalue *num = FKL_CPROC_GET_ARG(exe, ctx, 0);                      \
        FKL_CHECK_TYPE(num, fklIsVMnumber, exe);                               \
        FKL_CPROC_RETURN(exe,                                                  \
                ctx,                                                           \
                fklCreateVMvalueF64(exe, FUNC(fklVMgetDouble(num))));          \
        return 0;                                                              \
    }

SINGLE_ARG_MATH_FUNC(rad, TO_RAD);
SINGLE_ARG_MATH_FUNC(deg, TO_DEG);
SINGLE_ARG_MATH_FUNC(sqrt, sqrt);
SINGLE_ARG_MATH_FUNC(cbrt, cbrt);

SINGLE_ARG_MATH_FUNC(sin, sin);
SINGLE_ARG_MATH_FUNC(cos, cos);
SINGLE_ARG_MATH_FUNC(tan, tan);

SINGLE_ARG_MATH_FUNC(sinh, sinh);
SINGLE_ARG_MATH_FUNC(cosh, cosh);
SINGLE_ARG_MATH_FUNC(tanh, tanh);

SINGLE_ARG_MATH_FUNC(asin, asin);
SINGLE_ARG_MATH_FUNC(acos, acos);
SINGLE_ARG_MATH_FUNC(atan, atan);

SINGLE_ARG_MATH_FUNC(asinh, asinh);
SINGLE_ARG_MATH_FUNC(acosh, acosh);
SINGLE_ARG_MATH_FUNC(atanh, atanh);

SINGLE_ARG_MATH_FUNC(ceil, ceil);
SINGLE_ARG_MATH_FUNC(floor, floor);
SINGLE_ARG_MATH_FUNC(round, round);
SINGLE_ARG_MATH_FUNC(trunc, trunc);

SINGLE_ARG_MATH_FUNC(exp, exp);
SINGLE_ARG_MATH_FUNC(exp2, exp2);
SINGLE_ARG_MATH_FUNC(expm1, expm1);

SINGLE_ARG_MATH_FUNC(log2, log2);
SINGLE_ARG_MATH_FUNC(log10, log10);
SINGLE_ARG_MATH_FUNC(log1p, log1p);

SINGLE_ARG_MATH_FUNC(erf, erf);
SINGLE_ARG_MATH_FUNC(erfc, erfc);
SINGLE_ARG_MATH_FUNC(gamma, tgamma);
SINGLE_ARG_MATH_FUNC(lgamma, lgamma);

#undef SINGLE_ARG_MATH_FUNC

static int math_modf(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *num = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(num, fklIsVMnumber, exe);
    double cdr = 0.0;
    double car = modf(fklVMgetDouble(num), &cdr);
    FKL_CPROC_RETURN(exe,
            ctx,
            fklCreateVMvaluePair(exe,
                    fklCreateVMvalueF64(exe, car),
                    fklCreateVMvalueF64(exe, cdr)));
    return 0;
}

static int math_frexp(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *num = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(num, fklIsVMnumber, exe);
    int32_t cdr = 0;
    double car = frexp(fklVMgetDouble(num), &cdr);
    FKL_CPROC_RETURN(exe,
            ctx,
            fklCreateVMvaluePair(exe,
                    fklCreateVMvalueF64(exe, car),
                    FKL_MAKE_VM_FIX(cdr)));
    return 0;
}

static int math_log(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM2(exe, argc, 1, 2);
    FklVMvalue *x = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FklVMvalue *base = argc > 1 ? FKL_CPROC_GET_ARG(exe, ctx, 1) : NULL;
    FKL_CHECK_TYPE(x, fklIsVMnumber, exe);
    if (base) {
        FKL_CHECK_TYPE(base, fklIsVMnumber, exe);
        double b = fklVMgetDouble(base);
        if (!islessgreater(b, 2.0))
            FKL_CPROC_RETURN(exe,
                    ctx,
                    fklCreateVMvalueF64(exe, log2(fklVMgetDouble(x))));
        else if (!islessgreater(b, 10.0))
            FKL_CPROC_RETURN(exe,
                    ctx,
                    fklCreateVMvalueF64(exe, log10(fklVMgetDouble(x))));
        else
            FKL_CPROC_RETURN(exe,
                    ctx,
                    fklCreateVMvalueF64(exe,
                            log2(fklVMgetDouble(x)) / log2(b)));
    } else
        FKL_CPROC_RETURN(exe,
                ctx,
                fklCreateVMvalueF64(exe, log(fklVMgetDouble(x))));
    return 0;
}

#define DOUBLE_ARG_MATH_FUNC(NAME, FUNC)                                       \
    static int math_##NAME(FKL_CPROC_ARGL) {                                   \
        FKL_CPROC_CHECK_ARG_NUM(exe, argc, 2);                                 \
        FklVMvalue *x = FKL_CPROC_GET_ARG(exe, ctx, 0);                        \
        FklVMvalue *y = FKL_CPROC_GET_ARG(exe, ctx, 1);                        \
        FKL_CHECK_TYPE(x, fklIsVMnumber, exe);                                 \
        FKL_CHECK_TYPE(y, fklIsVMnumber, exe);                                 \
        FKL_CPROC_RETURN(exe,                                                  \
                ctx,                                                           \
                fklCreateVMvalueF64(exe,                                       \
                        FUNC(fklVMgetDouble(x), fklVMgetDouble(y))));          \
        return 0;                                                              \
    }

DOUBLE_ARG_MATH_FUNC(remainder, remainder);
DOUBLE_ARG_MATH_FUNC(hypot, hypot);
DOUBLE_ARG_MATH_FUNC(atan2, atan2);
DOUBLE_ARG_MATH_FUNC(pow, pow);
DOUBLE_ARG_MATH_FUNC(nextafter, nextafter);
DOUBLE_ARG_MATH_FUNC(copysign, copysign);

#undef DOUBLE_ARG_MATH_FUNC

static int math_ldexp(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 2);
    FklVMvalue *x = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FklVMvalue *y = FKL_CPROC_GET_ARG(exe, ctx, 1);
    FKL_CHECK_TYPE(x, fklIsVMnumber, exe);
    FKL_CHECK_TYPE(y, fklIsVMint, exe);
    int i = (int)fklVMgetInt(y);
    double f = ldexp(fklVMgetDouble(x), i);
    FKL_CPROC_RETURN(exe, ctx, fklCreateVMvalueF64(exe, f));
    return 0;
}

#define PREDICATE_FUNC(NAME, FUNC)                                             \
    static int math_##NAME(FKL_CPROC_ARGL) {                                   \
        FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);                                 \
        FklVMvalue *val = FKL_CPROC_GET_ARG(exe, ctx, 0);                      \
        FKL_CHECK_TYPE(val, fklIsVMnumber, exe);                               \
        FKL_CPROC_RETURN(exe,                                                  \
                ctx,                                                           \
                FUNC(fklVMgetDouble(val)) ? FKL_VM_TRUE : FKL_VM_NIL);         \
        return 0;                                                              \
    }

PREDICATE_FUNC(signbit, signbit);
PREDICATE_FUNC(nan_p, isnan);
PREDICATE_FUNC(finite_p, isfinite);
PREDICATE_FUNC(inf_p, isinf);
PREDICATE_FUNC(normal_p, isnormal);

#undef PREDICATE_FUNC

static int math_unordered_p(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 2);
    FklVMvalue *x = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FklVMvalue *y = FKL_CPROC_GET_ARG(exe, ctx, 1);
    FKL_CHECK_TYPE(x, fklIsVMnumber, exe);
    FKL_CHECK_TYPE(y, fklIsVMnumber, exe);
    FKL_CPROC_RETURN(exe,
            ctx,
            isunordered(fklVMgetDouble(x), fklVMgetDouble(y)) ? FKL_VM_TRUE
                                                              : FKL_VM_NIL);
    return 0;
}

struct SymFunc {
    const char *sym;
    const FklVMvalue *v;
    double f64;
} exports_and_func[] = {
    // clang-format off
    {"even?",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("even?",      math_even_p      ), 0.0       },
    {"odd?",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("odd?",       math_odd_p       ), 0.0       },
                    
    {"srand",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("srand",      math_srand       ), 0.0       },
    {"rand",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("rand",       math_rand        ), 0.0       },
                    
    {"sqrt",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("sqrt",       math_sqrt        ), 0.0       },
    {"cbrt",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("cbrt",       math_cbrt        ), 0.0       },
    {"pow",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("pow",        math_pow         ), 0.0       },
    {"hypot",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("hypot",      math_hypot       ), 0.0       },
                    
    {"abs",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("abs",        math_abs         ), 0.0       },
    {"remainder",  (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("remainder",  math_remainder   ), 0.0       },
                    
    {"rad",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("rad",        math_rad         ), 0.0       },
    {"deg",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("deg",        math_deg         ), 0.0       },
                    
    {"asin",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("asin",       math_asin        ), 0.0       },
    {"acos",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("acos",       math_acos        ), 0.0       },
    {"atan",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("atan",       math_atan        ), 0.0       },
    {"atan2",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("atan2",      math_atan2       ), 0.0       },
                    
    {"asinh",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("asinh",      math_asinh       ), 0.0       },
    {"acosh",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("acosh",      math_acosh       ), 0.0       },
    {"atanh",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("atanh",      math_atanh       ), 0.0       },
                    
    {"sinh",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("sinh",       math_sinh        ), 0.0       },
    {"cosh",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("cosh",       math_cosh        ), 0.0       },
    {"tanh",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("tanh",       math_tanh        ), 0.0       },
                    
    {"sin",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("sin",        math_sin         ), 0.0       },
    {"cos",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("cos",        math_cos         ), 0.0       },
    {"tan",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("tan",        math_tan         ), 0.0       },
                    
    {"ceil",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("ceil",       math_ceil        ), 0.0       },
    {"floor",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("floor",      math_floor       ), 0.0       },
    {"trunc",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("trunc",      math_trunc       ), 0.0       },
    {"round",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("round",      math_round       ), 0.0       },
                    
    {"frexp",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("frexp",      math_frexp       ), 0.0       },
    {"ldexp",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("ldexp",      math_ldexp       ), 0.0       },
    {"modf",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("modf",       math_modf        ), 0.0       },
    {"nextafter",  (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("nextafter",  math_nextafter   ), 0.0       },
    {"copysign",   (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("copysign",   math_copysign    ), 0.0       },
                    
    {"log",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("log",        math_log         ), 0.0       },
    {"log2",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("log2",       math_log2        ), 0.0       },
    {"log10",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("log10",      math_log10       ), 0.0       },
    {"log1p",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("log1p",      math_log1p       ), 0.0       },
                    
    {"exp",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("exp",        math_exp         ), 0.0       },
    {"exp2",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("exp2",       math_exp2        ), 0.0       },
    {"expm1",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("expm1",      math_expm1       ), 0.0       },
                    
    {"erf",        (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("erf",        math_erf         ), 0.0       },
    {"erfc",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("erfc",       math_erfc        ), 0.0       },
    {"gamma",      (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("gamma",      math_gamma       ), 0.0       },
    {"lgamma",     (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("lgamma",     math_lgamma      ), 0.0       },
                    
    {"signbit",    (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("signbit",    math_signbit     ), 0.0       },
    {"nan?",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("nan?",       math_nan_p       ), 0.0       },
    {"finite?",    (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("finite?",    math_finite_p    ), 0.0       },
    {"inf?",       (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("inf?",       math_inf_p       ), 0.0       },
    {"normal?",    (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("normal?",    math_normal_p    ), 0.0       },
    {"unordered?", (const FklVMvalue*)&FKL_VM_CPROC_STATIC_INIT("unordered?", math_unordered_p ), 0.0       },

    {"NAN",        NULL,                                                                          NAN,      },
    {"INF",        NULL,                                                                          INFINITY, },
    {"E",          NULL,                                                                          M_E,      },
    {"PI",         NULL,                                                                          M_PI,     },
    {"PI/2",       NULL,                                                                          M_PI_2,   },
    {"PI/4",       NULL,                                                                          M_PI_4,   },
    {"1/PI",       NULL,                                                                          M_1_PI,   },
    {"2/PI",       NULL,                                                                          M_2_PI,   },
    // clang-format on
};

static const size_t EXPORT_NUM =
        sizeof(exports_and_func) / sizeof(struct SymFunc);

FKL_DLL_EXPORT FklVMvalue **_fklExportSymbolInit(FklVM *vm, uint32_t *num) {
    *num = (uint32_t)EXPORT_NUM;
    FklVMvalue **symbols =
            (FklVMvalue **)fklZmalloc(EXPORT_NUM * sizeof(FklVMvalue *));
    FKL_ASSERT(symbols);
    for (size_t i = 0; i < EXPORT_NUM; i++)
        symbols[i] = fklVMaddSymbolCstr(vm, exports_and_func[i].sym);
    return symbols;
}

static void init_constant_once_cb(void) {
    for (uint64_t i = 0; i < EXPORT_NUM; i++) {
        const FklVMvalue *v = exports_and_func[i].v;
        if (v == NULL) {
            exports_and_func[i].v =
                    fklCreateVMvalueF64(NULL, exports_and_func[i].f64);
        }

        FKL_ASSERT(exports_and_func[i].v);
    }
}

FKL_DLL_EXPORT int _fklImportInit(FKL_IMPORT_DLL_INIT_FUNC_ARGS) {
    FKL_ASSERT(count == EXPORT_NUM);

    static once_flag flag = ONCE_FLAG_INIT;
    call_once(&flag, init_constant_once_cb);

    size_t i = 0;
    for (; i < EXPORT_NUM; i++) {
        const FklVMvalue *v = exports_and_func[i].v;
        FklVMvalue *r = NULL;
        if (FKL_IS_CPROC(v)) {
            const FklVMvalueCproc *from = FKL_VM_CPROC(v);
            r = fklCreateVMvalueCproc(exe, from->func, dll, from->name);
        } else if (FKL_IS_F64(v)) {
            r = fklCreateVMvalueF64(exe, FKL_VM_F64(v));
        } else {
            FKL_UNREACHABLE();
        }
        FKL_ASSERT(r);

        values[i] = r;
    }

    return 0;
}

FKL_CHECK_EXPORT_DLL_INIT_FUNC();
FKL_CHECK_IMPORT_DLL_INIT_FUNC();
