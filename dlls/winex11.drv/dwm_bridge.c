/*
 * Optional compositor hint adapter for the portable DWM bridge.
 *
 * The neutral bridge core decides whether a backend may emit an optional
 * blur hint. This adapter owns only the X11-specific legacy property name
 * and emission, keeping compositor-specific atoms out of window.c and out
 * of the portable win32u bridge model.
 */

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>

#include "x11drv.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dwm_bridge);

#define KDE_BLUR_ATOM_NAME "_KDE_NET_WM_BLUR_BEHIND_REGION"
#define DISPLAY_ATOM_CACHE_SIZE 8
#define WINDOW_HINT_CACHE_SIZE 64

struct display_atom_cache_entry
{
    Display *display;
    Atom atom;
};

struct window_hint_cache_entry
{
    Display *display;
    Window window;
    BOOL present;
    RECT region;
};

static struct display_atom_cache_entry display_atoms[DISPLAY_ATOM_CACHE_SIZE];
static unsigned int next_display_slot;
static struct window_hint_cache_entry hint_windows[WINDOW_HINT_CACHE_SIZE];
static unsigned int next_window_slot;
static pthread_mutex_t adapter_cache_mutex = PTHREAD_MUTEX_INITIALIZER;

static BOOL display_has_kwin_wm( Display *display )
{
    Window root = DefaultRootWindow( display ), wm_window = 0;
    Atom check_atom = XInternAtom( display, "_NET_SUPPORTING_WM_CHECK", False );
    Atom name_atom = XInternAtom( display, "_NET_WM_NAME", False );
    unsigned char *prop = NULL;
    Atom type;
    int format;
    unsigned long nitems, remaining;
    BOOL ret = FALSE;

    if (XGetWindowProperty( display, root, check_atom, 0, 1, False, XA_WINDOW,
                            &type, &format, &nitems, &remaining, &prop ) == Success &&
        prop && type == XA_WINDOW && format == 32 && nitems >= 1)
        memcpy( &wm_window, prop, sizeof(wm_window) );
    if (prop) XFree( prop );
    prop = NULL;

    if (!wm_window) return FALSE;

    if (XGetWindowProperty( display, wm_window, name_atom, 0, 256, False, AnyPropertyType,
                            &type, &format, &nitems, &remaining, &prop ) == Success &&
        prop && format == 8 && nitems)
    {
        char name[257];
        unsigned long copy = nitems < 256 ? nitems : 256;

        memcpy( name, prop, copy );
        name[copy] = 0;
        ret = strstr( name, "KWin" ) || strstr( name, "kwin" );
    }
    if (prop) XFree( prop );

    if (!ret)
    {
        char *name = NULL;

        if (XFetchName( display, wm_window, &name ) && name)
        {
            ret = strstr( name, "KWin" ) || strstr( name, "kwin" );
            XFree( name );
        }
    }
    return ret;
}

/***********************************************************************
 *           x11drv_dwm_bridge_blur_hint_available
 *
 * Probe whether this X display advertises the optional legacy KDE blur
 * hint path. The atom exists when KWin or another supporting compositor
 * interns it; fall back to the KDE EWMH WM name when KWin has not interned
 * the atom yet. The probe is backend-local and keeps the property name out
 * of init.c/win32u.
 */
BOOL x11drv_dwm_bridge_blur_hint_available( Display *display )
{
    if (!display) return FALSE;
    if (XInternAtom( display, KDE_BLUR_ATOM_NAME, True ) != None) return TRUE;
    return display_has_kwin_wm( display );
}

static Atom get_blur_atom_locked( Display *display )
{
    unsigned int i;

    if (!display) return None;
    for (i = 0; i < DISPLAY_ATOM_CACHE_SIZE; i++)
        if (display_atoms[i].display == display && display_atoms[i].atom != None)
            return display_atoms[i].atom;

    for (i = 0; i < DISPLAY_ATOM_CACHE_SIZE; i++)
        if (!display_atoms[i].display)
            break;
    if (i == DISPLAY_ATOM_CACHE_SIZE) i = next_display_slot++ % DISPLAY_ATOM_CACHE_SIZE;

    display_atoms[i].display = display;
    display_atoms[i].atom = XInternAtom( display, KDE_BLUR_ATOM_NAME, False );
    return display_atoms[i].atom;
}

/***********************************************************************
 *           x11drv_dwm_bridge_forget_window
 *
 * Drop cached X11 hint state for a window before its XID can be reused.
 */
void x11drv_dwm_bridge_forget_window( Display *display, Window win )
{
    unsigned int i;

    pthread_mutex_lock( &adapter_cache_mutex );
    for (i = 0; i < WINDOW_HINT_CACHE_SIZE; i++)
    {
        if (hint_windows[i].display == display && hint_windows[i].window == win)
        {
            hint_windows[i].display = NULL;
            hint_windows[i].window = 0;
            hint_windows[i].present = FALSE;
            memset( &hint_windows[i].region, 0, sizeof(hint_windows[i].region) );
        }
    }
    pthread_mutex_unlock( &adapter_cache_mutex );
}

/***********************************************************************
 *           x11drv_dwm_bridge_sync_layer_hint_state
 *
 * State-aware legacy KDE blur hint sync used by window.c. Blur region comes
 * from neutral bridge state; property writes are deduplicated per display
 * and window.
 */
void x11drv_dwm_bridge_sync_layer_hint_state( Display *display, Window win,
                                              const struct dwm_bridge_window_state *state,
                                              BYTE alpha, DWORD flags )
{
    UINT effect_flags = dwm_bridge_legacy_layer_effect_flags( alpha, flags );
    RECT region = {0};
    BOOL present = win32u_dwm_bridge_blur_hint_enabled( effect_flags ) &&
                   dwm_bridge_blur_region( state, &region );
    struct window_hint_cache_entry *entry;
    unsigned int i, slot;
    Atom atom;

    if (!display || !win) return;

    pthread_mutex_lock( &adapter_cache_mutex );
    slot = WINDOW_HINT_CACHE_SIZE;
    for (i = 0; i < WINDOW_HINT_CACHE_SIZE; i++)
    {
        if (hint_windows[i].display == display && hint_windows[i].window == win)
        {
            slot = i;
            break;
        }
    }
    if (slot == WINDOW_HINT_CACHE_SIZE)
        slot = next_window_slot++ % WINDOW_HINT_CACHE_SIZE;

    entry = &hint_windows[slot];
    if (entry->display == display && entry->window == win &&
        entry->present == present &&
        (!present || (entry->region.left == region.left &&
                      entry->region.top == region.top &&
                      entry->region.right == region.right &&
                      entry->region.bottom == region.bottom)))
    {
        pthread_mutex_unlock( &adapter_cache_mutex );
        return;
    }

    atom = get_blur_atom_locked( display );
    if (atom != None)
    {
        if (present)
        {
            unsigned long payload[4] =
            {
                (unsigned long)region.left, (unsigned long)region.top,
                (unsigned long)region.right, (unsigned long)region.bottom
            };

            XChangeProperty( display, win, atom, XA_CARDINAL, 32, PropModeReplace,
                             (unsigned char *)payload, ARRAYSIZE(payload) );
        }
        else
        {
            XDeleteProperty( display, win, atom );
        }
    }

    entry->display = display;
    entry->window = win;
    entry->present = present;
    entry->region = region;
    pthread_mutex_unlock( &adapter_cache_mutex );
}

/***********************************************************************
 *           x11drv_dwm_bridge_sync_layer_hint
 *
 * Optional legacy KDE blur hint for translucent layered windows. Some
 * compositors honor it; others ignore it. Core capability/predicate decides
 * whether to emit it; standard _NET_WM_WINDOW_OPACITY stays in window.c.
 */
void x11drv_dwm_bridge_sync_layer_hint( Display *display, Window win, BYTE alpha, DWORD flags )
{
    x11drv_dwm_bridge_sync_layer_hint_state( display, win, NULL, alpha, flags );
}
