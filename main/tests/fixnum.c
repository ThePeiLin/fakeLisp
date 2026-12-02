#include <fakeLisp/utils.h>
#include <fakeLisp/vm.h>

#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static int checks = 0;
static int failures = 0;

#define CHECK(COND, ...)                                                       \
    do {                                                                       \
        ++checks;                                                              \
        if (!(COND)) {                                                         \
            ++failures;                                                        \
            printf("FAILED: ");                                                \
            printf(__VA_ARGS__);                                               \
            printf(" (line %d)\n", __LINE__);                                  \
        }                                                                      \
    } while (0)

static void check_fix_value(int64_t i) {
    FklVMvalue *v = FKL_MAKE_VM_FIX(i);

    CHECK(FKL_IS_FIX(v), "FKL_IS_FIX(%" PRId64 ")", i);
    CHECK(!FKL_IS_PTR(v), "fix %" PRId64 " is not a pointer", i);
    CHECK(!FKL_IS_F64(v), "fix %" PRId64 " is not f64", i);
    CHECK(FKL_GET_TAG(v) == FKL_TAG_FIX, "fix %" PRId64 " has FKL_TAG_FIX", i);
    CHECK((((uintptr_t)v) & (uintptr_t)FKL_TAG_MASK) == FKL_TAG_FIX,
            "fix %" PRId64 " has the low tag bits of FKL_TAG_FIX",
            i);
    CHECK(((uintptr_t)v >> FKL_LT_HI16_SHIFT) == 0,
            "fix %" PRId64 " leaves the NaN-boxing high bits clear",
            i);
    CHECK(FKL_GET_FIX(v) == i, "FKL_GET_FIX(%" PRId64 ")", i);
    CHECK(fklIsVMint(v), "fklIsVMint(%" PRId64 ")", i);
    CHECK(fklIsVMnumber(v), "fklIsVMnumber(%" PRId64 ")", i);
}

static void check_f64_value(double d) {
    FklVMvalue *v = fklCreateVMvalueF64(NULL, d);

    CHECK(FKL_IS_F64(v), "FKL_IS_F64(%g)", d);
    CHECK(FKL_GET_TAG(v) == FKL_TAG_F64, "FKL_GET_TAG(%g) == FKL_TAG_F64", d);
    CHECK(!FKL_IS_FIX(v), "f64 %g is not a fix-int", d);
    CHECK(!fklIsVMint(v), "f64 %g is not an integer", d);
    CHECK(fklIsVMnumber(v), "fklIsVMnumber(%g)", d);
    CHECK(((uintptr_t)v >> FKL_LT_HI16_SHIFT) != 0,
            "f64 %g sets the NaN-boxing high bits",
            d);

    double got = FKL_VM_F64(v);
    if (isnan(d))
        CHECK(isnan(got), "f64 %g round trips as NaN", d);
    else if (d == 0.0)
        CHECK(signbit(got) == signbit(d), "f64 %g preserves its zero sign", d);
    else if (isinf(d))
        CHECK(isinf(got) && signbit(got) == signbit(d),
                "f64 %g round trips as infinity",
                d);
    else
        CHECK(got == d, "f64 %g round trips", d);
}

static void check_bigint(FklVMvalue *v, const char *what) {
    CHECK(FKL_IS_BIGINT(v), "%s is a big-int", what);
    CHECK(!FKL_IS_FIX(v), "%s is not a fix-int", what);
    CHECK(FKL_IS_PTR(v), "%s is a heap object", what);
    CHECK(FKL_GET_TAG(v) == FKL_TAG_PTR, "%s has FKL_TAG_PTR", what);
    CHECK(fklIsVMint(v), "%s is an integer", what);
    CHECK(fklIsVMnumber(v), "%s is a number", what);
}

int main(void) {
    /* --- fix-int layout ------------------------------------------------ */
    CHECK(FKL_UNUSED_HI_BITS == 16, "NaN-boxing reserves 16 high bits");
    CHECK(FKL_LT_HI16_SHIFT == 48, "NaN-boxing high bits start at bit 48");
    CHECK(FKL_FIX_INT_BITS == 45, "fix-int has 45 value bits");
    CHECK(FKL_FIX_INT_MAX == (INT64_C(1) << 44) - 1,
            "FKL_FIX_INT_MAX is 2^44 - 1");
    CHECK(FKL_FIX_INT_MIN == -(INT64_C(1) << 44), "FKL_FIX_INT_MIN is -2^44");

    /* --- fix-int creation and round trip ------------------------------- */
    static const int64_t fix_values[] = {
        0,
        1,
        -1,
        2,
        -2,
        INT8_MIN,
        INT8_MAX,
        FKL_I24_MIN,
        FKL_I24_MAX,
        FKL_I24_MIN - 1,
        FKL_I24_MAX + 1,
        FKL_FIX_INT_MAX - 1,
        FKL_FIX_INT_MAX,
        FKL_FIX_INT_MIN + 1,
        FKL_FIX_INT_MIN,
    };
    for (size_t i = 0; i < sizeof(fix_values) / sizeof(fix_values[0]); ++i)
        check_fix_value(fix_values[i]);

    CHECK(!FKL_IS_FIX(FKL_VM_NIL), "nil is not a fix-int");
    CHECK(!FKL_IS_FIX(FKL_MAKE_VM_CHR('A')), "char is not a fix-int");
    CHECK(!FKL_IS_FIX(FKL_VM_TRUE) || FKL_GET_FIX(FKL_VM_TRUE) == 1,
            "the true value keeps its fix-int representation");

    /* --- f64 must never look like a fix-int ---------------------------- */
    static const double f64_values[] = {
        0.0,
        -0.0,
        1.0,
        -1.0,
        1.5,
        -1.5,
        (double)FKL_FIX_INT_MAX,
        (double)FKL_FIX_INT_MIN,
        DBL_MAX,
        -DBL_MAX,
        DBL_MIN,
        -DBL_MIN,
        INFINITY,
        -INFINITY,
        NAN,
    };
    for (size_t i = 0; i < sizeof(f64_values) / sizeof(f64_values[0]); ++i)
        check_f64_value(f64_values[i]);

    /* --- fix-int creation threshold ------------------------------------ */
    CHECK(fklMakeVMint(NULL, FKL_FIX_INT_MAX)
                    == FKL_MAKE_VM_FIX(FKL_FIX_INT_MAX),
            "fklMakeVMint keeps FKL_FIX_INT_MAX as a fix-int");
    CHECK(fklMakeVMint(NULL, FKL_FIX_INT_MIN)
                    == FKL_MAKE_VM_FIX(FKL_FIX_INT_MIN),
            "fklMakeVMint keeps FKL_FIX_INT_MIN as a fix-int");
    CHECK(fklMakeVMintU(NULL, (uint64_t)FKL_FIX_INT_MAX)
                    == FKL_MAKE_VM_FIX(FKL_FIX_INT_MAX),
            "fklMakeVMintU keeps FKL_FIX_INT_MAX as a fix-int");
    CHECK(fklMakeVMintD(NULL, (double)FKL_FIX_INT_MAX)
                    == FKL_MAKE_VM_FIX(FKL_FIX_INT_MAX),
            "fklMakeVMintD keeps FKL_FIX_INT_MAX as a fix-int");
    CHECK(fklMakeVMintD(NULL, (double)FKL_FIX_INT_MIN)
                    == FKL_MAKE_VM_FIX(FKL_FIX_INT_MIN),
            "fklMakeVMintD keeps FKL_FIX_INT_MIN as a fix-int");

    /* --- fix-int addition overflow detection --------------------------- */
    CHECK(!fklIsFixAddOverflow(0, 0), "0 + 0 does not overflow");
    CHECK(!fklIsFixAddOverflow(FKL_FIX_INT_MAX, 0),
            "FKL_FIX_INT_MAX + 0 does not overflow");
    CHECK(!fklIsFixAddOverflow(FKL_FIX_INT_MIN, 0),
            "FKL_FIX_INT_MIN + 0 does not overflow");
    CHECK(fklIsFixAddOverflow(FKL_FIX_INT_MAX, 1),
            "FKL_FIX_INT_MAX + 1 overflows");
    CHECK(fklIsFixAddOverflow(FKL_FIX_INT_MIN, -1),
            "FKL_FIX_INT_MIN - 1 overflows");
    CHECK(fklIsFixAddOverflow(FKL_FIX_INT_MAX, FKL_FIX_INT_MAX),
            "FKL_FIX_INT_MAX + FKL_FIX_INT_MAX overflows");
    CHECK(fklIsFixAddOverflow(FKL_FIX_INT_MIN, FKL_FIX_INT_MIN),
            "FKL_FIX_INT_MIN + FKL_FIX_INT_MIN overflows");
    CHECK(!fklIsFixAddOverflow(FKL_FIX_INT_MAX, FKL_FIX_INT_MIN),
            "FKL_FIX_INT_MAX + FKL_FIX_INT_MIN does not overflow");

    /* --- fix-int multiplication overflow detection --------------------- */
    {
        static const struct {
            int64_t a;
            int64_t b;
            int overflow;
        } mul_cases[] = {
            { 0, 0, 0 },
            { 0, FKL_FIX_INT_MAX, 0 },
            { 0, FKL_FIX_INT_MIN, 0 },
            { FKL_FIX_INT_MAX, 0, 0 },
            { FKL_FIX_INT_MIN, 0, 0 },
            { 1, 1, 0 },
            { -1, 1, 0 },
            { 1, -1, 0 },
            { -1, -1, 0 },
            { FKL_FIX_INT_MAX, 1, 0 },
            { FKL_FIX_INT_MAX, -1, 0 },
            { FKL_FIX_INT_MIN, 1, 0 },
            { FKL_FIX_INT_MIN, -1, 1 },
            { 1, FKL_FIX_INT_MAX, 0 },
            { -1, FKL_FIX_INT_MAX, 0 },
            { 1, FKL_FIX_INT_MIN, 0 },
            { -1, FKL_FIX_INT_MIN, 1 },
            { 2, FKL_FIX_INT_MAX, 1 },
            { FKL_FIX_INT_MAX, 2, 1 },
            { -2, FKL_FIX_INT_MAX, 1 },
            { FKL_FIX_INT_MAX, -2, 1 },
            { 2, FKL_FIX_INT_MIN, 1 },
            { FKL_FIX_INT_MIN, 2, 1 },
            { -2, FKL_FIX_INT_MIN, 1 },
            { FKL_FIX_INT_MIN, -2, 1 },
            { FKL_FIX_INT_MAX, FKL_FIX_INT_MAX, 1 },
            { FKL_FIX_INT_MAX, FKL_FIX_INT_MIN, 1 },
            { FKL_FIX_INT_MIN, FKL_FIX_INT_MAX, 1 },
            { FKL_FIX_INT_MIN, FKL_FIX_INT_MIN, 1 },
            { INT64_C(1) << 43, 2, 1 },
            { -(INT64_C(1) << 43), 2, 0 },
            { INT64_C(1) << 43, -2, 0 },
            { -(INT64_C(1) << 43), -2, 1 },
            { INT64_C(1) << 43, 1, 0 },
            { -(INT64_C(1) << 43), 1, 0 },
            { INT64_C(1) << 43, -1, 0 },
            { -(INT64_C(1) << 43), -1, 0 },
            { INT64_C(1) << 22, INT64_C(1) << 22, 1 },
            { -(INT64_C(1) << 22), INT64_C(1) << 22, 0 },
            { INT64_C(1) << 22, -(INT64_C(1) << 22), 0 },
            { -(INT64_C(1) << 22), -(INT64_C(1) << 22), 1 },
            { (INT64_C(1) << 22) - 1, INT64_C(1) << 22, 0 },
            { -((INT64_C(1) << 22) - 1), INT64_C(1) << 22, 0 },
            { -((INT64_C(1) << 22) + 1), INT64_C(1) << 22, 1 },
            { (INT64_C(1) << 22) + 1, -(INT64_C(1) << 22), 1 },
            { INT64_C(1) << 22, -((INT64_C(1) << 22) + 1), 1 },
            { -(INT64_C(1) << 22), (INT64_C(1) << 22) + 1, 1 },
            { 2, -(INT64_C(1) << 43), 0 },
            { -2, INT64_C(1) << 43, 0 },
            { 2, -((INT64_C(1) << 43) + 1), 1 },
            { -2, (INT64_C(1) << 43) + 1, 1 },
            { -1, -FKL_FIX_INT_MAX, 0 },
            { -FKL_FIX_INT_MAX, -1, 0 },
            { -(INT64_C(1) << 22), -((INT64_C(1) << 22) - 1), 0 },
            { -((INT64_C(1) << 22) + 1), -(INT64_C(1) << 22), 1 },
            { INT64_C(1) << 22, -((INT64_C(1) << 22) - 1), 0 },
        };

        for (size_t i = 0; i < sizeof(mul_cases) / sizeof(mul_cases[0]); ++i) {
            int got = fklIsFixMulOverflow(mul_cases[i].a, mul_cases[i].b);
            CHECK(got == mul_cases[i].overflow,
                    "%" PRId64 " * %" PRId64 " overflow: expected %d, got %d",
                    mul_cases[i].a,
                    mul_cases[i].b,
                    mul_cases[i].overflow,
                    got);
        }
    }

    FklVMgc *gc = fklCreateVMgc(NULL);
    CHECK(gc != NULL, "create gc");
    if (gc == NULL)
        return 1;

    FklVM *vm = fklCreateVM(NULL, gc);
    CHECK(vm != NULL, "create vm");
    if (vm == NULL) {
        fklDestroyVMgc(gc);
        return 1;
    }

    /* --- values just outside the fix-int range become big-ints --------- */
    {
        FklVMvalue *r = fklMakeVMint(vm, FKL_FIX_INT_MAX + 1);
        check_bigint(r, "fklMakeVMint(FKL_FIX_INT_MAX + 1)");
        CHECK(fklVMbigIntToI(FKL_VM_BI(r)) == FKL_FIX_INT_MAX + 1,
                "fklMakeVMint(FKL_FIX_INT_MAX + 1) value");

        r = fklMakeVMint(vm, FKL_FIX_INT_MIN - 1);
        check_bigint(r, "fklMakeVMint(FKL_FIX_INT_MIN - 1)");
        CHECK(fklVMbigIntToI(FKL_VM_BI(r)) == FKL_FIX_INT_MIN - 1,
                "fklMakeVMint(FKL_FIX_INT_MIN - 1) value");

        r = fklMakeVMintU(vm, (uint64_t)FKL_FIX_INT_MAX + 1);
        check_bigint(r, "fklMakeVMintU(FKL_FIX_INT_MAX + 1)");
        CHECK(fklVMbigIntToU(FKL_VM_BI(r)) == (uint64_t)FKL_FIX_INT_MAX + 1,
                "fklMakeVMintU(FKL_FIX_INT_MAX + 1) value");

        r = fklMakeVMintD(vm, (double)(FKL_FIX_INT_MAX + 1));
        check_bigint(r, "fklMakeVMintD(FKL_FIX_INT_MAX + 1)");
        CHECK(fklVMbigIntToD(FKL_VM_BI(r)) == (double)(FKL_FIX_INT_MAX + 1),
                "fklMakeVMintD(FKL_FIX_INT_MAX + 1) value");
    }

    /* --- explicit big-int creation ------------------------------------- */
    {
        FklVMvalue *r = fklCreateVMvalueBigIntWithI64(vm, FKL_FIX_INT_MAX + 1);
        check_bigint(r, "bigint(FKL_FIX_INT_MAX + 1)");
        CHECK(fklVMbigIntToI(FKL_VM_BI(r)) == FKL_FIX_INT_MAX + 1,
                "bigint(FKL_FIX_INT_MAX + 1) value");

        r = fklCreateVMvalueBigIntWithI64(vm, FKL_FIX_INT_MIN - 1);
        check_bigint(r, "bigint(FKL_FIX_INT_MIN - 1)");
        CHECK(fklVMbigIntToI(FKL_VM_BI(r)) == FKL_FIX_INT_MIN - 1,
                "bigint(FKL_FIX_INT_MIN - 1) value");

        r = fklCreateVMvalueBigIntWithI64(vm, INT64_MAX);
        check_bigint(r, "bigint(INT64_MAX)");
        CHECK(fklVMbigIntToI(FKL_VM_BI(r)) == INT64_MAX,
                "bigint(INT64_MAX) value");

        r = fklCreateVMvalueBigIntWithI64(vm, INT64_MIN);
        check_bigint(r, "bigint(INT64_MIN)");
        CHECK(fklVMbigIntToI(FKL_VM_BI(r)) == INT64_MIN,
                "bigint(INT64_MIN) value");

        r = fklCreateVMvalueBigIntWithU64(vm, UINT64_MAX);
        check_bigint(r, "bigint(UINT64_MAX)");
        CHECK(fklVMbigIntToU(FKL_VM_BI(r)) == UINT64_MAX,
                "bigint(UINT64_MAX) value");
    }

    /* --- big-int / fix-int boundary helpers ---------------------------- */
    {
        FklBigInt bi;
        fklInitBigIntI(&bi, FKL_FIX_INT_MAX);
        CHECK(!fklIsBigIntGtLtFix(&bi), "FKL_FIX_INT_MAX fits in a fix-int");
        CHECK(fklIsBigIntAddkInFixIntRange(&bi, 0),
                "FKL_FIX_INT_MAX + 0 fits in a fix-int");

        fklSetBigIntI(&bi, FKL_FIX_INT_MAX + 1);
        CHECK(fklIsBigIntGtLtFix(&bi), "FKL_FIX_INT_MAX + 1 exceeds a fix-int");
        CHECK(fklIsBigIntAddkInFixIntRange(&bi, -1),
                "FKL_FIX_INT_MAX + 1 - 1 fits in a fix-int");
        CHECK(!fklIsBigIntAddkInFixIntRange(&bi, 1),
                "FKL_FIX_INT_MAX + 2 exceeds a fix-int");

        fklSetBigIntI(&bi, FKL_FIX_INT_MIN);
        CHECK(!fklIsBigIntGtLtFix(&bi), "FKL_FIX_INT_MIN fits in a fix-int");
        CHECK(fklIsBigIntAddkInFixIntRange(&bi, 0),
                "FKL_FIX_INT_MIN + 0 fits in a fix-int");

        fklSetBigIntI(&bi, FKL_FIX_INT_MIN - 1);
        CHECK(fklIsBigIntGtLtFix(&bi), "FKL_FIX_INT_MIN - 1 exceeds a fix-int");
        CHECK(fklIsBigIntAddkInFixIntRange(&bi, 1),
                "FKL_FIX_INT_MIN - 1 + 1 fits in a fix-int");
        CHECK(!fklIsBigIntAddkInFixIntRange(&bi, -1),
                "FKL_FIX_INT_MIN - 2 exceeds a fix-int");

        fklUninitBigInt(&bi);
    }

    fklDestroyAllVMs(vm);
    fklDestroyVMgc(gc);

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
