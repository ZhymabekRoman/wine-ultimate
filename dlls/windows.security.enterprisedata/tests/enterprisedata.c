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
        ok( hr == S_OK, "round %u: GetIids got hr %#lx.\n", round, hr );
        if (hr != S_OK) break;
        ok( count == ARRAY_SIZE( served ), "round %u: count %lu.\n", round, count );
        for (i = 0; i < count && i < ARRAY_SIZE( served ); i++)
            ok( IsEqualGUID( &iids[i], served[i] ), "round %u: iid %u mismatch.\n", round, i );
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

    RoUninitialize();
}
