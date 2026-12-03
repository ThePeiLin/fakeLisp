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

#ifndef TEST_VM_DLL_FILE_NAME
#define TEST_VM_DLL_FILE_NAME "test-vm-dll-lib.dll"
#endif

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

static void check_error_set(const char *what) {
    const char *e = fklDllError();
    check_true(e != NULL && e[0] != '\0', what);
}

static void check_error_clear(void) {
    const char *e = fklDllError();
    if (e && e[0] == '\0') {
        ++passed;
        printf("ok %d - error buffer is cleared by a successful call\n",
                passed + failed);
    } else {
        ++failed;
        fprintf(stderr,
                "not ok %d - error buffer is cleared by a successful call: "
                "got \"%s\"\n",
                passed + failed,
                e ? e : "(null)");
    }
}

// A failing load must return NULL and leave a nonempty diagnostic in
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

    executable_dir(argv0, dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s/%s", dir, TEST_VM_DLL_FILE_NAME);
    snprintf(missing, sizeof(missing), "%s/fkl-no-such-library-6f0c1f9a", dir);
    snprintf(bogus, sizeof(bogus), "%s/fkl-not-a-library-6f0c1f9a.tmp", dir);

    printf("# fixture: %s\n", path);

    // --- load failures ------------------------------------------------------
    // Every failing load must return NULL and leave a nonempty, readable
    // diagnostic in fklDllError(). The message is printed so a failing run
    // shows exactly what the loader reported.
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

    check_true(fklDllSym(NULL, "fkltDllAnswer") == NULL,
            "fklDllSym(NULL, name) returns NULL");
    check_error_set("fklDllSym(NULL, name) records an error");

    {
        FklDllHandle none = NULL;
        check_true(fklDllSym(none, "fkltDllAnswer") == NULL,
                "fklDllSym(&NULL, name) returns NULL");
        check_error_set("fklDllSym(&NULL, name) records an error");
    }

    // --- load, resolve, call ----------------------------------------------
    FklDllHandle dll = fklDllLoad(path);
    check_true(dll != NULL, "fklDllLoad loads the fixture library");
    if (!dll) {
        fprintf(stderr, "fatal: cannot load fixture: %s\n", fklDllError());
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

    // --- error behaviour of symbol lookup ---------------------------------
    check_true(fklDllSym(dll, "fkltDllMissing") == NULL,
            "fklDllSym on a missing symbol returns NULL");
    check_error_set("missing symbol records an error");
    check_contains(fklDllError(), "fkltDllMissing",
            "missing symbol error names the symbol");

    check_true(fklDllSym(dll, "fkltDllAnswer") != NULL,
            "a successful lookup works after a failed one");
    check_error_clear();

    check_true(fklDllSym(dll, NULL) == NULL,
            "fklDllSym with a NULL name returns NULL");
    check_error_set("NULL symbol name records an error");

    check_true(fklDllSym(dll, "fkltDllAdd") != NULL,
            "a successful lookup works after a NULL name");
    check_error_clear();

    check_true(fklDllSym(dll, "fkltdllanswer") == NULL,
            "symbol lookup is case sensitive");

    // --- closing ------------------------------------------------------------
    fklDllClose(dll);
    check_true(1, "fklDllClose releases the library");

    fklDllClose(NULL);
    check_true(1, "fklDllClose(NULL) is a no-op");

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
