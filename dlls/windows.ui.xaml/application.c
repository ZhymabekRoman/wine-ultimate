/* WinRT Windows.UI.Xaml.Application Implementation
 *
 * Copyright (C) 2026 Wine project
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

#include <stdlib.h>
#include <string.h>

#include "private.h"
#include <excpt.h>
#include "wine/exception.h"
#include "app_private.h"
#include "uwp_abi_vtbls.h"
#include "uwp_vsm_rd.h"
#include "windows.applicationmodel.activation.h"


WINE_DEFAULT_DEBUG_CHANNEL(xaml);

struct application *current_application;

/* Phase D2: the fixed activated-event handler singleton runs a winrt_object.h
 * flat core (FLAT|AGILE|FIXED, refs 2/1).  Its legacy QI served only IUnknown,
 * IAgileObject and the typed handler IID (never IInspectable, no tracker arm),
 * so IInspectable and the combase tracker IID are rejected before the core
 * arms and still answer E_NOINTERFACE. */
struct xaml_handler_obj
{
    __FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgs iface;
    struct winrt_obj core;
};
static const GUID * const app_view_activated_rejects[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_flat_face_entry app_view_activated_faces[] =
{
    { &IID___FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgs, 0 },
};
static const struct winrt_type app_view_activated_type =
{
    "Windows.UI.Xaml.ApplicationViewActivatedHandler",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    app_view_activated_rejects,
    ARRAY_SIZE( app_view_activated_rejects ),
    app_view_activated_faces,
    ARRAY_SIZE( app_view_activated_faces ),
};

static HRESULT WINAPI app_view_activated_QueryInterface(
    __FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgs *iface,
    REFIID iid, void **out )
{
    struct xaml_handler_obj *obj = CONTAINING_RECORD( iface, struct xaml_handler_obj, iface );
    return winrt_obj_qi( &obj->core, iface, iid, out );
}
static ULONG WINAPI app_view_activated_AddRef(
    __FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgs *iface )
{
    struct xaml_handler_obj *obj = CONTAINING_RECORD( iface, struct xaml_handler_obj, iface );
    return winrt_obj_addref( &obj->core );
}
static ULONG WINAPI app_view_activated_Release(
    __FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgs *iface )
{
    struct xaml_handler_obj *obj = CONTAINING_RECORD( iface, struct xaml_handler_obj, iface );
    return winrt_obj_release( &obj->core );
}

/* WinUI 3 (Microsoft.UI.Xaml) interface GUIDs */
static const GUID IID_IApplicationStatics_WinUI =
    { 0x4e0d09f5, 0x4358, 0x512c, { 0xa9, 0x87, 0x50, 0x3b, 0x52, 0x84, 0x8e, 0x95 } };
static const GUID IID_IApplicationFactory_WinUI3 =
    { 0x9fd96657, 0x5294, 0x5a65, { 0xa1, 0xdb, 0x4f, 0xea, 0x14, 0x35, 0x97, 0xda } };
static const GUID IID_IApplication_WinUI3 =
    { 0x06a8f4e7, 0x1146, 0x55af, { 0x82, 0x0d, 0xeb, 0xd5, 0x56, 0x43, 0xb0, 0x21 } };
const GUID IID_IApplicationOverrides_WinUI =
    { 0xa33e81ef, 0xc665, 0x503b, { 0x88, 0x27, 0xd2, 0x7e, 0xf1, 0x72, 0x0a, 0x06 } };
const GUID IID_IApplicationOverrides_UWP =
    { 0x25f99ff7, 0x9347, 0x459a, { 0x9f, 0xac, 0xb2, 0xd0, 0xe1, 0x1c, 0x1a, 0x0f } };
static const GUID IID_ILaunchActivatedEventArgs_UWP =
    { 0xfbc93e26, 0xa14a, 0x4b4f, { 0x82, 0xb0, 0x33, 0xbe, 0xd9, 0x20, 0xaf, 0x52 } };

static HRESULT WINAPI app_view_activated_Invoke(
    __FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgs *iface,
    ICoreApplicationView *sender,
    __x_ABI_CWindows_CApplicationModel_CActivation_CIActivatedEventArgs *args )
{
    WARN( "app_view_activated_Invoke: sender %p, args %p, current_application %p\n", sender, args, current_application );
    if (current_application && current_application->outer)
    {
        IInspectable *overrides = NULL;
        HRESULT hr_uwp, hr_winui;

        if (!xaml_is_winui3())
        {
            hr_uwp = IInspectable_QueryInterface( current_application->outer, &IID_IApplicationOverrides_UWP, (void **)&overrides );
            WARN( "QI IApplicationOverrides_UWP returned hr %#lx, overrides %p\n", hr_uwp, overrides );
            if (SUCCEEDED(hr_uwp) && overrides && overrides != (IInspectable *)&current_application->overrides_uwp_iface)
            {
                const struct abi_app_overrides_uwp *ov = (const struct abi_app_overrides_uwp *)overrides;
                __x_ABI_CWindows_CApplicationModel_CActivation_CActivationKind kind = 0;
                if (args) __x_ABI_CWindows_CApplicationModel_CActivation_CIActivatedEventArgs_get_Kind( args, &kind );
                if (kind == 0 /* ActivationKind_Launch */)
                {
                    HRESULT (WINAPI *on_launched)( void *, void * ) = ov->lpVtbl->OnLaunched;
                    void *launch_args = NULL;
                    if (args) IInspectable_QueryInterface( (IInspectable *)args, &IID_ILaunchActivatedEventArgs_UWP, &launch_args );
                    WARN( "invoking UWP App OnLaunched via QI %p (overrides %p, args %p, launch_args %p)\n",
                           on_launched, overrides, args, launch_args );
                    if (on_launched) on_launched( overrides, launch_args ? launch_args : (void *)args );
                    if (launch_args) IInspectable_Release( (IInspectable *)launch_args );
                }
                else
                {
                    HRESULT (WINAPI *on_activated)( void *, void * ) = ov->lpVtbl->OnActivated;
                    WARN( "invoking UWP App OnActivated(kind=%d) via QI %p (overrides %p, args %p)\n",
                           (int)kind, on_activated, overrides, args );
                    if (on_activated) on_activated( overrides, args );
                }
                IInspectable_Release( overrides );
            }
            else
            {
                if (overrides) IInspectable_Release( overrides );
                overrides = NULL;
                hr_winui = IInspectable_QueryInterface( current_application->outer, &IID_IApplicationOverrides_WinUI, (void **)&overrides );
                WARN( "QI IApplicationOverrides_WinUI returned hr %#lx, overrides %p\n", hr_winui, overrides );
                if (SUCCEEDED(hr_winui) && overrides && overrides != (IInspectable *)&current_application->overrides_uwp_iface)
                {
                    const struct abi_app_overrides_winui *ov = (const struct abi_app_overrides_winui *)overrides;
                    HRESULT (WINAPI *on_launched)( void *, void * ) = ov->lpVtbl->OnLaunched;
                    WARN( "invoking WinUI3 App OnLaunched %p (overrides %p, args %p)\n",
                           on_launched, overrides, args );
                    if (on_launched) on_launched( overrides, args );
                    IInspectable_Release( overrides );
                }
                else
                {
                    if (overrides) IInspectable_Release( overrides );
                    WARN( "outer %p does not implement IApplicationOverrides (UWP/WinUI), skipping OnLaunched\n",
                          current_application->outer );
                }
            }
        }
        else
        {
            hr_winui = IInspectable_QueryInterface( current_application->outer, &IID_IApplicationOverrides_WinUI, (void **)&overrides );
            WARN( "QI IApplicationOverrides_WinUI returned hr %#lx, overrides %p\n", hr_winui, overrides );
            if (SUCCEEDED(hr_winui) && overrides && overrides != (IInspectable *)&current_application->overrides_uwp_iface)
            {
                const struct abi_app_overrides_winui *ov = (const struct abi_app_overrides_winui *)overrides;
                HRESULT (WINAPI *on_launched)( void *, void * ) = ov->lpVtbl->OnLaunched;
                WARN( "invoking WinUI3 App OnLaunched %p (overrides %p, args %p)\n",
                       on_launched, overrides, args );
                if (on_launched) on_launched( overrides, args );
                IInspectable_Release( overrides );
            }
            else
            {
                if (overrides) IInspectable_Release( overrides );
                overrides = NULL;
                hr_uwp = IInspectable_QueryInterface( current_application->outer, &IID_IApplicationOverrides_UWP, (void **)&overrides );
                WARN( "QI IApplicationOverrides_UWP returned hr %#lx, overrides %p\n", hr_uwp, overrides );
                if (SUCCEEDED(hr_uwp) && overrides && overrides != (IInspectable *)&current_application->overrides_uwp_iface)
                {
                    const struct abi_app_overrides_uwp *ov = (const struct abi_app_overrides_uwp *)overrides;
                    __x_ABI_CWindows_CApplicationModel_CActivation_CActivationKind kind = 0;
                    if (args) __x_ABI_CWindows_CApplicationModel_CActivation_CIActivatedEventArgs_get_Kind( args, &kind );
                    if (kind == 0 /* ActivationKind_Launch */)
                    {
                        HRESULT (WINAPI *on_launched)( void *, void * ) = ov->lpVtbl->OnLaunched;
                        WARN( "invoking UWP App OnLaunched via QI %p (overrides %p, args %p)\n",
                               on_launched, overrides, args );
                        if (on_launched) on_launched( overrides, args );
                    }
                    else
                    {
                        HRESULT (WINAPI *on_activated)( void *, void * ) = ov->lpVtbl->OnActivated;
                        WARN( "invoking UWP App OnActivated(kind=%d) via QI %p (overrides %p, args %p)\n",
                               (int)kind, on_activated, overrides, args );
                        if (on_activated) on_activated( overrides, args );
                    }
                    IInspectable_Release( overrides );
                }
                else
                {
                    if (overrides) IInspectable_Release( overrides );
                    WARN( "outer %p does not implement IApplicationOverrides (WinUI/UWP), skipping OnLaunched\n",
                          current_application->outer );
                }
            }
        }
    }
    /* CoreApplication-view apps never query the Window statics; bind the
     * App.xbf root stub recorded during OnLaunched's resource load as the
     * implicit window content when the app itself never assigned one. */
    xaml_window_bind_coreview_root();
    xaml_fire_all_loaded();
    return S_OK;
}

static const struct __FITypedEventHandler_2_Windows__CApplicationModel__CCore__CCoreApplicationView_Windows__CApplicationModel__CActivation__CIActivatedEventArgsVtbl
app_view_activated_vtbl =
{
    app_view_activated_QueryInterface,
    app_view_activated_AddRef,
    app_view_activated_Release,
    app_view_activated_Invoke,
};

static struct xaml_handler_obj app_view_activated_handler = { { &app_view_activated_vtbl } };


/* ---- Shared WinRT Event Registry (token-based, twinapi bg_events pattern) ---- */
/* ---- CoreWindow Wrapper with Multi-Handler Pointer Event Registries ---- */
/* ---- CoreWindow KeyEventArgs / CharacterReceivedEventArgs ---- */

/* The class activation interface IID of Windows.UI.Xaml.Application (the
 * Windows.UI.Xaml.Application "activatable" interface; the WinUI3 projection
 * Microsoft.UI.Xaml.Application shares it).  Not in the generated header; the
 * app's Mcg binder passes it to RoGetActivationFactory. */
static const IID IID_Windows_UI_Xaml_Application =
    { 0x06499997, 0xf7b4, 0x45fe, {0xb7, 0x63, 0x75, 0x77, 0xd1, 0xd3, 0xcb, 0x4a} };
static const GUID IID_IApplicationFactory_WinUI =
    { 0x93bbe361, 0xbe5a, 0x4ee3, { 0xb4, 0xa3, 0x95, 0x11, 0x8d, 0xc9, 0x7a, 0x89 } };
static const GUID IID_IApplication_WinUI =
    { 0x74b861a1, 0x7487, 0x46a9, { 0x9a, 0x6e, 0xc7, 0x8b, 0x51, 0x27, 0x26, 0xc5 } };
/* Windows.UI.Xaml.IApplicationInitializationCallbackParams. */
static const GUID IID_IApplicationInitializationCallbackParams_Mcg =
    { 0x751b792e, 0x5772, 0x4488, { 0x8b, 0x87, 0xf5, 0x47, 0xfa, 0xa6, 0x44, 0x74 } };
/* Mcg binder face for FrameworkElement; a mangled IFrameworkElement2
 * ({f19104be-422a-4904-a52f-ee72010429e5}) GUID. Apps QI this exact value. */
static const GUID IID_IFrameworkElement2_Mcg =
    { 0x019104be, 0x522a, 0x5904, { 0xf5, 0x2f, 0xde, 0x72, 0x01, 0x04, 0x29, 0xe0 } };

/* CoreApplicationViewSource and View implementation
 *
 * View lifecycle invariants (WP1.11). The shell's contract, enforced by the XAML framework view on
 * Windows, is Initialize -> SetWindow -> Load -> Run -> Uninitialize, all on the thread that owns
 * the view, and exactly one window for the view's lifetime:
 *
 *   - SetWindow on a foreign thread returns RPC_E_WRONG_THREAD (0x8001010E);
 *   - SetWindow with a second, different window returns E_UNEXPECTED (0x8000FFFF) — Windows'
 *     DXamlCore::ConfigureCoreWindow returns exactly this on a double-configure and XAML
 *     fail-fasts on it, so refusing the second window is what keeps the process alive;
 *   - SetWindow with the same window is idempotent S_OK;
 *   - Load before SetWindow returns E_UNEXPECTED, Load twice is S_OK;
 *   - after Uninitialize the view is EXITING: SetWindow and Load return
 *     E_APPLICATION_VIEW_EXITING (0x8000001b), which is the value twinapi's brokered Activate
 *     hands back once CoreApplication::Run has returned.
 *
 * A NULL window in SetWindow is accepted (S_OK) and leaves the window-unset state, which is what
 * the unpackaged path has always passed when it could not create a CoreWindow; the view's Run
 * keeps its GetMessage fallback for that case.
 *
 * The builtins enforce this contract ONLY under WINE_XAML_STRICT_LIFECYCLE (set, not "0");
 * the default is the pre-WP1.11 permissive accept. Live bisect: the unpackaged WinUI3 client
 * (WhatsApp Desktop) activates and pumps the view across threads, and these refusals — our
 * invention for builtins, native XAML enforces through its own private paths, not this public
 * IFrameworkView — regressed it, blocking managed init before the WebView2 browser spawns.
 * The owner_tid and state recording stay live in both modes; permissive mode only TRACEs the
 * would-be violation and accepts. The mirror of this line is the WP1.11 contract block in
 * dlls/twinapi.appcore/core_application.c (twinapi's broker step is unaffected: bisect
 * exonerated it; its E_APPLICATION_VIEW_EXITING passthrough only fires in a brokered run).
 */

/* The mode latches on first use (one getenv per process); the env must be set in the process
 * environment before the first framework-view call, exactly like WINE_UWP_BROKERS. */
static BOOL strict_lifecycle_enabled( void )
{
    static int cached = -1;   /* latched on the first call: -1 unknown, 0 permissive, 1 strict */

    if (cached == -1)
    {
        const char *v = getenv( "WINE_XAML_STRICT_LIFECYCLE" );
        cached = v && strcmp( v, "0" ) != 0;
    }
    return cached;
}
enum view_state
{
    VIEW_STATE_CREATED = 0,
    VIEW_STATE_INITIALIZED,
    VIEW_STATE_WINDOW_SET,
    VIEW_STATE_LOADED,
    VIEW_STATE_RUNNING,
    VIEW_STATE_EXITING
};

struct framework_view
{
    IFrameworkView IFrameworkView_iface;
    struct winrt_obj core;
    ICoreWindow *window;
    DWORD owner_tid;
    enum view_state state;
};

static inline struct framework_view *impl_from_IFrameworkView( IFrameworkView *iface )
{
    return CONTAINING_RECORD( iface, struct framework_view, IFrameworkView_iface );
}

/* Phase D2: the heap framework view wrapper runs a winrt_object.h flat core
 * (FLAT|AGILE, dynamic refs 1 + destroy).  The legacy QI arms and the combase
 * tracker resolver arm are served by the core; the destroy hook keeps the
 * former last-release CoreWindow cleanup and free. */
static void WINAPI framework_view_destroy( struct winrt_obj *obj )
{
    struct framework_view *impl = CONTAINING_RECORD( obj, struct framework_view, core );

    if (impl->window)
    {
        struct xaml_core_window *cw = as_xaml_core_window( global_xaml_window.core_window );
        if ((global_xaml_window.core_window == impl->window || (cw && cw->inner == impl->window)) &&
            !global_xaml_window.target_hwnd)
        {
            ICoreWindow_Release( global_xaml_window.core_window );
            global_xaml_window.core_window = NULL;
        }
        ICoreWindow_Release( impl->window );
    }
    free( impl );
}

static const struct winrt_flat_face_entry framework_view_faces[] =
{
    { &IID_IFrameworkView, 0 },
};
static const struct winrt_type framework_view_type =
{
    "Windows.UI.Xaml.FrameworkView",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    framework_view_destroy,
    NULL,
    0,
    framework_view_faces,
    ARRAY_SIZE( framework_view_faces ),
};

static HRESULT WINAPI view_QueryInterface( IFrameworkView *iface, REFIID iid, void **out )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI view_AddRef( IFrameworkView *iface )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI view_Release( IFrameworkView *iface )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI view_GetIids( IFrameworkView *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI view_GetRuntimeClassName( IFrameworkView *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI view_GetTrustLevel( IFrameworkView *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI view_Initialize( IFrameworkView *iface, ICoreApplicationView *application_view )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );
    EventRegistrationToken token;

    TRACE( "iface %p, application_view %p.\n", iface, application_view );

    impl->owner_tid = GetCurrentThreadId();
    impl->state = VIEW_STATE_INITIALIZED;

    if (application_view)
    {
        ICoreApplicationView_add_Activated( application_view, &app_view_activated_handler.iface, &token );
    }
    return S_OK;
}

static HRESULT WINAPI view_SetWindow( IFrameworkView *iface, ICoreWindow *window )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );

    BOOL strict = strict_lifecycle_enabled();

    TRACE( "iface %p, window %p, state %u.\n", iface, window, impl->state );

    if (impl->state == VIEW_STATE_EXITING)
    {
        if (strict)
        {
            WARN( "view is exiting, returning E_APPLICATION_VIEW_EXITING.\n" );
            return E_APPLICATION_VIEW_EXITING;
        }
        TRACE( "lifecycle: SetWindow after Uninitialize (strict=off, accepted).\n" );
    }
    if (impl->owner_tid && impl->owner_tid != GetCurrentThreadId())
    {
        if (strict)
        {
            WARN( "SetWindow on tid %lu, owner tid is %lu, returning RPC_E_WRONG_THREAD.\n",
                  GetCurrentThreadId(), impl->owner_tid );
            return RPC_E_WRONG_THREAD;
        }
        TRACE( "lifecycle: SetWindow from foreign tid %lu, owner tid %lu (strict=off, accepted).\n",
               GetCurrentThreadId(), impl->owner_tid );
    }
    if (impl->window == window)
        return S_OK;   /* idempotent: configuring the same window again is fine */
    if (impl->window && window)
    {
        /* The window is configured exactly once. A second, different window is what Windows'
         * ConfigureCoreWindow answers E_UNEXPECTED for; the real XAML framework fail-fasts when
         * that value reaches it, so the app must never see a second window accepted. */
        if (strict)
        {
            WARN( "view already has window %p, refusing window %p, returning E_UNEXPECTED.\n",
                  impl->window, window );
            return E_UNEXPECTED;
        }
        TRACE( "lifecycle: SetWindow replaces window %p with %p (strict=off, accepted).\n",
               impl->window, window );
    }
    if (impl->window)
    {
        struct xaml_core_window *cw = as_xaml_core_window( global_xaml_window.core_window );
        if ((global_xaml_window.core_window == impl->window || (cw && cw->inner == impl->window)) &&
            !global_xaml_window.target_hwnd)
        {
            ICoreWindow_Release( global_xaml_window.core_window );
            global_xaml_window.core_window = NULL;
        }
        ICoreWindow_Release( impl->window );
    }
    impl->window = window;
    if (window) ICoreWindow_AddRef( window );
    if (window) impl->state = VIEW_STATE_WINDOW_SET;
    if (window && !global_xaml_window.core_window)
    {
        global_xaml_window.core_window = wrap_core_window( window );
    }
    return S_OK;
}

static HRESULT WINAPI view_Load( IFrameworkView *iface, HSTRING entry_point )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );

    BOOL strict = strict_lifecycle_enabled();

    TRACE( "iface %p, entry_point %s, state %u.\n", iface, debugstr_hstring( entry_point ), impl->state );

    if (impl->state == VIEW_STATE_EXITING)
    {
        if (strict)
        {
            WARN( "view is exiting, returning E_APPLICATION_VIEW_EXITING.\n" );
            return E_APPLICATION_VIEW_EXITING;
        }
        TRACE( "lifecycle: Load after Uninitialize (strict=off, accepted).\n" );
    }
    else if (impl->state < VIEW_STATE_WINDOW_SET)
    {
        if (strict)
        {
            WARN( "Load before SetWindow, returning E_UNEXPECTED.\n" );
            return E_UNEXPECTED;
        }
        TRACE( "lifecycle: Load before SetWindow (strict=off, accepted).\n" );
    }
    impl->state = VIEW_STATE_LOADED;   /* Load twice is S_OK; the state stays LOADED */
    return S_OK;
}

static HRESULT WINAPI view_Run( IFrameworkView *iface )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );
    ICoreDispatcher *dispatcher = NULL;
    HRESULT hr;
    MSG msg;

    TRACE( "iface %p, state %u.\n", iface, impl->state );

    impl->state = VIEW_STATE_RUNNING;

    /* Attach the swapchain visual to the CoreWindow's composition target and map the
     * top-level HWND now, before the app's Window.Current.Activate() lands. An app that
     * builds its page asynchronously (Calculator awaits its view model) leaves the window
     * unmapped and unpainted until that completes; presenting here gets a frame on screen
     * at Run() time. */
    xaml_window_present_current();

    if (impl->window)
    {
        hr = ICoreWindow_get_Dispatcher( impl->window, &dispatcher );
        if (SUCCEEDED(hr) && dispatcher)
        {
            /* Windows keeps Run alive for the lifetime of the view: each ProcessUntilQuit
             * pass drains the queue (WM_QUIT messages are consumed by nested loops), and
             * the view only exits when the CoreWindow closes. One pass returned Run early
             * and the process exited ~16 s after startup. */
            for (;;)
            {
                hr = ICoreDispatcher_ProcessEvents( dispatcher, CoreProcessEventsOption_ProcessUntilQuit );
                if (FAILED(hr)) break;
                if (!impl->window) break;
            }
            ICoreDispatcher_Release( dispatcher );
            return hr;
        }
    }

    while (GetMessageW( &msg, NULL, 0, 0 ))
    {
        TranslateMessage( &msg );
        DispatchMessageW( &msg );
    }
    return S_OK;
}

static HRESULT WINAPI view_Uninitialize( IFrameworkView *iface )
{
    struct framework_view *impl = impl_from_IFrameworkView( iface );

    TRACE( "iface %p.\n", iface );

    if (impl->window)
    {
        struct xaml_core_window *cw = as_xaml_core_window( global_xaml_window.core_window );
        if ((global_xaml_window.core_window == impl->window || (cw && cw->inner == impl->window)) &&
            !global_xaml_window.target_hwnd)
        {
            ICoreWindow_Release( global_xaml_window.core_window );
            global_xaml_window.core_window = NULL;
        }
        ICoreWindow_Release( impl->window );
        impl->window = NULL;
    }
    impl->state = VIEW_STATE_EXITING;   /* everything after Run's return reports E_APPLICATION_VIEW_EXITING */
    return S_OK;
}

static const struct IFrameworkViewVtbl view_vtbl =
{
    view_QueryInterface,
    view_AddRef,
    view_Release,
    view_GetIids,
    view_GetRuntimeClassName,
    view_GetTrustLevel,
    view_Initialize,
    view_SetWindow,
    view_Load,
    view_Run,
    view_Uninitialize,
};

/* Phase D2: the heap framework view source wrapper runs a winrt_object.h flat
 * core (FLAT|AGILE, dynamic refs 1 + destroy).  The static application_factory
 * embeds its own IFrameworkViewSource face sharing the legacy ref slot and
 * keeps a dedicated custom vtbl (factory_view_source_*) below. */
struct view_source
{
    IFrameworkViewSource IFrameworkViewSource_iface;
    struct winrt_obj core;
};

static inline struct view_source *impl_from_IFrameworkViewSource( IFrameworkViewSource *iface )
{
    return CONTAINING_RECORD( iface, struct view_source, IFrameworkViewSource_iface );
}

static void WINAPI view_source_destroy( struct winrt_obj *obj )
{
    struct view_source *impl = CONTAINING_RECORD( obj, struct view_source, core );
    free( impl );
}

static const struct winrt_flat_face_entry view_source_faces[] =
{
    { &IID_IFrameworkViewSource, 0 },
};
static const struct winrt_type view_source_type =
{
    "Windows.UI.Xaml.FrameworkViewSource",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL,
    view_source_destroy,
    NULL,
    0,
    view_source_faces,
    ARRAY_SIZE( view_source_faces ),
};

static HRESULT WINAPI view_source_QueryInterface( IFrameworkViewSource *iface, REFIID iid, void **out )
{
    struct view_source *impl = impl_from_IFrameworkViewSource( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI view_source_AddRef( IFrameworkViewSource *iface )
{
    struct view_source *impl = impl_from_IFrameworkViewSource( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI view_source_Release( IFrameworkViewSource *iface )
{
    struct view_source *impl = impl_from_IFrameworkViewSource( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI view_source_GetIids( IFrameworkViewSource *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI view_source_GetRuntimeClassName( IFrameworkViewSource *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI view_source_GetTrustLevel( IFrameworkViewSource *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI view_source_CreateView( IFrameworkViewSource *iface, IFrameworkView **view )
{
    struct framework_view *impl;

    TRACE( "iface %p, view %p.\n", iface, view );

    if (!view) return E_POINTER;

    impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;

    impl->IFrameworkView_iface.lpVtbl = &view_vtbl;
    winrt_obj_init_flat( &impl->core, &framework_view_type, &impl->IFrameworkView_iface );

    *view = &impl->IFrameworkView_iface;
    return S_OK;
}

static const struct IFrameworkViewSourceVtbl view_source_vtbl =
{
    view_source_QueryInterface,
    view_source_AddRef,
    view_source_Release,
    view_source_GetIids,
    view_source_GetRuntimeClassName,
    view_source_GetTrustLevel,
    view_source_CreateView,
};

/* Application instance implementation */
static inline struct application *impl_from_IApplication( IApplication *iface )
{
    return CONTAINING_RECORD( iface, struct application, IApplication_iface );
}

static inline struct application *impl_from_inner_IInspectable( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct application, inner_iface );
}

/* The Resources property shape.
 *
 * The app's WinUI3 binder probes the activated Application instance for its
 * Resources-property type set: IPropertySet {f9d8e8a9-...} and its projections
 * IMap`2<String,Object> {11d3b13a-180e-4789-a8be-7712882893e6} and
 * IMapView`2 {2f13c006-a03a-5f69-b090-75a43e33423e}. All of them answered
 * E_NOINTERFACE off the bare six-slot face and the app stalled before mapping
 * its window. Real Windows backs Application.Resources with a live
 * Windows.Foundation.Collections.PropertySet whose merged face (wintypes)
 * answers the whole set with one object, so create one lazily
 * (RoGetActivationFactory) per application instance and delegate. */
#define IID_IMap_HSTRING_IInspectable IID___FIMap_2_HSTRING_IInspectable
#define IID_IMapView_HSTRING_IInspectable IID___FIMapView_2_HSTRING_IInspectable

/* Pinterface IIDs for the map the app's resource dictionary answers. Census
 * (cycle 54, c54census1_run.log): rd_QueryInterface sees {f5f69427-55ed-5512-
 * 8429-d4f6626dfcdd} x38 (served as IID_IDictionary_Object_Object in
 * resource_dict.c), {1b690975} x25 and {11d3b13a} x5. The Application object
 * itself saw no IMap/IMapView IID. {11d3b13a} is IReferenceTracker, not a map:
 * the old IMap constant equal to it routed the tracker QI into resources_propget.
 * The IMapView constant is unchanged from HEAD (no observed traffic).
 * The MIDL projection of the same shapes uses different IIDs
 * (IID___FIMap_2_HSTRING_IInspectable = {1b0d3570-...}), so match both pairs. */
static const IID IID_pinterface_IMap_Object_Object =
    { 0xf5f69427, 0x55ed, 0x5512, {0x84, 0x29, 0xd4, 0xf6, 0x62, 0x6d, 0xfc, 0xdd} };
static const IID IID_pinterface_IMapView_HSTRING_IInspectable =
    { 0x2f13c006, 0xa03a, 0x5f69, {0xb0, 0x90, 0x75, 0xa4, 0x3e, 0x33, 0x42, 0x3e} };

static HRESULT resources_propget( struct application *impl, REFIID iid, void **out )
{
    TRACE( "resources_propget impl %p, iid %s\n", impl, debugstr_guid( iid ) );
    if (!impl) return E_FAIL;
    if (!impl->resources)
    {
        xaml_resource_dictionary_create( (void **)&impl->resources );
    }
    if (impl->resources)
    {
        return IInspectable_QueryInterface( impl->resources, iid, out );
    }
    *out = NULL;
    return E_FAIL;
}

struct application_extended_vtbl
{
    /* IInspectable */
    HRESULT (WINAPI *QueryInterface)(void *, REFIID, void **);
    ULONG (WINAPI *AddRef)(void *);
    ULONG (WINAPI *Release)(void *);
    HRESULT (WINAPI *GetIids)(void *, ULONG *, IID **);
    HRESULT (WINAPI *GetRuntimeClassName)(void *, HSTRING *);
    HRESULT (WINAPI *GetTrustLevel)(void *, TrustLevel *);
    /* IApplication methods */
    HRESULT (WINAPI *get_Resources)(void *, void **);
    HRESULT (WINAPI *put_Resources)(void *, void *);
    HRESULT (WINAPI *add_UnhandledException)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_UnhandledException)(void *, EventRegistrationToken);
    HRESULT (WINAPI *add_Suspending)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_Suspending)(void *, EventRegistrationToken);
    HRESULT (WINAPI *add_Resuming)(void *, void *, EventRegistrationToken *);
    HRESULT (WINAPI *remove_Resuming)(void *, EventRegistrationToken);
    HRESULT (WINAPI *Exit)(void *);
    HRESULT (WINAPI *pad_slot15)(void *);
    void *pad[32];
};

static const struct application_extended_vtbl application_vtbl;
static const struct application_extended_vtbl application_inner_vtbl;
static const void *ms_application_vtbl[];

static HRESULT WINAPI application_stub_zero( void *iface, void *out )
{
    if (out) *(void **)out = NULL;
    return S_OK;
}
static HRESULT WINAPI application_stub_zero32( void *iface, UINT32 *out )
{
    if (out) *out = 0;
    return S_OK;
}
static HRESULT WINAPI application_stub_ok( void *iface )
{
    return S_OK;
}
static HRESULT WINAPI application_stub_notimpl( void *iface, ... )
{
    return E_NOTIMPL;
}

static struct application *app_from_iface( void *iface )
{
    const void *vtbl = *(const void **)iface;
    if (vtbl == &application_vtbl)
        return CONTAINING_RECORD( iface, struct application, IApplication_iface );
    if (vtbl == ms_application_vtbl)
        return CONTAINING_RECORD( iface, struct application, ms_IApplication_iface );
    return impl_from_inner_IInspectable( (IInspectable *)iface );
}

static HRESULT WINAPI application_get_Resources( void *iface, void **value )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "application_get_Resources iface %p, impl %p\n", iface, impl );
    if (!value) return E_POINTER;
    return resources_propget( impl, &IID_IResourceDictionary_WinUI, value );
}

static HRESULT WINAPI application_put_Resources( void *iface, void *value )
{
    struct application *impl = app_from_iface( iface );
    IInspectable *new_res = (IInspectable *)value;
    TRACE( "iface %p, impl %p, value %p\n", iface, impl, value );
    if (!impl) return E_POINTER;
    if (new_res)
    {
        void *rd_check = NULL;
        if (FAILED( IUnknown_QueryInterface( (IUnknown *)new_res, &IID_IResourceDictionary_WinUI, &rd_check ) ) &&
            FAILED( IUnknown_QueryInterface( (IUnknown *)new_res, &IID_IResourceDictionary_UWP, &rd_check ) ))
        {
            WARN( "rejecting non-ResourceDictionary value %p on impl %p\n", new_res, impl );
            return E_INVALIDARG;
        }
        if (rd_check) IUnknown_Release( (IUnknown *)rd_check );
    }
    if (impl->resources != new_res)
    {
        if (new_res) IInspectable_AddRef( new_res );
        if (impl->resources) IInspectable_Release( impl->resources );
        impl->resources = new_res;
    }
    if (new_res)
    {
        struct uwp_rd_bucket *app_b = get_rd_bucket( &g_app_rd_sentinel, TRUE );
        struct uwp_element *val_el = uwp_elem_from_any( new_res );
        struct uwp_rd_bucket *val_b = val_el ? uwp_rd_bucket_for_el( val_el, TRUE )
                                             : get_rd_bucket( new_res, TRUE );
        if (app_b && val_b)
            uwp_rd_link_merged( app_b, val_b );
    }
    return S_OK;
}

static HRESULT WINAPI application_add_UnhandledException( void *iface, void *handler, EventRegistrationToken *token )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (!impl) return E_POINTER;
    return xaml_event_registry_add( &impl->unhandled_exception_reg, handler, token );
}

static HRESULT WINAPI application_remove_UnhandledException( void *iface, EventRegistrationToken token )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "iface %p, token %llu\n", iface, (unsigned long long)token.value );
    if (!impl) return E_POINTER;
    return xaml_event_registry_remove( &impl->unhandled_exception_reg, token );
}

static HRESULT WINAPI application_add_Suspending( void *iface, void *handler, EventRegistrationToken *token )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (!impl) return E_POINTER;
    return xaml_event_registry_add( &impl->suspending_reg, handler, token );
}

static HRESULT WINAPI application_remove_Suspending( void *iface, EventRegistrationToken token )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "iface %p, token %llu\n", iface, (unsigned long long)token.value );
    if (!impl) return E_POINTER;
    return xaml_event_registry_remove( &impl->suspending_reg, token );
}

static HRESULT WINAPI application_add_Resuming( void *iface, void *handler, EventRegistrationToken *token )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "iface %p, handler %p, token %p\n", iface, handler, token );
    if (!impl) return E_POINTER;
    return xaml_event_registry_add( &impl->resuming_reg, handler, token );
}

static HRESULT WINAPI application_remove_Resuming( void *iface, EventRegistrationToken token )
{
    struct application *impl = app_from_iface( iface );
    TRACE( "iface %p, token %llu\n", iface, (unsigned long long)token.value );
    if (!impl) return E_POINTER;
    return xaml_event_registry_remove( &impl->resuming_reg, token );
}

static HRESULT WINAPI application_Exit( void *iface )
{
    TRACE( "iface %p\n", iface );
    return S_OK;
}

static HRESULT WINAPI application_QueryInterface( IApplication *iface, REFIID iid, void **out )
{
    static __thread struct application *s_qi_app = NULL;
    struct application *impl = impl_from_IApplication( iface );

    TRACE( "application_QueryInterface iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (impl->outer && s_qi_app != impl &&
        !IsEqualGUID( iid, &IID_IApplication ) &&
        !IsEqualGUID( iid, &IID_IApplication_WinUI ) &&
        !IsEqualGUID( iid, &IID_IApplication_WinUI3 ) &&
        !IsEqualGUID( iid, &IID_IApplicationInitializationCallbackParams_Mcg ) &&
        !IsEqualGUID( iid, &IID_IFrameworkElement2_Mcg ) &&
        !IsEqualGUID( iid, &IID_IWindow_Mcg ) &&
        !IsEqualGUID( iid, &IID_Windows_UI_Xaml_Application ))
    {
        struct application *prev = s_qi_app;
        HRESULT hr;
        s_qi_app = impl;
        hr = IInspectable_QueryInterface( impl->outer, iid, out );
        s_qi_app = prev;
        TRACE( "application_QI outer forward iid %s -> hr %#lx, out %p.\n",
               debugstr_guid( iid ), hr, out ? *out : NULL );
        return hr;
    }

    if (IsEqualGUID( iid, &IID_IApplication_WinUI3 ))
    {
        *out = &impl->ms_IApplication_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (xaml_dialect_is_app_overrides_iid( iid ))
    {
        *out = &impl->overrides_uwp_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IApplication ) ||
        IsEqualGUID( iid, &IID_IApplication_WinUI ) ||
        IsEqualGUID( iid, &IID_IApplicationInitializationCallbackParams_Mcg ) ||
        IsEqualGUID( iid, &IID_IFrameworkElement2_Mcg ) ||
        IsEqualGUID( iid, &IID_IWindow_Mcg ) ||
        IsEqualGUID( iid, &IID_Windows_UI_Xaml_Application ))
    {
        *out = &impl->IApplication_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IApplicationFactory ) ||
        IsEqualGUID( iid, &IID_IApplicationFactory_WinUI ) ||
        IsEqualGUID( iid, &IID_IApplicationStatics ))
        return IActivationFactory_QueryInterface( application_factory, iid, out );

    if (IsEqualGUID( iid, &IID_IPropertySet ) ||
        IsEqualGUID( iid, &IID_IMap_HSTRING_IInspectable ) ||
        IsEqualGUID( iid, &IID_IMapView_HSTRING_IInspectable ) ||
        IsEqualGUID( iid, &IID_pinterface_IMap_Object_Object ) ||
        IsEqualGUID( iid, &IID_pinterface_IMapView_HSTRING_IInspectable ))
        return resources_propget( impl, iid, out );

    /* {11d3b13a} (IReferenceTracker) must decline on the Application object:
     * serving the combase tracker face here failfasts 0x80004005 at 1 s
     * (cycle 54, c54v1diag: application_inner_QueryInterface then RaiseFailFast). */
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI application_AddRef( IApplication *iface )
{
    struct application *impl = impl_from_IApplication( iface );
    if (impl->outer)
        return IInspectable_AddRef( impl->outer );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI application_Release( IApplication *iface )
{
    struct application *impl = impl_from_IApplication( iface );
    ULONG ref;

    if (impl->outer)
        return IInspectable_Release( impl->outer );

    ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    if (!ref)
    {
        if (impl->resources) IInspectable_Release( impl->resources );
        xaml_event_registry_clear( &impl->unhandled_exception_reg );
        xaml_event_registry_clear( &impl->suspending_reg );
        xaml_event_registry_clear( &impl->resuming_reg );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI application_GetIids( IApplication *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI application_GetRuntimeClassName( IApplication *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Windows.UI.Xaml.Application",
                                wcslen( L"Windows.UI.Xaml.Application" ),
                                class_name );
}

static HRESULT WINAPI application_GetTrustLevel( IApplication *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static const struct application_extended_vtbl application_vtbl =
{
    (void *)application_QueryInterface,
    (void *)application_AddRef,
    (void *)application_Release,
    (void *)application_GetIids,
    (void *)application_GetRuntimeClassName,
    (void *)application_GetTrustLevel,
    application_get_Resources,
    application_put_Resources,
    application_add_UnhandledException,
    application_remove_UnhandledException,
    application_add_Suspending,
    application_remove_Suspending,
    application_add_Resuming,
    application_remove_Resuming,
    application_Exit,
    (void *)application_stub_notimpl,
    {
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
    }
};

static HRESULT WINAPI application_inner_QueryInterface( IInspectable *iface, REFIID iid, void **out );
static ULONG WINAPI application_inner_AddRef( IInspectable *iface );
static ULONG WINAPI application_inner_Release( IInspectable *iface );
static HRESULT WINAPI application_inner_GetIids( IInspectable *iface, ULONG *iid_count, IID **iids );
static HRESULT WINAPI application_inner_GetRuntimeClassName( IInspectable *iface, HSTRING *class_name );
static HRESULT WINAPI application_inner_GetTrustLevel( IInspectable *iface, TrustLevel *trust_level );

static struct { const void *vtbl; } app_meta_provider_obj = { app_meta_provider_vtbl };

static HRESULT WINAPI application_inner_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct application *impl = impl_from_inner_IInspectable( iface );

    TRACE( "application_inner_QueryInterface iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IApplication_WinUI3 ))
    {
        *out = &impl->ms_IApplication_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (xaml_dialect_is_app_overrides_iid( iid ))
    {
        *out = &impl->overrides_uwp_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    if (xaml_dialect_is_metadata_provider_iid( iid ))
    {
        *out = &app_meta_provider_obj;
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IApplication ) ||
        IsEqualGUID( iid, &IID_IApplication_WinUI ) ||
        IsEqualGUID( iid, &IID_IApplicationInitializationCallbackParams_Mcg ) ||
        IsEqualGUID( iid, &IID_IFrameworkElement2_Mcg ) ||
        IsEqualGUID( iid, &IID_IWindow_Mcg ) ||
        IsEqualGUID( iid, &IID_Windows_UI_Xaml_Application ))
    {
        *out = (impl->outer && !IsEqualGUID( iid, &IID_IUnknown ))
             ? (void *)&impl->IApplication_iface
             : (void *)&impl->inner_iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    /* The Resources-property projections (IMap`2/IMapView`2 of String,Object):
     * the CoreRT binder QIs these on the Application instance during view load. */
    if (IsEqualGUID( iid, &IID_pinterface_IMap_Object_Object ) ||
        IsEqualGUID( iid, &IID_pinterface_IMapView_HSTRING_IInspectable ))
        return resources_propget( impl, iid, out );

    /* {11d3b13a} on the Application inner object declines too (same reason as
     * application_QueryInterface). */
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI application_inner_AddRef( IInspectable *iface )
{
    struct application *impl = impl_from_inner_IInspectable( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI application_inner_Release( IInspectable *iface )
{
    struct application *impl = impl_from_inner_IInspectable( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI application_inner_GetIids( IInspectable *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI application_inner_GetRuntimeClassName( IInspectable *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Application",
                                wcslen( L"Microsoft.UI.Xaml.Application" ),
                                class_name );
}

static HRESULT WINAPI application_inner_GetTrustLevel( IInspectable *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = BaseTrust;
    return S_OK;
}

static const struct application_extended_vtbl application_inner_vtbl =
{
    (void *)application_inner_QueryInterface,
    (void *)application_inner_AddRef,
    (void *)application_inner_Release,
    (void *)application_inner_GetIids,
    (void *)application_inner_GetRuntimeClassName,
    (void *)application_inner_GetTrustLevel,
    application_get_Resources,
    application_put_Resources,
    application_add_UnhandledException,
    application_remove_UnhandledException,
    application_add_Suspending,
    application_remove_Suspending,
    application_add_Resuming,
    application_remove_Resuming,
    application_Exit,
    (void *)application_stub_notimpl,
    {
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
        application_stub_notimpl, application_stub_notimpl, application_stub_notimpl, application_stub_notimpl,
    }
};

static inline struct application *impl_from_ms_IApplication( void *iface )
{
    return CONTAINING_RECORD( iface, struct application, ms_IApplication_iface );
}

static HRESULT WINAPI application_ms_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct application *impl = impl_from_ms_IApplication( iface );
    TRACE( "application_ms_QueryInterface iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    return application_QueryInterface( &impl->IApplication_iface, iid, out );
}

static ULONG WINAPI application_ms_AddRef( void *iface )
{
    struct application *impl = impl_from_ms_IApplication( iface );
    return application_AddRef( &impl->IApplication_iface );
}

static ULONG WINAPI application_ms_Release( void *iface )
{
    struct application *impl = impl_from_ms_IApplication( iface );
    return application_Release( &impl->IApplication_iface );
}

static HRESULT WINAPI ms_application_GetRuntimeClassName( void *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Application",
                                wcslen( L"Microsoft.UI.Xaml.Application" ),
                                class_name );
}

int g_app_requested_theme = -1; /* -1 = system default, 0 = Light, 1 = Dark */

static HRESULT WINAPI application_get_RequestedTheme( void *iface, int *theme )
{
    if (!theme) return E_POINTER;
    if (g_app_requested_theme >= 0)
        *theme = g_app_requested_theme;
    else
        *theme = uwp_is_light_theme( NULL ) ? 0 : 1;
    return S_OK;
}

static HRESULT WINAPI application_put_RequestedTheme( void *iface, int theme )
{
    g_app_requested_theme = (theme == 0) ? 0 : 1;
    uwp_invalidate_window();
    return S_OK;
}

static const void *ms_application_vtbl[] =
{
    application_ms_QueryInterface,        /* 0: QI */
    application_ms_AddRef,                /* 1: AddRef */
    application_ms_Release,               /* 2: Release */
    application_GetIids,                  /* 3: GetIids */
    ms_application_GetRuntimeClassName,   /* 4: GetRuntimeClassName */
    application_GetTrustLevel,            /* 5: GetTrustLevel */
    application_get_Resources,            /* 6: get_Resources */
    application_put_Resources,            /* 7: put_Resources */
    application_stub_zero,                /* 8: get_DebugSettings */
    application_get_RequestedTheme,       /* 9: get_RequestedTheme */
    application_put_RequestedTheme,       /* 10: put_RequestedTheme */
    application_stub_zero32,              /* 11: get_FocusVisualKind */
    application_stub_ok,                  /* 12: put_FocusVisualKind */
    application_stub_zero32,              /* 13: get_HighContrastAdjustment */
    application_stub_ok,                  /* 14: put_HighContrastAdjustment */
    application_add_UnhandledException,   /* 15: add_UnhandledException */
    application_remove_UnhandledException,/* 16: remove_UnhandledException */
    application_Exit,                     /* 17: Exit */
    application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
    application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
    application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
    application_stub_zero, application_stub_zero,
};

static inline struct application *impl_from_overrides_uwp( void *iface )
{
    return CONTAINING_RECORD( iface, struct application, overrides_uwp_iface );
}

static HRESULT WINAPI application_overrides_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct application *impl = impl_from_overrides_uwp( iface );
    return application_inner_QueryInterface( &impl->inner_iface, iid, out );
}

static ULONG WINAPI application_overrides_AddRef( void *iface )
{
    struct application *impl = impl_from_overrides_uwp( iface );
    return application_inner_AddRef( &impl->inner_iface );
}

static ULONG WINAPI application_overrides_Release( void *iface )
{
    struct application *impl = impl_from_overrides_uwp( iface );
    return application_inner_Release( &impl->inner_iface );
}

static const void *application_overrides_uwp_vtbl[] =
{
    application_overrides_QueryInterface,   /* 0: QI */
    application_overrides_AddRef,           /* 1: AddRef */
    application_overrides_Release,          /* 2: Release */
    application_GetIids,                    /* 3: GetIids */
    application_GetRuntimeClassName,        /* 4: GetRuntimeClassName */
    application_GetTrustLevel,              /* 5: GetTrustLevel */
    application_stub_ok,                    /* 6: OnActivated */
    application_stub_ok,                    /* 7: OnLaunched */
    application_stub_ok,                    /* 8: OnFileActivated */
    application_stub_ok,                    /* 9: OnSearchActivated */
    application_stub_ok,                    /* 10: OnShareTargetActivated */
    application_stub_ok,                    /* 11: OnFileOpenPickerActivated */
    application_stub_ok,                    /* 12: OnFileSavePickerActivated */
    application_stub_ok,                    /* 13: OnCachedFileUpdaterActivated */
    application_stub_ok,                    /* 14: OnWindowCreated */
    application_stub_ok, application_stub_ok, application_stub_ok, application_stub_ok,
    application_stub_ok, application_stub_ok, application_stub_ok, application_stub_ok,
    application_stub_ok, application_stub_ok, application_stub_ok, application_stub_ok,
    application_stub_ok, application_stub_ok, application_stub_ok, application_stub_ok,
};

/* Application factory and statics */
struct application_factory
{
    IActivationFactory IActivationFactory_iface;
    IApplicationStatics IApplicationStatics_iface;
    IApplicationStatics ms_IApplicationStatics_iface;
    IApplicationFactory IApplicationFactory_iface;
    IFrameworkViewSource IFrameworkViewSource_iface;
    LONG ref;               /* legacy ref slot shared with the embedded view source face */
    struct winrt_obj core;  /* Phase A4d flat core for the factory faces */
};

/* Phase D2: the fixed factory's embedded IFrameworkViewSource face keeps its
 * legacy arms and the shared LONG ref slot (not a heap view_source winrt
 * core); the static factory can never be freed, so Release only decrements. */
static HRESULT WINAPI factory_view_source_QueryInterface( IFrameworkViewSource *iface, REFIID iid, void **out )
{
    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IFrameworkViewSource ))
    {
        *out = iface;
        IInspectable_AddRef( (IInspectable *)*out );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_view_source_AddRef( IFrameworkViewSource *iface )
{
    struct application_factory *impl = CONTAINING_RECORD( iface, struct application_factory, IFrameworkViewSource_iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_view_source_Release( IFrameworkViewSource *iface )
{
    struct application_factory *impl = CONTAINING_RECORD( iface, struct application_factory, IFrameworkViewSource_iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static const struct IFrameworkViewSourceVtbl factory_view_source_vtbl =
{
    factory_view_source_QueryInterface,
    factory_view_source_AddRef,
    factory_view_source_Release,
    view_source_GetIids,
    view_source_GetRuntimeClassName,
    view_source_GetTrustLevel,
    view_source_CreateView,
};

static inline struct application_factory *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct application_factory, IActivationFactory_iface );
}

static inline struct application_factory *impl_from_IApplicationStatics( IApplicationStatics *iface )
{
    return CONTAINING_RECORD( iface, struct application_factory, IApplicationStatics_iface );
}

static inline struct application_factory *impl_from_ms_IApplicationStatics( IApplicationStatics *iface )
{
    return CONTAINING_RECORD( iface, struct application_factory, ms_IApplicationStatics_iface );
}

static inline struct application_factory *impl_from_IApplicationFactory( IApplicationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct application_factory, IApplicationFactory_iface );
}

/* Phase A4d: application_factory_obj runs its factory/statics faces through
 * a winrt_object.h flat core (FLAT|AGILE|FIXED, refs 2/1).  The flat table
 * keeps the historical arm order: Windows_UI_Xaml_Application shares its
 * GUID with IApplicationStatics, so the activation slot served first stays
 * the identity for that IID (as the legacy arm did).  The IFrameworkViewSource
 * face remains the embedded view_source_vtbl pointer; its AddRef/Release
 * still operate on the legacy ref slot right after that face, which is kept
 * byte-identical by appending the core after LONG ref. */
static const struct winrt_flat_face_entry application_factory_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct application_factory, IActivationFactory_iface ) },
    { &IID_Windows_UI_Xaml_Application, offsetof( struct application_factory, IActivationFactory_iface ) },
    { &IID_IApplicationStatics_WinUI, offsetof( struct application_factory, ms_IApplicationStatics_iface ) },
    { &IID_IApplicationFactory, offsetof( struct application_factory, IApplicationFactory_iface ) },
    { &IID_IApplicationFactory_WinUI, offsetof( struct application_factory, IApplicationFactory_iface ) },
    { &IID_IApplicationFactory_WinUI3, offsetof( struct application_factory, IApplicationFactory_iface ) },
};
static const struct winrt_type application_factory_type =
{
    "Windows.UI.Xaml.Application",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
    NULL,
    NULL,
    NULL,
    0,
    application_factory_faces,
    ARRAY_SIZE( application_factory_faces ),
};

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct application_factory *impl = impl_from_IActivationFactory( iface );
    HRESULT hr;

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    hr = winrt_obj_qi( &impl->core, iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;

    /* The class's activation interfaces: RoGetActivationFactory answers
     * IID_IApplication {c1b89ae4-...}, the projected interface the WinUI3
     * Mcg binder uses for the Microsoft.UI.Xaml.Application base of the
     * app's Application subclass. Windows answers both off the factory
     * object with the IApplication vtable; hand out the Application instance
     * the same ActivateInstance creates, so the caller's Resources/Run slots
     * dispatch on the right vtable. */
    if (IsEqualGUID( iid, &IID_IApplication ) ||
        IsEqualGUID( iid, &IID_IApplication_WinUI ))
        return IActivationFactory_ActivateInstance( &impl->IActivationFactory_iface, (IInspectable **)out );

    if (IsEqualGUID( iid, &IID_IWindowStatics ) ||
        IsEqualGUID( iid, &IID_IWindowStatics2 ) ||
        IsEqualGUID( iid, &IID_IWindowStatics_WinUI ))
    {
        *out = window_factory;
        IActivationFactory_AddRef( (IActivationFactory *)*out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IWindowFactory_WinUI ))
    {
        *out = win_factory;
        IActivationFactory_AddRef( (IActivationFactory *)*out );
        return S_OK;
    }

    /* The view source CoreApplication::Run drives, answered off the Application factory so a
     * caller holding the factory (Start's own path, and the test suite) can create and inspect
     * the framework view without going through Start's blocking Run. Real XAML answers this QI
     * E_NOINTERFACE; the conformance tests treat that as the broken-on-Windows case. */
    if (IsEqualGUID( iid, &IID_IFrameworkViewSource ))
    {
        *out = &impl->IFrameworkViewSource_iface;
        /* view_source_AddRef still mutates the legacy ref slot; keep the same
         * balance the legacy factory_AddRef supplied on this arm. */
        IInspectable_AddRef( (IInspectable *)&impl->IFrameworkViewSource_iface );
        return S_OK;
    }

    /* The Resources-property projections answered off the factory: activate the
     * Application singleton and delegate (same object the app reads Resources on). */
    if (IsEqualGUID( iid, &IID_pinterface_IMap_Object_Object ) ||
        IsEqualGUID( iid, &IID_pinterface_IMapView_HSTRING_IInspectable ))
    {
        IInspectable *app = NULL;
        hr = IActivationFactory_ActivateInstance( &impl->IActivationFactory_iface, &app );
        if (FAILED( hr )) return hr;
        hr = IInspectable_QueryInterface( app, iid, out );
        IInspectable_Release( app );
        return hr;
    }

    {
        hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct application_factory *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct application_factory *impl = impl_from_IActivationFactory( iface );
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI application_factory_CreateInstance( IApplicationFactory *iface,
        IInspectable *outer, IInspectable **inner, IApplication **instance );
static HRESULT WINAPI application_statics_Start( IApplicationStatics *iface,
        IApplicationInitializationCallback *callback );
static HRESULT WINAPI application_statics_get_Current( IApplicationStatics *iface,
        IApplication **current );

static HRESULT xaml_create_instance_from_provider( const WCHAR *full_name, void **out, struct uwp_element **out_el )
{
    void *provider = NULL;
    void *xaml_type = NULL;
    HSTRING hname = NULL;
    HRESULT hr = E_FAIL;
    BOOL is_uwp = FALSE;

    if (!out) return E_POINTER;
    *out = NULL;
    if (out_el) *out_el = NULL;

    if (current_application && current_application->outer)
    {
        hr = uwp_qi_metadata_provider( current_application->outer, &provider );
        if (SUCCEEDED(hr) && provider) is_uwp = !xaml_get_app_caps()->winui3;
        if (SUCCEEDED(hr) && provider)
        {
            const struct abi_xaml_metadata_provider *mp = (const struct abi_xaml_metadata_provider *)provider;
            HRESULT (WINAPI *get_by_name)(void *, HSTRING, void **) = mp->lpVtbl->GetXamlTypeByFullName;
            if (get_by_name && SUCCEEDED(WindowsCreateString( full_name, wcslen(full_name), &hname )) && hname)
            {
                TRACE( "GetXamlTypeByFullName(%s) calling...\n", debugstr_w(full_name) );
                hr = get_by_name( provider, hname, &xaml_type );
                if (FAILED(hr))
                    WARN( "GetXamlTypeByFullName(%s) -> hr %#lx, type %p\n", debugstr_w(full_name), hr, xaml_type );
                else
                    TRACE( "GetXamlTypeByFullName(%s) -> hr %#lx, type %p\n", debugstr_w(full_name), hr, xaml_type );
                WindowsDeleteString( hname );
                if (SUCCEEDED(hr) && xaml_type)
                {
                    const struct abi_xaml_type *xt = (const struct abi_xaml_type *)xaml_type;
                    void *type2 = NULL;
                    void *act_obj = xaml_type;
                    HRESULT (WINAPI *get_is_constructible)(void *, boolean *) = xt->lpVtbl->get_IsConstructible;
                    HRESULT (WINAPI *activate)(void *, void **) = xt->lpVtbl->ActivateInstance_UWP;
                    boolean constructible = TRUE;
                    if (SUCCEEDED( IInspectable_QueryInterface( (IInspectable *)xaml_type,
                                                                &IID_IXamlType_WinUI3_g, &type2 ) ) && type2)
                    {
                        const struct abi_xaml_type *xt2 = (const struct abi_xaml_type *)type2;
                        act_obj = type2;
                        get_is_constructible = xt2->lpVtbl->get_IsConstructible;
                        activate = xt2->lpVtbl->ActivateInstance_WinUI;
                    }
                    else if (!is_uwp)
                    {
                        activate = xt->lpVtbl->ActivateInstance_WinUI;
                    }
                    if (get_is_constructible)
                        get_is_constructible( act_obj, &constructible );
                    if (!constructible)
                    {
                        /* Attached-property holders (e.g. an app's
                         * WinStore.UX.Controls.CardShadowMode) are non-constructible by
                         * design: Windows XAML never activates them, the class has no
                         * factory (the app's own binder declines it) and the XBF
                         * evaluator serves the type reference without an instance.  The
                         * executor's synthetic-element fallback below handles the
                         * reference; do not fall through to RoActivateInstance, the
                         * attempt only fails REGDB_E_CLASSNOTREG. */
                        hr = E_NOTIMPL;
                    }
                    else if (activate)
                    {
                        struct uwp_tls_prov_state saved_tls;
                        struct uwp_element *direct_el = NULL;
                        uwp_tls_provider_push( &saved_tls );
                        __TRY
                        {
                            hr = activate( act_obj, out );
                        }
                        __EXCEPT_ALL
                        {
                            hr = E_FAIL;
                            TRACE( "ActivateInstance(%s) faulted\n", debugstr_w(full_name) );
                        }
                        __ENDTRY;
                        if (SUCCEEDED(hr) && *out && out_el)
                            direct_el = uwp_elem_from_any( *out );
                        {
                            struct uwp_element *popped = uwp_tls_provider_pop( &saved_tls, direct_el );
                            if (out_el) *out_el = popped;
                        }
                        if (FAILED(hr))
                            WARN( "ActivateInstance(%s) -> hr %#lx, instance %p\n", debugstr_w(full_name), hr, *out );
                        else
                            TRACE( "ActivateInstance(%s) -> hr %#lx, instance %p\n", debugstr_w(full_name), hr, *out );
                    }
                    if (FAILED(hr) && constructible
                        && SUCCEEDED(WindowsCreateString( full_name, wcslen(full_name), &hname )) && hname)
                    {
                        struct uwp_tls_prov_state saved_tls;
                        struct uwp_element *direct_el = NULL;
                        uwp_tls_provider_push( &saved_tls );
                        hr = RoActivateInstance( hname, (IInspectable **)out );
                        WindowsDeleteString( hname );
                        if (SUCCEEDED(hr) && *out && out_el)
                            direct_el = uwp_elem_from_any( *out );
                        {
                            struct uwp_element *popped = uwp_tls_provider_pop( &saved_tls, direct_el );
                            if (out_el) *out_el = popped;
                        }
                    }
                    if (type2) IInspectable_Release( (IInspectable *)type2 );
                    IInspectable_Release( (IInspectable *)xaml_type );
                }
            }
            IInspectable_Release( (IInspectable *)provider );
        }
    }
    if (FAILED(hr))
        WARN( "xaml_create_instance_from_provider(%s) -> hr %#lx, instance %p\n", debugstr_w(full_name), hr, *out );
    else
        TRACE( "xaml_create_instance_from_provider(%s) -> hr %#lx, instance %p\n", debugstr_w(full_name), hr, *out );
    return hr;
}

HRESULT uwp_create_instance_from_provider_el( const WCHAR *full_name, void **out, struct uwp_element **out_el )
{
    return xaml_create_instance_from_provider( full_name, out, out_el );
}

HRESULT uwp_create_instance_from_provider( const WCHAR *full_name, void **out )
{
    return xaml_create_instance_from_provider( full_name, out, NULL );
}

static void xaml_load_xbf_components( void *component, void *resourceLocator )
{
    uwp_try_load_xbf_component( component, resourceLocator, uwp_get_app_outer() );
}

static HRESULT WINAPI application_LoadComponentWithLocation( void *iface, void *component, void *resourceLocator, int location )
{
    TRACE( "iface %p, component %p, resourceLocator %p, location %d\n", iface, component, resourceLocator, location );
    xaml_load_xbf_components( component, resourceLocator );
    return S_OK;
}

static HRESULT WINAPI application_LoadComponent( void *iface, void *component, void *resourceLocator )
{
    return application_LoadComponentWithLocation( iface, component, resourceLocator, 0 );
}

static const void *factory_vtbl[] =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    application_statics_get_Current,
    application_statics_Start,
    application_LoadComponent,
    application_LoadComponentWithLocation,
    application_factory_CreateInstance,
};

/* IApplicationStatics implementation */
static HRESULT WINAPI statics_QueryInterface( IApplicationStatics *iface, REFIID iid, void **out )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    return factory_QueryInterface( &impl->IActivationFactory_iface, iid, out );
}

static ULONG WINAPI statics_AddRef( IApplicationStatics *iface )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    return factory_AddRef( &impl->IActivationFactory_iface );
}

static ULONG WINAPI statics_Release( IApplicationStatics *iface )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    return factory_Release( &impl->IActivationFactory_iface );
}

static HRESULT WINAPI statics_GetIids( IApplicationStatics *iface, ULONG *iid_count, IID **iids )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    return factory_GetIids( &impl->IActivationFactory_iface, iid_count, iids );
}

static HRESULT WINAPI statics_GetRuntimeClassName( IApplicationStatics *iface, HSTRING *class_name )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    return factory_GetRuntimeClassName( &impl->IActivationFactory_iface, class_name );
}

static HRESULT WINAPI statics_GetTrustLevel( IApplicationStatics *iface, TrustLevel *trust_level )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    return factory_GetTrustLevel( &impl->IActivationFactory_iface, trust_level );
}

struct app_start_ctx
{
    IApplicationInitializationCallback *callback;
    HRESULT hr;
};

static HRESULT application_statics_start_impl( IApplicationInitializationCallback *callback )
{
    struct view_source *source;
    ICoreApplication *core_app = NULL;
    IUnknown *dq_controller = NULL;
    HMODULE cm;
    HSTRING class_name;
    HRESULT hr = S_OK;

    /* Ensure the UI thread has a live CoreWindow and DispatcherQueue before
     * ApplicationInitializationCallback runs so .NET Native / UWP / WinUI 3
     * DispatcherQueue.GetForCurrentThread() succeeds on this thread. */
    ensure_core_window( &global_xaml_window );
    cm = LoadLibraryW( L"coremessaging.dll" );
    if (cm)
    {
        struct dq_opts { DWORD size; int thread_type; int apt_type; } opts = { sizeof(opts), 2, 2 };
        typedef HRESULT (WINAPI *pCreateDQ)( struct dq_opts, void ** );
        pCreateDQ pfn = (pCreateDQ)GetProcAddress( cm, "CreateDispatcherQueueController" );
        if (pfn) pfn( opts, (void **)&dq_controller );
    }

    if (callback)
    {
        hr = IApplicationInitializationCallback_Invoke( callback, NULL );
        TRACE( "callback->Invoke returned %#lx\n", hr );
    }

    source = calloc( 1, sizeof(*source) );
    if (!source)
    {
        if (dq_controller) IUnknown_Release( dq_controller );
        if (cm) FreeLibrary( cm );
        return E_OUTOFMEMORY;
    }
    source->IFrameworkViewSource_iface.lpVtbl = &view_source_vtbl;
    winrt_obj_init_flat( &source->core, &view_source_type, &source->IFrameworkViewSource_iface );

    hr = WindowsCreateString( L"Windows.ApplicationModel.Core.CoreApplication",
                              wcslen( L"Windows.ApplicationModel.Core.CoreApplication" ),
                              &class_name );
    if (SUCCEEDED(hr))
    {
        hr = RoGetActivationFactory( class_name, &IID_ICoreApplication, (void **)&core_app );
        WindowsDeleteString( class_name );
    }

    if (SUCCEEDED(hr) && core_app)
    {
        TRACE( "running CoreApplication with view source %p\n", source );
        hr = ICoreApplication_Run( core_app, &source->IFrameworkViewSource_iface );
        ICoreApplication_Release( core_app );
    }
    else
    {
        IFrameworkView *view = NULL;
        WARN( "Failed to get CoreApplication factory (hr %#lx), running view directly.\n", hr );
        if (SUCCEEDED(IFrameworkViewSource_CreateView( &source->IFrameworkViewSource_iface, &view )) && view)
        {
            hr = IFrameworkView_Run( view );
            IFrameworkView_Release( view );
        }
        else
        {
            MSG msg;
            while (GetMessageW( &msg, NULL, 0, 0 ))
            {
                TranslateMessage( &msg );
                DispatchMessageW( &msg );
            }
        }
    }

    IFrameworkViewSource_Release( &source->IFrameworkViewSource_iface );
    if (dq_controller) IUnknown_Release( dq_controller );
    if (cm) FreeLibrary( cm );
    return hr;
}

static DWORD WINAPI application_statics_sta_thread( void *param )
{
    struct app_start_ctx *ctx = param;
    CoInitializeEx( NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE );
    ctx->hr = application_statics_start_impl( ctx->callback );
    CoUninitialize();
    return 0;
}

static HRESULT WINAPI application_statics_Start( IApplicationStatics *iface,
        IApplicationInitializationCallback *callback )
{
    APTTYPE apt = APTTYPE_CURRENT;
    APTTYPEQUALIFIER qual = APTTYPEQUALIFIER_NONE;

    TRACE( "iface %p, callback %p\n", iface, callback );

    /* UWP apps initialize their main thread as MTA and rely on Application.Start /
     * CoreApplication.Run to host the XAML UI loop on a dedicated STA/ASTA thread
     * so .NET Native installs WinRTSynchronizationContext backed by CoreDispatcher. */
    if (SUCCEEDED(CoGetApartmentType( &apt, &qual )) && apt == APTTYPE_MTA)
    {
        struct app_start_ctx ctx = { callback, S_OK };
        HANDLE th;
        if (callback) IApplicationInitializationCallback_AddRef( callback );
        th = CreateThread( NULL, 0, application_statics_sta_thread, &ctx, 0, NULL );
        if (th)
        {
            WaitForSingleObject( th, INFINITE );
            CloseHandle( th );
            if (callback) IApplicationInitializationCallback_Release( callback );
            return ctx.hr;
        }
        if (callback) IApplicationInitializationCallback_Release( callback );
    }

    return application_statics_start_impl( callback );
}

/* Application.Current: Windows returns the activated Application (the WinUI3 app's own
 * subclass instance, bound by its constructor) and a default face when activation has
 * not run. Cache the first instance created through this factory as the singleton, the
 * way the runtime's static Current field binds it; the managed startup caches the
 * answer into a GC handle slot — a NULL here becomes a -1 sentinel the Redhawk GC card
 * scan later dereferences (mrt100_app+0x522c3 pair). */
static HRESULT WINAPI application_statics_get_Current( IApplicationStatics *iface,
        IApplication **current )
{
    struct application_factory *impl = impl_from_IApplicationStatics( iface );
    HRESULT hr = S_OK;

    TRACE( "iface %p, current %p.\n", iface, current );

    if (!current) return E_POINTER;
    if (!current_application)
    {
        IApplication *app;
        hr = application_factory_CreateInstance( &impl->IApplicationFactory_iface, NULL, NULL, &app );
        if (FAILED(hr)) return hr;
        current_application = impl_from_IApplication( app );   /* keep a strong ref */
    }
    *current = &current_application->IApplication_iface;
    IApplication_AddRef( *current );
    return hr;
}

static const void *application_statics_vtbl[] =
{
    statics_QueryInterface,
    statics_AddRef,
    statics_Release,
    statics_GetIids,
    statics_GetRuntimeClassName,
    statics_GetTrustLevel,
    application_statics_get_Current,
    application_statics_Start,
    application_LoadComponent,
    application_LoadComponentWithLocation,
};

/* IApplicationFactory implementation */
static HRESULT WINAPI app_factory_QueryInterface( IApplicationFactory *iface, REFIID iid, void **out )
{
    struct application_factory *impl = impl_from_IApplicationFactory( iface );
    return factory_QueryInterface( &impl->IActivationFactory_iface, iid, out );
}

static ULONG WINAPI app_factory_AddRef( IApplicationFactory *iface )
{
    struct application_factory *impl = impl_from_IApplicationFactory( iface );
    return factory_AddRef( &impl->IActivationFactory_iface );
}

static ULONG WINAPI app_factory_Release( IApplicationFactory *iface )
{
    struct application_factory *impl = impl_from_IApplicationFactory( iface );
    return factory_Release( &impl->IActivationFactory_iface );
}

static HRESULT WINAPI app_factory_GetIids( IApplicationFactory *iface, ULONG *iid_count, IID **iids )
{
    struct application_factory *impl = impl_from_IApplicationFactory( iface );
    return factory_GetIids( &impl->IActivationFactory_iface, iid_count, iids );
}

static HRESULT WINAPI app_factory_GetRuntimeClassName( IApplicationFactory *iface, HSTRING *class_name )
{
    struct application_factory *impl = impl_from_IApplicationFactory( iface );
    return factory_GetRuntimeClassName( &impl->IActivationFactory_iface, class_name );
}

static HRESULT WINAPI app_factory_GetTrustLevel( IApplicationFactory *iface, TrustLevel *trust_level )
{
    struct application_factory *impl = impl_from_IApplicationFactory( iface );
    return factory_GetTrustLevel( &impl->IActivationFactory_iface, trust_level );
}

static HRESULT WINAPI application_factory_CreateInstance( IApplicationFactory *iface,
        IInspectable *outer, IInspectable **inner, IApplication **instance )
{
    struct application *impl;

    TRACE( "application_factory_CreateInstance outer %p, inner %p, instance %p\n", outer, inner, instance );

    impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;

    impl->IApplication_iface.lpVtbl = (const struct IApplicationVtbl *)&application_vtbl;
    impl->inner_iface.lpVtbl = (const struct IInspectableVtbl *)&application_inner_vtbl;
    impl->ms_IApplication_iface.lpVtbl = (const struct IInspectableVtbl *)ms_application_vtbl;
    impl->overrides_uwp_iface.lpVtbl = (const struct IInspectableVtbl *)application_overrides_uwp_vtbl;
    impl->metadata_provider_iface.lpVtbl = (const struct IInspectableVtbl *)app_meta_provider_vtbl;
    impl->ref = 1;
    impl->outer = outer;

    if (!current_application || (outer && !current_application->outer))
    {
        struct application *old = current_application;
        if (old)
        {
            if (old->resources)
            {
                impl->resources = old->resources;
                IInspectable_AddRef( impl->resources );
            }
            EnterCriticalSection( &xaml_event_cs );
            impl->unhandled_exception_reg = old->unhandled_exception_reg;
            impl->suspending_reg = old->suspending_reg;
            impl->resuming_reg = old->resuming_reg;
            memset( &old->unhandled_exception_reg, 0, sizeof(old->unhandled_exception_reg) );
            memset( &old->suspending_reg, 0, sizeof(old->suspending_reg) );
            memset( &old->resuming_reg, 0, sizeof(old->resuming_reg) );
            LeaveCriticalSection( &xaml_event_cs );
        }
        current_application = impl;
        IApplication_AddRef( &impl->IApplication_iface );
        if (old) IApplication_Release( &old->IApplication_iface );
    }

    if (outer)
    {
        /* In Mcg / .NET Native composable constructors, the generated caller passes only
         * (this, outer); unpassed registers hold caller-saved garbage (e.g. instance == outer).
         * Only write to inner/instance if valid distinct pointers were provided. */
        if (inner && (void *)inner != (void *)outer)
        {
            *inner = &impl->inner_iface;
            IInspectable_AddRef( *inner );
        }
        if (instance && (void *)instance != (void *)outer)
        {
            *instance = &impl->IApplication_iface;
            IApplication_AddRef( *instance );
        }
    }
    else
    {
        if (inner) *inner = NULL;
        if (instance)
        {
            *instance = &impl->IApplication_iface;
            IApplication_AddRef( *instance );
        }
    }

    return S_OK;
}

struct application_factory_extended_vtbl
{
    HRESULT (WINAPI *QueryInterface)(IApplicationFactory *, REFIID, void **);
    ULONG (WINAPI *AddRef)(IApplicationFactory *);
    ULONG (WINAPI *Release)(IApplicationFactory *);
    HRESULT (WINAPI *GetIids)(IApplicationFactory *, ULONG *, IID **);
    HRESULT (WINAPI *GetRuntimeClassName)(IApplicationFactory *, HSTRING *);
    HRESULT (WINAPI *GetTrustLevel)(IApplicationFactory *, TrustLevel *);
    HRESULT (WINAPI *CreateInstance)(IApplicationFactory *, IInspectable *, IInspectable **, IApplication **);
    HRESULT (WINAPI *Start)(IApplicationStatics *, IApplicationInitializationCallback *);
    HRESULT (WINAPI *get_Current)(IApplicationStatics *, IApplication **);
    void *pad[16];
};

static const struct application_factory_extended_vtbl application_factory_vtbl =
{
    app_factory_QueryInterface,
    app_factory_AddRef,
    app_factory_Release,
    app_factory_GetIids,
    app_factory_GetRuntimeClassName,
    app_factory_GetTrustLevel,
    application_factory_CreateInstance,
    application_statics_Start,
    application_statics_get_Current,
    {
        application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
        application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
        application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
        application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
    }
};

static HRESULT WINAPI ms_statics_QueryInterface( IApplicationStatics *iface, REFIID iid, void **out )
{
    struct application_factory *impl = impl_from_ms_IApplicationStatics( iface );
    return factory_QueryInterface( &impl->IActivationFactory_iface, iid, out );
}
static ULONG WINAPI ms_statics_AddRef( IApplicationStatics *iface )
{
    struct application_factory *impl = impl_from_ms_IApplicationStatics( iface );
    return factory_AddRef( &impl->IActivationFactory_iface );
}
static ULONG WINAPI ms_statics_Release( IApplicationStatics *iface )
{
    struct application_factory *impl = impl_from_ms_IApplicationStatics( iface );
    return factory_Release( &impl->IActivationFactory_iface );
}

static HRESULT WINAPI ms_application_statics_get_Current( IApplicationStatics *iface,
        IApplication **current )
{
    struct application_factory *impl = impl_from_ms_IApplicationStatics( iface );
    TRACE( "ms_application_statics_get_Current iface %p, current %p, current_application %p, outer %p\n",
         iface, current, current_application, current_application ? current_application->outer : NULL );
    if (!current) return E_POINTER;
    if (!current_application)
    {
        IApplication *app;
        HRESULT hr = application_factory_CreateInstance( &impl->IApplicationFactory_iface, NULL, NULL, &app );
        if (FAILED(hr)) return hr;
        current_application = impl_from_IApplication( app );
    }
    if (current_application->outer)
    {
        if (SUCCEEDED(IInspectable_QueryInterface( current_application->outer, &IID_IApplication_WinUI, (void **)current )) && *current)
            return S_OK;
        if (SUCCEEDED(IInspectable_QueryInterface( current_application->outer, &IID_IApplication_WinUI3, (void **)current )) && *current)
            return S_OK;
    }
    *current = (IApplication *)&current_application->ms_IApplication_iface;
    IInspectable_AddRef( &current_application->ms_IApplication_iface );
    return S_OK;
}

static HRESULT WINAPI ms_statics_GetRuntimeClassName( IApplicationStatics *iface, HSTRING *class_name )
{
    return WindowsCreateString( L"Microsoft.UI.Xaml.Application", 28, class_name );
}

static const void *ms_application_statics_vtbl[] =
{
    ms_statics_QueryInterface,           /* 0: QI */
    ms_statics_AddRef,                   /* 1: AddRef */
    ms_statics_Release,                  /* 2: Release */
    statics_GetIids,                     /* 3: GetIids */
    ms_statics_GetRuntimeClassName,      /* 4: GetRuntimeClassName */
    statics_GetTrustLevel,               /* 5: GetTrustLevel */
    ms_application_statics_get_Current,  /* 6: get_Current */
    application_statics_Start,           /* 7: Start */
    application_LoadComponent,           /* 8: LoadComponent */
    application_LoadComponentWithLocation,/* 9: LoadComponent */
    application_stub_zero, application_stub_zero, application_stub_zero, application_stub_zero,
};

static struct application_factory application_factory_obj =
{
    {(const struct IActivationFactoryVtbl *)&factory_vtbl},
    {(const struct IApplicationStaticsVtbl *)application_statics_vtbl},
    {(const struct IApplicationStaticsVtbl *)ms_application_statics_vtbl},
    {(const struct IApplicationFactoryVtbl *)&application_factory_vtbl},
    {&factory_view_source_vtbl},
    1,
};

IActivationFactory *application_factory = &application_factory_obj.IActivationFactory_iface;

/* Phase D2 test hook: Application/view helper objects by kind. */
void * WINAPI uwp_test_xaml_app_helper( UINT32 kind )
{
    switch (kind)
    {
    case 0:
        return (void *)&app_view_activated_handler.iface;
    case 1:
    {
        struct view_source *source = calloc( 1, sizeof(*source) );

        if (!source) return NULL;
        source->IFrameworkViewSource_iface.lpVtbl = &view_source_vtbl;
        winrt_obj_init_flat( &source->core, &view_source_type, &source->IFrameworkViewSource_iface );
        return (void *)&source->IFrameworkViewSource_iface;
    }
    case 2:
    {
        struct framework_view *view = calloc( 1, sizeof(*view) );

        if (!view) return NULL;
        view->IFrameworkView_iface.lpVtbl = &view_vtbl;
        winrt_obj_init_flat( &view->core, &framework_view_type, &view->IFrameworkView_iface );
        return (void *)&view->IFrameworkView_iface;
    }
    default:
        return NULL;
    }
}

/* Phase A4d/D2: initialize the Application factory flat core and the fixed
 * activated-event handler core. */
void application_objects_init( void )
{
    winrt_obj_init_flat_refs( &application_factory_obj.core, &application_factory_type,
                              &application_factory_obj.IActivationFactory_iface, 1 );
    winrt_obj_init_flat_refs( &app_view_activated_handler.core, &app_view_activated_type,
                              &app_view_activated_handler.iface, 1 );
}

HRESULT xaml_create_page( void *type_name_ptr, IInspectable **out )
{
    TypeName *type = (TypeName *)type_name_ptr;
    void *provider = NULL;
    void *xaml_type = NULL;
    HRESULT hr;

    if (!out) return E_POINTER;
    *out = NULL;

    if (current_application && current_application->outer)
    {
        hr = uwp_qi_metadata_provider( current_application->outer, &provider );
        TRACE( "QI IXamlMetadataProvider on outer %p returned hr %#lx, provider %p\n",
               current_application->outer, hr, provider );
        if (SUCCEEDED(hr) && provider)
        {
            const struct abi_xaml_metadata_provider *mp = (const struct abi_xaml_metadata_provider *)provider;
            /* Slot 6: GetXamlType(TypeName, IXamlType**) */
            HRESULT (WINAPI *get_xaml_type)(void *, TypeName, void **) = mp->lpVtbl->GetXamlType;
            /* Slot 7: GetXamlTypeByFullName(HSTRING, IXamlType**) */
            HRESULT (WINAPI *get_by_name)(void *, HSTRING, void **) = mp->lpVtbl->GetXamlTypeByFullName;

            hr = E_FAIL;
            if (get_by_name && type && type->Name)
            {
                const WCHAR *raw_tn = WindowsGetStringRawBuffer( type->Name, NULL );
                const WCHAR *comma = raw_tn ? wcschr( raw_tn, ',' ) : NULL;
                HSTRING stripped = NULL;
                if (comma && comma > raw_tn)
                    WindowsCreateString( raw_tn, (UINT32)(comma - raw_tn), &stripped );
                hr = get_by_name( provider, stripped ? stripped : type->Name, &xaml_type );
                TRACE( "GetXamlTypeByFullName(%s) returned hr %#lx, xaml_type %p\n",
                       debugstr_hstring( stripped ? stripped : type->Name ), hr, xaml_type );
                if (stripped) WindowsDeleteString( stripped );
            }
            if (FAILED(hr) || !xaml_type)
            {
                if (get_xaml_type && type)
                {
                    hr = get_xaml_type( provider, *type, &xaml_type );
                    TRACE( "GetXamlType returned hr %#lx, xaml_type %p\n", hr, xaml_type );
                }
            }
            if (SUCCEEDED(hr) && xaml_type)
            {
                const struct abi_xaml_type *xt = (const struct abi_xaml_type *)xaml_type;
                void *type2 = NULL;
                void *act_obj = xaml_type;
                HRESULT (WINAPI *activate)(void *, void **) = xt->lpVtbl->ActivateInstance_UWP;
                if (SUCCEEDED( IInspectable_QueryInterface( (IInspectable *)xaml_type,
                                                            &IID_IXamlType_WinUI3_g, &type2 ) ) && type2)
                {
                    act_obj = type2;
                    activate = ((const struct abi_xaml_type *)type2)->lpVtbl->ActivateInstance_WinUI;
                }
                else if (xaml_get_app_caps()->winui3)
                {
                    activate = xt->lpVtbl->ActivateInstance_WinUI;
                }
                TRACE( "calling IXamlType::ActivateInstance (%p on %p)\n", activate, act_obj );
                if (activate)
                {
                    hr = activate( act_obj, (void **)out );
                    TRACE( "IXamlType::ActivateInstance returned hr %#lx, instance %p\n", hr, *out );
                }
                if (type2) IInspectable_Release( (IInspectable *)type2 );
                IInspectable_Release( (IInspectable *)xaml_type );
            }
            IInspectable_Release( (IInspectable *)provider );
            if (SUCCEEDED(hr) && *out) return hr;
        }
    }

    if (type && type->Name)
        return RoActivateInstance( type->Name, out );
    return E_FAIL;
}
