#ifndef FKL_DLL_H
#define FKL_DLL_H

#include "common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FklDll *FklDllHandle;

FKL_API FKL_NODISCARD FklDllHandle fklDllLoad(const char *rp);

FKL_API void fklDllClose(FklDllHandle);

FKL_API FKL_NODISCARD const char *fklDllError(void);

FKL_API FKL_NODISCARD void *fklDllSym(FklDllHandle handle, const char *name);

#ifdef __cplusplus
}
#endif

#endif