/*
 * Copyright 2010 Vincent Povirk for CodeWeavers
 * Copyright 2016 Dmitry Timoshkov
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
#include <math.h>
#include <string.h>

#if defined(__SSE2__)
# include <emmintrin.h>
#endif

#define COBJMACROS

#include "windef.h"
#include "winbase.h"
#include "objbase.h"

#include "wincodecs_private.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(wincodecs);

#define WIC_INTERPOLATION_HIGH_QUALITY_CUBIC 4

/* Precomputed per-column Fant horizontal bounds. */
struct fant_column_bounds
{
    INT first, last;
    float w_first, w_last, w_total;
};

/* Test-visible counters: recomputed bounds entries vs cache hits. */
ULONGLONG windowscodecs_test_fant_bounds_computed;
ULONGLONG windowscodecs_test_fant_bounds_reused;

typedef struct BitmapScaler {
    IWICBitmapScaler IWICBitmapScaler_iface;
    LONG ref;
    IMILBitmapScaler IMILBitmapScaler_iface;
    IWICBitmapSource *source;
    UINT width, height;
    UINT src_width, src_height;
    WICBitmapInterpolationMode mode;
    UINT bpp;
    void (*fn_get_required_source_rect)(struct BitmapScaler*,UINT,UINT,WICRect*);
    void (*fn_copy_scanline)(struct BitmapScaler*,UINT,UINT,UINT,BYTE**,UINT,UINT,BYTE*);
    struct fant_column_bounds *x_bounds;
    UINT x_bounds_dst_x;
    UINT x_bounds_count;
    CRITICAL_SECTION lock; /* must be held when initialized */
} BitmapScaler;

static inline BitmapScaler *impl_from_IWICBitmapScaler(IWICBitmapScaler *iface)
{
    return CONTAINING_RECORD(iface, BitmapScaler, IWICBitmapScaler_iface);
}

static inline BitmapScaler *impl_from_IMILBitmapScaler(IMILBitmapScaler *iface)
{
    return CONTAINING_RECORD(iface, BitmapScaler, IMILBitmapScaler_iface);
}

static HRESULT WINAPI BitmapScaler_QueryInterface(IWICBitmapScaler *iface, REFIID iid,
    void **ppv)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    TRACE("(%p,%s,%p)\n", iface, debugstr_guid(iid), ppv);

    if (!ppv) return E_INVALIDARG;

    if (IsEqualIID(&IID_IUnknown, iid) ||
        IsEqualIID(&IID_IWICBitmapSource, iid) ||
        IsEqualIID(&IID_IWICBitmapScaler, iid))
    {
        *ppv = &This->IWICBitmapScaler_iface;
    }
    else if (IsEqualIID(&IID_IMILBitmapScaler, iid))
    {
        *ppv = &This->IMILBitmapScaler_iface;
    }
    else
    {
        FIXME("unknown interface %s\n", debugstr_guid(iid));
        *ppv = NULL;
        return E_NOINTERFACE;
    }

    IUnknown_AddRef((IUnknown*)*ppv);
    return S_OK;
}

static ULONG WINAPI BitmapScaler_AddRef(IWICBitmapScaler *iface)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    ULONG ref = InterlockedIncrement(&This->ref);

    TRACE("(%p) refcount=%lu\n", iface, ref);

    return ref;
}

static ULONG WINAPI BitmapScaler_Release(IWICBitmapScaler *iface)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    ULONG ref = InterlockedDecrement(&This->ref);

    TRACE("(%p) refcount=%lu\n", iface, ref);

    if (ref == 0)
    {
        This->lock.DebugInfo->Spare[0] = 0;
        DeleteCriticalSection(&This->lock);
        if (This->source) IWICBitmapSource_Release(This->source);
        free(This->x_bounds);
        free(This);
    }

    return ref;
}

static HRESULT WINAPI BitmapScaler_GetSize(IWICBitmapScaler *iface,
    UINT *puiWidth, UINT *puiHeight)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    TRACE("(%p,%p,%p)\n", iface, puiWidth, puiHeight);

    if (!This->source)
        return WINCODEC_ERR_NOTINITIALIZED;

    if (!puiWidth || !puiHeight)
        return E_INVALIDARG;

    *puiWidth = This->width;
    *puiHeight = This->height;

    return S_OK;
}

static HRESULT WINAPI BitmapScaler_GetPixelFormat(IWICBitmapScaler *iface,
    WICPixelFormatGUID *pPixelFormat)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    TRACE("(%p,%p)\n", iface, pPixelFormat);

    if (!pPixelFormat)
        return E_INVALIDARG;

    if (!This->source)
    {
        memcpy(pPixelFormat, &GUID_WICPixelFormatDontCare, sizeof(*pPixelFormat));
        return S_OK;
    }

    return IWICBitmapSource_GetPixelFormat(This->source, pPixelFormat);
}

static HRESULT WINAPI BitmapScaler_GetResolution(IWICBitmapScaler *iface,
    double *pDpiX, double *pDpiY)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    TRACE("(%p,%p,%p)\n", iface, pDpiX, pDpiY);

    if (!This->source)
        return WINCODEC_ERR_NOTINITIALIZED;

    if (!pDpiX || !pDpiY)
        return E_INVALIDARG;

    return IWICBitmapSource_GetResolution(This->source, pDpiX, pDpiY);
}

static HRESULT WINAPI BitmapScaler_CopyPalette(IWICBitmapScaler *iface,
    IWICPalette *pIPalette)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    TRACE("(%p,%p)\n", iface, pIPalette);

    if (!pIPalette)
        return E_INVALIDARG;

    if (!This->source)
        return WINCODEC_ERR_PALETTEUNAVAILABLE;

    return IWICBitmapSource_CopyPalette(This->source, pIPalette);
}

static void NearestNeighbor_GetRequiredSourceRect(BitmapScaler *This,
    UINT x, UINT y, WICRect *src_rect)
{
    src_rect->X = x * This->src_width / This->width;
    src_rect->Y = y * This->src_height / This->height;
    src_rect->Width = src_rect->Height = 1;
}

static void NearestNeighbor_CopyScanline(BitmapScaler *This,
    UINT dst_x, UINT dst_y, UINT dst_width,
    BYTE **src_data, UINT src_data_x, UINT src_data_y, BYTE *pbBuffer)
{
    UINT i;
    UINT bytesperpixel = This->bpp/8;
    UINT src_x, src_y;

    src_y = dst_y * This->src_height / This->height - src_data_y;

    for (i=0; i<dst_width; i++)
    {
        src_x = (dst_x + i) * This->src_width / This->width - src_data_x;
        memcpy(pbBuffer + bytesperpixel * i, src_data[src_y] + bytesperpixel * src_x, bytesperpixel);
    }
}

static inline BYTE clamp_byte(float val)
{
    if (val <= 0.0f) return 0;
    if (val >= 255.0f) return 255;
    return (BYTE)(val + 0.5f);
}

static inline void linear_coords(UINT dst_pos, UINT src_len, UINT dst_len,
    INT *p0, INT *p1, float *frac)
{
    double pos = ((double)dst_pos + 0.5) * (double)src_len / (double)dst_len - 0.5;
    int i0 = (int)floor(pos);
    int i1 = i0 + 1;
    int max_idx = src_len > 0 ? (int)src_len - 1 : 0;

    *frac = (float)(pos - (double)i0);
    if (i0 < 0) i0 = 0;
    else if (i0 > max_idx) i0 = max_idx;
    if (i1 < 0) i1 = 0;
    else if (i1 > max_idx) i1 = max_idx;

    *p0 = i0;
    *p1 = i1;
}

static void Linear_GetRequiredSourceRect(BitmapScaler *This,
    UINT x, UINT y, WICRect *src_rect)
{
    INT x0, x1, y0, y1;
    float fx, fy;

    linear_coords(x, This->src_width, This->width, &x0, &x1, &fx);
    linear_coords(y, This->src_height, This->height, &y0, &y1, &fy);

    src_rect->X = x0;
    src_rect->Y = y0;
    src_rect->Width = x1 - x0 + 1;
    src_rect->Height = y1 - y0 + 1;
}

static void Linear_CopyScanline(BitmapScaler *This,
    UINT dst_x, UINT dst_y, UINT dst_width,
    BYTE **src_data, UINT src_data_x, UINT src_data_y, BYTE *pbBuffer)
{
    UINT bpp_bytes = This->bpp / 8;
    INT y0, y1;
    float fy, wy0, wy1;
    const BYTE *row0, *row1;
    UINT i, c;

    linear_coords(dst_y, This->src_height, This->height, &y0, &y1, &fy);
    wy0 = 1.0f - fy;
    wy1 = fy;
    row0 = src_data[y0 - (INT)src_data_y];
    row1 = src_data[y1 - (INT)src_data_y];

    for (i = 0; i < dst_width; i++)
    {
        INT x0, x1;
        float fx, wx0, wx1;
        const BYTE *p00, *p01, *p10, *p11;
        BYTE *dst = pbBuffer + i * bpp_bytes;

        linear_coords(dst_x + i, This->src_width, This->width, &x0, &x1, &fx);
        wx0 = 1.0f - fx;
        wx1 = fx;

        p00 = row0 + (UINT)(x0 - (INT)src_data_x) * bpp_bytes;
        p01 = row0 + (UINT)(x1 - (INT)src_data_x) * bpp_bytes;
        p10 = row1 + (UINT)(x0 - (INT)src_data_x) * bpp_bytes;
        p11 = row1 + (UINT)(x1 - (INT)src_data_x) * bpp_bytes;

        for (c = 0; c < bpp_bytes; c++)
        {
            float top = p00[c] * wx0 + p01[c] * wx1;
            float bot = p10[c] * wx0 + p11[c] * wx1;
            dst[c] = clamp_byte(top * wy0 + bot * wy1);
        }
    }
}

static inline void cubic_coords(UINT dst_pos, UINT src_len, UINT dst_len,
    INT idx[4], float w[4])
{
    double pos = ((double)dst_pos + 0.5) * (double)src_len / (double)dst_len - 0.5;
    int i0 = (int)floor(pos);
    float f = (float)(pos - (double)i0);
    float f2 = f * f;
    float f3 = f2 * f;
    int max_idx = src_len > 0 ? (int)src_len - 1 : 0;
    int k;

    /* Catmull-Rom / Keys cubic kernel (a = -0.5) */
    w[0] = -0.5f * f3 + f2 - 0.5f * f;
    w[1] =  1.5f * f3 - 2.5f * f2 + 1.0f;
    w[2] = -1.5f * f3 + 2.0f * f2 + 0.5f * f;
    w[3] =  0.5f * f3 - 0.5f * f2;

    for (k = 0; k < 4; k++)
    {
        int s = i0 + k - 1;
        if (s < 0) s = 0;
        else if (s > max_idx) s = max_idx;
        idx[k] = s;
    }
}

static void Cubic_GetRequiredSourceRect(BitmapScaler *This,
    UINT x, UINT y, WICRect *src_rect)
{
    INT x_idx[4], y_idx[4];
    float wx[4], wy[4];

    cubic_coords(x, This->src_width, This->width, x_idx, wx);
    cubic_coords(y, This->src_height, This->height, y_idx, wy);

    src_rect->X = x_idx[0];
    src_rect->Y = y_idx[0];
    src_rect->Width = x_idx[3] - x_idx[0] + 1;
    src_rect->Height = y_idx[3] - y_idx[0] + 1;
}

static void Cubic_CopyScanline(BitmapScaler *This,
    UINT dst_x, UINT dst_y, UINT dst_width,
    BYTE **src_data, UINT src_data_x, UINT src_data_y, BYTE *pbBuffer)
{
    UINT bpp_bytes = This->bpp / 8;
    INT y_idx[4];
    float wy[4];
    const BYTE *rows[4];
    UINT i, c;
    int ky;

    cubic_coords(dst_y, This->src_height, This->height, y_idx, wy);
    for (ky = 0; ky < 4; ky++)
        rows[ky] = src_data[y_idx[ky] - (INT)src_data_y];

    for (i = 0; i < dst_width; i++)
    {
        INT x_idx[4];
        float wx[4];
        UINT x_off[4];
        BYTE *dst = pbBuffer + i * bpp_bytes;
        int kx;

        cubic_coords(dst_x + i, This->src_width, This->width, x_idx, wx);
        for (kx = 0; kx < 4; kx++)
            x_off[kx] = (UINT)(x_idx[kx] - (INT)src_data_x) * bpp_bytes;

        for (c = 0; c < bpp_bytes; c++)
        {
            float val = 0.0f;
            for (ky = 0; ky < 4; ky++)
            {
                const BYTE *row = rows[ky];
                float row_val =
                    row[x_off[0] + c] * wx[0] +
                    row[x_off[1] + c] * wx[1] +
                    row[x_off[2] + c] * wx[2] +
                    row[x_off[3] + c] * wx[3];
                val += row_val * wy[ky];
            }
            dst[c] = clamp_byte(val);
        }
    }
}

static inline void fant_axis_bounds(UINT dst_pos, UINT src_len, UINT dst_len,
    INT *first, INT *last, float *w_first, float *w_last, float *w_total)
{
    int max_idx = src_len > 0 ? (int)src_len - 1 : 0;

    if (src_len < dst_len)
    {
        float frac;
        linear_coords(dst_pos, src_len, dst_len, first, last, &frac);
        if (*first == *last)
        {
            *w_first = 1.0f;
            *w_last = 0.0f;
        }
        else
        {
            *w_first = 1.0f - frac;
            *w_last = frac;
        }
        *w_total = 1.0f;
    }
    else
    {
        double left = (double)dst_pos * (double)src_len / (double)dst_len;
        double right = (double)(dst_pos + 1) * (double)src_len / (double)dst_len;
        int f = (int)floor(left);
        int l = (int)ceil(right) - 1;

        if (f < 0) f = 0;
        else if (f > max_idx) f = max_idx;
        if (l < f) l = f;
        else if (l > max_idx) l = max_idx;

        *first = f;
        *last = l;

        if (f == l)
        {
            *w_first = 1.0f;
            *w_last = 0.0f;
            *w_total = 1.0f;
        }
        else
        {
            double wf = (double)(f + 1) - left;
            double wl = right - (double)l;
            float total;

            if (wf < 0.0) wf = 0.0;
            else if (wf > 1.0) wf = 1.0;
            if (wl < 0.0) wl = 0.0;
            else if (wl > 1.0) wl = 1.0;

            total = (float)(wf + wl + (double)(l - f - 1));
            *w_first = (float)wf;
            *w_last = (float)wl;
            *w_total = total > 0.0f ? total : 1.0f;
        }
    }
}

static void Fant_GetRequiredSourceRect(BitmapScaler *This,
    UINT x, UINT y, WICRect *src_rect)
{
    INT x0, x1, y0, y1;
    float wxf, wxl, wxt, wyf, wyl, wyt;

    fant_axis_bounds(x, This->src_width, This->width, &x0, &x1, &wxf, &wxl, &wxt);
    fant_axis_bounds(y, This->src_height, This->height, &y0, &y1, &wyf, &wyl, &wyt);

    src_rect->X = x0;
    src_rect->Y = y0;
    src_rect->Width = x1 - x0 + 1;
    src_rect->Height = y1 - y0 + 1;
}

static const struct fant_column_bounds *fant_get_x_bounds(BitmapScaler *This,
    UINT dst_x, UINT dst_width)
{
    struct fant_column_bounds *bounds;
    UINT i;

    if (!dst_width)
        return NULL;

    if (This->x_bounds && This->x_bounds_dst_x == dst_x && This->x_bounds_count >= dst_width)
    {
        windowscodecs_test_fant_bounds_reused += dst_width;
        return This->x_bounds;
    }

    bounds = malloc(dst_width * sizeof(*bounds));
    if (!bounds)
        return NULL;

    for (i = 0; i < dst_width; i++)
        fant_axis_bounds(dst_x + i, This->src_width, This->width,
            &bounds[i].first, &bounds[i].last,
            &bounds[i].w_first, &bounds[i].w_last, &bounds[i].w_total);
    windowscodecs_test_fant_bounds_computed += dst_width;

    free(This->x_bounds);
    This->x_bounds = bounds;
    This->x_bounds_dst_x = dst_x;
    This->x_bounds_count = dst_width;
    return bounds;
}

static inline void fant_accumulate_row_4ch(float r[4], const BYTE *p, int count)
{
#if defined(__SSE2__)
    const __m128i zero = _mm_setzero_si128();
    __m128 acc = _mm_set_ps(r[3], r[2], r[1], r[0]);

    while (count-- > 0)
    {
        unsigned int pixel;
        __m128i v;

        memcpy(&pixel, p, sizeof(pixel));
        v = _mm_cvtsi32_si128(pixel);
        v = _mm_unpacklo_epi8(v, zero);
        v = _mm_unpacklo_epi16(v, zero);
        acc = _mm_add_ps(acc, _mm_cvtepi32_ps(v));
        p += 4;
    }
    _mm_storeu_ps(r, acc);
#else
    while (count-- > 0)
    {
        r[0] += p[0];
        r[1] += p[1];
        r[2] += p[2];
        r[3] += p[3];
        p += 4;
    }
#endif
}

static void Fant_CopyScanline(BitmapScaler *This,
    UINT dst_x, UINT dst_y, UINT dst_width,
    BYTE **src_data, UINT src_data_x, UINT src_data_y, BYTE *pbBuffer)
{
    UINT bpp_bytes = This->bpp / 8;
    const struct fant_column_bounds *bounds = fant_get_x_bounds(This, dst_x, dst_width);
    INT y0, y1, sy;
    float wy_first, wy_last, wy_total;
    UINT i, c;

    fant_axis_bounds(dst_y, This->src_height, This->height, &y0, &y1, &wy_first, &wy_last, &wy_total);

    for (i = 0; i < dst_width; i++)
    {
        struct fant_column_bounds local_bounds;
        const struct fant_column_bounds *b;
        INT x0, x1;
        float wx_first, wx_last, wx_total, inv_total;
        float acc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        BYTE *dst = pbBuffer + i * bpp_bytes;
        UINT first_offset, last_offset;

        if (bounds)
            b = &bounds[i];
        else
        {
            fant_axis_bounds(dst_x + i, This->src_width, This->width,
                &local_bounds.first, &local_bounds.last,
                &local_bounds.w_first, &local_bounds.w_last, &local_bounds.w_total);
            b = &local_bounds;
        }
        x0 = b->first;
        x1 = b->last;
        wx_first = b->w_first;
        wx_last = b->w_last;
        wx_total = b->w_total;
        inv_total = 1.0f / (wx_total * wy_total);
        first_offset = (UINT)(x0 - (INT)src_data_x) * bpp_bytes;
        last_offset = (UINT)(x1 - (INT)src_data_x) * bpp_bytes;

        if (bpp_bytes == 4)
        {
            float acc0 = 0.0f, acc1 = 0.0f, acc2 = 0.0f, acc3 = 0.0f;

            for (sy = y0; sy <= y1; sy++)
            {
                const BYTE *row = src_data[sy - (INT)src_data_y];
                const BYTE *p_first = row + first_offset;
                float wy;

                if (sy == y0)
                    wy = wy_first;
                else if (sy == y1)
                    wy = wy_last;
                else
                    wy = 1.0f;

                if (x0 == x1)
                {
                    acc0 += (p_first[0] * wx_first) * wy;
                    acc1 += (p_first[1] * wx_first) * wy;
                    acc2 += (p_first[2] * wx_first) * wy;
                    acc3 += (p_first[3] * wx_first) * wy;
                }
                else
                {
                    const BYTE *p_last = row + last_offset;
                    const BYTE *p = p_first + 4;
                    int count = x1 - x0 - 1;
                    float r[4] =
                    {
                        p_first[0] * wx_first + p_last[0] * wx_last,
                        p_first[1] * wx_first + p_last[1] * wx_last,
                        p_first[2] * wx_first + p_last[2] * wx_last,
                        p_first[3] * wx_first + p_last[3] * wx_last,
                    };

                    fant_accumulate_row_4ch(r, p, count);
                    acc0 += r[0] * wy;
                    acc1 += r[1] * wy;
                    acc2 += r[2] * wy;
                    acc3 += r[3] * wy;
                }
            }

            dst[0] = clamp_byte(acc0 * inv_total);
            dst[1] = clamp_byte(acc1 * inv_total);
            dst[2] = clamp_byte(acc2 * inv_total);
            dst[3] = clamp_byte(acc3 * inv_total);
            continue;
        }

        for (sy = y0; sy <= y1; sy++)
        {
            const BYTE *row = src_data[sy - (INT)src_data_y];
            const BYTE *p_first = row + first_offset;
            float wy;
            float row_acc[4];

            if (sy == y0)
                wy = wy_first;
            else if (sy == y1)
                wy = wy_last;
            else
                wy = 1.0f;

            if (x0 == x1)
            {
                for (c = 0; c < bpp_bytes; c++)
                    row_acc[c] = p_first[c] * wx_first;
            }
            else
            {
                const BYTE *p_last = row + last_offset;
                const BYTE *p = p_first + bpp_bytes;
                int count = x1 - x0 - 1;

                for (c = 0; c < bpp_bytes; c++)
                    row_acc[c] = p_first[c] * wx_first + p_last[c] * wx_last;
                while (count-- > 0)
                {
                    for (c = 0; c < bpp_bytes; c++)
                        row_acc[c] += p[c];
                    p += bpp_bytes;
                }
            }

            for (c = 0; c < bpp_bytes; c++)
                acc[c] += row_acc[c] * wy;
        }

        for (c = 0; c < bpp_bytes; c++)
            dst[c] = clamp_byte(acc[c] * inv_total);
    }
}

void WINAPI WINE_windowscodecs_test_scaler_stats(ULONGLONG *computed, ULONGLONG *reused)
{
    if (computed) *computed = windowscodecs_test_fant_bounds_computed;
    if (reused) *reused = windowscodecs_test_fant_bounds_reused;
}

static BOOL is_native_8bit_format(const GUID *fmt)
{
    return IsEqualGUID(fmt, &GUID_WICPixelFormat32bppBGRA) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat32bppPBGRA) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat32bppBGR) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat32bppRGBA) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat32bppPRGBA) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat32bppRGB) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat32bppCMYK) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat24bppBGR) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat24bppRGB) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat8bppGray) ||
           IsEqualGUID(fmt, &GUID_WICPixelFormat8bppAlpha);
}

static HRESULT scaler_set_interpolated_source(BitmapScaler *This,
    IWICBitmapSource *pISource, const GUID *src_pixelformat)
{
    HRESULT hr;

    if (is_native_8bit_format(src_pixelformat))
    {
        IWICBitmapSource_AddRef(pISource);
        This->source = pISource;
        return S_OK;
    }

    hr = WICConvertBitmapSource(&GUID_WICPixelFormat32bppBGRA, pISource, &This->source);
    if (SUCCEEDED(hr))
        This->bpp = 32;
    return hr;
}

static HRESULT WINAPI BitmapScaler_CopyPixels(IWICBitmapScaler *iface,
    const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    HRESULT hr;
    WICRect dest_rect;
    WICRect src_rect_ul, src_rect_br, src_rect;
    BYTE **src_rows;
    BYTE *src_bits;
    ULONG bytesperrow;
    ULONG src_bytesperrow;
    ULONG buffer_size;
    UINT y;

    TRACE("(%p,%s,%u,%u,%p)\n", iface, debug_wic_rect(prc), cbStride, cbBufferSize, pbBuffer);

    EnterCriticalSection(&This->lock);

    if (!This->source)
    {
        hr = WINCODEC_ERR_NOTINITIALIZED;
        goto end;
    }

    if (prc)
        dest_rect = *prc;
    else
    {
        dest_rect.X = dest_rect.Y = 0;
        dest_rect.Width = This->width;
        dest_rect.Height = This->height;
    }

    if (dest_rect.X < 0 || dest_rect.Y < 0 ||
        dest_rect.X+dest_rect.Width > This->width|| dest_rect.Y+dest_rect.Height > This->height)
    {
        hr = E_INVALIDARG;
        goto end;
    }

    bytesperrow = ((This->bpp * dest_rect.Width)+7)/8;

    if (cbStride < bytesperrow)
    {
        hr = E_INVALIDARG;
        goto end;
    }

    if (cbStride * (dest_rect.Height - 1) + bytesperrow > cbBufferSize)
    {
        hr = E_INVALIDARG;
        goto end;
    }

    /* MSDN recommends calling CopyPixels once for each scanline from top to
     * bottom, and claims codecs optimize for this. Ideally, when called in this
     * way, we should avoid requesting a scanline from the source more than
     * once, by saving the data that will be useful for the next scanline after
     * the call returns. The GetRequiredSourceRect/CopyScanline functions are
     * designed to make it possible to do this in a generic way, but for now we
     * just grab all the data we need in each call. */

    This->fn_get_required_source_rect(This, dest_rect.X, dest_rect.Y, &src_rect_ul);
    This->fn_get_required_source_rect(This, dest_rect.X+dest_rect.Width-1,
        dest_rect.Y+dest_rect.Height-1, &src_rect_br);

    src_rect.X = src_rect_ul.X;
    src_rect.Y = src_rect_ul.Y;
    src_rect.Width = src_rect_br.Width + src_rect_br.X - src_rect_ul.X;
    src_rect.Height = src_rect_br.Height + src_rect_br.Y - src_rect_ul.Y;

    src_bytesperrow = (src_rect.Width * This->bpp + 7)/8;
    buffer_size = src_bytesperrow * src_rect.Height;

    src_rows = malloc(sizeof(BYTE*) * src_rect.Height);
    src_bits = malloc(buffer_size);

    if (!src_rows || !src_bits)
    {
        free(src_rows);
        free(src_bits);
        hr = E_OUTOFMEMORY;
        goto end;
    }

    for (y=0; y<src_rect.Height; y++)
        src_rows[y] = src_bits + y * src_bytesperrow;

    hr = IWICBitmapSource_CopyPixels(This->source, &src_rect, src_bytesperrow,
        buffer_size, src_bits);

    if (SUCCEEDED(hr))
    {
        for (y=0; y < dest_rect.Height; y++)
        {
            This->fn_copy_scanline(This, dest_rect.X, dest_rect.Y+y, dest_rect.Width,
                src_rows, src_rect.X, src_rect.Y, pbBuffer + cbStride * y);
        }
    }

    free(src_rows);
    free(src_bits);

end:
    LeaveCriticalSection(&This->lock);

    return hr;
}

static HRESULT WINAPI BitmapScaler_Initialize(IWICBitmapScaler *iface,
    IWICBitmapSource *pISource, UINT uiWidth, UINT uiHeight,
    WICBitmapInterpolationMode mode)
{
    BitmapScaler *This = impl_from_IWICBitmapScaler(iface);
    HRESULT hr;
    GUID src_pixelformat;

    TRACE("(%p,%p,%u,%u,%u)\n", iface, pISource, uiWidth, uiHeight, mode);

    if (!pISource || !uiWidth || !uiHeight)
        return E_INVALIDARG;

    EnterCriticalSection(&This->lock);

    if (This->source)
    {
        hr = WINCODEC_ERR_WRONGSTATE;
        goto end;
    }

    This->width = uiWidth;
    This->height = uiHeight;
    This->mode = mode;

    hr = IWICBitmapSource_GetSize(pISource, &This->src_width, &This->src_height);

    if (SUCCEEDED(hr))
        hr = IWICBitmapSource_GetPixelFormat(pISource, &src_pixelformat);

    if (SUCCEEDED(hr))
    {
        hr = get_pixelformat_bpp(&src_pixelformat, &This->bpp);
    }

    if (SUCCEEDED(hr))
    {
        switch ((UINT)mode)
        {
        case WICBitmapInterpolationModeNearestNeighbor:
            if ((This->bpp % 8) == 0)
            {
                IWICBitmapSource_AddRef(pISource);
                This->source = pISource;
            }
            else
            {
                hr = WICConvertBitmapSource(&GUID_WICPixelFormat32bppBGRA,
                    pISource, &This->source);
                This->bpp = 32;
            }
            This->fn_get_required_source_rect = NearestNeighbor_GetRequiredSourceRect;
            This->fn_copy_scanline = NearestNeighbor_CopyScanline;
            break;

        case WICBitmapInterpolationModeLinear:
            hr = scaler_set_interpolated_source(This, pISource, &src_pixelformat);
            This->fn_get_required_source_rect = Linear_GetRequiredSourceRect;
            This->fn_copy_scanline = Linear_CopyScanline;
            break;

        case WICBitmapInterpolationModeCubic:
        case WIC_INTERPOLATION_HIGH_QUALITY_CUBIC:
            hr = scaler_set_interpolated_source(This, pISource, &src_pixelformat);
            This->fn_get_required_source_rect = Cubic_GetRequiredSourceRect;
            This->fn_copy_scanline = Cubic_CopyScanline;
            break;

        case WICBitmapInterpolationModeFant:
            hr = scaler_set_interpolated_source(This, pISource, &src_pixelformat);
            This->fn_get_required_source_rect = Fant_GetRequiredSourceRect;
            This->fn_copy_scanline = Fant_CopyScanline;
            break;

        default:
            FIXME("unsupported mode %i\n", mode);
            hr = E_INVALIDARG;
            break;
        }
    }

end:
    LeaveCriticalSection(&This->lock);

    return hr;
}

static const IWICBitmapScalerVtbl BitmapScaler_Vtbl = {
    BitmapScaler_QueryInterface,
    BitmapScaler_AddRef,
    BitmapScaler_Release,
    BitmapScaler_GetSize,
    BitmapScaler_GetPixelFormat,
    BitmapScaler_GetResolution,
    BitmapScaler_CopyPalette,
    BitmapScaler_CopyPixels,
    BitmapScaler_Initialize
};

static HRESULT WINAPI IMILBitmapScaler_QueryInterface(IMILBitmapScaler *iface, REFIID iid,
    void **ppv)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    TRACE("(%p,%s,%p)\n", iface, debugstr_guid(iid), ppv);
    return IWICBitmapScaler_QueryInterface(&This->IWICBitmapScaler_iface, iid, ppv);
}

static ULONG WINAPI IMILBitmapScaler_AddRef(IMILBitmapScaler *iface)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    return IWICBitmapScaler_AddRef(&This->IWICBitmapScaler_iface);
}

static ULONG WINAPI IMILBitmapScaler_Release(IMILBitmapScaler *iface)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    return IWICBitmapScaler_Release(&This->IWICBitmapScaler_iface);
}

static HRESULT WINAPI IMILBitmapScaler_GetSize(IMILBitmapScaler *iface,
    UINT *width, UINT *height)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    TRACE("(%p,%p,%p)\n", iface, width, height);
    return IWICBitmapScaler_GetSize(&This->IWICBitmapScaler_iface, width, height);
}

static HRESULT WINAPI IMILBitmapScaler_GetPixelFormat(IMILBitmapScaler *iface,
    int *format)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    IMILBitmapSource *source;
    HRESULT hr;

    TRACE("(%p,%p)\n", iface, format);

    if (!format) return E_INVALIDARG;

    if (!This->source)
        return WINCODEC_ERR_NOTINITIALIZED;

    hr = IWICBitmapSource_QueryInterface(This->source, &IID_IMILBitmapSource, (void **)&source);
    if (hr == S_OK)
    {
        hr = source->lpVtbl->GetPixelFormat(source, format);
        source->lpVtbl->Release(source);
    }
    return hr;
}

static HRESULT WINAPI IMILBitmapScaler_GetResolution(IMILBitmapScaler *iface,
    double *dpix, double *dpiy)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    TRACE("(%p,%p,%p)\n", iface, dpix, dpiy);
    return IWICBitmapScaler_GetResolution(&This->IWICBitmapScaler_iface, dpix, dpiy);
}

static HRESULT WINAPI IMILBitmapScaler_CopyPalette(IMILBitmapScaler *iface,
    IWICPalette *palette)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);

    TRACE("(%p,%p)\n", iface, palette);

    if (!This->source)
        return WINCODEC_ERR_NOTINITIALIZED;

    return IWICBitmapScaler_CopyPalette(&This->IWICBitmapScaler_iface, palette);
}

static HRESULT WINAPI IMILBitmapScaler_CopyPixels(IMILBitmapScaler *iface,
    const WICRect *rc, UINT stride, UINT size, BYTE *buffer)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    TRACE("(%p,%p,%u,%u,%p)\n", iface, rc, stride, size, buffer);
    return IWICBitmapScaler_CopyPixels(&This->IWICBitmapScaler_iface, rc, stride, size, buffer);
}

static HRESULT WINAPI IMILBitmapScaler_unknown1(IMILBitmapScaler *iface, void **ppv)
{
    TRACE("(%p,%p)\n", iface, ppv);
    return E_NOINTERFACE;
}

static HRESULT WINAPI IMILBitmapScaler_Initialize(IMILBitmapScaler *iface,
    IMILBitmapSource *mil_source, UINT width, UINT height,
    WICBitmapInterpolationMode mode)
{
    BitmapScaler *This = impl_from_IMILBitmapScaler(iface);
    IWICBitmapSource *wic_source;
    HRESULT hr;

    TRACE("(%p,%p,%u,%u,%u)\n", iface, mil_source, width, height, mode);

    if (!mil_source) return E_INVALIDARG;

    hr = mil_source->lpVtbl->QueryInterface(mil_source, &IID_IWICBitmapSource, (void **)&wic_source);
    if (hr == S_OK)
    {
        hr = IWICBitmapScaler_Initialize(&This->IWICBitmapScaler_iface, wic_source, width, height, mode);
        IWICBitmapSource_Release(wic_source);
    }
    return hr;
}

static const IMILBitmapScalerVtbl IMILBitmapScaler_Vtbl = {
    IMILBitmapScaler_QueryInterface,
    IMILBitmapScaler_AddRef,
    IMILBitmapScaler_Release,
    IMILBitmapScaler_GetSize,
    IMILBitmapScaler_GetPixelFormat,
    IMILBitmapScaler_GetResolution,
    IMILBitmapScaler_CopyPalette,
    IMILBitmapScaler_CopyPixels,
    IMILBitmapScaler_unknown1,
    IMILBitmapScaler_Initialize
};

HRESULT BitmapScaler_Create(IWICBitmapScaler **scaler)
{
    BitmapScaler *This;

    This = malloc(sizeof(BitmapScaler));
    if (!This) return E_OUTOFMEMORY;

    This->IWICBitmapScaler_iface.lpVtbl = &BitmapScaler_Vtbl;
    This->IMILBitmapScaler_iface.lpVtbl = &IMILBitmapScaler_Vtbl;
    This->ref = 1;
    This->source = NULL;
    This->width = 0;
    This->height = 0;
    This->src_width = 0;
    This->src_height = 0;
    This->mode = 0;
    This->bpp = 0;
    This->x_bounds = NULL;
    This->x_bounds_dst_x = 0;
    This->x_bounds_count = 0;
    InitializeCriticalSectionEx(&This->lock, 0, RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO);
    This->lock.DebugInfo->Spare[0] = (DWORD_PTR)(__FILE__ ": BitmapScaler.lock");

    *scaler = &This->IWICBitmapScaler_iface;

    return S_OK;
}
