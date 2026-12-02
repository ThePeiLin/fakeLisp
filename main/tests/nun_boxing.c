#include <fakeLisp/vm.h>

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

static double double_from_bits(uint64_t bits) {
    union {
        uint64_t u;
        double d;
    } v = { .u = bits };
    return v.d;
}

static uint64_t double_to_bits(double d) {
    union {
        uint64_t u;
        double d;
    } v = { .d = d };
    return v.u;
}

static void check_normal_roundtrip(uint64_t bits, const char *name) {
    double d = double_from_bits(bits);
    FklVMvalue *v = fklCreateVMvalueF64(NULL, d);
    uintptr_t enc = (uintptr_t)v;
    uintptr_t expected = (uintptr_t)(bits + FKL_LT_DOUBLE_BIAS);

    CHECK(FKL_IS_F64(v), "%s is an f64", name);
    CHECK(FKL_GET_TAG(v) == FKL_TAG_F64, "%s has FKL_TAG_F64", name);
    CHECK(!FKL_IS_FIX(v), "%s is not a fix-int", name);
    CHECK(!FKL_IS_PTR(v), "%s is not a pointer", name);
    CHECK(enc >> FKL_LT_HI16_SHIFT,
            "%s sets at least one NaN-boxing high bit",
            name);
    CHECK(enc == expected,
            "%s encodes as raw + bias (0x%016" PRIxPTR " != 0x%016" PRIxPTR ")",
            name,
            enc,
            expected);
    CHECK(double_to_bits(FKL_VM_F64(v)) == bits,
            "%s round trips its exact raw bits",
            name);
}

static void check_nan_canonicalization(uint64_t bits, const char *name) {
    double d = double_from_bits(bits);
    FklVMvalue *v = fklCreateVMvalueF64(NULL, d);
    uintptr_t enc = (uintptr_t)v;

    CHECK(FKL_IS_F64(v), "%s is an f64", name);
    CHECK(FKL_GET_TAG(v) == FKL_TAG_F64, "%s has FKL_TAG_F64", name);
    CHECK(!FKL_IS_FIX(v), "%s is not a fix-int", name);
    CHECK(enc == FKL_LT_CANONICAL_NAN_ENCODED,
            "%s canonicalizes to FKL_LT_CANONICAL_NAN_ENCODED",
            name);
    CHECK(isnan(FKL_VM_F64(v)), "%s decodes as NaN", name);
    CHECK(double_to_bits(FKL_VM_F64(v)) == FKL_LT_CANONICAL_NAN_BITS,
            "%s decodes to the canonical NaN payload",
            name);
}

int main(void) {
    /* --- encoding constants -------------------------------------------- */
    CHECK(FKL_LT_BOXING_BITS == 64, "NaN-boxing uses the full pointer width");
    CHECK(FKL_LT_HI16_SHIFT == 48, "NaN-boxing reserves the top 16 bits");
    CHECK(FKL_LT_DOUBLE_BIAS == (uintptr_t)UINT64_C(0x0001000000000000),
            "the f64 bias is 0x0001000000000000");
    CHECK(FKL_LT_CANONICAL_NAN_BITS == UINT64_C(0x7FF8000000000000),
            "the canonical NaN bits are correct");
    CHECK(FKL_LT_CANONICAL_NAN_ENCODED
                    == (uintptr_t)(FKL_LT_CANONICAL_NAN_BITS
                                   + FKL_LT_DOUBLE_BIAS),
            "the encoded canonical NaN is the canonical bits plus bias");

    /* --- the encoded high-bit boundary --------------------------------- */
    CHECK(!FKL_IS_F64(
                  (const FklVMvalue *)(uintptr_t)UINT64_C(0x0000FFFFFFFFFFFF)),
            "the largest encoding below the f64 range is not an f64");
    CHECK(FKL_IS_F64(
                  (const FklVMvalue *)(uintptr_t)UINT64_C(0x0001000000000000)),
            "the smallest f64 encoding is an f64");
    CHECK(!FKL_IS_F64(
                  (const FklVMvalue *)(uintptr_t)UINT64_C(0x0000000000000000)),
            "zero is not an f64 encoding");
    CHECK(FKL_IS_F64(
                  (const FklVMvalue *)(uintptr_t)UINT64_C(0xFFFFFFFFFFFFFFFF)),
            "the highest encoded value is an f64");
    CHECK(FKL_IS_F64(
                  (const FklVMvalue *)(uintptr_t)FKL_LT_CANONICAL_NAN_ENCODED),
            "the canonical NaN encoding is an f64");

    /* --- fix-int encodings must stay below the f64 range ---------------- */
    {
        uintptr_t fix_max = (uintptr_t)FKL_MAKE_VM_FIX(FKL_FIX_INT_MAX);
        uintptr_t fix_min = (uintptr_t)FKL_MAKE_VM_FIX(FKL_FIX_INT_MIN);
        uintptr_t first_f64 = (uintptr_t)UINT64_C(0x0001000000000000);

        CHECK(fix_max < first_f64,
                "the maximum fix-int encoding is below the f64 range");
        CHECK(fix_min < first_f64,
                "the minimum fix-int encoding is below the f64 range");
        CHECK(!FKL_IS_F64((const FklVMvalue *)fix_max),
                "the maximum fix-int is not an f64");
        CHECK(!FKL_IS_F64((const FklVMvalue *)fix_min),
                "the minimum fix-int is not an f64");
        CHECK(FKL_IS_FIX((const FklVMvalue *)fix_max),
                "the maximum fix-int keeps its tag");
        CHECK(FKL_IS_FIX((const FklVMvalue *)fix_min),
                "the minimum fix-int keeps its tag");
    }

    /* --- normal values around the raw high-bit-0 boundary -------------- */
    static const struct {
        uint64_t bits;
        const char *name;
    } normal_cases[] = {
        { UINT64_C(0x0000000000000000), "+0.0" },
        { UINT64_C(0x8000000000000000), "-0.0" },
        { UINT64_C(0x0000000000000001), "smallest positive subnormal" },
        { UINT64_C(0x8000000000000001), "smallest negative subnormal" },
        { UINT64_C(0x0000FFFFFFFFFFFF), "largest raw value with high16 == 0" },
        { UINT64_C(0x8000FFFFFFFFFFFF),
            "largest negative raw value with high16 == 0x8000" },
        { UINT64_C(0x000FFFFFFFFFFFFF), "largest positive subnormal" },
        { UINT64_C(0x800FFFFFFFFFFFFF), "largest negative subnormal" },
        { UINT64_C(0x0010000000000000), "smallest positive normal" },
        { UINT64_C(0x8010000000000000), "smallest negative normal" },
        { UINT64_C(0x0001000000000000), "subnormal with high16 == 0x0001" },
        { UINT64_C(0x3FF0000000000000), "1.0" },
        { UINT64_C(0xBFF0000000000000), "-1.0" },
        { UINT64_C(0x3FF8000000000000), "1.5" },
        { UINT64_C(0x7FEFFFFFFFFFFFFF), "DBL_MAX" },
        { UINT64_C(0xFFEFFFFFFFFFFFFF), "-DBL_MAX" },
        { UINT64_C(0x7FF0000000000000), "+infinity" },
        { UINT64_C(0xFFF0000000000000), "-infinity" },
    };
    for (size_t i = 0; i < sizeof(normal_cases) / sizeof(normal_cases[0]); ++i)
        check_normal_roundtrip(normal_cases[i].bits, normal_cases[i].name);

    /* --- all NaNs collapse to one canonical encoding ------------------- */
    static const struct {
        uint64_t bits;
        const char *name;
    } nan_cases[] = {
        { UINT64_C(0x7FF0000000000001), "positive signaling NaN" },
        { UINT64_C(0x7FF8000000000000), "positive quiet NaN" },
        { UINT64_C(0x7FFFFFFFFFFFFFFF), "positive NaN with a full payload" },
        { UINT64_C(0xFFF0000000000001), "negative signaling NaN" },
        { UINT64_C(0xFFF8000000000000), "negative quiet NaN" },
        { UINT64_C(0xFFFFFFFFFFFFFFFF), "negative NaN with a full payload" },
        { UINT64_C(0xFFFF000000000001),
            "negative NaN whose high16 would wrap" },
        { UINT64_C(0xFFFF800000000000),
            "negative qNaN whose high16 would wrap" },
    };
    for (size_t i = 0; i < sizeof(nan_cases) / sizeof(nan_cases[0]); ++i)
        check_nan_canonicalization(nan_cases[i].bits, nan_cases[i].name);

    /* --- decode from manually encoded boundary values ------------------ */
    {
        static const uint64_t raw_cases[] = {
            UINT64_C(0x0000000000000000),
            UINT64_C(0x8000000000000000),
            UINT64_C(0x0000000000000001),
            UINT64_C(0x0000FFFFFFFFFFFF),
            UINT64_C(0x0010000000000000),
            UINT64_C(0x7FEFFFFFFFFFFFFF),
            UINT64_C(0xFFF0000000000000),
        };
        for (size_t i = 0; i < sizeof(raw_cases) / sizeof(raw_cases[0]); ++i) {
            uint64_t raw = raw_cases[i];
            FklVMvalue *v = (FklVMvalue *)(uintptr_t)(raw + FKL_LT_DOUBLE_BIAS);
            CHECK(double_to_bits(FKL_VM_F64(v)) == raw,
                    "manual decode of raw bits 0x%016" PRIx64,
                    raw);
        }

        FklVMvalue *canonical =
                (FklVMvalue *)(uintptr_t)FKL_LT_CANONICAL_NAN_ENCODED;
        CHECK(isnan(FKL_VM_F64(canonical)),
                "manual decode of the canonical NaN encoding");
        CHECK(double_to_bits(FKL_VM_F64(canonical))
                        == FKL_LT_CANONICAL_NAN_BITS,
                "manual decode of the canonical NaN payload");
    }

    /* --- f64 values never get a non-f64 tag ---------------------------- */
    {
        FklVMvalue *zero = fklCreateVMvalueF64(NULL, 0.0);
        FklVMvalue *one = fklCreateVMvalueF64(NULL, 1.0);
        FklVMvalue *nan = fklCreateVMvalueF64(NULL, NAN);
        FklVMvalue *pos_inf = fklCreateVMvalueF64(NULL, INFINITY);
        FklVMvalue *neg_inf = fklCreateVMvalueF64(NULL, -INFINITY);

        CHECK(FKL_GET_TAG(zero) == FKL_TAG_F64, "+0.0 has FKL_TAG_F64");
        CHECK(FKL_GET_TAG(one) == FKL_TAG_F64, "1.0 has FKL_TAG_F64");
        CHECK(FKL_GET_TAG(nan) == FKL_TAG_F64, "NaN has FKL_TAG_F64");
        CHECK(FKL_GET_TAG(pos_inf) == FKL_TAG_F64, "+infinity has FKL_TAG_F64");
        CHECK(FKL_GET_TAG(neg_inf) == FKL_TAG_F64, "-infinity has FKL_TAG_F64");
        CHECK(!FKL_IS_FIX(zero) && !FKL_IS_FIX(one) && !FKL_IS_FIX(nan)
                        && !FKL_IS_FIX(pos_inf) && !FKL_IS_FIX(neg_inf),
                "f64 values are never fix-ints");
    }

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
