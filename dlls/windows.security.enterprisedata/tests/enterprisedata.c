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

START_TEST(enterprisedata)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK || hr == S_FALSE, "RoInitialize failed, hr %#lx\n", hr );

    test_protection_policy_manager_statics();

    RoUninitialize();
}
