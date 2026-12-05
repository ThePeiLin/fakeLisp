#include <fakeLisp/utils.h>
#include <fakeLisp/vm.h>
#include <fakeLisp/zmalloc.h>

#include <limits.h>

#define XX(code, msg, def) FklVMvalue *fkl_err_sid_##code;
FKL_VM_DEF_DLL_STRUCT(FklVMvalueSyncDll, {
    struct {
        FKL_SYNC_ERROR_MAP(XX)
    };
    FklVMvalueType *MutexType;
    FklVMvalueType *RwlockType;
    FklVMvalueType *CondType;
    FklVMvalueType *SemType;
    FklVMvalueType *BarrierType;
});
#undef XX

static FklDllStateDesc state_desc;

static FKL_ALWAYS_INLINE FklVMvalueSyncDll *as_sync_dll(const FklVMvalue *v) {
    FKL_ASSERT(fklIsVMvalueDll(v));
    FKL_ASSERT(FKL_VM_DLL(v)->desc == &state_desc);
    return FKL_TYPE_CAST(FklVMvalueSyncDll *, v);
}

static void sync_dll_atomic(const FklVMvalue *ud, FklVMgc *gc) {
    FklVMvalueSyncDll *pd = as_sync_dll(ud);

    fklVMgcToGray(FKL_VM_VAL(pd->MutexType), gc);
    fklVMgcToGray(FKL_VM_VAL(pd->RwlockType), gc);
    fklVMgcToGray(FKL_VM_VAL(pd->CondType), gc);
    fklVMgcToGray(FKL_VM_VAL(pd->SemType), gc);
    fklVMgcToGray(FKL_VM_VAL(pd->BarrierType), gc);

#define XX(code, msg, def) fklVMgcToGray(pd->fkl_err_sid_##code, gc);
    FKL_SYNC_ERROR_MAP(XX)
#undef XX
}

static FklDllStateDesc state_desc = {
    .size = sizeof(FklVMvalueSyncDll),
    .atomic = sync_dll_atomic,
};

static inline FklVMvalue *error_sym(FklSyncError e, FklVMvalueSyncDll *pd) {
    FklVMvalue *id = NULL;
    switch (e) {
#define XX(code, msg, def)                                                     \
    case FKL_##code:                                                           \
        id = pd->fkl_err_sid_##code;                                           \
        break;
        FKL_SYNC_ERROR_MAP(XX);
#undef XX
    default:
        id = pd->fkl_err_sid_SYNC_EUNKNOWN;
    }
    return id;
}

static inline FklVMvalue *
create_sync_error(FklSyncError err_id, FklVM *exe, FklVMvalueSyncDll *pd) {
    FklVMvalue *id = error_sym(err_id, pd);
    FklVMvalue *msg = fklVmMakeStr1(exe, fklSyncStrError(err_id));
    return fklVmMakeError(exe, id, msg);
}

noreturn static inline void
raiseSyncError(FklSyncError err_id, FklVM *exe, FklVMvalue *pd_obj) {
    fklRaiseVMerror(create_sync_error(err_id, exe, as_sync_dll(pd_obj)), exe);
}

/*
 * FklSyncError values are negative on failure.  Success is normally
 * FKL_SYNC_OK (0), but fklSyncBarrierWait returns 1 to the last thread that
 * arrives at a barrier, so testing for "< 0" is required here.
 */
#define CHECK_SYNC_RESULT(R, EXE, PD)                                          \
    if ((R) < 0)                                                               \
    raiseSyncError((R), (EXE), (PD))

static FklVMudMetaTable MutexMt;
FKL_VM_DEF_UD_STRUCT(FklVMvalueMutex, { FklSyncMutex l; });

static FKL_ALWAYS_INLINE int IS_MUTEX(const FklVMvalue *V) {
    return FKL_IS_USERDATA(V) && FKL_VM_UD(V)->tp_->token == &MutexMt;
}

static FKL_ALWAYS_INLINE FklVMvalueMutex *as_mutex(const FklVMvalue *v) {
    FKL_ASSERT(IS_MUTEX(v));
    return FKL_TYPE_CAST(FklVMvalueMutex *, v);
}

FKL_VM_USER_DATA_DEFAULT_PRINT(mutex_print, "mutex");

static FklVMudFinalizeResult mutex_finalize(FklVMvalue *ud, FklVMgc *gc) {
    FklSyncMutex *mutex = &as_mutex(ud)->l;
    fklSyncMutexDestroy(mutex);
    return FKL_VM_UD_FINALIZE_NOW;
}

static FklVMudMetaTable MutexMt = {
    .name = "mutex",
    .size = sizeof(FklVMvalueMutex),
    .princ = mutex_print,
    .prin1 = mutex_print,
    .finalize = mutex_finalize,
};

#define PREDICATE(condition)                                                   \
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);                                     \
    FklVMvalue *val = FKL_CPROC_GET_ARG(exe, ctx, 0);                          \
    FKL_CPROC_RETURN(exe, ctx, (condition) ? FKL_VM_TRUE : FKL_VM_NIL);        \
    return 0;

static int sync_mutex_p(FKL_CPROC_ARGL) { PREDICATE(IS_MUTEX(val)); }

static int sync_make_mutex(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 0);
    FklVMvalueType *tp = as_sync_dll(ctx->dll)->MutexType;
    FklVMvalue *ud = fklVmMakeUd(exe, tp);
    FklSyncMutex *mutex = &as_mutex(ud)->l;
    FklSyncError r = fklSyncMutexInit(mutex);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, ud);
    return 0;
}

static int sync_mutex_lock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_MUTEX, exe);
    FklSyncError r = FKL_SYNC_OK;
    FKL_VM_UNLOCK_BLOCK(exe, flag) { r = fklSyncMutexLock(&as_mutex(obj)->l); }
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_mutex_unlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_MUTEX, exe);
    FklSyncError r = fklSyncMutexUnlock(&as_mutex(obj)->l);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_mutex_trylock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_MUTEX, exe);
    FklSyncError r = fklSyncMutexTryLock(&as_mutex(obj)->l);
    FKL_CPROC_RETURN(exe,
            ctx,
            r == FKL_SYNC_OK ? FKL_VM_NIL
                             : error_sym(r, as_sync_dll(ctx->dll)));
    return 0;
}

static FklVMudMetaTable CondMt;

static FKL_ALWAYS_INLINE int IS_COND(const FklVMvalue *V) {
    return FKL_IS_USERDATA(V) && FKL_VM_UD(V)->tp_->token == &CondMt;
}

FKL_VM_DEF_UD_STRUCT(FklVMvalueCond, { FklSyncCond c; });

static FKL_ALWAYS_INLINE FklVMvalueCond *as_cond(const FklVMvalue *v) {
    FKL_ASSERT(IS_COND(v));
    return FKL_TYPE_CAST(FklVMvalueCond *, v);
}

FKL_VM_USER_DATA_DEFAULT_PRINT(cond_print, "cond");

static FklVMudFinalizeResult cond_finalize(FklVMvalue *ud, FklVMgc *gc) {
    FklSyncCond *cond = &as_cond(ud)->c;
    fklSyncCondDestroy(cond);
    return FKL_VM_UD_FINALIZE_NOW;
}

static FklVMudMetaTable CondMt = {
    .name = "cond",
    .size = sizeof(FklVMvalueCond),
    .prin1 = cond_print,
    .princ = cond_print,
    .finalize = cond_finalize,
};

static int sync_cond_p(FKL_CPROC_ARGL) { PREDICATE(IS_COND(val)); }

static int sync_make_cond(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 0);
    FklVMvalueType *tp = as_sync_dll(ctx->dll)->CondType;
    FklVMvalue *ud = fklVmMakeUd(exe, tp);
    FklSyncError r = fklSyncCondInit(&as_cond(ud)->c);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, ud);
    return 0;
}

static int sync_cond_signal(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_COND, exe);
    FklSyncError r = fklSyncCondSignal(&as_cond(obj)->c);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_cond_broadcast(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_COND, exe);
    FklSyncError r = fklSyncCondBroadcast(&as_cond(obj)->c);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_cond_wait(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM2(exe, argc, 2, 3);
    FklVMvalue *cond_obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FklVMvalue *mutex_obj = FKL_CPROC_GET_ARG(exe, ctx, 1);
    FklVMvalue *timeout_obj = argc > 2 ? FKL_CPROC_GET_ARG(exe, ctx, 2) : NULL;
    FKL_CHECK_TYPE(cond_obj, IS_COND, exe);
    FKL_CHECK_TYPE(mutex_obj, IS_MUTEX, exe);
    FklSyncCond *cond = &as_cond(cond_obj)->c;
    FklSyncMutex *mutex = &as_mutex(mutex_obj)->l;
    if (timeout_obj) {
        FKL_CHECK_TYPE(timeout_obj, fklIsVMint, exe);
        if (fklIsVMnumberLt0(timeout_obj))
            FKL_RAISE_BUILTIN_ERROR(FKL_ERR_NUMBER_SHOULD_NOT_BE_LT_0, exe);
        uint64_t timeout = fklVMgetUint(timeout_obj);
        FklSyncError r = FKL_SYNC_OK;
        FKL_VM_UNLOCK_BLOCK(exe, flag) {
            r = fklSyncCondTimedWait(cond, mutex, timeout);
        }
        CHECK_SYNC_RESULT(r, exe, ctx->dll);
        FKL_CPROC_RETURN(exe, ctx, FKL_VM_NIL);
    } else {
        FklSyncError r = FKL_SYNC_OK;
        FKL_VM_UNLOCK_BLOCK(exe, flag) { r = fklSyncCondWait(cond, mutex); }
        CHECK_SYNC_RESULT(r, exe, ctx->dll);
        FKL_CPROC_RETURN(exe, ctx, FKL_VM_NIL);
    }
    return 0;
}

FKL_VM_DEF_UD_STRUCT(FklVMvalueRwlock, { FklSyncRwlock l; });

static FklVMudMetaTable RwlockMt;

static FKL_ALWAYS_INLINE int IS_RWLOCK(const FklVMvalue *V) {
    return FKL_IS_USERDATA(V) && FKL_VM_UD(V)->tp_->token == &RwlockMt;
}

static FKL_ALWAYS_INLINE FklVMvalueRwlock *as_rwlock(const FklVMvalue *v) {
    FKL_ASSERT(IS_RWLOCK(v));
    return FKL_TYPE_CAST(FklVMvalueRwlock *, v);
}

FKL_VM_USER_DATA_DEFAULT_PRINT(rwlock_print, "rwlock");

static FklVMudFinalizeResult rwlock_finalize(FklVMvalue *ud, FklVMgc *gc) {
    FklSyncRwlock *rwlock = &as_rwlock(ud)->l;
    fklSyncRwlockDestroy(rwlock);
    return FKL_VM_UD_FINALIZE_NOW;
}

static FklVMudMetaTable RwlockMt = {
    .name = "rwlock",
    .size = sizeof(FklVMvalueRwlock),
    .prin1 = rwlock_print,
    .princ = rwlock_print,
    .finalize = rwlock_finalize,
};

static int sync_rwlock_p(FKL_CPROC_ARGL) { PREDICATE(IS_RWLOCK(val)); }

static int sync_make_rwlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 0);
    FklVMvalueType *tp = as_sync_dll(ctx->dll)->RwlockType;
    FklVMvalue *ud = fklVmMakeUd(exe, tp);
    FklSyncError r = fklSyncRwlockInit(&as_rwlock(ud)->l);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, ud);
    return 0;
}

static int sync_rwlock_rdlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_RWLOCK, exe);

    FklSyncError r = FKL_SYNC_OK;
    FKL_VM_UNLOCK_BLOCK(exe, flag) {
        r = fklSyncRwlockRdLock(&as_rwlock(obj)->l);
    }

    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_rwlock_rdunlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_RWLOCK, exe);
    FklSyncError r = fklSyncRwlockRdUnlock(&as_rwlock(obj)->l);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_rwlock_tryrdlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_RWLOCK, exe);

    FklSyncError r = fklSyncRwlockTryRdLock(&as_rwlock(obj)->l);
    FKL_CPROC_RETURN(exe,
            ctx,
            r == FKL_SYNC_OK ? FKL_VM_NIL
                             : error_sym(r, as_sync_dll(ctx->dll)));

    return 0;
}

static int sync_rwlock_wrlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_RWLOCK, exe);
    FklSyncError r = FKL_SYNC_OK;
    FKL_VM_UNLOCK_BLOCK(exe, flag) {
        r = fklSyncRwlockWrLock(&as_rwlock(obj)->l);
    }
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_rwlock_wrunlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_RWLOCK, exe);
    FklSyncError r = fklSyncRwlockWrUnlock(&as_rwlock(obj)->l);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_rwlock_trywrlock(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_RWLOCK, exe);
    FklSyncError r = fklSyncRwlockTryWrLock(&as_rwlock(obj)->l);
    FKL_CPROC_RETURN(exe,
            ctx,
            r == FKL_SYNC_OK ? FKL_VM_NIL
                             : error_sym(r, as_sync_dll(ctx->dll)));
    return 0;
}

FKL_VM_USER_DATA_DEFAULT_PRINT(sem_print, "sem");

FKL_VM_DEF_UD_STRUCT(FklVMvalueSem, { FklSyncSem s; });

static FklVMudMetaTable SemMt;

static FKL_ALWAYS_INLINE int IS_SEM(const FklVMvalue *V) {
    return FKL_IS_USERDATA(V) && FKL_VM_UD(V)->tp_->token == &SemMt;
}

static FKL_ALWAYS_INLINE FklVMvalueSem *as_sem(const FklVMvalue *v) {
    FKL_ASSERT(IS_SEM(v));
    return FKL_TYPE_CAST(FklVMvalueSem *, v);
}

static FklVMudFinalizeResult sem_finalize(FklVMvalue *ud, FklVMgc *gc) {
    FklSyncSem *sem = &as_sem(ud)->s;
    fklSyncSemDestroy(sem);
    return FKL_VM_UD_FINALIZE_NOW;
}

static FklVMudMetaTable SemMt = {
    .name = "sem",
    .size = sizeof(FklVMvalueSem),
    .prin1 = sem_print,
    .princ = sem_print,
    .finalize = sem_finalize,
};

static int sync_sem_p(FKL_CPROC_ARGL) { PREDICATE(IS_SEM(val)); }

static int sync_make_sem(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);

    FklVMvalue *value_obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(value_obj, fklIsVMint, exe);
    if (fklIsVMnumberLt0(value_obj))
        FKL_RAISE_BUILTIN_ERROR(FKL_ERR_NUMBER_SHOULD_NOT_BE_LT_0, exe);
    FklVMvalueType *tp = as_sync_dll(ctx->dll)->SemType;
    FklVMvalue *ud = fklVmMakeUd(exe, tp);
    uint64_t v = fklVMgetUint(value_obj);
    if (v > UINT_MAX)
        raiseSyncError(FKL_SYNC_EOVERFLOW, exe, ctx->dll);
    FklSyncError r = fklSyncSemInit(&as_sem(ud)->s, (unsigned int)v);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, ud);
    return 0;
}

static int sync_sem_wait(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_SEM, exe);

    FklSyncError r = FKL_SYNC_OK;
    FKL_VM_UNLOCK_BLOCK(exe, flag) { r = fklSyncSemWait(&as_sem(obj)->s); }
    CHECK_SYNC_RESULT(r, exe, ctx->dll);

    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_sem_post(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_SEM, exe);
    FklSyncError r = fklSyncSemPost(&as_sem(obj)->s);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

static int sync_sem_trywait(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_SEM, exe);

    FklSyncError r = fklSyncSemTryWait(&as_sem(obj)->s);
    FKL_CPROC_RETURN(exe,
            ctx,
            r == FKL_SYNC_OK ? FKL_VM_NIL
                             : error_sym(r, as_sync_dll(ctx->dll)));
    return 0;
}

FKL_VM_DEF_UD_STRUCT(FklVMvalueBarrier, { FklSyncBarrier b; });
static FklVMudMetaTable BarrierMt;

static FKL_ALWAYS_INLINE int IS_BARRIER(const FklVMvalue *V) {
    return FKL_IS_USERDATA(V) && FKL_VM_UD(V)->tp_->token == &BarrierMt;
}

static FKL_ALWAYS_INLINE FklVMvalueBarrier *as_barrier(const FklVMvalue *v) {
    FKL_ASSERT(IS_BARRIER(v));
    return FKL_TYPE_CAST(FklVMvalueBarrier *, v);
}

FKL_VM_USER_DATA_DEFAULT_PRINT(barrier_print, "barrier");

static FklVMudFinalizeResult barrier_finalize(FklVMvalue *ud, FklVMgc *gc) {
    FklSyncBarrier *barrier = &as_barrier(ud)->b;
    fklSyncBarrierDestroy(barrier);
    return FKL_VM_UD_FINALIZE_NOW;
}

static FklVMudMetaTable BarrierMt = {
    .name = "barrier",
    .size = sizeof(FklVMvalueBarrier),
    .prin1 = barrier_print,
    .princ = barrier_print,
    .finalize = barrier_finalize,
};

static int sync_barrier_p(FKL_CPROC_ARGL) { PREDICATE(IS_BARRIER(val)); }

static int sync_make_barrier(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *count_obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(count_obj, fklIsVMint, exe);
    if (fklIsVMnumberLt0(count_obj))
        FKL_RAISE_BUILTIN_ERROR(FKL_ERR_NUMBER_SHOULD_NOT_BE_LT_0, exe);
    FklVMvalueType *tp = as_sync_dll(ctx->dll)->BarrierType;
    FklVMvalue *ud = fklVmMakeUd(exe, tp);
    uint64_t v = fklVMgetUint(count_obj);
    if (v > UINT_MAX)
        raiseSyncError(FKL_SYNC_EOVERFLOW, exe, ctx->dll);
    FklSyncError r = fklSyncBarrierInit(&as_barrier(ud)->b, (unsigned int)v);
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, ud);
    return 0;
}

static int sync_barrier_wait(FKL_CPROC_ARGL) {
    FKL_CPROC_CHECK_ARG_NUM(exe, argc, 1);
    FklVMvalue *obj = FKL_CPROC_GET_ARG(exe, ctx, 0);
    FKL_CHECK_TYPE(obj, IS_BARRIER, exe);
    FklSyncError r = FKL_SYNC_OK;
    FKL_VM_UNLOCK_BLOCK(exe, flag) {
        r = fklSyncBarrierWait(&as_barrier(obj)->b);
    }
    CHECK_SYNC_RESULT(r, exe, ctx->dll);
    FKL_CPROC_RETURN(exe, ctx, obj);
    return 0;
}

struct SymFunc {
    const char *sym;
    FklVMcFunc f;
} exports_and_func[] = {
    // clang-format off
    {"mutex?",           sync_mutex_p          },
    {"make-mutex",       sync_make_mutex       },
    {"mutex-lock",       sync_mutex_lock       },
    {"mutex-trylock",    sync_mutex_trylock    },
    {"mutex-unlock",     sync_mutex_unlock     },

    {"rwlock?",          sync_rwlock_p         },
    {"make-rwlock",      sync_make_rwlock      },
    {"rwlock-rdlock",    sync_rwlock_rdlock    },
    {"rwlock-tryrdlock", sync_rwlock_tryrdlock },
    {"rwlock-rdunlock",  sync_rwlock_rdunlock  },
    {"rwlock-wrlock",    sync_rwlock_wrlock    },
    {"rwlock-trywrlock", sync_rwlock_trywrlock },
    {"rwlock-wrunlock",  sync_rwlock_wrunlock  },

    {"cond?",            sync_cond_p           },
    {"make-cond",        sync_make_cond        },
    {"cond-signal",      sync_cond_signal      },
    {"cond-broadcast",   sync_cond_broadcast   },
    {"cond-wait",        sync_cond_wait        },

    {"sem?",             sync_sem_p            },
    {"make-sem",         sync_make_sem         },
    {"sem-wait",         sync_sem_wait         },
    {"sem-trywait",      sync_sem_trywait      },
    {"sem-post",         sync_sem_post         },

    {"barrier?",         sync_barrier_p        },
    {"make-barrier",     sync_make_barrier     },
    {"barrier-wait",     sync_barrier_wait     },
    // clang-format on
};

static const size_t EXPORT_NUM =
        sizeof(exports_and_func) / sizeof(struct SymFunc);

static inline void init_sync_public_data(FklVMvalue *dll, FklVM *vm) {
    FklVMvalueSyncDll *pd = as_sync_dll(dll);
    pd->MutexType = fklVmMakeType(vm, dll, &MutexMt, &MutexMt);
    pd->RwlockType = fklVmMakeType(vm, dll, &RwlockMt, &RwlockMt);
    pd->CondType = fklVmMakeType(vm, dll, &CondMt, &CondMt);
    pd->SemType = fklVmMakeType(vm, dll, &SemMt, &SemMt);
    pd->BarrierType = fklVmMakeType(vm, dll, &BarrierMt, &BarrierMt);

#define XX(code, msg, def)                                                     \
    pd->fkl_err_sid_##code = fklVMaddSymbolCstr(vm, #code);
    FKL_SYNC_ERROR_MAP(XX);
#undef XX
}

FKL_DLL_EXPORT FklVMvalue **_fklExportSymbolInit(FklVM *vm, uint32_t *num) {
    *num = (uint32_t)EXPORT_NUM;
    FklVMvalue **symbols =
            (FklVMvalue **)fklZmalloc(EXPORT_NUM * sizeof(FklVMvalue *));
    FKL_ASSERT(symbols);
    for (size_t i = 0; i < EXPORT_NUM; i++)
        symbols[i] = fklVMaddSymbolCstr(vm, exports_and_func[i].sym);
    return symbols;
}

FKL_DLL_EXPORT int _fklImportInit(FKL_IMPORT_DLL_INIT_FUNC_ARGS) {
    FKL_ASSERT(count == EXPORT_NUM);

    init_sync_public_data(dll, exe);

    for (size_t i = 0; i < EXPORT_NUM; i++) {
        FklVMcFunc func = exports_and_func[i].f;
        const char *name = exports_and_func[i].sym;
        FklVMvalue *cproc = fklVmMakeCproc(exe, func, dll, name);
        values[i] = cproc;
    }
    return 0;
}

FKL_DLL_EXPORT const FklDllStateDesc *_fklDllStateDescGet(void) {
    return &state_desc;
}

FKL_CHECK_EXPORT_DLL_INIT_FUNC();
FKL_CHECK_IMPORT_DLL_INIT_FUNC();
FKL_CHECK_DLL_DESC_GET_FUNC();
