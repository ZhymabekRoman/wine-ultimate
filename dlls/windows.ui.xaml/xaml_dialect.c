/* WinRT Windows.UI.Xaml UWP / WinUI 3 Dialect & ABI Helpers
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

#include "private.h"
#include "uwp_private.h"
#include "app_private.h"

BOOL xaml_is_winui3( void )
{
    return xaml_get_app_caps()->winui3;
}

const WCHAR *xaml_dialect_window_class( void )
{
    return xaml_is_winui3() ? L"Microsoft.UI.Xaml.Window" : L"Windows.UI.Xaml.Window";
}

const WCHAR *xaml_dialect_resource_dict_class( void )
{
    return xaml_is_winui3()
        ? L"Microsoft.UI.Xaml.ResourceDictionary"
        : L"Windows.UI.Xaml.ResourceDictionary";
}

void xaml_dialect_dispatcher_queue_info( const WCHAR **class_name, const GUID **statics_iid )
{
    static const GUID IID_IDispatcherQueueStatics_UWP =
        { 0xa96d83d7, 0x9371, 0x4517, { 0x92, 0x45, 0xd0, 0x82, 0x4a, 0xc1, 0x2c, 0x74 } };
    static const GUID IID_IMicrosoftDispatcherQueueStatics_WinUI3 =
        { 0xcd3382ea, 0xa455, 0x5124, { 0xb6, 0x3a, 0xca, 0x40, 0xd3, 0x4c, 0xa2, 0x3c } };

    if (xaml_is_winui3())
    {
        if (class_name) *class_name = L"Microsoft.UI.Dispatching.DispatcherQueue";
        if (statics_iid) *statics_iid = &IID_IMicrosoftDispatcherQueueStatics_WinUI3;
    }
    else
    {
        if (class_name) *class_name = L"Windows.System.DispatcherQueue";
        if (statics_iid) *statics_iid = &IID_IDispatcherQueueStatics_UWP;
    }
}

BOOL xaml_dialect_is_app_overrides_iid( REFIID iid )
{
    return IsEqualGUID( iid, &IID_IApplicationOverrides_UWP ) ||
           (xaml_is_winui3() && IsEqualGUID( iid, &IID_IApplicationOverrides_WinUI ));
}

BOOL xaml_dialect_is_metadata_provider_iid( REFIID iid )
{
    return IsEqualGUID( iid, &IID_IXamlMetadataProvider_UWP ) ||
           (xaml_is_winui3() && IsEqualGUID( iid, &IID_IXamlMetadataProvider_WinUI ));
}

HRESULT uwp_qi_metadata_provider( void *app_outer, void **provider )
{
    HRESULT hr;
    if (!app_outer || !provider) return E_INVALIDARG;
    *provider = NULL;
    if (xaml_is_winui3())
    {
        hr = IInspectable_QueryInterface( (IInspectable *)app_outer, &IID_IXamlMetadataProvider_WinUI, provider );
        if (SUCCEEDED(hr) && *provider) return S_OK;
        return IInspectable_QueryInterface( (IInspectable *)app_outer, &IID_IXamlMetadataProvider_UWP, provider );
    }
    hr = IInspectable_QueryInterface( (IInspectable *)app_outer, &IID_IXamlMetadataProvider_UWP, provider );
    if (SUCCEEDED(hr) && *provider) return S_OK;
    return IInspectable_QueryInterface( (IInspectable *)app_outer, &IID_IXamlMetadataProvider_WinUI, provider );
}

BOOL uwp_qi_component_connector( IInspectable *obj, void **conn, BOOL *is_uwp_conn )
{
    BOOL uwp = TRUE;
    if (!obj || !conn) return FALSE;
    *conn = NULL;
    if (xaml_is_winui3())
    {
        if (SUCCEEDED(IInspectable_QueryInterface( obj, &IID_IComponentConnector_WinUI, conn )) && *conn)
            uwp = FALSE;
        else if (SUCCEEDED(IInspectable_QueryInterface( obj, &IID_IComponentConnector_UWP_g, conn )) && *conn)
            uwp = TRUE;
        else
            return FALSE;
    }
    else
    {
        if (SUCCEEDED(IInspectable_QueryInterface( obj, &IID_IComponentConnector_UWP_g, conn )) && *conn)
            uwp = TRUE;
        else if (SUCCEEDED(IInspectable_QueryInterface( obj, &IID_IComponentConnector_WinUI, conn )) && *conn)
            uwp = FALSE;
        else
            return FALSE;
    }
    if (is_uwp_conn) *is_uwp_conn = uwp;
    return TRUE;
}
