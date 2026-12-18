/*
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
#ifndef __WINE_DCOMP_PRIVATE_H
#define __WINE_DCOMP_PRIVATE_H

#include "dcomp.h"
#include "dcomp_private_iface.h"
#include "d2d1_3.h"
#include <d3d11.h>
#include "d3d11_1.h"
#include "dxgi1_2.h"
#include <ddk/d3dkmthk.h>
#include "wine/list.h"

struct wined3d_swapchain;
struct composite_frame;
struct target_snapshot;

/* The real Windows IDCompositionDesktopDevice ABI (dcomp.h order:
 * IUnknown, Commit, WaitForCommitCompletion, GetFrameStatistics,
 * CheckDeviceState, CreateTargetForHwnd, CreateSurfaceFromHandle,
 * CreateSurfaceFromHwnd — CreateTargetForHwnd at slot 7).  Served for
 * IID_IDCompositionDesktopDevice so the WinUI3 glue's slot calls land on
 * the right methods (cycle-63: the private slot-ABI vtbl put
 * CreateSurfaceFactory there and the glue terminated). */
struct winui3_desktop_device_face
{
    const void *lpVtbl;
    struct composition_device *device;
};

struct composition_device
{
    IDCompositionDevice IDCompositionDevice_iface;
    IDCompositionDeviceUnknown IDCompositionDeviceUnknown_iface;
    struct winui3_desktop_device_face winui3_face;
    IDCompositionSurfaceUnknown *drawing_surface;
    struct list targets;
    HANDLE thread;
    LONG exit_thread;
    LONG thread_exited;
    BOOL self_release;
    int version;
    LONG ref;
    IUnknown *rendering_device;
    IDCompositionSurfaceFactory *surface_factory;
    struct list dev_entry;
    struct composite_frame *frame_buf;
    unsigned int frame_buf_count;
    unsigned int frame_buf_cap;
    struct target_snapshot *snap_buf;
    unsigned int snap_buf_count;
    unsigned int snap_buf_cap;
    HANDLE *handle_buf;
    unsigned int handle_buf_count;
    unsigned int handle_buf_cap;
    LONG last_tree_version;
    LONG last_xform_version;
    BOOL last_has_shared;
    BOOL last_has_swapchain;
    BOOL committed;
    ULONGLONG last_composite_qpc;
    LARGE_INTEGER qpc_freq;
    unsigned int refresh_period_ms;
    LONG commit_pending;
    LONG composite_count;
    HANDLE wake_event;
    D3DKMT_HANDLE vblank_device;            /* D3DKMT device for the vblank gate, 0 = emulate */
    BOOL vblank_valid;                      /* vblank_device opened, probed once */
};

enum dcomp_object_kind
{
    TRANSFORM_TRANSLATE,
    TRANSFORM_SCALE,
    TRANSFORM_ROTATE,
    TRANSFORM_SKEW,
    TRANSFORM_MATRIX,
    TRANSFORM_GROUP,
    TRANSFORM_TRANSLATE_3D,
    TRANSFORM_SCALE_3D,
    TRANSFORM_ROTATE_3D,
    TRANSFORM_MATRIX_3D,
    TRANSFORM_3D_GROUP,
    OBJECT_EFFECT_GROUP,
    OBJECT_RECTANGLE_CLIP,
};

/* One object implements every DirectComposition transform / effect-group /
 * rectangle-clip interface; the creation kind gates QueryInterface. */
struct dcomp_transform
{
    struct IDCompositionTranslateTransform IDCompositionTranslateTransform_iface;
    struct IDCompositionScaleTransform IDCompositionScaleTransform_iface;
    struct IDCompositionRotateTransform IDCompositionRotateTransform_iface;
    struct IDCompositionSkewTransform IDCompositionSkewTransform_iface;
    struct IDCompositionMatrixTransform IDCompositionMatrixTransform_iface;
    struct IDCompositionTranslateTransform3D IDCompositionTranslateTransform3D_iface;
    struct IDCompositionScaleTransform3D IDCompositionScaleTransform3D_iface;
    struct IDCompositionRotateTransform3D IDCompositionRotateTransform3D_iface;
    struct IDCompositionMatrixTransform3D IDCompositionMatrixTransform3D_iface;
    struct IDCompositionEffectGroup IDCompositionEffectGroup_iface;
    struct IDCompositionRectangleClip IDCompositionRectangleClip_iface;
    LONG ref;
    LONG version;
    struct composition_device *device;
    enum dcomp_object_kind kind;
    FLOAT offset_x, offset_y, offset_z;
    FLOAT scale_x, scale_y, scale_z;
    FLOAT center_x, center_y, center_z;
    FLOAT angle, angle_x, angle_y;
    FLOAT axis_x, axis_y, axis_z;
    FLOAT opacity;
    D2D_MATRIX_3X2_F matrix;
    D3DMATRIX matrix3d;
    FLOAT clip_left, clip_top, clip_right, clip_bottom;
    FLOAT clip_tl_radius_x, clip_tl_radius_y;
    FLOAT clip_tr_radius_x, clip_tr_radius_y;
    FLOAT clip_bl_radius_x, clip_bl_radius_y;
    FLOAT clip_br_radius_x, clip_br_radius_y;
    IDCompositionTransform3D *transform3d;
    IUnknown **group_items;
    UINT group_count;
};

struct dcomp_transform *dcomp_transform_create( struct composition_device *device,
        enum dcomp_object_kind kind );
struct dcomp_transform *dcomp_transform_group_create( struct composition_device *device,
        enum dcomp_object_kind kind, IUnknown *const *items, UINT count );
struct dcomp_transform *unsafe_impl_from_dcomp_transform( IUnknown *iface );
void dcomp_matrix_identity( D3DMATRIX *m );
void dcomp_matrix_multiply( D3DMATRIX *out, const D3DMATRIX *a, const D3DMATRIX *b );
void dcomp_matrix_from_2d( D3DMATRIX *out, const D2D_MATRIX_3X2_F *m2d );
BOOL dcomp_matrix_is_identity( const D3DMATRIX *m );
void dcomp_transform_get_matrix_3d( const struct dcomp_transform *impl, D3DMATRIX *out );
unsigned int dcomp_transform_get_version( const struct dcomp_transform *impl );

struct composition_surface_factory
{
    IDCompositionSurfaceFactory IDCompositionSurfaceFactory_iface;
    IDCompositionDevice *device;
    IUnknown *rendering_device;
    GUID rendering_device_iid;
    LONG ref;
};

struct composition_surface
{
    IDCompositionSurfaceUnknown IDCompositionSurfaceUnknown_iface;
    IDCompositionSurfaceFactory *factory;
    ID3D11Texture2D *draw_surface;
    RECT draw_rect;
    IUnknown *physical_surface;
    GUID physical_surface_iid;
    IDXGISwapChain *source_swapchain;
    UINT width;
    UINT height;
    HWND source_hwnd;
    DXGI_FORMAT pixel_format;
    DXGI_ALPHA_MODE alpha_mode;
    BOOL is_virtual;          /* answers IDCompositionVirtualSurface, BeginDraw takes sub-rects */
    RECT *trim_rects;         /* copy of the last Trim() rectangles, see surface_Trim() */
    UINT trim_count;
    unsigned int content_version;
    ID3D11Device *cached_srv_device;
    ID3D11ShaderResourceView *cached_srv;
    LONG ref;
};

struct composition_target
{
    IDCompositionTarget IDCompositionTarget_iface;
    IDCompositionDevice *device;
    IDCompositionVisual *root;
    BOOL topmost;
    BOOL committed;
    HWND hwnd;
    HANDLE shared_visual_handle;
    HANDLE last_published_surface;
    ULONG_PTR last_published_frame;
    struct list entry;
    struct composition_surface *composited_surface; /* last fallback surface blitted to the window */
    /* Zero-copy GPU presentation: a swapchain created on the content's D3D11
     * device whose back buffer owns the target window's drawable. Content is
     * sampled into it on the GPU (opacity and clip applied by the pixel
     * shader) and wined3d_swapchain_present() copies the drawable region for
     * the visual's accumulated offset to the window. Recreated when the
     * producing device or the content size changes. */
    ID3D11Device *composite_device;         /* device composite_swapchain was created on */
    IDXGISwapChain1 *composite_swapchain;   /* presents to the target window */
    HWND composite_hwnd;                    /* dedicated child HWND to avoid drawable collision */
    ID3D11RenderTargetView *composite_rtv;  /* render target view of the back buffer */
    UINT composite_width;
    UINT composite_height;
    /* Single-pass composite: one device-context state, one back-buffer clear
     * and one present per target per composite tick. The device context state
     * and the immediate context are created once with the composite device
     * and reused by every visual of every frame; the batch fields below are
     * the state of the pass currently open on this target (see
     * composite_target_begin()/composite_target_end() in device.c). */
    ID3D11Device1 *composite_state_device;  /* device the cached context/state belong to */
    ID3D11DeviceContext *composite_context; /* immediate context of composite_state_device */
    ID3D11DeviceContext1 *composite_context1; /* composite_context, queried to context1 */
    ID3DDeviceContextState *composite_state; /* created once, swapped in around the draws */
    ID3D11VertexShader *composite_vs;
    ID3D11PixelShader *composite_ps;
    ID3D11InputLayout *composite_input_layout;
    ID3D11Buffer *composite_vs_cb;
    ID3D11Buffer *composite_ps_cb;
    ID3D11Buffer *composite_vb;
    ID3D11RasterizerState *composite_rs;
    ID3D11BlendState *composite_bs;
    ID3D11SamplerState *composite_sampler;
    RECT last_client_rect;
    BOOL last_visible;
    BOOL needs_redraw;
    HWND composite_root_hwnd;               /* window the batch present blits to */
    RECT composite_batch_rect;              /* union of the visual regions drawn this pass */
    BOOL composite_batch_active;            /* a composite pass for this target is open */
    BOOL composite_batch_cleared;           /* the back buffer was cleared this pass */
    BOOL has_backdrop_clip;                 /* rounded-rect backdrop clip from empty backdrop visual */
    D2D_RECT_F backdrop_clip;
    FLOAT backdrop_radius;
    LONG ref;
};

struct composition_visual
{
    IDCompositionVisualUnknown IDCompositionVisualUnknown_iface;
    ID2D1GdiInteropRenderTarget *interop;
    ID2D1DeviceContext *device_context;
    IUnknown *content;
    GUID content_iid;
    struct wined3d_swapchain *wined3d_swapchain;
    enum DCOMPOSITION_BITMAP_INTERPOLATION_MODE interpolation_mode;
    enum DCOMPOSITION_BORDER_MODE border_mode;
    enum DCOMPOSITION_BACKFACE_VISIBILITY visibility;
    float offset_x;
    float offset_y;
    float opacity;
    SIZE size;
    IDCompositionTransform *transform;
    D2D_MATRIX_3X2_F transform_matrix;
    BOOL has_transform_matrix;
    IDCompositionEffect *effect;
    IDCompositionClip *clip;        /* geometry clip set via SetClipObject; stored, not composited (conformance: accept + refcount) */
    D2D_RECT_F rect_clip;           /* rectangle clip set via SetClip */
    BOOL has_rect_clip;             /* TRUE when rect_clip is set (SetClip with non-NULL rect) */
    struct list child_visuals; /* visuals closer to head are lower in z-order */
    struct list entry;
    struct composition_visual *parent;
    BOOL is_root;
    BOOL is_child;
    BOOL is_shared_proxy;           /* stand-in for a shared visual published by another process */
    HANDLE shared_visual_handle;
    HANDLE shared_content_handle;   /* shared resource handle of the content: published by the
                                     * publisher of this tree, opened by the consumer of a proxy */
    unsigned int shared_dirty_count;/* server-side dirty/generation counter of the shared visual */
    int version;
    unsigned int content_version;   /* bumped whenever the visual content is (re)set: change counter */
    unsigned int transform_version; /* bumped on offset/transform/effect/clip changes (no tree rebuild) */
    unsigned int composited_version;/* content_version as of the last blit to the window */
    unsigned int composited_transform_version; /* transform/effect version as of last blit */
    HWND composited_hwnd;           /* window last composited into */
    ID3D11Device *cached_copy_device;
    ID3D11Texture2D *cached_copy_tex;
    ID3D11ShaderResourceView *cached_copy_srv;
    UINT cached_copy_width;
    UINT cached_copy_height;
    DXGI_FORMAT cached_copy_format;
    HANDLE shm_kmt_handle;
    HANDLE shm_map;
    const UINT *shm_ptr;
    UINT shm_last_seq;
    ID3D11Texture2D *shm_tex;
    UINT shm_tex_w;
    UINT shm_tex_h;
    ID3D11Texture2D *zc_tex;
    DWORD zc_pid;
    HANDLE zc_remote_handle;
    UINT zc_w;
    UINT zc_h;
    UINT zc_alloc_size;
    UINT zc_gen;
    HWND captured_hwnd;
    LONG ref;
};

static inline struct composition_device *impl_from_IDCompositionDevice(IDCompositionDevice *iface)
{
    return CONTAINING_RECORD(iface, struct composition_device, IDCompositionDevice_iface);
}

static inline struct composition_device *impl_from_IDCompositionDeviceUnknown(IDCompositionDeviceUnknown *iface)
{
    return CONTAINING_RECORD(iface, struct composition_device, IDCompositionDeviceUnknown_iface);
}

static inline struct composition_surface *impl_from_IDCompositionSurfaceUnknown(IDCompositionSurfaceUnknown *iface)
{
    return CONTAINING_RECORD(iface, struct composition_surface, IDCompositionSurfaceUnknown_iface);
}

static inline struct composition_surface *impl_from_IDCompositionSurface(IDCompositionSurface *iface)
{
    return CONTAINING_RECORD(iface, struct composition_surface, IDCompositionSurfaceUnknown_iface);
}

static inline struct composition_surface_factory *impl_from_IDCompositionSurfaceFactory(IDCompositionSurfaceFactory *iface)
{
    return CONTAINING_RECORD(iface, struct composition_surface_factory, IDCompositionSurfaceFactory_iface);
}

struct composition_surface *unsafe_impl_from_IDCompositionSurface(IDCompositionSurface *iface);

static inline struct composition_target *impl_from_IDCompositionTarget(IDCompositionTarget *iface)
{
    return CONTAINING_RECORD(iface, struct composition_target, IDCompositionTarget_iface);
}

static inline struct composition_visual *impl_from_IDCompositionVisual(IDCompositionVisual *iface)
{
    return CONTAINING_RECORD(iface, struct composition_visual, IDCompositionVisualUnknown_iface);
}

static inline struct composition_visual *impl_from_IDCompositionVisualUnknown(IDCompositionVisualUnknown *iface)
{
    return CONTAINING_RECORD(iface, struct composition_visual, IDCompositionVisualUnknown_iface);
}

static inline BOOL dcomp_is_equal_guid(const GUID *a, const GUID *b)
{
    const ULONG64 *a64 = (const ULONG64 *)a;
    const ULONG64 *b64 = (const ULONG64 *)b;
    return a == b || ((a64[0] == b64[0]) && (a64[1] == b64[1]));
}

void dcomp_lock(void);
void dcomp_unlock(void);
void dcomp_render_lock(void);
void dcomp_render_unlock(void);
BOOL dcomp_render_trylock(void);
void dcomp_reclaim_push(IUnknown *object);
void dcomp_reclaim_drain(void);
BOOL dcomp_compare_handles(HANDLE h1, HANDLE h2);
void dcomp_signal_compositor_clock(void);
ULONGLONG dcomp_qpc_now(void);
unsigned int dcomp_qpc_elapsed_ms(ULONGLONG since, LARGE_INTEGER freq);
BOOL composite_device(struct composition_device *device);
HWND find_root_top_level_window(void);
HRESULT get_default_rendering_device(IUnknown **out_device);
HRESULT device_get_or_create_rendering_device(struct composition_device *device, IUnknown **out_rendering_device);
HRESULT dcomp_create_surface_from_handle(struct composition_device *device, HANDLE handle, IUnknown **surface);
HRESULT dcomp_desktop_device_create_shared_resource(IDCompositionDeviceUnknown *iface, REFIID riid, void **obj);
HRESULT dcomp_desktop_device_open_shared_resource_handle(IDCompositionDeviceUnknown *iface, IUnknown *unknown, HANDLE *handle);
void shared_visual_cache_set(HANDLE handle, IDCompositionVisual *root);
IDCompositionVisual *shared_visual_query_root(HANDLE shared_visual_handle);
struct composition_visual *shared_visual_cached_root(HANDLE shared_visual_handle);
struct composition_visual *find_root_visual_container(struct composition_target *target,
        struct composition_target **out_host_target);
struct composition_visual *resolve_shared_visual_root(HANDLE shared_handle);
BOOL visual_tree_has_content(struct composition_visual *visual);
BOOL shared_visual_has_in_process_target(HANDLE shared_handle, const struct composition_visual *child_root);
BOOL target_delegates_to_in_process_target(const struct composition_target *target, const struct composition_visual *root);
BOOL CALLBACK dcomp_enforce_own_captured_cb(HWND hwnd, LPARAM lparam);
void dcomp_enforce_captured_toolwindow(HWND top);
void dcomp_hide_captured_hwnd(HWND hwnd);
HRESULT WINAPI DCompositionCreateSharedVisualHandle(HANDLE *handle);
HRESULT create_surface(struct composition_surface_factory *factory, UINT width, UINT height,
        DXGI_FORMAT pixel_format, DXGI_ALPHA_MODE alpha_mode, IDCompositionSurface **dcomp_surface);
HRESULT create_virtual_surface(struct composition_surface_factory *factory, UINT width, UINT height,
        DXGI_FORMAT pixel_format, DXGI_ALPHA_MODE alpha_mode, IDCompositionVirtualSurface **surface);
HRESULT create_surface_factory(struct composition_device *device, IUnknown *rendering_device, IDCompositionSurfaceFactory **factory);
HRESULT create_target(struct composition_device *device, HWND hwnd, BOOL topmost, IDCompositionTarget **target);
HRESULT create_target_from_shared_visual_handle(struct composition_device *device, HANDLE shared_visual_handle, void **new_target);
HRESULT create_visual(int version, REFIID iid, void **visual);
HRESULT create_visual_from_shared_visual_handle(HANDLE shared_visual_handle, void **new_visual);
void visual_publish_shared_content(struct composition_visual *visual, HANDLE *handle, UINT *width, UINT *height);
void dcomp_unregister_shared_visual_publisher(struct composition_visual *visual);
void shared_visual_target_set_root(HANDLE shared_visual_handle, IDCompositionVisual *visual);
IDXGISurface *shared_proxy_open_surface(struct composition_device *comp_dev, struct composition_visual *visual);
HRESULT create_surface_from_dxgi_surface(struct composition_device *device, IDXGISurface *dxgi_surface, IUnknown **out_surface);
void ensure_composite_thread(struct composition_device *device);
BOOL dcomp_has_active_composite_thread(void);
BOOL apps_use_light_theme(void);
BOOL do_composite_dxgi_surface(struct composition_target *target,
        struct composition_visual *visual,
        HWND target_hwnd, POINT pt,
        IDXGISurface *dxgi_surface,
        float opacity, const D2D_RECT_F *clip_rect,
        BOOL has_backdrop_clip, const D2D_RECT_F *backdrop_clip,
        float backdrop_radius,
        BOOL has_transform, const D3DMATRIX *world_transform,
        BOOL *out_culled);
void visual_tree_mark_dirty(struct composition_visual *visual);
void visual_get_local_transform_3d(const struct composition_visual *visual, D3DMATRIX *out);
void visual_get_transform_3d(const struct composition_visual *visual, UINT width, UINT height,
        const D3DMATRIX *world_transform, float vp_x, float vp_y, float vp_w, float vp_h, D3DMATRIX *out);
unsigned int visual_get_transform_version(const struct composition_visual *visual);
struct wined3d_swapchain *dxgi_get_wined3d_swapchain(struct IDXGISwapChain *swapchain);
HRESULT WINAPI dxgi_bind_external_memory(IUnknown *obj, HANDLE nt_handle, UINT64 alloc_size);
BOOL WINAPI dxgi_external_memory_failed(IUnknown *obj);
HRESULT WINAPI dxgi_swapchain_get_presented_surface(IDXGISwapChain *swapchain, IDXGISurface **surface);
#define COMPOSITOR_CLOCK_MAX_HANDLES 16
extern HANDLE g_commit_completion_event;
extern HANDLE g_swapchain_present_event;
extern HANDLE g_compositor_clock_handles[COMPOSITOR_CLOCK_MAX_HANDLES];
extern volatile LONG g_compositor_clock_handle_count;
extern HWND g_dcomp_captured_top_hwnd;
extern struct composition_surface *g_last_rendered_surface;
extern struct list dcomp_devices;
extern volatile LONG dcomp_tree_version;
extern volatile LONG dcomp_transform_version;
extern LONG g_batch_id_counter;


#endif /* __WINE_DCOMP_PRIVATE_H */

/* Diagnostic surface probe (composite.c): time-gated FNV-1a hash of a
 * DXGI surface for the blank-vs-content classification traces. */
BOOL shared_proxy_probe_due(void);
unsigned long long shared_proxy_probe_hash(IDXGISurface *dxgi_surface);
