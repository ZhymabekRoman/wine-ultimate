/* WinRT Windows.Globalization.ApplicationLanguages implementation
 *
 * Copyright 2021 Rémi Bernon for CodeWeavers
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

#include "private.h"

WINE_DEFAULT_DEBUG_CHANNEL(locale);

/* CoreCLR's ComWrappers shader reads IInspectable::GetIids output as an array
 * of ComInterfaceEntry pairs (vtable-first layout: struct { void** Vtable;
 * Guid* IID; }). */
struct com_interface_entry
{
    void **vtable;
    IID   *iid;
};

/* Defined further below; referenced by the cached GetIids pair array. */
static const struct IActivationFactoryVtbl application_languages_activation_factory_vtbl;
static const struct IApplicationLanguagesStaticsVtbl application_languages_statics_vtbl;
static const struct IApplicationLanguagesVtbl application_languages_instance_vtbl;

/* Defined further below; CoreRT Mda projection answered on the factory QI. */
static const void *const lang_projection_vtbl[];

/* Defined further below; table-driven core type for the ActivateInstance face. */
static const struct winrt_type application_languages_instance_type;

/* The instance face has no IDL entry in classes.idl; declare it locally. */
#define IApplicationLanguages_QueryInterface(self,riid,ppv) (self)->lpVtbl->QueryInterface(self,riid,ppv)
#define IApplicationLanguages_AddRef(self) (self)->lpVtbl->AddRef(self)
#define IApplicationLanguages_Release(self) (self)->lpVtbl->Release(self)

typedef struct IApplicationLanguages IApplicationLanguages;
typedef struct IApplicationLanguagesVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IApplicationLanguages *This, REFIID riid, void **ppvObject);
    ULONG (STDMETHODCALLTYPE *AddRef)(IApplicationLanguages *This);
    ULONG (STDMETHODCALLTYPE *Release)(IApplicationLanguages *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IApplicationLanguages *This, ULONG *iid_count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IApplicationLanguages *This, HSTRING *class_name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IApplicationLanguages *This, TrustLevel *trust_level);
    HRESULT (STDMETHODCALLTYPE *get_ManagedLanguages)(IApplicationLanguages *This, IVectorView_HSTRING **value);
    HRESULT (STDMETHODCALLTYPE *get_LayoutLanguages)(IApplicationLanguages *This, IVectorView_HSTRING **value);
    HRESULT (STDMETHODCALLTYPE *get_StandardLanguages)(IApplicationLanguages *This, IVectorView_HSTRING **value);
    HRESULT (STDMETHODCALLTYPE *add_LanguageProfileChanged)(IApplicationLanguages *This, IUnknown *handler,
                                                           EventRegistrationToken *cookie);
    HRESULT (STDMETHODCALLTYPE *remove_LanguageProfileChanged)(IApplicationLanguages *This, EventRegistrationToken cookie);
} IApplicationLanguagesVtbl;

struct IApplicationLanguages
{
    const struct IApplicationLanguagesVtbl *lpVtbl;
};

struct application_languages
{
    IActivationFactory IActivationFactory_iface;
    IApplicationLanguagesStatics IApplicationLanguagesStatics_iface;
    const void *projection_iface; /* {11d3b13a} Mda projection slot, see lang_projection_vtbl */
    struct winrt_obj core;
    struct com_interface_entry *iids_cache; /* stable GetIids pair array, see factory_GetIids */
    ULONG iids_count;
    struct com_interface_entry *proj_iids; /* cached projection GetIids pair array */
    IVectorView_HSTRING *projection_view; /* cached Languages view (COM iface) */
};

static inline struct application_languages *impl_application_languages_from_IActivationFactory(IActivationFactory *iface)
{
    return CONTAINING_RECORD(iface, struct application_languages, IActivationFactory_iface);
}

static inline struct application_languages *statics_impl( IApplicationLanguagesStatics *iface )
{
    return CONTAINING_RECORD( iface, struct application_languages, IApplicationLanguagesStatics_iface );
}

static HRESULT STDMETHODCALLTYPE application_languages_statics_get_Languages(
        IApplicationLanguagesStatics *iface, IVectorView_HSTRING **value );
static HRESULT STDMETHODCALLTYPE application_languages_statics_GetTrustLevel(
        IApplicationLanguagesStatics *iface, TrustLevel *trust_level );

/* Cached Languages collection; the projection and statics faces serve it as the
 * app's IVectorView<HSTRING> projection.  hstring_vector_create hands out the
 * Mda face array, so map back to the COM interface for the C call sites. */
static IVectorView_HSTRING *projection_view( struct application_languages *impl )
{
    (void)application_languages_statics_GetTrustLevel; /* slot 5 serves projected get_Size */
    if (!impl->projection_view)
    {
        IApplicationLanguagesStatics *statics = &impl->IApplicationLanguagesStatics_iface;
        application_languages_statics_get_Languages( statics, &impl->projection_view );
    }
    return impl->projection_view;
}

static HRESULT STDMETHODCALLTYPE application_languages_activation_factory_QueryInterface(
        IActivationFactory *iface, REFIID iid, void **out)
{
    struct application_languages *languages = impl_application_languages_from_IActivationFactory(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (IsEqualGUID(iid, &IID_IIterable_HSTRING))
    {
        /* The Languages collection is reached by QI'ing for the IIterable
         * pinterface; answer with the projected iterable face. */
        IVectorView_HSTRING *view = projection_view( languages );
        if (!view) return E_OUTOFMEMORY;
        return IVectorView_HSTRING_QueryInterface( hstring_vector_com_iface( view ), iid, out );
    }

    return winrt_obj_qi( &languages->core, iface, iid, out );
}

static ULONG STDMETHODCALLTYPE application_languages_activation_factory_AddRef(IActivationFactory *iface)
{
    struct application_languages *languages = impl_application_languages_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_addref(&languages->core);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG STDMETHODCALLTYPE application_languages_activation_factory_Release(IActivationFactory *iface)
{
    struct application_languages *languages = impl_application_languages_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_release(&languages->core);
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT STDMETHODCALLTYPE application_languages_activation_factory_GetIids(
        IActivationFactory *iface, ULONG *iid_count, IID **iids)
{
    /* CoreCLR's ComWrappers shader reads the output as a ComInterfaceEntry
     * pair array; E_NOTIMPL makes it fall back to a single-entry IInspectable
     * vtable and the IApplicationLanguagesStatics (get_Current) RCW decodes
     * its slots off the wrong ComVirtualMethodData. One stable pair array per
     * singleton: {factory vtbl, IActivationFactory} + {statics vtbl,
     * IApplicationLanguagesStatics}. */
    struct application_languages *impl = impl_application_languages_from_IActivationFactory(iface);
    TRACE("iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids);

    if (iid_count) *iid_count = 4; /* filled on the (NULL, NULL) probe itself */
    if (!impl->iids_cache)
    {
        struct com_interface_entry entries[] =
        {
            { (void **)&application_languages_activation_factory_vtbl, (IID *)&IID_IActivationFactory },
            { (void **)&application_languages_statics_vtbl, (IID *)&IID_IApplicationLanguagesStatics },
            { (void **)lang_projection_vtbl, (IID *)&IID_IReferenceTrackerTarget_glob },
            { (void **)&application_languages_statics_vtbl, (IID *)&IID_IReferenceTracker_glob },
        };
        struct com_interface_entry *array = CoTaskMemAlloc(sizeof(entries));
        if (!array) return E_OUTOFMEMORY;
        memcpy(array, entries, sizeof(entries));
        impl->iids_cache = array;
        impl->iids_count = ARRAY_SIZE(entries);
    }

    if (iid_count) *iid_count = impl->iids_count;
    if (iids) *iids = (IID *)impl->iids_cache;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE application_languages_activation_factory_GetRuntimeClassName(
        IActivationFactory *iface, HSTRING *class_name)
{
    FIXME("iface %p, class_name %p stub!\n", iface, class_name);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE application_languages_activation_factory_GetTrustLevel(
        IActivationFactory *iface, TrustLevel *trust_level)
{
    FIXME("iface %p, trust_level %p stub!\n", iface, trust_level);
    return E_NOTIMPL;
}

struct language_profile_changed_entry
{
    EventRegistrationToken token;
    IUnknown *handler;
};

struct application_languages_instance
{
    IApplicationLanguages IApplicationLanguages_iface;
    struct winrt_obj core;
    ULONG64 next_token;
    struct language_profile_changed_entry entries[16];
};

static HRESULT STDMETHODCALLTYPE application_languages_activation_factory_ActivateInstance(
        IActivationFactory *iface, IInspectable **instance)
{
    struct application_languages_instance *impl;

    TRACE("iface %p, instance %p.\n", iface, instance);

    if (!(impl = LocalAlloc(LPTR, sizeof(*impl)))) return E_OUTOFMEMORY;
    impl->IApplicationLanguages_iface.lpVtbl = &application_languages_instance_vtbl;
    winrt_obj_init(&impl->core, &application_languages_instance_type);
    impl->next_token = 1;
    *instance = (IInspectable *)&impl->IApplicationLanguages_iface;
    return S_OK;
}

static const struct IActivationFactoryVtbl application_languages_activation_factory_vtbl =
{
    /* IUnknown methods */
    application_languages_activation_factory_QueryInterface,
    application_languages_activation_factory_AddRef,
    application_languages_activation_factory_Release,
    /* IInspectable methods */
    application_languages_activation_factory_GetIids,
    application_languages_activation_factory_GetRuntimeClassName,
    application_languages_activation_factory_GetTrustLevel,
    /* IActivationFactory methods */
    application_languages_activation_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE(application_languages_statics, IApplicationLanguagesStatics, struct application_languages, IActivationFactory_iface)

/*
 * The app consumes the IApplicationLanguagesStatics face as the projected
 * IVectorView<HSTRING> of the Languages collection: slots 5-6 are indexed as
 * get_Size and GetAt.  The PrimaryLanguageOverride slots keep the IDL
 * signatures; the app's statics path for them is unchanged.
 */

static HRESULT STDMETHODCALLTYPE application_languages_statics_get_Size(
        IApplicationLanguagesStatics *iface, HSTRING *value)
{
    IVectorView_HSTRING *view = projection_view( statics_impl( iface ) );
    return view ? IVectorView_HSTRING_get_Size( view, (UINT32 *)value ) : E_OUTOFMEMORY;
}

static HRESULT STDMETHODCALLTYPE application_languages_statics_get_PrimaryLanguageOverride(
        IApplicationLanguagesStatics *iface, HSTRING *value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    if (!value) return E_POINTER;
    return WindowsCreateString(L"", 0, value);
}

static HRESULT STDMETHODCALLTYPE application_languages_statics_put_PrimaryLanguageOverride(
        IApplicationLanguagesStatics *iface, HSTRING value)
{
    TRACE("iface %p, value %s.\n", iface, wine_dbgstr_hstring(value));
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE application_languages_statics_get_Languages(
        IApplicationLanguagesStatics *iface, IVectorView_HSTRING **value)
{
    struct application_languages *impl_statics = statics_impl( iface );
    WCHAR locale[LOCALE_NAME_MAX_LENGTH];
    HSTRING hstring;
    HRESULT hr;

    TRACE("iface %p, out %p.\n", iface, value);

    if (!value) return E_POINTER;

    /* One cached view per singleton: the app caches the returned face and uses
     * it across calls, so a fresh collection per call leaves dangling faces. */
    if (impl_statics->projection_view)
    {
        IVectorView_HSTRING *view = impl_statics->projection_view;
        IUnknown_AddRef( view );
        *value = view;
        TRACE( "serving cached view %p.\n", view );
        return S_OK;
    }

    if (!GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) || !locale[0])
        wcscpy(locale, L"en-US");

    if (FAILED(hr = WindowsCreateString(locale, wcslen(locale), &hstring)))
        return hr;

    hr = hstring_vector_create(&hstring, 1, value);
    if (SUCCEEDED(hr))
    {
        /* Pin the cached view: it is handed to the app repeatedly, and app-side
         * Releases must not retire it. */
        IUnknown_AddRef( *value );
        impl_statics->projection_view = *value;
    }
    TRACE("returning locale %s, hr %#lx, view %p.\n", wine_dbgstr_w(locale), hr, *value);
    return hr;
}

static HRESULT STDMETHODCALLTYPE application_languages_statics_get_ManifestLanguages(
        IApplicationLanguagesStatics *iface, IVectorView_HSTRING **value)
{
    return application_languages_statics_get_Languages( iface, value );
}

static const struct IApplicationLanguagesStaticsVtbl application_languages_statics_vtbl =
{
    /* IUnknown methods */
    application_languages_statics_QueryInterface,
    application_languages_statics_AddRef,
    application_languages_statics_Release,
    /* IInspectable methods */
    application_languages_statics_GetIids,
    application_languages_statics_GetRuntimeClassName,
    /* Slots 5-6: projected IVectorView<HSTRING> get_Size / GetAt (the app's
     * Languages consumer indexes them as such). */
    (HRESULT (STDMETHODCALLTYPE *)(IApplicationLanguagesStatics *, TrustLevel *))application_languages_statics_get_Size,
    application_languages_statics_get_PrimaryLanguageOverride,
    application_languages_statics_put_PrimaryLanguageOverride,
    application_languages_statics_get_Languages,
    application_languages_statics_get_ManifestLanguages
};

/*
 *
 * {11d3b13a} CoreRT Mda projection of the Languages collection, served on the
 * activation factory QI.  The app calls face entries directly (entry k =
 * [face + 8*k]) in the projected IVectorView<HSTRING> order GetAt, get_Size,
 * IndexOf, GetMany, with IUnknown (3) and IReferenceTracker Enable/GetCounts
 * (2) leading.  The projection lives at its own slot inside the factory
 * singleton, so every slot resolves back to the same struct.
 *
 */

static inline struct application_languages *application_languages_from_projection( void *iface )
{
    return CONTAINING_RECORD( iface, struct application_languages, projection_iface );
}

/* Slots recover the projection object from rdx (the RCW), but the app hands its
 * own CoreRT object in rdx for some entries (e.g. the string-equality IndexOf
 * probe, rdx = a small managed heap pointer).  When rdx is not a readable impl,
 * recover from `this` instead: the callee's rcx is the face slot address, and
 * entry k of the face lives at projection_iface + 8*k inside the struct. */
static inline struct application_languages *lang_projection_owner( void *this, UINT slot,
                                                                   struct application_languages *impl )
{
    if (impl && !IsBadReadPtr( impl, sizeof(void *) )) return impl;
    return application_languages_from_projection( (char *)this - slot * sizeof(void *) );
}

/* Shared sentinel probe: projected-method out slots can hold -1 / 0xC sentinels,
 * so only write through a plausible pointer.  Reused by every projection slot. */
static inline void mda_write( void *dst, UINT64 v )
{
    if (dst && (UINT_PTR)dst > 0x10000 && (UINT_PTR)dst != ~(UINT_PTR)0) *(UINT64 *)dst = v;
}

/*
 * The projection face is a method-first CoreRT Mda face (not a COM lpVtbl).  The
 * app's RCW consumer glue (SharedLibrary.dll+0x860a27) reads face slot 1
 * (`mov (%rcx),%rax; mov 0x8(%rax),%rdx; call %rdx`) and invokes it with the
 * CoreCLR ComWrappers ABI: rcx=this (the face array base, never deref'd),
 * rdx=RCW (self), r8=arg, r9=&result.  So every slot recovers the object from
 * rdx (its 2nd param), and the projected IVectorView<HSTRING> method order is
 * GetAt(string), get_Size, IndexOf, GetMany — putting the string-marshalling
 * GetAt at slot 1, with IUnknown trailing.  This method-first shape is reusable
 * for any projected face the app marshals: slot 0 Entry, methods 1..N, IUnknown.
 */

static HRESULT WINAPI lang_projection_Entry( void *this, struct application_languages *impl,
                                             UINT32 arg, IVectorView_HSTRING **out )
{
    IVectorView_HSTRING *view;
    (void)arg;
    impl = lang_projection_owner( this, 0, impl );
    view = projection_view( impl );
    mda_write( out, (UINT64)(UINT_PTR)view );
    return view ? S_OK : E_OUTOFMEMORY;
}

static HRESULT WINAPI lang_projection_QueryInterface( void *this, struct application_languages *impl,
                                                      REFIID iid, void **out )
{
    IVectorView_HSTRING *view;
    impl = lang_projection_owner( this, 9, impl );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ))
    {
        IUnknown_AddRef( &impl->IActivationFactory_iface );
        *out = &impl->projection_iface;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IReferenceTracker_glob ) ||
        IsEqualGUID( iid, &IID_IReferenceTrackerTarget_glob ))
    {
        UINT32 count = 0;
        view = projection_view( impl );
        if (view) IVectorView_HSTRING_get_Size( view, &count );
        return RoapiGetTrackerFace( impl, GLOB_PROPERTY_TYPE_INDICATIVE_UNKNOWN, count, out );
    }
    view = projection_view( impl );
    if (view)
    {
        return IVectorView_HSTRING_QueryInterface( hstring_vector_com_iface( view ), iid, out );
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI lang_projection_AddRef( void *this, struct application_languages *impl )
{
    impl = lang_projection_owner( this, 10, impl );
    return IUnknown_AddRef( &impl->IActivationFactory_iface );
}

static ULONG WINAPI lang_projection_Release( void *this, struct application_languages *impl )
{
    impl = lang_projection_owner( this, 11, impl );
    return IUnknown_Release( &impl->IActivationFactory_iface );
}

static HRESULT WINAPI lang_projection_Enable( void *this, struct application_languages *impl )
{
    (void)lang_projection_owner( this, 5, impl );
    return S_OK;
}

static HRESULT WINAPI lang_projection_GetCounts( void *this, struct application_languages *impl,
                                                 ULONG *external, ULONG *weak )
{
    (void)lang_projection_owner( this, 6, impl );
    if (external) *external = 1;
    if (weak) *weak = 0;
    return S_OK;
}

static HRESULT WINAPI lang_projection_GetAt( void *this, struct application_languages *impl,
                                             UINT32 index, HSTRING *value )
{
    IVectorView_HSTRING *view;
    HSTRING str = NULL;
    HRESULT hr;
    impl = lang_projection_owner( this, 1, impl );
    view = projection_view( impl );
    if (!view) return E_OUTOFMEMORY;
    if (FAILED( hr = IVectorView_HSTRING_GetAt( view, index, &str ))) return hr;
    /* Entry hands back the plain HSTRING; the framework's string factory
     * consumes it as a {length, buffer} header, so marshalling stays generic. */
    mda_write( value, (UINT64)(UINT_PTR)str );
    return S_OK;
}

static HRESULT WINAPI lang_projection_get_Size( void *this, struct application_languages *impl, UINT32 *value )
{
    IVectorView_HSTRING *view;
    impl = lang_projection_owner( this, 2, impl );
    view = projection_view( impl );
    return view ? IVectorView_HSTRING_get_Size( view, value ) : E_OUTOFMEMORY;
}

static HRESULT WINAPI lang_projection_IndexOf( void *this, struct application_languages *impl,
                                               HSTRING element, UINT32 *index, boolean *found )
{
    IVectorView_HSTRING *view;
    HSTRING probe;
    HRESULT hr;
    impl = lang_projection_owner( this, 3, impl );
    view = projection_view( impl );
    if (!view) return E_OUTOFMEMORY;
    probe = hstring_rcw_unwrap( element );
    /* The app hands the element back as a projected-string RCW; unwrap it
     * before the ordinal compare so it reads as a {length, buffer} header. */
    hr = IVectorView_HSTRING_IndexOf( view, probe, index, found );
    return hr;
}

static HRESULT WINAPI lang_projection_GetMany( void *this, struct application_languages *impl,
                                               UINT32 start, UINT32 size, HSTRING *items, UINT *count )
{
    IVectorView_HSTRING *view;
    impl = lang_projection_owner( this, 4, impl );
    view = projection_view( impl );
    return view ? IVectorView_HSTRING_GetMany( view, start, size, items, count ) : E_OUTOFMEMORY;
}

/* The app's static-getter glue consumes the collection pointer from RAX (full
 * 64-bit); the out slot is filled when it holds a plausible address. */
static UINT64 WINAPI lang_projection_get_Languages( void *this, struct application_languages *impl )
{
    IVectorView_HSTRING *view;
    impl = lang_projection_owner( this, 7, impl );
    view = projection_view( impl );
    return (UINT64)(UINT_PTR)view;
}

static UINT64 WINAPI lang_projection_get_Manifest( void *this, struct application_languages *impl )
{
    return lang_projection_get_Languages( this, impl );
}

/* Method-first Mda face: Entry(0), projected methods (1..4), IReferenceTracker
 * (Enable/GetCounts), IUnknown trailing (QI/AddRef/Release).  Slot 1 = GetAt
 * (string marshalling) is the site the app's consumer indexes at +8. */
static const void *const lang_projection_vtbl[] =
{
    lang_projection_Entry,
    lang_projection_GetAt,
    lang_projection_get_Size,
    lang_projection_IndexOf,
    lang_projection_GetMany,
    lang_projection_Enable,
    lang_projection_GetCounts,
    lang_projection_get_Languages,
    lang_projection_get_Manifest,
    lang_projection_QueryInterface,
    lang_projection_AddRef,
    lang_projection_Release,
};

/*
 *
 * IApplicationLanguages (instance face, served by ActivateInstance)
 *
 */

static const GUID IID_IApplicationLanguages_glob =
    { 0x94ea2b94, 0xe9cc, 0x49e0, { 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90 } };

static void WINAPI application_languages_instance_destroy( struct winrt_obj *obj )
{
    struct application_languages_instance *impl =
        CONTAINING_RECORD( obj, struct application_languages_instance, core );
    unsigned int i;

    for (i = 0; i < ARRAYSIZE(impl->entries); i++)
        if (impl->entries[i].handler) IUnknown_Release(impl->entries[i].handler);
    LocalFree(impl);
}

static const struct winrt_face_entry application_languages_instance_faces[] =
{
    { &IID_IApplicationLanguages_glob, NULL },   /* primary face: the arriving iface itself */
};

static const struct winrt_type application_languages_instance_type =
{
    "Windows.Globalization.ApplicationLanguages",
    application_languages_instance_faces,
    ARRAY_SIZE( application_languages_instance_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    application_languages_instance_destroy,
};

static inline struct application_languages_instance *application_languages_instance_from_IApplicationLanguages(
        IApplicationLanguages *iface)
{
    return CONTAINING_RECORD(iface, struct application_languages_instance, IApplicationLanguages_iface);
}

static HRESULT WINAPI application_languages_instance_QueryInterface(
        IApplicationLanguages *iface, REFIID iid, void **out)
{
    struct application_languages_instance *impl = application_languages_instance_from_IApplicationLanguages(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI application_languages_instance_AddRef(IApplicationLanguages *iface)
{
    struct application_languages_instance *impl = application_languages_instance_from_IApplicationLanguages(iface);
    return winrt_obj_addref(&impl->core);
}

static ULONG WINAPI application_languages_instance_Release(IApplicationLanguages *iface)
{
    struct application_languages_instance *impl = application_languages_instance_from_IApplicationLanguages(iface);
    return winrt_obj_release(&impl->core);
}

static HRESULT WINAPI application_languages_instance_GetIids(
        IApplicationLanguages *iface, ULONG *iid_count, IID **iids)
{
    return winrt_obj_get_iids( &application_languages_instance_type, iid_count, iids );
}

static HRESULT WINAPI application_languages_instance_GetRuntimeClassName(
        IApplicationLanguages *iface, HSTRING *class_name)
{
    return WindowsCreateString(L"Windows.Globalization.ApplicationLanguages",
                               ARRAYSIZE(L"Windows.Globalization.ApplicationLanguages") - 1, class_name);
}

static HRESULT WINAPI application_languages_instance_GetTrustLevel(
        IApplicationLanguages *iface, TrustLevel *trust_level)
{
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT application_languages_instance_get_languages(IApplicationLanguages *iface, IVectorView_HSTRING **value)
{
    WCHAR locale[LOCALE_NAME_MAX_LENGTH];
    HSTRING hstring;
    HRESULT hr;

    if (!value) return E_POINTER;
    if (!GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) || !locale[0])
        wcscpy(locale, L"en-US");
    if (FAILED(hr = WindowsCreateString(locale, wcslen(locale), &hstring)))
        return hr;
    return hstring_vector_create(&hstring, 1, value);
}

static HRESULT WINAPI application_languages_instance_get_ManagedLanguages(
        IApplicationLanguages *iface, IVectorView_HSTRING **value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return application_languages_instance_get_languages(iface, value);
}

static HRESULT WINAPI application_languages_instance_get_LayoutLanguages(
        IApplicationLanguages *iface, IVectorView_HSTRING **value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return application_languages_instance_get_languages(iface, value);
}

static HRESULT WINAPI application_languages_instance_get_StandardLanguages(
        IApplicationLanguages *iface, IVectorView_HSTRING **value)
{
    TRACE("iface %p, value %p.\n", iface, value);
    return application_languages_instance_get_languages(iface, value);
}

static HRESULT WINAPI application_languages_instance_add_LanguageProfileChanged(
        IApplicationLanguages *iface, IUnknown *handler, EventRegistrationToken *cookie)
{
    struct application_languages_instance *impl = application_languages_instance_from_IApplicationLanguages(iface);
    unsigned int i;

    TRACE("iface %p, handler %p, cookie %p.\n", iface, handler, cookie);

    if (!cookie) return E_POINTER;
    for (i = 0; i < ARRAYSIZE(impl->entries); i++)
    {
        if (!impl->entries[i].handler)
        {
            impl->entries[i].handler = handler;
            if (handler) IUnknown_AddRef(handler);
            cookie->value = impl->next_token++;
            impl->entries[i].token.value = cookie->value;
            return S_OK;
        }
    }
    return E_OUTOFMEMORY;
}

static HRESULT WINAPI application_languages_instance_remove_LanguageProfileChanged(
        IApplicationLanguages *iface, EventRegistrationToken cookie)
{
    struct application_languages_instance *impl = application_languages_instance_from_IApplicationLanguages(iface);
    unsigned int i;

    TRACE("iface %p, cookie %s.\n", iface, wine_dbgstr_longlong(cookie.value));

    for (i = 0; i < ARRAYSIZE(impl->entries); i++)
    {
        if (impl->entries[i].handler && impl->entries[i].token.value == cookie.value)
        {
            IUnknown_Release(impl->entries[i].handler);
            impl->entries[i].handler = NULL;
            break;
        }
    }
    return S_OK;
}

static const struct IApplicationLanguagesVtbl application_languages_instance_vtbl =
{
    /* IUnknown methods */
    application_languages_instance_QueryInterface,
    application_languages_instance_AddRef,
    application_languages_instance_Release,
    /* IInspectable methods */
    application_languages_instance_GetIids,
    application_languages_instance_GetRuntimeClassName,
    application_languages_instance_GetTrustLevel,
    /* IApplicationLanguages methods */
    application_languages_instance_get_ManagedLanguages,
    application_languages_instance_get_LayoutLanguages,
    application_languages_instance_get_StandardLanguages,
    application_languages_instance_add_LanguageProfileChanged,
    application_languages_instance_remove_LanguageProfileChanged
};

static struct application_languages application_languages =
{
    {&application_languages_activation_factory_vtbl},
    {&application_languages_statics_vtbl},
    lang_projection_vtbl,
};

/* Table-driven IID dispatch (wine/winrt_object.h).  The custom tracker arm
 * is a face-table entry: both glob tracker GUIDs alias IID_IReferenceTracker_wine
 * and resolve to the CoreRT projection slot, never combase's shared face.  The
 * lazy IIterable_HSTRING projection arm stays in the QI wrapper (it creates
 * the cached Languages view on demand). */
static const struct winrt_face_entry application_languages_faces[] =
{
    { &IID_IActivationFactory, &application_languages.IActivationFactory_iface },
    { &IID_IApplicationLanguagesStatics, &application_languages.IApplicationLanguagesStatics_iface },
    { &IID_IReferenceTracker_wine, &application_languages.projection_iface },
};

static const struct winrt_type application_languages_type =
{
    "Windows.Globalization.ApplicationLanguages",
    application_languages_faces,
    ARRAY_SIZE( application_languages_faces ),
    WINRT_FLAG_AGILE,
    NULL,   /* activate */
    NULL,   /* destroy: static singleton */
};

void application_languages_object_init(void)
{
    winrt_obj_init( &application_languages.core, &application_languages_type );
}

IActivationFactory *application_languages_factory = &application_languages.IActivationFactory_iface;
