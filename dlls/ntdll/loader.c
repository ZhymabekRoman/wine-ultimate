/*
 * Loader functions
 *
 * Copyright 1995, 2003 Alexandre Julliard
 * Copyright 2002 Dmitry Timoshkov for CodeWeavers
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include <assert.h>
#include <stdarg.h>
#include <stdlib.h>

#include "ntstatus.h"
#include "windef.h"
#include "winnt.h"
#include "winioctl.h"
#include "winternl.h"
#include "delayloadhandler.h"

#include "wine/exception.h"
#include "wine/debug.h"
#include "wine/list.h"
#include "ntdll_misc.h"
#include "ddk/ntddk.h"
#include "ddk/wdm.h"

#if defined(__x86_64__) && !defined(__arm64ec__)
# include <emmintrin.h>
#endif

WINE_DEFAULT_DEBUG_CHANNEL(module);
WINE_DECLARE_DEBUG_CHANNEL(relay);
WINE_DECLARE_DEBUG_CHANNEL(snoop);
WINE_DECLARE_DEBUG_CHANNEL(loaddll);
WINE_DECLARE_DEBUG_CHANNEL(imports);
WINE_DECLARE_DEBUG_CHANNEL(loader);  /* for the SxS path redirection trace */

#ifdef _WIN64
#define DEFAULT_SECURITY_COOKIE_64  (((ULONGLONG)0x00002b99 << 32) | 0x2ddfa232)
#endif
#define DEFAULT_SECURITY_COOKIE_32  0xbb40e64e
#define DEFAULT_SECURITY_COOKIE_16  (DEFAULT_SECURITY_COOKIE_32 >> 16)

#ifdef __i386__
static const WCHAR pe_dir[] = L"\\i386-windows";
#elif defined __x86_64__
static const WCHAR pe_dir[] = L"\\x86_64-windows";
#elif defined __arm__
static const WCHAR pe_dir[] = L"\\arm-windows";
#elif defined __aarch64__
static const WCHAR pe_dir[] = L"\\aarch64-windows";
#else
static const WCHAR pe_dir[] = L"";
#endif

/* we don't want to include winuser.h */
#define RT_MANIFEST                         ((ULONG_PTR)24)
#define ISOLATIONAWARE_MANIFEST_RESOURCE_ID ((ULONG_PTR)2)

typedef DWORD (CALLBACK *DLLENTRYPROC)(HMODULE,DWORD,LPVOID);
typedef void  (CALLBACK *LDRENUMPROC)(LDR_DATA_TABLE_ENTRY *, void *, BOOLEAN *);

static void __fastcall default_thread_init_func( DWORD unknown, LPTHREAD_START_ROUTINE entry, void *arg );
void (FASTCALL *pBaseThreadInitThunk)(DWORD,LPTHREAD_START_ROUTINE,void *) = default_thread_init_func;
NTSTATUS (WINAPI *__wine_unix_call_dispatcher)( unixlib_handle_t, unsigned int, void * ) = NULL;

static DWORD (WINAPI *pCtrlRoutine)(void *);

SYSTEM_DLL_INIT_BLOCK LdrSystemDllInitBlock = { 0xf0 };

void *__wine_syscall_dispatcher = NULL;
unixlib_handle_t __wine_unixlib_handle = 0;

/*
 * GC safepoint poll slot (WINE_RegisterGcPoll).  Lives at a fixed address on
 * the private page behind KUSER_SHARED_DATA (mapped by unix/signal_x86_64.c,
 * which also parks the syscall dispatcher pointer at 0x7ffe1000) so the
 * syscall and unix-call dispatchers can test it on every return without an
 * extra indirection.  A runtime hosting a cooperative GC registers a
 * callback that parks the calling thread while a suspension is in flight;
 * NULL disables the poll.  Non-.NET processes never register and pay only
 * one compare per syscall return.
 */
#define GC_POLL_SLOT       ((void **)0x7ffe1008)
#define GC_POLL_WAIT_SLOT  ((void **)0x7ffe1010)

void WINAPI WINE_RegisterGcPoll( void *callback )
{
    /* the private page behind KUSER_SHARED_DATA is created with a raw mmap
     * in signal_init_process, so it is invisible to NtQueryVirtualMemory;
     * it always exists by the time any PE code can call this export. */
    InterlockedExchangePointer( GC_POLL_SLOT, callback );
    TRACE_(module)( "WINE_RegisterGcPoll(%p): slot %p\n", callback, GC_POLL_SLOT );
}

/* Second poll site: entry into blocking waits (server_wait and the
 * in-process futex paths).  A managed thread about to block would otherwise
 * stay unparked for the whole armed window; a runtime registers a callback
 * here to park it (or refresh its suspension bookkeeping) before the wait
 * starts.  Same contract as the dispatcher slot: pure memory, no syscalls. */
void WINAPI WINE_RegisterGcPollWaitEntry( void *callback )
{
    InterlockedExchangePointer( GC_POLL_WAIT_SLOT, callback );
    TRACE_(module)( "WINE_RegisterGcPollWaitEntry(%p): slot %p\n", callback, GC_POLL_WAIT_SLOT );
}

/* windows directory */
const WCHAR windows_dir[] = L"C:\\windows";
/* system directory with trailing backslash */
static const WCHAR system_dir[] = L"C:\\windows\\system32\\";

/* system search path */
static const WCHAR system_path[] = L"C:\\windows\\system32;C:\\windows\\system;C:\\windows";

static BOOL is_prefix_bootstrap;  /* are we bootstrapping the prefix? */
static BOOL imports_fixup_done = FALSE;  /* set once the imports have been fixed up, before attaching them */
static BOOL process_detaching = FALSE;  /* set on process detach to avoid deadlocks with thread detach */
static int free_lib_count;   /* recursion depth of LdrUnloadDll calls */
static LONG path_safe_mode;  /* path mode set by RtlSetSearchPathMode */
static LONG dll_safe_mode = 1;  /* dll search mode */
static UNICODE_STRING dll_directory;  /* extra path for LdrSetDllDirectory */
static UNICODE_STRING system_dll_path; /* path to search for system dependency dlls */
static DWORD default_search_flags;  /* default flags set by LdrSetDefaultDllDirectories */
static WCHAR *default_load_path;    /* default dll search path */
static HANDLE known_dlls_ntdir;  /* NT directory containing known dlls sections */

struct dll_dir_entry
{
    struct list entry;
    WCHAR       dir[1];
};

static struct list dll_dir_list = LIST_INIT( dll_dir_list );  /* extra dirs from LdrAddDllDirectory */

struct ldr_notification
{
    struct list                    entry;
    PLDR_DLL_NOTIFICATION_FUNCTION callback;
    void                           *context;
};

static struct list ldr_notifications = LIST_INIT( ldr_notifications );

static const char * const reason_names[] =
{
    "PROCESS_DETACH",
    "PROCESS_ATTACH",
    "THREAD_ATTACH",
    "THREAD_DETACH",
};

struct file_id
{
    BYTE ObjectId[16];
    BYTE BirthVolumeId[16];
};

#define HASH_MAP_SIZE 32
static LIST_ENTRY hash_table[HASH_MAP_SIZE];

/* internal representation of loaded modules */
typedef struct _wine_modref
{
    LDR_DATA_TABLE_ENTRY  ldr;
    struct file_id        id;
    ULONG                 CheckSum;
    BOOL                  system;
} WINE_MODREF;

/* context passed around when resolving imports */
struct import_context
{
    const WCHAR            *load_path;
    WINE_MODREF            *importer;
    HMODULE                 module;
    IMAGE_EXPORT_DIRECTORY *exports;
    DWORD                   exp_size;
    BOOL                    dynamic;
    int                     fwd_depth;
};

static UINT tls_module_count = 32;     /* number of modules with TLS directory */
static IMAGE_TLS_DIRECTORY *tls_dirs;  /* array of TLS directories */

static RTL_CRITICAL_SECTION loader_section;
static RTL_CRITICAL_SECTION_DEBUG critsect_debug =
{
    0, 0, &loader_section,
    { &critsect_debug.ProcessLocksList, &critsect_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": loader_section") }
};
static RTL_CRITICAL_SECTION loader_section = { &critsect_debug, -1, 0, 0, 0, 0 };

static CRITICAL_SECTION dlldir_section;
static CRITICAL_SECTION_DEBUG dlldir_critsect_debug =
{
    0, 0, &dlldir_section,
    { &dlldir_critsect_debug.ProcessLocksList, &dlldir_critsect_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": dlldir_section") }
};
static CRITICAL_SECTION dlldir_section = { &dlldir_critsect_debug, -1, 0, 0, 0, 0 };

static RTL_CRITICAL_SECTION peb_lock;
static RTL_CRITICAL_SECTION_DEBUG peb_critsect_debug =
{
    0, 0, &peb_lock,
    { &peb_critsect_debug.ProcessLocksList, &peb_critsect_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": peb_lock") }
};
static RTL_CRITICAL_SECTION peb_lock = { &peb_critsect_debug, -1, 0, 0, 0, 0 };

static PEB_LDR_DATA ldr =
{
    sizeof(ldr), TRUE, NULL,
    { &ldr.InLoadOrderModuleList, &ldr.InLoadOrderModuleList },
    { &ldr.InMemoryOrderModuleList, &ldr.InMemoryOrderModuleList },
    { &ldr.InInitializationOrderModuleList, &ldr.InInitializationOrderModuleList }
};

static RTL_RB_TREE base_address_index_tree;

static RTL_BITMAP tls_bitmap;
static RTL_BITMAP tls_expansion_bitmap;

static WINE_MODREF *cached_modref;
static WINE_MODREF *last_failed_modref;

static LDR_DDAG_NODE *node_ntdll, *node_kernel32;

static NTSTATUS load_dll( const WCHAR *load_path, const WCHAR *libname, DWORD flags, WINE_MODREF** pwm, BOOL system );
static NTSTATUS process_attach( LDR_DDAG_NODE *node, LPVOID lpReserved );
static NTSTATUS find_ordinal_export( const struct import_context *context, DWORD ordinal, FARPROC *proc );
static NTSTATUS find_named_export( const struct import_context *context, const char *name, int hint, FARPROC *proc );

/* check whether the file name contains a path */
static inline BOOL contains_path( LPCWSTR name )
{
    return ((*name && (name[1] == ':')) || wcschr(name, '/') || wcschr(name, '\\'));
}

#define RTL_UNLOAD_EVENT_TRACE_NUMBER 64

typedef struct _RTL_UNLOAD_EVENT_TRACE
{
    void *BaseAddress;
    SIZE_T SizeOfImage;
    ULONG Sequence;
    ULONG TimeDateStamp;
    ULONG CheckSum;
    WCHAR ImageName[32];
} RTL_UNLOAD_EVENT_TRACE, *PRTL_UNLOAD_EVENT_TRACE;

static RTL_UNLOAD_EVENT_TRACE unload_traces[RTL_UNLOAD_EVENT_TRACE_NUMBER];
static RTL_UNLOAD_EVENT_TRACE *unload_trace_ptr;
static unsigned int unload_trace_seq;

static void __fastcall default_thread_init_func( DWORD unknown, LPTHREAD_START_ROUTINE entry, void *arg )
{
    RtlExitUserThread( entry( arg ) );
}

static void module_push_unload_trace( const WINE_MODREF *wm )
{
    RTL_UNLOAD_EVENT_TRACE *ptr = &unload_traces[unload_trace_seq];
    const LDR_DATA_TABLE_ENTRY *ldr = &wm->ldr;
    unsigned int len = min(sizeof(ptr->ImageName) - sizeof(WCHAR), ldr->BaseDllName.Length);

    ptr->BaseAddress = ldr->DllBase;
    ptr->SizeOfImage = ldr->SizeOfImage;
    ptr->Sequence = unload_trace_seq;
    ptr->TimeDateStamp = ldr->TimeDateStamp;
    ptr->CheckSum = wm->CheckSum;
    memcpy(ptr->ImageName, ldr->BaseDllName.Buffer, len);
    ptr->ImageName[len / sizeof(*ptr->ImageName)] = 0;

    unload_trace_seq = (unload_trace_seq + 1) % ARRAY_SIZE(unload_traces);
    unload_trace_ptr = unload_traces;
}

static int rtl_rb_tree_put( RTL_RB_TREE *tree, const void *key, RTL_BALANCED_NODE *entry,
                            int (*compare_func)( const void *key, const RTL_BALANCED_NODE *entry ))
{
    RTL_BALANCED_NODE *parent = tree->root;
    BOOLEAN right = 0;
    int c;

    while (parent)
    {
        if (!(c = compare_func( key, parent ))) return -1;
        right = c > 0;
        if (!parent->Children[right]) break;
        parent = parent->Children[right];
    }
    RtlRbInsertNodeEx( tree, parent, right, entry );
    return 0;
}

static RTL_BALANCED_NODE *rtl_rb_tree_get( RTL_RB_TREE *tree, const void *key,
                                           int (*compare_func)( const void *key, const RTL_BALANCED_NODE *entry ))
{
    RTL_BALANCED_NODE *parent = tree->root;
    int c;

    while (parent)
    {
        if (!(c = compare_func( key, parent ))) return parent;
        parent = parent->Children[c > 0];
    }
    return NULL;
}


/*********************************************************************
 *           RtlGetUnloadEventTrace [NTDLL.@]
 */
RTL_UNLOAD_EVENT_TRACE * WINAPI RtlGetUnloadEventTrace(void)
{
    return unload_traces;
}

/*********************************************************************
 *           RtlGetUnloadEventTraceEx [NTDLL.@]
 */
void WINAPI RtlGetUnloadEventTraceEx(ULONG **size, ULONG **count, void **trace)
{
    static ULONG element_size = sizeof(*unload_traces);
    static ULONG element_count = ARRAY_SIZE(unload_traces);

    *size = &element_size;
    *count = &element_count;
    *trace = &unload_trace_ptr;
}

/*************************************************************************
 *		call_dll_entry_point
 *
 * Some brain-damaged dlls (ir32_32.dll for instance) modify ebx in
 * their entry point, so we need a small asm wrapper. Testing indicates
 * that only modifying esi leads to a crash, so use this one to backup
 * ebp while running the dll entry proc.
 */
#if defined(__i386__)
extern BOOL call_dll_entry_point( DLLENTRYPROC proc, void *module, UINT reason, void *reserved );
__ASM_GLOBAL_FUNC(call_dll_entry_point,
                  "pushl %ebp\n\t"
                  __ASM_CFI(".cfi_adjust_cfa_offset 4\n\t")
                  __ASM_CFI(".cfi_rel_offset %ebp,0\n\t")
                  "movl %esp,%ebp\n\t"
                  __ASM_CFI(".cfi_def_cfa_register %ebp\n\t")
                  "pushl %ebx\n\t"
                  __ASM_CFI(".cfi_rel_offset %ebx,-4\n\t")
                  "pushl %esi\n\t"
                  __ASM_CFI(".cfi_rel_offset %esi,-8\n\t")
                  "pushl %edi\n\t"
                  __ASM_CFI(".cfi_rel_offset %edi,-12\n\t")
                  "movl %ebp,%esi\n\t"
                  __ASM_CFI(".cfi_def_cfa_register %esi\n\t")
                  "pushl 20(%ebp)\n\t"
                  "pushl 16(%ebp)\n\t"
                  "pushl 12(%ebp)\n\t"
                  "movl 8(%ebp),%eax\n\t"
                  "call *%eax\n\t"
                  "movl %esi,%ebp\n\t"
                  __ASM_CFI(".cfi_def_cfa_register %ebp\n\t")
                  "leal -12(%ebp),%esp\n\t"
                  "popl %edi\n\t"
                  __ASM_CFI(".cfi_same_value %edi\n\t")
                  "popl %esi\n\t"
                  __ASM_CFI(".cfi_same_value %esi\n\t")
                  "popl %ebx\n\t"
                  __ASM_CFI(".cfi_same_value %ebx\n\t")
                  "popl %ebp\n\t"
                  __ASM_CFI(".cfi_def_cfa %esp,4\n\t")
                  __ASM_CFI(".cfi_same_value %ebp\n\t")
                  "ret" )
#elif defined(__x86_64__) && !defined(__arm64ec__)
extern BOOL CDECL call_dll_entry_point( DLLENTRYPROC proc, void *module, UINT reason, void *reserved );
/* Some apps modify rbx in TLS entry point. */
__ASM_GLOBAL_FUNC(call_dll_entry_point,
                  "pushq %rbx\n\t"
                  __ASM_SEH(".seh_pushreg %rbx\n\t")
                  __ASM_CFI(".cfi_adjust_cfa_offset 8\n\t")
                  __ASM_CFI(".cfi_rel_offset %rbx,0\n\t")
                  "subq $48,%rsp\n\t"
                  __ASM_SEH(".seh_stackalloc 48\n\t")
                  __ASM_SEH(".seh_endprologue\n\t")
                  __ASM_CFI(".cfi_adjust_cfa_offset 48\n\t")
                  "mov %rcx,%r10\n\t"
                  "mov %rdx,%rcx\n\t"
                  "mov %r8d,%edx\n\t"
                  "mov %r9,%r8\n\t"
                  "call *%r10\n\t"
                  "addq $48,%rsp\n\t"
                  __ASM_CFI(".cfi_adjust_cfa_offset -48\n\t")
                  "popq %rbx\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   __ASM_CFI(".cfi_same_value %rbx\n\t")
                  "ret" )
#else
static inline BOOL call_dll_entry_point( DLLENTRYPROC proc, void *module,
                                         UINT reason, void *reserved )
{
    return proc( module, reason, reserved );
}
#endif


#if defined(__i386__) || defined(__x86_64__) || defined(__arm__) || defined(__aarch64__)
/*************************************************************************
 *		stub_entry_point
 *
 * Entry point for stub functions.
 */
static void WINAPI stub_entry_point( const char *dll, const char *name, void *ret_addr )
{
    EXCEPTION_RECORD rec;

    rec.ExceptionCode           = EXCEPTION_WINE_STUB;
    rec.ExceptionFlags          = EXCEPTION_NONCONTINUABLE;
    rec.ExceptionRecord         = NULL;
    rec.ExceptionAddress        = ret_addr;
    rec.NumberParameters        = 2;
    rec.ExceptionInformation[0] = (ULONG_PTR)dll;
    rec.ExceptionInformation[1] = (ULONG_PTR)name;
    for (;;) RtlRaiseException( &rec );
}


#pragma pack(push,1)
#ifdef __i386__
struct stub
{
    BYTE        pushl1;     /* pushl $name */
    const char *name;
    BYTE        pushl2;     /* pushl $dll */
    const char *dll;
    BYTE        call;       /* call stub_entry_point */
    DWORD       entry;
};
#elif defined(__arm__)
struct stub
{
    DWORD ldr_r0;        /* ldr r0, $dll */
    DWORD ldr_r1;        /* ldr r1, $name */
    DWORD mov_r2_lr;     /* mov r2, lr */
    DWORD ldr_pc_pc;     /* ldr pc, [pc, #4] */
    const char *dll;
    const char *name;
    const void* entry;
};
#elif defined(__aarch64__)
struct stub
{
    DWORD ldr_x0;        /* ldr x0, $dll */
    DWORD ldr_x1;        /* ldr x1, $name */
    DWORD mov_x2_lr;     /* mov x2, lr */
    DWORD ldr_x16;       /* ldr x16, $entry */
    DWORD br_x16;        /* br x16 */
    const char *dll;
    const char *name;
    const void *entry;
};
#else
struct stub
{
    BYTE movq_rdi[2];      /* movq $dll,%rdi */
    const char *dll;
    BYTE movq_rsi[2];      /* movq $name,%rsi */
    const char *name;
    BYTE movq_rsp_rdx[4];  /* movq (%rsp),%rdx */
    BYTE movq_rax[2];      /* movq $entry, %rax */
    const void* entry;
    BYTE jmpq_rax[2];      /* jmp %rax */
};
#endif
#pragma pack(pop)

/*************************************************************************
 *		allocate_stub
 *
 * Allocate a stub entry point.
 */
static ULONG_PTR allocate_stub( const char *dll, const char *name )
{
#define MAX_SIZE 65536
    static struct stub *stubs;
    static unsigned int nb_stubs;
    struct stub *stub;

    if (nb_stubs >= MAX_SIZE / sizeof(*stub)) return 0xdeadbeef;

    if (!stubs)
    {
        SIZE_T size = MAX_SIZE;
        if (NtAllocateVirtualMemory( NtCurrentProcess(), (void **)&stubs, 0, &size,
                                     MEM_COMMIT, PAGE_EXECUTE_READWRITE ) != STATUS_SUCCESS)
            return 0xdeadbeef;
    }
    stub = &stubs[nb_stubs++];
#ifdef __i386__
    stub->pushl1    = 0x68;  /* pushl $name */
    stub->name      = name;
    stub->pushl2    = 0x68;  /* pushl $dll */
    stub->dll       = dll;
    stub->call      = 0xe8;  /* call stub_entry_point */
    stub->entry     = (BYTE *)stub_entry_point - (BYTE *)(&stub->entry + 1);
#elif defined(__arm__)
    stub->ldr_r0    = 0xe59f0008;   /* ldr r0, [pc, #8] ($dll) */
    stub->ldr_r1    = 0xe59f1008;   /* ldr r1, [pc, #8] ($name) */
    stub->mov_r2_lr = 0xe1a0200e;   /* mov r2, lr */
    stub->ldr_pc_pc = 0xe59ff004;   /* ldr pc, [pc, #4] */
    stub->dll       = dll;
    stub->name      = name;
    stub->entry     = stub_entry_point;
#elif defined(__aarch64__)
    stub->ldr_x0    = 0x580000a0; /* ldr x0, #20 ($dll) */
    stub->ldr_x1    = 0x580000c1; /* ldr x1, #24 ($name) */
    stub->mov_x2_lr = 0xaa1e03e2; /* mov x2, lr */
    stub->ldr_x16   = 0x580000d0; /* ldr x16, #24 ($entry) */
    stub->br_x16    = 0xd61f0200; /* br x16 */
    stub->dll       = dll;
    stub->name      = name;
    stub->entry     = stub_entry_point;
#else
    stub->movq_rdi[0]     = 0x48;  /* movq $dll,%rcx */
    stub->movq_rdi[1]     = 0xb9;
    stub->dll             = dll;
    stub->movq_rsi[0]     = 0x48;  /* movq $name,%rdx */
    stub->movq_rsi[1]     = 0xba;
    stub->name            = name;
    stub->movq_rsp_rdx[0] = 0x4c;  /* movq (%rsp),%r8 */
    stub->movq_rsp_rdx[1] = 0x8b;
    stub->movq_rsp_rdx[2] = 0x04;
    stub->movq_rsp_rdx[3] = 0x24;
    stub->movq_rax[0]     = 0x48;  /* movq $entry, %rax */
    stub->movq_rax[1]     = 0xb8;
    stub->entry           = stub_entry_point;
    stub->jmpq_rax[0]     = 0xff;  /* jmp %rax */
    stub->jmpq_rax[1]     = 0xe0;
#endif
    return (ULONG_PTR)stub;
}

#else  /* __i386__ */
static inline ULONG_PTR allocate_stub( const char *dll, const char *name ) { return 0xdeadbeef; }
#endif  /* __i386__ */

/* call ldr notifications */
static void call_ldr_notifications( ULONG reason, LDR_DATA_TABLE_ENTRY *module )
{
    struct ldr_notification *notify, *notify_next;
    LDR_DLL_NOTIFICATION_DATA data;

    if (process_detaching && reason == LDR_DLL_NOTIFICATION_REASON_UNLOADED) return;

    data.Loaded.Flags       = 0;
    data.Loaded.FullDllName = &module->FullDllName;
    data.Loaded.BaseDllName = &module->BaseDllName;
    data.Loaded.DllBase     = module->DllBase;
    data.Loaded.SizeOfImage = module->SizeOfImage;

    LIST_FOR_EACH_ENTRY_SAFE( notify, notify_next, &ldr_notifications, struct ldr_notification, entry )
    {
        TRACE_(relay)("\1Call LDR notification callback (proc=%p,reason=%lu,data=%p,context=%p)\n",
                notify->callback, reason, &data, notify->context );

        notify->callback(reason, &data, notify->context);

        TRACE_(relay)("\1Ret  LDR notification callback (proc=%p,reason=%lu,data=%p,context=%p)\n",
                notify->callback, reason, &data, notify->context );
    }
}

/* compare base address */
static int base_address_compare( const void *key, const RTL_BALANCED_NODE *entry )
{
    const LDR_DATA_TABLE_ENTRY *mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, BaseAddressIndexNode);
    const char *base = key;

    if (base < (char *)mod->DllBase) return -1;
    if (base > (char *)mod->DllBase) return 1;
    return 0;
}

/* compute basename hash */
static ULONG hash_basename( const UNICODE_STRING *basename )
{
    ULONG hash = 0;

    RtlHashUnicodeString( basename, TRUE, HASH_STRING_ALGORITHM_DEFAULT, &hash );
    return hash % HASH_MAP_SIZE;
}

/* build NT name for dll in system directory */
static void build_sysdir_nt_name( const WCHAR *name, UNICODE_STRING *nt_name )
{
    nt_name->Length = (4 + wcslen(system_dir) + wcslen(name)) * sizeof(WCHAR);
    nt_name->Buffer = RtlAllocateHeap( GetProcessHeap(), 0, nt_name->Length + sizeof(WCHAR) );
    wcscpy( nt_name->Buffer, L"\\??\\" );
    wcscat( nt_name->Buffer, system_dir );
    wcscat( nt_name->Buffer, name );
}

/*************************************************************************
 *		get_modref
 *
 * Looks for the referenced HMODULE in the current process
 * The loader_section must be locked while calling this function.
 */
static WINE_MODREF *get_modref( HMODULE hmod )
{
    PLDR_DATA_TABLE_ENTRY mod;
    RTL_BALANCED_NODE *node;

    if (cached_modref && cached_modref->ldr.DllBase == hmod) return cached_modref;

    if (!(node = rtl_rb_tree_get( &base_address_index_tree, hmod, base_address_compare ))) return NULL;
    mod = CONTAINING_RECORD(node, LDR_DATA_TABLE_ENTRY, BaseAddressIndexNode);
    return cached_modref = CONTAINING_RECORD(mod, WINE_MODREF, ldr);
}


/**********************************************************************
 *	    find_basename_module
 *
 * Find a module from its base name.
 * The loader_section must be locked while calling this function
 */
static WINE_MODREF *find_basename_module( LPCWSTR name )
{
    PLIST_ENTRY mark, entry;
    UNICODE_STRING name_str;

    RtlInitUnicodeString( &name_str, name );

    if (cached_modref && !(cached_modref->ldr.Flags & LDR_REDIRECTED)
        && RtlEqualUnicodeString( &name_str, &cached_modref->ldr.BaseDllName, TRUE ))
        return cached_modref;

    mark = &hash_table[hash_basename( &name_str )];
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        WINE_MODREF *mod = CONTAINING_RECORD(entry, WINE_MODREF, ldr.HashLinks);
        if (!mod->system && !(mod->ldr.Flags & LDR_REDIRECTED)
            && RtlEqualUnicodeString( &name_str, &mod->ldr.BaseDllName, TRUE ))
        {
            cached_modref = CONTAINING_RECORD(mod, WINE_MODREF, ldr);
            return cached_modref;
        }
    }
    return NULL;
}


/**********************************************************************
 *	    find_fullname_module
 *
 * Find a module from its full path name.
 * The loader_section must be locked while calling this function
 */
static WINE_MODREF *find_fullname_module( const UNICODE_STRING *nt_name )
{
    PLIST_ENTRY mark, entry;
    UNICODE_STRING name = *nt_name;

    if (name.Length <= 4 * sizeof(WCHAR)) return NULL;
    name.Length -= 4 * sizeof(WCHAR);  /* for \??\ prefix */
    name.Buffer += 4;

    if (cached_modref && RtlEqualUnicodeString( &name, &cached_modref->ldr.FullDllName, TRUE ))
        return cached_modref;

    mark = &NtCurrentTeb()->Peb->LdrData->InLoadOrderModuleList;
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        LDR_DATA_TABLE_ENTRY *mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        if (RtlEqualUnicodeString( &name, &mod->FullDllName, TRUE ))
        {
            cached_modref = CONTAINING_RECORD(mod, WINE_MODREF, ldr);
            return cached_modref;
        }
    }
    return NULL;
}


/**********************************************************************
 *	    find_fileid_module
 *
 * Find a module from its file id.
 * The loader_section must be locked while calling this function
 */
static WINE_MODREF *find_fileid_module( const struct file_id *id )
{
    LIST_ENTRY *mark, *entry;

    if (cached_modref && !memcmp( &cached_modref->id, id, sizeof(*id) )) return cached_modref;

    mark = &NtCurrentTeb()->Peb->LdrData->InLoadOrderModuleList;
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        LDR_DATA_TABLE_ENTRY *mod = CONTAINING_RECORD( entry, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks );
        WINE_MODREF *wm = CONTAINING_RECORD( mod, WINE_MODREF, ldr );

        if (!memcmp( &wm->id, id, sizeof(*id) ))
        {
            cached_modref = wm;
            return wm;
        }
    }
    return NULL;
}


/******************************************************************************
 *	get_apiset_entry
 */
static NTSTATUS get_apiset_entry( const API_SET_NAMESPACE *map, const WCHAR *name, ULONG len,
                                  const API_SET_NAMESPACE_ENTRY **entry )
{
    const API_SET_HASH_ENTRY *hash_entry;
    ULONG hash, i, hash_len;
    int min, max;

    if (len <= 4) return STATUS_INVALID_PARAMETER;
    if (wcsnicmp( name, L"api-", 4 ) && wcsnicmp( name, L"ext-", 4 )) return STATUS_INVALID_PARAMETER;
    if (!map) return STATUS_APISET_NOT_PRESENT;

    for (i = hash_len = 0; i < len; i++)
    {
        if (name[i] == '.') break;
        if (name[i] == '-') hash_len = i;
    }
    for (i = hash = 0; i < hash_len; i++)
        hash = hash * map->HashFactor + ((name[i] >= 'A' && name[i] <= 'Z') ? name[i] + 32 : name[i]);

    hash_entry = (API_SET_HASH_ENTRY *)((char *)map + map->HashOffset);
    min = 0;
    max = map->Count - 1;
    while (min <= max)
    {
        int pos = (min + max) / 2;
        if (hash_entry[pos].Hash < hash) min = pos + 1;
        else if (hash_entry[pos].Hash > hash) max = pos - 1;
        else
        {
            *entry = (API_SET_NAMESPACE_ENTRY *)((char *)map + map->EntryOffset) + hash_entry[pos].Index;
            if ((*entry)->HashedLength != hash_len * sizeof(WCHAR)) break;
            if (wcsnicmp( (WCHAR *)((char *)map + (*entry)->NameOffset), name, hash_len )) break;
            return STATUS_SUCCESS;
        }
    }
    return STATUS_APISET_NOT_PRESENT;
}


/******************************************************************************
 *	get_apiset_target
 */
static NTSTATUS get_apiset_target( const API_SET_NAMESPACE *map, const API_SET_NAMESPACE_ENTRY *entry,
                                   const WCHAR *host, UNICODE_STRING *ret )
{
    const API_SET_VALUE_ENTRY *value = (API_SET_VALUE_ENTRY *)((char *)map + entry->ValueOffset);
    ULONG i, len;

    if (!entry->ValueCount) return STATUS_DLL_NOT_FOUND;
    if (host)
    {
        /* look for specific host in entries 1..n, entry 0 is the default */
        for (i = 1; i < entry->ValueCount; i++)
        {
            len = value[i].NameLength / sizeof(WCHAR);
            if (!wcsnicmp( host, (WCHAR *)((char *)map + value[i].NameOffset), len ) && !host[len])
            {
                value += i;
                break;
            }
        }
    }
    if (!value->ValueOffset) return STATUS_DLL_NOT_FOUND;
    ret->Buffer = (WCHAR *)((char *)map + value->ValueOffset);
    ret->Length = value->ValueLength;
    return STATUS_SUCCESS;
}


/**********************************************************************
 *	    build_import_name
 */
static NTSTATUS build_import_name( WINE_MODREF *importer, WCHAR buffer[256], const char *import, int len )
{
    const API_SET_NAMESPACE *map = NtCurrentTeb()->Peb->ApiSetMap;
    const API_SET_NAMESPACE_ENTRY *entry;
    const WCHAR *host = importer->ldr.BaseDllName.Buffer;
    UNICODE_STRING str;

    while (len && import[len-1] == ' ') len--;  /* remove trailing spaces */
    if (len + sizeof(".dll") > 256) return STATUS_DLL_NOT_FOUND;
    ascii_to_unicode( buffer, import, len );
    buffer[len] = 0;
    if (!wcschr( buffer, '.' )) wcscpy( buffer + len, L".dll" );

    if (get_apiset_entry( map, buffer, wcslen(buffer), &entry )) return STATUS_SUCCESS;

    if (get_apiset_target( map, entry, host, &str )) return STATUS_DLL_NOT_FOUND;
    if (str.Length >= 256 * sizeof(WCHAR)) return STATUS_DLL_NOT_FOUND;

    TRACE( "found %s for %s\n", debugstr_us(&str), debugstr_w(buffer));
    memcpy( buffer, str.Buffer, str.Length );
    buffer[str.Length / sizeof(WCHAR)] = 0;
    return STATUS_SUCCESS;
}


/**********************************************************************
 *	    append_dll_ext
 */
static WCHAR *append_dll_ext( const WCHAR *name )
{
    const WCHAR *ext = wcsrchr( name, '.' );

    if (!ext || wcschr( ext, '/' ) || wcschr( ext, '\\'))
    {
        WCHAR *ret = RtlAllocateHeap( GetProcessHeap(), 0,
                                      wcslen(name) * sizeof(WCHAR) + sizeof(L".dll") );
        if (!ret) return NULL;
        wcscpy( ret, name );
        wcscat( ret, L".dll" );
        return ret;
    }
    return NULL;
}


/***********************************************************************
 *           is_import_dll_system
 */
static BOOL is_import_dll_system( LDR_DATA_TABLE_ENTRY *mod, const IMAGE_IMPORT_DESCRIPTOR *import )
{
    const char *name = get_rva( mod->DllBase, import->Name );

    return !_stricmp( name, "ntdll.dll" ) || !_stricmp( name, "kernel32.dll" );
}

/**********************************************************************
 *	    insert_single_list_tail
 */
static void insert_single_list_after( LDRP_CSLIST *list, SINGLE_LIST_ENTRY *prev, SINGLE_LIST_ENTRY *entry )
{
    if (!list->Tail)
    {
        assert( !prev );
        entry->Next = entry;
        list->Tail = entry;
        return;
    }
    if (!prev)
    {
        /* Insert at head. */
        entry->Next = list->Tail->Next;
        list->Tail->Next = entry;
        return;
    }
    entry->Next = prev->Next;
    prev->Next = entry;
    if (prev == list->Tail) list->Tail = entry;
}

/**********************************************************************
 *	    remove_single_list_entry
 */
static void remove_single_list_entry( LDRP_CSLIST *list, SINGLE_LIST_ENTRY *entry )
{
    SINGLE_LIST_ENTRY *prev;

    assert( list->Tail );

    if (entry->Next == entry)
    {
        assert( list->Tail == entry );
        list->Tail = NULL;
        return;
    }

    prev = list->Tail->Next;
    while (prev->Next != entry && prev != list->Tail)
        prev = prev->Next;
    assert( prev->Next == entry );
    prev->Next = entry->Next;
    if (list->Tail == entry) list->Tail = prev;
    entry->Next = NULL;
}

static LDR_DEPENDENCY *find_module_dependency( LDR_DDAG_NODE *from, LDR_DDAG_NODE *to )
{
    SINGLE_LIST_ENTRY *entry, *mark = from->Dependencies.Tail;

    if (!mark) return NULL;

    for (entry = mark->Next; entry != mark; entry = entry->Next)
    {
        LDR_DEPENDENCY *dep = CONTAINING_RECORD( entry, LDR_DEPENDENCY, dependency_to_entry );
        if (dep->dependency_to == to && dep->dependency_from == from) return dep;
    }

    return NULL;
}

/**********************************************************************
 *	    add_module_dependency_after
 */
static BOOL add_module_dependency_after( LDR_DDAG_NODE *from, LDR_DDAG_NODE *to,
                                         SINGLE_LIST_ENTRY *dep_after )
{
    LDR_DEPENDENCY *dep;

    if ((dep = find_module_dependency( from, to )))
    {
        /* Dependency already exists; consume the module reference stolen from the caller */
        WINE_MODREF *wm = CONTAINING_RECORD( to->Modules.Flink, WINE_MODREF, ldr.NodeModuleLink );
        assert( wm->ldr.LoadCount != 1 );
        if (wm->ldr.LoadCount != -1) wm->ldr.LoadCount--;
        return TRUE;
    }

    if (!(dep = RtlAllocateHeap( GetProcessHeap(), 0, sizeof(*dep) ))) return FALSE;

    dep->dependency_from = from;
    insert_single_list_after( &from->Dependencies, dep_after, &dep->dependency_to_entry );
    dep->dependency_to = to;
    insert_single_list_after( &to->IncomingDependencies, NULL, &dep->dependency_from_entry );

    return TRUE;
}

/**********************************************************************
 *	    add_module_dependency
 */
static BOOL add_module_dependency( LDR_DDAG_NODE *from, LDR_DDAG_NODE *to )
{
    return add_module_dependency_after( from, to, from->Dependencies.Tail );
}

/**********************************************************************
 *	    remove_module_dependency
 */
static void remove_module_dependency( LDR_DEPENDENCY *dep )
{
    remove_single_list_entry( &dep->dependency_to->IncomingDependencies, &dep->dependency_from_entry );
    remove_single_list_entry( &dep->dependency_from->Dependencies, &dep->dependency_to_entry );
    RtlFreeHeap( GetProcessHeap(), 0, dep );
}

/**********************************************************************
 *	    walk_node_dependencies
 */
static NTSTATUS walk_node_dependencies( LDR_DDAG_NODE *node, void *context,
                                        NTSTATUS (*callback)( LDR_DDAG_NODE *, void * ))
{
    SINGLE_LIST_ENTRY *entry;
    LDR_DEPENDENCY *dep;
    NTSTATUS status;

    if (!(entry = node->Dependencies.Tail)) return STATUS_SUCCESS;

    do
    {
        entry = entry->Next;
        dep = CONTAINING_RECORD( entry, LDR_DEPENDENCY, dependency_to_entry );
        assert( dep->dependency_from == node );
        if ((status = callback( dep->dependency_to, context ))) break;
    } while (entry != node->Dependencies.Tail);

    return status;
}

/*************************************************************************
 *		forward L1 cache
 *
 * A 64-entry direct-mapped cache in front of the forwarded export resolution
 * path. Resolving a forward (kernel32 -> kernelbase -> ntdll) the slow way
 * costs a strrchr on the forward string, a module name build, a module list
 * walk, an export directory parse and a binary search over thousands of
 * names, and LdrGetProcedureAddress repeats all of that on every single call
 * for the same forwarded name.
 *
 * The (module, forward) pointer pair is a stable key: the forward string is
 * an ASCII string inside the export directory of 'module' itself (it is the
 * string that find_ordinal_export() reads out of that export table), so both
 * halves of the key live in the same image and die together with it. The
 * strcmp() fallback therefore never dereferences a wild pointer: it is only
 * reached when the key module matches, and 'module' is guaranteed to be
 * mapped by the caller (find_ordinal_export() is reading its export table to
 * produce 'forward'). Reloading an image at the same base address keeps those
 * reads inside the mapped range, so at worst a slot compares unequal and the
 * full resolution runs.
 *
 * Synchronization: every access happens with the loader_section lock held
 * (find_forwarded_export() contract), so slot updates need no atomics. Only
 * successful resolutions are cached; failures keep falling through to the
 * full path, which reports the error the caller expects.
 */
struct forward_cache_entry
{
    HMODULE     module;   /* image that owns the forward string            */
    const char *forward;  /* forward string inside that image's export dir */
    FARPROC     proc;     /* resolved target (never NULL in a live slot)   */
};

#define FORWARD_L1_CACHE_SIZE 64
static struct forward_cache_entry forward_l1_cache[FORWARD_L1_CACHE_SIZE];

static inline UINT forward_l1_index( HMODULE module, const char *forward )
{
    return (UINT)((((ULONG_PTR)module >> 4) ^ ((ULONG_PTR)forward >> 3)) & (FORWARD_L1_CACHE_SIZE - 1));
}

/*************************************************************************
 *		find_forwarded_export
 *
 * Find the final function pointer for a forwarded function.
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS find_forwarded_export( const struct import_context *imp_context, const char *forward,
                                       FARPROC *proc )
{
    WINE_MODREF *wm;
    WCHAR mod_name[256];
    const char *end = strrchr(forward, '.');
    NTSTATUS status = STATUS_PROCEDURE_NOT_FOUND;
    BOOL wm_loaded = FALSE;
    struct import_context context = *imp_context;
    const UINT idx = forward_l1_index( context.module, forward );

    /* L1 hit: exact pointer identity of the (module, forward) key. */
    if (forward_l1_cache[idx].module == context.module && forward_l1_cache[idx].forward == forward)
    {
        *proc = forward_l1_cache[idx].proc;
        return STATUS_SUCCESS;
    }

    /* L1 hit: same module, string-equal forward reached through a different
       pointer (e.g. the same forward re-read from a re-parsed export dir). */
    if (forward_l1_cache[idx].module == context.module && forward_l1_cache[idx].forward &&
        !strcmp( forward_l1_cache[idx].forward, forward ))
    {
        *proc = forward_l1_cache[idx].proc;
        return STATUS_SUCCESS;
    }

    if (!end) return status;
    if (build_import_name( context.importer, mod_name, forward, end - forward )) return status;
    if (context.fwd_depth++ >= 32) return STATUS_INVALID_IMAGE_FORMAT;

    if (!(wm = find_basename_module( mod_name )))
    {
        WINE_MODREF *imp = get_modref( imp_context->module );
        TRACE( "delay loading %s for '%s'\n", debugstr_w(mod_name), forward );
        if (load_dll( context.load_path, mod_name, 0, &wm, imp->system ) != STATUS_SUCCESS)
        {
            ERR( "module not found for forward '%s' used by %s\n",
                 forward, debugstr_w(imp->ldr.FullDllName.Buffer) );
            return status;
        }
        wm_loaded = TRUE;
    }

    if (wm->ldr.DdagNode != node_ntdll && wm->ldr.DdagNode != node_kernel32)
    {
        /* Prepare for the callee stealing the reference */
        if (!wm_loaded && wm->ldr.LoadCount != -1) wm->ldr.LoadCount++;
        add_module_dependency( context.importer->ldr.DdagNode, wm->ldr.DdagNode );
        if (context.dynamic && wm_loaded && process_attach( wm->ldr.DdagNode, NULL ) != STATUS_SUCCESS)
        {
            ERR( "process_attach failed for forward '%s' used by %s\n",
                 forward, debugstr_w( get_modref(imp_context->module)->ldr.FullDllName.Buffer ));
            LdrUnloadDll( wm->ldr.DllBase );
            return status;
        }
    }

    context.module = wm->ldr.DllBase;
    if ((context.exports = RtlImageDirectoryEntryToData( context.module, TRUE,
                                                         IMAGE_DIRECTORY_ENTRY_EXPORT, &context.exp_size )))
    {
        const char *name = end + 1;

        if (*name == '#') /* ordinal */
            status = find_ordinal_export( &context, atoi(name + 1) - context.exports->Base, proc );
        else
            status = find_named_export( &context, name, -1, proc );
    }

    if (status)
    {
        ERR( "function not found for forward '%s' used by %s.\n",
             forward, debugstr_w( get_modref(imp_context->module)->ldr.FullDllName.Buffer ));
    }
    else if (!TRACE_ON( relay ) && !TRACE_ON( snoop ))
    {
        /* Populate the L1 slot. The relay/snoop channels hand out per-importer
         * wrapper pointers (RELAY_GetProcAddress / SNOOP_GetProcAddress) and
         * the cache key carries no importer, so the slot stays empty while
         * either channel is on and every lookup takes the full path. */
        forward_l1_cache[idx] = (struct forward_cache_entry){ imp_context->module, forward, *proc };
    }

    return status;
}


/*************************************************************************
 *		find_ordinal_export
 *
 * Find an exported function by ordinal.
 * The exports base must have been subtracted from the ordinal already.
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS find_ordinal_export( const struct import_context *context, DWORD ordinal, FARPROC *ret )
{
    FARPROC proc;
    const DWORD *functions = get_rva( context->module, context->exports->AddressOfFunctions );

    if (ordinal >= context->exports->NumberOfFunctions) return STATUS_PROCEDURE_NOT_FOUND;
    if (!functions[ordinal]) return STATUS_PROCEDURE_NOT_FOUND;

    proc = get_rva( context->module, functions[ordinal] );

    /* if the address falls into the export dir, it's a forward */
    if ((const char *)proc >= (const char *)context->exports &&
        (const char *)proc < (const char *)context->exports + context->exp_size)
        return find_forwarded_export( context, (const char *)proc, ret );

    if (TRACE_ON(snoop))
    {
        const WCHAR *user = !context->dynamic ? context->importer->ldr.BaseDllName.Buffer : NULL;
        proc = SNOOP_GetProcAddress( context->module, context->exports, context->exp_size,
                                     proc, ordinal, user );
    }
    if (TRACE_ON(relay))
    {
        const WCHAR *user = !context->dynamic ? context->importer->ldr.BaseDllName.Buffer : NULL;
        proc = RELAY_GetProcAddress( context->module, context->exports, context->exp_size,
                                     proc, ordinal, user );
    }
    *ret = proc;
    return STATUS_SUCCESS;
}


/*************************************************************************
 *		find_name_in_exports
 *
 * Helper for find_named_export.
 */
static int find_name_in_exports( HMODULE module, const IMAGE_EXPORT_DIRECTORY *exports, const char *name )
{
    const WORD *ordinals = get_rva( module, exports->AddressOfNameOrdinals );
    const DWORD *names = get_rva( module, exports->AddressOfNames );
    int min = 0, max = exports->NumberOfNames - 1;
    unsigned char first = (unsigned char)name[0];

    while (min <= max)
    {
        int res, pos = (min + max) / 2;
        char *ename = get_rva( module, names[pos] );
        unsigned char efirst = (unsigned char)ename[0];

        if (efirst != first)
            res = (int)efirst - (int)first;
        else
            res = strcmp( ename, name );

        if (!res) return ordinals[pos];
        if (res > 0) max = pos - 1;
        else min = pos + 1;
    }
    return -1;
}


/*************************************************************************
 *		find_named_export
 *
 * Find an exported function by name.
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS find_named_export( const struct import_context *context, const char *name, int hint,
                                   FARPROC *proc )
{
    const WORD *ordinals = get_rva( context->module, context->exports->AddressOfNameOrdinals );
    const DWORD *names = get_rva( context->module, context->exports->AddressOfNames );
    int ordinal;

    /* first check the hint */
    if (hint >= 0 && hint < context->exports->NumberOfNames)
    {
        char *ename = get_rva( context->module, names[hint] );
        if (ename[0] == name[0] && !strcmp( ename, name ))
            return find_ordinal_export( context, ordinals[hint], proc );
    }

    /* then do a binary search */
    if ((ordinal = find_name_in_exports( context->module, context->exports, name )) == -1)
        return STATUS_PROCEDURE_NOT_FOUND;
    return find_ordinal_export( context, ordinal, proc );
}


/*************************************************************************
 *		RtlFindExportedRoutineByName
 */
void * WINAPI RtlFindExportedRoutineByName( HMODULE module, const char *name )
{
    const IMAGE_EXPORT_DIRECTORY *exports;
    const DWORD *functions;
    DWORD exp_size;
    int ordinal;
    void *proc;

    exports = RtlImageDirectoryEntryToData( module, TRUE, IMAGE_DIRECTORY_ENTRY_EXPORT, &exp_size );
    if (!exports || exp_size < sizeof(*exports)) return NULL;

    if ((ordinal = find_name_in_exports( module, exports, name )) == -1) return NULL;
    if (ordinal >= exports->NumberOfFunctions) return NULL;
    functions = get_rva( module, exports->AddressOfFunctions );
    if (!functions[ordinal]) return NULL;
    proc = get_rva( module, functions[ordinal] );
    /* if the address falls into the export dir, it's a forward */
    if (((const char *)proc >= (const char *)exports) &&
        ((const char *)proc < (const char *)exports + exp_size))
        return NULL;
    return proc;
}


/* Page-granular protection batching used by the loader.  Sections of a mapped
 * PE image carry one uniform protection per section, so contiguous pages with
 * the same protection can be protected and restored with a single
 * NtProtectVirtualMemory pair instead of per-section/import-descriptor pairs. */
struct loader_protect_run
{
    void *base;
    SIZE_T size;
    ULONG old_prot;
    unsigned int category;   /* PE section protection category */
    int section;             /* PE section index for import ranges, -1 = no merge */
    BOOL active;
};

static char *protect_page_start( void *addr )
{
    return (char *)((UINT_PTR)addr & ~(UINT_PTR)(page_size - 1));
}

static char *protect_page_end( void *addr, SIZE_T size )
{
    UINT_PTR end = (UINT_PTR)addr + size;
    return (char *)((end + page_size - 1) & ~(UINT_PTR)(page_size - 1));
}

/* Find the PE section wholly containing [rva, rva + size), or -1. */
static int find_image_section( const IMAGE_NT_HEADERS *nt, DWORD rva, SIZE_T size )
{
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION( nt );
    SIZE_T end = (SIZE_T)rva + size;
    unsigned int i;

    for (i = 0; i < nt->FileHeader.NumberOfSections; i++)
    {
        SIZE_T extent = sec[i].Misc.VirtualSize ? sec[i].Misc.VirtualSize : sec[i].SizeOfRawData;
        SIZE_T sec_end = (SIZE_T)sec[i].VirtualAddress + extent;

        if (rva >= sec[i].VirtualAddress && end <= sec_end) return i;
    }
    return -1;
}

/* Sections mapped with the same read/write/execute characteristics receive the
 * same Win32 protection from the image mapper. */
static unsigned int image_section_prot_category( DWORD characteristics )
{
    unsigned int category = 0;

    if (characteristics & IMAGE_SCN_MEM_READ)    category |= 1;
    if (characteristics & IMAGE_SCN_MEM_WRITE)   category |= 2;
    if (characteristics & IMAGE_SCN_MEM_EXECUTE) category |= 4;
    return category;
}

static void protect_runs_restore( struct loader_protect_run *runs, unsigned int nruns )
{
    unsigned int i;

    for (i = 0; i < nruns; i++)
    {
        if (!runs[i].active) continue;
        NtProtectVirtualMemory( NtCurrentProcess(), &runs[i].base, &runs[i].size,
                                runs[i].old_prot, &runs[i].old_prot );
        runs[i].active = FALSE;
    }
}

struct import_prot_range
{
    char *start;
    char *end;
    int section;
};

/*************************************************************************
 *		import_dll
 *
 * Import the dll specified by the given import descriptor.
 * The loader_section must be locked while calling this function.
 */
static BOOL import_dll( WINE_MODREF *wm, const IMAGE_IMPORT_DESCRIPTOR *descr, LPCWSTR load_path, WINE_MODREF **pwm )
{
    HMODULE module = wm->ldr.DllBase;
    BOOL system = wm->system || (wm->ldr.Flags & LDR_WINE_INTERNAL);
    NTSTATUS status;
    WINE_MODREF *wmImp;
    const IMAGE_THUNK_DATA *import_list;
    IMAGE_THUNK_DATA *thunk_list;
    WCHAR buffer[256];
    const char *name = get_rva( module, descr->Name );
    DWORD len = strlen(name);
    struct import_context context = { .load_path = load_path, .importer = wm };

    thunk_list = get_rva( module, (DWORD)descr->FirstThunk );
    if (descr->OriginalFirstThunk)
        import_list = get_rva( module, (DWORD)descr->OriginalFirstThunk );
    else
        import_list = thunk_list;

    if (!import_list->u1.Ordinal)
    {
        WARN( "Skipping unused import %s\n", name );
        *pwm = NULL;
        return TRUE;
    }

    status = build_import_name( wm, buffer, name, len );
    if (!status) status = load_dll( load_path, buffer, 0, &wmImp, system );

    if (status)
    {
        if (status == STATUS_DLL_NOT_FOUND)
            ERR("Library %s (which is needed by %s) not found\n",
                name, debugstr_w(wm->ldr.FullDllName.Buffer));
        else
            ERR("Loading library %s (which is needed by %s) failed (error %lx).\n",
                name, debugstr_w(wm->ldr.FullDllName.Buffer), status);
        return FALSE;
    }

    /* The import address table was unprotected for this module's whole import
     * range by fixup_imports before the import descriptors were processed. */
    context.module = wmImp->ldr.DllBase;
    if (!(context.exports = RtlImageDirectoryEntryToData( context.module, TRUE,
                                                          IMAGE_DIRECTORY_ENTRY_EXPORT, &context.exp_size )))
    {
        /* set all imported function to deadbeef */
        while (import_list->u1.Ordinal)
        {
            if (IMAGE_SNAP_BY_ORDINAL(import_list->u1.Ordinal))
            {
                int ordinal = IMAGE_ORDINAL(import_list->u1.Ordinal);
                WARN("No implementation for %s.%d", name, ordinal );
                thunk_list->u1.Function = allocate_stub( name, IntToPtr(ordinal) );
            }
            else
            {
                IMAGE_IMPORT_BY_NAME *pe_name = get_rva( module, (DWORD)import_list->u1.AddressOfData );
                WARN("No implementation for %s.%s", name, pe_name->Name );
                thunk_list->u1.Function = allocate_stub( name, (const char*)pe_name->Name );
            }
            WARN(" imported from %s, allocating stub %p\n",
                 debugstr_w(wm->ldr.FullDllName.Buffer),
                 (void *)thunk_list->u1.Function );
            import_list++;
            thunk_list++;
        }
        goto done;
    }

    while (import_list->u1.Ordinal)
    {
        if (IMAGE_SNAP_BY_ORDINAL(import_list->u1.Ordinal))
        {
            int ordinal = IMAGE_ORDINAL(import_list->u1.Ordinal);

            if (find_ordinal_export( &context, ordinal - context.exports->Base,
                                     (FARPROC *)&thunk_list->u1.Function ))
            {
                thunk_list->u1.Function = allocate_stub( name, IntToPtr(ordinal) );
                WARN("No implementation for %s.%d imported from %s, setting to %p\n",
                     name, ordinal, debugstr_w(wm->ldr.FullDllName.Buffer),
                     (void *)thunk_list->u1.Function );
            }
            TRACE_(imports)("--- Ordinal %s.%d = %p\n", name, ordinal, (void *)thunk_list->u1.Function );
        }
        else  /* import by name */
        {
            IMAGE_IMPORT_BY_NAME *pe_name = get_rva( module, (DWORD)import_list->u1.AddressOfData );
            if (find_named_export( &context, (const char*)pe_name->Name, pe_name->Hint,
                                   (FARPROC *)&thunk_list->u1.Function ))
            {
                thunk_list->u1.Function = allocate_stub( name, (const char*)pe_name->Name );
                WARN("No implementation for %s.%s imported from %s, setting to %p\n",
                     name, pe_name->Name, debugstr_w(wm->ldr.FullDllName.Buffer),
                     (void *)thunk_list->u1.Function );
            }
            TRACE_(imports)("--- %s %s.%d = %p\n",
                            pe_name->Name, name, pe_name->Hint, (void *)thunk_list->u1.Function);
        }
        import_list++;
        thunk_list++;
    }

done:
    *pwm = wmImp;
    return TRUE;
}


/***********************************************************************
 *           create_module_activation_context
 */
static NTSTATUS create_module_activation_context( LDR_DATA_TABLE_ENTRY *module )
{
    NTSTATUS status;
    LDR_RESOURCE_INFO info;
    const IMAGE_RESOURCE_DATA_ENTRY *entry;

    info.Type = RT_MANIFEST;
    info.Name = ISOLATIONAWARE_MANIFEST_RESOURCE_ID;
    info.Language = 0;
    if (!(status = LdrFindResource_U( module->DllBase, &info, 3, &entry )))
    {
        ACTCTXW ctx;
        ctx.cbSize   = sizeof(ctx);
        ctx.lpSource = NULL;
        ctx.dwFlags  = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_HMODULE_VALID;
        ctx.hModule  = module->DllBase;
        ctx.lpResourceName = (LPCWSTR)ISOLATIONAWARE_MANIFEST_RESOURCE_ID;
        status = RtlCreateActivationContext( &module->ActivationContext, &ctx );
    }
    return status;
}


/*************************************************************************
 *		is_dll_native_subsystem
 *
 * Check if dll is a proper native driver.
 * Some dlls (corpol.dll from IE6 for instance) are incorrectly marked as native
 * while being perfectly normal DLLs.  This heuristic should catch such breakages.
 */
static BOOL is_dll_native_subsystem( LDR_DATA_TABLE_ENTRY *mod, const IMAGE_NT_HEADERS *nt, LPCWSTR filename )
{
    const IMAGE_IMPORT_DESCRIPTOR *imports;
    DWORD i, size;

    if (nt->OptionalHeader.Subsystem != IMAGE_SUBSYSTEM_NATIVE) return FALSE;
    if (nt->OptionalHeader.SectionAlignment < page_size) return TRUE;
    if (mod->Flags & LDR_WINE_INTERNAL) return TRUE;

    if ((imports = RtlImageDirectoryEntryToData( mod->DllBase, TRUE,
                                                 IMAGE_DIRECTORY_ENTRY_IMPORT, &size )))
    {
        for (i = 0; imports[i].Name; i++)
            if (is_import_dll_system( mod, &imports[i] ))
            {
                TRACE( "%s imports system dll, assuming not native\n", debugstr_w(filename) );
                return FALSE;
            }
    }
    return TRUE;
}

/*************************************************************************
 *		alloc_tls_slot
 *
 * Allocate a TLS slot for a newly-loaded module.
 * The loader_section must be locked while calling this function.
 */
static BOOL alloc_tls_slot( LDR_DATA_TABLE_ENTRY *mod )
{
    const IMAGE_TLS_DIRECTORY *dir;
    ULONG i, size;
    void *new_ptr;
    UINT old_module_count = tls_module_count;
    HANDLE thread = NULL, next;

    if (!(dir = RtlImageDirectoryEntryToData( mod->DllBase, TRUE, IMAGE_DIRECTORY_ENTRY_TLS, &size )))
        return FALSE;

    size = dir->EndAddressOfRawData - dir->StartAddressOfRawData;
    if (!size && !dir->SizeOfZeroFill && !dir->AddressOfCallBacks) return FALSE;

    for (i = 0; i < tls_module_count; i++)
    {
        if (!tls_dirs[i].StartAddressOfRawData && !tls_dirs[i].EndAddressOfRawData &&
            !tls_dirs[i].SizeOfZeroFill && !tls_dirs[i].AddressOfCallBacks)
            break;
    }

    TRACE( "module %p data %p-%p zerofill %lu index %p callback %p flags %lx -> slot %lu\n", mod->DllBase,
           (void *)dir->StartAddressOfRawData, (void *)dir->EndAddressOfRawData, dir->SizeOfZeroFill,
           (void *)dir->AddressOfIndex, (void *)dir->AddressOfCallBacks, dir->Characteristics, i );

    if (i == tls_module_count)
    {
        UINT new_count = tls_module_count * 2;

        new_ptr = RtlReAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY, tls_dirs,
                                     new_count * sizeof(*tls_dirs) );
        if (!new_ptr) return FALSE;
        tls_dirs = new_ptr;
        tls_module_count = new_count;
    }

    /* allocate the data block in all running threads */
    while (!NtGetNextThread( GetCurrentProcess(), thread, THREAD_QUERY_LIMITED_INFORMATION, 0, 0, &next ))
    {
        THREAD_BASIC_INFORMATION tbi;
        TEB *teb;

        if (thread) NtClose( thread );
        thread = next;
        if (NtQueryInformationThread( thread, ThreadBasicInformation, &tbi, sizeof(tbi), NULL ) || !tbi.TebBaseAddress)
        {
            ERR( "NtQueryInformationThread failed.\n" );
            continue;
        }
        teb = tbi.TebBaseAddress;
        if (!teb->ThreadLocalStoragePointer)
        {
            /* Thread is not initialized by loader yet or already teared down. */
            TRACE( "thread %04lx NULL tls block.\n", HandleToULong(tbi.ClientId.UniqueThread) );
            continue;
        }

        if (old_module_count < tls_module_count)
        {
            void **old = teb->ThreadLocalStoragePointer;
            void **new = RtlAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY, tls_module_count * sizeof(*new));

            if (!new) return FALSE;
            if (old) memcpy( new, old, old_module_count * sizeof(*new) );
            teb->ThreadLocalStoragePointer = new;
            TRACE( "thread %04lx tls block %p -> %p\n", HandleToULong(teb->ClientId.UniqueThread), old, new );
            /* FIXME: can't free old block here, should be freed at thread exit */
        }

        if (!(new_ptr = RtlAllocateHeap( GetProcessHeap(), 0, size + dir->SizeOfZeroFill ))) return -1;
        memcpy( new_ptr, (void *)dir->StartAddressOfRawData, size );
        memset( (char *)new_ptr + size, 0, dir->SizeOfZeroFill );

        TRACE( "thread %04lx slot %lu: %lu/%lu bytes at %p\n",
               HandleToULong(teb->ClientId.UniqueThread), i, size, dir->SizeOfZeroFill, new_ptr );

        RtlFreeHeap( GetProcessHeap(), 0,
                     InterlockedExchangePointer( (void **)teb->ThreadLocalStoragePointer + i, new_ptr ));
    }
    if (thread) NtClose( thread );

    *(DWORD *)dir->AddressOfIndex = i;
    tls_dirs[i] = *dir;
    return TRUE;
}


/*************************************************************************
 *		free_tls_slot
 *
 * Free the module TLS slot on unload.
 * The loader_section must be locked while calling this function.
 */
static void free_tls_slot( LDR_DATA_TABLE_ENTRY *mod )
{
    const IMAGE_TLS_DIRECTORY *dir;
    ULONG i, size;

    if (mod->TlsIndex != -1)
        return;
    if (!(dir = RtlImageDirectoryEntryToData( mod->DllBase, TRUE, IMAGE_DIRECTORY_ENTRY_TLS, &size )))
        return;

    i = *(ULONG*)dir->AddressOfIndex;
    assert( i < tls_module_count );
    memset( &tls_dirs[i], 0, sizeof(tls_dirs[i]) );
}


/****************************************************************
 *       fixup_imports_ilonly
 *
 * Fixup imports for an IL-only module. All we do is import mscoree.
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS fixup_imports_ilonly( WINE_MODREF *wm, LPCWSTR load_path, void **entry )
{
    NTSTATUS status;
    void *proc;
    const char *name;
    WINE_MODREF *imp;

    if (!(wm->ldr.Flags & LDR_DONT_RESOLVE_REFS)) return STATUS_SUCCESS;  /* already done */
    wm->ldr.Flags &= ~LDR_DONT_RESOLVE_REFS;

    assert( !wm->ldr.DdagNode->Dependencies.Tail );
    if (!(status = load_dll( load_path, L"mscoree.dll", 0, &imp, FALSE ))
          && !add_module_dependency_after( wm->ldr.DdagNode, imp->ldr.DdagNode, NULL ))
        status = STATUS_NO_MEMORY;
    if (status)
    {
        ERR( "mscoree.dll not found, IL-only binary %s cannot be loaded\n",
             debugstr_w(wm->ldr.BaseDllName.Buffer) );
        return status;
    }

    TRACE( "loaded mscoree for %s\n", debugstr_w(wm->ldr.FullDllName.Buffer) );

    name = (wm->ldr.Flags & LDR_IMAGE_IS_DLL) ? "_CorDllMain" : "_CorExeMain";
    if (!(proc = RtlFindExportedRoutineByName( imp->ldr.DllBase, name ))) return STATUS_PROCEDURE_NOT_FOUND;
    *entry = proc;
    return STATUS_SUCCESS;
}


/****************************************************************
 *       fixup_imports
 *
 * Fixup all imports of a given module.
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS fixup_imports( WINE_MODREF *wm, LPCWSTR load_path )
{
    const IMAGE_IMPORT_DESCRIPTOR *imports;
    SINGLE_LIST_ENTRY *dep_after;
    WINE_MODREF *imp;
    int i, j, nb_imports;
    unsigned int nranges = 0, nruns = 0;
    IMAGE_NT_HEADERS *nt;
    struct import_prot_range *ranges = NULL;
    struct loader_protect_run *runs = NULL;
    DWORD size;
    NTSTATUS status;
    ULONG_PTR cookie;

    if (!(wm->ldr.Flags & LDR_DONT_RESOLVE_REFS)) return STATUS_SUCCESS;  /* already done */
    wm->ldr.Flags &= ~LDR_DONT_RESOLVE_REFS;

    if (alloc_tls_slot( &wm->ldr )) wm->ldr.TlsIndex = -1;

    if (!(imports = RtlImageDirectoryEntryToData( wm->ldr.DllBase, TRUE,
                                                  IMAGE_DIRECTORY_ENTRY_IMPORT, &size )))
        return STATUS_SUCCESS;

    nb_imports = 0;
    while (imports[nb_imports].Name && imports[nb_imports].FirstThunk) nb_imports++;

    if (!nb_imports) return STATUS_SUCCESS;  /* no imports */

    /* Collect the import address table (IAT) pages of every descriptor and
     * coalesce overlapping/contiguous page ranges inside the same section into
     * one protect/restore pair for the whole module, instead of one pair per
     * import descriptor. */
    nt = RtlImageNtHeader( wm->ldr.DllBase );
    if (!(runs = RtlAllocateHeap( GetProcessHeap(), 0, nb_imports * sizeof(*runs) )) ||
        !(ranges = RtlAllocateHeap( GetProcessHeap(), 0, nb_imports * sizeof(*ranges) )))
    {
        RtlFreeHeap( GetProcessHeap(), 0, runs );
        return STATUS_NO_MEMORY;
    }
    for (i = 0; i < nb_imports; i++)
    {
        IMAGE_THUNK_DATA *thunk_list = get_rva( wm->ldr.DllBase, (DWORD)imports[i].FirstThunk );
        const IMAGE_THUNK_DATA *import_list = imports[i].OriginalFirstThunk ?
            get_rva( wm->ldr.DllBase, (DWORD)imports[i].OriginalFirstThunk ) : thunk_list;
        SIZE_T count = 0;
        SIZE_T bytes;
        DWORD rva;

        while (import_list[count].u1.Ordinal) count++;
        if (!count) continue;
        bytes = count * sizeof(*thunk_list);
        rva = (const char *)thunk_list - (const char *)wm->ldr.DllBase;
        ranges[nranges].start = protect_page_start( thunk_list );
        ranges[nranges].end = protect_page_end( thunk_list, bytes );
        ranges[nranges].section = nt ? find_image_section( nt, rva, bytes ) : -1;
        nranges++;
    }
    for (i = 1; i < (int)nranges; i++)
    {
        struct import_prot_range tmp = ranges[i];
        j = i - 1;
        while (j >= 0 && (ranges[j].start > tmp.start ||
                          (ranges[j].start == tmp.start && ranges[j].section > tmp.section)))
        {
            ranges[j + 1] = ranges[j];
            j--;
        }
        ranges[j + 1] = tmp;
    }
    for (i = 0; i < (int)nranges; i++)
    {
        if (nruns && ranges[i].section >= 0 &&
            runs[nruns - 1].section == ranges[i].section &&
            ranges[i].start <= (char *)runs[nruns - 1].base + runs[nruns - 1].size)
        {
            char *cur_end = (char *)runs[nruns - 1].base + runs[nruns - 1].size;
            if (ranges[i].end > cur_end)
                runs[nruns - 1].size = ranges[i].end - (char *)runs[nruns - 1].base;
        }
        else
        {
            runs[nruns].base = ranges[i].start;
            runs[nruns].size = ranges[i].end - ranges[i].start;
            runs[nruns].section = ranges[i].section;
            runs[nruns].active = FALSE;
            nruns++;
        }
    }
    RtlFreeHeap( GetProcessHeap(), 0, ranges );
    for (i = 0; i < (int)nruns; i++)
    {
        void *addr = runs[i].base;
        SIZE_T len = runs[i].size;
        ULONG old_prot;

        if (!NtProtectVirtualMemory( NtCurrentProcess(), &addr, &len,
                                     PAGE_READWRITE, &old_prot ))
        {
            runs[i].base = addr;
            runs[i].size = len;
            runs[i].old_prot = old_prot;
            runs[i].active = TRUE;
        }
    }

    if (!create_module_activation_context( &wm->ldr ))
        RtlActivateActivationContext( 0, wm->ldr.ActivationContext, &cookie );

    /* load the imported modules. They are automatically
     * added to the modref list of the process.
     */
    status = STATUS_SUCCESS;
    for (i = 0; i < nb_imports; i++)
    {
        dep_after = wm->ldr.DdagNode->Dependencies.Tail;
        if (!import_dll( wm, &imports[i], load_path, &imp ))
            status = STATUS_DLL_NOT_FOUND;
        else if (imp && imp->ldr.DdagNode != node_ntdll && imp->ldr.DdagNode != node_kernel32)
            add_module_dependency_after( wm->ldr.DdagNode, imp->ldr.DdagNode, dep_after );
    }
    protect_runs_restore( runs, nruns );
    RtlFreeHeap( GetProcessHeap(), 0, runs );
    if (wm->ldr.ActivationContext) RtlDeactivateActivationContext( 0, cookie );
    return status;
}


/*************************************************************************
 *		alloc_module
 *
 * Allocate a WINE_MODREF structure and add it to the process list
 * The loader_section must be locked while calling this function.
 */
static WINE_MODREF *alloc_module( HMODULE hModule, const UNICODE_STRING *nt_name, BOOL builtin )
{
    WCHAR *buffer;
    WINE_MODREF *wm;
    const WCHAR *p;
    const IMAGE_NT_HEADERS *nt = RtlImageNtHeader(hModule);

    if (!(wm = RtlAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*wm) ))) return NULL;

    wm->ldr.DllBase       = hModule;
    wm->ldr.SizeOfImage   = nt->OptionalHeader.SizeOfImage;
    wm->ldr.Flags         = LDR_DONT_RESOLVE_REFS | (builtin ? LDR_WINE_INTERNAL : 0);
    wm->ldr.TlsIndex      = 0;
    wm->ldr.LoadCount     = 1;
    wm->CheckSum          = nt->OptionalHeader.CheckSum;
    wm->ldr.TimeDateStamp = nt->FileHeader.TimeDateStamp;

    if (!(buffer = RtlAllocateHeap( GetProcessHeap(), 0, nt_name->Length - 3 * sizeof(WCHAR) )))
    {
        RtlFreeHeap( GetProcessHeap(), 0, wm );
        return NULL;
    }

    if (!(wm->ldr.DdagNode = RtlAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*wm->ldr.DdagNode) )))
    {
        RtlFreeHeap( GetProcessHeap(), 0, buffer );
        RtlFreeHeap( GetProcessHeap(), 0, wm );
        return NULL;
    }
    InitializeListHead(&wm->ldr.DdagNode->Modules);
    InsertTailList(&wm->ldr.DdagNode->Modules, &wm->ldr.NodeModuleLink);

    if (nt_name->Length >= 8 * sizeof(WCHAR) && !wcsncmp(nt_name->Buffer + 4, L"UNC\\", 4))
    {
        buffer[0] = '\\';
        memcpy( buffer + 1, nt_name->Buffer + 7 /* \??\UNC prefix */, nt_name->Length - 7 * sizeof(WCHAR) );
        buffer[nt_name->Length/sizeof(WCHAR) - 6] = 0;
    }
    else
    {
        memcpy( buffer, nt_name->Buffer + 4 /* \??\ prefix */, nt_name->Length - 4 * sizeof(WCHAR) );
        buffer[nt_name->Length/sizeof(WCHAR) - 4] = 0;
    }
    if ((p = wcsrchr( buffer, '\\' ))) p++;
    else p = buffer;
    RtlInitUnicodeString( &wm->ldr.FullDllName, buffer );
    RtlInitUnicodeString( &wm->ldr.BaseDllName, p );

    if (!is_dll_native_subsystem( &wm->ldr, nt, p ))
    {
        if (nt->FileHeader.Characteristics & IMAGE_FILE_DLL)
            wm->ldr.Flags |= LDR_IMAGE_IS_DLL;
        if (nt->OptionalHeader.AddressOfEntryPoint)
            wm->ldr.EntryPoint = (char *)hModule + nt->OptionalHeader.AddressOfEntryPoint;
    }

    InsertTailList(&NtCurrentTeb()->Peb->LdrData->InLoadOrderModuleList,
                   &wm->ldr.InLoadOrderLinks);
    InsertTailList(&NtCurrentTeb()->Peb->LdrData->InMemoryOrderModuleList,
                   &wm->ldr.InMemoryOrderLinks);
    InsertTailList(&hash_table[hash_basename( &wm->ldr.BaseDllName )], &wm->ldr.HashLinks);
    if (rtl_rb_tree_put( &base_address_index_tree, wm->ldr.DllBase, &wm->ldr.BaseAddressIndexNode, base_address_compare ))
        ERR( "rtl_rb_tree_put failed.\n" );
    /* wait until init is called for inserting into InInitializationOrderModuleList */

    if (!(nt->OptionalHeader.DllCharacteristics & IMAGE_DLLCHARACTERISTICS_NX_COMPAT))
    {
        ULONG flags = MEM_EXECUTE_OPTION_ENABLE;
        WARN( "disabling no-exec because of %s\n", debugstr_w(wm->ldr.BaseDllName.Buffer) );
        NtSetInformationProcess( GetCurrentProcess(), ProcessExecuteFlags, &flags, sizeof(flags) );
    }
    return wm;
}


/*************************************************************************
 *              alloc_thread_tls
 *
 * Allocate the per-thread structure for module TLS storage.
 */
static NTSTATUS alloc_thread_tls(void)
{
    void **pointers;
    UINT i, size;

    if (!(pointers = RtlAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY,
                                      tls_module_count * sizeof(*pointers) )))
        return STATUS_NO_MEMORY;

    for (i = 0; i < tls_module_count; i++)
    {
        const IMAGE_TLS_DIRECTORY *dir = &tls_dirs[i];

        if (!dir) continue;
        size = dir->EndAddressOfRawData - dir->StartAddressOfRawData;
        if (!size && !dir->SizeOfZeroFill) continue;

        if (!(pointers[i] = RtlAllocateHeap( GetProcessHeap(), 0, size + dir->SizeOfZeroFill )))
        {
            while (i) RtlFreeHeap( GetProcessHeap(), 0, pointers[--i] );
            RtlFreeHeap( GetProcessHeap(), 0, pointers );
            return STATUS_NO_MEMORY;
        }
        memcpy( pointers[i], (void *)dir->StartAddressOfRawData, size );
        memset( (char *)pointers[i] + size, 0, dir->SizeOfZeroFill );

        TRACE( "slot %u: %u/%lu bytes at %p\n", i, size, dir->SizeOfZeroFill, pointers[i] );
    }
    NtCurrentTeb()->ThreadLocalStoragePointer = pointers;
    return STATUS_SUCCESS;
}


/*************************************************************************
 *              call_tls_callbacks
 */
static void call_tls_callbacks( HMODULE module, UINT reason )
{
    const IMAGE_TLS_DIRECTORY *dir;
    const PIMAGE_TLS_CALLBACK *callback;
    ULONG dirsize;

    dir = RtlImageDirectoryEntryToData( module, TRUE, IMAGE_DIRECTORY_ENTRY_TLS, &dirsize );
    if (!dir || !dir->AddressOfCallBacks) return;

    for (callback = (const PIMAGE_TLS_CALLBACK *)dir->AddressOfCallBacks; *callback; callback++)
    {
        TRACE_(relay)("\1Call TLS callback (proc=%p,module=%p,reason=%s,reserved=0)\n",
                      *callback, module, reason_names[reason] );
        __TRY
        {
            call_dll_entry_point( (DLLENTRYPROC)*callback, module, reason, NULL );
        }
        __EXCEPT_ALL
        {
            TRACE_(relay)("\1exception %08lx in TLS callback (proc=%p,module=%p,reason=%s,reserved=0)\n",
                          GetExceptionCode(), callback, module, reason_names[reason] );
            return;
        }
        __ENDTRY
        TRACE_(relay)("\1Ret  TLS callback (proc=%p,module=%p,reason=%s,reserved=0)\n",
                      *callback, module, reason_names[reason] );
    }
}

/*************************************************************************
 *              MODULE_InitDLL
 */
static NTSTATUS MODULE_InitDLL( WINE_MODREF *wm, UINT reason, LPVOID lpReserved )
{
    WCHAR mod_name[64];
    NTSTATUS status = STATUS_SUCCESS;
    DLLENTRYPROC entry = wm->ldr.EntryPoint;
    void *module = wm->ldr.DllBase;
    BOOL retv = FALSE;

    /* Skip calls for modules loaded with special load flags */

    if (wm->ldr.Flags & LDR_DONT_RESOLVE_REFS) return STATUS_SUCCESS;
    if (wm->ldr.TlsIndex == -1) call_tls_callbacks( wm->ldr.DllBase, reason );
    if (!entry) return STATUS_SUCCESS;

    if (TRACE_ON(relay))
    {
        size_t len = min( wm->ldr.BaseDllName.Length, sizeof(mod_name)-sizeof(WCHAR) );
        memcpy( mod_name, wm->ldr.BaseDllName.Buffer, len );
        mod_name[len / sizeof(WCHAR)] = 0;
        TRACE_(relay)("\1Call PE DLL (proc=%p,module=%p %s,reason=%s,res=%p)\n",
                      entry, module, debugstr_w(mod_name), reason_names[reason], lpReserved );
    }
    else TRACE("(%p %s,%s,%p) - CALL\n", module, debugstr_w(wm->ldr.BaseDllName.Buffer),
               reason_names[reason], lpReserved );

    __TRY
    {
        retv = call_dll_entry_point( entry, module, reason, lpReserved );
        if (!retv)
            status = STATUS_DLL_INIT_FAILED;
    }
    __EXCEPT_ALL
    {
        status = GetExceptionCode();
        TRACE_(relay)("\1exception %08lx in PE entry point (proc=%p,module=%p,reason=%s,res=%p)\n",
                      status, entry, module, reason_names[reason], lpReserved );
    }
    __ENDTRY

    /* The state of the module list may have changed due to the call
       to the dll. We cannot assume that this module has not been
       deleted.  */
    if (TRACE_ON(relay))
        TRACE_(relay)("\1Ret  PE DLL (proc=%p,module=%p %s,reason=%s,res=%p) retval=%x\n",
                      entry, module, debugstr_w(mod_name), reason_names[reason], lpReserved, retv );
    else
        TRACE("(%p,%s,%p) - RETURN %d\n", module, reason_names[reason], lpReserved, retv );

    return status;
}


/*************************************************************************
 *		process_attach
 *
 * Send the process attach notification to all DLLs the given module
 * depends on (recursively). This is somewhat complicated due to the fact that
 *
 * - we have to respect the module dependencies, i.e. modules implicitly
 *   referenced by another module have to be initialized before the module
 *   itself can be initialized
 *
 * - the initialization routine of a DLL can itself call LoadLibrary,
 *   thereby introducing a whole new set of dependencies (even involving
 *   the 'old' modules) at any time during the whole process
 *
 * (Note that this routine can be recursively entered not only directly
 *  from itself, but also via LoadLibrary from one of the called initialization
 *  routines.)
 *
 * Furthermore, we need to rearrange the main WINE_MODREF list to allow
 * the process *detach* notifications to be sent in the correct order.
 * This must not only take into account module dependencies, but also
 * 'hidden' dependencies created by modules calling LoadLibrary in their
 * attach notification routine.
 *
 * The strategy is rather simple: we move a WINE_MODREF to the head of the
 * list after the attach notification has returned.  This implies that the
 * detach notifications are called in the reverse of the sequence the attach
 * notifications *returned*.
 *
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS process_attach( LDR_DDAG_NODE *node, LPVOID lpReserved )
{
    NTSTATUS status = STATUS_SUCCESS;
    LDR_DATA_TABLE_ENTRY *mod;
    ULONG_PTR cookie;
    WINE_MODREF *wm;

    if (process_detaching) return status;

    mod = CONTAINING_RECORD( node->Modules.Flink, LDR_DATA_TABLE_ENTRY, NodeModuleLink );
    wm = CONTAINING_RECORD( mod, WINE_MODREF, ldr );

    /* Skip initialization entirely if requested */
    if (wm->ldr.Flags & LDR_DONT_RESOLVE_REFS)
        return status;

    /* prevent infinite recursion in case of cyclical dependencies */
    if (    ( wm->ldr.Flags & LDR_LOAD_IN_PROGRESS )
         || ( wm->ldr.Flags & LDR_PROCESS_ATTACHED ) )
        return status;

    TRACE("(%s,%p) - START\n", debugstr_w(wm->ldr.BaseDllName.Buffer), lpReserved );

    /* Tag current MODREF to prevent recursive loop */
    wm->ldr.Flags |= LDR_LOAD_IN_PROGRESS;
    if (lpReserved) wm->ldr.LoadCount = -1;  /* pin it if imported by the main exe */
    if (wm->ldr.ActivationContext) RtlActivateActivationContext( 0, wm->ldr.ActivationContext, &cookie );

    /* Recursively attach all DLLs this one depends on */
    status = walk_node_dependencies( node, lpReserved, process_attach );

    if (!wm->ldr.InInitializationOrderLinks.Flink)
        InsertTailList(&NtCurrentTeb()->Peb->LdrData->InInitializationOrderModuleList,
                &wm->ldr.InInitializationOrderLinks);

    /* Call DLL entry point */
    if (status == STATUS_SUCCESS)
    {
        call_ldr_notifications( LDR_DLL_NOTIFICATION_REASON_LOADED, &wm->ldr );
        status = MODULE_InitDLL( wm, DLL_PROCESS_ATTACH, lpReserved );
        if (status == STATUS_SUCCESS)
        {
            wm->ldr.Flags |= LDR_PROCESS_ATTACHED;
        }
        else
        {
            MODULE_InitDLL( wm, DLL_PROCESS_DETACH, lpReserved );
            call_ldr_notifications( LDR_DLL_NOTIFICATION_REASON_UNLOADED, &wm->ldr );

            /* point to the name so LdrInitializeThunk can print it */
            last_failed_modref = wm;
            WARN("Initialization of %s failed\n", debugstr_w(wm->ldr.BaseDllName.Buffer));
        }
    }

    if (wm->ldr.ActivationContext) RtlDeactivateActivationContext( 0, cookie );
    /* Remove recursion flag */
    wm->ldr.Flags &= ~LDR_LOAD_IN_PROGRESS;

    TRACE("(%s,%p) - END\n", debugstr_w(wm->ldr.BaseDllName.Buffer), lpReserved );
    return status;
}


/*************************************************************************
 *		process_detach
 *
 * Send DLL process detach notifications.  See the comment about calling
 * sequence at process_attach.
 */
static void process_detach(void)
{
    PLIST_ENTRY mark, entry;
    PLDR_DATA_TABLE_ENTRY mod;

    mark = &NtCurrentTeb()->Peb->LdrData->InInitializationOrderModuleList;
    do
    {
        for (entry = mark->Blink; entry != mark; entry = entry->Blink)
        {
            mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY,
                                    InInitializationOrderLinks);
            /* Check whether to detach this DLL */
            if ( !(mod->Flags & LDR_PROCESS_ATTACHED) )
                continue;
            if ( mod->LoadCount && !process_detaching )
                continue;

            /* Call detach notification */
            mod->Flags &= ~LDR_PROCESS_ATTACHED;
            MODULE_InitDLL( CONTAINING_RECORD(mod, WINE_MODREF, ldr), 
                            DLL_PROCESS_DETACH, ULongToPtr(process_detaching) );
            call_ldr_notifications( LDR_DLL_NOTIFICATION_REASON_UNLOADED, mod );

            /* Restart at head of WINE_MODREF list, as entries might have
               been added and/or removed while performing the call ... */
            break;
        }
    } while (entry != mark);
}

/*************************************************************************
 *		thread_attach
 *
 * Send DLL thread attach notifications. These are sent in the
 * reverse sequence of process detach notification.
 * The loader_section must be locked while calling this function.
 */
static void thread_attach(void)
{
    PLIST_ENTRY mark, entry;
    PLDR_DATA_TABLE_ENTRY mod;

    mark = &NtCurrentTeb()->Peb->LdrData->InInitializationOrderModuleList;
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY,
                                InInitializationOrderLinks);
        if ( !(mod->Flags & LDR_PROCESS_ATTACHED) )
            continue;
        if ( mod->Flags & LDR_NO_DLL_CALLS )
            continue;

        MODULE_InitDLL( CONTAINING_RECORD(mod, WINE_MODREF, ldr), DLL_THREAD_ATTACH, NULL );
    }
}

/******************************************************************
 *		LdrDisableThreadCalloutsForDll (NTDLL.@)
 *
 */
NTSTATUS WINAPI LdrDisableThreadCalloutsForDll(HMODULE hModule)
{
    WINE_MODREF *wm;
    NTSTATUS    ret = STATUS_SUCCESS;

    RtlEnterCriticalSection( &loader_section );

    wm = get_modref( hModule );
    if (!wm || wm->ldr.TlsIndex == -1)
        ret = STATUS_DLL_NOT_FOUND;
    else
        wm->ldr.Flags |= LDR_NO_DLL_CALLS;

    RtlLeaveCriticalSection( &loader_section );

    return ret;
}

/* compare base address */
static int module_address_search_compare( const void *key, const RTL_BALANCED_NODE *entry )
{
    const LDR_DATA_TABLE_ENTRY *mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, BaseAddressIndexNode);
    const char *addr = key;

    if (addr < (char *)mod->DllBase) return -1;
    if (addr >= (char *)mod->DllBase + mod->SizeOfImage) return 1;
    return 0;
}

/******************************************************************
 *              LdrFindEntryForAddress (NTDLL.@)
 *
 * The loader_section must be locked while calling this function
 */
NTSTATUS WINAPI LdrFindEntryForAddress( const void *addr, PLDR_DATA_TABLE_ENTRY *pmod )
{
    RTL_BALANCED_NODE *node;

    if (!(node = rtl_rb_tree_get( &base_address_index_tree, addr, module_address_search_compare )))
        return STATUS_NO_MORE_ENTRIES;
    *pmod = CONTAINING_RECORD(node, LDR_DATA_TABLE_ENTRY, BaseAddressIndexNode);
    return STATUS_SUCCESS;
}

/******************************************************************
 *              LdrEnumerateLoadedModules (NTDLL.@)
 */
NTSTATUS WINAPI LdrEnumerateLoadedModules( void *unknown, LDRENUMPROC callback, void *context )
{
    LIST_ENTRY *mark, *entry;
    LDR_DATA_TABLE_ENTRY *mod;
    BOOLEAN stop = FALSE;

    TRACE( "(%p, %p, %p)\n", unknown, callback, context );

    if (unknown || !callback)
        return STATUS_INVALID_PARAMETER;

    RtlEnterCriticalSection( &loader_section );

    mark = &NtCurrentTeb()->Peb->LdrData->InMemoryOrderModuleList;
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        mod = CONTAINING_RECORD( entry, LDR_DATA_TABLE_ENTRY, InMemoryOrderLinks );
        callback( mod, context, &stop );
        if (stop) break;
    }

    RtlLeaveCriticalSection( &loader_section );
    return STATUS_SUCCESS;
}

/******************************************************************
 *              LdrRegisterDllNotification (NTDLL.@)
 */
NTSTATUS WINAPI LdrRegisterDllNotification(ULONG flags, PLDR_DLL_NOTIFICATION_FUNCTION callback,
                                           void *context, void **cookie)
{
    struct ldr_notification *notify;

    TRACE( "(%lx, %p, %p, %p)\n", flags, callback, context, cookie );

    if (!callback || !cookie)
        return STATUS_INVALID_PARAMETER;

    if (flags)
        FIXME( "ignoring flags %lx\n", flags );

    notify = RtlAllocateHeap( GetProcessHeap(), 0, sizeof(*notify) );
    if (!notify) return STATUS_NO_MEMORY;
    notify->callback = callback;
    notify->context = context;

    RtlEnterCriticalSection( &loader_section );
    list_add_tail( &ldr_notifications, &notify->entry );
    RtlLeaveCriticalSection( &loader_section );

    *cookie = notify;
    return STATUS_SUCCESS;
}

/******************************************************************
 *              LdrUnregisterDllNotification (NTDLL.@)
 */
NTSTATUS WINAPI LdrUnregisterDllNotification( void *cookie )
{
    struct ldr_notification *notify = cookie;

    TRACE( "(%p)\n", cookie );

    if (!notify) return STATUS_INVALID_PARAMETER;

    RtlEnterCriticalSection( &loader_section );
    list_remove( &notify->entry );
    RtlLeaveCriticalSection( &loader_section );

    RtlFreeHeap( GetProcessHeap(), 0, notify );
    return STATUS_SUCCESS;
}

/******************************************************************
 *		LdrLockLoaderLock  (NTDLL.@)
 *
 * Note: some flags are not implemented.
 * Flag 0x01 is used to raise exceptions on errors.
 */
NTSTATUS WINAPI LdrLockLoaderLock( ULONG flags, ULONG *result, ULONG_PTR *magic )
{
    if (flags & ~0x2) FIXME( "flags %lx not supported\n", flags );

    if (result) *result = 0;
    if (magic) *magic = 0;
    if (flags & ~0x3) return STATUS_INVALID_PARAMETER_1;
    if (!result && (flags & 0x2)) return STATUS_INVALID_PARAMETER_2;
    if (!magic) return STATUS_INVALID_PARAMETER_3;

    if (flags & 0x2)
    {
        if (!RtlTryEnterCriticalSection( &loader_section ))
        {
            *result = 2;
            return STATUS_SUCCESS;
        }
        *result = 1;
    }
    else
    {
        RtlEnterCriticalSection( &loader_section );
        if (result) *result = 1;
    }
    *magic = GetCurrentThreadId();
    return STATUS_SUCCESS;
}


/******************************************************************
 *		LdrUnlockLoaderUnlock  (NTDLL.@)
 */
NTSTATUS WINAPI LdrUnlockLoaderLock( ULONG flags, ULONG_PTR magic )
{
    if (magic)
    {
        if (magic != GetCurrentThreadId()) return STATUS_INVALID_PARAMETER_2;
        RtlLeaveCriticalSection( &loader_section );
    }
    return STATUS_SUCCESS;
}


/*
 * L1 negative probe cache for LdrGetProcedureAddress.
 *
 * Applications (Chromium, .NET 8, WinUI 3) probe for optional/absent Windows
 * APIs at startup; every miss costs a loader_section acquisition plus a PE
 * export table binary search + strcmp scan before returning
 * STATUS_PROCEDURE_NOT_FOUND. A small direct-mapped cache keyed on
 * (module, name hash) short-circuits repeated probes for names that were
 * already proven missing from a module's export table. Entries are only
 * created after find_named_export() returns NULL, so a hit can never mask a
 * real export: export sets are immutable while a module is mapped. All
 * accesses happen under loader_section, so no extra synchronization is
 * needed.
 */
struct neg_probe_cache_entry
{
    HMODULE module;
    DWORD hash;
};
#define NEG_PROBE_CACHE_SIZE 64
static struct neg_probe_cache_entry neg_probe_cache[NEG_PROBE_CACHE_SIZE];

static inline DWORD hash_proc_name( const char *name )
{
    DWORD hash = 2166136261u;
    while (*name) { hash ^= (BYTE)*name++; hash *= 16777619u; }
    return hash;
}


/******************************************************************
 *		LdrGetProcedureAddress  (NTDLL.@)
 */
NTSTATUS WINAPI LdrGetProcedureAddress(HMODULE module, const ANSI_STRING *name,
                                       ULONG ord, PVOID *address)
{
    DWORD name_hash = 0;
    unsigned int cache_idx = 0;
    BOOL cache_valid = FALSE;
    NTSTATUS ret = STATUS_PROCEDURE_NOT_FOUND;
    struct import_context context = { .module = module, .dynamic = TRUE };

    RtlEnterCriticalSection( &loader_section );

    /* check if the module itself is invalid to return the proper error */
    if (!(context.importer = get_modref( module ))) ret = STATUS_DLL_NOT_FOUND;
    else if ((context.exports = RtlImageDirectoryEntryToData( module, TRUE, IMAGE_DIRECTORY_ENTRY_EXPORT,
                                                              &context.exp_size )))
    {
        if (name && name->Buffer)
        {
            name_hash = hash_proc_name( name->Buffer ) ^ (DWORD)(ULONG_PTR)module;
            cache_idx = name_hash & (NEG_PROBE_CACHE_SIZE - 1);
            if (neg_probe_cache[cache_idx].module == module &&
                neg_probe_cache[cache_idx].hash == name_hash)
                goto done; /* negative cache hit: export was already proven missing */
            cache_valid = TRUE;
        }

        if (name)
            ret = find_named_export( &context, name->Buffer, -1, (FARPROC *)address );
        else
            ret = find_ordinal_export( &context, ord - context.exports->Base, (FARPROC *)address );

        if (ret)
        {
            WARN( "%s (ordinal %lu) not found in %s\n", debugstr_a(name ? name->Buffer : NULL),
                  ord, debugstr_us(&context.importer->ldr.FullDllName) );
            if (cache_valid) /* name lookup failed: record the negative result */
            {
                neg_probe_cache[cache_idx].module = module;
                neg_probe_cache[cache_idx].hash = name_hash;
            }
        }
    }

done:
    RtlLeaveCriticalSection( &loader_section );
    return ret;
}


/***********************************************************************
 *           set_security_cookie
 *
 * Create a random security cookie for buffer overflow protection. Make
 * sure it does not accidentally match the default cookie value.
 */
static void set_security_cookie( ULONG_PTR *cookie )
{
    static ULONG seed;
    ULONG_PTR new_cookie;
    SIZE_T size;
    void *addr;
    ULONG old_prot;

    TRACE( "initializing security cookie %p\n", cookie );

    if (!seed) seed = NtGetTickCount() ^ GetCurrentProcessId();
    new_cookie = *cookie;
    for (;;)
    {
        if (new_cookie == DEFAULT_SECURITY_COOKIE_16)
            new_cookie = RtlRandom( &seed ) >> 16; /* leave the high word clear */
        else if (new_cookie == DEFAULT_SECURITY_COOKIE_32)
            new_cookie = RtlRandom( &seed );
#ifdef DEFAULT_SECURITY_COOKIE_64
        else if (new_cookie == DEFAULT_SECURITY_COOKIE_64)
        {
            new_cookie = RtlRandom( &seed );
            /* fill up, but keep the highest word clear */
            new_cookie ^= (ULONG_PTR)RtlRandom( &seed ) << 16;
        }
#endif
        else
            break;
    }

    if (new_cookie == *cookie) return;  /* already initialized */

    addr = cookie;
    size = sizeof(*cookie);
    if (!NtProtectVirtualMemory( NtCurrentProcess(), &addr, &size, PAGE_READWRITE, &old_prot ))
    {
        *cookie = new_cookie;
        NtProtectVirtualMemory( NtCurrentProcess(), &addr, &size, old_prot, &old_prot );
    }
}


/***********************************************************************
 *           update_load_config
 */
static void update_load_config( void *module )
{
    IMAGE_NT_HEADERS *nt = RtlImageNtHeader( module );
    IMAGE_LOAD_CONFIG_DIRECTORY *cfg;
    ULONG size;

    cfg = RtlImageDirectoryEntryToData( module, TRUE, IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG, &size );
    if (!cfg) return;
    size = min( size, cfg->Size );
    if (size > offsetof( IMAGE_LOAD_CONFIG_DIRECTORY, SecurityCookie ) &&
        cfg->SecurityCookie > (ULONG_PTR)module &&
        cfg->SecurityCookie < (ULONG_PTR)module + nt->OptionalHeader.SizeOfImage)
    {
        set_security_cookie( (ULONG_PTR *)cfg->SecurityCookie );
    }
#ifdef __arm64ec__
    if (size > offsetof( IMAGE_LOAD_CONFIG_DIRECTORY, CHPEMetadataPointer ) &&
        cfg->CHPEMetadataPointer > (ULONG_PTR)module &&
        cfg->CHPEMetadataPointer < (ULONG_PTR)module + nt->OptionalHeader.SizeOfImage)
    {
        arm64ec_update_hybrid_metadata( module, nt, (void *)cfg->CHPEMetadataPointer );
    }
#endif
}


static NTSTATUS perform_relocations( void *module, IMAGE_NT_HEADERS *nt, SIZE_T len )
{
    char *base;
    IMAGE_BASE_RELOCATION *rel, *end;
    const IMAGE_DATA_DIRECTORY *relocs;
    const IMAGE_SECTION_HEADER *sec;
    INT_PTR delta;
    struct loader_protect_run *runs;
    unsigned int nruns = 0, i;
    NTSTATUS status = STATUS_SUCCESS;

    base = (char *)nt->OptionalHeader.ImageBase;
    if (module == base) return STATUS_SUCCESS;  /* nothing to do */

    /* no relocations are performed on non page-aligned binaries */
    if (nt->OptionalHeader.SectionAlignment < page_size)
        return STATUS_SUCCESS;

    if (!(nt->FileHeader.Characteristics & IMAGE_FILE_DLL) &&
        module != NtCurrentTeb()->Peb->ImageBaseAddress)
        return STATUS_SUCCESS;

    relocs = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];

    if (nt->FileHeader.Characteristics & IMAGE_FILE_RELOCS_STRIPPED)
    {
        WARN( "Need to relocate module from %p to %p, but there are no relocation records\n",
              base, module );
        return STATUS_CONFLICTING_ADDRESSES;
    }

    if (!relocs->Size) return STATUS_SUCCESS;
    if (!relocs->VirtualAddress) return STATUS_CONFLICTING_ADDRESSES;

    if (!WINE_UNIX_CALL( unix_relocate_cached_image, module ))
        return STATUS_SUCCESS;

    if (!(runs = RtlAllocateHeap( GetProcessHeap(), 0,
                                  nt->FileHeader.NumberOfSections * sizeof(*runs) )))
        return STATUS_NO_MEMORY;

    /* Coalesce contiguous sections that share the same mapping protection into
     * one protect/restore pair instead of protecting every section separately. */
    sec = IMAGE_FIRST_SECTION( nt );
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++)
    {
        void *addr;
        char *start, *end;
        unsigned int category;

        if (!sec[i].SizeOfRawData) continue;
        addr  = get_rva( module, sec[i].VirtualAddress );
        start = protect_page_start( addr );
        end   = protect_page_end( addr, sec[i].SizeOfRawData );
        category = image_section_prot_category( sec[i].Characteristics );

        if (nruns && runs[nruns - 1].category == category &&
            start <= (char *)runs[nruns - 1].base + runs[nruns - 1].size)
        {
            char *cur_end = (char *)runs[nruns - 1].base + runs[nruns - 1].size;
            if (end > cur_end) runs[nruns - 1].size = end - (char *)runs[nruns - 1].base;
        }
        else
        {
            runs[nruns].base = start;
            runs[nruns].size = end - start;
            runs[nruns].category = category;
            runs[nruns].active = FALSE;
            nruns++;
        }
    }
    for (i = 0; i < nruns; i++)
    {
        void *addr = runs[i].base;
        SIZE_T size = runs[i].size;
        ULONG old_prot;

        if (!NtProtectVirtualMemory( NtCurrentProcess(), &addr,
                                     &size, PAGE_READWRITE, &old_prot ))
        {
            runs[i].base = addr;
            runs[i].size = size;
            runs[i].old_prot = old_prot;
            runs[i].active = TRUE;
        }
    }

    TRACE( "relocating from %p-%p to %p-%p\n",
           base, base + len, module, (char *)module + len );

    rel = get_rva( module, relocs->VirtualAddress );
    end = get_rva( module, relocs->VirtualAddress + relocs->Size );
    delta = (char *)module - base;

    while (rel < end - 1 && rel->SizeOfBlock)
    {
        if (rel->VirtualAddress >= len)
        {
            WARN( "invalid address %p in relocation %p\n", get_rva( module, rel->VirtualAddress ), rel );
            status = STATUS_ACCESS_VIOLATION;
            goto done;
        }
        rel = LdrProcessRelocationBlock( get_rva( module, rel->VirtualAddress ),
                                         (rel->SizeOfBlock - sizeof(*rel)) / sizeof(USHORT),
                                         (USHORT *)(rel + 1), delta );
        if (!rel)
        {
            status = STATUS_INVALID_IMAGE_FORMAT;
            goto done;
        }
    }

    protect_runs_restore( runs, nruns );

done:
    RtlFreeHeap( GetProcessHeap(), 0, runs );
    return status;
}


/*************************************************************************
 *		build_module
 *
 * Build the module data for a mapped dll.
 */
static NTSTATUS build_module( LPCWSTR load_path, const UNICODE_STRING *nt_name, void **module,
                              const SECTION_IMAGE_INFORMATION *image_info, const struct file_id *id,
                              DWORD flags, BOOL system, BOOL redirected, WINE_MODREF **pwm )
{
    static const char builtin_signature[] = "Wine builtin DLL";
    char *signature = (char *)((IMAGE_DOS_HEADER *)*module + 1);
    BOOL is_builtin;
    IMAGE_NT_HEADERS *nt;
    WINE_MODREF *wm;
    NTSTATUS status;
    SIZE_T map_size;

    if (!(nt = RtlImageNtHeader( *module ))) return STATUS_INVALID_IMAGE_FORMAT;

    map_size = (nt->OptionalHeader.SizeOfImage + page_size - 1) & ~(page_size - 1);
    if ((status = perform_relocations( *module, nt, map_size ))) return status;

    is_builtin = ((char *)nt - signature >= sizeof(builtin_signature) &&
                  !memcmp( signature, builtin_signature, sizeof(builtin_signature) ));

    /* create the MODREF */

    if (!(wm = alloc_module( *module, nt_name, is_builtin ))) return STATUS_NO_MEMORY;

    if (id) wm->id = *id;
    if (image_info->LoaderFlags) wm->ldr.Flags |= LDR_COR_IMAGE;
    if (image_info->ComPlusILOnly) wm->ldr.Flags |= LDR_COR_ILONLY;
    if (redirected) wm->ldr.Flags |= LDR_REDIRECTED;
    wm->system = system;

    update_load_config( *module );

    /* fixup imports */

    if (!(flags & LDR_DONT_RESOLVE_REFS) &&
        ((nt->FileHeader.Characteristics & IMAGE_FILE_DLL) ||
         nt->OptionalHeader.Subsystem == IMAGE_SUBSYSTEM_NATIVE))
    {
        if (wm->ldr.Flags & LDR_COR_ILONLY)
            status = fixup_imports_ilonly( wm, load_path, &wm->ldr.EntryPoint );
        else
            status = fixup_imports( wm, load_path );
        if (status != STATUS_SUCCESS)
        {
            /* the module has only be inserted in the load & memory order lists */
            RemoveEntryList(&wm->ldr.InLoadOrderLinks);
            RemoveEntryList(&wm->ldr.InMemoryOrderLinks);
            RemoveEntryList(&wm->ldr.HashLinks);
            RtlRbRemoveNode( &base_address_index_tree, &wm->ldr.BaseAddressIndexNode );

            /* FIXME: there are several more dangling references
             * left. Including dlls loaded by this dll before the
             * failed one. Unrolling is rather difficult with the
             * current structure and we can leave them lying
             * around with no problems, so we don't care.
             * As these might reference our wm, we don't free it.
             */
            *module = NULL;
            return status;
        }
    }

    TRACE( "loaded %s %p %p\n", debugstr_us(nt_name), wm, *module );

    if (is_builtin)
    {
        if (TRACE_ON(relay)) RELAY_SetupDLL( *module );
    }
    else
    {
        if ((wm->ldr.Flags & LDR_IMAGE_IS_DLL) && TRACE_ON(snoop)) SNOOP_SetupDLL( *module );
    }

    TRACE_(loaddll)( "Loaded %s at %p: %s\n", debugstr_w(wm->ldr.FullDllName.Buffer), *module,
                     is_builtin ? "builtin" : "native" );

    wm->ldr.LoadCount = 1;
    *pwm = wm;
    *module = NULL;
    return STATUS_SUCCESS;
}


/*************************************************************************
 *		build_ntdll_module
 *
 * Build the module data for the initially-loaded ntdll.
 */
static void *build_ntdll_module(void)
{
    UNICODE_STRING nt_name = RTL_CONSTANT_STRING( L"\\??\\C:\\windows\\system32\\ntdll.dll" );
    MEMORY_BASIC_INFORMATION meminfo;
    WINE_MODREF *wm;
    void *module;

    NtQueryVirtualMemory( GetCurrentProcess(), LdrInitializeThunk, MemoryBasicInformation,
                          &meminfo, sizeof(meminfo), NULL );
    module = meminfo.AllocationBase;
    wm = alloc_module( module, &nt_name, TRUE );
    assert( wm );
    wm->ldr.Flags &= ~LDR_DONT_RESOLVE_REFS;
    node_ntdll = wm->ldr.DdagNode;
    TRACE_(loaddll)( "Loaded %s at %p: builtin\n", debugstr_w(wm->ldr.FullDllName.Buffer), module);
    return module;
}


#ifdef _WIN64
/* convert PE header to 64-bit when loading a 32-bit IL-only module into a 64-bit process */
static BOOL convert_to_pe64( HMODULE module, const SECTION_IMAGE_INFORMATION *info )
{
    static const ULONG copy_dirs[] = { IMAGE_DIRECTORY_ENTRY_RESOURCE,
                                       IMAGE_DIRECTORY_ENTRY_SECURITY,
                                       IMAGE_DIRECTORY_ENTRY_BASERELOC,
                                       IMAGE_DIRECTORY_ENTRY_DEBUG,
                                       IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR };
    IMAGE_OPTIONAL_HEADER32 hdr32 = { IMAGE_NT_OPTIONAL_HDR32_MAGIC };
    IMAGE_OPTIONAL_HEADER64 hdr64 = { IMAGE_NT_OPTIONAL_HDR64_MAGIC };
    IMAGE_NT_HEADERS *nt = RtlImageNtHeader( module );
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION( nt );
    SIZE_T hdr_size = min( sizeof(hdr32), nt->FileHeader.SizeOfOptionalHeader );
    SIZE_T size = min( nt->OptionalHeader.SizeOfHeaders, nt->OptionalHeader.SizeOfImage );
    void *addr = module;
    ULONG i, old_prot;

    if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return TRUE;  /* already 64-bit */
    if (NtCurrentTeb()->WowTebOffset) return TRUE;  /* no need to convert */
    if (!info->ImageContainsCode) return TRUE;  /* no need to convert */

    TRACE( "%p\n", module );

    if (NtProtectVirtualMemory( NtCurrentProcess(), &addr, &size, PAGE_READWRITE, &old_prot ))
        return FALSE;

    if ((char *)module + size < (char *)(nt + 1) + nt->FileHeader.NumberOfSections * sizeof(*sec))
    {
        NtProtectVirtualMemory( NtCurrentProcess(), &addr, &size, old_prot, &old_prot );
        return FALSE;
    }

    memcpy( &hdr32, &nt->OptionalHeader, hdr_size );
    memcpy( &hdr64, &hdr32, offsetof( IMAGE_OPTIONAL_HEADER64, SizeOfStackReserve ));
    hdr64.Magic               = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    hdr64.AddressOfEntryPoint = 0;
    hdr64.ImageBase           = hdr32.ImageBase;
    hdr64.SizeOfStackReserve  = hdr32.SizeOfStackReserve;
    hdr64.SizeOfStackCommit   = hdr32.SizeOfStackCommit;
    hdr64.SizeOfHeapReserve   = hdr32.SizeOfHeapReserve;
    hdr64.SizeOfHeapCommit    = hdr32.SizeOfHeapCommit;
    hdr64.LoaderFlags         = hdr32.LoaderFlags;
    hdr64.NumberOfRvaAndSizes = hdr32.NumberOfRvaAndSizes;
    for (i = 0; i < ARRAY_SIZE( copy_dirs ); i++)
        hdr64.DataDirectory[copy_dirs[i]] = hdr32.DataDirectory[copy_dirs[i]];

    memmove( nt + 1, sec, nt->FileHeader.NumberOfSections * sizeof(*sec) );
    nt->FileHeader.SizeOfOptionalHeader = sizeof(hdr64);
    nt->OptionalHeader = hdr64;
    NtProtectVirtualMemory( NtCurrentProcess(), &addr, &size, old_prot, &old_prot );
    return TRUE;
}

/* read data out of a PE image directory */
static ULONG read_image_directory( HANDLE file, const SECTION_IMAGE_INFORMATION *info,
                                   ULONG dir, void *buffer, ULONG maxlen, USHORT *magic )
{
    IMAGE_DOS_HEADER mz;
    IO_STATUS_BLOCK io;
    LARGE_INTEGER offset;
    IMAGE_SECTION_HEADER *sec;
    unsigned int i, count;
    DWORD va, size;
    union
    {
        IMAGE_NT_HEADERS32 nt32;
        IMAGE_NT_HEADERS64 nt64;
    } nt;

    offset.QuadPart = 0;
    if (NtReadFile( file, 0, NULL, NULL, &io, &mz, sizeof(mz), &offset, NULL )) return 0;
    if (io.Information != sizeof(mz)) return 0;
    if (mz.e_magic != IMAGE_DOS_SIGNATURE) return 0;
    offset.QuadPart = (ULONG)mz.e_lfanew;
    if (NtReadFile( file, 0, NULL, NULL, &io, &nt, sizeof(nt), &offset, NULL )) return 0;
    if (io.Information != sizeof(nt)) return 0;
    if (nt.nt32.Signature != IMAGE_NT_SIGNATURE) return 0;
    *magic = nt.nt32.OptionalHeader.Magic;
    switch (nt.nt32.OptionalHeader.Magic)
    {
    case IMAGE_NT_OPTIONAL_HDR32_MAGIC:
        va = nt.nt32.OptionalHeader.DataDirectory[dir].VirtualAddress;
        size = nt.nt32.OptionalHeader.DataDirectory[dir].Size;
        break;
    case IMAGE_NT_OPTIONAL_HDR64_MAGIC:
        va = nt.nt64.OptionalHeader.DataDirectory[dir].VirtualAddress;
        size = nt.nt64.OptionalHeader.DataDirectory[dir].Size;
        break;
    default:
        return 0;
    }
    if (!va) return 0;
    offset.QuadPart += offsetof( IMAGE_NT_HEADERS32, OptionalHeader ) + nt.nt32.FileHeader.SizeOfOptionalHeader;
    count = nt.nt32.FileHeader.NumberOfSections;
    if (!(sec = RtlAllocateHeap( GetProcessHeap(), 0, sizeof(*sec) * count ))) return 0;
    if (NtReadFile( file, 0, NULL, NULL, &io, sec, count * sizeof(*sec), &offset, NULL )) goto done;
    if (io.Information != count * sizeof(*sec)) goto done;
    for (i = 0; i < count; i++)
    {
        if (va < sec[i].VirtualAddress) continue;
        if (sec[i].Misc.VirtualSize && va - sec[i].VirtualAddress >= sec[i].Misc.VirtualSize) continue;
        offset.QuadPart = sec[i].PointerToRawData + va - sec[i].VirtualAddress;
        if (NtReadFile( file, 0, NULL, NULL, &io, buffer, min( maxlen, size ), &offset, NULL )) goto done;
        RtlFreeHeap( GetProcessHeap(), 0, sec );
        return io.Information;
    }
done:
    RtlFreeHeap( GetProcessHeap(), 0, sec );
    return 0;
}

/* check COM header for ILONLY flag, ignoring runtime version */
static BOOL is_com_ilonly( HANDLE file, const SECTION_IMAGE_INFORMATION *info )
{
    USHORT magic;
    IMAGE_COR20_HEADER cor_header;
    ULONG len = read_image_directory( file, info, IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR,
                                      &cor_header, sizeof(cor_header), &magic );

    if (len != sizeof(cor_header)) return FALSE;
    if (magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) return FALSE;
    return !!(cor_header.Flags & COMIMAGE_FLAGS_ILONLY);
}

/* check LOAD_CONFIG header for CHPE metadata */
static BOOL has_chpe_metadata( HANDLE file, const SECTION_IMAGE_INFORMATION *info )
{
    USHORT magic;
    IMAGE_LOAD_CONFIG_DIRECTORY64 loadcfg;
    ULONG len = read_image_directory( file, info, IMAGE_DIRECTORY_ENTRY_LOAD_CONFIG,
                                      &loadcfg, sizeof(loadcfg), &magic );

    if (!len) return FALSE;
    if (magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return FALSE;
    len = min( len, loadcfg.Size );
    if (len <= offsetof( IMAGE_LOAD_CONFIG_DIRECTORY64, CHPEMetadataPointer )) return FALSE;
    return !!loadcfg.CHPEMetadataPointer;
}

/* On WoW64 setups, an image mapping can also be created for the other 32/64 CPU */
/* but it cannot necessarily be loaded as a dll, so we need some additional checks */
static BOOL is_valid_binary( HANDLE file, const SECTION_IMAGE_INFORMATION *info )
{
    if (info->Machine == current_machine) return TRUE;
    if (NtCurrentTeb()->WowTebOffset) return TRUE;
    /* support ARM64EC binaries on x86-64 */
    if (current_machine == IMAGE_FILE_MACHINE_AMD64 && has_chpe_metadata( file, info )) return TRUE;
    /* support 32-bit IL-only images on 64-bit */
    if (!info->ImageContainsCode) return TRUE;
    if (info->ComPlusNativeReady) return TRUE;
    return is_com_ilonly( file, info );
}

#else  /* _WIN64 */

static BOOL is_valid_binary( HANDLE file, const SECTION_IMAGE_INFORMATION *info )
{
    return (info->Machine == current_machine);
}

#endif  /* _WIN64 */


/******************************************************************
 *		get_module_path_end
 *
 * Returns the end of the directory component of the module path.
 */
static inline const WCHAR *get_module_path_end( const WCHAR *module )
{
    const WCHAR *p;
    const WCHAR *mod_end = module;

    if ((p = wcsrchr( mod_end, '\\' ))) mod_end = p;
    if ((p = wcsrchr( mod_end, '/' ))) mod_end = p;
    if (mod_end == module + 2 && module[1] == ':') mod_end++;
    if (mod_end == module && module[0] && module[1] == ':') mod_end += 2;
    return mod_end;
}


/******************************************************************
 *		append_path
 *
 * Append a counted string to the load path. Helper for get_dll_load_path.
 */
static inline WCHAR *append_path( WCHAR *p, const WCHAR *str, int len )
{
    if (len == -1) len = wcslen(str);
    if (!len) return p;
    memcpy( p, str, len * sizeof(WCHAR) );
    p[len] = ';';
    return p + len + 1;
}

static WCHAR *cached_pkg_load_path;
static LONG cached_pkg_load_init;

static BOOL dos_path_exists( const WCHAR *dos_path, BOOL want_dir )
{
    FILE_BASIC_INFORMATION info;
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING nt_name;
    NTSTATUS status;

    if (!dos_path || !dos_path[0]) return FALSE;
    if (RtlDosPathNameToNtPathName_U_WithStatus( dos_path, &nt_name, NULL, NULL )) return FALSE;
    InitializeObjectAttributes( &attr, &nt_name, OBJ_CASE_INSENSITIVE, 0, NULL );
    status = NtQueryAttributesFile( &attr, &info );
    RtlFreeUnicodeString( &nt_name );
    if (status) return FALSE;
    return want_dir ? ((info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) : TRUE;
}

static void pkg_path_append_raw( WCHAR **buf, SIZE_T *cap, SIZE_T *len, const WCHAR *dir )
{
    SIZE_T dlen;
    const WCHAR *p;

    if (!dir || !dir[0]) return;
    dlen = wcslen( dir );
    while (dlen > 0 && dir[dlen - 1] == '\\') dlen--;
    if (!dlen) return;

    if (*buf)
    {
        p = *buf;
        while (*p)
        {
            const WCHAR *semi = wcschr( p, ';' );
            SIZE_T slen = semi ? (SIZE_T)(semi - p) : wcslen( p );
            if (slen == dlen && !wcsnicmp( p, dir, dlen )) return;
            if (!semi) break;
            p = semi + 1;
        }
    }

    if (*len + dlen + 2 > *cap)
    {
        SIZE_T new_cap = *cap ? *cap * 2 : 1024;
        WCHAR *new_buf;
        while (new_cap < *len + dlen + 2) new_cap *= 2;
        if (*buf)
            new_buf = RtlReAllocateHeap( GetProcessHeap(), 0, *buf, new_cap * sizeof(WCHAR) );
        else
            new_buf = RtlAllocateHeap( GetProcessHeap(), 0, new_cap * sizeof(WCHAR) );
        if (!new_buf) return;
        *buf = new_buf;
        *cap = new_cap;
    }

    if (*len > 0) (*buf)[(*len)++] = ';';
    memcpy( *buf + *len, dir, dlen * sizeof(WCHAR) );
    *len += dlen;
    (*buf)[*len] = 0;
}

static void pkg_path_append_dir( WCHAR **buf, SIZE_T *cap, SIZE_T *len, const WCHAR *dir )
{
    WCHAR bin_dir[MAX_PATH];
    SIZE_T dlen;

    if (!dir || !dir[0]) return;
    dlen = wcslen( dir );
    if (dlen + 5 < ARRAY_SIZE(bin_dir))
    {
        memcpy( bin_dir, dir, dlen * sizeof(WCHAR) );
        if (dlen && bin_dir[dlen - 1] != '\\') bin_dir[dlen++] = '\\';
        wcscpy( bin_dir + dlen, L"bin" );
        if (dos_path_exists( bin_dir, TRUE ))
            pkg_path_append_raw( buf, cap, len, bin_dir );
    }
    pkg_path_append_raw( buf, cap, len, dir );
}

static BOOL pkg_name_arch_compatible( const WCHAR *name )
{
    const WCHAR *p1 = wcschr( name, L'_' );
    const WCHAR *p2 = p1 ? wcschr( p1 + 1, L'_' ) : NULL;
    const WCHAR *p3 = p2 ? wcschr( p2 + 1, L'_' ) : NULL;
    SIZE_T alen;

    if (!p2) return TRUE;
    p2++;
    alen = p3 ? (SIZE_T)(p3 - p2) : wcslen( p2 );
#if defined(__x86_64__) || defined(_WIN64)
    if (alen == 3 && !wcsnicmp( p2, L"x86", 3 )) return FALSE;
    if (alen == 3 && !wcsnicmp( p2, L"arm", 3 )) return FALSE;
    if (alen == 5 && !wcsnicmp( p2, L"arm64", 5 )) return FALSE;
#else
    if (alen == 3 && !wcsnicmp( p2, L"x64", 3 )) return FALSE;
    if (alen == 3 && !wcsnicmp( p2, L"arm", 3 )) return FALSE;
    if (alen == 5 && !wcsnicmp( p2, L"arm64", 5 )) return FALSE;
#endif
    return TRUE;
}

static int pkg_arch_score( const WCHAR *name )
{
    const WCHAR *p1 = wcschr( name, L'_' );
    const WCHAR *p2 = p1 ? wcschr( p1 + 1, L'_' ) : NULL;
    const WCHAR *p3 = p2 ? wcschr( p2 + 1, L'_' ) : NULL;
    SIZE_T alen;

    if (!p2) return 2;
    p2++;
    alen = p3 ? (SIZE_T)(p3 - p2) : wcslen( p2 );
#if defined(__x86_64__) || defined(_WIN64)
    if (alen == 3 && !wcsnicmp( p2, L"x64", 3 )) return 3;
    if (alen == 7 && !wcsnicmp( p2, L"neutral", 7 )) return 2;
    if ((alen == 3 && !wcsnicmp( p2, L"x86", 3 )) ||
        (alen == 3 && !wcsnicmp( p2, L"arm", 3 )) ||
        (alen == 5 && !wcsnicmp( p2, L"arm64", 5 ))) return 0;
#else
    if (alen == 3 && !wcsnicmp( p2, L"x86", 3 )) return 3;
    if (alen == 7 && !wcsnicmp( p2, L"neutral", 7 )) return 2;
    if ((alen == 3 && !wcsnicmp( p2, L"x64", 3 )) ||
        (alen == 3 && !wcsnicmp( p2, L"arm", 3 )) ||
        (alen == 5 && !wcsnicmp( p2, L"arm64", 5 ))) return 0;
#endif
    return 2;
}

static void pkg_parse_ver( const WCHAR *s, WORD v[4] )
{
    int i;
    v[0] = v[1] = v[2] = v[3] = 0;
    for (i = 0; i < 4 && s && *s; i++)
    {
        unsigned long n = 0;
        BOOL any = FALSE;
        while (*s >= L'0' && *s <= L'9')
        {
            n = n * 10 + (unsigned long)(*s - L'0');
            s++;
            any = TRUE;
        }
        if (!any) break;
        v[i] = (WORD)n;
        if (*s == L'.') s++;
        else break;
    }
}

static int pkg_cmp_ver( const WCHAR *a, const WCHAR *b )
{
    WORD va[4], vb[4];
    int i;
    pkg_parse_ver( a, va );
    pkg_parse_ver( b, vb );
    for (i = 0; i < 4; i++)
        if (va[i] != vb[i]) return va[i] < vb[i] ? -1 : 1;
    return 0;
}

static const WCHAR *pkg_dep_ver( const WCHAR *full, SIZE_T dep_len )
{
    const WCHAR *v = full + dep_len;
    if (*v != L'_') return L"";
    v++;
    if (wcschr( v, L'_' ) == v) return L"";
    return v;
}

struct pkg_dep_best
{
    WCHAR path[MAX_PATH];
    WCHAR ver[64];
    int arch;
    BOOL found;
};

static void pkg_dep_consider( struct pkg_dep_best *best, const WCHAR *full_name, SIZE_T dep_len,
                              const WCHAR *min_ver, const WCHAR *path )
{
    int ascore = pkg_arch_score( full_name );
    const WCHAR *ver = pkg_dep_ver( full_name, dep_len );
    WCHAR ver_buf[64];
    SIZE_T vlen = 0;

    if (ascore <= 0) return;
    while (ver[vlen] && ver[vlen] != L'_' && vlen < ARRAY_SIZE(ver_buf) - 1)
    {
        ver_buf[vlen] = ver[vlen];
        vlen++;
    }
    ver_buf[vlen] = 0;
    if (min_ver && min_ver[0] && pkg_cmp_ver( ver_buf, min_ver ) < 0) return;
    if (!best->found || ascore > best->arch ||
        (ascore == best->arch && pkg_cmp_ver( ver_buf, best->ver ) > 0))
    {
        best->found = TRUE;
        best->arch = ascore;
        wcscpy( best->ver, ver_buf );
        wcscpy( best->path, path );
    }
}

static void pkg_scan_subdirs( const WCHAR *base_dir, const WCHAR *prefix_filter, const WCHAR *min_ver,
                              struct pkg_dep_best *best, WCHAR **buf, SIZE_T *cap, SIZE_T *len )
{
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING nt_name;
    IO_STATUS_BLOCK io;
    HANDLE hdir;
    BYTE dir_buf[4096];
    BOOLEAN first = TRUE;
    SIZE_T base_len, pfx_len = prefix_filter ? wcslen( prefix_filter ) : 0;

    if (!base_dir || !base_dir[0]) return;
    base_len = wcslen( base_dir );
    if (RtlDosPathNameToNtPathName_U_WithStatus( base_dir, &nt_name, NULL, NULL )) return;
    InitializeObjectAttributes( &attr, &nt_name, OBJ_CASE_INSENSITIVE, 0, NULL );
    if (NtOpenFile( &hdir, GENERIC_READ | SYNCHRONIZE, &attr, &io,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT ))
    {
        RtlFreeUnicodeString( &nt_name );
        return;
    }
    RtlFreeUnicodeString( &nt_name );

    while (!NtQueryDirectoryFile( hdir, NULL, NULL, NULL, &io, dir_buf, sizeof(dir_buf),
                                  FileBothDirectoryInformation, FALSE, NULL, first ))
    {
        FILE_BOTH_DIR_INFORMATION *info = (FILE_BOTH_DIR_INFORMATION *)dir_buf;
        first = FALSE;
        for (;;)
        {
            ULONG nlen = info->FileNameLength / sizeof(WCHAR);
            if ((info->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) && nlen > 0 && nlen < 256)
            {
                WCHAR name[256], full[MAX_PATH];
                memcpy( name, info->FileName, nlen * sizeof(WCHAR) );
                name[nlen] = 0;
                if (wcscmp( name, L"." ) && wcscmp( name, L".." ))
                {
                    if ((!prefix_filter || (!wcsnicmp( name, prefix_filter, pfx_len ) && name[pfx_len] == '_')) &&
                        pkg_name_arch_compatible( name ))
                    {
                        if (base_len + 1 + nlen < ARRAY_SIZE(full))
                        {
                            memcpy( full, base_dir, base_len * sizeof(WCHAR) );
                            full[base_len] = '\\';
                            wcscpy( full + base_len + 1, name );
                            if (prefix_filter && best)
                                pkg_dep_consider( best, name, pfx_len, min_ver, full );
                            else
                                pkg_path_append_dir( buf, cap, len, full );
                        }
                    }
                }
            }
            if (!info->NextEntryOffset) break;
            info = (FILE_BOTH_DIR_INFORMATION *)((BYTE *)info + info->NextEntryOffset);
        }
    }
    NtClose( hdir );
}

static BOOL nt_reg_query_sz( HANDLE hkey, const WCHAR *name, WCHAR *out, DWORD cch )
{
    BYTE kv_buf[1024];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)kv_buf;
    UNICODE_STRING ustr;
    ULONG size = 0;

    RtlInitUnicodeString( &ustr, name );
    if (NtQueryValueKey( hkey, &ustr, KeyValuePartialInformation, kv_buf, sizeof(kv_buf) - sizeof(WCHAR), &size ))
        return FALSE;
    if (info->Type != REG_SZ || !info->DataLength) return FALSE;
    size = min( info->DataLength / sizeof(WCHAR), cch - 1 );
    memcpy( out, info->Data, size * sizeof(WCHAR) );
    out[size] = 0;
    return out[0] != 0;
}

static NTSTATUS query_dword_option( HANDLE hkey, LPCWSTR name, LONG *value );

static void pkg_scan_reg_frameworks( HANDLE root_key, const WCHAR *sub_prefix, const WCHAR *dep_name,
                                     const WCHAR *min_ver, struct pkg_dep_best *best,
                                     WCHAR **buf, SIZE_T *cap, SIZE_T *len )
{
    WCHAR pkgs_path[512];
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING ustr;
    HANDLE hpkgs;
    ULONG idx = 0;
    SIZE_T dep_len = dep_name ? wcslen( dep_name ) : 0;

    wcscpy( pkgs_path, sub_prefix );
    wcscat( pkgs_path, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages" );
    RtlInitUnicodeString( &ustr, pkgs_path );
    InitializeObjectAttributes( &attr, &ustr, OBJ_CASE_INSENSITIVE, root_key, NULL );
    if (NtOpenKey( &hpkgs, KEY_READ, &attr )) return;

    for (idx = 0; ; idx++)
    {
        BYTE kbuf[1024];
        KEY_BASIC_INFORMATION *kinfo = (KEY_BASIC_INFORMATION *)kbuf;
        ULONG ret_len = 0, nlen;
        WCHAR kname[256], fw_path[MAX_PATH];
        UNICODE_STRING sub_ustr;
        OBJECT_ATTRIBUTES sub_attr;
        HANDLE hsub;
        LONG fw_flag = 0;

        if (NtEnumerateKey( hpkgs, idx, KeyBasicInformation, kbuf, sizeof(kbuf) - sizeof(WCHAR), &ret_len ))
            break;
        nlen = kinfo->NameLength / sizeof(WCHAR);
        if (!nlen || nlen >= ARRAY_SIZE(kname)) continue;
        memcpy( kname, kinfo->Name, nlen * sizeof(WCHAR) );
        kname[nlen] = 0;
        if (dep_name && (wcsnicmp( kname, dep_name, dep_len ) || kname[dep_len] != '_')) continue;
        if (!pkg_name_arch_compatible( kname )) continue;

        RtlInitUnicodeString( &sub_ustr, kname );
        InitializeObjectAttributes( &sub_attr, &sub_ustr, OBJ_CASE_INSENSITIVE, hpkgs, NULL );
        if (NtOpenKey( &hsub, KEY_READ, &sub_attr )) continue;
        if (query_dword_option( hsub, L"Framework", &fw_flag ) == STATUS_SUCCESS && fw_flag == 1)
        {
            if ((nt_reg_query_sz( hsub, L"FrameworkPath", fw_path, ARRAY_SIZE(fw_path) ) ||
                 nt_reg_query_sz( hsub, L"PackagePath", fw_path, ARRAY_SIZE(fw_path) )) &&
                dos_path_exists( fw_path, TRUE ))
            {
                if (dep_name && best)
                    pkg_dep_consider( best, kname, dep_len, min_ver, fw_path );
                else
                    pkg_path_append_dir( buf, cap, len, fw_path );
            }
        }
        NtClose( hsub );
    }
    NtClose( hpkgs );
}

#define PKG_DEP_MAX 64
#define PKG_DEP_MAX_DEPTH 16
#define PKG_NAME_MAX 512

/* Read a REG_MULTI_SZ of package full names (the legacy Dependencies blob)
 * into a caller buffer, forced closed with an empty string. */
static BOOL nt_reg_query_multi_sz( HANDLE hkey, const WCHAR *name, WCHAR *out, DWORD cch )
{
    KEY_VALUE_PARTIAL_INFORMATION *info;
    UNICODE_STRING ustr;
    NTSTATUS status;
    ULONG size = 0;
    BYTE *buf;
    BOOL ret = FALSE;

    RtlInitUnicodeString( &ustr, name );
    status = NtQueryValueKey( hkey, &ustr, KeyValuePartialInformation, NULL, 0, &size );
    if (status && status != STATUS_BUFFER_TOO_SMALL)
        return FALSE;
    if (size <= FIELD_OFFSET( KEY_VALUE_PARTIAL_INFORMATION, Data ) ||
        size > FIELD_OFFSET( KEY_VALUE_PARTIAL_INFORMATION, Data ) + cch * sizeof(WCHAR))
        return FALSE;
    if (!(buf = RtlAllocateHeap( GetProcessHeap(), 0, size ))) return FALSE;
    info = (KEY_VALUE_PARTIAL_INFORMATION *)buf;
    status = NtQueryValueKey( hkey, &ustr, KeyValuePartialInformation, buf, size, &size );
    if (!status && info->Type == REG_MULTI_SZ && info->DataLength >= sizeof(WCHAR))
    {
        DWORD len = min( info->DataLength / sizeof(WCHAR), cch - 1 );
        memcpy( out, info->Data, len * sizeof(WCHAR) );
        out[len] = 0;
        ret = TRUE;
    }
    RtlFreeHeap( GetProcessHeap(), 0, buf );
    return ret;
}

static HANDLE reg_open_path( HANDLE root, const WCHAR *path )
{
    UNICODE_STRING ustr;
    OBJECT_ATTRIBUTES attr;
    HANDLE hkey = 0;

    RtlInitUnicodeString( &ustr, path );
    InitializeObjectAttributes( &attr, &ustr, OBJ_CASE_INSENSITIVE, root, NULL );
    if (!NtOpenKey( &hkey, KEY_READ, &attr )) return hkey;
    return 0;
}

static NTSTATUS reg_open_child( HANDLE parent, const WCHAR *name, HANDLE *out )
{
    UNICODE_STRING ustr;
    OBJECT_ATTRIBUTES attr;

    RtlInitUnicodeString( &ustr, name );
    InitializeObjectAttributes( &attr, &ustr, OBJ_CASE_INSENSITIVE, parent, NULL );
    return NtOpenKey( out, KEY_READ, &attr );
}

/* The deployment writes the resolved path under PackagePath (app packages,
 * msix-install), FrameworkPath (framework registrations) or PackageRootPath. */
static BOOL pkg_reg_read_path( HANDLE hkey, WCHAR *out, DWORD cch )
{
    if (nt_reg_query_sz( hkey, L"PackagePath", out, cch )) return TRUE;
    if (nt_reg_query_sz( hkey, L"FrameworkPath", out, cch )) return TRUE;
    return nt_reg_query_sz( hkey, L"PackageRootPath", out, cch );
}

struct pkg_dep_queue
{
    WCHAR (*names)[PKG_NAME_MAX]; /* enqueued full names, also the visited set */
    BYTE *depth;                  /* graph depth of each entry */
    SIZE_T total;                 /* entries enqueued so far */
    SIZE_T head;                  /* next entry to expand */
};

static void pkg_dep_enqueue( struct pkg_dep_queue *q, const WCHAR *name, BYTE depth )
{
    SIZE_T i, len;

    if (!name[0] || q->total >= PKG_DEP_MAX) return;
    for (i = 0; i < q->total; i++)
        if (!wcsicmp( q->names[i], name )) return;  /* cycle / duplicate guard */
    len = wcslen( name );
    if (len >= PKG_NAME_MAX) len = PKG_NAME_MAX - 1;
    memcpy( q->names[q->total], name, len * sizeof(WCHAR) );
    q->names[q->total][len] = 0;
    q->depth[q->total] = depth;
    q->total++;
}

/* Walk the Package Dependency Graph rooted at a package full name: for every
 * package append its on-disk path, then expand its dependencies from both the
 * REG_MULTI_SZ Dependencies value and the numbered Dependencies\<n>\FullName
 * subkeys the deployment writes. Breadth-first, HKCU over HKLM per package,
 * depth bounded, cycles broken by the visited-name set in the queue. */
static void pkg_graph_walk( HANDLE hkcu, const WCHAR *start, WCHAR **buf, SIZE_T *cap, SIZE_T *len )
{
    static const WCHAR pkgs_rel[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    static const WCHAR pkgs_machine[] = L"\\Registry\\Machine\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    struct pkg_dep_queue q = {0};
    HANDLE hpkgs[2];
    WCHAR *deps;
    int r;

    if (!start || !start[0]) return;
    hpkgs[0] = hkcu ? reg_open_path( hkcu, pkgs_rel ) : 0;
    hpkgs[1] = reg_open_path( 0, pkgs_machine );
    if (!hpkgs[0] && !hpkgs[1]) return;

    q.names = RtlAllocateHeap( GetProcessHeap(), 0, PKG_DEP_MAX * PKG_NAME_MAX * sizeof(WCHAR) );
    q.depth = RtlAllocateHeap( GetProcessHeap(), 0, PKG_DEP_MAX * sizeof(*q.depth) );
    deps = RtlAllocateHeap( GetProcessHeap(), 0, 8192 * sizeof(WCHAR) );
    if (q.names && q.depth && deps)
    {
        pkg_dep_enqueue( &q, start, 0 );
        while (q.head < q.total)
        {
            const WCHAR *name = q.names[q.head];
            BYTE depth = q.depth[q.head];
            WCHAR path[MAX_PATH];
            HANDLE hkey = 0, hdeps = 0;

            q.head++;
            for (r = 0; r < 2; r++)
            {
                if (hpkgs[r] && !reg_open_child( hpkgs[r], name, &hkey )) break;
            }
            if (!hkey) continue;

            if (pkg_reg_read_path( hkey, path, ARRAY_SIZE(path) ) && dos_path_exists( path, TRUE ))
            {
                pkg_path_append_dir( buf, cap, len, path );
            }

            if (depth < PKG_DEP_MAX_DEPTH)
            {
                if (nt_reg_query_multi_sz( hkey, L"Dependencies", deps, 8192 ))
                {
                    const WCHAR *p = deps;
                    while (*p)
                    {
                        pkg_dep_enqueue( &q, p, depth + 1 );
                        p += wcslen( p ) + 1;
                    }
                }
                if (!reg_open_child( hkey, L"Dependencies", &hdeps ))
                {
                    BYTE kbuf[512];
                    ULONG idx = 0;

                    for (;;idx++)
                    {
                        KEY_BASIC_INFORMATION *kinfo = (KEY_BASIC_INFORMATION *)kbuf;
                        ULONG ret_len = 0, nlen;
                        WCHAR subname[128], fn[PKG_NAME_MAX];
                        HANDLE hn = 0;

                        if (NtEnumerateKey( hdeps, idx, KeyBasicInformation, kbuf,
                                            sizeof(kbuf) - sizeof(WCHAR), &ret_len ))
                            break;
                        nlen = kinfo->NameLength / sizeof(WCHAR);
                        if (!nlen || nlen >= ARRAY_SIZE(subname)) continue;
                        memcpy( subname, kinfo->Name, kinfo->NameLength );
                        subname[nlen] = 0;
                        if (reg_open_child( hdeps, subname, &hn )) continue;
                        if (nt_reg_query_sz( hn, L"FullName", fn, ARRAY_SIZE(fn) ))
                            pkg_dep_enqueue( &q, fn, depth + 1 );
                        NtClose( hn );
                    }
                    NtClose( hdeps );
                }
            }
            NtClose( hkey );
        }
    }
    if (q.names) RtlFreeHeap( GetProcessHeap(), 0, q.names );
    if (q.depth) RtlFreeHeap( GetProcessHeap(), 0, q.depth );
    if (deps) RtlFreeHeap( GetProcessHeap(), 0, deps );
    for (r = 0; r < 2; r++) if (hpkgs[r]) NtClose( hpkgs[r] );
}

static const WCHAR *get_package_load_path( void )
{
    if (is_prefix_bootstrap) return NULL;
    if (cached_pkg_load_init == 2) return cached_pkg_load_path;
    if (InterlockedCompareExchange( &cached_pkg_load_init, 1, 0 ) != 0)
        return cached_pkg_load_path;

    {
        WCHAR pkg_dir[MAX_PATH] = {0}, manifest_path[MAX_PATH + 32];
        WCHAR full_name[PKG_NAME_MAX] = {0};
        const WCHAR *image = NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer;
        WCHAR *buf = NULL;
        SIZE_T cap = 0, len = 0;
        HANDLE hkcu = 0;

        RtlOpenCurrentUser( KEY_READ, &hkcu );

        if (image && image[0])
        {
            const WCHAR *end = get_module_path_end( image );
            SIZE_T dlen = end - image;
            if (dlen > 0 && dlen < ARRAY_SIZE(pkg_dir))
            {
                int up;
                BOOL found = FALSE;
                memcpy( pkg_dir, image, dlen * sizeof(WCHAR) );
                pkg_dir[dlen] = 0;
                for (up = 0; up < 3; up++)
                {
                    WCHAR *sl;
                    if (wcslen( pkg_dir ) + 18 < ARRAY_SIZE(manifest_path))
                    {
                        wcscpy( manifest_path, pkg_dir );
                        wcscat( manifest_path, L"\\AppxManifest.xml" );
                        if (dos_path_exists( manifest_path, FALSE ))
                        {
                            found = TRUE;
                            break;
                        }
                    }
                    if (!(sl = wcsrchr( pkg_dir, '\\' )) || sl == pkg_dir || sl[-1] == ':') break;
                    *sl = 0;
                }
                if (!found) pkg_dir[0] = 0;
            }
        }

        if ((!pkg_dir[0] || !full_name[0]) && image && image[0])
        {
            const WCHAR *slash = wcsrchr( image, '\\' );
            const WCHAR *exe_name = slash ? slash + 1 : image;
            WCHAR key_path[512];
            UNICODE_STRING ustr;
            OBJECT_ATTRIBUTES attr;
            HANDLE hkey;

            if (hkcu && wcslen( exe_name ) < 260)
            {
                wcscpy( key_path, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\" );
                wcscat( key_path, exe_name );
                RtlInitUnicodeString( &ustr, key_path );
                InitializeObjectAttributes( &attr, &ustr, OBJ_CASE_INSENSITIVE, hkcu, NULL );
                if (!NtOpenKey( &hkey, KEY_READ, &attr ))
                {
                    if (!pkg_dir[0]) nt_reg_query_sz( hkey, L"PackagePath", pkg_dir, ARRAY_SIZE(pkg_dir) );
                    if (!full_name[0])
                        nt_reg_query_sz( hkey, L"PackageFullName", full_name, ARRAY_SIZE(full_name) );
                    NtClose( hkey );
                }
            }
            if ((!pkg_dir[0] || !full_name[0]) && wcslen( exe_name ) < 260)
            {
                wcscpy( key_path, L"\\Registry\\Machine\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Exes\\" );
                wcscat( key_path, exe_name );
                RtlInitUnicodeString( &ustr, key_path );
                InitializeObjectAttributes( &attr, &ustr, OBJ_CASE_INSENSITIVE, 0, NULL );
                if (!NtOpenKey( &hkey, KEY_READ, &attr ))
                {
                    if (!pkg_dir[0]) nt_reg_query_sz( hkey, L"PackagePath", pkg_dir, ARRAY_SIZE(pkg_dir) );
                    if (!full_name[0])
                        nt_reg_query_sz( hkey, L"PackageFullName", full_name, ARRAY_SIZE(full_name) );
                    NtClose( hkey );
                }
            }
            /* unregistered images: the prefix-wide AppModel\Identity seed */
            if (!full_name[0])
            {
                static const WCHAR identity_rel[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Identity";
                static const WCHAR identity_machine[] = L"\\Registry\\Machine\\Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Identity";
                HANDLE h = reg_open_path( hkcu, identity_rel );

                if (h)
                {
                    nt_reg_query_sz( h, L"PackageFullName", full_name, ARRAY_SIZE(full_name) );
                    NtClose( h );
                }
                if (!full_name[0] && (h = reg_open_path( 0, identity_machine )))
                {
                    nt_reg_query_sz( h, L"PackageFullName", full_name, ARRAY_SIZE(full_name) );
                    NtClose( h );
                }
            }
        }

        if (pkg_dir[0])
            pkg_path_append_dir( &buf, &cap, &len, pkg_dir );

        /* the registered dependency graph first: exact MinVersion-resolved frameworks */
        if (full_name[0])
            pkg_graph_walk( hkcu, full_name, &buf, &cap, &len );

        if (pkg_dir[0])
        {
            WCHAR deps_dir[MAX_PATH], parent_dir[MAX_PATH], parent_pkgs[MAX_PATH], *slash;
            UNICODE_STRING nt_manifest;
            OBJECT_ATTRIBUTES attr;
            IO_STATUS_BLOCK io;
            HANDLE hfile;

            if (wcslen( pkg_dir ) + 14 < ARRAY_SIZE(deps_dir))
            {
                wcscpy( deps_dir, pkg_dir );
                wcscat( deps_dir, L"\\dependencies" );
                pkg_scan_subdirs( deps_dir, NULL, NULL, NULL, &buf, &cap, &len );
            }

            wcscpy( parent_dir, pkg_dir );
            if ((slash = wcsrchr( parent_dir, '\\' ))) *slash = 0;
            else parent_dir[0] = 0;

            parent_pkgs[0] = 0;
            if (parent_dir[0] && wcslen( parent_dir ) + 10 < ARRAY_SIZE(parent_pkgs))
            {
                wcscpy( parent_pkgs, parent_dir );
                wcscat( parent_pkgs, L"\\packages" );
            }

            if (wcslen( pkg_dir ) + 18 < ARRAY_SIZE(manifest_path))
            {
                wcscpy( manifest_path, pkg_dir );
                wcscat( manifest_path, L"\\AppxManifest.xml" );
                if (!RtlDosPathNameToNtPathName_U_WithStatus( manifest_path, &nt_manifest, NULL, NULL ))
                {
                    InitializeObjectAttributes( &attr, &nt_manifest, OBJ_CASE_INSENSITIVE, 0, NULL );
                    if (!NtOpenFile( &hfile, GENERIC_READ | SYNCHRONIZE, &attr, &io,
                                     FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                     FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE ))
                    {
                        FILE_STANDARD_INFORMATION std_info;
                        if (!NtQueryInformationFile( hfile, &io, &std_info, sizeof(std_info), FileStandardInformation ) &&
                            std_info.EndOfFile.QuadPart > 0 && std_info.EndOfFile.QuadPart <= 512 * 1024)
                        {
                            ULONG fsize = (ULONG)std_info.EndOfFile.QuadPart;
                            char *xml = RtlAllocateHeap( GetProcessHeap(), 0, fsize + 1 );
                            if (xml)
                            {
                                if (!NtReadFile( hfile, 0, NULL, NULL, &io, xml, fsize, NULL, NULL ))
                                {
                                    const char *cur = xml;
                                    xml[io.Information] = 0;
                                    while ((cur = strstr( cur, "<PackageDependency" )))
                                    {
                                        const char *end = strchr( cur, '>' );
                                        const char *name_attr;
                                        if (!end) break;
                                        name_attr = strstr( cur, "Name=\"" );
                                        if (name_attr && name_attr < end)
                                        {
                                            const char *q = strchr( name_attr + 6, '"' );
                                            if (q && q < end && q - (name_attr + 6) > 0 && q - (name_attr + 6) < 250)
                                            {
                                                WCHAR dep_w[256], min_ver_w[64];
                                                SIZE_T k, dlen = (SIZE_T)(q - (name_attr + 6));
                                                const char *mv_attr = strstr( cur, "MinVersion=\"" );
                                                struct pkg_dep_best best;

                                                for (k = 0; k < dlen; k++) dep_w[k] = (unsigned char)name_attr[6 + k];
                                                dep_w[dlen] = 0;
                                                min_ver_w[0] = 0;
                                                if (mv_attr && mv_attr < end)
                                                {
                                                    const char *mvq = strchr( mv_attr + 12, '"' );
                                                    if (mvq && mvq < end && mvq - (mv_attr + 12) > 0 &&
                                                        mvq - (mv_attr + 12) < (ptrdiff_t)ARRAY_SIZE(min_ver_w))
                                                    {
                                                        SIZE_T mlen = (SIZE_T)(mvq - (mv_attr + 12));
                                                        for (k = 0; k < mlen; k++) min_ver_w[k] = (unsigned char)mv_attr[12 + k];
                                                        min_ver_w[mlen] = 0;
                                                    }
                                                }
                                                memset( &best, 0, sizeof(best) );
                                                if (parent_dir[0])
                                                    pkg_scan_subdirs( parent_dir, dep_w, min_ver_w, &best, &buf, &cap, &len );
                                                if (parent_pkgs[0])
                                                    pkg_scan_subdirs( parent_pkgs, dep_w, min_ver_w, &best, &buf, &cap, &len );
                                                pkg_scan_subdirs( L"C:\\Program Files\\WindowsApps", dep_w, min_ver_w, &best, &buf, &cap, &len );
                                                if (hkcu)
                                                    pkg_scan_reg_frameworks( hkcu, L"", dep_w, min_ver_w, &best, &buf, &cap, &len );
                                                pkg_scan_reg_frameworks( 0, L"\\Registry\\Machine\\", dep_w, min_ver_w, &best, &buf, &cap, &len );
                                                if (best.found)
                                                    pkg_path_append_dir( &buf, &cap, &len, best.path );
                                            }
                                        }
                                        cur = end + 1;
                                    }
                                }
                                RtlFreeHeap( GetProcessHeap(), 0, xml );
                            }
                        }
                        NtClose( hfile );
                    }
                    RtlFreeUnicodeString( &nt_manifest );
                }
            }
        }

        if (hkcu) NtClose( hkcu );
        cached_pkg_load_path = buf;
    }

    InterlockedExchange( &cached_pkg_load_init, 2 );
    return cached_pkg_load_path;
}


/******************************************************************
 *           get_dll_load_path
 */
static NTSTATUS get_dll_load_path( LPCWSTR module, LPCWSTR dll_dir, ULONG safe_mode, WCHAR **path )
{
    const WCHAR *mod_end = module;
    const WCHAR *pkg_path = get_package_load_path();
    UNICODE_STRING name = RTL_CONSTANT_STRING( L"PATH" ), value;
    WCHAR *p, *ret;
    int len = ARRAY_SIZE(system_path) + 1, path_len = 0;

    if (module)
    {
        mod_end = get_module_path_end( module );
        len += (mod_end - module) + 1;
    }
    if (pkg_path) len += wcslen( pkg_path ) + 1;

    value.Length = 0;
    value.MaximumLength = 0;
    value.Buffer = NULL;
    if (RtlQueryEnvironmentVariable_U( NULL, &name, &value ) == STATUS_BUFFER_TOO_SMALL)
        path_len = value.Length;

    if (dll_dir) len += wcslen( dll_dir ) + 1;
    else len += 2;  /* current directory */
    if (!(p = ret = RtlAllocateHeap( GetProcessHeap(), 0, path_len + len * sizeof(WCHAR) )))
        return STATUS_NO_MEMORY;

    p = append_path( p, module, mod_end - module );
    if (dll_dir) p = append_path( p, dll_dir, -1 );
    else if (!safe_mode) p = append_path( p, L".", -1 );
    if (pkg_path) p = append_path( p, pkg_path, -1 );
    p = append_path( p, system_path, -1 );
    if (!dll_dir && safe_mode) p = append_path( p, L".", -1 );

    value.Buffer = p;
    value.MaximumLength = path_len;

    while (RtlQueryEnvironmentVariable_U( NULL, &name, &value ) == STATUS_BUFFER_TOO_SMALL)
    {
        WCHAR *new_ptr;

        /* grow the buffer and retry */
        path_len = value.Length;
        if (!(new_ptr = RtlReAllocateHeap( GetProcessHeap(), 0, ret, path_len + len * sizeof(WCHAR) )))
        {
            RtlFreeHeap( GetProcessHeap(), 0, ret );
            return STATUS_NO_MEMORY;
        }
        value.Buffer = new_ptr + (value.Buffer - ret);
        value.MaximumLength = path_len;
        ret = new_ptr;
    }
    value.Buffer[value.Length / sizeof(WCHAR)] = 0;
    *path = ret;
    return STATUS_SUCCESS;
}


/******************************************************************
 *		get_dll_load_path_search_flags
 */
static NTSTATUS get_dll_load_path_search_flags( LPCWSTR module, DWORD flags, WCHAR **path )
{
    const WCHAR *image = NULL, *mod_end, *image_end, *pkg_path = NULL;
    struct dll_dir_entry *dir;
    WCHAR *p, *ret;
    int len = 1;

    if (flags & LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)
        flags |= (LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
                  LOAD_LIBRARY_SEARCH_USER_DIRS |
                  LOAD_LIBRARY_SEARCH_SYSTEM32);

    if (flags & LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR)
    {
        DWORD type = RtlDetermineDosPathNameType_U( module );
        if (type != RtlPathTypeDriveAbsolute && type != RtlPathTypeRooted && type != RtlPathTypeLocalDevice && type != RtlPathTypeUncAbsolute)
            return STATUS_INVALID_PARAMETER;
        mod_end = get_module_path_end( module );
        len += (mod_end - module) + 1;
    }
    else module = NULL;

    if (flags & LOAD_LIBRARY_SEARCH_APPLICATION_DIR)
    {
        image = NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer;
        image_end = get_module_path_end( image );
        len += (image_end - image) + 1;
        if ((pkg_path = get_package_load_path()))
            len += wcslen( pkg_path ) + 1;
    }

    if (flags & LOAD_LIBRARY_SEARCH_USER_DIRS)
    {
        LIST_FOR_EACH_ENTRY( dir, &dll_dir_list, struct dll_dir_entry, entry )
            len += wcslen( dir->dir + 4 /* \??\ */ ) + 1;
        if (dll_directory.Length) len += dll_directory.Length / sizeof(WCHAR) + 1;
    }

    if (flags & LOAD_LIBRARY_SEARCH_SYSTEM32) len += wcslen( system_dir );

    if ((p = ret = RtlAllocateHeap( GetProcessHeap(), 0, len * sizeof(WCHAR) )))
    {
        if (module) p = append_path( p, module, mod_end - module );
        if (image) p = append_path( p, image, image_end - image );
        if (pkg_path) p = append_path( p, pkg_path, -1 );
        if (flags & LOAD_LIBRARY_SEARCH_USER_DIRS)
        {
            LIST_FOR_EACH_ENTRY( dir, &dll_dir_list, struct dll_dir_entry, entry )
                p = append_path( p, dir->dir + 4 /* \??\ */, -1 );
            p = append_path( p, dll_directory.Buffer, dll_directory.Length / sizeof(WCHAR) );
        }
        if (flags & LOAD_LIBRARY_SEARCH_SYSTEM32) wcscpy( p, system_dir );
        else
        {
            if (p > ret) p--;
            *p = 0;
        }
    }
    *path = ret;
    return STATUS_SUCCESS;
}


/***********************************************************************
 *	open_dll_file
 *
 * Open a file for a new dll. Helper for find_dll_file.
 */
static NTSTATUS open_dll_file( UNICODE_STRING *nt_name, WINE_MODREF **pwm, HANDLE *mapping,
                               SECTION_IMAGE_INFORMATION *image_info, struct file_id *id )
{
    FILE_BASIC_INFORMATION info;
    OBJECT_ATTRIBUTES attr;
    IO_STATUS_BLOCK io;
    LARGE_INTEGER size;
    FILE_OBJECTID_BUFFER fid;
    NTSTATUS status;
    HANDLE handle;

    if ((*pwm = find_fullname_module( nt_name ))) return STATUS_SUCCESS;

    InitializeObjectAttributes( &attr, nt_name, OBJ_CASE_INSENSITIVE, 0, NULL );
    if ((status = NtOpenFile( &handle, GENERIC_READ | SYNCHRONIZE, &attr, &io,
                              FILE_SHARE_READ | FILE_SHARE_DELETE,
                              FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE )))
    {
        if (status != STATUS_OBJECT_PATH_NOT_FOUND &&
            status != STATUS_OBJECT_NAME_NOT_FOUND &&
            !NtQueryAttributesFile( &attr, &info ))
        {
            /* if the file exists but failed to open, report the error */
            return status;
        }
        /* otherwise continue searching */
        return STATUS_DLL_NOT_FOUND;
    }

    if (!NtFsControlFile( handle, 0, NULL, NULL, &io, FSCTL_GET_OBJECT_ID, NULL, 0, &fid, sizeof(fid) )
        && io.Information >= sizeof(fid))
    {
        memcpy( id->ObjectId, fid.ObjectId, sizeof(id->ObjectId) );
        memcpy( id->BirthVolumeId, fid.BirthVolumeId, sizeof(id->BirthVolumeId) );
        if ((*pwm = find_fileid_module( id )))
        {
            TRACE( "%s is the same file as existing module %p %s\n", debugstr_w( nt_name->Buffer ),
                   (*pwm)->ldr.DllBase, debugstr_w( (*pwm)->ldr.FullDllName.Buffer ));
            NtClose( handle );
            return STATUS_SUCCESS;
        }
    }

    size.QuadPart = 0;
    status = NtCreateSection( mapping, STANDARD_RIGHTS_REQUIRED | SECTION_QUERY |
                              SECTION_MAP_READ | SECTION_MAP_EXECUTE,
                              NULL, &size, PAGE_EXECUTE_READ, SEC_IMAGE, handle );
    if (!status)
    {
        NtQuerySection( *mapping, SectionImageInformation, image_info, sizeof(*image_info), NULL );
        if (!is_valid_binary( handle, image_info ))
        {
            TRACE( "%s is for arch %x, continuing search\n", debugstr_us(nt_name), image_info->Machine );
            status = STATUS_NOT_SUPPORTED;
            NtClose( *mapping );
            *mapping = NULL;
        }
    }
    NtClose( handle );
    return status;
}


/***********************************************************************
 *	open_known_dll
 *
 * Open a dll from the KnownDlls NT directory.
 */
static NTSTATUS open_known_dll( const WCHAR *libname, UNICODE_STRING *nt_name, WINE_MODREF **pwm,
                                HANDLE *mapping, SECTION_IMAGE_INFORMATION *image_info, struct file_id *id )
{
    NTSTATUS status;
    UNICODE_STRING str;
    OBJECT_ATTRIBUTES attr;

    if (!known_dlls_ntdir) return STATUS_DLL_NOT_FOUND;
    RtlInitUnicodeString( &str, libname );
    InitializeObjectAttributes( &attr, &str, OBJ_CASE_INSENSITIVE, known_dlls_ntdir, NULL );
    if ((status = NtOpenSection( mapping, MAXIMUM_ALLOWED, &attr ))) return status;
    build_sysdir_nt_name( libname, nt_name );
    if ((*pwm = find_fullname_module( nt_name )))
    {
        NtClose( *mapping );
        return STATUS_SUCCESS;
    }
    NtQuerySection( *mapping, SectionImageInformation, image_info, sizeof(*image_info), NULL );
    memset( id, 0, sizeof(*id) );
    TRACE( "loaded %s from known dlls\n", debugstr_us(nt_name) );
    return STATUS_SUCCESS;
}


/******************************************************************************
 *	find_existing_module
 *
 * Find an existing module that is the same mapping as the new module.
 */
static WINE_MODREF *find_existing_module( HMODULE module )
{
    WINE_MODREF *wm;
    LIST_ENTRY *mark, *entry;
    LDR_DATA_TABLE_ENTRY *mod;
    IMAGE_NT_HEADERS *nt = RtlImageNtHeader( module );

    if ((wm = get_modref( module ))) return wm;

    mark = &NtCurrentTeb()->Peb->LdrData->InMemoryOrderModuleList;
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        mod = CONTAINING_RECORD( entry, LDR_DATA_TABLE_ENTRY, InMemoryOrderLinks );
        if (mod->TimeDateStamp != nt->FileHeader.TimeDateStamp) continue;
        wm = CONTAINING_RECORD( mod, WINE_MODREF, ldr );
        if (wm->CheckSum != nt->OptionalHeader.CheckSum) continue;
        if (NtAreMappedFilesTheSame( mod->DllBase, module ) != STATUS_SUCCESS) continue;
        return CONTAINING_RECORD( mod, WINE_MODREF, ldr );
    }
    return NULL;
}


/******************************************************************************
 *	load_native_dll  (internal)
 */
static NTSTATUS load_native_dll( LPCWSTR load_path, const UNICODE_STRING *nt_name, HANDLE mapping,
                                 const SECTION_IMAGE_INFORMATION *image_info, const struct file_id *id,
                                 DWORD flags, BOOL system, BOOL redirected, WINE_MODREF** pwm )
{
    void *module = NULL;
    SIZE_T len = 0;
    NTSTATUS status = NtMapViewOfSection( mapping, NtCurrentProcess(), &module, 0, 0, NULL, &len,
                                          ViewShare, 0, PAGE_EXECUTE_READ );

    if (!NT_SUCCESS(status)) return status;

    if ((*pwm = find_existing_module( module )))  /* already loaded */
    {
        if ((*pwm)->ldr.LoadCount != -1) (*pwm)->ldr.LoadCount++;
        TRACE( "found %s for %s at %p, count=%d\n",
               debugstr_us(&(*pwm)->ldr.FullDllName), debugstr_us(nt_name),
               (*pwm)->ldr.DllBase, (*pwm)->ldr.LoadCount);
        if (module != (*pwm)->ldr.DllBase) NtUnmapViewOfSection( NtCurrentProcess(), module );
        return STATUS_SUCCESS;
    }
#ifdef _WIN64
    if (status == STATUS_IMAGE_MACHINE_TYPE_MISMATCH && !convert_to_pe64( module, image_info ))
        status = STATUS_INVALID_IMAGE_FORMAT;
#endif
    if (NT_SUCCESS(status)) status = build_module( load_path, nt_name, &module, image_info, id,
                                                   flags, system, redirected, pwm );
    if (status && module) NtUnmapViewOfSection( NtCurrentProcess(), module );
    return status;
}


/***********************************************************************
 *           load_so_dll
 */
static NTSTATUS load_so_dll( LPCWSTR load_path, const UNICODE_STRING *nt_name,
                             DWORD flags, WINE_MODREF **pwm )
{
    void *module;
    NTSTATUS status;
    WINE_MODREF *wm;
    struct load_so_dll_params params = { *nt_name, &module };

    TRACE( "trying %s as so lib\n", debugstr_us(nt_name) );
    if ((status = WINE_UNIX_CALL( unix_load_so_dll, &params )))
    {
        WARN( "failed to load .so lib %s\n", debugstr_us(nt_name) );
        if (status == STATUS_INVALID_IMAGE_FORMAT) status = STATUS_INVALID_IMAGE_NOT_MZ;
        return status;
    }

    if ((wm = get_modref( module )))  /* already loaded */
    {
        TRACE( "Found %s at %p for builtin %s\n",
               debugstr_w(wm->ldr.FullDllName.Buffer), wm->ldr.DllBase, debugstr_us(nt_name) );
        if (wm->ldr.LoadCount != -1) wm->ldr.LoadCount++;
    }
    else
    {
        SECTION_IMAGE_INFORMATION image_info = { 0 };

        if ((status = build_module( load_path, &params.nt_name, &module, &image_info, NULL, flags,
                                    FALSE, FALSE, &wm )))
        {
            if (module) NtUnmapViewOfSection( NtCurrentProcess(), module );
            return status;
        }
    }
    *pwm = wm;
    return STATUS_SUCCESS;
}


/*************************************************************************
 *		build_main_module
 *
 * Build the module data for the main image.
 */
static WINE_MODREF *build_main_module(void)
{
    SECTION_IMAGE_INFORMATION info;
    UNICODE_STRING nt_name;
    WINE_MODREF *wm;
    NTSTATUS status;
    RTL_USER_PROCESS_PARAMETERS *params = NtCurrentTeb()->Peb->ProcessParameters;
    void *module = NtCurrentTeb()->Peb->ImageBaseAddress;

    NtQueryInformationProcess( GetCurrentProcess(), ProcessImageInformation, &info, sizeof(info), NULL );
    if (info.ImageCharacteristics & IMAGE_FILE_DLL)
    {
        MESSAGE( "wine: %s is a dll, not an executable\n", debugstr_us(&params->ImagePathName) );
        NtTerminateProcess( GetCurrentProcess(), STATUS_INVALID_IMAGE_FORMAT );
    }
#ifdef _WIN64
    if (!convert_to_pe64( module, &info ))
    {
        status = STATUS_INVALID_IMAGE_FORMAT;
        goto failed;
    }
#endif
    status = RtlDosPathNameToNtPathName_U_WithStatus( params->ImagePathName.Buffer, &nt_name, NULL, NULL );
    if (status) goto failed;
    status = build_module( NULL, &nt_name, &module, &info, NULL, LDR_DONT_RESOLVE_REFS, FALSE,
                           FALSE, &wm );
    if (status) goto failed;
    RtlFreeUnicodeString( &nt_name );
    wm->ldr.LoadCount = -1;
    return wm;
failed:
    MESSAGE( "wine: failed to create main module for %s, status %lx\n",
             debugstr_us(&params->ImagePathName), status );
    NtTerminateProcess( GetCurrentProcess(), status );
    return NULL;  /* unreached */
}


/***********************************************************************
 *	build_dlldata_path
 *
 * Helper for find_actctx_dll.
 */
static NTSTATUS build_dlldata_path( LPCWSTR libname, ACTCTX_SECTION_KEYED_DATA *data, LPWSTR *fullname )
{
    ACTIVATION_CONTEXT_DATA_DLL_REDIRECTION *dlldata = data->lpData;
    ACTIVATION_CONTEXT_DATA_DLL_REDIRECTION_PATH_SEGMENT *path;
    char *base = data->lpSectionBase;
    SIZE_T total = dlldata->TotalPathLength + (wcslen(libname) + 1) * sizeof(WCHAR);
    WCHAR *p, *buffer;
    NTSTATUS status = STATUS_SUCCESS;
    ULONG i;

    if (!(p = buffer = RtlAllocateHeap( GetProcessHeap(), 0, total ))) return STATUS_NO_MEMORY;
    path = (ACTIVATION_CONTEXT_DATA_DLL_REDIRECTION_PATH_SEGMENT *)(dlldata + 1);
    for (i = 0; i < dlldata->PathSegmentCount; i++)
    {
        memcpy( p, base + path[i].Offset, path[i].Length );
        p += path[i].Length / sizeof(WCHAR);
    }
    if (p == buffer || p[-1] == '\\') wcscpy( p, libname );
    else *p = 0;

    if (dlldata->Flags & ACTIVATION_CONTEXT_DATA_DLL_REDIRECTION_PATH_EXPAND)
    {
        RtlExpandEnvironmentStrings( NULL, buffer, wcslen(buffer), NULL, 0, &total );
        if ((*fullname = RtlAllocateHeap( GetProcessHeap(), 0, total * sizeof(WCHAR) )))
            RtlExpandEnvironmentStrings( NULL, buffer, wcslen(buffer), *fullname, total, NULL );
        else
            status = STATUS_NO_MEMORY;

        RtlFreeHeap( GetProcessHeap(), 0, buffer );
    }
    else *fullname = buffer;

    return status;
}


/***********************************************************************
 *	find_actctx_dll
 *
 * Find the full path (if any) of the dll from the activation context.
 */
static NTSTATUS find_actctx_dll( LPCWSTR libname, LPWSTR *fullname )
{
    static const WCHAR winsxsW[] = {'\\','w','i','n','s','x','s','\\'};

    ACTIVATION_CONTEXT_ASSEMBLY_DETAILED_INFORMATION *info = NULL;
    ACTCTX_SECTION_KEYED_DATA data;
    ACTIVATION_CONTEXT_DATA_DLL_REDIRECTION *dlldata;
    UNICODE_STRING nameW;
    NTSTATUS status;
    SIZE_T needed, size = 1024;
    WCHAR *p;

    RtlInitUnicodeString( &nameW, libname );
    data.cbSize = sizeof(data);
    status = RtlFindActivationContextSectionString( FIND_ACTCTX_SECTION_KEY_RETURN_HACTCTX, NULL,
                                                    ACTIVATION_CONTEXT_SECTION_DLL_REDIRECTION,
                                                    &nameW, &data );
    if (status != STATUS_SUCCESS) return status;

    if (data.ulLength < sizeof(*dlldata))
    {
        status = STATUS_SXS_KEY_NOT_FOUND;
        goto done;
    }
    dlldata = data.lpData;
    if (!(dlldata->Flags & ACTIVATION_CONTEXT_DATA_DLL_REDIRECTION_PATH_OMITS_ASSEMBLY_ROOT))
    {
        status = build_dlldata_path( libname, &data, fullname );
        goto done;
    }

    for (;;)
    {
        if (!(info = RtlAllocateHeap( GetProcessHeap(), 0, size )))
        {
            status = STATUS_NO_MEMORY;
            goto done;
        }
        status = RtlQueryInformationActivationContext( 0, data.hActCtx, &data.ulAssemblyRosterIndex,
                                                       AssemblyDetailedInformationInActivationContext,
                                                       info, size, &needed );
        if (status == STATUS_SUCCESS) break;
        if (status != STATUS_BUFFER_TOO_SMALL) goto done;
        RtlFreeHeap( GetProcessHeap(), 0, info );
        size = needed;
        /* restart with larger buffer */
    }

    if (!info->lpAssemblyManifestPath)
    {
        status = STATUS_SXS_KEY_NOT_FOUND;
        goto done;
    }

    if ((p = wcsrchr( info->lpAssemblyManifestPath, '\\' )))
    {
        DWORD len, dirlen = info->ulAssemblyDirectoryNameLength / sizeof(WCHAR);
        p++;
        len = wcslen( p );
        if (!dirlen || len <= dirlen ||
            RtlCompareUnicodeStrings( p, dirlen, info->lpAssemblyDirectoryName, dirlen, TRUE ) ||
            wcsicmp( p + dirlen, L".manifest" ))
        {
            /* manifest name does not match directory name, so it's not a global
             * windows/winsxs manifest; use the manifest directory name instead */
            dirlen = p - info->lpAssemblyManifestPath;
            needed = (dirlen + 1) * sizeof(WCHAR) + nameW.Length;
            if (!(*fullname = p = RtlAllocateHeap( GetProcessHeap(), 0, needed )))
            {
                status = STATUS_NO_MEMORY;
                goto done;
            }
            memcpy( p, info->lpAssemblyManifestPath, dirlen * sizeof(WCHAR) );
            p += dirlen;
            wcscpy( p, libname );
            goto done;
        }
    }

    if (!info->lpAssemblyDirectoryName)
    {
        status = STATUS_SXS_KEY_NOT_FOUND;
        goto done;
    }

    needed = (wcslen(windows_dir) * sizeof(WCHAR) +
              sizeof(winsxsW) + info->ulAssemblyDirectoryNameLength + nameW.Length + 2*sizeof(WCHAR));

    if (!(*fullname = p = RtlAllocateHeap( GetProcessHeap(), 0, needed )))
    {
        status = STATUS_NO_MEMORY;
        goto done;
    }
    wcscpy( p, windows_dir );
    p += wcslen(p);
    memcpy( p, winsxsW, sizeof(winsxsW) );
    p += ARRAY_SIZE( winsxsW );
    memcpy( p, info->lpAssemblyDirectoryName, info->ulAssemblyDirectoryNameLength );
    p += info->ulAssemblyDirectoryNameLength / sizeof(WCHAR);
    *p++ = '\\';
    wcscpy( p, libname );
done:
    RtlFreeHeap( GetProcessHeap(), 0, info );
    RtlReleaseActivationContext( data.hActCtx );
    return status;
}



/******************************************************************************
 *	find_apiset_dll
 */
static NTSTATUS find_apiset_dll( const WCHAR *name, WCHAR **fullname )
{
    const API_SET_NAMESPACE *map = NtCurrentTeb()->Peb->ApiSetMap;
    const API_SET_NAMESPACE_ENTRY *entry;
    UNICODE_STRING str;
    ULONG len;

    if (get_apiset_entry( map, name, wcslen(name), &entry )) return STATUS_APISET_NOT_PRESENT;
    if (get_apiset_target( map, entry, NULL, &str )) return STATUS_DLL_NOT_FOUND;

    len = wcslen( system_dir ) + str.Length / sizeof(WCHAR);
    if (!(*fullname = RtlAllocateHeap( GetProcessHeap(), 0, (len + 1) * sizeof(WCHAR) )))
        return STATUS_NO_MEMORY;
    wcscpy( *fullname, system_dir );
    memcpy( *fullname + wcslen( system_dir ), str.Buffer, str.Length );
    (*fullname)[len] = 0;
    return STATUS_SUCCESS;
}


/***********************************************************************
 *	get_env_var
 */
static NTSTATUS get_env_var( const WCHAR *name, SIZE_T extra, UNICODE_STRING *ret )
{
    NTSTATUS status;
    SIZE_T len, size = 1024 + extra;

    for (;;)
    {
        ret->Buffer = RtlAllocateHeap( GetProcessHeap(), 0, size * sizeof(WCHAR) );
        status = RtlQueryEnvironmentVariable( NULL, name, wcslen(name),
                                              ret->Buffer, size - extra - 1, &len );
        if (!status)
        {
            ret->Buffer[len] = 0;
            ret->Length = len * sizeof(WCHAR);
            ret->MaximumLength = size * sizeof(WCHAR);
            return status;
        }
        RtlFreeHeap( GetProcessHeap(), 0, ret->Buffer );
        if (status != STATUS_BUFFER_TOO_SMALL)
        {
            ret->Buffer = NULL;
            return status;
        }
        size = len + 1 + extra;
    }
}


/***********************************************************************
 *	find_builtin_without_file
 *
 * Find a builtin dll when the corresponding file cannot be found in the prefix.
 * This is used during prefix bootstrap.
 */
static NTSTATUS find_builtin_without_file( const WCHAR *name, UNICODE_STRING *new_name,
                                           WINE_MODREF **pwm, HANDLE *mapping,
                                           SECTION_IMAGE_INFORMATION *image_info, struct file_id *id )
{
    const WCHAR *ext;
    WCHAR dllpath[32];
    DWORD i, len;
    NTSTATUS status = STATUS_DLL_NOT_FOUND;
    BOOL found_image = FALSE;

    if (contains_path( name )) return status;

    if (!is_prefix_bootstrap)
    {
        /* 16-bit files can't be loaded from the prefix */
        if (!name[1] || wcscmp( name + wcslen(name) - 2, L"16" )) return status;
    }

    if (!get_env_var( L"WINEBUILDDIR", 20 + 2 * wcslen(name) + wcslen(pe_dir), new_name ))
    {
        len = new_name->Length;
        RtlAppendUnicodeToString( new_name, L"\\dlls\\" );
        RtlAppendUnicodeToString( new_name, name );
        if ((ext = wcsrchr( name, '.' )) && !wcscmp( ext, L".dll" )) new_name->Length -= 4 * sizeof(WCHAR);
        RtlAppendUnicodeToString( new_name, pe_dir );
        RtlAppendUnicodeToString( new_name, L"\\" );
        RtlAppendUnicodeToString( new_name, name );
        status = open_dll_file( new_name, pwm, mapping, image_info, id );
        if (status != STATUS_DLL_NOT_FOUND) goto done;

        new_name->Length = len;
        RtlAppendUnicodeToString( new_name, L"\\programs\\" );
        RtlAppendUnicodeToString( new_name, name );
        RtlAppendUnicodeToString( new_name, pe_dir );
        RtlAppendUnicodeToString( new_name, L"\\" );
        RtlAppendUnicodeToString( new_name, name );
        status = open_dll_file( new_name, pwm, mapping, image_info, id );
        if (status != STATUS_DLL_NOT_FOUND) goto done;
        RtlFreeUnicodeString( new_name );
    }

    for (i = 0; ; i++)
    {
        swprintf( dllpath, ARRAY_SIZE(dllpath), L"WINEDLLDIR%u", i );
        if (get_env_var( dllpath, wcslen(pe_dir) + wcslen(name) + 1, new_name )) break;
        len = new_name->Length;
        RtlAppendUnicodeToString( new_name, pe_dir );
        RtlAppendUnicodeToString( new_name, L"\\" );
        RtlAppendUnicodeToString( new_name, name );
        status = open_dll_file( new_name, pwm, mapping, image_info, id );
        if (status != STATUS_DLL_NOT_FOUND) goto done;
        new_name->Length = len;
        RtlAppendUnicodeToString( new_name, L"\\" );
        RtlAppendUnicodeToString( new_name, name );
        status = open_dll_file( new_name, pwm, mapping, image_info, id );
        if (status == STATUS_NOT_SUPPORTED) found_image = TRUE;
        else if (status != STATUS_DLL_NOT_FOUND) goto done;
        RtlFreeUnicodeString( new_name );
    }
    if (found_image) status = STATUS_NOT_SUPPORTED;

done:
    RtlFreeUnicodeString( new_name );
    if (!status) build_sysdir_nt_name( name, new_name );
    return status;
}


#define DLL_INDEX_MAX_DIRS 64

struct dll_indexed_dir
{
    WCHAR *path;
    ULONG  len;
    BOOL   indexed;
};

struct dll_index_entry
{
    ULONG     hash;
    USHORT    len;
    ULONGLONG dir_mask;
    WCHAR    *name;
};

static RTL_SRWLOCK dll_dir_index_lock = RTL_SRWLOCK_INIT;
static struct dll_indexed_dir dll_indexed_dirs[DLL_INDEX_MAX_DIRS];
static ULONG dll_indexed_dir_count;
static struct dll_index_entry *dll_index_table;
static ULONG dll_index_cap;
static ULONG dll_index_count;
static BOOL winepath_env_checked;
static UNICODE_STRING winepath_env;

/* Keep indexed directory names in large arena blocks instead of one heap
 * allocation per file; directories like system32 can hold thousands of files. */
#define DLL_NAME_BLOCK_WCHARS 16384
struct dll_name_block
{
    struct dll_name_block *next;
    ULONG used;
    WCHAR data[DLL_NAME_BLOCK_WCHARS];
};
static struct dll_name_block *dll_name_blocks;

/* Must be called with dll_dir_index_lock held exclusively */
static WCHAR *dll_name_alloc( ULONG nlen )
{
    struct dll_name_block *block = dll_name_blocks;
    ULONG need = nlen + 1;

    if (!block || block->used + need > DLL_NAME_BLOCK_WCHARS)
    {
        block = RtlAllocateHeap( GetProcessHeap(), 0, sizeof(*block) );
        if (!block) return NULL;
        block->next = dll_name_blocks;
        block->used = 0;
        dll_name_blocks = block;
    }
    block->used += need;
    return block->data + block->used - need;
}

static inline WCHAR dll_tolower( WCHAR c )
{
    if (c >= 'A' && c <= 'Z') return c + ('a' - 'A');
    if (c < 128) return c;
    return RtlDowncaseUnicodeChar( c );
}

static ULONG dll_name_hash( const WCHAR *name, ULONG len )
{
    ULONG h = 2166136261u, i = 0;

#if defined(__x86_64__) && !defined(__arm64ec__)
    if (len >= 8)
    {
        const __m128i zero = _mm_setzero_si128();
        const __m128i limit = _mm_set1_epi16( 127 );
        const __m128i upper_a = _mm_set1_epi16( 'A' - 1 );
        const __m128i upper_z = _mm_set1_epi16( 'Z' + 1 );
        const __m128i fold_bit = _mm_set1_epi16( 0x20 );

        while (i + 8 <= len)
        {
            const __m128i v = _mm_loadu_si128( (const __m128i *)(name + i) );
            const __m128i nonascii = _mm_subs_epu16( v, limit );
            __m128i upper, folded;
            unsigned short chars[8];
            unsigned int k;

            if (_mm_movemask_epi8( _mm_cmpeq_epi16( nonascii, zero ) ) != 0xffff) break;
            upper = _mm_and_si128( _mm_cmpgt_epi16( v, upper_a ),
                                   _mm_cmpgt_epi16( upper_z, v ) );
            folded = _mm_or_si128( v, _mm_and_si128( upper, fold_bit ) );
            _mm_storeu_si128( (__m128i *)chars, folded );
            for (k = 0; k < 8; k++)
                h = (h ^ (ULONG)chars[k]) * 16777619u;
            i += 8;
        }
    }
#endif
    for (; i < len; i++)
        h = (h ^ (ULONG)dll_tolower( name[i] )) * 16777619u;
    return h ? h : 1;
}

static BOOL dll_name_eq_lower( const WCHAR *a, const WCHAR *b_lower, ULONG len )
{
    ULONG i = 0;

#if defined(__x86_64__) && !defined(__arm64ec__)
    if (len >= 8)
    {
        const __m128i zero = _mm_setzero_si128();
        const __m128i limit = _mm_set1_epi16( 127 );
        const __m128i upper_a = _mm_set1_epi16( 'A' - 1 );
        const __m128i upper_z = _mm_set1_epi16( 'Z' + 1 );
        const __m128i fold_bit = _mm_set1_epi16( 0x20 );

        while (i + 8 <= len)
        {
            const __m128i va = _mm_loadu_si128( (const __m128i *)(a + i) );
            const __m128i vb = _mm_loadu_si128( (const __m128i *)(b_lower + i) );
            const __m128i nonascii = _mm_or_si128( _mm_subs_epu16( va, limit ),
                                                   _mm_subs_epu16( vb, limit ) );
            __m128i upper, fa;

            if (_mm_movemask_epi8( _mm_cmpeq_epi16( nonascii, zero ) ) != 0xffff) break;
            upper = _mm_and_si128( _mm_cmpgt_epi16( va, upper_a ),
                                   _mm_cmpgt_epi16( upper_z, va ) );
            fa = _mm_or_si128( va, _mm_and_si128( upper, fold_bit ) );
            if (_mm_movemask_epi8( _mm_cmpeq_epi16( fa, vb ) ) != 0xffff) return FALSE;
            i += 8;
        }
    }
#endif
    for (; i < len; i++)
        if (dll_tolower( a[i] ) != b_lower[i]) return FALSE;
    return TRUE;
}

static BOOL is_path_in_list( const WCHAR *dir, ULONG len, const WCHAR *list )
{
    const WCHAR *p = list;

    if (!list) return FALSE;
    while (*p)
    {
        const WCHAR *end = p;
        ULONG plen;

        while (*end && *end != ';') end++;
        plen = end - p;
        while (plen > 3 && (p[plen - 1] == '\\' || p[plen - 1] == '/')) plen--;
        if (plen == len && !wcsnicmp( dir, p, len )) return TRUE;
        p = (*end == ';') ? end + 1 : end;
    }
    return FALSE;
}

static BOOL dir_contains_pkg_marker( const WCHAR *dir, ULONG len )
{
    static const WCHAR m1[] = L"\\windowsapps";
    static const WCHAR m2[] = L"\\dependencies";
    ULONG i;

    for (i = 0; i < len; i++)
    {
        if (dir[i] != '\\' && dir[i] != '/') continue;
        if (i + ARRAY_SIZE(m1) - 1 <= len && !wcsnicmp( dir + i + 1, m1 + 1, ARRAY_SIZE(m1) - 2 ))
        {
            ULONG end = i + ARRAY_SIZE(m1) - 1;
            if (end == len || dir[end] == '\\' || dir[end] == '/') return TRUE;
        }
        if (i + ARRAY_SIZE(m2) - 1 <= len && !wcsnicmp( dir + i + 1, m2 + 1, ARRAY_SIZE(m2) - 2 ))
        {
            ULONG end = i + ARRAY_SIZE(m2) - 1;
            if (end == len || dir[end] == '\\' || dir[end] == '/') return TRUE;
        }
    }
    return FALSE;
}

/* Must be called with dll_dir_index_lock held exclusively */
static BOOL is_indexable_dll_dir( const WCHAR *dir, ULONG len )
{
    if (is_prefix_bootstrap || len < 3) return FALSE;
    if (dir[1] != ':' || (dir[2] != '\\' && dir[2] != '/')) return FALSE;

    if (len >= 10 && !wcsnicmp( dir, L"C:\\windows", 10 ) &&
        (len == 10 || dir[10] == '\\' || dir[10] == '/'))
        return TRUE;

    if (system_dll_path.Buffer && is_path_in_list( dir, len, system_dll_path.Buffer ))
        return TRUE;

    if (!winepath_env_checked)
    {
        winepath_env_checked = TRUE;
        get_env_var( L"WINEPATH", 0, &winepath_env );
    }
    if (winepath_env.Buffer && is_path_in_list( dir, len, winepath_env.Buffer ))
        return TRUE;

    return dir_contains_pkg_marker( dir, len );
}

/* Must be called with dll_dir_index_lock held exclusively */
static void dll_index_rehash( ULONG new_cap )
{
    struct dll_index_entry *new_table;
    ULONG i, mask = new_cap - 1;

    new_table = RtlAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY,
                                 new_cap * sizeof(*new_table) );
    if (!new_table) return;

    for (i = 0; i < dll_index_cap; i++)
    {
        ULONG idx;
        if (!dll_index_table[i].hash) continue;
        idx = dll_index_table[i].hash & mask;
        while (new_table[idx].hash) idx = (idx + 1) & mask;
        new_table[idx] = dll_index_table[i];
    }

    RtlFreeHeap( GetProcessHeap(), 0, dll_index_table );
    dll_index_table = new_table;
    dll_index_cap = new_cap;
}

/* Must be called with dll_dir_index_lock held exclusively */
static void dll_index_insert( const WCHAR *name, ULONG nlen, ULONGLONG bit )
{
    ULONG hash, mask, idx, i;
    WCHAR *copy;

    if (!dll_index_table)
        dll_index_rehash( 4096 );
    else if ((dll_index_count + 1) * 10 >= dll_index_cap * 7)
        dll_index_rehash( dll_index_cap * 2 );

    if (!dll_index_table) return;

    hash = dll_name_hash( name, nlen );
    mask = dll_index_cap - 1;
    idx = hash & mask;

    while (dll_index_table[idx].hash)
    {
        if (dll_index_table[idx].hash == hash &&
            dll_index_table[idx].len == nlen &&
            dll_name_eq_lower( name, dll_index_table[idx].name, nlen ))
        {
            dll_index_table[idx].dir_mask |= bit;
            return;
        }
        idx = (idx + 1) & mask;
    }

    copy = dll_name_alloc( nlen );
    if (!copy) return;
#if defined(__x86_64__) && !defined(__arm64ec__)
    if (nlen >= 8)
    {
        const __m128i limit = _mm_set1_epi16( 127 );
        const __m128i upper_a = _mm_set1_epi16( 'A' - 1 );
        const __m128i upper_z = _mm_set1_epi16( 'Z' + 1 );
        const __m128i fold_bit = _mm_set1_epi16( 0x20 );
        ULONG j = 0;

        while (j + 8 <= nlen)
        {
            const __m128i v = _mm_loadu_si128( (const __m128i *)(name + j) );
            const __m128i nonascii = _mm_subs_epu16( v, limit );
            __m128i upper, folded;

            if (_mm_movemask_epi8( _mm_cmpeq_epi16( nonascii, _mm_setzero_si128() ) ) != 0xffff) break;
            upper = _mm_and_si128( _mm_cmpgt_epi16( v, upper_a ),
                                   _mm_cmpgt_epi16( upper_z, v ) );
            folded = _mm_or_si128( v, _mm_and_si128( upper, fold_bit ) );
            _mm_storeu_si128( (__m128i *)(copy + j), folded );
            j += 8;
        }
        i = j;
    }
    else i = 0;
#else
    i = 0;
#endif
    for (; i < nlen; i++) copy[i] = dll_tolower( name[i] );
    copy[nlen] = 0;

    dll_index_table[idx].hash = hash;
    dll_index_table[idx].len = (USHORT)nlen;
    dll_index_table[idx].dir_mask = bit;
    dll_index_table[idx].name = copy;
    dll_index_count++;
}

/* Must be called with dll_dir_index_lock held exclusively */
static BOOL dll_index_populate_dir( const WCHAR *dir, ULONG len, ULONG dir_idx )
{
    WCHAR *dir_buf;
    UNICODE_STRING nt_name;
    OBJECT_ATTRIBUTES attr;
    IO_STATUS_BLOCK io;
    HANDLE hdir;
    NTSTATUS status;
    BYTE buf[8192];
    BOOLEAN first = TRUE;
    ULONGLONG bit = 1ULL << dir_idx;

    dir_buf = RtlAllocateHeap( GetProcessHeap(), 0, (len + 1) * sizeof(WCHAR) );
    if (!dir_buf) return FALSE;
    memcpy( dir_buf, dir, len * sizeof(WCHAR) );
    dir_buf[len] = 0;

    status = RtlDosPathNameToNtPathName_U_WithStatus( dir_buf, &nt_name, NULL, NULL );
    RtlFreeHeap( GetProcessHeap(), 0, dir_buf );
    if (status) return FALSE;

    InitializeObjectAttributes( &attr, &nt_name, OBJ_CASE_INSENSITIVE, 0, NULL );
    status = NtOpenFile( &hdir, GENERIC_READ | SYNCHRONIZE, &attr, &io,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT );
    RtlFreeUnicodeString( &nt_name );

    if (status == STATUS_OBJECT_NAME_NOT_FOUND || status == STATUS_OBJECT_PATH_NOT_FOUND)
        return TRUE;
    if (status) return FALSE;

    while (!NtQueryDirectoryFile( hdir, NULL, NULL, NULL, &io, buf, sizeof(buf),
                                  FileNamesInformation, FALSE, NULL, first ))
    {
        FILE_NAMES_INFORMATION *info = (FILE_NAMES_INFORMATION *)buf;
        first = FALSE;
        for (;;)
        {
            ULONG nlen = info->FileNameLength / sizeof(WCHAR);
            if (nlen > 0 && nlen <= 260)
            {
                if (!(nlen == 1 && info->FileName[0] == '.') &&
                    !(nlen == 2 && info->FileName[0] == '.' && info->FileName[1] == '.'))
                    dll_index_insert( info->FileName, nlen, bit );
            }
            if (!info->NextEntryOffset) break;
            info = (FILE_NAMES_INFORMATION *)((BYTE *)info + info->NextEntryOffset);
        }
    }

    NtClose( hdir );
    return TRUE;
}

static int dll_dir_index_find_or_add( const WCHAR *dir, ULONG len, BOOL *newly_indexed )
{
    ULONG i;
    int ret = -1;

    *newly_indexed = FALSE;
    while (len > 3 && (dir[len - 1] == '\\' || dir[len - 1] == '/')) len--;
    if (len < 3) return -1;

    RtlAcquireSRWLockShared( &dll_dir_index_lock );
    for (i = 0; i < dll_indexed_dir_count; i++)
    {
        if (dll_indexed_dirs[i].len == len && !wcsnicmp( dir, dll_indexed_dirs[i].path, len ))
        {
            ret = dll_indexed_dirs[i].indexed ? (int)i : -1;
            RtlReleaseSRWLockShared( &dll_dir_index_lock );
            return ret;
        }
    }
    RtlReleaseSRWLockShared( &dll_dir_index_lock );

    RtlAcquireSRWLockExclusive( &dll_dir_index_lock );
    for (i = 0; i < dll_indexed_dir_count; i++)
    {
        if (dll_indexed_dirs[i].len == len && !wcsnicmp( dir, dll_indexed_dirs[i].path, len ))
        {
            ret = dll_indexed_dirs[i].indexed ? (int)i : -1;
            RtlReleaseSRWLockExclusive( &dll_dir_index_lock );
            return ret;
        }
    }

    if (dll_indexed_dir_count < DLL_INDEX_MAX_DIRS && is_indexable_dll_dir( dir, len ))
    {
        WCHAR *copy = RtlAllocateHeap( GetProcessHeap(), 0, (len + 1) * sizeof(WCHAR) );
        if (copy)
        {
            ULONG idx = dll_indexed_dir_count++;
            memcpy( copy, dir, len * sizeof(WCHAR) );
            copy[len] = 0;
            dll_indexed_dirs[idx].path = copy;
            dll_indexed_dirs[idx].len = len;
            dll_indexed_dirs[idx].indexed = dll_index_populate_dir( dir, len, idx );
            *newly_indexed = TRUE;
            if (dll_indexed_dirs[idx].indexed) ret = (int)idx;
        }
    }
    RtlReleaseSRWLockExclusive( &dll_dir_index_lock );
    return ret;
}

static ULONGLONG dll_dir_index_lookup( const WCHAR *name, ULONG len, ULONG hash )
{
    ULONGLONG mask = 0;
    ULONG cap_mask, idx;

    RtlAcquireSRWLockShared( &dll_dir_index_lock );
    if (dll_index_table && dll_index_cap)
    {
        cap_mask = dll_index_cap - 1;
        idx = hash & cap_mask;
        while (dll_index_table[idx].hash)
        {
            if (dll_index_table[idx].hash == hash &&
                dll_index_table[idx].len == len &&
                dll_name_eq_lower( name, dll_index_table[idx].name, len ))
            {
                mask = dll_index_table[idx].dir_mask;
                break;
            }
            idx = (idx + 1) & cap_mask;
        }
    }
    RtlReleaseSRWLockShared( &dll_dir_index_lock );
    return mask;
}


/***********************************************************************
 *	search_dll_file
 *
 * Search for dll in the specified paths.
 */
static NTSTATUS search_dll_file( LPCWSTR paths, LPCWSTR search, UNICODE_STRING *nt_name,
                                 WINE_MODREF **pwm, HANDLE *mapping, SECTION_IMAGE_INFORMATION *image_info,
                                 struct file_id *id )
{
    WCHAR *name;
    BOOL found_image = FALSE;
    NTSTATUS status = STATUS_DLL_NOT_FOUND;
    ULONG len, search_len = wcslen( search ), search_hash = 0;
    BOOL can_use_index = FALSE, dir_mask_valid = FALSE;
    ULONGLONG dir_mask = 0;

    if (!paths) paths = default_load_path;
    len = wcslen( paths );

    if (len < wcslen( system_dir )) len = wcslen( system_dir );
    len += search_len + 2;

    if (search_len > 0 && search_len <= 260 &&
        search[search_len - 1] != '.' &&
        !wcschr( search, '\\' ) && !wcschr( search, '/' ) && !wcschr( search, '~' ))
    {
        can_use_index = TRUE;
        search_hash = dll_name_hash( search, search_len );
    }

    if (!(name = RtlAllocateHeap( GetProcessHeap(), 0, len * sizeof(WCHAR) )))
        return STATUS_NO_MEMORY;

    while (*paths)
    {
        LPCWSTR ptr = paths;

        while (*ptr && *ptr != ';') ptr++;
        len = ptr - paths;
        if (*ptr == ';') ptr++;

        if (can_use_index && len >= 3)
        {
            BOOL newly_indexed;
            int dir_idx = dll_dir_index_find_or_add( paths, len, &newly_indexed );
            if (newly_indexed) dir_mask_valid = FALSE;
            if (dir_idx >= 0)
            {
                if (!dir_mask_valid)
                {
                    dir_mask = dll_dir_index_lookup( search, search_len, search_hash );
                    dir_mask_valid = TRUE;
                }
                if (!(dir_mask & (1ULL << dir_idx)))
                {
                    paths = ptr;
                    continue;
                }
            }
        }

        memcpy( name, paths, len * sizeof(WCHAR) );
        if (len && name[len - 1] != '\\') name[len++] = '\\';
        wcscpy( name + len, search );

        nt_name->Buffer = NULL;
        if ((status = RtlDosPathNameToNtPathName_U_WithStatus( name, nt_name, NULL, NULL ))) goto done;

        status = open_dll_file( nt_name, pwm, mapping, image_info, id );
        if (status == STATUS_NOT_SUPPORTED) found_image = TRUE;
        else if (status != STATUS_DLL_NOT_FOUND) goto done;
        RtlFreeUnicodeString( nt_name );
        paths = ptr;
    }

    if (found_image) status = STATUS_NOT_SUPPORTED;

done:
    RtlFreeHeap( GetProcessHeap(), 0, name );
    return status;
}

/***********************************************************************
 *	is_builtin_image_header
 *
 * Check the "Wine builtin DLL" signature that winebuild writes right after
 * the DOS header. This is the same test build_module() uses to recognize a
 * builtin image, applied here to a file header read before mapping.
 */
static BOOL is_builtin_image_header( const IMAGE_DOS_HEADER *dos, DWORD size )
{
    static const char builtin_signature[] = "Wine builtin DLL";
    const char *signature = (const char *)(dos + 1);

    if (size < sizeof(*dos) + sizeof(builtin_signature)) return FALSE;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return FALSE;
    if (dos->e_lfanew < (LONG)(sizeof(*dos) + sizeof(builtin_signature))) return FALSE;
    return !memcmp( signature, builtin_signature, sizeof(builtin_signature) );
}


/***********************************************************************
 *	file_has_builtin_signature
 *
 * Read the image header of the file named by nt_name and tell whether it is a
 * Wine builtin, without mapping it.
 */
static BOOL file_has_builtin_signature( UNICODE_STRING *nt_name )
{
    BYTE header[128];
    OBJECT_ATTRIBUTES attr;
    IO_STATUS_BLOCK io;
    LARGE_INTEGER offset;
    NTSTATUS status;
    HANDLE handle;

    InitializeObjectAttributes( &attr, nt_name, OBJ_CASE_INSENSITIVE, 0, NULL );
    status = NtOpenFile( &handle, SYNCHRONIZE | GENERIC_READ, &attr, &io,
                         FILE_SHARE_READ | FILE_SHARE_DELETE,
                         FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE );
    if (status) return FALSE;

    offset.QuadPart = 0;
    status = NtReadFile( handle, 0, NULL, NULL, &io, header, sizeof(header), &offset, NULL );
    NtClose( handle );
    if (status) return FALSE;

    return is_builtin_image_header( (const IMAGE_DOS_HEADER *)header, (DWORD)io.Information );
}


/***********************************************************************
 *	redirect_path_to_builtin
 *
 * Chromium/WebView2 probes its side-by-side directory by explicit path, e.g.
 * "<exe dir>\WebView2\dcomp.dll". Those probe files are absent, and an
 * explicit path gets no system directory fallback, so the probe fails with
 * STATUS_DLL_NOT_FOUND even though a Wine builtin of the same base name is
 * installed: our builtins are --wine-builtin PEs, they cannot be staged into
 * a SxS directory as native files.
 *
 * Redirect such a failed probe to the builtin with the same base name. The
 * system directory name of the base name is the name a normal builtin load
 * uses, so the module identity (modref, base name, full name, exports) is
 * exactly the one a normal builtin load produces.
 *
 * Scope is kept minimal on purpose: this is called only after the request
 * path itself was probed and turned out to be absent, and only a file
 * carrying the Wine builtin signature is accepted, so a native file that
 * exists - at the request path or in the system directory - is never masked.
 */
static NTSTATUS redirect_path_to_builtin( const WCHAR *libname, UNICODE_STRING *nt_name,
                                          WINE_MODREF **pwm, HANDLE *mapping,
                                          SECTION_IMAGE_INFORMATION *image_info, struct file_id *id )
{
    const WCHAR *p, *base = libname;
    NTSTATUS status;

    for (p = libname; *p; p++) if (*p == '\\' || *p == '/') base = p + 1;
    if (base == libname || !*base) return STATUS_DLL_NOT_FOUND;  /* no path to redirect */

    build_sysdir_nt_name( base, nt_name );
    if (!file_has_builtin_signature( nt_name ))
    {
        RtlFreeUnicodeString( nt_name );
        return STATUS_DLL_NOT_FOUND;
    }

    status = open_dll_file( nt_name, pwm, mapping, image_info, id );
    if (status) RtlFreeUnicodeString( nt_name );
    else TRACE_(loader)( "redirecting SxS path %s to builtin %s\n",
                         debugstr_w(libname), debugstr_us(nt_name) );
    return status;
}


/***********************************************************************
 *	find_dll_file
 *
 * Find the file (or already loaded module) for a given dll name.
 */
static NTSTATUS find_dll_file( const WCHAR *load_path, const WCHAR *libname, UNICODE_STRING *nt_name,
                               WINE_MODREF **pwm, HANDLE *mapping, SECTION_IMAGE_INFORMATION *image_info,
                               struct file_id *id, BOOL *redirected, BOOL find_loaded )
{
    WCHAR *fullname = NULL;
    NTSTATUS status;
    ULONG wow64_old_value = 0;

    *pwm = NULL;
    *redirected = FALSE;
    nt_name->Buffer = NULL;

    if (!contains_path( libname ))
    {
        status = find_apiset_dll( libname, &fullname );
        if (status == STATUS_DLL_NOT_FOUND) return status;

        if (status)
        {
            status = find_actctx_dll( libname, &fullname );
            if (status == STATUS_SUCCESS) *redirected = TRUE;
        }

        if (status == STATUS_SUCCESS)
        {
            TRACE ("found %s for %s\n", debugstr_w(fullname), debugstr_w(libname) );
            libname = fullname;
        }
        else
        {
            if (status != STATUS_SXS_KEY_NOT_FOUND) return status;
            if ((*pwm = find_basename_module( libname ))) return STATUS_SUCCESS;
            if (find_loaded)
            {
                TRACE( "Skipping file search for %s.\n", debugstr_w(libname) );
                return STATUS_DLL_NOT_FOUND;
            }
            if (!open_known_dll( libname, nt_name, pwm, mapping, image_info, id )) return STATUS_SUCCESS;
        }
    }

    /* Win 7/2008R2 and up seem to re-enable WoW64 FS redirection when loading libraries */
    RtlWow64EnableFsRedirectionEx( 0, &wow64_old_value );

    if (RtlDetermineDosPathNameType_U( libname ) == RtlPathTypeRelative)
    {
        status = search_dll_file( load_path, libname, nt_name, pwm, mapping, image_info, id );
        switch (status)
        {
        case STATUS_NOT_SUPPORTED:
        case STATUS_INVALID_IMAGE_FORMAT:
            if (!is_prefix_bootstrap) break;
            /* fall through */
        case STATUS_DLL_NOT_FOUND:
            status = find_builtin_without_file( libname, nt_name, pwm, mapping, image_info, id );
            break;
        }
    }
    else
    {
        if (!(status = RtlDosPathNameToNtPathName_U_WithStatus( libname, nt_name, NULL, NULL )))
            status = open_dll_file( nt_name, pwm, mapping, image_info, id );

        /* an explicit path whose file is absent gets no system directory
         * fallback: redirect it to the builtin of the same base name */
        if (status == STATUS_DLL_NOT_FOUND && !*pwm)
        {
            RtlFreeUnicodeString( nt_name );
            status = redirect_path_to_builtin( libname, nt_name, pwm, mapping, image_info, id );
        }
    }

    if (status == STATUS_NOT_SUPPORTED) status = STATUS_INVALID_IMAGE_FORMAT;

    RtlFreeHeap( GetProcessHeap(), 0, fullname );
    if (wow64_old_value) RtlWow64EnableFsRedirectionEx( 1, &wow64_old_value );
    return status;
}


/***********************************************************************
 *	load_dll  (internal)
 *
 * Load a PE style module according to the load order.
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS load_dll( const WCHAR *load_path, const WCHAR *libname, DWORD flags, WINE_MODREF** pwm, BOOL system )
{
    UNICODE_STRING nt_name;
    struct file_id id;
    HANDLE mapping = 0;
    SECTION_IMAGE_INFORMATION image_info;
    NTSTATUS nts = STATUS_DLL_NOT_FOUND;
    BOOL redirected;
    void *prev;

    TRACE( "looking for %s in %s\n", debugstr_w(libname), debugstr_w(load_path) );

    if (system && system_dll_path.Buffer)
        nts = search_dll_file( system_dll_path.Buffer, libname, &nt_name, pwm, &mapping, &image_info, &id );

    if (nts)
    {
        nts = find_dll_file( load_path, libname, &nt_name, pwm, &mapping, &image_info, &id,
                             &redirected, FALSE );
        system = FALSE;
    }

    if (*pwm)  /* found already loaded module */
    {
        if ((*pwm)->ldr.LoadCount != -1) (*pwm)->ldr.LoadCount++;

        TRACE("Found %s for %s at %p, count=%d\n",
              debugstr_w((*pwm)->ldr.FullDllName.Buffer), debugstr_w(libname),
              (*pwm)->ldr.DllBase, (*pwm)->ldr.LoadCount);
        RtlFreeUnicodeString( &nt_name );
        return STATUS_SUCCESS;
    }

    if (nts && nts != STATUS_INVALID_IMAGE_NOT_MZ) goto done;

    prev = NtCurrentTeb()->Tib.ArbitraryUserPointer;
    NtCurrentTeb()->Tib.ArbitraryUserPointer = nt_name.Buffer + 4;

    switch (nts)
    {
    case STATUS_INVALID_IMAGE_NOT_MZ:  /* not in PE format, maybe it's a .so file */
        if (__wine_unixlib_handle) nts = load_so_dll( load_path, &nt_name, flags, pwm );
        break;

    case STATUS_SUCCESS:  /* valid PE file */
        nts = load_native_dll( load_path, &nt_name, mapping, &image_info, &id, flags, system,
                               redirected, pwm );
        break;
    }

    NtCurrentTeb()->Tib.ArbitraryUserPointer = prev;

done:
    if (nts == STATUS_SUCCESS)
        TRACE("Loaded module %s at %p\n", debugstr_us(&nt_name), (*pwm)->ldr.DllBase);
    else
        WARN("Failed to load module %s; status=%lx\n", debugstr_w(libname), nts);

    if (mapping) NtClose( mapping );
    RtlFreeUnicodeString( &nt_name );
    return nts;
}


/***********************************************************************
 *              __wine_ctrl_routine
 */
NTSTATUS WINAPI __wine_ctrl_routine( void *arg )
{
    DWORD ret = pCtrlRoutine ? pCtrlRoutine( arg ) : 0;
    RtlExitUserThread( ret );
}


/***********************************************************************
 *           __wine_unix_spawnvp
 */
NTSTATUS WINAPI __wine_unix_spawnvp( char * const argv[], int wait )
{
    struct wine_spawnvp_params params = { (char **)argv, wait };

    return WINE_UNIX_CALL( unix_wine_spawnvp, &params );
}


/***********************************************************************
 *           wine_server_call
 */
unsigned int CDECL wine_server_call( void *req_ptr )
{
    return WINE_UNIX_CALL( unix_wine_server_call, req_ptr );
}


/***********************************************************************
 *           wine_server_fd_to_handle
 */
NTSTATUS CDECL wine_server_fd_to_handle( int fd, unsigned int access, unsigned int attributes,
                                         HANDLE *handle )
{
    struct wine_server_fd_to_handle_params params = { fd, access, attributes, handle };

    return WINE_UNIX_CALL( unix_wine_server_fd_to_handle, &params );
}


/***********************************************************************
 *           wine_server_handle_to_fd (NTDLL.@)
 */
NTSTATUS CDECL wine_server_handle_to_fd( HANDLE handle, unsigned int access, int *unix_fd,
                                         unsigned int *options )
{
    struct wine_server_handle_to_fd_params params = { handle, access, unix_fd, options };

    return WINE_UNIX_CALL( unix_wine_server_handle_to_fd, &params );
}

/******************************************************************
 *		LdrLoadDll (NTDLL.@)
 */
NTSTATUS WINAPI DECLSPEC_HOTPATCH LdrLoadDll(LPCWSTR search_path, DWORD *load_flags,
                                             const UNICODE_STRING *libname, HMODULE* hModule)
{
    const ULONG load_library_search_flags = LOAD_WITH_ALTERED_SEARCH_PATH | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR
                | LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_USER_DIRS
                | LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;
    WINE_MODREF *wm;
    NTSTATUS nts;
    ULONG flags = 0;
    WCHAR *dllname = append_dll_ext( libname->Buffer );
    WCHAR *path_name = NULL, *dummy;

    if (load_flags) flags = *load_flags;
    if (!search_path || ((ULONG_PTR)search_path & 1))
    {
        if ((nts = LdrGetDllPath( libname->Buffer, (ULONG_PTR)search_path & load_library_search_flags, &path_name, &dummy )))
            return nts;
    }
    else path_name = (WCHAR *)search_path;

    RtlEnterCriticalSection( &loader_section );

    nts = load_dll( path_name, dllname ? dllname : libname->Buffer, flags, &wm, FALSE );

    if (nts == STATUS_SUCCESS)
    {
        nts = process_attach( wm->ldr.DdagNode, NULL );
        if (nts != STATUS_SUCCESS)
        {
            LdrUnloadDll(wm->ldr.DllBase);
            wm = NULL;
        }
    }
    if (wm) *hModule = wm->ldr.DllBase;

    RtlLeaveCriticalSection( &loader_section );
    RtlFreeHeap( GetProcessHeap(), 0, dllname );
    if (path_name != search_path) RtlReleasePath( path_name );
    return nts;
}


/******************************************************************
 *		LdrGetDllFullName (NTDLL.@)
 */
NTSTATUS WINAPI LdrGetDllFullName( HMODULE module, UNICODE_STRING *name )
{
    WINE_MODREF *wm;
    NTSTATUS status;

    TRACE( "module %p, name %p.\n", module, name );

    if (!module) module = NtCurrentTeb()->Peb->ImageBaseAddress;

    RtlEnterCriticalSection( &loader_section );
    wm = get_modref( module );
    if (wm)
    {
        RtlCopyUnicodeString( name, &wm->ldr.FullDllName );
        if (name->MaximumLength < wm->ldr.FullDllName.Length + sizeof(WCHAR)) status = STATUS_BUFFER_TOO_SMALL;
        else status = STATUS_SUCCESS;
    } else status = STATUS_DLL_NOT_FOUND;
    RtlLeaveCriticalSection( &loader_section );

    return status;
}


/******************************************************************
 *		LdrGetDllHandleEx (NTDLL.@)
 */
NTSTATUS WINAPI LdrGetDllHandleEx( ULONG flags, LPCWSTR load_path, ULONG *dll_characteristics,
                                           const UNICODE_STRING *name, HMODULE *base )
{
    static const ULONG supported_flags = LDR_GET_DLL_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT
                                         | LDR_GET_DLL_HANDLE_EX_FLAG_PIN;
    static const ULONG valid_flags = LDR_GET_DLL_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT
                                     | LDR_GET_DLL_HANDLE_EX_FLAG_PIN | 4;
    SECTION_IMAGE_INFORMATION image_info;
    UNICODE_STRING nt_name;
    struct file_id id;
    BOOL redirected;
    NTSTATUS status;
    WINE_MODREF *wm;
    WCHAR *dllname;
    HANDLE mapping;

    TRACE( "flags %#lx, load_path %p, dll_characteristics %p, name %p, base %p.\n",
            flags, load_path, dll_characteristics, name, base );

    if (flags & ~valid_flags) return STATUS_INVALID_PARAMETER;

    if ((flags & (LDR_GET_DLL_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT | LDR_GET_DLL_HANDLE_EX_FLAG_PIN))
                 == (LDR_GET_DLL_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT | LDR_GET_DLL_HANDLE_EX_FLAG_PIN))
        return STATUS_INVALID_PARAMETER;

    if (flags & ~supported_flags) FIXME( "Unsupported flags %#lx.\n", flags );
    if (dll_characteristics) FIXME( "dll_characteristics unsupported.\n" );

    dllname = append_dll_ext( name->Buffer );

    RtlEnterCriticalSection( &loader_section );

    status = find_dll_file( load_path, dllname ? dllname : name->Buffer,
                            &nt_name, &wm, &mapping, &image_info, &id, &redirected, TRUE );

    if (wm) *base = wm->ldr.DllBase;
    else
    {
        if (status == STATUS_SUCCESS) NtClose( mapping );
        status = STATUS_DLL_NOT_FOUND;
    }
    RtlFreeUnicodeString( &nt_name );

    if (!status)
    {
        if (flags & LDR_GET_DLL_HANDLE_EX_FLAG_PIN)
            LdrAddRefDll( LDR_ADDREF_DLL_PIN, *base );
        else if (!(flags & LDR_GET_DLL_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT))
            LdrAddRefDll( 0, *base );
    }

    RtlLeaveCriticalSection( &loader_section );
    RtlFreeHeap( GetProcessHeap(), 0, dllname );
    TRACE( "%s -> %p (load path %s)\n", debugstr_us(name), status ? NULL : *base, debugstr_w(load_path) );
    return status;
}


/******************************************************************
 *		LdrGetDllHandle (NTDLL.@)
 */
NTSTATUS WINAPI LdrGetDllHandle( LPCWSTR load_path, ULONG flags, const UNICODE_STRING *name, HMODULE *base )
{
    return LdrGetDllHandleEx( LDR_GET_DLL_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, load_path, NULL, name, base );
}


/******************************************************************
 *		LdrAddRefDll (NTDLL.@)
 */
NTSTATUS WINAPI LdrAddRefDll( ULONG flags, HMODULE module )
{
    NTSTATUS ret = STATUS_SUCCESS;
    WINE_MODREF *wm;

    if (flags & ~LDR_ADDREF_DLL_PIN) FIXME( "%p flags %lx not implemented\n", module, flags );

    RtlEnterCriticalSection( &loader_section );

    if ((wm = get_modref( module )))
    {
        if (flags & LDR_ADDREF_DLL_PIN)
            wm->ldr.LoadCount = -1;
        else
            if (wm->ldr.LoadCount != -1) wm->ldr.LoadCount++;
        TRACE( "(%s) ldr.LoadCount: %d\n", debugstr_w(wm->ldr.BaseDllName.Buffer), wm->ldr.LoadCount );
    }
    else ret = STATUS_INVALID_PARAMETER;

    RtlLeaveCriticalSection( &loader_section );
    return ret;
}


/***********************************************************************
 *           LdrProcessRelocationBlock  (NTDLL.@)
 *
 * Apply relocations to a given page of a mapped PE image.
 */
IMAGE_BASE_RELOCATION * WINAPI LdrProcessRelocationBlock( void *page, UINT count,
                                                          USHORT *relocs, INT_PTR delta )
{
    while (count--)
    {
        USHORT offset = *relocs & 0xfff;
        int type = *relocs >> 12;
        switch(type)
        {
        case IMAGE_REL_BASED_ABSOLUTE:
            break;
        case IMAGE_REL_BASED_HIGH:
            *(short *)((char *)page + offset) += HIWORD(delta);
            break;
        case IMAGE_REL_BASED_LOW:
            *(short *)((char *)page + offset) += LOWORD(delta);
            break;
        case IMAGE_REL_BASED_HIGHLOW:
            *(int *)((char *)page + offset) += delta;
            break;
#ifdef _WIN64
        case IMAGE_REL_BASED_DIR64:
            *(INT_PTR *)((char *)page + offset) += delta;
            break;
#elif defined(__arm__)
        case IMAGE_REL_BASED_THUMB_MOV32:
        {
            UINT *inst = (UINT *)((char *)page + offset);
            WORD lo = ((inst[0] << 1) & 0x0800) + ((inst[0] << 12) & 0xf000) +
                      ((inst[0] >> 20) & 0x0700) + ((inst[0] >> 16) & 0x00ff);
            WORD hi = ((inst[1] << 1) & 0x0800) + ((inst[1] << 12) & 0xf000) +
                      ((inst[1] >> 20) & 0x0700) + ((inst[1] >> 16) & 0x00ff);
            DWORD imm = MAKELONG( lo, hi ) + delta;

            lo = LOWORD( imm );
            hi = HIWORD( imm );

            if ((inst[0] & 0x8000fbf0) != 0x0000f240 || (inst[1] & 0x8000fbf0) != 0x0000f2c0)
                ERR("wrong Thumb2 instruction @%p %08x:%08x, expected MOVW/MOVT\n",
                    inst, inst[0], inst[1] );

            inst[0] = (inst[0] & 0x8f00fbf0) + ((lo >> 1) & 0x0400) + ((lo >> 12) & 0x000f) +
                                               ((lo << 20) & 0x70000000) + ((lo << 16) & 0xff0000);
            inst[1] = (inst[1] & 0x8f00fbf0) + ((hi >> 1) & 0x0400) + ((hi >> 12) & 0x000f) +
                                               ((hi << 20) & 0x70000000) + ((hi << 16) & 0xff0000);
            break;
        }
#endif
        default:
            FIXME("Unknown/unsupported fixup type %x.\n", type);
            return NULL;
        }
        relocs++;
    }
    return (IMAGE_BASE_RELOCATION *)relocs;  /* return address of next block */
}


/******************************************************************
 *		LdrQueryProcessModuleInformation
 *
 */
NTSTATUS WINAPI LdrQueryProcessModuleInformation(RTL_PROCESS_MODULES *smi,
                                                 ULONG buf_size, ULONG* req_size)
{
    RTL_PROCESS_MODULE_INFORMATION *sm = &smi->Modules[0];
    ULONG               size = sizeof(ULONG);
    NTSTATUS            nts = STATUS_SUCCESS;
    ANSI_STRING         str;
    char*               ptr;
    PLIST_ENTRY         mark, entry;
    LDR_DATA_TABLE_ENTRY *mod;
    WORD id = 0;

    smi->ModulesCount = 0;

    RtlEnterCriticalSection( &loader_section );
    mark = &NtCurrentTeb()->Peb->LdrData->InLoadOrderModuleList;
    for (entry = mark->Flink; entry != mark; entry = entry->Flink)
    {
        mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        size += sizeof(*sm);
        if (size <= buf_size)
        {
            sm->Section = 0; /* FIXME */
            sm->MappedBaseAddress = mod->DllBase;
            sm->ImageBaseAddress = mod->DllBase;
            sm->ImageSize = mod->SizeOfImage;
            sm->Flags = mod->Flags;
            sm->LoadOrderIndex = id++;
            sm->InitOrderIndex = 0; /* FIXME */
            sm->LoadCount = mod->LoadCount;
            str.Length = 0;
            str.MaximumLength = MAXIMUM_FILENAME_LENGTH;
            str.Buffer = (char*)sm->Name;
            RtlUnicodeStringToAnsiString(&str, &mod->FullDllName, FALSE);
            ptr = strrchr(str.Buffer, '\\');
            sm->NameOffset = (ptr != NULL) ? (ptr - str.Buffer + 1) : 0;

            smi->ModulesCount++;
            sm++;
        }
        else nts = STATUS_INFO_LENGTH_MISMATCH;
    }
    RtlLeaveCriticalSection( &loader_section );

    if (req_size) *req_size = size;

    return nts;
}


static NTSTATUS query_dword_option( HANDLE hkey, LPCWSTR name, LONG *value )
{
    NTSTATUS status;
    UNICODE_STRING str;
    ULONG size;
    WCHAR buffer[64];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)buffer;

    RtlInitUnicodeString( &str, name );

    size = sizeof(buffer) - sizeof(WCHAR);
    if ((status = NtQueryValueKey( hkey, &str, KeyValuePartialInformation, buffer, size, &size )))
        return status;

    if (info->Type != REG_DWORD)
    {
        buffer[size / sizeof(WCHAR)] = 0;
        *value = wcstoul( (WCHAR *)info->Data, 0, 16 );
    }
    else memcpy( value, info->Data, sizeof(*value) );
    return status;
}

static NTSTATUS query_string_option( HANDLE hkey, LPCWSTR name, ULONG type,
                                     void *data, ULONG in_size, ULONG *out_size )
{
    NTSTATUS status;
    UNICODE_STRING str;
    ULONG size;
    char *buffer;
    KEY_VALUE_PARTIAL_INFORMATION *info;
    static const int info_size = FIELD_OFFSET( KEY_VALUE_PARTIAL_INFORMATION, Data );

    RtlInitUnicodeString( &str, name );

    size = info_size + in_size;
    if (!(buffer = RtlAllocateHeap( GetProcessHeap(), 0, size ))) return STATUS_NO_MEMORY;
    info = (KEY_VALUE_PARTIAL_INFORMATION *)buffer;
    status = NtQueryValueKey( hkey, &str, KeyValuePartialInformation, buffer, size, &size );
    if (!status || status == STATUS_BUFFER_OVERFLOW)
    {
        if (out_size) *out_size = info->DataLength;
        if (data && !status) memcpy( data, info->Data, info->DataLength );
    }
    RtlFreeHeap( GetProcessHeap(), 0, buffer );
    return status;
}


/******************************************************************
 *		LdrQueryImageFileExecutionOptions  (NTDLL.@)
 */
NTSTATUS WINAPI LdrQueryImageFileExecutionOptions( const UNICODE_STRING *key, LPCWSTR value, ULONG type,
                                                   void *data, ULONG in_size, ULONG *out_size )
{
    static const WCHAR optionsW[] = L"\\Registry\\Machine\\Software\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\";
    WCHAR path[MAX_PATH + ARRAY_SIZE( optionsW )];
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING name_str;
    HANDLE hkey;
    NTSTATUS status;
    ULONG len;
    WCHAR *p;

    InitializeObjectAttributes( &attr, &name_str, OBJ_CASE_INSENSITIVE, 0, NULL );
    p = key->Buffer + key->Length / sizeof(WCHAR);
    while (p > key->Buffer && p[-1] != '\\') p--;
    len = key->Length - (p - key->Buffer) * sizeof(WCHAR);
    name_str.Buffer = path;
    name_str.Length = sizeof(optionsW) - sizeof(WCHAR) + len;
    name_str.MaximumLength = name_str.Length;
    memcpy( path, optionsW, sizeof(optionsW) );
    memcpy( path + ARRAY_SIZE( optionsW ) - 1, p, len );
    if ((status = NtOpenKey( &hkey, KEY_QUERY_VALUE, &attr ))) return status;

    if (type == REG_DWORD)
    {
        if (out_size) *out_size = sizeof(ULONG);
        if (in_size >= sizeof(ULONG)) status = query_dword_option( hkey, value, data );
        else status = STATUS_BUFFER_OVERFLOW;
    }
    else status = query_string_option( hkey, value, type, data, in_size, out_size );

    NtClose( hkey );
    return status;
}


/******************************************************************
 *		RtlDllShutdownInProgress  (NTDLL.@)
 */
BOOLEAN WINAPI RtlDllShutdownInProgress(void)
{
    return process_detaching;
}

/* notification codes used with the MSVC delay-load failure hook (delayimp.h).
 * DELAYLOAD_GPA_FAILURE (4) is dliGetProcAddr; code 3 is dliNotePreLoadLibrary. */
#define DLI_NOTE_PRE_LOAD_LIBRARY 3
#define DLI_GET_PROC_ADDR         4

static void fill_delayinfo( DELAYLOAD_INFO *info, void *base, const IMAGE_DELAYLOAD_DESCRIPTOR *desc,
                            IMAGE_THUNK_DATA *addr, const IMAGE_THUNK_DATA *thunk )
{
    info->Size = sizeof(*info);
    info->DelayloadDescriptor = desc;
    info->ThunkAddress = addr;
    info->TargetDllName = get_rva( base, desc->DllNameRVA );
    info->TargetApiDescriptor.ImportDescribedByName = !IMAGE_SNAP_BY_ORDINAL(thunk->u1.Ordinal);
    /* a union: the import name for an import by name. The failure callback of .NET Native's
     * mrt100_app.dll compares it with strings, and the ordinal's low word left in it was a
     * wild pointer that faulted in its DllMain. */
    if (info->TargetApiDescriptor.ImportDescribedByName)
    {
        const IMAGE_IMPORT_BY_NAME *iibn = get_rva( base, thunk->u1.AddressOfData );
        info->TargetApiDescriptor.Description.Name = iibn->Name;
    }
    else info->TargetApiDescriptor.Description.Ordinal = LOWORD(thunk->u1.Ordinal);
    info->Unused = NULL;
}

/****************************************************************************
 *              LdrResolveDelayLoadedAPI   (NTDLL.@)
 */
void* WINAPI LdrResolveDelayLoadedAPI( void* base, const IMAGE_DELAYLOAD_DESCRIPTOR* desc,
                                       PDELAYLOAD_FAILURE_DLL_CALLBACK dllhook,
                                       PDELAYLOAD_FAILURE_SYSTEM_ROUTINE syshook,
                                       IMAGE_THUNK_DATA* addr, ULONG flags )
{
    IMAGE_THUNK_DATA *pIAT, *pINT;
    DELAYLOAD_INFO delayinfo;
    UNICODE_STRING mod;
    const CHAR* name;
    HMODULE *phmod;
    NTSTATUS nts;
    FARPROC fp;
    INT_PTR id;

    TRACE( "(%p, %p, %p, %p, %p, 0x%08lx)\n", base, desc, dllhook, syshook, addr, flags );

    phmod = get_rva(base, desc->ModuleHandleRVA);
    pIAT = get_rva(base, desc->ImportAddressTableRVA);
    pINT = get_rva(base, desc->ImportNameTableRVA);
    name = get_rva(base, desc->DllNameRVA);
    id = addr - pIAT;

    if (!*phmod)
    {
        /* as on Windows the DLL gets a chance to supply the module itself (dliNotePreLoadLibrary) */
        if (dllhook)
        {
            DELAYLOAD_INFO info;
            fill_delayinfo( &info, base, desc, addr, &pINT[id] );
            info.TargetModuleBase = NULL;
            info.LastError = 0;
            *phmod = (HMODULE)dllhook( DLI_NOTE_PRE_LOAD_LIBRARY, &info );
        }
        if (!*phmod)
        {
            if (!RtlCreateUnicodeStringFromAsciiz(&mod, name))
            {
                nts = STATUS_NO_MEMORY;
                goto fail;
            }
            nts = LdrLoadDll(NULL, 0, &mod, phmod);
            RtlFreeUnicodeString(&mod);
            if (nts)
            {
                *phmod = NULL;
                goto fail;
            }
        }
    }

    if (IMAGE_SNAP_BY_ORDINAL(pINT[id].u1.Ordinal))
        nts = LdrGetProcedureAddress(*phmod, NULL, LOWORD(pINT[id].u1.Ordinal), (void**)&fp);
    else
    {
        const IMAGE_IMPORT_BY_NAME* iibn = get_rva(base, pINT[id].u1.AddressOfData);
        ANSI_STRING fnc;

        RtlInitAnsiString(&fnc, (char*)iibn->Name);
        nts = LdrGetProcedureAddress(*phmod, &fnc, 0, (void**)&fp);
    }
    if (!nts)
    {
        pIAT[id].u1.Function = (ULONG_PTR)fp;
        return fp;
    }

fail:
    fill_delayinfo( &delayinfo, base, desc, addr, &pINT[id] );
    delayinfo.TargetModuleBase = *phmod;
    delayinfo.LastError = RtlNtStatusToDosError( nts );

    /* the system hook (kernelbase's DelayLoadFailureHook) runs when the DLL's own hook declines
     * (returns NULL), as on Windows: mrt100_app.dll's hook handles only SetProcessValidCallTargets,
     * and returning its NULL made the caller jump to address 0 */
    if (dllhook && (fp = dllhook( DLI_GET_PROC_ADDR, &delayinfo ))) return fp;

    if (IMAGE_SNAP_BY_ORDINAL(pINT[id].u1.Ordinal))
    {
        DWORD_PTR ord = LOWORD(pINT[id].u1.Ordinal);
        return syshook(name, (const char *)ord);
    }
    else
    {
        const IMAGE_IMPORT_BY_NAME* iibn = get_rva(base, pINT[id].u1.AddressOfData);
        return syshook(name, (const char *)iibn->Name);
    }
}

/******************************************************************
 *		LdrShutdownProcess (NTDLL.@)
 *
 */
void WINAPI LdrShutdownProcess(void)
{
    BOOL detaching = process_detaching;

    TRACE("()\n");

    process_detaching = TRUE;
    if (!detaching)
        RtlProcessFlsData( NtCurrentTeb()->FlsSlots, 1 );

    process_detach();
}


/******************************************************************
 *		RtlExitUserProcess (NTDLL.@)
 */
void WINAPI RtlExitUserProcess( DWORD status )
{
    RtlEnterCriticalSection( &loader_section );
    RtlAcquirePebLock();
    NtTerminateProcess( 0, status );
    LdrShutdownProcess();
    for (;;) NtTerminateProcess( GetCurrentProcess(), status );
}

/******************************************************************
 *		LdrShutdownThread (NTDLL.@)
 *
 */
void WINAPI LdrShutdownThread(void)
{
    PLIST_ENTRY mark, entry;
    LDR_DATA_TABLE_ENTRY *mod;
    WINE_MODREF *wm;
    UINT i;
    void **pointers;

    TRACE("()\n");

    /* don't do any detach calls if process is exiting */
    if (process_detaching) return;

    RtlProcessFlsData( NtCurrentTeb()->FlsSlots, 1 );

    RtlEnterCriticalSection( &loader_section );

    if (!NtCurrentTeb()->SkipThreadAttach)
    {
        wm = get_modref( NtCurrentTeb()->Peb->ImageBaseAddress );
        mark = &NtCurrentTeb()->Peb->LdrData->InInitializationOrderModuleList;
        for (entry = mark->Blink; entry != mark; entry = entry->Blink)
        {
            mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY,
                                    InInitializationOrderLinks);
            if ( !(mod->Flags & LDR_PROCESS_ATTACHED) )
                continue;
            if ( mod->Flags & LDR_NO_DLL_CALLS )
                continue;

            MODULE_InitDLL( CONTAINING_RECORD(mod, WINE_MODREF, ldr),
                            DLL_THREAD_DETACH, NULL );
        }

        if (wm->ldr.TlsIndex == -1) call_tls_callbacks( wm->ldr.DllBase, DLL_THREAD_DETACH );
    }

    RtlAcquirePebLock();
    if ((pointers = NtCurrentTeb()->ThreadLocalStoragePointer))
    {
        NtCurrentTeb()->ThreadLocalStoragePointer = NULL;
        for (i = 0; i < tls_module_count; i++) RtlFreeHeap( GetProcessHeap(), 0, pointers[i] );
        RtlFreeHeap( GetProcessHeap(), 0, pointers );
    }
    RtlProcessFlsData( NtCurrentTeb()->FlsSlots, 2 );
    NtCurrentTeb()->FlsSlots = NULL;
    RtlFreeHeap( GetProcessHeap(), 0, NtCurrentTeb()->TlsExpansionSlots );
    NtCurrentTeb()->TlsExpansionSlots = NULL;
    RtlReleasePebLock();

    RtlLeaveCriticalSection( &loader_section );
    /* don't call DbgUiGetThreadDebugObject as some apps hook it and terminate if called */
    if (NtCurrentTeb()->DbgSsReserved[1]) NtClose( NtCurrentTeb()->DbgSsReserved[1] );
    RtlFreeThreadActivationContextStack();

    heap_thread_detach();
}


/***********************************************************************
 *           free_modref
 *
 */
static void free_modref( WINE_MODREF *wm )
{
    SINGLE_LIST_ENTRY *entry;
    LDR_DEPENDENCY *dep;

    RemoveEntryList(&wm->ldr.InLoadOrderLinks);
    RemoveEntryList(&wm->ldr.InMemoryOrderLinks);
    RemoveEntryList(&wm->ldr.HashLinks);
    RtlRbRemoveNode( &base_address_index_tree, &wm->ldr.BaseAddressIndexNode );
    if (wm->ldr.InInitializationOrderLinks.Flink)
        RemoveEntryList(&wm->ldr.InInitializationOrderLinks);

    while ((entry = wm->ldr.DdagNode->Dependencies.Tail))
    {
        dep = CONTAINING_RECORD( entry, LDR_DEPENDENCY, dependency_to_entry );
        assert( dep->dependency_from == wm->ldr.DdagNode );
        remove_module_dependency( dep );
    }

    while ((entry = wm->ldr.DdagNode->IncomingDependencies.Tail))
    {
        dep = CONTAINING_RECORD( entry, LDR_DEPENDENCY, dependency_from_entry );
        assert( dep->dependency_to == wm->ldr.DdagNode );
        remove_module_dependency( dep );
    }

    RemoveEntryList(&wm->ldr.NodeModuleLink);
    if (IsListEmpty(&wm->ldr.DdagNode->Modules))
        RtlFreeHeap( GetProcessHeap(), 0, wm->ldr.DdagNode );

    TRACE(" unloading %s\n", debugstr_w(wm->ldr.FullDllName.Buffer));
    if (!TRACE_ON(module))
        TRACE_(loaddll)("Unloaded module %s : %s\n",
                        debugstr_w(wm->ldr.FullDllName.Buffer),
                        (wm->ldr.Flags & LDR_WINE_INTERNAL) ? "builtin" : "native" );

    free_tls_slot( &wm->ldr );
    RtlReleaseActivationContext( wm->ldr.ActivationContext );
    NtUnmapViewOfSection( NtCurrentProcess(), wm->ldr.DllBase );
    if (cached_modref == wm) cached_modref = NULL;
    RtlFreeUnicodeString( &wm->ldr.FullDllName );
    RtlFreeHeap( GetProcessHeap(), 0, wm );
}

/***********************************************************************
 *           MODULE_FlushModrefs
 *
 * Remove all unused modrefs and call the internal unloading routines
 * for the library type.
 *
 * The loader_section must be locked while calling this function.
 */
static void MODULE_FlushModrefs(void)
{
    PLIST_ENTRY mark, entry, prev;
    LDR_DATA_TABLE_ENTRY *mod;
    WINE_MODREF*wm;

    mark = &NtCurrentTeb()->Peb->LdrData->InInitializationOrderModuleList;
    for (entry = mark->Blink; entry != mark; entry = prev)
    {
        mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, InInitializationOrderLinks);
        wm = CONTAINING_RECORD(mod, WINE_MODREF, ldr);
        prev = entry->Blink;
        if (!mod->LoadCount) free_modref( wm );
    }

    /* check load order list too for modules that haven't been initialized yet */
    mark = &NtCurrentTeb()->Peb->LdrData->InLoadOrderModuleList;
    for (entry = mark->Blink; entry != mark; entry = prev)
    {
        mod = CONTAINING_RECORD(entry, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks);
        wm = CONTAINING_RECORD(mod, WINE_MODREF, ldr);
        prev = entry->Blink;
        if (!mod->LoadCount) free_modref( wm );
    }
}

/***********************************************************************
 *           MODULE_DecRefCount
 *
 * The loader_section must be locked while calling this function.
 */
static NTSTATUS MODULE_DecRefCount( LDR_DDAG_NODE *node, void *context )
{
    LDR_DATA_TABLE_ENTRY *mod;
    WINE_MODREF *wm;

    mod = CONTAINING_RECORD( node->Modules.Flink, LDR_DATA_TABLE_ENTRY, NodeModuleLink );
    wm = CONTAINING_RECORD( mod, WINE_MODREF, ldr );

    if ( wm->ldr.Flags & LDR_UNLOAD_IN_PROGRESS )
        return STATUS_SUCCESS;

    if ( wm->ldr.LoadCount <= 0 )
        return STATUS_SUCCESS;

    --wm->ldr.LoadCount;
    TRACE("(%s) ldr.LoadCount: %d\n", debugstr_w(wm->ldr.BaseDllName.Buffer), wm->ldr.LoadCount );

    if ( wm->ldr.LoadCount == 0 )
    {
        wm->ldr.Flags |= LDR_UNLOAD_IN_PROGRESS;
        walk_node_dependencies( node, context, MODULE_DecRefCount );
        wm->ldr.Flags &= ~LDR_UNLOAD_IN_PROGRESS;
        module_push_unload_trace( wm );
    }
    return STATUS_SUCCESS;
}

/******************************************************************
 *		LdrUnloadDll (NTDLL.@)
 *
 *
 */
NTSTATUS WINAPI LdrUnloadDll( HMODULE hModule )
{
    WINE_MODREF *wm;
    NTSTATUS retv = STATUS_SUCCESS;

    if (process_detaching) return retv;

    TRACE("(%p)\n", hModule);

    RtlEnterCriticalSection( &loader_section );

    free_lib_count++;
    if ((wm = get_modref( hModule )) != NULL)
    {
        TRACE("(%s) - START\n", debugstr_w(wm->ldr.BaseDllName.Buffer));

        /* Recursively decrement reference counts */
        MODULE_DecRefCount( wm->ldr.DdagNode, NULL );

        /* Call process detach notifications */
        if ( free_lib_count <= 1 )
        {
            process_detach();
            MODULE_FlushModrefs();
        }

        TRACE("END\n");
    }
    else
        retv = STATUS_DLL_NOT_FOUND;

    free_lib_count--;

    RtlLeaveCriticalSection( &loader_section );

    return retv;
}

/***********************************************************************
 *           RtlImageNtHeader   (NTDLL.@)
 */
PIMAGE_NT_HEADERS WINAPI RtlImageNtHeader(HMODULE hModule)
{
    IMAGE_NT_HEADERS *ret;

    __TRY
    {
        IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)hModule;

        ret = NULL;
        if (dos->e_magic == IMAGE_DOS_SIGNATURE)
        {
            ret = (IMAGE_NT_HEADERS *)((char *)dos + (ULONG)dos->e_lfanew);
            if (ret->Signature != IMAGE_NT_SIGNATURE) ret = NULL;
        }
    }
    __EXCEPT_PAGE_FAULT
    {
        return NULL;
    }
    __ENDTRY
    return ret;
}

/***********************************************************************
 *           load_global_options
 */
static void load_global_options(void)
{
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING bootstrap_mode_str = RTL_CONSTANT_STRING( L"WINEBOOTSTRAPMODE" );
    UNICODE_STRING session_manager_str =
        RTL_CONSTANT_STRING( L"\\Registry\\Machine\\System\\CurrentControlSet\\Control\\Session Manager" );
    UNICODE_STRING val_str;
    HANDLE hkey;

    val_str.MaximumLength = 0;
    is_prefix_bootstrap =
        RtlQueryEnvironmentVariable_U( NULL, &bootstrap_mode_str, &val_str ) != STATUS_VARIABLE_NOT_FOUND;

    InitializeObjectAttributes( &attr, &session_manager_str, OBJ_CASE_INSENSITIVE, 0, NULL );
    if (!NtOpenKey( &hkey, KEY_QUERY_VALUE, &attr ))
    {
        query_dword_option( hkey, L"SafeProcessSearchMode", &path_safe_mode );
        query_dword_option( hkey, L"SafeDllSearchMode", &dll_safe_mode );
        NtClose( hkey );
    }
}

static BOOL needs_elevation(void)
{
    ACTIVATION_CONTEXT_RUN_LEVEL_INFORMATION run_level;

    if (!RtlQueryInformationActivationContext( 0, NULL, NULL, RunlevelInformationInActivationContext,
                                               &run_level, sizeof(run_level), NULL ))
    {
        TRACE( "image requested run level %#x\n", run_level.RunLevel );
        if (run_level.RunLevel == ACTCTX_RUN_LEVEL_HIGHEST_AVAILABLE
                || run_level.RunLevel == ACTCTX_RUN_LEVEL_REQUIRE_ADMIN)
            return TRUE;
    }
    return FALSE;
}

static void elevate_token(void)
{
    PROCESS_ACCESS_TOKEN token;
    TOKEN_ELEVATION_TYPE type;
    TOKEN_LINKED_TOKEN linked;

    NtQueryInformationToken( GetCurrentThreadEffectiveToken(),
                             TokenElevationType, &type, sizeof(type), NULL );

    if (type == TokenElevationTypeFull) return;

    NtQueryInformationToken( GetCurrentThreadEffectiveToken(),
                             TokenLinkedToken, &linked, sizeof(linked), NULL );
    NtDuplicateToken( linked.LinkedToken, 0, NULL, FALSE, TokenPrimary, &token.Token );

    token.Thread = NULL;
    NtSetInformationProcess( GetCurrentProcess(), ProcessAccessToken, &token, sizeof(token) );
    NtClose( token.Token );
    NtClose( linked.LinkedToken );
}

static void open_known_dll_ntdir(void)
{
    UNICODE_STRING dir = RTL_CONSTANT_STRING( L"\\KnownDlls" );
    OBJECT_ATTRIBUTES attr;

    switch (current_machine)
    {
    case IMAGE_FILE_MACHINE_I386:
        if (NtCurrentTeb()->WowTebOffset) RtlInitUnicodeString( &dir, L"\\KnownDlls32" );
        break;
    case IMAGE_FILE_MACHINE_ARMNT:
        if (NtCurrentTeb()->WowTebOffset) RtlInitUnicodeString( &dir, L"\\KnownDllsArm32" );
        break;
    default:
        break;
    }
    InitializeObjectAttributes( &attr, &dir, OBJ_CASE_INSENSITIVE, 0, NULL );
    NtOpenDirectoryObject( &known_dlls_ntdir, DIRECTORY_ALL_ACCESS, &attr );
}

#ifdef __arm64ec__

static void load_arm64ec_module(void)
{
    ULONG buffer[16];
    KEY_VALUE_PARTIAL_INFORMATION *info = (KEY_VALUE_PARTIAL_INFORMATION *)buffer;
    UNICODE_STRING nameW = RTL_CONSTANT_STRING( L"\\Registry\\Machine\\Software\\Microsoft\\Wow64\\amd64" );
    WCHAR module[64] = L"C:\\windows\\system32\\xtajit64.dll";
    OBJECT_ATTRIBUTES attr;
    WINE_MODREF *wm;
    NTSTATUS status;
    HANDLE key;

    InitializeObjectAttributes( &attr, &nameW, OBJ_CASE_INSENSITIVE, 0, NULL );
    if (!NtOpenKey( &key, KEY_READ | KEY_WOW64_64KEY, &attr ))
    {
        UNICODE_STRING valueW = RTL_CONSTANT_STRING( L"" );
        ULONG dirlen = wcslen( L"C:\\windows\\system32\\" );
        ULONG size = sizeof(buffer);

        if (!NtQueryValueKey( key, &valueW, KeyValuePartialInformation, buffer, size, &size ) && info->Type == REG_SZ)
        {
            size = sizeof(module) - (dirlen + 1) * sizeof(WCHAR);
            memcpy( module + dirlen, info->Data, min( info->DataLength, size ));
        }
        NtClose( key );
    }

    if ((status = load_dll( NULL, module, 0, &wm, FALSE )) ||
        (status = arm64ec_process_init( wm->ldr.DllBase )))
    {
        ERR( "could not load %s, status %lx\n", debugstr_w(module), status );
        NtTerminateProcess( GetCurrentProcess(), status );
    }
}

#endif

#ifdef _WIN64

static void build_wow64_main_module(void)
{
    UNICODE_STRING nt_name;
    WINE_MODREF *wm;
    RTL_USER_PROCESS_PARAMETERS *params = NtCurrentTeb()->Peb->ProcessParameters;
    void *module = NtCurrentTeb()->Peb->ImageBaseAddress;

    RtlDosPathNameToNtPathName_U_WithStatus( params->ImagePathName.Buffer, &nt_name, NULL, NULL );
    wm = alloc_module( module, &nt_name, FALSE );
    assert( wm );
    wm->ldr.LoadCount = -1;
    RtlFreeUnicodeString( &nt_name );
}

static void (WINAPI *pWow64LdrpInitialize)( CONTEXT *ctx );

void (WINAPI *pWow64PrepareForException)( EXCEPTION_RECORD *rec, CONTEXT *context ) = NULL;

static void init_wow64( CONTEXT *context )
{
    if (!imports_fixup_done)
    {
        HMODULE wow64, ntdll_module;
        WINE_MODREF *wm;
        NTSTATUS status;
        static const WCHAR wow64_path[] = L"C:\\windows\\system32\\wow64.dll";

        build_wow64_main_module();
        ntdll_module = build_ntdll_module();
        if (TRACE_ON(relay)) RELAY_SetupDLL( ntdll_module );

        if ((status = load_dll( NULL, wow64_path, 0, &wm, FALSE )))
        {
            ERR( "could not load %s, status %lx\n", debugstr_w(wow64_path), status );
            NtTerminateProcess( GetCurrentProcess(), status );
        }
        wow64 = wm->ldr.DllBase;
#define GET_PTR(name) \
        if (!(p ## name = RtlFindExportedRoutineByName( wow64, #name ))) ERR( "failed to load %s\n", #name )

        GET_PTR( Wow64LdrpInitialize );
        GET_PTR( Wow64PrepareForException );
#undef GET_PTR
        imports_fixup_done = TRUE;
    }

    RtlLeaveCriticalSection( &loader_section );
    pWow64LdrpInitialize( context );
}


#else

void *Wow64Transition = NULL;

static void map_wow64cpu(void)
{
    SIZE_T size = 0;
    OBJECT_ATTRIBUTES attr;
    UNICODE_STRING string = RTL_CONSTANT_STRING( L"\\??\\C:\\windows\\sysnative\\wow64cpu.dll" );
    HANDLE file, section;
    IO_STATUS_BLOCK io;
    NTSTATUS status;

    InitializeObjectAttributes( &attr, &string, 0, NULL, NULL );
    if ((status = NtOpenFile( &file, GENERIC_READ | SYNCHRONIZE, &attr, &io, FILE_SHARE_READ,
                              FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE )))
    {
        WARN("failed to open wow64cpu, status %#lx\n", status);
        return;
    }
    if (!NtCreateSection( &section, STANDARD_RIGHTS_REQUIRED | SECTION_QUERY |
                          SECTION_MAP_READ | SECTION_MAP_EXECUTE,
                          NULL, NULL, PAGE_EXECUTE_READ, SEC_COMMIT, file ))
    {
        NtMapViewOfSection( section, NtCurrentProcess(), &Wow64Transition, 0,
                            0, NULL, &size, ViewShare, 0, PAGE_EXECUTE_READ );
        NtClose( section );
    }
    NtClose( file );
}

static void init_wow64( CONTEXT *context )
{
    PEB *peb = NtCurrentTeb()->Peb;
    PEB64 *peb64 = UlongToPtr( NtCurrentTeb64()->Peb );

    if (Wow64Transition) return;  /* already initialized */

    peb64->OSMajorVersion   = peb->OSMajorVersion;
    peb64->OSMinorVersion   = peb->OSMinorVersion;
    peb64->OSBuildNumber    = peb->OSBuildNumber;
    peb64->OSPlatformId     = peb->OSPlatformId;

#define SET_INIT_BLOCK(func) LdrSystemDllInitBlock.p ## func = PtrToUlong( &func )
    SET_INIT_BLOCK( KiUserApcDispatcher );
    SET_INIT_BLOCK( KiUserExceptionDispatcher );
    SET_INIT_BLOCK( LdrInitializeThunk );
    SET_INIT_BLOCK( LdrSystemDllInitBlock );
    SET_INIT_BLOCK( RtlUserThreadStart );
    SET_INIT_BLOCK( KiUserCallbackDispatcher );
    /* SET_INIT_BLOCK( RtlpQueryProcessDebugInformationRemote ); */
    /* SET_INIT_BLOCK( RtlpFreezeTimeBias ); */
    /* LdrSystemDllInitBlock.ntdll_handle */
#undef SET_INIT_BLOCK

    map_wow64cpu();
}
#endif


/* release some address space once dlls are loaded*/
static void release_address_space(void)
{
#ifndef _WIN64
    void *addr = (void *)1;
    SIZE_T size = 0;

    NtFreeVirtualMemory( GetCurrentProcess(), &addr, &size, MEM_RELEASE );
#endif
}

/******************************************************************
 *		loader_init
 *
 * Attach to all the loaded dlls.
 * If this is the first time, perform the full process initialization.
 */
void loader_init( CONTEXT *context, void **entry )
{
    static int attach_done;
    NTSTATUS status;
    ULONG_PTR cookie, port = 0;
    WINE_MODREF *wm;

    if (process_detaching) NtTerminateThread( GetCurrentThread(), 0 );

    if (NtCurrentTeb()->SkipLoaderInit) return;

    RtlEnterCriticalSection( &loader_section );

    if (!imports_fixup_done)
    {
        ANSI_STRING ctrl_routine = RTL_CONSTANT_STRING( "CtrlRoutine" );
        WINE_MODREF *kernel32;
        PEB *peb = NtCurrentTeb()->Peb;
        void *ntdll_module;
        unsigned int i;

        peb->LdrData            = &ldr;
        peb->FastPebLock        = &peb_lock;
        peb->TlsBitmap          = &tls_bitmap;
        peb->TlsExpansionBitmap = &tls_expansion_bitmap;
        peb->LoaderLock         = &loader_section;
        peb->ProcessHeap        = RtlCreateHeap( HEAP_GROWABLE, NULL, 0, 0, NULL, NULL );

        RtlInitializeBitMap( &tls_bitmap, peb->TlsBitmapBits, sizeof(peb->TlsBitmapBits) * 8 );
        RtlInitializeBitMap( &tls_expansion_bitmap, peb->TlsExpansionBitmapBits,
                             sizeof(peb->TlsExpansionBitmapBits) * 8 );
        /* TLS index 0 is always reserved, and wow64 reserves extra TLS entries */
        RtlSetBits( peb->TlsBitmap, 0, NtCurrentTeb()->WowTebOffset ? WOW64_TLS_MAX_NUMBER : 1 );
        RtlSetBits( peb->TlsBitmap, NTDLL_TLS_ERRNO, 1 );

        if (!(tls_dirs = RtlAllocateHeap( GetProcessHeap(), HEAP_ZERO_MEMORY, tls_module_count * sizeof(*tls_dirs) )))
            NtTerminateProcess( GetCurrentProcess(), STATUS_NO_MEMORY );

        for (i = 0; i < HASH_MAP_SIZE; i++)
            InitializeListHead( &hash_table[i] );

        init_user_process_params();
        load_global_options();
        version_init();
        open_known_dll_ntdir();

        default_load_path = peb->ProcessParameters->DllPath.Buffer;
        if (!default_load_path)
            get_dll_load_path( peb->ProcessParameters->ImagePathName.Buffer, NULL, dll_safe_mode, &default_load_path );

        if (NtCurrentTeb()->WowTebOffset) init_wow64( context );

        wm = build_main_module();
        ntdll_module = build_ntdll_module();
#ifdef __arm64ec__
        load_arm64ec_module();
        update_load_config( wm->ldr.DllBase );
#endif
        if (TRACE_ON(relay)) RELAY_SetupDLL( ntdll_module );

        if ((status = load_dll( NULL, L"kernel32.dll", 0, &kernel32, FALSE )) != STATUS_SUCCESS)
        {
            MESSAGE( "wine: could not load kernel32.dll, status %lx\n", status );
            NtTerminateProcess( GetCurrentProcess(), status );
        }
        node_kernel32 = kernel32->ldr.DdagNode;
        pBaseThreadInitThunk = RtlFindExportedRoutineByName( kernel32->ldr.DllBase, "BaseThreadInitThunk" );
        LdrGetProcedureAddress( kernel32->ldr.DllBase, &ctrl_routine, 0, (void **)&pCtrlRoutine );

        locale_init();
        if (needs_elevation())
            elevate_token();
        get_env_var( L"WINESYSTEMDLLPATH", 0, &system_dll_path );
        if (wm->ldr.Flags & LDR_COR_ILONLY)
            status = fixup_imports_ilonly( wm, NULL, entry );
        else
            status = fixup_imports( wm, NULL );

        if (status)
        {
            ERR( "Importing dlls for %s failed, status %lx\n",
                 debugstr_w(NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer), status );
            NtTerminateProcess( GetCurrentProcess(), status );
        }
        imports_fixup_done = TRUE;
    }
    else
    {
#ifdef _WIN64
        if (NtCurrentTeb()->WowTebOffset && !((ULONG_PTR)*entry >> 32)) init_wow64( context );
#endif
#ifdef __arm64ec__
        arm64ec_thread_init();
#endif

        if (NtCurrentTeb()->SkipThreadAttach)
        {
            /* The per-thread TLS array (TEB->ThreadLocalStoragePointer) is
             * initialized for every thread on Windows, regardless of the
             * skip-attach flag; the flag only skips the DLL_THREAD_ATTACH
             * notifications and the per-thread TLS callbacks.  A thread
             * running without the array would fault on its first static
             * TLS access in any PE module that uses one. */
            if ((status = alloc_thread_tls()) != STATUS_SUCCESS)
                NtTerminateThread( GetCurrentThread(), status );
            RtlLeaveCriticalSection( &loader_section );
            return;
        }

        wm = get_modref( NtCurrentTeb()->Peb->ImageBaseAddress );
    }

    NtCurrentTeb()->FlsSlots = fls_alloc_data();

    if (!attach_done)  /* first time around */
    {
        attach_done = 1;
        if ((status = alloc_thread_tls()) != STATUS_SUCCESS)
        {
            ERR( "TLS init  failed when loading %s, status %lx\n",
                 debugstr_w(NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer), status );
            NtTerminateProcess( GetCurrentProcess(), status );
        }
        wm->ldr.Flags |= LDR_PROCESS_ATTACHED;  /* don't try to attach again */
        if (wm->ldr.ActivationContext)
            RtlActivateActivationContext( 0, wm->ldr.ActivationContext, &cookie );

        if ((status = process_attach( node_ntdll, context ))
             || (status = process_attach( node_kernel32, context )))
        {
            ERR( "Initializing system dll for %s failed, status %lx\n",
                 debugstr_w(NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer), status );
            NtTerminateProcess( GetCurrentProcess(), status );
        }

        if ((status = walk_node_dependencies( wm->ldr.DdagNode, context, process_attach )))
        {
            if (last_failed_modref)
                ERR( "%s failed to initialize, aborting\n",
                     debugstr_w(last_failed_modref->ldr.BaseDllName.Buffer) + 1 );
            ERR( "Initializing dlls for %s failed, status %lx\n",
                 debugstr_w(NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer), status );
            NtTerminateProcess( GetCurrentProcess(), status );
        }
        release_address_space();
        if (wm->ldr.TlsIndex == -1) call_tls_callbacks( wm->ldr.DllBase, DLL_PROCESS_ATTACH );
        if (wm->ldr.ActivationContext) RtlDeactivateActivationContext( 0, cookie );

        NtQueryInformationProcess( GetCurrentProcess(), ProcessDebugPort, &port, sizeof(port), NULL );
        if (port) process_breakpoint();
    }
    else
    {
        if ((status = alloc_thread_tls()) != STATUS_SUCCESS)
            NtTerminateThread( GetCurrentThread(), status );
        thread_attach();
        if (wm->ldr.TlsIndex == -1) call_tls_callbacks( wm->ldr.DllBase, DLL_THREAD_ATTACH );
    }

    RtlLeaveCriticalSection( &loader_section );
}


/***********************************************************************
 *           RtlImageDirectoryEntryToData   (NTDLL.@)
 */
PVOID WINAPI RtlImageDirectoryEntryToData( HMODULE module, BOOL image, WORD dir, ULONG *size )
{
    const IMAGE_NT_HEADERS *nt;
    DWORD addr;

    if ((ULONG_PTR)module & 1) image = FALSE;  /* mapped as data file */
    module = (HMODULE)((ULONG_PTR)module & ~3);
    if (!(nt = RtlImageNtHeader( module ))) return NULL;
    if (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC)
    {
        const IMAGE_NT_HEADERS64 *nt64 = (const IMAGE_NT_HEADERS64 *)nt;

        if (dir >= nt64->OptionalHeader.NumberOfRvaAndSizes) return NULL;
        if (!(addr = nt64->OptionalHeader.DataDirectory[dir].VirtualAddress)) return NULL;
        *size = nt64->OptionalHeader.DataDirectory[dir].Size;
        if (image || addr < nt64->OptionalHeader.SizeOfHeaders) return (char *)module + addr;
    }
    else if (nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC)
    {
        const IMAGE_NT_HEADERS32 *nt32 = (const IMAGE_NT_HEADERS32 *)nt;

        if (dir >= nt32->OptionalHeader.NumberOfRvaAndSizes) return NULL;
        if (!(addr = nt32->OptionalHeader.DataDirectory[dir].VirtualAddress)) return NULL;
        *size = nt32->OptionalHeader.DataDirectory[dir].Size;
        if (image || addr < nt32->OptionalHeader.SizeOfHeaders) return (char *)module + addr;
    }
    else return NULL;

    /* not mapped as image, need to find the section containing the virtual address */
    return RtlImageRvaToVa( nt, module, addr, NULL );
}


/***********************************************************************
 *           RtlImageRvaToSection   (NTDLL.@)
 */
PIMAGE_SECTION_HEADER WINAPI RtlImageRvaToSection( const IMAGE_NT_HEADERS *nt,
                                                   HMODULE module, DWORD rva )
{
    int i;
    const IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION( nt );

    for (i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
    {
        if ((sec->VirtualAddress <= rva) && (sec->VirtualAddress + sec->SizeOfRawData > rva))
            return (PIMAGE_SECTION_HEADER)sec;
    }
    return NULL;
}


/***********************************************************************
 *           RtlImageRvaToVa   (NTDLL.@)
 */
PVOID WINAPI RtlImageRvaToVa( const IMAGE_NT_HEADERS *nt, HMODULE module,
                              DWORD rva, IMAGE_SECTION_HEADER **section )
{
    IMAGE_SECTION_HEADER *sec;

    if (section && *section)  /* try this section first */
    {
        sec = *section;
        if ((sec->VirtualAddress <= rva) && (sec->VirtualAddress + sec->SizeOfRawData > rva))
            goto found;
    }
    if (!(sec = RtlImageRvaToSection( nt, module, rva ))) return NULL;
 found:
    if (section) *section = sec;
    return (char *)module + sec->PointerToRawData + (rva - sec->VirtualAddress);
}


/***********************************************************************
 *           RtlAddressInSectionTable   (NTDLL.@)
 */
PVOID WINAPI RtlAddressInSectionTable( const IMAGE_NT_HEADERS *nt, HMODULE module,
                                       DWORD rva )
{
    return RtlImageRvaToVa( nt, module, rva, NULL );
}

/***********************************************************************
 *           RtlPcToFileHeader   (NTDLL.@)
 */
PVOID WINAPI RtlPcToFileHeader( PVOID pc, PVOID *address )
{
    LDR_DATA_TABLE_ENTRY *module;
    PVOID ret = NULL;

    RtlEnterCriticalSection( &loader_section );
    if (!LdrFindEntryForAddress( pc, &module )) ret = module->DllBase;
    RtlLeaveCriticalSection( &loader_section );
    *address = ret;
    return ret;
}


/****************************************************************************
 *		LdrGetDllDirectory  (NTDLL.@)
 */
NTSTATUS WINAPI LdrGetDllDirectory( UNICODE_STRING *dir )
{
    NTSTATUS status = STATUS_SUCCESS;

    RtlEnterCriticalSection( &dlldir_section );
    dir->Length = dll_directory.Length + sizeof(WCHAR);
    if (dir->MaximumLength >= dir->Length) RtlCopyUnicodeString( dir, &dll_directory );
    else
    {
        status = STATUS_BUFFER_TOO_SMALL;
        if (dir->MaximumLength) dir->Buffer[0] = 0;
    }
    RtlLeaveCriticalSection( &dlldir_section );
    return status;
}


/****************************************************************************
 *		LdrSetDllDirectory  (NTDLL.@)
 */
NTSTATUS WINAPI LdrSetDllDirectory( const UNICODE_STRING *dir )
{
    NTSTATUS status = STATUS_SUCCESS;
    UNICODE_STRING new;

    if (!dir->Buffer) RtlInitUnicodeString( &new, NULL );
    else if ((status = RtlDuplicateUnicodeString( 1, dir, &new ))) return status;

    RtlEnterCriticalSection( &dlldir_section );
    RtlFreeUnicodeString( &dll_directory );
    dll_directory = new;
    RtlLeaveCriticalSection( &dlldir_section );
    return status;
}


/****************************************************************************
 *		LdrAddDllDirectory  (NTDLL.@)
 */
NTSTATUS WINAPI LdrAddDllDirectory( const UNICODE_STRING *dir, void **cookie )
{
    FILE_BASIC_INFORMATION info;
    UNICODE_STRING nt_name;
    NTSTATUS status;
    OBJECT_ATTRIBUTES attr;
    DWORD len;
    struct dll_dir_entry *ptr;
    RTL_PATH_TYPE type = RtlDetermineDosPathNameType_U( dir->Buffer );

    if (type != RtlPathTypeRooted && type != RtlPathTypeDriveAbsolute && type != RtlPathTypeUncAbsolute && type != RtlPathTypeLocalDevice)
        return STATUS_INVALID_PARAMETER;

    status = RtlDosPathNameToNtPathName_U_WithStatus( dir->Buffer, &nt_name, NULL, NULL );
    if (status) return status;
    len = nt_name.Length / sizeof(WCHAR);
    if (!(ptr = RtlAllocateHeap( GetProcessHeap(), 0, offsetof(struct dll_dir_entry, dir[++len] ))))
        return STATUS_NO_MEMORY;
    memcpy( ptr->dir, nt_name.Buffer, len * sizeof(WCHAR) );

    InitializeObjectAttributes( &attr, &nt_name, OBJ_CASE_INSENSITIVE, 0, NULL );
    status = NtQueryAttributesFile( &attr, &info );
    RtlFreeUnicodeString( &nt_name );

    if (!status)
    {
        TRACE( "%s\n", debugstr_w( ptr->dir ));
        RtlEnterCriticalSection( &dlldir_section );
        list_add_head( &dll_dir_list, &ptr->entry );
        RtlLeaveCriticalSection( &dlldir_section );
        *cookie = ptr;
    }
    else RtlFreeHeap( GetProcessHeap(), 0, ptr );
    return status;
}


/****************************************************************************
 *		LdrRemoveDllDirectory  (NTDLL.@)
 */
NTSTATUS WINAPI LdrRemoveDllDirectory( void *cookie )
{
    struct dll_dir_entry *ptr = cookie;

    TRACE( "%s\n", debugstr_w( ptr->dir ));

    RtlEnterCriticalSection( &dlldir_section );
    list_remove( &ptr->entry );
    RtlFreeHeap( GetProcessHeap(), 0, ptr );
    RtlLeaveCriticalSection( &dlldir_section );
    return STATUS_SUCCESS;
}


/*************************************************************************
 *		LdrSetDefaultDllDirectories  (NTDLL.@)
 */
NTSTATUS WINAPI LdrSetDefaultDllDirectories( ULONG flags )
{
    /* LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR doesn't make sense in default dirs */
    const ULONG load_library_search_flags = (LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
                                             LOAD_LIBRARY_SEARCH_USER_DIRS |
                                             LOAD_LIBRARY_SEARCH_SYSTEM32 |
                                             LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);

    if (!flags || (flags & ~load_library_search_flags)) return STATUS_INVALID_PARAMETER;
    default_search_flags = flags;
    return STATUS_SUCCESS;
}


/******************************************************************
 *		LdrGetDllPath  (NTDLL.@)
 */
NTSTATUS WINAPI LdrGetDllPath( PCWSTR module, ULONG flags, PWSTR *path, PWSTR *unknown )
{
    NTSTATUS status;
    const ULONG load_library_search_flags = (LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                             LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
                                             LOAD_LIBRARY_SEARCH_USER_DIRS |
                                             LOAD_LIBRARY_SEARCH_SYSTEM32 |
                                             LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);

    if (flags & LOAD_WITH_ALTERED_SEARCH_PATH)
    {
        if (flags & load_library_search_flags) return STATUS_INVALID_PARAMETER;
        if (default_search_flags) flags |= default_search_flags | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR;
    }
    else if (!(flags & load_library_search_flags)) flags |= default_search_flags;

    RtlEnterCriticalSection( &dlldir_section );

    if (flags & load_library_search_flags)
    {
        status = get_dll_load_path_search_flags( module, flags, path );
    }
    else
    {
        const WCHAR *dlldir = dll_directory.Length ? dll_directory.Buffer : NULL;
        if (!(flags & LOAD_WITH_ALTERED_SEARCH_PATH) || !wcschr( module, L'\\' ))
            module = NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer;
        status = get_dll_load_path( module, dlldir, dll_safe_mode, path );
    }

    RtlLeaveCriticalSection( &dlldir_section );
    *unknown = NULL;
    return status;
}


/*************************************************************************
 *		RtlSetSearchPathMode (NTDLL.@)
 */
NTSTATUS WINAPI RtlSetSearchPathMode( ULONG flags )
{
    int val;

    switch (flags)
    {
    case BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE:
        val = 1;
        break;
    case BASE_SEARCH_PATH_DISABLE_SAFE_SEARCHMODE:
        val = 0;
        break;
    case BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE | BASE_SEARCH_PATH_PERMANENT:
        InterlockedExchange( &path_safe_mode, 2 );
        return STATUS_SUCCESS;
    default:
        return STATUS_INVALID_PARAMETER;
    }

    for (;;)
    {
        LONG prev = path_safe_mode;
        if (prev == 2) break;  /* permanently set */
        if (InterlockedCompareExchange( &path_safe_mode, val, prev ) == prev) return STATUS_SUCCESS;
    }
    return STATUS_ACCESS_DENIED;
}


/******************************************************************
 *           RtlGetExePath   (NTDLL.@)
 */
NTSTATUS WINAPI RtlGetExePath( PCWSTR name, PWSTR *path )
{
    const WCHAR *dlldir = L".";
    const WCHAR *module = NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer;

    /* same check as NeedCurrentDirectoryForExePathW */
    if (!wcschr( name, '\\' ))
    {
        UNICODE_STRING name = RTL_CONSTANT_STRING( L"NoDefaultCurrentDirectoryInExePath" ), value = { 0 };

        if (RtlQueryEnvironmentVariable_U( NULL, &name, &value ) != STATUS_VARIABLE_NOT_FOUND)
            dlldir = L"";
    }
    return get_dll_load_path( module, dlldir, FALSE, path );
}


/******************************************************************
 *           RtlGetSearchPath   (NTDLL.@)
 */
NTSTATUS WINAPI RtlGetSearchPath( PWSTR *path )
{
    const WCHAR *module = NtCurrentTeb()->Peb->ProcessParameters->ImagePathName.Buffer;
    return get_dll_load_path( module, NULL, path_safe_mode, path );
}


/******************************************************************
 *           RtlReleasePath   (NTDLL.@)
 */
void WINAPI RtlReleasePath( PWSTR path )
{
    RtlFreeHeap( GetProcessHeap(), 0, path );
}


/*********************************************************************
 *           ApiSetQueryApiSetPresence   (NTDLL.@)
 */
NTSTATUS WINAPI ApiSetQueryApiSetPresence( const UNICODE_STRING *name, BOOLEAN *present )
{
    const API_SET_NAMESPACE *map = NtCurrentTeb()->Peb->ApiSetMap;
    const API_SET_NAMESPACE_ENTRY *entry;
    UNICODE_STRING str;

    *present = (!get_apiset_entry( map, name->Buffer, name->Length / sizeof(WCHAR), &entry ) &&
                !get_apiset_target( map, entry, NULL, &str ));
    return STATUS_SUCCESS;
}


/*********************************************************************
 *           ApiSetQueryApiSetPresenceEx   (NTDLL.@)
 */
NTSTATUS WINAPI ApiSetQueryApiSetPresenceEx( const UNICODE_STRING *name, BOOLEAN *in_schema, BOOLEAN *present )
{
    const API_SET_NAMESPACE *map = NtCurrentTeb()->Peb->ApiSetMap;
    const API_SET_NAMESPACE_ENTRY *entry;
    NTSTATUS status;
    UNICODE_STRING str;
    ULONG i, len = name->Length / sizeof(WCHAR);

    /* extension not allowed */
    for (i = 0; i < len; i++) if (name->Buffer[i] == '.') return STATUS_INVALID_PARAMETER;

    status = get_apiset_entry( map, name->Buffer, len, &entry );
    if (status == STATUS_APISET_NOT_PRESENT)
    {
        *in_schema = *present = FALSE;
        return STATUS_SUCCESS;
    }
    if (status) return status;

    /* the name must match exactly */
    *in_schema = (entry->NameLength == name->Length &&
                  !wcsnicmp( (WCHAR *)((char *)map + entry->NameOffset), name->Buffer, len ));
    *present = *in_schema && !get_apiset_target( map, entry, NULL, &str );
    return STATUS_SUCCESS;
}


/******************************************************************
 *		DllMain   (NTDLL.@)
 */
BOOL WINAPI DllMain( HINSTANCE inst, DWORD reason, LPVOID reserved )
{
    if (reason == DLL_PROCESS_ATTACH) LdrDisableThreadCalloutsForDll( inst );
    return TRUE;
}
