/*
 * CoreUICall apiset forwarders
 *
 * On Windows the ext-ms-win-coreuicall-l1-1-0 apiset is implemented by
 * CoreMessagingXP.dll itself: the app's XAML ABI layer (Microsoft.ui.xaml.dll)
 * and the CoreMessagingXP engine register their call hosts with the engine's
 * own implementation, and CoreUICallCreateConversationHost /
 * CoreUICallCreateEndpointHost record the caller's MsgCallTypeDefinition verb
 * records (16 bytes: call entry pointer, parameter offset, parameter count)
 * on the native connection.  The native receive dispatch then calls the verb
 * entry straight from that record (CoreMessagingXP RVA 0x8c19a:
 * 'mov rax,[rax] ; guard_dispatch_icall', the ABI being
 * HRESULT entry(void *receiver_slot, void *param_pointer_array)).
 *
 * Measured (WhatsApp 2.2620): when this apiset is hosted by a reimplementation
 * instead of the engine's own exports, the app's native side registers its
 * hosts with the reimplementation while the native CoreMessagingXP receive
 * path dispatches from its own never-populated verb table: the verb record
 * slot reads back NULL, the guarded indirect call goes to address 0, and the
 * process dies with a c0000005 access violation inside CoreUICallReceive on
 * Application.Start (bimodally: the managed exception machinery converts the
 * fault into FailFast, "Fatal error. System.AccessViolationException").
 *
 * Host the apiset as thin forwarders to the real CoreMessagingXP exports, so
 * every registration and dispatch runs the same engine code as on Windows.
 * There is no messaging logic on the Wine side: the payload is a verbatim
 * pipe and the engine supplies both ends of the conversation.
 *
 * Copyright 2026 Zhymabek Roman
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT WARRANTY OF ANY KIND, either express or implied.  See the
 * GNU Lesser General Public License for more details.
 */

#include <stdarg.h>
#include <string.h>

#include "windef.h"
#include "winbase.h"
#include "winerror.h"
#include "objbase.h"

#include "wine/debug.h"

#include "coreuicall.h"

WINE_DEFAULT_DEBUG_CHANNEL(messaging);

#define COREUI_MAX_PARAMS   0x10

/*
 * Resolve an export of the engine binary that hosts the real implementation.
 * The engine is loaded by the app before it initialises its conversation
 * infrastructure (Microsoft.ui.xaml.dll imports it directly); resolving per
 * call covers the ordering window and keeps the forwarders stateless.
 */
static void cmxp_ensure_test_host( HMODULE module );

static void *cmxp_entry( const char *name )
{
    static const WCHAR nameW[] = {'C','o','r','e','M','e','s','s','a','g','i','n','g','X','P','.','d','l','l',0};
    HMODULE module;

    if (!(module = GetModuleHandleW( nameW ))) module = LoadLibraryW( nameW );
    if (!module) return NULL;
    cmxp_ensure_test_host( module );
    return (void *)GetProcAddress( module, name );
}

/*
 * Engine-load notification for seams outside the apiset forwarders.
 *
 * Paint-style WinUI3 apps load the MS engine through their own
 * Microsoft.ui.xaml.dll import and never call our CoreUICall apiset
 * forwarders, so the handshake above never fires from cmxp_entry.  Seams
 * that can prove the engine module is present in this process (our
 * DllGetActivationFactory, the dcomp compositor-clock waiter the app's
 * DCompUserAdapter path reaches) call this to fire the handshake once,
 * before the engine's first CoreUISession init parks its scheduler.
 * GetModuleHandle-only: never force the engine to load here, the load
 * order belongs to the app.
 */
void __wine_cmxp_notify_engine_module( void )
{
    static const WCHAR nameW[] = {'C','o','r','e','M','e','s','s','a','g','i','n','g','X','P','.','d','l','l',0};
    HMODULE module;

    if ((module = GetModuleHandleW( nameW ))) cmxp_ensure_test_host( module );
}

/*
 * Engine test-host handshake, run once when the MS engine is first used
 * through this boundary.  CoreMessagingXP.dll exports the CoreUI test-host
 * escape hatches (CoreUIConfigureTestHost, CoreUIInitializeTestService,
 * CoreUIEnableCrossProcessPrototyping, CoreUIRouteToTestRegistrar) for
 * exactly this purpose: make the engine's registrar self-contained instead
 * of delegating it to the out-of-process registrar over ALPC.
 *
 * Engine-side contract (CoreMessagingXP 2.7.2.0, decoded from the binary):
 *  - RegistrarHost::CreateSingleton(runMode) spawns the local registrar
 *    thread (RegistrarHost::Initialize: two events + RegistrarThreadProc)
 *    and stores the run mode; CoreUISession::EnsureInitializedWithAddRef
 *    only auto-creates it with runMode 1 when cross-process prototyping is
 *    off AND AlpcServerHost::s_runMode is not 2/3, i.e. an engine that was
 *    pointed at the out-of-proc registrar never becomes self-contained on
 *    its own.
 *  - CoreUIInitializeTestService(runMode in 1..3) creates the singleton
 *    with the chosen mode; CoreUIConfigureTestHost() clears the test-host
 *    pending flag (0x1800E4078); CoreUIEnableCrossProcessPrototyping()
 *    arms the prototyping flag (0x1800E5898) so later session inits do not
 *    fight the pre-created singleton.
 *  - CoreUIRouteToTestRegistrar(GUID*, ctx) is post-session routing and is
 *    not needed to make the scheduler self-contained.
 *
 * Called before the first CoreUISession init (the first apiset call through
 * this boundary happens during the app bootstrap, ahead of any session),
 * which is the window a Windows test host uses.
 */
static SRWLOCK cmxp_test_host_lock = SRWLOCK_INIT;
static BOOL cmxp_test_host_done;

static void cmxp_ensure_test_host( HMODULE module )
{
    typedef void (WINAPI *void_fn)( void );
    typedef HRESULT (WINAPI *hr_fn)( int );

    static const char configure_test_host[] = {'C','o','r','e','U','I','C','o','n','f','i','g','u','r','e','T','e','s','t','H','o','s','t',0};
    static const char initialize_test_service[] = {'C','o','r','e','U','I','I','n','i','t','i','a','l','i','z','e','T','e','s','t','S','e','r','v','i','c','e',0};
    static const char enable_prototyping[] = {'C','o','r','e','U','I','E','n','a','b','l','e','C','r','o','s','s','P','r','o','c','e','s','s','P','r','o','t','o','t','y','p','i','n','g',0};
    void_fn configure, enable;
    hr_fn initialize;

    if (cmxp_test_host_done) return;
    AcquireSRWLockExclusive( &cmxp_test_host_lock );
    if (cmxp_test_host_done)
    {
        ReleaseSRWLockExclusive( &cmxp_test_host_lock );
        return;
    }
    cmxp_test_host_done = TRUE; /* attempt once; failures are non-fatal */

    if ((configure = (void_fn)GetProcAddress( module, configure_test_host )))
        configure();
    if ((initialize = (hr_fn)GetProcAddress( module, initialize_test_service )))
    {
        HRESULT hr = initialize( 1 /* ServiceRunMode: local registrar host */ );
        TRACE( "CoreUIInitializeTestService(1) -> %08x\n", (unsigned)hr );
    }
    if ((enable = (void_fn)GetProcAddress( module, enable_prototyping )))
        enable();
    ReleaseSRWLockExclusive( &cmxp_test_host_lock );
}

#define DEFINE_CMX_FORWARDER( ret, name, params, args )       \
    ret WINAPI name params                                     \
    {                                                          \
        typedef ret (WINAPI *fn_t) params;                     \
        fn_t fn = cmxp_entry( #name );                         \
        TRACE( #name " -> %p\n", fn );                         \
        if (!fn) return E_FAIL;                                \
        return fn args;                                        \
    }

DEFINE_CMX_FORWARDER( HRESULT, CoreMsgCreateSession, ( ULONG flags, void **session ), ( flags, session ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreMsgGetExistingSession, ( void **session ), ( session ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallComputeMaximumMessageSize,
                      ( IMessageCallSendHost *host, const unsigned char **type_defs, ULONG count,
                        ULONG max_string, ULONG max_array, ULONG max_blob, ULONG *out_max ),
                      ( host, type_defs, count, max_string, max_array, max_blob, out_max ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallCreateConversationHost,
                      ( void *session, IUnknown *peer, void **send_out, void **receive_out ),
                      ( session, peer, send_out, receive_out ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallCreateEndpointHost,
                      ( void *session, void **send_out, void **receive_out ),
                      ( session, send_out, receive_out ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallCreateEndpointHostWithSendPriority,
                      ( void *session, ULONG priority, void **send_out, void **receive_out ),
                      ( session, priority, send_out, receive_out ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallGetAddressOfParameterInBuffer,
                      ( const void *message, ULONG offset, ULONG index, void **out ),
                      ( message, offset, index, out ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallReceive,
                      ( IMessageCallReceiveHost *host, const unsigned char *type_def,
                        unsigned char *buffer, ULONG size, void *receiver, void *param, ULONG flags ),
                      ( host, type_def, buffer, size, receiver, param, flags ) )
DEFINE_CMX_FORWARDER( HRESULT, CoreUICallSendVaList,
                      ( IMessageCallSendHost *host, ULONG_PTR conn, ULONG flag,
                        USHORT verb, USHORT param_count, const unsigned char *type_def, void *args ),
                      ( host, conn, flag, verb, param_count, type_def, args ) )

/*
 * CoreUICallSend is varargs; the native entry gathers the slots and enters
 * the va-list worker.  Gather here and forward the gathered array: the slot
 * layout (array parameter = data pointer + count, element type byte follows
 * in the descriptor) is the documented calling convention of the entry.
 */
HRESULT WINAPI CoreUICallSend( IMessageCallSendHost *host, ULONG_PTR conn, ULONG flag,
                               USHORT verb, USHORT param_count, const unsigned char *type_def, ... )
{
    void *slots[COREUI_MAX_PARAMS * 2];
    typedef HRESULT (WINAPI *fn_t)( IMessageCallSendHost *, ULONG_PTR, ULONG, USHORT, USHORT,
                                    const unsigned char *, void * );
    fn_t fn;
    va_list ap;
    unsigned int slot = 0;
    unsigned char i;

    TRACE( "host %p, conn %Iu, flag %u, verb %u, params %u, type_def %p.\n",
           host, conn, flag, verb, param_count, type_def );

    if (!host || !type_def) return E_INVALIDARG;
    if (param_count > COREUI_MAX_PARAMS) return E_INVALIDARG;
    if (!(fn = cmxp_entry( "CoreUICallSendVaList" ))) return E_FAIL;

    va_start( ap, type_def );
    for (i = 0; i < param_count; i++)
    {
        unsigned char type = type_def[1 + i];

        if (type == 16)  /* array: data pointer + count, element type byte follows */
        {
            slots[slot++] = va_arg( ap, void * );
            slots[slot++] = (void *)(UINT_PTR)va_arg( ap, ULONG );
            i++;  /* skip the element type descriptor byte */
        }
        else slots[slot++] = va_arg( ap, void * );
    }
    va_end( ap );

    return fn( host, conn, flag, verb, param_count, type_def, slots );
}
