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

void uwp_elem_sync_class_flags( struct uwp_element *el )
{
    const WCHAR *cls, *dsk;
    UINT64 flags = 0;
    UINT64 flags2 = 0;

    if (!el) return;
    cls = el->class_name;
    dsk = uwp_elem_default_style_key_name( el );

    if (wcsstr( cls, L"AutoSuggestBox" ))
    {
        flags |= UWP_CF_AUTO_SUGGEST_BOX;
        if (!wcscmp( cls, L"Windows.UI.Xaml.Controls.AutoSuggestBox" ) ||
            !wcscmp( cls, L"Microsoft.UI.Xaml.Controls.AutoSuggestBox" ))
            flags |= UWP_CF_AUTO_SUGGEST_BOX_EXACT;
    }
    if (wcsstr( cls, L"TextBox" )) flags |= UWP_CF_TEXT_BOX;
    if (wcsstr( cls, L"ItemsRepeater" )) flags |= UWP_CF_ITEMS_REPEATER;
    if (wcsstr( cls, L"ResponsiveItemsRepeaterList" )) flags |= UWP_CF_RESP_ITEMS_REPEATER_LIST;
    if (wcsstr( cls, L"ScrollViewer" )) flags |= UWP_CF_SCROLL_VIEWER;
    if (wcsstr( cls, L"ComboBox" ) && !wcsstr( cls, L"ComboBoxItem" )) flags |= UWP_CF_COMBOBOX;
    if (!wcscmp( cls, L"Microsoft.UI.Xaml.Controls.NavigationView" ) ||
        !wcscmp( cls, L"Windows.UI.Xaml.Controls.NavigationView" ) ||
        !wcscmp( dsk, L"Microsoft.UI.Xaml.Controls.NavigationView" ) ||
        !wcscmp( dsk, L"Windows.UI.Xaml.Controls.NavigationView" ))
        flags |= UWP_CF_NAV_VIEW;
    if (wcsstr( cls, L"NavigationView" )) flags |= UWP_CF_NAV_VIEW_ANY;
    if (wcsstr( cls, L"NavigationViewItem" ) || wcsstr( dsk, L"NavigationViewItem" ))
        flags |= UWP_CF_NAV_ITEM;
    if (wcsstr( cls, L"NavigationViewItemHeader" ) || wcsstr( dsk, L"NavigationViewItemHeader" ))
        flags |= UWP_CF_NAV_HEADER;
    if (wcsstr( cls, L"NavigationViewItemSeparator" ) || wcsstr( dsk, L"NavigationViewItemSeparator" ))
        flags |= UWP_CF_NAV_SEPARATOR;
    if (wcsstr( cls, L"ListView" )) flags |= UWP_CF_LISTVIEW;
    if (wcsstr( cls, L"GridView" )) flags |= UWP_CF_GRIDVIEW;
    if (wcsstr( cls, L"Item" )) flags |= UWP_CF_HAS_ITEM;
    if (wcsstr( cls, L"TeachingTip" )) flags |= UWP_CF_TEACHING_TIP;
    if (wcsstr( cls, L"MenuBarItem" ))
        flags |= UWP_CF_MENUBAR_ITEM;
    else if (wcsstr( cls, L"MenuBar" ))
        flags |= UWP_CF_MENUBAR;
    if (wcsstr( cls, L"FontIcon" )) flags |= UWP_CF_FONT_ICON;
    if (wcsstr( cls, L"SymbolIcon" )) flags |= UWP_CF_SYMBOL_ICON;
    if (wcsstr( cls, L"PivotItem" ))
        flags |= UWP_CF_PIVOT_ITEM;
    else if (wcsstr( cls, L"Pivot" ))
        flags |= UWP_CF_PIVOT;
    if (wcsstr( cls, L"RadioButtons" ) || wcsstr( uwp_elem_default_style_key_name( el ), L"RadioButtons" ))
        flags |= UWP_CF_RADIO_BUTTON;
    if (wcsstr( cls, L"ToggleButton" )) flags |= UWP_CF_TOGGLE_BUTTON;
    if (wcsstr( cls, L"RadioMenuFlyoutItem" )) flags |= UWP_CF_RADIO_MENU_ITEM;
    if (wcsstr( cls, L"ToggleMenuFlyoutItem" )) flags |= UWP_CF_TOGGLE_MENU_ITEM;
    if (wcsstr( cls, L"MenuFlyoutItem" )) flags |= UWP_CF_MENU_FLYOUT_ITEM;
    if (wcsstr( cls, L"MenuFlyoutSubItem" )) flags |= UWP_CF_MENU_FLYOUT_SUB_ITEM;
    if (wcsstr( cls, L"DropDownButton" )) flags |= UWP_CF_DROP_DOWN_BUTTON;
    if (wcsstr( cls, L"InfoBadge" )) flags |= UWP_CF_INFO_BADGE;
    if (wcsstr( cls, L"Flyout" )) flags |= UWP_CF_FLYOUT;
    if (wcsstr( cls, L"TabView" ) && !wcsstr( cls, L"TabViewItem" ) && !wcsstr( cls, L"TabViewListView" )) flags |= UWP_CF_TABVIEW;
    if (wcsstr( cls, L"ToolTip" )) flags |= UWP_CF_TOOLTIP;
    if (wcsstr( cls, L"Separator" )) flags |= UWP_CF_SEPARATOR;
    if (wcsstr( cls, L"Accelerator" )) flags |= UWP_CF_ACCELERATOR;
    if (wcsstr( cls, L"Template" )) flags |= UWP_CF_TEMPLATE;
    if (wcsstr( cls, L"RichTextBlock" )) flags |= UWP_CF_RICH_TEXT_BLOCK;
    if (wcsstr( cls, L"ConstrainedBox" )) flags |= UWP_CF_CONSTRAINED_BOX;
    if (wcsstr( cls, L"ListBox" )) flags |= UWP_CF_LISTBOX;
    if (wcsstr( cls, L"ItemsControl" )) flags |= UWP_CF_ITEMS_CONTROL;
    if (wcsstr( cls, L"Paragraph" )) flags |= UWP_CF_PARAGRAPH;
    if (wcsstr( cls, L"LineBreak" )) flags |= UWP_CF_LINE_BREAK;
    if (wcsstr( cls, L"Run" )) flags |= UWP_CF_RUN;
    if (wcsstr( cls, L"Span" )) flags |= UWP_CF_SPAN;
    if (wcsstr( cls, L"Inline" )) flags |= UWP_CF_INLINE;
    if (wcsstr( cls, L"AppTitleBar" )) flags |= UWP_CF_APP_TITLE_BAR;
    if (wcsstr( cls, L"MediaPlayerElement" )) flags |= UWP_CF_MEDIA_PLAYER;
    if (wcsstr( cls, L"ProgressBar" )) flags |= UWP_CF_PROGRESS_BAR;
    if (wcsstr( cls, L"Rectangle" )) flags |= UWP_CF_RECTANGLE;
    if (wcsstr( cls, L"Ellipse" )) flags |= UWP_CF_ELLIPSE;
    if (wcsstr( cls, L"Brush" )) flags |= UWP_CF_BRUSH;
    if (wcsstr( cls, L"FlipView" )) flags |= UWP_CF_FLIPVIEW;
    if (wcsstr( cls, L"ContentPresenter" )) flags |= UWP_CF_CONTENT_PRESENTER;
    if (wcsstr( cls, L"Storyboard" )) flags |= UWP_CF_STORYBOARD;
    if (!wcsncmp( cls, L"Microsoft.UI.Xaml.", 18 )) flags |= UWP_CF_WINUI_PREFIX;
    if (!wcsncmp( cls, L"Windows.UI.Xaml.", 16 )) flags |= UWP_CF_UWP_PREFIX;
    if (!wcscmp( cls, L"Windows.UI.Xaml.DataTemplate" )) flags |= UWP_CF_DATA_TEMPLATE;

    if (wcsstr( cls, L"TemplateSelector" )) flags2 |= UWP_CF2_TEMPLATE_SELECTOR;
    if (wcsstr( cls, L".Controls.Frame" ) || wcsstr( cls, L".Controls.ContentFrame" )) flags2 |= UWP_CF2_FRAME;
    if (wcsstr( cls, L"NavigationTransitionInfo" )) flags2 |= UWP_CF2_NAV_TRANSITION;
    if (wcsstr( cls, L"Image" )) flags2 |= UWP_CF2_IMAGE;
    if (wcsstr( cls, L"Ease" ) || wcsstr( cls, L"EasingFunction" )) flags2 |= UWP_CF2_EASE;
    if (!wcscmp( cls, L"Microsoft.UI.Xaml.Controls.NavigationView" )) flags2 |= UWP_CF2_NAVVIEW_WINUI;
    if (!wcscmp( cls, L"Microsoft.UI.Xaml.Controls.NavigationViewItem" )) flags2 |= UWP_CF2_NAVVIEW_ITEM_WINUI;
    if (wcsstr( cls, L"Grid" )) flags2 |= UWP_CF2_GRID;
    if (!wcscmp( cls, L"Windows.UI.Xaml.VisualState" )) flags2 |= UWP_CF2_VISUAL_STATE;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Data.Binding" ) ||
        !wcscmp( cls, L"Microsoft.UI.Xaml.Data.Binding" )) flags2 |= UWP_CF2_BINDING;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Data.TemplateBinding" )) flags2 |= UWP_CF2_TEMPLATE_BINDING;
    if (!wcscmp( cls, L"Windows.UI.Xaml.NullExtension" )) flags2 |= UWP_CF2_NULL_EXT;
    if (wcsstr( cls, L"GradientStop" )) flags2 |= UWP_CF2_GRADIENT_STOP;
    if (wcsstr( cls, L"LinearGradientBrush" )) flags2 |= UWP_CF2_LINEAR_GRADIENT;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Controls.Flyout" )) flags2 |= UWP_CF2_FLYOUT_EXACT;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Controls.MenuFlyout" )) flags2 |= UWP_CF2_MENU_FLYOUT_EXACT;
    if (!wcscmp( cls, L"Microsoft.UI.Xaml.Controls.CommandBarFlyout" )) flags2 |= UWP_CF2_CMDBAR_FLYOUT_EXACT;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Documents.Hyperlink" )) flags2 |= UWP_CF2_HYPERLINK_EXACT;
    if (wcsstr( cls, L".Controls.NavigationViewItem" ) && !wcsstr( cls, L"ViewItemInvoked" ))
        flags2 |= UWP_CF2_NAV_VIEW_ITEM_CTRL;
    if (wcsstr( cls, L".Controls.NavigationView" )) flags2 |= UWP_CF2_NAV_VIEW_CTRL;
    if (wcsstr( cls, L"DesktopWindowXamlSource" )) flags2 |= UWP_CF2_DWS_HOST;
    if (wcsstr( cls, L"LoadedImageSurface" )) flags2 |= UWP_CF2_LOADED_IMAGE_SURF;
    if (wcsstr( cls, L"Collection" )) flags2 |= UWP_CF2_COLLECTION;
    if (wcsstr( cls, L"AnimationSet" )) flags2 |= UWP_CF2_ANIMATION_SET;
    if (wcsstr( cls, L"XamlUICommand" )) flags2 |= UWP_CF2_XAML_UICOMMAND;
    if (wcsstr( cls, L"FlyoutItem" )) flags2 |= UWP_CF2_FLYOUT_ITEM;
    if (wcsstr( cls, L"ContentDialog" )) flags2 |= UWP_CF2_CONTENT_DIALOG;
    if (!wcscmp( cls, L"Windows.UI.Xaml.DispatcherTimer" ) ||
        !wcscmp( cls, L"Microsoft.UI.Xaml.DispatcherTimer" )) flags2 |= UWP_CF2_DISPATCHER_TIMER;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Data.RelativeSource" )) flags2 |= UWP_CF2_REL_SOURCE;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Controls.SymbolIcon" )) flags2 |= UWP_CF2_SYMBOL_ICON_EXACT;
    if (wcsstr( cls, L"CircleEase" )) flags2 |= UWP_CF2_CIRCLE_EASE;
    if (wcsstr( cls, L"ExponentialEase" )) flags2 |= UWP_CF2_EXP_EASE;
    if (wcsstr( cls, L"PowerEase" )) flags2 |= UWP_CF2_POWER_EASE;
    if (wcsstr( cls, L"SineEase" )) flags2 |= UWP_CF2_SINE_EASE;
    if (wcsstr( cls, L"QuadraticEase" )) flags2 |= UWP_CF2_QUAD_EASE;
    if (wcsstr( cls, L"CubicEase" )) flags2 |= UWP_CF2_CUBIC_EASE;
    if (wcsstr( cls, L"QuarticEase" )) flags2 |= UWP_CF2_QUARTIC_EASE;
    if (wcsstr( cls, L"QuinticEase" )) flags2 |= UWP_CF2_QUINTIC_EASE;
    if (wcsstr( cls, L"CalendarDatePicker" ) && !wcsstr( cls, L"AutomationPeer" ) && !wcsstr( cls, L"EventArgs" ))
        flags2 |= UWP_CF2_CALENDAR_DATE_PICKER;
    if (!wcscmp( cls, L"Microsoft.UI.Xaml.Controls.Expander" ) ||
        !wcscmp( cls, L"Windows.UI.Xaml.Controls.Expander" ))
        flags2 |= UWP_CF2_EXPANDER;
    if (wcsstr( cls, L"ToggleSwitch" ) && !wcsstr( cls, L"TemplateSettings" ) && !wcsstr( cls, L"AutomationPeer" ))
        flags2 |= UWP_CF2_TOGGLE_SWITCH;
    if (!wcscmp( cls, L"Windows.UI.Xaml.Controls.HyperlinkButton" ))
        flags2 |= UWP_CF2_HYPERLINK_BTN;

    el->class_flags = flags | (el->class_flags & (UWP_CF_FONT_ICON | UWP_CF_SYMBOL_ICON | UWP_CF_COMBOBOX |
                                                  UWP_CF_LISTVIEW | UWP_CF_GRIDVIEW | UWP_CF_ITEMS_CONTROL |
                                                  UWP_CF_FLIPVIEW | UWP_CF_SCROLL_VIEWER | UWP_CF_TEXT_BOX |
                                                  UWP_CF_RADIO_BUTTON | UWP_CF_MEDIA_PLAYER | UWP_CF_PROGRESS_BAR |
                                                  UWP_CF_RICH_TEXT_BLOCK));
    el->class_flags2 = flags2 | (el->class_flags2 & (UWP_CF2_EXPANDER | UWP_CF2_TOGGLE_SWITCH |
                                                     UWP_CF2_HYPERLINK_BTN | UWP_CF2_CALENDAR_DATE_PICKER));

    if (uwp_is_pivot( el ))
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pivot_vtbl;
    else if (uwp_is_pivot_item( el ))
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_pivot_item_vtbl;
    else if (uwp_is_calendar_date_picker( el ))
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cdp_vtbl;
    else
        el->IComboBox_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_combobox_vtbl;

    if (wcsstr( cls, L"AdaptiveTrigger" ))
        el->IStateTriggerPub_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_adaptive_trigger_vtbl;
    else
        el->IStateTriggerPub_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_state_trigger_pub_vtbl;

    el->IToggleButton_iface.lpVtbl = (const struct IInspectableVtbl *)(uwp_is_toggle_switch( el )
        ? uwp_toggle_switch_vtbl : uwp_tbtn_vtbl);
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
    if (*dst && !wcsncmp( *dst, src, len ) && (*dst)[len] == 0)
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

struct uwp_element *uwp_elem_from_any( void *ptr )
{
    struct uwp_element *el;
    const void *vtbl;
    void *self_iface = NULL;
    void *inner = NULL;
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
    vtbl = *(const void **)ptr;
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

    /* .NET Native hands us __ComObject RCWs that answer QI from their own
     * projection table (only IUnknown): unwrap get_Inner (slot 6) /
     * get_InnerIUnknown (slot 7) to reach our CCW face, then resolve that.
     * Only when the SELF identity QI failed (i.e. ptr is a foreign RCW). */
    if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ptr, &IID_UWP_ELEM_SELF, &self_iface )) && self_iface)
    {
        el = uwp_elem_lookup_direct( self_iface );
        IUnknown_Release( (IUnknown *)self_iface );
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
        if ((SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ptr, &IID_IPropertyValue_g, &pv_iface )) && pv_iface) ||
            (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ptr, &IID_IResourceDictionary_UWP, &pv_iface )) && pv_iface) ||
            (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ptr, &IID_IResourceDictionary_WinUI, &pv_iface )) && pv_iface))
        {
            IUnknown_Release( (IUnknown *)pv_iface );
            uwp_neg_cache_store( ptr, vtbl );
            return NULL;
        }
        /* If ptr answers IUIElement, resolve directly via IID_UWP_ELEM_SELF or table without probing vtbl[6] */
        if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ptr, &IID_IUIElement_UWP, &ui_iface )) && ui_iface)
        {
            el = uwp_elem_lookup_direct( ui_iface );
            if (!el && SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ui_iface, &IID_UWP_ELEM_SELF, &self_iface )) && self_iface)
            {
                el = uwp_elem_lookup_direct( self_iface );
                IUnknown_Release( (IUnknown *)self_iface );
            }
            IUnknown_Release( (IUnknown *)ui_iface );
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
        else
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
                if (FAILED(IUnknown_QueryInterface( (IUnknown *)inner, &IID_UWP_ELEM_SELF, &id )) || !id)
                {
                    IUnknown_Release( (IUnknown *)inner );
                }
                else
                {
                    el = uwp_elem_lookup_direct( id );
                    IUnknown_Release( (IUnknown *)id );
                    if (!el) el = uwp_elem_lookup_direct( inner );
                    IUnknown_Release( (IUnknown *)inner );
                    if (el) return el;
                }
            }
        }
    }
    /* Fallback: Try QI for IID_IDependencyObject_UWP to unwrap MCG RCW/CCW */
    {
        void *do_iface = NULL;
        if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)ptr, &IID_IDependencyObject_UWP, &do_iface )) && do_iface)
        {
            int k;
            el = uwp_elem_lookup_direct( do_iface );
            /* RCW may return its own projected face; probe all our faces on it */
            for (k = 0; !el && k < 5; k++)
            {
                void *cand = NULL;
                static const GUID *iids[5] = { &IID_UWP_ELEM_SELF, &IID_IUIElement_UWP,
                    &IID_IFrameworkElement_UWP, &IID_IControl_UWP, &IID_IColumnDefinition_UWP };
                if (SUCCEEDED(IUnknown_QueryInterface( (IUnknown *)do_iface, iids[k], &cand )) && cand)
                {
                    el = uwp_elem_lookup_direct( cand );
                    IUnknown_Release( (IUnknown *)cand );
                }
            }
            IUnknown_Release( (IUnknown *)do_iface );
            if (el) return el;
            TRACE( "uwp_elem_from_any: MISS ptr=%p do_iface=%p cnt=%d\n", ptr, do_iface, g_all_uwp_elem_cnt );
        }
    }
    uwp_neg_cache_store( ptr, vtbl );
    return NULL;
}

HWND g_island_hwnds[16];
int g_island_hwnd_cnt = 0;

void uwp_invalidate_paint_only( void )
{
    g_paint_dirty = TRUE;
    if (g_island_hwnd_cnt > 0)
    {
        int i;
        for (i = 0; i < g_island_hwnd_cnt; i++)
        {
            if (g_island_hwnds[i] && IsWindow( g_island_hwnds[i] ) && IsWindowVisible( g_island_hwnds[i] ))
                InvalidateRect( g_island_hwnds[i], NULL, FALSE );
        }
        return;
    }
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
    struct uwp_element *impl = uwp_elem_from_any( iface );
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
    if (impl->outer && *(void **)impl->outer)
    {
        HRESULT hr = E_NOINTERFACE;
        BOOL faulted = FALSE;
        __TRY
        {
            hr = IInspectable_QueryInterface( impl->outer, iid, out );
        }
        __EXCEPT_ALL
        {
            faulted = TRUE;
        }
        __ENDTRY;
        if (!faulted) return hr;
        WARN( "uwp_sub_QI: outer=%p FAULTED on %s (%s), falling back to inner\n",
             impl->outer, debugstr_w(impl->class_name), debugstr_w(impl->name) );
        impl->outer = NULL;
        impl->delegating = FALSE;
    }
    return uwp_nondelegating_QueryInterface( &impl->nondelegating_iface, iid, out );
}

ULONG WINAPI uwp_sub_AddRef( IInspectable *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return 1;
    if (impl->delegating && impl->outer)
        return IInspectable_AddRef( impl->outer );
    return uwp_nondelegating_AddRef( &impl->nondelegating_iface );
}

ULONG WINAPI uwp_sub_Release( IInspectable *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return 1;
    if (impl->delegating && impl->outer)
        return IInspectable_Release( impl->outer );
    return uwp_nondelegating_Release( &impl->nondelegating_iface );
}

HRESULT WINAPI uwp_sub_GetIids( IInspectable *iface, ULONG *count, IID **iids )
{
    if (count) *count = 0;
    if (iids) *iids = NULL;
    return S_OK;
}

static HRESULT WINAPI uwp_nondelegating_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, nondelegating_iface );
    const WCHAR *cls = (impl && impl->class_name[0]) ? impl->class_name : L"Windows.UI.Xaml.FrameworkElement";
    return WindowsCreateString( cls, wcslen(cls), name );
}

HRESULT WINAPI uwp_sub_GetRuntimeClassName( IInspectable *iface, HSTRING *name )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    const WCHAR *cls;
    if (impl && impl->outer && iface != &impl->nondelegating_iface)
        return IInspectable_GetRuntimeClassName( impl->outer, name );
    cls = (impl && impl->class_name[0]) ? impl->class_name : L"Windows.UI.Xaml.FrameworkElement";
    return WindowsCreateString( cls, wcslen(cls), name );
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
    if (impl->default_style_key) IInspectable_Release( impl->default_style_key );
    if (impl->items_source) IInspectable_Release( impl->items_source );
    if (impl->item_template) IInspectable_Release( impl->item_template );
    if (impl->item_template_selector) IInspectable_Release( impl->item_template_selector );
    if (impl->bg_brush) IInspectable_Release( impl->bg_brush );
    if (impl->fill_brush) IInspectable_Release( impl->fill_brush );
    if (impl->comp_brush) IInspectable_Release( impl->comp_brush );
    if (impl->ecp_visual) IInspectable_Release( impl->ecp_visual );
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

HRESULT uwp_frame_navigate_impl( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result );
static HRESULT WINAPI uwp_frame_Navigate( void *iface, void *type_name_ptr, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, NULL, NULL, result );
}
HRESULT WINAPI uwp_frame2_Navigate( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, param, transition_info, result );
}

static HRESULT WINAPI uwp_frame_add_Navigated( void *iface, void *handler, EventRegistrationToken *token )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_event_bag *ev;
    if (!impl) return E_NOINTERFACE;
    ev = uwp_elem_ensure_events( impl );
    if (!ev) return E_OUTOFMEMORY;
    TRACE( "uwp_frame_add_Navigated on %s (%s) handler=%p\n",
           debugstr_w(impl->class_name), debugstr_w(impl->name), handler );
    return xaml_event_registry_add( &ev->frame_navigated_reg, handler, token );
}
static HRESULT WINAPI uwp_frame_remove_Navigated( void *iface, EventRegistrationToken token )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    if (!impl) return E_NOINTERFACE;
    if (!impl->events) return S_OK;
    return xaml_event_registry_remove( &impl->events->frame_navigated_reg, token );
}

static HRESULT WINAPI uwp_frame_get_CacheSize( void *iface, INT32 *out )
{
    if (out) *out = 10;
    return S_OK;
}
static HRESULT WINAPI uwp_frame_get_CanGoBack( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int sz = 0;
    if (impl && impl->nav && impl->nav->back_stack) uwp_vec_get_Size( impl->nav->back_stack, &sz );
    if (out) *out = sz > 0 ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_frame_get_CanGoForward( void *iface, boolean *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int sz = 0;
    if (impl && impl->nav && impl->nav->forward_stack) uwp_vec_get_Size( impl->nav->forward_stack, &sz );
    if (out) *out = sz > 0 ? TRUE : FALSE;
    return S_OK;
}
static HRESULT WINAPI uwp_frame_get_SourcePageType( void *iface, TypeName *out )
{
    if (out) { out->Name = NULL; out->Kind = 0; }
    return S_OK;
}
static HRESULT WINAPI uwp_frame_get_BackStackDepth( void *iface, INT32 *out )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    unsigned int sz = 0;
    if (impl && impl->nav && impl->nav->back_stack) uwp_vec_get_Size( impl->nav->back_stack, &sz );
    if (out) *out = (INT32)sz;
    return S_OK;
}

HRESULT WINAPI uwp_frame_GoBack( void *iface )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    struct uwp_vec_view *v;
    IInspectable *prev_entry;
    struct uwp_nav_event_args *prev_nea;
    IInspectable *prev_page = NULL;
    struct uwp_element *page_el;

    if (!impl || !impl->nav || !impl->nav->back_stack) return S_OK;
    v = CONTAINING_RECORD( impl->nav->back_stack, struct uwp_vec_view, IInspectable_iface );
    TRACE( "uwp_frame_GoBack: impl=%p (%s) count=%u\n", impl, debugstr_w(impl->name), v->count );
    if (v->count == 0) return S_OK;

    prev_entry = v->items[v->count - 1];
    v->items[--v->count] = NULL;
    if (!prev_entry) return S_OK;

    prev_nea = CONTAINING_RECORD( prev_entry, struct uwp_nav_event_args, INavigationEventArgs_iface );
    prev_page = prev_nea->content;
    if (prev_page)
    {
        struct uwp_nav_event_args *back_nea = uwp_nav_event_args_create(
            prev_nea->content, prev_nea->parameter, &prev_nea->source_page_type, prev_nea->transition_info );
        if (back_nea) back_nea->nav_mode = 1; /* NavigationMode_Back */
        if (impl->nav->nav_args_item) uwp_nea_Release( impl->nav->nav_args_item );
        impl->nav->nav_args_item = back_nea ? &back_nea->INavigationEventArgs_iface : NULL;
        if (impl->nav->nav_args_item) IInspectable_AddRef( impl->nav->nav_args_item );
        if (impl->content) IInspectable_Release( impl->content );
        impl->content = prev_page;
        IInspectable_AddRef( prev_page );
        impl->in_visual_tree = TRUE;
        page_el = uwp_elem_from_any( prev_page );
        if (page_el)
        {
            page_el->parent = impl;
            page_el->in_visual_tree = TRUE;
            g_navigated_page_el = page_el;
        }
        if (page_el && page_el->outer && back_nea)
        {
            void *page_ovr = NULL;
            if (SUCCEEDED(IInspectable_QueryInterface( page_el->outer, &IID_IPageOverrides_UWP, &page_ovr )) && page_ovr)
            {
                const struct abi_page_overrides *po = (const struct abi_page_overrides *)page_ovr;
                __TRY { if (po->lpVtbl->OnNavigatedTo) po->lpVtbl->OnNavigatedTo( page_ovr, &back_nea->INavigationEventArgs_iface ); }
                __EXCEPT_ALL { WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() ); }
                __ENDTRY;
                IUnknown_Release( (IUnknown *)page_ovr );
            }
        }
        if (UWP_EV_ANY( impl, frame_navigated_reg ) && back_nea)
        {
            IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
            uwp_fire_event_registry( &impl->events->frame_navigated_reg, sender,
                                     &back_nea->INavigationEventArgs_iface, "Frame::GoBack" );
        }
        if (back_nea) uwp_nea_Release( &back_nea->INavigationEventArgs_iface );
        g_layout_dirty = TRUE;
        xaml_window_present_current();
    }
    uwp_nea_Release( prev_entry );
    return S_OK;
}

static HRESULT WINAPI uwp_frame_NavigateWithParam( void *iface, void *type_name_ptr, void *param, boolean *result );

static const void *uwp_frame_vtbl[48] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_frame_get_CacheSize,
    [7] = uwp_generic_noop,        /* put_CacheSize */
    [8] = uwp_frame_get_CanGoBack,
    [9] = uwp_frame_get_CanGoForward,
    [10] = uwp_frame_get_SourcePageType, /* get_CurrentSourcePageType */
    [11] = uwp_frame_get_SourcePageType, /* get_SourcePageType */
    [12] = uwp_generic_noop,       /* put_SourcePageType */
    [13] = uwp_frame_get_BackStackDepth,
    [14] = uwp_frame_add_Navigated,
    [15] = uwp_frame_remove_Navigated,
    [16] = uwp_ui_event_add,       /* add_Navigating */
    [17] = uwp_generic_noop,       /* remove_Navigating */
    [18] = uwp_ui_event_add,       /* add_NavigationFailed */
    [19] = uwp_generic_noop,       /* remove_NavigationFailed */
    [20] = uwp_ui_event_add,       /* add_NavigationStopped */
    [21] = uwp_generic_noop,       /* remove_NavigationStopped */
    [22] = uwp_frame_GoBack,       /* GoBack */
    [23] = uwp_frame_Navigate,
    [24] = uwp_frame_NavigateWithParam,
    [25 ... 47] = uwp_generic_noop,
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


static HRESULT WINAPI uwp_scp_get_CompositionScaleX( void *iface, float *val )
{
    if (val) *val = 1.0f;
    return S_OK;
}
static HRESULT WINAPI uwp_scp_get_CompositionScaleY( void *iface, float *val )
{
    if (val) *val = 1.0f;
    return S_OK;
}
static const GUID IID_ICoreInputSourceBase_UWP =
    { 0x9f488807, 0x4580, 0x4be8, { 0xbe, 0x68, 0x92, 0xa9, 0x31, 0x17, 0x13, 0xbb } };
static const GUID IID_ICorePointerInputSource_UWP =
    { 0xbbf1bb18, 0xe47a, 0x48eb, { 0x88, 0x07, 0xf8, 0xf8, 0xd3, 0xea, 0x45, 0x51 } };
static const GUID IID_ICorePointerInputSource2_UWP =
    { 0xd70370ba, 0x1953, 0x4271, { 0xb8, 0x65, 0x72, 0x77, 0x0c, 0x92, 0x7d, 0x03 } };

#define CIIS_MAX_HANDLERS 16
#define CIIS_MAX_SOURCES  16

struct core_ind_input_source
{
    const void **lpVtbl_base;
    const void **lpVtbl_ptr;
    const void **lpVtbl_ptr2;
    LONG ref;
    LONG next_token;
    boolean input_enabled;
    boolean has_capture;
    float last_x;
    float last_y;
    void *handlers[7][CIIS_MAX_HANDLERS];
    INT64 tokens[7][CIIS_MAX_HANDLERS];
};

static CRITICAL_SECTION g_ciis_cs = { NULL, -1, 0, 0, 0, 0 };
static struct core_ind_input_source *g_ciis_sources[CIIS_MAX_SOURCES];

static inline struct core_ind_input_source *ciis_from_base( void *iface )
{ return CONTAINING_RECORD( iface, struct core_ind_input_source, lpVtbl_base ); }
static inline struct core_ind_input_source *ciis_from_ptr( void *iface )
{ return CONTAINING_RECORD( iface, struct core_ind_input_source, lpVtbl_ptr ); }
static inline struct core_ind_input_source *ciis_from_ptr2( void *iface )
{ return CONTAINING_RECORD( iface, struct core_ind_input_source, lpVtbl_ptr2 ); }

static HRESULT WINAPI ciis_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct core_ind_input_source *impl = ciis_from_base( iface );
    if (!out) return E_POINTER;
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ) ||
        IsEqualGUID( iid, &IID_IAgileObject ) || IsEqualGUID( iid, &IID_ICoreInputSourceBase_UWP ))
    {
        InterlockedIncrement( &impl->ref );
        *out = &impl->lpVtbl_base;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICorePointerInputSource_UWP ))
    {
        InterlockedIncrement( &impl->ref );
        *out = &impl->lpVtbl_ptr;
        return S_OK;
    }
    if (IsEqualGUID( iid, &IID_ICorePointerInputSource2_UWP ))
    {
        InterlockedIncrement( &impl->ref );
        *out = &impl->lpVtbl_ptr2;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI ciis_AddRef( void *iface )
{ return InterlockedIncrement( &ciis_from_base( iface )->ref ); }
static ULONG WINAPI ciis_Release( void *iface )
{
    struct core_ind_input_source *impl = ciis_from_base( iface );
    ULONG r = InterlockedDecrement( &impl->ref );
    if (!r)
    {
        int i, k;
        EnterCriticalSection( &g_ciis_cs );
        for (i = 0; i < CIIS_MAX_SOURCES; i++)
            if (g_ciis_sources[i] == impl) g_ciis_sources[i] = NULL;
        LeaveCriticalSection( &g_ciis_cs );
        for (k = 0; k < 7; k++)
            for (i = 0; i < CIIS_MAX_HANDLERS; i++)
                if (impl->handlers[k][i]) IUnknown_Release( (IUnknown *)impl->handlers[k][i] );
        free( impl );
    }
    return r;
}
static HRESULT WINAPI ciis_GetIids( void *iface, ULONG *cnt, IID **iids )
{ if (cnt) *cnt = 0; if (iids) *iids = NULL; return S_OK; }
static HRESULT WINAPI ciis_GetRuntimeClassName( void *iface, HSTRING *name )
{ return WindowsCreateString( L"Windows.UI.Core.CoreIndependentInputSource", 42, name ); }
static HRESULT WINAPI ciis_GetTrustLevel( void *iface, TrustLevel *lvl )
{ if (lvl) *lvl = BaseTrust; return S_OK; }

static HRESULT WINAPI ciis_get_Dispatcher( void *iface, ICoreDispatcher **out )
{
    return uwp_do_get_Dispatcher( iface, (void **)out );
}
static HRESULT WINAPI ciis_get_IsInputEnabled( void *iface, boolean *val )
{ if (val) *val = ciis_from_base( iface )->input_enabled; return S_OK; }
static HRESULT WINAPI ciis_put_IsInputEnabled( void *iface, boolean val )
{ ciis_from_base( iface )->input_enabled = val; return S_OK; }
static HRESULT WINAPI ciis_event_add( void *iface, void *handler, EventRegistrationToken *token )
{ if (token) token->value = 1; return S_OK; }
static HRESULT WINAPI ciis_event_remove( void *iface, EventRegistrationToken token )
{ return S_OK; }

static HRESULT ciis_ptr_add_kind( void *iface, int kind, void *handler, EventRegistrationToken *token )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    int i;
    if (!handler) return E_POINTER;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_HANDLERS; i++)
    {
        if (!impl->handlers[kind][i])
        {
            INT64 tok = InterlockedIncrement( &impl->next_token );
            IUnknown_AddRef( (IUnknown *)handler );
            impl->handlers[kind][i] = handler;
            impl->tokens[kind][i] = tok;
            if (token) token->value = tok;
            LeaveCriticalSection( &g_ciis_cs );
            TRACE( "ciis_ptr_add_kind kind=%d handler=%p tok=%lld\n", kind, handler, (long long)tok );
            return S_OK;
        }
    }
    LeaveCriticalSection( &g_ciis_cs );
    return E_OUTOFMEMORY;
}

static HRESULT ciis_ptr_remove_kind( void *iface, int kind, EventRegistrationToken token )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    int i;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_HANDLERS; i++)
    {
        if (impl->handlers[kind][i] && impl->tokens[kind][i] == token.value)
        {
            void *h = impl->handlers[kind][i];
            impl->handlers[kind][i] = NULL;
            impl->tokens[kind][i] = 0;
            LeaveCriticalSection( &g_ciis_cs );
            IUnknown_Release( (IUnknown *)h );
            return S_OK;
        }
    }
    LeaveCriticalSection( &g_ciis_cs );
    return S_OK;
}

#define CIIS_PTR_EV( name, kind ) \
static HRESULT WINAPI ciis_add_##name( void *iface, void *h, EventRegistrationToken *t ) \
{ return ciis_ptr_add_kind( iface, kind, h, t ); } \
static HRESULT WINAPI ciis_remove_##name( void *iface, EventRegistrationToken t ) \
{ return ciis_ptr_remove_kind( iface, kind, t ); }

CIIS_PTR_EV( PointerPressed,      XAML_PTR_PRESSED )
CIIS_PTR_EV( PointerMoved,        XAML_PTR_MOVED )
CIIS_PTR_EV( PointerReleased,     XAML_PTR_RELEASED )
CIIS_PTR_EV( PointerWheelChanged, XAML_PTR_WHEEL )
CIIS_PTR_EV( PointerEntered,      XAML_PTR_ENTERED )
CIIS_PTR_EV( PointerExited,       XAML_PTR_EXITED )
CIIS_PTR_EV( PointerCaptureLost,  XAML_PTR_CAPTURE_LOST )

void uwp_ciis_dispatch_pointer_event( enum xaml_pointer_event_kind kind, const struct xaml_pointer_info *info )
{
    struct core_ind_input_source *srcs[CIIS_MAX_SOURCES];
    void *handlers[CIIS_MAX_HANDLERS];
    int n_srcs = 0, i, k;
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs *args = NULL;

    if ((unsigned int)kind >= 7 || !info) return;

    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_SOURCES; i++)
    {
        if (g_ciis_sources[i] && g_ciis_sources[i]->input_enabled)
        {
            InterlockedIncrement( &g_ciis_sources[i]->ref );
            srcs[n_srcs++] = g_ciis_sources[i];
        }
    }
    LeaveCriticalSection( &g_ciis_cs );

    if (!n_srcs) return;
    if (kind == XAML_PTR_PRESSED || kind == XAML_PTR_WHEEL)
        TRACE( "uwp_ciis_dispatch_pointer_event kind=%d pos=(%.1f,%.1f) R=%d L=%d wheel=%d srcs=%d\n",
               kind, info->x, info->y, info->is_right, info->is_left, info->wheel_delta, n_srcs );
    args = xaml_core_pointer_args_create( info );
    if (!args)
    {
        for (i = 0; i < n_srcs; i++) ciis_Release( &srcs[i]->lpVtbl_base );
        return;
    }

    for (i = 0; i < n_srcs; i++)
    {
        struct core_ind_input_source *src = srcs[i];
        int n_h = 0;
        src->last_x = info->x;
        src->last_y = info->y;
        EnterCriticalSection( &g_ciis_cs );
        for (k = 0; k < CIIS_MAX_HANDLERS; k++)
        {
            if (src->handlers[kind][k])
            {
                IUnknown_AddRef( (IUnknown *)src->handlers[kind][k] );
                handlers[n_h++] = src->handlers[kind][k];
            }
        }
        LeaveCriticalSection( &g_ciis_cs );
        for (k = 0; k < n_h; k++)
        {
            struct abi_typed_event_handler *eh = (struct abi_typed_event_handler *)handlers[k];
            __TRY
            {
                eh->lpVtbl->Invoke( eh, &src->lpVtbl_ptr, args );
            }
            __EXCEPT_ALL
            {
                WARN( "%s: exception 0x%08lx\n", __func__, (unsigned long)GetExceptionCode() );
            }
            __ENDTRY;
            IUnknown_Release( (IUnknown *)handlers[k] );
        }
        ciis_Release( &src->lpVtbl_base );
    }
    __x_ABI_CWindows_CUI_CCore_CIPointerEventArgs_Release( args );
}

static const void *ciis_base_vtbl[] =
{
    ciis_QueryInterface,
    ciis_AddRef,
    ciis_Release,
    ciis_GetIids,
    ciis_GetRuntimeClassName,
    ciis_GetTrustLevel,
    ciis_get_Dispatcher,
    ciis_get_IsInputEnabled,
    ciis_put_IsInputEnabled,
    ciis_event_add,
    ciis_event_remove,
};

static HRESULT WINAPI ciis_ptr_QI( void *iface, REFIID iid, void **out )
{ return ciis_QueryInterface( &ciis_from_ptr( iface )->lpVtbl_base, iid, out ); }
static ULONG WINAPI ciis_ptr_AddRef( void *iface )
{ return ciis_AddRef( &ciis_from_ptr( iface )->lpVtbl_base ); }
static ULONG WINAPI ciis_ptr_Release( void *iface )
{ return ciis_Release( &ciis_from_ptr( iface )->lpVtbl_base ); }
static HRESULT WINAPI ciis_ptr_ReleaseCapture( void *iface )
{ ciis_from_ptr( iface )->has_capture = FALSE; return S_OK; }
static HRESULT WINAPI ciis_ptr_SetCapture( void *iface )
{ ciis_from_ptr( iface )->has_capture = TRUE; return S_OK; }
static HRESULT WINAPI ciis_ptr_get_HasCapture( void *iface, boolean *val )
{ if (val) *val = ciis_from_ptr( iface )->has_capture; return S_OK; }
static HRESULT WINAPI ciis_ptr_get_PointerPosition( void *iface, Point *pt )
{
    struct core_ind_input_source *impl = ciis_from_ptr( iface );
    if (pt) { pt->X = impl->last_x; pt->Y = impl->last_y; }
    return S_OK;
}
static HRESULT WINAPI ciis_ptr_get_PointerCursor( void *iface, void **out )
{ if (out) *out = NULL; return S_OK; }
static HRESULT WINAPI ciis_ptr_put_PointerCursor( void *iface, void *cursor )
{ return S_OK; }

static const void *ciis_ptr_vtbl[] =
{
    ciis_ptr_QI,
    ciis_ptr_AddRef,
    ciis_ptr_Release,
    ciis_GetIids,
    ciis_GetRuntimeClassName,
    ciis_GetTrustLevel,
    ciis_ptr_ReleaseCapture,      /* 6: ReleasePointerCapture */
    ciis_ptr_SetCapture,          /* 7: SetPointerCapture */
    ciis_ptr_get_HasCapture,      /* 8: get_HasCapture */
    ciis_ptr_get_PointerPosition, /* 9: get_PointerPosition */
    ciis_ptr_get_PointerCursor,   /* 10: get_PointerCursor */
    ciis_ptr_put_PointerCursor,   /* 11: put_PointerCursor */
    ciis_add_PointerCaptureLost,      /* 12: add_PointerCaptureLost */
    ciis_remove_PointerCaptureLost,   /* 13: remove_PointerCaptureLost */
    ciis_add_PointerEntered,          /* 14: add_PointerEntered */
    ciis_remove_PointerEntered,       /* 15: remove_PointerEntered */
    ciis_add_PointerExited,           /* 16: add_PointerExited */
    ciis_remove_PointerExited,        /* 17: remove_PointerExited */
    ciis_add_PointerMoved,            /* 18: add_PointerMoved */
    ciis_remove_PointerMoved,         /* 19: remove_PointerMoved */
    ciis_add_PointerPressed,          /* 20: add_PointerPressed */
    ciis_remove_PointerPressed,       /* 21: remove_PointerPressed */
    ciis_add_PointerReleased,         /* 22: add_PointerReleased */
    ciis_remove_PointerReleased,      /* 23: remove_PointerReleased */
    ciis_add_PointerWheelChanged,     /* 24: add_PointerWheelChanged */
    ciis_remove_PointerWheelChanged,  /* 25: remove_PointerWheelChanged */
};

static HRESULT WINAPI ciis_ptr2_QI( void *iface, REFIID iid, void **out )
{ return ciis_QueryInterface( &ciis_from_ptr2( iface )->lpVtbl_base, iid, out ); }
static ULONG WINAPI ciis_ptr2_AddRef( void *iface )
{ return ciis_AddRef( &ciis_from_ptr2( iface )->lpVtbl_base ); }
static ULONG WINAPI ciis_ptr2_Release( void *iface )
{ return ciis_Release( &ciis_from_ptr2( iface )->lpVtbl_base ); }
static HRESULT WINAPI ciis_ptr2_get_DispatcherQueue( void *iface, void **out )
{ return uwp_do_get_DispatcherQueue( NULL, out ); }

static const void *ciis_ptr2_vtbl[] =
{
    ciis_ptr2_QI,
    ciis_ptr2_AddRef,
    ciis_ptr2_Release,
    ciis_GetIids,
    ciis_GetRuntimeClassName,
    ciis_GetTrustLevel,
    ciis_ptr2_get_DispatcherQueue,
};

static HRESULT WINAPI uwp_scp_CreateCoreIndependentInputSource( void *iface, UINT32 device_types, void **out )
{
    struct core_ind_input_source *src;
    int i;
    TRACE( "uwp_scp_CreateCoreIndependentInputSource dev=%#x\n", device_types );
    if (!out) return E_POINTER;
    if (!(src = calloc( 1, sizeof(*src) ))) return E_OUTOFMEMORY;
    src->lpVtbl_base = ciis_base_vtbl;
    src->lpVtbl_ptr = ciis_ptr_vtbl;
    src->lpVtbl_ptr2 = ciis_ptr2_vtbl;
    src->ref = 1;
    src->input_enabled = TRUE;
    EnterCriticalSection( &g_ciis_cs );
    for (i = 0; i < CIIS_MAX_SOURCES; i++)
    {
        if (!g_ciis_sources[i])
        {
            g_ciis_sources[i] = src;
            break;
        }
    }
    LeaveCriticalSection( &g_ciis_cs );
    *out = &src->lpVtbl_base;
    return S_OK;
}
static const void *uwp_scp_vtbl[16] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_sub_GetIids,
    [4] = uwp_sub_GetRuntimeClassName,
    [5] = uwp_sub_GetTrustLevel,
    [6] = uwp_scp_get_CompositionScaleX,
    [7] = uwp_scp_get_CompositionScaleY,
    [8] = uwp_ui_event_add,
    [9] = uwp_generic_noop,
    [10] = uwp_scp_CreateCoreIndependentInputSource,
    [11 ... 15] = uwp_generic_noop,
};
void uwp_notify_swapchain_panel_resize( void *el_ptr, UINT w, UINT h )
{
    struct uwp_element *impl = (struct uwp_element *)el_ptr;
    if (!impl || w <= 1 || h <= 1) return;
    impl->actual_w = (double)w;
    impl->actual_h = (double)h;
    uwp_fire_size_and_layout_changed( impl );
}

static HRESULT WINAPI uwp_scp_native_SetSwapChain( void *iface, void *sc )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, ISwapChainPanelNative2_iface );
    HRESULT hr;
    TRACE( "uwp_scp_native_SetSwapChain iface=%p sc=%p\n", iface, sc );
    xaml_set_active_swapchain_panel( impl, sc );
    if (impl->scp_swapchain) IDXGISwapChain_Release( impl->scp_swapchain );
    impl->scp_swapchain = sc;
    if (sc) IDXGISwapChain_AddRef( sc );
    hr = xaml_attach_swapchain_panel_content( (IUnknown *)sc, &impl->scp_visual );
    if (sc)
    {
        UINT w = 0, h = 0;
        xaml_get_host_window_size( &w, &h );
        if (w > 1 && h > 1)
        {
            impl->actual_w = (double)w;
            impl->actual_h = (double)h;
            TRACE( "uwp_scp_native_SetSwapChain firing SizeChanged %ux%u (handlers=%d)\n",
                   w, h, UWP_EV_CNT( impl, size_changed_reg ) );
            uwp_fire_size_and_layout_changed( impl );
        }
    }
    return hr;
}
static HRESULT WINAPI uwp_scp_native_SetSwapChainHandle( void *iface, HANDLE h )
{
    struct uwp_element *impl = CONTAINING_RECORD( iface, struct uwp_element, ISwapChainPanelNative2_iface );
    typedef IDXGISwapChain1 * (CDECL *fn_lookup)( HANDLE );
    HMODULE hdxgi = GetModuleHandleW( L"dxgi.dll" );
    fn_lookup lookup = hdxgi ? (fn_lookup)GetProcAddress( hdxgi, "wine_dxgi_lookup_composition_swapchain" ) : NULL;
    IDXGISwapChain1 *sc1 = (lookup && h) ? lookup( h ) : NULL;

    TRACE( "uwp_scp_native_SetSwapChainHandle iface=%p h=%p sc1=%p\n", iface, h, sc1 );
    if (impl->scp_swapchain)
    {
        IDXGISwapChain_Release( impl->scp_swapchain );
        impl->scp_swapchain = NULL;
    }
    if (sc1)
    {
        impl->scp_swapchain = (IDXGISwapChain *)sc1; /* already AddRef'd by lookup */
        g_layout_dirty = TRUE;
    }
    return xaml_attach_swapchain_panel_handle( h, &impl->scp_visual );
}
static const void *uwp_scp_native_vtbl[8] =
{
    [0] = uwp_sub_QueryInterface,
    [1] = uwp_sub_AddRef,
    [2] = uwp_sub_Release,
    [3] = uwp_scp_native_SetSwapChain,
    [4] = uwp_scp_native_SetSwapChainHandle,
    [5 ... 7] = uwp_generic_noop,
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
    VMAP( uwp_fe_vtbl, IFrameworkElement_iface );
    VMAP( uwp_fe2_vtbl, IFrameworkElement2_iface );
    VMAP( uwp_fe3_vtbl, IFrameworkElement3_iface );
    VMAP( uwp_fe6_vtbl, ILoadedImageSurface_iface );
    VMAP( uwp_fe7_vtbl, IFrameworkElement7_iface );
    VMAP( uwp_ctrl_vtbl, IControl_iface );
    VMAP( uwp_ctrl_bg23_vtbl, IControlBg_iface );
    VMAP( uwp_ctrl_prot_vtbl, IControlProtected_iface );
    VMAP( uwp_cc_vtbl, IContentControl_iface );
    VMAP( uwp_cc_vtbl, IUserControl_iface );
    VMAP( uwp_page_vtbl, IPage_iface );
    VMAP( uwp_frame_vtbl, IFrame_iface );
    VMAP( uwp_frame2_vtbl, IFrame2_iface );
    VMAP( uwp_frame3_vtbl, IFrame3_iface );
    VMAP( uwp_frame5_vtbl, IFrame5_iface );
    VMAP( uwp_icm_vtbl, IFrame2_iface );
    VMAP( uwp_scale_transform_vtbl, IFrame3_iface );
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
    VMAP( uwp_noop_vtbl, IStyle_iface );
    VMAP( uwp_data_template_vtbl, IDataTemplate_iface );
    VMAP( uwp_dts_vtbl, IDataTemplateSelector_iface );
    VMAP( uwp_dts2_vtbl, IDataTemplateSelector2_iface );
    VMAP( uwp_brush_vtbl, IBrush_iface );
    VMAP( uwp_scb_vtbl, ISolidColorBrush_iface );
    VMAP( uwp_flyout_vtbl, IFlyout_iface );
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
    VMAP( uwp_button_flyout_vtbl, IButtonWithFlyout_iface );
    VMAP( uwp_cd_vtbl, IContentDialog_iface );
    VMAP( uwp_cd2_vtbl, IContentDialog2_iface );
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
    if (!instance) return E_POINTER;
    impl = calloc( 1, sizeof(*impl) );
    if (!impl) return E_OUTOFMEMORY;

    impl->nondelegating_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_nondelegating_vtbl;
    impl->IInspectable_iface.lpVtbl = (class_name && (!wcscmp( class_name, L"Windows.UI.Xaml.DispatcherTimer" ) ||
                                                      !wcscmp( class_name, L"Microsoft.UI.Xaml.DispatcherTimer" )))
        ? (const struct IInspectableVtbl *)uwp_timer_vtbl
        : (class_name && !wcscmp( class_name, L"Microsoft.UI.Xaml.Controls.NavigationView" ))
        ? (const struct IInspectableVtbl *)uwp_navview_vtbl
        : (const struct IInspectableVtbl *)uwp_fe_vtbl;
    impl->IDependencyObject_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_do_vtbl;
    impl->IDependencyObject_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_do_winui_vtbl;
    impl->IDependencyObject2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_do2_vtbl;
    impl->IUIElement_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui_vtbl;
    impl->IUIElement_WinUI_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ui_winui_vtbl;
    impl->IFrameworkElement_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe_vtbl;
    impl->IFrameworkElement2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe2_vtbl;
    impl->IFrameworkElement3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe3_vtbl;
    impl->IFrameworkElement7_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_fe7_vtbl;
    impl->IControl_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ctrl_vtbl;
    impl->IControlBg_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ctrl_bg23_vtbl;
    impl->IControlProtected_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_ctrl_prot_vtbl;
    impl->IContentControl_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cc_vtbl;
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
    if (wcsstr( impl->class_name, L"BitmapIconSource" ) || wcsstr( impl->class_name, L"IconSourceElement" ))
        impl->IStyle_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_bis_vtbl;
    else if (impl->class_flags2 & UWP_CF2_SYMBOL_ICON_EXACT)
        impl->IStyle_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_symbol_icon_vtbl;
    impl->IGrid_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_grid_vtbl;
    impl->IGrid3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_grid3_vtbl;
    impl->IBorder_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_border_vtbl;
    impl->ITextBlock_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_tb_vtbl;
    impl->IParagraph_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_paragraph_vtbl;
    impl->IRun_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_run_vtbl;
    impl->IBinding_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_binding_vtbl;
    impl->IPropertyPath_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_pp_vtbl;
    impl->IRowDefinition_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_rowcol_vtbl;
    impl->IColumnDefinition_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_rowcol_vtbl;
    impl->IStyle_iface.lpVtbl = (!wcscmp( class_name, L"Windows.UI.Xaml.VisualState" ) ||
                                 !wcscmp( class_name, L"Windows.UI.Xaml.VisualStateGroup" ))
        ? (const struct IInspectableVtbl *)uwp_visual_state_vtbl
        : (!wcscmp( class_name, L"Windows.UI.Xaml.Media.ThemeShadow" ))
        ? (const struct IInspectableVtbl *)uwp_theme_shadow_vtbl
        : (impl->class_flags2 & UWP_CF2_NAVVIEW_WINUI)
        ? (const struct IInspectableVtbl *)uwp_winui_navview_vtbl
        : (const struct IInspectableVtbl *)uwp_noop_vtbl;
    impl->IDataTemplate_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_data_template_vtbl;
    impl->IDataTemplateSelector_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_dts_vtbl;
    impl->IDataTemplateSelector2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_dts2_vtbl;
    impl->IBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_brush_vtbl;
    impl->ISolidColorBrush_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_scb_vtbl;
    impl->IFlyout_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_flyout_vtbl;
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
    if (wcsstr( impl->class_name, L"AdaptiveTrigger" ))
        impl->IStateTriggerPub_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_adaptive_trigger_vtbl;
    else
        impl->IStateTriggerPub_iface.lpVtbl = (const struct IInspectableVtbl *)&uwp_state_trigger_pub_vtbl;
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
    impl->IButtonWithFlyout_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_button_flyout_vtbl;
    impl->IContentDialog_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cd_vtbl;
    impl->IContentDialog2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_cd2_vtbl;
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
    impl->ITypeInfo_iface.lpVtbl = &uwp_disp_ti_vtbl;

    impl->magic = UWP_ELEM_MAGIC;
    impl->ref = 1;
    impl->outer = outer;
    impl->accel_enabled = TRUE;
    lstrcpynW( impl->class_name, class_name ? class_name : L"Windows.UI.Xaml.FrameworkElement", ARRAY_SIZE(impl->class_name) );
    impl->kind = classify_uwp_class( impl->class_name );
    uwp_elem_sync_class_flags( impl );
    if (!(impl->class_flags2 & UWP_CF2_FRAME))
    {
        impl->IFrame2_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_icm_vtbl;
        impl->IFrame3_iface.lpVtbl = (const struct IInspectableVtbl *)uwp_scale_transform_vtbl;
    }
    if (wcsstr( impl->class_name, L"LoadedImageSurface" ))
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
        void *ui = NULL;
        HRESULT qi_hr = E_FAIL;
        *inner = &impl->nondelegating_iface;
        /* Delegation mode is a property of the outer object: an outer
         * that answers IUIElement or IDependencyObject is a composable control,
         * so the element's lifetime rides on it. */
        if (outer)
        {
            extern const GUID IID_IUIElement_WinUI;
            __TRY
            {
                qi_hr = IInspectable_QueryInterface( outer, &IID_IUIElement_UWP, &ui );
                if (FAILED( qi_hr ) || !ui)
                    qi_hr = IInspectable_QueryInterface( outer, &IID_IUIElement_WinUI, &ui );
                if (FAILED( qi_hr ) || !ui)
                    qi_hr = IInspectable_QueryInterface( outer, &IID_IDependencyObject_UWP, &ui );
                if (FAILED( qi_hr ) || !ui)
                    qi_hr = IInspectable_QueryInterface( outer, &IID_IDependencyObject_WinUI, &ui );
            }
            __EXCEPT_ALL
            {
                qi_hr = E_FAIL;
            }
            __ENDTRY;
        }
        if (SUCCEEDED( qi_hr ) && ui)
        {
            IInspectable_Release( (IInspectable *)ui );
            impl->delegating = TRUE;
            IInspectable_AddRef( outer );
        }
        else
            InterlockedIncrement( &impl->ref );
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
    else if (!wcscmp( impl->class_name, L"Windows.UI.Xaml.Controls.MenuFlyout" ) ||
             !wcscmp( impl->class_name, L"Microsoft.UI.Xaml.Controls.MenuFlyout" ))
        *instance = &impl->IMenuFlyout_iface;
    else if (wcsstr( impl->class_name, L"BitmapIconSource" ) ||
             wcsstr( impl->class_name, L"IconSourceElement" ) ||
             (impl->class_flags2 & (UWP_CF2_BINDING | UWP_CF2_REL_SOURCE | UWP_CF2_SYMBOL_ICON_EXACT)))
        *instance = &impl->IStyle_iface;
    else
        *instance = &impl->IFrameworkElement_iface;

    return S_OK;
}
C_ASSERT(sizeof(struct uwp_element) <= 2560);




HRESULT uwp_frame_navigate_impl( void *iface, void *type_name_ptr, void *param, void *transition_info, boolean *result )
{
    struct uwp_element *impl = uwp_elem_from_any( iface );
    TypeName *type = (TypeName *)type_name_ptr;
    const WCHAR *name = (type && type->Name) ? WindowsGetStringRawBuffer( type->Name, NULL ) : NULL;

    WARN( "uwp_frame_navigate_impl iface=%p (%s) type=%s param=%p trans=%p\n",
          iface, impl ? debugstr_w(impl->name) : "\"?\"", debugstr_w(name), param, transition_info );
    if (result) *result = TRUE;
    if (!impl || !name) return S_OK;

    {
        IInspectable *page = NULL;
        HRESULT hr = xaml_create_page( type_name_ptr, &page );
        TRACE( "xaml_create_page(%s) -> hr %#lx, page %p\n", debugstr_w(name), hr, page );
        if (SUCCEEDED(hr) && page)
        {
            struct uwp_element *page_el = uwp_elem_from_any( page );
            struct uwp_element *last_page = __atomic_load_n( &g_last_created_page, __ATOMIC_ACQUIRE );
            TRACE( "NAVIGATE probe: page=%p g_last_created_page=%p kind=%d\n",
                   page, last_page, last_page ? last_page->kind : -1 );
            if (!page_el && last_page)
            {
                page_el = last_page;
                TRACE( "uwp_frame_navigate_impl: RCW page unresolvable, using last PAGE element %p\n", page_el );
            }
            TRACE( "uwp_frame_navigate_impl page_el=%p outer=%p\n", page_el, page_el ? page_el->outer : NULL );
            if (page_el)
            {
                const WCHAR *comma = wcschr( name, ',' );
                size_t len = comma ? (size_t)(comma - name) : wcslen( name );
                IInspectable *new_content;
                if (len && len < ARRAY_SIZE( page_el->class_name ))
                {
                    lstrcpynW( page_el->class_name, name, (int)len + 1 );
                    page_el->class_name[len] = 0;
                    uwp_elem_sync_class_flags( page_el );
                }
                new_content = page_el->outer ? page_el->outer : &page_el->IInspectable_iface;
                IInspectable_AddRef( new_content );
                {
                    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
                    if (impl->content && nav && nav->nav_stack_enabled)
                    {
                        if (!nav->back_stack)
                        {
                            uwp_vec_create( NULL, &nav->back_stack );
                            if (nav->back_stack)
                                CONTAINING_RECORD( nav->back_stack, struct uwp_vec_view, IInspectable_iface )->runtime_class =
                                    L"Windows.Foundation.Collections.IVector`1<Windows.UI.Xaml.Navigation.PageStackEntry>";
                        }
                        if (nav->back_stack && nav->nav_args_item)
                        {
                            struct uwp_nav_event_args *prev_nea =
                                CONTAINING_RECORD( nav->nav_args_item, struct uwp_nav_event_args, INavigationEventArgs_iface );
                            struct uwp_nav_event_args *pse = uwp_page_stack_entry_create(
                                prev_nea->content, prev_nea->parameter, &prev_nea->source_page_type, prev_nea->transition_info );
                            if (pse)
                            {
                                uwp_vec_Append( nav->back_stack, &pse->INavigationEventArgs_iface );
                                uwp_nea_Release( &pse->INavigationEventArgs_iface );
                            }
                        }
                    }
                }
                if (impl->content) IInspectable_Release( impl->content );
                impl->content = new_content;
                impl->in_visual_tree = TRUE;
                if ((!impl->parent && !wcsstr( name, L"Skeleton" )) || !g_navigated_page_el)
                    g_navigated_page_el = page_el;
                page_el->parent = impl;
                page_el->in_visual_tree = TRUE;
                page_el->scroll_y = 0;

                {
                    struct uwp_nav_ext *nav = uwp_elem_ensure_nav( impl );
                    struct uwp_nav_event_args *nea = uwp_nav_event_args_create(
                        new_content, (IInspectable *)param, type, (IInspectable *)transition_info );
                    if (nav)
                    {
                        if (nav->nav_args_item) uwp_nea_Release( nav->nav_args_item );
                        nav->nav_args_item = nea ? &nea->INavigationEventArgs_iface : NULL;
                        if (nav->nav_args_item) IInspectable_AddRef( nav->nav_args_item );
                    }

                    /* Invoke IPageOverrides::OnNavigatedTo (slot 7) if implemented */
                    if (page_el->outer)
                    {
                        void *page_ovr = NULL;
                        HRESULT qi_hr = IInspectable_QueryInterface( page_el->outer, &IID_IPageOverrides_UWP, &page_ovr );
                        TRACE( "uwp_frame_navigate_impl QI IPageOverrides -> hr %#lx ptr %p\n", qi_hr, page_ovr );
                        if (SUCCEEDED(qi_hr) && page_ovr)
                        {
                            const struct abi_page_overrides *po = (const struct abi_page_overrides *)page_ovr;
                            HRESULT nav_hr = S_OK;
                            IInspectable *fallback_args = nea ? NULL : (IInspectable *)g_routed_args();
                            __TRY
                            {
                                nav_hr = po->lpVtbl->OnNavigatedTo ? po->lpVtbl->OnNavigatedTo( page_ovr, nea ? (void *)&nea->INavigationEventArgs_iface : (void *)fallback_args ) : S_OK;
                            }
                            __EXCEPT_ALL { nav_hr = E_FAIL; }
                            __ENDTRY;
                            if (fallback_args) IInspectable_Release( fallback_args );
                            TRACE( "uwp_frame_navigate_impl OnNavigatedTo -> hr %#lx\n", nav_hr );
                            IUnknown_Release( (IUnknown *)page_ovr );
                        }
                    }

                    /* Fire Frame::Navigated handlers */
                    if (UWP_EV_ANY( impl, frame_navigated_reg ))
                    {
                        void **handlers = NULL;
                        unsigned int cnt = xaml_event_registry_snapshot_alloc( &impl->events->frame_navigated_reg, &handlers );
                        IInspectable *sender = impl->outer ? impl->outer : &impl->IInspectable_iface;
                        unsigned int hi;
                        for (hi = 0; hi < cnt; hi++)
                        {
                            struct xaml_event_handler *h = (struct xaml_event_handler *)handlers[hi];
                            IInspectable *fallback_args = nea ? NULL : (IInspectable *)g_routed_args();
                            TRACE( "uwp_frame_navigate_impl firing Navigated[%u] on %s (%s)\n",
                                   hi, debugstr_w(impl->class_name), debugstr_w(impl->name) );
                            __TRY
                            {
                                h->lpVtbl->Invoke( h, sender, nea ? &nea->INavigationEventArgs_iface : fallback_args );
                            }
                            __EXCEPT_ALL { WARN( "Frame::Navigated[%u] threw\n", hi ); }
                            __ENDTRY;
                            if (fallback_args) IInspectable_Release( fallback_args );
                            IUnknown_Release( (IUnknown *)handlers[hi] );
                        }
                        free( handlers );
                    }
                    if (nea) uwp_nea_Release( &nea->INavigationEventArgs_iface );
                }
                uwp_fire_loaded_tree( page_el );

                /* Populate any empty placeholder containers from the page XBF's referenced PRI resources */
                uwp_populate_page_from_xbf_refs( page_el );
            }
            else
            {
                if (impl->content) IInspectable_Release( impl->content );
                impl->content = page;
            }
            xaml_window_present_current();
        }
    }
    return S_OK;
}

static HRESULT WINAPI uwp_frame_NavigateWithParam( void *iface, void *type_name_ptr, void *param, boolean *result )
{
    return uwp_frame_navigate_impl( iface, type_name_ptr, param, NULL, result );
}

/* ============================================================================
 * 6. XBF v2 Stack Parser & Visual Tree Builder
 * ============================================================================ */


