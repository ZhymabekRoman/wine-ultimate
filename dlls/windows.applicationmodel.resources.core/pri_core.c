/*
 * PRI core helpers, collection views, and reference tracker support for
 * Windows.ApplicationModel.Resources.Core
 *
 * Copyright (C) 2026 Wine Developers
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

#include "resources_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(resources);

/*
 * HSTRING virtualization: Windows' winrtstring handles carry a type tag in the
 * low 3 bits (payload 8-byte aligned, tags occupy the free low bits); plain
 * WindowsCreateString handles have low bits 0. .NET Native / CoreRT passes
 * managed GC strings straight through as HSTRING arguments (the app's AOT code
 * does exactly this for IMapView<,>::Get keys: p49 trace "mv_Get Lookup
 * (null)" x5 -> ELEMENT_NOT_FOUND -> failfast c0000602):
 *   0 = heap handle (this tree's combase hstring_private)
 *   1 = atom-table string: we own no atom table to resolve against; report,
 *       never fabricate a buffer
 *   2 = inline buffer {UINT32 cch; WCHAR chars[cch+1]} at (handle & ~7)
 *   7 = managed string object at (handle & ~7). x64 GC String ABI:
 *       MethodTable*@+0x00, int32 cch@+0x08, chars inline right after the
 *       length field -- coreclr puts m_firstChar at +0x0C, the RTString
 *       layout note at +0x10. Probe both and adopt the offset whose
 *       chars[cch] NUL-terminates: offsets proven at runtime, not assumed.
 * TRUE on decode (buf filled, len optional); atom/undecodable is FALSE and
 * the caller must NOT fabricate (no match).
 */
BOOL hstring_decode( HSTRING h, const WCHAR **buf, UINT32 *len )
{
    static const WCHAR empty_str[1];
    static const WORD char7_offsets[] = { 0x0C, 0x10 };
    UINT_PTR v = (UINT_PTR)h;
    UINT32 tag = (UINT32)(v & 7), cch, i;
    const BYTE *addr = (const BYTE *)(v & ~(UINT_PTR)7);

    if (len) *len = 0;
    *buf = NULL;

    if (!h)
    {
        *buf = empty_str; /* WindowsGetStringRawBuffer(NULL) semantics */
        return TRUE;
    }
    if (!tag)
    {
        UINT32 flags = 0;
        __TRY
        {
            flags = *(const UINT32 *)addr;
        }
        __EXCEPT_ALL
        {
            return FALSE;
        }
        __ENDTRY;
        if (flags != 0 && flags != 1 /* HSTRING_REFERENCE_FLAG */)
            return FALSE;
        *buf = WindowsGetStringRawBuffer( h, len );
        return TRUE;
    }
    if (tag == 2)
    {
        cch = *(const UINT32 *)addr;
        if (cch < 0x10000)  /* cch 0 (the short-key virtualized empty string) is
                             * decodable too: the NUL probe at c[cch] proves it */
        {
            const WCHAR *c = (const WCHAR *)(addr + 4);
            if (!c[cch])
            {
                TRACE( "hstring %p decoded: tag 2, len %u\n", h, cch );
                *buf = c;
                if (len) *len = cch;
                return TRUE;
            }
        }
        TRACE( "hstring %p: tag 2 undecodable\n", h );
        return FALSE;
    }
    if (tag == 7)
    {
        cch = *(const UINT32 *)(addr + 8);
        if (cch < 0x10000)  /* cch 0 decodable (see the tag 2 note) */
        {
            for (i = 0; i < ARRAYSIZE( char7_offsets ); i++)
            {
                const WCHAR *c = (const WCHAR *)(addr + char7_offsets[i]);
                if (!c[cch])
                {
                    TRACE( "hstring %p decoded: tag 7, len %u, chars@+0x%02x\n", h, cch, char7_offsets[i] );
                    *buf = c;
                    if (len) *len = cch;
                    return TRUE;
                }
            }
        }
        TRACE( "hstring %p: tag 7 undecodable\n", h );
        return FALSE;
    }
    if (tag == 1) FIXME( "atom hstring %p: no atom table to resolve against\n", h );
    else TRACE( "hstring %p: unknown tag %u\n", h, tag );
    return FALSE;
}

/* ------------------------------------------------------------------ */
/* pri state                                                           */
/* ------------------------------------------------------------------ */

pri_index *the_index;
static volatile LONG pri_init_done;

void init_pri(void)
{
    WCHAR path[4096];
    DWORD len;

    if (InterlockedCompareExchange(&pri_init_done, 1, 0)) return;

    len = GetEnvironmentVariableW( L"WINE_MRT_PRI_PATH", path, ARRAYSIZE( path ));
    if (len && len < ARRAYSIZE( path ) && (the_index = pri_load( path ))) return;

    GetModuleFileNameW( NULL, path, ARRAYSIZE( path ));
    {
        WCHAR *slash = wcsrchr( path, '\\' );
        if (slash) lstrcpyW( slash + 1, L"resources.pri" );
        if ((the_index = pri_load( path ))) return;
    }
    GetModuleFileNameW( GetModuleHandleW( L"windows.applicationmodel.resources.core.dll" ), path, ARRAYSIZE( path ));
    {
        WCHAR *slash = wcsrchr( path, '\\' );
        if (slash) lstrcpyW( slash + 1, L"resources.pri" );
        if ((the_index = pri_load( path ))) return;
    }
    lstrcpyW( path, L"resources.pri" );
    if ((the_index = pri_load( path ))) return;

    TRACE( "no resources.pri found, name-as-value stub tier only\n" );
}

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

WCHAR *lstrdupW( const WCHAR *str )
{
    SIZE_T bytes = (lstrlenW( str ) + 1) * sizeof(*str);
    WCHAR *out = HeapAlloc( GetProcessHeap(), 0, bytes );
    if (out) memcpy( out, str, bytes );
    return out;
}

HRESULT simple_get_iids( void *iface, ULONG *count, IID **iids )
{
    /* mrt100_app probes GetIids with NULL out-params; writing through them
     * raises an access violation that feeds .NET Native's catch/rethrow
     * loop (measured: stack overflow right after the 2nd activation) */
    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;
    return S_OK;
}

/* Windows publishes the class's interface set from IInspectable::GetIids and
 * allocates the array with CoTaskMemAlloc so the caller releases it with
 * CoTaskMemFree.  ole32's CoTaskMem* are process-heap wrappers, so the array
 * is allocated from the process heap directly: taking an ole32 import in a
 * module that combase activates is a load-order hazard. */
HRESULT fill_iids( const IID *const *table, ULONG count, ULONG *out_count, IID **out_iids )
{
    IID *array;
    ULONG i;

    if (!out_count || !out_iids) return E_POINTER;
    *out_count = 0;
    *out_iids = NULL;
    if (!(array = HeapAlloc( GetProcessHeap(), 0, count * sizeof(*array) ))) return E_OUTOFMEMORY;
    for (i = 0; i < count; i++) array[i] = *table[i];
    *out_count = count;
    *out_iids = array;
    return S_OK;
}

HRESULT WINAPI get_trust_base( void *iface, INT32 *trust )
{
    TRACE( "get_trust_base enter\n" );

    if (!trust) return E_POINTER;
    *trust = 0; /* BaseTrust */
    return S_OK;
}

HRESULT className( const WCHAR *name, HSTRING *out )
{
    return WindowsCreateString( name, (UINT32)lstrlenW( name ), out );
}

/*
 * Fill the class's published interface set from the parameterized instance
 * IIDs (the same RoGetParameterizedTypeInstanceIID computation the QIs use).
 * .NET Native's RCW builds the supported-interface set from
 * IInspectable::GetIids before binding an adapter: an empty list makes the
 * projection treat the object as untyped (sr18/sr19: the resource loader's
 * Languages enumeration cast fails, its catch/retry loop re-enters
 * get_Languages ~90x, each pass patching thunks = 280 first-chance AVs),
 * so the list must name the real interfaces.  The ROPARAMIIDHANDLE is
 * leaked: GetIids runs a handful of times per process (combase's own
 * param_iid_eq discards it the same way, roapi tests).
 */
HRESULT fill_param_iids( ULONG *out_count, IID **out_iids, ULONG n, ... )
{
    static const WCHAR *str = ELEM_STRING;
    IID store[8];
    const IID *table[8];
    va_list ap;
    ULONG k;

    if (!out_count || !out_iids) return E_POINTER;
    if (n > ARRAYSIZE( store )) return E_INVALIDARG;
    va_start( ap, n );
    for (k = 0; k < n; k++)
    {
        const WCHAR *elems[4];
        UINT32 argc, i;
        ROPARAMIIDHANDLE h;

        table[k] = &store[k];
        argc = (UINT32)va_arg( ap, int );
        for (i = 0; i < argc; i++) elems[i] = va_arg( ap, const WCHAR * );
        if (i < ARRAYSIZE( elems )) elems[i] = str;
        store[k] = IID_NULL;
        if (FAILED( RoGetParameterizedTypeInstanceIID( argc, elems, NULL, &store[k], &h ) ))
        {
            va_end( ap );
            *out_count = 0;
            *out_iids = NULL;
            return S_OK;  /* metadata gap: answer the empty set, never fail the caller */
        }
    }
    va_end( ap );
    return fill_iids( table, n, out_count, out_iids );
}

/* Static class interface set + one parameterized contract (E8).  mrt100_app's
 * RCW seeding freezes the wrapped face's IInspectable::GetIids list into the
 * wrapper's m_cachedInterfaces, and RhTypeCast_CheckCastInterface consults
 * that frozen list before falling back to QI (the fallback never fires for
 * the GetForViewIndependentUse chain: m_baseIUnknown is (Free, NULL)).  The
 * class's published set must therefore name IIterable<IKeyValuePair<string,
 * string>> -- the Dictionary<string,string> enumerable contract the app
 * castclass's the chain's ComObject to -- so the cast resolves at seeding. */
HRESULT fill_iids_plus_param( const IID *const *table, ULONG count,
                              ULONG *out_count, IID **out_iids, UINT32 argc, ... )
{
    const WCHAR *elems[4];
    IID param;
    ROPARAMIIDHANDLE h;
    va_list ap;
    UINT32 i;

    if (!out_count || !out_iids) return E_POINTER;
    if (argc > ARRAYSIZE( elems )) return E_INVALIDARG;
    va_start( ap, argc );
    for (i = 0; i < argc; i++) elems[i] = va_arg( ap, const WCHAR * );
    va_end( ap );
    if (FAILED( RoGetParameterizedTypeInstanceIID( argc, elems, NULL, &param, &h ) ))
        return fill_iids( table, count, out_count, out_iids );  /* metadata gap: static set only */
    {
        IID *array;
        ULONG k;

        if (!(array = HeapAlloc( GetProcessHeap(), 0, (count + 1) * sizeof(*array) ))) return E_OUTOFMEMORY;
        for (k = 0; k < count; k++) array[k] = *table[k];
        array[k] = param;
        *out_count = count + 1;
        *out_iids = array;
        return S_OK;
    }
}

static const WCHAR *elem_class_name( const WCHAR *elem )
{
    if (!elem) return L"IInspectable";
    if (!lstrcmpW( elem, ELEM_STRING )) return ELEM_CLASS_STRING;
    if (!lstrcmpW( elem, ELEM_RESOURCEMAP )) return ELEM_RESOURCEMAP;
    if (!lstrcmpW( elem, ELEM_RESQUALIFIER )) return ELEM_RESQUALIFIER;
    if (!lstrcmpW( elem, ELEM_RESCANDIDATE )) return ELEM_RESCANDIDATE;
    if (!lstrcmpW( elem, ELEM_NAMEDRES )) return ELEM_NAMEDRES;
    return elem;
}

static void class_name_append( WCHAR *buf, SIZE_T size, const WCHAR *part )
{
    SIZE_T pos = lstrlenW( buf );

    if (pos + lstrlenW( part ) >= size) return; /* keep the truncation NUL in range */
    lstrcpynW( buf + pos, part, (INT)(size - pos) );
}

/* "<base><`N><arg0,arg1,...>" -- nested parameterized names are formatted into
 * a buffer first and passed back in as one argument. */
static void format_param_class( WCHAR *buf, SIZE_T size, const WCHAR *base, const WCHAR *arity,
                                const WCHAR *const *args, UINT32 argc )
{
    UINT32 i;

    if (!size) return;
    buf[0] = 0;
    class_name_append( buf, size, base );
    class_name_append( buf, size, arity );
    for (i = 0; i < argc; i++)
    {
        class_name_append( buf, size, i ? L"," : L"<" );
        class_name_append( buf, size, args[i] );
    }
    if (argc) class_name_append( buf, size, L">" );
}

static HRESULT param_class_name( const WCHAR *base, const WCHAR *arity, const WCHAR *const *args,
                                 UINT32 argc, HSTRING *out )
{
    WCHAR buf[512];

    if (!out) return E_POINTER;
    format_param_class( buf, ARRAYSIZE( buf ), base, arity, args, argc );
    return className( buf, out );
}

#define IT_STRING 0
#define IT_KVPAIR 1
#define IT_RMPAIR 2
#define IT_IFACE  3
static const void *iterator_string_vtbl[];
static const void *iterator_pair_vtbl[];
static struct iterator *iter_new( UINT8 kind, void *src, UINT32 count, const void *vtbl );
static HRESULT WINAPI svv_First( void *iface, void **first );
static HRESULT WINAPI ivv_First( void *iface, void **first );
static HRESULT WINAPI mv_First( void *iface, void **first );
static HRESULT WINAPI rmv_First( void *iface, void **first );

/* ------------------------------------------------------------------ */
/* map/qualifier key decode: HSTRING payload, else managed-string CCW   */
/* ------------------------------------------------------------------ */

/*
 * The key parameters of IMapView<HSTRING,HSTRING>::Get/::HasKey,
 * IResourceMap::GetValue/::GetValueForContext, IResourceCandidate::
 * GetQualifierValue and IResourceContext2::SetQualifierValue are declared
 * HSTRING, and .NET Native's loose-binding RCW hands over a COM Callable
 * Wrapper of a managed System.String instead (McgMarshal.ObjectToComInterface
 * marshals the argument as an IInspectable, see the ELEM_CLASS_STRING note
 * above): an 8-byte-aligned IUnknown pointer, whose low 3 tag bits are 0 --
 * i.e. the plain-handle tag.  The pointer was never produced by a combase
 * string API, so hstring_decode()'s tag-0 branch *succeeds* and hands back
 * whatever the object happens to hold at +0x10, which is the str field of
 * combase's payload header (dlls/combase/string.c struct hstring_header, read
 * by hstring_get_data()).  The module then compares that wild buffer, answers
 * ELEMENT_NOT_FOUND, the app re-creates the context five times and
 * RaiseFailFastException(c0000602) ends the process (gate sr12: c0000602 x4,
 * AV 0; site SharedLibrary 0x6ffffff9f262).
 *
 * A key is therefore accepted as a winrtstring only when its payload is
 * plausibly one -- readable and NUL-terminated exactly at the reported length,
 * which combase guarantees for allocated, reference and virtualized strings.
 * Anything else is offered the CCW surface CoreCLR exposes for a String:
 *
 *   1. IStringable, whose identity this tree states twice, independently:
 *        include/windows.foundation.idl:270   uuid(96369f54-8eb6-48f0-abce-c1b211e627c3)
 *        include/windows.foundation.idl:272   interface IStringable : IInspectable
 *                                             { HRESULT ToString([out,retval] HSTRING *value) }
 *        dlls/combase/roapi.c iid_names[]     "Windows.Foundation.IStringable"
 *                                             -> {96369f54-8eb6-48f0-abce-c1b211e627c3}
 *      widl emits it as IID___x_ABI_CWindows_CFoundation_CIStringable
 *      (generated include/windows.foundation.h:2283, alias IID_IStringable at
 *      :2384) with the vtable (generated :2304ff)
 *        [0 QI][1 AddRef][2 Release][3 GetIids][4 GetRuntimeClassName]
 *        [5 GetTrustLevel][6 ToString]
 *
 *   2. the IReference`1<Windows.Foundation.String> pinterface (boxed string),
 *      whose get_Value shares slot 6 and the HSTRING* signature.  This is a
 *      parameterized interface: this tree carries no static IID for it, so the
 *      identity is computed per call with the tree's own
 *      RoGetParameterizedTypeInstanceIID (dlls/combase/roapi.c:870; the handle
 *      it returns is INVALID_HANDLE_VALUE, so nothing needs closing) --
 *      measured on this build: {fd416dfb-2a07-52eb-aae3-dfce14116c05}.
 *
 * GetRuntimeClassName (IInspectable slot 5) is deliberately NOT tried: it
 * answers the class name ('System.String'), never the string's value.
 *
 * A key pointer that is not a COM object at all must not kill the process, so
 * the whole probe runs under __TRY/__EXCEPT_ALL (pattern:
 * dlls/combase/string.c decode_virtualized_hstring).  Nothing is cached and
 * the probe runs once per call.
 */

/* A winrtstring payload ends with a NUL at [length]; a wild buffer taken from
 * a non-string object does not (or is not readable at all: it faults here and
 * reports invalid, it never faults the caller). */
static BOOL probe_wstr( const WCHAR *buf, UINT32 len )
{
    BOOL ok = FALSE;

    if (!buf || len >= 0x10000) return FALSE;
    __TRY
    {
        ok = !buf[len];
    }
    __EXCEPT_ALL
    {
        ok = FALSE;
    }
    __ENDTRY
    return ok;
}

static BOOL ireference_string_iid( GUID *iid )
{
    static const WCHAR *elems[] = { ELEM_IREFERENCE L"`1", ELEM_STRING };
    ROPARAMIIDHANDLE handle;

    return SUCCEEDED( RoGetParameterizedTypeInstanceIID( 2, elems, NULL, iid, &handle ) );
}

/* QI the key for a String-CCW surface and read the string out of it.  TRUE on
 * success with *out the HSTRING the CCW returned (the caller owns it when it is
 * a plain tag-0 handle, see key_decode). */
static BOOL ccw_key_decode( HSTRING key, HSTRING *out )
{
    void *obj = (void *)key;
    void *iface = NULL;
    HSTRING str = NULL;
    GUID iid;
    HRESULT hr;
    BOOL ok = FALSE;

    *out = NULL;
    if (!key) return FALSE;

    __TRY
    {
        hr = CCW_SLOT0( obj )( obj, &IID_IStringable_g, &iface );
        if (SUCCEEDED( hr ) && iface)
        {
            hr = CCW_SLOT6( iface )( iface, &str );
            if (SUCCEEDED( hr ) && str) ok = TRUE;
            CCW_SLOT2( iface )( iface );
        }
        iface = NULL;
        if (!ok && ireference_string_iid( &iid ) && SUCCEEDED( CCW_SLOT0( obj )( obj, &iid, &iface )) && iface)
        {
            if (SUCCEEDED( CCW_SLOT6( iface )( iface, &str )) && str) ok = TRUE;
            CCW_SLOT2( iface )( iface );
        }
    }
    __EXCEPT_ALL
    {
        ok = FALSE; /* not a COM pointer: report it, never fabricate a key */
    }
    __ENDTRY

    if (!ok)
    {
        if (str) WindowsDeleteString( str );
        *out = NULL;
        return FALSE;
    }
    *out = str;
    return TRUE;
}

/* Key decode for every map/qualifier-key site.  Returns TRUE with *raw set to
 * the key text.  When the key came from the CCW surface and the HSTRING the
 * CCW produced is a plain (tag 0) handle, the callee owns it: *owned is then
 * TRUE and the caller must WindowsDeleteString( *tmp ) once the lookup is
 * done.  Failure means "no key": the caller must not fabricate a match. */
BOOL key_decode( HSTRING key, const WCHAR **raw, HSTRING *tmp, BOOL *owned )
{
    const WCHAR *buf = NULL;
    UINT32 len = 0;

    *raw = NULL;
    *tmp = NULL;
    *owned = FALSE;

    TRACE( "key_decode ENTER %p tag %u\n", key, (UINT32)((UINT_PTR)key & 7) );
    if (hstring_decode( key, &buf, &len ) && probe_wstr( buf, len ))
    {
        TRACE( "key_decode direct %s\n", debugstr_w( buf ) );
        *raw = buf;
        return TRUE;
    }
    if (ccw_key_decode( key, tmp ) && hstring_decode( *tmp, &buf, &len ) && probe_wstr( buf, len ))
    {
        if (!((UINT_PTR)*tmp & 7)) *owned = TRUE; /* tag 0: allocated by the CCW, ours to free */
        *raw = buf;
        TRACE( "CCW key %p decoded to %s\n", key, debugstr_w( buf ) );
        return TRUE;
    }
    if (*owned) WindowsDeleteString( *tmp );
    *tmp = NULL;
    *owned = FALSE;
    return FALSE;
}

void key_release( HSTRING tmp, BOOL owned )
{
    if (owned) WindowsDeleteString( tmp );
}

/* ------------------------------------------------------------------ */
/* IVectorView<HSTRING> (Languages) / IVectorView<T*> generic          */
/* ABI (include/windows.foundation.collections.idl:249, IVectorView<T> */
/* requires IIterable<T>): [II 5][GetAt 6][Size 7][IndexOf 8]          */
/* [GetMany 9][First 10].  IVectorView has no GetView slot -- that is   */
/* IVector's (idl:267), and the IObservableVector face below carries    */
/* it at its own delegated position.                                   */
/* ------------------------------------------------------------------ */

static const struct winrt_type str_vector_type;
static const struct winrt_type iface_vector_type;
static const struct winrt_type map_view_type;
static const struct winrt_type rm_map_view_type;
static const struct winrt_type vector_changed_handler_type;
static const struct winrt_type map_changed_handler_type;
static const struct winrt_type kv_pair_obj_type;
static const struct winrt_type rm_pair_obj_type;
static const struct winrt_type iterator_type;
static const struct winrt_type ref_tracker_manager_type;

static inline HRESULT lang_ref_of( HSTRING item, HSTRING *out )
{
    return WindowsDuplicateString( item, out );
}

static inline struct str_vector *ov_from( void *iface ) { return (struct str_vector *)iface; }
static inline struct str_vector *svv_from( void *iface ) { return CONTAINING_RECORD( iface, struct str_vector, vt_vv ); }

static HRESULT WINAPI svv_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct str_vector *impl = svv_from( iface );

    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 2, ELEM_VECTORVIEW L"`1", ELEM_STRING ) ||
        param_iid_eq( iid, 2, ELEM_ITERABLE L"`1", ELEM_STRING ) ||
        param_iid_eq( iid, 4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING ))
    {
        *out = &impl->vt_vv;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    if (param_iid_eq( iid, 2, ELEM_VECTOR L"`1", ELEM_STRING ) ||
        param_iid_eq( iid, 2, ELEM_OBSERVABLEVECTOR L"`1", ELEM_STRING ))
    {
        *out = &impl->vt_ov;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI svv_AddRef( void *iface ) { return winrt_obj_addref( &svv_from( iface )->core ); }
static ULONG WINAPI svv_Release( void *iface ) { return winrt_obj_release( &svv_from( iface )->core ); }
static HRESULT WINAPI svv_GetIids( void *iface, ULONG *c, IID **i )
{
    TRACE( "svv_GetIids enter\n" );

    return fill_param_iids( c, i, 5, 2, ELEM_VECTORVIEW L"`1", ELEM_STRING,
                                2, ELEM_ITERABLE L"`1", ELEM_STRING,
                                2, ELEM_VECTOR L"`1", ELEM_STRING,
                                2, ELEM_OBSERVABLEVECTOR L"`1", ELEM_STRING,
                                4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING );
}
static HRESULT WINAPI svv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    TRACE( "svv_GetRuntimeClassName enter\n" );

    return className( L"Windows.Foundation.Collections.IVectorView`1<System.String>", n );
}
static HRESULT WINAPI svv_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI svv_GetAt( void *iface, UINT32 index, HSTRING *item )
{
    struct str_vector *impl = svv_from( iface );

    TRACE( "svv_GetAt %u\n", index );
    if (!item) return E_POINTER;
    if (index >= impl->count) return E_BOUNDS;
    TRACE( "svv_GetAt %u -> %s\n", index, debugstr_w( WindowsGetStringRawBuffer( impl->items[index], NULL ) ) );
    return lang_ref_of( impl->items[index], item );
}
static HRESULT WINAPI svv_Size( void *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = svv_from( iface )->count;
    TRACE( "svv_Size -> %u\n", *size );
    return S_OK;
}
static HRESULT WINAPI svv_IndexOf( void *iface, HSTRING item, UINT32 *index, INT32 *found )
{
    struct str_vector *impl = svv_from( iface );
    UINT32 i;

    TRACE( "svv_IndexOf\n" );
    if (!index || !found) return E_POINTER;
    *index = 0;
    *found = FALSE;
    for (i = 0; i < impl->count; i++)
    {
        INT32 order = 1;

        if (FAILED( WindowsCompareStringOrdinal( item, impl->items[i], &order ))) continue;
        if (order) continue;
        *index = i;
        *found = TRUE;
        return S_OK;
    }
    return S_OK;
}
static HRESULT WINAPI svv_GetMany( void *iface, UINT32 start, UINT32 size, HSTRING *items, UINT32 *count )
{
    struct str_vector *impl = svv_from( iface );
    UINT32 n;

    TRACE( "svv_GetMany start=%u size=%u\n", start, size );
    if (!count) return E_POINTER;
    if (size && !items) return E_POINTER;
    n = (start < impl->count) ? impl->count - start : 0;
    if (n > size) n = size;
    if (items && n)
    {
        UINT32 i;
        for (i = 0; i < n; i++) lang_ref_of( impl->items[start + i], items + i );
    }
    *count = n;
    return S_OK;
}

/* ------------------------------------------------------------------ */
/* IObservableVector<HSTRING> on ResourceContext::Languages            */
/* ------------------------------------------------------------------ */

struct vec_event_reg
{
    const void *vt_handler;  /* the VectorChangedEventHandler<HSTRING> face */
    struct winrt_obj core;
    void *handler;           /* the client's delegate, AddRef'd, treated as opaque */
    struct str_vector *owner;
    struct vec_event_reg *next;
    BOOL linked;
};
static inline INT64 vec_event_token( struct vec_event_reg *reg ) { return (INT64)(INT_PTR)reg; }
static inline struct vec_event_reg *vch_from( void *iface ) { return (struct vec_event_reg *)iface; }

static const void *vector_changed_handler_vtbl[];
static ULONG WINAPI vch_Release( void *iface );

static struct vec_event_reg *vec_event_reg_new( struct str_vector *owner, void *handler )
{
    struct vec_event_reg *reg = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*reg) );

    if (!reg) return NULL;
    reg->vt_handler = vector_changed_handler_vtbl;
    winrt_obj_init_flat( &reg->core, &vector_changed_handler_type, &reg->vt_handler );
    reg->handler = handler;
    reg->owner = owner;
    reg->linked = (owner != NULL);
    if (handler)
    {
        __TRY
        {
            CCW_SLOT1( handler )( handler );
        }
        __EXCEPT_ALL
        {
            reg->handler = NULL;
        }
        __ENDTRY
    }
    return reg;
}

static void vec_event_reg_unlink( struct str_vector *vec, struct vec_event_reg *reg )
{
    struct vec_event_reg *cur, **slot;

    for (slot = (struct vec_event_reg **)&vec->regs; (cur = *slot); )
    {
        if (cur == reg)
        {
            InterlockedCompareExchangePointer( (void *volatile *)slot, cur->next, cur );
            return;
        }
        slot = (struct vec_event_reg **)&cur->next;
    }
}

static void WINAPI vec_event_reg_destroy( struct winrt_obj *obj )
{
    struct vec_event_reg *impl = CONTAINING_RECORD( obj, struct vec_event_reg, core );

    if (impl->linked && impl->owner) vec_event_reg_unlink( impl->owner, impl );
    if (impl->handler)
    {
        __TRY
        {
            CCW_SLOT2( impl->handler )( impl->handler );
        }
        __EXCEPT_ALL
        {
        }
        __ENDTRY
    }
    HeapFree( GetProcessHeap(), 0, impl );
}

static HRESULT WINAPI vch_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct vec_event_reg *impl = vch_from( iface );

    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 2, ELEM_VECTORCHANGEDHANDLER L"`1", ELEM_STRING ))
    {
        *out = &impl->vt_handler;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI vch_AddRef( void *iface ) { return winrt_obj_addref( &vch_from( iface )->core ); }
static ULONG WINAPI vch_Release( void *iface ) { return winrt_obj_release( &vch_from( iface )->core ); }
static HRESULT WINAPI vch_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI vch_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING };

    TRACE( "vch_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_VECTORCHANGEDHANDLER, L"`1", args, 1, n );
}
static HRESULT WINAPI vch_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI vch_Invoke( void *iface, void *sender, void *args )
{
    TRACE( "VectorChanged Invoke on a snapshot list (no change is ever raised)\n" );
    return S_OK;
}
static const void *vector_changed_handler_vtbl[] =
{
    vch_QueryInterface, vch_AddRef, vch_Release, vch_GetIids, vch_GetRuntimeClassName, vch_GetTrustLevel,
    vch_Invoke,
};

static const struct winrt_flat_face_entry vector_changed_handler_faces[] =
{
    { NULL, offsetof( struct vec_event_reg, vt_handler ) },
};
static const struct winrt_type vector_changed_handler_type =
{
    "Windows.Foundation.Collections.VectorChangedEventHandler`1<System.String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, vec_event_reg_destroy, NULL, 0,
    vector_changed_handler_faces, ARRAY_SIZE( vector_changed_handler_faces ),
};

static HRESULT WINAPI ov_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct str_vector *impl = ov_from( iface );

    TRACE( "languages QI %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 2, ELEM_VECTOR L"`1", ELEM_STRING ) ||
        param_iid_eq( iid, 2, ELEM_OBSERVABLEVECTOR L"`1", ELEM_STRING ) ||
        param_iid_eq( iid, 2, ELEM_ITERABLE L"`1", ELEM_STRING ) ||
        param_iid_eq( iid, 4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING ))
    {
        *out = &impl->vt_ov;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    if (param_iid_eq( iid, 2, ELEM_VECTORVIEW L"`1", ELEM_STRING ))
    {
        *out = &impl->vt_vv;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ov_AddRef( void *iface ) { return winrt_obj_addref( &ov_from( iface )->core ); }
static ULONG WINAPI ov_Release( void *iface ) { return winrt_obj_release( &ov_from( iface )->core ); }
static HRESULT WINAPI ov_GetIids( void *iface, ULONG *c, IID **i )
{
    HRESULT hr = fill_param_iids( c, i, 5, 2, ELEM_OBSERVABLEVECTOR L"`1", ELEM_STRING,
                                  2, ELEM_VECTOR L"`1", ELEM_STRING,
                                  2, ELEM_VECTORVIEW L"`1", ELEM_STRING,
                                  2, ELEM_ITERABLE L"`1", ELEM_STRING,
                                  4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING );
    TRACE( "seed ov(Languages) GetIids n=%lu\n", c ? *c : 0 );
    return hr;
}
static HRESULT WINAPI ov_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING };

    TRACE( "ov_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_OBSERVABLEVECTOR, L"`1", args, 1, n );
}
static HRESULT WINAPI ov_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI ov_add_VectorChanged( void *iface, void *handler, INT64 *token )
{
    struct str_vector *impl = ov_from( iface );
    struct vec_event_reg *reg;

    if (!token) return E_POINTER;
    *token = 0;
    if (!(reg = vec_event_reg_new( impl, handler ))) return E_OUTOFMEMORY;
    for (;;)
    {
        struct vec_event_reg *head = impl->regs;

        reg->next = head;
        if (InterlockedCompareExchangePointer( (void *volatile *)&impl->regs, reg, head ) == head) break;
    }
    *token = vec_event_token( reg );
    TRACE( "add_VectorChanged handler %p token %p\n", handler, (void *)(INT_PTR)*token );
    return S_OK;
}
static HRESULT WINAPI ov_remove_VectorChanged( void *iface, INT64 token )
{
    struct str_vector *impl = ov_from( iface );
    struct vec_event_reg *reg;

    TRACE( "ov_remove_VectorChanged enter\n" );

    for (reg = impl->regs; reg; reg = reg->next)
    {
        if (vec_event_token( reg ) == token)
        {
            vec_event_reg_unlink( impl, reg );
            reg->linked = FALSE;
            reg->owner = NULL;
            vch_Release( &reg->vt_handler );
            return S_OK;
        }
    }
    return S_OK;
}
static HRESULT WINAPI ov_GetAt( void *iface, UINT32 index, HSTRING *item )
{
    struct str_vector *impl = ov_from( iface );

    TRACE( "ov_GetAt %u\n", index );
    if (!item) return E_POINTER;
    if (index >= impl->count) return E_BOUNDS;
    return lang_ref_of( impl->items[index], item );
}
static HRESULT WINAPI ov_Size( void *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = ov_from( iface )->count;
    TRACE( "ov_Size -> %u\n", *size );
    return S_OK;
}
static HRESULT WINAPI ov_GetView( void *iface, void **view )
{
    struct str_vector *impl = ov_from( iface );

    TRACE( "ov_GetView\n" );
    if (!view) return E_POINTER;
    *view = &impl->vt_vv;
    winrt_obj_addref( &impl->core );
    return S_OK;
}
static HRESULT WINAPI ov_IndexOf( void *iface, HSTRING item, UINT32 *index, INT32 *found )
{
    TRACE( "ov_IndexOf enter\n" );
    return svv_IndexOf( &ov_from( iface )->vt_vv, item, index, found );
}
static HRESULT WINAPI ov_SetAt( void *iface, UINT32 index, HSTRING value ) { TRACE( "ov_SetAt %u\n", index ); return S_OK; }
static HRESULT WINAPI ov_InsertAt( void *iface, UINT32 index, HSTRING value ) { TRACE( "ov_InsertAt %u\n", index ); return S_OK; }
static HRESULT WINAPI ov_RemoveAt( void *iface, UINT32 index ) { TRACE( "ov_RemoveAt %u\n", index ); return S_OK; }
static HRESULT WINAPI ov_Append( void *iface, HSTRING value ) { TRACE( "ov_Append\n" ); return S_OK; }
static HRESULT WINAPI ov_RemoveAtEnd( void *iface ) { TRACE( "ov_RemoveAtEnd\n" ); return S_OK; }
static HRESULT WINAPI ov_Clear( void *iface ) { TRACE( "ov_Clear\n" ); return S_OK; }
static HRESULT WINAPI ov_GetMany( void *iface, UINT32 start, UINT32 size, HSTRING *items, UINT32 *count )
{
    TRACE( "ov_GetMany start=%u size=%u\n", start, size );
    return svv_GetMany( &ov_from( iface )->vt_vv, start, size, items, count );
}
static HRESULT WINAPI ov_ReplaceAll( void *iface, UINT32 count, HSTRING *items ) { TRACE( "ov_ReplaceAll %u\n", count ); return S_OK; }
static HRESULT WINAPI ov_First( void *iface, void **first );
const void *str_vector_observable_vtbl[] =
{
    ov_QueryInterface, ov_AddRef, ov_Release, ov_GetIids, ov_GetRuntimeClassName, ov_GetTrustLevel,
    ov_add_VectorChanged, ov_remove_VectorChanged,
    ov_GetAt, ov_Size, ov_GetView, ov_IndexOf, ov_SetAt, ov_InsertAt, ov_RemoveAt,
    ov_Append, ov_RemoveAtEnd, ov_Clear, ov_GetMany, ov_ReplaceAll,
    ov_First,
};

const void *str_vector_vtbl[] =
{
    svv_QueryInterface, svv_AddRef, svv_Release, svv_GetIids, svv_GetRuntimeClassName, svv_GetTrustLevel,
    svv_GetAt, svv_Size, svv_IndexOf, svv_GetMany, svv_First,
};

static const struct winrt_flat_face_entry str_vector_faces[] =
{
    { NULL, offsetof( struct str_vector, vt_vv ) },
};
static const struct winrt_type str_vector_type =
{
    "Windows.Foundation.Collections.IVectorView`1<System.String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    str_vector_faces, ARRAY_SIZE( str_vector_faces ),
};

void str_vector_init( struct str_vector *impl )
{
    impl->vt_ov = str_vector_observable_vtbl;
    impl->vt_vv = str_vector_vtbl;
    winrt_obj_init_flat( &impl->core, &str_vector_type, &impl->vt_ov );
}

/* IVectorView<T*> for interface pointers (candidates, qualifiers, maps, named resources) */
static inline struct iface_vector *ivv_from( void *iface ) { return (struct iface_vector *)iface; }
static HRESULT WINAPI ivv_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct iface_vector *impl = ivv_from( iface );

    TRACE( "ivv_QueryInterface enter\n" );
    if (!out) return E_POINTER;
    if (impl->elem && (param_iid_eq( iid, 2, ELEM_VECTORVIEW L"`1", impl->elem ) ||
                       param_iid_eq( iid, 2, ELEM_ITERABLE L"`1", impl->elem )))
    {
        *out = &impl->vt_vv;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI ivv_AddRef( void *iface ) { return winrt_obj_addref( &ivv_from( iface )->core ); }
static ULONG WINAPI ivv_Release( void *iface ) { return winrt_obj_release( &ivv_from( iface )->core ); }
static HRESULT WINAPI ivv_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI ivv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    const WCHAR *args[1] = { elem_class_name( ivv_from( iface )->elem ) };

    TRACE( "ivv_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_VECTORVIEW, L"`1", args, 1, n );
}
static HRESULT WINAPI ivv_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI ivv_GetAt( void *iface, UINT32 index, void **item )
{
    struct iface_vector *impl = ivv_from( iface );

    if (!item) return E_POINTER;
    TRACE( "ivv_GetAt %u/%u elem %s\n", index, impl->count, debugstr_w( impl->elem ));
    if (index >= impl->count) return E_BOUNDS;
    *item = impl->items[index];
    return S_OK;
}
static HRESULT WINAPI ivv_Size( void *iface, UINT32 *size )
{
    if (!size) return E_POINTER;
    *size = ivv_from( iface )->count;
    TRACE( "ivv_Size -> %u elem %s\n", *size, debugstr_w( ivv_from( iface )->elem ));
    return S_OK;
}
static HRESULT WINAPI ivv_IndexOf( void *iface, void *item, UINT32 *index, INT32 *found )
{
    struct iface_vector *impl = ivv_from( iface );
    UINT32 i;

    TRACE( "ivv_IndexOf enter\n" );

    if (!index || !found) return E_POINTER;
    *index = 0;
    *found = FALSE;
    if (!item) return S_OK;
    for (i = 0; i < impl->count; i++)
    {
        void *mine = NULL, *theirs = NULL;
        BOOL same = (impl->items[i] == item);

        if (!same)
        {
            __TRY
            {
                if (FAILED( CCW_SLOT0( impl->items[i] )( impl->items[i], &IID_IUnknown, &mine ))) mine = NULL;
                if (FAILED( CCW_SLOT0( item )( item, &IID_IUnknown, &theirs ))) theirs = NULL;
            }
            __EXCEPT_ALL
            {
                mine = NULL;
                theirs = NULL;
            }
            __ENDTRY
            same = (mine && mine == theirs);
        }
        if (mine) CCW_SLOT2( mine )( mine );
        if (theirs) CCW_SLOT2( theirs )( theirs );
        if (same)
        {
            *index = i;
            *found = TRUE;
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI ivv_GetMany( void *iface, UINT32 start, UINT32 size, void **items, UINT32 *count )
{
    struct iface_vector *impl = ivv_from( iface );
    UINT32 n;

    TRACE( "ivv_GetMany enter\n" );

    if (!count) return E_POINTER;
    if (size && !items) return E_POINTER;
    n = (start < impl->count) ? impl->count - start : 0;
    if (n > size) n = size;
    if (items && n) memcpy( items, impl->items + start, n * sizeof(*items) );
    *count = n;
    return S_OK;
}
const void *iface_vector_vtbl[] =
{
    ivv_QueryInterface, ivv_AddRef, ivv_Release, ivv_GetIids, ivv_GetRuntimeClassName, ivv_GetTrustLevel,
    ivv_GetAt, ivv_Size, ivv_IndexOf, ivv_GetMany, ivv_First,
};

static const struct winrt_flat_face_entry iface_vector_faces[] =
{
    { NULL, offsetof( struct iface_vector, vt_vv ) },
};
static const struct winrt_type iface_vector_type =
{
    "Windows.Foundation.Collections.IVectorView`1",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    iface_vector_faces, ARRAY_SIZE( iface_vector_faces ),
};

void iface_vector_init( struct iface_vector *vec )
{
    vec->vt_vv = iface_vector_vtbl;
    winrt_obj_init_flat( &vec->core, &iface_vector_type, &vec->vt_vv );
}

/* ------------------------------------------------------------------ */
/* IMapView<HSTRING,HSTRING> (QualifierValues)                         */
/* ------------------------------------------------------------------ */

static inline struct map_view *mv_from( void *iface ) { return (struct map_view *)iface; }

static const GUID IID_IMap_String_String_g =
    { 0xf6d1f700, 0x49c2, 0x52ae, { 0x81, 0x54, 0x82, 0x6f, 0x99, 0x08, 0x77, 0x3c } };
static const GUID IID_IMapView_String_String_g =
    { 0x1e036276, 0x2f60, 0x55f6, { 0xb7, 0xf3, 0xf8, 0x60, 0x79, 0xe6, 0x90, 0x0b } };
static const GUID IID_IIterable_KVP_String_String_g =
    { 0xe9bdaaf0, 0xcbf6, 0x5c72, { 0xbe, 0x90, 0x29, 0xcb, 0xf3, 0xa1, 0x31, 0x9b } };
static const GUID IID_IObservableMap_String_String_g =
    { 0xac7f26f2, 0xfeb7, 0x5b2a, { 0x8a, 0xc4, 0x34, 0x5b, 0xc6, 0x2c, 0xae, 0xde } };

static HRESULT WINAPI mv_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct map_view *impl = mv_from( iface );

    TRACE( "map QI %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mv_AddRef( void *iface ) { return winrt_obj_addref( &mv_from( iface )->core ); }
static ULONG WINAPI mv_Release( void *iface ) { return winrt_obj_release( &mv_from( iface )->core ); }
static HRESULT WINAPI mv_GetIids( void *iface, ULONG *c, IID **i )
{
    TRACE( "mv_GetIids enter\n" );
    return fill_param_iids( c, i, 3, 3, ELEM_MAPVIEW L"`2", ELEM_STRING, ELEM_STRING,
                            3, ELEM_OBSERVABLEMAP L"`2", ELEM_STRING, ELEM_STRING,
                            4, ELEM_ITERABLE L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING );
}
static HRESULT WINAPI mv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING, ELEM_CLASS_STRING };

    TRACE( "mv_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_MAPVIEW, L"`2", args, 2, n );
}
static HRESULT WINAPI mv_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI mv_Get( void *iface, HSTRING key, HSTRING *value )
{
    struct map_view *impl = mv_from( iface );
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    HRESULT hr = ELEMENT_NOT_FOUND_E;
    UINT32 i;

    if (!value) return E_POINTER;
    *value = NULL;

    TRACE( "Lookup ENTER key %p tag %u\n", key, (UINT32)((UINT_PTR)key & 7) );
    if (!key_decode( key, &raw, &tmp, &owned )) raw = NULL;
    TRACE( "Lookup %s\n", debugstr_w( raw ) );
    if (raw && !lstrcmpW( raw, ELEM_MAPCHANGEDHANDLER L"`2[" ELEM_CLASS_STRING L"," ELEM_CLASS_STRING L"]" ))
    {
        TRACE( "qualifier probe %s: answering S_OK/empty\n", debugstr_w( raw ) );
        key_release( tmp, owned );
        return WindowsCreateString( L"en-US", 5, value );
    }
    for (i = 0; raw && i < impl->count; i++)
    {
        TRACE( "pair[%u] key %s value %s\n", i, debugstr_w( impl->pairs[i].key ), debugstr_w( impl->pairs[i].value ) );
        if (!lstrcmpiW( raw, impl->pairs[i].key ))
        {
            hr = WindowsCreateString( impl->pairs[i].value, (UINT32)lstrlenW( impl->pairs[i].value ), value );
            TRACE( "found %s -> %s, hr %#lx\n", debugstr_w( raw ), debugstr_w( impl->pairs[i].value ), hr );
            break;
        }
    }
    if (FAILED( hr ))
    {
        TRACE( "Lookup %s -> ELEMENT_NOT_FOUND\n", debugstr_w( raw ) );
        if (WindowsCreateString( L"", 0, value ) != S_OK) *value = NULL;
    }
    key_release( tmp, owned );
    return hr;
}
static HRESULT WINAPI mv_HasKey( void *iface, HSTRING key, INT32 *has )
{
    struct map_view *impl = mv_from( iface );
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    UINT32 i;
    if (!has) return E_POINTER;
    *has = FALSE;
    TRACE( "HasKey ENTER key %p tag %u\n", key, (UINT32)((UINT_PTR)key & 7) );
    if (!key_decode( key, &raw, &tmp, &owned )) return S_OK;
    TRACE( "HasKey %s -> %d\n", debugstr_w( raw ), *has );
    for (i = 0; raw && i < impl->count; i++)
        if (!lstrcmpiW( raw, impl->pairs[i].key )) { *has = TRUE; break; }
    key_release( tmp, owned );
    return S_OK;
}
static HRESULT WINAPI mv_Size( void *iface, UINT32 *size )
{
    TRACE( "mv_Size enter\n" );

    if (!size) return E_POINTER;
    *size = mv_from( iface )->count;
    return S_OK;
}
static HRESULT WINAPI mv_GetView( void *iface, void **view )
{
    TRACE( "GetView\n" );
    if (!view) return E_POINTER;
    *view = iface;
    winrt_obj_addref( &mv_from( iface )->core );
    return S_OK;
}
static HRESULT WINAPI mv_Split( void *iface, void **first, void **second )
{
    TRACE( "Split on a snapshot view: E_NOTIMPL\n" );
    if (first) *first = NULL;
    if (second) *second = NULL;
    return E_NOTIMPL;
}
static HRESULT WINAPI mv_Insert( void *iface, HSTRING key, HSTRING value, INT32 *replaced )
{
    (void)iface; (void)key; (void)value;
    if (replaced) *replaced = FALSE;
    TRACE( "Insert on a snapshot view: accepted, nothing stored\n" );
    return S_OK;
}
static HRESULT WINAPI mv_Remove( void *iface, HSTRING key ) { (void)iface; (void)key; TRACE( "Remove on a snapshot view: no-op\n" ); return S_OK; }
static HRESULT WINAPI mv_Clear( void *iface ) { (void)iface; TRACE( "Clear on a snapshot view: no-op\n" ); return S_OK; }

const void *map_view_vtbl[] =
{
    mv_QueryInterface, mv_AddRef, mv_Release, mv_GetIids, mv_GetRuntimeClassName, mv_GetTrustLevel,
    mv_Get, mv_Size, mv_HasKey, mv_Split,
};

static const struct winrt_flat_face_entry map_view_faces[] =
{
    { &IID_IMapView_String_String_g, offsetof( struct map_view, vt_mv ) },
    { &IID_IObservableMap_String_String_g, offsetof( struct map_view, vt_om ) },
    { &IID_IMap_String_String_g, offsetof( struct map_view, vt_map ) },
    { &IID_IIterable_KVP_String_String_g, offsetof( struct map_view, vt_iter ) },
    { &IID_INotifyCollectionChanged_g, offsetof( struct map_view, vt_om ) },
    { &IID_INotifyPropertyChanged_g, offsetof( struct map_view, vt_om ) },
};
static const struct winrt_type map_view_type =
{
    "Windows.Foundation.Collections.IMapView`2<System.String,System.String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    map_view_faces, ARRAY_SIZE( map_view_faces ),
};

void map_view_init( struct map_view *impl )
{
    impl->vt_mv = map_view_vtbl;
    impl->vt_om = map_view_observable_vtbl;
    impl->vt_map = map_iface_vtbl;
    impl->vt_iter = map_iterable_vtbl;
    winrt_obj_init_flat( &impl->core, &map_view_type, &impl->vt_mv );
}

/* ------------------------------------------------------------------ */
/* IObservableMap<HSTRING,HSTRING> on the QualifierValues view         */
/* ------------------------------------------------------------------ */

struct map_event_reg
{
    const void *vt_handler;
    struct winrt_obj core;
    void *handler;
    struct map_view *owner;
    struct map_event_reg *next;
    BOOL linked;
};
static inline INT64 map_event_token( struct map_event_reg *reg ) { return (INT64)(INT_PTR)reg; }
static inline struct map_event_reg *omh_from( void *iface ) { return (struct map_event_reg *)iface; }
static inline struct map_view *om_from( void *iface ) { return CONTAINING_RECORD( iface, struct map_view, vt_om ); }

static const void *map_event_handler_vtbl[];
static ULONG WINAPI omh_Release( void *iface );

static void map_event_reg_unlink( struct map_view *map, struct map_event_reg *reg )
{
    struct map_event_reg *cur, **slot;

    for (slot = (struct map_event_reg **)&map->regs; (cur = *slot); )
    {
        if (cur == reg)
        {
            if (InterlockedCompareExchangePointer( (void *volatile *)slot, cur->next, cur ) == cur) return;
            return;
        }
        slot = (struct map_event_reg **)&cur->next;
    }
}

static struct map_event_reg *map_event_reg_new( struct map_view *owner, void *handler )
{
    struct map_event_reg *reg = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*reg) );

    if (!reg) return NULL;
    reg->vt_handler = map_event_handler_vtbl;
    winrt_obj_init_flat( &reg->core, &map_changed_handler_type, &reg->vt_handler );
    reg->handler = handler;
    reg->owner = owner;
    reg->linked = (owner != NULL);
    if (handler)
    {
        __TRY
        {
            CCW_SLOT1( handler )( handler );
        }
        __EXCEPT_ALL
        {
            reg->handler = NULL;
        }
        __ENDTRY
    }
    return reg;
}

void map_event_reg_free_list( struct map_view *map )
{
    struct map_event_reg *reg = map->regs;

    map->regs = NULL;
    while (reg)
    {
        struct map_event_reg *next = reg->next;
        reg->linked = FALSE;
        reg->owner = NULL;
        omh_Release( &reg->vt_handler );
        reg = next;
    }
}

static void WINAPI map_event_reg_destroy( struct winrt_obj *obj )
{
    struct map_event_reg *impl = CONTAINING_RECORD( obj, struct map_event_reg, core );

    if (impl->linked && impl->owner) map_event_reg_unlink( impl->owner, impl );
    if (impl->handler)
    {
        __TRY
        {
            CCW_SLOT2( impl->handler )( impl->handler );
        }
        __EXCEPT_ALL
        {
        }
        __ENDTRY
    }
    HeapFree( GetProcessHeap(), 0, impl );
}

static HRESULT WINAPI omh_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct map_event_reg *impl = omh_from( iface );

    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 3, ELEM_MAPCHANGEDHANDLER L"`2", ELEM_STRING, ELEM_STRING ))
    {
        *out = &impl->vt_handler;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI omh_AddRef( void *iface ) { return winrt_obj_addref( &omh_from( iface )->core ); }
static ULONG WINAPI omh_Release( void *iface ) { return winrt_obj_release( &omh_from( iface )->core ); }
static HRESULT WINAPI omh_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI omh_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING, ELEM_CLASS_STRING };

    TRACE( "omh_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_MAPCHANGEDHANDLER, L"`2", args, 2, n );
}
static HRESULT WINAPI omh_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI omh_Invoke( void *iface, void *sender, void *args )
{
    TRACE( "MapChanged Invoke on a snapshot view (no change is ever raised)\n" );
    return S_OK;
}
static const void *map_event_handler_vtbl[] =
{
    omh_QueryInterface, omh_AddRef, omh_Release, omh_GetIids, omh_GetRuntimeClassName, omh_GetTrustLevel,
    omh_Invoke,
};

static const struct winrt_flat_face_entry map_changed_handler_faces[] =
{
    { NULL, offsetof( struct map_event_reg, vt_handler ) },
};
static const struct winrt_type map_changed_handler_type =
{
    "Windows.Foundation.Collections.MapChangedEventHandler`2<System.String,System.String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, map_event_reg_destroy, NULL, 0,
    map_changed_handler_faces, ARRAY_SIZE( map_changed_handler_faces ),
};

static HRESULT WINAPI om_QueryInterface( void *iface, REFIID iid, void **out )
{
    TRACE( "om_QueryInterface enter\n" );
    return mv_QueryInterface( &om_from( iface )->vt_mv, iid, out );
}
static ULONG WINAPI om_AddRef( void *iface ) { return mv_AddRef( &om_from( iface )->vt_mv ); }
static ULONG WINAPI om_Release( void *iface ) { return mv_Release( &om_from( iface )->vt_mv ); }
static HRESULT WINAPI om_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI om_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING, ELEM_CLASS_STRING };

    TRACE( "om_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_OBSERVABLEMAP, L"`2", args, 2, n );
}
static HRESULT WINAPI om_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }

static HRESULT WINAPI om_add_MapChanged( void *iface, void *handler, INT64 *token )
{
    struct map_view *impl = om_from( iface );
    struct map_event_reg *reg;

    if (!token) return E_POINTER;
    *token = 0;
    if (!(reg = map_event_reg_new( impl, handler ))) return E_OUTOFMEMORY;
    for (;;)
    {
        struct map_event_reg *head = impl->regs;

        reg->next = head;
        if (InterlockedCompareExchangePointer( (void *volatile *)&impl->regs, reg, head ) == head) break;
    }
    *token = map_event_token( reg );
    TRACE( "add_MapChanged handler %p token %p\n", handler, (void *)(INT_PTR)*token );
    return S_OK;
}

static HRESULT WINAPI om_remove_MapChanged( void *iface, INT64 token )
{
    struct map_view *impl = om_from( iface );
    struct map_event_reg *reg;

    TRACE( "om_remove_MapChanged enter\n" );

    for (reg = impl->regs; reg; reg = reg->next)
    {
        if (map_event_token( reg ) == token)
        {
            map_event_reg_unlink( impl, reg );
            reg->linked = FALSE;
            reg->owner = NULL;
            omh_Release( &reg->vt_handler );
            return S_OK;
        }
    }
    return S_OK;
}

static HRESULT WINAPI om_get_MapChanged( void *iface, void **handler )
{
    struct map_view *impl = om_from( iface );
    struct map_event_reg *reg;

    TRACE( "om_get_MapChanged enter\n" );

    if (!handler) return E_POINTER;
    *handler = NULL;
    for (reg = impl->regs; reg; reg = reg->next)
    {
        *handler = &reg->vt_handler;
        winrt_obj_addref( &reg->core );
        return S_OK;
    }
    if (!(reg = map_event_reg_new( NULL, NULL ))) return E_OUTOFMEMORY;
    *handler = &reg->vt_handler;
    return S_OK;
}

static HRESULT WINAPI om_add_CollectionChanged( void *iface, void *handler, INT64 *token )
{
    TRACE( "add_CollectionChanged\n" );
    return om_add_MapChanged( iface, handler, token );
}
static HRESULT WINAPI om_remove_CollectionChanged( void *iface, INT64 token )
{
    TRACE( "remove_CollectionChanged token %I64d\n", token );
    return om_remove_MapChanged( iface, token );
}
static HRESULT WINAPI om_get_CollectionChanged( void *iface, void **handler )
{
    TRACE( "get_CollectionChanged\n" );
    return om_get_MapChanged( iface, handler );
}
static HRESULT WINAPI om_add_PropertyChanged( void *iface, void *handler, INT64 *token )
{
    TRACE( "add_PropertyChanged\n" );
    return om_add_MapChanged( iface, handler, token );
}
static HRESULT WINAPI om_remove_PropertyChanged( void *iface, INT64 token )
{
    TRACE( "remove_PropertyChanged token %I64d\n", token );
    return om_remove_MapChanged( iface, token );
}
static HRESULT WINAPI om_get_PropertyChanged( void *iface, void **handler )
{
    TRACE( "get_PropertyChanged\n" );
    return om_get_MapChanged( iface, handler );
}

static HRESULT WINAPI om_Lookup( void *iface, HSTRING key, HSTRING *value )
{
    TRACE( "om Lookup\n" );
    return mv_Get( &om_from( iface )->vt_mv, key, value );
}
static HRESULT WINAPI om_HasKey( void *iface, HSTRING key, INT32 *has )
{
    TRACE( "om HasKey\n" );
    return mv_HasKey( &om_from( iface )->vt_mv, key, has );
}
static HRESULT WINAPI om_Size( void *iface, UINT32 *size )
{
    TRACE( "om Size\n" );
    return mv_Size( &om_from( iface )->vt_mv, size );
}
static HRESULT WINAPI om_GetView( void *iface, void **view )
{
    TRACE( "om GetView\n" );
    return mv_GetView( &om_from( iface )->vt_mv, view );
}
static HRESULT WINAPI om_Insert( void *iface, HSTRING key, HSTRING value, INT32 *replaced )
{
    return mv_Insert( &om_from( iface )->vt_mv, key, value, replaced );
}
static HRESULT WINAPI om_Remove( void *iface, HSTRING key ) { return mv_Remove( &om_from( iface )->vt_mv, key ); }
static HRESULT WINAPI om_Clear( void *iface ) { return mv_Clear( &om_from( iface )->vt_mv ); }
static HRESULT WINAPI om_First( void *iface, void **first ) { return mv_First( &om_from( iface )->vt_mv, first ); }

const void *map_view_observable_vtbl[] =
{
    om_QueryInterface, om_AddRef, om_Release, om_GetIids, om_GetRuntimeClassName, om_GetTrustLevel,
    om_add_MapChanged, om_remove_MapChanged,
    om_Lookup, om_Size, om_HasKey, om_GetView, om_Insert, om_Remove, om_Clear, om_First,
    om_get_MapChanged,
    om_add_CollectionChanged, om_remove_CollectionChanged, om_get_CollectionChanged,
    om_add_PropertyChanged, om_remove_PropertyChanged, om_get_PropertyChanged,
};

/* ------------------------------------------------------------------ */
/* p192 per-IID face matrix for the QualifierValues map.               */
/* ------------------------------------------------------------------ */
static inline struct map_view *mapi_from( void *iface ) { return CONTAINING_RECORD( iface, struct map_view, vt_map ); }
static inline struct map_view *mit_from( void *iface ) { return CONTAINING_RECORD( iface, struct map_view, vt_iter ); }

static HRESULT WINAPI mapi_QueryInterface( void *iface, REFIID iid, void **out )
{ return mv_QueryInterface( &mapi_from( iface )->vt_mv, iid, out ); }
static ULONG WINAPI mapi_AddRef( void *iface ) { return mv_AddRef( &mapi_from( iface )->vt_mv ); }
static ULONG WINAPI mapi_Release( void *iface ) { return mv_Release( &mapi_from( iface )->vt_mv ); }
static HRESULT WINAPI mapi_GetIids( void *iface, ULONG *c, IID **i ) { return mv_GetIids( &mapi_from( iface )->vt_mv, c, i ); }
static HRESULT WINAPI mapi_GetRuntimeClassName( void *iface, HSTRING *n ) { return mv_GetRuntimeClassName( &mapi_from( iface )->vt_mv, n ); }
static HRESULT WINAPI mapi_GetTrustLevel( void *iface, INT32 *t ) { return mv_GetTrustLevel( &mapi_from( iface )->vt_mv, t ); }
static HRESULT WINAPI mapi_Lookup( void *iface, HSTRING key, HSTRING *value ) { return mv_Get( &mapi_from( iface )->vt_mv, key, value ); }
static HRESULT WINAPI mapi_Size( void *iface, UINT32 *size ) { return mv_Size( &mapi_from( iface )->vt_mv, size ); }
static HRESULT WINAPI mapi_HasKey( void *iface, HSTRING key, INT32 *has ) { return mv_HasKey( &mapi_from( iface )->vt_mv, key, has ); }
static HRESULT WINAPI mapi_GetView( void *iface, void **view ) { return mv_GetView( &mapi_from( iface )->vt_mv, view ); }
static HRESULT WINAPI mapi_Insert( void *iface, HSTRING key, HSTRING value, INT32 *replaced ) { return mv_Insert( &mapi_from( iface )->vt_mv, key, value, replaced ); }
static HRESULT WINAPI mapi_Remove( void *iface, HSTRING key ) { return mv_Remove( &mapi_from( iface )->vt_mv, key ); }
static HRESULT WINAPI mapi_Clear( void *iface ) { return mv_Clear( &mapi_from( iface )->vt_mv ); }

const void *map_iface_vtbl[] =  /* IMap<HSTRING,HSTRING>: 13 slots (0-12) */
{
    mapi_QueryInterface, mapi_AddRef, mapi_Release, mapi_GetIids, mapi_GetRuntimeClassName, mapi_GetTrustLevel,
    mapi_Lookup, mapi_Size, mapi_HasKey, mapi_GetView, mapi_Insert, mapi_Remove, mapi_Clear,
};

static HRESULT WINAPI mit_QueryInterface( void *iface, REFIID iid, void **out )
{ return mv_QueryInterface( &mit_from( iface )->vt_mv, iid, out ); }
static ULONG WINAPI mit_AddRef( void *iface ) { return mv_AddRef( &mit_from( iface )->vt_mv ); }
static ULONG WINAPI mit_Release( void *iface ) { return mv_Release( &mit_from( iface )->vt_mv ); }
static HRESULT WINAPI mit_GetIids( void *iface, ULONG *c, IID **i ) { return mv_GetIids( &mit_from( iface )->vt_mv, c, i ); }
static HRESULT WINAPI mit_GetRuntimeClassName( void *iface, HSTRING *n ) { return mv_GetRuntimeClassName( &mit_from( iface )->vt_mv, n ); }
static HRESULT WINAPI mit_GetTrustLevel( void *iface, INT32 *t ) { return mv_GetTrustLevel( &mit_from( iface )->vt_mv, t ); }
static HRESULT WINAPI mit_First( void *iface, void **first ) { return mv_First( &mit_from( iface )->vt_mv, first ); }

const void *map_iterable_vtbl[] =  /* IIterable<KVP<string,string>>: 7 slots (0-6) */
{
    mit_QueryInterface, mit_AddRef, mit_Release, mit_GetIids, mit_GetRuntimeClassName, mit_GetTrustLevel,
    mit_First,
};

/* IMapView<HSTRING, IResourceMap*> for AllResourceMaps */
static inline struct rm_map_view *rmv_from( void *iface ) { return (struct rm_map_view *)iface; }
static HRESULT WINAPI rmv_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct rm_map_view *impl = rmv_from( iface );

    TRACE( "rmv_QueryInterface enter\n" );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 3, ELEM_MAPVIEW L"`2", ELEM_STRING, ELEM_RESOURCEMAP ))
    {
        *out = &impl->vt_mv;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI rmv_AddRef( void *iface ) { return winrt_obj_addref( &rmv_from( iface )->core ); }
static ULONG WINAPI rmv_Release( void *iface ) { return winrt_obj_release( &rmv_from( iface )->core ); }
static HRESULT WINAPI rmv_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI rmv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING, ELEM_RESOURCEMAP };

    TRACE( "rmv_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_MAPVIEW, L"`2", args, 2, n );
}
static HRESULT WINAPI rmv_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rmv_Get( void *iface, HSTRING key, void **map )
{
    struct rm_map_view *impl;
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    UINT32 i;

    if (!map) return E_POINTER;
    *map = NULL;
    impl = rmv_from( iface );
    if (!key_decode( key, &raw, &tmp, &owned )) return E_BOUNDS;
    TRACE( "rmv_Get Lookup %s\n", debugstr_w( raw ) );
    for (i = 0; raw && i < impl->count; i++)
        if (!lstrcmpiW( raw, impl->entries[i].key ))
        {
            *map = impl->entries[i].map;
            key_release( tmp, owned );
            return S_OK;
        }
    if (raw && !wcsnicmp( raw, L"Microsoft.UI.Xaml", 17 ) && impl->count > 0)
    {
        TRACE( "rmv_Get fallback %s -> main map %p\n", debugstr_w( raw ), impl->entries[0].map );
        *map = impl->entries[0].map;
        key_release( tmp, owned );
        return S_OK;
    }
    key_release( tmp, owned );
    return E_BOUNDS;
}
static HRESULT WINAPI rmv_HasKey( void *iface, HSTRING key, INT32 *has )
{
    struct rm_map_view *impl = rmv_from( iface );
    const WCHAR *raw;
    HSTRING tmp;
    BOOL owned;
    UINT32 i;

    TRACE( "rmv_HasKey enter\n" );
    *has = FALSE;
    if (!key_decode( key, &raw, &tmp, &owned )) return S_OK;
    for (i = 0; raw && i < impl->count; i++)
        if (!lstrcmpiW( raw, impl->entries[i].key )) { *has = TRUE; break; }
    key_release( tmp, owned );
    return S_OK;
}
static HRESULT WINAPI rmv_Size( void *iface, UINT32 *size )
{
    TRACE( "rmv_Size enter\n" );

    *size = rmv_from( iface )->count;
    return S_OK;
}
static HRESULT WINAPI rmv_Split( void *iface, void **first, void **second )
{
    TRACE( "Split on a snapshot view: E_NOTIMPL\n" );
    if (first) *first = NULL;
    if (second) *second = NULL;
    return E_NOTIMPL;
}
const void *rm_map_view_vtbl[] =
{
    rmv_QueryInterface, rmv_AddRef, rmv_Release, rmv_GetIids, rmv_GetRuntimeClassName, rmv_GetTrustLevel,
    rmv_Get, rmv_Size, rmv_HasKey, rmv_Split, rmv_First,
};

static const struct winrt_flat_face_entry rm_map_view_faces[] =
{
    { NULL, offsetof( struct rm_map_view, vt_mv ) },
};
static const struct winrt_type rm_map_view_type =
{
    "Windows.Foundation.Collections.IMapView`2<System.String,Windows.ApplicationModel.Resources.Core.ResourceMap>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    rm_map_view_faces, ARRAY_SIZE( rm_map_view_faces ),
};

void rm_map_view_init( struct rm_map_view *view )
{
    view->vt_mv = rm_map_view_vtbl;
    winrt_obj_init_flat( &view->core, &rm_map_view_type, &view->vt_mv );
}

/* ------------------------------------------------------------------ */
/* parameterized-IID matching + IIterable/IIterator support            */
/* ------------------------------------------------------------------ */

BOOL param_iid_eq( REFIID iid, UINT32 count, ... )
{
    const WCHAR *elems[4];
    va_list ap;
    UINT32 i;
    GUID g;
    ROPARAMIIDHANDLE h;

    va_start( ap, count );
    for (i = 0; i < count && i < 4; i++) elems[i] = va_arg( ap, const WCHAR * );
    va_end( ap );
    if (FAILED( RoGetParameterizedTypeInstanceIID( count, elems, NULL, &g, &h ) )) return FALSE;
    return IsEqualGUID( iid, &g );
}

/* IKeyValuePair<HSTRING,HSTRING> [II 5][Key 6][Value 7] */
struct kv_pair_obj
{
    const void *vt_pair;
    struct winrt_obj core;
    const WCHAR *key;
    const WCHAR *value;
};
static void WINAPI kv_pair_obj_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct kv_pair_obj, core ) );
}
static inline struct kv_pair_obj *pair_from( void *iface ) { return (struct kv_pair_obj *)iface; }
static HRESULT WINAPI pair_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct kv_pair_obj *impl = pair_from( iface );

    TRACE( "pair_QueryInterface enter\n" );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 3, ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING ))
    {
        *out = &impl->vt_pair;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI pair_AddRef( void *iface ) { return winrt_obj_addref( &pair_from( iface )->core ); }
static ULONG WINAPI pair_Release( void *iface ) { return winrt_obj_release( &pair_from( iface )->core ); }
static HRESULT WINAPI pair_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI pair_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING, ELEM_CLASS_STRING };

    TRACE( "pair_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_KEYVALUEPAIR, L"`2", args, 2, n );
}
static HRESULT WINAPI pair_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI pair_Key( void *iface, HSTRING *v )
{
    struct kv_pair_obj *impl = pair_from( iface );
    TRACE( "kvpair_Key %s\n", debugstr_w( impl->key ) );
    return WindowsCreateString( impl->key, (UINT32)lstrlenW( impl->key ), v );
}
static HRESULT WINAPI pair_Value( void *iface, HSTRING *v )
{
    struct kv_pair_obj *impl = pair_from( iface );

    TRACE( "pair_Value enter\n" );
    return WindowsCreateString( impl->value, (UINT32)lstrlenW( impl->value ), v );
}
static const void *kv_pair_obj_vtbl[] =
{
    pair_QueryInterface, pair_AddRef, pair_Release, pair_GetIids, pair_GetRuntimeClassName, pair_GetTrustLevel,
    pair_Key, pair_Value,
};

static const struct winrt_flat_face_entry kv_pair_obj_faces[] =
{
    { NULL, offsetof( struct kv_pair_obj, vt_pair ) },
};
static const struct winrt_type kv_pair_obj_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2<System.String,System.String>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, kv_pair_obj_destroy, NULL, 0,
    kv_pair_obj_faces, ARRAY_SIZE( kv_pair_obj_faces ),
};

/* IKeyValuePair<HSTRING,IResourceMap*> */
struct rm_pair_obj
{
    const void *vt_pair;
    struct winrt_obj core;
    WCHAR *key;
    void *map;
};
static void WINAPI rm_pair_obj_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct rm_pair_obj, core ) );
}
static inline struct rm_pair_obj *rmpair_from( void *iface ) { return (struct rm_pair_obj *)iface; }
static HRESULT WINAPI rmpair_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct rm_pair_obj *impl = rmpair_from( iface );

    TRACE( "rmpair_QueryInterface enter\n" );
    if (!out) return E_POINTER;
    if (param_iid_eq( iid, 3, ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_RESOURCEMAP ))
    {
        *out = &impl->vt_pair;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI rmpair_AddRef( void *iface ) { return winrt_obj_addref( &rmpair_from( iface )->core ); }
static ULONG WINAPI rmpair_Release( void *iface ) { return winrt_obj_release( &rmpair_from( iface )->core ); }
static HRESULT WINAPI rmpair_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI rmpair_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR *args[] = { ELEM_CLASS_STRING, ELEM_RESOURCEMAP };

    TRACE( "rmpair_GetRuntimeClassName enter\n" );
    return param_class_name( ELEM_KEYVALUEPAIR, L"`2", args, 2, n );
}
static HRESULT WINAPI rmpair_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI rmpair_Key( void *iface, HSTRING *v )
{
    struct rm_pair_obj *impl = rmpair_from( iface );

    TRACE( "rmpair_Key enter\n" );
    return WindowsCreateString( impl->key, (UINT32)lstrlenW( impl->key ), v );
}
static HRESULT WINAPI rmpair_Value( void *iface, void **v )
{
    struct rm_pair_obj *impl = rmpair_from( iface );

    TRACE( "rmpair_Value enter\n" );
    *v = impl->map;
    return S_OK;
}
static const void *rm_pair_obj_vtbl[] =
{
    rmpair_QueryInterface, rmpair_AddRef, rmpair_Release, rmpair_GetIids, rmpair_GetRuntimeClassName, rmpair_GetTrustLevel,
    rmpair_Key, rmpair_Value,
};

static const struct winrt_flat_face_entry rm_pair_obj_faces[] =
{
    { NULL, offsetof( struct rm_pair_obj, vt_pair ) },
};
static const struct winrt_type rm_pair_obj_type =
{
    "Windows.Foundation.Collections.IKeyValuePair`2<System.String,Windows.ApplicationModel.Resources.Core.ResourceMap>",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, rm_pair_obj_destroy, NULL, 0,
    rm_pair_obj_faces, ARRAY_SIZE( rm_pair_obj_faces ),
};

/* IIterator<T> */
struct iterator
{
    const void *vt_it;
    struct winrt_obj core;
    UINT32 count;
    UINT32 idx;
    INT32 begun;
    UINT8 kind;   /* 0 string, 1 kvpair, 2 rm pair, 3 iface ptr */
    union
    {
        struct map_view *mv;
        struct rm_map_view *rmv;
        struct str_vector *sv;
        struct iface_vector *iv;
    } src;
};
static void WINAPI iterator_destroy( struct winrt_obj *obj )
{
    HeapFree( GetProcessHeap(), 0, CONTAINING_RECORD( obj, struct iterator, core ) );
}
static inline struct iterator *iter_from( void *iface ) { return (struct iterator *)iface; }

static HRESULT WINAPI iter_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct iterator *impl = iter_from( iface );
    BOOL ok = FALSE;

    TRACE( "iid %s\n", debugstr_guid( iid ) );
    if (!out) return E_POINTER;
    if (impl->kind == IT_IFACE)
    {
        *out = &impl->vt_it;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    switch (impl->kind)
    {
    case IT_STRING: ok = param_iid_eq( iid, 2, ELEM_ITERATOR L"`1", ELEM_STRING ); break;
    case IT_KVPAIR: ok = param_iid_eq( iid, 4, ELEM_ITERATOR L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_STRING ); break;
    case IT_RMPAIR: ok = param_iid_eq( iid, 4, ELEM_ITERATOR L"`1", ELEM_KEYVALUEPAIR L"`2", ELEM_STRING, ELEM_RESOURCEMAP ); break;
    }
    if (ok)
    {
        *out = &impl->vt_it;
        winrt_obj_addref( &impl->core );
        return S_OK;
    }
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI iter_AddRef( void *iface ) { return winrt_obj_addref( &iter_from( iface )->core ); }
static ULONG WINAPI iter_Release( void *iface ) { return winrt_obj_release( &iter_from( iface )->core ); }
static HRESULT WINAPI iter_GetIids( void *iface, ULONG *c, IID **i ) { return simple_get_iids( iface, c, i ); }
static HRESULT WINAPI iter_GetRuntimeClassName( void *iface, HSTRING *n )
{
    struct iterator *impl = iter_from( iface );
    static const WCHAR *ss[] = { ELEM_CLASS_STRING, ELEM_CLASS_STRING };
    static const WCHAR *sm[] = { ELEM_CLASS_STRING, ELEM_RESOURCEMAP };
    WCHAR inner[512];
    const WCHAR *args[1];

    TRACE( "iter_GetRuntimeClassName enter\n" );

    switch (impl->kind)
    {
    case IT_KVPAIR:
        format_param_class( inner, ARRAYSIZE( inner ), ELEM_KEYVALUEPAIR, L"`2", ss, 2 );
        args[0] = inner;
        break;
    case IT_RMPAIR:
        format_param_class( inner, ARRAYSIZE( inner ), ELEM_KEYVALUEPAIR, L"`2", sm, 2 );
        args[0] = inner;
        break;
    case IT_IFACE:
        args[0] = elem_class_name( impl->src.iv->elem );
        break;
    default:  /* IT_STRING */
        args[0] = ELEM_CLASS_STRING;
        break;
    }
    return param_class_name( ELEM_ITERATOR, L"`1", args, 1, n );
}
static HRESULT WINAPI iter_GetTrustLevel( void *iface, INT32 *t ) { return get_trust_base( iface, t ); }
static HRESULT WINAPI iter_MoveNext( void *iface, INT32 *result )
{
    struct iterator *impl = iter_from( iface );
    UINT32 next;
    TRACE( "iter_MoveNext kind %u idx %u/%u\n", impl->kind, impl->idx, impl->count );
    if (!result) return E_POINTER;
    next = impl->begun ? impl->idx + 1 : 0;
    impl->begun = 1;
    if (next < impl->count) { impl->idx = next; *result = TRUE; }
    else { impl->idx = impl->count; *result = FALSE; }
    return S_OK;
}
static HRESULT WINAPI iter_HasCurrent( void *iface, INT32 *result )
{
    struct iterator *impl = iter_from( iface );
    TRACE( "iter_HasCurrent kind %u begun %u idx %u/%u\n", impl->kind, impl->begun, impl->idx, impl->count );
    if (!result) return E_POINTER;
    *result = impl->begun && impl->idx < impl->count;
    return S_OK;
}
static HRESULT WINAPI iter_GetCurrent_String( void *iface, HSTRING *v )
{
    struct iterator *impl = iter_from( iface );
    TRACE( "iter_GetCurrent_String kind %u begun %u idx %u/%u\n", impl->kind, impl->begun, impl->idx, impl->count );
    if (impl->kind != IT_STRING || !impl->begun || impl->idx >= impl->count) return E_ILLEGAL_METHOD_CALL;
    return WindowsCreateString( WindowsGetStringRawBuffer( impl->src.sv->items[impl->idx], NULL ),
                                WindowsGetStringLen( impl->src.sv->items[impl->idx] ), v );
}
static HRESULT iter_pair_at( struct iterator *impl, void **v )
{
    if (impl->kind == IT_KVPAIR)
    {
        struct kv_pair_obj *p = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*p) );
        if (!p) return E_OUTOFMEMORY;
        p->vt_pair = kv_pair_obj_vtbl;
        winrt_obj_init_flat( &p->core, &kv_pair_obj_type, &p->vt_pair );
        p->key = impl->src.mv->pairs[impl->idx].key;
        p->value = impl->src.mv->pairs[impl->idx].value;
        TRACE( "iter_GetCurrent_Pair kvpair idx %u key %s\n", impl->idx, debugstr_w( p->key ) );
        *v = &p->vt_pair;
        return S_OK;
    }
    if (impl->kind == IT_RMPAIR)
    {
        struct rm_pair_obj *p = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*p) );
        if (!p) return E_OUTOFMEMORY;
        p->vt_pair = rm_pair_obj_vtbl;
        winrt_obj_init_flat( &p->core, &rm_pair_obj_type, &p->vt_pair );
        p->key = impl->src.rmv->entries[impl->idx].key;
        p->map = impl->src.rmv->entries[impl->idx].map;
        *v = &p->vt_pair;
        return S_OK;
    }
    /* IT_IFACE */
    {
        void *item = impl->src.iv->items[impl->idx];
        void *vt = ((void **)item)[0];
        return ((HRESULT (STDMETHODCALLTYPE *)(void *, REFIID, void **))((void **)vt)[0])
               (item, &IID_IInspectable, v);
    }
}
static HRESULT WINAPI iter_GetCurrent_Pair( void *iface, void **v )
{
    struct iterator *impl = iter_from( iface );
    TRACE( "iter_GetCurrent_Pair kind %u begun %u idx %u/%u\n", impl->kind, impl->begun, impl->idx, impl->count );
    if (!impl->begun || impl->idx >= impl->count) return E_ILLEGAL_METHOD_CALL;
    return iter_pair_at( impl, v );
}
static HRESULT WINAPI iter_GetMany_String( void *iface, UINT32 size, HSTRING *items, UINT32 *count )
{
    struct iterator *impl = iter_from( iface );
    UINT32 n, i;

    TRACE( "iter_GetMany kind %u idx %u/%u size %u\n", impl->kind, impl->idx, impl->count, size );
    if (!count) return E_POINTER;
    if (size && !items) return E_POINTER;
    if (!impl->begun && impl->count)
    {
        impl->begun = 1;
        impl->idx = 0;
    }
    n = (impl->idx < impl->count) ? impl->count - impl->idx : 0;
    if (n > size) n = size;
    for (i = 0; i < n; i++)
        WindowsDuplicateString( impl->src.sv->items[impl->idx + i], items + i );
    impl->idx += n;
    *count = n;
    return S_OK;
}
static HRESULT WINAPI iter_GetMany_Pair( void *iface, UINT32 size, void **items, UINT32 *count )
{
    struct iterator *impl = iter_from( iface );
    UINT32 n, i;

    TRACE( "iter_GetMany kind %u idx %u/%u size %u\n", impl->kind, impl->idx, impl->count, size );
    if (!count) return E_POINTER;
    if (size && !items) return E_POINTER;
    if (!impl->begun && impl->count)
    {
        impl->begun = 1;
        impl->idx = 0;
    }
    n = (impl->idx < impl->count) ? impl->count - impl->idx : 0;
    if (n > size) n = size;
    for (i = 0; i < n; i++)
    {
        if (FAILED( iter_pair_at( impl, items + i )))
        {
            *count = i;
            return S_OK;
        }
        impl->idx++;
    }
    *count = n;
    return S_OK;
}
static const void *iterator_string_vtbl[] =
{
    iter_QueryInterface, iter_AddRef, iter_Release, iter_GetIids, iter_GetRuntimeClassName, iter_GetTrustLevel,
    iter_GetCurrent_String, iter_HasCurrent, iter_MoveNext, iter_GetMany_String,
};
static const void *iterator_pair_vtbl[] =
{
    iter_QueryInterface, iter_AddRef, iter_Release, iter_GetIids, iter_GetRuntimeClassName, iter_GetTrustLevel,
    iter_GetCurrent_Pair, iter_HasCurrent, iter_MoveNext, iter_GetMany_Pair,
};

static const struct winrt_flat_face_entry iterator_faces[] =
{
    { NULL, offsetof( struct iterator, vt_it ) },
};
static const struct winrt_type iterator_type =
{
    "Windows.Foundation.Collections.IIterator`1",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, iterator_destroy, NULL, 0,
    iterator_faces, ARRAY_SIZE( iterator_faces ),
};

static struct iterator *iter_new( UINT8 kind, void *src, UINT32 count, const void *vtbl )
{
    struct iterator *it = HeapAlloc( GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(*it) );
    if (!it) return NULL;
    it->vt_it = vtbl;
    winrt_obj_init_flat( &it->core, &iterator_type, &it->vt_it );
    it->count = count;
    it->kind = kind;
    it->src.mv = (struct map_view *)src;
    return it;
}

static HRESULT WINAPI svv_First( void *iface, void **first )
{
    struct str_vector *impl;
    struct iterator *it;

    TRACE( "svv_First\n" );
    if (!first) return E_POINTER;
    impl = svv_from( iface );
    it = iter_new( IT_STRING, impl, impl->count, iterator_string_vtbl );
    if (!it) return E_OUTOFMEMORY;
    *first = &it->vt_it;
    return S_OK;
}

static HRESULT WINAPI ov_First( void *iface, void **first )
{
    struct str_vector *impl;
    struct iterator *it;

    TRACE( "ov_First\n" );
    if (!first) return E_POINTER;
    impl = ov_from( iface );
    it = iter_new( IT_STRING, impl, impl->count, iterator_string_vtbl );
    if (!it) return E_OUTOFMEMORY;
    *first = &it->vt_it;
    return S_OK;
}

static HRESULT WINAPI ivv_First( void *iface, void **first )
{
    struct iface_vector *impl;
    struct iterator *it;

    TRACE( "ivv_First enter\n" );
    if (!first) return E_POINTER;
    impl = ivv_from( iface );
    it = iter_new( IT_IFACE, impl, impl->count, iterator_pair_vtbl );
    if (!it) return E_OUTOFMEMORY;
    *first = &it->vt_it;
    return S_OK;
}

static HRESULT WINAPI mv_First( void *iface, void **first )
{
    struct map_view *impl;
    struct iterator *it;

    if (!first) return E_POINTER;
    impl = mv_from( iface );
    TRACE( "First\n" );
    it = iter_new( IT_KVPAIR, impl, impl->count, iterator_pair_vtbl );
    if (!it) return E_OUTOFMEMORY;
    *first = &it->vt_it;
    return S_OK;
}

static HRESULT WINAPI rmv_First( void *iface, void **first )
{
    struct rm_map_view *impl;
    struct iterator *it;

    TRACE( "rmv_First enter\n" );
    if (!first) return E_POINTER;
    impl = rmv_from( iface );
    it = iter_new( IT_RMPAIR, impl, impl->count, iterator_pair_vtbl );
    if (!it) return E_OUTOFMEMORY;
    *first = &it->vt_it;
    return S_OK;
}

/* ------------------------------------------------------------------ */
/* default qualifiers & builtin main-resource-map content              */
/* ------------------------------------------------------------------ */

struct kv_pair default_qualifiers[12] =
{
    { L"Language", L"en-US" },
    { L"Scale", L"100" },
    { L"Contrast", L"standard" },
    { L"HomeRegion", L"001" },
    { L"TargetSize", L"unscaled" },
    { L"DXLanguage", L"full" },
    { L"LayoutDirection", L"LTR" },
    { L"AltForm", L"uninstalled" },
    { L"UserLanguage", L"en-US" },
    { L"UserHomeRegion", L"001" },
    { L"UserLocaleName", L"en-US" },
    { L"DeviceFamily", L"Windows.Desktop" },
};

void get_device_family( WCHAR *buf, DWORD cch )
{
    HKEY hkey;

    lstrcpynW( buf, L"Windows.Desktop", cch );
    if (RegOpenKeyExW( HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion",
                       0, KEY_READ, &hkey ) == ERROR_SUCCESS)
    {
        DWORD type = 0, size = cch * sizeof(WCHAR);
        if (RegQueryValueExW( hkey, L"DeviceFamily", NULL, &type, (BYTE *)buf, &size ) != ERROR_SUCCESS
            || type != REG_SZ)
            lstrcpynW( buf, L"Windows.Desktop", cch );
        RegCloseKey( hkey );
    }
}

const pri_qual *default_pri_ctx( UINT32 *count )
{
    *count = ARRAYSIZE( default_qualifiers );
    return (const pri_qual *)default_qualifiers;
}

static const struct builtin_value bv_app[] =
{
    { L"en-US", L"App", TRUE },
    { L"en",     L"App", FALSE },
};
static const struct builtin_value bv_resources[] =
{
    { L"en-US", L"App resources", TRUE },
    { L"en",     L"App resources", FALSE },
};
static const struct builtin_value bv_standard[] =
{
    { L"en-US", L"Standard", TRUE },
    { L"en",     L"Standard", FALSE },
};

static const struct builtin_entry builtin_entries[] =
{
    { L"App",                  L"App",      L"",          bv_app,        ARRAYSIZE( bv_app ) },
    { L"Resources",            L"Resources", L"",         bv_resources,  ARRAYSIZE( bv_resources ) },
    { L"Standard",             L"Standard", L"",          bv_standard,   ARRAYSIZE( bv_standard ) },
    { L"Title",                L"Title",    L"",          bv_app,        ARRAYSIZE( bv_app ) },
    { L"Resources/App",        L"App",      L"Resources", bv_app,        ARRAYSIZE( bv_app ) },
    { L"Resources/Standard",   L"Standard", L"Resources", bv_standard,   ARRAYSIZE( bv_standard ) },
    { L"Resources/Title",      L"Title",    L"Resources", bv_app,        ARRAYSIZE( bv_app ) },
};

/* First '/', else the earliest '\\', else NULL: matches the original two-pass
 * wcschr lookup with a single scan of the key. */
static const WCHAR *builtin_sep( const WCHAR *key )
{
    const WCHAR *p = key, *backslash = NULL;

    while (*p)
    {
        if (*p == L'/') return p;
        if (!backslash && *p == L'\\') backslash = p;
        p++;
    }
    return backslash;
}

static const WCHAR *builtin_tail( const WCHAR *key )
{
    const WCHAR *sep = builtin_sep( key );

    return sep ? sep + 1 : key;
}

const struct builtin_entry *builtin_find( const WCHAR *key )
{
    const WCHAR *tail;
    UINT32 i;

    if (!key || !key[0]) return NULL;
    for (i = 0; i < ARRAYSIZE( builtin_entries ); i++)
        if (!lstrcmpiW( builtin_entries[i].key, key )) return &builtin_entries[i];
    tail = builtin_tail( key );
    for (i = 0; i < ARRAYSIZE( builtin_entries ); i++)
        if (!lstrcmpiW( builtin_entries[i].tail, tail ))
            return &builtin_entries[i];
    return NULL;
}

const WCHAR *builtin_ctx_lang( const pri_qual *ctx, UINT32 ctxcount )
{
    UINT32 i;

    for (i = 0; i < ctxcount; i++)
        if (!lstrcmpiW( ctx[i].name, L"Language" )) return ctx[i].value;
    return NULL;
}

const struct builtin_value *builtin_pick( const struct builtin_entry *entry, const WCHAR *lang )
{
    const struct builtin_value *fallback = NULL;
    UINT32 i, len;

    if (!entry->count) return NULL;
    if (lang && lang[0])
    {
        for (i = 0; i < entry->count; i++)
            if (!lstrcmpiW( entry->values[i].lang, lang )) return &entry->values[i];
        len = lstrlenW( lang );
        for (i = 0; i < entry->count; i++)
        {
            const WCHAR *cand = entry->values[i].lang;
            UINT32 n = lstrlenW( cand ), j;

            if (n >= len) continue;
            for (j = 0; j < n; j++)
                if (towlower( cand[j] ) != towlower( lang[j] )) break;
            if (j != n) continue;
            if (lang[n] != L'-') continue;
            return &entry->values[i];
        }
    }
    for (i = 0; i < entry->count; i++)
        if (entry->values[i].is_default) return &entry->values[i];
    return fallback ? fallback : &entry->values[0];
}

static void builtin_scope( const WCHAR *key, WCHAR *buf, DWORD len )
{
    const WCHAR *sep = builtin_sep( key );

    if (!sep) { buf[0] = 0; return; }
    lstrcpynW( buf, key, (DWORD)(sep - key) + 1 );
}

const struct builtin_entry *builtin_at( const WCHAR *prefix, UINT32 index, WCHAR *name_buf, DWORD name_len )
{
    WCHAR scope[256];
    UINT32 i, n = 0;

    builtin_scope( prefix ? prefix : L"", scope, ARRAYSIZE( scope ));
    for (i = 0; i < ARRAYSIZE( builtin_entries ); i++)
    {
        if (lstrcmpiW( builtin_entries[i].scope, scope )) continue;
        if (n++ != index) continue;
        if (name_buf && name_len) lstrcpynW( name_buf, builtin_entries[i].tail, name_len );
        return &builtin_entries[i];
    }
    return NULL;
}

UINT32 builtin_map_count( const WCHAR *prefix )
{
    UINT32 n = 0;

    while (builtin_at( prefix, n, NULL, 0 )) n++;
    return n;
}

/* ------------------------------------------------------------------ */
/* IReferenceTracker (IID {11d3b13a-...})                              */
/* ------------------------------------------------------------------ */

struct ref_tracker_manager
{
    const void *vt_manager;
    struct winrt_obj core;
    void *host;
    LONG cycles;
    LONG walks;
    LONG walk_failed;
};

static inline struct ref_tracker *tracker_from( void *iface ) { return (struct ref_tracker *)iface; }
static inline void *vtbl_slot( void *iface, int idx ) { return ((void **)(*(void **)iface))[idx]; }
static inline ULONG owner_addref( void *owner ) { return ((ULONG (WINAPI *)(void *))vtbl_slot( owner, 1 ))( owner ); }
static inline void *tracker_owner( struct ref_tracker *impl ) { return (char *)impl - impl->primary_off; }
static inline int tracker_owner_valid( struct ref_tracker *impl )
{
    void *owner = tracker_owner( impl );
    return owner && owner != (void *)impl;
}

static HRESULT WINAPI rt_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct ref_tracker *impl = tracker_from( iface );
    void *owner = tracker_owner( impl );

    TRACE( "rt_QueryInterface enter\n" );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = &impl->vt_tracker;
        if (tracker_owner_valid( impl )) owner_addref( owner );
        return S_OK;
    }
    if (!tracker_owner_valid( impl ))
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    return ((HRESULT (WINAPI *)(void *, REFIID, void **))vtbl_slot( owner, 0 ))( owner, iid, out );
}
static ULONG WINAPI rt_AddRef( void *iface )
{
    struct ref_tracker *impl = tracker_from( iface );
    return tracker_owner_valid( impl ) ? owner_addref( tracker_owner( impl ) ) : 2;
}
static ULONG WINAPI rt_Release( void *iface )
{
    struct ref_tracker *impl = tracker_from( iface );
    if (!tracker_owner_valid( impl )) return 1;
    return ((ULONG (WINAPI *)(void *))vtbl_slot( tracker_owner( impl ), 2 ))( tracker_owner( impl ) );
}
static HRESULT WINAPI rt_ConnectFromTrackerSource( void *iface )
{
    struct ref_tracker *impl = tracker_from( iface );
    TRACE( "%p: tracker source connected\n", impl );
    InterlockedIncrement( &impl->sources );
    return S_OK;
}
static HRESULT WINAPI rt_DisconnectFromTrackerSource( void *iface )
{
    struct ref_tracker *impl = tracker_from( iface );
    TRACE( "%p: tracker source disconnected\n", impl );
    if (InterlockedDecrement( &impl->sources ) < 0) InterlockedIncrement( &impl->sources );
    return S_OK;
}
static HRESULT WINAPI rt_FindTrackerTargets( void *iface, void *callback )
{
    TRACE( "rt_FindTrackerTargets enter\n" );

    if (!callback) return E_POINTER;
    return S_OK;
}

static const void *rc_manager_vtbl[];
static struct ref_tracker_manager rc_tracker_manager;

static HRESULT WINAPI rt_GetReferenceTrackerManager( void *iface, void **manager )
{
    TRACE( "rt_GetReferenceTrackerManager enter\n" );

    if (!manager) return E_POINTER;
    *manager = &rc_tracker_manager.vt_manager;
    winrt_obj_addref( &rc_tracker_manager.core );
    return S_OK;
}

static HRESULT WINAPI mgr_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct ref_tracker_manager *impl = (struct ref_tracker_manager *)iface;

    TRACE( "mgr_QueryInterface enter\n" );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI mgr_AddRef( void *iface )
{
    return winrt_obj_addref( &((struct ref_tracker_manager *)iface)->core );
}
static ULONG WINAPI mgr_Release( void *iface )
{
    return winrt_obj_release( &((struct ref_tracker_manager *)iface)->core );
}
static HRESULT WINAPI mgr_ReferenceTrackingStarted( void *iface )
{
    struct ref_tracker_manager *impl = (struct ref_tracker_manager *)iface;
    TRACE( "%p: reference tracking started\n", impl );
    InterlockedIncrement( &impl->cycles );
    return S_OK;
}
static HRESULT WINAPI mgr_FindTrackerTargetsCompleted( void *iface, int walk_failed )
{
    struct ref_tracker_manager *impl = (struct ref_tracker_manager *)iface;

    TRACE( "mgr_FindTrackerTargetsCompleted enter\n" );
    InterlockedIncrement( &impl->walks );
    impl->walk_failed = walk_failed;
    return S_OK;
}
static HRESULT WINAPI mgr_ReferenceTrackingCompleted( void *iface )
{
    TRACE( "%p: reference tracking completed\n", (struct ref_tracker_manager *)iface );
    return S_OK;
}
static HRESULT WINAPI mgr_SetReferenceTrackerHost( void *iface, void *host )
{
    struct ref_tracker_manager *impl = (struct ref_tracker_manager *)iface;

    TRACE( "mgr_SetReferenceTrackerHost enter\n" );

    if (!host) return E_POINTER;
    if (!impl->host)
    {
        owner_addref( host );
        impl->host = host;
    }
    return S_OK;
}
static const void *rc_manager_vtbl[] =
{
    mgr_QueryInterface, mgr_AddRef, mgr_Release,
    mgr_ReferenceTrackingStarted, mgr_FindTrackerTargetsCompleted,
    mgr_ReferenceTrackingCompleted, mgr_SetReferenceTrackerHost,
};

static const struct winrt_flat_face_entry ref_tracker_manager_faces[] =
{
    { &IID_IReferenceTrackerManager_g, offsetof( struct ref_tracker_manager, vt_manager ) },
};
static const struct winrt_type ref_tracker_manager_type =
{
    "Windows.ApplicationModel.Resources.Core.ReferenceTrackerManager",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    ref_tracker_manager_faces, ARRAY_SIZE( ref_tracker_manager_faces ),
};

static struct ref_tracker_manager rc_tracker_manager;

void pri_core_object_init( void )
{
    rc_tracker_manager.vt_manager = rc_manager_vtbl;
    winrt_obj_init_flat( &rc_tracker_manager.core, &ref_tracker_manager_type,
                         &rc_tracker_manager.vt_manager );
}
static HRESULT WINAPI rt_AddRefFromTrackerSource( void *iface )
{
    TRACE( "rt_AddRefFromTrackerSource enter\n" );

    InterlockedIncrement( &tracker_from( iface )->ext_refs );
    return S_OK;
}
static HRESULT WINAPI rt_ReleaseFromTrackerSource( void *iface )
{
    struct ref_tracker *impl = tracker_from( iface );

    TRACE( "rt_ReleaseFromTrackerSource enter\n" );
    if (InterlockedDecrement( &impl->ext_refs ) < 0) InterlockedIncrement( &impl->ext_refs );
    return S_OK;
}
static HRESULT WINAPI rt_PegFromTrackerSource( void *iface )
{
    TRACE( "rt_PegFromTrackerSource enter\n" );

    InterlockedIncrement( &tracker_from( iface )->pegs );
    return S_OK;
}
static HRESULT WINAPI rt_Find_Noop( void *iface, void *callback ) { return S_OK; }

/* The MCG flat slots ([obj + 8k], see struct ref_tracker).  k5 uses a real
 * no-writer no-op: RCWWalker may pass an uninitialized callback register and
 * an E_POINTER would surface as a managed failfast.  k6 hands back the
 * module's IReferenceTrackerManager, whose vtbl[1] (AddRef) and vtbl[6]
 * (SetReferenceTrackerHost) are the two slots RCWWalker calls next. */
void rc_tracker_init_flat( struct ref_tracker *impl )
{
    impl->flat_addref      = rt_AddRef;
    impl->flat_release     = rt_Release;
    impl->flat_connect     = rt_ConnectFromTrackerSource;
    impl->flat_disconnect  = rt_DisconnectFromTrackerSource;
    impl->flat_find        = rt_Find_Noop;
    impl->flat_get_manager = rt_GetReferenceTrackerManager;
    impl->flat_addref_src  = rt_AddRefFromTrackerSource;
    impl->flat_release_src = rt_ReleaseFromTrackerSource;
    impl->flat_peg         = rt_PegFromTrackerSource;
}

const void *rc_tracker_vtbl[] =
{
    rt_QueryInterface, rt_AddRef, rt_Release,
    rt_ConnectFromTrackerSource, rt_DisconnectFromTrackerSource, rt_FindTrackerTargets,
    rt_GetReferenceTrackerManager, rt_AddRefFromTrackerSource, rt_ReleaseFromTrackerSource,
    rt_PegFromTrackerSource,
};
