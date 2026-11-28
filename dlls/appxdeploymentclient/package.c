/* WinRT Windows.Management.Deployment.PackageManager Implementation
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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
#include "wine/debug.h"

#include <stdio.h>
#include <stdlib.h>

#include "winreg.h"
#include "objbase.h"
#include "ole2.h"
#include "appmodel.h"
#include "weakreference.h"
#include <xmllite.h>

static const GUID IID_IWeakReference_local =
    { 0x00000037, 0x0000, 0x0000, {0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46} };
static const GUID IID_IWeakReferenceSource_local =
    { 0x00000038, 0x0000, 0x0000, {0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46} };
static const GUID IID_IPackage4_local =
    { 0x65aed1ae, 0xb95b, 0x450c, {0x88,0x2b,0x62,0x55,0x18,0x7f,0x39,0x7e} };

WINE_DEFAULT_DEBUG_CHANNEL(appx);

#ifndef E_NOT_FOUND
#define E_NOT_FOUND MAKE_HRESULT( SEVERITY_ERROR, 0x87, 0x490 ) /* 0x80070490 */
#endif

LONG WINAPI PackageFamilyNameFromFullName( const WCHAR *full_name, UINT32 *length, WCHAR *family_name );
extern BOOL appx_derive_publisher_id( const WCHAR *publisher, WCHAR *out, DWORD cch );

/*
 * RegisterPackageAsync's deployment, minimal ladder.
 *
 * Windows copies a staged package into the per-user package root and records
 * the deployment in the StateRepository; here the staged directory is the
 * install directory (no copy), and the record is kernelbase's registration:
 * Packages\<FullName> under the AppModel key, HKCU (the per-user deployment,
 * see dlls/kernelbase/version.c). The FullName of a staged package is the
 * staged directory's name; the family name is that name without the publisher
 * token, which is how the registration is indexed by the identity APIs.
 *
 * The operation is born completed: the deployment happened synchronously, and
 * a completed IAsyncOperationWithProgress answers GetResults from birth.
 */

struct deployment_result
{
    IDeploymentResult IDeploymentResult_iface;
    LONG ref;
};

static inline struct deployment_result *impl_from_IDeploymentResult( IDeploymentResult *iface )
{
    return CONTAINING_RECORD( iface, struct deployment_result, IDeploymentResult_iface );
}

static HRESULT WINAPI deployment_result_QueryInterface( IDeploymentResult *iface, REFIID iid, void **out )
{
    struct deployment_result *impl = impl_from_IDeploymentResult( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IDeploymentResult ))
    {
        *out = &impl->IDeploymentResult_iface;
        IDeploymentResult_AddRef( *out );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI deployment_result_AddRef( IDeploymentResult *iface )
{
    struct deployment_result *impl = impl_from_IDeploymentResult( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI deployment_result_Release( IDeploymentResult *iface )
{
    struct deployment_result *impl = impl_from_IDeploymentResult( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI deployment_result_GetIids( IDeploymentResult *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI deployment_result_GetRuntimeClassName( IDeploymentResult *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Management.Deployment.DeploymentResult";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI deployment_result_GetTrustLevel( IDeploymentResult *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI deployment_result_get_ErrorText( IDeploymentResult *iface, HSTRING *text )
{
    *text = NULL;
    return S_OK;
}

static HRESULT WINAPI deployment_result_get_ActivityId( IDeploymentResult *iface, GUID *activity )
{
    memset( activity, 0, sizeof(*activity) );
    return S_OK;
}

static HRESULT WINAPI deployment_result_get_ExtendedErrorCode( IDeploymentResult *iface, HRESULT *hr )
{
    *hr = S_OK;
    return S_OK;
}

static const struct IDeploymentResultVtbl deployment_result_vtbl =
{
    deployment_result_QueryInterface,
    deployment_result_AddRef,
    deployment_result_Release,
    deployment_result_GetIids,
    deployment_result_GetRuntimeClassName,
    deployment_result_GetTrustLevel,
    deployment_result_get_ErrorText,
    deployment_result_get_ActivityId,
    deployment_result_get_ExtendedErrorCode,
};

struct register_async_op
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress iface;
    IAsyncInfo IAsyncInfo_iface;
    struct deployment_result *result;
    IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *completed;
    IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress *progress;
    LONG ref;
    ULONG id;
};

static inline struct register_async_op *impl_from_IAsyncOperationWithProgress(
        IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface )
{
    return CONTAINING_RECORD( iface, struct register_async_op, iface );
}

static inline struct register_async_op *impl_from_IAsyncInfo( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct register_async_op, IAsyncInfo_iface );
}

static HRESULT WINAPI async_op_QueryInterface( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        REFIID iid, void **out )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );

    TRACE( "iid %s, out %p.\n", debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress ))
    {
        *out = &impl->iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->IAsyncInfo_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI async_op_AddRef( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI async_op_Release( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->completed)
            IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress_Release( impl->completed );
        if (impl->progress)
            IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress_Release( impl->progress );
        IDeploymentResult_Release( &impl->result->IDeploymentResult_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI async_op_GetIids( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI async_op_GetRuntimeClassName( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.IAsyncOperationWithProgress`2<Windows.Management.Deployment.DeploymentResult, Windows.Management.Deployment.DeploymentProgress>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI async_op_GetTrustLevel( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI async_op_put_Progress( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress *handler )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );

    if (impl->progress)
        IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress_Release( impl->progress );
    impl->progress = handler;
    if (handler) IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress_AddRef( handler );
    return S_OK;
}

static HRESULT WINAPI async_op_get_Progress( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress **handler )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );

    if ((*handler = impl->progress))
        IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress_AddRef( *handler );
    return S_OK;
}

static HRESULT WINAPI async_op_put_Completed( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress *handler )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );

    if (impl->completed)
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress_Release( impl->completed );
    impl->completed = handler;
    if (handler)
    {
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress_AddRef( handler );
        /* born completed: the handler of a completed operation fires at once */
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress_Invoke( handler, iface,
                Completed );
    }
    return S_OK;
}

static HRESULT WINAPI async_op_get_Completed( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress **handler )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );

    if ((*handler = impl->completed))
        IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress_AddRef( *handler );
    return S_OK;
}

static HRESULT WINAPI async_op_GetResults( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *iface,
        IDeploymentResult **results )
{
    struct register_async_op *impl = impl_from_IAsyncOperationWithProgress( iface );

    if (!results) return E_INVALIDARG;
    *results = &impl->result->IDeploymentResult_iface;
    IDeploymentResult_AddRef( *results );
    return S_OK;
}

static const struct IAsyncOperationWithProgress_DeploymentResult_DeploymentProgressVtbl async_op_vtbl =
{
    async_op_QueryInterface,
    async_op_AddRef,
    async_op_Release,
    async_op_GetIids,
    async_op_GetRuntimeClassName,
    async_op_GetTrustLevel,
    async_op_put_Progress,
    async_op_get_Progress,
    async_op_put_Completed,
    async_op_get_Completed,
    async_op_GetResults,
};

static HRESULT WINAPI asyncinfo_QueryInterface( IAsyncInfo *iface, REFIID iid, void **out )
{
    struct register_async_op *impl = impl_from_IAsyncInfo( iface );

    return IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress_QueryInterface( &impl->iface, iid, out );
}

static ULONG WINAPI asyncinfo_AddRef( IAsyncInfo *iface )
{
    struct register_async_op *impl = impl_from_IAsyncInfo( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI asyncinfo_Release( IAsyncInfo *iface )
{
    struct register_async_op *impl = impl_from_IAsyncInfo( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        if (impl->completed)
            IAsyncOperationWithProgressCompletedHandler_DeploymentResult_DeploymentProgress_Release( impl->completed );
        if (impl->progress)
            IAsyncOperationProgressHandler_DeploymentResult_DeploymentProgress_Release( impl->progress );
        IDeploymentResult_Release( &impl->result->IDeploymentResult_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI asyncinfo_GetIids( IAsyncInfo *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI asyncinfo_GetRuntimeClassName( IAsyncInfo *iface, HSTRING *name )
{
    return async_op_GetRuntimeClassName( (IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *)iface, name );
}

static HRESULT WINAPI asyncinfo_GetTrustLevel( IAsyncInfo *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI asyncinfo_get_Id( IAsyncInfo *iface, UINT32 *id )
{
    struct register_async_op *impl = impl_from_IAsyncInfo( iface );

    *id = impl->id;
    return S_OK;
}

static HRESULT WINAPI asyncinfo_get_Status( IAsyncInfo *iface, AsyncStatus *status )
{
    *status = Completed;
    return S_OK;
}

static HRESULT WINAPI asyncinfo_get_ErrorCode( IAsyncInfo *iface, HRESULT *hr )
{
    *hr = S_OK;
    return S_OK;
}

static HRESULT WINAPI asyncinfo_Cancel( IAsyncInfo *iface )
{
    return S_OK;
}

static HRESULT WINAPI asyncinfo_Close( IAsyncInfo *iface )
{
    return S_OK;
}

static const struct IAsyncInfoVtbl asyncinfo_vtbl =
{
    asyncinfo_QueryInterface,
    asyncinfo_AddRef,
    asyncinfo_Release,
    /* IInspectable methods */
    asyncinfo_GetIids,
    asyncinfo_GetRuntimeClassName,
    asyncinfo_GetTrustLevel,
    /* IAsyncInfo methods */
    asyncinfo_get_Id,
    asyncinfo_get_Status,
    asyncinfo_get_ErrorCode,
    asyncinfo_Cancel,
    asyncinfo_Close,
};

static HRESULT register_async_op_create( IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **out )
{
    static LONG next_id;
    struct register_async_op *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->iface.lpVtbl = &async_op_vtbl;
    impl->IAsyncInfo_iface.lpVtbl = &asyncinfo_vtbl;
    impl->ref = 1;
    impl->id = InterlockedIncrement( &next_id );
    if (!(impl->result = calloc( 1, sizeof(*impl->result) )))
    {
        free( impl );
        return E_OUTOFMEMORY;
    }
    impl->result->IDeploymentResult_iface.lpVtbl = &deployment_result_vtbl;
    impl->result->ref = 1;
    *out = &impl->iface;
    return S_OK;
}

/* Register package by parsing manifest and populating AppModel and WinRT registries */
static HRESULT register_staged_package( const WCHAR *path )
{
    return AppxRegisterPackageManifest( path );
}

static HRESULT register_package_from_uri( IUriRuntimeClass *uri )
{
    WCHAR path[1024];
    HSTRING str = NULL;
    const WCHAR *buffer;
    SIZE_T len;
    HRESULT hr;

    if (!uri) return E_INVALIDARG;

    /* the staged directory arrives as a file: URI; Path is its local path
     * (this tree's IUriRuntimeClass; see wintypes/uri.c) */
    if (FAILED( (hr = IUriRuntimeClass_get_Path( uri, &str ) ) )) return hr;
    if (!(buffer = WindowsGetStringRawBuffer( str, NULL )))
    {
        WindowsDeleteString( str );
        return E_INVALIDARG;
    }
    lstrcpynW( path, buffer, ARRAY_SIZE(path) );
    WindowsDeleteString( str );
    if (path[0] == L'/' && ((path[1] >= L'A' && path[1] <= L'Z') || (path[1] >= L'a' && path[1] <= L'z')) && path[2] == L':')
        memmove( path, path + 1, lstrlenW( path ) * sizeof(WCHAR) );
    for (SIZE_T k = 0; path[k]; k++) if (path[k] == L'/') path[k] = L'\\';
    len = lstrlenW( path );
    while (len && (path[len - 1] == L'\\' || path[len - 1] == L'/')) path[--len] = 0;  /* tolerate a trailing separator */
    if (!path[0]) return E_INVALIDARG;

    if (GetFileAttributesW( path ) == INVALID_FILE_ATTRIBUTES)
    {
        HSTRING raw = NULL;
        if (SUCCEEDED( IUriRuntimeClass_get_RawUri( uri, &raw ) ) && raw)
        {
            const WCHAR *rb = WindowsGetStringRawBuffer( raw, NULL );
            TRACE( "RawUri=%s\n", debugstr_w( rb ) );
            if (rb && !wcsnicmp( rb, L"file:///", 8 ))
            {
                SIZE_T k;
                lstrcpynW( path, rb + 8, ARRAY_SIZE(path) );
                for (k = 0; path[k]; k++) if (path[k] == L'/') path[k] = L'\\';
            }
            else if (rb && !wcsnicmp( rb, L"file://", 7 ) && rb[7] && rb[8] == L':')
            {
                SIZE_T k;
                lstrcpynW( path, rb + 7, ARRAY_SIZE(path) );
                for (k = 0; path[k]; k++) if (path[k] == L'/') path[k] = L'\\';
            }
            WindowsDeleteString( raw );
        }
        if (GetFileAttributesW( path ) == INVALID_FILE_ATTRIBUTES && path[0] == L'\\' && path[1] != L'\\')
        {
            WCHAR cpath[1024];
            swprintf( cpath, ARRAY_SIZE(cpath), L"C:%s", path );
            if (GetFileAttributesW( cpath ) != INVALID_FILE_ATTRIBUTES)
                lstrcpynW( path, cpath, ARRAY_SIZE(path) );
        }
    }

    {
        DWORD attrs = GetFileAttributesW( path );
        TRACE( "resolved path=%s attrs=%08lx\n", debugstr_w(path), attrs );
        if (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY))
        {
            const WCHAR *dot = wcsrchr( path, L'.' );
            if (dot && (!wcsicmp( dot, L".msix" ) || !wcsicmp( dot, L".appx" ) ||
                        !wcsicmp( dot, L".msixbundle" ) || !wcsicmp( dot, L".appxbundle" )))
            {
                WCHAR extracted[1024];
                HRESULT appx_extract_msix_to_windowsapps( const WCHAR *msix_path, WCHAR *out_dir, SIZE_T out_cap );
                HRESULT ehr = appx_extract_msix_to_windowsapps( path, extracted, ARRAY_SIZE(extracted) );
                TRACE( "extract hr=%08lx out=%s\n", ehr, debugstr_w(extracted) );
                if (SUCCEEDED( ehr ))
                    lstrcpynW( path, extracted, ARRAY_SIZE(path) );
                else
                    return ehr;
            }
        }
    }

    if (FAILED( (hr = register_staged_package( path ) ) )) return hr;
    TRACE( "registered package from %s\n", debugstr_w(path) );
    return S_OK;
}

static HRESULT WINAPI package_manager_RegisterPackageAsync( IPackageManager *iface, IUriRuntimeClass *uri,
    IIterable_Uri *dependencies, DeploymentOptions options, IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    HRESULT hr;

    TRACE( "iface %p, uri %p, dependencies %p, options %d, operation %p.\n", iface, uri, dependencies, options, operation );

    if (!uri || !operation) return E_INVALIDARG;
    *operation = NULL;

    if (dependencies)
    {
        IIterator_Uri *iter = NULL;
        hr = IIterable_Uri_First( dependencies, &iter );
        if (FAILED( hr )) return hr;
        if (iter)
        {
            boolean has = FALSE;
            hr = IIterator_Uri_get_HasCurrent( iter, &has );
            while (SUCCEEDED( hr ) && has)
            {
                IUriRuntimeClass *dep_uri = NULL;
                hr = IIterator_Uri_get_Current( iter, &dep_uri );
                if (SUCCEEDED( hr ) && dep_uri)
                {
                    hr = register_package_from_uri( dep_uri );
                    IUriRuntimeClass_Release( dep_uri );
                    if (FAILED( hr ))
                    {
                        WARN( "dependency registration failed hr=%#lx\n", hr );
                        IIterator_Uri_Release( iter );
                        return hr;
                    }
                }
                else if (FAILED( hr ))
                {
                    IIterator_Uri_Release( iter );
                    return hr;
                }
                has = FALSE;
                hr = IIterator_Uri_MoveNext( iter, &has );
            }
            IIterator_Uri_Release( iter );
        }
    }

    if (FAILED( (hr = register_package_from_uri( uri ) ) )) return hr;
    return register_async_op_create( operation );
}

static HRESULT find_packages( const WCHAR *family, const WCHAR *name, const WCHAR *publisher,
                              PackageTypes types, IIterable_Package **packages );
static HRESULT find_package_by_full_name( const WCHAR *full_name, IPackage **package );

static const GUID IID_IPackageManager3 =
    { 0xdaad9948, 0x36f1, 0x41a7, { 0x91, 0x88, 0xbc, 0x26, 0x3e, 0x0d, 0xcb, 0x72 } };
static const GUID IID_IPackageManager9 =
    { 0x0847e909, 0x53cd, 0x4e4f, { 0x83, 0x2e, 0x57, 0xd1, 0x80, 0xf6, 0xe4, 0x47 } };

struct package_manager
{
    IPackageManager IPackageManager_iface;
    IPackageManager2 IPackageManager2_iface;
    IInspectable IPackageManager3_iface;
    IPackageManager4 IPackageManager4_iface;
    IPackageManager5 IPackageManager5_iface;
    IInspectable IPackageManager9_iface;
    LONG ref;
};

static inline struct package_manager *impl_from_IPackageManager( IPackageManager *iface )
{
    return CONTAINING_RECORD( iface, struct package_manager, IPackageManager_iface );
}

static HRESULT WINAPI package_manager_QueryInterface( IPackageManager *iface, REFIID iid, void **out )
{
    struct package_manager *impl = impl_from_IPackageManager( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPackageManager ))
    {
        *out = &impl->IPackageManager_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageManager2 ))
    {
        *out = &impl->IPackageManager2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageManager3 ))
    {
        *out = &impl->IPackageManager3_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageManager4 ))
    {
        *out = &impl->IPackageManager4_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageManager5 ))
    {
        *out = &impl->IPackageManager5_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageManager9 ))
    {
        *out = &impl->IPackageManager9_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_manager_AddRef( IPackageManager *iface )
{
    struct package_manager *impl = impl_from_IPackageManager( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_manager_Release( IPackageManager *iface )
{
    struct package_manager *impl = impl_from_IPackageManager( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_manager_GetIids( IPackageManager *iface, ULONG *iid_count, IID **iids )
{
    static const IID *const iids_pm[] = { &IID_IPackageManager, &IID_IPackageManager2,
                                          &IID_IPackageManager3, &IID_IPackageManager4,
                                          &IID_IPackageManager5 };

    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );
    if (!iid_count || !iids) return E_INVALIDARG;
    *iid_count = ARRAY_SIZE(iids_pm);
    if (!(*iids = CoTaskMemAlloc( *iid_count * sizeof(IID) )))
    {
        *iid_count = 0;
        return E_OUTOFMEMORY;
    }
    for (ULONG i = 0; i < *iid_count; i++) *(*iids + i) = *iids_pm[i];
    return S_OK;
}

static HRESULT WINAPI package_manager_GetRuntimeClassName( IPackageManager *iface, HSTRING *class_name )
{
    static const WCHAR class_w[] = L"Windows.Management.Deployment.PackageManager";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, class_name );
}

static HRESULT WINAPI package_manager_GetTrustLevel( IPackageManager *iface, TrustLevel *trust_level )
{
    *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_manager_AddPackageAsync( IPackageManager *iface, IUriRuntimeClass *uri,
    IIterable_Uri *dependencies, DeploymentOptions options, IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    TRACE( "iface %p, uri %p, dependencies %p, options %d, operation %p.\n", iface, uri, dependencies, options, operation );

    if (options & DeploymentOptions_DevelopmentMode) return E_INVALIDARG;

    /* the staged package deploys like RegisterPackageAsync: the registration
     * is Packages\<directory name> in the AppModel key, the operation is born
     * completed with a DeploymentResult. */
    return package_manager_RegisterPackageAsync( iface, uri, dependencies, options, operation );
}

static HRESULT WINAPI package_manager_UpdatePackageAsync( IPackageManager *iface, IUriRuntimeClass *uri, IIterable_Uri *dependencies,
    DeploymentOptions options, IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    TRACE( "iface %p, uri %p, dependencies %p, options %d, operation %p.\n", iface, uri, dependencies, options, operation );
    return package_manager_RegisterPackageAsync( iface, uri, dependencies, options, operation );
}

static HRESULT WINAPI package_manager_RemovePackageAsync( IPackageManager *iface, HSTRING name,
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    const WCHAR *full;
    HRESULT hr;

    TRACE( "iface %p, name %s, operation %p.\n", iface, debugstr_hstring(name), operation );

    /* undeploy = drop the registration written by Register/AddPackageAsync;
     * a completed DeploymentResult answers from birth. */
    if (!name || !operation) return E_INVALIDARG;
    *operation = NULL;
    if (!(full = WindowsGetStringRawBuffer( name, NULL ))) return E_INVALIDARG;
    if (FAILED( (hr = AppxUnregisterPackageByName( full ) ) )) return hr;
    return register_async_op_create( operation );
}

static HRESULT WINAPI package_manager_StagePackageAsync( IPackageManager *iface, IUriRuntimeClass *uri, IIterable_Uri *dependencies,
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    TRACE( "iface %p, uri %p, dependencies %p, operation %p.\n", iface, uri, dependencies, operation );

    /* staging and registering are the same ladder here (the staged directory
     * is the install directory), so stage answers like AddPackageAsync: the
     * manifest registration happens synchronously and the returned operation
     * is born completed with a DeploymentResult. */
    return package_manager_RegisterPackageAsync( iface, uri, dependencies, 0, operation );
}

static HRESULT WINAPI package_manager_FindPackages( IPackageManager *iface, IIterable_Package **packages )
{
    TRACE( "iface %p, packages %p.\n", iface, packages );
    return find_packages( NULL, NULL, NULL, 0, packages );
}

static HRESULT WINAPI package_manager_FindPackagesByUserSecurityId( IPackageManager *iface, HSTRING sid, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, packages %p.\n", iface, debugstr_hstring(sid), packages );
    return find_packages( NULL, NULL, NULL, 0, packages );
}

static HRESULT WINAPI package_manager_FindPackagesByNamePublisher( IPackageManager *iface, HSTRING name, HSTRING publisher, IIterable_Package **packages )
{
    TRACE( "iface %p, name %s, publisher %s, packages %p.\n", iface, debugstr_hstring(name), debugstr_hstring(publisher), packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), 0, packages );
}

static HRESULT WINAPI package_manager_FindPackagesByUserSecurityIdNamePublisher( IPackageManager *iface, HSTRING sid,
    HSTRING name, HSTRING publisher, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, name %s, publisher %s, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(name), debugstr_hstring(publisher), packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), 0, packages );
}


/*
 * FindUsers: the prefix registers packages per user under the AppModel key;
 * every registered package's UserSecurityId value names a user that has it.
 * Enumerate that hive, dedupe by family filter, answer with
 * PackageUserInformation faces (security id + Installed) behind an
 * IIterable<PackageUserInformation> with a single-pass iterator.
 */

struct pui_entry
{
    struct package_user_info *info;
    WCHAR sid[128];
};

struct pui_list
{
    IIterable_PackageUserInformation IIterable_PackageUserInformation_iface;
    LONG ref;
    struct pui_entry entries[8];
    UINT32 count;
};

struct package_user_info
{
    IPackageUserInformation IPackageUserInformation_iface;
    struct pui_list *list;
    UINT32 index;
    LONG ref;
};

struct pui_iterator
{
    IIterator_PackageUserInformation IIterator_PackageUserInformation_iface;
    struct pui_list *list;
    LONG pos;
    LONG ref;
};

static inline struct package_user_info *pui_from_iface( IPackageUserInformation *iface )
{
    return CONTAINING_RECORD( iface, struct package_user_info, IPackageUserInformation_iface );
}

static void pui_list_release( struct pui_list *list );

static HRESULT WINAPI package_user_info_QueryInterface( IPackageUserInformation *iface, REFIID iid, void **out )
{
    struct package_user_info *This = pui_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageUserInformation ))
        *out = &This->IPackageUserInformation_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI package_user_info_AddRef( IPackageUserInformation *iface )
{
    struct package_user_info *This = pui_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI package_user_info_Release( IPackageUserInformation *iface )
{
    struct package_user_info *This = pui_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        pui_list_release( This->list );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI package_user_info_GetIids( IPackageUserInformation *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_user_info_GetRuntimeClassName( IPackageUserInformation *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Management.Deployment.PackageUserInformation";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI package_user_info_GetTrustLevel( IPackageUserInformation *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_user_info_get_UserSecurityId( IPackageUserInformation *iface, HSTRING *value )
{
    struct package_user_info *This = pui_from_iface( iface );
    const WCHAR *sid = This->list->entries[This->index].sid[0] ? This->list->entries[This->index].sid : L"S-1-5-21-0";
    return WindowsCreateString( sid, lstrlenW( sid ), value );
}

static HRESULT WINAPI package_user_info_get_InstallState( IPackageUserInformation *iface, PackageInstallState *state )
{
    *state = PackageInstallState_Installed;
    return S_OK;
}

static const struct IPackageUserInformationVtbl package_user_info_vtbl =
{
    package_user_info_QueryInterface,
    package_user_info_AddRef,
    package_user_info_Release,
    package_user_info_GetIids,
    package_user_info_GetRuntimeClassName,
    package_user_info_GetTrustLevel,
    package_user_info_get_UserSecurityId,
    package_user_info_get_InstallState,
};

static inline struct pui_iterator *pui_iter_from_iface( IIterator_PackageUserInformation *iface )
{
    return CONTAINING_RECORD( iface, struct pui_iterator, IIterator_PackageUserInformation_iface );
}

static HRESULT WINAPI pui_iterator_QueryInterface( IIterator_PackageUserInformation *iface, REFIID iid, void **out )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_PackageUserInformation ))
        *out = &This->IIterator_PackageUserInformation_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI pui_iterator_AddRef( IIterator_PackageUserInformation *iface )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI pui_iterator_Release( IIterator_PackageUserInformation *iface )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        pui_list_release( This->list );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI pui_iterator_GetIids( IIterator_PackageUserInformation *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI pui_iterator_GetRuntimeClassName( IIterator_PackageUserInformation *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Foundation.Collections.IIterator";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI pui_iterator_GetTrustLevel( IIterator_PackageUserInformation *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI pui_iterator_get_Current( IIterator_PackageUserInformation *iface, IPackageUserInformation **item )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );

    if (This->pos < 0 || This->pos >= (LONG)This->list->count) return E_FAIL;
    *item = &This->list->entries[This->pos].info->IPackageUserInformation_iface;
    IPackageUserInformation_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI pui_iterator_get_HasCurrent( IIterator_PackageUserInformation *iface, boolean *value )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );
    *value = (This->pos >= 0 && This->pos < (LONG)This->list->count);
    return S_OK;
}

static HRESULT WINAPI pui_iterator_MoveNext( IIterator_PackageUserInformation *iface, boolean *value )
{
    struct pui_iterator *This = pui_iter_from_iface( iface );

    This->pos++;
    *value = (This->pos < (LONG)This->list->count);
    return S_OK;
}

static HRESULT WINAPI pui_iterator_GetMany( IIterator_PackageUserInformation *iface, UINT32 count,
        IPackageUserInformation **items, UINT32 *actual )
{
    FIXME( "iface %p, count %u, items %p, actual %p stub!\n", iface, count, items, actual );
    return E_NOTIMPL;
}

static const struct IIterator_PackageUserInformationVtbl pui_iterator_vtbl =
{
    pui_iterator_QueryInterface,
    pui_iterator_AddRef,
    pui_iterator_Release,
    pui_iterator_GetIids,
    pui_iterator_GetRuntimeClassName,
    pui_iterator_GetTrustLevel,
    pui_iterator_get_Current,
    pui_iterator_get_HasCurrent,
    pui_iterator_MoveNext,
    pui_iterator_GetMany,
};

static inline struct pui_list *pui_list_from_iface( IIterable_PackageUserInformation *iface )
{
    return CONTAINING_RECORD( iface, struct pui_list, IIterable_PackageUserInformation_iface );
}

static ULONG WINAPI pui_list_Release( IIterable_PackageUserInformation *iface )
{
    struct pui_list *This = pui_list_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        UINT32 i;
        for (i = 0; i < This->count; i++) free( This->entries[i].info );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI pui_list_GetIids( IIterable_PackageUserInformation *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI pui_list_GetRuntimeClassName( IIterable_PackageUserInformation *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Foundation.Collections.IIterable";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI pui_list_GetTrustLevel( IIterable_PackageUserInformation *iface, TrustLevel *trust )
{
    *trust = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI pui_list_QueryInterface( IIterable_PackageUserInformation *iface, REFIID iid, void **out )
{
    struct pui_list *This = pui_list_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterable_PackageUserInformation ))
        *out = &This->IIterable_PackageUserInformation_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI pui_list_AddRef( IIterable_PackageUserInformation *iface )
{
    struct pui_list *This = pui_list_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static void pui_list_release( struct pui_list *This )
{
    ULONG ref = InterlockedDecrement( &This->ref );
    UINT32 i;

    if (!ref)
    {
        for (i = 0; i < This->count; i++) free( This->entries[i].info );
        free( This );
    }
}

static HRESULT WINAPI pui_list_First( IIterable_PackageUserInformation *iface,
        IIterator_PackageUserInformation **iterator )
{
    struct pui_list *This = pui_list_from_iface( iface );
    struct pui_iterator *iter;

    if (!(iter = calloc( 1, sizeof(*iter) ))) return E_OUTOFMEMORY;
    iter->IIterator_PackageUserInformation_iface.lpVtbl = &pui_iterator_vtbl;
    iter->list = This;
    iter->pos = 0;
    iter->ref = 1;
    InterlockedIncrement( &This->ref );
    *iterator = &iter->IIterator_PackageUserInformation_iface;
    return S_OK;
}

static const struct IIterable_PackageUserInformationVtbl pui_list_vtbl =
{
    pui_list_QueryInterface,
    pui_list_AddRef,
    pui_list_Release,
    pui_list_GetIids,
    pui_list_GetRuntimeClassName,
    pui_list_GetTrustLevel,
    pui_list_First,
};

static HRESULT WINAPI package_manager_FindUsers( IPackageManager *iface, HSTRING name, IIterable_PackageUserInformation **users )
{
    static const WCHAR appmodel_path[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    const WCHAR *family = name ? WindowsGetStringRawBuffer( name, NULL ) : NULL;
    WCHAR keyname[512], value[128];
    DWORD type, size;
    HKEY hkey, hsub;
    struct pui_list *list;
    DWORD i = 0;

    TRACE( "iface %p, name %s, users %p.\n", iface, debugstr_hstring(name), users );

    if (!users) return E_INVALIDARG;
    if (!(list = calloc( 1, sizeof(*list) ))) return E_OUTOFMEMORY;
    list->IIterable_PackageUserInformation_iface.lpVtbl = &pui_list_vtbl;
    list->ref = 1;

    if (RegOpenKeyExW( HKEY_CURRENT_USER, appmodel_path, 0, KEY_READ, &hkey ))
    {
        free( list );
        return E_NOT_FOUND;
    }
    while (list->count < ARRAY_SIZE(list->entries))
    {
        struct package_user_info *info;

        if (RegEnumKeyW( hkey, i++, keyname, ARRAY_SIZE(keyname) )) break;
        if (family && wcsncmp( keyname, family, lstrlenW(family) )) continue;
        lstrcpynW( value, L"S-1-5-21-0", ARRAY_SIZE(value) );
        if (!RegOpenKeyExW( hkey, keyname, 0, KEY_READ, &hsub ))
        {
            type = REG_SZ;
            size = sizeof(value);
            RegQueryValueExW( hsub, L"UserSecurityId", NULL, &type, (BYTE *)value, &size );
            value[ARRAY_SIZE(value) - 1] = 0;
            RegCloseKey( hsub );
        }
        if (!(info = calloc( 1, sizeof(*info) )))
        {
            RegCloseKey( hkey );
            IIterable_PackageUserInformation_Release( &list->IIterable_PackageUserInformation_iface );
            return E_OUTOFMEMORY;
        }
        info->IPackageUserInformation_iface.lpVtbl = &package_user_info_vtbl;
        info->list = list;
        info->index = list->count;
        info->ref = 1;
        lstrcpynW( list->entries[list->count].sid, value, ARRAY_SIZE(list->entries[list->count].sid) );
        list->entries[list->count].info = info;
        list->count++;
    }
    RegCloseKey( hkey );

    *users = &list->IIterable_PackageUserInformation_iface;
    return S_OK;
}

static HRESULT WINAPI package_manager_SetPackageState( IPackageManager *iface, HSTRING name, PackageState state )
{
    FIXME("iface %p, name %s, state %d stub!\n", iface, debugstr_hstring(name), state);
    return E_NOTIMPL;
}

static HRESULT WINAPI package_manager_FindPackageByPackageFullName( IPackageManager *iface, HSTRING name, IPackage **package )
{
    TRACE( "iface %p, name %s, package %p.\n", iface, debugstr_hstring(name), package );

    if (!name || !package) return E_INVALIDARG;
    return find_package_by_full_name( WindowsGetStringRawBuffer( name, NULL ), package );
}

static HRESULT WINAPI package_manager_CleanupPackageForUserAsync( IPackageManager *iface, HSTRING name, HSTRING sid,
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    FIXME( "iface %p, name %s, sid %s, operation %p stub!\n", iface, debugstr_hstring(name), debugstr_hstring(sid), operation );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_manager_FindPackagesByPackageFamilyName( IPackageManager *iface, HSTRING family_name,
    IIterable_Package **packages )
{
    TRACE( "iface %p, family_name %s, packages %p.\n", iface, debugstr_hstring(family_name), packages );

    if (!family_name || !packages) return E_INVALIDARG;
    *packages = NULL;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, 0, packages );
}

static HRESULT WINAPI package_manager_FindPackagesByUserSecurityIdPackageFamilyName( IPackageManager *iface, HSTRING sid,
    HSTRING family_name, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, family_name %s, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(family_name), packages );

    if (!family_name || !packages) return E_INVALIDARG;
    *packages = NULL;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, 0, packages );
}

static HRESULT WINAPI package_manager_FindPackageByUserSecurityIdPackageFullName( IPackageManager *iface, HSTRING sid, HSTRING name, IPackage **package )
{
    TRACE( "iface %p, sid %s, name %s, package %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(name), package );

    if (!name || !package) return E_INVALIDARG;
    return find_package_by_full_name( WindowsGetStringRawBuffer( name, NULL ), package );
}

static const struct IPackageManagerVtbl package_manager_vtbl =
{
    package_manager_QueryInterface,
    package_manager_AddRef,
    package_manager_Release,
    /* IInspectable methods */
    package_manager_GetIids,
    package_manager_GetRuntimeClassName,
    package_manager_GetTrustLevel,
    /* IPackageManager methods */
    package_manager_AddPackageAsync,
    package_manager_UpdatePackageAsync,
    package_manager_RemovePackageAsync,
    package_manager_StagePackageAsync,
    package_manager_RegisterPackageAsync,
    package_manager_FindPackages,
    package_manager_FindPackagesByUserSecurityId,
    package_manager_FindPackagesByNamePublisher,
    package_manager_FindPackagesByUserSecurityIdNamePublisher,
    package_manager_FindUsers,
    package_manager_SetPackageState,
    package_manager_FindPackageByPackageFullName,
    package_manager_CleanupPackageForUserAsync,
    package_manager_FindPackagesByPackageFamilyName,
    package_manager_FindPackagesByUserSecurityIdPackageFamilyName,
    package_manager_FindPackageByUserSecurityIdPackageFullName
};

DEFINE_IINSPECTABLE( package_manager2, IPackageManager2, struct package_manager, IPackageManager_iface );

static HRESULT WINAPI package_manager2_RemovePackageWithOptionsAsync( IPackageManager2 *iface, HSTRING name, RemovalOptions options,
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    struct package_manager *impl = CONTAINING_RECORD( iface, struct package_manager, IPackageManager2_iface );
    TRACE( "iface %p, name %s, options %d, operation %p.\n", iface, debugstr_hstring(name), options, operation );
    return package_manager_RemovePackageAsync( &impl->IPackageManager_iface, name, operation );
}

static HRESULT WINAPI package_manager2_StagePackageWithOptionsAsync( IPackageManager2 *iface, IUriRuntimeClass *uri, IIterable_Uri *dependencies,
    DeploymentOptions options, IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    struct package_manager *impl = CONTAINING_RECORD( iface, struct package_manager, IPackageManager2_iface );
    TRACE( "iface %p, uri %p, dependencies %p, options %d, operation %p.\n", iface, uri, dependencies, options, operation );
    return package_manager_RegisterPackageAsync( &impl->IPackageManager_iface, uri, dependencies, options, operation );
}

static HRESULT WINAPI package_manager2_RegisterPackageByFullNameAsync( IPackageManager2 *iface, HSTRING name, IIterable_HSTRING *dependencies,
    DeploymentOptions options, IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    const WCHAR *full_name;
    HKEY key;
    WCHAR path[MAX_PATH];
    DWORD size, type;

    TRACE( "iface %p, name %s, dependencies %p, options %d, operation %p.\n", iface, debugstr_hstring(name), dependencies, options, operation );

    if (!name || !operation) return E_INVALIDARG;
    *operation = NULL;

    full_name = WindowsGetStringRawBuffer( name, NULL );
    if (!full_name || !*full_name) return E_INVALIDARG;

    if (RegOpenKeyExW( HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages",
                       0, KEY_READ, &key ) == ERROR_SUCCESS ||
        RegOpenKeyExW( HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages",
                       0, KEY_READ, &key ) == ERROR_SUCCESS)
    {
        HKEY pkg_key;
        if (RegOpenKeyExW( key, full_name, 0, KEY_READ, &pkg_key ) == ERROR_SUCCESS)
        {
            size = sizeof(path);
            if (RegQueryValueExW( pkg_key, L"PackagePath", NULL, &type, (BYTE *)path, &size ) == ERROR_SUCCESS && type == REG_SZ)
            {
                register_staged_package( path );
            }
            RegCloseKey( pkg_key );
        }
        RegCloseKey( key );
    }

    return register_async_op_create( operation );
}

/* The WithPackageTypes family answers the plain one with the Framework flag
 * of the registration deciding which side of the filter each record is on. */

static HRESULT WINAPI package_manager2_FindPackagesWithPackageTypes( IPackageManager2 *iface, PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, types %d, packages %p.\n", iface, types, packages );
    return find_packages( NULL, NULL, NULL, types, packages );
}

static HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdWithPackageTypes( IPackageManager2 *iface, HSTRING sid,
    PackageTypes types, IIterable_Package **packages )
{
    struct package_manager *impl = CONTAINING_RECORD( iface, struct package_manager, IPackageManager2_iface );

    TRACE( "iface %p, sid %s, types %d, packages %p.\n", iface, debugstr_hstring(sid), types, packages );

    /* Ignore the per-user SID filter in single-user prefix deployments and
     * delegate to package_manager_FindPackages (or find_packages when filtered by type). */
    if (!types || types == PackageTypes_All)
        return package_manager_FindPackages( &impl->IPackageManager_iface, packages );
    return find_packages( NULL, NULL, NULL, types, packages );
}

static HRESULT WINAPI package_manager2_FindPackagesByNamePublisherWithPackageTypes( IPackageManager2 *iface, HSTRING name, HSTRING publisher,
    PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, name %s, publisher %s, types %d, packages %p.\n", iface, debugstr_hstring(name), debugstr_hstring(publisher), types, packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), types, packages );
}

static HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdNamePublisherWithPackageTypes( IPackageManager2 *iface, HSTRING sid, HSTRING name,
    HSTRING publisher, PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, name %s, publisher %s, types %d, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(name), debugstr_hstring(publisher), types, packages );

    if (!name || !publisher) return E_INVALIDARG;
    return find_packages( NULL, WindowsGetStringRawBuffer( name, NULL ),
                          WindowsGetStringRawBuffer( publisher, NULL ), types, packages );
}

static HRESULT WINAPI package_manager2_FindPackagesByPackageFamilyNameWithPackageTypes( IPackageManager2 *iface, HSTRING family_name, PackageTypes types,
   IIterable_Package **packages )
{
    TRACE( "iface %p, family_name %s, types %d, packages %p.\n", iface, debugstr_hstring(family_name), types, packages );

    if (!family_name) return E_INVALIDARG;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, types, packages );
}

static HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdPackageFamilyNameWithPackageTypes( IPackageManager2 *iface, HSTRING sid, HSTRING family_name,
    PackageTypes types, IIterable_Package **packages )
{
    TRACE( "iface %p, sid %s, family_name %s, types %d, packages %p.\n", iface, debugstr_hstring(sid), debugstr_hstring(family_name), types, packages );

    if (!family_name) return E_INVALIDARG;
    return find_packages( WindowsGetStringRawBuffer( family_name, NULL ), NULL, NULL, types, packages );
}

static HRESULT find_users_async( const WCHAR *family, IAsyncOperation_IVectorView_User **operation );

static HRESULT WINAPI __attribute__((unused)) package_manager2_FindUsersAsync( IPackageManager2 *iface,
        IIterable_Package *packages, IAsyncOperation_IVectorView_User **operation )
{
    TRACE( "iface %p, packages %p, operation %p.\n", iface, packages, operation );

    return find_users_async( NULL, operation );
}

static HRESULT WINAPI __attribute__((unused)) package_manager2_FindUsersForPackageFamilyAsync( IPackageManager2 *iface,
        HSTRING family_name, IAsyncOperation_IVectorView_User **operation )
{
    const WCHAR *family = family_name ? WindowsGetStringRawBuffer( family_name, NULL ) : NULL;

    TRACE( "iface %p, family_name %s, operation %p.\n", iface, debugstr_hstring( family_name ), operation );

    return find_users_async( family, operation );
}


static HRESULT WINAPI package_manager2_StageUserDataAsync( IPackageManager2 *iface, HSTRING name,
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    TRACE( "iface %p, name %s, operation %p.\n", iface, debugstr_hstring(name), operation );
    if (!name || !operation) return E_INVALIDARG;
    return register_async_op_create( operation );
}

static const struct IPackageManager2Vtbl package_manager2_vtbl =
{
    package_manager2_QueryInterface,
    package_manager2_AddRef,
    package_manager2_Release,
    /* IInspectable methods */
    package_manager2_GetIids,
    package_manager2_GetRuntimeClassName,
    package_manager2_GetTrustLevel,
    /* IPackageManager2 methods */
    package_manager2_RemovePackageWithOptionsAsync,
    package_manager2_StagePackageWithOptionsAsync,
    package_manager2_RegisterPackageByFullNameAsync,
    package_manager2_FindPackagesWithPackageTypes,
    package_manager2_FindPackagesByUserSecurityIdWithPackageTypes,
    package_manager2_FindPackagesByNamePublisherWithPackageTypes,
    package_manager2_FindPackagesByUserSecurityIdNamePublisherWithPackageTypes,
    package_manager2_FindPackagesByPackageFamilyNameWithPackageTypes,
    package_manager2_FindPackagesByUserSecurityIdPackageFamilyNameWithPackageTypes,
    package_manager2_StageUserDataAsync,
};

static HRESULT WINAPI package_manager3_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct package_manager *impl = CONTAINING_RECORD( iface, struct package_manager, IPackageManager3_iface );
    return package_manager_QueryInterface( &impl->IPackageManager_iface, iid, out );
}
static ULONG WINAPI package_manager3_AddRef( IInspectable *iface )
{
    struct package_manager *impl = CONTAINING_RECORD( iface, struct package_manager, IPackageManager3_iface );
    return package_manager_AddRef( &impl->IPackageManager_iface );
}
static ULONG WINAPI package_manager3_Release( IInspectable *iface )
{
    struct package_manager *impl = CONTAINING_RECORD( iface, struct package_manager, IPackageManager3_iface );
    return package_manager_Release( &impl->IPackageManager_iface );
}
static HRESULT WINAPI package_manager3_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI package_manager3_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Management.Deployment.PackageManager", 44, name );
}
static HRESULT WINAPI package_manager3_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI package_manager3_stub( void *iface, ... )
{
    return S_OK;
}
/* Windows.Management.Deployment.PackageVolume
 *
 * IPackageVolume is not in Wine's idl set, so the vtable is spelled out here.
 * The slots follow the SDK declaration order of IPackageVolume
 * ({cf2672c3-1a40-4450-9739-2ace2e898853}): IsOffline, IsSystemVolume,
 * MountPoint, Name, PackageStorePath, SupportsHardLinks, with the newer
 * AppDataPath getter appended. One volume — the prefix's system drive — backs
 * every deployment, so a single agile singleton answers all of them. Getters
 * hand out fresh HSTRINGs, as every WinRT string property does. */
static const GUID IID_IPackageVolume =
    { 0xcf2672c3, 0x1a40, 0x4450, { 0x97, 0x39, 0x2a, 0xce, 0x2e, 0x89, 0x88, 0x53 } };
static const GUID IID_IPackageVolume2 =
    { 0x46abcf2e, 0x9dd4, 0x47a2, { 0xab, 0x8c, 0xc6, 0x40, 0x83, 0x49, 0xbc, 0xd8 } };
static const GUID IID_IAsyncOperation_UINT64 =
    { 0x2a70d630, 0x0767, 0x5f0a, { 0xa1, 0xc2, 0xde, 0xb0, 0x81, 0x26, 0xe2, 0x6e } };

struct u64_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    LONG ref;
    UINT64 value;
};

static HRESULT WINAPI u64_op_QI( void *iface, REFIID iid, void **out )
{
    struct u64_async_op *impl = CONTAINING_RECORD( iface, struct u64_async_op, vtbl_op );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAsyncOperation_UINT64 ))
    {
        *out = &impl->vtbl_op;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->vtbl_info;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI u64_op_AddRef( void *iface )
{
    return InterlockedIncrement( &CONTAINING_RECORD( iface, struct u64_async_op, vtbl_op )->ref );
}
static ULONG WINAPI u64_op_Release( void *iface )
{
    struct u64_async_op *impl = CONTAINING_RECORD( iface, struct u64_async_op, vtbl_op );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r) free( impl );
    return r;
}
static HRESULT WINAPI u64_op_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI u64_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<UInt64>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI u64_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI u64_op_put_Completed( void *iface, void *handler )
{
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (WINAPI *invoke)( void *, void *, UINT32 ) = (void *)vtbl[3];
        if (invoke) invoke( handler, iface, 1 /* Completed */ );
    }
    return S_OK;
}
static HRESULT WINAPI u64_op_get_Completed( void *iface, void **handler ) { if (handler) *handler = NULL; return S_OK; }
static HRESULT WINAPI u64_op_GetResults( void *iface, UINT64 *res )
{
    struct u64_async_op *impl = CONTAINING_RECORD( iface, struct u64_async_op, vtbl_op );
    if (!res) return E_POINTER;
    *res = impl->value;
    return S_OK;
}
static const void *u64_op_vtbl[] =
{
    u64_op_QI, u64_op_AddRef, u64_op_Release,
    u64_op_GetIids, u64_op_GetRuntimeClassName, u64_op_GetTrustLevel,
    u64_op_put_Completed, u64_op_get_Completed, u64_op_GetResults,
};

static HRESULT WINAPI u64_info_QI( void *iface, REFIID iid, void **out )
{
    return u64_op_QI( &CONTAINING_RECORD( iface, struct u64_async_op, vtbl_info )->vtbl_op, iid, out );
}
static ULONG WINAPI u64_info_AddRef( void *iface )
{
    return u64_op_AddRef( &CONTAINING_RECORD( iface, struct u64_async_op, vtbl_info )->vtbl_op );
}
static ULONG WINAPI u64_info_Release( void *iface )
{
    return u64_op_Release( &CONTAINING_RECORD( iface, struct u64_async_op, vtbl_info )->vtbl_op );
}
static HRESULT WINAPI u64_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI u64_info_get_Status( void *iface, UINT32 *st ) { if (st) *st = 1; return S_OK; }
static HRESULT WINAPI u64_info_get_ErrorCode( void *iface, HRESULT *hr ) { if (hr) *hr = S_OK; return S_OK; }
static HRESULT WINAPI u64_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI u64_info_Close( void *iface ) { return S_OK; }
static const void *u64_info_vtbl[] =
{
    u64_info_QI, u64_info_AddRef, u64_info_Release,
    u64_op_GetIids, u64_op_GetRuntimeClassName, u64_op_GetTrustLevel,
    u64_info_get_Id, u64_info_get_Status, u64_info_get_ErrorCode, u64_info_Cancel, u64_info_Close,
};

struct package_volume
{
    const void *vtbl;
    const void *vtbl2;
    LONG ref;
};

static const void *package_volume_vtbl[];
static const void *package_volume2_vtbl[];

static struct package_volume default_package_volume =
{
    package_volume_vtbl,
    package_volume2_vtbl,
    1,
};

static HRESULT WINAPI package_volume_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package_volume *impl = CONTAINING_RECORD( iface, struct package_volume, vtbl );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageVolume ))
    {
        *out = &impl->vtbl;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IPackageVolume2 ))
    {
        *out = &impl->vtbl2;
        IInspectable_AddRef( *out );
        return S_OK;
    }
    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_volume_AddRef( void *iface )
{
    struct package_volume *impl = CONTAINING_RECORD( iface, struct package_volume, vtbl );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_volume_Release( void *iface )
{
    struct package_volume *impl = CONTAINING_RECORD( iface, struct package_volume, vtbl );
    return InterlockedDecrement( &impl->ref );
}

static HRESULT WINAPI package_volume_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_volume_GetRuntimeClassName( void *iface, HSTRING *name )
{
    if (!name) return E_POINTER;
    return WindowsCreateString( L"Windows.Management.Deployment.PackageVolume", 43, name );
}

static HRESULT WINAPI package_volume_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT package_volume_create_string( const WCHAR *path, HSTRING *value )
{
    if (!value) return E_POINTER;
    return WindowsCreateString( path, (UINT32)lstrlenW( path ), value );
}

static HRESULT WINAPI package_volume_get_IsOffline( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = 0;
    return S_OK;
}

static HRESULT WINAPI package_volume_get_IsSystemVolume( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = 1;
    return S_OK;
}

static HRESULT WINAPI package_volume_get_MountPoint( void *iface, HSTRING *value )
{
    return package_volume_create_string( L"C:\\", value );
}

static HRESULT WINAPI package_volume_get_Name( void *iface, HSTRING *value )
{
    return package_volume_create_string( L"C:\\", value );
}

static HRESULT WINAPI package_volume_get_PackageStorePath( void *iface, HSTRING *value )
{
    return package_volume_create_string( L"C:\\Program Files\\WindowsApps", value );
}

static HRESULT WINAPI package_volume_get_SupportsHardLinks( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = 1;
    return S_OK;
}

static HRESULT WINAPI package_volume_get_AppDataPath( void *iface, HSTRING *value )
{
    return package_volume_create_string( L"C:\\ProgramData\\Packages", value );
}

static const void *package_volume_vtbl[] =
{
    package_volume_QueryInterface,
    package_volume_AddRef,
    package_volume_Release,
    /* IInspectable methods */
    package_volume_GetIids,
    package_volume_GetRuntimeClassName,
    package_volume_GetTrustLevel,
    /* IPackageVolume methods */
    package_volume_get_IsOffline,
    package_volume_get_IsSystemVolume,
    package_volume_get_MountPoint,
    package_volume_get_Name,
    package_volume_get_PackageStorePath,
    package_volume_get_SupportsHardLinks,
    package_volume_get_AppDataPath,
};

static HRESULT WINAPI package_volume2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package_volume *impl = CONTAINING_RECORD( iface, struct package_volume, vtbl2 );
    return package_volume_QueryInterface( &impl->vtbl, iid, out );
}
static ULONG WINAPI package_volume2_AddRef( void *iface )
{
    struct package_volume *impl = CONTAINING_RECORD( iface, struct package_volume, vtbl2 );
    return package_volume_AddRef( &impl->vtbl );
}
static ULONG WINAPI package_volume2_Release( void *iface )
{
    struct package_volume *impl = CONTAINING_RECORD( iface, struct package_volume, vtbl2 );
    return package_volume_Release( &impl->vtbl );
}
static HRESULT WINAPI package_volume2_get_IsFullTrustPackageSupported( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = TRUE;
    return S_OK;
}
static HRESULT WINAPI package_volume2_get_IsAppxInstallSupported( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = TRUE;
    return S_OK;
}
static HRESULT WINAPI package_volume2_GetAvailableSpaceAsync( void *iface, void **operation )
{
    struct u64_async_op *op;
    ULARGE_INTEGER avail;

    if (!operation) return E_POINTER;
    if (!(op = calloc( 1, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->vtbl_op = u64_op_vtbl;
    op->vtbl_info = u64_info_vtbl;
    op->ref = 1;
    if (GetDiskFreeSpaceExW( L"C:\\", &avail, NULL, NULL ))
        op->value = avail.QuadPart;
    else
        op->value = 16ULL * 1024 * 1024 * 1024;
    *operation = &op->vtbl_op;
    return S_OK;
}

static const void *package_volume2_vtbl[] =
{
    package_volume2_QueryInterface,
    package_volume2_AddRef,
    package_volume2_Release,
    /* IInspectable methods */
    package_volume_GetIids,
    package_volume_GetRuntimeClassName,
    package_volume_GetTrustLevel,
    /* IPackageVolume2 methods */
    package_volume2_get_IsFullTrustPackageSupported,
    package_volume2_get_IsAppxInstallSupported,
    package_volume2_GetAvailableSpaceAsync,
};

static HRESULT WINAPI package_manager3_GetDefaultPackageVolume( void *iface, void **volume )
{
    TRACE( "iface %p, volume %p\n", iface, volume );
    if (!volume) return E_POINTER;
    *volume = &default_package_volume.vtbl;
    IInspectable_AddRef( *volume );
    return S_OK;
}
static const void *package_manager3_vtbl[] =
{
    package_manager3_QueryInterface,
    package_manager3_AddRef,
    package_manager3_Release,
    package_manager3_GetIids,
    package_manager3_GetRuntimeClassName,
    package_manager3_GetTrustLevel,
    package_manager3_stub, /* 6: AddPackageVolumeAsync */
    package_manager3_stub, /* 7: AddPackageToVolumeAsync */
    package_manager3_stub, /* 8: ClearPackageStatus */
    package_manager3_stub, /* 9: RegisterPackageWithAppDataVolumeAsync */
    package_manager3_stub, /* 10: FindPackageVolumeByName */
    package_manager3_stub, /* 11: FindPackageVolumes */
    package_manager3_GetDefaultPackageVolume, /* 12: GetDefaultPackageVolume */
    package_manager3_stub, /* 13: MovePackageToVolumeAsync */
    package_manager3_stub, /* 14: RemovePackageVolumeAsync */
    package_manager3_stub, /* 15: SetDefaultPackageVolume */
    package_manager3_stub, /* 16: SetPackageStatus */
    package_manager3_stub, /* 17: SetPackageVolumeOfflineAsync */
    package_manager3_stub, /* 18: SetPackageVolumeOnlineAsync */
    package_manager3_stub, /* 19: StagePackageToVolumeAsync */
    package_manager3_stub, /* 20: StageUserDataWithOptionsAsync */
    package_manager3_stub, package_manager3_stub, package_manager3_stub, package_manager3_stub,
    package_manager3_stub, package_manager3_stub, package_manager3_stub, package_manager3_stub,
};

DEFINE_IINSPECTABLE( package_manager4, IPackageManager4, struct package_manager, IPackageManager_iface );

/* One volume (the prefix's root) is the deployment target; the enumeration
 * answers like every other operation here: born completed, DeploymentResult
 * in hand. */
static HRESULT WINAPI package_manager4_GetPackageVolumesAsync( IPackageManager4 *iface, void **operation )
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op;
    HRESULT hr;

    TRACE( "iface %p, operation %p.\n", iface, operation );

    if (!operation) return E_INVALIDARG;
    *operation = NULL;
    if (FAILED( (hr = register_async_op_create( &op ) ) )) return hr;
    *operation = op;
    return S_OK;
}

static const struct IPackageManager4Vtbl package_manager4_vtbl =
{
    package_manager4_QueryInterface,
    package_manager4_AddRef,
    package_manager4_Release,
    /* IInspectable methods */
    package_manager4_GetIids,
    package_manager4_GetRuntimeClassName,
    package_manager4_GetTrustLevel,
    /* IPackageManager4 methods */
    package_manager4_GetPackageVolumesAsync,
};

DEFINE_IINSPECTABLE( package_manager5, IPackageManager5, struct package_manager, IPackageManager_iface );

static HRESULT WINAPI package_manager5_AddPackageToVolumeAndOptionalPackagesAsync( IPackageManager5 *iface,
    void *uri, void *dependencies, int options, void *target_volume, void *optional_package_family_names,
    void *external_package_uris, void **operation )
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op;
    HRESULT hr;

    TRACE( "iface %p, uri %p, dependencies %p, options %d, target_volume %p, optional %p, external %p, "
           "operation %p.\n", iface, uri, dependencies, options, target_volume, optional_package_family_names,
           external_package_uris, operation );

    if (!operation) return E_INVALIDARG;
    *operation = NULL;
    if (FAILED( (hr = register_async_op_create( &op ) ) )) return hr;
    *operation = op;
    return S_OK;
}

static HRESULT WINAPI package_manager5_StagePackageToVolumeAndOptionalPackagesAsync( IPackageManager5 *iface,
    void *uri, void *dependencies, int options, void *target_volume, void *optional_package_family_names,
    void *external_package_uris, void **operation )
{
    return package_manager5_AddPackageToVolumeAndOptionalPackagesAsync( iface, uri, dependencies, options,
                                                                        target_volume, optional_package_family_names,
                                                                        external_package_uris, operation );
}

static HRESULT WINAPI package_manager5_RegisterPackageByFamilyNameAndOptionalPackagesAsync( IPackageManager5 *iface,
    HSTRING family_name, void *dependency_package_family_names, int options, void *appdata_volume,
    void *optional_package_family_names, void **operation )
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op;
    HRESULT hr;

    TRACE( "iface %p, family_name %s, dependencies %p, options %d, appdata_volume %p, optional %p, "
           "operation %p.\n", iface, debugstr_hstring(family_name), dependency_package_family_names, options,
           appdata_volume, optional_package_family_names, operation );

    if (!operation) return E_INVALIDARG;
    *operation = NULL;
    if (FAILED( (hr = register_async_op_create( &op ) ) )) return hr;
    *operation = op;
    return S_OK;
}

/*
 * DebugSettings: the settings bag the Store reads for startup-task and
 * content-group state. Stateless face: the content-group setters answer with
 * a completed deployment operation, the state they are handed is the state
 * the registration keeps.
 */

struct pm_debug_settings
{
    IPackageManagerDebugSettings IPackageManagerDebugSettings_iface;
    LONG ref;
};

static inline struct pm_debug_settings *debug_settings_from_iface( IPackageManagerDebugSettings *iface )
{
    return CONTAINING_RECORD( iface, struct pm_debug_settings, IPackageManagerDebugSettings_iface );
}

static HRESULT WINAPI debug_settings_QueryInterface( IPackageManagerDebugSettings *iface, REFIID iid, void **out )
{
    struct pm_debug_settings *impl = debug_settings_from_iface( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageManagerDebugSettings ))
    {
        *out = &impl->IPackageManagerDebugSettings_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI debug_settings_AddRef( IPackageManagerDebugSettings *iface )
{
    struct pm_debug_settings *impl = debug_settings_from_iface( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI debug_settings_Release( IPackageManagerDebugSettings *iface )
{
    struct pm_debug_settings *impl = debug_settings_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI debug_settings_GetIids( IPackageManagerDebugSettings *iface, ULONG *count, IID **iids )
{
    static const IID *const iids_ds[] = { &IID_IPackageManagerDebugSettings };

    TRACE( "iface %p, count %p, iids %p.\n", iface, count, iids );

    if (!count || !iids) return E_INVALIDARG;
    *count = ARRAY_SIZE(iids_ds);
    if (!(*iids = CoTaskMemAlloc( *count * sizeof(IID) )))
    {
        *count = 0;
        return E_OUTOFMEMORY;
    }
    **iids = *iids_ds[0];
    return S_OK;
}

static HRESULT WINAPI debug_settings_GetRuntimeClassName( IPackageManagerDebugSettings *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.Management.Deployment.PackageManagerDebugSettings";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI debug_settings_GetTrustLevel( IPackageManagerDebugSettings *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI debug_settings_SetContentGroupStateAsync( IPackageManagerDebugSettings *iface, void *package,
    HSTRING group_name, int state, void **operation )
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op;
    HRESULT hr;

    TRACE( "iface %p, package %p, group_name %s, state %d, operation %p.\n", iface, package,
           debugstr_hstring(group_name), state, operation );

    if (!operation) return E_INVALIDARG;
    *operation = NULL;
    if (FAILED( (hr = register_async_op_create( &op ) ) )) return hr;
    *operation = op;
    return S_OK;
}

static HRESULT WINAPI debug_settings_SetContentGroupStateWithPercentageAsync( IPackageManagerDebugSettings *iface,
    void *package, HSTRING group_name, int state, double percentage, void **operation )
{
    return debug_settings_SetContentGroupStateAsync( iface, package, group_name, state, operation );
}

static const struct IPackageManagerDebugSettingsVtbl debug_settings_vtbl =
{
    debug_settings_QueryInterface,
    debug_settings_AddRef,
    debug_settings_Release,
    /* IInspectable methods */
    debug_settings_GetIids,
    debug_settings_GetRuntimeClassName,
    debug_settings_GetTrustLevel,
    /* IPackageManagerDebugSettings methods */
    debug_settings_SetContentGroupStateAsync,
    debug_settings_SetContentGroupStateWithPercentageAsync,
};

static HRESULT WINAPI package_manager5_DebugSettings( IPackageManager5 *iface, IPackageManagerDebugSettings **settings )
{
    struct pm_debug_settings *impl;

    TRACE( "iface %p, settings %p.\n", iface, settings );

    if (!settings) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPackageManagerDebugSettings_iface.lpVtbl = &debug_settings_vtbl;
    impl->ref = 1;
    *settings = &impl->IPackageManagerDebugSettings_iface;
    return S_OK;
}

static const struct IPackageManager5Vtbl package_manager5_vtbl =
{
    package_manager5_QueryInterface,
    package_manager5_AddRef,
    package_manager5_Release,
    /* IInspectable methods */
    package_manager5_GetIids,
    package_manager5_GetRuntimeClassName,
    package_manager5_GetTrustLevel,
    /* IPackageManager5 methods */
    package_manager5_AddPackageToVolumeAndOptionalPackagesAsync,
    package_manager5_StagePackageToVolumeAndOptionalPackagesAsync,
    package_manager5_RegisterPackageByFamilyNameAndOptionalPackagesAsync,
    package_manager5_DebugSettings,
};

/*
 * The registered package, read from the deployment registration (kernelbase's
 * plane: Packages\<FullName> under the AppModel key, HKCU over HKLM, plus the
 * env-pinned running package and framework the identity APIs answer from). A
 * FindPackages call hands back these records as IPackage rows: the identity
 * fields parse out of the full name (Name_Version_Arch_Publisher grammar),
 * the path is the registration's, and the framework flag its Framework value.
 */

struct package_record
{
    WCHAR full_name[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    WCHAR family_name[256];
    WCHAR path[512];
    BOOL framework;
};

#define MAX_RECORDS 64

/* Parse the full name's identity parts; missing parts answer neutral/zero. */
static void split_full_name( const WCHAR *full, WCHAR *name, DWORD cch_name,
                             PackageVersion *version, ProcessorArchitecture *arch,
                             WCHAR *publisher, DWORD cch_publisher )
{
    WCHAR ver[32];
    const WCHAR *p = full, *end;
    SIZE_T i = 0;

    if (name) name[0] = 0;
    if (publisher) publisher[0] = 0;
    if (version) version->Major = version->Minor = version->Build = version->Revision = 0;
    if (arch) *arch = ProcessorArchitecture_Neutral;
    if (!full || !full[0]) return;

    end = wcschr( p, L'_' );
    if (!end) end = p + lstrlenW( p );
    if (name)
    {
        for (i = 0; p + i < end && i + 1 < cch_name; i++) name[i] = p[i];
        name[i] = 0;
    }
    if (!*end) return;
    p = end + 1;

    /* version: four decimal fields; a short one is a short version, not an error */
    end = wcschr( p, L'_' );
    i = end ? (SIZE_T)(end - p) : lstrlenW( p );
    if (i < ARRAY_SIZE(ver))
    {
        memcpy( ver, p, i * sizeof(WCHAR) );
        ver[i] = 0;
        if (version) swscanf( ver, L"%hu.%hu.%hu.%hu",
                &version->Major, &version->Minor, &version->Build, &version->Revision );
    }
    if (!end) return;
    p = end + 1;

    end = wcschr( p, L'_' );
    if (end)
    {
        if (arch)
        {
            if (!wcsncmp( p, L"x86", 3 ) && (end - p == 3 )) *arch = ProcessorArchitecture_X86;
            else if (!wcsncmp( p, L"x64", 3 ) && (end - p == 3 )) *arch = ProcessorArchitecture_X64;
            else if (!wcsncmp( p, L"arm64", 5 ) && (end - p == 5 )) *arch = ProcessorArchitecture_Arm64;
            else if (!wcsncmp( p, L"arm", 3 ) && (end - p == 3 )) *arch = ProcessorArchitecture_Arm;
            else if (!wcsncmp( p, L"neutral", 7 ) && (end - p == 7 )) *arch = ProcessorArchitecture_Neutral;
        }
        if (!*end) return;
        p = end + 1;  /* skip ResourceId (empty for 'Name_Version_Arch__Publisher') */
        end = wcschr( p, L'_' );
        if (end) p = end + 1;
    }
    if (publisher) lstrcpynW( publisher, p, cch_publisher );
}

struct package
{
    IPackage IPackage_iface;
    IPackage2 IPackage2_iface;
    IPackage3 IPackage3_iface;
    const void **IPackage4_vtbl;
    IPackageId IPackageId_iface;
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    LONG ref;
    struct package_record rec;
};

static inline struct package *impl_from_IPackage( IPackage *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackage_iface );
}

static inline struct package *impl_from_IPackageId( IPackageId *iface )
{
    return CONTAINING_RECORD( iface, struct package, IPackageId_iface );
}

static HRESULT package_create( const struct package_record *rec, struct package **ret );

static HRESULT WINAPI package_QueryInterface( IPackage *iface, REFIID iid, void **out )
{
    struct package *impl = impl_from_IPackage( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackage ))
    {
        *out = &impl->IPackage_iface;
    }
    else if (IsEqualGUID( iid, &IID_IPackage2 ))
    {
        *out = &impl->IPackage2_iface;
    }
    else if (IsEqualGUID( iid, &IID_IPackage3 ))
    {
        *out = &impl->IPackage3_iface;
    }
    else if (IsEqualGUID( iid, &IID_IPackage4_local ))
    {
        *out = &impl->IPackage4_vtbl;
    }
    else if (IsEqualGUID( iid, &IID_IPackageId ))
    {
        *out = &impl->IPackageId_iface;
    }
    else if (IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
    }
    else if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
    }
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI package_AddRef( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_Release( IPackage *iface )
{
    struct package *impl = impl_from_IPackage( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_GetIids( IPackage *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_GetRuntimeClassName( IPackage *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.Package";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_GetTrustLevel( IPackage *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_get_Id( IPackage *iface, IPackageId **value )
{
    struct package *impl = impl_from_IPackage( iface );

    *value = &impl->IPackageId_iface;
    IPackageId_AddRef( *value );
    return S_OK;
}

static const struct IStorageFolderVtbl package_folder_vtbl;
static const struct IStorageItemVtbl package_item_vtbl;

struct package_folder
{
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    LONG ref;
    WCHAR full_name[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    WCHAR path[MAX_PATH];
};

static inline struct package_folder *folder_from_IStorageFolder( IStorageFolder *iface )
{
    return CONTAINING_RECORD( iface, struct package_folder, IStorageFolder_iface );
}

static inline struct package_folder *folder_from_IStorageItem( IStorageItem *iface )
{
    return CONTAINING_RECORD( iface, struct package_folder, IStorageItem_iface );
}

static HRESULT WINAPI package_get_InstalledLocation( IPackage *iface, IStorageFolder **value )
{
    struct package *impl = impl_from_IPackage( iface );
    struct package_folder *folder;

    if (!value) return E_INVALIDARG;
    if (!(folder = calloc( 1, sizeof(*folder) ))) return E_OUTOFMEMORY;
    folder->IStorageFolder_iface.lpVtbl = &package_folder_vtbl;
    folder->IStorageItem_iface.lpVtbl = &package_item_vtbl;
    folder->ref = 1;
    lstrcpynW( folder->full_name, impl->rec.full_name, ARRAY_SIZE(folder->full_name) );
    lstrcpynW( folder->path, impl->rec.path, ARRAY_SIZE(folder->path) );
    *value = &folder->IStorageFolder_iface;
    return S_OK;
}

static HRESULT WINAPI package_get_IsFramework( IPackage *iface, boolean *value )
{
    struct package *impl = impl_from_IPackage( iface );

    *value = impl->rec.framework;
    return S_OK;
}

static HRESULT create_package_vectorview( struct package **items, ULONG count, IVectorView_Package **value );

/*
 * The dependency graph: <PackageDependency Name="..." MinVersion="..."/> names
 * a package family and a version floor, and registration (manifest.c's
 * process_dependencies) resolves each against the staged framework set,
 * writing the resolved full name into a numbered
 * AppModel\Packages\<FullName>\Dependencies\<index> subkey and, as the legacy
 * shape, into the package's Dependencies multi-sz value. The rows IPackage::
 * Dependencies hands back are that graph, read through the same registration
 * the FindPackages calls answer from: HKCU's shadow over HKLM's, framework
 * flag and path from the framework's own key. A hand-seeded key naming only
 * the family resolves to the staged package prefixed by it, at a version at
 * least the entry's MinVersion; with no recorded graph the package's own
 * AppxManifest.xml <PackageDependency> entries answer.
 */

#define APPMODEL_PACKAGES_KEY L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages"

/* 'major.minor.build.revision' into a PackageVersion; short versions have
 * implicit zero tails. */
static void parse_pkg_version( const WCHAR *s, PackageVersion *v )
{
    WORD *fields = (WORD *)v;
    int i;

    v->Major = v->Minor = v->Build = v->Revision = 0;
    for (i = 0; i < 4 && s && *s; i++)
    {
        WCHAR *end = NULL;
        unsigned long n = wcstoul( s, &end, 10 );
        if (!end || end == s) break;
        fields[i] = (WORD)n;
        s = end;
        if (*s == L'.') s++;
        else break;
    }
}

/* -1 when a is older, 0 equal, 1 newer. */
static int cmp_pkg_version( const PackageVersion *a, const PackageVersion *b )
{
    const WORD *fa = (const WORD *)a, *fb = (const WORD *)b;
    int i;

    for (i = 0; i < 4; i++)
        if (fa[i] != fb[i]) return fa[i] < fb[i] ? -1 : 1;
    return 0;
}

static BOOL pkg_version_satisfies( const PackageVersion *installed, const WCHAR *min )
{
    PackageVersion floor;

    if (!min || !min[0]) return TRUE;
    parse_pkg_version( min, &floor );
    return cmp_pkg_version( installed, &floor ) >= 0;
}

static int pkg_arch_score( ProcessorArchitecture arch )
{
#ifdef _WIN64
    if (arch == ProcessorArchitecture_X64) return 3;
    if (arch == ProcessorArchitecture_Neutral) return 2;
    if (arch == ProcessorArchitecture_X86) return 1;
#else
    if (arch == ProcessorArchitecture_X86) return 3;
    if (arch == ProcessorArchitecture_Neutral) return 2;
#endif
    return 0;
}

/* Family name in, staged full name out: the package key prefixed by it whose
 * version is the lowest one at least MinVersion (the framework the app was
 * built against before its next compatible bump). */
static BOOL dependency_find_full_name( HKEY root, const WCHAR *family, const WCHAR *min_version,
                                       WCHAR *full, DWORD cch )
{
    HKEY hkey;
    DWORD i = 0;
    SIZE_T n = lstrlenW( family );
    WCHAR best[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    PackageVersion best_ver;
    int best_arch = -1;
    BOOL have_best = FALSE;

    if (RegOpenKeyExW( root, APPMODEL_PACKAGES_KEY, 0, KEY_READ, &hkey )) return FALSE;

    for (;; i++)
    {
        WCHAR cand[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
        DWORD size = ARRAY_SIZE(cand);
        PackageVersion ver;
        ProcessorArchitecture arch = ProcessorArchitecture_Neutral;
        int ascore;

        if (RegEnumKeyExW( hkey, i, cand, &size, NULL, NULL, NULL, NULL )) break;
        if (wcsnicmp( cand, family, n ) || cand[n] != L'_') continue;

        ver.Major = ver.Minor = ver.Build = ver.Revision = 0;
        split_full_name( cand, NULL, 0, &ver, &arch, NULL, 0 );
        ascore = pkg_arch_score( arch );
        if (!ascore || !pkg_version_satisfies( &ver, min_version )) continue;

        if (have_best && (ascore < best_arch ||
            (ascore == best_arch && cmp_pkg_version( &ver, &best_ver ) >= 0)))
            continue;
        lstrcpynW( best, cand, ARRAY_SIZE(best) );
        best_ver = ver;
        best_arch = ascore;
        have_best = TRUE;
    }

    RegCloseKey( hkey );
    if (!have_best) return FALSE;
    lstrcpynW( full, best, cch );
    return TRUE;
}

/*
 * One graph row in, one record out. The entry is a full name (its own key
 * answers) or a bare family (the staged package prefixed by it answers, at a
 * version at least min_version). HKCU shadows HKLM.
 */
static BOOL dependency_record_fill( const WCHAR *entry, const WCHAR *min_version,
                                    struct package_record *rec )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    WCHAR full[PACKAGE_FULL_NAME_MAX_LENGTH + 1], subkey[640];
    SIZE_T r;

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        DWORD type = 0, len = 0, fw = 0;
        HKEY hkey;

        lstrcpynW( full, entry, ARRAY_SIZE(full) );
        swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full );
        if (!RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey ))
        {
            /* the entry is a full name and its key is present: the floor must
             * be met by the version inside the name itself */
            PackageVersion ver;

            ver.Major = ver.Minor = ver.Build = ver.Revision = 0;
            split_full_name( full, NULL, 0, &ver, NULL, NULL, 0 );
            if (!pkg_version_satisfies( &ver, min_version ))
            {
                RegCloseKey( hkey );
                continue;
            }
        }
        else
        {
            if (!dependency_find_full_name( roots[r], entry, min_version, full, ARRAY_SIZE(full) ))
                continue;
            swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full );
            if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey )) continue;
        }

        rec->full_name[0] = rec->family_name[0] = rec->path[0] = 0;
        rec->framework = TRUE;
        lstrcpynW( rec->full_name, full, ARRAY_SIZE(rec->full_name) );

        len = sizeof(fw);
        type = 0;
        if (RegQueryValueExW( hkey, L"Framework", NULL, &type, (BYTE *)&fw, &len ) == ERROR_SUCCESS
            && type == REG_DWORD)
            rec->framework = fw;
        len = sizeof(rec->path);
        type = 0;
        RegQueryValueExW( hkey, L"PackagePath", NULL, &type, (BYTE *)rec->path, &len );
        RegCloseKey( hkey );

        if (!rec->path[0])
        {
            UINT32 path_len = ARRAY_SIZE(rec->path);
            GetPackagePathByFullName( rec->full_name, &path_len, rec->path );
        }
        {
            UINT32 family_len = ARRAY_SIZE(rec->family_name);
            PackageFamilyNameFromFullName( rec->full_name, &family_len, rec->family_name );
        }
        return TRUE;
    }

    return FALSE;
}

/* The numbered-subkey graph: Dependencies\0, \1, ... dense from 0, each
 * carrying the resolved FullName (a Name naming the family answers too) and
 * the MinVersion floor. Enumeration stops at the first missing index. */
static ULONG dependency_read_subkeys( HKEY pkg_key, struct package **items, ULONG max )
{
    WCHAR slot[32];
    HKEY hkey;
    ULONG count = 0;

    if (RegOpenKeyExW( pkg_key, L"Dependencies", 0, KEY_READ, &hkey )) return 0;

    for (ULONG i = 0; count < max; i++)
    {
        WCHAR entry[PACKAGE_FULL_NAME_MAX_LENGTH + 1] = {0}, minv[64] = {0};
        struct package_record rec;
        HKEY sub;
        DWORD size, type;

        swprintf( slot, ARRAY_SIZE(slot), L"%lu", i );
        if (RegOpenKeyExW( hkey, slot, 0, KEY_READ, &sub )) break;

        size = sizeof(entry);
        type = 0;
        if (RegQueryValueExW( sub, L"FullName", NULL, &type, (BYTE *)entry, &size ) != ERROR_SUCCESS
            || !entry[0])
        {
            size = sizeof(entry);
            type = 0;
            entry[0] = 0;
            RegQueryValueExW( sub, L"Name", NULL, &type, (BYTE *)entry, &size );
        }
        entry[ARRAY_SIZE(entry) - 1] = 0;

        size = sizeof(minv);
        type = 0;
        minv[0] = 0;
        RegQueryValueExW( sub, L"MinVersion", NULL, &type, (BYTE *)minv, &size );
        minv[ARRAY_SIZE(minv) - 1] = 0;
        RegCloseKey( sub );

        if (!entry[0]) continue;
        if (!dependency_record_fill( entry, minv, &rec )) continue;
        if (SUCCEEDED(package_create( &rec, &items[count] ))) count++;
    }

    RegCloseKey( hkey );
    return count;
}

/* The legacy shape: the Dependencies REG_MULTI_SZ of resolved full names (a
 * bare-family entry resolves to the staged package prefixed by it). */
static ULONG dependency_read_value( HKEY pkg_key, struct package **items, ULONG max )
{
    WCHAR *buf = NULL, *p, *end;
    DWORD size = 0, type = 0;
    ULONG count = 0;

    if (RegQueryValueExW( pkg_key, L"Dependencies", NULL, &type, NULL, &size ) != ERROR_SUCCESS
        || type != REG_MULTI_SZ || size < sizeof(WCHAR) || !(buf = malloc( size + sizeof(WCHAR) )))
        return 0;

    size += sizeof(WCHAR);  /* room for the closing NUL a short value may omit */
    type = 0;
    if (RegQueryValueExW( pkg_key, L"Dependencies", NULL, &type, (BYTE *)buf, &size ) == ERROR_SUCCESS)
    {
        for (p = buf, end = (WCHAR *)((BYTE *)buf + size); p < end && *p && count < max;
             p += lstrlenW( p ) + 1)
        {
            struct package_record rec;

            if (!dependency_record_fill( p, NULL, &rec )) continue;
            if (SUCCEEDED(package_create( &rec, &items[count] ))) count++;
        }
    }

    free( buf );
    return count;
}

/* No recorded graph: the package's own AppxManifest.xml answers, resolving its
 * <PackageDependency Name MinVersion> entries against the staged set. */
static ULONG dependency_read_manifest( HKEY pkg_key, struct package **items, ULONG max )
{
    WCHAR path[MAX_PATH + 32];
    DWORD size = sizeof(path), type = 0;
    HANDLE hFile;
    DWORD file_size, read_bytes;
    char *raw = NULL;
    HGLOBAL hMem = NULL;
    IStream *stream = NULL;
    IXmlReader *reader = NULL;
    XmlNodeType node_type;
    BOOL in_dependencies = FALSE;
    ULONG count = 0;

    if (RegQueryValueExW( pkg_key, L"PackagePath", NULL, &type, (BYTE *)path, &size ) != ERROR_SUCCESS
        || !path[0])
        return 0;
    path[ARRAY_SIZE(path) - 1] = 0;
    path[ARRAY_SIZE(path) - 17] = 0; /* leave room for L"\\AppxManifest.xml" */
    lstrcatW( path, L"\\AppxManifest.xml" );

    hFile = CreateFileW( path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE) return 0;
    file_size = GetFileSize( hFile, NULL );
    if (!file_size || file_size == INVALID_FILE_SIZE || !(raw = malloc( file_size ))
        || !ReadFile( hFile, raw, file_size, &read_bytes, NULL ) || !read_bytes)
    {
        CloseHandle( hFile );
        free( raw );
        return 0;
    }
    CloseHandle( hFile );

    if ((hMem = GlobalAlloc( GMEM_MOVEABLE, read_bytes )))
    {
        memcpy( GlobalLock( hMem ), raw, read_bytes );
        GlobalUnlock( hMem );
    }
    free( raw );
    if (!hMem) return 0;

    if (FAILED(CreateStreamOnHGlobal( hMem, TRUE, &stream ))) { GlobalFree( hMem ); return 0; }
    if (FAILED(CreateXmlReader( &IID_IXmlReader, (void **)&reader, NULL )))
    {
        IStream_Release( stream );
        return 0;
    }
    if (FAILED(IXmlReader_SetInput( reader, (IUnknown *)stream ))) goto done;

    while (IXmlReader_Read( reader, &node_type ) == S_OK)
    {
        const WCHAR *local_name = NULL;

        if (node_type == XmlNodeType_EndElement)
        {
            IXmlReader_GetLocalName( reader, &local_name, NULL );
            if (local_name && !wcscmp( local_name, L"Dependencies" )) in_dependencies = FALSE;
            continue;
        }
        if (node_type != XmlNodeType_Element) continue;

        IXmlReader_GetLocalName( reader, &local_name, NULL );
        if (!local_name) continue;
        if (!wcscmp( local_name, L"Dependencies" ))
        {
            in_dependencies = TRUE;
            continue;
        }
        if (in_dependencies && !wcscmp( local_name, L"PackageDependency" ) && count < max)
        {
            WCHAR name[256] = {0}, minv[64] = {0};

            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    const WCHAR *aname = NULL, *aval = NULL;
                    IXmlReader_GetLocalName( reader, &aname, NULL );
                    IXmlReader_GetValue( reader, &aval, NULL );
                    if (aname && aval)
                    {
                        if (!wcscmp( aname, L"Name" )) lstrcpynW( name, aval, ARRAY_SIZE(name) );
                        else if (!wcscmp( aname, L"MinVersion" )) lstrcpynW( minv, aval, ARRAY_SIZE(minv) );
                    }
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
            if (name[0])
            {
                struct package_record rec;
                if (dependency_record_fill( name, minv, &rec )
                    && SUCCEEDED(package_create( &rec, &items[count] ))) count++;
            }
        }
    }

done:
    IXmlReader_Release( reader );
    IStream_Release( stream );
    return count;
}

static HRESULT WINAPI package_get_Dependencies( IPackage *iface, IVectorView_Package **value )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    struct package *impl = impl_from_IPackage( iface );
    struct package *items[MAX_RECORDS];
    ULONG count = 0;
    SIZE_T r;
    HRESULT hr;

    if (!value) return E_INVALIDARG;

    /* the first hive holding a graph answers; an unregistered package has none.
     * inside one hive: the numbered subkeys, then the legacy value, then the
     * package's own manifest. */
    for (r = 0; r < ARRAY_SIZE(roots) && !count; r++)
    {
        WCHAR subkey[640];
        HKEY hkey;

        swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, impl->rec.full_name );
        if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey )) continue;

        if ((count = dependency_read_subkeys( hkey, items, MAX_RECORDS ))) goto done;
        if ((count = dependency_read_value( hkey, items, MAX_RECORDS ))) goto done;
        count = dependency_read_manifest( hkey, items, MAX_RECORDS );
done:
        RegCloseKey( hkey );
    }

    hr = create_package_vectorview( items, count, value );
    for (ULONG i = 0; i < count; i++) IPackage_Release( &items[i]->IPackage_iface );
    return hr;
}

static const struct IPackageVtbl package_vtbl =
{
    package_QueryInterface,
    package_AddRef,
    package_Release,
    /* IInspectable methods */
    package_GetIids,
    package_GetRuntimeClassName,
    package_GetTrustLevel,
    /* IPackage methods */
    package_get_Id,
    package_get_InstalledLocation,
    package_get_IsFramework,
    package_get_Dependencies,
};

/* IPackageId: every field is a read of the record the row was created from. */

static HRESULT WINAPI packageid_QueryInterface( IPackageId *iface, REFIID iid, void **out )
{
    struct package *impl = impl_from_IPackageId( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageId ))
    {
        *out = &impl->IPackageId_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI packageid_AddRef( IPackageId *iface )
{
    struct package *impl = impl_from_IPackageId( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI packageid_Release( IPackageId *iface )
{
    struct package *impl = impl_from_IPackageId( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI packageid_GetIids( IPackageId *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI packageid_GetRuntimeClassName( IPackageId *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.ApplicationModel.PackageId";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI packageid_GetTrustLevel( IPackageId *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT packageid_str( struct package *impl, const WCHAR *value, HSTRING *str )
{
    if (!value || !value[0])
    {
        *str = NULL;
        return S_OK;
    }
    return WindowsCreateString( value, lstrlenW( value ), str );
}

static HRESULT WINAPI packageid_get_Name( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );
    WCHAR name[256];

    split_full_name( impl->rec.full_name, name, ARRAY_SIZE(name), NULL, NULL, NULL, 0 );
    return packageid_str( impl, name, value );
}

static HRESULT WINAPI packageid_get_Version( IPackageId *iface, PackageVersion *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    split_full_name( impl->rec.full_name, NULL, 0, value, NULL, NULL, 0 );
    return S_OK;
}

static HRESULT WINAPI packageid_get_Architecture( IPackageId *iface, ProcessorArchitecture *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    split_full_name( impl->rec.full_name, NULL, 0, NULL, value, NULL, 0 );
    return S_OK;
}

static HRESULT WINAPI packageid_get_ResourceId( IPackageId *iface, HSTRING *value )
{
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI packageid_get_Publisher( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );
    WCHAR publisher[256];

    split_full_name( impl->rec.full_name, NULL, 0, NULL, NULL, publisher, ARRAY_SIZE(publisher) );
    return packageid_str( impl, publisher, value );
}

static HRESULT WINAPI packageid_get_PublisherId( IPackageId *iface, HSTRING *value )
{
    /* the registration plane knows the full name's publisher token, which is
     * what PublisherId reports for these packages */
    return packageid_get_Publisher( iface, value );
}

static HRESULT WINAPI packageid_get_FullName( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    return packageid_str( impl, impl->rec.full_name, value );
}

static HRESULT WINAPI packageid_get_FamilyName( IPackageId *iface, HSTRING *value )
{
    struct package *impl = impl_from_IPackageId( iface );

    return packageid_str( impl, impl->rec.family_name, value );
}

static const struct IPackageIdVtbl packageid_vtbl =
{
    packageid_QueryInterface,
    packageid_AddRef,
    packageid_Release,
    /* IInspectable methods */
    packageid_GetIids,
    packageid_GetRuntimeClassName,
    packageid_GetTrustLevel,
    /* IPackageId methods */
    packageid_get_Name,
    packageid_get_Version,
    packageid_get_Architecture,
    packageid_get_ResourceId,
    packageid_get_Publisher,
    packageid_get_PublisherId,
    packageid_get_FullName,
    packageid_get_FamilyName,
};

/* InstalledLocation's folder: the item face carries the path, the folder face
 * is the handle a caller digs into with the async methods (unimplemented). */

#define DEFINE_PACKAGE_QI( name, iface_type, member )                                                 \
    static HRESULT WINAPI name##_QueryInterface( iface_type *iface, REFIID iid, void **out )          \
    {                                                                                                 \
        struct package *impl = CONTAINING_RECORD( iface, struct package, member );                    \
        return package_QueryInterface( &impl->IPackage_iface, iid, out );                             \
    }                                                                                                 \
    static ULONG WINAPI name##_AddRef( iface_type *iface )                                            \
    {                                                                                                 \
        struct package *impl = CONTAINING_RECORD( iface, struct package, member );                    \
        return InterlockedIncrement( &impl->ref );                                                    \
    }                                                                                                 \
    static ULONG WINAPI name##_Release( iface_type *iface )                                           \
    {                                                                                                 \
        struct package *impl = CONTAINING_RECORD( iface, struct package, member );                    \
        ULONG ref = InterlockedDecrement( &impl->ref );                                               \
        if (!ref) free( impl );                                                                       \
        return ref;                                                                                   \
    }

static HRESULT WINAPI package_folder_QueryInterface( IStorageFolder *iface, REFIID iid, void **out )
{
    struct package_folder *impl = folder_from_IStorageFolder( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IStorageFolder ))
    {
        *out = &impl->IStorageFolder_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IStorageItem ))
    {
        *out = &impl->IStorageItem_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_folder_AddRef( IStorageFolder *iface )
{
    struct package_folder *impl = folder_from_IStorageFolder( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_folder_Release( IStorageFolder *iface )
{
    struct package_folder *impl = folder_from_IStorageFolder( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_item_QueryInterface( IStorageItem *iface, REFIID iid, void **out )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    return package_folder_QueryInterface( &impl->IStorageFolder_iface, iid, out );
}

static ULONG WINAPI package_item_AddRef( IStorageItem *iface )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_item_Release( IStorageItem *iface )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_folder_GetIids( IStorageFolder *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_folder_GetRuntimeClassName( IStorageFolder *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Storage.StorageFolder";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_folder_GetTrustLevel( IStorageFolder *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

#define FOLDER_METHODS( pfx ) \
    static HRESULT WINAPI pfx##_CreateFileAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_CreateFileAsync( IStorageFolder *iface, HSTRING name, \
            CreationCollisionOption option, IAsyncOperation_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_CreateFolderAsyncOverloadDefaultOptions( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_CreateFolderAsync( IStorageFolder *iface, HSTRING name, \
            CreationCollisionOption option, IAsyncOperation_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFileAsync( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFolderAsync( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetItemAsync( IStorageFolder *iface, HSTRING name, \
            IAsyncOperation_IStorageItem **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFilesAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface, \
            IAsyncOperation_IVectorView_StorageFile **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetFoldersAsyncOverloadDefaultOptionsStartAndCount( IStorageFolder *iface, \
            IAsyncOperation_IVectorView_StorageFolder **operation ) { return E_NOTIMPL; } \
    static HRESULT WINAPI pfx##_GetItemsAsyncOverloadDefaultStartAndCount( IStorageFolder *iface, \
            IAsyncOperation_IVectorView_IStorageItem **operation ) { return E_NOTIMPL; }

FOLDER_METHODS( package_folder )

static const struct IStorageFolderVtbl package_folder_vtbl =
{
    package_folder_QueryInterface,
    package_folder_AddRef,
    package_folder_Release,
    package_folder_GetIids,
    package_folder_GetRuntimeClassName,
    package_folder_GetTrustLevel,
    package_folder_CreateFileAsyncOverloadDefaultOptions,
    package_folder_CreateFileAsync,
    package_folder_CreateFolderAsyncOverloadDefaultOptions,
    package_folder_CreateFolderAsync,
    package_folder_GetFileAsync,
    package_folder_GetFolderAsync,
    package_folder_GetItemAsync,
    package_folder_GetFilesAsyncOverloadDefaultOptionsStartAndCount,
    package_folder_GetFoldersAsyncOverloadDefaultOptionsStartAndCount,
    package_folder_GetItemsAsyncOverloadDefaultStartAndCount,
};

static HRESULT WINAPI package_item_GetIids( IStorageItem *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_item_GetRuntimeClassName( IStorageItem *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Storage.StorageFolder";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_item_GetTrustLevel( IStorageItem *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_item_RenameAsyncOverloadDefaultOptions( IStorageItem *iface, HSTRING name,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_RenameAsync( IStorageItem *iface, HSTRING name, NameCollisionOption option,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_DeleteAsyncOverloadDefaultOptions( IStorageItem *iface,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_DeleteAsync( IStorageItem *iface, StorageDeleteOption option,
        IAsyncAction **operation ) { return E_NOTIMPL; }
static HRESULT WINAPI package_item_GetBasicPropertiesAsync( IStorageItem *iface,
        IAsyncOperation_BasicProperties **operation ) { return E_NOTIMPL; }

static HRESULT WINAPI package_item_get_Name( IStorageItem *iface, HSTRING *value )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );
    WCHAR name[256];

    split_full_name( impl->full_name, name, ARRAY_SIZE(name), NULL, NULL, NULL, 0 );
    return WindowsCreateString( name, lstrlenW( name ), value );
}

static HRESULT WINAPI package_item_get_Path( IStorageItem *iface, HSTRING *value )
{
    struct package_folder *impl = folder_from_IStorageItem( iface );

    if (!impl->path[0])
    {
        *value = NULL;
        return S_OK;
    }
    return WindowsCreateString( impl->path, lstrlenW( impl->path ), value );
}

static HRESULT WINAPI package_item_get_Attributes( IStorageItem *iface, FileAttributes *value )
{
    *value = FileAttributes_Normal;
    return S_OK;
}

static HRESULT WINAPI package_item_get_DateCreated( IStorageItem *iface, DateTime *value )
{
    memset( value, 0, sizeof(*value) );
    return S_OK;
}

static HRESULT WINAPI package_item_IsOfType( IStorageItem *iface, StorageItemTypes type, boolean *value )
{
    *value = type == StorageItemTypes_Folder;
    return S_OK;
}

static const struct IStorageItemVtbl package_item_vtbl =
{
    package_item_QueryInterface,
    package_item_AddRef,
    package_item_Release,
    package_item_GetIids,
    package_item_GetRuntimeClassName,
    package_item_GetTrustLevel,
    package_item_RenameAsyncOverloadDefaultOptions,
    package_item_RenameAsync,
    package_item_DeleteAsyncOverloadDefaultOptions,
    package_item_DeleteAsync,
    package_item_GetBasicPropertiesAsync,
    package_item_get_Name,
    package_item_get_Path,
    package_item_get_Attributes,
    package_item_get_DateCreated,
    package_item_IsOfType,
};

/* --- AppDisplayInfo, AppListEntry, IVectorView<AppListEntry>, IAsyncOperation<boolean> --- */

static const GUID IID_IAppDisplayInfo_local =
    { 0x1aeb1103, 0xe4d4, 0x41aa, { 0xa4, 0xf6, 0xc4, 0xa2, 0x76, 0xe7, 0x9e, 0xac } };
static const GUID IID_IAppListEntry_local =
    { 0xef00f07f, 0x2108, 0x490a, { 0x87, 0x7a, 0x8a, 0x9f, 0x17, 0xc2, 0x5f, 0xad } };
static const GUID IID_IAppListEntry2_local =
    { 0xd0a618ad, 0xbf35, 0x42ac, { 0xac, 0x06, 0x86, 0xee, 0xeb, 0x41, 0xd0, 0x4b } };
static const GUID IID_IAppListEntry3_local =
    { 0x6099f28d, 0xfc32, 0x470a, { 0xbc, 0x69, 0x4b, 0x06, 0x1a, 0x76, 0xef, 0x2e } };
static const GUID IID_IVectorView_AppListEntry_local =
    { 0x920c8b92, 0xd5ef, 0x5899, { 0x87, 0x76, 0x2a, 0xd9, 0x7a, 0xca, 0x6e, 0x1d } };
static const GUID IID_IIterable_AppListEntry_local =
    { 0x86f4d4ef, 0xd8fd, 0x5fb5, { 0x80, 0x7c, 0x72, 0xda, 0x8f, 0xc9, 0xe5, 0x44 } };
static const GUID IID_IIterator_AppListEntry_local =
    { 0xb93e2028, 0x50bc, 0x599e, { 0xb3, 0xd9, 0x42, 0x7b, 0x61, 0xd2, 0x6c, 0x01 } };
static const GUID IID_IAsyncOperation_AppListEntry_local =
    { 0xd3bcf8a0, 0x3538, 0x5dae, { 0x98, 0xd7, 0x1f, 0x2a, 0xb8, 0x8c, 0x3f, 0x01 } };
static const GUID IID_IAsyncOperation_boolean_local =
    { 0xcdb5efb3, 0x5788, 0x509d, { 0x9b, 0xe1, 0x71, 0xcc, 0xb8, 0xa3, 0x36, 0x2a } };

struct bool_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    LONG ref;
    IUnknown *handler;
    boolean result;
};

static HRESULT WINAPI bool_op_QI( void *iface, REFIID iid, void **out )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAsyncOperation_boolean_local ))
    {
        *out = &impl->vtbl_op;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->vtbl_info;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI bool_op_AddRef( void *iface )
{
    return InterlockedIncrement( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op )->ref );
}
static ULONG WINAPI bool_op_Release( void *iface )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->handler) IUnknown_Release( impl->handler );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI bool_op_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI bool_op_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.IAsyncOperation`1<Boolean>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI bool_op_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI bool_op_put_Completed( void *iface, void *handler )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (impl->handler) IUnknown_Release( impl->handler );
    impl->handler = (IUnknown *)handler;
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, AsyncStatus ) = (void *)vtbl[3];
        IUnknown_AddRef( impl->handler );
        if (invoke) invoke( handler, iface, Completed );
    }
    return S_OK;
}
static HRESULT WINAPI bool_op_get_Completed( void *iface, void **handler )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( impl->handler );
    return S_OK;
}
static HRESULT WINAPI bool_op_GetResults( void *iface, boolean *res )
{
    struct bool_async_op *impl = CONTAINING_RECORD( iface, struct bool_async_op, vtbl_op );
    if (!res) return E_INVALIDARG;
    *res = impl->result;
    return S_OK;
}
static HRESULT WINAPI bool_info_QI( void *iface, REFIID iid, void **out )
{
    return bool_op_QI( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_info )->vtbl_op, iid, out );
}
static ULONG WINAPI bool_info_AddRef( void *iface )
{
    return bool_op_AddRef( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_info )->vtbl_op );
}
static ULONG WINAPI bool_info_Release( void *iface )
{
    return bool_op_Release( &CONTAINING_RECORD( iface, struct bool_async_op, vtbl_info )->vtbl_op );
}
static HRESULT WINAPI bool_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI bool_info_get_Status( void *iface, AsyncStatus *st ) { if (st) *st = Completed; return S_OK; }
static HRESULT WINAPI bool_info_get_ErrorCode( void *iface, HRESULT *code ) { if (code) *code = S_OK; return S_OK; }
static HRESULT WINAPI bool_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI bool_info_Close( void *iface ) { return S_OK; }
static const void *bool_op_vtbl[] =
{
    bool_op_QI, bool_op_AddRef, bool_op_Release,
    bool_op_GetIids, bool_op_GetRuntimeClassName, bool_op_GetTrustLevel,
    bool_op_put_Completed, bool_op_get_Completed, bool_op_GetResults,
};
static const void *bool_info_vtbl[] =
{
    bool_info_QI, bool_info_AddRef, bool_info_Release,
    bool_op_GetIids, bool_op_GetRuntimeClassName, bool_op_GetTrustLevel,
    bool_info_get_Id, bool_info_get_Status, bool_info_get_ErrorCode,
    bool_info_Cancel, bool_info_Close,
};

struct app_display_info
{
    const void *vtbl;
    LONG ref;
    WCHAR display_name[256];
    WCHAR description[512];
};

static HRESULT WINAPI display_info_QI( void *iface, REFIID iid, void **out )
{
    struct app_display_info *impl = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAppDisplayInfo_local ))
    {
        *out = &impl->vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI display_info_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct app_display_info *)iface)->ref );
}
static ULONG WINAPI display_info_Release( void *iface )
{
    struct app_display_info *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI display_info_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI display_info_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.AppDisplayInfo";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI display_info_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI display_info_get_DisplayName( void *iface, HSTRING *value )
{
    struct app_display_info *impl = iface;
    if (!value) return E_INVALIDARG;
    return WindowsCreateString( impl->display_name, lstrlenW( impl->display_name ), value );
}
static HRESULT WINAPI display_info_get_Description( void *iface, HSTRING *value )
{
    struct app_display_info *impl = iface;
    if (!value) return E_INVALIDARG;
    return WindowsCreateString( impl->description, lstrlenW( impl->description ), value );
}
static HRESULT WINAPI display_info_GetLogo( void *iface, double w, double h, void **value )
{
    if (value) *value = NULL;
    return S_OK;
}
static const void *app_display_info_vtbl[] =
{
    display_info_QI, display_info_AddRef, display_info_Release,
    display_info_GetIids, display_info_GetRuntimeClassName, display_info_GetTrustLevel,
    display_info_get_DisplayName, display_info_get_Description, display_info_GetLogo,
};

struct app_list_entry
{
    const void *vtbl1;
    const void *vtbl2;
    const void *vtbl3;
    LONG ref;
    BOOL hidden;
    WCHAR install_path[MAX_PATH];
    WCHAR executable[MAX_PATH];
    WCHAR app_id[128];
    WCHAR aumid[256];
    WCHAR display_name[256];
    WCHAR description[512];
};

static inline struct app_list_entry *entry_from_vtbl1( void *iface )
{
    return (struct app_list_entry *)iface;
}

static HRESULT WINAPI entry_QI( void *iface, REFIID iid, void **out )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAppListEntry_local ))
    {
        *out = &impl->vtbl1;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAppListEntry2_local ))
    {
        *out = &impl->vtbl2;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAppListEntry3_local ))
    {
        *out = &impl->vtbl3;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI entry_AddRef( void *iface )
{
    return InterlockedIncrement( &entry_from_vtbl1( iface )->ref );
}
static ULONG WINAPI entry_Release( void *iface )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI entry_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI entry_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.ApplicationModel.Core.AppListEntry";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI entry_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI entry_get_DisplayInfo( void *iface, void **value )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    struct app_display_info *info;
    if (!value) return E_INVALIDARG;
    if (!(info = calloc( 1, sizeof(*info) ))) return E_OUTOFMEMORY;
    info->vtbl = app_display_info_vtbl;
    info->ref = 1;
    lstrcpynW( info->display_name, impl->display_name, ARRAY_SIZE(info->display_name) );
    lstrcpynW( info->description, impl->description, ARRAY_SIZE(info->description) );
    *value = &info->vtbl;
    return S_OK;
}
static HRESULT WINAPI entry_LaunchAsync( void *iface, void **operation )
{
    struct app_list_entry *impl = entry_from_vtbl1( iface );
    struct bool_async_op *op;
    WCHAR exe_path[MAX_PATH * 2];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    BOOL ok = FALSE;

    TRACE( "iface %p, install=%s, exe=%s\n", iface, debugstr_w(impl->install_path), debugstr_w(impl->executable) );
    if (!operation) return E_INVALIDARG;
    if (!(op = calloc( 1, sizeof(*op) ))) return E_OUTOFMEMORY;
    op->vtbl_op = bool_op_vtbl;
    op->vtbl_info = bool_info_vtbl;
    op->ref = 1;

    if (impl->install_path[0] && impl->executable[0])
    {
        if (impl->executable[0] && impl->executable[1] == L':')
            lstrcpynW( exe_path, impl->executable, ARRAY_SIZE(exe_path) );
        else
            swprintf( exe_path, ARRAY_SIZE(exe_path), L"%s\\%s", impl->install_path, impl->executable );
        memset( &si, 0, sizeof(si) );
        si.cb = sizeof(si);
        memset( &pi, 0, sizeof(pi) );
        if (CreateProcessW( exe_path, NULL, NULL, NULL, FALSE, 0, NULL, impl->install_path, &si, &pi ))
        {
            TRACE( "Launched pid=%lu exe=%s\n", pi.dwProcessId, debugstr_w(exe_path) );
            CloseHandle( pi.hThread );
            CloseHandle( pi.hProcess );
            ok = TRUE;
        }
        else
        {
            WARN( "CreateProcessW(%s) failed err=%lu\n", debugstr_w(exe_path), GetLastError() );
        }
    }
    op->result = ok;
    *operation = &op->vtbl_op;
    return S_OK;
}
static HRESULT WINAPI entry2_QI( void *iface, REFIID iid, void **out )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 );
    return entry_QI( &impl->vtbl1, iid, out );
}
static ULONG WINAPI entry2_AddRef( void *iface )
{
    return entry_AddRef( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 )->vtbl1 );
}
static ULONG WINAPI entry2_Release( void *iface )
{
    return entry_Release( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 )->vtbl1 );
}
static HRESULT WINAPI entry2_get_AppUserModelId( void *iface, HSTRING *value )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl2 );
    if (!value) return E_INVALIDARG;
    return WindowsCreateString( impl->aumid, lstrlenW( impl->aumid ), value );
}
static HRESULT WINAPI entry3_QI( void *iface, REFIID iid, void **out )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 );
    return entry_QI( &impl->vtbl1, iid, out );
}
static ULONG WINAPI entry3_AddRef( void *iface )
{
    return entry_AddRef( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 )->vtbl1 );
}
static ULONG WINAPI entry3_Release( void *iface )
{
    return entry_Release( &CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 )->vtbl1 );
}
static HRESULT WINAPI entry3_LaunchForUserAsync( void *iface, void *user, void **operation )
{
    struct app_list_entry *impl = CONTAINING_RECORD( iface, struct app_list_entry, vtbl3 );
    (void)user;
    return entry_LaunchAsync( &impl->vtbl1, operation );
}
static const void *app_list_entry_vtbl1[] =
{
    entry_QI, entry_AddRef, entry_Release,
    entry_GetIids, entry_GetRuntimeClassName, entry_GetTrustLevel,
    entry_get_DisplayInfo, entry_LaunchAsync,
};
static const void *app_list_entry_vtbl2[] =
{
    entry2_QI, entry2_AddRef, entry2_Release,
    entry_GetIids, entry_GetRuntimeClassName, entry_GetTrustLevel,
    entry2_get_AppUserModelId,
};
static const void *app_list_entry_vtbl3[] =
{
    entry3_QI, entry3_AddRef, entry3_Release,
    entry_GetIids, entry_GetRuntimeClassName, entry_GetTrustLevel,
    entry3_LaunchForUserAsync,
};

struct applist_vector_view
{
    const void *vtbl_vv;
    const void *vtbl_it;
    LONG ref;
    ULONG count;
    struct app_list_entry *items[16];
};
struct applist_iterator
{
    const void *vtbl;
    LONG ref;
    struct applist_vector_view *coll;
    ULONG pos;
};

static HRESULT WINAPI applist_vv_QI( void *iface, REFIID iid, void **out )
{
    struct applist_vector_view *impl = iface;
    TRACE( "iface %p, iid %s, count=%lu, out %p.\n", iface, debugstr_guid( iid ), impl->count, out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IVectorView_AppListEntry_local ))
    {
        *out = &impl->vtbl_vv;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IIterable_AppListEntry_local ))
    {
        *out = &impl->vtbl_it;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI applist_vv_AddRef( void *iface )
{
    return InterlockedIncrement( &((struct applist_vector_view *)iface)->ref );
}
static ULONG WINAPI applist_vv_Release( void *iface )
{
    struct applist_vector_view *impl = iface;
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        for (ULONG i = 0; i < impl->count; i++) entry_Release( &impl->items[i]->vtbl1 );
        free( impl );
    }
    return ref;
}
static HRESULT WINAPI applist_vv_GetIids( void *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI applist_vv_GetRuntimeClassName( void *iface, HSTRING *n )
{
    static const WCHAR cls[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Core.AppListEntry>";
    return WindowsCreateString( cls, ARRAY_SIZE(cls) - 1, n );
}
static HRESULT WINAPI applist_vv_GetTrustLevel( void *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI applist_vv_GetAt( void *iface, ULONG idx, void **item )
{
    struct applist_vector_view *impl = iface;
    if (!item) return E_INVALIDARG;
    if (idx >= impl->count) { *item = NULL; return E_BOUNDS; }
    *item = &impl->items[idx]->vtbl1;
    entry_AddRef( *item );
    return S_OK;
}
static HRESULT WINAPI applist_vv_get_Size( void *iface, ULONG *size )
{
    struct applist_vector_view *impl = iface;
    if (!size) return E_INVALIDARG;
    *size = impl->count;
    return S_OK;
}
static HRESULT WINAPI applist_vv_IndexOf( void *iface, void *val, ULONG *idx, boolean *found )
{
    struct applist_vector_view *impl = iface;
    if (idx) *idx = 0;
    if (found) *found = FALSE;
    for (ULONG i = 0; i < impl->count; i++)
    {
        if (&impl->items[i]->vtbl1 == val)
        {
            if (idx) *idx = i;
            if (found) *found = TRUE;
            return S_OK;
        }
    }
    return S_OK;
}
static HRESULT WINAPI applist_vv_GetMany( void *iface, ULONG start, ULONG cap, void **items, ULONG *actual )
{
    struct applist_vector_view *impl = iface;
    ULONG n = 0;
    if (!actual) return E_INVALIDARG;
    while (start + n < impl->count && n < cap)
    {
        items[n] = &impl->items[start + n]->vtbl1;
        entry_AddRef( items[n] );
        n++;
    }
    *actual = n;
    return S_OK;
}
static HRESULT WINAPI applist_it_QI( void *iface, REFIID iid, void **out )
{
    struct applist_vector_view *impl = CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it );
    return applist_vv_QI( &impl->vtbl_vv, iid, out );
}
static ULONG WINAPI applist_it_AddRef( void *iface )
{
    return applist_vv_AddRef( &CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it )->vtbl_vv );
}
static ULONG WINAPI applist_it_Release( void *iface )
{
    return applist_vv_Release( &CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it )->vtbl_vv );
}
static const void *applist_iter_vtbl[];
static HRESULT WINAPI applist_it_First( void *iface, void **iter )
{
    struct applist_vector_view *impl = CONTAINING_RECORD( iface, struct applist_vector_view, vtbl_it );
    struct applist_iterator *it;
    if (!iter) return E_INVALIDARG;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->vtbl = applist_iter_vtbl;
    it->ref = 1;
    it->coll = impl;
    applist_vv_AddRef( &impl->vtbl_vv );
    *iter = &it->vtbl;
    return S_OK;
}
static HRESULT WINAPI applist_iter_QI( void *iface, REFIID iid, void **out )
{
    struct applist_iterator *it = iface;
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_AppListEntry_local ))
    {
        *out = &it->vtbl;
        InterlockedIncrement( &it->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI applist_iter_AddRef( void *iface ) { return InterlockedIncrement( &((struct applist_iterator *)iface)->ref ); }
static ULONG WINAPI applist_iter_Release( void *iface )
{
    struct applist_iterator *it = iface;
    ULONG ref = InterlockedDecrement( &it->ref );
    if (!ref) { applist_vv_Release( &it->coll->vtbl_vv ); free( it ); }
    return ref;
}
static HRESULT WINAPI applist_iter_get_Current( void *iface, void **item )
{
    struct applist_iterator *it = iface;
    return applist_vv_GetAt( &it->coll->vtbl_vv, it->pos, item );
}
static HRESULT WINAPI applist_iter_get_HasCurrent( void *iface, boolean *has )
{
    struct applist_iterator *it = iface;
    if (!has) return E_INVALIDARG;
    *has = it->pos < it->coll->count;
    return S_OK;
}
static HRESULT WINAPI applist_iter_MoveNext( void *iface, boolean *has )
{
    struct applist_iterator *it = iface;
    if (it->pos < it->coll->count) it->pos++;
    if (has) *has = it->pos < it->coll->count;
    return S_OK;
}
static HRESULT WINAPI applist_iter_GetMany( void *iface, ULONG cap, void **items, ULONG *actual )
{
    struct applist_iterator *it = iface;
    HRESULT hr = applist_vv_GetMany( &it->coll->vtbl_vv, it->pos, cap, items, actual );
    if (SUCCEEDED(hr) && actual) it->pos += *actual;
    return hr;
}
static const void *applist_vv_vtbl[] =
{
    applist_vv_QI, applist_vv_AddRef, applist_vv_Release,
    applist_vv_GetIids, applist_vv_GetRuntimeClassName, applist_vv_GetTrustLevel,
    applist_vv_GetAt, applist_vv_get_Size, applist_vv_IndexOf, applist_vv_GetMany,
};
static const void *applist_it_vtbl[] =
{
    applist_it_QI, applist_it_AddRef, applist_it_Release,
    applist_vv_GetIids, applist_vv_GetRuntimeClassName, applist_vv_GetTrustLevel,
    applist_it_First,
};
static const void *applist_iter_vtbl[] =
{
    applist_iter_QI, applist_iter_AddRef, applist_iter_Release,
    applist_vv_GetIids, applist_vv_GetRuntimeClassName, applist_vv_GetTrustLevel,
    applist_iter_get_Current, applist_iter_get_HasCurrent, applist_iter_MoveNext, applist_iter_GetMany,
};

struct applist_async_op
{
    const void *vtbl_op;
    const void *vtbl_info;
    LONG ref;
    IUnknown *handler;
    struct applist_vector_view *results;
};

static inline struct applist_async_op *applist_from_op( void *iface )
{
    return (struct applist_async_op *)iface;
}

static inline struct applist_async_op *applist_from_info( void *iface )
{
    return CONTAINING_RECORD( iface, struct applist_async_op, vtbl_info );
}

static HRESULT WINAPI applist_op_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct applist_async_op *impl = applist_from_op( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IAsyncOperation_AppListEntry_local ))
    {
        *out = &impl->vtbl_op;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAsyncInfo ))
    {
        *out = &impl->vtbl_info;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI applist_op_AddRef( void *iface )
{
    struct applist_async_op *impl = applist_from_op( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI applist_op_Release( void *iface )
{
    struct applist_async_op *impl = applist_from_op( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->handler) IUnknown_Release( impl->handler );
        if (impl->results) applist_vv_Release( &impl->results->vtbl_vv );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI applist_op_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI applist_op_GetRuntimeClassName( void *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.IAsyncOperation`1<Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Core.AppListEntry>>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI applist_op_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI applist_op_put_Completed( void *iface, void *handler )
{
    struct applist_async_op *impl = applist_from_op( iface );
    TRACE( "iface %p, handler %p, count=%lu.\n", iface, handler, impl->results ? impl->results->count : 0 );
    if (impl->handler) IUnknown_Release( impl->handler );
    impl->handler = (IUnknown *)handler;
    if (handler)
    {
        void **vtbl = *(void ***)handler;
        HRESULT (STDMETHODCALLTYPE *invoke)( void *, void *, AsyncStatus ) = (void *)vtbl[3];
        IUnknown_AddRef( impl->handler );
        if (invoke) invoke( handler, iface, Completed );
    }
    return S_OK;
}

static HRESULT WINAPI applist_op_get_Completed( void *iface, void **handler )
{
    struct applist_async_op *impl = applist_from_op( iface );
    if (!handler) return E_POINTER;
    *handler = impl->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI applist_op_GetResults( void *iface, void **results )
{
    struct applist_async_op *impl = applist_from_op( iface );
    if (!results) return E_INVALIDARG;
    if (!impl->results) return E_FAIL;
    *results = &impl->results->vtbl_vv;
    applist_vv_AddRef( *results );
    return S_OK;
}

static const void *applist_op_vtbl[] =
{
    applist_op_QueryInterface,
    applist_op_AddRef,
    applist_op_Release,
    applist_op_GetIids,
    applist_op_GetRuntimeClassName,
    applist_op_GetTrustLevel,
    applist_op_put_Completed,
    applist_op_get_Completed,
    applist_op_GetResults,
};

static HRESULT WINAPI applist_info_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct applist_async_op *impl = applist_from_info( iface );
    return applist_op_QueryInterface( &impl->vtbl_op, iid, out );
}

static ULONG WINAPI applist_info_AddRef( void *iface )
{
    struct applist_async_op *impl = applist_from_info( iface );
    return applist_op_AddRef( &impl->vtbl_op );
}

static ULONG WINAPI applist_info_Release( void *iface )
{
    struct applist_async_op *impl = applist_from_info( iface );
    return applist_op_Release( &impl->vtbl_op );
}

static HRESULT WINAPI applist_info_get_Id( void *iface, UINT32 *id ) { if (id) *id = 1; return S_OK; }
static HRESULT WINAPI applist_info_get_Status( void *iface, AsyncStatus *status ) { if (status) *status = Completed; return S_OK; }
static HRESULT WINAPI applist_info_get_ErrorCode( void *iface, HRESULT *code ) { if (code) *code = S_OK; return S_OK; }
static HRESULT WINAPI applist_info_Cancel( void *iface ) { return S_OK; }
static HRESULT WINAPI applist_info_Close( void *iface ) { return S_OK; }

static const void *applist_info_vtbl[] =
{
    applist_info_QueryInterface,
    applist_info_AddRef,
    applist_info_Release,
    applist_op_GetIids,
    applist_op_GetRuntimeClassName,
    applist_op_GetTrustLevel,
    applist_info_get_Id,
    applist_info_get_Status,
    applist_info_get_ErrorCode,
    applist_info_Cancel,
    applist_info_Close,
};

static void applist_populate_from_manifest( struct applist_vector_view *vv, const struct package_record *rec )
{
    WCHAR mpath[MAX_PATH + 32], pkg_display[256] = {0};
    HANDLE hFile;
    DWORD fsize, rbytes;
    char *raw = NULL;
    HGLOBAL hMem = NULL;
    IStream *stream = NULL;
    IXmlReader *reader = NULL;
    XmlNodeType node_type;
    struct app_list_entry *cur = NULL;
    BOOL in_props = FALSE, in_display_name = FALSE;

    if (!rec || !rec->path[0]) return;
    swprintf( mpath, ARRAY_SIZE(mpath), L"%s\\AppxManifest.xml", rec->path );
    hFile = CreateFileW( mpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE)
        swprintf( mpath, ARRAY_SIZE(mpath), L"%s\\appxmanifest.xml", rec->path ),
        hFile = CreateFileW( mpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL );
    if (hFile == INVALID_HANDLE_VALUE) return;

    fsize = GetFileSize( hFile, NULL );
    if (!fsize || fsize == INVALID_FILE_SIZE || !(raw = malloc( fsize )) ||
        !ReadFile( hFile, raw, fsize, &rbytes, NULL ) || !rbytes)
    {
        CloseHandle( hFile );
        free( raw );
        return;
    }
    CloseHandle( hFile );

    if ((hMem = GlobalAlloc( GMEM_MOVEABLE, rbytes )))
    {
        memcpy( GlobalLock( hMem ), raw, rbytes );
        GlobalUnlock( hMem );
    }
    free( raw );
    if (!hMem) return;
    if (FAILED(CreateStreamOnHGlobal( hMem, TRUE, &stream ))) { GlobalFree( hMem ); return; }
    if (FAILED(CreateXmlReader( &IID_IXmlReader, (void **)&reader, NULL ))) { IStream_Release( stream ); return; }
    if (FAILED(IXmlReader_SetInput( reader, (IUnknown *)stream ))) goto done;

    while (IXmlReader_Read( reader, &node_type ) == S_OK)
    {
        const WCHAR *local = NULL, *text = NULL;
        if (node_type == XmlNodeType_EndElement)
        {
            IXmlReader_GetLocalName( reader, &local, NULL );
            if (local && !wcscmp( local, L"Properties" )) in_props = FALSE;
            if (local && !wcscmp( local, L"DisplayName" )) in_display_name = FALSE;
            if (local && !wcscmp( local, L"Application" ) && cur)
            {
                if (!cur->hidden && cur->executable[0] && vv->count < ARRAY_SIZE(vv->items))
                {
                    if (!cur->display_name[0])
                    {
                        if (pkg_display[0]) lstrcpynW( cur->display_name, pkg_display, ARRAY_SIZE(cur->display_name) );
                        else split_full_name( rec->full_name, cur->display_name, ARRAY_SIZE(cur->display_name), NULL, NULL, NULL, 0 );
                    }
                    vv->items[vv->count++] = cur;
                }
                else
                    entry_Release( &cur->vtbl1 );
                cur = NULL;
            }
            continue;
        }
        if (node_type == XmlNodeType_Text && in_props && in_display_name)
        {
            IXmlReader_GetValue( reader, &text, NULL );
            if (text) lstrcpynW( pkg_display, text, ARRAY_SIZE(pkg_display) );
            continue;
        }
        if (node_type != XmlNodeType_Element) continue;
        IXmlReader_GetLocalName( reader, &local, NULL );
        if (!local) continue;
        if (!wcscmp( local, L"Properties" )) { in_props = TRUE; continue; }
        if (in_props && !wcscmp( local, L"DisplayName" )) { in_display_name = TRUE; continue; }

        if (!wcscmp( local, L"Application" ))
        {
            if (cur) { entry_Release( &cur->vtbl1 ); cur = NULL; }
            cur = calloc( 1, sizeof(*cur) );
            if (!cur) continue;
            cur->vtbl1 = app_list_entry_vtbl1;
            cur->vtbl2 = app_list_entry_vtbl2;
            cur->vtbl3 = app_list_entry_vtbl3;
            cur->ref = 1;
            lstrcpynW( cur->install_path, rec->path, ARRAY_SIZE(cur->install_path) );
            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    const WCHAR *an = NULL, *av = NULL;
                    IXmlReader_GetLocalName( reader, &an, NULL );
                    IXmlReader_GetValue( reader, &av, NULL );
                    if (an && av)
                    {
                        if (!wcscmp( an, L"Executable" )) lstrcpynW( cur->executable, av, ARRAY_SIZE(cur->executable) );
                        else if (!wcscmp( an, L"Id" )) lstrcpynW( cur->app_id, av, ARRAY_SIZE(cur->app_id) );
                    }
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
            swprintf( cur->aumid, ARRAY_SIZE(cur->aumid), L"%s!%s", rec->family_name, cur->app_id[0] ? cur->app_id : L"App" );
            if (IXmlReader_IsEmptyElement( reader ))
            {
                if (pkg_display[0]) lstrcpynW( cur->display_name, pkg_display, ARRAY_SIZE(cur->display_name) );
                else split_full_name( rec->full_name, cur->display_name, ARRAY_SIZE(cur->display_name), NULL, NULL, NULL, 0 );
                if (vv->count < ARRAY_SIZE(vv->items))
                    vv->items[vv->count++] = cur;
                else
                    entry_Release( &cur->vtbl1 );
                cur = NULL;
            }
        }
        else if (cur && !wcscmp( local, L"VisualElements" ))
        {
            if (IXmlReader_MoveToFirstAttribute( reader ) == S_OK)
            {
                do
                {
                    const WCHAR *an = NULL, *av = NULL;
                    IXmlReader_GetLocalName( reader, &an, NULL );
                    IXmlReader_GetValue( reader, &av, NULL );
                    if (an && av)
                    {
                        if (!wcscmp( an, L"DisplayName" ) && wcsncmp( av, L"ms-resource:", 12 ))
                            lstrcpynW( cur->display_name, av, ARRAY_SIZE(cur->display_name) );
                        else if (!wcscmp( an, L"Description" ) && wcsncmp( av, L"ms-resource:", 12 ))
                            lstrcpynW( cur->description, av, ARRAY_SIZE(cur->description) );
                        else if (!wcscmp( an, L"AppListEntry" ) && !wcsicmp( av, L"none" ))
                            cur->hidden = TRUE;
                    }
                } while (IXmlReader_MoveToNextAttribute( reader ) == S_OK);
                IXmlReader_MoveToElement( reader );
            }
        }
    }

done:
    if (cur) entry_Release( &cur->vtbl1 );
    IXmlReader_Release( reader );
    IStream_Release( stream );
}

static HRESULT create_package_applist_async( const struct package_record *rec, void **operation )
{
    struct applist_async_op *impl;
    struct applist_vector_view *vv;

    if (!operation) return E_INVALIDARG;
    if (!(vv = calloc( 1, sizeof(*vv) ))) return E_OUTOFMEMORY;
    vv->vtbl_vv = applist_vv_vtbl;
    vv->vtbl_it = applist_it_vtbl;
    vv->ref = 1;
    if (rec && !rec->framework)
        applist_populate_from_manifest( vv, rec );

    if (!(impl = calloc( 1, sizeof(*impl) )))
    {
        applist_vv_Release( &vv->vtbl_vv );
        return E_OUTOFMEMORY;
    }
    impl->vtbl_op = applist_op_vtbl;
    impl->vtbl_info = applist_info_vtbl;
    impl->ref = 1;
    impl->results = vv;
    TRACE( "returning op=%p count=%lu\n", &impl->vtbl_op, vv->count );
    *operation = &impl->vtbl_op;
    return S_OK;
}

static HRESULT create_empty_vectorview_async( void **operation )
{
    return create_package_applist_async( NULL, operation );
}

DEFINE_PACKAGE_QI( package2, IPackage2, IPackage2_iface )

static HRESULT WINAPI package2_GetIids( IPackage2 *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package2_GetRuntimeClassName( IPackage2 *iface, HSTRING *name )
{
    return package_GetRuntimeClassName( &CONTAINING_RECORD( iface, struct package, IPackage2_iface )->IPackage_iface, name );
}

static HRESULT WINAPI package2_GetTrustLevel( IPackage2 *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package2_get_DisplayName( IPackage2 *iface, HSTRING *value )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage2_iface );
    WCHAR name[256];

    TRACE( "iface %p, value %p.\n", iface, value );
    split_full_name( impl->rec.full_name, name, ARRAY_SIZE(name), NULL, NULL, NULL, 0 );
    return packageid_str( impl, name, value );
}

static HRESULT WINAPI package2_get_PublisherDisplayName( IPackage2 *iface, HSTRING *value )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage2_iface );
    WCHAR publisher[256];

    split_full_name( impl->rec.full_name, NULL, 0, NULL, NULL, publisher, ARRAY_SIZE(publisher) );
    return packageid_str( impl, publisher, value );
}

static HRESULT WINAPI package2_get_Description( IPackage2 *iface, HSTRING *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    return WindowsCreateString( L"", 0, value );
}

static HRESULT WINAPI package2_get_Logo( IPackage2 *iface, IUriRuntimeClass **value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = NULL;
    return S_OK;
}

static HRESULT WINAPI package2_get_IsResourcePackage( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI package2_get_IsBundle( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI package2_get_IsDevelopmentMode( IPackage2 *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IPackage2Vtbl package2_vtbl =
{
    package2_QueryInterface,
    package2_AddRef,
    package2_Release,
    package2_GetIids,
    package2_GetRuntimeClassName,
    package2_GetTrustLevel,
    package2_get_DisplayName,
    package2_get_PublisherDisplayName,
    package2_get_Description,
    package2_get_Logo,
    package2_get_IsResourcePackage,
    package2_get_IsBundle,
    package2_get_IsDevelopmentMode,
};

DEFINE_PACKAGE_QI( package3, IPackage3, IPackage3_iface )

static HRESULT WINAPI package3_GetIids( IPackage3 *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package3_GetRuntimeClassName( IPackage3 *iface, HSTRING *name )
{
    return package_GetRuntimeClassName( &CONTAINING_RECORD( iface, struct package, IPackage3_iface )->IPackage_iface, name );
}

static HRESULT WINAPI package3_GetTrustLevel( IPackage3 *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static const GUID IID_IPackageStatus2_local =
    { 0xf428fa93, 0x7c56, 0x4862, { 0xac, 0xfa, 0xab, 0xae, 0xdc, 0xc0, 0x69, 0x4d } };

struct package_status
{
    IPackageStatus IPackageStatus_iface;
    const void **IPackageStatus2_vtbl;
    LONG ref;
};

static inline struct package_status *impl_from_IPackageStatus( IPackageStatus *iface )
{
    return CONTAINING_RECORD( iface, struct package_status, IPackageStatus_iface );
}

static HRESULT WINAPI package_status_QueryInterface( IPackageStatus *iface, REFIID iid, void **out )
{
    struct package_status *impl = impl_from_IPackageStatus( iface );
    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IPackageStatus ))
    {
        *out = &impl->IPackageStatus_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IPackageStatus2_local ))
    {
        *out = &impl->IPackageStatus2_vtbl;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_status_AddRef( IPackageStatus *iface )
{
    return InterlockedIncrement( &impl_from_IPackageStatus( iface )->ref );
}

static ULONG WINAPI package_status_Release( IPackageStatus *iface )
{
    struct package_status *impl = impl_from_IPackageStatus( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI package_status_GetIids( IPackageStatus *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_status_GetRuntimeClassName( IPackageStatus *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.ApplicationModel.PackageStatus", 38, name );
}

static HRESULT WINAPI package_status_GetTrustLevel( IPackageStatus *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_status_VerifyIsOK( IPackageStatus *iface, boolean *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_POINTER;
    *value = TRUE;
    return S_OK;
}

static HRESULT WINAPI package_status_get_false( IPackageStatus *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const struct IPackageStatusVtbl package_status_vtbl =
{
    package_status_QueryInterface,
    package_status_AddRef,
    package_status_Release,
    package_status_GetIids,
    package_status_GetRuntimeClassName,
    package_status_GetTrustLevel,
    package_status_VerifyIsOK,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
    package_status_get_false,
};

static HRESULT WINAPI package_status2_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package_status *impl = CONTAINING_RECORD( iface, struct package_status, IPackageStatus2_vtbl );
    return package_status_QueryInterface( &impl->IPackageStatus_iface, iid, out );
}
static ULONG WINAPI package_status2_AddRef( void *iface )
{
    struct package_status *impl = CONTAINING_RECORD( iface, struct package_status, IPackageStatus2_vtbl );
    return package_status_AddRef( &impl->IPackageStatus_iface );
}
static ULONG WINAPI package_status2_Release( void *iface )
{
    struct package_status *impl = CONTAINING_RECORD( iface, struct package_status, IPackageStatus2_vtbl );
    return package_status_Release( &impl->IPackageStatus_iface );
}
static HRESULT WINAPI package_status2_GetIids( void *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI package_status2_GetRuntimeClassName( void *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.ApplicationModel.PackageStatus", 38, name );
}
static HRESULT WINAPI package_status2_GetTrustLevel( void *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI package_status2_get_IsPartiallyStaged( void *iface, boolean *value )
{
    if (!value) return E_POINTER;
    *value = FALSE;
    return S_OK;
}

static const void *package_status2_vtbl[] =
{
    package_status2_QueryInterface,
    package_status2_AddRef,
    package_status2_Release,
    package_status2_GetIids,
    package_status2_GetRuntimeClassName,
    package_status2_GetTrustLevel,
    package_status2_get_IsPartiallyStaged,
};

static HRESULT WINAPI package_get_Status( IPackage3 *iface, IPackageStatus **value )
{
    struct package_status *st;
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    if (!(st = calloc( 1, sizeof(*st) ))) return E_OUTOFMEMORY;
    st->IPackageStatus_iface.lpVtbl = &package_status_vtbl;
    st->IPackageStatus2_vtbl = package_status2_vtbl;
    st->ref = 1;
    *value = &st->IPackageStatus_iface;
    return S_OK;
}

static HRESULT WINAPI package_get_InstalledDate( IPackage3 *iface, DateTime *value )
{
    TRACE( "iface %p, value %p.\n", iface, value );
    if (!value) return E_INVALIDARG;
    memset( value, 0, sizeof(*value) );
    return S_OK;
}

static HRESULT WINAPI package_GetAppListEntriesAsync( IPackage3 *iface,
        __FIAsyncOperation_1___FIVectorView_1_Windows__CApplicationModel__CCore__CAppListEntry **operation )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage3_iface );
    TRACE( "iface %p, operation %p.\n", iface, operation );
    return create_package_applist_async( impl ? &impl->rec : NULL, (void **)operation );
}

static const struct IPackage3Vtbl package3_vtbl =
{
    package3_QueryInterface,
    package3_AddRef,
    package3_Release,
    package3_GetIids,
    package3_GetRuntimeClassName,
    package3_GetTrustLevel,
    package_get_Status,
    package_get_InstalledDate,
    package_GetAppListEntriesAsync,
};

static HRESULT WINAPI package4_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage4_vtbl );
    return package_QueryInterface( &impl->IPackage_iface, iid, out );
}
static ULONG WINAPI package4_AddRef( void *iface )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage4_vtbl );
    return package_AddRef( &impl->IPackage_iface );
}
static ULONG WINAPI package4_Release( void *iface )
{
    struct package *impl = CONTAINING_RECORD( iface, struct package, IPackage4_vtbl );
    return package_Release( &impl->IPackage_iface );
}
static HRESULT WINAPI package4_GetIids( void *iface, ULONG *c, IID **i ) { *c = 0; *i = NULL; return S_OK; }
static HRESULT WINAPI package4_GetRCN( void *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.ApplicationModel.Package", 32, n );
}
static HRESULT WINAPI package4_GetTL( void *iface, TrustLevel *l ) { *l = BaseTrust; return S_OK; }
static HRESULT WINAPI package4_get_SignatureKind( void *iface, INT32 *value ) { *value = 3; /* Store */ return S_OK; }
static HRESULT WINAPI package4_get_IsOptional( void *iface, boolean *value ) { *value = FALSE; return S_OK; }
static HRESULT WINAPI package4_VerifyContentIntegrityAsync( void *iface, void **op ) { return E_NOTIMPL; }

static const void *package4_vtbl[] =
{
    package4_QueryInterface,
    package4_AddRef,
    package4_Release,
    package4_GetIids,
    package4_GetRCN,
    package4_GetTL,
    package4_get_SignatureKind,
    package4_get_IsOptional,
    package4_VerifyContentIntegrityAsync,
};

static HRESULT package_create( const struct package_record *rec, struct package **ret )
{
    struct package *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IPackage_iface.lpVtbl = &package_vtbl;
    impl->IPackage2_iface.lpVtbl = &package2_vtbl;
    impl->IPackage3_iface.lpVtbl = &package3_vtbl;
    impl->IPackage4_vtbl = package4_vtbl;
    impl->IPackageId_iface.lpVtbl = &packageid_vtbl;
    impl->IStorageFolder_iface.lpVtbl = &package_folder_vtbl;
    impl->IStorageItem_iface.lpVtbl = &package_item_vtbl;
    impl->ref = 1;
    impl->rec = *rec;
    *ret = impl;
    return S_OK;
}

/*
 * The package collection: an IIterable built once per Find call, its rows the
 * records the registration held at that moment. The iterator walks the rows;
 * a caller holding the iterable after its iterator dies sees a stable set.
 */

struct package_collection
{
    IIterable_Package IIterable_Package_iface;
    IVectorView_Package IVectorView_Package_iface;
    LONG ref;
    ULONG count;
    struct package *items[1];
};

static inline struct package_collection *impl_from_IIterable_Package( IIterable_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_collection, IIterable_Package_iface );
}

static inline struct package_collection *impl_from_IVectorView_Package( IVectorView_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_collection, IVectorView_Package_iface );
}

struct package_iterator
{
    IIterator_Package IIterator_Package_iface;
    LONG ref;
    struct package_collection *coll;
    ULONG pos;
};

static inline struct package_iterator *impl_from_IIterator_Package( IIterator_Package *iface )
{
    return CONTAINING_RECORD( iface, struct package_iterator, IIterator_Package_iface );
}

static HRESULT WINAPI package_iterator_QueryInterface( IIterator_Package *iface, REFIID iid, void **out )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterator_Package ))
    {
        *out = &impl->IIterator_Package_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_iterator_AddRef( IIterator_Package *iface )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_iterator_Release( IIterator_Package *iface )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        IIterable_Package_Release( &impl->coll->IIterable_Package_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_iterator_GetIids( IIterator_Package *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_iterator_GetRuntimeClassName( IIterator_Package *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IIterator`1<Windows.ApplicationModel.Package>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_iterator_GetTrustLevel( IIterator_Package *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_iterator_get_HasCurrent( IIterator_Package *iface, boolean *value )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    *value = impl->pos < impl->coll->count;
    return S_OK;
}

static HRESULT WINAPI package_iterator_get_Current( IIterator_Package *iface, IPackage **item )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    if (impl->pos >= impl->coll->count) return E_BOUNDS;
    *item = &impl->coll->items[impl->pos]->IPackage_iface;
    IPackage_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI package_iterator_MoveNext( IIterator_Package *iface, boolean *value )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );

    if (impl->pos < impl->coll->count) impl->pos++;
    *value = impl->pos < impl->coll->count;
    TRACE( "iface %p, pos %lu/%lu, has_next %d.\n", iface, impl->pos, impl->coll->count, *value );
    return S_OK;
}

static HRESULT WINAPI package_iterator_GetMany( IIterator_Package *iface, UINT32 capacity,
        IPackage **items, UINT32 *written )
{
    struct package_iterator *impl = impl_from_IIterator_Package( iface );
    ULONG n;

    if (!items || !written) return E_INVALIDARG;
    n = min( capacity, impl->coll->count - impl->pos );
    for (ULONG i = 0; i < n; i++)
    {
        items[i] = &impl->coll->items[impl->pos + i]->IPackage_iface;
        IPackage_AddRef( items[i] );
    }
    *written = n;
    return S_OK;
}

static const struct IIterator_PackageVtbl package_iterator_vtbl =
{
    package_iterator_QueryInterface,
    package_iterator_AddRef,
    package_iterator_Release,
    package_iterator_GetIids,
    package_iterator_GetRuntimeClassName,
    package_iterator_GetTrustLevel,
    package_iterator_get_Current,
    package_iterator_get_HasCurrent,
    package_iterator_MoveNext,
    package_iterator_GetMany,
};

static const struct IVectorView_PackageVtbl package_vectorview_vtbl;

static HRESULT WINAPI package_collection_QueryInterface( IIterable_Package *iface, REFIID iid, void **out )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    static const GUID IID_IVectorView_AppListEntry =
        { 0x6f73e9e4, 0x7065, 0x5c2e, { 0x86, 0x26, 0x60, 0x61, 0x05, 0x74, 0x9b, 0x05 } };

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IIterable_Package ))
    {
        *out = &impl->IIterable_Package_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IVectorView_Package ) ||
        IsEqualGUID( iid, &IID_IVectorView_AppListEntry ))
    {
        *out = &impl->IVectorView_Package_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_collection_AddRef( IIterable_Package *iface )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_collection_Release( IIterable_Package *iface )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );

    if (!ref)
    {
        for (ULONG i = 0; i < impl->count; i++) IPackage_Release( &impl->items[i]->IPackage_iface );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_collection_GetIids( IIterable_Package *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_collection_GetRuntimeClassName( IIterable_Package *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IIterable`1<Windows.ApplicationModel.Package>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_collection_GetTrustLevel( IIterable_Package *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_collection_First( IIterable_Package *iface, IIterator_Package **iterator )
{
    struct package_collection *impl = impl_from_IIterable_Package( iface );
    struct package_iterator *it;

    TRACE( "iface %p, count %lu, iterator %p.\n", iface, impl->count, iterator );

    if (!iterator) return E_INVALIDARG;
    if (!(it = calloc( 1, sizeof(*it) ))) return E_OUTOFMEMORY;
    it->IIterator_Package_iface.lpVtbl = &package_iterator_vtbl;
    it->ref = 1;
    it->coll = impl;
    IIterable_Package_AddRef( iface );
    *iterator = &it->IIterator_Package_iface;
    return S_OK;
}

static const struct IIterable_PackageVtbl package_collection_vtbl =
{
    package_collection_QueryInterface,
    package_collection_AddRef,
    package_collection_Release,
    package_collection_GetIids,
    package_collection_GetRuntimeClassName,
    package_collection_GetTrustLevel,
    package_collection_First,
};

static HRESULT package_collection_create( struct package **items, ULONG count, IIterable_Package **ret )
{
    struct package_collection *impl;
    SIZE_T size = offsetof( struct package_collection, items[count ? count : 1] );

    if (!(impl = calloc( 1, size ))) return E_OUTOFMEMORY;
    impl->IIterable_Package_iface.lpVtbl = &package_collection_vtbl;
    impl->IVectorView_Package_iface.lpVtbl = &package_vectorview_vtbl;
    impl->ref = 1;
    impl->count = count;
    for (ULONG i = 0; i < count; i++)
    {
        impl->items[i] = items[i];
        IPackage_AddRef( &items[i]->IPackage_iface );
    }
    *ret = &impl->IIterable_Package_iface;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_QueryInterface( IVectorView_Package *iface, REFIID iid, void **out )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    return package_collection_QueryInterface( &impl->IIterable_Package_iface, iid, out );
}

static ULONG WINAPI package_vectorview_AddRef( IVectorView_Package *iface )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    return InterlockedIncrement( &impl->ref );
}

static ULONG WINAPI package_vectorview_Release( IVectorView_Package *iface )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    return package_collection_Release( &impl->IIterable_Package_iface );
}

static HRESULT WINAPI package_vectorview_GetIids( IVectorView_Package *iface, ULONG *count, IID **iids )
{
    *count = 0;
    *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_GetRuntimeClassName( IVectorView_Package *iface, HSTRING *name )
{
    static const WCHAR class_name[] = L"Windows.Foundation.Collections.IVectorView`1<Windows.ApplicationModel.Package>";
    return WindowsCreateString( class_name, ARRAY_SIZE(class_name) - 1, name );
}

static HRESULT WINAPI package_vectorview_GetTrustLevel( IVectorView_Package *iface, TrustLevel *level )
{
    *level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_GetAt( IVectorView_Package *iface, UINT32 index, IPackage **item )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );

    if (!item) return E_INVALIDARG;
    if (index >= impl->count)
    {
        *item = NULL;
        return E_BOUNDS;
    }

    *item = &impl->items[index]->IPackage_iface;
    IPackage_AddRef( *item );
    return S_OK;
}

static HRESULT WINAPI package_vectorview_get_Size( IVectorView_Package *iface, UINT32 *size )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );

    if (!size) return E_INVALIDARG;
    *size = impl->count;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_IndexOf( IVectorView_Package *iface, IPackage *item, UINT32 *index,
        boolean *found )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    ULONG i;

    if (!index || !found) return E_INVALIDARG;

    for (i = 0; i < impl->count; i++)
        if (&impl->items[i]->IPackage_iface == item) break;

    *index = i < impl->count ? i : 0;
    *found = i < impl->count;
    return S_OK;
}

static HRESULT WINAPI package_vectorview_GetMany( IVectorView_Package *iface, UINT32 start, UINT32 capacity,
        IPackage **items, UINT32 *written )
{
    struct package_collection *impl = impl_from_IVectorView_Package( iface );
    ULONG n;

    if (!items || !written) return E_INVALIDARG;
    if (start > impl->count) return E_BOUNDS;

    n = min( capacity, impl->count - start );
    for (ULONG i = 0; i < n; i++)
    {
        items[i] = &impl->items[start + i]->IPackage_iface;
        IPackage_AddRef( items[i] );
    }
    *written = n;
    return S_OK;
}

static const struct IVectorView_PackageVtbl package_vectorview_vtbl =
{
    package_vectorview_QueryInterface,
    package_vectorview_AddRef,
    package_vectorview_Release,
    package_vectorview_GetIids,
    package_vectorview_GetRuntimeClassName,
    package_vectorview_GetTrustLevel,
    package_vectorview_GetAt,
    package_vectorview_get_Size,
    package_vectorview_IndexOf,
    package_vectorview_GetMany,
};

static HRESULT create_package_vectorview( struct package **items, ULONG count, IVectorView_Package **value )
{
    IIterable_Package *iterable = NULL;
    HRESULT hr;

    if (!value) return E_INVALIDARG;
    hr = package_collection_create( items, count, &iterable );
    if (SUCCEEDED(hr))
    {
        struct package_collection *impl = impl_from_IIterable_Package( iterable );
        *value = &impl->IVectorView_Package_iface;
    }
    return hr;
}

/* count 0 is the empty view: what a package with no recorded graph answers. */

/*
 * The registration read: the running package, the env framework, then every
 * Packages\<FullName> key HKCU over HKLM (a user deployment shadows the
 * machine one, kernelbase's merge order). Family/name/publisher filters narrow
 * the set; the package APIs answer the family and path for each record. This
 * is the same graph kernelbase's GetCurrentPackageInfo builds.
 */
struct registration
{
    struct package_record records[MAX_RECORDS];
    ULONG count;
};

static BOOL registration_add( struct registration *reg, const WCHAR *full_name, BOOL framework )
{
    struct package_record *rec;
    UINT32 len;
    SIZE_T i;

    for (i = 0; i < reg->count; i++)
        if (!wcsicmp( reg->records[i].full_name, full_name )) return FALSE;
    if (reg->count == MAX_RECORDS) return FALSE;

    rec = &reg->records[reg->count];
    lstrcpynW( rec->full_name, full_name, ARRAY_SIZE(rec->full_name) );
    rec->framework = framework;
    rec->family_name[0] = 0;
    len = ARRAY_SIZE(rec->family_name);
    PackageFamilyNameFromFullName( full_name, &len, rec->family_name );
    rec->path[0] = 0;
    len = ARRAY_SIZE(rec->path);
    GetPackagePathByFullName( full_name, &len, rec->path );
    reg->count++;
    return TRUE;
}

static void registration_read( struct registration *reg, const WCHAR *family, const WCHAR *name,
                               const WCHAR *publisher )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    static const WCHAR appmodel_path[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    WCHAR full[PACKAGE_FULL_NAME_MAX_LENGTH + 1], key[600], subkey[620];
    SIZE_T r, i;

    reg->count = 0;

    /* the running package and its framework graph */
    {
        BYTE info_buf[8192], *heap_buf = NULL;
        UINT32 sz = sizeof(info_buf), cnt = 0;
        PACKAGE_INFO *info = (PACKAGE_INFO *)info_buf;
        LONG ret = GetCurrentPackageInfo( 0, &sz, info_buf, &cnt );
        if (ret == ERROR_INSUFFICIENT_BUFFER && (heap_buf = malloc( sz )))
        {
            info = (PACKAGE_INFO *)heap_buf;
            ret = GetCurrentPackageInfo( 0, &sz, heap_buf, &cnt );
        }
        if (ret == ERROR_SUCCESS)
        {
            for (i = 0; i < cnt; i++)
                if (info[i].packageFullName && info[i].packageFullName[0])
                    registration_add( reg, info[i].packageFullName, !!(info[i].flags & 1) );
        }
        else
        {
            UINT32 len = ARRAY_SIZE(full);
            if (!GetCurrentPackageFullName( &len, full )) registration_add( reg, full, FALSE );
        }
        free( heap_buf );
    }

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hkey;
        DWORD i = 0;

        if (RegOpenKeyExW( roots[r], appmodel_path, 0, KEY_READ, &hkey )) continue;
        for (;; i++)
        {
            DWORD len = ARRAY_SIZE(key), type;
            HKEY pkg;

            if (RegEnumKeyExW( hkey, i, key, &len, NULL, NULL, NULL, NULL )) break;
            lstrcpyW( subkey, appmodel_path );
            lstrcatW( subkey, L"\\" );
            lstrcatW( subkey, key );
            type = 0;
            len = sizeof(type);
            if (RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &pkg ) == ERROR_SUCCESS)
            {
                RegQueryValueExW( pkg, L"Framework", NULL, &type, (BYTE *)&type, &len );
                RegCloseKey( pkg );
            }
            else type = 0;
            registration_add( reg, key, type == 1 );
        }
        RegCloseKey( hkey );
    }

    /* the filters narrow the set; every record keeps its own family/path reads */
    for (i = 0; i < reg->count; i++)
    {
        struct package_record *rec = &reg->records[i];
        BOOL keep = TRUE;

        if (family && wcsicmp( rec->family_name, family )) keep = FALSE;
        if (keep && (name || publisher))
        {
            WCHAR part[256];
            if (name)
            {
                split_full_name( rec->full_name, part, ARRAY_SIZE(part), NULL, NULL, NULL, 0 );
                if (wcsicmp( part, name )) keep = FALSE;
            }
            if (keep && publisher)
            {
                WCHAR pub_id[32] = {0};
                split_full_name( rec->full_name, NULL, 0, NULL, NULL, part, ARRAY_SIZE(part) );
                if (wcsicmp( part, publisher ))
                {
                    if (!appx_derive_publisher_id( publisher, pub_id, ARRAY_SIZE(pub_id) ) ||
                        wcsicmp( part, pub_id ))
                        keep = FALSE;
                }
            }
        }
        if (!keep) reg->records[i--] = reg->records[--reg->count];
    }
}

/* Hand the registration (filtered) back as the collection the caller asked
 * for. The SID is the single user a prefix has, so the ByUserSecurityId
 * methods answer the same set the plain ones do; types selects frameworks,
 * apps, or both (0 answers both). */

/* ---- born-completed IAsyncOperation<IVectorView<User>> over the FindUsers
 * face: Windows.System.User over the registration's UserSecurityId ---- */

struct user_list;

struct user_item
{
    IUser IUser_iface;
    struct user_list *list;
    UINT32 index;
    LONG ref;
};

struct user_list
{
    IAsyncOperation_IVectorView_User op;
    IVectorView_User view;
    IAsyncInfo info;
    LONG ref;
    IUnknown *handler;
    WCHAR sid[8][128];
    UINT32 count;
};

static inline struct user_list *user_from_op( IAsyncOperation_IVectorView_User *iface )
{
    return CONTAINING_RECORD( iface, struct user_list, op );
}

static inline struct user_list *user_from_view( IVectorView_User *iface )
{
    return CONTAINING_RECORD( iface, struct user_list, view );
}

static inline struct user_list *user_from_info( IAsyncInfo *iface )
{
    return CONTAINING_RECORD( iface, struct user_list, info );
}

static inline struct user_item *user_from_iface( IUser *iface )
{
    return CONTAINING_RECORD( iface, struct user_item, IUser_iface );
}

static void user_list_release( struct user_list *This );

static HRESULT WINAPI user_item_QueryInterface( IUser *iface, REFIID iid, void **out )
{
    struct user_item *This = user_from_iface( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )
            || IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IUser ))
        *out = &This->IUser_iface;
    else
    {
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

static ULONG WINAPI user_item_AddRef( IUser *iface )
{
    struct user_item *This = user_from_iface( iface );
    return InterlockedIncrement( &This->ref );
}

static ULONG WINAPI user_item_Release( IUser *iface )
{
    struct user_item *This = user_from_iface( iface );
    ULONG ref = InterlockedDecrement( &This->ref );

    if (!ref)
    {
        user_list_release( This->list );
        free( This );
    }
    return ref;
}

static HRESULT WINAPI user_item_GetIids( IUser *iface, ULONG *count, IID **iids )
{
    *count = 0; *iids = NULL; return S_OK;
}

static HRESULT WINAPI user_item_GetRuntimeClassName( IUser *iface, HSTRING *name )
{
    static const WCHAR class_w[] = L"Windows.System.User";
    return WindowsCreateString( class_w, ARRAY_SIZE(class_w) - 1, name );
}

static HRESULT WINAPI user_item_GetTrustLevel( IUser *iface, TrustLevel *trust )
{
    *trust = BaseTrust; return S_OK;
}

static HRESULT WINAPI user_item_get_DomainAccountName( IUser *iface, HSTRING *value )
{
    struct user_item *This = user_from_iface( iface );
    WCHAR name[192], user[64];
    DWORD chars = ARRAY_SIZE(user);

    GetUserNameW( user, &chars );
    lstrcpyW( name, user );
    lstrcatW( name, L"\\" );
    lstrcatW( name, This->list->sid[This->index] );
    return WindowsCreateString( name, lstrlenW( name ), value );
}

static const struct IUserVtbl user_item_vtbl =
{
    user_item_QueryInterface, user_item_AddRef, user_item_Release,
    user_item_GetIids, user_item_GetRuntimeClassName, user_item_GetTrustLevel,
    user_item_get_DomainAccountName,
};

static HRESULT user_list_query( struct user_list *This, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) || IsEqualGUID( iid, &IID_IAgileObject ))
        *out = &This->op;
    else if (IsEqualGUID( iid, &IID_IAsyncOperation_IVectorView_User ))
        *out = &This->op;
    else if (IsEqualGUID( iid, &IID_IAsyncOperationCompletedHandler_IVectorView_User ))
        *out = &This->op;
    else if (IsEqualGUID( iid, &IID_IVectorView_User ))
        *out = &This->view;
    else if (IsEqualGUID( iid, &IID_IAsyncInfo ))
        *out = &This->info;
    else
    {
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
        *out = NULL;
        return E_NOINTERFACE;
    }
    IInspectable_AddRef( *out );
    return S_OK;
}

#define USER_FWD(name, type, from) \
static HRESULT WINAPI name##_QueryInterface( type *iface, REFIID iid, void **out ) { return user_list_query( from( iface ), iid, out ); } \
static ULONG WINAPI name##_addref( type *iface ) { struct user_list *This = from( iface ); return InterlockedIncrement( &This->ref ); } \
static ULONG WINAPI name##_release( type *iface ) { struct user_list *This = from( iface ); ULONG ref = InterlockedDecrement( &This->ref ); \
    if (!ref) user_list_release( This ); return ref; } \
static HRESULT WINAPI name##_GetIids( type *iface, ULONG *count, IID **iids ) { *count = 0; *iids = NULL; return S_OK; } \
static HRESULT WINAPI name##_GetRuntimeClassName( type *iface, HSTRING *name ) { return WindowsCreateString( L"Windows.Foundation.IAsyncOperation", 34, name ); } \
static HRESULT WINAPI name##_GetTrustLevel( type *iface, TrustLevel *level ) { *level = BaseTrust; return S_OK; }
USER_FWD(user_op, IAsyncOperation_IVectorView_User, user_from_op)
USER_FWD(user_view, IVectorView_User, user_from_view)
USER_FWD(user_info, IAsyncInfo, user_from_info)
static HRESULT WINAPI user_op_put_Completed( IAsyncOperation_IVectorView_User *iface,
        IAsyncOperationCompletedHandler_IVectorView_User *handler )
{
    struct user_list *This = user_from_op( iface );

    if (This->handler) IUnknown_Release( This->handler );
    This->handler = (IUnknown *)handler;
    if (handler)
    {
        IUnknown_AddRef( This->handler );
        IAsyncOperationCompletedHandler_IVectorView_User_Invoke( handler, iface, 1 /* AsyncStatus_Completed */ );
    }
    return S_OK;
}

static HRESULT WINAPI user_op_get_Completed( IAsyncOperation_IVectorView_User *iface,
        IAsyncOperationCompletedHandler_IVectorView_User **handler )
{
    struct user_list *This = user_from_op( iface );

    *handler = (IAsyncOperationCompletedHandler_IVectorView_User *)This->handler;
    if (*handler) IUnknown_AddRef( (IUnknown *)*handler );
    return S_OK;
}

static HRESULT WINAPI user_op_GetResults( IAsyncOperation_IVectorView_User *iface, IVectorView_User **results )
{
    struct user_list *This = user_from_op( iface );

    *results = &This->view;
    IInspectable_AddRef( (IInspectable *)*results );
    return S_OK;
}

static const struct __FIAsyncOperation_1___FIVectorView_1_Windows__CSystem__CUserVtbl user_op_vtbl =
{
    user_op_QueryInterface, user_op_addref, user_op_release,
    user_op_GetIids, user_op_GetRuntimeClassName, user_op_GetTrustLevel,
    user_op_put_Completed, user_op_get_Completed, user_op_GetResults,
};

static HRESULT WINAPI user_view_GetAt( IVectorView_User *iface, UINT32 index, IUser **item )
{
    struct user_list *This = user_from_view( iface );
    struct user_item *item_impl;

    if (index >= This->count) return E_INVALIDARG;
    if (!(item_impl = calloc( 1, sizeof(*item_impl) ))) return E_OUTOFMEMORY;
    item_impl->IUser_iface.lpVtbl = &user_item_vtbl;
    item_impl->list = This;
    item_impl->index = index;
    item_impl->ref = 1;
    InterlockedIncrement( &This->ref );
    *item = &item_impl->IUser_iface;
    return S_OK;
}

static HRESULT WINAPI user_view_get_Size( IVectorView_User *iface, UINT32 *size )
{
    struct user_list *This = user_from_view( iface );
    *size = This->count;
    return S_OK;
}

static HRESULT WINAPI user_view_IndexOf( IVectorView_User *iface, IUser *item, UINT32 *index, boolean *found )
{
    *index = 0;
    *found = FALSE;
    return S_OK;
}

static const struct __FIVectorView_1_Windows__CSystem__CUserVtbl user_view_vtbl =
{
    user_view_QueryInterface, user_view_addref, user_view_release,
    user_view_GetIids, user_view_GetRuntimeClassName, user_view_GetTrustLevel,
    user_view_GetAt, user_view_get_Size, user_view_IndexOf,
};

static HRESULT WINAPI user_info_get_Id( IAsyncInfo *iface, UINT32 *id ) { *id = 1; return S_OK; }
static HRESULT WINAPI user_info_get_Status( IAsyncInfo *iface, enum AsyncStatus *status ) { *status = (enum AsyncStatus)1; /* Completed */ return S_OK; }
static HRESULT WINAPI user_info_get_ErrorCode( IAsyncInfo *iface, HRESULT *code ) { *code = S_OK; return S_OK; }
static HRESULT WINAPI user_info_Cancel( IAsyncInfo *iface ) { return S_OK; }
static HRESULT WINAPI user_info_Close( IAsyncInfo *iface ) { return S_OK; }

static const struct IAsyncInfoVtbl user_info_vtbl =
{
    user_info_QueryInterface, user_info_addref, user_info_release,
    user_info_GetIids, user_info_GetRuntimeClassName, user_info_GetTrustLevel,
    user_info_get_Id, user_info_get_Status, user_info_get_ErrorCode,
    user_info_Cancel, user_info_Close,
};

static void user_list_release( struct user_list *This )
{
    if (This->handler) IUnknown_Release( This->handler );
    free( This );
}

/* enumerate the AppModel registration, filter by family, answer with a
 * born-completed async operation over a single Windows.System.User */
static HRESULT find_users_async( const WCHAR *family, IAsyncOperation_IVectorView_User **operation )
{
    static const WCHAR appmodel_path[] = L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages";
    WCHAR keyname[512], value[128], fam[512];
    struct user_list *list;
    HKEY hkey, hsub;
    DWORD i = 0;

    if (!operation) return E_INVALIDARG;
    if (!(list = calloc( 1, sizeof(*list) ))) return E_OUTOFMEMORY;
    list->op.lpVtbl = &user_op_vtbl;
    list->view.lpVtbl = &user_view_vtbl;
    list->info.lpVtbl = &user_info_vtbl;
    list->ref = 1;

    if (!RegOpenKeyExW( HKEY_CURRENT_USER, appmodel_path, 0, KEY_READ, &hkey ))
    {
        while (list->count < ARRAY_SIZE(list->sid))
        {
            if (RegEnumKeyW( hkey, i++, keyname, ARRAY_SIZE(keyname) )) break;
            if (family)
            {
                UINT32 chars2 = ARRAY_SIZE(fam);
                lstrcpyW( fam, keyname );
                if (!PackageFamilyNameFromFullName( fam, &chars2, fam ) && lstrcmpiW( fam, family ))
                    continue;
            }
            lstrcpynW( value, L"S-1-5-21-0", ARRAY_SIZE(value) );
            if (!RegOpenKeyExW( hkey, keyname, 0, KEY_READ, &hsub ))
            {
                DWORD type = REG_SZ, size = sizeof(value);
                RegQueryValueExW( hsub, L"UserSecurityId", NULL, &type, (BYTE *)value, &size );
                value[ARRAY_SIZE(value) - 1] = 0;
                RegCloseKey( hsub );
            }
            lstrcpynW( list->sid[list->count], value, ARRAY_SIZE(list->sid[list->count]) );
            list->count++;
        }
        RegCloseKey( hkey );
    }
    if (!list->count)
    {
        lstrcpyW( list->sid[0], L"S-1-5-21-0" );
        list->count = 1;
    }

    *operation = &list->op;
    IInspectable_AddRef( (IInspectable *)*operation );
    return S_OK;
}

static HRESULT find_packages( const WCHAR *family, const WCHAR *name, const WCHAR *publisher,
                              PackageTypes types, IIterable_Package **packages )
{
    struct registration reg;
    struct package **items = NULL;
    IIterable_Package *iterable = NULL;
    HRESULT hr;
    ULONG i, n = 0;

    if (!packages) return E_INVALIDARG;
    registration_read( &reg, family, name, publisher );

    if (!(items = calloc( max( reg.count, 1 ), sizeof(*items) ))) return E_OUTOFMEMORY;
    for (i = 0; i < reg.count; i++)
    {
        BOOL keep = !types || (types == PackageTypes_All)
                    || (reg.records[i].framework ? (types & PackageTypes_Framework)
                                                 : (types & PackageTypes_Main));
        if (!keep) continue;
        if (FAILED( (hr = package_create( &reg.records[i], &items[n] ) ) )) goto done;
        n++;
    }
    if (FAILED( (hr = package_collection_create( items, n, &iterable ) ) )) goto done;
    *packages = iterable;
    TRACE( "returning %lu packages (reg.count=%lu, types=%u), iterable %p.\n", n, reg.count, types, iterable );
    hr = S_OK;
done:
    for (i = 0; i < n; i++) IPackage_Release( &items[i]->IPackage_iface );
    free( items );
    return hr;
}

/* One registered package by full name: the registration's path is the proof
 * the name is deployed; an unregistered name is E_NOT_FOUND, what Windows
 * hands the caller of FindPackageByPackageFullName. */
static HRESULT find_package_by_full_name( const WCHAR *full_name, IPackage **package )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    struct package_record rec;
    struct package *impl;
    WCHAR subkey[640];
    UINT32 len;
    DWORD r;
    HRESULT hr;

    if (!full_name || !full_name[0]) return E_INVALIDARG;
    memset( &rec, 0, sizeof(rec) );
    len = ARRAY_SIZE(rec.path);
    if (GetPackagePathByFullName( full_name, &len, rec.path )) return E_NOT_FOUND;

    lstrcpynW( rec.full_name, full_name, ARRAY_SIZE(rec.full_name) );
    len = ARRAY_SIZE(rec.family_name);
    PackageFamilyNameFromFullName( full_name, &len, rec.family_name );

    swprintf( subkey, ARRAY_SIZE(subkey), L"%ls\\%ls", APPMODEL_PACKAGES_KEY, full_name );
    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY hkey;
        DWORD type = 0, fw = 0, sz = sizeof(fw);
        if (!RegOpenKeyExW( roots[r], subkey, 0, KEY_READ, &hkey ))
        {
            if (RegQueryValueExW( hkey, L"Framework", NULL, &type, (BYTE *)&fw, &sz ) == ERROR_SUCCESS &&
                type == REG_DWORD)
                rec.framework = !!fw;
            RegCloseKey( hkey );
            break;
        }
    }

    if (FAILED( (hr = package_create( &rec, &impl ) ) )) return hr;
    *package = &impl->IPackage_iface;
    return S_OK;
}

struct package_manager_statics
{
    IActivationFactory IActivationFactory_iface;
    LONG ref;
};

static inline struct package_manager_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct package_manager_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct package_manager_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct package_manager_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct package_manager_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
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

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    IPackageManager *pm;
    HRESULT hr;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (FAILED( (hr = package_manager_create( &pm ) ) ))
    {
        *instance = NULL;
        return hr;
    }
    *instance = (IInspectable *)pm;
    return S_OK;
}

/* One PackageManager instance: stateless, every call reads the registration. */
static inline struct package_manager *impl_from_IPackageManager9( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct package_manager, IPackageManager9_iface );
}
static HRESULT WINAPI package_manager9_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    return package_manager_QueryInterface( &impl_from_IPackageManager9( iface )->IPackageManager_iface, iid, out );
}
static ULONG WINAPI package_manager9_AddRef( IInspectable *iface )
{
    return package_manager_AddRef( &impl_from_IPackageManager9( iface )->IPackageManager_iface );
}
static ULONG WINAPI package_manager9_Release( IInspectable *iface )
{
    return package_manager_Release( &impl_from_IPackageManager9( iface )->IPackageManager_iface );
}
static HRESULT WINAPI package_manager9_GetIids( IInspectable *iface, ULONG *c, IID **i ) { if (c) *c = 0; if (i) *i = NULL; return S_OK; }
static HRESULT WINAPI package_manager9_GetRuntimeClassName( IInspectable *iface, HSTRING *n ) { return E_NOTIMPL; }
static HRESULT WINAPI package_manager9_GetTrustLevel( IInspectable *iface, TrustLevel *l ) { if (l) *l = BaseTrust; return S_OK; }
static HRESULT WINAPI package_manager9_slot6( IInspectable *iface, void *arg1, void **op_out )
{
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress *op;
    HRESULT hr;
    TRACE( "iface %p, arg1 %p, op_out %p\n", iface, arg1, op_out );
    if (!op_out) return E_POINTER;
    *op_out = NULL;
    if (FAILED( (hr = register_async_op_create( &op )) )) return hr;
    *op_out = op;
    return S_OK;
}
static HRESULT WINAPI package_manager9_slot9( IInspectable *iface, void *a1, void *a2, UINT64 a3, void *a4, void *a5, void *a6, void *a7, void **op_out )
{
    struct package_manager *impl = impl_from_IPackageManager9( iface );
    TRACE( "iface %p, uri %p, op_out %p\n", iface, a1, op_out );
    return package_manager_RegisterPackageAsync( &impl->IPackageManager_iface, (IUriRuntimeClass *)a1, NULL, 0,
                                                 (IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **)op_out );
}
static HRESULT WINAPI package_manager9_slot11( IInspectable *iface, void *a1, void *a2, UINT64 a3, void *a4, void *a5, void *a6, void **op_out )
{
    struct package_manager *impl = impl_from_IPackageManager9( iface );
    TRACE( "iface %p, uri %p, op_out %p\n", iface, a1, op_out );
    return package_manager_RegisterPackageAsync( &impl->IPackageManager_iface, (IUriRuntimeClass *)a1, NULL, 0,
                                                 (IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **)op_out );
}
static HRESULT WINAPI package_manager9_stub( IInspectable *iface )
{
    FIXME( "stub iface %p\n", iface );
    return E_NOTIMPL;
}
static const void *package_manager9_vtbl[] =
{
    package_manager9_QueryInterface,
    package_manager9_AddRef,
    package_manager9_Release,
    package_manager9_GetIids,
    package_manager9_GetRuntimeClassName,
    package_manager9_GetTrustLevel,
    package_manager9_slot6,
    package_manager9_stub,
    package_manager9_stub,
    package_manager9_slot9,
    package_manager9_stub,
    package_manager9_slot11,
    package_manager9_stub,
    package_manager9_stub,
    package_manager9_stub,
    package_manager9_stub,
};

HRESULT package_manager_create( IPackageManager **out )
{
    struct package_manager *impl;

    if (!out) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;

    impl->IPackageManager_iface.lpVtbl = &package_manager_vtbl;
    impl->IPackageManager2_iface.lpVtbl = &package_manager2_vtbl;
    impl->IPackageManager3_iface.lpVtbl = (const struct IInspectableVtbl *)package_manager3_vtbl;
    impl->IPackageManager4_iface.lpVtbl = &package_manager4_vtbl;
    impl->IPackageManager5_iface.lpVtbl = &package_manager5_vtbl;
    impl->IPackageManager9_iface.lpVtbl = (const struct IInspectableVtbl *)package_manager9_vtbl;
    impl->ref = 1;
    *out = &impl->IPackageManager_iface;
    return S_OK;
}

static const struct IActivationFactoryVtbl factory_vtbl =
{
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

static struct package_manager_statics package_manager_statics =
{
    {&factory_vtbl},
    1,
};

IActivationFactory *package_manager_factory = &package_manager_statics.IActivationFactory_iface;

struct package_catalog_event
{
    IUnknown *handler;
    LONG64 token;
};

struct pkg_cat_weak_ref
{
    IWeakReference IWeakReference_iface;
    IUnknown *object;
    LONG ref_strong;
    LONG ref_weak;
};

struct package_catalog
{
    IPackageCatalog IPackageCatalog_iface;
    IPackageCatalog2 IPackageCatalog2_iface;
    IPackageCatalog3 IPackageCatalog3_iface;
    IWeakReferenceSource IWeakReferenceSource_iface;
    struct pkg_cat_weak_ref *weak_ref;
    LONG ref;
    IPackage *package;
    CRITICAL_SECTION cs;
    struct package_catalog_event *events;
    ULONG event_count;
    ULONG event_capacity;
};

static inline struct pkg_cat_weak_ref *weak_from_iface( IWeakReference *iface )
{
    return CONTAINING_RECORD( iface, struct pkg_cat_weak_ref, IWeakReference_iface );
}

static HRESULT WINAPI pkg_cat_weak_QueryInterface( IWeakReference *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IWeakReference_local ))
    {
        *out = iface;
        IWeakReference_AddRef( iface );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI pkg_cat_weak_AddRef( IWeakReference *iface )
{
    return InterlockedIncrement( &weak_from_iface( iface )->ref_weak );
}

static ULONG WINAPI pkg_cat_weak_Release( IWeakReference *iface )
{
    struct pkg_cat_weak_ref *impl = weak_from_iface( iface );
    ULONG ref = InterlockedDecrement( &impl->ref_weak );
    if (!ref) free( impl );
    return ref;
}

static HRESULT WINAPI pkg_cat_weak_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct pkg_cat_weak_ref *impl = weak_from_iface( iface );
    HRESULT hr;
    LONG ref;

    *out = NULL;
    do
    {
        if (!(ref = ReadNoFence( &impl->ref_strong ))) return S_OK;
    } while (ref != InterlockedCompareExchange( &impl->ref_strong, ref + 1, ref ));

    hr = IUnknown_QueryInterface( impl->object, iid, (void **)out );
    IUnknown_Release( impl->object );
    return hr;
}

static const struct IWeakReferenceVtbl pkg_cat_weak_vtbl =
{
    pkg_cat_weak_QueryInterface,
    pkg_cat_weak_AddRef,
    pkg_cat_weak_Release,
    pkg_cat_weak_Resolve,
};

static inline struct package_catalog *impl_from_IPackageCatalog( IPackageCatalog *iface )
{
    return CONTAINING_RECORD( iface, struct package_catalog, IPackageCatalog_iface );
}

static HRESULT WINAPI package_catalog_QueryInterface( IPackageCatalog *iface, REFIID iid, void **out )
{
    struct package_catalog *impl = impl_from_IPackageCatalog( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IPackageCatalog ))
    {
        *out = &impl->IPackageCatalog_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalog2 ))
    {
        *out = &impl->IPackageCatalog2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalog3 ))
    {
        *out = &impl->IPackageCatalog3_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IWeakReferenceSource_local ))
    {
        *out = &impl->IWeakReferenceSource_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_catalog_AddRef( IPackageCatalog *iface )
{
    struct package_catalog *impl = impl_from_IPackageCatalog( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    if (impl->weak_ref) InterlockedIncrement( &impl->weak_ref->ref_strong );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_catalog_Release( IPackageCatalog *iface )
{
    struct package_catalog *impl = impl_from_IPackageCatalog( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (impl->weak_ref)
    {
        if (!InterlockedDecrement( &impl->weak_ref->ref_strong ))
            IWeakReference_Release( &impl->weak_ref->IWeakReference_iface );
    }
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    if (!ref)
    {
        EnterCriticalSection( &impl->cs );
        for (ULONG i = 0; i < impl->event_count; i++) IUnknown_Release( impl->events[i].handler );
        free( impl->events );
        LeaveCriticalSection( &impl->cs );
        DeleteCriticalSection( &impl->cs );
        if (impl->package) IPackage_Release( impl->package );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI package_catalog_GetIids( IPackageCatalog *iface, ULONG *iid_count, IID **iids )
{
    static const IID *const iids_pc[] = { &IID_IPackageCatalog, &IID_IPackageCatalog2, &IID_IPackageCatalog3 };

    TRACE( "iface %p, iid_count %p, iids %p.\n", iface, iid_count, iids );
    if (!iid_count || !iids) return E_INVALIDARG;
    *iid_count = ARRAY_SIZE(iids_pc);
    if (!(*iids = CoTaskMemAlloc( *iid_count * sizeof(IID) )))
    {
        *iid_count = 0;
        return E_OUTOFMEMORY;
    }
    for (ULONG i = 0; i < *iid_count; i++) *(*iids + i) = *iids_pc[i];
    return S_OK;
}

static HRESULT WINAPI package_catalog_GetRuntimeClassName( IPackageCatalog *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_ApplicationModel_PackageCatalog,
                                wcslen( RuntimeClass_Windows_ApplicationModel_PackageCatalog ),
                                class_name );
}

static HRESULT WINAPI package_catalog_GetTrustLevel( IPackageCatalog *iface, TrustLevel *trust_level )
{
    *trust_level = BaseTrust;
    return S_OK;
}

static LONG64 package_catalog_event_token;

/*
 * Event registration: every add_ records (handler, token) on the catalog,
 * keeps the handler alive, and hands back the token the caller passes to
 * remove_; remove_ of an unknown token is E_INVALIDARG, what Windows answers.
 */
static HRESULT package_catalog_add_event( struct package_catalog *impl, void *handler,
                                          EventRegistrationToken *token )
{
    if (!handler || !token) return E_INVALIDARG;

    EnterCriticalSection( &impl->cs );
    if (impl->event_count == impl->event_capacity)
    {
        ULONG new_cap = impl->event_capacity ? impl->event_capacity * 2 : 16;
        struct package_catalog_event *new_events = realloc( impl->events, new_cap * sizeof(*new_events) );
        if (!new_events)
        {
            LeaveCriticalSection( &impl->cs );
            return E_OUTOFMEMORY;
        }
        impl->events = new_events;
        impl->event_capacity = new_cap;
    }

    IUnknown_AddRef( (IUnknown *)handler );
    impl->events[impl->event_count].handler = (IUnknown *)handler;
    impl->events[impl->event_count].token = InterlockedIncrement64( &package_catalog_event_token );
    token->value = impl->events[impl->event_count].token;
    impl->event_count++;
    LeaveCriticalSection( &impl->cs );
    return S_OK;
}

static HRESULT package_catalog_remove_event( struct package_catalog *impl, EventRegistrationToken token )
{
    IUnknown *handler = NULL;
    ULONG i;

    EnterCriticalSection( &impl->cs );
    for (i = 0; i < impl->event_count; i++)
    {
        if (impl->events[i].token != token.value) continue;
        handler = impl->events[i].handler;
        impl->events[i] = impl->events[impl->event_count - 1];
        impl->event_count--;
        break;
    }
    LeaveCriticalSection( &impl->cs );
    if (!handler) return E_INVALIDARG;
    IUnknown_Release( handler );
    return S_OK;
}

static HRESULT WINAPI package_catalog_add_PackageStaging( IPackageCatalog *iface, void *handler,
                                                          EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageStaging( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageInstalling( IPackageCatalog *iface, void *handler,
                                                             EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageInstalling( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageUpdating( IPackageCatalog *iface, void *handler,
                                                           EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageUpdating( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageUninstalling( IPackageCatalog *iface, void *handler,
                                                               EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageUninstalling( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static HRESULT WINAPI package_catalog_add_PackageStatusChanged( IPackageCatalog *iface, void *handler,
                                                                EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( impl_from_IPackageCatalog( iface ), handler, token );
}

static HRESULT WINAPI package_catalog_remove_PackageStatusChanged( IPackageCatalog *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( impl_from_IPackageCatalog( iface ), token );
}

static const struct IPackageCatalogVtbl package_catalog_vtbl =
{
    package_catalog_QueryInterface,
    package_catalog_AddRef,
    package_catalog_Release,
    /* IInspectable methods */
    package_catalog_GetIids,
    package_catalog_GetRuntimeClassName,
    package_catalog_GetTrustLevel,
    /* IPackageCatalog methods */
    package_catalog_add_PackageStaging,
    package_catalog_remove_PackageStaging,
    package_catalog_add_PackageInstalling,
    package_catalog_remove_PackageInstalling,
    package_catalog_add_PackageUpdating,
    package_catalog_remove_PackageUpdating,
    package_catalog_add_PackageUninstalling,
    package_catalog_remove_PackageUninstalling,
    package_catalog_add_PackageStatusChanged,
    package_catalog_remove_PackageStatusChanged,
};

DEFINE_IINSPECTABLE( package_catalog2, IPackageCatalog2, struct package_catalog, IPackageCatalog_iface );

static HRESULT WINAPI package_catalog2_add_PackageContentGroupStaging( IPackageCatalog2 *iface, void *handler,
                                                                       EventRegistrationToken *token )
{
    TRACE( "iface %p, handler %p, token %p.\n", iface, handler, token );
    return package_catalog_add_event( CONTAINING_RECORD( iface, struct package_catalog, IPackageCatalog2_iface ),
                                      handler, token );
}

static HRESULT WINAPI package_catalog2_remove_PackageContentGroupStaging( IPackageCatalog2 *iface, EventRegistrationToken token )
{
    TRACE( "iface %p, token %#I64x.\n", iface, token.value );
    return package_catalog_remove_event( CONTAINING_RECORD( iface, struct package_catalog, IPackageCatalog2_iface ),
                                         token );
}

static HRESULT WINAPI package_catalog2_AddOptionalPackageAsync( IPackageCatalog2 *iface, HSTRING name, void **operation )
{
    FIXME( "iface %p, name %s, operation %p stub!\n", iface, debugstr_hstring(name), operation );
    if (!operation) return E_NOTIMPL;
    return create_empty_vectorview_async( operation );
}

static const struct IPackageCatalog2Vtbl package_catalog2_vtbl =
{
    package_catalog2_QueryInterface,
    package_catalog2_AddRef,
    package_catalog2_Release,
    /* IInspectable methods */
    package_catalog2_GetIids,
    package_catalog2_GetRuntimeClassName,
    package_catalog2_GetTrustLevel,
    /* IPackageCatalog2 methods */
    package_catalog2_add_PackageContentGroupStaging,
    package_catalog2_remove_PackageContentGroupStaging,
    package_catalog2_AddOptionalPackageAsync,
};

DEFINE_IINSPECTABLE( package_catalog3, IPackageCatalog3, struct package_catalog, IPackageCatalog_iface );

static HRESULT WINAPI package_catalog3_RemoveOptionalPackagesAsync( IPackageCatalog3 *iface, void *names, void **operation )
{
    FIXME( "iface %p, names %p, operation %p stub!\n", iface, names, operation );
    if (!operation) return E_NOTIMPL;
    return create_empty_vectorview_async( operation );
}

static const struct IPackageCatalog3Vtbl package_catalog3_vtbl =
{
    package_catalog3_QueryInterface,
    package_catalog3_AddRef,
    package_catalog3_Release,
    /* IInspectable methods */
    package_catalog3_GetIids,
    package_catalog3_GetRuntimeClassName,
    package_catalog3_GetTrustLevel,
    /* IPackageCatalog3 methods */
    package_catalog3_RemoveOptionalPackagesAsync,
};

static HRESULT WINAPI pkg_cat_wrs_QueryInterface( IWeakReferenceSource *iface, REFIID iid, void **out )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    return package_catalog_QueryInterface( &impl->IPackageCatalog_iface, iid, out );
}
static ULONG WINAPI pkg_cat_wrs_AddRef( IWeakReferenceSource *iface )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    return package_catalog_AddRef( &impl->IPackageCatalog_iface );
}
static ULONG WINAPI pkg_cat_wrs_Release( IWeakReferenceSource *iface )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    return package_catalog_Release( &impl->IPackageCatalog_iface );
}
static HRESULT WINAPI pkg_cat_wrs_GetWeakReference( IWeakReferenceSource *iface, IWeakReference **weak_ref )
{
    struct package_catalog *impl = CONTAINING_RECORD( iface, struct package_catalog, IWeakReferenceSource_iface );
    *weak_ref = &impl->weak_ref->IWeakReference_iface;
    IWeakReference_AddRef( *weak_ref );
    return S_OK;
}
static const struct IWeakReferenceSourceVtbl pkg_cat_wrs_vtbl =
{
    pkg_cat_wrs_QueryInterface,
    pkg_cat_wrs_AddRef,
    pkg_cat_wrs_Release,
    pkg_cat_wrs_GetWeakReference,
};

static HRESULT package_catalog_create( IPackage *package, IPackageCatalog **out )
{
    struct package_catalog *impl;

    if (!out) return E_INVALIDARG;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    if (!(impl->weak_ref = calloc( 1, sizeof(*impl->weak_ref) )))
    {
        free( impl );
        return E_OUTOFMEMORY;
    }
    impl->weak_ref->IWeakReference_iface.lpVtbl = &pkg_cat_weak_vtbl;
    impl->weak_ref->object = (IUnknown *)&impl->IPackageCatalog_iface;
    impl->weak_ref->ref_strong = 1;
    impl->weak_ref->ref_weak = 1;
    if (!(impl->events = calloc( 16, sizeof(*impl->events) )))
    {
        free( impl->weak_ref );
        free( impl );
        return E_OUTOFMEMORY;
    }
    impl->event_capacity = 16;
    InitializeCriticalSection( &impl->cs );

    impl->IPackageCatalog_iface.lpVtbl = &package_catalog_vtbl;
    impl->IPackageCatalog2_iface.lpVtbl = &package_catalog2_vtbl;
    impl->IPackageCatalog3_iface.lpVtbl = &package_catalog3_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &pkg_cat_wrs_vtbl;
    impl->ref = 1;
    if (package)
    {
        impl->package = package;
        IPackage_AddRef( package );
    }

    *out = &impl->IPackageCatalog_iface;
    return S_OK;
}

struct package_catalog_statics
{
    IActivationFactory IActivationFactory_iface;
    IPackageCatalogStatics IPackageCatalogStatics_iface;
    IPackageCatalogStatics2 IPackageCatalogStatics2_iface;
    LONG ref;
};

static inline struct package_catalog_statics *impl_catalog_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct package_catalog_statics, IActivationFactory_iface );
}

static HRESULT WINAPI package_catalog_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct package_catalog_statics *impl = impl_catalog_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalogStatics ))
    {
        *out = &impl->IPackageCatalogStatics_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    if (IsEqualGUID( iid, &IID_IPackageCatalogStatics2 ))
    {
        *out = &impl->IPackageCatalogStatics2_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI package_catalog_factory_AddRef( IActivationFactory *iface )
{
    struct package_catalog_statics *impl = impl_catalog_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p increasing refcount to %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI package_catalog_factory_Release( IActivationFactory *iface )
{
    struct package_catalog_statics *impl = impl_catalog_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p decreasing refcount to %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI package_catalog_factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    FIXME( "iface %p, iid_count %p, iids %p stub!\n", iface, iid_count, iids );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_catalog_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_catalog_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI package_catalog_factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    IPackageCatalog *catalog;
    HRESULT hr;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (FAILED( (hr = package_catalog_create( NULL, &catalog )) ))
    {
        *instance = NULL;
        return hr;
    }
    *instance = (IInspectable *)catalog;
    return S_OK;
}

static const struct IActivationFactoryVtbl package_catalog_factory_vtbl =
{
    package_catalog_factory_QueryInterface,
    package_catalog_factory_AddRef,
    package_catalog_factory_Release,
    /* IInspectable methods */
    package_catalog_factory_GetIids,
    package_catalog_factory_GetRuntimeClassName,
    package_catalog_factory_GetTrustLevel,
    /* IActivationFactory methods */
    package_catalog_factory_ActivateInstance,
};

DEFINE_IINSPECTABLE( package_catalog_statics, IPackageCatalogStatics, struct package_catalog_statics, IActivationFactory_iface );

static HRESULT WINAPI package_catalog_statics_OpenForCurrentPackage( IPackageCatalogStatics *iface, IPackageCatalog **catalog )
{
    WCHAR full[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    UINT32 len = ARRAY_SIZE(full);
    IPackage *package = NULL;
    HRESULT hr;

    TRACE( "iface %p, catalog %p.\n", iface, catalog );

    if (!catalog) return E_INVALIDARG;
    /* the catalog is scoped to the running package: kernelbase's identity
     * API names it, and its registration is the record the catalog carries.
     * An unpackaged process has no identity and gets the scope-less catalog. */
    if (!GetCurrentPackageFullName( &len, full ))
        find_package_by_full_name( full, &package );
    hr = package_catalog_create( package, catalog );
    if (package) IPackage_Release( package );
    return hr;
}

static HRESULT WINAPI package_catalog_statics_OpenForCurrentUser( IPackageCatalogStatics *iface, IPackageCatalog **catalog )
{
    TRACE( "iface %p, catalog %p.\n", iface, catalog );
    return package_catalog_create( NULL, catalog );
}

static HRESULT WINAPI package_catalog_statics_OpenForPackage( IPackageCatalogStatics *iface, IPackage *package, IPackageCatalog **catalog )
{
    TRACE( "iface %p, package %p, catalog %p.\n", iface, package, catalog );
    return package_catalog_create( package, catalog );
}

static const struct IPackageCatalogStaticsVtbl package_catalog_statics_vtbl =
{
    package_catalog_statics_QueryInterface,
    package_catalog_statics_AddRef,
    package_catalog_statics_Release,
    /* IInspectable methods */
    package_catalog_statics_GetIids,
    package_catalog_statics_GetRuntimeClassName,
    package_catalog_statics_GetTrustLevel,
    /* IPackageCatalogStatics methods */
    package_catalog_statics_OpenForCurrentPackage,
    package_catalog_statics_OpenForCurrentUser,
    package_catalog_statics_OpenForPackage,
};

DEFINE_IINSPECTABLE( package_catalog_statics2, IPackageCatalogStatics2, struct package_catalog_statics, IActivationFactory_iface );

static HRESULT WINAPI package_catalog_statics2_OpenForPackage( IPackageCatalogStatics2 *iface, IPackage *package, IPackageCatalog **catalog )
{
    TRACE( "iface %p, package %p, catalog %p.\n", iface, package, catalog );
    return package_catalog_create( package, catalog );
}

static const struct IPackageCatalogStatics2Vtbl package_catalog_statics2_vtbl =
{
    package_catalog_statics2_QueryInterface,
    package_catalog_statics2_AddRef,
    package_catalog_statics2_Release,
    /* IInspectable methods */
    package_catalog_statics2_GetIids,
    package_catalog_statics2_GetRuntimeClassName,
    package_catalog_statics2_GetTrustLevel,
    /* IPackageCatalogStatics2 methods */
    package_catalog_statics2_OpenForPackage,
};

static struct package_catalog_statics package_catalog_statics =
{
    {&package_catalog_factory_vtbl},
    {&package_catalog_statics_vtbl},
    {&package_catalog_statics2_vtbl},
    1,
};

IActivationFactory *package_catalog_factory = &package_catalog_statics.IActivationFactory_iface;
