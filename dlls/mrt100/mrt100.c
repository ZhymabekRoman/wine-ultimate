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
#include "wine/debug.h"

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

    /* Reentrancy, Exception Handling, and Thunk Allocation (slots 17..19) */
    HRESULT (STDMETHODCALLTYPE *CompatibleReentrantWaitAny)(IManagedRuntimeServicesImpl *this, int alertable, ULONG timeout, ULONG count, HANDLE *pHandles, ULONG *pIndex);
    HRESULT (STDMETHODCALLTYPE *SetHardwareExceptionHandler)(IManagedRuntimeServicesImpl *this, HRESULT (WINAPI *pfnHandler)(void *));
    HRESULT (STDMETHODCALLTYPE *AllocateThunksFromTemplate)(IManagedRuntimeServicesImpl *this, void *pTemplate, ULONG count, ULONG_PTR size, void **ppOut);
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

    HeapFree(GetProcessHeap(), 0, arg);
    return cb ? cb(ctx) : 0;
}

static HRESULT CreateBackgroundServiceThread(
    ULONG (WINAPI *pfnCallback)(void *),
    void *pContext,
    const wchar_t *nameW,
    const char *nameA)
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
    return CreateBackgroundServiceThread(pfnCallback, pContext, L".NET Background GC", ".NET Background GC");
}

static HRESULT STDMETHODCALLTYPE Services_StartFinalization(
    IManagedRuntimeServicesImpl *this,
    ULONG (WINAPI *pfnCallback)(void *),
    void *pContext)
{
    (void)this;
    ensure_sweeper_started();
    return CreateBackgroundServiceThread(pfnCallback, pContext, L".NET Finalizer", ".NET Finalizer");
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

static HRESULT STDMETHODCALLTYPE Services_AllocateThunksFromTemplate(
    IManagedRuntimeServicesImpl *this,
    void *pTemplate,
    ULONG count,
    ULONG_PTR size,
    void **ppOut)
{
    SIZE_T total_size;
    void *mem;
    ULONG i;

    (void)this;
    if (!ppOut) return E_POINTER;
    if (count == 0 || size == 0) return E_INVALIDARG;

    total_size = (SIZE_T)count * (SIZE_T)size;
    mem = VirtualAlloc(NULL, total_size, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!mem)
    {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    if (pTemplate)
    {
        for (i = 0; i < count; i++)
        {
            memcpy((BYTE *)mem + ((SIZE_T)i * size), pTemplate, size);
        }
    }
    else
    {
        ZeroMemory(mem, total_size);
    }

    FlushInstructionCache(GetCurrentProcess(), mem, total_size);
    *ppOut = mem;
    return S_OK;
}

/*
 * Dual-dispatch function for Slot 18 (offset 0x90).
 * In IManagedRuntimeServices2, slot 18 is invoked by mrt100_app.dll as AllocateThunksFromTemplate.
 * In a standard C vtable where slot 18 is SetHardwareExceptionHandler, callers invoke it with 1 arg.
 * This dispatcher inspects arg3/arg4/ppOut to safely invoke the intended method.
 */
static HRESULT STDMETHODCALLTYPE Services_Slot18_DualDispatch(
    IManagedRuntimeServicesImpl *this,
    void *arg2,
    ULONG_PTR arg3,
    ULONG_PTR arg4,
    void **ppOut)
{
    if (IsValidWritablePointer(ppOut) && arg3 > 0 && arg4 > 0)
    {
        return Services_AllocateThunksFromTemplate(this, arg2, (ULONG)arg3, arg4, ppOut);
    }
    return Services_SetHardwareExceptionHandler(this, (HRESULT (WINAPI *)(void *))arg2);
}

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
    Services_SetHardwareExceptionHandler,
    Services_AllocateThunksFromTemplate
};

/* Vtable for IManagedRuntimeServices2 (with dual-dispatch at offset 0x90) */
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
    (HRESULT (STDMETHODCALLTYPE *)(IManagedRuntimeServicesImpl *, HRESULT (WINAPI *)(void *)))(void *)Services_Slot18_DualDispatch,
    Services_AllocateThunksFromTemplate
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

static BOOL suspending_in_progress(void)
{
    return g_trap_threads && (*g_trap_threads & 0x2);
}

static void mark_gc_activity(void)
{
    /* RhpTrapThreads bit 0x2 ("suspending in progress") brackets the GC's
     * suspension loop and its stack scan; track the transition so the
     * one-shot per-suspension refresh happens before the scan starts. */
    if (suspending_in_progress())
    {
        if (!InterlockedCompareExchange(&g_suspension_active, 1, 0))
            g_suspension_swept = 0;
    }
    else
    {
        g_suspension_active = 0;
    }
}

static BOOL read_thread_qword(void *addr, ULONG64 *out)
{
    MEMORY_BASIC_INFORMATION mbi;

    if (!addr || (ULONG_PTR)addr < 0x10000)
        return FALSE;
    if (!VirtualQuery(addr, &mbi, sizeof(mbi)))
        return FALSE;
    if (mbi.State != MEM_COMMIT ||
        !(mbi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE |
                         PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY)))
        return FALSE;
    *out = *(volatile ULONG64 *)addr;
    return TRUE;
}

static HMODULE get_mrt100_app(void)
{
    return GetModuleHandleW(L"mrt100_app.dll");
}

static void *get_thread_list_head(void)
{
    HMODULE mrt = get_mrt100_app();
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
 * sync with its live frame (see the block comment above). */
static void sweep_during_gc(void)
{
    void *t;
    int n;

    for (t = get_thread_list_head(), n = 0; t && n < 256; n++)
    {
        char *th = (char *)t;
        ULONG64 live, cached;
        void *next;

        if (!read_thread_qword(th + 0x40, &live) ||
            !read_thread_qword(th + 0x50, &cached) ||
            !read_thread_qword(th + 0x58, (ULONG64 *)&next))
            break;

        if (live && cached != live)
            *(void *volatile *)(th + 0x50) = (void *)live;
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
    while (!g_sweeper_quit)
    {
        void *t;
        int n;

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
                    SwitchToThread();
                }
            }
            continue;
        }

        Sleep(1);

        for (t = get_thread_list_head(), n = 0; t && n < 256; n++)
        {
            char *th = (char *)t;
            ULONG64 live, cached;
            void *next;

            /* The walk runs without the runtime's thread-store lock, so a
             * detaching thread could free its Thread object under us;
             * validate the object is mapped before dereferencing. */
            if (!read_thread_qword(th + 0x40, &live) ||
                !read_thread_qword(th + 0x50, &cached) ||
                !read_thread_qword(th + 0x58, (ULONG64 *)&next))
                break;

            if (!live && cached)
            {
                /* left native mode behind a stale cache: force the next GC
                 * suspension to re-examine this thread from its live state */
                *(void *volatile *)(th + 0x50) = NULL;
                TRACE("invalidated stale cache for thread %lu\n",
                      (ULONG)*(volatile ULONG32 *)(th + 0xa8));
            }
            t = next;
        }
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
        HMODULE mrt = get_mrt100_app();
        if (mrt)
            g_trap_threads = (volatile ULONG32 *)GetProcAddress(mrt, "RhpTrapThreads");
    }

    hThread = CreateThread(NULL, 0, sweeper_proc, NULL, 0, NULL);
    if (hThread)
        CloseHandle(hThread);
    else
        InterlockedExchange(&g_sweeper_started, 0);
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    (void)lpvReserved;
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hinstDLL);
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
