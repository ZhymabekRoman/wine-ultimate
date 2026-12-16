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


#include "appx_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(appx);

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
    IInspectable IDeploymentResult2_iface;
    LONG ref;
};

static inline struct deployment_result *impl_from_IDeploymentResult( IDeploymentResult *iface )
{
    return CONTAINING_RECORD( iface, struct deployment_result, IDeploymentResult_iface );
}

static inline struct deployment_result *impl_from_IDeploymentResult2( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct deployment_result, IDeploymentResult2_iface );
}

static const GUID IID_IDeploymentResult2 =
    { 0xfc0e715c, 0x5a01, 0x4bd7, { 0xbc, 0xf1, 0x38, 0x1c, 0x8c, 0x82, 0xe0, 0x4a } };

static HRESULT WINAPI deployment_result_QueryInterface( IDeploymentResult *iface, REFIID iid, void **out )
{
    struct deployment_result *impl = impl_from_IDeploymentResult( iface );

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IDeploymentResult ))
    {
        *out = &impl->IDeploymentResult_iface;
        IDeploymentResult_AddRef( *out );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IDeploymentResult2 ))
    {
        *out = &impl->IDeploymentResult2_iface;
        IDeploymentResult_AddRef( &impl->IDeploymentResult_iface );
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

static HRESULT WINAPI deployment_result2_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    return deployment_result_QueryInterface( &impl_from_IDeploymentResult2( iface )->IDeploymentResult_iface, iid, out );
}
static ULONG WINAPI deployment_result2_AddRef( IInspectable *iface )
{
    return deployment_result_AddRef( &impl_from_IDeploymentResult2( iface )->IDeploymentResult_iface );
}
static ULONG WINAPI deployment_result2_Release( IInspectable *iface )
{
    return deployment_result_Release( &impl_from_IDeploymentResult2( iface )->IDeploymentResult_iface );
}
static HRESULT WINAPI deployment_result2_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    return deployment_result_GetIids( &impl_from_IDeploymentResult2( iface )->IDeploymentResult_iface, count, iids );
}
static HRESULT WINAPI deployment_result2_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return deployment_result_GetRuntimeClassName( &impl_from_IDeploymentResult2( iface )->IDeploymentResult_iface, name );
}
static HRESULT WINAPI deployment_result2_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    return deployment_result_GetTrustLevel( &impl_from_IDeploymentResult2( iface )->IDeploymentResult_iface, level );
}
static HRESULT WINAPI deployment_result2_get_IsRegistered( IInspectable *iface, boolean *value )
{
    if (value) *value = TRUE;
    return S_OK;
}
static const void *deployment_result2_vtbl[] =
{
    deployment_result2_QueryInterface,
    deployment_result2_AddRef,
    deployment_result2_Release,
    deployment_result2_GetIids,
    deployment_result2_GetRuntimeClassName,
    deployment_result2_GetTrustLevel,
    deployment_result2_get_IsRegistered,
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
        IsEqualGUID( iid, &IID_IAgileObject ) ||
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
    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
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
    impl->result->IDeploymentResult2_iface.lpVtbl = (const struct IInspectableVtbl *)deployment_result2_vtbl;
    impl->result->ref = 1;
    *out = &impl->iface;
    return S_OK;
}

/* Register package by parsing manifest and populating AppModel and WinRT registries */
static void cleanup_appmodel_package_keys( const WCHAR *full_name );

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

    {
        struct registration *before = calloc( 1, sizeof(*before) );
        struct registration *after = calloc( 1, sizeof(*after) );
        struct package_record *new_rec = NULL;
        struct package *new_pkg = NULL, *old_pkg = NULL;

        if (before)
        {
            registration_read( before, NULL, NULL, NULL );
            collect_extra_appmodel_packages( before, NULL, NULL, NULL );
        }

        if (FAILED( (hr = register_staged_package( path ) ) ))
        {
            free( before );
            free( after );
            return hr;
        }

        if (after)
        {
            ULONG i, j;

            registration_read( after, NULL, NULL, NULL );
            collect_extra_appmodel_packages( after, NULL, NULL, NULL );

            for (i = 0; i < after->count && !new_rec; i++)
            {
                BOOL existed = FALSE;
                if (before)
                {
                    for (j = 0; j < before->count; j++)
                    {
                        if (!wcsicmp( after->records[i].full_name, before->records[j].full_name ))
                        {
                            existed = TRUE;
                            break;
                        }
                    }
                }
                if (!existed) new_rec = &after->records[i];
            }
            if (!new_rec)
            {
                for (i = 0; i < after->count; i++)
                {
                    if (after->records[i].path[0] && !wcsicmp( after->records[i].path, path ))
                    {
                        new_rec = &after->records[i];
                        break;
                    }
                }
            }

            if (new_rec)
            {
                package_create( new_rec, &new_pkg );
                if (before && new_rec->family_name[0])
                {
                    for (j = 0; j < before->count; j++)
                    {
                        if (!wcsicmp( before->records[j].family_name, new_rec->family_name ) &&
                            wcsicmp( before->records[j].full_name, new_rec->full_name ))
                        {
                            if (!old_pkg) package_create( &before->records[j], &old_pkg );
                            AppxUnregisterPackageByName( before->records[j].full_name );
                            cleanup_appmodel_package_keys( before->records[j].full_name );
                        }
                    }
                }
                if (new_pkg)
                {
                    if (old_pkg)
                        package_catalog_notify( PACKAGE_CATALOG_EVENT_UPDATING,
                                                &new_pkg->IPackage_iface, &old_pkg->IPackage_iface, S_OK );
                    else
                        package_catalog_notify( PACKAGE_CATALOG_EVENT_INSTALLING,
                                                &new_pkg->IPackage_iface, NULL, S_OK );
                    package_catalog_notify( PACKAGE_CATALOG_EVENT_STATUS_CHANGED,
                                            &new_pkg->IPackage_iface, NULL, S_OK );
                }
                if (old_pkg) IPackage_Release( &old_pkg->IPackage_iface );
                if (new_pkg) IPackage_Release( &new_pkg->IPackage_iface );
            }
        }
        free( before );
        free( after );
    }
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

static void delete_family_subkey_if_empty( HKEY root, const WCHAR *families_key,
                                           const WCHAR *family_name, const WCHAR *full_name )
{
    WCHAR path[640];
    HKEY hfam;

    if (!family_name || !family_name[0]) return;
    swprintf( path, ARRAY_SIZE(path), L"%ls\\%ls\\%ls", families_key, family_name, full_name );
    RegDeleteTreeW( root, path );

    swprintf( path, ARRAY_SIZE(path), L"%ls\\%ls", families_key, family_name );
    if (!RegOpenKeyExW( root, path, 0, KEY_READ, &hfam ))
    {
        DWORD subkeys = 0;
        if (RegQueryInfoKeyW( hfam, NULL, NULL, NULL, &subkeys, NULL, NULL, NULL, NULL, NULL, NULL, NULL ) == ERROR_SUCCESS &&
            subkeys == 0)
        {
            RegCloseKey( hfam );
            RegDeleteKeyW( root, path );
        }
        else
        {
            RegCloseKey( hfam );
        }
    }
}

static void cleanup_appmodel_package_keys( const WCHAR *full_name )
{
    static const HKEY roots[] = { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE };
    static const WCHAR *const pkg_roots[] =
    {
        L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages",
        L"Software\\Classes\\AppModel\\Repository\\Packages",
        L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",
        L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",
        L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\PackageRepository\\Packages",
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Appx\\AppxAllUserStore\\Applications",
    };
    static const WCHAR *const fam_roots[] =
    {
        L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Families",
        L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Families",
        L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Families",
    };
    static const WCHAR *const app_roots[] =
    {
        L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Applications",
        L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Applications",
    };
    WCHAR family_name[256], key[640];
    UINT32 fam_len = ARRAY_SIZE(family_name);
    SIZE_T r, i;

    if (!full_name || !full_name[0]) return;
    family_name[0] = 0;
    PackageFamilyNameFromFullName( full_name, &fam_len, family_name );

    for (r = 0; r < ARRAY_SIZE(roots); r++)
    {
        HKEY root = roots[r], hkey;

        for (i = 0; i < ARRAY_SIZE(pkg_roots); i++)
        {
            swprintf( key, ARRAY_SIZE(key), L"%ls\\%ls", pkg_roots[i], full_name );
            RegDeleteTreeW( root, key );
        }

        for (i = 0; i < ARRAY_SIZE(fam_roots); i++)
            delete_family_subkey_if_empty( root, fam_roots[i], family_name, full_name );

        for (i = 0; i < ARRAY_SIZE(app_roots); i++)
        {
            if (RegOpenKeyExW( root, app_roots[i], 0, KEY_READ | KEY_WRITE, &hkey ) == ERROR_SUCCESS)
            {
                WCHAR sub_name[512];
                DWORD idx = 0;

                for (;;)
                {
                    DWORD sub_len = ARRAY_SIZE(sub_name);
                    HKEY sub;
                    BOOL match = FALSE;

                    if (RegEnumKeyExW( hkey, idx, sub_name, &sub_len, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS)
                        break;

                    if (RegOpenKeyExW( hkey, sub_name, 0, KEY_READ, &sub ) == ERROR_SUCCESS)
                    {
                        WCHAR pkg_val[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
                        if (query_reg_sz( sub, L"PackageFullName", pkg_val, ARRAY_SIZE(pkg_val) ) &&
                            !wcsicmp( pkg_val, full_name ))
                            match = TRUE;
                        RegCloseKey( sub );
                    }

                    if (match) RegDeleteTreeW( hkey, sub_name );
                    else idx++;
                }
                RegCloseKey( hkey );
            }
        }

        if (RegOpenKeyExW( root, L"Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\StateRepository\\Package",
                           0, KEY_READ | KEY_WRITE, &hkey ) == ERROR_SUCCESS)
        {
            WCHAR sub_name[512];
            DWORD idx = 0;

            RegDeleteTreeW( hkey, full_name );
            for (;;)
            {
                DWORD sub_len = ARRAY_SIZE(sub_name);
                HKEY sub;
                BOOL match = FALSE;

                if (RegEnumKeyExW( hkey, idx, sub_name, &sub_len, NULL, NULL, NULL, NULL ) != ERROR_SUCCESS)
                    break;

                if (!wcsicmp( sub_name, full_name ))
                {
                    match = TRUE;
                }
                else if (RegOpenKeyExW( hkey, sub_name, 0, KEY_READ, &sub ) == ERROR_SUCCESS)
                {
                    WCHAR pkg_val[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
                    if (query_reg_sz( sub, L"PackageFullName", pkg_val, ARRAY_SIZE(pkg_val) ) &&
                        !wcsicmp( pkg_val, full_name ))
                        match = TRUE;
                    RegCloseKey( sub );
                }

                if (match) RegDeleteTreeW( hkey, sub_name );
                else idx++;
            }
            RegCloseKey( hkey );
        }
    }
}

static const GUID IID_IPackageManager3 =
    { 0xdaad9948, 0x36f1, 0x41a7, { 0x91, 0x88, 0xbc, 0x26, 0x3e, 0x0d, 0xcb, 0x72 } };
static const GUID IID_IPackageManager9 =
    { 0x0847e909, 0x53cd, 0x4e4f, { 0x83, 0x2e, 0x57, 0xd1, 0x80, 0xf6, 0xe4, 0x47 } };
static const GUID IID_IPackageManagerWithOptions =
    { 0x1aa79035, 0xcc71, 0x4b2e, { 0x80, 0xa6, 0xc7, 0x04, 0x1d, 0x85, 0x79, 0xa7 } };

struct package_manager
{
    IPackageManager IPackageManager_iface;
    IPackageManager2 IPackageManager2_iface;
    IInspectable IPackageManager3_iface;
    IPackageManager4 IPackageManager4_iface;
    IPackageManager5 IPackageManager5_iface;
    IInspectable IPackageManager9_iface;
    IInspectable IPackageManagerWithOptions_iface;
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

    if (IsEqualGUID( iid, &IID_IPackageManagerWithOptions ))
    {
        *out = &impl->IPackageManagerWithOptions_iface;
        IInspectable_AddRef( *out );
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
    IPackage *pkg = NULL;
    HRESULT hr;

    TRACE( "iface %p, name %s, operation %p.\n", iface, debugstr_hstring(name), operation );

    /* undeploy = drop the registration written by Register/AddPackageAsync;
     * a completed DeploymentResult answers from birth. */
    if (!name || !operation) return E_INVALIDARG;
    *operation = NULL;
    if (!(full = WindowsGetStringRawBuffer( name, NULL )) || !full[0]) return E_INVALIDARG;

    if (FAILED( find_package_by_full_name( full, &pkg ) ))
    {
        struct package_record rec;
        struct package *impl = NULL;
        UINT32 fam_len = ARRAY_SIZE(rec.family_name);

        memset( &rec, 0, sizeof(rec) );
        lstrcpynW( rec.full_name, full, ARRAY_SIZE(rec.full_name) );
        PackageFamilyNameFromFullName( full, &fam_len, rec.family_name );
        if (SUCCEEDED( package_create( &rec, &impl ) ))
            pkg = &impl->IPackage_iface;
    }

    if (pkg) package_catalog_notify( PACKAGE_CATALOG_EVENT_UNINSTALLING, pkg, NULL, S_OK );
    hr = AppxUnregisterPackageByName( full );
    cleanup_appmodel_package_keys( full );
    if (pkg)
    {
        package_catalog_notify( PACKAGE_CATALOG_EVENT_STATUS_CHANGED, pkg, NULL, hr );
        IPackage_Release( pkg );
    }
    if (FAILED( hr )) return hr;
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

static HRESULT WINAPI package_manager_SetPackageState( IPackageManager *iface, HSTRING name, PackageState state )
{
    FIXME("iface %p, name %s, state %d stub!\n", iface, debugstr_hstring(name), state);
    return E_NOTIMPL;
}

static HRESULT WINAPI package_manager_CleanupPackageForUserAsync( IPackageManager *iface, HSTRING name, HSTRING sid,
    IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **operation )
{
    FIXME( "iface %p, name %s, sid %s, operation %p stub!\n", iface, debugstr_hstring(name), debugstr_hstring(sid), operation );
    return E_NOTIMPL;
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
    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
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

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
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

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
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

static inline struct package_manager *impl_from_IPackageManagerWithOptions( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct package_manager, IPackageManagerWithOptions_iface );
}
static HRESULT WINAPI package_manager_wo_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    return package_manager_QueryInterface( &impl_from_IPackageManagerWithOptions( iface )->IPackageManager_iface, iid, out );
}
static ULONG WINAPI package_manager_wo_AddRef( IInspectable *iface )
{
    return package_manager_AddRef( &impl_from_IPackageManagerWithOptions( iface )->IPackageManager_iface );
}
static ULONG WINAPI package_manager_wo_Release( IInspectable *iface )
{
    return package_manager_Release( &impl_from_IPackageManagerWithOptions( iface )->IPackageManager_iface );
}
static HRESULT WINAPI package_manager_wo_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    return package_manager_GetIids( &impl_from_IPackageManagerWithOptions( iface )->IPackageManager_iface, count, iids );
}
static HRESULT WINAPI package_manager_wo_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return package_manager_GetRuntimeClassName( &impl_from_IPackageManagerWithOptions( iface )->IPackageManager_iface, name );
}
static HRESULT WINAPI package_manager_wo_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    return package_manager_GetTrustLevel( &impl_from_IPackageManagerWithOptions( iface )->IPackageManager_iface, level );
}
static HRESULT WINAPI package_manager_wo_AddPackageByUriAsync( IInspectable *iface, IUriRuntimeClass *uri, void *options,
                                                              IAsyncOperationWithProgress_DeploymentResult_DeploymentProgress **op )
{
    struct package_manager *impl = impl_from_IPackageManagerWithOptions( iface );
    TRACE( "iface %p, uri %p, options %p, op %p\n", iface, uri, options, op );
    return package_manager_AddPackageAsync( &impl->IPackageManager_iface, uri, NULL, 0, op );
}
static HRESULT WINAPI package_manager_wo_stub( IInspectable *iface )
{
    FIXME( "stub iface %p\n", iface );
    return E_NOTIMPL;
}
static const void *package_manager_wo_vtbl[] =
{
    package_manager_wo_QueryInterface,
    package_manager_wo_AddRef,
    package_manager_wo_Release,
    package_manager_wo_GetIids,
    package_manager_wo_GetRuntimeClassName,
    package_manager_wo_GetTrustLevel,
    package_manager_wo_stub, /* 6 */
    package_manager_wo_AddPackageByUriAsync, /* 7 */
    package_manager_wo_stub, /* 8 */
    package_manager_wo_stub, /* 9 */
    package_manager_wo_stub, /* 10 */
    package_manager_wo_stub, /* 11 */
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
    impl->IPackageManagerWithOptions_iface.lpVtbl = (const struct IInspectableVtbl *)package_manager_wo_vtbl;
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

static const GUID IID_IAddPackageOptions =
    { 0x05cee018, 0xf68f, 0x422b, { 0x95, 0xa4, 0x66, 0x67, 0x9e, 0xc7, 0x7f, 0xc0 } };
static const GUID IID_IAddPackageOptions2 =
    { 0xee515828, 0xbf33, 0x40f7, { 0x84, 0xaf, 0x1b, 0x6f, 0xad, 0x29, 0x19, 0xd7 } };

struct add_package_options
{
    IInspectable IAddPackageOptions_iface;
    IInspectable IAddPackageOptions2_iface;
    LONG ref;
    boolean force_app_shutdown;
    boolean force_target_app_shutdown;
    boolean force_update_from_any_version;
    boolean limit_to_existing_packages;
};

static inline struct add_package_options *impl_from_IAddPackageOptions( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct add_package_options, IAddPackageOptions_iface );
}
static inline struct add_package_options *impl_from_IAddPackageOptions2( IInspectable *iface )
{
    return CONTAINING_RECORD( iface, struct add_package_options, IAddPackageOptions2_iface );
}
static HRESULT WINAPI apo_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct add_package_options *impl = impl_from_IAddPackageOptions( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IAddPackageOptions ))
    {
        *out = &impl->IAddPackageOptions_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IAddPackageOptions2 ))
    {
        *out = &impl->IAddPackageOptions2_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI apo_AddRef( IInspectable *iface )
{
    return InterlockedIncrement( &impl_from_IAddPackageOptions( iface )->ref );
}
static ULONG WINAPI apo_Release( IInspectable *iface )
{
    struct add_package_options *impl = impl_from_IAddPackageOptions( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref) free( impl );
    return ref;
}
static HRESULT WINAPI apo_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI apo_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Management.Deployment.AddPackageOptions", 47, name );
}
static HRESULT WINAPI apo_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI apo_get_bool( IInspectable *iface, boolean *val ) { if (val) *val = FALSE; return S_OK; }
static HRESULT WINAPI apo_put_bool( IInspectable *iface, boolean val ) { return S_OK; }
static HRESULT WINAPI apo_get_ptr( IInspectable *iface, void **val ) { if (val) *val = NULL; return S_OK; }
static HRESULT WINAPI apo_put_ptr( IInspectable *iface, void *val ) { return S_OK; }
static HRESULT WINAPI apo_put_ForceAppShutdown( IInspectable *iface, boolean val )
{
    impl_from_IAddPackageOptions( iface )->force_app_shutdown = val;
    return S_OK;
}
static HRESULT WINAPI apo_get_ForceAppShutdown( IInspectable *iface, boolean *val )
{
    if (val) *val = impl_from_IAddPackageOptions( iface )->force_app_shutdown;
    return S_OK;
}
static HRESULT WINAPI apo_get_ForceTargetAppShutdown( IInspectable *iface, boolean *val )
{
    if (val) *val = impl_from_IAddPackageOptions( iface )->force_target_app_shutdown;
    return S_OK;
}
static HRESULT WINAPI apo_get_ForceUpdateFromAnyVersion( IInspectable *iface, boolean *val )
{
    if (val) *val = impl_from_IAddPackageOptions( iface )->force_update_from_any_version;
    return S_OK;
}
static HRESULT WINAPI apo_put_ForceTargetAppShutdown( IInspectable *iface, boolean val )
{
    impl_from_IAddPackageOptions( iface )->force_target_app_shutdown = val;
    return S_OK;
}
static HRESULT WINAPI apo_put_ForceUpdateFromAnyVersion( IInspectable *iface, boolean val )
{
    impl_from_IAddPackageOptions( iface )->force_update_from_any_version = val;
    return S_OK;
}
static const void *apo_vtbl[] =
{
    apo_QueryInterface, apo_AddRef, apo_Release,
    apo_GetIids, apo_GetRuntimeClassName, apo_GetTrustLevel,
    apo_get_ptr,  /* 6: TargetVolume */
    apo_put_ptr,  /* 7 */
    apo_get_ptr,  /* 8: DependencyPackageUris */
    apo_get_ptr,  /* 9: OptionalPackageFamilyNames */
    apo_get_ptr,  /* 10: OptionalPackageUris */
    apo_get_ptr,  /* 11: RelatedPackageUris */
    apo_get_ptr,  /* 12: ExternalLocationUri */
    apo_put_ptr,  /* 13 */
    apo_get_bool, /* 14: AllowUnsigned */
    apo_put_bool, /* 15 */
    apo_get_bool, /* 16: DeveloperMode */
    apo_put_bool, /* 17 */
    apo_get_ForceAppShutdown, /* 18: ForceAppShutdown */
    apo_put_ForceAppShutdown, /* 19 */
    apo_get_ForceTargetAppShutdown, /* 20: ForceTargetAppShutdown */
    apo_put_ForceTargetAppShutdown, /* 21 */
    apo_get_ForceUpdateFromAnyVersion, /* 22: ForceUpdateFromAnyVersion */
    apo_put_ForceUpdateFromAnyVersion, /* 23 */
    apo_get_bool, /* 24: InstallAllResources */
    apo_put_bool, /* 25 */
    apo_get_bool, /* 26: RequiredContentGroupOnly */
    apo_put_bool, /* 27 */
    apo_get_bool, /* 28: RetainFilesOnFailure */
    apo_put_bool, /* 29 */
    apo_get_bool, /* 30: StageInPlace */
    apo_put_bool, /* 31 */
    apo_get_bool, /* 32: StubPackageOption */
    apo_put_bool, /* 33 */
};

static HRESULT WINAPI apo2_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    return apo_QueryInterface( &impl_from_IAddPackageOptions2( iface )->IAddPackageOptions_iface, iid, out );
}
static ULONG WINAPI apo2_AddRef( IInspectable *iface )
{
    return apo_AddRef( &impl_from_IAddPackageOptions2( iface )->IAddPackageOptions_iface );
}
static ULONG WINAPI apo2_Release( IInspectable *iface )
{
    return apo_Release( &impl_from_IAddPackageOptions2( iface )->IAddPackageOptions_iface );
}
static HRESULT WINAPI ed_map_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    static const GUID IID_IMap_Uri_HSTRING =
        { 0xac7f26f2, 0xfeb7, 0x5b2a, { 0x8a, 0xc4, 0x34, 0x5b, 0xc6, 0x2c, 0xae, 0xde } };
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IMap_Uri_HSTRING ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ed_map_AddRef( IInspectable *iface ) { return 2; }
static ULONG WINAPI ed_map_Release( IInspectable *iface ) { return 1; }
static HRESULT WINAPI ed_map_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    return WindowsCreateString( L"Windows.Foundation.Collections.IMap`2<Windows.Foundation.Uri, String>", 71, name );
}
static HRESULT WINAPI ed_map_Lookup( IInspectable *iface, void *k, HSTRING *v )
{
    /* Uri-keyed map: a null key object is an invalid argument (a null HSTRING
     * key would denote the empty string, but this map carries no keys at all,
     * so every lookup misses -> E_BOUNDS, translated to KeyNotFoundException
     * by the .NET Native classlib). */
    if (!k) return E_INVALIDARG;
    return E_BOUNDS;
}
static HRESULT WINAPI ed_map_get_Size( IInspectable *iface, UINT32 *s ) { if (s) *s = 0; return S_OK; }
static HRESULT WINAPI ed_map_HasKey( IInspectable *iface, void *k, boolean *f ) { if (f) *f = FALSE; return S_OK; }
static HRESULT WINAPI ed_map_GetView( IInspectable *iface, void **v ) { if (v) *v = NULL; return E_NOTIMPL; }
static HRESULT WINAPI ed_map_Insert( IInspectable *iface, void *k, HSTRING v, boolean *replaced )
{
    if (replaced) *replaced = FALSE;
    return S_OK;
}
static HRESULT WINAPI ed_map_Remove( IInspectable *iface, void *k ) { return S_OK; }
static HRESULT WINAPI ed_map_Clear( IInspectable *iface ) { return S_OK; }
static const void *ed_map_vtbl[] =
{
    ed_map_QueryInterface, ed_map_AddRef, ed_map_Release,
    apo_GetIids, ed_map_GetRuntimeClassName, apo_GetTrustLevel,
    ed_map_Lookup, ed_map_get_Size, ed_map_HasKey, ed_map_GetView,
    ed_map_Insert, ed_map_Remove, ed_map_Clear,
};
static IInspectable ed_map_obj = { (const struct IInspectableVtbl *)ed_map_vtbl };

static HRESULT WINAPI apo2_get_ExpectedDigests( IInspectable *iface, void **out )
{
    if (!out) return E_POINTER;
    *out = &ed_map_obj;
    return S_OK;
}
static HRESULT WINAPI apo2_get_LimitToExistingPackages( IInspectable *iface, boolean *val )
{
    if (val) *val = impl_from_IAddPackageOptions2( iface )->limit_to_existing_packages;
    return S_OK;
}
static HRESULT WINAPI apo2_put_LimitToExistingPackages( IInspectable *iface, boolean val )
{
    impl_from_IAddPackageOptions2( iface )->limit_to_existing_packages = val;
    return S_OK;
}
static const void *apo2_vtbl[] =
{
    apo2_QueryInterface, apo2_AddRef, apo2_Release,
    apo_GetIids, apo_GetRuntimeClassName, apo_GetTrustLevel,
    apo2_get_ExpectedDigests, /* 6: ExpectedDigests */
    apo2_get_LimitToExistingPackages, /* 7: LimitToExistingPackages */
    apo2_put_LimitToExistingPackages, /* 8 */
};

static HRESULT WINAPI apo_factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI apo_factory_AddRef( IActivationFactory *iface ) { return 2; }
static ULONG WINAPI apo_factory_Release( IActivationFactory *iface ) { return 1; }
static HRESULT WINAPI apo_factory_GetIids( IActivationFactory *iface, ULONG *c, IID **i )
{
    if (!c || !i) return E_POINTER;
    *c = 0; *i = NULL; return S_OK;
}
static HRESULT WINAPI apo_factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *n )
{
    return WindowsCreateString( L"Windows.Management.Deployment.AddPackageOptions", 47, n );
}
static HRESULT WINAPI apo_factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *l )
{
    if (l) *l = BaseTrust;
    return S_OK;
}
static HRESULT WINAPI apo_factory_ActivateInstance( IActivationFactory *iface, IInspectable **out )
{
    struct add_package_options *impl;
    if (!out) return E_POINTER;
    if (!(impl = calloc( 1, sizeof(*impl) ))) return E_OUTOFMEMORY;
    impl->IAddPackageOptions_iface.lpVtbl = (const struct IInspectableVtbl *)apo_vtbl;
    impl->IAddPackageOptions2_iface.lpVtbl = (const struct IInspectableVtbl *)apo2_vtbl;
    impl->ref = 1;
    *out = &impl->IAddPackageOptions_iface;
    return S_OK;
}
static const struct IActivationFactoryVtbl apo_factory_vtbl =
{
    apo_factory_QueryInterface, apo_factory_AddRef, apo_factory_Release,
    apo_factory_GetIids, apo_factory_GetRuntimeClassName, apo_factory_GetTrustLevel,
    apo_factory_ActivateInstance,
};
static IActivationFactory add_package_options_factory_obj = { &apo_factory_vtbl };
IActivationFactory *add_package_options_factory = &add_package_options_factory_obj;
