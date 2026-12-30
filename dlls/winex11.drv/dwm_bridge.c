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

#include <X11/Xlib.h>
#include <X11/Xatom.h>

#include "x11drv.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dwm_bridge);

static Atom kde_blur_atom;

static Atom get_blur_atom( Display *display )
{
    if (!kde_blur_atom)
        kde_blur_atom = XInternAtom( display, "_KDE_NET_WM_BLUR_BEHIND_REGION", False );
    return kde_blur_atom;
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
    unsigned long blur_region[4] = { 0, 0, 0x7fffffff, 0x7fffffff };
    Atom atom = get_blur_atom( display );

    if (win32u_dwm_bridge_blur_hint_enabled( alpha, flags ))
    {
        XChangeProperty( display, win, atom, XA_CARDINAL, 32, PropModeReplace,
                         (unsigned char *)blur_region, ARRAYSIZE(blur_region) );
    }
    else
    {
        XDeleteProperty( display, win, atom );
    }
}
