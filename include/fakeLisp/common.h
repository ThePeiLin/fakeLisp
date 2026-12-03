#ifndef FKL_COMMON_H
#define FKL_COMMON_H

#ifdef __cplusplus
extern "C" {
#endif

// for nun-boxing
#if UINTPTR_MAX != UINT64_MAX
#error "low-tag nun-boxing requires 64-bit uintptr_t"
#endif

#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <threads.h>

#define FKL_MASK1(T, S, P) (((((T)1) << (S)) - 1) << (P))
#define FKL_MASK0(T, S, P) (~FKL_MASK1(T, S, P))

static_assert(FKL_MASK1(uint32_t, 24, 4) == 0x0FFFFFF0, "what the fuck?");
static_assert(FKL_MASK0(uint32_t, 24, 4) == 0xF000000F, "what the fuck?");

#define FKL_PATH_ENV "FKL_PATH"
#define FKL_LIB_PATH_REL_PREFIX "./"
#define FKL_LIB_PATH_REL_UPPER_DIR_PREFIX "../"
#define FKL_PRIV_MOD_PREFIX '_'
#define FKL_PRIV_MOD_PREFIX_STR "_"

#define FKL_PATH_ENV_SEP ';'

#define FKL_BYTE_WIDTH (CHAR_BIT)
#define FKL_I16_WIDTH (FKL_BYTE_WIDTH * 2)
#define FKL_I24_WIDTH (FKL_BYTE_WIDTH * 3)
#define FKL_PATH_MAX (4096)
#define FKL_DOUBLE_FMT "%.17g"
#define FKL_I24_OFFSET (0x800000)
#define FKL_U24_MAX (0xFFFFFF)
#define FKL_I24_MAX (0x7FFFFF)
#define FKL_I24_MIN (-0x800000)

#define FKL_UNUSED_BITS (3)
#define FKL_UNUSED_HI_BITS (16)
#define FKL_LT_BOXING_BITS (64)
#define FKL_LT_HI16_SHIFT (48)

#define FKL_LT_DOUBLE_BIAS ((uintptr_t)0x0001000000000000ULL)
#define FKL_LT_CANONICAL_NAN_BITS ((uint64_t)0x7FF8000000000000ULL)
#define FKL_LT_CANONICAL_NAN_ENCODED                                           \
    ((uintptr_t)(FKL_LT_CANONICAL_NAN_BITS + FKL_LT_DOUBLE_BIAS))

#define FKL_FIX_INT_BITS (FKL_LT_HI16_SHIFT - FKL_UNUSED_BITS)
#define FKL_FIX_INT_OFFSET ((int64_t)1 << (FKL_FIX_INT_BITS - 1))
#define FKL_FIX_MASK (((uint64_t)1 << FKL_FIX_INT_BITS) - 1) /* (1<<45)-1 */
#define FKL_FIX_LSHIFT (FKL_UNUSED_HI_BITS)
#define FKL_FIX_RSHIFT (FKL_UNUSED_BITS + FKL_UNUSED_HI_BITS)

#define FKL_FIX_INT_MAX (FKL_FIX_INT_OFFSET - 1)
#define FKL_FIX_INT_MIN (-FKL_FIX_INT_OFFSET)

#if (-1 >> 1) == -1
#define FKL_IS_ARITHMETIC_RIGHT_SHIFT (1)
#else
#define FKL_IS_ARITHMETIC_RIGHT_SHIFT (0)
#endif

#define FKL_QUALIFIED_NONTERM_SEP ('/')
#define FKL_QUALIFIED_NONTERM_SEP_STR "/"

#ifdef _WIN32
#define FKL_PATH_SEPARATOR ('\\')
#define FKL_PATH_SEPARATOR_STR "\\"
#define FKL_PATH_UPPER_DIR "..\\"
#define FKL_PATH_SEPARATOR_STR_LEN (1)

#define FKL_DLL_FILE_EXTENSION ".dll"

#else

#define FKL_PATH_SEPARATOR ('/')
#define FKL_PATH_SEPARATOR_STR "/"
#define FKL_PATH_UPPER_DIR "../"
#define FKL_PATH_SEPARATOR_STR_LEN (1)
#define FKL_DLL_FILE_EXTENSION ".so"
#endif

#if defined(_MSC_VER) || defined(__cplusplus)
#define FKL_FLEX_ARRAY_MEMBER 1
#else
#define FKL_FLEX_ARRAY_MEMBER
#endif

#if defined(__GNUC__) || defined(__clang__)

#define FKL_FMT_ATTR(A, B) __attribute__((format(printf, A, B)))

#define FKL_DEPRECATED __attribute__((deprecated))
#define FKL_UNUSED __attribute__((unused))
#define FKL_ALWAYS_INLINE inline __attribute__((always_inline))
#define FKL_UNREACHABLE_() __builtin_unreachable()
#define FKL_NODISCARD __attribute__((warn_unused_result))
#define FKL_UNLIKELY(X) __builtin_expect(!!(X), 0)

#elif defined(_MSC_VER)

#include <sal.h>

#if !defined(_SSIZE_T_) && !defined(_SSIZE_T_DEFINED)
typedef intptr_t ssize_t;

#define SSIZE_MAX INTPTR_MAX
#define _SSIZE_T_
#define _SSIZE_T_DEFINED
#endif

#define FKL_FMT_ATTR(A, B)
#define FKL_DEPRECATED __declspec(deprecated)
#define FKL_ALWAYS_INLINE __forceinline
#define FKL_UNREACHABLE_() __assume(0)
#define FKL_NODISCARD _Check_return_
#define FKL_UNUSED
#define FKL_UNLIKELY(X) (X)

#else

#define FKL_FMT_ATTR(A, B)
#define FKL_UNREACHABLE_()
#define FKL_DEPRECATED
#define FKL_ALWAYS_INLINE inline
#define FKL_NODISCARD
#define FKL_UNUSED
#define FKL_UNLIKELY(X) (X)

#endif

#ifdef _WIN32

#define FKL_USING_WIN32

#if defined(FKL_BUILDING_DLL)
#define FKL_API __declspec(dllexport)
#elif defined(FKL_USING_DLL)
#define FKL_API __declspec(dllimport)
#else
#define FKL_API
#endif

#define FKL_DLL_EXPORT __declspec(dllexport)

#else
#define FKL_API
#define FKL_DLL_EXPORT
#endif

FKL_DEPRECATED static inline int fklDeprecatedFunc(void) { return 0; }

#define FKL_PACKAGE_MAIN_FILE "main.fkl"

#define FKL_SCRIPT_FILE_EXTENSION ".fkl"
#define FKL_BYTECODE_FILE_EXTENSION ".fklc"
#define FKL_PRE_COMPILE_FILE_EXTENSION ".fklp"

#define FKL_BYTECODE_FKL_SUFFIX_STR "c"
#define FKL_PRE_COMPILE_FKL_SUFFIX_STR "p"

#define FKL_BYTECODE_FKL_SUFFIX ('c')
#define FKL_PRE_COMPILE_FKL_SUFFIX ('p')

#define FKL_MAX_STRING_SIZE (64)
#define FKL_STATIC_SYMBOL_INIT { 0, NULL, NULL }
#define FKL_MIN(a, b) (((a) < (b)) ? (a) : (b))
#define FKL_MAX(a, b) (((a) > (b)) ? (a) : (b))
#define FKL_ASSERT(exp) assert(exp)

#ifdef NDEBUG
#define FKL_UNREACHABLE()                                                      \
    do {                                                                       \
        FKL_UNREACHABLE_();                                                    \
        FKL_ASSERT(0);                                                         \
    } while (0)
#else
#define FKL_UNREACHABLE()                                                      \
    do {                                                                       \
        fprintf(stderr, "[%s: %d] unreachable!\n", __REL_FILE__, __LINE__);    \
        FKL_ASSERT(0);                                                         \
    } while (0)
#endif

#define FKL_UNTEST()                                                           \
    do {                                                                       \
        fprintf(stderr,                                                        \
                "[%s: %d] %s is untested!\n",                                  \
                __REL_FILE__,                                                  \
                __LINE__,                                                      \
                __func__);                                                     \
    } while (0)

#define FKL_TODO()                                                             \
    do {                                                                       \
        fprintf(stderr,                                                        \
                "[%s: %d] %s is incomplete!\n",                                \
                __REL_FILE__,                                                  \
                __LINE__,                                                      \
                __func__);                                                     \
        abort();                                                               \
    } while (0)

#define FKL_TYPE_CAST(T, V) ((T)(V))

#define FKL_CONTAINER_OF(ptr, type, member)                                    \
    FKL_TYPE_CAST(type *, FKL_TYPE_CAST(char *, ptr) - offsetof(type, member))

#define FKL_ESCAPE_CHARS "ABTNVFRS"
#define FKL_ESCAPE_CHARS_TO "\a\b\t\n\v\f\r\x20"

static FKL_ALWAYS_INLINE const char *fklThrdRetStr(int in) {
    switch (in) {
    case thrd_success:
        return "thrd_success";
    case thrd_nomem:
        return "thrd_nomem";
    case thrd_timedout:
        return "thrd_timedout";
    case thrd_busy:
        return "thrd_busy";
    case thrd_error:
        return "thrd_error";
    default:
        return "unknown";
    }
}

#define FKL_PANIC(FMT, ...)                                                    \
    do {                                                                       \
        fprintf(stderr,                                                        \
                "[%s: %d] " FMT "\n",                                          \
                __REL_FILE__,                                                  \
                __LINE__,                                                      \
                ##__VA_ARGS__);                                                \
        abort();                                                               \
    } while (0)

#define FKL_CHECK_THRD(expr)                                                   \
    do {                                                                       \
        int _thrd_ret = (expr);                                                \
        if (FKL_UNLIKELY(_thrd_ret != thrd_success)) {                         \
            FKL_PANIC("C11 thread call failed: %s -> %s (%d)",                 \
                    #expr,                                                     \
                    fklThrdRetStr(_thrd_ret),                                  \
                    _thrd_ret);                                                \
        }                                                                      \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif
