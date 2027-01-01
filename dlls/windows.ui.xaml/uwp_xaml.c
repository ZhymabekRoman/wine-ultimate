/* WinRT Windows.UI.Xaml UWP Visual Tree, PRI/XBF Loader, Layout & Input Host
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

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <excpt.h>
#include "wine/exception.h"
#include "private.h"
#include "wine/winrt_tracker_face.h"
#include "xbf_known_types.h"
#include "weakreference.h"
#define WIDL_using_Windows_ApplicationModel
#define WIDL_using_Windows_Management_Deployment
#include "windows.management.deployment.h"
#define WIDL_using_Windows_UI_Composition
#include "windows.ui.composition.h"
#include "uwp_private.h"

WINE_DEFAULT_DEBUG_CHANNEL(xaml);


/* Faces we QI and call raw-indexed: the metadata provider, XAML type/member, property-change
 * notification, boxed IReference<T>, ICommand and generic event delegates. The objects behind
 * them are served by our own combase-side code and the app's .NET Native RCW projection,
 * whose vtables follow the WinRT ABI. Naming each slot we call lets callers use typed calls;
 * earlier, uncalled slots stay as void * placeholders. */
struct xaml_metadata_provider;



struct notify_property_changed;

struct property_changed_args;

struct reference_int32;

struct command_iface;

/* Generic event delegate: { QueryInterface, AddRef, Release, Invoke(sender, args) }. */
struct xaml_event_handler;

/* The class-flags scan runs ~120 wcsstr/wcscmp probes over the class name and
 * default style key on every element sync.  Both inputs are immutable strings
 * by the time an element is created, and hundreds/thousands of elements share
 * the same pair, so the computed masks are memoized per (class, style key). */
struct uwp_class_flag_plan
{
    struct uwp_class_flag_plan *next;
    ULONGLONG hash;
    WCHAR *cls;
    WCHAR *dsk;
    UINT32 cls_len;
    UINT32 dsk_len;
    UINT64 flags;
    UINT64 flags2;
    BOOL adaptive_trigger;
};

#define UWP_CLASS_FLAG_BUCKETS 256
static SRWLOCK g_class_flag_lock = SRWLOCK_INIT;
static struct uwp_class_flag_plan *g_class_flag_plans[UWP_CLASS_FLAG_BUCKETS];

static void uwp_class_flags_compute( const WCHAR *cls, const WCHAR *dsk,
                                     UINT32 cls_len, UINT32 dsk_len,
                                     UINT64 *out_flags, UINT64 *out_flags2, BOOL *out_adaptive );

ULONGLONG uwp_class_name_hash64( const WCHAR *cls )
{
    const WCHAR *p;
    ULONGLONG h = 1469598103934665603ull;

    for (p = cls; p && *p; p++) h = (h ^ (UINT16)*p) * 1099511628211ull;
    return h;
}

static ULONGLONG uwp_class_flag_hash( const WCHAR *cls, const WCHAR *dsk,
                                      UINT32 *out_cls_len, UINT32 *out_dsk_len )
{
    const WCHAR *p;
    ULONGLONG h = 1469598103934665603ull;
    UINT32 len = 0;

    for (p = cls; p && *p; p++, len++) h = (h ^ (UINT16)*p) * 1099511628211ull;
    *out_cls_len = len;
    h = (h ^ 0xffff) * 1099511628211ull;
    len = 0;
    for (p = dsk; p && *p; p++, len++) h = (h ^ (UINT16)*p) * 1099511628211ull;
    *out_dsk_len = len;
    return h;
}

static inline BOOL uwp_class_flag_key_eq( const struct uwp_class_flag_plan *entry,
                                          const WCHAR *cls, UINT32 cls_len,
                                          const WCHAR *dsk, UINT32 dsk_len )
{
    xaml_dispatch_stats.class_flags_plan_str_eqs++;
    if (cls_len != entry->cls_len || dsk_len != entry->dsk_len) return FALSE;
    return uwp_wstr_equal( entry->cls, cls ) && uwp_wstr_equal( entry->dsk, dsk );
}

static void uwp_class_flag_plan_get( const WCHAR *cls, const WCHAR *dsk,
                                     UINT64 *out_flags, UINT64 *out_flags2,
                                     BOOL *out_adaptive, BOOL *cached )
{
    UINT32 cls_len, dsk_len;
    ULONGLONG hash = uwp_class_flag_hash( cls, dsk, &cls_len, &dsk_len );
    unsigned int bucket = (unsigned int)(hash & (UWP_CLASS_FLAG_BUCKETS - 1));
    struct uwp_class_flag_plan *entry, *new_entry;
    WCHAR *cls_copy, *dsk_copy;
    BOOL adaptive;

    AcquireSRWLockShared( &g_class_flag_lock );
    for (entry = g_class_flag_plans[bucket]; entry; entry = entry->next)
    {
        if (entry->hash != hash)
        {
            xaml_dispatch_stats.class_flags_plan_hash_skips++;
            continue;
        }
        if (!uwp_class_flag_key_eq( entry, cls, cls_len, dsk, dsk_len )) continue;
        xaml_dispatch_stats.class_flags_plan_hits++;
        ReleaseSRWLockShared( &g_class_flag_lock );
        *out_flags = entry->flags;
        *out_flags2 = entry->flags2;
        if (out_adaptive) *out_adaptive = entry->adaptive_trigger;
        if (cached) *cached = TRUE;
        return;
    }
    ReleaseSRWLockShared( &g_class_flag_lock );

    xaml_dispatch_stats.class_flags_plan_misses++;
    uwp_class_flags_compute( cls, dsk, cls_len, dsk_len, out_flags, out_flags2, &adaptive );
    if (out_adaptive) *out_adaptive = adaptive;
    if (cached) *cached = FALSE;

    /* A failed allocation just skips caching: the computed masks are still
     * returned and behavior is unchanged. */
    if (!(cls_copy = wcsdup( cls ))) return;
    if (!(dsk_copy = wcsdup( dsk ))) { free( cls_copy ); return; }
    if (!(new_entry = malloc( sizeof(*new_entry) )))
    {
        free( cls_copy );
        free( dsk_copy );
        return;
    }
    new_entry->hash = hash;
    new_entry->cls = cls_copy;
    new_entry->dsk = dsk_copy;
    new_entry->cls_len = cls_len;
    new_entry->dsk_len = dsk_len;
    new_entry->flags = *out_flags;
    new_entry->flags2 = *out_flags2;
    new_entry->adaptive_trigger = adaptive;

    AcquireSRWLockExclusive( &g_class_flag_lock );
    for (entry = g_class_flag_plans[bucket]; entry; entry = entry->next)
    {
        if (entry->hash != hash)
        {
            xaml_dispatch_stats.class_flags_plan_hash_skips++;
            continue;
        }
        if (uwp_class_flag_key_eq( entry, cls, cls_len, dsk, dsk_len )) break;
    }
    if (!entry)
    {
        new_entry->next = g_class_flag_plans[bucket];
        g_class_flag_plans[bucket] = new_entry;
    }
    else
    {
        /* Another thread filled the slot after our shared miss. */
        *out_flags = entry->flags;
        *out_flags2 = entry->flags2;
        if (out_adaptive) *out_adaptive = entry->adaptive_trigger;
        free( cls_copy );
        free( dsk_copy );
        free( new_entry );
    }
    ReleaseSRWLockExclusive( &g_class_flag_lock );
}

static void uwp_class_char_mask( const WCHAR *s, UINT64 mask[2] )
{
    const WCHAR *p;

    mask[0] = 0;
    mask[1] = 0;
    for (p = s; p && *p; p++)
    {
        UINT32 c = (UINT16)*p;
        if (c < 128) mask[c >> 6] |= 1ull << (c & 63);
    }
}

static inline BOOL uwp_class_flag_substr( const WCHAR *s, const UINT64 mask[2], UINT32 slen,
                                          const WCHAR *lit, UINT32 llen )
{
    UINT32 c0 = (UINT16)lit[0];

    if (c0 >= 128 || slen < llen || !(mask[c0 >> 6] & (1ull << (c0 & 63))))
    {
        xaml_dispatch_stats.class_flags_plan_probe_skips++;
        return FALSE;
    }
    xaml_dispatch_stats.class_flags_plan_probe_calls++;
    return uwp_wstr_substr( s, lit ) != NULL;
}

static inline BOOL uwp_class_flag_exact( const WCHAR *s, const UINT64 mask[2], UINT32 slen,
                                         const WCHAR *lit, UINT32 llen )
{
    UINT32 c0 = (UINT16)lit[0];

    if (c0 >= 128 || slen != llen || !(mask[c0 >> 6] & (1ull << (c0 & 63))))
    {
        xaml_dispatch_stats.class_flags_plan_exact_skips++;
        return FALSE;
    }
    xaml_dispatch_stats.class_flags_plan_exact_calls++;
    return uwp_wstr_equal( s, lit );
}

#define UWP_CLASS_HAS_SUB(s, mask, slen, lit) \
    uwp_class_flag_substr( s, mask, slen, lit, ARRAY_SIZE(lit) - 1 )
#define UWP_CLASS_IS_EXACT(s, mask, slen, lit) \
    uwp_class_flag_exact( s, mask, slen, lit, ARRAY_SIZE(lit) - 1 )

static void uwp_class_flags_compute( const WCHAR *cls, const WCHAR *dsk,
                                     UINT32 cls_len, UINT32 dsk_len,
                                     UINT64 *out_flags, UINT64 *out_flags2, BOOL *out_adaptive )
{
    UINT64 flags = 0;
    UINT64 flags2 = 0;
    UINT64 cmask[2], dmask[2];

    uwp_class_char_mask( cls, cmask );
    uwp_class_char_mask( dsk, dmask );
#define C_SUB(lit)     UWP_CLASS_HAS_SUB( cls, cmask, cls_len, lit )
#define C_EXACT(lit)   UWP_CLASS_IS_EXACT( cls, cmask, cls_len, lit )
#define D_SUB(lit)     UWP_CLASS_HAS_SUB( dsk, dmask, dsk_len, lit )
#define D_EXACT(lit)   UWP_CLASS_IS_EXACT( dsk, dmask, dsk_len, lit )

    if (C_SUB(L"AutoSuggestBox"))
    {
        flags |= UWP_CF_AUTO_SUGGEST_BOX;
        if (C_EXACT(L"Windows.UI.Xaml.Controls.AutoSuggestBox") ||
            C_EXACT(L"Microsoft.UI.Xaml.Controls.AutoSuggestBox"))
            flags |= UWP_CF_AUTO_SUGGEST_BOX_EXACT;
    }
    if (C_SUB(L"TextBox")) flags |= UWP_CF_TEXT_BOX;
    if (C_SUB(L"ItemsRepeater")) flags |= UWP_CF_ITEMS_REPEATER;
    if (C_SUB(L"ResponsiveItemsRepeaterList")) flags |= UWP_CF_RESP_ITEMS_REPEATER_LIST;
    if (C_SUB(L"ScrollViewer")) flags |= UWP_CF_SCROLL_VIEWER;
    if (C_SUB(L"ComboBox") && !C_SUB(L"ComboBoxItem")) flags |= UWP_CF_COMBOBOX;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.NavigationView") ||
        C_EXACT(L"Windows.UI.Xaml.Controls.NavigationView") ||
        D_EXACT(L"Microsoft.UI.Xaml.Controls.NavigationView") ||
        D_EXACT(L"Windows.UI.Xaml.Controls.NavigationView"))
        flags |= UWP_CF_NAV_VIEW;
    if (C_SUB(L"NavigationView")) flags |= UWP_CF_NAV_VIEW_ANY;
    if (C_SUB(L"NavigationViewItem") || D_SUB(L"NavigationViewItem"))
        flags |= UWP_CF_NAV_ITEM;
    if (C_SUB(L"NavigationViewItemHeader") || D_SUB(L"NavigationViewItemHeader"))
        flags |= UWP_CF_NAV_HEADER;
    if (C_SUB(L"NavigationViewItemSeparator") || D_SUB(L"NavigationViewItemSeparator"))
        flags |= UWP_CF_NAV_SEPARATOR;
    if (C_SUB(L"ListView")) flags |= UWP_CF_LISTVIEW;
    if (C_SUB(L"GridView")) flags |= UWP_CF_GRIDVIEW;
    if (C_SUB(L"Item")) flags |= UWP_CF_HAS_ITEM;
    if (C_SUB(L"TeachingTip")) flags |= UWP_CF_TEACHING_TIP;
    if (C_SUB(L"MenuBarItem"))
        flags |= UWP_CF_MENUBAR_ITEM;
    else if (C_SUB(L"MenuBar"))
        flags |= UWP_CF_MENUBAR;
    if (C_SUB(L"FontIcon")) flags |= UWP_CF_FONT_ICON;
    if (C_SUB(L"SymbolIcon")) flags |= UWP_CF_SYMBOL_ICON;
    if (C_SUB(L"PivotItem"))
        flags |= UWP_CF_PIVOT_ITEM;
    else if (C_SUB(L"Pivot"))
        flags |= UWP_CF_PIVOT;
    if (C_SUB(L"RadioButtons") || D_SUB(L"RadioButtons"))
        flags |= UWP_CF_RADIO_BUTTON;
    if (C_SUB(L"ToggleButton")) flags |= UWP_CF_TOGGLE_BUTTON;
    if (C_SUB(L"RadioMenuFlyoutItem")) flags |= UWP_CF_RADIO_MENU_ITEM;
    if (C_SUB(L"ToggleMenuFlyoutItem")) flags |= UWP_CF_TOGGLE_MENU_ITEM;
    if (C_SUB(L"MenuFlyoutItem")) flags |= UWP_CF_MENU_FLYOUT_ITEM;
    if (C_SUB(L"MenuFlyoutSubItem")) flags |= UWP_CF_MENU_FLYOUT_SUB_ITEM;
    if (C_SUB(L"DropDownButton")) flags |= UWP_CF_DROP_DOWN_BUTTON;
    if (C_SUB(L"InfoBadge")) flags |= UWP_CF_INFO_BADGE;
    if (C_SUB(L"Flyout")) flags |= UWP_CF_FLYOUT;
    if (C_SUB(L"TabView") && !C_SUB(L"TabViewItem") && !C_SUB(L"TabViewListView")) flags |= UWP_CF_TABVIEW;
    if (C_SUB(L"ToolTip")) flags |= UWP_CF_TOOLTIP;
    if (C_SUB(L"Separator")) flags |= UWP_CF_SEPARATOR;
    if (C_SUB(L"Accelerator")) flags |= UWP_CF_ACCELERATOR;
    if (C_SUB(L"Template")) flags |= UWP_CF_TEMPLATE;
    if (C_SUB(L"RichTextBlock")) flags |= UWP_CF_RICH_TEXT_BLOCK;
    if (C_SUB(L"ConstrainedBox")) flags |= UWP_CF_CONSTRAINED_BOX;
    if (C_SUB(L"ListBox")) flags |= UWP_CF_LISTBOX;
    if (C_SUB(L"ItemsControl")) flags |= UWP_CF_ITEMS_CONTROL;
    if (C_SUB(L"Paragraph")) flags |= UWP_CF_PARAGRAPH;
    if (C_SUB(L"LineBreak")) flags |= UWP_CF_LINE_BREAK;
    if (C_SUB(L"Run")) flags |= UWP_CF_RUN;
    if (C_SUB(L"Span")) flags |= UWP_CF_SPAN;
    if (C_SUB(L"Inline")) flags |= UWP_CF_INLINE;
    if (C_SUB(L"AppTitleBar")) flags |= UWP_CF_APP_TITLE_BAR;
    if (C_SUB(L"MediaPlayerElement")) flags |= UWP_CF_MEDIA_PLAYER;
    if (C_SUB(L"ProgressBar")) flags |= UWP_CF_PROGRESS_BAR;
    if (C_SUB(L"Rectangle")) flags |= UWP_CF_RECTANGLE;
    if (C_SUB(L"Ellipse")) flags |= UWP_CF_ELLIPSE;
    if (C_SUB(L"Brush")) flags |= UWP_CF_BRUSH;
    if (C_SUB(L"FlipView")) flags |= UWP_CF_FLIPVIEW;
    if (C_SUB(L"ContentPresenter")) flags |= UWP_CF_CONTENT_PRESENTER;
    if (C_SUB(L"Storyboard")) flags |= UWP_CF_STORYBOARD;
    if (uwp_wstr_prefix_equal( cls, L"Microsoft.UI.Xaml.", 18 )) flags |= UWP_CF_WINUI_PREFIX;
    if (uwp_wstr_prefix_equal( cls, L"Windows.UI.Xaml.", 16 )) flags |= UWP_CF_UWP_PREFIX;
    if (C_EXACT(L"Windows.UI.Xaml.DataTemplate") || C_EXACT(L"Microsoft.UI.Xaml.DataTemplate")) flags |= UWP_CF_DATA_TEMPLATE;

    if (C_SUB(L"TemplateSelector")) flags2 |= UWP_CF2_TEMPLATE_SELECTOR;
    if (C_SUB(L".Controls.Frame") || C_SUB(L".Controls.ContentFrame")) flags2 |= UWP_CF2_FRAME;
    if (C_SUB(L"NavigationTransitionInfo")) flags2 |= UWP_CF2_NAV_TRANSITION;
    if (C_SUB(L"Image")) flags2 |= UWP_CF2_IMAGE;
    if (C_SUB(L"Ease") || C_SUB(L"EasingFunction")) flags2 |= UWP_CF2_EASE;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.NavigationView")) flags2 |= UWP_CF2_NAVVIEW_WINUI;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.NavigationViewItem")) flags2 |= UWP_CF2_NAVVIEW_ITEM_WINUI;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.TwoPaneView")) flags2 |= UWP_CF2_TWOPANEVIEW_WINUI;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.AnimatedIcon")) flags2 |= UWP_CF2_ANIMATED_ICON_WINUI;
    if (C_SUB(L"AnimatedVisuals.")) flags2 |= UWP_CF2_ANIM_VISUAL_SOURCE;
    if (C_SUB(L"Grid")) flags2 |= UWP_CF2_GRID;
    if (C_EXACT(L"Windows.UI.Xaml.VisualState") ||
        C_EXACT(L"Microsoft.UI.Xaml.VisualState")) flags2 |= UWP_CF2_VISUAL_STATE;
    if (C_EXACT(L"Windows.UI.Xaml.Data.Binding") ||
        C_EXACT(L"Microsoft.UI.Xaml.Data.Binding")) flags2 |= UWP_CF2_BINDING;
    if (C_EXACT(L"Windows.UI.Xaml.Data.TemplateBinding")) flags2 |= UWP_CF2_TEMPLATE_BINDING;
    if (C_EXACT(L"Windows.UI.Xaml.NullExtension")) flags2 |= UWP_CF2_NULL_EXT;
    if (C_SUB(L"GradientStop")) flags2 |= UWP_CF2_GRADIENT_STOP;
    if (C_SUB(L"LinearGradientBrush")) flags2 |= UWP_CF2_LINEAR_GRADIENT;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.Flyout")) flags2 |= UWP_CF2_FLYOUT_EXACT;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.MenuFlyout")) flags2 |= UWP_CF2_MENU_FLYOUT_EXACT;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.CommandBarFlyout")) flags2 |= UWP_CF2_CMDBAR_FLYOUT_EXACT;
    if (C_EXACT(L"Windows.UI.Xaml.Documents.Hyperlink")) flags2 |= UWP_CF2_HYPERLINK_EXACT;
    if (C_SUB(L".Controls.NavigationViewItem") && !C_SUB(L"ViewItemInvoked"))
        flags2 |= UWP_CF2_NAV_VIEW_ITEM_CTRL;
    if (C_SUB(L".Controls.NavigationView")) flags2 |= UWP_CF2_NAV_VIEW_CTRL;
    if (C_SUB(L"DesktopWindowXamlSource")) flags2 |= UWP_CF2_DWS_HOST;
    if (C_SUB(L"LoadedImageSurface")) flags2 |= UWP_CF2_LOADED_IMAGE_SURF;
    if (C_SUB(L"Collection")) flags2 |= UWP_CF2_COLLECTION;
    if (C_SUB(L"AnimationSet")) flags2 |= UWP_CF2_ANIMATION_SET;
    if (C_SUB(L"XamlUICommand")) flags2 |= UWP_CF2_XAML_UICOMMAND;
    if (C_SUB(L"FlyoutItem")) flags2 |= UWP_CF2_FLYOUT_ITEM;
    if (C_SUB(L"ContentDialog")) flags2 |= UWP_CF2_CONTENT_DIALOG;
    if (C_EXACT(L"Windows.UI.Xaml.DispatcherTimer") ||
        C_EXACT(L"Microsoft.UI.Xaml.DispatcherTimer")) flags2 |= UWP_CF2_DISPATCHER_TIMER;
    if (C_EXACT(L"Windows.UI.Xaml.Data.RelativeSource")) flags2 |= UWP_CF2_REL_SOURCE;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.SymbolIcon")) flags2 |= UWP_CF2_SYMBOL_ICON_EXACT;
    if (C_SUB(L"CircleEase")) flags2 |= UWP_CF2_CIRCLE_EASE;
    if (C_SUB(L"ExponentialEase")) flags2 |= UWP_CF2_EXP_EASE;
    if (C_SUB(L"PowerEase")) flags2 |= UWP_CF2_POWER_EASE;
    if (C_SUB(L"SineEase")) flags2 |= UWP_CF2_SINE_EASE;
    if (C_SUB(L"QuadraticEase")) flags2 |= UWP_CF2_QUAD_EASE;
    if (C_SUB(L"CubicEase")) flags2 |= UWP_CF2_CUBIC_EASE;
    if (C_SUB(L"QuarticEase")) flags2 |= UWP_CF2_QUARTIC_EASE;
    if (C_SUB(L"QuinticEase")) flags2 |= UWP_CF2_QUINTIC_EASE;
    if (C_SUB(L"CalendarDatePicker") && !C_SUB(L"AutomationPeer") && !C_SUB(L"EventArgs"))
        flags2 |= UWP_CF2_CALENDAR_DATE_PICKER;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.Expander") ||
        C_EXACT(L"Windows.UI.Xaml.Controls.Expander"))
        flags2 |= UWP_CF2_EXPANDER;
    if (C_SUB(L"ToggleSwitch") && !C_SUB(L"TemplateSettings") && !C_SUB(L"AutomationPeer"))
        flags2 |= UWP_CF2_TOGGLE_SWITCH;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.HyperlinkButton"))
        flags2 |= UWP_CF2_HYPERLINK_BTN;
    if (C_SUB(L"SplitView")) flags2 |= UWP_CF2_SPLITVIEW;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.ContentPresenter"))
        flags2 |= UWP_CF2_CONTENT_PRESENTER;
    if (C_SUB(L"AnimatedIcon") && !C_SUB(L"Source")) flags2 |= UWP_CF2_ANIMATED_ICON_PRED;
    if (C_EXACT(L"Windows.UI.Xaml.DeferredElement")) flags2 |= UWP_CF2_DEFERRED_EXACT;
    if (C_EXACT(L"Windows.UI.Xaml.Media.ThemeShadow")) flags2 |= UWP_CF2_THEME_SHADOW_EXACT;
    if (C_SUB(L"TabView")) flags2 |= UWP_CF2_TABVIEW_ANY_SUB;
    if (C_SUB(L"TabViewItem")) flags2 |= UWP_CF2_TABVIEW_ITEM_SUB;
    if (C_SUB(L"TabViewListView")) flags2 |= UWP_CF2_TABVIEW_LISTVIEW_SUB;
    if (C_SUB(L"Panel")) flags2 |= UWP_CF2_PANEL_SUB;
    if (C_SUB(L"StackPanel")) flags2 |= UWP_CF2_STACKPANEL_SUB;
    if (C_SUB(L"ListView")) flags2 |= UWP_CF2_LISTVIEW_SUB;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.RadioButton")) flags2 |= UWP_CF2_RADIO_BUTTON_EXACT;
    if (C_SUB(L"Viewbox")) flags2 |= UWP_CF2_VIEWBOX_SUB;
    if (C_SUB(L"View")) flags2 |= UWP_CF2_VIEW_SUB;
    if (C_EXACT(L"Windows.UI.Xaml.Data.Binding")) flags2 |= UWP_CF2_UWP_BINDING_EXACT;
    if (C_EXACT(L"Microsoft.UI.Xaml.Controls.TwoPaneView")) flags2 |= UWP_CF2_TWOPANEVIEW_CURRENT;
    if (C_EXACT(L"Windows.UI.Xaml.Controls.ContentPresenter")) flags2 |= UWP_CF2_CONTENT_PRESENTER_CURRENT;
    if (C_SUB(L"OverflowTextBlock") || C_SUB(L"TabsBarItem") ||
        C_SUB(L"TabViewItem") || C_SUB(L"MenuBarItem") ||
        C_EXACT(L"Windows.UI.Xaml.Controls.Control") ||
        C_EXACT(L"Windows.UI.Xaml.Controls.ListViewItem"))
        flags2 |= UWP_CF2_DISPLAY_TEXT_CLASS;
#undef C_SUB
#undef C_EXACT
#undef D_SUB
#undef D_EXACT

    *out_flags = flags;
    *out_flags2 = flags2;
    if (out_adaptive) *out_adaptive = UWP_CLASS_HAS_SUB( cls, cmask, cls_len, L"AdaptiveTrigger" );
}

void uwp_elem_sync_class_flags( struct uwp_element *el )
{
    const WCHAR *cls, *dsk;
    UINT64 flags = 0;
    UINT64 flags2 = 0;
    BOOL adaptive = FALSE;

    if (!el) return;
    cls = el->class_name;
    dsk = uwp_elem_default_style_key_name( el );
    uwp_class_flag_plan_get( cls, dsk, &flags, &flags2, &adaptive, NULL );

    el->class_flags = flags | (el->class_flags & (UWP_CF_FONT_ICON | UWP_CF_SYMBOL_ICON | UWP_CF_COMBOBOX |
                                                  UWP_CF_LISTVIEW | UWP_CF_GRIDVIEW | UWP_CF_ITEMS_CONTROL |
                                                  UWP_CF_FLIPVIEW | UWP_CF_SCROLL_VIEWER | UWP_CF_TEXT_BOX |
                                                  UWP_CF_RADIO_BUTTON | UWP_CF_MEDIA_PLAYER | UWP_CF_PROGRESS_BAR |
                                                  UWP_CF_RICH_TEXT_BLOCK));
    el->class_flags2 = flags2 | (el->class_flags2 & (UWP_CF2_EXPANDER | UWP_CF2_TOGGLE_SWITCH |
                                                     UWP_CF2_HYPERLINK_BTN | UWP_CF2_CALENDAR_DATE_PICKER));

    if ((flags & UWP_CF_TABVIEW) && el->IFlyout_iface.lpVtbl &&
        (el->IFlyout_iface.lpVtbl == (const struct IInspectableVtbl *)uwp_flyout_vtbl ||
         el->IFlyout_iface.lpVtbl == (const struct IInspectableVtbl *)uwp_tabview_vtbl ||
         el->IFlyout_iface.lpVtbl == (const struct IInspectableVtbl *)uwp_tabview_vtbl_uwp2))
        el->IFlyout_iface.lpVtbl = (const struct IInspectableVtbl *)
            (xaml_is_winui3() ? uwp_tabview_vtbl : uwp_tabview_vtbl_uwp2);

    if (uwp_is_pivot( el ))
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pivot_vtbl;
    else if (uwp_is_pivot_item( el ))
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pivot_item_vtbl;
    else if (uwp_is_calendar_date_picker( el ))
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cdp_vtbl;
    else
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_combobox_vtbl;

    if (adaptive)
        el->IStateTriggerPub_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_adaptive_trigger_vtbl;
    else
        el->IStateTriggerPub_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_state_trigger_pub_vtbl;

    el->IToggleButton_iface.lpVtbl = (const struct IInspectableVtbl *)(uwp_is_toggle_switch( el )
        ? uwp_toggle_switch_vtbl : uwp_tbtn_vtbl);
    if ( uwp_is_items_repeater( el ))
        el->IViewbox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_items_repeater_vtbl;
}

/* Test hooks for the class-flags plan cache. */
BOOL uwp_test_class_flags_eval( const WCHAR *cls, const WCHAR *dsk, UINT64 *out )
{
    BOOL cached = FALSE;

    if (!cls || !dsk || !out) return FALSE;
    uwp_class_flag_plan_get( cls, dsk, &out[0], &out[1], NULL, &cached );
    out[2] = cached ? 1 : 0;
    return TRUE;
}

BOOL uwp_test_element_class_flags( void *raw, UINT64 *out )
{
    struct uwp_element *el;

    if (!raw || !out) return FALSE;
    if (!(el = uwp_elem_from_any( raw ))) return FALSE;
    uwp_elem_sync_class_flags( el );
    out[0] = el->class_flags;
    out[1] = el->class_flags2;
    return TRUE;
}

void uwp_test_class_flags_cache_reset( void )
{
    struct uwp_class_flag_plan *entry, *next;
    unsigned int i;

    AcquireSRWLockExclusive( &g_class_flag_lock );
    for (i = 0; i < UWP_CLASS_FLAG_BUCKETS; i++)
    {
        for (entry = g_class_flag_plans[i]; entry; entry = next)
        {
            next = entry->next;
            free( entry->cls );
            free( entry->dsk );
            free( entry );
        }
        g_class_flag_plans[i] = NULL;
    }
    xaml_dispatch_stats.class_flags_plan_hits = 0;
    xaml_dispatch_stats.class_flags_plan_misses = 0;
    xaml_dispatch_stats.class_flags_plan_hash_skips = 0;
    xaml_dispatch_stats.class_flags_plan_str_eqs = 0;
    xaml_dispatch_stats.class_flags_plan_probe_calls = 0;
    xaml_dispatch_stats.class_flags_plan_probe_skips = 0;
    xaml_dispatch_stats.class_flags_plan_exact_calls = 0;
    xaml_dispatch_stats.class_flags_plan_exact_skips = 0;
    ReleaseSRWLockExclusive( &g_class_flag_lock );
}

void uwp_test_class_flags_stats( UINT64 *out )
{
    if (!out) return;
    out[0] = xaml_dispatch_stats.class_flags_plan_hits;
    out[1] = xaml_dispatch_stats.class_flags_plan_misses;
    out[2] = xaml_dispatch_stats.class_flags_plan_hash_skips;
    out[3] = xaml_dispatch_stats.class_flags_plan_str_eqs;
    out[4] = xaml_dispatch_stats.class_flags_plan_probe_calls;
    out[5] = xaml_dispatch_stats.class_flags_plan_probe_skips;
    out[6] = xaml_dispatch_stats.class_flags_plan_exact_calls;
    out[7] = xaml_dispatch_stats.class_flags_plan_exact_skips;
}

/* uwp_element_create probes the class name with ~30 wcsstr/wcscmp calls per
 * element: the classify chain plus RichEditBox/InkCanvas/VisualState/
 * ThemeShadow/TransformGroup/MatrixTransform/LoadedImageSurface/MenuFlyout/
 * BitmapIconSource/IconSourceElement/DispatcherTimer/NavigationView.  All
 * predicates depend only on the class name, so memoize kind + predicate bits
 * per class name with the same SRWLOCK/bucket layout as the class-flags plan. */
struct uwp_elem_create_plan
{
    struct uwp_elem_create_plan *next;
    ULONGLONG hash;
    WCHAR *cls;
    enum uwp_elem_kind kind;
    UINT32 bits;
};

#define UWP_ELEM_CREATE_BUCKETS 256
#define UWP_ECP_DISPATCHER_TIMER_EXACT (1u << 0)
#define UWP_ECP_WINUI_NAVVIEW_EXACT    (1u << 1)
#define UWP_ECP_RICH_EDIT_BOX          (1u << 2)
#define UWP_ECP_INK_CANVAS             (1u << 3)
#define UWP_ECP_VISUAL_STATE_EXACT     (1u << 4)
#define UWP_ECP_THEME_SHADOW_EXACT     (1u << 5)
#define UWP_ECP_TRANSFORM_GROUP        (1u << 6)
#define UWP_ECP_MATRIX_TRANSFORM       (1u << 7)
#define UWP_ECP_LOADED_IMAGE_SURFACE   (1u << 8)
#define UWP_ECP_MENU_FLYOUT_CLASS      (1u << 9)
#define UWP_ECP_BITMAP_ICON_SOURCE     (1u << 10)
#define UWP_ECP_ICON_SOURCE_ELEMENT    (1u << 11)

static SRWLOCK g_elem_create_lock = SRWLOCK_INIT;
static struct uwp_elem_create_plan *g_elem_create_plans[UWP_ELEM_CREATE_BUCKETS];

static void uwp_elem_create_plan_compute( const WCHAR *cls, enum uwp_elem_kind *out_kind,
                                          UINT32 *out_bits )
{
    WCHAR trunc[96];
    const WCHAR *post;
    UINT32 bits = 0;

    /* impl->class_name is filled with lstrcpynW into a 96-WCHAR buffer before
     * classify_uwp_class and the later probes run; the earlier probes read the
     * caller's string directly.  Reproduce both views so overlong names keep
     * the original truncation semantics. */
    lstrcpynW( trunc, cls, ARRAY_SIZE(trunc) );
    post = trunc;

    if (uwp_wstr_equal( cls, L"Windows.UI.Xaml.DispatcherTimer" ) ||
        uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.DispatcherTimer" ))
        bits |= UWP_ECP_DISPATCHER_TIMER_EXACT;
    if (uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.Controls.NavigationView" ))
        bits |= UWP_ECP_WINUI_NAVVIEW_EXACT;
    if (uwp_wstr_substr( cls, L"RichEditBox" )) bits |= UWP_ECP_RICH_EDIT_BOX;
    if (uwp_wstr_substr( cls, L"InkCanvas" )) bits |= UWP_ECP_INK_CANVAS;
    if (uwp_wstr_equal( cls, L"Windows.UI.Xaml.VisualState" ) ||
        uwp_wstr_equal( cls, L"Windows.UI.Xaml.VisualStateGroup" ) ||
        uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.VisualState" ) ||
        uwp_wstr_equal( cls, L"Microsoft.UI.Xaml.VisualStateGroup" ))
        bits |= UWP_ECP_VISUAL_STATE_EXACT;
    if (uwp_wstr_equal( cls, L"Windows.UI.Xaml.Media.ThemeShadow" ))
        bits |= UWP_ECP_THEME_SHADOW_EXACT;
    if (uwp_wstr_substr( post, L"TransformGroup" )) bits |= UWP_ECP_TRANSFORM_GROUP;
    if (uwp_wstr_substr( post, L"MatrixTransform" )) bits |= UWP_ECP_MATRIX_TRANSFORM;
    if (uwp_wstr_substr( post, L"LoadedImageSurface" )) bits |= UWP_ECP_LOADED_IMAGE_SURFACE;
    if (uwp_wstr_equal( post, L"Windows.UI.Xaml.Controls.MenuFlyout" ) ||
        uwp_wstr_equal( post, L"Microsoft.UI.Xaml.Controls.MenuFlyout" ))
        bits |= UWP_ECP_MENU_FLYOUT_CLASS;
    if (uwp_wstr_substr( post, L"BitmapIconSource" )) bits |= UWP_ECP_BITMAP_ICON_SOURCE;
    if (uwp_wstr_substr( post, L"IconSourceElement" )) bits |= UWP_ECP_ICON_SOURCE_ELEMENT;

    *out_kind = classify_uwp_class( post );
    *out_bits = bits;
}

static void uwp_elem_create_plan_get( const WCHAR *class_name, enum uwp_elem_kind *out_kind,
                                      UINT32 *out_bits, BOOL *cached )
{
    const WCHAR *cls = class_name ? class_name : L"Windows.UI.Xaml.FrameworkElement";
    ULONGLONG hash = uwp_class_name_hash64( cls );
    unsigned int bucket = (unsigned int)(hash & (UWP_ELEM_CREATE_BUCKETS - 1));
    struct uwp_elem_create_plan *entry, *new_entry;
    WCHAR *cls_copy;

    AcquireSRWLockShared( &g_elem_create_lock );
    for (entry = g_elem_create_plans[bucket]; entry; entry = entry->next)
        if (entry->hash == hash && uwp_wstr_equal( entry->cls, cls ))
        {
            xaml_dispatch_stats.elem_create_plan_hits++;
            ReleaseSRWLockShared( &g_elem_create_lock );
            *out_kind = entry->kind;
            *out_bits = entry->bits;
            if (cached) *cached = TRUE;
            return;
        }
    ReleaseSRWLockShared( &g_elem_create_lock );

    xaml_dispatch_stats.elem_create_plan_misses++;
    uwp_elem_create_plan_compute( cls, out_kind, out_bits );
    if (cached) *cached = FALSE;

    /* A failed allocation just skips caching: the computed plan is still
     * returned and behavior is unchanged. */
    if (!(cls_copy = wcsdup( cls ))) return;
    if (!(new_entry = malloc( sizeof(*new_entry) )))
    {
        free( cls_copy );
        return;
    }
    new_entry->hash = hash;
    new_entry->cls = cls_copy;
    new_entry->kind = *out_kind;
    new_entry->bits = *out_bits;

    AcquireSRWLockExclusive( &g_elem_create_lock );
    for (entry = g_elem_create_plans[bucket]; entry; entry = entry->next)
        if (entry->hash == hash && uwp_wstr_equal( entry->cls, cls ))
            break;
    if (!entry)
    {
        new_entry->next = g_elem_create_plans[bucket];
        g_elem_create_plans[bucket] = new_entry;
    }
    else
    {
        /* Another thread filled the slot after our shared miss. */
        *out_kind = entry->kind;
        *out_bits = entry->bits;
        free( cls_copy );
        free( new_entry );
    }
    ReleaseSRWLockExclusive( &g_elem_create_lock );
}

BOOL uwp_test_elem_create_plan_eval( const WCHAR *cls, UINT64 *out )
{
    BOOL cached = FALSE;
    enum uwp_elem_kind kind;
    UINT32 bits;

    if (!cls || !out) return FALSE;
    uwp_elem_create_plan_get( cls, &kind, &bits, &cached );
    out[0] = (UINT64)kind;
    out[1] = (UINT64)bits;
    out[2] = cached ? 1 : 0;
    return TRUE;
}

void uwp_test_elem_create_plan_reset( void )
{
    struct uwp_elem_create_plan *entry, *next;
    unsigned int i;

    AcquireSRWLockExclusive( &g_elem_create_lock );
    for (i = 0; i < UWP_ELEM_CREATE_BUCKETS; i++)
    {
        for (entry = g_elem_create_plans[i]; entry; entry = next)
        {
            next = entry->next;
            free( entry->cls );
            free( entry );
        }
        g_elem_create_plans[i] = NULL;
    }
    xaml_dispatch_stats.elem_create_plan_hits = 0;
    xaml_dispatch_stats.elem_create_plan_misses = 0;
    ReleaseSRWLockExclusive( &g_elem_create_lock );
}

void uwp_test_xaml_name_cache_stats( UINT64 *out )
{
    if (!out) return;
    out[0] = xaml_dispatch_stats.classify_plan_hits;
    out[1] = xaml_dispatch_stats.classify_plan_misses;
    out[2] = xaml_dispatch_stats.elem_create_plan_hits;
    out[3] = xaml_dispatch_stats.elem_create_plan_misses;
}

void uwp_elem_clear_text( struct uwp_element *el )
{
    if (!el) return;
    if (el->text)
    {
        free( el->text );
        el->text = NULL;
    }
    el->text_len = 0;
    el->text_cap = 0;
}

void uwp_elem_set_text_n( struct uwp_element *el, const WCHAR *s, size_t n )
{
    size_t actual_n = 0;
    size_t need;
    WCHAR *buf;

    if (!el) return;
    if (!s || n == 0)
    {
        uwp_elem_clear_text( el );
        return;
    }
    while (actual_n < n && s[actual_n]) actual_n++;
    if (actual_n == 0)
    {
        uwp_elem_clear_text( el );
        return;
    }
    if (el->text && s >= el->text && s < el->text + el->text_cap)
    {
        if (s != el->text) memmove( el->text, s, actual_n * sizeof(WCHAR) );
        el->text[actual_n] = 0;
        el->text_len = (UINT32)actual_n;
        return;
    }
    need = actual_n + 1;
    if (need > el->text_cap)
    {
        size_t new_cap = el->text_cap ? el->text_cap : 32;
        while (new_cap < need) new_cap *= 2;
        buf = realloc( el->text, new_cap * sizeof(WCHAR) );
        if (!buf) return;
        el->text = buf;
        el->text_cap = (UINT32)new_cap;
    }
    memcpy( el->text, s, actual_n * sizeof(WCHAR) );
    el->text[actual_n] = 0;
    el->text_len = (UINT32)actual_n;
}

void uwp_elem_set_text( struct uwp_element *el, const WCHAR *s )
{
    if (!el) return;
    if (!s || !s[0])
    {
        uwp_elem_clear_text( el );
        return;
    }
    uwp_elem_set_text_n( el, s, wcslen( s ) );
}

void uwp_elem_append_text( struct uwp_element *el, const WCHAR *s )
{
    size_t cur_len, add_len, need;
    size_t alias_off = 0;
    BOOL is_alias = FALSE;

    if (!el || !s || !s[0]) return;
    cur_len = el->text ? wcslen( el->text ) : 0;
    add_len = wcslen( s );
    if (el->text && s >= el->text && s < el->text + el->text_cap)
    {
        is_alias = TRUE;
        alias_off = (size_t)(s - el->text);
    }
    need = cur_len + add_len + 1;
    if (need > el->text_cap)
    {
        size_t new_cap = el->text_cap ? el->text_cap : 32;
        WCHAR *buf;
        while (new_cap < need) new_cap *= 2;
        buf = realloc( el->text, new_cap * sizeof(WCHAR) );
        if (!buf) return;
        el->text = buf;
        el->text_cap = (UINT32)new_cap;
        if (is_alias) s = el->text + alias_off;
    }
    if (is_alias)
        memmove( el->text + cur_len, s, add_len * sizeof(WCHAR) );
    else
        memcpy( el->text + cur_len, s, add_len * sizeof(WCHAR) );
    el->text[cur_len + add_len] = 0;
    el->text_len = (UINT32)(cur_len + add_len);
}

void uwp_elem_set_cold_str( WCHAR **dst, const WCHAR *src, size_t max_chars )
{
    size_t len = 0;
    WCHAR *nbuf;

    if (!dst) return;
    if (!src || !src[0] || max_chars <= 1)
    {
        free( *dst );
        *dst = NULL;
        return;
    }
    while (len + 1 < max_chars && src[len]) len++;
    if (len == 0)
    {
        free( *dst );
        *dst = NULL;
        return;
    }
    if (*dst && uwp_wstr_prefix_equal( *dst, src, len ) && (*dst)[len] == 0)
        return;
    nbuf = malloc( (len + 1) * sizeof(WCHAR) );
    if (!nbuf) return;
    memcpy( nbuf, src, len * sizeof(WCHAR) );
    nbuf[len] = 0;
    free( *dst );
    *dst = nbuf;
}

struct uwp_event_bag *uwp_elem_ensure_events( struct uwp_element *el )
{
    struct uwp_event_bag *bag, *prev;
    if (!el) return NULL;
    if (el->events) return el->events;
    bag = calloc( 1, sizeof(*bag) );
    if (!bag) return NULL;
    prev = InterlockedCompareExchangePointer( (void **)&el->events, bag, NULL );
    if (prev)
    {
        free( bag );
        return prev;
    }
    return bag;
}

struct uwp_media_ext *uwp_elem_ensure_media( struct uwp_element *el )
{
    struct uwp_media_ext *m, *prev;
    if (!el) return NULL;
    if (el->media) return el->media;
    m = calloc( 1, sizeof(*m) );
    if (!m) return NULL;
    m->media_stretch = 2; /* Uniform */
    InitializeSRWLock( &m->video_lock );
    prev = InterlockedCompareExchangePointer( (void **)&el->media, m, NULL );
    if (prev)
    {
        free( m );
        return prev;
    }
    return m;
}

struct uwp_dialog_ext *uwp_elem_ensure_dialog( struct uwp_element *el )
{
    struct uwp_dialog_ext *d, *prev;
    if (!el) return NULL;
    if (el->dialog) return el->dialog;
    d = calloc( 1, sizeof(*d) );
    if (!d) return NULL;
    prev = InterlockedCompareExchangePointer( (void **)&el->dialog, d, NULL );
    if (prev)
    {
        free( d );
        return prev;
    }
    return d;
}

struct uwp_nav_ext *uwp_elem_ensure_nav( struct uwp_element *el )
{
    struct uwp_nav_ext *n, *prev;
    if (!el) return NULL;
    if (el->nav) return el->nav;
    n = calloc( 1, sizeof(*n) );
    if (!n) return NULL;
    n->selected_index = -1;
    n->tab_hovered_idx = -1;
    n->nav_stack_enabled = TRUE;
    n->nav_open_pane_length = 280.0;
    n->nav_compact_pane_length = 68.0;
    n->nav_compact_threshold = 641.0;
    n->nav_expanded_threshold = 1008.0;
    n->nav_is_settings_visible = TRUE;
    n->nav_is_pane_toggle_visible = TRUE;
    prev = InterlockedCompareExchangePointer( (void **)&el->nav, n, NULL );
    if (prev)
    {
        free( n );
        return prev;
    }
    return n;
}

struct uwp_style_anim_ext *uwp_elem_ensure_style_anim( struct uwp_element *el )
{
    struct uwp_style_anim_ext *sa, *prev;
    if (!el) return NULL;
    if (el->style_anim) return el->style_anim;
    sa = calloc( 1, sizeof(*sa) );
    if (!sa) return NULL;
    sa->brush_opacity = 1.0;
    sa->tile_align_x = 1; /* Center */
    sa->tile_align_y = 1; /* Center */
    sa->grad_end_x = 1.0f;
    sa->grad_end_y = 1.0f;
    sa->grad_mapping_mode = 1; /* RelativeToBoundingBox */
    sa->grad_color_interp = 1; /* SRgbLinearInterpolation */
    prev = InterlockedCompareExchangePointer( (void **)&el->style_anim, sa, NULL );
    if (prev)
    {
        free( sa );
        return prev;
    }
    return sa;
}

void uwp_fire_event_registry( struct xaml_event_registry *reg, IInspectable *sender,
                              IInspectable *args, const char *tag )
{
    void **handlers = NULL;
    unsigned int i, count;

    if (!reg || reg->count == 0) return;
    count = xaml_event_registry_snapshot_alloc( reg, &handlers );
    for (i = 0; i < count; i++)
    {
        struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[i];
        __TRY
        {
            h->lpVtbl->Invoke( h, sender, args );
        }
        __EXCEPT_ALL
        {
            WARN( "%s: handler[%u] threw exception 0x%08lx\n",
                  tag ? tag : "event", i, (unsigned long)GetExceptionCode() );
        }
        __ENDTRY;
        IUnknown_Release( (IUnknown *)h );
    }
    free( handlers );
}

struct uwp_ptr_slot
{
    void *key;
    struct uwp_element *el;
};

struct uwp_neg_slot
{
    void *ptr;
    const void *vtbl;
    UINT32 gen;
};

#define UWP_NEG_CACHE_SIZE 512
#define UWP_PTR_TOMBSTONE ((void *)(ULONG_PTR)1)

static struct uwp_ptr_slot *g_elem_ptr_map = NULL;
static UINT32 g_elem_ptr_cap = 0;
static UINT32 g_elem_ptr_cnt = 0;
static UINT32 g_elem_ptr_tombstones = 0;
static ULONG_PTR g_elem_min_addr = 0;
static ULONG_PTR g_elem_max_addr = 0;
static struct uwp_neg_slot g_neg_ptr_cache[UWP_NEG_CACHE_SIZE];
static UINT32 g_neg_cache_gen = 1;

static struct uwp_element *uwp_elem_from_vtbl_fast( void *ptr );

static inline UINT32 uwp_hash_ptr( const void *p )
{
    ULONG_PTR v = (ULONG_PTR)p;
    v = (v >> 3) ^ (v >> 17);
    return (UINT32)(v * 2654435761u);
}

static void uwp_ptr_map_rehash_locked( UINT32 new_cap )
{
    struct uwp_ptr_slot *nt = calloc( new_cap, sizeof(*nt) );
    UINT32 mask = new_cap - 1, i;
    if (!nt) return;
    if (g_elem_ptr_map)
    {
        for (i = 0; i < g_elem_ptr_cap; i++)
        {
            if (g_elem_ptr_map[i].key && g_elem_ptr_map[i].key != UWP_PTR_TOMBSTONE)
            {
                UINT32 idx = uwp_hash_ptr( g_elem_ptr_map[i].key ) & mask;
                while (nt[idx].key) idx = (idx + 1) & mask;
                nt[idx] = g_elem_ptr_map[i];
            }
        }
        free( g_elem_ptr_map );
    }
    g_elem_ptr_map = nt;
    g_elem_ptr_cap = new_cap;
    g_elem_ptr_tombstones = 0;
}

static void uwp_ptr_map_grow_locked( void )
{
    UINT32 new_cap = g_elem_ptr_cap ? g_elem_ptr_cap * 2 : 2048;
    uwp_ptr_map_rehash_locked( new_cap );
}

static void uwp_ptr_map_insert_locked( void *key, struct uwp_element *el )
{
    UINT32 mask, idx, first_tomb = ~0u;
    if (!key || key == UWP_PTR_TOMBSTONE || !el) return;
    if (!g_elem_ptr_map || (g_elem_ptr_cnt + g_elem_ptr_tombstones + 1) * 100 >= g_elem_ptr_cap * 65)
    {
        if (g_elem_ptr_map && g_elem_ptr_tombstones > g_elem_ptr_cap / 4 &&
            (g_elem_ptr_cnt + 1) * 100 < g_elem_ptr_cap * 50)
            uwp_ptr_map_rehash_locked( g_elem_ptr_cap );
        else
            uwp_ptr_map_grow_locked();
    }
    if (!g_elem_ptr_map) return;
    mask = g_elem_ptr_cap - 1;
    idx = uwp_hash_ptr( key ) & mask;
    for (;;)
    {
        if (!g_elem_ptr_map[idx].key)
        {
            UINT32 dst = (first_tomb != ~0u) ? first_tomb : idx;
            if (first_tomb != ~0u && g_elem_ptr_tombstones > 0) g_elem_ptr_tombstones--;
            g_elem_ptr_map[dst].key = key;
            g_elem_ptr_map[dst].el = el;
            g_elem_ptr_cnt++;
            return;
        }
        if (g_elem_ptr_map[idx].key == UWP_PTR_TOMBSTONE)
        {
            if (first_tomb == ~0u) first_tomb = idx;
        }
        else if (g_elem_ptr_map[idx].key == key)
        {
            g_elem_ptr_map[idx].el = el;
            return;
        }
        idx = (idx + 1) & mask;
    }
}

static void uwp_ptr_map_remove_el_locked( struct uwp_element *el )
{
    UINT32 i;
    if (!g_elem_ptr_map || !el) return;
    for (i = 0; i < g_elem_ptr_cap; i++)
    {
        if (g_elem_ptr_map[i].key && g_elem_ptr_map[i].key != UWP_PTR_TOMBSTONE &&
            g_elem_ptr_map[i].el == el)
        {
            g_elem_ptr_map[i].key = UWP_PTR_TOMBSTONE;
            g_elem_ptr_map[i].el = NULL;
            if (g_elem_ptr_cnt > 0) g_elem_ptr_cnt--;
            g_elem_ptr_tombstones++;
        }
    }
    if (g_elem_ptr_cap && g_elem_ptr_tombstones > g_elem_ptr_cap / 4)
        uwp_ptr_map_rehash_locked( g_elem_ptr_cap );
}

static struct uwp_element *uwp_ptr_map_lookup_locked( const void *ptr )
{
    UINT32 mask, idx;
    if (!g_elem_ptr_map || !g_elem_ptr_cap) return NULL;
    mask = g_elem_ptr_cap - 1;
    idx = uwp_hash_ptr( ptr ) & mask;
    for (;;)
    {
        void *k = g_elem_ptr_map[idx].key;
        if (!k) return NULL;
        if (k == ptr)
        {
            struct uwp_element *el = g_elem_ptr_map[idx].el;
            if (el && el->magic == UWP_ELEM_MAGIC &&
                ((void *)ptr == (void *)el->outer ||
                 (void *)ptr == (void *)el->provider_inst ||
                 ((const char *)ptr >= (const char *)el && (const char *)ptr < (const char *)(el + 1))))
                return el;
            return NULL;
        }
        idx = (idx + 1) & mask;
    }
}

void uwp_elem_register_alias( struct uwp_element *el, void *alias_ptr )
{
    if (!el || !alias_ptr) return;
    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    uwp_ptr_map_insert_locked( alias_ptr, el );
    if (++g_neg_cache_gen == 0) g_neg_cache_gen = 1;
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
}

static void register_uwp_elem( struct uwp_element *el )
{
    ULONG_PTR lo = (ULONG_PTR)el;
    ULONG_PTR hi = (ULONG_PTR)(el + 1);
    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    el->next_reg = g_all_uwp_elems_head;
    g_all_uwp_elems_head = el;
    g_all_uwp_elem_cnt++;
    if (!g_elem_min_addr || lo < g_elem_min_addr) g_elem_min_addr = lo;
    if (hi > g_elem_max_addr) g_elem_max_addr = hi;
    uwp_ptr_map_insert_locked( el, el );
    if (el->outer) uwp_ptr_map_insert_locked( el->outer, el );
    if (el->provider_inst) uwp_ptr_map_insert_locked( el->provider_inst, el );
    if (++g_neg_cache_gen == 0) g_neg_cache_gen = 1;
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
}

static const GUID IID_UWP_ELEM_SELF =
    { 0x7a1b2c3d, 0x4e5f, 0x4678, { 0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x79 } };

static struct uwp_element *uwp_elem_lookup_direct( void *ptr )
{
    struct uwp_element *el;
    if (!ptr || (ULONG_PTR)ptr < 0x10000) return NULL;
    el = uwp_elem_from_vtbl_fast( ptr );
    if (el) return el;
    AcquireSRWLockShared( &g_all_uwp_elems_lock );
    el = uwp_ptr_map_lookup_locked( ptr );
    ReleaseSRWLockShared( &g_all_uwp_elems_lock );
    return el;
}

struct uwp_element *uwp_elem_lookup_no_deref( const void *ptr )
{
    struct uwp_element *el;
    if (!ptr || (ULONG_PTR)ptr < 0x10000) return NULL;
    AcquireSRWLockShared( &g_all_uwp_elems_lock );
    el = uwp_ptr_map_lookup_locked( ptr );
    if (!el && (ULONG_PTR)ptr >= g_elem_min_addr && (ULONG_PTR)ptr < g_elem_max_addr)
    {
        struct uwp_element *cur;
        for (cur = g_all_uwp_elems_head; cur; cur = cur->next_reg)
        {
            if ((const char *)ptr >= (const char *)cur && (const char *)ptr < (const char *)(cur + 1))
            {
                el = cur;
                break;
            }
        }
    }
    ReleaseSRWLockShared( &g_all_uwp_elems_lock );
    return el;
}

static void uwp_neg_cache_store( void *ptr, const void *vtbl )
{
    UINT32 slot = uwp_hash_ptr( ptr ) & (UWP_NEG_CACHE_SIZE - 1);
    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    g_neg_ptr_cache[slot].ptr = ptr;
    g_neg_ptr_cache[slot].vtbl = vtbl;
    g_neg_ptr_cache[slot].gen = g_neg_cache_gen;
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );
}

static __thread struct
{
    struct uwp_element *prov_first;
    struct uwp_element *prov_uc;
    int prov_depth;
} g_tls_elem_create;

void uwp_tls_provider_push( struct uwp_tls_prov_state *saved )
{
    saved->first = g_tls_elem_create.prov_first;
    saved->uc = g_tls_elem_create.prov_uc;
    g_tls_elem_create.prov_first = NULL;
    g_tls_elem_create.prov_uc = NULL;
    g_tls_elem_create.prov_depth++;
}

struct uwp_element *uwp_tls_provider_pop( const struct uwp_tls_prov_state *saved, struct uwp_element *direct_el )
{
    struct uwp_element *res = direct_el;
    if (!res)
        res = g_tls_elem_create.prov_uc ? g_tls_elem_create.prov_uc : g_tls_elem_create.prov_first;
    if (g_tls_elem_create.prov_depth > 0) g_tls_elem_create.prov_depth--;
    g_tls_elem_create.prov_first = saved->first;
    g_tls_elem_create.prov_uc = saved->uc;
    return res;
}

/* Table-only resolution: vtbl->offset map + ptr map + negative cache.
 * NEVER issues QueryInterface.  QI entry points (uwp_sub_QueryInterface et
 * al) MUST use this, not uwp_elem_from_any(): from_any's fallback probes
 * call back through our own QueryInterface, so an unregistered sub-face
 * recursed sub_QI <-> from_any to stack overflow (WhatsApp MainWindow XBF
 * Connect on the Viewbox IViewbox face, whose vtbl had missed the map). */
static const void *uwp_safe_vtbl( void *ptr )
{
    const void *vtbl = NULL;
    if (!ptr || (ULONG_PTR)ptr < 0x10000) return NULL;
    __TRY
    {
        vtbl = *(const void **)ptr;
    }
    __EXCEPT_ALL
    {
        vtbl = NULL;
    }
    __ENDTRY;
    return vtbl;
}

static struct uwp_element *uwp_elem_from_tables( void *ptr )
{
    struct uwp_element *el;
    const void *vtbl;

    if (!ptr || (ULONG_PTR)ptr < 0x10000) return NULL;

    /* Tier 1: zero-lock O(1) vtable->offset lookup for embedded COM sub-interfaces */
    el = uwp_elem_from_vtbl_fast( ptr );
    if (el) return el;

    /* Tier 2: shared-lock O(1) hash lookup for outer, provider_inst & base pointer */
    AcquireSRWLockShared( &g_all_uwp_elems_lock );
    el = uwp_ptr_map_lookup_locked( ptr );
    if (el)
    {
        ReleaseSRWLockShared( &g_all_uwp_elems_lock );
        return el;
    }
    vtbl = uwp_safe_vtbl( ptr );
    {
        UINT32 slot = uwp_hash_ptr( ptr ) & (UWP_NEG_CACHE_SIZE - 1);
        if (g_neg_ptr_cache[slot].ptr == ptr &&
            g_neg_ptr_cache[slot].vtbl == vtbl &&
            g_neg_ptr_cache[slot].gen == g_neg_cache_gen)
        {
            ReleaseSRWLockShared( &g_all_uwp_elems_lock );
            return NULL;
        }
    }
    ReleaseSRWLockShared( &g_all_uwp_elems_lock );
    return NULL;
}

static HRESULT uwp_safe_qi( void *ptr, REFIID iid, void **out )
{
    HRESULT hr = E_FAIL;
    if (!ptr || !out) return E_POINTER;
    *out = NULL;
    __TRY
    {
        hr = IUnknown_QueryInterface( (IUnknown *)ptr, iid, out );
    }
    __EXCEPT_ALL
    {
        hr = E_FAIL;
        *out = NULL;
    }
    __ENDTRY;
    return hr;
}

static void uwp_safe_release( void *obj )
{
    if (!obj) return;
    __TRY
    {
        IUnknown_Release( (IUnknown *)obj );
    }
    __EXCEPT_ALL
    {
        WARN( "uwp_safe_release: %p faulted 0x%08lx\n", obj, (unsigned long)GetExceptionCode() );
    }
    __ENDTRY;
}

struct uwp_element *uwp_elem_from_any( void *ptr )
{
    struct uwp_element *el;
    const void *vtbl;
    void *self_iface = NULL;
    void *inner = NULL;
    BOOL is_com = FALSE;
    if (!ptr || (ULONG_PTR)ptr < 0x10000) return NULL;

    vtbl = uwp_safe_vtbl( ptr );
    el = uwp_elem_from_tables( ptr );
    if (el) return el;

    /* Resolve by COM IUnknown identity first: any interface pointer of the
     * same object normalizes to the canonical identity registered for the
     * element, outer or provider_inst.  SEH-guarded so a non-COM pointer
     * cannot crash the probe. */
    {
        void *iunk = NULL;
        if (SUCCEEDED(uwp_safe_qi( ptr, &IID_IUnknown, &iunk )) && iunk)
        {
            is_com = TRUE;
            el = uwp_elem_lookup_direct( iunk );
            uwp_safe_release( iunk );
            if (el) return el;
        }
    }

    /* .NET Native hands us __ComObject RCWs that answer QI from their own
     * projection table (only IUnknown): unwrap get_Inner (slot 6) /
     * get_InnerIUnknown (slot 7) to reach our CCW face, then resolve that.
     * Only when the SELF identity QI failed (i.e. ptr is a foreign RCW). */
    if (SUCCEEDED(uwp_safe_qi( ptr, &IID_UWP_ELEM_SELF, &self_iface )) && self_iface)
    {
        el = uwp_elem_lookup_direct( self_iface );
        uwp_safe_release( self_iface );
        if (el) return el;
    }
    if (ptr != uwp_get_app_outer())
    {
        void *pv_iface = NULL;
        void *ui_iface = NULL;
        void *cand = NULL;
        HSTRING hcls = NULL;
        HRESULT cls_hr;
        /* Boxed primitive PropertyValues and ResourceDictionaries are never UIElements; do not probe vtbl[6]/[7] on them */
        if ((SUCCEEDED(uwp_safe_qi( ptr, &IID_IPropertyValue_g, &pv_iface )) && pv_iface) ||
            (SUCCEEDED(uwp_safe_qi( ptr, &IID_IResourceDictionary_UWP, &pv_iface )) && pv_iface) ||
            (SUCCEEDED(uwp_safe_qi( ptr, &IID_IResourceDictionary_WinUI, &pv_iface )) && pv_iface))
        {
            uwp_safe_release( pv_iface );
            uwp_neg_cache_store( ptr, vtbl );
            return NULL;
        }
        /* If ptr answers IUIElement, resolve directly via IID_UWP_ELEM_SELF or table without probing vtbl[6] */
        if (SUCCEEDED(uwp_safe_qi( ptr, &IID_IUIElement_UWP, &ui_iface )) && ui_iface)
        {
            el = uwp_elem_lookup_direct( ui_iface );
            if (!el && SUCCEEDED(uwp_safe_qi( ui_iface, &IID_UWP_ELEM_SELF, &self_iface )) && self_iface)
            {
                el = uwp_elem_lookup_direct( self_iface );
                uwp_safe_release( self_iface );
            }
            uwp_safe_release( ui_iface );
            if (el) return el;
        }
        /* Only probe MCG __ComObject get_Inner (vtbl[6]/[7]) if GetRuntimeClassName is not implemented */
        cls_hr = E_FAIL;
        __TRY
        {
            cls_hr = IInspectable_GetRuntimeClassName( (IInspectable *)ptr, &hcls );
        }
        __EXCEPT_ALL
        {
            cls_hr = E_FAIL;
        }
        __ENDTRY;
        if (SUCCEEDED(cls_hr))
        {
            if (hcls) WindowsDeleteString( hcls );
        }
        else if (is_com)
        {
            __TRY
            {
                const struct abi_delegating_inner *di = (const struct abi_delegating_inner *)ptr;
                if (di->lpVtbl->get_Inner && SUCCEEDED(di->lpVtbl->get_Inner( ptr, &cand )) && cand)
                    inner = cand;
                else if (di->lpVtbl->get_InnerIU && SUCCEEDED(di->lpVtbl->get_InnerIU( ptr, &cand )) && cand)
                    inner = cand;
                else inner = NULL;
            }
            __EXCEPT_ALL
            {
                inner = NULL;
            }
            __ENDTRY;
            if (inner)
            {
                /* Validate: trust inner only when it answers our identity IID
                 * (slot 6 on native objects is an arbitrary property getter). */
                void *id = NULL;
                if (FAILED(uwp_safe_qi( inner, &IID_UWP_ELEM_SELF, &id )) || !id)
                {
                    uwp_safe_release( inner );
                }
                else
                {
                    el = uwp_elem_lookup_direct( id );
                    uwp_safe_release( id );
                    if (!el) el = uwp_elem_lookup_direct( inner );
                    uwp_safe_release( inner );
                    if (el) return el;
                }
            }
        }
    }
    /* Fallback: Try QI for IID_IDependencyObject_UWP to unwrap MCG RCW/CCW */
    {
        void *do_iface = NULL;
        if (SUCCEEDED(uwp_safe_qi( ptr, &IID_IDependencyObject_UWP, &do_iface )) && do_iface)
        {
            int k;
            el = uwp_elem_lookup_direct( do_iface );
            /* RCW may return its own projected face; probe all our faces on it */
            for (k = 0; !el && k < 5; k++)
            {
                void *cand = NULL;
                static const GUID *iids[5] = { &IID_UWP_ELEM_SELF, &IID_IUIElement_UWP,
                    &IID_IFrameworkElement_UWP, &IID_IControl_UWP, &IID_IColumnDefinition_UWP };
                if (SUCCEEDED(uwp_safe_qi( do_iface, iids[k], &cand )) && cand)
                {
                    el = uwp_elem_lookup_direct( cand );
                    uwp_safe_release( cand );
                }
            }
            uwp_safe_release( do_iface );
            if (el) return el;
            TRACE( "uwp_elem_from_any: MISS ptr=%p do_iface=%p cnt=%d\n", ptr, do_iface, g_all_uwp_elem_cnt );
        }
    }
    uwp_neg_cache_store( ptr, vtbl );
    return NULL;
}

static HWND *g_island_hwnds = NULL;
static int g_island_hwnd_cnt = 0;
static int g_island_hwnd_cap = 0;
static SRWLOCK g_island_hwnds_lock = SRWLOCK_INIT;

void uwp_island_hwnd_add( HWND hwnd )
{
    int i;

    if (!hwnd) return;
    AcquireSRWLockExclusive( &g_island_hwnds_lock );
    for (i = 0; i < g_island_hwnd_cnt; i++)
    {
        if (g_island_hwnds[i] == hwnd)
        {
            ReleaseSRWLockExclusive( &g_island_hwnds_lock );
            return;
        }
    }
    if (g_island_hwnd_cnt >= g_island_hwnd_cap)
    {
        int ncap = g_island_hwnd_cap ? g_island_hwnd_cap * 2 : 8;
        HWND *ni = realloc( g_island_hwnds, (size_t)ncap * sizeof(*ni) );
        if (!ni)
        {
            ReleaseSRWLockExclusive( &g_island_hwnds_lock );
            WARN( "uwp_island_hwnd_add: allocation failed for %p\n", hwnd );
            return;
        }
        g_island_hwnds = ni;
        g_island_hwnd_cap = ncap;
    }
    g_island_hwnds[g_island_hwnd_cnt++] = hwnd;
    ReleaseSRWLockExclusive( &g_island_hwnds_lock );
}

void uwp_island_hwnd_remove( HWND hwnd )
{
    int i;

    if (!hwnd) return;
    AcquireSRWLockExclusive( &g_island_hwnds_lock );
    for (i = 0; i < g_island_hwnd_cnt; i++)
    {
        if (g_island_hwnds[i] == hwnd)
        {
            if (i + 1 < g_island_hwnd_cnt)
                memmove( &g_island_hwnds[i], &g_island_hwnds[i + 1],
                         (size_t)(g_island_hwnd_cnt - i - 1) * sizeof(*g_island_hwnds) );
            g_island_hwnd_cnt--;
            break;
        }
    }
    ReleaseSRWLockExclusive( &g_island_hwnds_lock );
}

HWND uwp_island_first_hwnd( void )
{
    HWND hwnd = NULL;

    AcquireSRWLockShared( &g_island_hwnds_lock );
    if (g_island_hwnd_cnt > 0) hwnd = g_island_hwnds[0];
    ReleaseSRWLockShared( &g_island_hwnds_lock );
    return hwnd;
}

int uwp_island_hwnd_snapshot( HWND **out )
{
    HWND *copy = NULL;
    int n = 0;

    if (!out) return 0;
    *out = NULL;
    AcquireSRWLockShared( &g_island_hwnds_lock );
    n = g_island_hwnd_cnt;
    if (n > 0)
    {
        copy = malloc( (size_t)n * sizeof(*copy) );
        if (copy)
            memcpy( copy, g_island_hwnds, (size_t)n * sizeof(*copy) );
        else
            n = 0;
    }
    ReleaseSRWLockShared( &g_island_hwnds_lock );
    *out = copy;
    return n;
}

void uwp_invalidate_paint_only( void )
{
    HWND *list = NULL;
    int cnt;

    g_paint_dirty = TRUE;
    cnt = uwp_island_hwnd_snapshot( &list );
    if (cnt > 0)
    {
        int i;
        for (i = 0; i < cnt; i++)
        {
            if (list[i] && IsWindow( list[i] ) && IsWindowVisible( list[i] ))
                InvalidateRect( list[i], NULL, FALSE );
        }
        free( list );
        return;
    }
    free( list );
    {
        HWND top = xaml_find_core_window();
        xaml_mark_window_dirty();
        if (top)
        {
            HWND root = GetAncestor( top, GA_ROOT );
            if (root && root != top) InvalidateRect( root, NULL, FALSE );
            InvalidateRect( top, NULL, FALSE );
        }
    }
}

void uwp_invalidate_window( void )
{
    g_layout_dirty = TRUE;
    if (++g_layout_gen == 0) g_layout_gen = 1;
    uwp_invalidate_paint_only();
}

static ULONG WINAPI uwp_nondelegating_AddRef( IInspectable *iface );
static ULONG WINAPI uwp_nondelegating_Release( IInspectable *iface );

struct uwp_weak_ref
{
    IWeakReference IWeakReference_iface;
    LONG ref;
    struct uwp_weak_ctrl *ctrl;
};

static void uwp_weak_ctrl_release( struct uwp_weak_ctrl *ctrl )
{
    if (ctrl && !InterlockedDecrement( &ctrl->ref ))
        free( ctrl );
}

static HRESULT WINAPI uwp_wr_QI( IWeakReference *iface, REFIID iid, void **out )
{
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) ||
        IsEqualGUID( iid, &IID_IWeakReference_local ))
    {
        *out = iface;
        InterlockedIncrement( &((struct uwp_weak_ref *)iface)->ref );
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI uwp_wr_AddRef( IWeakReference *iface )
{
    return InterlockedIncrement( &((struct uwp_weak_ref *)iface)->ref );
}
static ULONG WINAPI uwp_wr_Release( IWeakReference *iface )
{
    struct uwp_weak_ref *wr = (struct uwp_weak_ref *)iface;
    ULONG r = InterlockedDecrement( &wr->ref );
    if (!r)
    {
        uwp_weak_ctrl_release( wr->ctrl );
        free( wr );
    }
    return r;
}
static HRESULT WINAPI uwp_wr_Resolve( IWeakReference *iface, REFIID iid, IInspectable **out )
{
    struct uwp_weak_ref *wr = (struct uwp_weak_ref *)iface;
    struct uwp_element *el = NULL;
    IInspectable *outer = NULL;
    HRESULT hr = S_OK;
    if (!out) return E_POINTER;
    *out = NULL;
    if (!wr->ctrl) return S_OK;

    AcquireSRWLockShared( &g_all_uwp_elems_lock );
    el = wr->ctrl->elem;
    if (el && el->magic == UWP_ELEM_MAGIC)
    {
        LONG cur = el->ref;
        while (cur > 0)
        {
            if (InterlockedCompareExchange( &el->ref, cur + 1, cur ) == cur)
                break;
            cur = el->ref;
        }
        if (cur <= 0) el = NULL;
        else outer = el->outer;
    }
    else el = NULL;
    ReleaseSRWLockShared( &g_all_uwp_elems_lock );

    if (!el) return S_OK;
    if (outer)
    {
        __TRY
        {
            hr = IInspectable_QueryInterface( outer, iid, (void **)out );
        }
        __EXCEPT_ALL
        {
            WARN( "uwp_wr_Resolve: outer=%p faulted 0x%08lx\n", outer, (unsigned long)GetExceptionCode() );
            hr = S_OK;
            *out = NULL;
        }
        __ENDTRY;
    }
    else
    {
        hr = IInspectable_QueryInterface( &el->IInspectable_iface, iid, (void **)out );
    }
    uwp_nondelegating_Release( &el->nondelegating_iface );
    return hr;
}
static const struct IWeakReferenceVtbl uwp_weak_ref_vtbl =
{
    uwp_wr_QI,
    uwp_wr_AddRef,
    uwp_wr_Release,
    uwp_wr_Resolve,
};

static HRESULT WINAPI uwp_wrs_QI( IWeakReferenceSource *iface, REFIID iid, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IWeakReferenceSource_iface );
    return uwp_nondelegating_QueryInterface( &impl->nondelegating_iface, iid, out );
}
static ULONG WINAPI uwp_wrs_AddRef( IWeakReferenceSource *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IWeakReferenceSource_iface );
    return uwp_nondelegating_AddRef( &impl->nondelegating_iface );
}
static ULONG WINAPI uwp_wrs_Release( IWeakReferenceSource *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IWeakReferenceSource_iface );
    return uwp_nondelegating_Release( &impl->nondelegating_iface );
}
static HRESULT WINAPI uwp_wrs_GetWeakReference( IWeakReferenceSource *iface, IWeakReference **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IWeakReferenceSource_iface );
    struct uwp_weak_ctrl *ctrl;
    struct uwp_weak_ref *wr;
    if (!out) return E_POINTER;
    *out = NULL;
    ctrl = impl->weak_ctrl;
    if (!ctrl)
    {
        struct uwp_weak_ctrl *nc = calloc( 1, sizeof(*nc) );
        struct uwp_weak_ctrl *prev;
        if (!nc) return E_OUTOFMEMORY;
        nc->ref = 1;
        nc->elem = impl;
        prev = InterlockedCompareExchangePointer( (void **)&impl->weak_ctrl, nc, NULL );
        if (prev)
        {
            free( nc );
            ctrl = prev;
        }
        else ctrl = nc;
    }
    wr = calloc( 1, sizeof(*wr) );
    if (!wr) return E_OUTOFMEMORY;
    wr->IWeakReference_iface.lpVtbl = &uwp_weak_ref_vtbl;
    wr->ref = 1;
    wr->ctrl = ctrl;
    InterlockedIncrement( &ctrl->ref );
    *out = &wr->IWeakReference_iface;
    return S_OK;
}
static const struct IWeakReferenceSourceVtbl uwp_wrs_vtbl =
{
    uwp_wrs_QI,
    uwp_wrs_AddRef,
    uwp_wrs_Release,
    uwp_wrs_GetWeakReference,
};

HRESULT WINAPI uwp_sub_QueryInterface( IInspectable *iface, REFIID iid, void **out )
{
    struct uwp_element *impl = uwp_elem_from_tables( iface );
    if (!impl) return E_NOINTERFACE;
    /* Private identity IID: answer locally so app-side RCW QIs can be
     * resolved back to our element (delegation to outer loses this). */
    if (IsEqualGUID( iid, &IID_UWP_ELEM_SELF ))
    {
        if (!out) return E_POINTER;
        *out = &impl->nondelegating_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_IWeakReferenceSource_local ))
    {
        if (!out) return E_POINTER;
        *out = &impl->IWeakReferenceSource_iface;
        InterlockedIncrement( &impl->ref );
        return S_OK;
    }
    /* Collection sub-faces (IVector/IVectorView/IIterable/IObservableVector)
     * must answer IUnknown/IInspectable with the same face pointer: RCW/COM
     * wrappers take that identity pointer and call the collection methods
     * through its vtable, so returning the shared nondelegating face made
     * Pivot.Items IVector -> GetAt land on the noop table and return null. */
    if ((IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable )) &&
        !(impl->outer && *(void **)impl->outer) &&
        (iface == &impl->IVector_iface || iface == &impl->IVectorView_iface ||
         iface == &impl->IIterable_iface || iface == &impl->IObservableVector_iface))
    {
        if (!out) return E_POINTER;
        *out = iface;
        InterlockedIncrement( &impl->ref );
        xaml_dispatch_stats.xaml_qi_calls++;
        xaml_dispatch_stats.xaml_qi_inline_hits++;
        return S_OK;
    }
    /* ItemsRepeater wrappers aggregate a native WinUI repeater outer object.
     * Keep IItemsRepeater on the engine face so put_ItemsSource reaches the
     * engine materializer once; delegating it to the native outer makes the
     * native repeater realize a second set of items into the same Panel. */
    if (uwp_is_items_repeater( impl ))
    {
        static const GUID IID_IItemsRepeater_WinUI_local =
            { 0x9dabac84, 0xfe81, 0x53d1, { 0xa0, 0x41, 0x7a, 0x3b, 0xef, 0xea, 0x50, 0x5f } };
        if (IsEqualGUID( iid, &IID_IItemsRepeater_UWP ) ||
            IsEqualGUID( iid, &IID_IItemsRepeaterSizingTarget_UWP ) ||
            IsEqualGUID( iid, &IID_IItemsRepeater_WinUI_local ))
            return uwp_nondelegating_QueryInterface( &impl->nondelegating_iface, iid, out );
    }
    {
        static __thread struct uwp_element *s_qi_outer_elem = NULL;
        if (impl->outer && *(void **)impl->outer && s_qi_outer_elem != impl)
        {
            HRESULT hr = E_NOINTERFACE;
            BOOL faulted = FALSE;
            struct uwp_element *prev = s_qi_outer_elem;
            s_qi_outer_elem = impl;
            __TRY
            {
                hr = IInspectable_QueryInterface( impl->outer, iid, out );
            }
            __EXCEPT_ALL
            {
                faulted = TRUE;
            }
            __ENDTRY;
            s_qi_outer_elem = prev;
            if (!faulted) return hr;
            WARN( "uwp_sub_QI: outer=%p FAULTED on %s (%s), falling back to inner\n",
                 impl->outer, debugstr_w(impl->class_name), debugstr_w(impl->name) );
            impl->outer = NULL;
            impl->delegating = FALSE;
        }
    }
    return uwp_nondelegating_QueryInterface( &impl->nondelegating_iface, iid, out );
}

ULONG WINAPI uwp_sub_AddRef( IInspectable *iface )
{
    static __thread struct uwp_element *s_addref_elem = NULL;
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return 1;
    if (impl->delegating && impl->outer && *(void **)impl->outer && s_addref_elem != impl)
    {
        struct uwp_element *prev = s_addref_elem;
        ULONG r;
        s_addref_elem = impl;
        r = IInspectable_AddRef( impl->outer );
        s_addref_elem = prev;
        return r;
    }
    return uwp_nondelegating_AddRef( &impl->nondelegating_iface );
}

ULONG WINAPI uwp_sub_Release( IInspectable *iface )
{
    static __thread struct uwp_element *s_rel_elem = NULL;
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return 1;
    if (impl->delegating && impl->outer && *(void **)impl->outer && s_rel_elem != impl)
    {
        struct uwp_element *prev = s_rel_elem;
        ULONG r;
        s_rel_elem = impl;
        r = IInspectable_Release( impl->outer );
        s_rel_elem = prev;
        return r;
    }
    return uwp_nondelegating_Release( &impl->nondelegating_iface );
}

HRESULT WINAPI uwp_sub_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    /* w125: return the element's REAL served-face list.  .NET Native interop
     * caches RCW projected casts from IInspectable::GetIids; the old empty-list
     * stub made every real projected cast fail E_NOINTERFACE without a single
     * QI reaching our map (media-player CFrameImpl content-host failfast,
     * deterministic, rip family 0x608918353b74).  uwp_elem_from_tables ONLY:
     * uwp_sub_GetIids also serves non-element faces (brushes/statics/ease)
     * where uwp_elem_from_any's vtbl[6]/[7] get_Inner probes would call
     * unrelated getters with wrong arguments. */
    struct uwp_element *impl = uwp_elem_from_tables( iface );
    if (impl) return uwp_element_get_iids_impl( impl, count, iids );
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT uwp_create_runtime_class_hstring( const WCHAR *cls, HSTRING *name )
{
    if (xaml_get_app_caps()->winui3 && cls && uwp_wstr_prefix_equal( cls, L"Windows.UI.Xaml.", 16 ))
    {
        WCHAR buf[160];
        lstrcpynW( buf, L"Microsoft.UI.Xaml.", ARRAY_SIZE(buf) );
        lstrcpynW( buf + 18, cls + 16, ARRAY_SIZE(buf) - 18 );
        return WindowsCreateString( buf, wcslen( buf ), name );
    }
    return WindowsCreateString( cls, wcslen( cls ), name );
}

static HRESULT WINAPI uwp_nondelegating_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, nondelegating_iface );
    const WCHAR *cls = (impl && impl->class_name[0]) ? impl->class_name : L"Windows.UI.Xaml.FrameworkElement";
    return uwp_create_runtime_class_hstring( cls, name );
}

HRESULT WINAPI uwp_sub_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    static __thread struct uwp_element *s_rcn_elem = NULL;
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *cls;
    if (impl && impl->outer && iface != &impl->nondelegating_iface && s_rcn_elem != impl)
    {
        struct uwp_element *prev = s_rcn_elem;
        HRESULT hr;
        s_rcn_elem = impl;
        hr = IInspectable_GetRuntimeClassName( impl->outer, name );
        s_rcn_elem = prev;
        return hr;
    }
    cls = (impl && impl->class_name[0]) ? impl->class_name : L"Windows.UI.Xaml.FrameworkElement";
    TRACE( "uwp_sub_GetRuntimeClassName iface %p -> %s on %s.\n", iface,
           debugstr_w( cls ), debugstr_w( impl ? impl->class_name : NULL ) );
    return uwp_create_runtime_class_hstring( cls, name );
}

HRESULT WINAPI uwp_sub_GetTrustLevel( IInspectable *iface, TrustLevel *level )
{
    if (level) *level = BaseTrust;
    return S_OK;
}

HRESULT WINAPI uwp_generic_noop( void *iface, ... )
{
    return S_OK;
}


static ULONG WINAPI uwp_nondelegating_AddRef( IInspectable *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, nondelegating_iface );
    return InterlockedIncrement( &impl->ref );
}


static HRESULT WINAPI uwp_theme_shadow_get_Receivers( void *iface, void **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = NULL;
    if (!impl) return E_FAIL;
    if (!impl->children_coll)
    {
        if (FAILED(uwp_vec_create( impl, &impl->children_coll )) || !impl->children_coll)
            return E_OUTOFMEMORY;
        {
            struct uwp_vec_view *v = CONTAINING_RECORD( impl->children_coll, struct uwp_vec_view, IInspectable_iface );
            v->runtime_class = L"Windows.UI.Xaml.UIElementWeakCollection";
        }
    }
    IInspectable_AddRef( impl->children_coll );
    *out = impl->children_coll;
    return S_OK;
}

static const void *uwp_theme_shadow_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_theme_shadow_get_Receivers,
    [7 ... 15] = uwp_generic_noop,
};

static void uwp_element_destroy( struct uwp_element *impl )
{
    struct uwp_element **pp;
    struct uwp_weak_ctrl *wc;
    int i;

    if (!impl) return;

    if (impl->ftm_marshal)
    {
        IUnknown *ftm = impl->ftm_marshal;
        impl->ftm_marshal = NULL;
        IUnknown_Release( ftm );
    }

    if (g_tls_elem_create.prov_first == impl) g_tls_elem_create.prov_first = NULL;
    if (g_tls_elem_create.prov_uc == impl) g_tls_elem_create.prov_uc = NULL;

    uwp_clear_global_elem_refs( impl );

    AcquireSRWLockExclusive( &g_all_uwp_elems_lock );
    wc = impl->weak_ctrl;
    if (wc) wc->elem = NULL;
    for (pp = &g_all_uwp_elems_head; *pp; pp = &(*pp)->next_reg)
    {
        if (*pp == impl)
        {
            *pp = impl->next_reg;
            if (g_all_uwp_elem_cnt > 0) g_all_uwp_elem_cnt--;
            break;
        }
    }
    impl->next_reg = NULL;
    uwp_ptr_map_remove_el_locked( impl );
    impl->magic = 0;
    if (++g_neg_cache_gen == 0) g_neg_cache_gen = 1;
    ReleaseSRWLockExclusive( &g_all_uwp_elems_lock );

    if (wc) uwp_weak_ctrl_release( wc );

    if (impl->rd_bucket && impl->rd_bucket->owner_el == impl)
        impl->rd_bucket->owner_el = NULL;

    uwp_elem_clear_text( impl );
    free( impl->x_class );
    free( impl->uid );
    free( impl->accel_text );
    free( impl->font_family );
    free( impl->automation_name );
    free( impl->default_style_key_name );
    free( impl->placeholder );

    uwp_event_bag_destroy( impl->events );

    if (impl->media)
    {
        struct uwp_media_ext *m = impl->media;
        if (m->media_source) IInspectable_Release( m->media_source );
        if (m->media_transport_controls) IInspectable_Release( m->media_transport_controls );
        if (m->media_poster_source) IInspectable_Release( m->media_poster_source );
        if (m->media_player) IInspectable_Release( m->media_player );
        if (m->img_source) IInspectable_Release( m->img_source );
        if (m->video_wake_event) CloseHandle( m->video_wake_event );
        free( m->video_pixels );
        free( m );
    }

    if (impl->dialog)
    {
        if (impl->dialog->dialog_op) IUnknown_Release( (IUnknown *)impl->dialog->dialog_op );
        if (impl->dialog->dialog_title_obj) IInspectable_Release( impl->dialog->dialog_title_obj );
        free( impl->dialog );
    }

    if (impl->nav)
    {
        struct uwp_nav_ext *n = impl->nav;
        if (n->selected_item) IInspectable_Release( n->selected_item );
        if (n->sel_changed_handler) IInspectable_Release( n->sel_changed_handler );
        if (n->tab_items_source) IInspectable_Release( n->tab_items_source );
        if (n->tab_add_cmd) IInspectable_Release( n->tab_add_cmd );
        if (n->tab_add_cmd_param) IInspectable_Release( n->tab_add_cmd_param );
        if (n->back_stack) { uwp_vec_detach_owner( n->back_stack, impl ); IInspectable_Release( n->back_stack ); }
        if (n->forward_stack) { uwp_vec_detach_owner( n->forward_stack, impl ); IInspectable_Release( n->forward_stack ); }
        if (n->nav_args_item) uwp_nea_Release( n->nav_args_item );
        if (n->nav_icon) IInspectable_Release( n->nav_icon );
        free( n );
    }

    if (impl->style_anim)
    {
        struct uwp_style_anim_ext *sa = impl->style_anim;
        if (sa->template_root_obj) IInspectable_Release( sa->template_root_obj );
        free( sa->tpl_bindings );
        free( sa->style_setters );
        if (sa->style_obj) IInspectable_Release( sa->style_obj );
        if (sa->gradient_stops_coll)
        {
            uwp_vec_detach_owner( sa->gradient_stops_coll, impl );
            IInspectable_Release( sa->gradient_stops_coll );
        }
        if (sa->figures_coll)
        {
            uwp_vec_detach_owner( sa->figures_coll, impl );
            IInspectable_Release( sa->figures_coll );
        }
        if (sa->converter) IInspectable_Release( sa->converter );
        if (sa->converter_param) IInspectable_Release( sa->converter_param );
        if (sa->cmd_can_exec_handler) IInspectable_Release( sa->cmd_can_exec_handler );
        if (sa->obsvec_handler_obj) IInspectable_Release( sa->obsvec_handler_obj );
        if (sa->obsvec_source_obj) IInspectable_Release( sa->obsvec_source_obj );
        free( sa );
    }

    if (impl->xaml_root_shadow) IInspectable_Release( impl->xaml_root_shadow );
    if (impl->xaml_root_override) IInspectable_Release( impl->xaml_root_override );
    if (impl->scp_visual) IDCompositionVisual2_Release( impl->scp_visual );
    if (impl->visual) IDCompositionVisual_Release( impl->visual );
    if (impl->accelerators_coll) { uwp_vec_detach_owner( impl->accelerators_coll, impl ); IInspectable_Release( impl->accelerators_coll ); }
    if (impl->row_defs_coll) { uwp_vec_detach_owner( impl->row_defs_coll, impl ); IInspectable_Release( impl->row_defs_coll ); }
    if (impl->col_defs_coll) { uwp_vec_detach_owner( impl->col_defs_coll, impl ); IInspectable_Release( impl->col_defs_coll ); }
    if (impl->resources_rd) IInspectable_Release( impl->resources_rd );
    if (impl->data_context) IInspectable_Release( impl->data_context );
    if (impl->command) IInspectable_Release( impl->command );
    if (impl->command_param) IInspectable_Release( impl->command_param );
    if (impl->tag) IInspectable_Release( impl->tag );
    if (impl->header) IInspectable_Release( impl->header );
    if (impl->default_style_key) IInspectable_Release( impl->default_style_key );
    if (impl->items_source) IInspectable_Release( impl->items_source );
    if (impl->item_template) IInspectable_Release( impl->item_template );
    if (impl->item_template_selector) IInspectable_Release( impl->item_template_selector );
    if (impl->bg_brush) IInspectable_Release( impl->bg_brush );
    if (impl->fill_brush) IInspectable_Release( impl->fill_brush );
    if (impl->comp_brush) IInspectable_Release( impl->comp_brush );
    if (impl->ecp_visual) IInspectable_Release( impl->ecp_visual );
    if (impl->ecp_host_visual) IDCompositionVisual_Release( impl->ecp_host_visual );
    if (impl->binding_connector) IUnknown_Release( (IUnknown *)impl->binding_connector );
    if (impl->dt_binding_connector && impl->dt_binding_connector != impl->binding_connector)
        IUnknown_Release( (IUnknown *)impl->dt_binding_connector );
    if (impl->accel_scope_owner) IInspectable_Release( impl->accel_scope_owner );
    if (impl->template_owner_comp) IInspectable_Release( impl->template_owner_comp );

    for (i = 0; i < impl->dp_cnt; i++)
    {
        if (impl->dp_store[i].value) IInspectable_Release( impl->dp_store[i].value );
        if ((ULONG_PTR)impl->dp_store[i].dp >= 0x10000) IUnknown_Release( (IUnknown *)impl->dp_store[i].dp );
    }
    free( impl->dp_store );

    for (i = 0; i < impl->dp_cb_cnt; i++)
    {
        if (impl->dp_cbs[i].callback) IInspectable_Release( impl->dp_cbs[i].callback );
        if ((ULONG_PTR)impl->dp_cbs[i].dp >= 0x10000) IUnknown_Release( (IUnknown *)impl->dp_cbs[i].dp );
    }
    free( impl->dp_cbs );

    uwp_binding_unsubscribe_element( impl );
    for (i = 0; i < impl->dc_bound_dp_cnt; i++)
    {
        if (impl->dc_bound_dps[i].binding) IInspectable_Release( &impl->dc_bound_dps[i].binding->IInspectable_iface );
        if ((ULONG_PTR)impl->dc_bound_dps[i].dp >= 0x10000) IUnknown_Release( (IUnknown *)impl->dc_bound_dps[i].dp );
    }
    free( impl->dc_bound_dps );

    for (i = 0; i < impl->xaml_binding_cnt; i++)
    {
        if (impl->xaml_bindings[i].source) IInspectable_Release( impl->xaml_bindings[i].source );
    }
    free( impl->xaml_bindings );

    free( impl->named_elems );
    free( impl->defer_entries );
    free( impl->xbf_refs );
    uwp_vsm_free_groups( impl );

    free( impl );
}

static ULONG WINAPI uwp_nondelegating_Release( IInspectable *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, nondelegating_iface );
    ULONG ref = InterlockedDecrement( &impl->ref );
    if (!ref)
    {
        if (impl->in_visual_tree || impl->parent || impl->children_coll || impl->inlines_coll ||
            impl->content || impl->pane || impl->flyout || impl->context_flyout ||
            impl->island_hwnd || (impl->dialog && impl->dialog->dialog_hwnd) ||
            impl->timer_win32_id || (impl->media && (impl->media->video_thread || impl->media->img_loading)) ||
            (impl->kind == UWP_KIND_RESOURCE_DICT && impl->rd_bucket) ||
            impl->template_root || impl->named_cnt > 0 || impl->defer_cnt > 0)
        {
            /* Keep tree-rooted / active-host elements alive when external refs drop prematurely */
            impl->outer = NULL;
            impl->delegating = FALSE;
            impl->ref = 1;
            return 0;
        }
        uwp_element_destroy( impl );
    }
    return ref;
}

/* --- IContentControl / IUserControl / IBorder --- */
BOOL g_in_tap_diag = FALSE;

static const void *uwp_nondelegating_vtbl[16] =
{
    uwp_nondelegating_QueryInterface,
    uwp_nondelegating_AddRef,
    uwp_nondelegating_Release,
    uwp_sub_GetIids,
    uwp_nondelegating_GetRuntimeClassName,
    uwp_sub_GetTrustLevel,
    [6 ... 15] = uwp_generic_noop,
};

BOOL uwp_handle_mouse_input( HWND hwnd, UINT msg, int x, int y, int width, int height, IInspectable *root_content );


ID3D11Device *g_island_d3d11_dev = NULL;
ID3D11DeviceContext *g_island_d3d11_ctx = NULL;
BOOL g_island_d3d11_failed = FALSE;

static HRESULT WINAPI uwp_rtt_QI( IInspectable *iface, REFIID iid, void **out )
{
    return uwp_sub_QueryInterface( iface, iid, out );
}
static ULONG WINAPI uwp_rtt_AddRef( IInspectable *iface )
{
    return uwp_sub_AddRef( iface );
}
static ULONG WINAPI uwp_rtt_Release( IInspectable *iface )
{
    return uwp_sub_Release( iface );
}
static HRESULT WINAPI uwp_rtt_GetIids_( IInspectable *iface, ULONG *count, GUID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}
static HRESULT WINAPI uwp_rtt_GetRuntimeClassName_( IInspectable *iface, HSTRING *name )
{
    return uwp_sub_GetRuntimeClassName( iface, name );
}
static HRESULT WINAPI uwp_rtt_GetTrustLevel_( IInspectable *iface, UINT *level )
{
    if (level) *level = 0 /* BaseTrust */;
    return S_OK;
}
static HRESULT WINAPI uwp_rtt_AddRefToTracker( IInspectable *iface )
{
    uwp_sub_AddRef( iface );
    return S_OK;
}
static HRESULT WINAPI uwp_rtt_ReleaseToTracker( IInspectable *iface )
{
    uwp_sub_Release( iface );
    return S_OK;
}
static HRESULT WINAPI uwp_rtt_GetStrongValue( IInspectable *iface, IInspectable **out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!out) return E_POINTER;
    *out = &impl->nondelegating_iface;
    uwp_nondelegating_AddRef( &impl->nondelegating_iface );
    return S_OK;
}
const struct uwp_rtt_target_vtbl uwp_rtt_vtbl =
{
    { uwp_rtt_QI, uwp_rtt_AddRef, uwp_rtt_Release,
      uwp_rtt_GetIids_, uwp_rtt_GetRuntimeClassName_, uwp_rtt_GetTrustLevel_ },
    uwp_rtt_AddRefToTracker,
    uwp_rtt_ReleaseToTracker,
    uwp_rtt_GetStrongValue,
};

static const GUID IID_IReferenceTrackerManager_local =
    { 0x3cf184b4, 0x7ccb, 0x4dda, { 0x84, 0x55, 0x7e, 0x6c, 0xe9, 0x9a, 0x32, 0x98 } };

struct uwp_rt_manager_vtbl
{
    HRESULT (WINAPI *QueryInterface)( IUnknown *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IUnknown *iface );
    ULONG (WINAPI *Release)( IUnknown *iface );
    HRESULT (WINAPI *ReferenceTrackingStarted)( IUnknown *iface );
    HRESULT (WINAPI *FindTrackerTargetsCompleted)( IUnknown *iface, BOOL walk_failed );
    HRESULT (WINAPI *ReferenceTrackingCompleted)( IUnknown *iface );
    HRESULT (WINAPI *SetReferenceTrackerHost)( IUnknown *iface, void *host );
};

/* Phase C2: fixed tracker-manager singleton on the winrt_object kernel.  The
 * historical QueryInterface served only IUnknown and the local manager IID,
 * declining IInspectable, IAgileObject and the combase tracker face; those
 * declines stay pinned in reject_iids and the type intentionally has no AGILE
 * flag.  AddRef 2 / Release 1 are WINRT_FLAG_FIXED semantics. */
struct uwp_rtm_obj
{
    const void *lpVtbl;
    struct winrt_obj core;
};
static const struct winrt_flat_face_entry uwp_rtm_faces[] =
{
    { &IID_IReferenceTrackerManager_local, 0 },
};
static const GUID *const uwp_rtm_reject_iids[] =
{
    &IID_IInspectable,
    &IID_IReferenceTracker_wine,
};
static const struct winrt_type uwp_rtm_type =
{
    "Windows.Foundation.IReferenceTrackerManager",
    NULL,
    0,
    WINRT_FLAG_FLAT | WINRT_FLAG_FIXED,
    NULL,   /* activate */
    NULL,   /* destroy: fixed singleton stays allocated */
    uwp_rtm_reject_iids,
    ARRAY_SIZE( uwp_rtm_reject_iids ),
    uwp_rtm_faces,
    ARRAY_SIZE( uwp_rtm_faces ),
};
static HRESULT WINAPI uwp_rtm_QI( IUnknown *iface, REFIID iid, void **out )
{
    struct uwp_rtm_obj *impl = CONTAINING_RECORD( iface, struct uwp_rtm_obj, lpVtbl );
    return winrt_obj_qi( &impl->core, iface, iid, out );
}
static ULONG WINAPI uwp_rtm_AddRef( IUnknown *iface )
{
    struct uwp_rtm_obj *impl = CONTAINING_RECORD( iface, struct uwp_rtm_obj, lpVtbl );
    return winrt_obj_addref( &impl->core );
}
static ULONG WINAPI uwp_rtm_Release( IUnknown *iface )
{
    struct uwp_rtm_obj *impl = CONTAINING_RECORD( iface, struct uwp_rtm_obj, lpVtbl );
    return winrt_obj_release( &impl->core );
}
static HRESULT WINAPI uwp_rtm_Started( IUnknown *iface ) { return S_OK; }
static HRESULT WINAPI uwp_rtm_Completed( IUnknown *iface, BOOL walk_failed ) { return S_OK; }
static HRESULT WINAPI uwp_rtm_TrackingCompleted( IUnknown *iface ) { return S_OK; }
static HRESULT WINAPI uwp_rtm_SetHost( IUnknown *iface, void *host ) { return S_OK; }

static const struct uwp_rt_manager_vtbl uwp_rtm_vtbl =
{
    uwp_rtm_QI,
    uwp_rtm_AddRef,
    uwp_rtm_Release,
    uwp_rtm_Started,
    uwp_rtm_Completed,
    uwp_rtm_TrackingCompleted,
    uwp_rtm_SetHost,
};
static struct uwp_rtm_obj g_uwp_rt_manager = { (const void *)&uwp_rtm_vtbl };
void uwp_xaml_objects_init( void )
{
    winrt_obj_init_flat_refs( &g_uwp_rt_manager.core, &uwp_rtm_type,
                              &g_uwp_rt_manager.lpVtbl, 1 );
}

struct uwp_rt_vtbl_s
{
    HRESULT (WINAPI *QueryInterface)( IUnknown *iface, REFIID iid, void **out );
    ULONG (WINAPI *AddRef)( IUnknown *iface );
    ULONG (WINAPI *Release)( IUnknown *iface );
    HRESULT (WINAPI *ConnectFromTrackerSource)( IUnknown *iface );
    HRESULT (WINAPI *DisconnectFromTrackerSource)( IUnknown *iface );
    HRESULT (WINAPI *FindTrackerTargets)( IUnknown *iface, void *callback );
    HRESULT (WINAPI *GetReferenceTrackerManager)( IUnknown *iface, void **manager );
    HRESULT (WINAPI *AddRefFromTrackerSource)( IUnknown *iface );
    HRESULT (WINAPI *ReleaseFromTrackerSource)( IUnknown *iface );
    HRESULT (WINAPI *PegFromTrackerSource)( IUnknown *iface );
};

static HRESULT WINAPI uwp_rt_QI( IUnknown *iface, REFIID iid, void **out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IReferenceTracker_iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IReferenceTracker_wine ))
    {
        *out = iface;
        uwp_nondelegating_AddRef( &impl->nondelegating_iface );
        return S_OK;
    }
    if (impl->outer)
        return IInspectable_QueryInterface( impl->outer, iid, out );
    return uwp_nondelegating_QueryInterface( &impl->nondelegating_iface, iid, out );
}
static ULONG WINAPI uwp_rt_AddRef( IUnknown *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IReferenceTracker_iface );
    return uwp_nondelegating_AddRef( &impl->nondelegating_iface );
}
static ULONG WINAPI uwp_rt_Release( IUnknown *iface )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IReferenceTracker_iface );
    return uwp_nondelegating_Release( &impl->nondelegating_iface );
}
static HRESULT WINAPI uwp_rt_Connect( IUnknown *iface ) { return S_OK; }
static HRESULT WINAPI uwp_rt_Disconnect( IUnknown *iface ) { return S_OK; }
static HRESULT WINAPI uwp_rt_FindTargets( IUnknown *iface, void *cb ) { return S_OK; }
static HRESULT WINAPI uwp_rt_GetManager( IUnknown *iface, void **manager )
{
    if (!manager) return E_POINTER;
    *manager = &g_uwp_rt_manager;
    return S_OK;
}
static HRESULT WINAPI uwp_rt_AddRefSrc( IUnknown *iface ) { return S_OK; }
static HRESULT WINAPI uwp_rt_ReleaseSrc( IUnknown *iface ) { return S_OK; }
static HRESULT WINAPI uwp_rt_PegSrc( IUnknown *iface ) { return S_OK; }

static const struct uwp_rt_vtbl_s uwp_rt_vtbl =
{
    uwp_rt_QI,
    uwp_rt_AddRef,
    uwp_rt_Release,
    uwp_rt_Connect,
    uwp_rt_Disconnect,
    uwp_rt_FindTargets,
    uwp_rt_GetManager,
    uwp_rt_AddRefSrc,
    uwp_rt_ReleaseSrc,
    uwp_rt_PegSrc,
};
static double uwp_ease_in_core( const struct uwp_element *el, double t )
{
    UINT64 cf2 = el ? el->class_flags2 : 0;
    if (cf2 & UWP_CF2_SINE_EASE)
        return 1.0 - sin( (1.0 - t) * 1.5707963267948966 );
    if (cf2 & UWP_CF2_QUAD_EASE)
        return t * t;
    if (cf2 & UWP_CF2_CUBIC_EASE)
        return t * t * t;
    if (cf2 & UWP_CF2_QUARTIC_EASE)
        return t * t * t * t;
    if (cf2 & UWP_CF2_QUINTIC_EASE)
        return t * t * t * t * t;
    if (cf2 & UWP_CF2_CIRCLE_EASE)
        return 1.0 - sqrt( fmax( 0.0, 1.0 - t * t ) );
    if (cf2 & UWP_CF2_EXP_EASE)
        return (t <= 0.0) ? 0.0 : (exp( 2.0 * t ) - 1.0) / (exp( 2.0 ) - 1.0);
    if (cf2 & UWP_CF2_POWER_EASE)
        return t * t;
    return t;
}

static HRESULT WINAPI uwp_ease_get_EasingMode( IInspectable *iface, INT32 *val )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IEasingFunctionBase_iface );
    if (!val) return E_POINTER;
    *val = impl->style_anim ? impl->style_anim->easing_mode : 0;
    return S_OK;
}

static HRESULT WINAPI uwp_ease_put_EasingMode( IInspectable *iface, INT32 val )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IEasingFunctionBase_iface );
    struct uwp_style_anim_ext *sa = uwp_elem_ensure_style_anim( impl );
    if (sa) sa->easing_mode = val;
    return S_OK;
}

static HRESULT WINAPI uwp_ease_Ease( IInspectable *iface, double t, double *out )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, IEasingFunctionBase_iface );
    int mode = impl->style_anim ? impl->style_anim->easing_mode : 0;
    if (!out) return E_POINTER;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    /* EasingMode: 0=EaseOut, 1=EaseIn, 2=EaseInOut */
    if (mode == 1)
        *out = uwp_ease_in_core( impl, t );
    else if (mode == 2)
        *out = (t < 0.5) ? (uwp_ease_in_core( impl, t * 2.0 ) * 0.5)
                         : ((1.0 - uwp_ease_in_core( impl, (1.0 - t) * 2.0 )) * 0.5 + 0.5);
    else
        *out = 1.0 - uwp_ease_in_core( impl, 1.0 - t );
    return S_OK;
}

static const void *uwp_ease_vtbl[] =
{
    uwp_sub_QueryInterface, uwp_sub_AddRef, uwp_sub_Release,
    uwp_sub_GetIids, uwp_sub_GetRuntimeClassName, uwp_sub_GetTrustLevel,
    uwp_ease_get_EasingMode, /* slot 6: get_EasingMode */
    uwp_ease_put_EasingMode, /* slot 7: put_EasingMode */
    uwp_ease_Ease,           /* slot 8: Ease(double) */
};

#define UWP_VTBL_MAP_SIZE 256

struct uwp_vtbl_off
{
    const void *vtbl;
    UINT16 off0;
    UINT16 off1;
};

static struct uwp_vtbl_off g_vtbl_off_map[UWP_VTBL_MAP_SIZE];
static INIT_ONCE g_vtbl_map_once = INIT_ONCE_STATIC_INIT;

static void vtbl_map_put( const void *vtbl, size_t off )
{
    UINT32 idx = uwp_hash_ptr( vtbl ) & (UWP_VTBL_MAP_SIZE - 1);
    UINT16 o = (UINT16)off;
    for (;;)
    {
        struct uwp_vtbl_off *e = &g_vtbl_off_map[idx];
        if (!e->vtbl)
        {
            e->vtbl = vtbl;
            e->off0 = o;
            e->off1 = 0xffff;
            return;
        }
        if (e->vtbl == vtbl)
        {
            if (o < e->off0)
            {
                e->off1 = e->off0;
                e->off0 = o;
            }
            else if (o != e->off0)
            {
                e->off1 = o;
            }
            return;
        }
        idx = (idx + 1) & (UWP_VTBL_MAP_SIZE - 1);
    }
}

static BOOL CALLBACK init_uwp_vtbl_map( INIT_ONCE *once, void *param, void **ctx )
{
#define VMAP( v, field ) vtbl_map_put( (v), offsetof( struct uwp_element, field ) )
    VMAP( uwp_nondelegating_vtbl, nondelegating_iface );
    VMAP( uwp_timer_vtbl, IInspectable_iface );
    VMAP( uwp_navview_vtbl, IInspectable_iface );
    VMAP( uwp_fe_vtbl, IInspectable_iface );
    VMAP( uwp_do_vtbl, IDependencyObject_iface );
    VMAP( uwp_do_winui_vtbl, IDependencyObject_WinUI_iface );
    VMAP( uwp_do2_vtbl, IDependencyObject2_iface );
    VMAP( uwp_ui_vtbl, IUIElement_iface );
    VMAP( uwp_ui_winui_vtbl, IUIElement_WinUI_iface );
    VMAP( uwp_uiep_protected_vtbl, IUIElementProtected_iface );
    VMAP( uwp_fe_vtbl, IFrameworkElement_iface );
    VMAP( uwp_fe_winui_vtbl, IFrameworkElement_WinUI_iface );
    VMAP( uwp_fe2_vtbl, IFrameworkElement2_iface );
    VMAP( uwp_fe3_vtbl, IFrameworkElement3_iface );
    VMAP( uwp_fe6_vtbl, ILoadedImageSurface_iface );
    VMAP( uwp_fe7_vtbl, IFrameworkElement7_iface );
    VMAP( uwp_ctrl_vtbl, IControl_iface );
    VMAP( uwp_ctrl_bg23_vtbl, IControlBg_iface );
    VMAP( uwp_ctrl_prot_vtbl, IControlProtected_iface );
    VMAP( uwp_cc_vtbl, IContentControl_iface );
    VMAP( uwp_vb_vtbl, IViewbox_iface );
    VMAP( uwp_cc_vtbl, IUserControl_iface );
    VMAP( uwp_page_vtbl, IPage_iface );
    VMAP( uwp_frame_vtbl, IFrame_iface );
    VMAP( uwp_frame2_vtbl, IFrame2_iface );
    VMAP( uwp_frame3_vtbl, IFrame3_iface );
    VMAP( uwp_frame5_vtbl, IFrame5_iface );
    VMAP( uwp_icm_vtbl, IFrame2_iface );
    VMAP( uwp_scale_transform_vtbl, IFrame3_iface );
    VMAP( uwp_transform_group_vtbl, IFrame3_iface );
    VMAP( uwp_matrix_transform_vtbl, IFrame3_iface );
    VMAP( uwp_frame_winui_vtbl, IFrame3_iface );
    VMAP( uwp_btn_vtbl, IButtonBase_iface );
    VMAP( uwp_tbtn_vtbl, IToggleButton_iface );
    VMAP( uwp_toggle_switch_vtbl, IToggleButton_iface );
    VMAP( uwp_panel_vtbl, IPanel_iface );
    VMAP( uwp_grid_vtbl, IGrid_iface );
    VMAP( uwp_grid3_vtbl, IGrid3_iface );
    VMAP( uwp_border_vtbl, IBorder_iface );
    VMAP( uwp_tb_vtbl, ITextBlock_iface );
    VMAP( uwp_paragraph_vtbl, IParagraph_iface );
    VMAP( uwp_run_vtbl, IRun_iface );
    VMAP( &uwp_binding_vtbl, IBinding_iface );
    VMAP( &uwp_pp_vtbl, IPropertyPath_iface );
    VMAP( uwp_bis_vtbl, IStyle_iface );
    VMAP( uwp_symbol_icon_vtbl, IStyle_iface );
    VMAP( uwp_rowcol_vtbl, IRowDefinition_iface );
    VMAP( uwp_rowcol_vtbl, IColumnDefinition_iface );
    VMAP( uwp_visual_state_vtbl, IStyle_iface );
    VMAP( uwp_theme_shadow_vtbl, IStyle_iface );
    VMAP( uwp_winui_navview_vtbl, IStyle_iface );
    VMAP( uwp_rect_vtbl, IStyle_iface );
    VMAP( uwp_richedit_vtbl, IStyle_iface );
    VMAP( uwp_richedit2_vtbl, IBorder_iface );
    VMAP( uwp_inkcanvas_vtbl, IBorder_iface );
    VMAP( uwp_noop_vtbl, IStyle_iface );
    VMAP( uwp_data_template_vtbl, IDataTemplate_iface );
    VMAP( uwp_dts_vtbl, IDataTemplateSelector_iface );
    VMAP( uwp_dts2_vtbl, IDataTemplateSelector2_iface );
    VMAP( uwp_brush_vtbl, IBrush_iface );
    VMAP( uwp_scb_vtbl, ISolidColorBrush_iface );
    VMAP( uwp_flyout_vtbl, IFlyout_iface );
    VMAP( uwp_tabview_vtbl, IFlyout_iface );
    VMAP( uwp_tabview_vtbl_uwp2, IFlyout_iface );
    VMAP( uwp_flyout5_vtbl, IFlyout5_iface );
    VMAP( uwp_menu_flyout_vtbl, IMenuFlyout_iface );
    VMAP( uwp_menubar_item_vtbl, IMenuBarItem_iface );
    VMAP( uwp_input_scope_vtbl, IInputScope_iface );
    VMAP( uwp_input_scope_name_vtbl, IInputScopeName_iface );
    VMAP( uwp_selector_vtbl, ISelector_iface );
    VMAP( uwp_combobox_vtbl, IComboBox_iface );
    VMAP( uwp_pivot_vtbl, IComboBox_iface );
    VMAP( uwp_pivot_item_vtbl, IComboBox_iface );
    VMAP( uwp_cdp_vtbl, IComboBox_iface );
    VMAP( uwp_combobox6_vtbl, ISplitView2_iface );
    VMAP( uwp_items_ctrl_vtbl, IItemsControl_iface );
    VMAP( uwp_items_repeater_vtbl, IViewbox_iface );
    VMAP( &uwp_state_trigger_vtbl, IStateTrigger_iface );
    VMAP( &uwp_state_trigger_pub_vtbl, IStateTriggerPub_iface );
    VMAP( uwp_adaptive_trigger_vtbl, IStateTriggerPub_iface );
    VMAP( uwp_el_obsvec_vtbl, IObservableVector_iface );
    VMAP( uwp_el_vec_vtbl, IVector_iface );
    VMAP( uwp_el_iterable_vtbl, IIterable_iface );
    VMAP( uwp_el_vecview_vtbl, IVectorView_iface );
    VMAP( uwp_sv_vtbl, IScrollViewer_iface );
    VMAP( uwp_dwxs_native_vtbl, IDesktopWindowXamlSourceNative_iface );
    VMAP( uwp_ui7_vtbl, IUIElement7_iface );
    VMAP( uwp_ka_vtbl, IKeyboardAccelerator_iface );
    VMAP( uwp_xaml_cmd_vtbl, IXamlUICommand_iface );
    VMAP( uwp_icmd_vtbl, ICommand_iface );
    VMAP( uwp_mfi_vtbl, IMenuFlyoutItem_iface );
    VMAP( uwp_mfi3_vtbl, IMenuFlyoutItem3_iface );
    VMAP( uwp_tmfi_vtbl, IToggleMenuFlyoutItem_iface );
    VMAP( uwp_progress_ring_vtbl, IProgressRing_iface );
    VMAP( uwp_mfsi_vtbl, IMenuFlyoutSubItem_iface );
    VMAP( uwp_mf2_vtbl, IMenuFlyout2_iface );
    VMAP( uwp_ui4_vtbl, IUIElement4_iface );
    VMAP( uwp_ui5_vtbl, IUIElement5_iface );
    VMAP( uwp_uie10_vtbl, IUIElement10_iface );
    VMAP( uwp_xaml_root_vtbl, IXamlRoot_iface );
    VMAP( uwp_xaml_root_winui_vtbl, IXamlRoot_WinUI_iface );
    VMAP( uwp_button_flyout_vtbl, IButtonWithFlyout_iface );
    VMAP( uwp_cd_vtbl, IContentDialog_iface );
    VMAP( uwp_cd2_vtbl, IContentDialog2_iface );
    VMAP( uwp_cd3_vtbl, IContentDialog3_iface );
    VMAP( uwp_scp_vtbl, ISwapChainPanel_iface );
    VMAP( uwp_scp_native_vtbl, ISwapChainPanelNative2_iface );
    VMAP( uwp_teachingtip_vtbl, ITeachingTip_iface );
    VMAP( uwp_asb_vtbl, IAutoSuggestBox_iface );
    VMAP( uwp_asb2_vtbl, IAutoSuggestBox2_iface );
    VMAP( uwp_splitview_vtbl, ISplitView_iface );
    VMAP( uwp_splitview2_vtbl, ISplitView2_iface );
    VMAP( uwp_ease_vtbl, IEasingFunctionBase_iface );
    VMAP( uwp_mpe_vtbl, IMediaPlayerElement_iface );
    VMAP( uwp_bi_vtbl, IBitmapImage_iface );
    VMAP( uwp_bs_vtbl, IBitmapSource_iface );
    VMAP( uwp_img_vtbl, IImage_iface );
    VMAP( uwp_shape_vtbl, IShape_iface );
    VMAP( uwp_xcbb_prot_vtbl, IXamlCompositionBrushBaseProtected_iface );
    VMAP( uwp_lis_vtbl, ILoadedImageSurface_iface );
    VMAP( uwp_font_family_vtbl, IFontFamily_iface );
    VMAP( uwp_font_icon_vtbl, IFontIcon_iface );
    VMAP( uwp_image_brush_vtbl, IImageBrush_iface );
    VMAP( uwp_tile_brush_vtbl, ITileBrush_iface );
    VMAP( uwp_grad_brush_vtbl, IGradientBrush_iface );
    VMAP( uwp_lgb_vtbl, ILinearGradientBrush_iface );
    VMAP( uwp_grad_stop_vtbl, IGradientStop_iface );
    VMAP( uwp_path_geom_vtbl, IPathGeometry_iface );
    VMAP( uwp_path_geom_f2_vtbl, IPathFigure_iface );
    VMAP( uwp_rtb_vtbl, IRichTextBlock_iface );
    VMAP( uwp_tb2_vtbl, ITextBlock2_iface );
    VMAP( uwp_tb6_vtbl, ITextBlock6_iface );
    VMAP( uwp_popup_vtbl, IPopup_iface );
    VMAP( uwp_popup2_vtbl, IPopup2_iface );
    VMAP( uwp_popup3_vtbl, IPopup3_iface );
    VMAP( uwp_sb_vtbl, IStoryboard_iface );
    VMAP( &uwp_wrs_vtbl, IWeakReferenceSource_iface );
    VMAP( &uwp_disp_vtbl, IDispatch_iface );
    VMAP( &uwp_rtt_vtbl, IReferenceTrackerTarget_iface );
    VMAP( &uwp_rt_vtbl, IReferenceTracker_iface );
#undef VMAP
    return TRUE;
}

static struct uwp_element *uwp_elem_from_vtbl_fast( void *ptr )
{
    ULONG_PTR addr = (ULONG_PTR)ptr;
    const void *vtbl;
    UINT32 idx;
    if ((addr & (sizeof(void *) - 1)) != 0 || addr < g_elem_min_addr || addr >= g_elem_max_addr)
        return NULL;
    InitOnceExecuteOnce( &g_vtbl_map_once, init_uwp_vtbl_map, NULL, NULL );
    vtbl = *(const void **)ptr;
    idx = uwp_hash_ptr( vtbl ) & (UWP_VTBL_MAP_SIZE - 1);
    for (;;)
    {
        const struct uwp_vtbl_off *e = &g_vtbl_off_map[idx];
        if (!e->vtbl) return NULL;
        if (e->vtbl == vtbl)
        {
            struct uwp_element *cand = (struct uwp_element *)((char *)ptr - e->off0);
            if (cand->magic == UWP_ELEM_MAGIC &&
                cand->nondelegating_iface.lpVtbl == (const struct IInspectableVtbl *)uwp_nondelegating_vtbl)
                return cand;
            if (e->off1 != 0xffff)
            {
                cand = (struct uwp_element *)((char *)ptr - e->off1);
                if (cand->magic == UWP_ELEM_MAGIC &&
                    cand->nondelegating_iface.lpVtbl == (const struct IInspectableVtbl *)uwp_nondelegating_vtbl)
                    return cand;
            }
            return NULL;
        }
        idx = (idx + 1) & (UWP_VTBL_MAP_SIZE - 1);
    }
}

HRESULT uwp_element_create( const WCHAR *class_name, IInspectable *outer, IInspectable **inner, void **instance )
{
    struct uwp_element *impl;
    enum uwp_elem_kind plan_kind;
    UINT32 plan_bits;
    TRACE( "uwp_element_create(%s) enter outer=%p inner=%p instance=%p\n", debugstr_w(class_name), outer, inner, instance );
    if (!instance) return E_POINTER;
    impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;
    uwp_elem_create_plan_get( class_name, &plan_kind, &plan_bits, NULL );

    impl->nondelegating_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_nondelegating_vtbl;
    impl->IInspectable_iface.lpVtbl = (plan_bits & UWP_ECP_DISPATCHER_TIMER_EXACT)
        ? (const struct IInspectableVtbl *)uwp_timer_vtbl
        : (plan_bits & UWP_ECP_WINUI_NAVVIEW_EXACT)
        ? (const struct IInspectableVtbl *)uwp_navview_vtbl
        : (const struct IInspectableVtbl *)uwp_fe_vtbl;
    impl->IDependencyObject_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_do_vtbl;
    impl->IDependencyObject_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_do_winui_vtbl;
    impl->IDependencyObject2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_do2_vtbl;
    impl->IUIElement_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui_vtbl;
    impl->IUIElement_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui_winui_vtbl;
    impl->IUIElementProtected_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_uiep_protected_vtbl;
    impl->IFrameworkElement_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe_vtbl;
    impl->IFrameworkElement_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe_winui_vtbl;
    impl->IFrameworkElement2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe2_vtbl;
    impl->IFrameworkElement3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe3_vtbl;
    impl->IFrameworkElement7_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe7_vtbl;
    impl->IControl_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ctrl_vtbl;
    impl->IControlBg_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ctrl_bg23_vtbl;
    impl->IControlProtected_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ctrl_prot_vtbl;
    impl->IContentControl_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cc_vtbl;
    impl->IViewbox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_vb_vtbl;
    impl->IUserControl_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cc_vtbl;
    impl->IPage_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_page_vtbl;
    impl->IFrame_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_frame_vtbl;
    impl->IFrame2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_frame2_vtbl;
    impl->IFrame3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_frame3_vtbl;
    impl->IFrame5_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_frame5_vtbl;
    impl->IButtonBase_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_btn_vtbl;
    impl->IToggleButton_iface.lpVtbl = (const struct IInspectableVtbl *)(uwp_is_toggle_switch( impl )
        ? uwp_toggle_switch_vtbl : uwp_tbtn_vtbl);
    impl->IPanel_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_panel_vtbl;
    impl->IGrid_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_grid_vtbl;
    impl->IGrid3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_grid3_vtbl;
    impl->IBorder_iface.lpVtbl = (plan_bits & UWP_ECP_RICH_EDIT_BOX)
        ? (const struct IInspectableVtbl *)uwp_richedit2_vtbl
        : (plan_bits & UWP_ECP_INK_CANVAS)
        ? (const struct IInspectableVtbl *)uwp_inkcanvas_vtbl
        : (const struct IInspectableVtbl *)uwp_border_vtbl;
    impl->ITextBlock_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tb_vtbl;
    impl->IParagraph_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_paragraph_vtbl;
    impl->IRun_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_run_vtbl;
    impl->IBinding_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_binding_vtbl;
    impl->IPropertyPath_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_pp_vtbl;
    impl->IRowDefinition_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_rowcol_vtbl;
    impl->IColumnDefinition_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_rowcol_vtbl;
    impl->IStyle_iface.lpVtbl = (plan_bits & UWP_ECP_VISUAL_STATE_EXACT)
        ? (const struct IInspectableVtbl *)uwp_visual_state_vtbl
        : (plan_bits & UWP_ECP_THEME_SHADOW_EXACT)
        ? (const struct IInspectableVtbl *)uwp_theme_shadow_vtbl
        : (impl->class_flags2 & UWP_CF2_NAVVIEW_WINUI)
        ? (const struct IInspectableVtbl *)uwp_winui_navview_vtbl
        : (impl->class_flags & UWP_CF_RECTANGLE)
        ? (const struct IInspectableVtbl *)uwp_rect_vtbl
        : (plan_bits & UWP_ECP_RICH_EDIT_BOX)
        ? (const struct IInspectableVtbl *)uwp_richedit_vtbl
        : (const struct IInspectableVtbl *)uwp_noop_vtbl;
    impl->IDataTemplate_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_data_template_vtbl;
    impl->IDataTemplateSelector_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_dts_vtbl;
    impl->IDataTemplateSelector2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_dts2_vtbl;
    impl->IBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_brush_vtbl;
    impl->ISolidColorBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_scb_vtbl;
    impl->IFlyout_iface.lpVtbl = (impl->class_flags & UWP_CF_TABVIEW)
        ? (const struct IInspectableVtbl *)(xaml_is_winui3() ? uwp_tabview_vtbl : uwp_tabview_vtbl_uwp2)
        : (const struct IInspectableVtbl *)uwp_flyout_vtbl;
    if (impl->class_flags & UWP_CF_TABVIEW)
        WARN( "TabView element %s (%s) vtbl=%s\n", debugstr_w(impl->class_name), debugstr_w(impl->name),
              xaml_is_winui3() ? "winui3" : "uwp2" );
    impl->IFlyout5_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_flyout5_vtbl;
    impl->IMenuFlyout_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_menu_flyout_vtbl;
    impl->IMenuBarItem_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_menubar_item_vtbl;
    impl->flyout_constrain_to_root = TRUE;
    impl->ISelector_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_selector_vtbl;
    if (uwp_is_pivot( impl ))
        impl->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pivot_vtbl;
    else if (uwp_is_pivot_item( impl ))
        impl->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pivot_item_vtbl;
    else if (uwp_is_calendar_date_picker( impl ))
        impl->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cdp_vtbl;
    else
        impl->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_combobox_vtbl;
    impl->IItemsControl_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_items_ctrl_vtbl;
    impl->IStateTrigger_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_state_trigger_vtbl;
    impl->IObservableVector_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_el_obsvec_vtbl;
    impl->IVector_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_el_vec_vtbl;
    impl->IIterable_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_el_iterable_vtbl;
    impl->IVectorView_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_el_vecview_vtbl;
    impl->IScrollViewer_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_sv_vtbl;
    impl->IDesktopWindowXamlSourceNative_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_dwxs_native_vtbl;
    impl->IUIElement7_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui7_vtbl;
    impl->IInputScope_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_input_scope_vtbl;
    impl->IInputScopeName_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_input_scope_name_vtbl;
    impl->IKeyboardAccelerator_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ka_vtbl;
    impl->IXamlUICommand_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_xaml_cmd_vtbl;
    impl->IProgressRing_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_progress_ring_vtbl;
    impl->ICommand_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_icmd_vtbl;
    impl->IMenuFlyoutItem_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_mfi_vtbl;
    impl->IMenuFlyoutItem3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_mfi3_vtbl;
    impl->IToggleMenuFlyoutItem_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tmfi_vtbl;
    impl->IMenuFlyoutSubItem_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_mfsi_vtbl;
    impl->IMenuFlyout2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_mf2_vtbl;
    impl->IUIElement4_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui4_vtbl;
    impl->IUIElement5_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui5_vtbl;
    impl->IUIElement10_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_uie10_vtbl;
    impl->IXamlRoot_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_xaml_root_vtbl;
    impl->IXamlRoot_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_xaml_root_winui_vtbl;
    impl->IButtonWithFlyout_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_button_flyout_vtbl;
    impl->IContentDialog_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cd_vtbl;
    impl->IContentDialog2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cd2_vtbl;
    impl->IContentDialog3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cd3_vtbl;
    impl->ISwapChainPanel_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_scp_vtbl;
    impl->ISwapChainPanelNative2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_scp_native_vtbl;
    impl->ITeachingTip_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_teachingtip_vtbl;
    impl->IAutoSuggestBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_asb_vtbl;
    impl->IAutoSuggestBox2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_asb2_vtbl;
    impl->ISplitView_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_splitview_vtbl;
    impl->ISplitView2_iface.lpVtbl = (const struct IInspectableVtbl *)(uwp_is_combobox( impl )
        ? uwp_combobox6_vtbl : uwp_splitview2_vtbl);
    impl->IEasingFunctionBase_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ease_vtbl;
    impl->IMediaPlayerElement_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_mpe_vtbl;
    impl->IBitmapImage_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_bi_vtbl;
    impl->IBitmapSource_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_bs_vtbl;
    impl->IImage_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_img_vtbl;
    impl->IShape_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_shape_vtbl;
    impl->IXamlCompositionBrushBaseProtected_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_xcbb_prot_vtbl;
    impl->ILoadedImageSurface_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe6_vtbl;
    impl->IFontFamily_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_font_family_vtbl;
    impl->IFontIcon_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_font_icon_vtbl;
    impl->IImageBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_image_brush_vtbl;
    impl->ITileBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tile_brush_vtbl;
    impl->IGradientBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_grad_brush_vtbl;
    impl->ILinearGradientBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_lgb_vtbl;
    impl->IGradientStop_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_grad_stop_vtbl;
    impl->IPathGeometry_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_path_geom_vtbl;
    impl->IPathFigure_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_path_geom_f2_vtbl;
    impl->IRichTextBlock_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_rtb_vtbl;
    impl->ITextBlock2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tb2_vtbl;
    impl->ITextBlock6_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tb6_vtbl;
    impl->IPopup_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_popup_vtbl;
    impl->IPopup2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_popup2_vtbl;
    impl->IPopup3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_popup3_vtbl;
    impl->IStoryboard_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_sb_vtbl;
    impl->IWeakReferenceSource_iface.lpVtbl = &uwp_wrs_vtbl;
    impl->IDispatch_iface.lpVtbl = &uwp_disp_vtbl;
    impl->IReferenceTrackerTarget_iface.lpVtbl = (const IInspectableVtbl *)&uwp_rtt_vtbl;
    impl->IReferenceTracker_iface.lpVtbl = (const IUnknownVtbl *)&uwp_rt_vtbl;
    impl->ITypeInfo_iface.lpVtbl = &uwp_disp_ti_vtbl;

    impl->magic = UWP_ELEM_MAGIC;
    impl->ref = 1;
    impl->outer = outer;
    impl->accel_enabled = TRUE;
    lstrcpynW( impl->class_name, class_name ? class_name : L"Windows.UI.Xaml.FrameworkElement", ARRAY_SIZE(impl->class_name) );
    impl->kind = plan_kind;
    uwp_elem_sync_class_flags( impl );
    if (uwp_is_items_repeater( impl ))
        impl->IViewbox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_items_repeater_vtbl;
    if (!(impl->class_flags2 & UWP_CF2_FRAME))
    {
        impl->IFrame2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_icm_vtbl;
        if (plan_bits & UWP_ECP_TRANSFORM_GROUP)
            impl->IFrame3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_transform_group_vtbl;
        else if (plan_bits & UWP_ECP_MATRIX_TRANSFORM)
            impl->IFrame3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_matrix_transform_vtbl;
        else
            impl->IFrame3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_scale_transform_vtbl;
    }
    else
    {
        impl->IFrame3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_frame_winui_vtbl;
    }
    if (plan_bits & UWP_ECP_LOADED_IMAGE_SURFACE)
        impl->ILoadedImageSurface_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_lis_vtbl;
    if (impl->kind == UWP_KIND_PAGE) __atomic_store_n( &g_last_created_page, impl, __ATOMIC_RELEASE );
    impl->grid_row_span = 1;
    impl->grid_col_span = 1;
    impl->grid_len_type = 2; /* Star */
    impl->grid_len_val = 1.0;
    impl->is_enabled = TRUE;
    impl->is_hit_test_visible = TRUE;
    impl->opacity = 1.0;
    impl->h_align = 3; /* Stretch */
    impl->v_align = 3; /* Stretch */
    impl->font_size = 16.0;
    impl->text_align = 1; /* Left */
    if (uwp_is_hyperlink_button( impl ))
    {
        impl->h_align = 0; /* Left */
        impl->h_content_align = 0;
        impl->has_h_content_align = TRUE;
        impl->padding_l = 12.0;
        impl->padding_r = 12.0;
        impl->padding_t = 5.0;
        impl->padding_b = 6.0;
    }
    impl->text_wrapping = uwp_is_rich_text_block( impl ) ? 2 : 1; /* RichTextBlock defaults to Wrap */
    impl->hovered_dropdown_idx = -1;
    g_layout_dirty = TRUE;
    if (impl->kind != UWP_KIND_BRUSH && impl->kind != UWP_KIND_STYLE &&
        impl->kind != UWP_KIND_RESOURCE_DICT && impl->kind != UWP_KIND_COLOR &&
        impl->kind != UWP_KIND_ROW_DEF && impl->kind != UWP_KIND_COL_DEF &&
        impl->kind != UWP_KIND_DEFERRED && impl->kind != UWP_KIND_ACCELERATOR &&
        impl->kind != UWP_KIND_XAML_COMMAND)
        xaml_create_dcomp_visual( &impl->visual );

    register_uwp_elem( impl );
    if (g_tls_elem_create.prov_depth > 0)
    {
        if (!g_tls_elem_create.prov_first)
            g_tls_elem_create.prov_first = impl;
        if (!g_tls_elem_create.prov_uc && (impl->kind == UWP_KIND_USER_CONTROL || impl->kind == UWP_KIND_PAGE))
            g_tls_elem_create.prov_uc = impl;
    }

    if (inner)
    {
        *inner = &impl->nondelegating_iface;
        if (outer)
        {
            impl->delegating = TRUE;
            if (*(void **)outer)
            {
                TRACE( "uwp_element_create(%s) AddRef(outer=%p) *outer=%p\n", debugstr_w(class_name), outer, *(void **)outer );
                IInspectable_AddRef( outer );
            }
        }
        else
            InterlockedIncrement( &impl->ref );
        TRACE( "uwp_element_create(%s): outer=%p inner=%p delegating=%d\n",
               debugstr_w(class_name), outer, *inner, impl->delegating );
    }
    if (impl->kind == UWP_KIND_FRAME)
        *instance = &impl->IFrame_iface;
    else if (impl->kind == UWP_KIND_GRID || impl->kind == UWP_KIND_STACK_PANEL)
        *instance = &impl->IGrid_iface;
    else if (impl->kind == UWP_KIND_BORDER)
        *instance = &impl->IBorder_iface;
    else if (impl->kind == UWP_KIND_BUTTON)
        *instance = &impl->IButtonBase_iface;
    else if (impl->kind == UWP_KIND_TOGGLE_BUTTON)
        *instance = &impl->IToggleButton_iface;
    else if (impl->kind == UWP_KIND_TEXT_BLOCK)
        *instance = &impl->ITextBlock_iface;
    else if (impl->kind == UWP_KIND_ROW_DEF)
        *instance = &impl->IRowDefinition_iface;
    else if (impl->kind == UWP_KIND_COL_DEF)
        *instance = &impl->IColumnDefinition_iface;
    else if (impl->kind == UWP_KIND_USER_CONTROL)
        *instance = &impl->IUserControl_iface;
    else if (impl->kind == UWP_KIND_CONTENT_CONTROL || impl->kind == UWP_KIND_PAGE)
        *instance = &impl->IContentControl_iface;
    else if (impl->kind == UWP_KIND_ACCELERATOR || uwp_is_accelerator( impl ))
        *instance = &impl->IKeyboardAccelerator_iface;
    else if (impl->kind == UWP_KIND_XAML_COMMAND || (impl->class_flags2 & UWP_CF2_XAML_UICOMMAND))
        *instance = &impl->IXamlUICommand_iface;
    else if (impl->class_flags2 & UWP_CF2_FLYOUT_ITEM)
        *instance = &impl->IMenuFlyoutItem_iface;
    else if (impl->class_flags2 & UWP_CF2_CONTENT_DIALOG)
        *instance = &impl->IContentDialog_iface;
    else if (impl->class_flags2 & UWP_CF2_DISPATCHER_TIMER)
        *instance = &impl->IInspectable_iface;
    else if (plan_bits & UWP_ECP_MENU_FLYOUT_CLASS)
        *instance = &impl->IMenuFlyout_iface;
    else if ((plan_bits & (UWP_ECP_BITMAP_ICON_SOURCE | UWP_ECP_ICON_SOURCE_ELEMENT)) ||
             (impl->class_flags2 & (UWP_CF2_BINDING | UWP_CF2_REL_SOURCE | UWP_CF2_SYMBOL_ICON_EXACT)))
        *instance = &impl->IStyle_iface;
    else
        *instance = &impl->IFrameworkElement_iface;

    return S_OK;
}

/* test hook: UWP-system element creation (XBF executor path) for face-vtbl
 * tests; element_create_typed covers the winui xaml_element system only. */
HRESULT WINAPI uwp_element_create_typed( const WCHAR *class_name, void **instance )
{
    return uwp_element_create( class_name, NULL, NULL, instance );
}

/* test-only baseline lock hook: pins the compile-time element layout and the
 * dispatch-layer QI counters so the winrt_object migration cannot shift hot
 * fields or counter semantics unnoticed. */
void WINAPI uwp_test_xaml_baseline( UINT64 *out )
{
    if (!out) return;
    out[0] = sizeof(struct uwp_element);
    out[1] = offsetof( struct uwp_element, nondelegating_iface );
    out[2] = offsetof( struct uwp_element, outer );
    out[3] = offsetof( struct uwp_element, name_id );
    out[4] = offsetof( struct uwp_element, name_flags );
    out[5] = offsetof( struct uwp_element, IUIElementProtected_iface );
    out[6] = offsetof( struct uwp_element, protected_cursor );
    out[7] = xaml_dispatch_stats.xaml_qi_calls;
    out[8] = xaml_dispatch_stats.xaml_qi_inline_hits;
    out[9] = xaml_dispatch_stats.xaml_qi_generic_hits;
    out[10] = xaml_dispatch_stats.xaml_qi_misses;
}
C_ASSERT(sizeof(struct uwp_element) <= 2624);






