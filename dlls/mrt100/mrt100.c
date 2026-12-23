/*
 * mrt100.dll - Complete, Production-Grade Microsoft .NET Native Host Runtime Services Shim for Wine
 *
 * Implements IManagedRuntimeServices and IManagedRuntimeServices2 queried by
 * mrt100_app.dll via GetManagedRuntimeService(REFGUID guid, void **out)
 * to initialize the Redhawk host runtime services.
 */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <unknwn.h>
#if defined(__x86_64__) || defined(_WIN64)
#include <intrin.h>
#endif
#include "wine/debug.h"
#include "wine/exception.h"

WINE_DEFAULT_DEBUG_CHANNEL(mrt100);

/* Official Interface GUIDs */
DEFINE_GUID(IID_IManagedRuntimeServices,
    0x8a44c040, 0xbc85, 0x4078, 0xbd, 0xfc, 0x70, 0x07, 0x9b, 0xf7, 0xb8, 0x7f);

DEFINE_GUID(IID_IManagedRuntimeServices2,
    0x149565d2, 0x5cc0, 0x418c, 0x94, 0x7d, 0x48, 0x7c, 0x5b, 0xb1, 0x50, 0x7b);

DEFINE_GUID(IID_IWerServices,
    0x0b378299, 0xcb24, 0x4ee1, 0x95, 0xad, 0xfd, 0x54, 0x8a, 0xe3, 0x41, 0xd1);

DEFINE_GUID(IID_IManagedRuntimeServicesExtended,
    0x2f4bac61, 0x3ab9, 0x46a0, 0x8d, 0x62, 0x1f, 0x3f, 0xf8, 0x80, 0x90, 0xfa);

#define REDHAWK_MIN_WORKING_SET  0x80000   /* 512 KB minimum working set budget */
#define REDHAWK_MAX_WORKING_SET  0x10000000 /* 256 MB maximum working set budget */
#define REDHAWK_DEFAULT_LOAD     50        /* 50% default memory load */

/* Redhawk PAL_LIMITED_CONTEXT (amd64, Windows layout): IP, Rsp, Rbp, Rdi,
 * Rsi, Rax, Rbx, R12..R15, SSP, then XMM6..XMM15.  StackFrameIterator reads
 * IP at +0, Rsp at +8, Rbp at +0x10 and the callee-saved slots at
 * +0x18..+0x38; the floating-point area starts at +0x60. */
typedef struct PAL_LIMITED_CONTEXT
{
    ULONG64 IP;
    ULONG64 Rsp;
    ULONG64 Rbp;
    ULONG64 Rdi;
    ULONG64 Rsi;
    ULONG64 Rax;
    ULONG64 Rbx;
    ULONG64 R12;
    ULONG64 R13;
    ULONG64 R14;
    ULONG64 R15;
    ULONG64 SSP;
    ULONG64 Xmm[10];   /* XMM6..XMM15, low 128 bits */
} PAL_LIMITED_CONTEXT;

/* Stale transition-frame sweeper (implementation at the bottom) */
static void ensure_sweeper_started(void);
static void mark_gc_activity(void);
static BOOL read_thread_qword(void *addr, ULONG64 *out);
static void *get_thread_list_head(void);

/* Flight-recorder ring (test-env instrumentation, off unless WINE_MRT_LOG is
 * set): fixed-size records appended to the named file so a run can be
 * replayed offline. */
enum
{
    RK_SUSP_ARM   = 1,   /* GC suspension armed;            a = RhpTrapThreads value */
    RK_SUSP_DISM  = 2,   /* GC suspension disarmed;         a = RhpTrapThreads value */
    RK_POLL_PARK  = 8,   /* thread parked at safepoint;     a = Redhawk thread ptr  */
    RK_POLL_WAKE  = 9,   /* park loop finished;             a = Redhawk thread ptr  */
    RK_POLL_SKIP  = 10,  /* armed poll on unmanaged thread; a = skip reason         */
    RK_POLL_FIRE  = 11,  /* sampled callback entry;         a = fire counter        */
    RK_THR_STATE  = 12,  /* thread state at sweep;          a = tid<<32 | live/cached/ack/poll mask */
    RK_CNT        = 13,  /* counters snapshot;              a = fires<<32 | parked  */
    RK_POLL_XREF  = 14,  /* crossing refresh of +0x50;      a = Redhawk thread ptr  */
    RK_POLL_XCLR  = 15   /* dangling +0x50 cleared;         a = Redhawk thread ptr  */
};

static void ring_log(ULONG32 kind, ULONG64 a, ULONG64 b);

/* Syscall-return GC safepoint poll (implementation at the bottom) */
static void register_gc_poll(void);
static void mark_thread_gc_exempt(void);
static void drain_poll_events(void);
static void poll_event_cnt(void);
static void poll_event(ULONG32 kind, ULONG64 a);

/* Forward declarations */
typedef struct IManagedRuntimeServicesImpl IManagedRuntimeServicesImpl;
static void mark_gc_activity(void);
static void refresh_caches_for_suspension(void);
static void ensure_sweeper_started(void);
static volatile ULONG64 g_hijack_callback;
typedef struct IManagedRuntimeServicesVtbl IManagedRuntimeServicesVtbl;
typedef struct IWerServicesVtbl IWerServicesVtbl;
typedef struct IWerServicesImpl IWerServicesImpl;
typedef struct IManagedRuntimeServicesExtendedVtbl IManagedRuntimeServicesExtendedVtbl;
typedef struct IManagedRuntimeServicesExtendedImpl IManagedRuntimeServicesExtendedImpl;

/* Primary Vtable Definition (20 methods: slots 0..19) */
struct IManagedRuntimeServicesVtbl
{
    /* IUnknown (slots 0..2) */
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IManagedRuntimeServicesImpl *this, const IID *riid, void **ppvObject);
    ULONG   (STDMETHODCALLTYPE *AddRef)(IManagedRuntimeServicesImpl *this);
    ULONG   (STDMETHODCALLTYPE *Release)(IManagedRuntimeServicesImpl *this);

    /* IManagedRuntimeServices Memory Management (slots 3..7) */
    HRESULT (STDMETHODCALLTYPE *ReserveRegion)(IManagedRuntimeServicesImpl *this, ULONG_PTR size, void **ppOut);
    HRESULT (STDMETHODCALLTYPE *CommitRegion)(IManagedRuntimeServicesImpl *this, void *base, ULONG_PTR size);
    HRESULT (STDMETHODCALLTYPE *DecommitRegion)(IManagedRuntimeServicesImpl *this, void *base, ULONG_PTR size);
    HRESULT (STDMETHODCALLTYPE *DiscardRegionContents)(IManagedRuntimeServicesImpl *this, void *base, ULONG_PTR size);
    HRESULT (STDMETHODCALLTYPE *ReleaseRegion)(IManagedRuntimeServicesImpl *this, void *base);

    /* Write-Watch Region Tracking (slots 8..9) */
    HRESULT (STDMETHODCALLTYPE *GetRegionChanges)(IManagedRuntimeServicesImpl *this, int fReset, void *base, ULONG_PTR size, void **ppOutPages, ULONG_PTR *pCount);
    HRESULT (STDMETHODCALLTYPE *ResetRegionChanges)(IManagedRuntimeServicesImpl *this, void *base, ULONG_PTR size);

    /* Host Memory Pressure Feedback (slots 10..12) */
    HRESULT (STDMETHODCALLTYPE *GetIdealFrequentReferenceSetSize)(IManagedRuntimeServicesImpl *this, ULONG_PTR *pSize);
    HRESULT (STDMETHODCALLTYPE *GetCurrentMemoryLoad)(IManagedRuntimeServicesImpl *this, ULONG *pLoad);
    HRESULT (STDMETHODCALLTYPE *CreateLowMemoryNotification)(IManagedRuntimeServicesImpl *this, HANDLE *phNotification);

    /* Runtime Threading and Garbage Collection (slots 13..16) */
    HRESULT (STDMETHODCALLTYPE *StartBackgroundGC)(IManagedRuntimeServicesImpl *this, ULONG (WINAPI *pfnCallback)(void *), void *pContext);
    HRESULT (STDMETHODCALLTYPE *StartFinalization)(IManagedRuntimeServicesImpl *this, ULONG (WINAPI *pfnCallback)(void *), void *pContext);
    HRESULT (STDMETHODCALLTYPE *PrepareThreadForGC)(IManagedRuntimeServicesImpl *this, void *pThread, HRESULT (WINAPI *pfnCallback)(void *, void *, void *), void *pContext);
    HRESULT (STDMETHODCALLTYPE *WaitForProgress)(IManagedRuntimeServicesImpl *this);

    /* Reentrancy, Exception Handling, and Thunk Allocation (slots 17..19).
     * Slot 18 (offset 0x90) is ProjectN's AllocateThunksFromTemplate: mrt100_app
     * calls it as (module, offsetInModule, regionSize, ppOut) — the thunk
     * template lives in the calling module's image at [module+offsetInModule]
     * (its .tks thunk-pool sections) and the host must back the mapping with a
     * paging-file section so mrt100_app can UnmapViewOfFile it later. */
    HRESULT (STDMETHODCALLTYPE *CompatibleReentrantWaitAny)(IManagedRuntimeServicesImpl *this, int alertable, ULONG timeout, ULONG count, HANDLE *pHandles, ULONG *pIndex);
    HRESULT (STDMETHODCALLTYPE *AllocateThunksFromTemplate)(IManagedRuntimeServicesImpl *this, void *module, ULONG offsetInModule, ULONG_PTR regionSize, void **ppOut);
    HRESULT (STDMETHODCALLTYPE *SetHardwareExceptionHandler)(IManagedRuntimeServicesImpl *this, HRESULT (WINAPI *pfnHandler)(void *));
};

struct IManagedRuntimeServicesImpl
{
    const IManagedRuntimeServicesVtbl *lpVtbl;
    LONG refCount;
};

/* Auxiliary interface for WER data reporting */
struct IWerServicesVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IWerServicesImpl *this, const IID *riid, void **ppvObject);
    ULONG   (STDMETHODCALLTYPE *AddRef)(IWerServicesImpl *this);
    ULONG   (STDMETHODCALLTYPE *Release)(IWerServicesImpl *this);
    HRESULT (STDMETHODCALLTYPE *SetWerDataBuffer)(IWerServicesImpl *this, void *pBuffer, void **ppOldBuffer);
    void    *reserved[15];
    HRESULT (STDMETHODCALLTYPE *CompatibleReentrantWaitAny)(IWerServicesImpl *this, int alertable, ULONG timeout, ULONG count, HANDLE *pHandles, ULONG *pIndex);
};

struct IWerServicesImpl
{
    const IWerServicesVtbl *lpVtbl;
    LONG refCount;
};

/* Auxiliary interface for extended hardware exception handling */
struct IManagedRuntimeServicesExtendedVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IManagedRuntimeServicesExtendedImpl *this, const IID *riid, void **ppvObject);
    ULONG   (STDMETHODCALLTYPE *AddRef)(IManagedRuntimeServicesExtendedImpl *this);
    ULONG   (STDMETHODCALLTYPE *Release)(IManagedRuntimeServicesExtendedImpl *this);
    HRESULT (STDMETHODCALLTYPE *SetHardwareExceptionHandler)(IManagedRuntimeServicesExtendedImpl *this, HRESULT (WINAPI *pfnHandler)(void *));
};

struct IManagedRuntimeServicesExtendedImpl
{
    const IManagedRuntimeServicesExtendedVtbl *lpVtbl;
    LONG refCount;
};

/* Global Exception Handler and Sync State */
static HRESULT (WINAPI *g_pfnHardwareExceptionHandler)(void *) = NULL;
static PVOID g_hVectoredHandler = NULL;
static HANDLE g_hProgressEvent = NULL;
static void *g_pWerDataBuffer = NULL;

/* Forward declaration of singleton instances */
extern IManagedRuntimeServicesImpl g_ServicesInstance;
extern IManagedRuntimeServicesImpl g_Services2Instance;
extern IWerServicesImpl g_WerServicesInstance;
extern IManagedRuntimeServicesExtendedImpl g_ExtendedServicesInstance;

/* Helpers */
static BOOL IsValidWritablePointer(void *p)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!p) return FALSE;
    if ((ULONG_PTR)p < 0x10000ULL || (ULONG_PTR)p >= 0x7FFFFFFF0000ULL) return FALSE;
    if (VirtualQuery(p, &mbi, sizeof(mbi)))
    {
        if (mbi.State == MEM_COMMIT && (mbi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            return TRUE;
    }
    return FALSE;
}

/* ========================================================================= */
/* 1. IUnknown Implementation with proper atomic refcounting                 */
/* ========================================================================= */

static ULONG STDMETHODCALLTYPE Services_AddRef(IManagedRuntimeServicesImpl *this)
{
    return (ULONG)InterlockedIncrement(&this->refCount);
}

static ULONG STDMETHODCALLTYPE Services_Release(IManagedRuntimeServicesImpl *this)
{
    LONG count = InterlockedDecrement(&this->refCount);
    return (ULONG)(count > 0 ? count : 0);
}

static HRESULT STDMETHODCALLTYPE Services_QueryInterface(
    IManagedRuntimeServicesImpl *this,
    const IID *riid,
    void **ppvObject)
{
    (void)this;
    if (!ppvObject) return E_POINTER;

    if (InlineIsEqualGUID(riid, &IID_IUnknown) ||
        InlineIsEqualGUID(riid, &IID_IManagedRuntimeServices))
    {
        *ppvObject = &g_ServicesInstance;
        Services_AddRef(&g_ServicesInstance);
        return S_OK;
    }

    if (InlineIsEqualGUID(riid, &IID_IManagedRuntimeServices2))
    {
        *ppvObject = &g_Services2Instance;
        Services_AddRef(&g_Services2Instance);
        return S_OK;
    }

    if (InlineIsEqualGUID(riid, &IID_IWerServices))
    {
        *ppvObject = &g_WerServicesInstance;
        InterlockedIncrement(&g_WerServicesInstance.refCount);
        return S_OK;
    }

    if (InlineIsEqualGUID(riid, &IID_IManagedRuntimeServicesExtended))
    {
        *ppvObject = &g_ExtendedServicesInstance;
        InterlockedIncrement(&g_ExtendedServicesInstance.refCount);
        return S_OK;
    }

    *ppvObject = NULL;
    return E_NOINTERFACE;
}

/* ========================================================================= */
/* 2. Memory Management Implementation                                      */
/* ========================================================================= */

static HRESULT STDMETHODCALLTYPE Services_ReserveRegion(
    IManagedRuntimeServicesImpl *this,
    ULONG_PTR size,
    void **ppOut)
{
    ULONG_PTR aligned_size;
    void *ptr;

    (void)this;
    if (!ppOut) return E_POINTER;
    if (size == 0) return E_INVALIDARG;

    aligned_size = (size + 0xFFFF) & ~((ULONG_PTR)0xFFFF);

    /* Align size up to 64KB allocation granularity */

    /* Redhawk GC heap requires MEM_WRITE_WATCH for card-table tracking */
    ptr = VirtualAlloc(NULL, aligned_size, MEM_RESERVE | MEM_WRITE_WATCH, PAGE_NOACCESS);
    if (!ptr)
    {
        /* Fallback without MEM_WRITE_WATCH if host kernel rejects write-watch */
        ptr = VirtualAlloc(NULL, aligned_size, MEM_RESERVE, PAGE_NOACCESS);
    }

    if (!ptr)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    *ppOut = ptr;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Services_CommitRegion(
    IManagedRuntimeServicesImpl *this,
    void *base,
    ULONG_PTR size)
{
    void *ptr;

    (void)this;
    if (!base) return E_POINTER;
    if (size == 0) return E_INVALIDARG;

    ptr = VirtualAlloc(base, size, MEM_COMMIT, PAGE_READWRITE);

    return ptr ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

static HRESULT STDMETHODCALLTYPE Services_DecommitRegion(
    IManagedRuntimeServicesImpl *this,
    void *base,
    ULONG_PTR size)
{
    BOOL ok;

    (void)this;
    if (!base) return E_POINTER;
    if (size == 0) return E_INVALIDARG;

    ok = VirtualFree(base, size, MEM_DECOMMIT);
    return ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

static HRESULT STDMETHODCALLTYPE Services_DiscardRegionContents(
    IManagedRuntimeServicesImpl *this,
    void *base,
    ULONG_PTR size)
{
    (void)this;
    if (!base) return E_POINTER;
    if (size == 0) return E_INVALIDARG;

    /* MEM_RESET instructs the OS kernel that page contents are discarded */
    VirtualAlloc(base, size, MEM_RESET, PAGE_READWRITE);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Services_ReleaseRegion(
    IManagedRuntimeServicesImpl *this,
    void *base)
{
    BOOL ok;

    (void)this;
    if (!base) return E_POINTER;

    ok = VirtualFree(base, 0, MEM_RELEASE);
    return ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

/* ========================================================================= */
/* 3. Write-Watch Implementation                                             */
/* ========================================================================= */

static HRESULT STDMETHODCALLTYPE Services_GetRegionChanges(
    IManagedRuntimeServicesImpl *this,
    int fReset,
    void *base,
    ULONG_PTR size,
    void **ppOutPages,
    ULONG_PTR *pCount)
{
    ULONG_PTR count;
    DWORD granularity = 0;
    DWORD flags;
    UINT res;

    (void)this;
    mark_gc_activity();
    refresh_caches_for_suspension();

    if (!base || !ppOutPages || !pCount)
        return E_POINTER;

    count = *pCount;
    flags = fReset ? WRITE_WATCH_FLAG_RESET : 0;

    res = GetWriteWatch(flags, base, size, ppOutPages, &count, &granularity);
    if (res == 0)
    {
        *pCount = count;
        return S_OK;
    }

    return HRESULT_FROM_WIN32(GetLastError());
}

static HRESULT STDMETHODCALLTYPE Services_ResetRegionChanges(
    IManagedRuntimeServicesImpl *this,
    void *base,
    ULONG_PTR size)
{
    UINT res;

    (void)this;
    mark_gc_activity();
    refresh_caches_for_suspension();

    if (!base) return E_POINTER;

    res = ResetWriteWatch(base, size);
    return (res == 0) ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

/* ========================================================================= */
/* 4. Host Memory Pressure Feedback                                          */
/* ========================================================================= */

static HRESULT STDMETHODCALLTYPE Services_GetIdealFrequentReferenceSetSize(
    IManagedRuntimeServicesImpl *this,
    ULONG_PTR *pSize)
{
    MEMORYSTATUSEX ms;
    ULONG_PTR budget = REDHAWK_MIN_WORKING_SET;

    (void)this;
    if (!pSize) return E_POINTER;

    ms.dwLength = sizeof(ms);

    if (GlobalMemoryStatusEx(&ms))
    {
        /* Compute working set proportional to available physical RAM (~0.5%) */
        ULONG_PTR computed = (ULONG_PTR)(ms.ullTotalPhys / 200);
        if (computed < REDHAWK_MIN_WORKING_SET) computed = REDHAWK_MIN_WORKING_SET;
        if (computed > REDHAWK_MAX_WORKING_SET) computed = REDHAWK_MAX_WORKING_SET;
        budget = computed;
    }

    *pSize = budget;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Services_GetCurrentMemoryLoad(
    IManagedRuntimeServicesImpl *this,
    ULONG *pLoad)
{
    MEMORYSTATUSEX ms;

    (void)this;
    if (!pLoad) return E_POINTER;

    ms.dwLength = sizeof(ms);

    if (GlobalMemoryStatusEx(&ms))
    {
        *pLoad = ms.dwMemoryLoad;
        return S_OK;
    }

    *pLoad = REDHAWK_DEFAULT_LOAD;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Services_CreateLowMemoryNotification(
    IManagedRuntimeServicesImpl *this,
    HANDLE *phNotification)
{
    HANDLE hNotice;

    (void)this;
    if (!phNotification) return E_POINTER;

    hNotice = CreateMemoryResourceNotification(LowMemoryResourceNotification);
    if (!hNotice)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    *phNotification = hNotice;
    return S_OK;
}

/* ========================================================================= */
/* 5. Threading and GC Coordination                                          */
/* ========================================================================= */

typedef struct BackgroundThreadArg
{
    ULONG (WINAPI *pfnCallback)(void *);
    void *pContext;
    const wchar_t *nameW;
    const char *nameA;
    int exempt_gc;   /* never runs managed code: skip the GC safepoint poll */
} BackgroundThreadArg;

static void SetCurrentThreadName(const wchar_t *pwszName, const char *pszName)
{
    typedef HRESULT (WINAPI *pfnSetThreadDescription)(HANDLE, PCWSTR);
    pfnSetThreadDescription pSet;
    HMODULE hKernel;

    (void)pszName;
    hKernel = GetModuleHandleW(L"kernel32.dll");
    if (hKernel && pwszName)
    {
        void *pFunc = (void *)(ULONG_PTR)GetProcAddress(hKernel, "SetThreadDescription");
        if (pFunc)
        {
            pSet = (pfnSetThreadDescription)pFunc;
            pSet(GetCurrentThread(), pwszName);
        }
    }
}

static DWORD WINAPI BackgroundThreadProc(LPVOID lpParam)
{
    BackgroundThreadArg *arg = (BackgroundThreadArg *)lpParam;
    ULONG (WINAPI *cb)(void *) = arg->pfnCallback;
    void *ctx = arg->pContext;

    SetCurrentThreadName(arg->nameW, arg->nameA);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    if (arg->exempt_gc)
        mark_thread_gc_exempt();

    HeapFree(GetProcessHeap(), 0, arg);
    return cb ? cb(ctx) : 0;
}

static HRESULT CreateBackgroundServiceThread(
    ULONG (WINAPI *pfnCallback)(void *),
    void *pContext,
    const wchar_t *nameW,
    const char *nameA,
    int exempt_gc)
{
    BackgroundThreadArg *arg;
    HANDLE hThread;

    if (!pfnCallback) return E_POINTER;

    arg = (BackgroundThreadArg *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(BackgroundThreadArg));
    if (!arg) return E_OUTOFMEMORY;

    arg->pfnCallback = pfnCallback;
    arg->pContext = pContext;
    arg->nameW = nameW;
    arg->nameA = nameA;
    arg->exempt_gc = exempt_gc;

    hThread = CreateThread(NULL, 0, BackgroundThreadProc, arg, 0, NULL);
    if (!hThread)
    {
        DWORD err = GetLastError();
        HeapFree(GetProcessHeap(), 0, arg);
        return HRESULT_FROM_WIN32(err);
    }
    CloseHandle(hThread);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Services_StartBackgroundGC(
    IManagedRuntimeServicesImpl *this,
    ULONG (WINAPI *pfnCallback)(void *),
    void *pContext)
{
    (void)this;
    ensure_sweeper_started();
    return CreateBackgroundServiceThread(pfnCallback, pContext, L".NET Background GC", ".NET Background GC", 1);
}

static HRESULT STDMETHODCALLTYPE Services_StartFinalization(
    IManagedRuntimeServicesImpl *this,
    ULONG (WINAPI *pfnCallback)(void *),
    void *pContext)
{
    (void)this;
    ensure_sweeper_started();
    /* the finalizer thread runs managed code, so it must still observe the
     * GC safepoint poll like any other managed thread */
    return CreateBackgroundServiceThread(pfnCallback, pContext, L".NET Finalizer", ".NET Finalizer", 0);
}

/* Fill the Redhawk limited context from a full Win32 CONTEXT. */
static void context_to_limited(const CONTEXT *winctx, PAL_LIMITED_CONTEXT *limited)
{
    const M128A *xmm = winctx->FltSave.XmmRegisters;
    ULONG i;

    memset(limited, 0, sizeof(*limited));
    limited->IP  = winctx->Rip;
    limited->Rsp = winctx->Rsp;
    limited->Rbp = winctx->Rbp;
    limited->Rdi = winctx->Rdi;
    limited->Rsi = winctx->Rsi;
    limited->Rax = winctx->Rax;
    limited->Rbx = winctx->Rbx;
    limited->R12 = winctx->R12;
    limited->R13 = winctx->R13;
    limited->R14 = winctx->R14;
    limited->R15 = winctx->R15;
    /* SSP stays 0: Wine does not provide shadow-stack state */
    for (i = 0; i < 10; i++)
        limited->Xmm[i] = xmm[6 + i].Low;
}

/*
 * Uncooperative GC suspension: OS-suspend the target (pThread is the
 * per-thread handle the runtime duplicated in Thread::Construct), hand its
 * live context to the runtime's Thread::HijackCallback so it can patch a
 * return address on the suspended stack (redirecting the thread to
 * RhpGcProbe at the next frame return), then resume.  GetThreadContext
 * blocks until Wine has actually stopped the target (its usr1 handler
 * saved the context in the server), so the stack patch always lands on a
 * truly suspended thread.  The callback returns nonzero when it accepted
 * the hijack.
 */
static HRESULT STDMETHODCALLTYPE Services_PrepareThreadForGC(
    IManagedRuntimeServicesImpl *this,
    void *pThreadParam,
    HRESULT (WINAPI *pfnCallback)(void *, void *, void *),
    void *pContext)
{
    ULONG (WINAPI *real_cb)(HANDLE, PAL_LIMITED_CONTEXT *, void *) =
        (ULONG (WINAPI *)(HANDLE, PAL_LIMITED_CONTEXT *, void *))pfnCallback;
    HANDLE hTarget = pThreadParam ? (HANDLE)pThreadParam : GetCurrentThread();
    PAL_LIMITED_CONTEXT limited;
    CONTEXT ctx;
    HRESULT hr;
    DWORD prevSuspend;

    if (!pfnCallback) return E_POINTER;

    mark_gc_activity();
    g_hijack_callback = (ULONG64)(void *)pfnCallback;
    refresh_caches_for_suspension();

    if (hTarget == GetCurrentThread())
    {
        /* Hijacking the suspending thread itself: capture the live context
         * and invoke the callback inline (no suspension needed). */
        ZeroMemory(&ctx, sizeof(ctx));
        ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_FLOATING_POINT;
        RtlCaptureContext(&ctx);
        context_to_limited(&ctx, &limited);
        return real_cb(hTarget, &limited, pContext) ? S_OK : E_FAIL;
    }

    prevSuspend = SuspendThread(hTarget);
    if (prevSuspend == (DWORD)-1)
    {
        WARN("SuspendThread failed, error %lu\n", (ULONG)GetLastError());
        return HRESULT_FROM_WIN32(GetLastError());
    }

    hr = E_FAIL;
    ZeroMemory(&ctx, sizeof(ctx));
    ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_FLOATING_POINT;

    if (GetThreadContext(hTarget, &ctx))
    {
        context_to_limited(&ctx, &limited);
        hr = real_cb(hTarget, &limited, pContext) ? S_OK : E_FAIL;
        TRACE("hijack tid %lu rip %s -> hr 0x%08lx\n",
              HandleToUlong(hTarget), wine_dbgstr_longlong(ctx.Rip), (ULONG)hr);
    }
    else
    {
        WARN("GetThreadContext failed, error %lu\n", (ULONG)GetLastError());
    }

    ResumeThread(hTarget);
    return hr;
}

static void EnsureProgressEvent(void)
{
    if (!g_hProgressEvent)
    {
        HANDLE hNew = CreateEventW(NULL, FALSE, FALSE, NULL);
        if (InterlockedCompareExchangePointer(&g_hProgressEvent, hNew, NULL) != NULL)
        {
            CloseHandle(hNew);
        }
    }
}

static HRESULT STDMETHODCALLTYPE Services_WaitForProgress(IManagedRuntimeServicesImpl *this)
{
    (void)this;
    EnsureProgressEvent();
    if (g_hProgressEvent)
    {
        WaitForSingleObject(g_hProgressEvent, 1);
    }
    else
    {
        SwitchToThread();
    }
    return S_OK;
}

/* ========================================================================= */
/* 6. Wait Synchronization & Reentrancy                                      */
/* ========================================================================= */

static HRESULT STDMETHODCALLTYPE Services_CompatibleReentrantWaitAny(
    IManagedRuntimeServicesImpl *this,
    int alertable,
    ULONG timeout,
    ULONG count,
    HANDLE *pHandles,
    ULONG *pIndex)
{
    DWORD flags = 0;
    DWORD waitResult;

    (void)this;
    if (count > 0 && !pHandles)
        return E_POINTER;

    if (alertable)
        flags |= MWMO_ALERTABLE;

    waitResult = MsgWaitForMultipleObjectsEx(
        count,
        pHandles,
        timeout,
        QS_ALLINPUT,
        flags | MWMO_INPUTAVAILABLE);

    if (waitResult < WAIT_OBJECT_0 + count)
    {
        if (pIndex) *pIndex = (waitResult - WAIT_OBJECT_0);
        return S_OK;
    }
    else if (waitResult == WAIT_OBJECT_0 + count)
    {
        /* A message arrived in the queue */
        if (pIndex) *pIndex = count;
        return S_OK;
    }
    else if (waitResult == WAIT_TIMEOUT)
    {
        if (pIndex) *pIndex = (ULONG)WAIT_TIMEOUT;
        return 0x80010115; /* RPC_S_CALLPENDING / HRESULT timeout expected by mrt100_app */
    }
    else if (waitResult == WAIT_IO_COMPLETION)
    {
        if (pIndex) *pIndex = (ULONG)WAIT_IO_COMPLETION;
        return S_OK;
    }

    return HRESULT_FROM_WIN32(GetLastError());
}

/* ========================================================================= */
/* 7. Exception Handling & Thunk Template Allocation                         */
/* ========================================================================= */

static LONG WINAPI HardwareVectoredExceptionHandler(PEXCEPTION_POINTERS pExceptionInfo)
{
    if (g_pfnHardwareExceptionHandler)
    {
        HRESULT hr = g_pfnHardwareExceptionHandler(pExceptionInfo);
        if (hr == S_OK)
        {
            return EXCEPTION_CONTINUE_EXECUTION;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static HRESULT STDMETHODCALLTYPE Services_SetHardwareExceptionHandler(
    IManagedRuntimeServicesImpl *this,
    HRESULT (WINAPI *pfnHandler)(void *))
{
    (void)this;
    g_pfnHardwareExceptionHandler = pfnHandler;

    if (pfnHandler && !g_hVectoredHandler)
    {
        g_hVectoredHandler = AddVectoredExceptionHandler(1, HardwareVectoredExceptionHandler);
        if (!g_hVectoredHandler)
        {
            return HRESULT_FROM_WIN32(GetLastError());
        }
    }
    else if (!pfnHandler && g_hVectoredHandler)
    {
        RemoveVectoredExceptionHandler(g_hVectoredHandler);
        g_hVectoredHandler = NULL;
    }

    return S_OK;
}

/* TRUE when [start, start+size) is fully committed and readable */
static BOOL IsValidReadableRange(const void *start, SIZE_T size)
{
    MEMORY_BASIC_INFORMATION mbi_head, mbi_tail;
    const BYTE *first = (const BYTE *)start;
    const BYTE *last = first + size - 1;

    if (!start || size < 2 || (const BYTE *)start < (const BYTE *)0x10000)
        return FALSE;
    if (!VirtualQuery(first, &mbi_head, sizeof(mbi_head)) ||
        !VirtualQuery(last, &mbi_tail, sizeof(mbi_tail)))
        return FALSE;
    if (mbi_head.State != MEM_COMMIT || mbi_tail.State != MEM_COMMIT)
        return FALSE;
    if (mbi_head.Protect & PAGE_GUARD) return FALSE;
    if (mbi_tail.Protect & PAGE_GUARD) return FALSE;
    return TRUE;
}

static HRESULT STDMETHODCALLTYPE Services_AllocateThunksFromTemplate(
    IManagedRuntimeServicesImpl *this,
    void *module,
    ULONG offsetInModule,
    ULONG_PTR regionSize,
    void **ppOut)
{
    SIZE_T total_size = (SIZE_T)regionSize;
    HANDLE section;
    void *mem;
    const BYTE *tmpl;

    (void)this;
    if (!ppOut) return E_POINTER;
    if (!total_size || total_size > 0x40000000) return E_INVALIDARG;
    if (!module) return E_INVALIDARG;

    /* The thunk template lives in the requesting module's image (its .tks
     * thunk-pool sections) at [module+offsetInModule, +regionSize).  The real
     * ProjectN host backs each allocated mapping with a paging-file section
     * view: mrt100_app's PalFreeThunksFromTemplate is literally
     * UnmapViewOfFile, so a bare VirtualAlloc would be unfreeable. */
    tmpl = (const BYTE *)module + offsetInModule;
    if (!IsValidReadableRange(tmpl, total_size)) return E_INVALIDARG;

    section = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_EXECUTE_READWRITE,
                                 (DWORD)((ULONG64)total_size >> 32),
                                 (DWORD)total_size, NULL);
    if (!section)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    mem = MapViewOfFile(section, FILE_MAP_ALL_ACCESS, 0, 0, total_size);
    CloseHandle(section);
    if (!mem)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    memcpy(mem, tmpl, total_size);
    FlushInstructionCache(GetCurrentProcess(), mem, total_size);
    *ppOut = mem;
    return S_OK;
}

/* Slot 18 (offset 0x90) is AllocateThunksFromTemplate on both service
 * interfaces; the thunk-allocating call always arrives with the ProjectN ABI
 * (module, offsetInModule, regionSize, ppOut), so no argument sniffing is
 * needed.  SetHardwareExceptionHandler lives at slot 19 here and on the
 * IManagedRuntimeServicesExtended interface that mrt100_app queries for it. */

/* ========================================================================= */
/* 8. Auxiliary Interfaces (IWerServices & IManagedRuntimeServicesExtended)   */
/* ========================================================================= */

static HRESULT STDMETHODCALLTYPE Wer_QueryInterface(IWerServicesImpl *this, const IID *riid, void **ppvObject)
{
    return Services_QueryInterface((IManagedRuntimeServicesImpl *)this, riid, ppvObject);
}

static ULONG STDMETHODCALLTYPE Wer_AddRef(IWerServicesImpl *this)
{
    return (ULONG)InterlockedIncrement(&this->refCount);
}

static ULONG STDMETHODCALLTYPE Wer_Release(IWerServicesImpl *this)
{
    LONG count = InterlockedDecrement(&this->refCount);
    return (ULONG)(count > 0 ? count : 0);
}

static HRESULT STDMETHODCALLTYPE Wer_SetWerDataBuffer(IWerServicesImpl *this, void *pBuffer, void **ppOldBuffer)
{
    (void)this;
    if (ppOldBuffer)
    {
        *ppOldBuffer = g_pWerDataBuffer;
    }
    g_pWerDataBuffer = pBuffer;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE Wer_CompatibleReentrantWaitAny(
    IWerServicesImpl *this,
    int alertable,
    ULONG timeout,
    ULONG count,
    HANDLE *pHandles,
    ULONG *pIndex)
{
    return Services_CompatibleReentrantWaitAny((IManagedRuntimeServicesImpl *)this, alertable, timeout, count, pHandles, pIndex);
}

static HRESULT STDMETHODCALLTYPE Ext_QueryInterface(IManagedRuntimeServicesExtendedImpl *this, const IID *riid, void **ppvObject)
{
    return Services_QueryInterface((IManagedRuntimeServicesImpl *)this, riid, ppvObject);
}

static ULONG STDMETHODCALLTYPE Ext_AddRef(IManagedRuntimeServicesExtendedImpl *this)
{
    return (ULONG)InterlockedIncrement(&this->refCount);
}

static ULONG STDMETHODCALLTYPE Ext_Release(IManagedRuntimeServicesExtendedImpl *this)
{
    LONG count = InterlockedDecrement(&this->refCount);
    return (ULONG)(count > 0 ? count : 0);
}

static HRESULT STDMETHODCALLTYPE Ext_SetHardwareExceptionHandler(
    IManagedRuntimeServicesExtendedImpl *this,
    HRESULT (WINAPI *pfnHandler)(void *))
{
    return Services_SetHardwareExceptionHandler((IManagedRuntimeServicesImpl *)this, pfnHandler);
}

/* ========================================================================= */
/* 9. Vtables and Singleton Instances                                        */
/* ========================================================================= */

/* Vtable for IManagedRuntimeServices */
static const IManagedRuntimeServicesVtbl g_ServicesVtbl =
{
    Services_QueryInterface,
    Services_AddRef,
    Services_Release,
    Services_ReserveRegion,
    Services_CommitRegion,
    Services_DecommitRegion,
    Services_DiscardRegionContents,
    Services_ReleaseRegion,
    Services_GetRegionChanges,
    Services_ResetRegionChanges,
    Services_GetIdealFrequentReferenceSetSize,
    Services_GetCurrentMemoryLoad,
    Services_CreateLowMemoryNotification,
    Services_StartBackgroundGC,
    Services_StartFinalization,
    Services_PrepareThreadForGC,
    Services_WaitForProgress,
    Services_CompatibleReentrantWaitAny,
    Services_AllocateThunksFromTemplate,
    Services_SetHardwareExceptionHandler
};

/* Vtable for IManagedRuntimeServices2 (same 20-slot layout; slot 18 = thunks) */
static const IManagedRuntimeServicesVtbl g_Services2Vtbl =
{
    Services_QueryInterface,
    Services_AddRef,
    Services_Release,
    Services_ReserveRegion,
    Services_CommitRegion,
    Services_DecommitRegion,
    Services_DiscardRegionContents,
    Services_ReleaseRegion,
    Services_GetRegionChanges,
    Services_ResetRegionChanges,
    Services_GetIdealFrequentReferenceSetSize,
    Services_GetCurrentMemoryLoad,
    Services_CreateLowMemoryNotification,
    Services_StartBackgroundGC,
    Services_StartFinalization,
    Services_PrepareThreadForGC,
    Services_WaitForProgress,
    Services_CompatibleReentrantWaitAny,
    Services_AllocateThunksFromTemplate,
    Services_SetHardwareExceptionHandler
};

static const IWerServicesVtbl g_WerServicesVtbl =
{
    Wer_QueryInterface,
    Wer_AddRef,
    Wer_Release,
    Wer_SetWerDataBuffer,
    { NULL },
    Wer_CompatibleReentrantWaitAny
};

static const IManagedRuntimeServicesExtendedVtbl g_ExtendedServicesVtbl =
{
    Ext_QueryInterface,
    Ext_AddRef,
    Ext_Release,
    Ext_SetHardwareExceptionHandler
};

IManagedRuntimeServicesImpl g_ServicesInstance = { &g_ServicesVtbl, 1 };
IManagedRuntimeServicesImpl g_Services2Instance = { &g_Services2Vtbl, 1 };
IWerServicesImpl g_WerServicesInstance = { &g_WerServicesVtbl, 1 };
IManagedRuntimeServicesExtendedImpl g_ExtendedServicesInstance = { &g_ExtendedServicesVtbl, 1 };

/* ========================================================================= */
/* 10. Exported Runtime Service Entry Point                                  */
/* ========================================================================= */

__declspec(dllexport) HRESULT WINAPI GetManagedRuntimeService(const GUID *guid, void **out)
{
    if (!guid || !out)
        return E_POINTER;

    register_gc_poll();

    if (InlineIsEqualGUID(guid, &IID_IManagedRuntimeServices) ||
        InlineIsEqualGUID(guid, &IID_IUnknown))
    {
        *out = (void *)&g_ServicesInstance;
        Services_AddRef(&g_ServicesInstance);
        return S_OK;
    }

    if (InlineIsEqualGUID(guid, &IID_IManagedRuntimeServices2))
    {
        *out = (void *)&g_Services2Instance;
        Services_AddRef(&g_Services2Instance);
        return S_OK;
    }

    if (InlineIsEqualGUID(guid, &IID_IWerServices))
    {
        *out = (void *)&g_WerServicesInstance;
        InterlockedIncrement(&g_WerServicesInstance.refCount);
        return S_OK;
    }

    if (InlineIsEqualGUID(guid, &IID_IManagedRuntimeServicesExtended))
    {
        *out = (void *)&g_ExtendedServicesInstance;
        InterlockedIncrement(&g_ExtendedServicesInstance.refCount);
        return S_OK;
    }

    *out = NULL;
    return E_NOINTERFACE;
}

/* ========================================================================= */
/* 11. Stale transition-frame sweeper                                        */
/*                                                                           */
/* Thread::CacheTransitionFrameForSuspend caches each thread's transition    */
/* frame in Thread+0x50 while the GC suspension loop runs and                */
/* Thread::GetTransitionFrame hands that cache to the scan for every thread  */
/* but the suspending one.  Under Wine a managed thread dips into native     */
/* code (wineserver calls) so often that the suspension loop usually finds   */
/* every thread "already native" and exits after one iteration; a thread     */
/* whose wineserver call completes during the scan parks through             */
/* RhpPInvokeReturn -> RhpWaitForGC with a fresh live frame (Thread+0x40)    */
/* while the scan still walks the stale cache taken before the call — the    */
/* thread's stack has moved under the walk, which faults in                 */
/* StackFrameIterator::InternalInit and leaves the references the thread    */
/* created after the cache unscanned.                                       */
/*                                                                           */
/* The sweeper invalidates a thread's cache whenever the thread has left     */
/* native mode (live frame cleared) behind a stale cache, so the next GC     */
/* suspension re-examines it from its live state and stops it through       */
/* PrepareThreadForGC; while a GC is running it refreshes caches from the   */
/* threads' live frames instead, so the scan walks current stacks.          */
/*                                                                           */
/* Redhawk runtime layout (mrt100_app.dll, .NET Native 2.2):                 */
/*   RhpTrapThreads (exported data)                GetProcAddress            */
/*   RuntimeInstance *g_pTheRuntimeInstance        +0x2ee68                  */
/*   void *ThreadListHead = *(void **)RuntimeInstance (GetOsModuleHandle)    */
/*   Thread *Thread::m_next                        +0x58                     */
/*   HANDLE Thread::m_threadHandle                 +0x60                     */
/*   void *Thread::m_pLastTransitionFrame (live)   +0x40                     */
/*   void *Thread::m_pCachedTransitionFrame        +0x50                     */
/* ========================================================================= */

static volatile LONG g_sweeper_started = 0;
static volatile LONG g_sweeper_quit = 0;
static volatile ULONG32 *g_trap_threads;
static volatile LONG g_suspension_swept;
static volatile LONG g_suspension_active;
static volatile ULONG64 g_hijack_callback;

/* Adaptive sweeper cadence: 1 ms while frames are live/stale or GC activity
 * was seen recently, 16 ms when the process is idle.  A GC suspension arms
 * RhpTrapThreads bit 0x2 and mark_gc_activity signals g_sweeper_event so the
 * sweeper wakes at once and enters its 2 ms during-GC refresh loop; the host
 * entry points also run one synchronous cache refresh before the scan. */
#define SWEEPER_ACTIVE_SLEEP_MS   1
#define SWEEPER_IDLE_SLEEP_MS    16
#define SWEEPER_ACTIVE_WINDOW_US 200000ULL

static HANDLE g_sweeper_event;
static volatile LONG g_gc_activity_ms;
static ULONG g_sweeper_last_activity_ms;

static BOOL suspending_in_progress(void)
{
    return g_trap_threads && (*g_trap_threads & 0x2);
}

static void mark_gc_activity(void)
{
    /* keep the sweeper on its short cadence around every GC host entry */
    InterlockedExchange(&g_gc_activity_ms, (LONG)GetTickCount());

    /* RhpTrapThreads bit 0x2 ("suspending in progress") brackets the GC's
     * suspension loop and its stack scan; track the transition so the
     * one-shot per-suspension refresh happens before the scan starts. */
    if (suspending_in_progress())
    {
        if (!InterlockedCompareExchange(&g_suspension_active, 1, 0))
        {
            g_suspension_swept = 0;
            ring_log(RK_SUSP_ARM, *g_trap_threads, 0);
            if (g_sweeper_event) SetEvent(g_sweeper_event);
        }
    }
    else
    {
        if (InterlockedCompareExchange(&g_suspension_active, 0, 1) == 1)
            ring_log(RK_SUSP_DISM, *g_trap_threads, 0);
    }
}

/* The sweeper runs every 1 ms over the thread list; validating each field
 * with VirtualQuery cost ~13k syscalls/s per .NET Native app (79% of the
 * clock's user-mode instructions sat in the ntdll syscall dispatcher).
 * Probe by SEH-guarded dereference instead: a freed/unmapped Thread object
 * faults and is caught locally, at zero syscall cost in the common case. */
static BOOL read_thread_qword(void *addr, ULONG64 *out)
{
    BOOL ok = FALSE;

    if (!addr || (ULONG_PTR)addr < 0x10000)
        return FALSE;
    __TRY
    {
        *out = *(volatile ULONG64 *)addr;
        ok = TRUE;
    }
    __EXCEPT_ALL
    {
        ok = FALSE;
    }
    __ENDTRY;
    return ok;
}

static BOOL write_thread_qword(void *addr, ULONG64 val)
{
    BOOL ok = FALSE;

    if (!addr || (ULONG_PTR)addr < 0x10000)
        return FALSE;
    __TRY
    {
        *(volatile ULONG64 *)addr = val;
        ok = TRUE;
    }
    __EXCEPT_ALL
    {
        ok = FALSE;
    }
    __ENDTRY;
    return ok;
}

/* One SEH frame covers the whole Thread-node probe (three fields plus the
 * optional stale-cache clear), instead of three frames per node. */
static BOOL sweep_thread_node(char *th, ULONG64 *live, ULONG64 *cached, void **next,
                              BOOL *invalidated)
{
    BOOL ok = FALSE;

    *invalidated = FALSE;
    if (!th || (ULONG_PTR)th < 0x10000)
        return FALSE;
    __TRY
    {
        *live = *(volatile ULONG64 *)(th + 0x40);
        *cached = *(volatile ULONG64 *)(th + 0x50);
        *next = *(void *volatile *)(th + 0x58);
        if (!*live && *cached)
        {
            *(void *volatile *)(th + 0x50) = NULL;
            *invalidated = TRUE;
        }
        ok = TRUE;
    }
    __EXCEPT_ALL
    {
        ok = FALSE;
    }
    __ENDTRY;
    return ok;
}

/* Cadence decision for the sweeper's idle wait: short 1 ms cadence while a
 * suspension is in progress, frames are live/stale, or GC activity falls
 * within the active window; long 16 ms idle cadence otherwise. */
static ULONG sweeper_sleep_ms(BOOL suspending, BOOL active, ULONG64 idle_us)
{
    if (suspending || active) return SWEEPER_ACTIVE_SLEEP_MS;
    if (idle_us < SWEEPER_ACTIVE_WINDOW_US) return SWEEPER_ACTIVE_SLEEP_MS;
    return SWEEPER_IDLE_SLEEP_MS;
}

/* Test hooks for the SEH-guarded probe mechanism (dlls/windows.ui.xaml/tests). */
BOOL WINAPI WINE_Mrt100TestReadQword( void *addr, void **out )
{
    ULONG64 v;

    if (!read_thread_qword( addr, &v )) return FALSE;
    if (out) *(ULONG64 *)out = v;
    return TRUE;
}

BOOL WINAPI WINE_Mrt100TestWriteQword( void *addr, void *val )
{
    ULONG64 v;

    if (!val) return FALSE;
    v = *(ULONG64 *)val;
    return write_thread_qword( addr, v );
}

ULONG WINAPI WINE_Mrt100TestSweeperSleepMs( const ULONG *suspending, const ULONG *active,
                                            const ULONG64 *idle_us )
{
    if (!suspending || !active || !idle_us) return 0;
    return sweeper_sleep_ms( !!*suspending, !!*active, *idle_us );
}

static HMODULE get_mrt100_app(void)
{
    return GetModuleHandleW(L"mrt100_app.dll");
}

/* Module handle of the runtime, cached at registration.  Everything that
 * runs while a GC suspension is armed (sweeper, suspension-time cache
 * refresh) must touch NO loader lock: a thread parked at a safepoint poll
 * can hold loader_section, and taking that lock from the suspension side
 * deadlocks the whole GC (observed: GetModuleHandleW from the sweep loop
 * blocking on a parked thread's loader_section). */
static HMODULE g_mrt_module;

static void *get_thread_list_head(void)
{
    HMODULE mrt = g_mrt_module;
    void *ri, *osmod;

    if (!mrt)
        return NULL;
    ri = *(void **)((char *)mrt + 0x2ee68);   /* g_pTheRuntimeInstance */
    if (!ri)
        return NULL;
    osmod = *(void **)ri;              /* TypeManager::GetOsModuleHandle */
    if (!osmod)
        return NULL;
    return *(void **)osmod;            /* ThreadStore head */
}

/* While a GC holds the suspension flag, keep every thread's cached frame in
 * sync with its live frame (see the block comment above).  Also dump each
 * thread's suspension-relevant state into the event buffer (change-detected)
 * so a stalled suspension can be diagnosed offline: the runtime's loop
 * settles a thread only when +0x60 is non-zero (or +0x50 carries a cached
 * frame it can copy from) and +0x70 is clear. */
static void sweep_during_gc(void)
{
    static ULONG64 last_mask[256];
    void *t;
    int n;

    for (t = get_thread_list_head(), n = 0; t && n < 256; n++)
    {
        char *th = (char *)t;
        ULONG64 live, cached, ack = 0, poll = 0, tid32;
        ULONG64 mask;
        void *next;

        /* read the forward pointer first: one unreadable or torn thread
         * entry must not end the walk, or every thread after it keeps a
         * dangling +0x50 for the rest of the process (the struct-level
         * 0x1007 / AV family) */
        if (!read_thread_qword(th + 0x58, (ULONG64 *)&next))
            break;                     /* list itself unreadable: stop */
        if (!read_thread_qword(th + 0x40, &live))
            live = 0;
        if (!read_thread_qword(th + 0x50, &cached))
            cached = 0;
        read_thread_qword(th + 0x60, &ack);
        read_thread_qword(th + 0x70, &poll);

        if (live && cached != live)
            write_thread_qword(th + 0x50, live);
        else if (!live && cached)
            write_thread_qword(th + 0x50, 0);   /* dangling cache */

        mask = (live ? 1 : 0) | (cached ? 2 : 0) | (ack ? 4 : 0) |
               (poll ? 8 : 0) | ((ULONG64)n << 4);
        if (mask != last_mask[n])
        {
            last_mask[n] = mask;
            tid32 = 0;
            read_thread_qword(th + 0xa8, &tid32);
            poll_event(RK_THR_STATE, (tid32 << 32) | (mask & 0xf));
        }
        t = next;
    }
}

/* One-shot per suspension, driven by the host entry points the GC's
 * suspension loop and phases call. */
static void refresh_caches_for_suspension(void)
{
    if (!suspending_in_progress())
        return;
    if (InterlockedCompareExchange(&g_suspension_swept, 1, 0) != 0)
        return;
    sweep_during_gc();
}

static DWORD WINAPI sweeper_proc(LPVOID arg)
{
    TRACE("stale transition-frame sweeper started\n");
    mark_thread_gc_exempt();
    /* start in the active window while the runtime is still building its
     * thread list, then settle to the idle cadence */
    g_sweeper_last_activity_ms = GetTickCount();
    while (!g_sweeper_quit)
    {
        void *t;
        int n;
        BOOL active = FALSE;
        ULONG now, last, host;
        LONG delta_ms;
        ULONG64 idle_us;
        ULONG sleep_ms;

        drain_poll_events();

        if (suspending_in_progress())
        {
            ULONG64 last_rpt = 0;
            /* GC suspension in progress: refresh caches until the flag
             * drops (the scan dereferences Thread+0x50; never clear it). */
            while (!g_sweeper_quit && suspending_in_progress())
            {
                LARGE_INTEGER tsc;
                QueryPerformanceCounter(&tsc);
                if ((ULONG64)(tsc.QuadPart - last_rpt) > 20000)
                {
                    last_rpt = tsc.QuadPart;
                    sweep_during_gc();
                    poll_event_cnt();
                    SwitchToThread();
                }
                drain_poll_events();
            }
            continue;
        }

        for (t = get_thread_list_head(), n = 0; t && n < 256; n++)
        {
            char *th = (char *)t;
            ULONG64 live = 0, cached = 0;
            void *next = NULL;
            BOOL invalidated;

            /* The walk runs without the runtime's thread-store lock, so a
             * detaching thread could free its Thread object under us; the
             * SEH-guarded node probe rejects an unmapped object without a
             * VirtualQuery syscall per field. */
            if (!sweep_thread_node(th, &live, &cached, &next, &invalidated))
                break;

            if (invalidated)
            {
                /* left native mode behind a stale cache: force the next GC
                 * suspension to re-examine this thread from its live state */
                ULONG64 tid64 = 0;
                active = TRUE;
                read_thread_qword(th + 0xa8, &tid64);
                TRACE("invalidated stale cache for thread %lu\n",
                      (ULONG)(ULONG32)tid64);
            }
            t = next;
        }

        now = GetTickCount();
        if (active)
            g_sweeper_last_activity_ms = now;
        host = (ULONG)g_gc_activity_ms;
        last = g_sweeper_last_activity_ms;
        if ((LONG)(host - last) > 0)
            last = host;
        delta_ms = (LONG)(now - last);
        if (delta_ms < 0)
            delta_ms = 0;
        idle_us = (ULONG64)delta_ms * 1000ULL;
        sleep_ms = sweeper_sleep_ms( FALSE, active, idle_us );
        if (g_sweeper_event)
            WaitForSingleObject( g_sweeper_event, sleep_ms );
        else
            Sleep( sleep_ms );
    }
    return 0;
}

static void ensure_sweeper_started(void)
{
    HANDLE hThread;

    if (InterlockedCompareExchange(&g_sweeper_started, 1, 0) != 0)
        return;

    if (!g_trap_threads)
    {
        HMODULE mrt = g_mrt_module ? g_mrt_module : get_mrt100_app();
        if (mrt)
            g_trap_threads = (volatile ULONG32 *)GetProcAddress(mrt, "RhpTrapThreads");
    }

    if (!g_sweeper_event)
        g_sweeper_event = CreateEventW( NULL, FALSE, FALSE, NULL );

    hThread = CreateThread(NULL, 0, sweeper_proc, NULL, 0, NULL);
    if (hThread)
        CloseHandle(hThread);
    else
        InterlockedExchange(&g_sweeper_started, 0);
}

/* ========================================================================= */
/* 12. Flight-recorder ring (test-env instrumentation)                       */
/*                                                                           */
/* Fixed-size records appended to the file named by WINE_MRT_LOG so a gated  */
/* run can be replayed offline; inert unless the variable is set.            */
/* ========================================================================= */

typedef struct RING_REC
{
    ULONG64 seq;
    ULONG64 tsc;
    ULONG32 kind;
    ULONG32 tid;
    ULONG64 a;
    ULONG64 b;
} RING_REC;

static HANDLE g_ring_file = NULL;
static char g_ring_path[MAX_PATH] = "";
static volatile LONG g_ring_mode = -1;   /* -1 unknown, 0 off, 1 on */
static volatile LONG64 g_ring_seq = 0;
static volatile LONG64 g_poll_ev_seq;

static void ring_init(void)
{
    char envbuf[MAX_PATH];

    if (g_ring_mode != -1) return;
    if (!GetEnvironmentVariableA("WINE_MRT_LOG", envbuf, sizeof(envbuf)) || !envbuf[0])
    {
        InterlockedExchange(&g_ring_mode, 0);
        return;
    }
    lstrcpyA(g_ring_path, envbuf);
    g_ring_file = CreateFileA(g_ring_path, FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    InterlockedExchange(&g_ring_mode, g_ring_file ? 1 : 0);
}

static void ring_log(ULONG32 kind, ULONG64 a, ULONG64 b)
{
    RING_REC rec;
    LARGE_INTEGER tsc;

    ring_init();
    if (g_ring_mode != 1) return;
    rec.seq = InterlockedIncrement64(&g_ring_seq);
    QueryPerformanceCounter(&tsc);
    rec.tsc = tsc.QuadPart;
    rec.kind = kind;
    rec.tid = GetCurrentThreadId();
    rec.a = a;
    rec.b = b;
    WriteFile(g_ring_file, &rec, sizeof(rec), NULL, NULL);
}

/* ========================================================================= */
/* 13. Syscall-return GC safepoint poll                                      */
/*                                                                           */
/* ntdll invokes the registered callback at every syscall and unix-call      */
/* return (dlls/ntdll/unix/signal_x86_64.c; slot at 0x7ffe1008, registered   */
/* through WINE_RegisterGcPoll) and at every blocking-wait entry (server_wait */
/* and linux_wait_objs, see wine_gc_wait_entry_poll in unix_private.h).  A    */
/* managed thread that was blocked inside a */
/* wineserver call when a GC suspension started freezes right there,        */
/* mid-native, instead of completing its RhpPInvokeReturn (state flip plus  */
/* fresh transition frame) while the GC scan is already walking the cached  */
/* frame from RhpPInvokeBegin — the race that faulted                       */
/* StackFrameIterator::InternalInit.  A parked thread keeps that cached      */
/* transition frame stationary, so the scan sees a consistent stack, and    */
/* resumes the moment RhpTrapThreads bit 0x2 drops.  Threads without a      */
/* Redhawk Thread object (XAML render, DCOM, RPC workers) are skipped: they */
/* never enter managed code, and the runtime's own GC worker and our        */
/* sweeper are permanently exempted through the slot below because the      */
/* suspension they are servicing must not park them.                        */
/*                                                                          */
/* The callback runs on the ntdll dispatcher's return path, on the kernel   */
/* stack of an in-flight syscall: a nested PE syscall there (file I/O,      */
/* SwitchToThread, debug-channel output) would re-enter the dispatcher and  */
/* corrupt the frame still being returned through, so the callback is pure  */
/* memory — it freezes the thread on the armed flag with a pause-spin and   */
/* records events into a lock-free buffer that the sweeper thread drains    */
/* into the ring.                                                           */
/* ========================================================================= */

static ULONG64 (WINAPI *pRhpGetCurrentThread)(void);   /* Thread* marker; 0x10 when the caller has no Redhawk Thread */
static void (WINAPI *pRegisterGcPoll)(void *);
static void (WINAPI *pRegisterGcPollWait)(void *);
/* SuspendAllThreads publishes the suspending thread's marker (the same value
 * RhpGetCurrentThread returns, 0 for GC-service suspenders) here before it
 * arms RhpTrapThreads; the suspension loop self-skips that thread, so the
 * poll must not park it either — it is the thread that has to finish the
 * suspension. */
static volatile ULONG64 *g_suspend_marker;
static DWORD g_poll_tls = TLS_OUT_OF_INDEXES;
static volatile LONG g_poll_registered = 0;
static volatile LONG g_poll_parked = 0;
static volatile LONG g_poll_fires = 0;
static volatile LONG g_poll_skipped = 0;
static volatile LONG g_poll_xrefs = 0;
static volatile LONG g_poll_xcls = 0;

/* lock-free event buffer, drained by the sweeper (see above) */
#define POLL_EV_N 64
static struct
{
    volatile ULONG64 seq;
    volatile ULONG32 kind;
    volatile ULONG32 tid;
    volatile ULONG64 a;
} g_poll_ev[POLL_EV_N];
static ULONG64 g_poll_ev_drained;

static void poll_event(ULONG32 kind, ULONG64 a)
{
    ULONG64 s = InterlockedIncrement64(&g_poll_ev_seq);
    ULONG i = (ULONG)((s - 1) & (POLL_EV_N - 1));

    g_poll_ev[i].a = a;
    g_poll_ev[i].tid = GetCurrentThreadId();
    g_poll_ev[i].kind = kind;
    g_poll_ev[i].seq = s;   /* publish last */
}

static void drain_poll_events(void)
{
    ULONG64 s = g_poll_ev_seq;

    for (; g_poll_ev_drained < s; g_poll_ev_drained++)
    {
        ULONG i = (ULONG)(g_poll_ev_drained & (POLL_EV_N - 1));
        if (g_poll_ev[i].seq == g_poll_ev_drained + 1)
            ring_log(g_poll_ev[i].kind, g_poll_ev[i].a, 0);
    }
}

static void poll_event_cnt(void)
{
    poll_event(RK_CNT, ((ULONG64)g_poll_fires << 32) | (ULONG32)g_poll_parked);
}

static void mark_thread_gc_exempt(void)
{
    if (g_poll_tls != TLS_OUT_OF_INDEXES)
        TlsSetValue(g_poll_tls, (void *)1);
}

/*
 * Loader-lock guard.  A thread inside DllMain / DLL_THREAD_DETACH / delay-
 * load work holds loader_section while the runtime tears down or builds its
 * Thread state; touching Thread+0x40/+0x50 there has killed threads mid-
 * exit (the faulting thread dies holding loader_section and the whole
 * process deadlocks on it), and parking such a thread during a suspension
 * deadlocks whoever needs the loader lock to finish it.  Skip everything
 * for these threads: their managed state is frozen anyway (native code
 * cannot re-enter managed code while holding the lock).
 */
static BOOL thread_holds_loader_lock(void)
{
    /* raw offsets: gs:[0x30] = TEB, TEB+0x60 = PEB; wine's PEB layout puts
     * LoaderLock at 0x110 on x64 (winternl.h "0a0/110"), and the critical
     * section's OwningThread sits at +0x10 (x64 RTL_CRITICAL_SECTION).
     * TEB+0x48 = ClientId.UniqueThread. */
    ULONG64 teb;
    ULONG64 peb, ll, owner;

    __asm__ volatile ("movq %%gs:0x30,%0" : "=r" (teb));

    if (!teb) return FALSE;
    peb = *(volatile ULONG64 *)(teb + 0x60);
    if (!peb) return FALSE;
    ll = *(volatile ULONG64 *)(peb + 0x110);
    if (!ll) return FALSE;
    owner = *(volatile ULONG64 *)(ll + 0x10);
    return owner && owner == *(volatile ULONG64 *)(teb + 0x48);
}

/* Poll site 0 = syscall / unix-call return; site 1 = blocking-wait entry. */
static void WINAPI mrt100_gc_poll_impl(ULONG site)
{
    ULONG64 th, live;
    int armed;

    if (thread_holds_loader_lock()) return;

    if (!pRhpGetCurrentThread) return;
    th = pRhpGetCurrentThread();
    if (th <= 0x10) return;   /* no Redhawk Thread on this native thread */

    armed = g_trap_threads && (*g_trap_threads & 0x2);
    live = *(volatile ULONG64 *)(th + 0x40);

    /* hot path out: no GC suspension in flight, or not inside a managed/
     * native crossing — the suspension handles such threads itself (trap,
     * OS-suspend), and freezing runtime-native code here could deadlock it */
    if (!armed || !live) return;

    /* sampled count of callback entries that reached the armed window */
    if ((InterlockedIncrement(&g_poll_fires) & 0xffff) == 1)
        poll_event(RK_POLL_FIRE, (ULONG64)g_poll_fires);

    /* exempted service threads (background GC, sweeper) never park */
    if (g_poll_tls != TLS_OUT_OF_INDEXES && TlsGetValue(g_poll_tls))
        return;

    /* the suspending thread itself must keep running: the suspension loop
     * self-skips it and only it can complete the suspension */
    if (g_suspend_marker && th == *g_suspend_marker) return;

    /* park: freeze mid-crossing until the suspension completes (pure memory
     * only — see the block comment above) */
    InterlockedIncrement(&g_poll_parked);
    poll_event(RK_POLL_PARK, th);
    {
        /* bounded park: a cooperative suspension lasts milliseconds; if the
         * armed flag outlives the park budget the GC driver itself died
         * mid-suspension and nobody will ever drop the flag — give up and
         * let the thread proceed so the process fails visibly instead of
         * deadlocking every crossing behind a stuck armed bit */
        ULONG64 spins = 0;
        while ((*g_trap_threads & 0x2) && ++spins < 0x4000000)
            __builtin_ia32_pause();
    }
    InterlockedDecrement(&g_poll_parked);
    poll_event(RK_POLL_WAKE, th);
}

/* dispatcher slot: syscall / unix-call return */
static void WINAPI mrt100_gc_poll(void)
{
    mrt100_gc_poll_impl(0);
}

/* wait-entry slot: blocking-wait entry (wineserver / in-process futex) */
static void WINAPI mrt100_gc_poll_wait_entry(void)
{
    mrt100_gc_poll_impl(1);
}

static void register_gc_poll(void)
{
    HMODULE mrt, hntdll;

    if (InterlockedCompareExchange(&g_poll_registered, 1, 0) != 0) return;

    /* g_poll_tls is allocated in DllMain(DLL_PROCESS_ATTACH), i.e. before
     * mrt100_app can start any service thread; the check below only covers
     * exotic load orders. */
    if (g_poll_tls == TLS_OUT_OF_INDEXES)
        g_poll_tls = TlsAlloc();

    mrt = get_mrt100_app();
    if (!mrt)
    {
        InterlockedExchange(&g_poll_registered, 0);
        return;
    }
    g_mrt_module = mrt;
    g_trap_threads = (volatile ULONG32 *)GetProcAddress(mrt, "RhpTrapThreads");
    pRhpGetCurrentThread = (ULONG64 (WINAPI *)(void))GetProcAddress(mrt, "RhpGetCurrentThread");
    g_suspend_marker = (volatile ULONG64 *)((char *)mrt + 0x2eb88);

    hntdll = GetModuleHandleW(L"ntdll.dll");
    if (hntdll)
        pRegisterGcPoll = (void (WINAPI *)(void *))GetProcAddress(hntdll, "WINE_RegisterGcPoll");
    pRegisterGcPollWait = (void (WINAPI *)(void *))GetProcAddress(hntdll, "WINE_RegisterGcPollWaitEntry");

    if (g_trap_threads && pRegisterGcPoll)
    {
        pRegisterGcPoll(mrt100_gc_poll);
        if (pRegisterGcPollWait)
            pRegisterGcPollWait(mrt100_gc_poll_wait_entry);
        TRACE("gc safepoint poll registered (trap flag %p)\n", (void *)g_trap_threads);
    }
    else
    {
        InterlockedExchange(&g_poll_registered, 0);
    }
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    (void)lpvReserved;
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hinstDLL);
        /* allocate the poll slot before any service thread can start, so
         * mark_thread_gc_exempt() can never miss its window */
        if (g_poll_tls == TLS_OUT_OF_INDEXES)
            g_poll_tls = TlsAlloc();
        break;
    case DLL_PROCESS_DETACH:
        InterlockedExchange(&g_sweeper_quit, 1);
        if (g_hVectoredHandler)
        {
            RemoveVectoredExceptionHandler(g_hVectoredHandler);
            g_hVectoredHandler = NULL;
        }
        break;
        if (g_hProgressEvent)
        {
            CloseHandle(g_hProgressEvent);
            g_hProgressEvent = NULL;
        }
        break;
    }
    return TRUE;
}
