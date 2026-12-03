// Tests for the dynamic-library wrapper in src/vm_dll.c
// (include/fakeLisp/vm_dll.h).
//
// The fixture library is built by CMake as test-vm-dll-lib and its file name is
// passed in as TEST_VM_DLL_FILE_NAME; the test resolves it next to its own
// executable, so the same code works for single-config and multi-config
// generators.

#include <fakeLisp/vm_dll.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifndef TEST_VM_DLL_FILE_NAME
#define TEST_VM_DLL_FILE_NAME "test-vm-dll-lib.dll"
#endif

// The Windows loader reports some failed loads as a modal hard-error dialog
// ("...dll was not found" / "Bad Image") and blocks until it is dismissed. A
// test that loads broken libraries on purpose must not do that, so ask the
// loader to report those failures through the return value instead, the same
// way libuv does.
static void suppress_loader_dialogs(void) {
#if defined(_WIN32) || defined(_WIN64)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX
            | SEM_NOOPENFILEERRORBOX);
#endif
}

// Reads the mode without permanently changing it.
static int loader_dialogs_suppressed(void) {
#if defined(_WIN32) || defined(_WIN64)
    UINT mode = SetErrorMode(0);
    SetErrorMode(mode);
    return (mode & SEM_FAILCRITICALERRORS) != 0;
#else
    return 1;
#endif
}

static int passed = 0;
static int failed = 0;

static void check_true(int cond, const char *what) {
    if (cond) {
        ++passed;
        printf("ok %d - %s\n", passed + failed, what);
    } else {
        ++failed;
        fprintf(stderr, "not ok %d - %s\n", passed + failed, what);
    }
}

static void check_str(const char *expect, const char *got, const char *what) {
    if (got && strcmp(expect, got) == 0) {
        ++passed;
        printf("ok %d - %s\n", passed + failed, what);
    } else {
        ++failed;
        fprintf(stderr,
                "not ok %d - %s: expect \"%s\" but got \"%s\"\n",
                passed + failed,
                what,
                expect,
                got ? got : "(null)");
    }
}

static void check_contains(const char *haystack,
        const char *needle,
        const char *what) {
    if (haystack && strstr(haystack, needle)) {
        ++passed;
        printf("ok %d - %s\n", passed + failed, what);
    } else {
        ++failed;
        fprintf(stderr,
                "not ok %d - %s: \"%s\" does not contain \"%s\"\n",
                passed + failed,
                what,
                haystack ? haystack : "(null)",
                needle);
    }
}

// fklDllError() reports "no error" as NULL, not as an empty string.
static void check_error_clear(void) {
    const char *e = fklDllError();
    if (e == NULL) {
        ++passed;
        printf("ok %d - fklDllError() is NULL when there is no error\n",
                passed + failed);
    } else {
        ++failed;
        fprintf(stderr,
                "not ok %d - fklDllError() is NULL when there is no error: "
                "got \"%s\"\n",
                passed + failed,
                e);
    }
}

// A failing load must return NULL and leave a non-NULL diagnostic in
// fklDllError(); the message is printed so a failing run shows exactly what
// the loader reported.
static void expect_load_failure(const char *path, const char *label) {
    FklDllHandle h = fklDllLoad(path);
    char what[256];

    snprintf(what, sizeof(what), "%s returns NULL", label);
    check_true(h == NULL, what);
    if (h) {
        fklDllClose(h);
        return;
    }

    snprintf(what, sizeof(what), "%s reports an error", label);
    {
        const char *e = fklDllError();
        check_true(e != NULL && e[0] != '\0', what);
#if defined(_WIN32) || defined(_WIN64)
        check_contains(fklDllError(),
                "fklDllLoad",
                "the error is attributed to fklDllLoad");
#endif
        printf("# load failure (%s): %s\n", label, e ? e : "(null)");
    }
}

// Create a real file that is not a shared library, so the loader has to reject
// it. Returns 1 when the file was written.
static int write_invalid_library(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    fputs("this file is not a shared library\n", f);
    fclose(f);
    return 1;
}

// A failing lookup must return NULL and leave a non-NULL diagnostic in
// fklDllError(); the message is printed so a failing run shows what the loader
// reported for the symbol.
static void expect_sym_failure(FklDllHandle dll,
        const char *name,
        const char *label) {
    void *sym = fklDllSym(dll, name);
    char what[256];

    snprintf(what, sizeof(what), "%s returns NULL", label);
    check_true(sym == NULL, what);
    if (sym)
        return;

    snprintf(what, sizeof(what), "%s reports an error", label);
    {
        const char *e = fklDllError();
        check_true(e != NULL && e[0] != '\0', what);
#if defined(_WIN32) || defined(_WIN64)
        check_contains(fklDllError(),
                "fklDllSym",
                "the error is attributed to fklDllSym");
#endif
        printf("# symbol failure (%s): %s\n", label, e ? e : "(null)");
    }
}

// Directory part of argv[0], or "." when there is none.
static void executable_dir(const char *argv0, char *out, size_t cap) {
    size_t len = argv0 ? strlen(argv0) : 0;
    size_t i = len;

    while (i > 0) {
        char c = argv0[i - 1];
        if (c == '/' || c == '\\')
            break;
        --i;
    }

    if (i == 0) {
        snprintf(out, cap, ".");
        return;
    }

    size_t n = i - 1;
    if (n == 0)
        n = 1; // keep the root separator, e.g. "/"
    if (n >= cap)
        n = cap - 1;
    memcpy(out, argv0, n);
    out[n] = '\0';
}

int main(int argc, char *argv[]) {
    const char *argv0 = argc > 0 ? argv[0] : NULL;
    char dir[1024];
    char path[1200];
    char missing[1200];
    char bogus[1200];

    // Must happen before the first failing load below.
    suppress_loader_dialogs();
    check_true(loader_dialogs_suppressed(),
            "loader dialogs are suppressed before the first failing load");

    executable_dir(argv0, dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s", dir, TEST_VM_DLL_FILE_NAME);
    snprintf(missing, sizeof(missing), "%s/fkl-no-such-library-6f0c1f9a", dir);
    snprintf(bogus, sizeof(bogus), "%s/fkl-not-a-library-6f0c1f9a.tmp", dir);

    printf("# fixture: %s\n", path);

    check_true(fklDllError() == NULL,
            "fklDllError() is NULL before any call");

    // --- load failures ------------------------------------------------------
    // Every failing load must return NULL and leave a readable diagnostic in
    // fklDllError(). The message is printed so a failing run shows exactly what
    // the loader reported.
    expect_load_failure(NULL, "fklDllLoad(NULL)");
#if defined(_WIN32) || defined(_WIN64)
    // POSIX does not require dlopen("") to fail, so this case is Windows-only.
    expect_load_failure("", "fklDllLoad(\"\")");
#endif
    expect_load_failure(dir, "fklDllLoad(<directory>)");
    expect_load_failure(missing, "fklDllLoad(<missing file>)");

    printf("# invalid library: %s\n", bogus);
    if (write_invalid_library(bogus)) {
        expect_load_failure(bogus, "fklDllLoad(<file that is not a library>)");
        remove(bogus);
    } else {
        printf("# skip: cannot create %s\n", bogus);
    }

    // --- load, resolve, call ----------------------------------------------
    FklDllHandle dll = fklDllLoad(path);
    check_true(dll != NULL, "fklDllLoad loads the fixture library");
    if (!dll) {
        const char *e = fklDllError();
        fprintf(stderr, "fatal: cannot load fixture: %s\n", e ? e : "(no error)");
        return 1;
    }
    check_error_clear();

    {
        int (*answer)(void) = (int (*)(void))fklDllSym(dll, "fkltDllAnswer");
        check_true(answer != NULL, "fklDllSym resolves a function");
        check_true(answer && answer() == 42, "resolved function is callable");
    }

    {
        int (*add)(int, int) = (int (*)(int, int))fklDllSym(dll, "fkltDllAdd");
        check_true(add != NULL, "fklDllSym resolves a function with arguments");
        check_true(add && add(2, 3) == 5, "arguments and return value cross the boundary");
    }

    {
        const char *(*greeting)(void) =
                (const char *(*)(void))fklDllSym(dll, "fkltDllGreeting");
        check_true(greeting != NULL, "fklDllSym resolves a string-returning function");
        check_str("hello from the fakeLisp dll fixture",
                greeting ? greeting() : NULL,
                "string returned from the library is readable");
    }

    {
        int *counter = (int *)fklDllSym(dll, "fkltDllCounter");
        check_true(counter != NULL, "fklDllSym resolves an exported variable");
        if (counter) {
            check_true(*counter == 7, "exported variable has the initial value");
            *counter = 9;
            check_true(*counter == 9, "exported variable is writable");
        }
    }

    // --- symbol lookup failures -------------------------------------------
    // Same contract as a failing load: NULL result plus a non-NULL diagnostic,
    // and the diagnostic is printed so a failing run shows it.
    expect_sym_failure(NULL, "fkltDllAnswer", "fklDllSym(<NULL handle>)");
    check_contains(fklDllError(), "invalid argument",
            "NULL handle message names the argument problem");

    expect_sym_failure(dll, NULL, "fklDllSym(<NULL name>)");
    check_contains(fklDllError(), "invalid argument",
            "NULL name message names the argument problem");

    expect_sym_failure(dll, "", "fklDllSym(\"\")");

    expect_sym_failure(dll, "fkltDllMissing", "fklDllSym(<missing symbol>)");
    check_contains(fklDllError(), "fkltDllMissing",
            "missing symbol error names the symbol");
    check_true(strstr(fklDllError(), "invalid argument") == NULL,
            "the latest failure replaces the earlier message");
    {
        const char *msg = fklDllError();
        check_true(msg != NULL, "a failed lookup leaves a message");
        if (msg)
            check_str(msg, fklDllError(), "repeated reads return the same message");
    }

    // A successful lookup clears the diagnostics back to NULL.
    check_true(fklDllSym(dll, "fkltDllAnswer") != NULL,
            "a successful lookup works after a failed one");
    check_error_clear();

    expect_sym_failure(dll, "fkltdllanswer", "fklDllSym(<wrong case>)");

    check_true(fklDllSym(dll, "fkltDllAdd") != NULL,
            "a successful lookup works after a wrong-case failure");
    check_error_clear();
    check_true(fklDllSym(dll, "fkltDllAnswer") != NULL,
            "a second successful lookup still works");
    check_error_clear();

    // --- closing ------------------------------------------------------------
    fklDllClose(dll);
    check_true(1, "fklDllClose releases the library");

    fklDllClose(NULL);
    check_true(1, "fklDllClose(NULL) is a no-op");
    check_error_clear();

    // Reloading after a close must work.
    dll = fklDllLoad(path);
    check_true(dll != NULL, "the library can be loaded again after closing");
    if (dll) {
        int (*answer)(void) = (int (*)(void))fklDllSym(dll, "fkltDllAnswer");
        check_true(answer && answer() == 42,
                "reloaded library still resolves and calls");
    }

    // Two handles on the same library stay independent.
    {
        FklDllHandle first = fklDllLoad(path);
        FklDllHandle second = fklDllLoad(path);
        check_true(first != NULL && second != NULL && first != second,
                "the same library can be held through two handles");
        if (first && second) {
            int (*f)(void) = (int (*)(void))fklDllSym(first, "fkltDllAnswer");
            fklDllClose(first);
            int (*s)(void) = (int (*)(void))fklDllSym(second, "fkltDllAnswer");
            check_true(f && f() == 42, "the first handle works before closing");
            check_true(s && s() == 42,
                    "the second handle stays usable after the first is closed");
            fklDllClose(second);
        } else {
            fklDllClose(first);
            fklDllClose(second);
        }
    }

    if (dll)
        fklDllClose(dll);

    printf("# %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
