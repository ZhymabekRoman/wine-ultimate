/*
 * Optional KDE KWin compositor shadow delegation for Wayland surfaces.
 *
 * KWin's org_kde_kwin_shadow_manager is optional: if the compositor does not
 * advertise it, no shadow objects are created and the bridge capability stays
 * unset. When available, this adapter renders an 8-piece 9-slice shadow into
 * SHM tiles and asks KWin to composite it around toplevel/popup surfaces.
 */

#if 0
#pragma makedep unix
#endif

#include "config.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#include "ntstatus.h"

#include "waylanddrv.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(waylanddrv);

#define KDE_SHADOW_SIZE 16
#define KDE_SHADOW_MAX_ALPHA 96

enum kde_shadow_tile
{
    KDE_SHADOW_TILE_LEFT,
    KDE_SHADOW_TILE_TOP_LEFT,
    KDE_SHADOW_TILE_TOP,
    KDE_SHADOW_TILE_TOP_RIGHT,
    KDE_SHADOW_TILE_RIGHT,
    KDE_SHADOW_TILE_BOTTOM_RIGHT,
    KDE_SHADOW_TILE_BOTTOM,
    KDE_SHADOW_TILE_BOTTOM_LEFT,
    KDE_SHADOW_TILE_COUNT
};

struct kde_shadow_tile_spec
{
    int width, height;
};

static const struct kde_shadow_tile_spec kde_shadow_tile_specs[KDE_SHADOW_TILE_COUNT] =
{
    { KDE_SHADOW_SIZE, 1 },       /* left edge: gradient across width */
    { KDE_SHADOW_SIZE, KDE_SHADOW_SIZE }, /* top-left corner */
    { 1, KDE_SHADOW_SIZE },       /* top edge: gradient across height */
    { KDE_SHADOW_SIZE, KDE_SHADOW_SIZE }, /* top-right corner */
    { KDE_SHADOW_SIZE, 1 },       /* right edge */
    { KDE_SHADOW_SIZE, KDE_SHADOW_SIZE }, /* bottom-right corner */
    { 1, KDE_SHADOW_SIZE },       /* bottom edge */
    { KDE_SHADOW_SIZE, KDE_SHADOW_SIZE }, /* bottom-left corner */
};

static uint32_t kde_shadow_alpha_at(int tile, int x, int y, int width, int height)
{
    double dist, maxdist, t;
    double dx, dy;
    unsigned int alpha;

    switch (tile)
    {
    case KDE_SHADOW_TILE_LEFT:
        dist = width - 1 - x;
        maxdist = width - 1;
        break;
    case KDE_SHADOW_TILE_RIGHT:
        dist = x;
        maxdist = width - 1;
        break;
    case KDE_SHADOW_TILE_TOP:
        dist = height - 1 - y;
        maxdist = height - 1;
        break;
    case KDE_SHADOW_TILE_BOTTOM:
        dist = y;
        maxdist = height - 1;
        break;
    case KDE_SHADOW_TILE_TOP_LEFT:
        dx = width - 1 - x;
        dy = height - 1 - y;
        dist = sqrt(dx * dx + dy * dy);
        maxdist = KDE_SHADOW_SIZE;
        break;
    case KDE_SHADOW_TILE_TOP_RIGHT:
        dx = x;
        dy = height - 1 - y;
        dist = sqrt(dx * dx + dy * dy);
        maxdist = KDE_SHADOW_SIZE;
        break;
    case KDE_SHADOW_TILE_BOTTOM_RIGHT:
        dx = x;
        dy = y;
        dist = sqrt(dx * dx + dy * dy);
        maxdist = KDE_SHADOW_SIZE;
        break;
    case KDE_SHADOW_TILE_BOTTOM_LEFT:
        dx = width - 1 - x;
        dy = y;
        dist = sqrt(dx * dx + dy * dy);
        maxdist = KDE_SHADOW_SIZE;
        break;
    default:
        return 0;
    }

    t = maxdist > 0.0 ? dist / maxdist : 1.0;
    if (t > 1.0) t = 1.0;
    if (t < 0.0) t = 0.0;
    alpha = (unsigned int)(KDE_SHADOW_MAX_ALPHA * (1.0 - t) * (1.0 - t) + 0.5);
    if (alpha > 0xff) alpha = 0xff;
    return ((uint32_t)alpha) << 24; /* premultiplied black shadow pixel */
}

static struct wayland_shm_buffer *kde_shadow_create_tile(int tile)
{
    const struct kde_shadow_tile_spec *spec = &kde_shadow_tile_specs[tile];
    struct wayland_shm_buffer *buffer;
    uint32_t *pixels;
    int x, y;

    buffer = wayland_shm_buffer_create(spec->width, spec->height, WL_SHM_FORMAT_ARGB8888);
    if (!buffer) return NULL;
    pixels = buffer->map_data;

    for (y = 0; y < spec->height; y++)
        for (x = 0; x < spec->width; x++)
            pixels[y * spec->width + x] = kde_shadow_alpha_at(tile, x, y,
                                                              spec->width, spec->height);

    return buffer;
}

/***********************************************************************
 *           wayland_surface_destroy_kde_shadow_buffers
 */
void wayland_surface_destroy_kde_shadow_buffers(struct wayland_surface *surface)
{
    int i;

    for (i = 0; i < KDE_SHADOW_TILE_COUNT; i++)
    {
        if (!surface->kde_shadow_buffers[i]) continue;
        wayland_shm_buffer_unref(surface->kde_shadow_buffers[i]);
        surface->kde_shadow_buffers[i] = NULL;
    }
}

/***********************************************************************
 *           wayland_surface_clear_kde_shadow
 */
void wayland_surface_clear_kde_shadow(struct wayland_surface *surface)
{
    if (!surface->kde_shadow) return;

    if (process_wayland.org_kde_kwin_shadow_manager && surface->wl_surface)
        org_kde_kwin_shadow_manager_unset(process_wayland.org_kde_kwin_shadow_manager,
                                          surface->wl_surface);
    org_kde_kwin_shadow_destroy(surface->kde_shadow);
    surface->kde_shadow = NULL;
}

/***********************************************************************
 *           wayland_surface_update_kde_shadow
 */
BOOL wayland_surface_update_kde_shadow(struct wayland_surface *surface)
{
    struct org_kde_kwin_shadow *shadow;
    int i;

    if (!surface || !surface->wl_surface) return FALSE;
    if (surface->kde_shadow) return TRUE;
    if (!process_wayland.org_kde_kwin_shadow_manager) return FALSE;
    if (surface->role != WAYLAND_SURFACE_ROLE_TOPLEVEL &&
        surface->role != WAYLAND_SURFACE_ROLE_POPUP)
        return FALSE;

    for (i = 0; i < KDE_SHADOW_TILE_COUNT; i++)
    {
        if (surface->kde_shadow_buffers[i]) continue;
        if (!(surface->kde_shadow_buffers[i] = kde_shadow_create_tile(i)))
            goto err;
    }

    shadow = org_kde_kwin_shadow_manager_create(
        process_wayland.org_kde_kwin_shadow_manager, surface->wl_surface);
    if (!shadow) goto err;

    org_kde_kwin_shadow_attach_left(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_LEFT]->wl_buffer);
    org_kde_kwin_shadow_attach_top_left(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_TOP_LEFT]->wl_buffer);
    org_kde_kwin_shadow_attach_top(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_TOP]->wl_buffer);
    org_kde_kwin_shadow_attach_top_right(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_TOP_RIGHT]->wl_buffer);
    org_kde_kwin_shadow_attach_right(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_RIGHT]->wl_buffer);
    org_kde_kwin_shadow_attach_bottom_right(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_BOTTOM_RIGHT]->wl_buffer);
    org_kde_kwin_shadow_attach_bottom(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_BOTTOM]->wl_buffer);
    org_kde_kwin_shadow_attach_bottom_left(shadow, surface->kde_shadow_buffers[KDE_SHADOW_TILE_BOTTOM_LEFT]->wl_buffer);

    org_kde_kwin_shadow_set_left_offset(shadow, wl_fixed_from_int(KDE_SHADOW_SIZE));
    org_kde_kwin_shadow_set_top_offset(shadow, wl_fixed_from_int(KDE_SHADOW_SIZE));
    org_kde_kwin_shadow_set_right_offset(shadow, wl_fixed_from_int(KDE_SHADOW_SIZE));
    org_kde_kwin_shadow_set_bottom_offset(shadow, wl_fixed_from_int(KDE_SHADOW_SIZE));
    org_kde_kwin_shadow_commit(shadow);

    surface->kde_shadow = shadow;
    TRACE("hwnd=%p surface=%p shadow=%p\n", surface->hwnd, surface->wl_surface, shadow);
    return TRUE;

err:
    wayland_surface_destroy_kde_shadow_buffers(surface);
    ERR("Failed to create KDE compositor shadow for hwnd=%p\n", surface->hwnd);
    return FALSE;
}
