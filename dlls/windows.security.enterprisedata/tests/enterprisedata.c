/* Tests for the ProtectionPolicyManager statics served in an unprotected
 * environment (IsProtectionEnabled FALSE, CheckAccess Allowed).
 *
 * Copyright 2026 Wine project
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

#define COBJMACROS
#define INITGUID
#include <stdarg.h>
#include "initguid.h"

#include "windef.h"
#include "winbase.h"
#include "winstring.h"
#include "inspectable.h"
#include "activation.h"
#include "roapi.h"

#include "wine/test.h"
#include "wine/winrt_object.h"

static const WCHAR RuntimeClass_ProtectionPolicyManager[] =
    L"Windows.Security.EnterpriseData.ProtectionPolicyManager";
static const GUID IID_IProtectionPolicyManagerStatics_A =
    { 0xb68f9a8c, 0x39e0, 0x4649, { 0xb2, 0xe4, 0x07, 0x0a, 0xb8, 0xa5, 0x79, 0xb3 } };
static const GUID IID_IProtectionPolicyManagerStatics_B =
    { 0xc0bffc66, 0x8c3d, 0x4d56, { 0x88, 0x04, 0xc6, 0x8f, 0x0a, 0xd3, 0x2e, 0xc5 } };

struct ppm_statics_vtbl
{
    void *pad[14];
    HRESULT (WINAPI *get_IsProtectionEnabled)( void *, boolean * );
    void *pad15[2];
    HRESULT (WINAPI *check_access)( void *, void *, INT32 * );
};

static void test_protection_policy_manager_statics(void)
{
    const struct ppm_statics_vtbl *vtbl;
    IActivationFactory *factory = (void *)0xdeadbeef;
    void *face_a = (void *)0xdeadbeef;
    void *face_b = (void *)0xdeadbeef;
    IInspectable *inst = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;
    boolean enabled = TRUE;
    INT32 result = 0x1234;

    hr = WindowsCreateString( RuntimeClass_ProtectionPolicyManager,
                              ARRAY_SIZE( RuntimeClass_ProtectionPolicyManager ) - 1, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    hr = IActivationFactory_QueryInterface( factory, &IID_IProtectionPolicyManagerStatics_A, &face_a );
    ok( hr == S_OK, "statics A QI got hr %#lx.\n", hr );
    if (SUCCEEDED( hr ))
    {
        vtbl = *(const struct ppm_statics_vtbl **)face_a;
        hr = vtbl->get_IsProtectionEnabled( face_a, &enabled );
        ok( hr == S_OK, "get_IsProtectionEnabled got hr %#lx.\n", hr );
        ok( enabled == FALSE, "IsProtectionEnabled = %d.\n", enabled );
        IUnknown_Release( (IUnknown *)face_a );
    }

    hr = IActivationFactory_QueryInterface( factory, &IID_IProtectionPolicyManagerStatics_B, &face_b );
    ok( hr == S_OK, "statics B QI got hr %#lx.\n", hr );
    if (SUCCEEDED( hr ))
    {
        vtbl = *(const struct ppm_statics_vtbl **)face_b;
        hr = vtbl->check_access( face_b, NULL, &result );
        ok( hr == S_OK, "check_access got hr %#lx.\n", hr );
        ok( result == 0 /* Allowed */, "CheckAccess result %d.\n", result );
        IUnknown_Release( (IUnknown *)face_b );
    }

    hr = IActivationFactory_ActivateInstance( factory, &inst );
    ok( hr == S_OK, "ActivateInstance got hr %#lx.\n", hr );
    if (SUCCEEDED( hr )) IInspectable_Release( inst );

    IActivationFactory_Release( factory );
}

/* LAW 1 kernel unit: a synthetic type whose face table and reject list are
 * distinct; GetIids must serve exactly the face-table IIDs (never the
 * rejected ones) in a CoTaskMemAlloc array the caller frees. */
static void test_winrt_get_iids_rejects_excluded(void)
{
    static const GUID face_iid = {0xb68f9a8c, 0x39e0, 0x4649, {0xb2, 0xe4, 0x07, 0x0a, 0xb8, 0xa5, 0x79, 0xb3}};
    static const GUID rejected_iid = {0x11d3b13a, 0x180e, 0x4789, {0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6}};
    static const GUID face2_iid = {0xc0bffc66, 0x8c3d, 0x4d56, {0x88, 0x04, 0xc6, 0x8f, 0x0a, 0xd3, 0x2e, 0xc5}};
    static void *face_a, *face_b;   /* two distinct faces */
    static const GUID *rejects[] = { &rejected_iid };
    const struct winrt_face_entry faces[] =
    {
        { &face_iid, &face_a },
        { &face2_iid, &face_b },
    };
    const struct winrt_type type =
    {
        "synthetic",
        faces,
        ARRAY_SIZE( faces ),
        0,      /* not agile, not fixed */
        NULL, NULL,
        rejects, ARRAY_SIZE( rejects ),
    };
    ULONG count, i;
    IID *iids;
    HRESULT hr;
    int face_hits, reject_hits, round;

    for (round = 0; round < 2; round++)
    {
        face_hits = 0;
        reject_hits = 0;
        count = 0xdeadbeef;
        iids = (IID *)0xdeadbeef;
        hr = winrt_obj_get_iids( &type, &count, &iids );
        ok( hr == S_OK, "round %d: winrt_obj_get_iids got hr %#lx.\n", round, hr );
        if (hr != S_OK) return;
        ok( count == 2, "round %d: count %lu.\n", round, count );
        for (i = 0; i < count; i++)
        {
            if (IsEqualGUID( &iids[i], &face_iid ) || IsEqualGUID( &iids[i], &face2_iid )) face_hits++;
            if (IsEqualGUID( &iids[i], &rejected_iid )) reject_hits++;
        }
        ok( face_hits == 2, "round %d: served-face IIDs %d.\n", round, face_hits );
        ok( reject_hits == 0, "round %d: rejected IID served %d times.\n", round, reject_hits );
        /* caller owns the array: freed with CoTaskMemFree, twice, no heap error */
        CoTaskMemFree( iids );
    }
}

/* LAW 1 module: the PPM factory's GetIids serves its 3-face table in a
 * caller-freed array; two rounds with CoTaskMemFree prove no shared static
 * array and no heap error. */
static void test_protection_policy_manager_get_iids(void)
{
    static const GUID *served[] =
    {
        &IID_IActivationFactory,
        &IID_IProtectionPolicyManagerStatics_A,
        &IID_IProtectionPolicyManagerStatics_B,
    };
    IActivationFactory *factory = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;
    ULONG count, round, i;
    IID *iids;

    hr = WindowsCreateString( RuntimeClass_ProtectionPolicyManager,
                              ARRAY_SIZE( RuntimeClass_ProtectionPolicyManager ) - 1, &str );
    ok( hr == S_OK, "WindowsCreateString got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    for (round = 0; round < 2; round++)
    {
        count = 0xdeadbeef;
        iids = NULL;
        hr = IActivationFactory_GetIids( factory, &count, &iids );
        ok( hr == S_OK, "round %lu: GetIids got hr %#lx.\n", round, hr );
        if (hr != S_OK) break;
        ok( count == ARRAY_SIZE( served ), "round %lu: count %lu.\n", round, count );
        for (i = 0; i < count && i < ARRAY_SIZE( served ); i++)
            ok( IsEqualGUID( &iids[i], served[i] ), "round %lu: iid %lu mismatch.\n", round, i );
        CoTaskMemFree( iids );
    }
    IActivationFactory_Release( factory );
}

/* LAW 2: GetRuntimeClassName must hand out a fresh WindowsCreateString
 * allocation (the caller WindowsDeleteString()s it); two calls on one object
 * with both results deleted prove no static-buffer pointer is returned. */
static void test_get_runtime_class_name_owned_hstring(void)
{
    IActivationFactory *factory = (void *)0xdeadbeef;
    HSTRING name1 = NULL, name2 = NULL;
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( RuntimeClass_ProtectionPolicyManager,
                              ARRAY_SIZE( RuntimeClass_ProtectionPolicyManager ) - 1, &str );
    ok( hr == S_OK, "WindowsCreateString got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    hr = IActivationFactory_GetRuntimeClassName( factory, &name1 );
    ok( hr == S_OK, "GetRuntimeClassName 1 got hr %#lx.\n", hr );
    hr = IActivationFactory_GetRuntimeClassName( factory, &name2 );
    ok( hr == S_OK, "GetRuntimeClassName 2 got hr %#lx.\n", hr );
    if (SUCCEEDED( hr ) && name1 && name2)
    {
        const WCHAR *s = WindowsGetStringRawBuffer( name2, NULL );
        ok( !wcscmp( s, RuntimeClass_ProtectionPolicyManager ), "class name mismatch.\n" );
    }
    WindowsDeleteString( name1 );
    WindowsDeleteString( name2 );
    IActivationFactory_Release( factory );
}

/* LAW 3 kernel unit: a static two-face type whose faces are distinct
 * pointers; QI(IUnknown)/QI(IInspectable)/QI(IAgileObject) from EITHER face
 * must return the primary (faces[0]) pointer, never the arriving face. */
static void test_qi_canonical_identity(void)
{
    static void *primary_face, *second_face;
    static const GUID second_iid = {0x20dd55f9, 0x13f1, 0x46c8, {0x92, 0x85, 0x2c, 0x05, 0xfa, 0x3e, 0xda, 0x6f}};
    const struct winrt_face_entry faces[] =
    {
        { &IID_IActivationFactory, &primary_face },
        { &second_iid, &second_face },
    };
    const struct winrt_type type =
    {
        "synthetic two-face",
        faces,
        ARRAY_SIZE( faces ),
        WINRT_FLAG_AGILE,
        NULL, NULL,
    };
    struct winrt_obj obj;
    void *out = (void *)0xdeadbeef, *out2 = (void *)0xdeadbeef;
    HRESULT hr;

    /* the face entries hold the face pointers themselves (&static = the
     * "iface struct" address, exactly like the module embeddings) */
    primary_face = (void *)0x1000;
    second_face  = (void *)0x2000;
    winrt_obj_init( &obj, &type );

    /* from the second (non-primary) face: */
    hr = winrt_obj_qi( &obj, &second_face, &IID_IUnknown, &out );
    ok( hr == S_OK, "QI(IUnknown) from face 2 got hr %#lx.\n", hr );
    ok( out == &primary_face, "QI(IUnknown) from face 2 got %p, primary %p.\n", out, &primary_face );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &second_face, &IID_IInspectable, &out );
    ok( hr == S_OK, "QI(IInspectable) from face 2 got hr %#lx.\n", hr );
    ok( out == &primary_face, "QI(IInspectable) from face 2 got %p.\n", out );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &second_face, &IID_IAgileObject, &out );
    ok( hr == S_OK, "QI(IAgileObject) from face 2 got hr %#lx.\n", hr );
    ok( out == &primary_face, "QI(IAgileObject) from face 2 got %p.\n", out );

    /* from the primary face: identical pointer */
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &primary_face, &IID_IUnknown, &out );
    ok( hr == S_OK, "QI(IUnknown) from face 1 got hr %#lx.\n", hr );
    ok( out == &primary_face, "QI(IUnknown) from face 1 got %p.\n", out );

    /* the face-table arm still hands the exact face */
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &primary_face, &second_iid, &out );
    ok( hr == S_OK, "QI(face 2 iid) got hr %#lx.\n", hr );
    ok( out == &second_face, "QI(face 2 iid) got %p, expected %p.\n", out, &second_face );

    /* instance_faces variant: primary = instance_faces[0] */
    {
        void *inst_faces[2] = { &primary_face, &second_face };
        struct winrt_obj obj2;
        winrt_obj_init_faces( &obj2, &type, inst_faces );
        out2 = (void *)0xdeadbeef;
        hr = winrt_obj_qi( &obj2, &second_face, &IID_IUnknown, &out2 );
        ok( hr == S_OK, "instance_faces QI(IUnknown) got hr %#lx.\n", hr );
        ok( out2 == &primary_face, "instance_faces QI(IUnknown) got %p.\n", out2 );
        }
}

/* LAW 6: every kernel-served object reports TrustLevel_BaseTrust (1). */
static void test_get_trust_level_base_trust(void)
{
    IActivationFactory *factory = (void *)0xdeadbeef;
    HSTRING str;
    TrustLevel level = (TrustLevel)0xdeadbeef;
    HRESULT hr;

    hr = WindowsCreateString( RuntimeClass_ProtectionPolicyManager,
                              ARRAY_SIZE( RuntimeClass_ProtectionPolicyManager ) - 1, &str );
    ok( hr == S_OK, "WindowsCreateString got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)&factory );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoGetActivationFactory got hr %#lx.\n", hr );
    if (hr != S_OK) return;

    hr = IActivationFactory_GetTrustLevel( factory, &level );
    ok( hr == S_OK, "GetTrustLevel got hr %#lx.\n", hr );
    ok( level == BaseTrust, "trust level %d, expected BaseTrust (%d).\n", level, BaseTrust );
    IActivationFactory_Release( factory );
}

/* LAW 7: IWeakReferenceSource is servable on a NON-agile object and the
 * weak reference keeps working after the object declines IAgileObject.
 * Kernel-level test: a synthetic type with flags=0 (no WINRT_FLAG_AGILE)
 * whose face table serves an IWeakReferenceSource tear-off built on the
 * header's winrt_weak_block primitives. */
static const GUID test_IID_IWeakReference =
    { 0x00000037, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const GUID test_IID_IWeakReferenceSource =
    { 0x00000038, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

struct test_weakref_obj
{
    struct winrt_obj core;
    struct winrt_weak_block blk;
};

struct test_weak_source   /* IWeakReferenceSource tear-off, embedded */
{
    const void *vtbl;
    struct test_weakref_obj *owner;
};
struct test_weak_ref      /* IWeakReference tear-off */
{
    const void *vtbl;
    struct test_weakref_obj *owner;
};

typedef HRESULT (WINAPI *test_weak_qi_fn)( void *, REFIID, void ** );
typedef ULONG (WINAPI *test_weak_addref_fn)( void * );
typedef ULONG (WINAPI *test_weak_release_fn)( void * );
typedef HRESULT (WINAPI *test_weak_src_get_fn)( void *, void ** );
typedef HRESULT (WINAPI *test_weak_ref_resolve_fn)( void *, void ** );

static HRESULT WINAPI test_weak_qi( void *iface, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &test_IID_IWeakReference ) ||
        IsEqualGUID( iid, &test_IID_IWeakReferenceSource ))
    {
        *out = iface;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI test_weak_noop_addref( void *iface ) { return 2; }
static ULONG WINAPI test_weak_noop_release( void *iface ) { return 1; }

static struct winrt_weakref test_weakref_state;   /* the outstanding weak reference */
static struct test_weak_ref test_weakref_com;     /* the IWeakReference tear-off */

static HRESULT WINAPI test_weak_source_get( void *iface, void **ref )
{
    struct test_weak_source *src = CONTAINING_RECORD( iface, struct test_weak_source, vtbl );

    if (!ref) return E_POINTER;
    *ref = NULL;
    if (!src->owner) return E_FAIL;
    test_weakref_com.owner = src->owner;
    *ref = &test_weakref_com;
    return winrt_weak_get_reference( &src->owner->blk, &test_weakref_state );
}

static HRESULT WINAPI test_weakref_resolve( void *iface, void **out )
{
    struct test_weak_ref *ref = CONTAINING_RECORD( iface, struct test_weak_ref, vtbl );
    struct winrt_weakref w = { &ref->owner->blk };

    /* header primitive: alive target AddRefs and returns it; dead target is
     * S_OK with *out = NULL */
    return winrt_weakref_resolve( &w, out );
}

static const struct
{
    test_weak_qi_fn qi;
    test_weak_addref_fn addref;
    test_weak_release_fn release;
    test_weak_src_get_fn get;
} test_weak_source_vtbl = { test_weak_qi, test_weak_noop_addref, test_weak_noop_release, test_weak_source_get };

static const struct
{
    test_weak_qi_fn qi;
    test_weak_addref_fn addref;
    test_weak_release_fn release;
    test_weak_ref_resolve_fn resolve;
} test_weak_ref_vtbl = { test_weak_qi, test_weak_noop_addref, test_weak_noop_release, test_weakref_resolve };

static void test_weakref_destroy( struct winrt_obj *obj )
{
    struct test_weakref_obj *impl = CONTAINING_RECORD( obj, struct test_weakref_obj, core );
    impl->blk.target = NULL;   /* L5: the object clears the block on last release */
}

static void test_weak_refs_independent_of_agility(void)
{
    static struct test_weakref_obj impl;
    static struct test_weak_source source;
    const struct winrt_face_entry faces[] =
    {
        { &test_IID_IWeakReferenceSource, &source },
    };
    struct winrt_type nonagile_type =
    {
        "synthetic non-agile",
        faces,
        ARRAY_SIZE( faces ),
        0,                       /* flags = 0: NOT agile */
        NULL,
        test_weakref_destroy,
    };
    void *out = (void *)0xdeadbeef, *resolved = (void *)0xdeadbeef;
    HRESULT hr;

    winrt_obj_init( &impl.core, &nonagile_type );
    winrt_weak_block_init( &impl.blk, &impl.core );
    source.vtbl = &test_weak_source_vtbl;
    source.owner = &impl;
    test_weakref_com.vtbl = &test_weak_ref_vtbl;
    test_weakref_com.owner = &impl;

    /* QI(IWeakReferenceSource) succeeds on the non-agile object (face arm) */
    hr = winrt_obj_qi( &impl.core, &source, &test_IID_IWeakReferenceSource, &out );
    ok( hr == S_OK, "QI(IWeakReferenceSource) on non-agile type got hr %#lx.\n", hr );
    ok( out == &source, "QI(IWeakReferenceSource) got %p, expected %p.\n", out, &source );

    /* the object is NOT agile */
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &source, &IID_IAgileObject, &out );
    ok( hr == E_NOINTERFACE, "QI(IAgileObject) on non-agile type got hr %#lx.\n", hr );

    /* GetWeakReference hands the IWeakReference tear-off */
    hr = test_weak_source_get( &source, (void *)&out );
    ok( hr == S_OK, "GetWeakReference got hr %#lx.\n", hr );
    ok( out == &test_weakref_com, "GetWeakReference got %p, expected %p.\n", out, &test_weakref_com );

    /* the weak reference resolves while the object is alive */
    hr = test_weakref_resolve( &test_weakref_com, &resolved );
    ok( hr == S_OK, "Resolve (alive) got hr %#lx.\n", hr );
    ok( resolved == &impl.core, "Resolve (alive) got %p, expected %p.\n", resolved, &impl.core );

    /* drop the strong refs: the base ref + the QI AddRef + the Resolve AddRef */
    winrt_obj_release( &impl.core );
    winrt_obj_release( &impl.core );
    winrt_obj_release( &impl.core );

    /* L5 + LAW 7: after the non-agile object's death the weak reference is
     * still usable: Resolve is S_OK with *out = NULL, never an error */
    resolved = (void *)0xdeadbeef;
    hr = test_weakref_resolve( &test_weakref_com, &resolved );
    ok( hr == S_OK, "Resolve (dead) got hr %#lx.\n", hr );
    ok( resolved == NULL, "Resolve (dead) got %p, expected NULL.\n", resolved );
    winrt_weakref_release( &test_weakref_state );
}

/* L2 kernel unit (63326ea3e42): out-of-range GetAt clears *out before the
 * E_BOUNDS return — never a stale pointer; an in-range index serves its item,
 * and a NULL out pointer is rejected with E_POINTER before any write. */
static void test_kernel_vector_e_bounds_clears_out(void)
{
    static int item_a, item_b;
    void *storage[2] = { &item_a, &item_b };
    struct winrt_vector vector = { storage, ARRAY_SIZE( storage ) };
    void *out = (void *)0xdeadbeef;
    HRESULT hr;

    hr = winrt_vector_get_at( &vector, 1, &out );
    ok( hr == S_OK, "in-range GetAt got hr %#lx.\n", hr );
    ok( out == &item_b, "in-range GetAt returned %p, expected %p.\n", out, &item_b );

    out = (void *)0xdeadbeef;
    hr = winrt_vector_get_at( &vector, ARRAY_SIZE( storage ), &out );
    ok( hr == E_BOUNDS, "out-of-range GetAt got hr %#lx.\n", hr );
    ok( out == NULL, "out-of-range GetAt left out %p, expected NULL.\n", out );

    out = (void *)0xdeadbeef;
    hr = winrt_vector_get_at( &vector, 0xffffffffu, &out );
    ok( hr == E_BOUNDS, "far-out-of-range GetAt got hr %#lx.\n", hr );
    ok( out == NULL, "far-out-of-range GetAt left out %p, expected NULL.\n", out );

    hr = winrt_vector_get_at( &vector, 0, NULL );
    ok( hr == E_POINTER, "NULL out GetAt got hr %#lx.\n", hr );
}

/* L3 kernel unit (1718ee72888): put_Completed on an incomplete async stores
 * the handler; completion queues it for the caller-owned drain — never an
 * inline invocation.  A handler installed after completion is queued directly. */
static int deferred_fire_calls;
static void *deferred_fire_ctx;

static void WINAPI test_deferred_fire( void *ctx )
{
    deferred_fire_calls++;
    deferred_fire_ctx = ctx;
}

static void test_kernel_deferred_fire_async(void)
{
    static int marker;
    struct winrt_queue queue = { 0 };
    struct winrt_async async = { 0 };
    size_t drained;
    HRESULT hr;

    deferred_fire_calls = 0;
    deferred_fire_ctx = NULL;

    /* incomplete op: handler parked, nothing queued and nothing invoked */
    hr = winrt_async_put_completed( &async, test_deferred_fire, &marker, &queue );
    ok( hr == S_OK, "put_Completed (pending) got hr %#lx.\n", hr );
    ok( deferred_fire_calls == 0, "pending put_Completed invoked handler inline.\n" );
    drained = winrt_queue_drain( &queue );
    ok( drained == 0, "pending put_Completed drained %Iu handlers.\n", drained );

    /* completion posts the parked handler; drain invokes it once */
    hr = winrt_async_complete( &async, &queue );
    ok( hr == S_OK, "complete got hr %#lx.\n", hr );
    ok( async.completed == 1, "complete left completed %d.\n", async.completed );
    ok( deferred_fire_calls == 0, "complete invoked handler inline.\n" );
    drained = winrt_queue_drain( &queue );
    ok( drained == 1, "complete drain ran %Iu handlers.\n", drained );
    ok( deferred_fire_calls == 1, "drain ran handler %d times.\n", deferred_fire_calls );
    ok( deferred_fire_ctx == &marker, "drain handler ctx %p, expected %p.\n",
        deferred_fire_ctx, &marker );

    /* already-completed op: put_Completed queues directly */
    hr = winrt_async_put_completed( &async, test_deferred_fire, &marker, &queue );
    ok( hr == S_OK, "put_Completed (completed) got hr %#lx.\n", hr );
    ok( deferred_fire_calls == 1, "completed put_Completed invoked handler inline.\n" );
    drained = winrt_queue_drain( &queue );
    ok( drained == 1, "completed put_Completed drain ran %Iu handlers.\n", drained );
    ok( deferred_fire_calls == 2, "completed drain ran handler %d times.\n", deferred_fire_calls );
}

/* L4 kernel unit (02b3ddeaf4f): the MCG null-delegate sentinel returns S_OK
 * with token 0 and registers no handler; a real handler registers and gets a
 * non-zero token; NULL handler/token are E_POINTER; overflow is E_OUTOFMEMORY. */
static void test_kernel_event_null_sentinel(void)
{
    static int handler_marker;
    struct winrt_event event = { 0 };
    void *handler = &handler_marker;
    LONGLONG token = -1;
    HRESULT hr;
    unsigned int i;

    hr = winrt_event_add( &event, WINRT_MCG_NULL_SENTINEL, &token );
    ok( hr == S_OK, "null sentinel add got hr %#lx.\n", hr );
    ok( token == 0, "null sentinel add token %I64d, expected 0.\n", token );
    ok( event.count == 0, "null sentinel add registered %Iu handlers.\n", event.count );

    token = -1;
    hr = winrt_event_add( &event, NULL, &token );
    ok( hr == E_POINTER, "NULL handler add got hr %#lx.\n", hr );
    ok( token == 0, "NULL handler add token %I64d, expected 0.\n", token );

    hr = winrt_event_add( &event, handler, NULL );
    ok( hr == E_POINTER, "NULL token add got hr %#lx.\n", hr );
    ok( event.count == 0, "NULL token add registered %Iu handlers.\n", event.count );

    for (i = 0; i < WINRT_EVENT_MAX; i++)
    {
        token = -1;
        hr = winrt_event_add( &event, handler, &token );
        ok( hr == S_OK, "real add %u got hr %#lx.\n", i, hr );
        ok( token == i + 1, "real add %u token %I64d, expected %u.\n", i, token, i + 1 );
        ok( event.count == i + 1, "real add %u count %Iu, expected %u.\n",
            i, event.count, i + 1 );
        ok( event.handlers[i] == handler, "real add %u stored %p, expected %p.\n",
            i, event.handlers[i], handler );
    }

    token = -1;
    hr = winrt_event_add( &event, handler, &token );
    ok( hr == E_OUTOFMEMORY, "overflow add got hr %#lx.\n", hr );
    ok( token == 0, "overflow add token %I64d, expected 0.\n", token );
    ok( event.count == WINRT_EVENT_MAX, "overflow add changed count to %Iu.\n", event.count );
}

/* L7/L8 kernel unit (2e53056635f, a673933105a): activation clears *instance
 * on entry and on every failure path; a non-constructible type (NULL activate)
 * answers CLASS_E_CLASSNOTAVAILABLE with *instance NULL and no callback call. */
static int test_activate_calls;
static int test_activate_marker;
static HRESULT test_activate_result;

static HRESULT WINAPI test_activate_body( void *owner, void **instance )
{
    test_activate_calls++;
    *instance = &test_activate_marker;
    return test_activate_result;
}

static void test_kernel_activate_null_out(void)
{
    const struct winrt_type nonconstructible_type =
    {
        "non-constructible synthetic",
        NULL,
        0,
        WINRT_FLAG_NONCONSTRUCTIBLE,
        NULL,
        NULL,
    };
    void *instance = (void *)0xdeadbeef;
    HRESULT hr;

    test_activate_calls = 0;
    test_activate_result = S_OK;

    /* NULL out pointer is rejected before any callback call */
    hr = winrt_activate_instance( test_activate_body, &test_activate_marker, NULL );
    ok( hr == E_POINTER, "NULL instance got hr %#lx.\n", hr );
    ok( test_activate_calls == 0, "NULL instance called activate %d times.\n",
        test_activate_calls );

    /* successful activation serves the callback's instance */
    hr = winrt_activate_instance( test_activate_body, &test_activate_marker, &instance );
    ok( hr == S_OK, "successful activation got hr %#lx.\n", hr );
    ok( instance == &test_activate_marker, "successful activation instance %p, expected %p.\n",
        instance, &test_activate_marker );
    ok( test_activate_calls == 1, "successful activation called activate %d times.\n",
        test_activate_calls );

    /* a failing callback that wrote an instance is cleared on the failure path */
    test_activate_result = E_FAIL;
    instance = (void *)0xdeadbeef;
    hr = winrt_activate_instance( test_activate_body, &test_activate_marker, &instance );
    ok( hr == E_FAIL, "failed activation got hr %#lx.\n", hr );
    ok( instance == NULL, "failed activation left instance %p, expected NULL.\n", instance );

    test_activate_result = E_OUTOFMEMORY;
    instance = (void *)0xdeadbeef;
    hr = winrt_activate_instance( test_activate_body, &test_activate_marker, &instance );
    ok( hr == E_OUTOFMEMORY, "OOM activation got hr %#lx.\n", hr );
    ok( instance == NULL, "OOM activation left instance %p, expected NULL.\n", instance );

    /* non-constructible: CLASS_E_CLASSNOTAVAILABLE, *instance NULL, no call */
    test_activate_calls = 0;
    instance = (void *)0xdeadbeef;
    hr = winrt_activate_instance( nonconstructible_type.activate,
                                  &test_activate_marker, &instance );
    ok( hr == CLASS_E_CLASSNOTAVAILABLE,
        "non-constructible activation got hr %#lx.\n", hr );
    ok( instance == NULL, "non-constructible activation left instance %p.\n", instance );
    ok( test_activate_calls == 0,
        "non-constructible activation called the callback %d times.\n", test_activate_calls );
    ok( nonconstructible_type.flags & WINRT_FLAG_NONCONSTRUCTIBLE,
        "non-constructible type lost its flag.\n" );
}

/* L1/IReferenceTracker arm kernel unit (250bedd7778): combase's shared
 * tracker face is a tear-off resolved through RoapiGetTrackerFace; a query
 * through the arm does not bump the object's native refcount, never leaves a
 * stale *out on decline, a per-instance hook owns the arm entirely, and the
 * reject table declines the tracker IID before either the hook or resolver. */
static int tracker_resolver_calls;
static int tracker_hook_calls;
static int tracker_primary_marker;
static int tracker_face_marker;
static int tracker_hook_face_marker;

static HRESULT WINAPI test_tracker_resolver( void *owner, REFIID iid, void **out )
{
    tracker_resolver_calls++;
    if (!IsEqualGUID( iid, &IID_IReferenceTracker_wine )) return E_NOINTERFACE;
    *out = &tracker_face_marker;
    return S_OK;
}

static HRESULT WINAPI test_tracker_hook( struct winrt_obj *obj, REFIID iid, void **out )
{
    tracker_hook_calls++;
    if (!IsEqualGUID( iid, &IID_IReferenceTracker_wine )) return E_NOINTERFACE;
    *out = &tracker_hook_face_marker;
    return S_OK;
}

static void test_kernel_tracker_face_arm(void)
{
    static const GUID face_iid =
        { 0x8d1f4c20, 0x7b3a, 0x4e55, { 0x9a, 0x2c, 0x1f, 0x6e, 0x0b, 0x7d, 0x3c, 0x84 } };
    const struct winrt_face_entry faces[] =
    {
        { &face_iid, &tracker_primary_marker },
    };
    const struct winrt_type type =
    {
        "synthetic tracker",
        faces,
        ARRAY_SIZE( faces ),
        0,
        NULL,
        NULL,
    };
    const GUID *rejects[] = { &IID_IReferenceTracker_wine };
    const struct winrt_type reject_type =
    {
        "synthetic tracker reject",
        faces,
        ARRAY_SIZE( faces ),
        0,
        NULL,
        NULL,
        rejects,
        ARRAY_SIZE( rejects ),
    };
    struct winrt_obj obj, rejected_obj;
    void *out = (void *)0xdeadbeef;
    HRESULT hr;

    tracker_resolver_calls = 0;
    tracker_hook_calls = 0;
    winrt_set_tracker_face_resolver( test_tracker_resolver );

    winrt_obj_init( &obj, &type );

    /* tracker query resolves through the override, refcount unchanged */
    hr = winrt_obj_qi( &obj, &tracker_primary_marker, &IID_IReferenceTracker_wine, &out );
    ok( hr == S_OK, "tracker QI got hr %#lx.\n", hr );
    ok( out == &tracker_face_marker, "tracker QI face %p, expected %p.\n",
        out, &tracker_face_marker );
    ok( tracker_resolver_calls == 1, "tracker QI resolver calls %d, expected 1.\n",
        tracker_resolver_calls );
    ok( obj.refs == 1, "tracker QI changed native refs to %ld, expected 1.\n", obj.refs );

    /* resolver decline ends the query: E_NOINTERFACE with *out cleared */
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &tracker_primary_marker, &IID_IAgileObject, &out );
    ok( hr == E_NOINTERFACE, "declined tracker QI got hr %#lx.\n", hr );
    ok( out == NULL, "declined tracker QI left out %p, expected NULL.\n", out );
    ok( tracker_resolver_calls == 2, "declined tracker QI resolver calls %d.\n",
        tracker_resolver_calls );

    /* reject table declines the tracker IID before the resolver is consulted */
    winrt_obj_init( &rejected_obj, &reject_type );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &rejected_obj, &tracker_primary_marker,
                       &IID_IReferenceTracker_wine, &out );
    ok( hr == E_NOINTERFACE, "rejected tracker QI got hr %#lx.\n", hr );
    ok( out == NULL, "rejected tracker QI left out %p, expected NULL.\n", out );
    ok( tracker_resolver_calls == 2,
        "rejected tracker QI consulted the resolver: calls %d.\n", tracker_resolver_calls );
    hr = winrt_obj_qi( &rejected_obj, &tracker_primary_marker, &face_iid, &out );
    ok( hr == S_OK && out == &tracker_primary_marker,
        "rejected type face QI got hr %#lx out %p.\n", hr, out );

    /* per-instance hook owns the arm; the default resolver is not consulted */
    obj.tracker_face = test_tracker_hook;
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &tracker_primary_marker, &IID_IReferenceTracker_wine, &out );
    ok( hr == S_OK, "hook tracker QI got hr %#lx.\n", hr );
    ok( out == &tracker_hook_face_marker, "hook tracker QI face %p, expected %p.\n",
        out, &tracker_hook_face_marker );
    ok( tracker_hook_calls == 1, "hook tracker QI hook calls %d.\n", tracker_hook_calls );
    ok( tracker_resolver_calls == 2, "hook tracker QI consulted the resolver.\n" );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &tracker_primary_marker, &IID_IAgileObject, &out );
    ok( hr == E_NOINTERFACE, "hook declined QI got hr %#lx.\n", hr );
    ok( out == NULL, "hook declined QI left out %p, expected NULL.\n", out );
    ok( tracker_hook_calls == 2, "hook declined QI hook calls %d.\n", tracker_hook_calls );
    ok( tracker_resolver_calls == 2, "hook decline fell through to the resolver.\n" );

    winrt_set_tracker_face_resolver( NULL );
    ok( obj.refs == 1, "tracker tests changed native refs to %ld.\n", obj.refs );
}

/* L9 kernel unit: flat leading-slot objects expose raw vtbl-pointer slots at
 * the head of the embedding struct (no IUnknown header struct).  Each face
 * pointer is base + the slot's byte offset; IUnknown/IInspectable/
 * IAgileObject yield the canonical slot-0 identity no matter which slot the
 * query arrived on (LAW 3), and GetIids enumerates the flat face table. */
struct test_kernel_flat_obj
{
    const void *vt_action;
    const void *vt_info;
    struct winrt_obj core;
};

struct test_kernel_flat_single
{
    const void *lpVtbl;
    struct winrt_obj core;
};

static void test_kernel_flat_leading_slots(void)
{
    static const GUID action_iid =
        { 0x9c2a71d4, 0x5e83, 0x4b17, { 0x8d, 0x60, 0x2f, 0x14, 0xc5, 0x7a, 0x91, 0x3b } };
    static const GUID info_iid =
        { 0x4f7e31b9, 0x2d64, 0x4a0c, { 0xa3, 0x58, 0x6e, 0x20, 0xd1, 0xbb, 0x47, 0xc2 } };
    static const GUID bogus_iid =
        { 0xd0e4a2b7, 0x19f5, 0x4c63, { 0x84, 0x2b, 0x6d, 0x9e, 0x05, 0x3f, 0xc1, 0x78 } };
    static const int flat_marker_a, flat_marker_b;
    static const void *flat_vtbl_a = &flat_marker_a;
    static const void *flat_vtbl_b = &flat_marker_b;
    const struct winrt_flat_face_entry flat_faces[] =
    {
        { &action_iid, 0 },
        { &info_iid, sizeof(void *) },
    };
    const struct winrt_type flat_type =
    {
        "synthetic flat leading slots",
        NULL,
        0,
        WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
        NULL,   /* activate */
        NULL,   /* destroy */
        NULL,   /* reject_iids */
        0,
        flat_faces,
        ARRAY_SIZE( flat_faces ),
    };
    const struct winrt_flat_face_entry single_faces[] =
    {
        { &action_iid, 0 },
    };
    const struct winrt_type single_type =
    {
        "synthetic flat single slot",
        NULL,
        0,
        WINRT_FLAG_FLAT,
        NULL,
        NULL,
        NULL,
        0,
        single_faces,
        ARRAY_SIZE( single_faces ),
    };
    struct test_kernel_flat_obj impl;
    struct test_kernel_flat_single single;
    void *slot_action = &impl.vt_action, *slot_info = &impl.vt_info;
    void *out = (void *)0xdeadbeef;
    ULONG count;
    IID *iids = NULL;
    HRESULT hr;

    impl.vt_action = &flat_vtbl_a;
    impl.vt_info = &flat_vtbl_b;
    winrt_obj_init_flat( &impl.core, &flat_type, &impl.vt_action );
    ok( impl.core.base == slot_action, "flat base %p, expected slot 0 %p.\n",
        impl.core.base, slot_action );

    /* canonical identity: slot 0 regardless of the arriving face */
    hr = winrt_obj_qi( &impl.core, slot_action, &IID_IUnknown, &out );
    ok( hr == S_OK && out == slot_action, "IUnknown from slot 0 got hr %#lx out %p.\n", hr, out );
    ok( impl.core.refs == 2, "QI left refs %ld.\n", impl.core.refs );
    winrt_obj_release( &impl.core );
    ok( impl.core.refs == 1, "release left refs %ld.\n", impl.core.refs );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_info, &IID_IUnknown, &out );
    ok( hr == S_OK && out == slot_action, "IUnknown from slot 1 got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &impl.core );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_action, &IID_IInspectable, &out );
    ok( hr == S_OK && out == slot_action, "IInspectable got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &impl.core );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_info, &IID_IAgileObject, &out );
    ok( hr == S_OK && out == slot_action, "IAgileObject got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &impl.core );

    /* flat face table serves the address of each raw vtbl slot */
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_action, &action_iid, &out );
    ok( hr == S_OK && out == slot_action, "action slot QI got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &impl.core );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_action, &info_iid, &out );
    ok( hr == S_OK && out == slot_info, "info slot QI got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &impl.core );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_info, &info_iid, &out );
    ok( hr == S_OK && out == slot_info, "info slot from slot 1 got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &impl.core );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, slot_action, &bogus_iid, &out );
    ok( hr == E_NOINTERFACE && !out, "unknown flat QI got hr %#lx out %p.\n", hr, out );
    ok( impl.core.refs == 1, "unknown QI changed refs to %ld.\n", impl.core.refs );

    hr = winrt_obj_qi( &impl.core, slot_action, &action_iid, NULL );
    ok( hr == E_POINTER, "NULL-out flat QI got hr %#lx.\n", hr );

    hr = winrt_obj_get_iids( &flat_type, &count, &iids );
    ok( hr == S_OK && count == 2 && iids, "flat GetIids got hr %#lx count %lu iids %p.\n",
        hr, count, iids );
    if (iids)
    {
        ok( IsEqualGUID( &iids[0], &action_iid ), "flat GetIids[0] mismatch.\n" );
        ok( IsEqualGUID( &iids[1], &info_iid ), "flat GetIids[1] mismatch.\n" );
        CoTaskMemFree( iids );
    }
    winrt_obj_release( &impl.core );
    ok( impl.core.refs == 0, "flat release left refs %ld.\n", impl.core.refs );

    /* single raw lpVtbl first-field object (no leading-slot pair) */
    single.lpVtbl = &flat_vtbl_a;
    winrt_obj_init_flat( &single.core, &single_type, &single.lpVtbl );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &single.core, &single.lpVtbl, &action_iid, &out );
    ok( hr == S_OK && out == &single.lpVtbl, "single raw QI got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &single.core );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &single.core, &single.lpVtbl, &IID_IUnknown, &out );
    ok( hr == S_OK && out == &single.lpVtbl, "single IUnknown got hr %#lx out %p.\n", hr, out );
    winrt_obj_release( &single.core );
    winrt_obj_release( &single.core );
    ok( single.core.refs == 0, "single release left refs %ld.\n", single.core.refs );
}

/* LAW 10 (FIXED singleton refs): WINRT_FLAG_FIXED keeps the historical
 * fixed-singleton contract AddRef() -> 2 / Release() -> 1 constant; neither
 * call changes core.refs and no destroy hook runs. */
static void test_kernel_fixed_singleton(void)
{
    static const GUID face_iid =
        { 0x2f6b1c34, 0x1f2d, 0x4a5c, { 0x8e, 0x7a, 0x10, 0xbc, 0x53, 0x11, 0x9d, 0xf2 } };
    static const GUID unknown_iid =
        { 0x6eea5a0c, 0x3d9d, 0x4f4e, { 0xa9, 0x8a, 0x0f, 0x52, 0x11, 0x44, 0xcd, 0x8e } };
    static const GUID *const reject_iids[] = { &IID_IReferenceTracker_wine };
    static const struct winrt_flat_face_entry flat_faces[] = { { &face_iid, 0 } };
    static const struct winrt_type fixed_type =
    {
        "Fixed.Singleton", NULL, 0,
        WINRT_FLAG_FLAT | WINRT_FLAG_AGILE | WINRT_FLAG_FIXED,
        NULL, NULL, reject_iids, ARRAY_SIZE(reject_iids),
        flat_faces, ARRAY_SIZE(flat_faces),
    };
    struct { const void *vtbl; struct winrt_obj core; } impl = { NULL };
    void *out;
    ULONG r1, r2;
    HRESULT hr;

    winrt_obj_init_flat_refs( &impl.core, &fixed_type, &impl.vtbl, 1 );
    ok( impl.core.refs == 1, "init refs %ld.\n", impl.core.refs );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &impl.vtbl, &IID_IUnknown, &out );
    ok( hr == S_OK && out == &impl.vtbl && impl.core.refs == 1,
        "fixed IUnknown QI hr %#lx out %p refs %ld.\n", hr, out, impl.core.refs );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &impl.vtbl, &IID_IInspectable, &out );
    ok( hr == S_OK && out == &impl.vtbl && impl.core.refs == 1,
        "fixed IInspectable QI hr %#lx out %p refs %ld.\n", hr, out, impl.core.refs );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &impl.vtbl, &IID_IAgileObject, &out );
    ok( hr == S_OK && out == &impl.vtbl && impl.core.refs == 1,
        "fixed IAgileObject QI hr %#lx out %p refs %ld.\n", hr, out, impl.core.refs );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &impl.vtbl, &face_iid, &out );
    ok( hr == S_OK && out == &impl.vtbl && impl.core.refs == 1,
        "fixed face QI hr %#lx out %p refs %ld.\n", hr, out, impl.core.refs );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &impl.vtbl, &IID_IReferenceTracker_wine, &out );
    ok( hr == E_NOINTERFACE && !out && impl.core.refs == 1,
        "fixed tracker QI hr %#lx out %p refs %ld.\n", hr, out, impl.core.refs );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &impl.core, &impl.vtbl, &unknown_iid, &out );
    ok( hr == E_NOINTERFACE && !out && impl.core.refs == 1,
        "fixed unknown QI hr %#lx out %p refs %ld.\n", hr, out, impl.core.refs );

    r1 = winrt_obj_addref( &impl.core );
    r2 = winrt_obj_addref( &impl.core );
    ok( r1 == 2 && r2 == 2 && impl.core.refs == 1,
        "fixed repeated AddRef %lu/%lu refs %ld.\n", r1, r2, impl.core.refs );
    r1 = winrt_obj_release( &impl.core );
    r2 = winrt_obj_release( &impl.core );
    ok( r1 == 1 && r2 == 1 && impl.core.refs == 1,
        "fixed repeated Release %lu/%lu refs %ld.\n", r1, r2, impl.core.refs );
}

/* L5 kernel contract: the caller-owned weak block clears target on the
 * object's last release; Resolve after death answers S_OK with *out = NULL
 * (never an error, never a dangling pointer), NULL out is E_POINTER and a
 * NULL weak reference resolves to S_OK/NULL. */
static void test_kernel_weak_resolve_after_death(void)
{
    static struct test_weakref_obj impl;
    static const struct winrt_type weak_type =
    {
        "synthetic weak death",
        NULL,
        0,
        0,
        NULL,
        test_weakref_destroy,
    };
    struct winrt_weakref weak = { &impl.blk };
    void *out = (void *)0xdeadbeef;
    HRESULT hr;

    winrt_obj_init( &impl.core, &weak_type );
    winrt_weak_block_init( &impl.blk, &impl.core );

    /* alive target: Resolve AddRefs and returns the object */
    hr = winrt_weakref_resolve( &weak, &out );
    ok( hr == S_OK, "Resolve (alive) got hr %#lx.\n", hr );
    ok( out == &impl.core, "Resolve (alive) got %p, expected %p.\n", out, &impl.core );
    ok( impl.core.refs == 2, "Resolve (alive) left refs %ld, expected 2.\n", impl.core.refs );

    winrt_obj_release( &impl.core );
    ok( impl.core.refs == 1, "release of resolved ref left refs %ld.\n", impl.core.refs );

    hr = winrt_weakref_resolve( &weak, NULL );
    ok( hr == E_POINTER, "Resolve NULL out got hr %#lx.\n", hr );

    out = (void *)0xdeadbeef;
    hr = winrt_weakref_resolve( NULL, &out );
    ok( hr == S_OK, "Resolve NULL weakref got hr %#lx.\n", hr );
    ok( out == NULL, "Resolve NULL weakref left out %p, expected NULL.\n", out );

    /* last release runs destroy, which clears the block target */
    winrt_obj_release( &impl.core );
    ok( impl.core.refs == 0, "final release left refs %ld.\n", impl.core.refs );
    ok( impl.blk.target == NULL, "final release left block target %p.\n", impl.blk.target );

    out = (void *)0xdeadbeef;
    hr = winrt_weakref_resolve( &weak, &out );
    ok( hr == S_OK, "Resolve (dead) got hr %#lx.\n", hr );
    ok( out == NULL, "Resolve (dead) left out %p, expected NULL.\n", out );

    hr = winrt_weak_get_reference( &impl.blk, NULL );
    ok( hr == E_POINTER, "GetReference NULL out got hr %#lx.\n", hr );

    winrt_weakref_release( &weak );
    ok( impl.blk.refs == 0, "weak release left block refs %ld.\n", impl.blk.refs );
}

/* L6 kernel contract: an unknown IID is E_NOINTERFACE with *out cleared,
 * never E_NOTIMPL; a rejected IID is declined before any arm; NULL out is
 * E_POINTER; known faces still resolve and bump the refcount. */
static void test_kernel_qi_unknown_fallthrough(void)
{
    static const GUID face_iid =
        { 0x11d4f6a8, 0x3a21, 0x4c8e, { 0x8b, 0x5f, 0x17, 0x0a, 0xc9, 0x62, 0x4e, 0xd3 } };
    static const GUID unknown_iid =
        { 0x5c7e0a91, 0x2b44, 0x4f6d, { 0x96, 0x18, 0x3d, 0xe7, 0x42, 0x8a, 0x50, 0xbf } };
    static int face_marker;
    static const struct winrt_face_entry faces[] = { { &face_iid, &face_marker } };
    static const GUID *const rejects[] = { &unknown_iid };
    static const struct winrt_type type =
    {
        "synthetic unknown QI", faces, ARRAY_SIZE( faces ), 0, NULL, NULL,
    };
    static const struct winrt_type reject_type =
    {
        "synthetic rejected QI", faces, ARRAY_SIZE( faces ), 0, NULL, NULL,
        rejects, ARRAY_SIZE( rejects ),
    };
    struct winrt_obj obj, rejected_obj;
    void *out;
    HRESULT hr;

    winrt_obj_init( &obj, &type );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &face_marker, &unknown_iid, &out );
    ok( hr == E_NOINTERFACE, "unknown QI got hr %#lx, expected E_NOINTERFACE.\n", hr );
    ok( hr != E_NOTIMPL, "unknown QI answered E_NOTIMPL.\n" );
    ok( out == NULL, "unknown QI left out %p, expected NULL.\n", out );
    ok( obj.refs == 1, "unknown QI changed refs to %ld.\n", obj.refs );

    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &obj, &face_marker, &face_iid, &out );
    ok( hr == S_OK && out == &face_marker, "face QI got hr %#lx out %p.\n", hr, out );
    ok( obj.refs == 2, "face QI left refs %ld, expected 2.\n", obj.refs );
    winrt_obj_release( &obj );
    ok( obj.refs == 1, "release after face QI left refs %ld.\n", obj.refs );

    hr = winrt_obj_qi( &obj, &face_marker, &face_iid, NULL );
    ok( hr == E_POINTER, "QI NULL out got hr %#lx.\n", hr );

    winrt_obj_init( &rejected_obj, &reject_type );
    out = (void *)0xdeadbeef;
    hr = winrt_obj_qi( &rejected_obj, &face_marker, &unknown_iid, &out );
    ok( hr == E_NOINTERFACE && out == NULL, "rejected QI got hr %#lx out %p.\n", hr, out );
    ok( rejected_obj.refs == 1, "rejected QI changed refs to %ld.\n", rejected_obj.refs );
}

/* L8 kernel contract: a non-constructible runtime class answers
 * CLASS_E_CLASSNOTAVAILABLE with *instance cleared on entry and no callback;
 * the NULL out pointer is rejected first. */
static void test_kernel_nonconstructible_activation(void)
{
    static const struct winrt_type nonconstructible_type =
    {
        "non-constructible contract",
        NULL,
        0,
        WINRT_FLAG_NONCONSTRUCTIBLE,
        NULL,
        NULL,
    };
    int owner_marker;
    void *instance = (void *)0xdeadbeef;
    HRESULT hr;

    ok( nonconstructible_type.flags & WINRT_FLAG_NONCONSTRUCTIBLE,
        "non-constructible type lost its flag.\n" );
    ok( !nonconstructible_type.activate, "non-constructible type unexpectedly has activate.\n" );

    hr = winrt_activate_instance( NULL, &owner_marker, NULL );
    ok( hr == E_POINTER, "NULL instance got hr %#lx.\n", hr );

    hr = winrt_activate_instance( NULL, &owner_marker, &instance );
    ok( hr == CLASS_E_CLASSNOTAVAILABLE, "non-constructible activation got hr %#lx.\n", hr );
    ok( instance == NULL, "non-constructible activation left instance %p.\n", instance );

    instance = (void *)0xdeadbeef;
    hr = winrt_activate_instance( nonconstructible_type.activate, &owner_marker, &instance );
    ok( hr == CLASS_E_CLASSNOTAVAILABLE, "type activation got hr %#lx.\n", hr );
    ok( instance == NULL, "type activation left instance %p.\n", instance );
}

START_TEST(enterprisedata)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK || hr == S_FALSE, "RoInitialize failed, hr %#lx\n", hr );

    test_protection_policy_manager_statics();
    test_winrt_get_iids_rejects_excluded();
    test_protection_policy_manager_get_iids();
    test_get_runtime_class_name_owned_hstring();
    test_qi_canonical_identity();
    test_get_trust_level_base_trust();
    test_weak_refs_independent_of_agility();
    test_kernel_weak_resolve_after_death();
    test_kernel_qi_unknown_fallthrough();
    test_kernel_vector_e_bounds_clears_out();
    test_kernel_deferred_fire_async();
    test_kernel_event_null_sentinel();
    test_kernel_activate_null_out();
    test_kernel_nonconstructible_activation();
    test_kernel_tracker_face_arm();
    test_kernel_flat_leading_slots();
    test_kernel_fixed_singleton();

    RoUninitialize();
}
