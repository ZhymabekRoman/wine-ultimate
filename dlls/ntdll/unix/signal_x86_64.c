/*
 * x86-64 signal handling routines
 *
 * Copyright 1999, 2005 Alexandre Julliard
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

#if 0
#pragma makedep unix
#endif

#ifdef __x86_64__

#include "config.h"

#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#ifdef HAVE_LINK_H
# include <link.h>
#endif
#ifdef HAVE_MACHINE_SYSARCH_H
# include <machine/sysarch.h>
#endif
#ifdef HAVE_SYS_AUXV_H
# include <sys/auxv.h>
#endif
#ifdef HAVE_SYS_PARAM_H
# include <sys/param.h>
#endif
#ifdef HAVE_SYS_PRCTL_H
# include <sys/prctl.h>
#endif
#ifdef HAVE_SYSCALL_H
# include <syscall.h>
#else
# ifdef HAVE_SYS_SYSCALL_H
#  include <sys/syscall.h>
# endif
#endif
#ifdef HAVE_SYS_SIGNAL_H
# include <sys/signal.h>
#endif
#ifdef HAVE_SYS_UCONTEXT_H
# include <sys/ucontext.h>
#endif
#ifdef __APPLE__
# include <mach/mach.h>
/* _thread_set_tsd_base is private API for setting GSBASE, added in macOS 10.12.
 * It's a small thunk that sets %eax, zeroes %esi, and does the syscall (which clobbers
 * %rcx and %r11).
 * See https://github.com/apple-oss-distributions/xnu/blob/main/libsyscall/custom/custom.s
 * or libsystem_kernel.dylib.
 * Note that the dispatchers do the syscall directly to avoid using the stack.
 */
extern void _thread_set_tsd_base(uint64_t);
#endif

#include "ntstatus.h"
#include "windef.h"
#include "winternl.h"
#include "ddk/wdm.h"
#include "wine/list.h"
#include "wine/asm.h"
#include "unix_private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(unwind);
WINE_DECLARE_DEBUG_CHANNEL(seh);

#include "dwarf.h"

static USHORT cs32_sel;  /* selector for %cs in 32-bit mode */
static USHORT cs64_sel;  /* selector for %cs in 64-bit mode */
static USHORT ds64_sel;  /* selector for %ds/%es/%ss in 64-bit mode */
static USHORT fs32_sel;  /* selector for %fs in 32-bit mode */

/***********************************************************************
 * signal context platform-specific definitions
 */
#ifdef linux

#include <asm/prctl.h>
static inline int arch_prctl( int func, void *ptr ) { return syscall( __NR_arch_prctl, func, ptr ); }

extern int alloc_fs_sel( int sel, void *base );
__ASM_GLOBAL_FUNC( alloc_fs_sel,
                   /* switch to 32-bit stack */
                   "pushq %rbx\n\t"
                   "pushq %r12\n\t"
                   "movq %rsp,%r12\n\t"
                   "movl 0x4(%rsi),%esp\n\t"  /* Tib.StackBase */
                   "subl $0x20,%esp\n\t"
                   /* setup modify_ldt struct on 32-bit stack */
                   "movl %edi,(%rsp)\n\t"     /* entry_number */
                   "movl %esi,4(%rsp)\n\t"    /* base */
                   "movl $~0,8(%rsp)\n\t"     /* limit */
                   "movl $0x41,12(%rsp)\n\t"  /* seg_32bit | usable */
                   /* invoke 32-bit syscall */
                   "movl %esp,%ebx\n\t"
                   "movl $0xf3,%eax\n\t"      /* SYS_set_thread_area */
                   "int $0x80\n\t"
                   /* restore stack */
                   "movl (%rsp),%eax\n\t"     /* entry_number */
                   "leal 0x3(,%eax,8),%eax\n\t"  /* make GDT selector */
                   "movq %r12,%rsp\n\t"
                   "popq %r12\n\t"
                   "popq %rbx\n\t"
                   "ret" );

struct modify_ldt_s
{
    unsigned int  entry_number;
    unsigned int  base_addr;
    unsigned int  limit;
    unsigned int  seg_32bit : 1;
    unsigned int  contents : 2;
    unsigned int  read_exec_only : 1;
    unsigned int  limit_in_pages : 1;
    unsigned int  seg_not_present : 1;
    unsigned int  usable : 1;
    unsigned int  garbage : 25;
};

extern int modify_ldt( struct modify_ldt_s *ldt );
__ASM_GLOBAL_FUNC( modify_ldt,
                   /* switch to 32-bit stack */
                   "pushq %rbx\n\t"
                   "pushq %r12\n\t"
                   "movq %rsp,%r12\n\t"
                   "movq %gs:0x30,%rax\n\t"
                   "leal 0x2000(%eax),%esp\n\t"  /* teb32 */
                   /* copy modify_ldt struct to 32-bit stack */
                   "pushq 8(%rdi)\n\t"
                   "pushq 0(%rdi)\n\t"
                   /* invoke 32-bit syscall */
                   "movl $0x7b,%eax\n\t"  /* SYS_modify_ldt */
                   "movl $0x11,%ebx\n\t"  /* func */
                   "movl %esp,%ecx\n\t"   /* ldt_ptr */
                   "movl $0x10,%edx\n\t"  /* sizeof(*ldt_ptr) */
                   "int $0x80\n\t"
                   /* restore stack */
                   "movq %r12,%rsp\n\t"
                   "popq %r12\n\t"
                   "popq %rbx\n\t"
                   "ret" );

#ifndef PR_SET_SYSCALL_USER_DISPATCH
#define PR_SET_SYSCALL_USER_DISPATCH 59
#define PR_SYS_DISPATCH_OFF          0
#define PR_SYS_DISPATCH_ON           1
#endif

#ifndef FP_XSTATE_MAGIC1
#define FP_XSTATE_MAGIC1 0x46505853
#endif

#define RAX_sig(context)     ((context)->uc_mcontext.gregs[REG_RAX])
#define RBX_sig(context)     ((context)->uc_mcontext.gregs[REG_RBX])
#define RCX_sig(context)     ((context)->uc_mcontext.gregs[REG_RCX])
#define RDX_sig(context)     ((context)->uc_mcontext.gregs[REG_RDX])
#define RSI_sig(context)     ((context)->uc_mcontext.gregs[REG_RSI])
#define RDI_sig(context)     ((context)->uc_mcontext.gregs[REG_RDI])
#define RBP_sig(context)     ((context)->uc_mcontext.gregs[REG_RBP])
#define R8_sig(context)      ((context)->uc_mcontext.gregs[REG_R8])
#define R9_sig(context)      ((context)->uc_mcontext.gregs[REG_R9])
#define R10_sig(context)     ((context)->uc_mcontext.gregs[REG_R10])
#define R11_sig(context)     ((context)->uc_mcontext.gregs[REG_R11])
#define R12_sig(context)     ((context)->uc_mcontext.gregs[REG_R12])
#define R13_sig(context)     ((context)->uc_mcontext.gregs[REG_R13])
#define R14_sig(context)     ((context)->uc_mcontext.gregs[REG_R14])
#define R15_sig(context)     ((context)->uc_mcontext.gregs[REG_R15])
#define CS_sig(context)      (*((WORD *)&(context)->uc_mcontext.gregs[REG_CSGSFS] + 0))
#define GS_sig(context)      (*((WORD *)&(context)->uc_mcontext.gregs[REG_CSGSFS] + 1))
#define FS_sig(context)      (*((WORD *)&(context)->uc_mcontext.gregs[REG_CSGSFS] + 2))
#define SS_sig(context)      (*((WORD *)&(context)->uc_mcontext.gregs[REG_CSGSFS] + 3))
#define RSP_sig(context)     ((context)->uc_mcontext.gregs[REG_RSP])
#define RIP_sig(context)     ((context)->uc_mcontext.gregs[REG_RIP])
#define EFL_sig(context)     ((context)->uc_mcontext.gregs[REG_EFL])
#define TRAP_sig(context)    ((context)->uc_mcontext.gregs[REG_TRAPNO])
#define ERROR_sig(context)   ((context)->uc_mcontext.gregs[REG_ERR])
#define FPU_sig(context)     ((void *)((context)->uc_mcontext.fpregs))
#define XState_sig(fpu)      (((unsigned int *)((XMM_SAVE_AREA32 *)fpu)->Reserved4)[12] == FP_XSTATE_MAGIC1 ? (XSAVE_AREA_HEADER *)(((XMM_SAVE_AREA32 *)fpu) + 1) : NULL)

#elif defined(__FreeBSD__) || defined (__FreeBSD_kernel__)

#include <machine/segments.h>
#include <machine/trap.h>

#define RAX_sig(context)     ((context)->uc_mcontext.mc_rax)
#define RBX_sig(context)     ((context)->uc_mcontext.mc_rbx)
#define RCX_sig(context)     ((context)->uc_mcontext.mc_rcx)
#define RDX_sig(context)     ((context)->uc_mcontext.mc_rdx)
#define RSI_sig(context)     ((context)->uc_mcontext.mc_rsi)
#define RDI_sig(context)     ((context)->uc_mcontext.mc_rdi)
#define RBP_sig(context)     ((context)->uc_mcontext.mc_rbp)
#define R8_sig(context)      ((context)->uc_mcontext.mc_r8)
#define R9_sig(context)      ((context)->uc_mcontext.mc_r9)
#define R10_sig(context)     ((context)->uc_mcontext.mc_r10)
#define R11_sig(context)     ((context)->uc_mcontext.mc_r11)
#define R12_sig(context)     ((context)->uc_mcontext.mc_r12)
#define R13_sig(context)     ((context)->uc_mcontext.mc_r13)
#define R14_sig(context)     ((context)->uc_mcontext.mc_r14)
#define R15_sig(context)     ((context)->uc_mcontext.mc_r15)
#define CS_sig(context)      ((context)->uc_mcontext.mc_cs)
#define DS_sig(context)      ((context)->uc_mcontext.mc_ds)
#define ES_sig(context)      ((context)->uc_mcontext.mc_es)
#define FS_sig(context)      ((context)->uc_mcontext.mc_fs)
#define GS_sig(context)      ((context)->uc_mcontext.mc_gs)
#define SS_sig(context)      ((context)->uc_mcontext.mc_ss)
#define EFL_sig(context)     ((context)->uc_mcontext.mc_rflags)
#define RIP_sig(context)     ((context)->uc_mcontext.mc_rip)
#define RSP_sig(context)     ((context)->uc_mcontext.mc_rsp)
#define TRAP_sig(context)    ((context)->uc_mcontext.mc_trapno)
#define ERROR_sig(context)   ((context)->uc_mcontext.mc_err)
#define FPU_sig(context)     ((void *)((context)->uc_mcontext.mc_fpstate))
#define XState_sig(context)  NULL

#elif defined(__NetBSD__)

#define RAX_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RAX])
#define RBX_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RBX])
#define RCX_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RCX])
#define RDX_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RDX])
#define RSI_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RSI])
#define RDI_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RDI])
#define RBP_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RBP])
#define R8_sig(context)     ((context)->uc_mcontext.__gregs[_REG_R8])
#define R9_sig(context)     ((context)->uc_mcontext.__gregs[_REG_R9])
#define R10_sig(context)    ((context)->uc_mcontext.__gregs[_REG_R10])
#define R11_sig(context)    ((context)->uc_mcontext.__gregs[_REG_R11])
#define R12_sig(context)    ((context)->uc_mcontext.__gregs[_REG_R12])
#define R13_sig(context)    ((context)->uc_mcontext.__gregs[_REG_R13])
#define R14_sig(context)    ((context)->uc_mcontext.__gregs[_REG_R14])
#define R15_sig(context)    ((context)->uc_mcontext.__gregs[_REG_R15])
#define CS_sig(context)     ((context)->uc_mcontext.__gregs[_REG_CS])
#define DS_sig(context)     ((context)->uc_mcontext.__gregs[_REG_DS])
#define ES_sig(context)     ((context)->uc_mcontext.__gregs[_REG_ES])
#define FS_sig(context)     ((context)->uc_mcontext.__gregs[_REG_FS])
#define GS_sig(context)     ((context)->uc_mcontext.__gregs[_REG_GS])
#define SS_sig(context)     ((context)->uc_mcontext.__gregs[_REG_SS])
#define EFL_sig(context)    ((context)->uc_mcontext.__gregs[_REG_RFL])
#define RIP_sig(context)    (*((unsigned long*)&(context)->uc_mcontext.__gregs[_REG_RIP]))
#define RSP_sig(context)    (*((unsigned long*)&(context)->uc_mcontext.__gregs[_REG_URSP]))
#define TRAP_sig(context)   ((context)->uc_mcontext.__gregs[_REG_TRAPNO])
#define ERROR_sig(context)  ((context)->uc_mcontext.__gregs[_REG_ERR])
#define FPU_sig(context)    ((void *)((context)->uc_mcontext.__fpregs))
#define XState_sig(context) NULL

#elif defined (__APPLE__)

#include <i386/user_ldt.h>

#define RAX_sig(context)     ((context)->uc_mcontext->__ss.__rax)
#define RBX_sig(context)     ((context)->uc_mcontext->__ss.__rbx)
#define RCX_sig(context)     ((context)->uc_mcontext->__ss.__rcx)
#define RDX_sig(context)     ((context)->uc_mcontext->__ss.__rdx)
#define RSI_sig(context)     ((context)->uc_mcontext->__ss.__rsi)
#define RDI_sig(context)     ((context)->uc_mcontext->__ss.__rdi)
#define RBP_sig(context)     ((context)->uc_mcontext->__ss.__rbp)
#define R8_sig(context)      ((context)->uc_mcontext->__ss.__r8)
#define R9_sig(context)      ((context)->uc_mcontext->__ss.__r9)
#define R10_sig(context)     ((context)->uc_mcontext->__ss.__r10)
#define R11_sig(context)     ((context)->uc_mcontext->__ss.__r11)
#define R12_sig(context)     ((context)->uc_mcontext->__ss.__r12)
#define R13_sig(context)     ((context)->uc_mcontext->__ss.__r13)
#define R14_sig(context)     ((context)->uc_mcontext->__ss.__r14)
#define R15_sig(context)     ((context)->uc_mcontext->__ss.__r15)
#define CS_sig(context)      ((context)->uc_mcontext->__ss.__cs)
#define FS_sig(context)      ((context)->uc_mcontext->__ss.__fs)
#define GS_sig(context)      ((context)->uc_mcontext->__ss.__gs)
#define EFL_sig(context)     ((context)->uc_mcontext->__ss.__rflags)
#define RIP_sig(context)     ((context)->uc_mcontext->__ss.__rip)
#define RSP_sig(context)     ((context)->uc_mcontext->__ss.__rsp)
#define TRAP_sig(context)    ((context)->uc_mcontext->__es.__trapno)
#define ERROR_sig(context)   ((context)->uc_mcontext->__es.__err)

/* Once a custom LDT is installed (i.e. Wow64), mcontext will point to a
 * larger '_full' struct which includes DS, ES, SS, and GSbase.
 * This changes the offset of the FPU state.
 * Checking mcsize is the only way to determine which mcontext is in use.
 */
static inline void *FPU_sig( const ucontext_t *context )
{
    if (context->uc_mcsize == sizeof(_STRUCT_MCONTEXT64_FULL) ||
        context->uc_mcsize == sizeof(_STRUCT_MCONTEXT_AVX64_FULL) ||
        context->uc_mcsize == sizeof(_STRUCT_MCONTEXT_AVX512_64_FULL))
    {
        return &((_STRUCT_MCONTEXT64_FULL *)context->uc_mcontext)->__fs.__fpu_fcw;
    }
    return &(context)->uc_mcontext->__fs.__fpu_fcw;
}

static inline const WORD *SS_sig_ptr( const ucontext_t *context )
{
    if (context->uc_mcsize == sizeof(_STRUCT_MCONTEXT64_FULL) ||
        context->uc_mcsize == sizeof(_STRUCT_MCONTEXT_AVX64_FULL) ||
        context->uc_mcsize == sizeof(_STRUCT_MCONTEXT_AVX512_64_FULL))
    {
        return (WORD *)&((_STRUCT_MCONTEXT64_FULL *)context->uc_mcontext)->__ss.__ss;
    }
    return &ds64_sel;
}
#define SS_sig(context) (*SS_sig_ptr(context))

#define XState_sig(context)  NULL

#else
#error You must define the signal context functions for your platform
#endif

enum i386_trap_code
{
#if defined(__FreeBSD__) || defined (__FreeBSD_kernel__) || defined(__NetBSD__) || defined(__OpenBSD__) || defined(__DragonFly__)
    TRAP_x86_DIVIDE     = T_DIVIDE,     /* Division by zero exception */
    TRAP_x86_TRCTRAP    = T_TRCTRAP,    /* Single-step exception */
    TRAP_x86_NMI        = T_NMI,        /* NMI interrupt */
    TRAP_x86_BPTFLT     = T_BPTFLT,     /* Breakpoint exception */
    TRAP_x86_OFLOW      = T_OFLOW,      /* Overflow exception */
    TRAP_x86_BOUND      = T_BOUND,      /* Bound range exception */
    TRAP_x86_PRIVINFLT  = T_PRIVINFLT,  /* Invalid opcode exception */
    TRAP_x86_DNA        = T_DNA,        /* Device not available exception */
    TRAP_x86_DOUBLEFLT  = T_DOUBLEFLT,  /* Double fault exception */
    TRAP_x86_FPOPFLT    = T_FPOPFLT,    /* Coprocessor segment overrun */
    TRAP_x86_TSSFLT     = T_TSSFLT,     /* Invalid TSS exception */
    TRAP_x86_SEGNPFLT   = T_SEGNPFLT,   /* Segment not present exception */
    TRAP_x86_STKFLT     = T_STKFLT,     /* Stack fault */
    TRAP_x86_PROTFLT    = T_PROTFLT,    /* General protection fault */
    TRAP_x86_PAGEFLT    = T_PAGEFLT,    /* Page fault */
    TRAP_x86_ARITHTRAP  = T_ARITHTRAP,  /* Floating point exception */
    TRAP_x86_ALIGNFLT   = T_ALIGNFLT,   /* Alignment check exception */
    TRAP_x86_MCHK       = T_MCHK,       /* Machine check exception */
    TRAP_x86_CACHEFLT   = T_XMMFLT      /* Cache flush exception */
#else
    TRAP_x86_DIVIDE     = 0,   /* Division by zero exception */
    TRAP_x86_TRCTRAP    = 1,   /* Single-step exception */
    TRAP_x86_NMI        = 2,   /* NMI interrupt */
    TRAP_x86_BPTFLT     = 3,   /* Breakpoint exception */
    TRAP_x86_OFLOW      = 4,   /* Overflow exception */
    TRAP_x86_BOUND      = 5,   /* Bound range exception */
    TRAP_x86_PRIVINFLT  = 6,   /* Invalid opcode exception */
    TRAP_x86_DNA        = 7,   /* Device not available exception */
    TRAP_x86_DOUBLEFLT  = 8,   /* Double fault exception */
    TRAP_x86_FPOPFLT    = 9,   /* Coprocessor segment overrun */
    TRAP_x86_TSSFLT     = 10,  /* Invalid TSS exception */
    TRAP_x86_SEGNPFLT   = 11,  /* Segment not present exception */
    TRAP_x86_STKFLT     = 12,  /* Stack fault */
    TRAP_x86_PROTFLT    = 13,  /* General protection fault */
    TRAP_x86_PAGEFLT    = 14,  /* Page fault */
    TRAP_x86_ARITHTRAP  = 16,  /* Floating point exception */
    TRAP_x86_ALIGNFLT   = 17,  /* Alignment check exception */
    TRAP_x86_MCHK       = 18,  /* Machine check exception */
    TRAP_x86_CACHEFLT   = 19   /* Cache flush exception */
#endif
};

struct machine_frame
{
    ULONG64 rip;
    ULONG64 cs;
    ULONG64 eflags;
    ULONG64 rsp;
    ULONG64 ss;
};

/* stack layout when calling KiUserExceptionDispatcher */
struct exc_stack_layout
{
    CONTEXT              context;        /* 000 */
    CONTEXT_EX           context_ex;     /* 4d0 */
    EXCEPTION_RECORD     rec;            /* 4f0 */
    ULONG64              align;          /* 588 */
    struct machine_frame machine_frame;  /* 590 */
    ULONG64              align2;         /* 5b8 */
};
C_ASSERT( offsetof(struct exc_stack_layout, rec) == 0x4f0 );
C_ASSERT( offsetof(struct exc_stack_layout, machine_frame) == 0x590 );
C_ASSERT( sizeof(struct exc_stack_layout) == 0x5c0 );

/* stack layout when calling KiUserApcDispatcher */
struct apc_stack_layout
{
    CONTEXT              context;        /* 000 */
    CONTEXT_EX           context_ex;     /* 4d0 */
    KCONTINUE_ARGUMENT   continue_arg;   /* 4f0 */
    ULONG64              align1;         /* 508 */
    APC_CALLBACK_DATA    callback_data;  /* 510 */
    struct machine_frame machine_frame;  /* 530 */
    ULONG64              align2;         /* 558 */
};
C_ASSERT( offsetof(struct apc_stack_layout, continue_arg) == 0x4f0 );
C_ASSERT( offsetof(struct apc_stack_layout, machine_frame) == 0x530 );
C_ASSERT( sizeof(struct apc_stack_layout) == 0x560 );

/* stack layout when calling KiUserCallbackDispatcher */
struct callback_stack_layout
{
    ULONG64              padding[4];     /* 000 parameter space for called function */
    void                *args;           /* 020 arguments */
    ULONG                len;            /* 028 arguments len */
    ULONG                id;             /* 02c function id */
    struct machine_frame machine_frame;  /* 030 machine frame */
    BYTE                 args_data[0];   /* 058 copied argument data */
};
C_ASSERT( offsetof(struct callback_stack_layout, machine_frame) == 0x30 );
C_ASSERT( sizeof(struct callback_stack_layout) == 0x58 );

#define RESTORE_FLAGS_INSTRUMENTATION          0x00010000
#define RESTORE_FLAGS_INCOMPLETE_FRAME_CONTEXT 0x00020000

struct syscall_frame
{
    ULONG64               rax;           /* 0000 */
    ULONG64               rbx;           /* 0008 */
    ULONG64               rcx;           /* 0010 */
    ULONG64               rdx;           /* 0018 */
    ULONG64               rsi;           /* 0020 */
    ULONG64               rdi;           /* 0028 */
    ULONG64               r8;            /* 0030 */
    ULONG64               r9;            /* 0038 */
    ULONG64               r10;           /* 0040 */
    ULONG64               r11;           /* 0048 */
    ULONG64               r12;           /* 0050 */
    ULONG64               r13;           /* 0058 */
    ULONG64               r14;           /* 0060 */
    ULONG64               r15;           /* 0068 */
    ULONG64               rip;           /* 0070 */
    ULONG64               cs;            /* 0078 */
    ULONG64               eflags;        /* 0080 */
    ULONG64               rsp;           /* 0088 */
    ULONG64               ss;            /* 0090 */
    ULONG64               rbp;           /* 0098 */
    struct syscall_frame *prev_frame;    /* 00a0 */
    void                 *syscall_cfa;   /* 00a8 */
    DWORD                 syscall_id;    /* 00b0 */
    DWORD                 restore_flags; /* 00b4 */
    DWORD                 align[2];      /* 00b8 */
    XSAVE_FORMAT          xsave;         /* 00c0 */
    DECLSPEC_ALIGN(64) XSAVE_AREA_HEADER xstate;    /* 02c0 */
};

C_ASSERT( offsetof( struct syscall_frame, xsave ) == 0xc0 );
C_ASSERT( offsetof( struct syscall_frame, xstate ) == 0x2c0 );
C_ASSERT( sizeof( struct syscall_frame ) == 0x300);

struct amd64_thread_data
{
    DWORD_PTR             dr0;           /* 02f0 debug registers */
    DWORD_PTR             dr1;           /* 02f8 */
    DWORD_PTR             dr2;           /* 0300 */
    DWORD_PTR             dr3;           /* 0308 */
    DWORD_PTR             dr6;           /* 0310 */
    DWORD_PTR             dr7;           /* 0318 */
    void                 *pthread_teb;   /* 0320 thread data for pthread */
    DWORD_PTR             frame_size;    /* 0328 syscall frame size including xstate */
    void                **instrumentation_callback; /* 0330 */
    DWORD                 fs;            /* 0338 WOW TEB selector */
    DWORD                 mxcsr;         /* 033c Unix-side mxcsr register */
    char                  syscall_dispatch; /* 0340 */
};

C_ASSERT( sizeof(struct amd64_thread_data) <= sizeof(((struct teb_data *)0)->cpu_data) );
C_ASSERT( offsetof( TEB, GdiTebBatch ) + offsetof( struct amd64_thread_data, pthread_teb ) == 0x320 );
C_ASSERT( offsetof( TEB, GdiTebBatch ) + offsetof( struct amd64_thread_data, frame_size ) == 0x328 );
C_ASSERT( offsetof( TEB, GdiTebBatch ) + offsetof( struct amd64_thread_data, instrumentation_callback ) == 0x330 );
C_ASSERT( offsetof( TEB, GdiTebBatch ) + offsetof( struct amd64_thread_data, fs ) == 0x338 );
C_ASSERT( offsetof( TEB, GdiTebBatch ) + offsetof( struct amd64_thread_data, mxcsr ) == 0x33c );
C_ASSERT( offsetof( TEB, GdiTebBatch ) + offsetof( struct amd64_thread_data, syscall_dispatch ) == 0x340 );

static inline struct amd64_thread_data *amd64_thread_data( struct thread_data *data )
{
    if (!data->teb) return NULL;
    return (struct amd64_thread_data *)get_teb_data( data )->cpu_data;
}

static unsigned int frame_size;
static unsigned int xstate_size = sizeof(XSAVE_AREA_HEADER);
static UINT64 xstate_extended_features;

/* GC-poll slot readiness: set once signal_init_process has mapped the
 * private page behind KUSER_SHARED_DATA (0x7ffe1000/0x7ffe1008); the
 * blocking-wait entry poll (wine_gc_wait_entry_poll) must not read the slot
 * before that, i.e. not before the early server handshake is done. */
volatile int wine_gc_poll_ready = 0;
static LONG syscall_dispatch_enabled = TRUE;

static inline struct thread_data *get_current_thread_data(void)
{
    unsigned long rsp;
    __asm__( "movq %%rsp,%0" : "=r" (rsp) );
    return (struct thread_data *)(rsp & ~signal_stack_mask);
}

extern void __wine_syscall_dispatcher_instrumentation(void);
static void *instrumentation_callback;
static pthread_mutex_t instrumentation_callback_mutex = PTHREAD_MUTEX_INITIALIZER;

C_ASSERT( FAST_LEAF_TABLE_SIZE == 512 );
C_ASSERT( STATUS_FAST_LEAF_FALLBACK == 0x7fffffff );
void *fast_leaf_ntdll[FAST_LEAF_TABLE_SIZE];

static int (*p_sched_yield)(void);

static NTSTATUS __attribute__((ms_abi)) fast_leaf_NtYieldExecution(void)
{
    int ret;
    __asm__ volatile( "call *%1"
                      : "=a"(ret)
                      : "r"(p_sched_yield)
                      : "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "memory" );
    return STATUS_SUCCESS;
}

static NTSTATUS __attribute__((ms_abi)) fast_leaf_NtDelayExecution( BOOLEAN alertable,
                                                                   const LARGE_INTEGER *timeout )
{
    if (!p_sched_yield || alertable) return STATUS_FAST_LEAF_FALLBACK;
    if (!timeout || (ULONG_PTR)timeout < 0x10000) return STATUS_FAST_LEAF_FALLBACK;
    if (timeout->QuadPart != 0) return STATUS_FAST_LEAF_FALLBACK;
    return fast_leaf_NtYieldExecution();
}

static void init_fast_leaf_table(void)
{
    const ULONG_PTR *funcs = KeServiceDescriptorTable[0].ServiceTable;
    ULONG_PTR limit = KeServiceDescriptorTable[0].ServiceLimit;
    ULONG_PTR i;

    /* Opt-in A/B toggle (Phase 4 audit): WINE_DISABLE_FAST_LEAF skips the
     * syscall fast-leaf table (NtYieldExecution leaf shortcut). */
    if (getenv( "WINE_DISABLE_FAST_LEAF" )) return;
    if (!funcs) return;
#ifdef HAVE_SCHED_YIELD
    p_sched_yield = dlsym( RTLD_DEFAULT, "sched_yield" );
#endif
    if (limit > FAST_LEAF_TABLE_SIZE) limit = FAST_LEAF_TABLE_SIZE;
    for (i = 0; i < limit; i++)
    {
        if (funcs[i] == (ULONG_PTR)NtYieldExecution && p_sched_yield)
            fast_leaf_ntdll[i] = fast_leaf_NtYieldExecution;
        else if (funcs[i] == (ULONG_PTR)NtDelayExecution && p_sched_yield)
            fast_leaf_ntdll[i] = fast_leaf_NtDelayExecution;
        else if (funcs[i] == (ULONG_PTR)NtQueryValueKey)
            fast_leaf_ntdll[i] = fast_leaf_NtQueryValueKey;
        else if (funcs[i] == (ULONG_PTR)NtAlpcQueryInformation)
            fast_leaf_ntdll[i] = fast_leaf_NtAlpcQueryInformation;
        else if (funcs[i] == (ULONG_PTR)NtQueryAttributesFile)
            fast_leaf_ntdll[i] = fast_leaf_NtQueryAttributesFile;
        else if (funcs[i] == (ULONG_PTR)NtQueryFullAttributesFile)
            fast_leaf_ntdll[i] = fast_leaf_NtQueryFullAttributesFile;
    }
}

void set_process_instrumentation_callback( void *callback )
{
    void *ptr = (char *)user_shared_data + page_size;
    sigset_t sigset;
    void *old;

    server_enter_uninterrupted_section( &instrumentation_callback_mutex, &sigset );
    old = InterlockedExchangePointer( &instrumentation_callback, callback );
    if (!old && callback)      InterlockedExchangePointer( ptr, __wine_syscall_dispatcher_instrumentation );
    else if (old && !callback) InterlockedExchangePointer( ptr, __wine_syscall_dispatcher );
    server_leave_uninterrupted_section( &instrumentation_callback_mutex, &sigset );
}

struct xcontext
{
    CONTEXT c;
    CONTEXT_EX c_ex;
};

static inline XSAVE_AREA_HEADER *xstate_from_context( const CONTEXT *context )
{
    CONTEXT_EX *xctx = (CONTEXT_EX *)(context + 1);

    if ((context->ContextFlags & CONTEXT_XSTATE) != CONTEXT_XSTATE) return NULL;
    return (XSAVE_AREA_HEADER *)((char *)xctx + xctx->XState.Offset);
}

static inline void context_init_xstate( CONTEXT *context, void *xstate_buffer )
{
    CONTEXT_EX *xctx;

    xctx = (CONTEXT_EX *)(context + 1);
    xctx->Legacy.Length = sizeof(CONTEXT);
    xctx->Legacy.Offset = -(LONG)sizeof(CONTEXT);

    if (xstate_buffer)
    {
        xctx->XState.Length = xstate_size;
        xctx->XState.Offset = (BYTE *)xstate_buffer - (BYTE *)xctx;
        context->ContextFlags |= CONTEXT_XSTATE;

        xctx->All.Length = sizeof(CONTEXT) + xctx->XState.Offset + xctx->XState.Length;
    }
    else
    {
        xctx->XState.Length = 25;
        xctx->XState.Offset = 0;

        xctx->All.Length = sizeof(CONTEXT) + 24; /* sizeof(CONTEXT_EX) minus 8 alignment bytes on x64. */
    }

    xctx->All.Offset = -(LONG)sizeof(CONTEXT);
}


/***********************************************************************
 *           dwarf_virtual_unwind
 *
 * Equivalent of RtlVirtualUnwind for builtin modules.
 */
static NTSTATUS dwarf_virtual_unwind( ULONG64 ip, ULONG64 *frame,CONTEXT *context,
                                      const struct dwarf_fde *fde, const struct dwarf_eh_bases *bases,
                                      PEXCEPTION_ROUTINE *handler, void **handler_data )
{
    const struct dwarf_cie *cie;
    const unsigned char *ptr, *augmentation, *end;
    ULONG_PTR len, code_end;
    struct frame_info info;
    struct frame_state state_stack[MAX_SAVED_STATES];
    int aug_z_format = 0;
    unsigned char lsda_encoding = DW_EH_PE_omit;

    memset( &info, 0, sizeof(info) );
    info.state_stack = state_stack;
    info.ip = (ULONG_PTR)bases->func;
    *handler = NULL;

    cie = (const struct dwarf_cie *)((const char *)&fde->cie_offset - fde->cie_offset);

    /* parse the CIE first */

    if (cie->version != 1 && cie->version != 3)
    {
        FIXME( "unknown CIE version %u at %p\n", cie->version, cie );
        return STATUS_INVALID_DISPOSITION;
    }
    ptr = cie->augmentation + strlen((const char *)cie->augmentation) + 1;

    info.code_align = dwarf_get_uleb128( &ptr );
    info.data_align = dwarf_get_sleb128( &ptr );
    if (cie->version == 1)
        info.retaddr_reg = *ptr++;
    else
        info.retaddr_reg = dwarf_get_uleb128( &ptr );
    info.state.cfa_rule = RULE_CFA_OFFSET;

    TRACE( "function %lx base %p cie %p len %x id %x version %x aug '%s' code_align %lu data_align %ld retaddr %s\n",
           ip, bases->func, cie, cie->length, cie->id, cie->version, cie->augmentation,
           info.code_align, info.data_align, dwarf_reg_names[info.retaddr_reg] );

    end = NULL;
    for (augmentation = cie->augmentation; *augmentation; augmentation++)
    {
        switch (*augmentation)
        {
        case 'z':
            len = dwarf_get_uleb128( &ptr );
            end = ptr + len;
            aug_z_format = 1;
            continue;
        case 'L':
            lsda_encoding = *ptr++;
            continue;
        case 'P':
        {
            unsigned char encoding = *ptr++;
            *handler = (void *)dwarf_get_ptr( &ptr, encoding, bases );
            continue;
        }
        case 'R':
            info.fde_encoding = *ptr++;
            continue;
        case 'S':
            info.signal_frame = 1;
            continue;
        }
        FIXME( "unknown augmentation '%c'\n", *augmentation );
        if (!end) return STATUS_INVALID_DISPOSITION;  /* cannot continue */
        break;
    }
    if (end) ptr = end;

    end = (const unsigned char *)(&cie->length + 1) + cie->length;
    execute_cfa_instructions( ptr, end, ip, &info, bases );

    ptr = (const unsigned char *)(fde + 1);
    info.ip = dwarf_get_ptr( &ptr, info.fde_encoding, bases );  /* fde code start */
    code_end = info.ip + dwarf_get_ptr( &ptr, info.fde_encoding & 0x0f, bases );  /* fde code length */

    if (aug_z_format)  /* get length of augmentation data */
    {
        len = dwarf_get_uleb128( &ptr );
        end = ptr + len;
    }
    else end = NULL;

    *handler_data = (void *)dwarf_get_ptr( &ptr, lsda_encoding, bases );
    if (end) ptr = end;

    end = (const unsigned char *)(&fde->length + 1) + fde->length;
    TRACE( "fde %p len %x personality %p lsda %p code %lx-%lx\n",
           fde, fde->length, *handler, *handler_data, info.ip, code_end );
    execute_cfa_instructions( ptr, end, ip, &info, bases );
    *frame = context->Rsp;
    apply_frame_state( context, &info.state, bases );

    TRACE( "next function rip=%016lx\n", context->Rip );
    TRACE( "  rax=%016lx rbx=%016lx rcx=%016lx rdx=%016lx\n",
           context->Rax, context->Rbx, context->Rcx, context->Rdx );
    TRACE( "  rsi=%016lx rdi=%016lx rbp=%016lx rsp=%016lx\n",
           context->Rsi, context->Rdi, context->Rbp, context->Rsp );
    TRACE( "   r8=%016lx  r9=%016lx r10=%016lx r11=%016lx\n",
           context->R8, context->R9, context->R10, context->R11 );
    TRACE( "  r12=%016lx r13=%016lx r14=%016lx r15=%016lx\n",
           context->R12, context->R13, context->R14, context->R15 );

    return STATUS_SUCCESS;
}


/***********************************************************************
 *           unwind_builtin_dll
 */
NTSTATUS unwind_builtin_dll( void *args )
{
    struct unwind_builtin_dll_params *params = args;
    DISPATCHER_CONTEXT *dispatch = params->dispatch;
    CONTEXT *context = params->context;
    struct dwarf_eh_bases bases;
    const struct dwarf_fde *fde = _Unwind_Find_FDE( (void *)(context->Rip - 1), &bases );

    if (fde)
        return dwarf_virtual_unwind( context->Rip, &dispatch->EstablisherFrame, context, fde,
                                     &bases, &dispatch->LanguageHandler, &dispatch->HandlerData );
    return STATUS_UNSUCCESSFUL;
}


static inline void set_sigcontext( const CONTEXT *context, ucontext_t *sigcontext )
{
    RAX_sig(sigcontext) = context->Rax;
    RCX_sig(sigcontext) = context->Rcx;
    RDX_sig(sigcontext) = context->Rdx;
    RBX_sig(sigcontext) = context->Rbx;
    RSP_sig(sigcontext) = context->Rsp;
    RBP_sig(sigcontext) = context->Rbp;
    RSI_sig(sigcontext) = context->Rsi;
    RDI_sig(sigcontext) = context->Rdi;
    R8_sig(sigcontext)  = context->R8;
    R9_sig(sigcontext)  = context->R9;
    R10_sig(sigcontext) = context->R10;
    R11_sig(sigcontext) = context->R11;
    R12_sig(sigcontext) = context->R12;
    R13_sig(sigcontext) = context->R13;
    R14_sig(sigcontext) = context->R14;
    R15_sig(sigcontext) = context->R15;
    RIP_sig(sigcontext) = context->Rip;
    CS_sig(sigcontext)  = context->SegCs;
    FS_sig(sigcontext)  = context->SegFs;
    EFL_sig(sigcontext) = context->EFlags;
}


static inline BOOL is_16bit( const ucontext_t *sigcontext )
{
    return SS_sig(sigcontext) != ds64_sel;
}


extern void clear_alignment_flag(void);
__ASM_GLOBAL_FUNC( clear_alignment_flag,
                   "pushfq\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 8\n\t")
                   "andl $~0x40000,(%rsp)\n\t"
                   "popfq\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   "ret" )


/***********************************************************************
 *           init_handler
 */
static inline struct thread_data *init_handler( void *sigcontext )
{
    struct thread_data *data = get_current_thread_data();
    struct amd64_thread_data *amd64_data;

    clear_alignment_flag();
    if (!(amd64_data = amd64_thread_data( data ))) return data;

#ifdef __linux__
    amd64_data->syscall_dispatch = 0; /* SYSCALL_DISPATCH_FILTER_ALLOW */
    if (fs32_sel) arch_prctl( ARCH_SET_FS, amd64_data->pthread_teb );
#elif defined __APPLE__
    _thread_set_tsd_base( (uint64_t)amd64_data->pthread_teb );

    /* When in a syscall, CS will be the kernel's selector (0x07, SYSCALL_CS in xnu source)
     * instead of the user selector (cs64_sel: 0x2b, USER64_CS).
     * Fix up sigcontext so later code can compare it to cs64_sel.
     *
     * Only applies on Intel, not under Rosetta.
     */
    if (CS_sig((ucontext_t *)sigcontext) == 0x07 /* SYSCALL_CS */)
        CS_sig((ucontext_t *)sigcontext) = cs64_sel;
#endif
    return data;
}


/***********************************************************************
 *           leave_handler
 */
static inline void leave_handler( struct thread_data *data, ucontext_t *sigcontext )
{
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );

    if (!amd64_data) return;
#ifdef __linux__
    if (!is_inside_signal_stack( data, (void *)RSP_sig(sigcontext )) &&
        !is_inside_syscall( data, RSP_sig(sigcontext) ))
    {
        amd64_data->syscall_dispatch = 1;  /* SYSCALL_DISPATCH_FILTER_BLOCK */
        if (fs32_sel) __asm__ volatile( "movw %0,%%fs" :: "r" (fs32_sel) );
    }
#elif defined __APPLE__
    if (!is_inside_signal_stack( data, (void *)RSP_sig(sigcontext )) &&
        !is_inside_syscall( data, RSP_sig(sigcontext )))
        _thread_set_tsd_base( (uint64_t)data->teb );
#endif
    if (is_16bit( sigcontext )) return;
#ifdef DS_sig
    DS_sig(sigcontext) = ds64_sel;
#else
    __asm__ volatile( "movw %0,%%ds" :: "r" (ds64_sel) );
#endif
#ifdef ES_sig
    ES_sig(sigcontext) = ds64_sel;
#else
    __asm__ volatile( "movw %0,%%es" :: "r" (ds64_sel) );
#endif
}


/***********************************************************************
 *           save_context
 *
 * Set the register values from a sigcontext.
 */
static void save_context( struct thread_data *data, struct xcontext *xcontext,
                          const ucontext_t *sigcontext )
{
    CONTEXT *context = &xcontext->c;
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );

    context->ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER | CONTEXT_SEGMENTS | CONTEXT_DEBUG_REGISTERS;
    context->Rax    = RAX_sig(sigcontext);
    context->Rcx    = RCX_sig(sigcontext);
    context->Rdx    = RDX_sig(sigcontext);
    context->Rbx    = RBX_sig(sigcontext);
    context->Rsp    = RSP_sig(sigcontext);
    context->Rbp    = RBP_sig(sigcontext);
    context->Rsi    = RSI_sig(sigcontext);
    context->Rdi    = RDI_sig(sigcontext);
    context->R8     = R8_sig(sigcontext);
    context->R9     = R9_sig(sigcontext);
    context->R10    = R10_sig(sigcontext);
    context->R11    = R11_sig(sigcontext);
    context->R12    = R12_sig(sigcontext);
    context->R13    = R13_sig(sigcontext);
    context->R14    = R14_sig(sigcontext);
    context->R15    = R15_sig(sigcontext);
    context->Rip    = RIP_sig(sigcontext);
    context->SegCs  = CS_sig(sigcontext);
    context->SegFs  = FS_sig(sigcontext);
    context->EFlags = EFL_sig(sigcontext);
    context->SegDs  = ds64_sel;
    context->SegEs  = ds64_sel;
    context->SegGs  = ds64_sel;
    context->SegSs  = ds64_sel;
    if (amd64_data)
    {
        context->Dr0 = amd64_data->dr0;
        context->Dr1 = amd64_data->dr1;
        context->Dr2 = amd64_data->dr2;
        context->Dr3 = amd64_data->dr3;
        context->Dr6 = amd64_data->dr6;
        context->Dr7 = amd64_data->dr7;
    }
    else context->Dr7 = 0;

    if (FPU_sig(sigcontext))
    {
        XSAVE_AREA_HEADER *xs;

        context->ContextFlags |= CONTEXT_FLOATING_POINT;
        memcpy( &context->FltSave, FPU_sig(sigcontext), sizeof(context->FltSave) );
        context->MxCsr = context->FltSave.MxCsr;
        if (xstate_extended_features && (xs = XState_sig(FPU_sig(sigcontext))))
        {
            /* xcontext and sigcontext are both on the signal stack, so we can
             * just reference sigcontext without overflowing 32 bit XState.Offset */
            context_init_xstate( context, xs );
            assert( xcontext->c_ex.XState.Offset == (BYTE *)xs - (BYTE *)&xcontext->c_ex );
        }
    }
    if (is_16bit( sigcontext ))  /* get the actual selector values */
    {
        context->SegSs = SS_sig(sigcontext);
#ifdef DS_sig
        context->SegDs = DS_sig(sigcontext);
#else
        __asm__( "movw %%ds,%0" : "=r" (context->SegDs) );
#endif
#ifdef ES_sig
        context->SegEs = ES_sig(sigcontext);
#else
        __asm__( "movw %%es,%0" : "=r" (context->SegEs) );
#endif
    }
}


/***********************************************************************
 *           fixup_frame_fpu_state
 *
 * Set FP frame state not saved in __wine_unix_call_dispatcher from sigcontext.
 */
static void fixup_frame_fpu_state( struct syscall_frame *frame, const ucontext_t *sigcontext )
{
    XSAVE_FORMAT xsave;

    memset( &frame->xstate, 0, sizeof(frame->xstate) );
    if (user_shared_data->XState.CompactionEnabled)
        frame->xstate.CompactionMask = 0x8000000000000000 | user_shared_data->XState.EnabledFeatures;

    if (!FPU_sig(sigcontext)) return;
    memcpy( &xsave, FPU_sig(sigcontext), sizeof(xsave) );
    memcpy( &xsave.XmmRegisters[6], &frame->xsave.XmmRegisters[6], 10 * sizeof(*xsave.XmmRegisters) );
    xsave.MxCsr = frame->xsave.MxCsr;
    frame->xsave = xsave;
    frame->xstate.Mask = XSTATE_MASK_LEGACY;
}


/***********************************************************************
 *           restore_context
 *
 * Build a sigcontext from the register values.
 */
static void restore_context( struct thread_data *data, const struct xcontext *xcontext,
                             ucontext_t *sigcontext )
{
    const CONTEXT *context = &xcontext->c;
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );

    if (amd64_data)
    {
        amd64_data->dr0 = context->Dr0;
        amd64_data->dr1 = context->Dr1;
        amd64_data->dr2 = context->Dr2;
        amd64_data->dr3 = context->Dr3;
        amd64_data->dr6 = context->Dr6;
        amd64_data->dr7 = context->Dr7;
    }
    set_sigcontext( context, sigcontext );
    if (FPU_sig(sigcontext)) memcpy( FPU_sig(sigcontext), &context->FltSave, sizeof(context->FltSave) );
    leave_handler( data, sigcontext );
}


/***********************************************************************
 *           signal_set_full_context
 */
NTSTATUS signal_set_full_context( CONTEXT *context )
{
    NTSTATUS status = NtSetContextThread( GetCurrentThread(), context );

    if (!status && (context->ContextFlags & CONTEXT_INTEGER) == CONTEXT_INTEGER)
        get_syscall_frame(get_thread_data())->restore_flags |= CONTEXT_INTEGER;
    return status;
}


/***********************************************************************
 *              get_native_context
 */
void *get_native_context( CONTEXT *context )
{
    return context;
}


/***********************************************************************
 *              get_wow_context
 */
void *get_wow_context( CONTEXT *context )
{
    if (context->SegCs != cs64_sel) return NULL;
    return get_cpu_area( get_thread_data(), IMAGE_FILE_MACHINE_I386 );
}


/***********************************************************************
 *              NtSetContextThread  (NTDLL.@)
 *              ZwSetContextThread  (NTDLL.@)
 */
NTSTATUS WINAPI NtSetContextThread( HANDLE handle, const CONTEXT *context )
{
    NTSTATUS ret = STATUS_SUCCESS;
    DWORD flags = context->ContextFlags & ~CONTEXT_AMD64;
    BOOL self = (handle == GetCurrentThread());
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );

    if (self && !frame) return STATUS_ACCESS_DENIED;

    if ((flags & CONTEXT_XSTATE) && xstate_extended_features)
    {
        CONTEXT_EX *context_ex = (CONTEXT_EX *)(context + 1);
        XSAVE_AREA_HEADER *xs = (XSAVE_AREA_HEADER *)((char *)context_ex + context_ex->XState.Offset);

        if (context_ex->XState.Length < sizeof(XSAVE_AREA_HEADER) ||
            context_ex->XState.Length > xstate_size)
            return STATUS_INVALID_PARAMETER;
        if ((xs->Mask & xstate_extended_features)
            && (context_ex->XState.Length < xstate_get_size( xs->CompactionMask, xs->Mask )))
            return STATUS_BUFFER_OVERFLOW;
    }
    else flags &= ~CONTEXT_XSTATE;

    /* debug registers require a server call */
    if (self && (flags & CONTEXT_DEBUG_REGISTERS))
        self = (amd64_data->dr0 == context->Dr0 &&
                amd64_data->dr1 == context->Dr1 &&
                amd64_data->dr2 == context->Dr2 &&
                amd64_data->dr3 == context->Dr3 &&
                amd64_data->dr6 == context->Dr6 &&
                amd64_data->dr7 == context->Dr7);

    if (!self)
    {
        ret = set_thread_context( handle, context, &self, IMAGE_FILE_MACHINE_AMD64 );
#ifdef __APPLE__
        if ((flags & CONTEXT_DEBUG_REGISTERS) && (ret == STATUS_UNSUCCESSFUL))
            WARN_(seh)( "Setting debug registers is not supported under Rosetta\n" );
#endif
        if (ret || !self) return ret;
        if (flags & CONTEXT_DEBUG_REGISTERS)
        {
            amd64_data->dr0 = context->Dr0;
            amd64_data->dr1 = context->Dr1;
            amd64_data->dr2 = context->Dr2;
            amd64_data->dr3 = context->Dr3;
            amd64_data->dr6 = context->Dr6;
            amd64_data->dr7 = context->Dr7;
        }
    }

    if (flags & CONTEXT_INTEGER)
    {
        frame->rax = context->Rax;
        frame->rbx = context->Rbx;
        frame->rcx = context->Rcx;
        frame->rdx = context->Rdx;
        frame->rbp = context->Rbp;
        frame->rsi = context->Rsi;
        frame->rdi = context->Rdi;
        frame->r8  = context->R8;
        frame->r9  = context->R9;
        frame->r10 = context->R10;
        frame->r11 = context->R11;
        frame->r12 = context->R12;
        frame->r13 = context->R13;
        frame->r14 = context->R14;
        frame->r15 = context->R15;
    }
    if (flags & CONTEXT_CONTROL)
    {
        frame->rsp    = context->Rsp;
        frame->rip    = context->Rip;
        frame->eflags = context->EFlags;
    }
    if (flags & CONTEXT_FLOATING_POINT)
    {
        frame->xsave = context->FltSave;
        frame->xsave.MxCsr = context->MxCsr;
        frame->xstate.Mask |= XSTATE_MASK_LEGACY;
    }
    if (flags & CONTEXT_XSTATE)
    {
        CONTEXT_EX *context_ex = (CONTEXT_EX *)(context + 1);
        XSAVE_AREA_HEADER *xs = (XSAVE_AREA_HEADER *)((char *)context_ex + context_ex->XState.Offset);
        UINT64 mask = frame->xstate.Mask;

        if (user_shared_data->XState.CompactionEnabled)
            frame->xstate.CompactionMask |= xstate_extended_features;
        copy_xstate( &frame->xstate, xs, xs->Mask );
        if (xs->CompactionMask) frame->xstate.Mask |= mask & ~xs->CompactionMask;
    }

    frame->restore_flags |= flags & ~CONTEXT_INTEGER;
    return STATUS_SUCCESS;
}


/***********************************************************************
 *              NtGetContextThread  (NTDLL.@)
 *              ZwGetContextThread  (NTDLL.@)
 */
NTSTATUS WINAPI NtGetContextThread( HANDLE handle, CONTEXT *context )
{
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );
    DWORD needed_flags = context->ContextFlags & ~CONTEXT_AMD64;
    BOOL self = (handle == GetCurrentThread());

    if (self && !frame) return STATUS_ACCESS_DENIED;

    /* debug registers require a server call */
    if (needed_flags & CONTEXT_DEBUG_REGISTERS) self = FALSE;

    if (!self)
    {
        NTSTATUS ret = get_thread_context( handle, context, &self, IMAGE_FILE_MACHINE_AMD64 );
        if (ret || !self) return ret;
    }

    if (needed_flags & CONTEXT_INTEGER)
    {
        context->Rax = frame->rax;
        context->Rbx = frame->rbx;
        context->Rcx = frame->rcx;
        context->Rdx = frame->rdx;
        context->Rbp = frame->rbp;
        context->Rsi = frame->rsi;
        context->Rdi = frame->rdi;
        context->R8  = frame->r8;
        context->R9  = frame->r9;
        context->R10 = frame->r10;
        context->R11 = frame->r11;
        context->R12 = frame->r12;
        context->R13 = frame->r13;
        context->R14 = frame->r14;
        context->R15 = frame->r15;
        context->ContextFlags |= CONTEXT_INTEGER;
    }
    if (needed_flags & CONTEXT_CONTROL)
    {
        context->Rsp    = frame->rsp;
        context->Rip    = frame->rip;
        context->EFlags = frame->eflags;
        context->SegCs  = cs64_sel;
        context->SegSs  = ds64_sel;
        context->ContextFlags |= CONTEXT_CONTROL;
    }
    if (needed_flags & CONTEXT_SEGMENTS)
    {
        context->SegDs  = ds64_sel;
        context->SegEs  = ds64_sel;
        context->SegFs  = amd64_data->fs;
        context->SegGs  = ds64_sel;
        context->ContextFlags |= CONTEXT_SEGMENTS;
    }
    if (needed_flags & CONTEXT_FLOATING_POINT)
    {
        if (!user_shared_data->XState.CompactionEnabled ||
            (frame->xstate.Mask & XSTATE_MASK_LEGACY_FLOATING_POINT))
        {
            memcpy( &context->FltSave, &frame->xsave, FIELD_OFFSET( XSAVE_FORMAT, MxCsr ));
            memcpy( context->FltSave.FloatRegisters, frame->xsave.FloatRegisters,
                    sizeof( context->FltSave.FloatRegisters ));
        }
        else
        {
            memset( &context->FltSave, 0, FIELD_OFFSET( XSAVE_FORMAT, MxCsr ));
            memset( context->FltSave.FloatRegisters, 0,
                    sizeof( context->FltSave.FloatRegisters ));
            context->FltSave.ControlWord = 0x37f;
        }

        if (!user_shared_data->XState.CompactionEnabled || (frame->xstate.Mask & XSTATE_MASK_LEGACY_SSE))
        {
            memcpy( context->FltSave.XmmRegisters, frame->xsave.XmmRegisters,
                    sizeof( context->FltSave.XmmRegisters ));
            context->FltSave.MxCsr      = frame->xsave.MxCsr;
            context->FltSave.MxCsr_Mask = frame->xsave.MxCsr_Mask;
        }
        else
        {
            memset( context->FltSave.XmmRegisters, 0,
                    sizeof( context->FltSave.XmmRegisters ));
            context->FltSave.MxCsr      = 0x1f80;
            context->FltSave.MxCsr_Mask = 0x2ffff;
        }

        context->MxCsr = context->FltSave.MxCsr;
        context->ContextFlags |= CONTEXT_FLOATING_POINT;
    }
    if ((needed_flags & CONTEXT_XSTATE) && xstate_extended_features)
    {
        CONTEXT_EX *context_ex = (CONTEXT_EX *)(context + 1);
        XSAVE_AREA_HEADER *xstate = (XSAVE_AREA_HEADER *)((char *)context_ex + context_ex->XState.Offset);
        UINT64 mask;

        if (context_ex->XState.Length < sizeof(XSAVE_AREA_HEADER) ||
            context_ex->XState.Length > xstate_size)
            return STATUS_INVALID_PARAMETER;

        if (user_shared_data->XState.CompactionEnabled)
        {
            frame->xstate.CompactionMask |= xstate_extended_features;
            mask = xstate->CompactionMask & xstate_extended_features;
            xstate->Mask = frame->xstate.Mask & mask;
            xstate->CompactionMask = 0x8000000000000000 | mask;
        }
        else
        {
            mask = xstate->Mask & xstate_extended_features;
            xstate->Mask = frame->xstate.Mask & mask;
            xstate->CompactionMask = 0;
        }
        memset( xstate->Reserved2, 0, sizeof(xstate->Reserved2) );
        if (xstate->Mask)
        {
            if (context_ex->XState.Length < xstate_get_size( xstate->CompactionMask, xstate->Mask ))
                return STATUS_BUFFER_OVERFLOW;
            copy_xstate( xstate, &frame->xstate, xstate->Mask );
            /* copy_xstate may use avx in memcpy, restore xstate not to break the tests. */
            frame->restore_flags |= CONTEXT_XSTATE;
        }
    }
    /* update the cached version of the debug registers */
    if (needed_flags & CONTEXT_DEBUG_REGISTERS)
    {
        amd64_data->dr0 = context->Dr0;
        amd64_data->dr1 = context->Dr1;
        amd64_data->dr2 = context->Dr2;
        amd64_data->dr3 = context->Dr3;
        amd64_data->dr6 = context->Dr6;
        amd64_data->dr7 = context->Dr7;
    }
    set_context_exception_reporting_flags( &context->ContextFlags, CONTEXT_SERVICE_ACTIVE );
    return STATUS_SUCCESS;
}


/***********************************************************************
 *              set_thread_wow64_context
 */
NTSTATUS set_thread_wow64_context( HANDLE handle, const void *ctx, ULONG size )
{
    BOOL self = (handle == GetCurrentThread());
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );
    I386_CONTEXT *wow_frame;
    const I386_CONTEXT *context = ctx;
    DWORD flags = context->ContextFlags & ~CONTEXT_i386;

    if (size != sizeof(I386_CONTEXT)) return STATUS_INFO_LENGTH_MISMATCH;
    if (self && !frame) return STATUS_ACCESS_DENIED;

    /* debug registers require a server call */
    if (self && (flags & CONTEXT_I386_DEBUG_REGISTERS))
        self = (amd64_data->dr0 == context->Dr0 &&
                amd64_data->dr1 == context->Dr1 &&
                amd64_data->dr2 == context->Dr2 &&
                amd64_data->dr3 == context->Dr3 &&
                amd64_data->dr6 == context->Dr6 &&
                amd64_data->dr7 == context->Dr7);

    if (!self)
    {
        NTSTATUS ret = set_thread_context( handle, context, &self, IMAGE_FILE_MACHINE_I386 );
        if (ret || !self) return ret;
        if (flags & CONTEXT_I386_DEBUG_REGISTERS)
        {
            amd64_data->dr0 = context->Dr0;
            amd64_data->dr1 = context->Dr1;
            amd64_data->dr2 = context->Dr2;
            amd64_data->dr3 = context->Dr3;
            amd64_data->dr6 = context->Dr6;
            amd64_data->dr7 = context->Dr7;
        }
        if (!(flags & ~CONTEXT_I386_DEBUG_REGISTERS)) return ret;
    }

    if (!(wow_frame = get_cpu_area( data, IMAGE_FILE_MACHINE_I386 ))) return STATUS_INVALID_PARAMETER;

    if (flags & CONTEXT_I386_INTEGER)
    {
        wow_frame->Eax = context->Eax;
        wow_frame->Ebx = context->Ebx;
        wow_frame->Ecx = context->Ecx;
        wow_frame->Edx = context->Edx;
        wow_frame->Esi = context->Esi;
        wow_frame->Edi = context->Edi;
    }
    if (flags & CONTEXT_I386_CONTROL)
    {
        WOW64_CPURESERVED *cpu = data->teb->TlsSlots[WOW64_TLS_CPURESERVED];

        wow_frame->Esp    = context->Esp;
        wow_frame->Ebp    = context->Ebp;
        wow_frame->Eip    = context->Eip;
        wow_frame->EFlags = context->EFlags;
        wow_frame->SegCs  = context->SegCs;
        wow_frame->SegSs  = context->SegSs;
        cpu->Flags |= WOW64_CPURESERVED_FLAG_RESET_STATE;
    }
    if (flags & CONTEXT_I386_SEGMENTS)
    {
        wow_frame->SegDs = ds64_sel;
        wow_frame->SegEs = ds64_sel;
        wow_frame->SegFs = amd64_data->fs;
        wow_frame->SegGs = ds64_sel;
    }
    if (flags & CONTEXT_I386_DEBUG_REGISTERS)
    {
        wow_frame->Dr0 = context->Dr0;
        wow_frame->Dr1 = context->Dr1;
        wow_frame->Dr2 = context->Dr2;
        wow_frame->Dr3 = context->Dr3;
        wow_frame->Dr6 = context->Dr6;
        wow_frame->Dr7 = context->Dr7;
    }
    if (flags & CONTEXT_I386_EXTENDED_REGISTERS)
    {
        memcpy( &frame->xsave, context->ExtendedRegisters, sizeof(frame->xsave) );
        frame->restore_flags |= CONTEXT_FLOATING_POINT;
    }
    else if (flags & CONTEXT_I386_FLOATING_POINT)
    {
        fpu_to_fpux( &frame->xsave, &context->FloatSave );
        frame->restore_flags |= CONTEXT_FLOATING_POINT;
    }
    if (flags & CONTEXT_I386_XSTATE)
    {
        CONTEXT_EX *context_ex = (CONTEXT_EX *)(context + 1);
        XSAVE_AREA_HEADER *xs = (XSAVE_AREA_HEADER *)((char *)context_ex + context_ex->XState.Offset);
        UINT64 mask = frame->xstate.Mask;

        if (user_shared_data->XState.CompactionEnabled)
            frame->xstate.CompactionMask |= xstate_extended_features;
        copy_xstate( &frame->xstate, xs, xs->Mask );
        if (xs->CompactionMask) frame->xstate.Mask |= mask & ~xs->CompactionMask;
        frame->restore_flags |= CONTEXT_XSTATE;
    }
    return STATUS_SUCCESS;
}


/***********************************************************************
 *              get_thread_wow64_context
 */
NTSTATUS get_thread_wow64_context( HANDLE handle, void *ctx, ULONG size )
{
    DWORD needed_flags;
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    struct amd64_thread_data *amd64_data = amd64_thread_data( data );
    I386_CONTEXT *wow_frame, *context = ctx;
    BOOL self = (handle == GetCurrentThread());

    if (size != sizeof(I386_CONTEXT)) return STATUS_INFO_LENGTH_MISMATCH;
    if (self && !frame) return STATUS_ACCESS_DENIED;

    needed_flags = context->ContextFlags & ~CONTEXT_i386;

    /* debug registers require a server call */
    if (needed_flags & CONTEXT_I386_DEBUG_REGISTERS) self = FALSE;

    if (!self)
    {
        NTSTATUS ret = get_thread_context( handle, context, &self, IMAGE_FILE_MACHINE_I386 );
        if (ret || !self) return ret;
        /* update the cached version of the debug registers */
        if (needed_flags & CONTEXT_I386_DEBUG_REGISTERS)
        {
            amd64_data->dr0 = context->Dr0;
            amd64_data->dr1 = context->Dr1;
            amd64_data->dr2 = context->Dr2;
            amd64_data->dr3 = context->Dr3;
            amd64_data->dr6 = context->Dr6;
            amd64_data->dr7 = context->Dr7;
        }
        if (!(needed_flags & ~CONTEXT_I386_DEBUG_REGISTERS)) return ret;
    }

    if (!(wow_frame = get_cpu_area( data, IMAGE_FILE_MACHINE_I386 ))) return STATUS_INVALID_PARAMETER;

    if (needed_flags & CONTEXT_I386_INTEGER)
    {
        context->Eax = wow_frame->Eax;
        context->Ebx = wow_frame->Ebx;
        context->Ecx = wow_frame->Ecx;
        context->Edx = wow_frame->Edx;
        context->Esi = wow_frame->Esi;
        context->Edi = wow_frame->Edi;
        context->ContextFlags |= CONTEXT_I386_INTEGER;
    }
    if (needed_flags & CONTEXT_I386_CONTROL)
    {
        context->Esp    = wow_frame->Esp;
        context->Ebp    = wow_frame->Ebp;
        context->Eip    = wow_frame->Eip;
        context->EFlags = wow_frame->EFlags;
        context->SegCs  = LOWORD(wow_frame->SegCs);
        context->SegSs  = LOWORD(wow_frame->SegSs);
        context->ContextFlags |= CONTEXT_I386_CONTROL;
    }
    if (needed_flags & CONTEXT_I386_SEGMENTS)
    {
        context->SegDs = ds64_sel;
        context->SegEs = ds64_sel;
        context->SegFs = amd64_data->fs;
        context->SegGs = ds64_sel;
        context->ContextFlags |= CONTEXT_I386_SEGMENTS;
    }
    if (needed_flags & CONTEXT_I386_EXTENDED_REGISTERS)
    {
        memcpy( context->ExtendedRegisters, &frame->xsave, sizeof(context->ExtendedRegisters) );
        context->ContextFlags |= CONTEXT_I386_EXTENDED_REGISTERS;
    }
    if (needed_flags & CONTEXT_I386_FLOATING_POINT)
    {
        fpux_to_fpu( &context->FloatSave, &frame->xsave );
        context->ContextFlags |= CONTEXT_I386_FLOATING_POINT;
    }
    if ((needed_flags & CONTEXT_I386_XSTATE) && xstate_extended_features)
    {
        CONTEXT_EX *context_ex = (CONTEXT_EX *)(context + 1);
        XSAVE_AREA_HEADER *xstate = (XSAVE_AREA_HEADER *)((char *)context_ex + context_ex->XState.Offset);
        UINT64 mask;

        if (context_ex->XState.Length < sizeof(XSAVE_AREA_HEADER) ||
            context_ex->XState.Length > xstate_size)
            return STATUS_INVALID_PARAMETER;

        if (user_shared_data->XState.CompactionEnabled)
        {
            frame->xstate.CompactionMask |= xstate_extended_features;
            mask = xstate->CompactionMask & xstate_extended_features;
            xstate->Mask = frame->xstate.Mask & mask;
            xstate->CompactionMask = 0x8000000000000000 | mask;
        }
        else
        {
            mask = xstate->Mask & xstate_extended_features;
            xstate->Mask = frame->xstate.Mask & mask;
            xstate->CompactionMask = 0;
        }
        memset( xstate->Reserved2, 0, sizeof(xstate->Reserved2) );
        if (xstate->Mask)
        {
            if (context_ex->XState.Length < xstate_get_size( xstate->CompactionMask, xstate->Mask ))
                return STATUS_BUFFER_OVERFLOW;
            copy_xstate( xstate, &frame->xstate, xstate->Mask );
            /* copy_xstate may use avx in memcpy, restore xstate not to break the tests. */
            frame->restore_flags |= CONTEXT_XSTATE;
        }
    }
    set_context_exception_reporting_flags( &context->ContextFlags, CONTEXT_SERVICE_ACTIVE );
    return STATUS_SUCCESS;
}


/***********************************************************************
 *           setup_raise_exception
 */
static void setup_raise_exception( struct thread_data *data, ucontext_t *sigcontext,
                                   EXCEPTION_RECORD *rec, struct xcontext *xcontext )
{
    ULONG_PTR rsp;
    CONTEXT *context = &xcontext->c;
    struct exc_stack_layout *stack;
    size_t stack_size;
    NTSTATUS status;
    XSAVE_AREA_HEADER *src_xs;
    void *callback;

    flight_recorder_log( "SIG_EXC code=%08x flags=%08x addr=%p rip=%p rsp=%p",
                         (unsigned int)rec->ExceptionCode, (unsigned int)rec->ExceptionFlags,
                         rec->ExceptionAddress, (void *)context->Rip, (void *)context->Rsp );

    status = send_debug_event( data, rec, context, TRUE );
    if (status == DBG_CONTINUE || status == DBG_EXCEPTION_HANDLED)
    {
        restore_context( data, xcontext, sigcontext );
        return;
    }

    /* fix up instruction pointer in context for EXCEPTION_BREAKPOINT */
    if (rec->ExceptionCode == EXCEPTION_BREAKPOINT)
    {
        void *mod_base = NULL;
        const char *mod_name = virtual_get_module_name( (void *)context->Rip, &mod_base );
        ERR("BREAKPOINT hit! rip=%p (mod=%s +%lx) addr=%p pid=%04x tid=%04x\n",
            (void *)context->Rip, mod_name ? mod_name : "unknown",
            mod_base ? (ULONG_PTR)((const char *)context->Rip - (const char *)mod_base) : 0,
            rec->ExceptionAddress,
            GetCurrentProcessId(), GetCurrentThreadId());
        for (int s_off = 0; s_off < 0x200; s_off += 8)
        {
            char *candidate = (char *)(context->Rsp + s_off);
            if (candidate[0] >= 32 && candidate[0] <= 126 && candidate[1] >= 32 && candidate[1] <= 126 && candidate[2] >= 32 && candidate[2] <= 126)
            {
                ERR("BREAKPOINT stack text at +%x: %.120s\n", s_off, candidate);
                break;
            }
        }
        context->Rip--;
    }

    rsp = is_16bit(sigcontext) ? get_wow_teb(data->teb)->SystemReserved1[0] : RSP_sig(sigcontext);
    rsp &= ~(ULONG_PTR)15;
    stack_size = rsp - ((rsp - sizeof(*stack) - xstate_size) & ~(ULONG_PTR)63);
    stack = virtual_setup_exception( data, (void *)rsp, stack_size, rec );
    stack->rec               = *rec;
    stack->context           = *context;
    stack->machine_frame.rip = context->Rip;
    stack->machine_frame.rsp = context->Rsp;

    if ((src_xs = xstate_from_context( context )))
    {
        XSAVE_AREA_HEADER *dst_xs = (XSAVE_AREA_HEADER *)(stack + 1);
        assert( !((ULONG_PTR)dst_xs & 63) );
        context_init_xstate( &stack->context, dst_xs );
        memset( dst_xs, 0, sizeof(*dst_xs) );
        dst_xs->CompactionMask = user_shared_data->XState.CompactionEnabled ? 0x8000000000000000 | xstate_extended_features : 0;
        copy_xstate( dst_xs, src_xs, src_xs->Mask );
    }
    else
    {
        context_init_xstate( &stack->context, NULL );
    }

    CS_sig(sigcontext)  = cs64_sel;
    RIP_sig(sigcontext) = (ULONG_PTR)pKiUserExceptionDispatcher;
    RSP_sig(sigcontext) = (ULONG_PTR)stack;
    /* clear single-step, direction, and align check flag */
    EFL_sig(sigcontext) &= ~(0x100|0x400|0x40000);
    if ((callback = instrumentation_callback))
    {
        R10_sig(sigcontext) = RIP_sig(sigcontext);
        RIP_sig(sigcontext) = (ULONG64)callback;
    }
    leave_handler( data, sigcontext );
}


/***********************************************************************
 *           call_user_apc_dispatcher
 */
NTSTATUS call_user_apc_dispatcher( CONTEXT *context, unsigned int flags, ULONG_PTR arg1, ULONG_PTR arg2, ULONG_PTR arg3,
                                   PNTAPCFUNC func, NTSTATUS status )
{
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    ULONG64 rsp = context ? context->Rsp : frame->rsp;
    struct apc_stack_layout *stack;

    if (flags & ~SERVER_USER_APC_CALLBACK_DATA_CONTEXT) FIXME( "flags %#x are not supported.\n", flags );

    rsp &= ~15;
    stack = (struct apc_stack_layout *)rsp - 1;
    if (context)
    {
        memmove( &stack->context, context, sizeof(stack->context) );
        NtSetContextThread( GetCurrentThread(), &stack->context );
    }
    else
    {
        stack->context.ContextFlags = CONTEXT_FULL;
        NtGetContextThread( GetCurrentThread(), &stack->context );
        stack->context.Rax = status;
    }
    memset( &stack->continue_arg, 0, sizeof(stack->continue_arg) );
    stack->continue_arg.ContinueType = KCONTINUE_RESUME;
    stack->continue_arg.ContinueFlags = KCONTINUE_FLAG_TEST_ALERT | KCONTINUE_FLAG_DELIVER_APC;
    stack->context.P1Home    = arg1;
    if (flags & SERVER_USER_APC_CALLBACK_DATA_CONTEXT)
    {
        stack->callback_data.ContextRecord = &stack->context;
        stack->callback_data.Parameter = arg2;
        stack->callback_data.Reserved0 = 0;
        stack->callback_data.Reserved1 = 0;
        stack->context.P2Home = (ULONG_PTR)&stack->callback_data;
    }
    else stack->context.P2Home = arg2;
    stack->context.P3Home    = arg3;
    stack->context.P4Home    = (ULONG64)func;
    stack->machine_frame.rip = stack->context.Rip;
    stack->machine_frame.rsp = stack->context.Rsp;
    frame->rbp = stack->context.Rbp;
    frame->rsp = (ULONG64)stack;
    frame->rip = (ULONG64)pKiUserApcDispatcher;
    frame->restore_flags |= CONTEXT_CONTROL;
    return status;
}


/***********************************************************************
 *           call_raise_user_exception_dispatcher
 */
void call_raise_user_exception_dispatcher( struct thread_data *data )
{
    get_syscall_frame(data)->rip = (UINT64)pKiRaiseUserExceptionDispatcher;
}


/***********************************************************************
 *           write_crash_minidump
 *
 * Automated Windows Minidump (.dmp) crash writer on fatal exceptions / failfast.
 */
#pragma pack(push,4)
struct mdmp_location_desc
{
    ULONG32 DataSize;
    ULONG32 Rva;
};

struct mdmp_header
{
    ULONG32 Signature;
    ULONG32 Version;
    ULONG32 NumberOfStreams;
    ULONG32 StreamDirectoryRva;
    ULONG32 CheckSum;
    ULONG32 TimeDateStamp;
    ULONG64 Flags;
};

struct mdmp_directory
{
    ULONG32 StreamType;
    struct mdmp_location_desc Location;
};

struct mdmp_system_info
{
    USHORT ProcessorArchitecture;
    USHORT ProcessorLevel;
    USHORT ProcessorRevision;
    UCHAR  NumberOfProcessors;
    UCHAR  ProductType;
    ULONG32 MajorVersion;
    ULONG32 MinorVersion;
    ULONG32 BuildNumber;
    ULONG32 PlatformId;
    ULONG32 CSDVersionRva;
    USHORT SuiteMask;
    USHORT Reserved2;
    ULONG32 CpuInfo[6];
};

struct mdmp_misc_info
{
    ULONG32 SizeOfInfo;
    ULONG32 Flags1;
    ULONG32 ProcessId;
    ULONG32 ProcessCreateTime;
    ULONG32 ProcessUserTime;
    ULONG32 ProcessKernelTime;
};

struct mdmp_exception
{
    ULONG32 ExceptionCode;
    ULONG32 ExceptionFlags;
    ULONG64 ExceptionRecord;
    ULONG64 ExceptionAddress;
    ULONG32 NumberParameters;
    ULONG32 __unusedAlignment;
    ULONG64 ExceptionInformation[EXCEPTION_MAXIMUM_PARAMETERS];
};

struct mdmp_exception_stream
{
    ULONG32 ThreadId;
    ULONG32 __alignment;
    struct mdmp_exception ExceptionRecord;
    struct mdmp_location_desc ThreadContext;
};

struct mdmp_memory_desc
{
    ULONG64 StartOfMemoryRange;
    struct mdmp_location_desc Memory;
};

struct mdmp_thread
{
    ULONG32 ThreadId;
    ULONG32 SuspendCount;
    ULONG32 PriorityClass;
    ULONG32 Priority;
    ULONG64 Teb;
    struct mdmp_memory_desc Stack;
    struct mdmp_location_desc ThreadContext;
};

struct mdmp_module
{
    ULONG64 BaseOfImage;
    ULONG32 SizeOfImage;
    ULONG32 CheckSum;
    ULONG32 TimeDateStamp;
    ULONG32 ModuleNameRva;
    ULONG32 VersionInfo[13];
    struct mdmp_location_desc CvRecord;
    struct mdmp_location_desc MiscRecord;
    ULONG64 Reserved0;
    ULONG64 Reserved1;
};

struct mdmp_handle_data_stream
{
    ULONG32 SizeOfHeader;
    ULONG32 SizeOfDescriptor;
    ULONG32 NumberOfDescriptors;
    ULONG32 Reserved;
};
#pragma pack(pop)

C_ASSERT( sizeof(struct mdmp_header) == 32 );
C_ASSERT( sizeof(struct mdmp_directory) == 12 );
C_ASSERT( sizeof(struct mdmp_system_info) == 56 );
C_ASSERT( sizeof(struct mdmp_misc_info) == 24 );
C_ASSERT( sizeof(struct mdmp_exception_stream) == 168 );
C_ASSERT( sizeof(struct mdmp_thread) == 48 );
C_ASSERT( sizeof(struct mdmp_module) == 108 );
C_ASSERT( sizeof(struct mdmp_handle_data_stream) == 16 );

static void mdmp_write_at( int fd, ULONG32 rva, const void *buf, size_t len )
{
    const char *p = buf;
    off_t off = rva;
    while (len > 0)
    {
        ssize_t n = pwrite( fd, p, len, off );
        if (n <= 0) break;
        p += n;
        off += n;
        len -= n;
    }
}

#define MAX_MDMP_MODULES 256
#define MAX_MDMP_RANGES   96
#define MAX_MDMP_MODULE_HITS 8
#define MAX_MDMP_RET_ADDRS  16

struct mod_item
{
    ULONG64 base;
    ULONG32 size;
    ULONG32 timestamp;
    ULONG32 checksum;
    WCHAR   name[260];
    ULONG32 name_len;
};

struct mdmp_range
{
    ULONG64 start;
    ULONG32 size;
    ULONG32 rva;
};

static void mdmp_add_range( struct mdmp_range *ranges, ULONG32 *num, ULONG64 start, ULONG32 size )
{
    ULONG32 i;
    ULONG64 end = start + size;

    if (!size || *num >= MAX_MDMP_RANGES) return;
    for (i = 0; i < *num; i++)
    {
        if (start >= ranges[i].start && end <= ranges[i].start + ranges[i].size) return; /* contained */
        if (start <= ranges[i].start && end >= ranges[i].start + ranges[i].size)
        {
            ranges[i].start = start; /* replace with covering range */
            ranges[i].size = size;
            return;
        }
    }
    ranges[*num].start = start;
    ranges[*num].size = size;
    (*num)++;
}

static int mdmp_is_readable( ULONG64 addr, ULONG32 size )
{
    char c;

    if (!size) return 0;
    if (virtual_uninterrupted_read_memory( (const void *)(ULONG_PTR)addr, &c, 1 ) != 1) return 0;
    if (size > 1 &&
        virtual_uninterrupted_read_memory( (const void *)(ULONG_PTR)(addr + size - 1), &c, 1 ) != 1) return 0;
    return 1;
}

static ULONG32 mdmp_find_module( struct mod_item *mods, ULONG32 n_mods, ULONG64 addr )
{
    ULONG32 i;

    if (!mods) return n_mods;
    for (i = 0; i < n_mods; i++)
        if (addr >= mods[i].base && addr - mods[i].base < mods[i].size) return i;
    return n_mods;
}

static void mdmp_add_module_ranges( struct mod_item *mods, ULONG32 idx,
                                    struct mdmp_range *ranges, ULONG32 *num )
{
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS64 nth;
    IMAGE_DATA_DIRECTORY *dd;
    ULONG64 start;
    ULONG32 size;

    if (idx >= MAX_MDMP_MODULES) return;
    mdmp_add_range( ranges, num, mods[idx].base, 0x1000 ); /* PE headers */
    if (virtual_uninterrupted_read_memory( (const void *)(ULONG_PTR)mods[idx].base, &dos, sizeof(dos) ) != sizeof(dos) ||
        dos.e_magic != IMAGE_DOS_SIGNATURE) return;
    if (virtual_uninterrupted_read_memory( (const char *)(ULONG_PTR)mods[idx].base + dos.e_lfanew, &nth, sizeof(nth) ) != sizeof(nth) ||
        nth.Signature != IMAGE_NT_SIGNATURE) return;
    dd = &nth.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!dd->VirtualAddress || !dd->Size) return;
    start = mods[idx].base + dd->VirtualAddress;
    size = min( dd->Size, (ULONG32)0x40000 ); /* cap .pdata snapshot at 256 KB */
    if (mdmp_is_readable( start, size )) mdmp_add_range( ranges, num, start, size );
}

static void mdmp_add_module_hit( struct mod_item *mods, ULONG32 idx, ULONG32 *hits, ULONG32 *n_hits,
                                 struct mdmp_range *ranges, ULONG32 *num )
{
    ULONG32 i;

    if (idx >= MAX_MDMP_MODULES) return;
    for (i = 0; i < *n_hits; i++)
        if (hits[i] == idx) return;
    if (*n_hits >= MAX_MDMP_MODULE_HITS) return;
    hits[(*n_hits)++] = idx;
    mdmp_add_module_ranges( mods, idx, ranges, num );
}

void write_crash_minidump( EXCEPTION_RECORD *rec, CONTEXT *context )
{
    static LONG dump_written;
    char proc_name[128] = "process";
    char dump_path[512];
    ULONG32 rva = 0;
    int fd;
    DWORD cur_pid = GetCurrentProcessId();
    DWORD cur_tid = GetCurrentThreadId();
    TEB *teb = NtCurrentTeb();
    CONTEXT local_ctx;
    EXCEPTION_RECORD local_rec;
    struct mdmp_header hdr;
    struct mdmp_directory dirs[8];
    struct mdmp_system_info sys_info;
    struct mdmp_misc_info misc_info;
    struct mdmp_exception_stream exc_stream;
    struct mdmp_thread thd_entry;
    struct mdmp_handle_data_stream hds;
    ULONG64 stack_start = 0, stack_end = 0;
    ULONG32 stack_size = 0;
    ULONG64 instr_start = 0;
    ULONG32 instr_size = 0;
    ULONG32 ctx_rva, stack_rva = 0, instr_rva = 0;
    ULONG32 csd_len = 0;
    WCHAR csd_zero = 0;
    struct mod_item *mods = NULL;
    ULONG32 n_mods = 0;
    unsigned int i;

    if (InterlockedCompareExchange( &dump_written, 1, 0 ) != 0) return;

    if (!context)
    {
        memset( &local_ctx, 0, sizeof(local_ctx) );
        local_ctx.ContextFlags = CONTEXT_AMD64_ALL;
        context = &local_ctx;
    }
    else
    {
        local_ctx = *context;
        local_ctx.ContextFlags |= CONTEXT_AMD64_ALL;
        context = &local_ctx;
    }

    if (!rec)
    {
        memset( &local_rec, 0, sizeof(local_rec) );
        local_rec.ExceptionCode = STATUS_FAIL_FAST_EXCEPTION;
        local_rec.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
        local_rec.ExceptionAddress = (void *)context->Rip;
        rec = &local_rec;
    }

    /* Extract process basename from PEB ImagePathName if readable */
    if (peb)
    {
        RTL_USER_PROCESS_PARAMETERS *params = NULL;
        if (virtual_uninterrupted_read_memory( &peb->ProcessParameters, &params, sizeof(params) ) == sizeof(params) && params)
        {
            UNICODE_STRING img;
            if (virtual_uninterrupted_read_memory( &params->ImagePathName, &img, sizeof(img) ) == sizeof(img) &&
                img.Buffer && img.Length >= sizeof(WCHAR))
            {
                WCHAR wbuf[260];
                SIZE_T wlen = min( (SIZE_T)(img.Length / sizeof(WCHAR)), ARRAY_SIZE(wbuf) - 1 );
                if (virtual_uninterrupted_read_memory( img.Buffer, wbuf, wlen * sizeof(WCHAR) ) == wlen * sizeof(WCHAR))
                {
                    const WCHAR *base = wbuf;
                    size_t k, out = 0;
                    wbuf[wlen] = 0;
                    for (k = 0; k < wlen; k++)
                        if (wbuf[k] == L'\\' || wbuf[k] == L'/') base = &wbuf[k + 1];
                    for (k = 0; base[k] && out < sizeof(proc_name) - 1; k++)
                    {
                        WCHAR c = base[k];
                        if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                            (c >= L'0' && c <= L'9') || c == L'.' || c == L'_' || c == L'-')
                            proc_name[out++] = (char)c;
                        else
                            proc_name[out++] = '_';
                    }
                    if (out > 0) proc_name[out] = 0;
                }
            }
        }
    }

    mkdir( "/var/tmp/wa-lanes", 0755 );
    mkdir( "/var/tmp/wa-lanes/dumps", 0755 );
    snprintf( dump_path, sizeof(dump_path), "/var/tmp/wa-lanes/dumps/%s_%u_%lu.dmp",
              proc_name, (unsigned int)cur_pid, (unsigned long)time( NULL ) );

    fd = open( dump_path, O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC, 0644 );
    if (fd < 0) return;

    memset( &hdr, 0, sizeof(hdr) );
    hdr.Signature          = 0x504d444d; /* 'MDMP' */
    hdr.Version            = 42899;
    hdr.NumberOfStreams    = 8;
    hdr.StreamDirectoryRva = sizeof(hdr);
    hdr.CheckSum           = 0;
    hdr.TimeDateStamp      = (ULONG32)time( NULL );
    hdr.Flags              = 0x00000005; /* MiniDumpWithDataSegs | MiniDumpWithHandleData */
    mdmp_write_at( fd, 0, &hdr, sizeof(hdr) );

    memset( dirs, 0, sizeof(dirs) );
    rva = sizeof(hdr) + sizeof(dirs);

    /* Stream 0: SystemInfoStream (7) */
    memset( &sys_info, 0, sizeof(sys_info) );
    sys_info.ProcessorArchitecture = 9; /* PROCESSOR_ARCHITECTURE_AMD64 */
    sys_info.ProcessorLevel        = 6;
    sys_info.NumberOfProcessors    = peb ? (UCHAR)peb->NumberOfProcessors : 4;
    if (!sys_info.NumberOfProcessors) sys_info.NumberOfProcessors = 4;
    sys_info.ProductType           = VER_NT_WORKSTATION;
    sys_info.MajorVersion          = peb ? peb->OSMajorVersion : 10;
    sys_info.MinorVersion          = peb ? peb->OSMinorVersion : 0;
    sys_info.BuildNumber           = peb ? peb->OSBuildNumber : 19045;
    sys_info.PlatformId            = VER_PLATFORM_WIN32_NT;
    sys_info.SuiteMask             = VER_SUITE_TERMINAL;
    sys_info.CSDVersionRva         = rva + sizeof(sys_info);

    dirs[0].StreamType        = 7; /* SystemInfoStream */
    dirs[0].Location.Rva      = rva;
    dirs[0].Location.DataSize = sizeof(sys_info);
    mdmp_write_at( fd, rva, &sys_info, sizeof(sys_info) );
    rva += sizeof(sys_info);
    mdmp_write_at( fd, rva, &csd_len, sizeof(csd_len) );
    rva += sizeof(csd_len);
    mdmp_write_at( fd, rva, &csd_zero, sizeof(csd_zero) );
    rva += sizeof(csd_zero);
    rva = (rva + 3) & ~3u;

    /* Stream 1: MiscInfoStream (15) */
    memset( &misc_info, 0, sizeof(misc_info) );
    misc_info.SizeOfInfo = sizeof(misc_info);
    misc_info.Flags1     = 1; /* MINIDUMP_MISC1_PROCESS_ID */
    misc_info.ProcessId  = cur_pid;
    dirs[1].StreamType        = 15; /* MiscInfoStream */
    dirs[1].Location.Rva      = rva;
    dirs[1].Location.DataSize = sizeof(misc_info);
    mdmp_write_at( fd, rva, &misc_info, sizeof(misc_info) );
    rva += sizeof(misc_info);

    /* Write shared CONTEXT for ExceptionStream and ThreadListStream */
    ctx_rva = rva;
    mdmp_write_at( fd, ctx_rva, context, sizeof(*context) );
    rva += sizeof(*context);

    /* Stream 2: ExceptionStream (6) */
    memset( &exc_stream, 0, sizeof(exc_stream) );
    exc_stream.ThreadId = cur_tid;
    exc_stream.ExceptionRecord.ExceptionCode    = rec->ExceptionCode;
    exc_stream.ExceptionRecord.ExceptionFlags   = rec->ExceptionFlags;
    exc_stream.ExceptionRecord.ExceptionRecord  = (ULONG64)(ULONG_PTR)rec->ExceptionRecord;
    exc_stream.ExceptionRecord.ExceptionAddress = (ULONG64)(ULONG_PTR)rec->ExceptionAddress;
    exc_stream.ExceptionRecord.NumberParameters = min( (ULONG32)rec->NumberParameters, (ULONG32)EXCEPTION_MAXIMUM_PARAMETERS );
    for (i = 0; i < exc_stream.ExceptionRecord.NumberParameters; i++)
        exc_stream.ExceptionRecord.ExceptionInformation[i] = rec->ExceptionInformation[i];
    exc_stream.ThreadContext.DataSize = sizeof(*context);
    exc_stream.ThreadContext.Rva      = ctx_rva;

    dirs[2].StreamType        = 6; /* ExceptionStream */
    dirs[2].Location.Rva      = rva;
    dirs[2].Location.DataSize = sizeof(exc_stream);
    mdmp_write_at( fd, rva, &exc_stream, sizeof(exc_stream) );
    rva += sizeof(exc_stream);

    /* Determine crashing thread stack bounds */
    if (teb)
    {
        NT_TIB tib;
        if (virtual_uninterrupted_read_memory( teb, &tib, sizeof(tib) ) == sizeof(tib) &&
            (ULONG64)(ULONG_PTR)tib.StackBase > (ULONG64)(ULONG_PTR)tib.StackLimit)
        {
            stack_end = (ULONG64)(ULONG_PTR)tib.StackBase;
            if (context->Rsp >= (ULONG64)(ULONG_PTR)tib.StackLimit && context->Rsp < stack_end)
                stack_start = context->Rsp & ~(ULONG64)7;
            else
                stack_start = (ULONG64)(ULONG_PTR)tib.StackLimit;
        }
    }
    if (!stack_start || stack_end <= stack_start)
    {
        stack_start = context->Rsp ? (context->Rsp & ~(ULONG64)7) : 0x1000;
        stack_end = stack_start + 0x2000;
    }
    if (stack_end - stack_start > 0x20000)
        stack_end = stack_start + 0x20000; /* Cap stack snapshot to 128 KB */
    stack_size = (ULONG32)(stack_end - stack_start);

    if (context->Rip >= 0x80)
    {
        instr_start = context->Rip - 0x80;
        instr_size  = 0x100;
    }

    /* Stream 3: ThreadListStream (3) */
    {
        ULONG32 num_threads = 1;
        ULONG32 thd_list_rva = rva;
        mdmp_write_at( fd, rva, &num_threads, sizeof(num_threads) );
        rva += sizeof(num_threads);

        memset( &thd_entry, 0, sizeof(thd_entry) );
        thd_entry.ThreadId                 = cur_tid;
        thd_entry.SuspendCount             = 0;
        thd_entry.Teb                      = (ULONG64)(ULONG_PTR)teb;
        thd_entry.Stack.StartOfMemoryRange = stack_start;
        thd_entry.Stack.Memory.DataSize    = stack_size;
        thd_entry.Stack.Memory.Rva         = 0; /* Patched when MemoryListStream is written */
        thd_entry.ThreadContext.DataSize   = sizeof(*context);
        thd_entry.ThreadContext.Rva        = ctx_rva;

        mdmp_write_at( fd, rva, &thd_entry, sizeof(thd_entry) );
        rva += sizeof(thd_entry);

        dirs[3].StreamType        = 3; /* ThreadListStream */
        dirs[3].Location.Rva      = thd_list_rva;
        dirs[3].Location.DataSize = sizeof(num_threads) + sizeof(thd_entry);
    }

    /* Stream 4: ModuleListStream (4) */
    {
        ULONG32 mod_list_rva = rva;
        PEB_LDR_DATA *ldr = NULL;

        mods = mmap( NULL, MAX_MDMP_MODULES * sizeof(struct mod_item), PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0 );
        if (mods == MAP_FAILED) mods = NULL;

        if (mods && peb && virtual_uninterrupted_read_memory( &peb->LdrData, &ldr, sizeof(ldr) ) == sizeof(ldr) && ldr)
        {
            LIST_ENTRY *head = &ldr->InLoadOrderModuleList;
            LIST_ENTRY *curr = NULL;
            if (virtual_uninterrupted_read_memory( &head->Flink, &curr, sizeof(curr) ) == sizeof(curr))
            {
                while (curr && curr != head && n_mods < MAX_MDMP_MODULES)
                {
                    LDR_DATA_TABLE_ENTRY entry;
                    if (virtual_uninterrupted_read_memory( CONTAINING_RECORD( curr, LDR_DATA_TABLE_ENTRY, InLoadOrderLinks ),
                                                           &entry, sizeof(entry) ) != sizeof(entry))
                        break;
                    if (entry.DllBase && entry.SizeOfImage)
                    {
                        IMAGE_DOS_HEADER dos;
                        IMAGE_NT_HEADERS64 nth;
                        ULONG32 m_idx = n_mods++;
                        memset( &mods[m_idx], 0, sizeof(mods[m_idx]) );
                        mods[m_idx].base      = (ULONG64)(ULONG_PTR)entry.DllBase;
                        mods[m_idx].size      = entry.SizeOfImage;
                        mods[m_idx].timestamp = entry.TimeDateStamp;
                        if (virtual_uninterrupted_read_memory( entry.DllBase, &dos, sizeof(dos) ) == sizeof(dos) &&
                            dos.e_magic == IMAGE_DOS_SIGNATURE &&
                            virtual_uninterrupted_read_memory( (const char *)entry.DllBase + dos.e_lfanew, &nth, sizeof(nth) ) == sizeof(nth) &&
                            nth.Signature == IMAGE_NT_SIGNATURE)
                        {
                            mods[m_idx].timestamp = nth.FileHeader.TimeDateStamp;
                            mods[m_idx].checksum  = nth.OptionalHeader.CheckSum;
                        }
                        if (entry.FullDllName.Buffer && entry.FullDllName.Length >= sizeof(WCHAR))
                        {
                            ULONG32 wchars = min( (ULONG32)(entry.FullDllName.Length / sizeof(WCHAR)), (ULONG32)ARRAY_SIZE(mods[m_idx].name) - 1 );
                            if (virtual_uninterrupted_read_memory( entry.FullDllName.Buffer, mods[m_idx].name, wchars * sizeof(WCHAR) ) == wchars * sizeof(WCHAR))
                            {
                                mods[m_idx].name[wchars] = 0;
                                mods[m_idx].name_len = wchars;
                            }
                        }
                    }
                    curr = entry.InLoadOrderLinks.Flink;
                }
            }
        }

        mdmp_write_at( fd, rva, &n_mods, sizeof(n_mods) );
        rva += sizeof(n_mods) + n_mods * sizeof(struct mdmp_module);
        dirs[4].StreamType        = 4; /* ModuleListStream */
        dirs[4].Location.Rva      = mod_list_rva;
        dirs[4].Location.DataSize = sizeof(n_mods) + n_mods * sizeof(struct mdmp_module);

        for (i = 0; i < n_mods; i++)
        {
            struct mdmp_module m;
            ULONG32 byte_len = mods[i].name_len * sizeof(WCHAR);
            WCHAR zero = 0;

            memset( &m, 0, sizeof(m) );
            m.BaseOfImage   = mods[i].base;
            m.SizeOfImage   = mods[i].size;
            m.CheckSum      = mods[i].checksum;
            m.TimeDateStamp = mods[i].timestamp;
            m.ModuleNameRva = rva;

            mdmp_write_at( fd, rva, &byte_len, sizeof(byte_len) );
            rva += sizeof(byte_len);
            if (byte_len)
            {
                mdmp_write_at( fd, rva, mods[i].name, byte_len );
                rva += byte_len;
            }
            mdmp_write_at( fd, rva, &zero, sizeof(zero) );
            rva += sizeof(zero);

            mdmp_write_at( fd, mod_list_rva + sizeof(n_mods) + i * sizeof(m), &m, sizeof(m) );
        }
        rva = (rva + 3) & ~3u;
    }

    /* Stream 5: MemoryListStream (5) */
    {
        struct mdmp_range ranges[MAX_MDMP_RANGES];
        struct mdmp_memory_desc mdesc[MAX_MDMP_RANGES];
        ULONG32 num_ranges = 0;
        ULONG32 mem_list_rva = rva;
        ULONG64 regval[15];
        ULONG64 retaddrs[MAX_MDMP_RET_ADDRS];
        ULONG32 mod_hits[MAX_MDMP_MODULE_HITS];
        ULONG32 n_ret = 0, n_hits = 0;
        ULONG64 scan_addr, scan_end, val, page;
        ULONG32 k, m, pos, chunk, rip_idx;
        BYTE buf[4096];

        /* crashing thread stack (range 0, referenced by ThreadListStream) */
        mdmp_add_range( ranges, &num_ranges, stack_start, stack_size );

        /* 2 KB code window around the faulting instruction */
        if (context->Rip >= 0x400)
        {
            instr_start = context->Rip - 0x400;
            instr_size  = 0x800;
            if (mdmp_is_readable( instr_start, instr_size ))
                mdmp_add_range( ranges, &num_ranges, instr_start, instr_size );
            else
                instr_size = 0;
        }

        /* module containing Rip: PE headers + .pdata for unwinding */
        rip_idx = mdmp_find_module( mods, n_mods, context->Rip );
        if (rip_idx < n_mods) mdmp_add_module_hit( mods, rip_idx, mod_hits, &n_hits, ranges, &num_ranges );

        /* heap/object/vtable pages referenced by the general-purpose registers */
        regval[0]  = context->Rax; regval[1]  = context->Rbx; regval[2]  = context->Rcx;
        regval[3]  = context->Rdx; regval[4]  = context->Rsi; regval[5]  = context->Rdi;
        regval[6]  = context->Rbp; regval[7]  = context->R8;  regval[8]  = context->R9;
        regval[9]  = context->R10; regval[10] = context->R11; regval[11] = context->R12;
        regval[12] = context->R13; regval[13] = context->R14; regval[14] = context->R15;
        for (k = 0; k < ARRAY_SIZE(regval); k++)
        {
            ULONG64 ptr = regval[k];
            if (ptr < 0x10000 || ptr >= 0x7ffffffff000ULL) continue;
            page = ptr & ~0xfffULL;
            if (mdmp_is_readable( page, 0x1000 )) mdmp_add_range( ranges, &num_ranges, page, 0x1000 );
        }

        /* scan the saved stack for return addresses inside loaded modules,
         * capture a small code window around each and the module headers/.pdata */
        scan_end = min( stack_end, stack_start + 0x4000 );
        for (scan_addr = stack_start; scan_addr + 8 <= scan_end && n_ret < MAX_MDMP_RET_ADDRS; scan_addr += 8)
        {
            ULONG64 addr = scan_addr;
            if (virtual_uninterrupted_read_memory( (const void *)(ULONG_PTR)addr, &val, sizeof(val) ) != sizeof(val))
                continue;
            if (val < 0x10000 || val >= 0x7ffffffff000ULL) continue;
            k = mdmp_find_module( mods, n_mods, val );
            if (k >= n_mods) continue;
            for (m = 0; m < n_ret; m++)
                if (retaddrs[m] == val) break;
            if (m < n_ret) continue;
            retaddrs[n_ret++] = val;
            if (val >= 0x40 && mdmp_is_readable( val - 0x40, 0x80 ))
                mdmp_add_range( ranges, &num_ranges, val - 0x40, 0x80 );
            mdmp_add_module_hit( mods, k, mod_hits, &n_hits, ranges, &num_ranges );
        }

        rva += sizeof(num_ranges) + num_ranges * sizeof(struct mdmp_memory_desc);

        for (k = 0; k < num_ranges; k++)
        {
            ranges[k].rva = rva;
            for (pos = 0; pos < ranges[k].size; pos += sizeof(buf))
            {
                chunk = min( ranges[k].size - pos, (ULONG32)sizeof(buf) );
                memset( buf, 0, chunk );
                virtual_uninterrupted_read_memory( (const void *)(ULONG_PTR)(ranges[k].start + pos), buf, chunk );
                mdmp_write_at( fd, rva + pos, buf, chunk );
            }
            rva += ranges[k].size;
            if (k == 0) stack_rva = ranges[0].rva;
        }

        for (k = 0; k < num_ranges; k++)
        {
            mdesc[k].StartOfMemoryRange = ranges[k].start;
            mdesc[k].Memory.DataSize    = ranges[k].size;
            mdesc[k].Memory.Rva         = ranges[k].rva;
        }
        mdmp_write_at( fd, mem_list_rva, &num_ranges, sizeof(num_ranges) );
        mdmp_write_at( fd, mem_list_rva + sizeof(num_ranges), mdesc, num_ranges * sizeof(mdesc[0]) );

        /* Backpatch ThreadListStream Stack.Memory.Rva */
        thd_entry.Stack.Memory.Rva = stack_rva;
        mdmp_write_at( fd, dirs[3].Location.Rva + sizeof(ULONG32), &thd_entry, sizeof(thd_entry) );

        dirs[5].StreamType        = 5; /* MemoryListStream */
        dirs[5].Location.Rva      = mem_list_rva;
        dirs[5].Location.DataSize = sizeof(num_ranges) + num_ranges * sizeof(mdesc[0]);
    }

    /* Stream 6: HandleDataStream (12) */
    memset( &hds, 0, sizeof(hds) );
    hds.SizeOfHeader        = sizeof(hds);
    hds.SizeOfDescriptor    = 32; /* sizeof(MINIDUMP_HANDLE_DESCRIPTOR) */
    hds.NumberOfDescriptors = 0;
    dirs[6].StreamType        = 12; /* HandleDataStream */
    dirs[6].Location.Rva      = rva;
    dirs[6].Location.DataSize = sizeof(hds);
    mdmp_write_at( fd, rva, &hds, sizeof(hds) );
    rva += sizeof(hds);

    /* Write directory table */
    mdmp_write_at( fd, sizeof(hdr), dirs, sizeof(dirs) );
    close( fd );
    {
        char trace_path[512];
        snprintf( trace_path, sizeof(trace_path), "/var/tmp/wa-lanes/dumps/%s_%u_trace.txt",
                  proc_name, (unsigned int)cur_pid );
        flight_recorder_dump( trace_path );
    }
    ERR_(seh)( "Crash minidump written to %s (code=%08x rip=%p rsp=%p)\n",
               dump_path, (unsigned int)rec->ExceptionCode, (void *)context->Rip, (void *)context->Rsp );

    if (mods) munmap( mods, MAX_MDMP_MODULES * sizeof(struct mod_item) );
}


/***********************************************************************
 *           call_user_exception_dispatcher
 */
NTSTATUS call_user_exception_dispatcher( struct thread_data *data, EXCEPTION_RECORD *rec, CONTEXT *context )
{
    struct syscall_frame *frame = get_syscall_frame( data );
    struct exc_stack_layout *stack;
    NTSTATUS status = NtSetContextThread( GetCurrentThread(), context );

    if (rec && (rec->ExceptionCode == STATUS_FAIL_FAST_EXCEPTION ||
                rec->ExceptionCode == STATUS_STACK_BUFFER_OVERRUN ||
                rec->ExceptionCode == STATUS_BREAKPOINT ||
                (rec->ExceptionCode == STATUS_ACCESS_VIOLATION && rec->NumberParameters >= 2 && !rec->ExceptionInformation[1]) ||
                rec->ExceptionCode == 0xe0464645))
    {
        flight_recorder_log( "FAILFAST code=%08x rip=%p rsp=%p",
                             (unsigned int)rec->ExceptionCode,
                             context ? (void *)context->Rip : NULL,
                             context ? (void *)context->Rsp : NULL );
        write_crash_minidump( rec, context );
    }

    if (status)
    {
        flight_recorder_log( "DISPATCH_FAIL status=%08x code=%08x rip=%p",
                             (unsigned int)status, rec ? (unsigned int)rec->ExceptionCode : 0,
                             context ? (void *)context->Rip : NULL );
        write_crash_minidump( rec, context );
        return status;
    }
    stack = (struct exc_stack_layout *)((context->Rsp - sizeof(*stack) - xstate_size) & ~(ULONG_PTR)63);
    memmove( &stack->context, context, sizeof(*context) );

    if ((context->ContextFlags & CONTEXT_XSTATE) == CONTEXT_XSTATE)
    {
        XSAVE_AREA_HEADER *dst_xs = (XSAVE_AREA_HEADER *)(stack + 1);
        assert( !((ULONG_PTR)dst_xs & 63) );
        context_init_xstate( &stack->context, dst_xs );
        memcpy( dst_xs, &frame->xstate, xstate_size );
    }
    else context_init_xstate( &stack->context, NULL );

    stack->rec = *rec;
    /* fix up instruction pointer in context for EXCEPTION_BREAKPOINT */
    if (stack->rec.ExceptionCode == EXCEPTION_BREAKPOINT) stack->context.Rip--;
    stack->machine_frame.rip = stack->context.Rip;
    stack->machine_frame.rsp = stack->context.Rsp;
    frame->rbp = stack->context.Rbp;
    frame->rsp = (ULONG64)stack;
    frame->rip = (ULONG64)pKiUserExceptionDispatcher;
    frame->restore_flags |= CONTEXT_CONTROL;
    return status;
}


/***********************************************************************
 *           call_user_mode_callback
 */
extern NTSTATUS call_user_mode_callback( ULONG64 user_rsp, void **ret_ptr, ULONG *ret_len, void *func, TEB *teb );
__ASM_GLOBAL_FUNC( call_user_mode_callback,
                   "subq $0x58,%rsp\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 0x58\n\t")
                   "movq %rbp,0x50(%rsp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %rbp,0x50\n\t")
                   "leaq 0x50(%rsp),%rbp\n\t"
                   __ASM_CFI(".cfi_def_cfa_register %rbp\n\t")
                   "movq %rbx,-0x08(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %rbx,-0x08\n\t")
                   "movq %r12,-0x10(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r12,-0x10\n\t")
                   "movq %r13,-0x18(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r13,-0x18\n\t")
                   "movq %r14,-0x20(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r14,-0x20\n\t")
                   "movq %r15,-0x28(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r15,-0x28\n\t")
                   "stmxcsr -0x30(%rbp)\n\t"
                   "fnstcw -0x2c(%rbp)\n\t"
                   "movq %r8,%r13\n\t"         /* teb */
                   "movq %rsi,-0x38(%rbp)\n\t" /* ret_ptr */
                   "movq %rdx,-0x40(%rbp)\n\t" /* ret_len */
                   "movq (%r13),%rax\n\t"      /* NtCurrentTeb()->Tib.ExceptionList */
                   "movq %rax,-0x48(%rbp)\n\t"
                   "subq 0x328(%r13),%rsp\n\t" /* amd64_thread_data()->frame_size */
                   "andq $~63,%rsp\n\t"
                   "leaq 0x10(%rbp),%rax\n\t"
                   "movq %rax,0xa8(%rsp)\n\t"  /* frame->syscall_cfa */
                   "movw %cs,0x78(%rsp)\n\t"   /* frame->cs */
                   "movw %ss,0x90(%rsp)\n\t"   /* frame->ss */
                   "movq 0x378(%r13),%r14\n\t" /* thread_data->syscall_frame */
                   "movq %r14,0xa0(%rsp)\n\t"  /* frame->prev_frame */
                   "movq %rsp,0x378(%r13)\n\t" /* thread_data->syscall_frame */
                   "testl $1,0x380(%r13)\n\t"  /* thread_data->syscall_trace */
                   "jz 1f\n\t"
                   "movq %rdi,%r12\n\t"        /* user_rsp */
                   "movl 0x2c(%r12),%edi\n\t"  /* id */
                   "movq %rdi,-0x50(%rbp)\n\t"
                   "movq %rcx,%r15\n\t"        /* func */
                   "movq 0x20(%r12),%rsi\n\t"  /* args */
                   "movl 0x28(%r12),%edx\n\t"  /* len */
                   "call " __ASM_NAME("trace_usercall") "\n\t"
                   "movq %r12,%rdi\n\t"        /* user_rsp */
                   "movq %r15,%rcx\n"          /* func */
                   /* switch to user stack */
                   "1:\tmovq %rdi,%rsp\n\t"    /* user_rsp */
                   "movq 0x98(%r14),%rbp\n\t"  /* prev_frame->rbp */
                   "ldmxcsr 0xd8(%r14)\n\t"    /* prev_frame->xsave.MxCsr */
#if defined(__linux__) || defined(__FreeBSD__)
                   "movb $1,0x340(%r13)\n\t"   /* amd64_thread_data()->syscall_dispatch */
                   "movw 0x338(%r13),%ax\n"    /* amd64_thread_data()->fs */
                   "testw %ax,%ax\n\t"
                   "jz 1f\n\t"
                   "movw %ax,%fs\n"
                   "1:\n\t"
#elif defined __APPLE__
                   "movq %rcx,%r10\n\t"
                   "movq %r13,%rdi\n\t"
                   "xorl %esi,%esi\n\t"
                   "movl $0x3000003,%eax\n\t"  /* _thread_set_tsd_base */
                   "syscall\n\t"
                   "movq %r10,%rcx\n\t"
#endif
                   "movq 0x330(%r13),%r10\n\t" /* amd64_thread_data()->instrumentation_callback */
                   "movq (%r10),%r10\n\t"
                   "test %r10,%r10\n\t"
                   "jz 1f\n\t"
                   "xchgq %rcx,%r10\n"
                   "1:\n\t"
                   "xor %rbx,%rbx\n\t"
                   "xor %r12,%r12\n\t"
                   "xor %r13,%r13\n\t"
                   "xor %r14,%r14\n\t"
                   "xor %r15,%r15\n\t"
                   "jmpq *%rcx" )          /* func */


/***********************************************************************
 *           user_mode_callback_return
 */
extern void DECLSPEC_NORETURN user_mode_callback_return( void *ret_ptr, ULONG ret_len,
                                                         NTSTATUS status, TEB *teb );
__ASM_GLOBAL_FUNC( user_mode_callback_return,
                   "movq 0x378(%rcx),%r10\n\t" /* thread_data->syscall_frame */
                   "movq 0xa0(%r10),%r11\n\t"  /* frame->prev_frame */
                   "movq %r11,0x378(%rcx)\n\t" /* syscall_frame = prev_frame */
                   "movq 0xa8(%r10),%rbp\n\t"  /* frame->syscall_cfa */
                   "subq $0x10,%rbp\n\t"
                   __ASM_CFI(".cfi_def_cfa_register %rbp\n\t")
                   __ASM_CFI(".cfi_rel_offset %rbx,-0x08\n\t")
                   __ASM_CFI(".cfi_rel_offset %r12,-0x10\n\t")
                   __ASM_CFI(".cfi_rel_offset %r13,-0x18\n\t")
                   __ASM_CFI(".cfi_rel_offset %r14,-0x20\n\t")
                   __ASM_CFI(".cfi_rel_offset %r15,-0x28\n\t")
                   "movq -0x48(%rbp),%rax\n\t"
                   "movq %rax,(%rcx)\n\t"      /* teb->Tib.ExceptionList */
                   "movq -0x38(%rbp),%r10\n\t" /* ret_ptr */
                   "movq -0x40(%rbp),%r11\n\t" /* ret_len */
                   "movq %rdi,(%r10)\n\t"
                   "movl %esi,(%r11)\n\t"
                   "testl $1,0x380(%rcx)\n\t"  /* thread_data->syscall_trace */
                   "jz 1f\n\t"
                   "leaq -0x50(%rbp),%rsp\n\t"
                   "movq %rdx,%r15\n\t"        /* status */
                   "movq -0x50(%rbp),%rcx\n\t" /* id */
                   "call " __ASM_NAME("trace_userret") "\n\t"
                   "movq %r15,%rdx\n"
                   "1:\tldmxcsr -0x30(%rbp)\n\t"
                   "fnclex\n\t"
                   "fldcw -0x2c(%rbp)\n\t"
                   "movq -0x28(%rbp),%r15\n\t"
                   __ASM_CFI(".cfi_same_value %r15\n\t")
                   "movq -0x20(%rbp),%r14\n\t"
                   __ASM_CFI(".cfi_same_value %r14\n\t")
                   "movq -0x18(%rbp),%r13\n\t"
                   __ASM_CFI(".cfi_same_value %r13\n\t")
                   "movq -0x10(%rbp),%r12\n\t"
                   __ASM_CFI(".cfi_same_value %r12\n\t")
                   "movq -0x08(%rbp),%rbx\n\t"
                   __ASM_CFI(".cfi_same_value %rbx\n\t")
                   "leave\n"
                   __ASM_CFI(".cfi_def_cfa %rsp,8\n\t")
                   __ASM_CFI(".cfi_same_value %rbp\n\t")
                   "movq %rdx,%rax\n\t"
                   "retq" )


/***********************************************************************
 *           user_mode_abort_thread
 */
extern void DECLSPEC_NORETURN user_mode_abort_thread( NTSTATUS status, struct syscall_frame *frame );
__ASM_GLOBAL_FUNC( user_mode_abort_thread,
                   "movq 0xa8(%rsi),%rbp\n\t"  /* frame->syscall_cfa */
                   "subq $0x10,%rbp\n\t"
                   /* switch to kernel stack */
                   "movq %rbp,%rsp\n\t"
                   __ASM_CFI(".cfi_def_cfa %rbp,0x10\n\t")
                   __ASM_CFI(".cfi_offset %rip,-0x08\n\t")
                   __ASM_CFI(".cfi_offset %rbp,-0x10\n\t")
                   __ASM_CFI(".cfi_offset %rbx,-0x18\n\t")
                   __ASM_CFI(".cfi_offset %r12,-0x20\n\t")
                   __ASM_CFI(".cfi_offset %r13,-0x28\n\t")
                   __ASM_CFI(".cfi_offset %r14,-0x30\n\t")
                   __ASM_CFI(".cfi_offset %r15,-0x38\n\t")
                   "call " __ASM_NAME("abort_thread") )


/***********************************************************************
 *           KeUserModeCallback
 */
NTSTATUS KeUserModeCallback( ULONG id, const void *args, ULONG len, void **ret_ptr, ULONG *ret_len )
{
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    ULONG64 rsp = (frame->rsp - offsetof( struct callback_stack_layout, args_data[len] )) & ~15;
    struct callback_stack_layout *stack = (struct callback_stack_layout *)rsp;

    if ((char *)get_kernel_stack( data ) + min_kernel_stack > (char *)&frame) return STATUS_STACK_OVERFLOW;

    stack->args              = stack->args_data;
    stack->len               = len;
    stack->id                = id;
    stack->machine_frame.rip = frame->rip;
    stack->machine_frame.rsp = frame->rsp;
    memcpy( stack->args_data, args, len );
    return call_user_mode_callback( rsp, ret_ptr, ret_len, pKiUserCallbackDispatcher, data->teb );
}


/***********************************************************************
 *           NtCallbackReturn  (NTDLL.@)
 */
NTSTATUS WINAPI NtCallbackReturn( void *ret_ptr, ULONG ret_len, NTSTATUS status )
{
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );

    if (!frame->prev_frame) return STATUS_NO_CALLBACK_ACTIVE;
    user_mode_callback_return( ret_ptr, ret_len, status, data->teb );
}


/***********************************************************************
 *           is_privileged_instr
 *
 * Check if the fault location is a privileged instruction.
 */
static inline DWORD is_privileged_instr( CONTEXT *context )
{
    BYTE instr[16];
    unsigned int i, prefix_count = 0;
    unsigned int len = virtual_uninterrupted_read_memory( (BYTE *)context->Rip, instr, sizeof(instr) );

    for (i = 0; i < len; i++) switch (instr[i])
    {
    /* instruction prefixes */
    case 0x2e:  /* %cs: */
    case 0x36:  /* %ss: */
    case 0x3e:  /* %ds: */
    case 0x26:  /* %es: */
    case 0x40:  /* rex */
    case 0x41:  /* rex */
    case 0x42:  /* rex */
    case 0x43:  /* rex */
    case 0x44:  /* rex */
    case 0x45:  /* rex */
    case 0x46:  /* rex */
    case 0x47:  /* rex */
    case 0x48:  /* rex */
    case 0x49:  /* rex */
    case 0x4a:  /* rex */
    case 0x4b:  /* rex */
    case 0x4c:  /* rex */
    case 0x4d:  /* rex */
    case 0x4e:  /* rex */
    case 0x4f:  /* rex */
    case 0x64:  /* %fs: */
    case 0x65:  /* %gs: */
    case 0x66:  /* opcode size */
    case 0x67:  /* addr size */
    case 0xf0:  /* lock */
    case 0xf2:  /* repne */
    case 0xf3:  /* repe */
        if (++prefix_count >= 15) return EXCEPTION_ILLEGAL_INSTRUCTION;
        continue;

    case 0x0f: /* extended instruction */
        if (i == len - 1) return 0;
        switch (instr[i + 1])
        {
        case 0x06: /* clts */
        case 0x08: /* invd */
        case 0x09: /* wbinvd */
        case 0x20: /* mov crX, reg */
        case 0x21: /* mov drX, reg */
        case 0x22: /* mov reg, crX */
        case 0x23: /* mov reg drX */
            return EXCEPTION_PRIV_INSTRUCTION;
        }
        return 0;
    case 0x6c: /* insb (%dx) */
    case 0x6d: /* insl (%dx) */
    case 0x6e: /* outsb (%dx) */
    case 0x6f: /* outsl (%dx) */
    case 0xcd: /* int $xx */
    case 0xe4: /* inb al,XX */
    case 0xe5: /* in (e)ax,XX */
    case 0xe6: /* outb XX,al */
    case 0xe7: /* out XX,(e)ax */
    case 0xec: /* inb (%dx),%al */
    case 0xed: /* inl (%dx),%eax */
    case 0xee: /* outb %al,(%dx) */
    case 0xef: /* outl %eax,(%dx) */
    case 0xf4: /* hlt */
    case 0xfa: /* cli */
    case 0xfb: /* sti */
        return EXCEPTION_PRIV_INSTRUCTION;
    default:
        return 0;
    }
    return 0;
}


/***********************************************************************
 *           handle_syscall_opcode
 *
 * Handle syscall or 0x2e opcode.
 */
static void handle_syscall_opcode( ucontext_t *sigcontext, struct thread_data *data )
{
    extern const void *__wine_syscall_dispatcher_prolog_end_ptr;
    struct syscall_frame *frame = get_syscall_frame( data );

    TRACE_(seh)( "rax %#lx, rip %#lx.\n", (long)RAX_sig(sigcontext), (long)RIP_sig(sigcontext) );

    frame->rip = RIP_sig(sigcontext) + 0xb;
    frame->rcx = RIP_sig(sigcontext);
    frame->eflags = EFL_sig(sigcontext);
    frame->restore_flags = 0;
    if (instrumentation_callback) frame->restore_flags |= RESTORE_FLAGS_INSTRUMENTATION;
    RCX_sig(sigcontext) = (ULONG_PTR)frame;
    R11_sig(sigcontext) = frame->eflags;
    if (EFL_sig(sigcontext) & 0x100)
    {
        EFL_sig(sigcontext) &= ~0x100;  /* clear single-step flag */
        frame->restore_flags |= CONTEXT_CONTROL;
    }
    RIP_sig(sigcontext) = (ULONG64)__wine_syscall_dispatcher_prolog_end_ptr;
}


/***********************************************************************
 *           handle_interrupt
 *
 * Handle an interrupt.
 */
static inline BOOL handle_interrupt( struct thread_data *data, ucontext_t *sigcontext,
                                     EXCEPTION_RECORD *rec, struct xcontext *xcontext )
{
    CONTEXT *context = &xcontext->c;

    switch (ERROR_sig(sigcontext) >> 3)
    {
    case 0x29:
        /* __fastfail: process state is corrupted */
        flight_recorder_log( "FASTFAIL rcx=%llu rip=%p rsp=%p",
                             (unsigned long long)context->Rcx, (void *)context->Rip, (void *)context->Rsp );
        rec->ExceptionCode = STATUS_STACK_BUFFER_OVERRUN;
        rec->ExceptionFlags = EXCEPTION_NONCONTINUABLE;
        rec->NumberParameters = 1;
        rec->ExceptionInformation[0] = context->Rcx;
        NtRaiseException( rec, context, FALSE );
        return TRUE;
    case 0x2c:
        rec->ExceptionCode = STATUS_ASSERTION_FAILURE;
        break;
    case 0x2d:
        if (CS_sig(sigcontext) == cs64_sel)
        {
            switch (context->Rax)
            {
            case 1: /* BREAKPOINT_PRINT */
            case 3: /* BREAKPOINT_LOAD_SYMBOLS */
            case 4: /* BREAKPOINT_UNLOAD_SYMBOLS */
            case 5: /* BREAKPOINT_COMMAND_STRING (>= Win2003) */
                RIP_sig(sigcontext) += 3;
                leave_handler( data, sigcontext );
                return TRUE;
            }
        }
        context->Rip += 3;
        rec->ExceptionCode = EXCEPTION_BREAKPOINT;
        rec->ExceptionAddress = (void *)context->Rip;
        rec->NumberParameters = 1;
        rec->ExceptionInformation[0] = context->Rax;
        break;
    case 0x2e:
        if (CS_sig(sigcontext) != cs64_sel)
        {
            rec->ExceptionCode = EXCEPTION_ILLEGAL_INSTRUCTION;
            rec->ExceptionAddress = (void *)context->Rip;
            rec->NumberParameters = 0;
            break;
        }
        RIP_sig(sigcontext) += 2;
        handle_syscall_opcode( sigcontext, data );
        return TRUE;
    default:
        return FALSE;
    }
    setup_raise_exception( data, sigcontext, rec, xcontext );
    return TRUE;
}


#pragma pack(push,1)
union atl_thunk
{
    struct
    {
        UINT  movl;  /* movl this,4(%esp) */
        UINT  this;
        BYTE  jmp;   /* jmp func */
        int   func;
    } t1;
    struct
    {
        BYTE  movl;  /* movl this,ecx */
        UINT  this;
        BYTE  jmp;   /* jmp func */
        int   func;
    } t2;
    struct
    {
        BYTE  movl1; /* movl this,edx */
        UINT  this;
        BYTE  movl2; /* movl func,ecx */
        UINT  func;
        WORD  jmp;   /* jmp ecx */
    } t3;
    struct
    {
        BYTE  movl1; /* movl this,ecx */
        UINT  this;
        BYTE  movl2; /* movl func,eax */
        UINT  func;
        WORD  jmp;   /* jmp eax */
    } t4;
    struct
    {
        UINT  inst1; /* pop ecx
                      * pop eax
                      * push ecx
                      * jmp 4(%eax) */
        WORD  inst2;
    } t5;
};
#pragma pack(pop)

/**********************************************************************
 *		check_atl_thunk
 *
 * Check if code destination is an ATL thunk, and emulate it if so.
 */
static BOOL check_atl_thunk( struct thread_data *data, ucontext_t *sigcontext,
                             EXCEPTION_RECORD *rec, CONTEXT *context )
{
    const union atl_thunk *thunk = (const union atl_thunk *)rec->ExceptionInformation[1];
    union atl_thunk thunk_copy;
    SIZE_T thunk_len;

    if (CS_sig(sigcontext) == cs64_sel) return FALSE;

    thunk_len = virtual_uninterrupted_read_memory( thunk, &thunk_copy, sizeof(*thunk) );
    if (!thunk_len) return FALSE;

    if (thunk_len >= sizeof(thunk_copy.t1) &&
        thunk_copy.t1.movl == 0x042444c7 &&
        thunk_copy.t1.jmp == 0xe9)
    {
        if (!virtual_uninterrupted_write_memory( (DWORD *)context->Rsp + 1,
                                                 &thunk_copy.t1.this, sizeof(DWORD) ))
        {
            RIP_sig(sigcontext) = (DWORD_PTR)(&thunk->t1.func + 1) + thunk_copy.t1.func;
            TRACE( "emulating ATL thunk type 1 at %p, func=%p arg=%08x\n",
                   thunk, (void *)RIP_sig(sigcontext), thunk_copy.t1.this );
            goto done;
        }
    }
    else if (thunk_len >= sizeof(thunk_copy.t2) &&
             thunk_copy.t2.movl == 0xb9 &&
             thunk_copy.t2.jmp == 0xe9)
    {
        RCX_sig(sigcontext) = thunk_copy.t2.this;
        RIP_sig(sigcontext) = (DWORD_PTR)(&thunk->t2.func + 1) + thunk_copy.t2.func;
        TRACE( "emulating ATL thunk type 2 at %p, func=%p ecx=%p\n", thunk,
               (void *)RIP_sig(sigcontext), (void *)RCX_sig(sigcontext) );
        goto done;
    }
    else if (thunk_len >= sizeof(thunk_copy.t3) &&
             thunk_copy.t3.movl1 == 0xba &&
             thunk_copy.t3.movl2 == 0xb9 &&
             thunk_copy.t3.jmp == 0xe1ff)
    {
        RDX_sig(sigcontext) = thunk_copy.t3.this;
        RCX_sig(sigcontext) = thunk_copy.t3.func;
        RIP_sig(sigcontext) = thunk_copy.t3.func;
        TRACE( "emulating ATL thunk type 3 at %p, func=%p ecx=%p edx=%p\n", thunk,
               (void *)RIP_sig(sigcontext), (void *)RCX_sig(sigcontext), (void *)RDX_sig(sigcontext) );
        goto done;
    }
    else if (thunk_len >= sizeof(thunk_copy.t4) &&
             thunk_copy.t4.movl1 == 0xb9 &&
             thunk_copy.t4.movl2 == 0xb8 &&
             thunk_copy.t4.jmp == 0xe0ff)
    {
        RCX_sig(sigcontext) = thunk_copy.t4.this;
        RAX_sig(sigcontext) = thunk_copy.t4.func;
        RIP_sig(sigcontext) = thunk_copy.t4.func;
        TRACE( "emulating ATL thunk type 4 at %p, func=%p eax=%p ecx=%p\n", thunk,
               (void *)RIP_sig(sigcontext), (void *)RAX_sig(sigcontext), (void *)RCX_sig(sigcontext) );
        goto done;
    }
    else if (thunk_len >= sizeof(thunk_copy.t5) &&
             thunk_copy.t5.inst1 == 0xff515859 &&
             thunk_copy.t5.inst2 == 0x0460)
    {
        DWORD func, sp[2];
        if (virtual_uninterrupted_read_memory( (DWORD *)context->Rsp, sp, sizeof(sp) ) == sizeof(sp) &&
            virtual_uninterrupted_read_memory( (DWORD *)(ULONG_PTR)sp[1] + 1, &func, sizeof(DWORD) ) == sizeof(DWORD) &&
            !virtual_uninterrupted_write_memory( (DWORD *)context->Rsp + 1, &sp[0], sizeof(sp[0]) ))
        {
            RCX_sig(sigcontext) = sp[0];
            RAX_sig(sigcontext) = sp[1];
            RSP_sig(sigcontext) += sizeof(DWORD);
            RIP_sig(sigcontext) = func;
            TRACE( "emulating ATL thunk type 5 at %p, func=%p eax=%p ecx=%p esp=%p\n",
                   thunk, (void *)RIP_sig(sigcontext), (void *)RAX_sig(sigcontext),
                   (void *)RCX_sig(sigcontext), (void *)RSP_sig(sigcontext) );
            goto done;
        }
    }
    return FALSE;

 done:
    leave_handler( data, sigcontext );
    return TRUE;
}


/***********************************************************************
 *           handle_syscall_fault
 *
 * Handle a page fault happening during a system call.
 */
static BOOL handle_syscall_fault( struct thread_data *data, ucontext_t *sigcontext, EXCEPTION_RECORD *rec, CONTEXT *context )
{
    struct syscall_frame *frame;
    DWORD i;

    if (!is_inside_syscall( data, RSP_sig(sigcontext) )) return FALSE;

    TRACE_(seh)( "code=%x flags=%x addr=%p ip=%lx\n",
                 rec->ExceptionCode, rec->ExceptionFlags, rec->ExceptionAddress, context->Rip );
    for (i = 0; i < rec->NumberParameters; i++)
        TRACE_(seh)( " info[%d]=%016lx\n", i, rec->ExceptionInformation[i] );
    TRACE_(seh)( " rax=%016lx rbx=%016lx rcx=%016lx rdx=%016lx\n",
                 context->Rax, context->Rbx, context->Rcx, context->Rdx );
    TRACE_(seh)( " rsi=%016lx rdi=%016lx rbp=%016lx rsp=%016lx\n",
                 context->Rsi, context->Rdi, context->Rbp, context->Rsp );
    TRACE_(seh)( "  r8=%016lx  r9=%016lx r10=%016lx r11=%016lx\n",
                 context->R8, context->R9, context->R10, context->R11 );
    TRACE_(seh)( " r12=%016lx r13=%016lx r14=%016lx r15=%016lx\n",
                 context->R12, context->R13, context->R14, context->R15 );

    if (data->jmp_buf)
    {
        TRACE_(seh)( "returning to handler\n" );
        RDI_sig(sigcontext) = (ULONG_PTR)data->jmp_buf;
        RSI_sig(sigcontext) = 1;
        RIP_sig(sigcontext) = (ULONG_PTR)longjmp;
        data->jmp_buf = NULL;
        return TRUE;
    }
    if ((frame = get_syscall_frame( data )))
    {
        TRACE_(seh)( "returning to user mode ip=%016lx ret=%08x\n", frame->rip, rec->ExceptionCode );
        RAX_sig(sigcontext) = rec->ExceptionCode;
        R13_sig(sigcontext) = (ULONG_PTR)data->teb;
        RSP_sig(sigcontext) = (ULONG_PTR)frame;
        RIP_sig(sigcontext) = (ULONG_PTR)__wine_syscall_dispatcher_return;
        return TRUE;
    }
    return FALSE;
}


/***********************************************************************
 *           handle_syscall_trap
 *
 * Handle a trap exception during a system call.
 */
static BOOL handle_syscall_trap( struct thread_data *data, ucontext_t *sigcontext, siginfo_t *siginfo )
{
    struct syscall_frame *frame = get_syscall_frame( data );

    /* disallow single-stepping through a syscall */

    if ((void *)RIP_sig( sigcontext ) == __wine_syscall_dispatcher
        || (void *)RIP_sig( sigcontext ) == __wine_syscall_dispatcher_instrumentation)
    {
        extern const void *__wine_syscall_dispatcher_prolog_end_ptr;

        RIP_sig( sigcontext ) = (ULONG64)__wine_syscall_dispatcher_prolog_end_ptr;
    }
    else if ((void *)RIP_sig( sigcontext ) == __wine_unix_call_dispatcher)
    {
        extern const void *__wine_unix_call_dispatcher_prolog_end_ptr;

        RIP_sig( sigcontext ) = (ULONG64)__wine_unix_call_dispatcher_prolog_end_ptr;
        R10_sig( sigcontext ) = RCX_sig( sigcontext );
        fixup_frame_fpu_state( frame, sigcontext );
    }
    else if (siginfo->si_code == 4 /* TRAP_HWBKPT */ &&
             (is_inside_syscall( data, RSP_sig(sigcontext) ) ||
              is_inside_signal_stack( data, (void *)RSP_sig(sigcontext) )))
    {
        TRACE_(seh)( "ignoring HWBKPT rip=%p\n", (void *)RIP_sig(sigcontext) );
        return TRUE;
    }
    else return FALSE;

    TRACE_(seh)( "ignoring trap in syscall rip=%p eflags=%08x\n",
                 (void *)RIP_sig(sigcontext), (ULONG)EFL_sig(sigcontext) );

    frame->rip = *(ULONG64 *)RSP_sig( sigcontext );
    frame->eflags = EFL_sig(sigcontext);
    frame->restore_flags = CONTEXT_CONTROL;
    if (instrumentation_callback) frame->restore_flags |= RESTORE_FLAGS_INSTRUMENTATION;

    RCX_sig( sigcontext ) = (ULONG64)frame;
    RSP_sig( sigcontext ) += sizeof(ULONG64);
    EFL_sig( sigcontext ) &= ~0x100;  /* clear single-step flag */
    return TRUE;
}


/***********************************************************************
 *           check_invalid_gsbase
 *
 * Check for fault caused by invalid %gs value (some copy protection schemes mess with it).
 */
static inline BOOL check_invalid_gsbase( struct thread_data *data, ucontext_t *ucontext )
{
    extern const void *__wine_syscall_dispatcher_gs_load_ptr;
    extern const void *__wine_unix_call_dispatcher_gs_load_ptr;

    const void *rip = (void *)RIP_sig(ucontext);
    BYTE instr[16];
    unsigned int i, len, prefix_count = 0;
    ULONG_PTR cur_gsbase = 0;

    if (!data->teb) return FALSE;
    if (CS_sig(ucontext) != cs64_sel) return FALSE;
    if (((ERROR_sig(ucontext) >> 1) & 0x09) == EXCEPTION_EXECUTE_FAULT) return FALSE;

#ifdef __linux__
    if (user_shared_data->ProcessorFeatures[PF_RDWRFSGSBASE_AVAILABLE])
        __asm__("rdgsbase %0" : "=r" (cur_gsbase));
    else
        arch_prctl( ARCH_GET_GS, &cur_gsbase );
#elif defined(__FreeBSD__) || defined(__FreeBSD_kernel__)
    amd64_get_gsbase( (void**)&cur_gsbase );
#elif defined(__NetBSD__)
    sysarch( X86_64_GET_GSBASE, &cur_gsbase );
#elif defined(__APPLE__)
    /* init_handler() has already reset GSBASE, we can't determine what it was before the signal */
#endif

    if (cur_gsbase == (ULONG_PTR)data->teb) return FALSE;

    if (rip != __wine_syscall_dispatcher_gs_load_ptr && rip != __wine_unix_call_dispatcher_gs_load_ptr)
    {
        len = virtual_uninterrupted_read_memory( rip, instr, sizeof(instr) );
        if (!len) return FALSE;

        for (i = 0; i < len; i++)
        {
            switch (instr[i])
            {
            /* instruction prefixes */
            case 0x2e:  /* %cs: */
            case 0x36:  /* %ss: */
            case 0x3e:  /* %ds: */
            case 0x26:  /* %es: */
            case 0x40:  /* rex */
            case 0x41:  /* rex */
            case 0x42:  /* rex */
            case 0x43:  /* rex */
            case 0x44:  /* rex */
            case 0x45:  /* rex */
            case 0x46:  /* rex */
            case 0x47:  /* rex */
            case 0x48:  /* rex */
            case 0x49:  /* rex */
            case 0x4a:  /* rex */
            case 0x4b:  /* rex */
            case 0x4c:  /* rex */
            case 0x4d:  /* rex */
            case 0x4e:  /* rex */
            case 0x4f:  /* rex */
            case 0x64:  /* %fs: */
            case 0x66:  /* opcode size */
            case 0x67:  /* addr size */
            case 0xf0:  /* lock */
            case 0xf2:  /* repne */
            case 0xf3:  /* repe */
                if (++prefix_count >= 15) return FALSE;
                continue;
            case 0x65:  /* %gs: */
                break;
            default:
                return FALSE;
            }
            break;
        }
    }

    TRACE( "gsbase %016lx teb %p at instr %p, fixing up\n", cur_gsbase, data->teb, instr );

#ifdef __linux__
    arch_prctl( ARCH_SET_GS, data->teb );
#elif defined(__FreeBSD__) || defined(__FreeBSD_kernel__)
    amd64_set_gsbase( data->teb );
#elif defined(__NetBSD__)
    sysarch( X86_64_SET_GSBASE, &data->teb );
#elif defined(__APPLE__)
    /* leave_handler() will set GSBASE to the TEB */
#endif
    return TRUE;
}


/**********************************************************************
 *		segv_handler
 *
 * Handler for SIGSEGV and related errors.
 */
/*
 * Thaw scope: WINE_DEP_THAW_EXES='a.exe:b.exe' whitelists main-image
 * basenames for the DEP-off execute thaw.  A process that disabled DEP
 * (ProcessExecuteFlags MEM_EXECUTE_OPTION_DISABLE -- .NET Native images via
 * DllCharacteristics) has writable pages executable on Windows: Calculator
 * and WhatsApp's CLR jump into patchable stubs inside their RW GC heap,
 * which Wine maps NX, and the jump faults EXECUTE forever (Calculator's
 * retarget loop burned the whole 1 MB main-stack reserve).  Grant
 * PAGE_EXECUTE_READWRITE to the faulted committed writable page once and
 * resume.  Chromium children also run DEP-off for JIT but use guard-page
 * control flow their VEH expects to fault (NOACCESS pages are excluded)
 * and explicit RX allocations, and thawing pages their protocol expects to
 * fault corrupted it: with a global thaw the msedge.dll+0x2d2e44c CHECK
 * fired (gate60/61: browser gone); without any thaw the .NET clients die
 * (gate63: WhatsApp root gone early).  So the shim is opt-in per image.
 */
static BOOL thaw_allowed( void )
{
    static int cached = -1;
    const char *list;

    if (cached >= 0) return cached;
    list = getenv( "WINE_DEP_THAW_EXES" );
    cached = 0;
    if (list && list[0])
    {
        extern PEB *peb;
        const WCHAR *path = peb->ProcessParameters->ImagePathName.Buffer;
        const WCHAR *base = path, *p;
        for (p = path; *p; p++) if (*p == L'\\' || *p == L'/') base = p + 1;
        while (*list)
        {
            const char *end = strchr( list, ':' );
            size_t len = end ? (size_t)(end - list) : strlen( list );
            WCHAR wbuf[128];
            size_t i, blen = wcslen( base );
            (void)wbuf;
            if (len && len < ARRAYSIZE( wbuf ))
            {
                BOOL match = (blen == len);
                for (i = 0; match && i < len; i++)
                {
                    WCHAR a = base[i], b = (WCHAR)(unsigned char)list[i];
                    if (a >= L'A' && a <= L'Z') a += 32;
                    if (b >= L'A' && b <= L'Z') b += 32;
                    if (a != b) match = FALSE;
                }
                if (match && !base[len]) { cached = 1; break; }
            }
            if (!end) break;
            list = end + 1;
        }
    }
    return cached;
}

static void segv_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );
    struct xcontext context;
    EXCEPTION_RECORD rec = { .ExceptionAddress = (void *)RIP_sig(sigcontext) };

    save_context( data, &context, sigcontext );

    switch(TRAP_sig(sigcontext))
    {
    case TRAP_x86_OFLOW:   /* Overflow exception */
        rec.ExceptionCode = EXCEPTION_INT_OVERFLOW;
        break;
    case TRAP_x86_BOUND:   /* Bound range exception */
        rec.ExceptionCode = EXCEPTION_ARRAY_BOUNDS_EXCEEDED;
        break;
    case TRAP_x86_PRIVINFLT:   /* Invalid opcode exception */
        rec.ExceptionCode = EXCEPTION_ILLEGAL_INSTRUCTION;
        break;
    case TRAP_x86_STKFLT:  /* Stack fault */
        rec.ExceptionCode = EXCEPTION_STACK_OVERFLOW;
        break;
    case TRAP_x86_SEGNPFLT:  /* Segment not present exception */
    case TRAP_x86_PROTFLT:   /* General protection fault */
        {
            WORD err = ERROR_sig(sigcontext);
            if (!err && (rec.ExceptionCode = is_privileged_instr( &context.c ))) break;
            if ((err & 7) == 2 && handle_interrupt( data, sigcontext, &rec, &context )) return;
            rec.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
            rec.NumberParameters = 2;
            rec.ExceptionInformation[0] = 0;
            /* if error contains a LDT selector, use that as fault address */
            if ((err & 7) == 4) rec.ExceptionInformation[1] = err & ~7;
            else rec.ExceptionInformation[1] = 0xffffffffffffffff;
        }
        break;
    case TRAP_x86_PAGEFLT:  /* Page fault */
        rec.NumberParameters = 2;
        rec.ExceptionInformation[0] = (ERROR_sig(sigcontext) >> 1) & 0x09;
        rec.ExceptionInformation[1] = (ULONG_PTR)siginfo->si_addr;
        if (!virtual_handle_fault( data, &rec, (void *)RSP_sig(sigcontext) ) ||
            check_invalid_gsbase( data, sigcontext ))
        {
            leave_handler( data, sigcontext );
            return;
        }
        if (rec.ExceptionInformation[0] == EXCEPTION_WRITE_FAULT && !rec.ExceptionInformation[1])
        {
            const unsigned char *pc = (const unsigned char *)RIP_sig(sigcontext);
            if (pc && pc[0] == 0x4c && pc[1] == 0x89 && pc[2] == 0x02 &&
                pc[3] == 0x49 && pc[4] == 0xf7 && pc[5] == 0xd0 &&
                pc[6] == 0x4c && pc[7] == 0x89 && pc[8] == 0x42 && pc[9] == 0x08 &&
                !RDX_sig(sigcontext))
            {
                void *rbp_val = (void *)RBP_sig(sigcontext);
                void **head_ptr = (void **)R14_sig(sigcontext);
                if (!virtual_uninterrupted_write_memory( head_ptr, &rbp_val, sizeof(rbp_val) ))
                {
                    RIP_sig(sigcontext) += 10;
                    leave_handler( data, sigcontext );
                    return;
                }
            }
        }
        if (rec.ExceptionCode == EXCEPTION_ACCESS_VIOLATION &&
            rec.ExceptionInformation[0] == EXCEPTION_EXECUTE_FAULT)
        {
            ULONG flags;
            NtQueryInformationProcess( GetCurrentProcess(), ProcessExecuteFlags,
                                       &flags, sizeof(flags), NULL );
            /* send EXCEPTION_EXECUTE_FAULT only if data execution prevention is enabled */
            if (!(flags & MEM_EXECUTE_OPTION_DISABLE)) rec.ExceptionInformation[0] = EXCEPTION_READ_FAULT;
            if (!(flags & MEM_EXECUTE_OPTION_DISABLE_THUNK_EMULATION) &&
                check_atl_thunk( data, sigcontext, &rec, &context.c ))
                return;
            if ((flags & MEM_EXECUTE_OPTION_DISABLE) && thaw_allowed())
            {
                static void *thawed[16];
                static unsigned int thawed_count;
                MEMORY_BASIC_INFORMATION info;
                SIZE_T old_size;
                ULONG old_prot;
                ULONG i, new_prot;

                for (i = 0; i < thawed_count && i < ARRAYSIZE( thawed ); i++)
                    if (thawed[i] == siginfo->si_addr) break;
                if (i >= thawed_count && thawed_count < ARRAYSIZE( thawed ))
                {
                    if (!NtQueryVirtualMemory( GetCurrentProcess(), siginfo->si_addr, MemoryBasicInformation,
                                               &info, sizeof(info), &old_size ) &&
                        info.State == MEM_COMMIT &&
                        (info.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE |
                                         PAGE_EXECUTE_WRITECOPY)))
                    {
                        new_prot = info.Protect & ~(PAGE_NOCACHE | PAGE_WRITECOMBINE | PAGE_GUARD |
                                                    PAGE_NOACCESS);
                        if (!(new_prot & PAGE_EXECUTE)) new_prot |= PAGE_EXECUTE_READWRITE;
                        if (!NtProtectVirtualMemory( GetCurrentProcess(), &info.BaseAddress,
                                                     &info.RegionSize, new_prot, &old_prot ))
                        {
                            thawed[thawed_count++] = siginfo->si_addr;
                            TRACE_(seh)( "DEP-off thaw: %p -> %08x (%u pages)\n",
                                         info.BaseAddress, new_prot,
                                         (unsigned int)(info.RegionSize / 0x1000) );
                            leave_handler( data, sigcontext );
                            return;
                        }
                    }
                }
            }
        }
        break;
    case TRAP_x86_ALIGNFLT:  /* Alignment check exception */
        if (EFL_sig(sigcontext) & 0x00040000)
        {
            EFL_sig(sigcontext) &= ~0x00040000;  /* reset AC flag */
            leave_handler( data, sigcontext );
            return;
        }
        rec.ExceptionCode = EXCEPTION_DATATYPE_MISALIGNMENT;
        break;
    default:
        ERR_(seh)( "Got unexpected trap %ld\n", (ULONG_PTR)TRAP_sig(sigcontext) );
        /* fall through */
    case TRAP_x86_NMI:       /* NMI interrupt */
    case TRAP_x86_DNA:       /* Device not available exception */
    case TRAP_x86_DOUBLEFLT: /* Double fault exception */
    case TRAP_x86_TSSFLT:    /* Invalid TSS exception */
    case TRAP_x86_MCHK:      /* Machine check exception */
    case TRAP_x86_CACHEFLT:  /* Cache flush exception */
        rec.ExceptionCode = EXCEPTION_ILLEGAL_INSTRUCTION;
        break;
    }
    if (handle_syscall_fault( data, sigcontext, &rec, &context.c )) return;
    setup_raise_exception( data, sigcontext, &rec, &context );
}


/**********************************************************************
 *		trap_handler
 *
 * Handler for SIGTRAP.
 */
static void trap_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );
    struct xcontext context;
    EXCEPTION_RECORD rec = { .ExceptionAddress = (void *)RIP_sig(sigcontext) };

    if (handle_syscall_trap( data, sigcontext, siginfo )) return;

    save_context( data, &context, sigcontext );

    switch (TRAP_sig(sigcontext))
    {
    case TRAP_x86_TRCTRAP:
        rec.ExceptionCode = EXCEPTION_SINGLE_STEP;

        /* when single stepping can't tell whether this is a hw bp or a
         * single step interrupt. try to avoid as much overhead as possible
         * and only do a server call if there is any hw bp enabled. */
        if (!(context.c.EFlags & 0x100) || (context.c.Dr7 & 0xff))
        {
            /* (possible) hardware breakpoint, fetch the debug registers */
            DWORD saved_flags = context.c.ContextFlags;
            context.c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            NtGetContextThread(GetCurrentThread(), &context.c);
            context.c.ContextFlags |= saved_flags;  /* restore flags */
        }
        context.c.EFlags &= ~0x100;  /* clear single-step flag */
        break;
    case TRAP_x86_BPTFLT:
        rec.ExceptionAddress = (char *)rec.ExceptionAddress - 1;  /* back up over the int3 instruction */
        /* fall through */
    default:
        rec.ExceptionCode = EXCEPTION_BREAKPOINT;
        rec.NumberParameters = 1;
        rec.ExceptionInformation[0] = 0;
        break;
    }
    setup_raise_exception( data, sigcontext, &rec, &context );
}


/**********************************************************************
 *		fpe_handler
 *
 * Handler for SIGFPE.
 */
static void fpe_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );
    struct xcontext context;
    EXCEPTION_RECORD rec = { .ExceptionAddress = (void *)RIP_sig(sigcontext) };

    save_context( data, &context, sigcontext );

    switch (siginfo->si_code)
    {
    case FPE_FLTSUB:
        rec.ExceptionCode = EXCEPTION_ARRAY_BOUNDS_EXCEEDED;
        break;
    case FPE_INTDIV:
        rec.ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;
        break;
    case FPE_INTOVF:
        rec.ExceptionCode = EXCEPTION_INT_OVERFLOW;
        break;
    case FPE_FLTDIV:
        rec.ExceptionCode = EXCEPTION_FLT_DIVIDE_BY_ZERO;
        break;
    case FPE_FLTOVF:
        rec.ExceptionCode = EXCEPTION_FLT_OVERFLOW;
        break;
    case FPE_FLTUND:
        rec.ExceptionCode = EXCEPTION_FLT_UNDERFLOW;
        break;
    case FPE_FLTRES:
        rec.ExceptionCode = EXCEPTION_FLT_INEXACT_RESULT;
        break;
    case FPE_FLTINV:
    default:
        if (context.c.FltSave.StatusWord & 0x40)
            rec.ExceptionCode = EXCEPTION_FLT_STACK_CHECK;
        else
            rec.ExceptionCode = EXCEPTION_FLT_INVALID_OPERATION;
        break;
    }

    if (TRAP_sig(sigcontext) == TRAP_x86_CACHEFLT)
    {
        rec.NumberParameters = 2;
        rec.ExceptionInformation[0] = 0;
        rec.ExceptionInformation[1] = context.c.FltSave.MxCsr;
        if (CS_sig(sigcontext) != cs64_sel)
        {
            switch (siginfo->si_code)
            {
            case FPE_FLTDIV:
            case FPE_FLTINV:
                rec.ExceptionCode = STATUS_FLOAT_MULTIPLE_TRAPS;
                break;
            case FPE_FLTOVF:
            case FPE_FLTUND:
            case FPE_FLTRES:
                rec.ExceptionCode = STATUS_FLOAT_MULTIPLE_FAULTS;
                break;
            default:
                FIXME("unknown SIMD exception: %#x\n", siginfo->si_code);
                rec.ExceptionCode = STATUS_FLOAT_MULTIPLE_TRAPS;
                break;
            }
        }
    }
    setup_raise_exception( data, sigcontext, &rec, &context );
}


/**********************************************************************
 *		int_handler
 *
 * Handler for SIGINT.
 */
static void int_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );
    HANDLE handle;

    if (p__wine_ctrl_routine)
    {
        if (!NtCreateThreadEx( &handle, THREAD_ALL_ACCESS, NULL, NtCurrentProcess(),
                               p__wine_ctrl_routine, 0 /* CTRL_C_EVENT */, 0, 0, 0, 0, NULL ))
            NtClose( handle );
    }
    leave_handler( data, sigcontext );
}


/**********************************************************************
 *		abrt_handler
 *
 * Handler for SIGABRT.
 */
static void abrt_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );
    struct xcontext context;
    EXCEPTION_RECORD rec = { .ExceptionCode = EXCEPTION_WINE_ASSERTION,
                             .ExceptionFlags = EXCEPTION_NONCONTINUABLE,
                             .ExceptionAddress = (void *)RIP_sig(sigcontext) };

    save_context( data, &context, sigcontext );
    setup_raise_exception( data, sigcontext, &rec, &context );
}


/**********************************************************************
 *		quit_handler
 *
 * Handler for SIGQUIT.
 */
static void quit_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );

    /* Audit (Phase 4): fatal SIGQUIT abort diagnostic (stderr one-liner on
     * the quit signal path only, like abort_thread); retained. */
    fprintf( stderr, "WINE SIGQUIT gettid=%d pid=%d code=%d sender=%d\n", gettid(), getpid(), siginfo ? siginfo->si_code : -1, siginfo ? siginfo->si_pid : 0 );
    if (is_inside_syscall( data, RSP_sig(sigcontext) )) abort_thread( 0 );
    user_mode_abort_thread( 0, get_syscall_frame( data ));
}


/**********************************************************************
 *		usr1_handler
 *
 * Handler for SIGUSR1, used to signal a thread that it got suspended.
 */
static void usr1_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );

    if (!data->teb)
    {
        server_select( NULL, 0, SELECT_INTERRUPTIBLE, 0, NULL, NULL );
    }
    else if (is_inside_syscall( data, RSP_sig(sigcontext) ))
    {
        struct syscall_frame *frame = get_syscall_frame( data );
        ULONG64 saved_compaction = 0;
        I386_CONTEXT *wow_context;
        struct xcontext *context;

        context = (struct xcontext *)(((ULONG_PTR)RSP_sig(sigcontext) - 128 /* red zone */ - sizeof(*context)) & ~15);
        if ((char *)context < (char *)get_kernel_stack( data ))
        {
            ERR_(seh)( "kernel stack overflow.\n" );
            return;
        }
        context->c.ContextFlags = CONTEXT_FULL | CONTEXT_SEGMENTS | CONTEXT_EXCEPTION_REQUEST;
        if (frame->restore_flags & RESTORE_FLAGS_INCOMPLETE_FRAME_CONTEXT)
        {
            frame->restore_flags &= ~RESTORE_FLAGS_INCOMPLETE_FRAME_CONTEXT;
            frame->eflags = 0x200;
            fixup_frame_fpu_state( frame, sigcontext );
        }
        NtGetContextThread( GetCurrentThread(), &context->c );
        if (xstate_extended_features)
        {
            if (user_shared_data->XState.CompactionEnabled)
                frame->xstate.CompactionMask |= xstate_extended_features;
            context_init_xstate( &context->c, &frame->xstate );
            saved_compaction = frame->xstate.CompactionMask;
        }
        wait_suspend( &context->c );
        if (xstate_extended_features) frame->xstate.CompactionMask = saved_compaction;
        if (context->c.ContextFlags & 0x40)
        {
            /* xstate is updated directly in frame's xstate */
            context->c.ContextFlags &= ~0x40;
            frame->restore_flags |= 0x40;
        }
        if ((wow_context = get_cpu_area( data, IMAGE_FILE_MACHINE_I386 ))
             && (wow_context->ContextFlags & CONTEXT_I386_CONTROL) == CONTEXT_I386_CONTROL)
        {
            WOW64_CPURESERVED *cpu = data->teb->TlsSlots[WOW64_TLS_CPURESERVED];

            cpu->Flags |= WOW64_CPURESERVED_FLAG_RESET_STATE;
        }
        NtSetContextThread( GetCurrentThread(), &context->c );
    }
    else
    {
        struct xcontext context;

        save_context( data, &context, sigcontext );
        context.c.ContextFlags |= CONTEXT_EXCEPTION_REPORTING;
        if (is_wow64() && context.c.SegCs == cs64_sel) context.c.ContextFlags |= CONTEXT_EXCEPTION_ACTIVE;
        wait_suspend( &context.c );
        restore_context( data, &context, sigcontext );
    }
}


#if defined(__APPLE__) || defined(__linux__)
/**********************************************************************
 *		sigsys_handler
 *
 * Handler for SIGSYS, signals that a non-existent system call was invoked.
 * On Mac, this is only called on macOS 14 Sonoma and later.
 */
static void sigsys_handler( int signal, siginfo_t *siginfo, void *_sigcontext )
{
    ucontext_t *sigcontext = _sigcontext;
    struct thread_data *data = init_handler( sigcontext );

#ifdef __linux__
    if (!syscall_dispatch_enabled)
    {
        prctl( PR_SET_SYSCALL_USER_DISPATCH, PR_SYS_DISPATCH_OFF, 0, 0, 0 );
        RIP_sig(sigcontext) -= 2;  /* retry the syscall */
        return;
    }
#endif
    handle_syscall_opcode( _sigcontext, data );
}
#endif


/***********************************************************************
 *           ldt_set_entry
 */
void ldt_set_entry( WORD sel, LDT_ENTRY entry )
{
#ifdef linux
    struct modify_ldt_s ldt_info = { .entry_number = sel >> 3 };
    int ret;

    ldt_info.base_addr       = ldt_get_base( entry );
    ldt_info.limit           = entry.LimitLow | (entry.HighWord.Bits.LimitHi << 16);
    ldt_info.seg_32bit       = entry.HighWord.Bits.Default_Big;
    ldt_info.contents        = (entry.HighWord.Bits.Type >> 2) & 3;
    ldt_info.read_exec_only  = !(entry.HighWord.Bits.Type & 2);
    ldt_info.limit_in_pages  = entry.HighWord.Bits.Granularity;
    ldt_info.seg_not_present = !entry.HighWord.Bits.Pres;
    ldt_info.usable          = entry.HighWord.Bits.Sys;
    if ((ret = modify_ldt( &ldt_info ))) ERR( "modify_ldt failed %d\n", ret );
#elif defined(__APPLE__)
    if (i386_set_ldt(sel >> 3, (union ldt_entry *)&entry, 1) < 0) perror("i386_set_ldt");
#elif defined(__FreeBSD__)
    struct i386_ldt_args p;
    p.start = sel >> 3;
    p.descs = (struct user_segment_descriptor *)&entry;
    p.num   = 1;
    if (sysarch(I386_SET_LDT, &p) == -1)
    {
        perror("i386_set_ldt");
        exit(1);
    }
#else
    fprintf( stderr, "No LDT support on this platform\n" );
    exit(1);
#endif
}


/**********************************************************************
 *           get_thread_ldt_entry
 */
NTSTATUS get_thread_ldt_entry( HANDLE handle, THREAD_DESCRIPTOR_INFORMATION *info, ULONG len )
{
    THREAD_BASIC_INFORMATION tbi;
    NTSTATUS status;

    if (len != sizeof(*info)) return STATUS_INFO_LENGTH_MISMATCH;
    if (info->Selector >> 16) return STATUS_UNSUCCESSFUL;
    if (is_gdt_sel( info->Selector )) return STATUS_UNSUCCESSFUL;

    if (handle != GetCurrentThread())
    {
        status = NtQueryInformationThread( handle, ThreadBasicInformation, &tbi, sizeof(tbi), NULL );
        if (status) return status;
    }
    else
    {
        TEB *teb = NtCurrentTeb();
        if (!teb) return STATUS_ACCESS_DENIED;
        tbi.ClientId = teb->ClientId;
    }
    return ldt_get_entry( info->Selector, tbi.ClientId, &info->Entry );
}


/**********************************************************************
 *		signal_alloc_thread
 */
NTSTATUS signal_alloc_thread( TEB *teb )
{
    struct amd64_thread_data *thread_data = (struct amd64_thread_data *)&teb->GdiTebBatch;
    WOW_TEB *wow_teb = get_wow_teb( teb );

    if (wow_teb)
    {
        if (!fs32_sel)
        {
            thread_data->fs = ldt_alloc_entry( ldt_make_fs32_entry( wow_teb ));
            if (!thread_data->fs) return STATUS_TOO_MANY_THREADS;
        }
        else thread_data->fs = fs32_sel;
    }
    thread_data->frame_size = frame_size;
    return STATUS_SUCCESS;
}


/**********************************************************************
 *		signal_free_thread
 */
void signal_free_thread( TEB *teb )
{
    struct amd64_thread_data *thread_data = (struct amd64_thread_data *)&teb->GdiTebBatch;

    if (teb->WowTebOffset && !fs32_sel) ldt_free_entry( thread_data->fs );
}


/**********************************************************************
 *		signal_disable_syscall_dispatch
 */
void signal_disable_syscall_dispatch(void)
{
    if (InterlockedExchange( &syscall_dispatch_enabled, FALSE )) TRACE_(seh)( "disabled\n" );
}

#ifdef __APPLE__
/**********************************************************************
 *		mac_thread_gsbase
 */
static void *mac_thread_gsbase(void)
{
    struct thread_identifier_info tiinfo;
    unsigned int info_count = THREAD_IDENTIFIER_INFO_COUNT;

    mach_port_t self = mach_thread_self();
    kern_return_t kr = thread_info(self, THREAD_IDENTIFIER_INFO, (thread_info_t) &tiinfo, &info_count);
    mach_port_deallocate(mach_task_self(), self);

    if (kr == KERN_SUCCESS) return (void*)tiinfo.thread_handle;
    return NULL;
}
#endif

#ifdef __linux__
static uintptr_t libc_addr, libc_size;

static int libc_addr_cb( struct dl_phdr_info *info, size_t info_size, void *arg )
{
    uintptr_t restorer_addr = (uintptr_t)arg;
    uintptr_t size = 0;

    for (unsigned int i = 0; i < info->dlpi_phnum; ++i)
        size = max( size, info->dlpi_phdr[i].p_vaddr + info->dlpi_phdr[i].p_memsz );

    if (restorer_addr < info->dlpi_addr || restorer_addr >= info->dlpi_addr + size)
        return 0;

    libc_addr = info->dlpi_addr;
    libc_size = size;
    TRACE_(seh)( "found signal trampoline in %s\n", info->dlpi_name);
    return 1;
}
#endif

/**********************************************************************
 *		signal_init_process
 */
void signal_init_process( TEB *teb )
{
    struct sigaction sig_act;
    WOW_TEB *wow_teb = get_wow_teb( teb );
    void *ptr;

    if (user_shared_data->XState.Size) xstate_size = user_shared_data->XState.Size - sizeof(XSAVE_FORMAT);
    frame_size = offsetof( struct syscall_frame, xstate ) + xstate_size;
    xstate_extended_features = user_shared_data->XState.EnabledFeatures & ~(UINT64)3;

    /* sneak in a syscall dispatcher pointer at a fixed address (7ffe1000) */
    ptr = (char *)user_shared_data + page_size;
    anon_mmap_fixed( ptr, page_size, PROT_READ | PROT_WRITE, 0 );
    *(void **)ptr = __wine_syscall_dispatcher;
    /* the GC-poll slot (7ffe1008) is now mapped; wait-entry polls may read it */
    wine_gc_poll_ready = 1;
    init_fast_leaf_table();

    __asm__( "movw %%cs,%0" : "=m" (cs64_sel) );
    __asm__( "movw %%ss,%0" : "=m" (ds64_sel) );

    if (wow_teb)
    {
#ifdef __linux__
        cs32_sel = 0x23;
        fs32_sel = alloc_fs_sel( -1, wow_teb );
#elif defined(__APPLE__)
        cs32_sel = ldt_alloc_entry( ldt_make_cs32_entry() );
#elif defined(__FreeBSD__)
        cs32_sel = GSEL(GUCODE32_SEL, SEL_UPL);
#endif
    }

    alloc_syscall_frame( (frame_size + 63) & ~63 );
    signal_alloc_thread( teb );

    sig_act.sa_mask = server_block_set;
    sig_act.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;

    sig_act.sa_sigaction = int_handler;
    if (sigaction( SIGINT, &sig_act, NULL ) == -1) goto error;
    sig_act.sa_sigaction = fpe_handler;
    if (sigaction( SIGFPE, &sig_act, NULL ) == -1) goto error;
    sig_act.sa_sigaction = abrt_handler;
    if (sigaction( SIGABRT, &sig_act, NULL ) == -1) goto error;
    sig_act.sa_sigaction = quit_handler;
    if (sigaction( SIGQUIT, &sig_act, NULL ) == -1) goto error;
    sig_act.sa_sigaction = usr1_handler;
    if (sigaction( SIGUSR1, &sig_act, NULL ) == -1) goto error;
    sig_act.sa_sigaction = trap_handler;
    if (sigaction( SIGTRAP, &sig_act, NULL ) == -1) goto error;
    sig_act.sa_sigaction = segv_handler;
    if (sigaction( SIGSEGV, &sig_act, NULL ) == -1) goto error;
    if (sigaction( SIGILL, &sig_act, NULL ) == -1) goto error;
    if (sigaction( SIGBUS, &sig_act, NULL ) == -1) goto error;
#if defined(__APPLE__) || defined(__linux__)
    sig_act.sa_sigaction = sigsys_handler;
    if (sigaction( SIGSYS, &sig_act, NULL ) == -1) goto error;
#endif

#ifdef __linux__
    if (syscall_dispatch_enabled)
    {
        struct sigaction act;

        if (sigaction( SIGSYS, NULL, &act ) == -1)
        {
            WARN_(seh)( "failed to retrieve signal restorer trampoline\n" );
            syscall_dispatch_enabled = FALSE;
        }
        else if (!dl_iterate_phdr( libc_addr_cb, act.sa_restorer ))
        {
            WARN_(seh)( "could not find library containing signal restorer trampoline\n" );
            syscall_dispatch_enabled = FALSE;
        }
    }
#endif

    return;

 error:
    perror("sigaction");
    exit(1);
}


/***********************************************************************
 *           init_syscall_frame
 */
void init_syscall_frame( LPTHREAD_START_ROUTINE entry, void *arg, TEB *teb )
{
    struct thread_data *data = get_thread_data();
    struct syscall_frame *frame = get_syscall_frame( data );
    struct amd64_thread_data *thread_data = amd64_thread_data( data );
    CONTEXT *ctx, context = { 0 };
    I386_CONTEXT *wow_context;
    void *callback;

    assert( thread_data->frame_size == frame_size );
    thread_data->instrumentation_callback = &instrumentation_callback;

#if defined __linux__
    arch_prctl( ARCH_SET_GS, teb );
    if (fs32_sel)
    {
        arch_prctl( ARCH_GET_FS, &thread_data->pthread_teb );
        alloc_fs_sel( fs32_sel >> 3, get_wow_teb( teb ));
    }
    if (syscall_dispatch_enabled && prctl( PR_SET_SYSCALL_USER_DISPATCH, PR_SYS_DISPATCH_ON,
                                           libc_addr, libc_size, &thread_data->syscall_dispatch ) < 0)
        WARN_(seh)( "could not enable syscall user dispatch\n" );
#elif defined (__FreeBSD__) || defined (__FreeBSD_kernel__)
    amd64_set_gsbase( teb );
    amd64_get_fsbase( &thread_data->pthread_teb );
#elif defined(__NetBSD__)
    sysarch( X86_64_SET_GSBASE, &teb );
#elif defined (__APPLE__)
    thread_data->pthread_teb = mac_thread_gsbase();
#else
# error Please define setting %gs for your architecture
#endif

    context.ContextFlags = CONTEXT_ALL | CONTEXT_EXCEPTION_REPORTING | CONTEXT_EXCEPTION_ACTIVE;
    context.Rcx    = (ULONG_PTR)entry;
    context.Rdx    = (ULONG_PTR)arg;
    context.Rsp    = (ULONG_PTR)teb->Tib.StackBase - 0x28;
    context.Rip    = (ULONG_PTR)pRtlUserThreadStart;
    context.SegCs  = cs64_sel;
    context.SegDs  = ds64_sel;
    context.SegEs  = ds64_sel;
    context.SegFs  = thread_data->fs;
    context.SegGs  = ds64_sel;
    context.SegSs  = ds64_sel;
    context.EFlags = 0x200;
    context.FltSave.ControlWord = 0x27f;
    context.FltSave.MxCsr = context.MxCsr = 0x1f80;

    if ((wow_context = get_cpu_area( data, IMAGE_FILE_MACHINE_I386 )))
    {
        wow_context->ContextFlags = CONTEXT_I386_ALL;
        if (user_shared_data->XState.EnabledFeatures) wow_context->ContextFlags |= CONTEXT_I386_XSTATE;
        wow_context->Eax = (ULONG_PTR)entry;
        wow_context->Ebx = (arg == peb ? (ULONG_PTR)wow_peb : (ULONG_PTR)arg);
        wow_context->Esp = get_wow_teb( teb )->Tib.StackBase - 16;
        wow_context->Eip = pLdrSystemDllInitBlock->pRtlUserThreadStart;
        wow_context->SegCs = cs32_sel;
        wow_context->SegDs = ds64_sel;
        wow_context->SegEs = ds64_sel;
        wow_context->SegFs = thread_data->fs;
        wow_context->SegGs = ds64_sel;
        wow_context->SegSs = ds64_sel;
        wow_context->EFlags = 0x202;
        wow_context->FloatSave.ControlWord = context.FltSave.ControlWord;
        *(XSAVE_FORMAT *)wow_context->ExtendedRegisters = context.FltSave;
    }

    if (data->suspend) wait_suspend( &context );

    ctx = (CONTEXT *)((ULONG_PTR)context.Rsp & ~15) - 1;
    *ctx = context;
    ctx->ContextFlags = CONTEXT_FULL;
    memset( &frame->xstate, 0, sizeof(frame->xstate) );
    if (user_shared_data->XState.CompactionEnabled)
        frame->xstate.CompactionMask = 0x8000000000000000 | user_shared_data->XState.EnabledFeatures;
    signal_set_full_context( ctx );

    frame->cs  = cs64_sel;
    frame->ss  = ds64_sel;
    frame->rsp = (ULONG64)ctx - 8;
    frame->rip = (ULONG64)pLdrInitializeThunk;
    frame->rcx = (ULONG64)ctx;
    if ((callback = instrumentation_callback))
    {
        frame->r10 = frame->rip;
        frame->rip = (ULONG64)callback;
    }

    pthread_sigmask( SIG_UNBLOCK, &server_block_set, NULL );
}


/***********************************************************************
 *           signal_start_thread
 */
__ASM_GLOBAL_FUNC( signal_start_thread,
                   "subq $0x38,%rsp\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 0x38\n\t")
                   "movq %rbp,0x30(%rsp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %rbp,0x30\n\t")
                   "leaq 0x30(%rsp),%rbp\n\t"
                   __ASM_CFI(".cfi_def_cfa_register %rbp\n\t")
                   "movq %rbx,-0x08(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %rbx,-0x08\n\t")
                   "movq %r12,-0x10(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r12,-0x10\n\t")
                   "movq %r13,-0x18(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r13,-0x18\n\t")
                   "movq %r14,-0x20(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r14,-0x20\n\t")
                   "movq %r15,-0x28(%rbp)\n\t"
                   __ASM_CFI(".cfi_rel_offset %r15,-0x28\n\t")
                   "leaq 0x10(%rbp),%r9\n\t"       /* syscall_cfa */
                   /* set syscall frame */
                   "movq 0x378(%rdx),%r8\n\t"      /* thread_data->syscall_frame */
                   "orq %r8,%r8\n\t"
                   "jnz 1f\n\t"
                   "movq %rsp,%r8\n\t"
                   "subq 0x328(%rdx),%r8\n\t"      /* amd64_thread_data()->frame_size */
                   "andq $~63,%r8\n\t"
                   "movq %r8,0x378(%rdx)\n"        /* thread_data->syscall_frame */
                   "1:\tmovq $0,0xa0(%r8)\n\t"     /* frame->prev_frame */
                   "movq %r9,0xa8(%r8)\n\t"        /* frame->syscall_cfa */
                   "movl $0,0xb4(%r8)\n\t"         /* frame->restore_flags */
                   "stmxcsr 0x33c(%rdx)\n\t"       /* amd64_thread_data()->mxcsr */
                   /* switch to kernel stack */
                   "movq %r8,%rsp\n\t"
                   "movq %rdx,%r13\n\t"            /* teb */
                   "call " __ASM_NAME("init_syscall_frame") "\n\t"
                   "movq %rsp,%rcx\n\t"            /* frame */
                   "jmp " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_return") )


/***********************************************************************
 *           __wine_syscall_dispatcher
 */
__ASM_GLOBAL_FUNC( __wine_syscall_dispatcher,
                   __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_gs_load") ":\n\t"
                   "movq %gs:0x378,%rcx\n\t"       /* thread_data->syscall_frame */
                   "testl $1,%gs:0x380\n\t"        /* thread_data->syscall_trace */
                   "jnz " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_slow") "\n\t"
                   "cmpl $512,%eax\n\t"
                   "jae " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_slow") "\n\t"
                   "movl %eax,%eax\n\t"
                   "leaq " __ASM_NAME("fast_leaf_ntdll") "(%rip),%r11\n\t"
                   "movq (%r11,%rax,8),%r11\n\t"
                   "testq %r11,%r11\n\t"
                   "jz " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_slow") "\n\t"
                   "movl %eax,0xb0(%rcx)\n\t"      /* frame->syscall_id */
                   "movq %r10,0x40(%rcx)\n\t"      /* frame->r10 (1st arg) */
                   "movq %rdx,0x18(%rcx)\n\t"      /* frame->rdx (2nd arg) */
                   "movq %r8,0x30(%rcx)\n\t"       /* frame->r8  (3rd arg) */
                   "movq %r9,0x38(%rcx)\n\t"       /* frame->r9  (4th arg) */
                   "movq %r10,%rcx\n\t"            /* Win64 1st arg */
                   "subq $0x20,%rsp\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 0x20\n\t")
                   "callq *%r11\n\t"
                   "addq $0x20,%rsp\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset -0x20\n\t")
                   "cmpl $0x7fffffff,%eax\n\t"
                   "je 1f\n\t"
                   "ret\n"
                   "1:\tmovq %gs:0x378,%rcx\n\t"
                   "movl 0xb0(%rcx),%eax\n\t"
                   "movq 0x40(%rcx),%r10\n\t"
                   "movq 0x18(%rcx),%rdx\n\t"
                   "movq 0x30(%rcx),%r8\n\t"
                   "movq 0x38(%rcx),%r9\n"
                   __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_slow") ":\n\t"
                   "popq 0x70(%rcx)\n\t"           /* frame->rip */
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   __ASM_CFI_REG_IS_AT2(rip, rcx, 0xf0,0x00)
                   "pushfq\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 8\n\t")
                   "popq 0x80(%rcx)\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   "movl $0,0xb4(%rcx)\n\t"        /* frame->restore_flags */
                   __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_prolog_end") ":\n\t"
                   "movq %rbx,0x08(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT1(rbx, rcx, 0x08)
                   "movq %rdx,0x18(%rcx)\n\t"
                   "movq %rsi,0x20(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT1(rsi, rcx, 0x20)
                   "movq %rdi,0x28(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT1(rdi, rcx, 0x28)
                   "movq %r12,0x50(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r12, rcx, 0xd0, 0x00)
                   "movq %r13,0x58(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r13, rcx, 0xd8, 0x00)
                   "movq %r14,0x60(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r14, rcx, 0xe0, 0x00)
                   "movq %r15,0x68(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r15, rcx, 0xe8, 0x00)
                   "movw %cs,0x78(%rcx)\n\t"
                   "movq %rsp,0x88(%rcx)\n\t"
                   __ASM_CFI_CFA_IS_AT2(rcx, 0x88, 0x01)
                   "movw %ss,0x90(%rcx)\n\t"
                   "movq %rbp,0x98(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(rbp, rcx, 0x98, 0x01)
                   "movq %gs:0x30,%r13\n\t"        /* teb */
                   "movl %eax,0xb0(%rcx)\n\t"      /* frame->syscall_id */
                   /* Legends of Runeterra hooks the first system call return instruction, and
                    * depends on us returning to it. Adjust the return address accordingly. */
                   "subq $0xb,0x70(%rcx)\n\t"
                   "cmpb $0,0x7ffe0285\n\t"        /* user_shared_data->ProcessorFeatures[PF_XSAVE_ENABLED] */
                   "jz 2f\n\t"
                   "movl 0x7ffe03d8,%eax\n\t"      /* user_shared_data->XState.EnabledFeatures */
                   "xorl %edx,%edx\n\t"
                   "andl $7,%eax\n\t"
                   "xorq %rbp,%rbp\n\t"
                   "movq %rbp,0x2c0(%rcx)\n\t"
                   "movq %rbp,0x2c8(%rcx)\n\t"
                   "movq %rbp,0x2d0(%rcx)\n\t"
                   "testl $2,0x7ffe03ec\n\t"       /* user_shared_data->XState.CompactionEnabled */
                   "jz 1f\n\t"
                   "movq %rbp,0x2d8(%rcx)\n\t"
                   "movq %rbp,0x2e0(%rcx)\n\t"
                   "movq %rbp,0x2e8(%rcx)\n\t"
                   "movq %rbp,0x2f0(%rcx)\n\t"
                   "movq %rbp,0x2f8(%rcx)\n\t"
                   /* The xsavec instruction is not supported by
                    * binutils < 2.25. */
                   ".byte 0x48, 0x0f, 0xc7, 0xa1, 0xc0, 0x00, 0x00, 0x00\n\t" /* xsavec64 0xc0(%rcx) */
                   "stmxcsr 0xd8(%rcx)\n\t"        /* frame->xsave.MxCsr */
                   "jmp 3f\n"
                   "1:\txsave64 0xc0(%rcx)\n\t"
                   "jmp 3f\n"
                   "2:\tfxsave64 0xc0(%rcx)\n"
                   "3:\tleaq 0x98(%rcx),%rbp\n\t"
                   __ASM_CFI_CFA_IS_AT1(rbp, 0x70)
                   __ASM_CFI_REG_IS_AT1(rip, rbp, 0x58)
                   __ASM_CFI_REG_IS_AT2(rbx, rbp, 0xf0, 0x7e)
                   __ASM_CFI_REG_IS_AT2(rsi, rbp, 0x88, 0x7f)
                   __ASM_CFI_REG_IS_AT2(rdi, rbp, 0x90, 0x7f)
                   __ASM_CFI_REG_IS_AT2(r12, rbp, 0xb8, 0x7f)
                   __ASM_CFI_REG_IS_AT1(r13, rbp, 0x40)
                   __ASM_CFI_REG_IS_AT1(r14, rbp, 0x48)
                   __ASM_CFI_REG_IS_AT1(r15, rbp, 0x50)
                   __ASM_CFI_REG_IS_AT1(rbp, rbp, 0x00)
                   "leaq 0x28(%rsp),%r15\n\t"      /* 5th argument */
                   /* switch to kernel stack */
                   "movq %rcx,%rsp\n\t"
                   /* we're now on the kernel stack, stitch unwind info with previous frame */
                   __ASM_CFI_CFA_IS_AT1(rbp, 0x10) /* frame->syscall_cfa */
                   __ASM_CFI(".cfi_offset %rip,-0x08\n\t")
                   __ASM_CFI(".cfi_offset %rbp,-0x10\n\t")
                   __ASM_CFI(".cfi_offset %rbx,-0x18\n\t")
                   __ASM_CFI(".cfi_offset %r12,-0x20\n\t")
                   __ASM_CFI(".cfi_offset %r13,-0x28\n\t")
                   __ASM_CFI(".cfi_offset %r14,-0x30\n\t")
                   __ASM_CFI(".cfi_offset %r15,-0x38\n\t")
                   __ASM_CFI(".cfi_undefined %rdi\n\t")
                   __ASM_CFI(".cfi_undefined %rsi\n\t")
                   /* When on the kernel stack, use %r13 instead of %gs to access the TEB.
                    * (on macOS, signal handlers set gsbase to pthread_teb when on the kernel stack).
                    */
#ifdef __linux__
                   "movb $0,0x340(%r13)\n\t"       /* amd64_thread_data()->syscall_dispatch */
                   "movq 0x320(%r13),%rsi\n\t"     /* amd64_thread_data()->pthread_teb */
                   "testq %rsi,%rsi\n\t"
                   "jz 2f\n\t"
                   "cmpb $0,0x7ffe028a\n\t"        /* user_shared_data->ProcessorFeatures[PF_RDWRFSGSBASE_AVAILABLE] */
                   "jz 1f\n\t"
                   "wrfsbase %rsi\n\t"
                   "jmp 2f\n"
                   "1:\tmov $0x1002,%edi\n\t"      /* ARCH_SET_FS */
                   "mov $158,%eax\n\t"             /* SYS_arch_prctl */
                   "syscall\n\t"
                   "leaq -0x98(%rbp),%rcx\n"
                   "2:\n\t"
#elif defined(__FreeBSD__)
                   "movq 0x320(%r13),%rsi\n\t"     /* amd64_thread_data()->pthread_teb */
                   "testq %rsi,%rsi\n\t"
                   "jz 2f\n\t"
                   "cmpb $0,0x7ffe028a\n\t"        /* user_shared_data->ProcessorFeatures[PF_RDWRFSGSBASE_AVAILABLE] */
                   "jz 1f\n\t"
                   "wrfsbase %rsi\n\t"
                   "jmp 2f\n"
                   "1:\n\t"
                   "pushq %r8\n\t"
                   "pushq %r9\n\t"
                   "pushq %r10\n\t"
                   "pushq %r11\n\t"
                   "movq $0xa5,%rax\n\t"           /* sysarch */
                   "movq $0x81,%rdi\n\t"           /* AMD64_SET_FSBASE */
                   "syscall\n\t"
                   "popq %r11\n\t"
                   "popq %r10\n\t"
                   "popq %r9\n\t"
                   "popq %r8\n\t"
                   "leaq -0x98(%rbp),%rcx\n"
                   "2:\n\t"
#elif defined __APPLE__
                   "movq 0x320(%r13),%rdi\n\t"     /* amd64_thread_data()->pthread_teb */
                   "xorl %esi,%esi\n\t"
                   "movl $0x3000003,%eax\n\t"      /* _thread_set_tsd_base */
                   "syscall\n\t"
                   "leaq -0x98(%rbp),%rcx\n"
#endif
                   "ldmxcsr 0x33c(%r13)\n\t"       /* amd64_thread_data()->mxcsr */
                   "movl 0xb0(%rcx),%eax\n\t"      /* frame->syscall_id */
                   "movq 0x18(%rcx),%r11\n\t"      /* 2nd argument */
                   "movl %eax,%ebx\n\t"
                   "shrl $8,%ebx\n\t"
                   "andl $0x30,%ebx\n\t"           /* syscall table number */
                   "movq 0x370(%r13),%rcx\n\t"     /* thread_data->syscall_table */
                   "leaq (%rcx,%rbx,2),%rbx\n\t"
                   "andl $0xfff,%eax\n\t"          /* syscall number */
                   "cmpq 16(%rbx),%rax\n\t"        /* table->ServiceLimit */
                   "jae " __ASM_LOCAL_LABEL("bad_syscall") "\n\t"
                   "movq (%rbx),%rcx\n\t"          /* table->ServiceTable */
                   "movq (%rcx,%rax,8),%r12\n\t"
                   "movq 24(%rbx),%rcx\n\t"        /* table->ArgumentTable */
                   "movzbl (%rcx,%rax),%ecx\n\t"
                   "subq $0x30,%rcx\n\t"
                   "jbe 1f\n\t"
                   "subq %rcx,%rsp\n\t"
                   "shrq $3,%rcx\n\t"
                   "andq $~15,%rsp\n\t"
                   "movq %rsp,%rdi\n\t"
                   "leaq 16(%r15),%rsi\n\t"        /* 7th argument */
                   "cld\n\t"
                   "rep; movsq\n"
                   "1:\ttestl $1,0x380(%r13)\n\t"  /* thread_data->syscall_trace */
                   "jnz " __ASM_LOCAL_LABEL("trace_syscall") "\n\t"
                   "movq %r10,%rdi\n\t"            /* 1st argument */
                   "movq %r11,%rsi\n\t"            /* 2nd argument */
                   "movq %r8,%rdx\n\t"             /* 3rd argument */
                   "movq %r9,%rcx\n\t"             /* 4th argument */
                   "movq (%r15),%r8\n\t"           /* 5th argument */
                   "movq 8(%r15),%r9\n\t"          /* 6th argument */
                   "callq *%r12\n\t"
                   /* GC safepoint poll: a runtime can register a callback
                    * (WINE_RegisterGcPoll) that parks the thread while a
                    * cooperative GC suspension is in flight; the callback
                    * preserves %rax, and %rcx is recomputed below. */
                   "movq 0x7ffe1008,%r10\n\t"
                   "testq %r10,%r10\n\t"
                   "jz 5f\n\t"
                   "movq %rax,%r11\n\t"
                   "callq *%r10\n\t"
                   "movq %r11,%rax\n"
                   "5:\tleaq -0x98(%rbp),%rcx\n\t"
                   __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_return") ":\n\t"
                   /* push rbp-based kernel stack cfi */
                   __ASM_CFI(".cfi_remember_state\n\t")
                   __ASM_CFI_CFA_IS_AT2(rcx, 0xa8, 0x01) /* frame->syscall_cfa */
                   "leaq 0x70(%rcx),%rsp\n\t"      /* %rsp > frame means no longer inside syscall */
#if defined(__linux__) || defined(__FreeBSD__)
                   "movb $1,0x340(%r13)\n\t"       /* amd64_thread_data()->syscall_dispatch */
                   "movw 0x338(%r13),%dx\n"        /* amd64_thread_data()->fs */
                   "testw %dx,%dx\n\t"
                   "jz 1f\n\t"
                   "movw %dx,%fs\n"
# ifdef __FreeBSD__
                   /* reset %ss (after sysret) for AMD */
                   "movw $0x3b,%dx\n\t"           /* GSEL(GUDATA_SEL, SEL_UPL) */
                   "movw %dx,%ss\n\t"
# endif
                   "1:\n\t"
#elif defined __APPLE__
                   "movq %rax,%r8\n\t"
                   "movq %rcx,%rdx\n\t"
                   "movq %r13,%rdi\n\t"            /* teb */
                   "xorl %esi,%esi\n\t"
                   "movl $0x3000003,%eax\n\t"      /* _thread_set_tsd_base */
                   "syscall\n\t"
                   "movq %rdx,%rcx\n\t"
                   "movq %r8,%rax\n\t"
#endif
                   "movl 0xb4(%rcx),%edx\n\t"      /* frame->restore_flags */
                   "testl $0x48,%edx\n\t"          /* CONTEXT_FLOATING_POINT | CONTEXT_XSTATE */
                   "jnz 2f\n\t"
                   "ldmxcsr 0xd8(%rcx)\n\t"        /* frame->xsave.MxCsr */
                   "movaps 0x1c0(%rcx),%xmm6\n\t"
                   "movaps 0x1d0(%rcx),%xmm7\n\t"
                   "movaps 0x1e0(%rcx),%xmm8\n\t"
                   "movaps 0x1f0(%rcx),%xmm9\n\t"
                   "movaps 0x200(%rcx),%xmm10\n\t"
                   "movaps 0x210(%rcx),%xmm11\n\t"
                   "movaps 0x220(%rcx),%xmm12\n\t"
                   "movaps 0x230(%rcx),%xmm13\n\t"
                   "movaps 0x240(%rcx),%xmm14\n\t"
                   "movaps 0x250(%rcx),%xmm15\n\t"
                   "jmp 4f\n"
                   "2:\tcmpb $0,0x7ffe0285\n\t"    /* user_shared_data->ProcessorFeatures[PF_XSAVE_ENABLED] */
                   "jz 3f\n\t"
                   "movq %rax,%r11\n\t"
                   "movl 0x7ffe03d8,%eax\n\t"      /* user_shared_data->XState.EnabledFeatures */
                   "movl 0x7ffe03dc,%edx\n\t"
                   "xrstor64 0xc0(%rcx)\n\t"
                   "movq %r11,%rax\n\t"
                   "movl 0xb4(%rcx),%edx\n\t"      /* frame->restore_flags */
                   "jmp 4f\n"
                   "3:\tfxrstor64 0xc0(%rcx)\n"
                   "4:\tmovq 0x98(%rcx),%rbp\n\t"
                   "movq 0x68(%rcx),%r15\n\t"
                   "movq 0x60(%rcx),%r14\n\t"
                   "movq 0x58(%rcx),%r13\n\t"
                   "movq 0x50(%rcx),%r12\n\t"
                   "movq 0x80(%rcx),%r11\n\t"      /* frame->eflags */
                   "movq 0x28(%rcx),%rdi\n\t"
                   "movq 0x20(%rcx),%rsi\n\t"
                   "movq 0x08(%rcx),%rbx\n\t"
                   "testl $0x10000,%edx\n\t"       /* RESTORE_FLAGS_INSTRUMENTATION */
                   "jnz 2f\n\t"
                   "3:\ttestl $0x3,%edx\n\t"       /* CONTEXT_CONTROL | CONTEXT_INTEGER */
                   "jnz 1f\n\t"

                   /* switch to user stack */
                   "movq 0x88(%rcx),%rsp\n\t"
                   /* push rcx-based kernel stack cfi */
                   __ASM_CFI(".cfi_remember_state\n\t")
                   __ASM_CFI(".cfi_def_cfa %rsp, 0\n\t")
                   __ASM_CFI_REG_IS_AT2(rip, rcx, 0xf0, 0x00)
                   __ASM_CFI(".cfi_same_value %rbp\n\t")
                   __ASM_CFI(".cfi_same_value %rbx\n\t")
                   __ASM_CFI(".cfi_same_value %r12\n\t")
                   __ASM_CFI(".cfi_same_value %r13\n\t")
                   __ASM_CFI(".cfi_same_value %r14\n\t")
                   __ASM_CFI(".cfi_same_value %r15\n\t")
                   __ASM_CFI(".cfi_same_value %rdi\n\t")
                   __ASM_CFI(".cfi_same_value %rsi\n\t")
                   "movq 0x70(%rcx),%rcx\n\t"      /* frame->rip */
                   __ASM_CFI(".cfi_register rip, rcx\n\t")
                   "pushq %r11\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 8\n\t")
                   "popfq\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   "pushq %rcx\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 8\n\t")
                   "ret\n\t"
                   /* pop rcx-based kernel stack cfi */
                   __ASM_CFI(".cfi_restore_state\n")

                   "1:\ttestl $0x2,%edx\n\t"       /* CONTEXT_INTEGER */
                   "jnz 1f\n\t"
                   /* CONTEXT_CONTROL */
                   "movq (%rsp),%rcx\n\t"          /* frame->rip */
                   "pushq %r11\n\t"
                   /* make sure that if trap flag is set the trap happens on the first instruction after iret */
                   "andq $~0x4000,(%rsp)\n\t" /* make sure NT flag is not set, or iretq will fault */
                   "popfq\n\t"
                   "iretq\n"
                   /* CONTEXT_INTEGER */
                   "1:\tmovq 0x00(%rcx),%rax\n\t"
                   "movq 0x18(%rcx),%rdx\n\t"
                   "movq 0x30(%rcx),%r8\n\t"
                   "movq 0x38(%rcx),%r9\n\t"
                   "movq 0x40(%rcx),%r10\n\t"
                   "movq 0x48(%rcx),%r11\n\t"
                   "movq 0x10(%rcx),%rcx\n\t"
                   "pushfq\n\t"
                   "andq $~0x4000,(%rsp)\n\t" /* make sure NT flag is not set, or iretq will fault */
                   "popfq\n\t"
                   "iretq\n"
                   /* RESTORE_FLAGS_INSTRUMENTATION */
                   "2:\tmovq %gs:0x330,%r10\n\t"  /* amd64_thread_data()->instrumentation_callback */
                   "movq (%r10),%r10\n\t"
                   "test %r10,%r10\n\t"
                   "jz 3b\n\t"
                   "testl $0x2,%edx\n\t"          /* CONTEXT_INTEGER */
                   "jnz 1b\n\t"
                   "xchgq %r10,(%rsp)\n\t"
                   "pushq %r11\n\t"
                   /* make sure that if trap flag is set the trap happens on the first instruction after iret */
                   "andq $~0x4000,(%rsp)\n\t" /* make sure NT flag is not set, or iretq will fault */
                   "popfq\n\t"
                   "iretq\n"

                   /* pop rbp-based kernel stack cfi */
                   __ASM_CFI("\t.cfi_restore_state\n")
                   __ASM_LOCAL_LABEL("trace_syscall") ":\n\t"
                   "pushq 8(%r15)\n\t"             /* 6th argument */
                   "pushq (%r15)\n\t"              /* 5th argument */
                   "pushq %r9\n\t"                 /* 4th argument */
                   "pushq %r8\n\t"                 /* 3rd argument */
                   "pushq %r11\n\t"                /* 2nd argument */
                   "pushq %r10\n\t"                /* 1st argument */
                   "movl 0x18(%rbp),%edi\n\t"      /* frame->syscall_id */
                   "movl %edi,%eax\n\t"
                   "andl $0xfff,%eax\n\t"          /* syscall number */
                   "movq 24(%rbx),%rcx\n\t"        /* table->ArgumentTable */
                   "movzbl (%rcx,%rax),%edx\n\t"   /* len */
                   "movq %rsp,%rsi\n\t"            /* args */
                   "call " __ASM_NAME("trace_syscall") "\n\t"
                   "popq %rdi\n\t"                 /* 1st argument */
                   "popq %rsi\n\t"                 /* 2nd argument */
                   "popq %rdx\n\t"                 /* 3rd argument */
                   "popq %rcx\n\t"                 /* 4th argument */
                   "popq %r8\n\t"                  /* 5th argument */
                   "popq %r9\n\t"                  /* 6th argument */
                   "call *%r12\n"

                   __ASM_LOCAL_LABEL("trace_syscall_ret") ":\n\t"
                   "movq %rax,%r12\n\t"            /* retval */
                   "movl 0x18(%rbp),%edi\n\t"      /* frame->syscall_id */
                   "movq %r12,%rsi\n\t"            /* retval */
                   "call " __ASM_NAME("trace_sysret") "\n\t"
                   "leaq -0x98(%rbp),%rcx\n\t"     /* syscall frame */
                   "movq %r12,%rax\n\t"
                   "jmp " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_return") "\n"

                   __ASM_LOCAL_LABEL("bad_syscall") ":\n\t"
                   "movl $0xc000001c,%eax\n\t"     /* STATUS_INVALID_SYSTEM_SERVICE */
                   "movq %rsp,%rcx\n\t"
                   "jmp " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_return") )

__ASM_GLOBAL_FUNC( __wine_syscall_dispatcher_return,
                   "movq %rsp,%rcx\n\t"
                   "leaq 0x98(%rcx),%rbp\n\t"
                   "testl $1,0x380(%r13)\n\t"      /* thread_data->syscall_trace */
                   "jnz " __ASM_LOCAL_LABEL("trace_syscall_ret" ) "\n\t"
                   "jmp " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_return") )

__ASM_GLOBAL_FUNC( __wine_syscall_dispatcher_instrumentation,
                   "movq %gs:0x378,%rcx\n\t"       /* thread_data->syscall_frame */
                   "popq 0x70(%rcx)\n\t"           /* frame->rip */
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   __ASM_CFI_REG_IS_AT2(rip, rcx, 0xf0,0x00)
                   "pushfq\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset 8\n\t")
                   "popq 0x80(%rcx)\n\t"
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   "movl $0x10000,0xb4(%rcx)\n\t"    /* frame->restore_flags <- RESTORE_FLAGS_INSTRUMENTATION */
                   "jmp " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_prolog_end") )


/***********************************************************************
 *           __wine_unix_call_dispatcher
 */
__ASM_GLOBAL_FUNC( __wine_unix_call_dispatcher,
                   "movq %rcx,%r10\n\t"
                   __ASM_LOCAL_LABEL("__wine_unix_call_dispatcher_gs_load") ":\n\t"
                   "movq %gs:0x378,%rcx\n\t"       /* thread_data->syscall_frame */
                   "popq 0x70(%rcx)\n\t"           /* frame->rip */
                   __ASM_CFI(".cfi_adjust_cfa_offset -8\n\t")
                   __ASM_CFI_REG_IS_AT2(rip, rcx, 0xf0,0x00)
                   "movl $0x20000,0xb4(%rcx)\n\t"  /* frame->restore_flags <- RESTORE_FLAGS_INCOMPLETE_FRAME_CONTEXT */
                   __ASM_LOCAL_LABEL("__wine_unix_call_dispatcher_prolog_end") ":\n\t"
                   "movq %rbx,0x08(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT1(rbx, rcx, 0x08)
                   "movq %rsi,0x20(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT1(rsi, rcx, 0x20)
                   "movq %rdi,0x28(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT1(rdi, rcx, 0x28)
                   "movq %r12,0x50(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r12, rcx, 0xd0, 0x00)
                   "movq %r13,0x58(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r13, rcx, 0xd8, 0x00)
                   "movq %r14,0x60(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r14, rcx, 0xe0, 0x00)
                   "movq %r15,0x68(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(r15, rcx, 0xe8, 0x00)
                   "movq %rsp,0x88(%rcx)\n\t"
                   __ASM_CFI_CFA_IS_AT2(rcx, 0x88, 0x01)
                   "movq %rbp,0x98(%rcx)\n\t"
                   __ASM_CFI_REG_IS_AT2(rbp, rcx, 0x98, 0x01)
                   "movq %gs:0x30,%r13\n\t"
                   "stmxcsr 0xd8(%rcx)\n\t"        /* frame->xsave.MxCsr */
                   "movdqa %xmm6,0x1c0(%rcx)\n\t"
                   "movdqa %xmm7,0x1d0(%rcx)\n\t"
                   "movdqa %xmm8,0x1e0(%rcx)\n\t"
                   "movdqa %xmm9,0x1f0(%rcx)\n\t"
                   "movdqa %xmm10,0x200(%rcx)\n\t"
                   "movdqa %xmm11,0x210(%rcx)\n\t"
                   "movdqa %xmm12,0x220(%rcx)\n\t"
                   "movdqa %xmm13,0x230(%rcx)\n\t"
                   "movdqa %xmm14,0x240(%rcx)\n\t"
                   "movdqa %xmm15,0x250(%rcx)\n\t"
                   /* switch to kernel stack */
                   "movq %rcx,%rsp\n\t"
                   /* we're now on the kernel stack, stitch unwind info with previous frame */
                   __ASM_CFI(".cfi_remember_state\n\t")
                   __ASM_CFI_CFA_IS_AT2(rsp, 0xa8, 0x01) /* frame->syscall_cfa */
                   __ASM_CFI(".cfi_offset %rip,-0x08\n\t")
                   __ASM_CFI(".cfi_offset %rbp,-0x10\n\t")
                   __ASM_CFI(".cfi_offset %rbx,-0x18\n\t")
                   __ASM_CFI(".cfi_offset %r12,-0x20\n\t")
                   __ASM_CFI(".cfi_offset %r13,-0x28\n\t")
                   __ASM_CFI(".cfi_offset %r14,-0x30\n\t")
                   __ASM_CFI(".cfi_offset %r15,-0x38\n\t")
                   __ASM_CFI(".cfi_undefined %rdi\n\t")
                   __ASM_CFI(".cfi_undefined %rsi\n\t")
#ifdef __linux__
                   "movb $0,0x340(%r13)\n\t"       /* amd64_thread_data()->syscall_dispatch */
                   "movq 0x320(%r13),%rsi\n\t"     /* amd64_thread_data()->pthread_teb */
                   "testq %rsi,%rsi\n\t"
                   "jz 2f\n\t"
                   "cmpb $0,0x7ffe028a\n\t"        /* user_shared_data->ProcessorFeatures[PF_RDWRFSGSBASE_AVAILABLE] */
                   "jz 1f\n\t"
                   "wrfsbase %rsi\n\t"
                   "jmp 2f\n"
                   "1:\tmov $0x1002,%edi\n\t"      /* ARCH_SET_FS */
                   "mov $158,%eax\n\t"             /* SYS_arch_prctl */
                   "syscall\n\t"
                   "2:\n\t"
#elif defined(__FreeBSD__)
                   "movq 0x320(%r13),%rsi\n\t"     /* amd64_thread_data()->pthread_teb */
                   "testq %rsi,%rsi\n\t"
                   "jz 2f\n\t"
                   "cmpb $0,0x7ffe028a\n\t"        /* user_shared_data->ProcessorFeatures[PF_RDWRFSGSBASE_AVAILABLE] */
                   "jz 1f\n\t"
                   "wrfsbase %rsi\n\t"
                   "jmp 2f\n"
                   "1:\n\t"
                   "pushq %r8\n\t"
                   "pushq %r9\n\t"
                   "pushq %r10\n\t"
                   "pushq %r11\n\t"
                   "movq $0xa5,%rax\n\t"           /* sysarch */
                   "movq $0x81,%rdi\n\t"           /* AMD64_SET_FSBASE */
                   "syscall\n\t"
                   "popq %r11\n\t"
                   "popq %r10\n\t"
                   "popq %r9\n\t"
                   "popq %r8\n\t"
                   "2:\n\t"
#elif defined __APPLE__
                   "movq 0x320(%r13),%rdi\n\t"     /* amd64_thread_data()->pthread_teb */
                   "xorl %esi,%esi\n\t"
                   "movl $0x3000003,%eax\n\t"      /* _thread_set_tsd_base */
                   "syscall\n\t"
#endif
                   "ldmxcsr 0x33c(%r13)\n\t"       /* amd64_thread_data()->mxcsr */
                   "movq %r8,%rdi\n\t"             /* args */
                   "callq *(%r10,%rdx,8)\n\t"
                   /* GC safepoint poll, same contract as the syscall
                    * dispatcher above; %rcx is recomputed below. */
                   "movq 0x7ffe1008,%r10\n\t"
                   "testq %r10,%r10\n\t"
                   "jz 5f\n\t"
                   "movq %rax,%r11\n\t"
                   "callq *%r10\n\t"
                   "movq %r11,%rax\n"
                   "5:\tmovq %rsp,%rcx\n\t"
                   "ldmxcsr 0xd8(%rcx)\n\t"        /* frame->xsave.MxCsr */
                   "movdqa 0x1c0(%rcx),%xmm6\n\t"
                   "movdqa 0x1d0(%rcx),%xmm7\n\t"
                   "movdqa 0x1e0(%rcx),%xmm8\n\t"
                   "movdqa 0x1f0(%rcx),%xmm9\n\t"
                   "movdqa 0x200(%rcx),%xmm10\n\t"
                   "movdqa 0x210(%rcx),%xmm11\n\t"
                   "movdqa 0x220(%rcx),%xmm12\n\t"
                   "movdqa 0x230(%rcx),%xmm13\n\t"
                   "movdqa 0x240(%rcx),%xmm14\n\t"
                   "movdqa 0x250(%rcx),%xmm15\n\t"
                   "testl $0xffff,0xb4(%rcx)\n\t"  /* frame->restore_flags */
                   "jnz " __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_return") "\n\t"
                   /* switch to user stack */
                   "movq 0x88(%rcx),%rsp\n\t"
                   __ASM_CFI(".cfi_restore_state\n\t")
#if defined(__linux__) || defined(__FreeBSD__)
                   "movb $1,0x340(%r13)\n\t"       /* amd64_thread_data()->syscall_dispatch */
                   "movw 0x338(%r13),%dx\n"        /* amd64_thread_data()->fs */
                   "testw %dx,%dx\n\t"
                   "jz 1f\n\t"
                   "movw %dx,%fs\n"
# ifdef __FreeBSD__
                   /* reset %ss (after sysret) for AMD */
                   "movw $0x3b,%dx\n\t"           /* GSEL(GUDATA_SEL, SEL_UPL) */
                   "movw %dx,%ss\n\t"
# endif
                   "1:\n\t"
#elif defined __APPLE__
                   "movq %rax,%rdx\n\t"
                   "movq %rcx,%r14\n\t"
                   "movq %r13,%rdi\n\t"            /* teb */
                   "xorl %esi,%esi\n\t"
                   "movl $0x3000003,%eax\n\t"      /* _thread_set_tsd_base */
                   "syscall\n\t"
                   "movq %r14,%rcx\n\t"
                   "movq %rdx,%rax\n\t"
                   "movq 0x60(%rcx),%r14\n\t"
#endif
                   "movq 0x58(%rcx),%r13\n\t"
                   "movq 0x28(%rcx),%rdi\n\t"
                   "movq 0x20(%rcx),%rsi\n\t"
                   "pushq 0x70(%rcx)\n\t"          /* frame->rip */
                   "ret" )

__ASM_GLOBAL_POINTER( __ASM_NAME("__wine_syscall_dispatcher_prolog_end_ptr"),
                      __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_prolog_end") )
__ASM_GLOBAL_POINTER( __ASM_NAME("__wine_syscall_dispatcher_gs_load_ptr"),
                      __ASM_LOCAL_LABEL("__wine_syscall_dispatcher_gs_load") )
__ASM_GLOBAL_POINTER( __ASM_NAME("__wine_unix_call_dispatcher_prolog_end_ptr"),
                      __ASM_LOCAL_LABEL("__wine_unix_call_dispatcher_prolog_end") )
__ASM_GLOBAL_POINTER( __ASM_NAME("__wine_unix_call_dispatcher_gs_load_ptr"),
                      __ASM_LOCAL_LABEL("__wine_unix_call_dispatcher_gs_load") )

#endif  /* __x86_64__ */
