/*
 * Copyright 2020 Nikolay Sivov for CodeWeavers
 * Copyright 2023 Zhiyi Zhang for CodeWeavers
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
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "ntstatus.h"
#define WIN32_NO_STATUS
#define COBJMACROS
#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
#include "winternl.h"
#include "objidl.h"
#include "dcomp_private.h"
#include "dxgi.h"
#include "dwmapi.h"
#include "d3d11_4.h"
#include <ddk/d3dkmthk.h>
#include "ntgdi.h"
#include "wine/server.h"
#include "wine/wined3d.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(dcomp);

/* D3DKMTWaitForVerticalBlankEvent (d3d11.spec, exported by d3d11.dll; the
 * winex11 build is a stub that returns immediately) and the win32u syscall it
 * forwards to on real hardware. Resolved at runtime: the spec stubs are not
 * present in the import libraries. The caller measures the wait to tell a
 * real vertical-blank signal from the stub's immediate return. */
typedef struct
{
    D3DKMT_HANDLE hDevice;
} D3DKMT_WAITFORVERTICALBLANKEVENT;

typedef NTSTATUS (WINAPI *pfn_wait_vblank)( const D3DKMT_WAITFORVERTICALBLANKEVENT *params );

static CRITICAL_SECTION composite_render_cs;
static CRITICAL_SECTION_DEBUG composite_render_debug =
{
    0, 0, &composite_render_cs,
    { &composite_render_debug.ProcessLocksList, &composite_render_debug.ProcessLocksList },
      0, 0, { (DWORD_PTR)(__FILE__ ": composite_render_cs") }
};
static CRITICAL_SECTION composite_render_cs = { &composite_render_debug, -1, 0, 0, 0, 0 };

void dcomp_render_lock(void)
{
    EnterCriticalSection(&composite_render_cs);
}

void dcomp_render_unlock(void)
{
    LeaveCriticalSection(&composite_render_cs);
}

BOOL dcomp_render_trylock(void)
{
    return TryEnterCriticalSection(&composite_render_cs);
}

static BOOL CALLBACK find_top_level_window_proc(HWND hwnd, LPARAM lparam)
{
    HWND *out_hwnd = (HWND *)lparam;
    WCHAR class_name[256];

    if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
        return TRUE;

    if (GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD)
        return TRUE;

    RealGetWindowClassW(hwnd, class_name, ARRAY_SIZE(class_name));
    if (!wcscmp(class_name, L"Progman") || !wcscmp(class_name, L"Shell_TrayWnd") ||
        !wcscmp(class_name, L"static") || !wcscmp(class_name, L"Message") ||
        !wcscmp(class_name, L"WineConsoleClass"))
        return TRUE;

    *out_hwnd = hwnd;
    return FALSE;
}

HWND find_root_top_level_window(void)
{
    HWND hwnd = FindWindowW(L"Windows.UI.Core.CoreWindow", NULL);
    if (!hwnd) hwnd = FindWindowW(L"WinUIDesktopWin32WindowClass", NULL);
    if (!hwnd) hwnd = GetActiveWindow();
    if (!hwnd) hwnd = GetForegroundWindow();
    if (!hwnd || hwnd == GetDesktopWindow())
    {
        HWND found_hwnd = NULL;
        EnumWindows(find_top_level_window_proc, (LPARAM)&found_hwnd);
        hwnd = found_hwnd;
    }
    if (hwnd)
    {
        HWND root = GetAncestor(hwnd, GA_ROOT);
        if (root) hwnd = root;
    }
    return hwnd;
}

/*
 * Single-pass composite: one device-context state, one back-buffer clear and
 * one present per target per composite tick. composite_device() opens a pass
 * on a target before rendering its visual tree's frames and closes it after
 * the last frame of that target: every visual of one window is drawn into
 * one back buffer (in z-order, each quad placed and clipped by its own
 * projection matrix) and the window is updated with one present.
 */
static void composite_target_begin(struct composition_target *target)
{
    target->composite_batch_active = TRUE;
    target->composite_batch_cleared = FALSE;
    SetRect(&target->composite_batch_rect, 0, 0, 0, 0);
    target->composite_root_hwnd = NULL;
}

static void composite_target_end(struct composition_target *target)
{
    struct wined3d_swapchain *wined3d_swapchain;
    RECT rect;

    if (!target->composite_batch_active)
        return;
    target->composite_batch_active = FALSE;
    if (!target->composite_batch_cleared || !target->composite_context)
        return;

    ID3D11DeviceContext_Flush(target->composite_context);

    rect = target->composite_batch_rect;
    if ((wined3d_swapchain = dxgi_get_wined3d_swapchain((struct IDXGISwapChain *)target->composite_swapchain))
            && target->composite_root_hwnd && rect.right > rect.left && rect.bottom > rect.top)
    {
        HWND present_hwnd = (target->composite_hwnd && IsWindow(target->composite_hwnd))
                ? target->composite_hwnd : target->composite_root_hwnd;
        wined3d_swapchain_present(wined3d_swapchain, NULL, NULL, present_hwnd, 0, 0);
        TRACE("DCOMP: batch-presented %ldx%ld at %ld,%ld to hwnd %p\n",
                rect.right - rect.left, rect.bottom - rect.top, rect.left, rect.top,
                present_hwnd);
    }
}

/*
 * Locking: dcomp_cs protects the composition object graph - the device list,
 * the target lists, the visual trees and the per-target bookkeeping. It may
 * only be held across pure memory operations on dcomp's own objects, plus a
 * refcount bump on one. Entering Direct3D, Direct2D, GDI, the window manager
 * or the window server from inside the critical section inverts against the
 * threads that call into dcomp from those subsystems - a browser compositor
 * thread calling SetContent() already owns the Direct3D device lock, and the
 * window server is the queue every thread of the process is serialised on -
 * and that inversion parks the composite thread inside the critical section
 * for a full 60 second critical section timeout, which blocks visual
 * attachment and everything that follows it.
 *
 * A refresh tick therefore runs in five steps: collect the shared visual
 * handles and the target snapshots with the critical section held; resolve
 * those handles with the window server and resolve the window each target
 * composites into with the critical section released; flatten the visual trees
 * into a list of self-contained render jobs with the critical section held;
 * take the Direct3D references and blit with the critical section released;
 * write the bookkeeping back with the critical section held.
 *
 * Content, Direct2D contexts and interop targets are only ever referenced by
 * the visual that owns them, so a frame keeps the visual alive while it
 * records their pointers, and the objects released by a dcomp entry point that
 * owns the critical section are deferred to the reclaim list below and dropped
 * at the start of the next tick. A recorded pointer therefore cannot be freed
 * while a frame is in flight.
 */

static struct list dcomp_reclaim_list = LIST_INIT(dcomp_reclaim_list);

struct dcomp_reclaim_entry
{
    IUnknown *object;
    struct list entry;
};

BOOL dcomp_has_active_composite_thread(void)
{
    struct composition_device *dev;
    BOOL active = FALSE;

    dcomp_lock();
    LIST_FOR_EACH_ENTRY(dev, &dcomp_devices, struct composition_device, dev_entry)
    {
        if (dev->thread)
        {
            LONG state = InterlockedCompareExchange(&dev->thread_exited, 0, 0);
            if (state == 0 || state == 3) /* 3: running, cleanup handed to thread */
            {
                active = TRUE;
                break;
            }
        }
    }
    dcomp_unlock();
    return active;
}

void dcomp_reclaim_push(IUnknown *object)
{
    struct dcomp_reclaim_entry *entry;

    if (!object)
        return;

    if (!dcomp_has_active_composite_thread())
    {
        IUnknown_Release(object);
        return;
    }

    if (TryEnterCriticalSection(&composite_render_cs))
    {
        dcomp_reclaim_drain();
        IUnknown_Release(object);
        LeaveCriticalSection(&composite_render_cs);
        return;
    }

    entry = malloc(sizeof(*entry));
    if (!entry)
    {
        /* Out of memory: releasing here is safe on the caller's side, which is
         * dropping the last dcomp reference and is not inside the composite
         * tick that recorded the pointer. */
        IUnknown_Release(object);
        return;
    }

    entry->object = object;
    dcomp_lock();
    list_add_tail(&dcomp_reclaim_list, &entry->entry);
    dcomp_unlock();
}

void dcomp_reclaim_drain(void)
{
    struct dcomp_reclaim_entry *entry, *entry_next;
    struct list list;

    list_init(&list);
    dcomp_lock();
    LIST_FOR_EACH_ENTRY_SAFE(entry, entry_next, &dcomp_reclaim_list, struct dcomp_reclaim_entry, entry)
    {
        list_remove(&entry->entry);
        list_add_tail(&list, &entry->entry);
    }
    dcomp_unlock();

    /* Releasing enters Direct3D and GDI: run with the critical section released. */
    LIST_FOR_EACH_ENTRY_SAFE(entry, entry_next, &list, struct dcomp_reclaim_entry, entry)
    {
        list_remove(&entry->entry);
        IUnknown_Release(entry->object);
        free(entry);
    }
}

/* One queued blit: the pointers it needs, with the references that keep the
 * dcomp objects alive across the render pass. */
struct composite_frame
{
    struct composition_target *target;
    struct composition_visual *visual;        /* refcounted */
    struct composition_surface *surface;      /* refcounted, set for the fallback blit */
    IUnknown *content;                        /* raw visual->content, referenced at render time */
    ID2D1DeviceContext *device_context;       /* raw visual->device_context */
    ID2D1GdiInteropRenderTarget *interop;     /* raw visual->interop */
    IUnknown *frame_content;                  /* references taken outside the critical section */
    ID2D1DeviceContext *frame_context;
    ID2D1GdiInteropRenderTarget *frame_interop;
    unsigned int version;                     /* content_version this frame renders */
    unsigned int transform_version;           /* accumulated transform/effect version */
    HWND target_hwnd;
    POINT pt;                                 /* accumulated visual offset chain */
    D3DMATRIX world_transform;                /* accumulated 3D transform to target space */
    D2D_RECT_F target_clip;                   /* accumulated clip in target space */
    BOOL has_clip;
    BOOL has_backdrop_clip;
    D2D_RECT_F backdrop_clip;
    float backdrop_radius;
    BOOL has_transform;
    BOOL is_fallback;
    BOOL rendered;
    BOOL culled;
};

/* A target plus the window it composites into, for the steps that must run
 * outside the critical section. */
struct target_snapshot
{
    struct composition_target *target;        /* refcounted */
    struct composition_visual *root;          /* refcounted, may be NULL */
    struct composition_visual *container;     /* refcounted, may be NULL */
    struct composition_target *host_target;   /* refcounted, may be NULL */
    HWND hwnd;
    HWND resolved_hwnd;
    BOOL needs_hwnd;
    BOOL use_container;
    BOOL hwnd_gone;
};

static BOOL visual_get_clip_rect(const struct composition_visual *visual, D2D_RECT_F *rect);
static FLOAT visual_get_clip_radius(const struct composition_visual *visual);
static void composite_frame_cleanup(struct composite_frame *frame);

static struct composite_frame *device_alloc_frame(struct composition_device *device)
{
    if (device->frame_buf_count == device->frame_buf_cap)
    {
        unsigned int new_cap = device->frame_buf_cap ? device->frame_buf_cap * 2 : 16;
        struct composite_frame *new_buf = realloc(device->frame_buf, new_cap * sizeof(*new_buf));
        if (!new_buf)
            return NULL;
        device->frame_buf = new_buf;
        device->frame_buf_cap = new_cap;
    }
    return &device->frame_buf[device->frame_buf_count++];
}

static struct target_snapshot *device_alloc_snapshot(struct composition_device *device)
{
    if (device->snap_buf_count == device->snap_buf_cap)
    {
        unsigned int new_cap = device->snap_buf_cap ? device->snap_buf_cap * 2 : 8;
        struct target_snapshot *new_buf = realloc(device->snap_buf, new_cap * sizeof(*new_buf));
        if (!new_buf)
            return NULL;
        device->snap_buf = new_buf;
        device->snap_buf_cap = new_cap;
    }
    return &device->snap_buf[device->snap_buf_count++];
}

static void device_add_handle(struct composition_device *device, HANDLE handle)
{
    unsigned int i;

    for (i = 0; i < device->handle_buf_count; i++)
        if (device->handle_buf[i] == handle)
            return;

    if (device->handle_buf_count == device->handle_buf_cap)
    {
        unsigned int new_cap = device->handle_buf_cap ? device->handle_buf_cap * 2 : 8;
        HANDLE *new_buf = realloc(device->handle_buf, new_cap * sizeof(*new_buf));
        if (!new_buf)
            return;
        device->handle_buf = new_buf;
        device->handle_buf_cap = new_cap;
    }
    device->handle_buf[device->handle_buf_count++] = handle;
}

static void composite_frame_init(struct composite_frame *frame, struct composition_target *target,
        struct composition_visual *visual, HWND target_hwnd, POINT pt)
{
    frame->target = target;
    frame->visual = visual;
    frame->surface = NULL;
    frame->content = NULL;
    frame->device_context = NULL;
    frame->interop = NULL;
    frame->version = 0;
    frame->transform_version = 0;
    frame->frame_content = NULL;
    frame->frame_context = NULL;
    frame->frame_interop = NULL;
    frame->target_hwnd = target_hwnd;
    frame->pt = pt;
    dcomp_matrix_identity(&frame->world_transform);
    memset(&frame->target_clip, 0, sizeof(frame->target_clip));
    frame->has_clip = FALSE;
    frame->has_backdrop_clip = FALSE;
    memset(&frame->backdrop_clip, 0, sizeof(frame->backdrop_clip));
    frame->backdrop_radius = 0.0f;
    frame->has_transform = FALSE;
    frame->is_fallback = FALSE;
    frame->rendered = FALSE;
    frame->culled = FALSE;
}

static void transform_rect_to_target(const D2D_RECT_F *local_rect, const D3DMATRIX *m, D2D_RECT_F *out)
{
    float xs[4] = { local_rect->left, local_rect->right, local_rect->left, local_rect->right };
    float ys[4] = { local_rect->top, local_rect->top, local_rect->bottom, local_rect->bottom };
    float min_x = 0.0f, min_y = 0.0f, max_x = 0.0f, max_y = 0.0f;
    int i;

    for (i = 0; i < 4; i++)
    {
        float x = xs[i] * m->m[0][0] + ys[i] * m->m[1][0] + m->m[3][0];
        float y = xs[i] * m->m[0][1] + ys[i] * m->m[1][1] + m->m[3][1];
        float w = xs[i] * m->m[0][3] + ys[i] * m->m[1][3] + m->m[3][3];
        if (w > 1e-4f)
        {
            x /= w;
            y /= w;
        }
        if (i == 0 || x < min_x) min_x = x;
        if (i == 0 || y < min_y) min_y = y;
        if (i == 0 || x > max_x) max_x = x;
        if (i == 0 || y > max_y) max_y = y;
    }
    out->left = min_x;
    out->top = min_y;
    out->right = max_x;
    out->bottom = max_y;
}

static BOOL CALLBACK dcomp_find_captured_child_cb(HWND hwnd, LPARAM lparam)
{
    HWND *out = (HWND *)lparam;

    if (GetPropW(hwnd, L"__wine_dcomp_captured_hwnd"))
    {
        *out = hwnd;
        return FALSE;
    }
    return TRUE;
}

static BOOL CALLBACK dcomp_find_captured_hwnd_cb(HWND hwnd, LPARAM lparam)
{
    HWND *out = (HWND *)lparam;

    if (GetPropW(hwnd, L"__wine_dcomp_captured_hwnd"))
    {
        *out = hwnd;
        return FALSE;
    }
    EnumChildWindows(hwnd, dcomp_find_captured_child_cb, lparam);
    return !*out;
}

static void dcomp_sync_captured_hwnd(HWND target_hwnd, struct composition_visual *visual)
{
    HANDLE hwnd_surf;

    if (!visual || !visual->is_shared_proxy)
        return;
    if (!visual->captured_hwnd || !IsWindow(visual->captured_hwnd))
    {
        HWND found = NULL;
        EnumWindows(dcomp_find_captured_hwnd_cb, (LPARAM)&found);
        visual->captured_hwnd = found;
    }
    if (!visual->captured_hwnd)
        return;
    hwnd_surf = GetPropW(visual->captured_hwnd, L"__wine_dcomp_hwnd_surface");
    if (hwnd_surf && hwnd_surf != visual->shared_content_handle)
    {
        visual->shared_content_handle = hwnd_surf;
        visual->content_version++;
    }
}

static void collect_visual_frames(struct composition_device *device, struct composition_target *target,
        struct composition_visual *visual, HWND target_hwnd, float parent_x, float parent_y,
        const D3DMATRIX *parent_transform, BOOL parent_has_transform,
        unsigned int parent_xform_ver, const D2D_RECT_F *parent_clip,
        unsigned int depth, BOOL force_redraw, unsigned int *queued)
{
    struct composition_visual *child, *child_root;
    struct composite_frame *frame;
    D3DMATRIX local_m, world_m, offset_m, parent_world, clip_m;
    D2D_RECT_F local_clip, v_clip, cur_clip;
    const D2D_RECT_F *effective_clip_ptr = parent_clip;
    BOOL local_has, has_transform;
    unsigned int xform_ver;
    float pos_x, pos_y;
    POINT pt;

    if (!visual || depth > 256)
        return;

    if (visual->visibility == DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN)
        return;

    pos_x = parent_x + visual->offset_x;
    pos_y = parent_y + visual->offset_y;
    pt.x = (LONG)floorf(pos_x + 0.5f);
    pt.y = (LONG)floorf(pos_y + 0.5f);

    visual_get_local_transform_3d(visual, &local_m);
    local_has = !dcomp_matrix_is_identity(&local_m);
    xform_ver = parent_xform_ver * 131u + visual_get_transform_version(visual);
    has_transform = parent_has_transform || local_has;

    if (has_transform)
    {
        dcomp_matrix_identity(&offset_m);
        offset_m.m[3][0] = visual->offset_x;
        offset_m.m[3][1] = visual->offset_y;
        if (parent_has_transform && parent_transform)
            parent_world = *parent_transform;
        else
        {
            dcomp_matrix_identity(&parent_world);
            parent_world.m[3][0] = parent_x;
            parent_world.m[3][1] = parent_y;
        }
        dcomp_matrix_multiply(&world_m, &local_m, &offset_m);
        dcomp_matrix_multiply(&world_m, &world_m, &parent_world);
    }
    else
    {
        dcomp_matrix_identity(&world_m);
        world_m.m[3][0] = pos_x;
        world_m.m[3][1] = pos_y;
    }

    if (visual_get_clip_rect(visual, &local_clip))
    {
        if (parent_has_transform && parent_transform)
        {
            dcomp_matrix_identity(&offset_m);
            offset_m.m[3][0] = visual->offset_x;
            offset_m.m[3][1] = visual->offset_y;
            dcomp_matrix_multiply(&clip_m, &offset_m, parent_transform);
            transform_rect_to_target(&local_clip, &clip_m, &v_clip);
        }
        else
        {
            v_clip.left = pos_x + local_clip.left;
            v_clip.top = pos_y + local_clip.top;
            v_clip.right = pos_x + local_clip.right;
            v_clip.bottom = pos_y + local_clip.bottom;
        }
        if (parent_clip)
        {
            cur_clip.left = max(parent_clip->left, v_clip.left);
            cur_clip.top = max(parent_clip->top, v_clip.top);
            cur_clip.right = min(parent_clip->right, v_clip.right);
            cur_clip.bottom = min(parent_clip->bottom, v_clip.bottom);
        }
        else
        {
            cur_clip = v_clip;
        }
        effective_clip_ptr = &cur_clip;
        if (!visual_tree_has_content(visual))
        {
            FLOAT radius = visual_get_clip_radius(visual);
            if (radius > 0.0f && cur_clip.right > cur_clip.left && cur_clip.bottom > cur_clip.top)
            {
                target->has_backdrop_clip = TRUE;
                target->backdrop_clip = cur_clip;
                target->backdrop_radius = radius;
            }
        }
    }

    if (visual->shared_visual_handle)
    {
        TRACE("DCOMP: walking publisher visual %p handle %p\n", visual, visual->shared_visual_handle);
        child_root = resolve_shared_visual_root(visual->shared_visual_handle);
        TRACE("DCOMP: resolved shared root %p (visual %p)\n", child_root, visual);
        if (child_root && child_root != visual)
            collect_visual_frames(device, target, child_root, target_hwnd, pos_x, pos_y, &world_m,
                    has_transform, xform_ver, effective_clip_ptr, depth + 1, force_redraw, queued);

        if (!*queued && !visual_tree_has_content(child_root) && g_last_rendered_surface
                && InterlockedCompareExchange(&g_last_rendered_surface->ref, 0, 0) > 0
                && g_last_rendered_surface->physical_surface
                && g_last_rendered_surface != target->composited_surface)
        {
            if ((frame = device_alloc_frame(device)))
            {
                composite_frame_init(frame, target, visual, target_hwnd, pt);
                frame->surface = g_last_rendered_surface;
                frame->world_transform = world_m;
                frame->has_transform = has_transform;
                frame->transform_version = xform_ver;
                if (effective_clip_ptr)
                {
                    frame->target_clip = *effective_clip_ptr;
                    frame->has_clip = TRUE;
                }
                IDCompositionSurfaceUnknown_AddRef(&frame->surface->IDCompositionSurfaceUnknown_iface);
                IDCompositionVisual_AddRef((IDCompositionVisual *)&visual->IDCompositionVisualUnknown_iface);
                frame->is_fallback = TRUE;
                (*queued)++;
            }
        }
    }

    /* A proxy has no content of its own: its pixels come from the publisher's
     * surface, which changes on every publisher frame, so queue it every tick. */
    {
        unsigned int content_ver = visual->content_version;
        BOOL has_drawn_content = TRUE;
        if (visual->content)
        {
            struct composition_surface *surf = unsafe_impl_from_IDCompositionSurface((IDCompositionSurface *)visual->content);
            if (surf)
            {
                if (surf->source_swapchain)
                {
                    UINT present_count = 0;
                    device->last_has_swapchain = TRUE;
                    if (SUCCEEDED(IDXGISwapChain_GetLastPresentCount(surf->source_swapchain, &present_count)))
                    {
                        if (!present_count)
                            has_drawn_content = FALSE;
                        else
                            content_ver += present_count + 1;
                    }
                }
                else if (surf->factory && !surf->content_version)
                    has_drawn_content = FALSE;
                content_ver += surf->content_version;
            }
            else if (visual->wined3d_swapchain)
            {
                UINT present_count = 0;
                device->last_has_swapchain = TRUE;
                if (SUCCEEDED(IDXGISwapChain_GetLastPresentCount((IDXGISwapChain *)visual->content, &present_count)))
                {
                    if (!present_count)
                        has_drawn_content = FALSE;
                    else
                        content_ver += present_count + 1;
                }
            }
        }
        if (visual->is_shared_proxy)
        {
            dcomp_sync_captured_hwnd(target_hwnd, visual);
            content_ver = visual->content_version;
        }
        if (visual->is_shared_proxy && visual->shared_content_handle)
        {
            if (visual->shm_ptr && visual->shm_kmt_handle == visual->shared_content_handle)
            {
                UINT seq = visual->shm_ptr[3];
                if (seq && !(seq & 1))
                {
                    RECT crc = {0};
                    content_ver += (seq >> 1) + 1;
                    if (target_hwnd && GetClientRect(target_hwnd, &crc))
                        content_ver ^= ((UINT)crc.right << 16) ^ (UINT)crc.bottom;
                }
                else
                    content_ver = visual->composited_version;
            }
            else
            {
                /* SHM not opened yet: retry until producer creates it on first Present. */
                content_ver = visual->composited_version + 1;
            }
        }
        if (((visual->is_shared_proxy && visual->shared_content_handle)
                    || (visual->content && has_drawn_content))
                && (force_redraw
                    || content_ver != visual->composited_version
                    || xform_ver != visual->composited_transform_version
                    || visual->composited_hwnd != target_hwnd))
        {
            if ((frame = device_alloc_frame(device)))
            {
                composite_frame_init(frame, target, visual, target_hwnd, pt);
                frame->content = visual->content;
                frame->device_context = visual->device_context;
                frame->interop = visual->interop;
                frame->version = content_ver;
                frame->transform_version = xform_ver;
                frame->world_transform = world_m;
                frame->has_transform = has_transform;
                if (effective_clip_ptr)
                {
                    frame->target_clip = *effective_clip_ptr;
                    frame->has_clip = TRUE;
                }
                IDCompositionVisual_AddRef((IDCompositionVisual *)&visual->IDCompositionVisualUnknown_iface);
                (*queued)++;
                /* A dirty parent clears/repaints the target backbuffer: force all
                 * descendant visuals (e.g. WebView2 shared proxy) to draw on top in
                 * the exact same batch pass so they are never overwritten. */
                force_redraw = TRUE;
            }
        }
    }

    LIST_FOR_EACH_ENTRY(child, &visual->child_visuals, struct composition_visual, entry)
        collect_visual_frames(device, target, child, target_hwnd, pos_x, pos_y, &world_m,
                has_transform, xform_ver, effective_clip_ptr, depth + 1, force_redraw, queued);
}

/* Pure memory: gather the shared visual handles in use, so that the window
 * server round-trips that resolve them can run outside the critical section. */
static void collect_visual_handles(struct composition_device *device, struct composition_visual *visual,
        unsigned int depth, BOOL *has_shared)
{
    struct composition_visual *child;

    if (!visual || depth > 256)
        return;

    if (visual->is_shared_proxy)
        *has_shared = TRUE;

    if (visual->shared_visual_handle)
    {
        *has_shared = TRUE;
        device_add_handle(device, visual->shared_visual_handle);
    }

    LIST_FOR_EACH_ENTRY(child, &visual->child_visuals, struct composition_visual, entry)
        collect_visual_handles(device, child, depth + 1, has_shared);
}

static void snapshot_device_targets(struct composition_device *device, BOOL *has_shared)
{
    struct composition_target *target;
    struct target_snapshot *snap;

    device->snap_buf_count = 0;
    device->handle_buf_count = 0;

    dcomp_lock();
    LIST_FOR_EACH_ENTRY(target, &device->targets, struct composition_target, entry)
    {
        if (!target->committed)
            continue;

        if (!(snap = device_alloc_snapshot(device)))
            continue;

        snap->target = target;
        IDCompositionTarget_AddRef(&target->IDCompositionTarget_iface);
        snap->root = target->root ? impl_from_IDCompositionVisual(target->root) : NULL;
        if (snap->root)
            IDCompositionVisual_AddRef((IDCompositionVisual *)&snap->root->IDCompositionVisualUnknown_iface);
        snap->hwnd = target->hwnd;
        snap->resolved_hwnd = NULL;
        snap->needs_hwnd = FALSE;
        snap->use_container = FALSE;
        snap->hwnd_gone = FALSE;
        snap->container = NULL;
        snap->host_target = NULL;

        if (target->shared_visual_handle)
        {
            *has_shared = TRUE;
            device_add_handle(device, target->shared_visual_handle);
        }

        if (target->root)
            collect_visual_handles(device, impl_from_IDCompositionVisual(target->root), 0, has_shared);
    }
    dcomp_unlock();
}

static BOOL warm_shared_visual_cache(struct composition_device *device)
{
    BOOL has_cross_process = FALSE;
    unsigned int i;

    /* Window server round-trips, outside the critical section. */
    for (i = 0; i < device->handle_buf_count; i++)
    {
        HANDLE h = device->handle_buf[i];
        IDCompositionVisual *root = shared_visual_query_root(h);
        struct composition_visual *root_impl = root ? impl_from_IDCompositionVisual(root) : NULL;

        dcomp_lock();
        shared_visual_cache_set(h, root);
        if (!root_impl || root_impl->is_shared_proxy || !shared_visual_has_in_process_target(h, root_impl))
            has_cross_process = TRUE;
        dcomp_unlock();
    }
    return has_cross_process;
}

static void resolve_target_windows(struct composition_device *device, BOOL *any_needs_hwnd)
{
    unsigned int i;

    for (i = 0; i < device->snap_buf_count; i++)
    {
        struct target_snapshot *snap = &device->snap_buf[i];
        if (snap->hwnd)
        {
            if (IsWindow(snap->hwnd))
                continue;
            /* The target was bound to a window that has been destroyed (for
             * example a closing popup). Do not fall back to the root window:
             * that would composite the popup target's cleared, window-sized
             * back buffer into the main window as a gray flash. */
            snap->hwnd_gone = TRUE;
            continue;
        }
        snap->needs_hwnd = TRUE;
        *any_needs_hwnd = TRUE;
    }
}

/* A target without a usable window is attached to the visual tree that hosts it.
 * The walk itself is memory plus cache lookups; the window calls that follow it
 * run outside the critical section. */
static void find_target_containers(struct composition_device *device)
{
    struct composition_target *host_target;
    unsigned int i;

    dcomp_lock();
    for (i = 0; i < device->snap_buf_count; i++)
    {
        struct target_snapshot *snap = &device->snap_buf[i];
        if (!snap->needs_hwnd)
            continue;

        snap->container = find_root_visual_container(snap->target, &host_target);
        if (host_target && !host_target->hwnd)
        {
            struct composition_target *cur = host_target, *up_host = NULL;
            unsigned int hops = 0;

            while (cur && !cur->hwnd && hops++ < 8)
            {
                if (!find_root_visual_container(cur, &up_host) || !up_host || up_host == cur)
                    break;
                cur = up_host;
            }
            if (cur && cur->hwnd)
                host_target = cur;
        }
        if (snap->container)
            IDCompositionVisual_AddRef((IDCompositionVisual *)&snap->container->IDCompositionVisualUnknown_iface);
        if ((snap->host_target = host_target))
            IDCompositionTarget_AddRef(&host_target->IDCompositionTarget_iface);
    }
    dcomp_unlock();
}

/* Window manager calls: validate the window each snapshot will composite into,
 * with dcomp_cs released, so that the applying step below is pure memory. */
static void validate_target_windows(struct composition_device *device)
{
    unsigned int i;

    for (i = 0; i < device->snap_buf_count; i++)
    {
        struct target_snapshot *snap = &device->snap_buf[i];
        if (!snap->needs_hwnd)
            continue;

        if (snap->host_target && snap->host_target->hwnd && IsWindow(snap->host_target->hwnd))
        {
            HWND host_root = GetAncestor(snap->host_target->hwnd, GA_ROOT);
            snap->use_container = TRUE;
            snap->resolved_hwnd = (host_root && IsWindow(host_root)) ? host_root : snap->host_target->hwnd;
            continue;
        }

        snap->resolved_hwnd = find_root_top_level_window();
    }
}

static void collect_device_frames(struct composition_device *device, LONG *out_tree_ver, LONG *out_xform_ver)
{
    struct composition_visual *root;
    D3DMATRIX identity;
    unsigned int i;

    device->frame_buf_count = 0;
    dcomp_matrix_identity(&identity);
    dcomp_lock();
    *out_tree_ver = InterlockedCompareExchange(&dcomp_tree_version, 0, 0);
    *out_xform_ver = InterlockedCompareExchange(&dcomp_transform_version, 0, 0);
    for (i = 0; i < device->snap_buf_count; i++)
    {
        struct target_snapshot *snap = &device->snap_buf[i];
        struct composition_target *target = snap->target;

        if (snap->hwnd_gone)
            continue;

        if (!(root = snap->root))
            continue;

        if (target->hwnd)
        {
            HWND p = target->hwnd;
            BOOL captured = FALSE;
            while (p)
            {
                if (GetPropW(p, L"__wine_dcomp_captured_hwnd"))
                {
                    captured = TRUE;
                    break;
                }
                p = GetParent(p);
            }
            if (captured)
                continue;
        }

        if (snap->needs_hwnd)
        {
            if (snap->use_container && !root->parent)
            {
                target->hwnd = snap->resolved_hwnd;
                root->parent = snap->container;
            }
            else if (snap->resolved_hwnd)
            {
                target->hwnd = snap->resolved_hwnd;
            }
        }

        if (target_delegates_to_in_process_target(target, root))
        {
            target->needs_redraw = FALSE;
            continue;
        }

        {
            unsigned int target_start = device->frame_buf_count;
            unsigned int target_queued = 0;
            BOOL force = target->needs_redraw;
            target->needs_redraw = FALSE;
            target->has_backdrop_clip = FALSE;
            collect_visual_frames(device, target, root, target->hwnd, 0.0f, 0.0f,
                    &identity, FALSE, 0, NULL, 0, force, &target_queued);
            if (!force && target_queued > 0)
            {
                /* Any dirty visual clears and repaints the target backbuffer:
                 * re-collect the entire target in full z-order so sibling and
                 * earlier visuals (e.g. Paint canvas) are never erased by
                 * light_clear when only one visual was dirty. */
                unsigned int j;
                for (j = target_start; j < device->frame_buf_count; j++)
                    composite_frame_cleanup(&device->frame_buf[j]);
                device->frame_buf_count = target_start;
                target_queued = 0;
                target->has_backdrop_clip = FALSE;
                collect_visual_frames(device, target, root, target->hwnd, 0.0f, 0.0f,
                        &identity, FALSE, 0, NULL, 0, TRUE, &target_queued);
            }
            if (target->has_backdrop_clip)
            {
                unsigned int j;
                for (j = target_start; j < device->frame_buf_count; j++)
                {
                    device->frame_buf[j].has_backdrop_clip = TRUE;
                    device->frame_buf[j].backdrop_clip = target->backdrop_clip;
                    device->frame_buf[j].backdrop_radius = target->backdrop_radius;
                }
            }
        }
    }
    dcomp_unlock();
}

/* Visual opacity: an effect group (IDCompositionEffectGroup, set via
 * SetEffectGroup / IDCompositionVisual2::SetOpacity) carries it; a visual
 * without one is fully opaque. Pure memory, dcomp_cs-protected fields. */
static inline struct dcomp_transform *impl_from_effect_group(IDCompositionEffectGroup *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_transform, IDCompositionEffectGroup_iface);
}

static inline struct dcomp_transform *impl_from_rectangle_clip(IDCompositionRectangleClip *iface)
{
    return CONTAINING_RECORD(iface, struct dcomp_transform, IDCompositionRectangleClip_iface);
}

static float visual_get_opacity(const struct composition_visual *visual)
{
    struct dcomp_transform *transform;

    if (visual->effect)
    {
        transform = unsafe_impl_from_dcomp_transform((IUnknown *)visual->effect);
        if (transform && transform->kind == OBJECT_EFFECT_GROUP)
            return transform->opacity;
    }

    if (visual->transform)
    {
        transform = unsafe_impl_from_dcomp_transform((IUnknown *)visual->transform);
        if (transform && transform->kind == OBJECT_EFFECT_GROUP)
            return transform->opacity;
    }
    return 1.0f;
}

/* Visual clip rectangle in content coordinates: a rectangle clip object set
 * via SetClipObject overrides the rectangle set via SetClip. Returns FALSE
 * when the visual has no effective clip. */
static BOOL visual_get_clip_rect(const struct composition_visual *visual, D2D_RECT_F *rect)
{
    IDCompositionRectangleClip *rectangle_clip;
    struct dcomp_transform *transform;

    if (visual->clip && SUCCEEDED(IDCompositionClip_QueryInterface(visual->clip,
            &IID_IDCompositionRectangleClip, (void **)&rectangle_clip)))
    {
        transform = impl_from_rectangle_clip(rectangle_clip);
        rect->left = transform->clip_left;
        rect->top = transform->clip_top;
        rect->right = transform->clip_right;
        rect->bottom = transform->clip_bottom;
        IDCompositionRectangleClip_Release(rectangle_clip);
        return rect->right > rect->left && rect->bottom > rect->top;
    }

    if (visual->has_rect_clip && visual->rect_clip.right > visual->rect_clip.left
            && visual->rect_clip.bottom > visual->rect_clip.top)
    {
        *rect = visual->rect_clip;
        return TRUE;
    }
    return FALSE;
}

static FLOAT visual_get_clip_radius(const struct composition_visual *visual)
{
    IDCompositionRectangleClip *rectangle_clip;
    struct dcomp_transform *transform;
    FLOAT radius = 0.0f;

    if (visual->clip && SUCCEEDED(IDCompositionClip_QueryInterface(visual->clip,
            &IID_IDCompositionRectangleClip, (void **)&rectangle_clip)))
    {
        transform = impl_from_rectangle_clip(rectangle_clip);
        radius = transform->clip_tl_radius_x;
        IDCompositionRectangleClip_Release(rectangle_clip);
    }
    return radius;
}

static IDXGISurface *frame_get_surface(struct composite_frame *frame, BOOL *skip_present)
{
    ID3D11Texture2D *texture = NULL;
    IDXGISwapChain1 *swapchain = NULL;
    IDXGISwapChain *swapchain_v1 = NULL;
    IDCompositionSurface *surface = NULL;
    IDXGIResource *dxgi_res = NULL;
    ID3D11Resource *d3d_res = NULL;
    IDXGISurface *dxgi_surface = NULL;
    HRESULT hr;

    if (skip_present)
        *skip_present = FALSE;

    if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_IDCompositionSurface, (void **)&surface)))
    {
        struct composition_surface *surface_impl = unsafe_impl_from_IDCompositionSurface(surface);

        if (surface_impl && surface_impl->source_swapchain)
        {
            UINT present_count = 0;
            if (FAILED(IDXGISwapChain_GetLastPresentCount(surface_impl->source_swapchain, &present_count))
                    || !present_count)
            {
                if (skip_present)
                    *skip_present = TRUE;
                IDCompositionSurface_Release(surface);
                return NULL;
            }
        }

        if (surface_impl)
        {
            if (surface_impl->physical_surface)
                IUnknown_QueryInterface(surface_impl->physical_surface, &IID_IDXGISurface, (void **)&dxgi_surface);
            if (!dxgi_surface && surface_impl->draw_surface)
                ID3D11Texture2D_QueryInterface(surface_impl->draw_surface, &IID_IDXGISurface, (void **)&dxgi_surface);
        }
        if (!dxgi_surface)
            IUnknown_AddRef(surface); /* hand out the surface itself */
        IDCompositionSurface_Release(surface);
    }
    else if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_IDXGISwapChain1, (void **)&swapchain)))
    {
        /* Composition swapchains skip X11 SwapBuffers in dxgi Present1, so the
         * rendered frame stays in buffer 0 rather than rotating to BufferCount - 1.
         * Sample the render-thread snapshot ring from dxgi: d2d1 clears buffer 0
         * when it begins the next frame, and reading it live shows transparent blocks. */
        hr = dxgi_swapchain_get_presented_surface((IDXGISwapChain *)swapchain, &dxgi_surface);
        if (hr == S_FALSE)
        {
            if (skip_present)
                *skip_present = TRUE;
        }
        else if (hr != S_OK)
        {
            hr = IDXGISwapChain1_GetBuffer(swapchain, 0, &IID_IDXGISurface, (void **)&dxgi_surface);
            if (FAILED(hr))
                ERR("Failed to get the swapchain buffer 0, hr %#lx.\n", hr);
        }
        IDXGISwapChain1_Release(swapchain);
    }
    else if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_IDXGISwapChain, (void **)&swapchain_v1)))
    {
        hr = dxgi_swapchain_get_presented_surface(swapchain_v1, &dxgi_surface);
        if (hr == S_FALSE)
        {
            if (skip_present)
                *skip_present = TRUE;
        }
        else if (hr != S_OK)
        {
            hr = IDXGISwapChain_GetBuffer(swapchain_v1, 0, &IID_IDXGISurface, (void **)&dxgi_surface);
            if (FAILED(hr))
                ERR("Failed to get the swapchain front buffer, hr %#lx.\n", hr);
        }
        IDXGISwapChain_Release(swapchain_v1);
    }
    else if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_IDXGISurface, (void **)&dxgi_surface)))
    {
        /* direct IDXGISurface */
    }
    else if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_ID3D11Texture2D, (void **)&texture)))
    {
        ID3D11Texture2D_QueryInterface(texture, &IID_IDXGISurface, (void **)&dxgi_surface);
        ID3D11Texture2D_Release(texture);
    }
    else if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_ID3D11Resource, (void **)&d3d_res)))
    {
        ID3D11Resource_QueryInterface(d3d_res, &IID_IDXGISurface, (void **)&dxgi_surface);
        ID3D11Resource_Release(d3d_res);
    }
    else if (SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_IDXGIResource, (void **)&dxgi_res)))
    {
        IDXGIResource_QueryInterface(dxgi_res, &IID_IDXGISurface, (void **)&dxgi_surface);
        IDXGIResource_Release(dxgi_res);
    }

    return dxgi_surface;
}

/* Region of the window that this visual occupies: its accumulated offset
 * chain position ('pt') and the size of the content being composited. */
static RECT composite_dst_rect(const struct composite_frame *frame, UINT width, UINT height)
{
    RECT rect;

    SetRect(&rect, frame->pt.x, frame->pt.y,
            frame->pt.x + (LONG)width, frame->pt.y + (LONG)height);
    return rect;
}

static void dcomp_raise_shared_proxy_host(HWND target_hwnd, struct composition_visual *visual)
{
    /* Do NOT lower captured_hwnd (Chrome_WidgetWin_1) below target_hwnd in Win32
     * Z-order: Chromium's WindowOcclusionTrackerWin walks GW_HWNDPREV and marks
     * Chrome_WidgetWin_1 OCCLUDED (freezing rendering at seq=4/6) whenever an
     * opaque window of the same size sits above it. Visual/input pass-through is
     * handled on X11 by winex11.drv apply_window_cloak() (1x1 ShapeBounding +
     * empty ShapeInput + SKIP_TASKBAR). */
    (void)target_hwnd;
    (void)visual;
}

/* Diagnostic probe for the blank-vs-content presentation split: copy the
 * shared-proxy surface into a staging texture and FNV-1a hash its bytes so a
 * blank frame is distinguishable from a painted one in the trace. Returns the
 * surface dimensions (width << 16 | height, 0 on failure) so the trace also
 * identifies WHICH buffer was hashed. Only runs while the dcomp trace channel
 * is on (TRACE evaluates its arguments lazily) and at most 64 times per
 * process, time-gated to one probe per 500 ms: the composite thread stops
 * calling this after device teardown, so a call-count budget only ever
 * samples the first few frames and misses late publisher paints. */
static RTL_CRITICAL_SECTION_DEBUG probe_cs_debug;
static CRITICAL_SECTION probe_cs = { &probe_cs_debug, -1, 0, 0, 0, 0 };
/* Returns TRUE when a probe may run now (budget + 500 ms spacing left). */
BOOL shared_proxy_probe_due(void)
{
    static unsigned probes_left = 64;
    static DWORD last_probe_tick;
    DWORD now = GetTickCount();
    BOOL due;

    EnterCriticalSection(&probe_cs);
    due = probes_left && now - last_probe_tick >= 500;
    if (due)
    {
        probes_left--;
        last_probe_tick = now;
    }
    LeaveCriticalSection(&probe_cs);
    return due;
}

unsigned long long shared_proxy_probe_hash(IDXGISurface *dxgi_surface)
{
    ID3D11Device *device = NULL;
    ID3D11DeviceContext *context = NULL;
    ID3D11Texture2D *texture = NULL, *staging = NULL;
    D3D11_TEXTURE2D_DESC desc, staging_desc;
    D3D11_MAPPED_SUBRESOURCE mapped;
    unsigned long long dims = 0;
    unsigned hash = 2166136261u;
    UINT row, pitch, y;

    if (FAILED(IDXGISurface_QueryInterface(dxgi_surface, &IID_ID3D11Texture2D, (void **)&texture)))
        return 0;
    ID3D11Texture2D_GetDesc(texture, &desc);
    dims = ((unsigned long long)desc.Width << 16) | desc.Height;
    if (desc.ArraySize != 1 || desc.SampleDesc.Count != 1
            || !desc.Width || !desc.Height)
        goto done;

    if (FAILED(IDXGISurface_GetDevice(dxgi_surface, &IID_ID3D11Device, (void **)&device)))
        goto done;
    ID3D11Device_GetImmediateContext(device, &context);
    if (!context)
        goto done;

    staging_desc = desc;
    staging_desc.BindFlags = 0;
    staging_desc.MiscFlags = 0;
    staging_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    staging_desc.Usage = D3D11_USAGE_STAGING;
    staging_desc.MipLevels = 1;
    if (FAILED(ID3D11Device_CreateTexture2D(device, &staging_desc, NULL, &staging)))
        goto done;

    if (FAILED(ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging, 0,
            D3D11_MAP_READ, 0, &mapped)))
        goto done;

    pitch = mapped.RowPitch;
    for (y = 0; y < desc.Height; ++y)
    {
        const BYTE *row_ptr = (const BYTE *)mapped.pData + (SIZE_T)y * pitch;
        for (row = 0; row < desc.Width * 4; ++row)
        {
            hash ^= row_ptr[row];
            hash *= 16777619u;
        }
    }
    ID3D11DeviceContext_Unmap(context, (ID3D11Resource *)staging, 0);

done:
    if (staging)
        ID3D11Texture2D_Release(staging);
    if (context)
        ID3D11DeviceContext_Release(context);
    if (device)
        ID3D11Device_Release(device);
    if (texture)
        ID3D11Texture2D_Release(texture);
    return ((unsigned long long)hash << 32) | dims;
}

static void render_composite_frame(struct composite_frame *frame)
{
    IDXGISwapChain *swapchain = NULL;
    struct wined3d_swapchain_desc sc_desc;
    struct composition_visual *visual;
    const D2D_RECT_F *clip;
    IDXGISurface *dxgi_surface;
    RECT dst_rect;
    float opacity;
    BOOL culled = FALSE, skip_present = FALSE;

    /* The frame holds a reference to the visual, so reading its effect-group
     * opacity here is pure memory; the accumulated target-space clip was
     * resolved during collect_visual_frames. */
    visual = frame->visual;
    opacity = visual ? visual_get_opacity(visual) : 1.0f;
    clip = frame->has_clip ? &frame->target_clip : NULL;

    if (frame->is_fallback)
    {
        if (frame->target_hwnd
                && (GetWindowLongW(frame->target_hwnd, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP)
                && (GetWindowLongW(frame->target_hwnd, GWL_STYLE) & WS_POPUP))
        {
            frame->culled = TRUE;
            return;
        }
        TRACE("DCOMP: fallback blitting surface %p to hwnd %p.\n", frame->surface, frame->target_hwnd);
        if (SUCCEEDED(IUnknown_QueryInterface(frame->surface->physical_surface,
                &IID_IDXGISurface, (void **)&dxgi_surface)))
        {
            if (do_composite_dxgi_surface(frame->target, visual, frame->target_hwnd, frame->pt,
                    dxgi_surface, opacity, clip,
                    frame->has_backdrop_clip, &frame->backdrop_clip, frame->backdrop_radius,
                    frame->has_transform, &frame->world_transform, &culled))
                frame->rendered = TRUE;
            else if (culled)
                frame->culled = TRUE;
            IDXGISurface_Release(dxgi_surface);
        }
        return;
    }

    if (visual && visual->is_shared_proxy)
    {
        /* Cross-process shared visual: open the surface the publisher published
         * on this process's device. The window server keys a shared resource by
         * handle, so the texture view wraps the publisher's GPU resource; the
         * composite samples it on the GPU into this target's presentation
         * swapchain. No CPU staging readback on either side. */
        if ((dxgi_surface = shared_proxy_open_surface(
                (frame->target && frame->target->device) ? impl_from_IDCompositionDevice(frame->target->device) : NULL,
                visual)))
        {
            if (TRACE_ON(dcomp) && shared_proxy_probe_due())
            {
                unsigned long long probe = shared_proxy_probe_hash(dxgi_surface);
                TRACE("DCOMP: shared proxy visual %p handle %p to hwnd %p at %ld,%ld tick %u hash %08x dims %ux%u\n", visual,
                        visual->shared_content_handle, frame->target_hwnd, frame->pt.x, frame->pt.y,
                        GetTickCount(), (unsigned)(probe >> 32), (unsigned)(probe >> 16) & 0xffff,
                        (unsigned)probe & 0xffff);
            }
            if (do_composite_dxgi_surface(frame->target, visual, frame->target_hwnd, frame->pt,
                    dxgi_surface, opacity, clip,
                    frame->has_backdrop_clip, &frame->backdrop_clip, frame->backdrop_radius,
                    frame->has_transform, &frame->world_transform, &culled))
            {
                frame->rendered = TRUE;
                dcomp_raise_shared_proxy_host(frame->target_hwnd, visual);
            }
            else if (culled)
                frame->culled = TRUE;
            IDXGISurface_Release(dxgi_surface);
        }
        return;
    }

    if (!(frame->frame_content = frame->content))
        return;

    /* Taking the references enters the Direct3D device: run outside the critical
     * section. The pointers are alive because the frame holds a reference to the
     * visual that owns them and dcomp defers the release of a replaced content. */
    IUnknown_AddRef(frame->frame_content);
    if ((frame->frame_context = frame->device_context))
        ID2D1DeviceContext_AddRef(frame->frame_context);
    if ((frame->frame_interop = frame->interop))
        ID2D1GdiInteropRenderTarget_AddRef(frame->frame_interop);

    /* Surface or swapchain content: frame_get_surface() extracts the underlying
     * ID3D11Texture2D (wined3d texture) of the IDCompositionSurface /
     * IDXGISwapChain / IDXGISurface directly; the blit samples or copies it on
     * the GPU into the target's presentation swapchain, applying the visual
     * opacity and clip, and presents the visual's region of the window. */
    if ((dxgi_surface = frame_get_surface(frame, &skip_present)))
    {
        if (do_composite_dxgi_surface(frame->target, visual, frame->target_hwnd, frame->pt,
                dxgi_surface, opacity, clip,
                frame->has_backdrop_clip, &frame->backdrop_clip, frame->backdrop_radius,
                frame->has_transform, &frame->world_transform, &culled))
            frame->rendered = TRUE;
        else if (culled)
            frame->culled = TRUE;
        IDXGISurface_Release(dxgi_surface);
        if (frame->rendered || frame->culled)
            goto done;
    }
    else if (skip_present)
    {
        frame->culled = TRUE;
        goto done;
    }

    if (frame->visual && frame->visual->wined3d_swapchain && opacity == 1.0f && !clip
            && !frame->has_transform && frame->pt.x >= 0 && frame->pt.y >= 0)
    {
        struct wined3d_swapchain *wined3d_swapchain = frame->visual->wined3d_swapchain;
        RECT *dst_rect_ptr = NULL;

        if (frame->target_hwnd && IsWindow(frame->target_hwnd))
            wined3d_swapchain_set_window(wined3d_swapchain, frame->target_hwnd);
        wined3d_swapchain_get_desc(wined3d_swapchain, &sc_desc);
        if (sc_desc.backbuffer_width && sc_desc.backbuffer_height)
        {
            dst_rect = composite_dst_rect(frame, sc_desc.backbuffer_width, sc_desc.backbuffer_height);
            dst_rect_ptr = &dst_rect;
        }
        TRACE("DCOMP: present path A ws %p hwnd %p dst %ld,%ld-%ldx%ld\n", wined3d_swapchain,
                frame->target_hwnd, dst_rect.left, dst_rect.top,
                dst_rect.right - dst_rect.left, dst_rect.bottom - dst_rect.top);
        wined3d_swapchain_present(wined3d_swapchain, NULL, dst_rect_ptr, frame->target_hwnd, 0, 0);
        frame->rendered = TRUE;
        goto done;
    }
    else if (opacity == 1.0f && !clip && !frame->has_transform
            && frame->pt.x >= 0 && frame->pt.y >= 0
            && SUCCEEDED(IUnknown_QueryInterface(frame->frame_content, &IID_IDXGISwapChain, (void **)&swapchain)))
    {
        struct wined3d_swapchain *wined3d_swapchain = dxgi_get_wined3d_swapchain(swapchain);
        RECT *dst_rect_ptr = NULL;

        if (wined3d_swapchain)
        {
            if (frame->target_hwnd && IsWindow(frame->target_hwnd))
                wined3d_swapchain_set_window(wined3d_swapchain, frame->target_hwnd);
            wined3d_swapchain_get_desc(wined3d_swapchain, &sc_desc);
            if (sc_desc.backbuffer_width && sc_desc.backbuffer_height)
            {
                dst_rect = composite_dst_rect(frame, sc_desc.backbuffer_width, sc_desc.backbuffer_height);
                dst_rect_ptr = &dst_rect;
            }
            TRACE("DCOMP: present path B ws %p hwnd %p dst %ld,%ld-%ldx%ld\n", wined3d_swapchain,
                    frame->target_hwnd, dst_rect.left, dst_rect.top,
                    dst_rect.right - dst_rect.left, dst_rect.bottom - dst_rect.top);
            wined3d_swapchain_present(wined3d_swapchain, NULL, dst_rect_ptr, frame->target_hwnd, 0, 0);
            frame->rendered = TRUE;
        }
        IDXGISwapChain_Release(swapchain);
        if (frame->rendered)
            goto done;
    }

done:
    if (frame->frame_interop)
        ID2D1GdiInteropRenderTarget_Release(frame->frame_interop);
    if (frame->frame_context)
        ID2D1DeviceContext_Release(frame->frame_context);
    IUnknown_Release(frame->frame_content);
    frame->frame_content = NULL;
}

/* Runs with dcomp_cs released: dropping the visual reference can release its
 * content, which enters Direct3D and GDI. The content, context and interop
 * references taken for the render pass are already dropped by the renderer. */
static void composite_frame_cleanup(struct composite_frame *frame)
{
    if (frame->visual)
        IDCompositionVisual_Release((IDCompositionVisual *)&frame->visual->IDCompositionVisualUnknown_iface);
    if (frame->surface)
        IDCompositionSurfaceUnknown_Release(&frame->surface->IDCompositionSurfaceUnknown_iface);
    frame->visual = NULL;
    frame->surface = NULL;
}

static void target_snapshot_cleanup(struct target_snapshot *snap)
{
    if (snap->container)
        IDCompositionVisual_Release((IDCompositionVisual *)&snap->container->IDCompositionVisualUnknown_iface);
    if (snap->host_target)
        IDCompositionTarget_Release(&snap->host_target->IDCompositionTarget_iface);
    if (snap->root)
        IDCompositionVisual_Release((IDCompositionVisual *)&snap->root->IDCompositionVisualUnknown_iface);
    IDCompositionTarget_Release(&snap->target->IDCompositionTarget_iface);
    snap->container = NULL;
    snap->host_target = NULL;
    snap->root = NULL;
    snap->target = NULL;
}

ULONGLONG dcomp_qpc_now(void)
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (ULONGLONG)now.QuadPart;
}

unsigned int dcomp_qpc_elapsed_ms(ULONGLONG since, LARGE_INTEGER freq)
{
    ULONGLONG now;
    if (!since || !freq.QuadPart)
        return ~0u;
    now = dcomp_qpc_now();
    if (now <= since)
        return 0;
    return (unsigned int)(((now - since) * 1000ULL) / (ULONGLONG)freq.QuadPart);
}

/*
 * Vertical-blank gate for the composite tick. D3DKMTWaitForVerticalBlankEvent
 * is the real cadence source: it blocks until the display's next vblank. Under
 * the winex11 backend d3d11 exports it as a stub that returns immediately, so
 * measure the wait: when it did not gate, emulate one refresh interval with a
 * sleep. The adapter and device are opened once per composition device (a
 * kernel handle, no window server round trip).
 */
static void composite_wait_vblank(struct composition_device *device, unsigned int refresh_period)
{
    static pfn_wait_vblank pfn;
    static BOOL probed;
    ULONGLONG start;
    LONGLONG elapsed_us;

    if (!refresh_period)
        return;

    if (!device->vblank_valid)
    {
        D3DKMT_OPENADAPTERFROMHDC open_desc;
        D3DKMT_CREATEDEVICE create_desc;
        HDC screen_dc = GetDC(0);

        device->vblank_valid = TRUE; /* probe once; failure = emulate forever */
        memset(&open_desc, 0, sizeof(open_desc));
        memset(&create_desc, 0, sizeof(create_desc));
        if (screen_dc)
        {
            open_desc.hDc = screen_dc;
            if (!D3DKMTOpenAdapterFromHdc(&open_desc))
            {
                create_desc.hAdapter = open_desc.hAdapter;
                if (!D3DKMTCreateDevice(&create_desc))
                    device->vblank_device = create_desc.hDevice;
            }
            ReleaseDC(0, screen_dc);
        }
    }

    if (!probed) /* d3d11's export, then the win32u syscall it forwards to */
    {
        static const WCHAR d3d11W[] = L"d3d11.dll", win32uW[] = L"win32u.dll";
        HMODULE mod = LoadLibraryW(d3d11W);
        probed = TRUE;
        if (mod)
            pfn = (void *)GetProcAddress(mod, "D3DKMTWaitForVerticalBlankEvent");
        if (!pfn && (mod = GetModuleHandleW(win32uW)))
            pfn = (void *)GetProcAddress(mod, "NtGdiDdDDIWaitForVerticalBlankEvent");
    }

    start = dcomp_qpc_now();
    if (device->vblank_device && pfn)
    {
        D3DKMT_WAITFORVERTICALBLANKEVENT evt;

        evt.hDevice = device->vblank_device;
        pfn(&evt);
    }

    elapsed_us = device->qpc_freq.QuadPart ? (LONGLONG)((dcomp_qpc_now() - start) * 1000000ULL
            / (ULONGLONG)device->qpc_freq.QuadPart) : 0;
    if (elapsed_us < (LONGLONG)refresh_period * 500) /* stub: emulate the vblank interval */
    {
        /* Wait on the per-device wake event for the remaining interval instead of
         * a blind Sleep: teardown/commit wakes the thread immediately, while a
         * coalesced Present wake is consumed and the wait resumes for the rest of
         * the refresh period so the frame cadence stays intact. */
        while (!InterlockedCompareExchange(&device->exit_thread, 0, 0))
        {
            ULONGLONG now = dcomp_qpc_now();
            LONGLONG elapsed = device->qpc_freq.QuadPart ? (LONGLONG)((now - start) * 1000000ULL
                    / (ULONGLONG)device->qpc_freq.QuadPart) : 0;
            LONGLONG period_us = (LONGLONG)refresh_period * 1000;
            unsigned int remaining_ms;

            if (!device->qpc_freq.QuadPart)
                break;
            if (elapsed >= period_us)
                break;
            remaining_ms = (unsigned int)((period_us - elapsed + 999) / 1000);
            if (!remaining_ms)
                break;
            if (device->wake_event)
            {
                DWORD ret = WaitForSingleObject(device->wake_event, remaining_ms);
                if (ret == WAIT_OBJECT_0 && !InterlockedCompareExchange(&device->exit_thread, 0, 0))
                    continue;
                if (ret == WAIT_OBJECT_0)
                    break;
            }
            else
                Sleep(remaining_ms);
        }
    }
}

static BOOL visual_tree_check_swapchain(const struct composition_visual *visual, unsigned int depth,
        BOOL *has_swapchain)
{
    const struct composition_visual *child;
    BOOL updated = FALSE;

    if (!visual || depth > 256)
        return FALSE;

    if (visual->content)
    {
        struct composition_surface *surf = unsafe_impl_from_IDCompositionSurface((IDCompositionSurface *)visual->content);
        IDXGISwapChain *sc = NULL;

        if (surf && surf->source_swapchain)
            sc = surf->source_swapchain;
        else if (!surf && visual->wined3d_swapchain)
            sc = (IDXGISwapChain *)visual->content;

        if (sc)
        {
            UINT present_count = 0;
            unsigned int content_ver = visual->content_version;
            if (surf)
                content_ver += surf->content_version;
            *has_swapchain = TRUE;
            if (SUCCEEDED(IDXGISwapChain_GetLastPresentCount(sc, &present_count)) && present_count)
            {
                content_ver += present_count + 1;
                if (content_ver != visual->composited_version)
                    updated = TRUE;
            }
        }
    }

    LIST_FOR_EACH_ENTRY(child, &visual->child_visuals, const struct composition_visual, entry)
    {
        if (visual_tree_check_swapchain(child, depth + 1, has_swapchain))
            updated = TRUE;
    }
    return updated;
}

static BOOL device_check_swapchains(struct composition_device *device, BOOL *has_swapchain)
{
    struct composition_target *target;
    BOOL updated = FALSE;

    *has_swapchain = FALSE;
    dcomp_lock();
    LIST_FOR_EACH_ENTRY(target, &device->targets, struct composition_target, entry)
    {
        RECT rc;
        if (!target->committed)
            continue;

        if (target->hwnd && IsWindow(target->hwnd))
        {
            BOOL vis = IsWindowVisible(target->hwnd) && !IsIconic(target->hwnd);
            if (vis && !target->last_visible)
            {
                target->needs_redraw = TRUE;
                InterlockedIncrement(&dcomp_tree_version);
                updated = TRUE;
            }
            target->last_visible = vis;
        }
        if (target->hwnd && IsWindow(target->hwnd) && GetClientRect(target->hwnd, &rc)
                && (rc.right != target->last_client_rect.right
                    || rc.bottom != target->last_client_rect.bottom))
        {
            target->last_client_rect = rc;
            target->needs_redraw = TRUE;
            InterlockedIncrement(&dcomp_tree_version);
            updated = TRUE;
        }
        if (target->needs_redraw)
            updated = TRUE;
        if (target->root && visual_tree_check_swapchain(impl_from_IDCompositionVisual(target->root), 0, has_swapchain))
            updated = TRUE;
    }
    dcomp_unlock();
    return updated;
}

BOOL composite_device(struct composition_device *device)
{
    struct composition_target *current_target;
    LONG tree_ver, xform_ver;
    BOOL has_shared = FALSE, has_cross_process_shared = FALSE, any_needs_hwnd = FALSE, has_swapchain = FALSE, sc_updated;
    unsigned int count = 0, i;

    /* Objects released by the application's dcomp calls since the previous tick
     * are safe to drop now: no frame of that tick is in flight any more. */
    dcomp_reclaim_drain();

    sc_updated = device_check_swapchains(device, &has_swapchain);
    device->last_has_swapchain = has_swapchain;

    if (!device->committed && !device->last_has_shared)
    {
        struct composition_target *t;
        BOOL any_shared = FALSE;

        dcomp_lock();
        LIST_FOR_EACH_ENTRY(t, &device->targets, struct composition_target, entry)
        {
            if (t->shared_visual_handle || (t->root && impl_from_IDCompositionVisual(t->root)->shared_visual_handle))
            {
                any_shared = TRUE;
                break;
            }
        }
        dcomp_unlock();
        if (!any_shared)
            return FALSE;
    }

    tree_ver = InterlockedCompareExchange(&dcomp_tree_version, 0, 0);
    xform_ver = InterlockedCompareExchange(&dcomp_transform_version, 0, 0);
    if (!sc_updated && !device->last_has_shared && device->last_tree_version != 0
            && device->last_tree_version == tree_ver
            && device->last_xform_version == xform_ver)
    {
        return FALSE;
    }

    snapshot_device_targets(device, &has_shared);
    if (has_shared)
        has_cross_process_shared = warm_shared_visual_cache(device);
    resolve_target_windows(device, &any_needs_hwnd);
    if (any_needs_hwnd)
    {
        find_target_containers(device);
        validate_target_windows(device);
    }
    collect_device_frames(device, &tree_ver, &xform_ver);

    /* Frames are queued target by target (collect_device_frames walks the
     * snapshots), so a pass opens on the first frame of a target and closes
     * on the last: one clear, N quad draws, one present per target. */
    current_target = NULL;
    for (i = 0; i < device->frame_buf_count; i++)
    {
        struct composite_frame *frame = &device->frame_buf[i];

        if (frame->target != current_target)
        {
            if (current_target)
                composite_target_end(current_target);
            current_target = frame->target;
            composite_target_begin(current_target);
        }
        render_composite_frame(frame);
        if (frame->rendered)
            count++;
    }
    if (current_target)
        composite_target_end(current_target);

    dcomp_lock();
    for (i = 0; i < device->frame_buf_count; i++)
    {
        struct composite_frame *frame = &device->frame_buf[i];
        if (!frame->rendered && !frame->culled)
            continue;
        if (frame->is_fallback)
            frame->target->composited_surface = frame->surface;
        else
        {
            frame->visual->composited_version = frame->version;
            frame->visual->composited_transform_version = frame->transform_version;
            frame->visual->composited_hwnd = frame->target_hwnd;
        }
    }
    dcomp_unlock();

    for (i = 0; i < device->frame_buf_count; i++)
        composite_frame_cleanup(&device->frame_buf[i]);
    device->frame_buf_count = 0;

    for (i = 0; i < device->snap_buf_count; i++)
        target_snapshot_cleanup(&device->snap_buf[i]);
    device->snap_buf_count = 0;
    device->handle_buf_count = 0;

    device->last_tree_version = tree_ver;
    device->last_xform_version = xform_ver;
    device->last_has_shared = has_cross_process_shared || any_needs_hwnd;
    dcomp_reclaim_drain();

    if (count)
    {
        LONG total = InterlockedIncrement(&device->composite_count);
        TRACE("DCOMP: composited %u frames (composite_count %ld).\n", count, total);
        return TRUE;
    }
    return FALSE;
}

struct shared_publish_target
{
    HANDLE handle;
    IDCompositionVisual *root;
    struct composition_target *target;
};

/* Snapshot every shared-visual target, growing beyond the inline eight slots
 * instead of truncating the list. On allocation failure the already-snapshotted
 * targets are still published and the remaining ones are skipped safely. */
static unsigned int publish_shared_targets(struct composition_device *device)
{
    struct shared_publish_target stack[8];
    struct shared_publish_target *items = stack;
    unsigned int count = 0, cap = ARRAY_SIZE(stack), i;
    struct composition_target *st;

    dcomp_lock();
    LIST_FOR_EACH_ENTRY(st, &device->targets, struct composition_target, entry)
    {
        if (!st->shared_visual_handle || !st->root)
            continue;
        if (count == cap)
        {
            unsigned int new_cap = cap * 2;
            struct shared_publish_target *grown;

            if (items == stack)
            {
                grown = malloc(new_cap * sizeof(*grown));
                if (grown)
                    memcpy(grown, items, count * sizeof(*grown));
            }
            else
                grown = realloc(items, new_cap * sizeof(*grown));
            if (!grown)
                break;
            items = grown;
            cap = new_cap;
        }
        items[count].handle = st->shared_visual_handle;
        items[count].root = st->root;
        items[count].target = st;
        IDCompositionTarget_AddRef(&st->IDCompositionTarget_iface);
        IDCompositionVisual_AddRef(st->root);
        count++;
    }
    dcomp_unlock();

    for (i = 0; i < count; i++)
    {
        HANDLE cur_surf = NULL;
        UINT cw = 0, ch = 0;

        visual_publish_shared_content(impl_from_IDCompositionVisual(items[i].root), &cur_surf, &cw, &ch);
        if (cur_surf && cur_surf != items[i].target->last_published_surface)
        {
            items[i].target->last_published_surface = cur_surf;
            shared_visual_target_set_root(items[i].handle, items[i].root);
        }
        IDCompositionVisual_Release(items[i].root);
        IDCompositionTarget_Release(&items[i].target->IDCompositionTarget_iface);
    }
    if (items != stack)
        free(items);
    return count;
}

static DWORD WINAPI composite_thread_proc(void *iface)
{
    struct composition_device *device = impl_from_IDCompositionDevice(iface);
    unsigned int frequency, refresh_period, tick = 0, idle_ticks = 0;
    HDC hdc;

    /* Refresh interval for the emulated-vblank fallback of composite_wait_vblank(). */
    hdc = GetDC(0);
    frequency = hdc ? GetDeviceCaps(hdc, VREFRESH) : 0;
    if (frequency <= 1)
        frequency = 60;
    refresh_period = 1000 / frequency;
    if (refresh_period == 0)
        refresh_period = 16;
    if (hdc)
        ReleaseDC(0, hdc);
    device->refresh_period_ms = refresh_period;

    TRACE("DCOMP: composite_thread_proc started, refresh_period %u ms\n", refresh_period);

    while (!InterlockedCompareExchange(&device->exit_thread, 0, 0))
    {
        unsigned int elapsed = dcomp_qpc_elapsed_ms(device->last_composite_qpc, device->qpc_freq);
        BOOL has_sc = FALSE;
        BOOL sc_updated = device->committed && device_check_swapchains(device, &has_sc);
        device->last_has_swapchain = has_sc;

        /* Always poll shared-visual targets for updated cross-process surfaces
         * (e.g. resized Chromium swapchains published via __wine_dcomp_hwnd_surface). */
        {
            unsigned int n_pub = publish_shared_targets(device);

            if (g_dcomp_captured_top_hwnd && IsWindow(g_dcomp_captured_top_hwnd))
                dcomp_enforce_captured_toolwindow(g_dcomp_captured_top_hwnd);
            else if (n_pub > 0)
                EnumWindows(dcomp_enforce_own_captured_cb, (LPARAM)GetCurrentProcessId());
        }

        if (!device->commit_pending && !device->last_has_shared && !sc_updated)
        {
            DWORD wait_ms;

            if (!has_sc)
                idle_ticks++;
            else
                idle_ticks = 0;

            if (!has_sc && idle_ticks >= 3)
                wait_ms = 250;
            else
                wait_ms = (elapsed < refresh_period && refresh_period - elapsed > 0)
                        ? refresh_period - elapsed : refresh_period;

            if (device->wake_event)
            {
                /* Per-device wake event: commit and Present both signal this
                 * device's event (wine_dcomp_swapchain_presented walks the device
                 * list), so no global auto-reset event is reset by competing
                 * composite threads. */
                WaitForSingleObject(device->wake_event, wait_ms);
            }
            else
                Sleep(wait_ms);
            if (InterlockedCompareExchange(&device->exit_thread, 0, 0))
                break;
            sc_updated = device->committed && device_check_swapchains(device, &has_sc);
            device->last_has_swapchain = has_sc;
            if (device->commit_pending || device->last_has_shared || sc_updated || has_sc)
                idle_ticks = 0;
            else if (idle_ticks >= 3 && !InterlockedCompareExchange(&g_compositor_clock_handle_count, 0, 0))
            {
                publish_shared_targets(device);
                continue;
            }
        }
        else
        {
            idle_ticks = 0;
        }

        /* Present/vblank cadence. Reset the manual-reset compositor clock, do the
         * frame, then broadcast it, so a caller that arrived for this frame is
         * released when the frame lands (a caller arriving between frames returns
         * immediately, at most one frame early). A real compositor raises the
         * commit-completion alongside each presented frame, so pulse it from the
         * same tick: the CoreMessaging lifted-input workers that parked on the
         * commit-completion event then advance on the present cadence instead of
         * only when the app calls into device_Commit / WaitForCommitCompletion. */
        if (device->commit_pending || device->last_has_shared || sc_updated)
        {
            ULONGLONG prev_qpc = device->last_composite_qpc;
            unsigned int cur_elapsed = dcomp_qpc_elapsed_ms(prev_qpc, device->qpc_freq);

            if (cur_elapsed < refresh_period)
                composite_wait_vblank(device, refresh_period - cur_elapsed);
            if (InterlockedCompareExchange(&device->exit_thread, 0, 0))
                break;

            if (TryEnterCriticalSection(&composite_render_cs))
            {
                if (device->last_composite_qpc == prev_qpc
                        || dcomp_qpc_elapsed_ms(device->last_composite_qpc, device->qpc_freq) >= refresh_period)
                {
                    BOOL had_pending;

                    had_pending = InterlockedExchange(&device->commit_pending, FALSE);
                    /* A tick ran: record it regardless of the frame yield. When a
                     * swapchain presents continuously (Chromium GPU process) but
                     * no frame is queued this pass, leaving the clock stale makes
                     * every following iteration skip the vblank wait and spin. */
                    composite_device(device);
                    device->last_composite_qpc = dcomp_qpc_now();
                    idle_ticks = 0;
                    dcomp_signal_compositor_clock();
                }
                LeaveCriticalSection(&composite_render_cs);
            }
            else
            {
                dcomp_signal_compositor_clock();
                /* Render lock held by a synchronous Commit-side composite: wait on
                 * this device's wake event (Commit signals it right after
                 * dcomp_render_unlock) instead of spinning the poll at full speed. */
                if (device->wake_event)
                    WaitForSingleObject(device->wake_event, refresh_period);
                else
                    Sleep(1);
            }
        }
        else
        {
            dcomp_signal_compositor_clock();
        }
        if (InterlockedCompareExchange((LONG *)&device->self_release, 0, 0))
            break;
        /* Throttle the completion-side pulses to ~15Hz (every 4th 60Hz tick, ~64ms).
         * A faster commit-completion pulse drives the composition churn so hard
         * the WebView2 browser tears down early (ShowWindow climbs, LRPC drain is
         * truncated). Every 4th tick keeps the lifted-input workers advancing on the
         * present cadence while leaving the browser enough lifetime to issue further
         * LRPC requests on the composition plane. */
        if (!(++tick % 4))
        {
            LONG k;

            dcomp_lock();
            for (k = 0; k < g_compositor_clock_handle_count; )
            {
                if (!g_compositor_clock_handles[k])
                {
                    memmove(&g_compositor_clock_handles[k], &g_compositor_clock_handles[k + 1],
                            (g_compositor_clock_handle_count - k - 1) * sizeof(g_compositor_clock_handles[0]));
                    g_compositor_clock_handles[--g_compositor_clock_handle_count] = NULL;
                    continue;
                }
                if (!SetEvent(g_compositor_clock_handles[k]) && GetLastError() == ERROR_INVALID_HANDLE)
                {
                    CloseHandle(g_compositor_clock_handles[k]);
                    memmove(&g_compositor_clock_handles[k], &g_compositor_clock_handles[k + 1],
                            (g_compositor_clock_handle_count - k - 1) * sizeof(g_compositor_clock_handles[0]));
                    g_compositor_clock_handles[--g_compositor_clock_handle_count] = NULL;
                    continue;
                }
                k++;
            }
            dcomp_unlock();
            publish_shared_targets(device);
            if (g_commit_completion_event)
                SetEvent(g_commit_completion_event);
            /* gate104 lever (c): hand the UI thread one pump beat per
             * commit-completion pulse.  With the cadence wave the app reaches the
             * window-setup states (ShowWindow 12) and stops issuing LRPC reads:
             * the lifted-input continuation wants a message-loop beat to re-enter
             * the idle receive (request 7 = composition-input adapter).  The XAML
             * host window class in WinUI3 is L"Window"; posting WM_NULL is the
             * minimal real message: it wakes GetMessage and lets rpcrt4's
             * completion queue drain on the app's own pump. */
            {
                static HWND bridge;
                if (!bridge) bridge = FindWindowW( L"Window", NULL );
                if (!bridge) bridge = FindWindowW( L"Windows.UI.Core.CoreWindow", NULL );
                if (bridge) PostMessageW( bridge, WM_NULL, 0, 0 );
            }
        }
    }

    TRACE("DCOMP: composite_thread_proc exiting.\n");
    {
        BOOL self_free;

        /* Atomic exit/ownership states for thread_exited:
         *   0 = running, Release owns cleanup on exit
         *   1 = exited, Release owns cleanup
         *   2 = exited, thread owns cleanup (already freed device)
         *   3 = running, cleanup handed to thread by Release; it owns cleanup on exit
         * The CAS pair decides ownership without taking a lock the stuck thread may
         * hold, so only one side frees the device. */
        {
            LONG state = InterlockedCompareExchange(&device->thread_exited, 1, 0);

            if (state == 0)
                self_free = FALSE; /* published 1 */
            else if (state == 3)
            {
                InterlockedExchange(&device->thread_exited, 2);
                self_free = TRUE;
            }
            else
                self_free = state == 2;
        }

        if (self_free)
        {
            dcomp_lock();
            list_remove(&device->dev_entry);
            dcomp_unlock();
            dcomp_reclaim_drain();
            if (device->thread)
            {
                CloseHandle(device->thread);
                device->thread = NULL;
            }
            if (device->wake_event)
            {
                CloseHandle(device->wake_event);
                device->wake_event = NULL;
            }
            if (device->surface_factory)
            {
                IDCompositionSurfaceFactory *factory = device->surface_factory;
                device->surface_factory = NULL;
                IDCompositionSurfaceFactory_Release(factory);
            }
            if (device->rendering_device)
                IUnknown_Release(device->rendering_device);
            free(device->frame_buf);
            free(device->snap_buf);
            free(device->handle_buf);
            free(device);
        }
    }
    return 0;
}

void ensure_composite_thread(struct composition_device *device)
{
    HANDLE thread = NULL;
    BOOL start, published = FALSE;

    dcomp_lock();
    if (device->thread)
    {
        LONG thread_state = InterlockedCompareExchange(&device->thread_exited, 0, 0);

        if (thread_state == 0 || thread_state == 3) /* running (or handoff pending) */
        {
            dcomp_unlock();
            return;
        }
        if (thread_state == 2) /* thread owns cleanup and frees the device */
        {
            dcomp_unlock();
            return;
        }
        /* State 1: the thread finished its last device access before publishing
         * thread_exited atomically, so the stale handle can be closed without an
         * unbounded join and the flags reset for the fresh thread. */
        thread = device->thread;
        device->thread = NULL;
    }
    if (!device->thread)
    {
        InterlockedExchange(&device->exit_thread, FALSE);
        InterlockedExchange(&device->thread_exited, FALSE);
    }
    dcomp_unlock();

    if (thread)
        CloseHandle(thread);

    dcomp_lock();
    start = !device->thread;
    dcomp_unlock();

    if (start)
    {
        /* Per-device wake_event handles Present/commit wakeups; the old global
         * auto-reset event is no longer lazily created here. */

        /* Starting a thread reaches the PE loader: ntdll logs the thread creation
         * event under the loader lock. A thread that is inside DllMain owns that
         * lock and reaches this code (the DirectComposition device of the
         * composition client is created from a DllMain), so starting the
         * composite thread with the device critical section held is the AB-BA
         * cycle that freezes the process. Start it with the lock released and
         * publish the handle under the lock; a thread that lost the race is asked
         * to exit and closed. */
        thread = CreateThread(NULL, 0, composite_thread_proc,
                &device->IDCompositionDevice_iface, CREATE_SUSPENDED, NULL);

        dcomp_lock();
        if (!device->thread)
        {
            device->thread = thread;
            published = TRUE;
        }
        TRACE("DCOMP: started composite_thread_proc %p\n", device->thread);
        dcomp_unlock();

        /* The thread is created suspended so that the publish above happens
         * before it runs; a starter that lost the race cancels its own thread,
         * which has not executed a single instruction. */
        if (published) ResumeThread( thread );
        else if (thread)
        {
            TerminateThread( thread, 0 );
            CloseHandle( thread );
        }
    }
}

