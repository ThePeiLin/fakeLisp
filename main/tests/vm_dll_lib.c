// Fixture shared library for test-vm-dll.
// It intentionally depends on nothing from fakeLisp so that the test exercises
// only the dynamic-library wrapper in src/vm_dll.c.

#if defined(_WIN32) || defined(_WIN64)
#define FIXTURE_EXPORT __declspec(dllexport)
#else
#define FIXTURE_EXPORT __attribute__((visibility("default")))
#endif

FIXTURE_EXPORT int fkltDllAnswer(void) { return 42; }

FIXTURE_EXPORT int fkltDllAdd(int a, int b) { return a + b; }

FIXTURE_EXPORT const char *fkltDllGreeting(void) {
    return "hello from the fakeLisp dll fixture";
}

FIXTURE_EXPORT int fkltDllCounter = 7;
