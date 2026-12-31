/*
 * Portable DWM-like compositor bridge state
 *
 * Copyright 2026 Wine contributors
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

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <string.h>

#include "ntstatus.h"
#include "ntgdi_private.h"
#include "ntuser_private.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dwm_bridge);

static LONG dwm_bridge_capabilities;

/***********************************************************************
 *           win32u_dwm_bridge_init
 */
void win32u_dwm_bridge_init( UINT capabilities )
{
    InterlockedExchange( &dwm_bridge_capabilities, capabilities );
    TRACE( "capabilities=%#x\n", capabilities );
}

/***********************************************************************
 *           win32u_dwm_bridge_set_capability
 */
void win32u_dwm_bridge_set_capability( UINT capability, BOOL enabled )
{
    LONG old, new;

    do
    {
        old = InterlockedCompareExchange( &dwm_bridge_capabilities, 0, 0 );
        new = enabled ? (old | capability) : (old & ~capability);
    } while (InterlockedCompareExchange( &dwm_bridge_capabilities, new, old ) != old);

    TRACE( "capability=%#x enabled=%u capabilities=%#x\n", capability, enabled, new );
}

/***********************************************************************
 *           win32u_dwm_bridge_get_capabilities
 */
UINT win32u_dwm_bridge_get_capabilities(void)
{
    return InterlockedCompareExchange( &dwm_bridge_capabilities, 0, 0 );
}

/***********************************************************************
 *           win32u_dwm_bridge_has_capability
 */
BOOL win32u_dwm_bridge_has_capability( UINT capabilities )
{
    UINT current = win32u_dwm_bridge_get_capabilities();

    return (current & capabilities) == capabilities;
}

/***********************************************************************
 *           win32u_dwm_bridge_compositor_blur_enabled
 */
BOOL win32u_dwm_bridge_compositor_blur_enabled( UINT effect_flags )
{
    return (effect_flags & DWM_BRIDGE_EFFECT_BACKDROP_BLUR) &&
           win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_COMPOSITOR_BLUR );
}

/***********************************************************************
 *           win32u_dwm_bridge_blur_hint_enabled
 */
BOOL win32u_dwm_bridge_blur_hint_enabled( UINT effect_flags )
{
    return (effect_flags & DWM_BRIDGE_EFFECT_BACKDROP_BLUR) &&
           win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_COMPOSITOR_BLUR_HINT );
}

static void resolve_effects_internal( const struct dwm_bridge_window_state *state,
                                      struct dwm_bridge_effects *effects )
{
    memset( effects, 0, sizeof(*effects) );
    effects->opaque_region = state->opaque_hint &&
                             win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_OPAQUE_REGION );
    effects->backdrop_blur = state->blur_requested &&
                             win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_COMPOSITOR_BLUR );
    effects->blur_hint = state->blur_requested &&
                         win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_COMPOSITOR_BLUR_HINT );
    if (state->visible && state->role != DWM_BRIDGE_ROLE_NONE)
    {
        effects->compositor_shadow = win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_COMPOSITOR_SHADOW );
        effects->compositor_rounded = win32u_dwm_bridge_has_capability( DWM_BRIDGE_CAP_COMPOSITOR_ROUNDED );
    }
}

/***********************************************************************
 *           win32u_dwm_bridge_resolve_effects
 */
void win32u_dwm_bridge_resolve_effects( const struct dwm_bridge_window_state *state,
                                        struct dwm_bridge_effects *effects )
{
    if (!state || !effects) return;
    resolve_effects_internal( state, effects );
}

/***********************************************************************
 *           win32u_dwm_bridge_query_window
 *
 * Compute the backend-neutral DWM bridge state for a Win32 window. Backends
 * only provide surface-role context and layered attribute tracking; owner,
 * visibility, popup classification, opaque hint, and backdrop-blur policy
 * live here once.
 */
BOOL win32u_dwm_bridge_query_window( HWND hwnd, const struct dwm_bridge_window_query *query,
                                      struct dwm_bridge_window_state *state )
{
    struct dwm_bridge_window_query empty = {0};
    DWORD flags = 0;
    COLORREF key = 0;
    BYTE alpha = 0;
    HWND owner, toplevel;
    BOOL visible;

    if (!hwnd || !state) return FALSE;
    if (!query) query = &empty;

    memset( state, 0, sizeof(*state) );
    state->hwnd = hwnd;
    state->owner = owner = NtUserGetWindowRelative( hwnd, GW_OWNER );
    if (owner) toplevel = NtUserGetAncestor( owner, GA_ROOT );
    else toplevel = NtUserGetAncestor( hwnd, GA_ROOT );
    state->toplevel = toplevel;

    state->style = (DWORD)NtUserGetWindowLongW( hwnd, GWL_STYLE );
    state->ex_style = (DWORD)NtUserGetWindowLongW( hwnd, GWL_EXSTYLE );
    state->managed = query->managed;
    state->fullscreen = query->fullscreen;
    state->shaped = query->shaped;
    state->minimized = !!(state->style & WS_MINIMIZE);
    state->maximized = !!(state->style & WS_MAXIMIZE);
    state->layered = !!(state->ex_style & WS_EX_LAYERED);
    state->layered_attrs_set = query->layered_attrs_set;
    state->effect_flags = query->effect_flags;

    visible = ((state->style & WS_VISIBLE) == WS_VISIBLE) &&
              (!state->layered || state->layered_attrs_set);
    state->visible = visible;

    if (state->layered && NtUserGetLayeredWindowAttributes( hwnd, &key, &alpha, &flags ))
    {
        state->layered_color_key = key;
        state->layered_alpha = alpha;
        state->layered_flags = flags;
    }

    if (query->rects)
    {
        state->window_rect = query->rects->window;
        state->client_rect = query->rects->client;
        state->visible_rect = query->rects->visible;
    }

    state->opaque_hint = dwm_bridge_window_opaque_hint( state->layered, state->shaped );
    state->layered_translucent = dwm_bridge_layer_translucent( alpha, flags );
    state->blur_requested = !!(state->effect_flags & DWM_BRIDGE_EFFECT_BACKDROP_BLUR);
    state->backdrop_blur = state->blur_requested;

    if (!visible)
    {
        state->role = DWM_BRIDGE_ROLE_NONE;
    }
    else if (owner && query->owner_surface_present &&
             (state->style & WS_POPUP) &&
             (state->style & WS_CAPTION) != WS_CAPTION &&
             (query->owner_role == DWM_BRIDGE_ROLE_TOPLEVEL ||
              query->owner_role == DWM_BRIDGE_ROLE_POPUP))
    {
        state->role = DWM_BRIDGE_ROLE_POPUP;
    }
    else if (!state->managed && query->owner_surface_present)
    {
        state->role = DWM_BRIDGE_ROLE_SUBSURFACE;
    }
    else
    {
        state->role = DWM_BRIDGE_ROLE_TOPLEVEL;
    }

    resolve_effects_internal( state, &state->effects );

    TRACE( "hwnd=%p owner=%p toplevel=%p role=%u style=%#x ex_style=%#x visible=%u opaque=%u blur=%u shadow=%u rounded=%u\n",
           hwnd, owner, toplevel, state->role, state->style, state->ex_style,
           state->visible, state->effects.opaque_region, state->effects.backdrop_blur,
           state->effects.compositor_shadow, state->effects.compositor_rounded );

    return TRUE;
}
