/* Shared prototypes for the WinUI3 element/collection/event split.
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

#ifndef __WINE_WINUI_PRIVATE_H
#define __WINE_WINUI_PRIVATE_H

#include "private.h"
#include "uwp_guids.h"

struct xaml_element;

/* WinUI 3 UIElement / FrameworkElement event kinds (registry lives in winui_events.c) */
enum xaml_winui_ev_kind
{
    WINUI_EV_SIZE_CHANGED = 1,
    WINUI_EV_EFFECTIVE_VIEWPORT,
    WINUI_EV_KEY_UP,
    WINUI_EV_KEY_DOWN,
    WINUI_EV_GOT_FOCUS,
    WINUI_EV_LOST_FOCUS,
    WINUI_EV_POINTER_PRESSED,
    WINUI_EV_POINTER_MOVED,
    WINUI_EV_POINTER_RELEASED,
    WINUI_EV_POINTER_ENTERED,
    WINUI_EV_POINTER_EXITED,
    WINUI_EV_POINTER_CAPTURE_LOST,
    WINUI_EV_POINTER_WHEEL,
};

/* winui_events.c */
HRESULT winui_ev_add( enum xaml_winui_ev_kind kind, struct xaml_element *impl,
                      void *handler, EventRegistrationToken *token );
HRESULT WINAPI winui_ev_remove( void *iface, EventRegistrationToken token );

/* winui_collections.c */
struct xaml_collection
{
    IInspectable IInspectable_iface;
    LONG ref;             /* layout slot kept; wrapper tail owns lifetime */
    IInspectable **items;
    unsigned int count;
    unsigned int capacity;
    void *iterable_view;  /* cached IIterable<RowDefinition> view for IV {5ddd9577} */
    void *vector_view;    /* cached IVectorView<RowDefinition> for IV3 {94ea2b94} */
    void *parent;         /* owner collection of a view shard (back-pointer) */
    struct winrt_obj core;
};

void **vtbl_dup( const void *src );
void **vtbl_dup_n( const void *src, size_t count );
HRESULT collection_create( void **instance );
struct xaml_collection *impl_from_collection( void *iface );
HRESULT WINAPI collection_Append( void *iface, void *item );

/* frame.c */
HRESULT WINAPI frame_generic_slot( void *iface, ... );
HRESULT WINAPI element_generic_slot( void *iface, ... );
extern float g_winui_actual_w;
extern float g_winui_actual_h;
HRESULT WINAPI xaml_root_GetIids( void *iface, ULONG *c, IID **i );
HRESULT WINAPI xaml_root_GetRuntimeClassName( void *iface, HSTRING *name );
HRESULT WINAPI xaml_root_GetTrustLevel( void *iface, TrustLevel *level );

/* winui_elements.c <-> winui_controls_ext.c */
static inline struct xaml_element *impl_from_IUIElement( void *iface )
{
    return CONTAINING_RECORD( iface, struct xaml_element, IUIElement_iface );
}
extern const void *weak_src_vtbl[4];
extern const void *element_vtbl[256];
extern const void *grid_vtbl[256];
extern const void *panel_vtbl[256];
extern const void *content_control_vtbl[256];
extern const void *row_def_vtbl[256];
extern const void *col_def_vtbl[256];
HRESULT WINAPI element_get_IsLoaded( void *iface, boolean *value );
HRESULT WINAPI element_get_ActualWidth( void *iface, double *value );
HRESULT WINAPI element_get_ActualHeight( void *iface, double *value );
HRESULT WINAPI element_add_event_generic( void *iface, void *handler, EventRegistrationToken *token );
HRESULT WINAPI element_remove_event_generic( void *iface, EventRegistrationToken token );
HRESULT WINAPI element_get_RequestedTheme( void *iface, int *theme );
HRESULT WINAPI element_put_RequestedTheme( void *iface, int theme );

#endif /* __WINE_WINUI_PRIVATE_H */
