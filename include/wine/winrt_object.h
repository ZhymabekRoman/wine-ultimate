/*
 * Wine private helper: the table-driven WinRT object kernel ("winrt_core",
 * UWP refactor phase 1).  Replaces the hand-written QueryInterface /
 * AddRef / Release / IID dispatch chains duplicated across the dlls/windows.*
 * builtins with one core: a const winrt_type descriptor (IID -> face table +
 * flags) and a winrt_obj refcounted object.
 *
 * Copyright 2026 Zhymabek Roman for the Wine project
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

/*
 * Laws proven by the standalone prototype (scratchpad winrt_core_proto, laws
 * re-derivable from mainline commits):
 *
 *  L1 tracker-face refcount (250bedd7778): the IReferenceTracker face is a
 *     tear-off served by combase's RoapiGetTrackerFace; a balanced QI/Release
 *     pair through it leaves the native refcount unchanged and the object
 *     alive.  The core serves the arm exactly like wine/winrt_tracker_face.h.
 *  L2 E_BOUNDS-clear GetAt (63326ea3e42): an out-of-range vector GetAt writes
 *     *out = NULL first, then returns E_BOUNDS — never a stale pointer and
 *     never E_NOTIMPL.
 *  L3 deferred-fire put_Completed (1718ee72888): put_Completed on an already
 *     completed operation queues the handler; it is never invoked inline.
 *  L4 null-sentinel event add (02b3ddeaf4f): the MCG null-delegate sentinel
 *     returns S_OK with token 0 and registers nothing.
 *  L5 weak Resolve after death: Resolve after the last native Release
 *     returns S_OK with *out = NULL — never an error, never a dangling
 *     pointer.
 *  L6 QI fallthrough (2e53056635f): an unknown IID is E_NOINTERFACE with
 *     *out = NULL, never E_NOTIMPL.
 *  L7 activation NULL-out (2e53056635f): *instance is cleared on entry and on
 *     every failure path.
 *  L8 non-constructible (a673933105a): a non-constructible runtime class
 *     answers CLASS_E_CLASSNOTAVAILABLE with *instance NULL and no
 *     allocation.
 *  L9 flat leading slots (WINRT_FLAG_FLAT): an object whose interface
 *     pointers are raw vtbl-pointer slots at the head of its embedding
 *     struct (no IUnknown header) is served through the same QI dispatch:
 *     each face pointer is base + the slot byte offset, and slot 0 is the
 *     canonical IUnknown/IInspectable/IAgileObject identity.
 *
 * Include the interface headers that define IID_IUnknown / IID_IInspectable /
 * IID_IAgileObject (unknwn.h, inspectable.h, objbase.h) before this header.
 */

#ifndef __WINE_WINRT_OBJECT_H
#define __WINE_WINRT_OBJECT_H

#include <stddef.h>
#include <guiddef.h>
#include <windef.h>
#include <winerror.h>
#include <objbase.h>   /* CoTaskMemAlloc (LAW 1 GetIids array ownership) */

#include "wine/winrt_tracker_face.h"

struct winrt_obj;

/* Interface pointer served for one table IID. */
struct winrt_face_entry
{
    const GUID *iid;
    void *face;
};

/* Flat-leading-slot face descriptor (WINRT_FLAG_FLAT): the face is served
 * at the raw vtbl-pointer slot located `offset` bytes from the object base.
 * See the layout note above winrt_obj_init_flat(). */
struct winrt_flat_face_entry
{
    const GUID *iid;
    size_t offset;
};

#define WINRT_FLAG_AGILE            0x00000001u  /* free-threaded: serves IAgileObject */
#define WINRT_FLAG_FIXED            0x00000002u  /* singleton: AddRef() returns 2, Release() returns 1 */
#define WINRT_FLAG_NONCONSTRUCTIBLE 0x00000004u  /* L8: activation is CLASS_E_CLASSNOTAVAILABLE */
#define WINRT_FLAG_FLAT             0x00000008u  /* raw leading vtbl slots instead of a face header */

typedef HRESULT (WINAPI *winrt_activate_fn)( void *owner, void **instance );
typedef void (WINAPI *winrt_destroy_fn)( struct winrt_obj *obj );

/* Const per-class descriptor: the whole IID dispatch is this table. */
struct winrt_type
{
    const char *name;                    /* runtime class name, for traces */
    const struct winrt_face_entry *faces;
    size_t face_count;
    unsigned int flags;                  /* WINRT_FLAG_* */
    winrt_activate_fn activate;          /* L7/L8 activation body, may be NULL */
    winrt_destroy_fn destroy;            /* last-release body for dynamic objects, may be NULL */
    const GUID * const *reject_iids;     /* declined with E_NOINTERFACE before any arm; may be NULL */
    size_t reject_count;
    /* WINRT_FLAG_FLAT only: IID -> raw vtbl-slot byte offset from the object
     * base.  flat_faces[0] is the canonical primary identity slot (offset 0);
     * the legacy faces/face_count table is ignored for flat types. */
    const struct winrt_flat_face_entry *flat_faces;
    size_t flat_face_count;
};

/* Refcounted object; faces live in the embedding builtin struct and are
 * reached through the type table.  Dynamic multi-face objects point
 * instance_faces at a per-instance array parallel to type->faces (entry face
 * NULL then means instance_faces[i]); single-face dynamics leave it NULL and
 * the NULL-face entry serves the queried pointer itself.  instance_iids is
 * the same idea for generic-collection objects whose face IIDs are chosen per
 * instance (IVectorView<T> et al): a non-NULL entry overrides the type
 * table's IID for that slot; a NULL entry falls back to the table. */
struct winrt_obj
{
    const struct winrt_type *type;
    volatile LONG refs;
    void *const *instance_faces;
    const GUID *const *instance_iids;
    /* Per-instance tracker-face hook: when set it fully owns the
     * IReferenceTracker arm (the type/module resolver is not consulted) —
     * for objects that must seed combase's shared face with per-instance
     * arguments.  Return E_NOINTERFACE to decline (the query then answers
     * E_NOINTERFACE, not the default resolver). */
    HRESULT (WINAPI *tracker_face)( struct winrt_obj *obj, REFIID iid, void **out );
    void *base;   /* WINRT_FLAG_FLAT only: address of raw slot 0 (the object base) */
};

static inline void winrt_obj_init( struct winrt_obj *obj, const struct winrt_type *type )
{
    obj->type = type;
    obj->refs = 1;
    obj->instance_faces = NULL;
    obj->instance_iids = NULL;
    obj->tracker_face = NULL;
    obj->base = NULL;
}

/* Variant for dynamic multi-face objects: faces is the per-instance array
 * parallel to type->faces; faces[0] is the primary (IUnknown identity) face. */
static inline void winrt_obj_init_faces( struct winrt_obj *obj, const struct winrt_type *type,
                                         void *const *faces )
{
    winrt_obj_init( obj, type );
    obj->instance_faces = faces;
}

/* Variant for generic-collection objects: faces/iids are per-instance arrays
 * parallel to type->faces; a NULL iids[i] falls back to the type table IID. */
static inline void winrt_obj_init_faces_iids( struct winrt_obj *obj, const struct winrt_type *type,
                                              void *const *faces, const GUID *const *iids )
{
    winrt_obj_init( obj, type );
    obj->instance_faces = faces;
    obj->instance_iids = iids;
}

/* Variant for objects whose visible refcount starts at 0 — Windows factory
 * semantics: the first AddRef returns 1 and a balanced Release returns 0
 * without destroying (a NULL destroy hook keeps the singleton alive). */
static inline void winrt_obj_init_refs( struct winrt_obj *obj, const struct winrt_type *type, LONG refs )
{
    winrt_obj_init( obj, type );
    obj->refs = refs;
}

/* Flat leading-slot layout (WINRT_FLAG_FLAT, LAW 9): the object exposes raw
 * vtbl-pointer slots at the head of the embedding struct — either a lone
 * lpVtbl first field (struct { const void *lpVtbl; ... }) or several flat
 * leading slots (const void *lpVtbl_a; const void *lpVtbl_b; ...) over
 * untyped `const void * const vtbl[]` arrays — with no IUnknown header
 * struct.  The interface pointer served for a face is the address of its
 * slot, base + flat_faces[i].offset; slot 0 (offset 0) is the canonical
 * IUnknown/IInspectable identity.  The winrt_obj control block still sits
 * anywhere in the same struct (after the leading slots by convention); base
 * is the address of slot 0 and must be recorded at init.  Face IIDs come
 * from type->flat_faces/flat_face_count; type->faces is unused.  A flat
 * object's own AddRef/Release wrappers recover the control block from the
 * slot address with CONTAINING_RECORD and call winrt_obj_addref/_release. */
static inline void winrt_obj_init_flat( struct winrt_obj *obj, const struct winrt_type *type,
                                        void *base )
{
    winrt_obj_init( obj, type );
    obj->base = base;
}

static inline void winrt_obj_init_flat_refs( struct winrt_obj *obj, const struct winrt_type *type,
                                             void *base, LONG refs )
{
    winrt_obj_init( obj, type );
    obj->base = base;
    obj->refs = refs;
}

static inline ULONG WINAPI winrt_obj_addref( struct winrt_obj *obj )
{
    if (obj->type->flags & WINRT_FLAG_FIXED) return 2;   /* singleton: constant 2, never increments */
    return InterlockedIncrement( &obj->refs );
}

static inline ULONG WINAPI winrt_obj_release( struct winrt_obj *obj )
{
    const struct winrt_type *type = obj->type;
    LONG ref;

    if (type->flags & WINRT_FLAG_FIXED) return 1;   /* singleton: constant 1, never freed */
    ref = InterlockedDecrement( &obj->refs );
    if (!ref && type->destroy) type->destroy( obj );
    return ref;
}

/*
 * The IReferenceTracker arm: combase serves one shared face per projected
 * object through its RoapiGetTrackerFace export (see wine/winrt_tracker_face.h);
 * that import is the default resolver, wired at load time by the PE import
 * table — the same pattern winrt_tracker_face.h uses.  A builtin or test may
 * override it with winrt_set_tracker_face_resolver().
 */
typedef HRESULT (WINAPI *winrt_tracker_face_resolver_t)( void *owner, REFIID iid, void **out );

static winrt_tracker_face_resolver_t winrt_tracker_face_resolver __attribute__((unused)) = NULL;

static inline void WINAPI winrt_set_tracker_face_resolver( winrt_tracker_face_resolver_t fn )
{
    winrt_tracker_face_resolver = fn;
}

/*
 * LAW 3 (canonical QI identity): the object's primary identity pointer, the
 * one every face's QI(IUnknown)/QI(IInspectable)/QI(IAgileObject) must
 * return: the primary instance face when the object carries an instance face
 * array, else the primary table face (faces[0], by convention the default
 * interface), else the face the query arrived on (single-face dynamics whose
 * only face is the queried pointer itself).
 */
static inline void *winrt_obj_primary_face( const struct winrt_obj *obj, void *iface )
{
    if (obj->type->flags & WINRT_FLAG_FLAT)
    {
        if (obj->base && obj->type->flat_face_count && obj->type->flat_faces)
            return (BYTE *)obj->base + obj->type->flat_faces[0].offset;
        return iface;
    }
    if (obj->instance_faces) return obj->instance_faces[0];
    if (obj->type->face_count && obj->type->faces[0].face) return obj->type->faces[0].face;
    return iface;
}

/*
 * Table-driven QueryInterface: (1) IUnknown/IInspectable, (2) IAgileObject on
 * AGILE types, (3) the type's face table, (4) IReferenceTracker through the
 * combase resolver, (5) L6: E_NOINTERFACE with *out = NULL — never E_NOTIMPL.
 * iface is the pointer the query arrived on; the IUnknown/IInspectable/
 * IAgileObject arms return the canonical primary identity (LAW 3), never the
 * arriving face itself unless it is the primary.
 */
static inline HRESULT WINAPI winrt_obj_qi( struct winrt_obj *obj, void *iface, REFIID iid, void **out )
{
    const struct winrt_type *type = obj->type;
    size_t i;
    HRESULT hr;

    if (!out) return E_POINTER;
    *out = NULL;

    /* Rejected IIDs are declined before every arm — including IUnknown and the
     * combase tracker face.  This preserves the explicit decline behaviour the
     * globalization objects carry for IReferenceTracker/IReferenceTrackerTarget
     * (the MDA must not wrap these faces). */
    for (i = 0; i < type->reject_count; i++)
        if (IsEqualGUID( iid, type->reject_iids[i] )) return E_NOINTERFACE;

    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IInspectable ))
    {
        *out = winrt_obj_primary_face( obj, iface );
        winrt_obj_addref( obj );
        return S_OK;
    }

    if ((type->flags & WINRT_FLAG_AGILE) && IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = winrt_obj_primary_face( obj, iface );
        winrt_obj_addref( obj );
        return S_OK;
    }

    if (type->flags & WINRT_FLAG_FLAT)
    {
        /* LAW 9: flat-leading-slot types serve each matching face at the
         * address of its raw vtbl slot, base + offset. */
        for (i = 0; i < type->flat_face_count; i++)
        {
            if (!type->flat_faces[i].iid) continue;
            if (IsEqualGUID( iid, type->flat_faces[i].iid ))
            {
                *out = (BYTE *)obj->base + type->flat_faces[i].offset;
                winrt_obj_addref( obj );
                return S_OK;
            }
        }
    }
    else for (i = 0; i < type->face_count; i++)
    {
        /* Generic collections bind their face IIDs per instance: a non-NULL
         * instance_iids[i] overrides the type table's IID for the slot; a
         * NULL entry falls back to the table (and a slot with no IID either
         * way is skipped). */
        const GUID *slot_iid = obj->instance_iids ? obj->instance_iids[i] : NULL;

        if (!slot_iid) slot_iid = type->faces[i].iid;
        if (!slot_iid) continue;
        if (IsEqualGUID( iid, slot_iid ))
        {
            /* A NULL face entry means the object has exactly one face and it
             * is the pointer the query arrived on (dynamic single-face
             * instances); with instance_faces set it selects that array's
             * slot; statics tables always name their face. */
            *out = type->faces[i].face ? type->faces[i].face
                 : obj->instance_faces ? obj->instance_faces[i] : iface;
            winrt_obj_addref( obj );
            return S_OK;
        }
    }

    if (obj->tracker_face)
    {
        /* The per-instance hook owns the arm: E_NOINTERFACE from it ends the
         * query (the default resolver is not consulted). */
        hr = obj->tracker_face( obj, iid, out );
        if (hr != E_NOINTERFACE) return hr;
        *out = NULL;
        return E_NOINTERFACE;
    }

    hr = winrt_tracker_face_resolver ? winrt_tracker_face_resolver( iface, iid, out )
                                     : winrt_tracker_face_qi( iface, iid, out );
    if (hr != E_NOINTERFACE) return hr;

    *out = NULL;
    return E_NOINTERFACE;
}

/*
 * LAW 1 (GetIids ownership + accuracy): the IID array is allocated with
 * CoTaskMemAlloc (the caller frees it with CoTaskMemFree) and holds exactly
 * the IIDs the face table serves — never the rejected IIDs (they live in
 * reject_iids and are declined before any arm, so they never enter the
 * table) and never a static shared array.  Type-level only: objects carrying
 * instance_iids must not use this helper (their served IIDs vary per
 * instance).  objbase.h (CoTaskMemAlloc) must be included before this header.
 */
static inline HRESULT WINAPI winrt_obj_get_iids( const struct winrt_type *type, ULONG *count, IID **iids )
{
    IID *array;
    size_t i, n;

    if (!count || !iids) return E_POINTER;
    *count = 0;
    *iids = NULL;
    if (type->flags & WINRT_FLAG_FLAT)
    {
        n = 0;
        for (i = 0; i < type->flat_face_count; i++)
            if (type->flat_faces[i].iid) n++;
        if (!n) return S_OK;
        if (!(array = CoTaskMemAlloc( n * sizeof(*array) ))) return E_OUTOFMEMORY;
        n = 0;
        for (i = 0; i < type->flat_face_count; i++)
            if (type->flat_faces[i].iid) array[n++] = *type->flat_faces[i].iid;
        *count = (ULONG)n;
        *iids = array;
        return S_OK;
    }
    if (!type->face_count) return S_OK;
    if (!(array = CoTaskMemAlloc( type->face_count * sizeof(*array) ))) return E_OUTOFMEMORY;
    for (i = 0; i < type->face_count; i++)
        array[i] = *type->faces[i].iid;
    *count = (ULONG)type->face_count;
    *iids = array;
    return S_OK;
}

/* L7/L8: *instance is cleared on entry and on every failure path; a
 * NONCONSTRUCTIBLE type answers CLASS_E_CLASSNOTAVAILABLE with *instance
 * NULL and no allocation. */
static inline HRESULT WINAPI winrt_activate_instance( winrt_activate_fn activate, void *owner, void **instance )
{
    HRESULT hr;

    if (!instance) return E_POINTER;
    *instance = NULL;
    if (!activate) return CLASS_E_CLASSNOTAVAILABLE;
    hr = activate( owner, instance );
    if (FAILED( hr )) *instance = NULL;
    return hr;
}

/* L2: out-of-range GetAt writes *out = NULL first, then returns E_BOUNDS. */
struct winrt_vector
{
    void **items;
    UINT32 size;
};

static inline HRESULT WINAPI winrt_vector_get_at( const struct winrt_vector *vector, UINT32 index, void **out )
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (index >= vector->size) return E_BOUNDS;
    *out = vector->items[index];
    return S_OK;
}

/* L4: the MCG null-delegate sentinel returns S_OK with token 0, registering
 * nothing. */
#define WINRT_MCG_NULL_SENTINEL ((void *)(ULONG_PTR)1)
#define WINRT_EVENT_MAX 4

struct winrt_event
{
    size_t count;
    void *handlers[WINRT_EVENT_MAX];
};

static inline HRESULT WINAPI winrt_event_add( struct winrt_event *event, void *handler, LONGLONG *token )
{
    if (!token) return E_POINTER;
    *token = 0;
    if (handler == WINRT_MCG_NULL_SENTINEL) return S_OK;
    if (!handler) return E_POINTER;
    if (event->count == WINRT_EVENT_MAX) return E_OUTOFMEMORY;
    event->handlers[event->count++] = handler;
    *token = event->count;
    return S_OK;
}

/* L3: put_Completed on a completed operation queues the handler; the queue
 * is caller-owned and drained explicitly — never invoked inline. */
#define WINRT_QUEUE_MAX 8

typedef void (WINAPI *winrt_fire_fn)( void *ctx );

struct winrt_queue
{
    winrt_fire_fn fn[WINRT_QUEUE_MAX];
    void *ctx[WINRT_QUEUE_MAX];
    size_t head, tail;
};

static inline HRESULT WINAPI winrt_queue_post( struct winrt_queue *queue, winrt_fire_fn fn, void *ctx )
{
    if (queue->tail == WINRT_QUEUE_MAX) return E_OUTOFMEMORY;
    queue->fn[queue->tail] = fn;
    queue->ctx[queue->tail] = ctx;
    queue->tail++;
    return S_OK;
}

static inline size_t winrt_queue_drain( struct winrt_queue *queue )
{
    size_t done = 0;
    while (queue->head < queue->tail)
    {
        size_t i = queue->head++;
        queue->fn[i]( queue->ctx[i] );
        done++;
    }
    queue->head = queue->tail = 0;
    return done;
}

struct winrt_async
{
    int completed;
    winrt_fire_fn handler;
    void *handler_ctx;
};

static inline HRESULT WINAPI winrt_async_put_completed( struct winrt_async *async, winrt_fire_fn fn, void *ctx,
                                                        struct winrt_queue *queue )
{
    if (!async->completed)
    {
        async->handler = fn;
        async->handler_ctx = ctx;
        return S_OK;
    }
    return winrt_queue_post( queue, fn, ctx );
}

static inline HRESULT WINAPI winrt_async_complete( struct winrt_async *async, struct winrt_queue *queue )
{
    HRESULT hr = S_OK;

    async->completed = 1;
    if (async->handler)
    {
        hr = winrt_queue_post( queue, async->handler, async->handler_ctx );
        async->handler = NULL;
    }
    return hr;
}

/* L5: caller-owned weak block; the object clears target on its last release
 * (via the type destroy hook).  Resolve after death is S_OK with *out NULL.
 *
 * LAW 7: IWeakReferenceSource is servable on ANY object regardless of
 * WINRT_FLAG_AGILE — agility gates only the IAgileObject arm, nothing else.
 * An object serves the source by adding a face-table entry
 * { &IID_IWeakReferenceSource, <tear-off> } built on this weak block; the
 * kernel places no AGILE requirement on face-table arms, so the weak
 * reference keeps working even though the object declines IAgileObject. */
struct winrt_weak_block
{
    struct winrt_obj *target;
    volatile LONG refs;
};

struct winrt_weakref
{
    struct winrt_weak_block *blk;
};

static inline void winrt_weak_block_init( struct winrt_weak_block *blk, struct winrt_obj *target )
{
    blk->target = target;
    blk->refs = 1;
}

static inline HRESULT WINAPI winrt_weak_get_reference( struct winrt_weak_block *blk, struct winrt_weakref *weakref )
{
    if (!blk || !weakref) return E_POINTER;
    weakref->blk = blk;
    InterlockedIncrement( &blk->refs );
    return S_OK;
}

static inline HRESULT WINAPI winrt_weakref_resolve( const struct winrt_weakref *weakref, void **out )
{
    struct winrt_obj *target;

    if (!out) return E_POINTER;
    *out = NULL;
    if (!weakref || !weakref->blk) return S_OK;
    target = weakref->blk->target;
    if (!target) return S_OK;   /* dead target: S_OK with *out NULL, never an error */
    winrt_obj_addref( target );
    *out = target;
    return S_OK;
}

static inline void WINAPI winrt_weakref_release( struct winrt_weakref *weakref )
{
    if (weakref && weakref->blk) InterlockedDecrement( &weakref->blk->refs );
}

#endif /* __WINE_WINRT_OBJECT_H */
