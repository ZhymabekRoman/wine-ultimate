/* WinRT Windows.UI Implementation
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

#include <string.h>

#include "private.h"
#include "appmodel.h"
#include "objbase.h"
#include "initguid.h"
#include "weakref.h"

#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"
#include "wine/list.h"

WINE_DEFAULT_DEBUG_CHANNEL(ui);

static EventRegistrationToken dummy_cookie = {.value = 0xdeadbeef};

struct uisettings_event_entry
{
    struct list entry;
    INT64 token;
    IUnknown *handler;
};

struct uisettings
{
    IUISettings IUISettings_iface;
    IUISettings2 IUISettings2_iface;
    IUISettings3 IUISettings3_iface;
    IUISettings4 IUISettings4_iface;
    IUISettings5 IUISettings5_iface;
    IUISettings6 IUISettings6_iface;
    struct weak_reference_source weak_reference_source;
    SRWLOCK lock;
    struct list color_values_changed;
    struct list advanced_effects_changed;
    struct list auto_hide_scrollbars_changed;
};

static HRESULT uisettings_event_add( struct uisettings *impl, struct list *events, IUnknown *handler,
                                     EventRegistrationToken *cookie )
{
    static LONG64 next_token;
    struct uisettings_event_entry *entry;
    INT64 token;

    if (!cookie) return E_POINTER;
    cookie->value = 0;
    if (!handler) return E_INVALIDARG;

    if (!(entry = malloc( sizeof(*entry) )))
        return E_OUTOFMEMORY;

    token = InterlockedIncrement64( &next_token );
    IUnknown_AddRef( handler );
    entry->token = token;
    entry->handler = handler;

    AcquireSRWLockExclusive( &impl->lock );
    list_add_tail( events, &entry->entry );
    ReleaseSRWLockExclusive( &impl->lock );

    cookie->value = token;
    return S_OK;
}

static HRESULT uisettings_event_remove( struct uisettings *impl, struct list *events,
                                        EventRegistrationToken cookie )
{
    struct uisettings_event_entry *entry, *tmp;
    IUnknown *removed = NULL;

    if (!cookie.value) return S_OK;

    AcquireSRWLockExclusive( &impl->lock );
    LIST_FOR_EACH_ENTRY_SAFE( entry, tmp, events, struct uisettings_event_entry, entry )
    {
        if (entry->token == cookie.value)
        {
            list_remove( &entry->entry );
            removed = entry->handler;
            free( entry );
            break;
        }
    }
    ReleaseSRWLockExclusive( &impl->lock );

    if (removed)
        IUnknown_Release( removed );
    return S_OK;
}

static void uisettings_event_list_free( struct list *events )
{
    struct uisettings_event_entry *entry, *tmp;

    LIST_FOR_EACH_ENTRY_SAFE( entry, tmp, events, struct uisettings_event_entry, entry )
    {
        list_remove( &entry->entry );
        IUnknown_Release( entry->handler );
        free( entry );
    }
}

static inline struct uisettings *impl_from_IUISettings( IUISettings *iface )
{
    return CONTAINING_RECORD( iface, struct uisettings, IUISettings_iface );
}

static HRESULT WINAPI uisettings_QueryInterface( IUISettings *iface, REFIID iid, void **out )
{
    struct uisettings *impl = impl_from_IUISettings( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IUISettings ))
    {
        *out = &impl->IUISettings_iface;
    }
    else if (IsEqualGUID( iid, &IID_IUISettings2 ))
    {
        *out = &impl->IUISettings2_iface;
    }
    else if (IsEqualGUID( iid, &IID_IUISettings3 ))
    {
        *out = &impl->IUISettings3_iface;
    }
    else if (IsEqualGUID( iid, &IID_IUISettings4 ))
    {
        *out = &impl->IUISettings4_iface;
    }
    else if (IsEqualGUID( iid, &IID_IUISettings5 ))
    {
        *out = &impl->IUISettings5_iface;
    }
    else if (IsEqualGUID( iid, &IID_IUISettings6 ))
    {
        *out = &impl->IUISettings6_iface;
    }
    else if (IsEqualGUID( iid, &IID_IWeakReferenceSource ))
    {
        *out = &impl->weak_reference_source.IWeakReferenceSource_iface;
    }

    if (!*out)
    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
        FIXME( "%s not implemented, returning E_NOINTERFACE.\n", debugstr_guid( iid ) );
        return E_NOINTERFACE;
    }

    IUnknown_AddRef( (IUnknown*)*out );
    return S_OK;
}

static ULONG WINAPI uisettings_AddRef( IUISettings *iface )
{
    struct uisettings *impl = impl_from_IUISettings( iface );
    ULONG ref = weak_reference_strong_add_ref( &impl->weak_reference_source );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI uisettings_Release( IUISettings *iface )
{
    struct uisettings *impl = impl_from_IUISettings( iface );
    ULONG ref = weak_reference_strong_release( &impl->weak_reference_source );

    TRACE( "iface %p, ref %lu.\n", iface, ref );

    if (!ref)
    {
        uisettings_event_list_free( &impl->color_values_changed );
        uisettings_event_list_free( &impl->advanced_effects_changed );
        uisettings_event_list_free( &impl->auto_hide_scrollbars_changed );
        free( impl );
    }
    return ref;
}

static HRESULT WINAPI uisettings_GetIids( IUISettings *iface, ULONG *iid_count, IID **iids )
{
    IID iid_array[] =
    {
        IID_IUISettings,
        IID_IUISettings2,
        IID_IUISettings3,
        IID_IUISettings4,
        IID_IUISettings5,
        IID_IUISettings6,
        IID_IWeakReferenceSource,
    };
    IID *array;

    if (!iid_count || !iids) return E_POINTER;
    if (!(array = CoTaskMemAlloc( sizeof(iid_array) ))) return E_OUTOFMEMORY;
    memcpy( array, iid_array, sizeof(iid_array) );
    *iid_count = ARRAY_SIZE(iid_array);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI uisettings_GetRuntimeClassName( IUISettings *iface, HSTRING *class_name )
{
    FIXME( "iface %p, class_name %p stub!\n", iface, class_name );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_GetTrustLevel( IUISettings *iface, TrustLevel *trust_level )
{
    FIXME( "iface %p, trust_level %p stub!\n", iface, trust_level );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_HandPreference( IUISettings *iface, enum HandPreference *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_CursorSize( IUISettings *iface, struct Size *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_ScrollBarSize( IUISettings *iface, struct Size *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_ScrollBarArrowSize( IUISettings *iface, struct Size *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_ScrollBarThumbBoxSize( IUISettings *iface, struct Size *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_MessageDuration( IUISettings *iface, UINT32 *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_AnimationsEnabled( IUISettings *iface, boolean *value )
{
    BOOL enabled, ret;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;

    ret = SystemParametersInfoW( SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0 );
    if (!ret) return E_FAIL;

    *value = !!enabled;
    return S_OK;
}

static HRESULT WINAPI uisettings_get_CaretBrowsingEnabled( IUISettings *iface, boolean *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_CaretBlinkRate( IUISettings *iface, UINT32 *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_CaretWidth( IUISettings *iface, UINT32 *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_DoubleClickTime( IUISettings *iface, UINT32 *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static HRESULT WINAPI uisettings_get_MouseHoverTime( IUISettings *iface, UINT32 *value )
{
    FIXME( "iface %p, value %p stub!\n", iface, value );
    return E_NOTIMPL;
}

static void colorref_to_winui_color( COLORREF colorref, Color *color )
{
    color->A = 255;
    color->R = GetRValue( colorref );
    color->G = GetGValue( colorref );
    color->B = GetBValue( colorref );
}

static HRESULT WINAPI uisettings_UIElementColor( IUISettings *iface, enum UIElementType element, struct Color *value )
{
    TRACE( "iface %p, element %d value %p.\n", iface, element, value );

    if (!value) return E_POINTER;

    switch (element)
    {
#define X( element_type, syscolor_index )                                \
    case element_type:                                                   \
        colorref_to_winui_color( GetSysColor( syscolor_index ), value ); \
        break;

    X( UIElementType_ActiveCaption, COLOR_ACTIVECAPTION )
    X( UIElementType_Background, COLOR_BACKGROUND )
    X( UIElementType_ButtonFace, COLOR_BTNFACE )
    X( UIElementType_ButtonText, COLOR_BTNTEXT )
    X( UIElementType_CaptionText, COLOR_CAPTIONTEXT )
    X( UIElementType_GrayText, COLOR_GRAYTEXT )
    X( UIElementType_Highlight, COLOR_HIGHLIGHT )
    X( UIElementType_HighlightText, COLOR_HIGHLIGHTTEXT )
    X( UIElementType_Hotlight, COLOR_HOTLIGHT )
    X( UIElementType_InactiveCaption, COLOR_INACTIVECAPTION )
    X( UIElementType_InactiveCaptionText, COLOR_INACTIVECAPTIONTEXT )
    X( UIElementType_Window, COLOR_WINDOW )
    X( UIElementType_WindowText, COLOR_WINDOWTEXT )

#undef X
    default:
        memset( value, 0, sizeof(*value) );
        break;
    }

    return S_OK;
}

static const struct IUISettingsVtbl uisettings_vtbl =
{
    uisettings_QueryInterface,
    uisettings_AddRef,
    uisettings_Release,

    /* IInspectable methods */
    uisettings_GetIids,
    uisettings_GetRuntimeClassName,
    uisettings_GetTrustLevel,

    /* IUISettings methods */
    uisettings_get_HandPreference,
    uisettings_get_CursorSize,
    uisettings_get_ScrollBarSize,
    uisettings_get_ScrollBarArrowSize,
    uisettings_get_ScrollBarThumbBoxSize,
    uisettings_get_MessageDuration,
    uisettings_get_AnimationsEnabled,
    uisettings_get_CaretBrowsingEnabled,
    uisettings_get_CaretBlinkRate,
    uisettings_get_CaretWidth,
    uisettings_get_DoubleClickTime,
    uisettings_get_MouseHoverTime,
    uisettings_UIElementColor
};

DEFINE_IINSPECTABLE( uisettings2, IUISettings2, struct uisettings, IUISettings_iface );

static HRESULT WINAPI uisettings2_get_TextScaleFactor( IUISettings2 *iface, DOUBLE *value )
{
    if (!value) return E_POINTER;
    *value = 1.0;
    return S_OK;
}

static HRESULT WINAPI uisettings2_add_TextScaleFactorChanged( IUISettings2 *iface, ITypedEventHandler_UISettings_IInspectable *handler,
        EventRegistrationToken *cookie )
{
    FIXME( "iface %p, handler %p, cookie %p stub!\n", iface, handler, cookie );
    if (!cookie) return E_POINTER;
    *cookie = dummy_cookie;
    return S_OK;
}

static HRESULT WINAPI uisettings2_remove_TextScaleFactorChanged( IUISettings2 *iface, EventRegistrationToken cookie )
{
    FIXME( "iface %p, cookie %#I64x stub!\n", iface, cookie.value );
    return S_OK;
}

static const struct IUISettings2Vtbl uisettings2_vtbl =
{
    uisettings2_QueryInterface,
    uisettings2_AddRef,
    uisettings2_Release,

    /* IInspectable methods */
    uisettings2_GetIids,
    uisettings2_GetRuntimeClassName,
    uisettings2_GetTrustLevel,

    /* IUISettings2 methods */
    uisettings2_get_TextScaleFactor,
    uisettings2_add_TextScaleFactorChanged,
    uisettings2_remove_TextScaleFactorChanged
};

DEFINE_IINSPECTABLE( uisettings3, IUISettings3, struct uisettings, IUISettings_iface );

static DWORD get_app_theme(void)
{
    static const WCHAR *subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    static const WCHAR *name = L"AppsUseLightTheme";
    static const HKEY root = HKEY_CURRENT_USER;
    DWORD ret = 0, len = sizeof(ret), type;
    HKEY hkey;

    if (RegOpenKeyExW( root, subkey, 0, KEY_QUERY_VALUE, &hkey )) return 1;
    if (RegQueryValueExW( hkey, name, NULL, &type, (BYTE *)&ret, &len ) || type != REG_DWORD) ret = 1;
    RegCloseKey( hkey );
    return ret;
}

static const WCHAR *accent_subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
static const WCHAR *dwm_subkey = L"Software\\Microsoft\\Windows\\DWM";

#define ACCENT_PALETTE_COUNT 8
#define ACCENT_PALETTE_BYTES (ACCENT_PALETTE_COUNT * sizeof(DWORD))

/* Windows 10 default (orange) accent ramp, BGR DWORD layout:
 * Light3, Light2, Light1, Accent, Dark1, Dark2, Dark3, Dark3. Used when
 * neither HKCU DWM AccentColor nor ColorizationColor is present. */
static const DWORD default_accent_palette[ACCENT_PALETTE_COUNT] =
{
    0x00ffd8a6, 0x00edb976, 0x00e39c42, 0x00d77800, 0x009e5a00, 0x00754200, 0x00422600, 0x00422600,
};

static void hsl_from_bgr( DWORD bgr, float *h, float *s, float *l )
{
    float r = (bgr & 0xFF) / 255.0f, g = ((bgr >> 8) & 0xFF) / 255.0f, b = ((bgr >> 16) & 0xFF) / 255.0f;
    float max = r > g ? (r > b ? r : b) : (g > b ? g : b);
    float min = r < g ? (r < b ? r : b) : (g < b ? g : b);
    float c = max - min;

    *l = (max + min) / 2.0f;
    /* S = C / (1 - |2L - 1|), and 1 - |2L - 1| == 2L > 1 ? 2 - 2L : 2L */
    *s = c ? c / (2.0f * *l > 1.0f ? 2.0f - 2.0f * *l : 2.0f * *l) : 0.0f;

    if (!c) *h = 0.0f;
    else if (max == r) *h = (g - b) / c;
    else if (max == g) *h = (b - r) / c + 2.0f;
    else *h = (r - g) / c + 4.0f;
    *h /= 6.0f;
    if (*h < 0.0f) *h += 1.0f;
}

static DWORD bgr_from_hsl( float h, float s, float l )
{
    float c = (1.0f - (2.0f * l > 1.0f ? 2.0f - 2.0f * l : 2.0f * l)) * s;
    float m = l - c / 2.0f;
    float r, g, b, x;
    int seg = (int)(h * 6.0f);
    float f = h * 6.0f - (float)seg;

    /* standard HSL -> RGB sector decode */
    x = c * (1.0f - (2.0f * f > 1.0f ? 2.0f * f - 1.0f : 1.0f - 2.0f * f));
    switch (seg)
    {
    case 0:  r = c; g = x; b = 0; break;
    case 1:  r = x; g = c; b = 0; break;
    case 2:  r = 0; g = c; b = x; break;
    case 3:  r = 0; g = x; b = c; break;
    case 4:  r = x; g = 0; b = c; break;
    default: r = c; g = 0; b = x; break;
    }
    r += m; g += m; b += m;
    if (r < 0.0f) r = 0.0f; if (r > 1.0f) r = 1.0f;
    if (g < 0.0f) g = 0.0f; if (g > 1.0f) g = 1.0f;
    if (b < 0.0f) b = 0.0f; if (b > 1.0f) b = 1.0f;

    return ((DWORD)(b * 255.0f + 0.5f) << 16) | ((DWORD)(g * 255.0f + 0.5f) << 8) | (DWORD)(r * 255.0f + 0.5f);
}

/* Scale the HSL lightness of a BGR color: t > 0 lightens toward white,
 * t < 0 darkens toward black, keeping hue and saturation. */
static DWORD scale_accent_lightness( DWORD bgr, float t )
{
    float h, s, l;

    hsl_from_bgr( bgr, &h, &s, &l );
    if (t >= 0.0f) l += (1.0f - l) * t;
    else l *= 1.0f + t;
    if (l < 0.0f) l = 0.0f;
    if (l > 1.0f) l = 1.0f;
    return bgr_from_hsl( h, s, l );
}

/* Windows derives the accent ramp from the accent color at fixed lightness
 * offsets; registry layout: Light3, Light2, Light1, Accent, Dark1, Dark2, Dark3, Dark3. */
static void build_accent_palette( DWORD accent, DWORD *palette )
{
    palette[0] = scale_accent_lightness( accent, 0.72f );  /* Light3 */
    palette[1] = scale_accent_lightness( accent, 0.48f );  /* Light2 */
    palette[2] = scale_accent_lightness( accent, 0.24f );  /* Light1 */
    palette[3] = accent & 0xFFFFFF;                        /* Accent   */
    palette[4] = scale_accent_lightness( accent, -0.22f ); /* Dark1    */
    palette[5] = scale_accent_lightness( accent, -0.42f ); /* Dark2    */
    palette[6] = scale_accent_lightness( accent, -0.62f ); /* Dark3    */
    palette[7] = palette[6];
}

static DWORD initialize_accent_palette( HKEY hkey, DWORD offset )
{
    DWORD palette[ACCENT_PALETTE_COUNT];
    DWORD accent, len = sizeof(palette);
    HKEY dwm;

    accent = default_accent_palette[3];
    if (!RegOpenKeyExW( HKEY_CURRENT_USER, dwm_subkey, 0, KEY_QUERY_VALUE, &dwm ))
    {
        DWORD type, size = sizeof(accent);
        if (RegQueryValueExW( dwm, L"AccentColor", NULL, &type, (BYTE *)&accent, &size )
            || type != REG_DWORD)
        {
            size = sizeof(accent);
            if (RegQueryValueExW( dwm, L"ColorizationColor", NULL, &type, (BYTE *)&accent, &size )
                || type != REG_DWORD)
                accent = default_accent_palette[3];
        }
        RegCloseKey( dwm );
    }
    accent &= 0xFFFFFF;

    build_accent_palette( accent, palette );
    RegSetValueExW( hkey, L"AccentPalette", 0, REG_BINARY, (const BYTE *)palette, len );
    return palette[offset];
}

static void dword_to_color( DWORD color, Color *out )
{
    out->R = color & 0xFF;
    out->G = (color >> 8) & 0xFF;
    out->B = (color >> 16) & 0xFF;
    out->A = 0xFF;
}

static void get_accent_palette_color( DWORD offset, Color *out )
{
    DWORD palette[ACCENT_PALETTE_COUNT];
    DWORD ret = 0, len = sizeof(palette), type;
    HKEY hkey;

    if (!RegCreateKeyW( HKEY_CURRENT_USER, accent_subkey, &hkey ))
    {
        if (RegQueryValueExW( hkey, L"AccentPalette", NULL, &type, (BYTE *)&palette, &len )
            || type != REG_BINARY || len < 7 * sizeof(DWORD))
            ret = initialize_accent_palette( hkey, offset );
        else
            ret = palette[offset];
        RegCloseKey( hkey );
    }
    dword_to_color( ret, out );
}

static void set_color_value( BYTE a, BYTE r, BYTE g, BYTE b, Color *out )
{
    out->A = a;
    out->R = r;
    out->G = g;
    out->B = b;
}

static HRESULT WINAPI uisettings3_GetColorValue( IUISettings3 *iface, UIColorType type, Color *value )
{
    DWORD theme;

    TRACE( "iface %p, type %d, value %p.\n", iface, type, value );

    if (!value) return E_POINTER;

    switch (type)
    {
    case UIColorType_Foreground:
        theme = get_app_theme();
        set_color_value( 255, theme ? 0 : 255, theme ? 0 : 255, theme ? 0 : 255, value );
        break;
    case UIColorType_Background:
        theme = get_app_theme();
        set_color_value( 255, theme ? 255 : 0, theme ? 255 : 0, theme ? 255 : 0, value );
        break;
    case UIColorType_Accent:
        get_accent_palette_color( 3, value );
        break;
    case UIColorType_AccentDark1:
        get_accent_palette_color( 4, value );
        break;
    case UIColorType_AccentDark2:
        get_accent_palette_color( 5, value );
        break;
    case UIColorType_AccentDark3:
        get_accent_palette_color( 6, value );
        break;
    case UIColorType_AccentLight1:
        get_accent_palette_color( 2, value );
        break;
    case UIColorType_AccentLight2:
        get_accent_palette_color( 1, value );
        break;
    case UIColorType_AccentLight3:
        get_accent_palette_color( 0, value );
        break;
    default:
        FIXME( "type %d not implemented.\n", type );
        return E_NOTIMPL;
    }

    TRACE( "Returning value.A = %d, value.R = %d, value.G = %d, value.B = %d\n", value->A, value->R, value->G, value->B );
    return S_OK;
}

static HRESULT WINAPI uisettings3_add_ColorValuesChanged( IUISettings3 *iface, ITypedEventHandler_UISettings_IInspectable *handler, EventRegistrationToken *cookie )
{
    struct uisettings *impl = impl_from_IUISettings3( iface );

    TRACE( "iface %p, handler %p, cookie %p.\n", iface, handler, cookie );
    return uisettings_event_add( impl, &impl->color_values_changed, (IUnknown *)handler, cookie );
}

static HRESULT WINAPI uisettings3_remove_ColorValuesChanged( IUISettings3 *iface, EventRegistrationToken cookie )
{
    struct uisettings *impl = impl_from_IUISettings3( iface );

    TRACE( "iface %p, cookie %#I64x.\n", iface, cookie.value );
    return uisettings_event_remove( impl, &impl->color_values_changed, cookie );
}

static const struct IUISettings3Vtbl uisettings3_vtbl =
{
    uisettings3_QueryInterface,
    uisettings3_AddRef,
    uisettings3_Release,
    /* IInspectable methods */
    uisettings3_GetIids,
    uisettings3_GetRuntimeClassName,
    uisettings3_GetTrustLevel,
    /* IUISettings3 methods */
    uisettings3_GetColorValue,
    uisettings3_add_ColorValuesChanged,
    uisettings3_remove_ColorValuesChanged,
};

DEFINE_IINSPECTABLE( uisettings4, IUISettings4, struct uisettings, IUISettings_iface );

static HRESULT WINAPI uisettings4_get_AdvancedEffectsEnabled( IUISettings4 *iface, boolean *value )
{
    static const WCHAR *subkey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    DWORD val = 0, len = sizeof(val), type;
    HKEY hkey;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;

    if (!RegOpenKeyExW( HKEY_CURRENT_USER, subkey, 0, KEY_QUERY_VALUE, &hkey ))
    {
        if (!RegQueryValueExW( hkey, L"EnableTransparency", NULL, &type, (BYTE *)&val, &len ) && type == REG_DWORD)
        {
            RegCloseKey( hkey );
            *value = !!val;
            return S_OK;
        }
        RegCloseKey( hkey );
    }

    *value = FALSE;
    return S_OK;
}

static HRESULT WINAPI uisettings4_add_AdvancedEffectsEnabledChanged( IUISettings4 *iface, ITypedEventHandler_UISettings_IInspectable *handler, EventRegistrationToken *cookie )
{
    struct uisettings *impl = impl_from_IUISettings4( iface );

    TRACE( "iface %p, handler %p, cookie %p.\n", iface, handler, cookie );
    return uisettings_event_add( impl, &impl->advanced_effects_changed, (IUnknown *)handler, cookie );
}

static HRESULT WINAPI uisettings4_remove_AdvancedEffectsEnabledChanged( IUISettings4 *iface, EventRegistrationToken cookie )
{
    struct uisettings *impl = impl_from_IUISettings4( iface );

    TRACE( "iface %p, cookie %#I64x.\n", iface, cookie.value );
    return uisettings_event_remove( impl, &impl->advanced_effects_changed, cookie );
}

static const struct IUISettings4Vtbl uisettings4_vtbl =
{
    uisettings4_QueryInterface,
    uisettings4_AddRef,
    uisettings4_Release,
    /* IInspectable methods */
    uisettings4_GetIids,
    uisettings4_GetRuntimeClassName,
    uisettings4_GetTrustLevel,
    /* IUISettings4 methods */
    uisettings4_get_AdvancedEffectsEnabled,
    uisettings4_add_AdvancedEffectsEnabledChanged,
    uisettings4_remove_AdvancedEffectsEnabledChanged,
};

DEFINE_IINSPECTABLE( uisettings5, IUISettings5, struct uisettings, IUISettings_iface );

static HRESULT WINAPI uisettings5_get_AutoHideScrollBars( IUISettings5 *iface, boolean *value )
{
    static const WCHAR *subkey = L"Control Panel\\Accessibility";
    DWORD val = 1, len = sizeof(val), type;
    HKEY hkey;

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;

    if (!RegOpenKeyExW( HKEY_CURRENT_USER, subkey, 0, KEY_QUERY_VALUE, &hkey ))
    {
        if (RegQueryValueExW( hkey, L"DynamicScrollbars", NULL, &type, (BYTE *)&val, &len ) || type != REG_DWORD)
            val = 1;
        RegCloseKey( hkey );
    }

    *value = !!val;
    return S_OK;
}

static HRESULT WINAPI uisettings5_add_AutoHideScrollBarsChanged( IUISettings5 *iface, ITypedEventHandler_UISettings_UISettingsAutoHideScrollBarsChangedEventArgs *handler,
                                                                 EventRegistrationToken *cookie )
{
    struct uisettings *impl = impl_from_IUISettings5( iface );

    TRACE( "iface %p, handler %p, cookie %p.\n", iface, handler, cookie );
    return uisettings_event_add( impl, &impl->auto_hide_scrollbars_changed, (IUnknown *)handler, cookie );
}

static HRESULT WINAPI uisettings5_remove_AutoHideScrollBarsChanged( IUISettings5 *iface, EventRegistrationToken cookie )
{
    struct uisettings *impl = impl_from_IUISettings5( iface );

    TRACE( "iface %p, cookie %#I64x.\n", iface, cookie.value );
    return uisettings_event_remove( impl, &impl->auto_hide_scrollbars_changed, cookie );
}

static const struct IUISettings5Vtbl uisettings5_vtbl =
{
    uisettings5_QueryInterface,
    uisettings5_AddRef,
    uisettings5_Release,
    /* IInspectable methods */
    uisettings5_GetIids,
    uisettings5_GetRuntimeClassName,
    uisettings5_GetTrustLevel,
    /* IUISettings5 methods */
    uisettings5_get_AutoHideScrollBars,
    uisettings5_add_AutoHideScrollBarsChanged,
    uisettings5_remove_AutoHideScrollBarsChanged,
};

DEFINE_IINSPECTABLE( uisettings6, IUISettings6, struct uisettings, IUISettings_iface );

static HRESULT WINAPI uisettings6_add_AnimationsEnabledChanged( IUISettings6 *iface,
        ITypedEventHandler_UISettings_UISettingsAnimationsEnabledChangedEventArgs *handler, EventRegistrationToken *cookie )
{
    FIXME( "iface %p, handler %p, cookie %p stub!\n", iface, handler, cookie );
    if (!cookie) return E_POINTER;
    *cookie = dummy_cookie;
    return S_OK;
}

static HRESULT WINAPI uisettings6_remove_AnimationsEnabledChanged( IUISettings6 *iface, EventRegistrationToken cookie )
{
    FIXME( "iface %p, cookie %#I64x stub!\n", iface, cookie.value );
    return S_OK;
}

static HRESULT WINAPI uisettings6_add_MessageDurationChanged( IUISettings6 *iface,
        ITypedEventHandler_UISettings_UISettingsMessageDurationChangedEventArgs *handler, EventRegistrationToken *cookie )
{
    FIXME( "iface %p, handler %p, cookie %p stub!\n", iface, handler, cookie );
    if (!cookie) return E_POINTER;
    *cookie = dummy_cookie;
    return S_OK;
}

static HRESULT WINAPI uisettings6_remove_MessageDurationChanged( IUISettings6 *iface, EventRegistrationToken cookie )
{
    FIXME( "iface %p, cookie %#I64x stub!\n", iface, cookie.value );
    return S_OK;
}

static const struct IUISettings6Vtbl uisettings6_vtbl =
{
    uisettings6_QueryInterface,
    uisettings6_AddRef,
    uisettings6_Release,
    /* IInspectable methods */
    uisettings6_GetIids,
    uisettings6_GetRuntimeClassName,
    uisettings6_GetTrustLevel,
    /* IUISettings6 methods */
    uisettings6_add_AnimationsEnabledChanged,
    uisettings6_remove_AnimationsEnabledChanged,
    uisettings6_add_MessageDurationChanged,
    uisettings6_remove_MessageDurationChanged,
};

struct uisettings_statics
{
    IActivationFactory IActivationFactory_iface;
    IUISettings IUISettings_iface;
    LONG ref;
};

static inline struct uisettings_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD( iface, struct uisettings_statics, IActivationFactory_iface );
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct uisettings_statics *impl = impl_from_IActivationFactory( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;

    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) ||
        IsEqualGUID( iid, &IID_IActivationFactory ))
    {
        *out = &impl->IActivationFactory_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    /* Windows aggregates the class default interface (IUISettings) on the factory object
     * (CsWinRT probes the factory for the class interfaces). The factory is not an
     * instance; instance method calls fail. */
    if (IsEqualGUID( iid, &IID_IUISettings ))
    {
        *out = &impl->IUISettings_iface;
        IInspectable_AddRef( *out );
        return S_OK;
    }

    {
        HRESULT hr = winrt_tracker_face_qi( iface, iid, out );
        if (hr != E_NOINTERFACE) return hr;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct uisettings_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedIncrement( &impl->ref );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct uisettings_statics *impl = impl_from_IActivationFactory( iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    TRACE( "iface %p, ref %lu.\n", iface, ref );
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    IID factory_iids[] =
    {
        IID_IActivationFactory,
        IID_IUISettings,
    };
    IID *array;

    if (!iid_count || !iids) return E_POINTER;
    if (!(array = CoTaskMemAlloc( sizeof(factory_iids) ))) return E_OUTOFMEMORY;
    memcpy( array, factory_iids, sizeof(factory_iids) );
    *iid_count = ARRAY_SIZE(factory_iids);
    *iids = array;
    return S_OK;
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_ViewManagement_UISettings, lstrlenW( RuntimeClass_Windows_UI_ViewManagement_UISettings ), class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (!trust_level) return E_POINTER;
    *trust_level = FullTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    struct uisettings *impl;
    HRESULT hr;

    TRACE( "iface %p, instance %p.\n", iface, instance );

    if (!instance) return E_POINTER;

    if (!(impl = calloc( 1, sizeof(*impl) )))
    {
        *instance = NULL;
        return E_OUTOFMEMORY;
    }

    impl->IUISettings_iface.lpVtbl = &uisettings_vtbl;
    impl->IUISettings2_iface.lpVtbl = &uisettings2_vtbl;
    impl->IUISettings3_iface.lpVtbl = &uisettings3_vtbl;
    impl->IUISettings4_iface.lpVtbl = &uisettings4_vtbl;
    impl->IUISettings5_iface.lpVtbl = &uisettings5_vtbl;
    impl->IUISettings6_iface.lpVtbl = &uisettings6_vtbl;
    InitializeSRWLock( &impl->lock );
    list_init( &impl->color_values_changed );
    list_init( &impl->advanced_effects_changed );
    list_init( &impl->auto_hide_scrollbars_changed );

    if (FAILED(hr = weak_reference_source_init( &impl->weak_reference_source,
                                                (IUnknown *)&impl->IUISettings_iface )))
    {
        *instance = NULL;
        free( impl );
        return hr;
    }

    *instance = (IInspectable *)&impl->IUISettings6_iface;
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


/* Windows aggregates the class default interface (IUISettings) on the factory object;
 * the factory is not an instance: method calls fail. */
DEFINE_IINSPECTABLE_( factory_def, IUISettings, struct uisettings_statics, impl_from_IUISettings_factory_def,
                      IUISettings_iface, &impl->IActivationFactory_iface )

static HRESULT WINAPI factory_def_get_HandPreference( IUISettings *iface, HandPreference *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_CursorSize( IUISettings *iface, Size *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_ScrollBarSize( IUISettings *iface, Size *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_ScrollBarArrowSize( IUISettings *iface, Size *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_ScrollBarThumbBoxSize( IUISettings *iface, Size *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_MessageDuration( IUISettings *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_AnimationsEnabled( IUISettings *iface, boolean *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_CaretBrowsingEnabled( IUISettings *iface, boolean *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_CaretBlinkRate( IUISettings *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_CaretWidth( IUISettings *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_DoubleClickTime( IUISettings *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_get_MouseHoverTime( IUISettings *iface, UINT32 *value ) { return E_FAIL; }
static HRESULT WINAPI factory_def_UIElementColor( IUISettings *iface, UIElementType element, Color *value ) { return E_FAIL; }

static const struct IUISettingsVtbl factory_def_vtbl =
{
    factory_def_QueryInterface,
    factory_def_AddRef,
    factory_def_Release,
    factory_def_GetIids,
    factory_def_GetRuntimeClassName,
    factory_def_GetTrustLevel,
    factory_def_get_HandPreference,
    factory_def_get_CursorSize,
    factory_def_get_ScrollBarSize,
    factory_def_get_ScrollBarArrowSize,
    factory_def_get_ScrollBarThumbBoxSize,
    factory_def_get_MessageDuration,
    factory_def_get_AnimationsEnabled,
    factory_def_get_CaretBrowsingEnabled,
    factory_def_get_CaretBlinkRate,
    factory_def_get_CaretWidth,
    factory_def_get_DoubleClickTime,
    factory_def_get_MouseHoverTime,
    factory_def_UIElementColor,
};

static struct uisettings_statics uisettings_statics =
{
    {&factory_vtbl},
    {&factory_def_vtbl}, 1,
};

IActivationFactory *uisettings_factory = &uisettings_statics.IActivationFactory_iface;
