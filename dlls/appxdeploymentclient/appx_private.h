/* WinRT Windows.Management.Deployment & Package internal definitions
 *
 * Copyright (C) 2023 Mohamad Al-Jaf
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

#ifndef __WINE_APPX_PRIVATE_H
#define __WINE_APPX_PRIVATE_H

#include "private.h"
#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"

#include <stdio.h>
#include <stdlib.h>

#include "winreg.h"
#include "objbase.h"
#include "ole2.h"
#include "appmodel.h"
#include "weakreference.h"
#include <xmllite.h>

#ifndef E_NOT_FOUND
#define E_NOT_FOUND MAKE_HRESULT( SEVERITY_ERROR, 0x87, 0x490 ) /* 0x80070490 */
#endif

#define APPMODEL_PACKAGES_KEY L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppModel\\Packages"
#define MAX_RECORDS 256

LONG WINAPI PackageFamilyNameFromFullName( const WCHAR *full_name, UINT32 *length, WCHAR *family_name );
extern BOOL appx_derive_publisher_id( const WCHAR *publisher, WCHAR *out, DWORD cch );

struct package_record
{
    WCHAR full_name[PACKAGE_FULL_NAME_MAX_LENGTH + 1];
    WCHAR family_name[256];
    WCHAR path[512];
    BOOL framework;
};

struct package
{
    IPackage IPackage_iface;
    IPackage2 IPackage2_iface;
    IPackage3 IPackage3_iface;
    const void **IPackage4_vtbl;
    IPackageId IPackageId_iface;
    IStorageFolder IStorageFolder_iface;
    IStorageItem IStorageItem_iface;
    LONG ref;
    struct package_record rec;
};

struct registration
{
    struct package_record records[MAX_RECORDS];
    ULONG count;
};

/* package.c */
HRESULT package_create( const struct package_record *rec, struct package **ret );
HRESULT package_collection_create( struct package **items, ULONG count, IIterable_Package **ret );
HRESULT create_package_vectorview( struct package **items, ULONG count, IVectorView_Package **value );
HRESULT create_empty_vectorview_async( void **operation );

/* package_depgraph.c */
void split_full_name( const WCHAR *full, WCHAR *name, DWORD cch_name,
                      PackageVersion *version, ProcessorArchitecture *arch,
                      WCHAR *publisher, DWORD cch_publisher );
ULONG depgraph_read_dependencies( const WCHAR *full_name, struct package **items, ULONG max );
void registration_read( struct registration *reg, const WCHAR *family, const WCHAR *name,
                        const WCHAR *publisher );

/* package_query.c */
BOOL query_reg_sz( HKEY hkey, const WCHAR *name, WCHAR *out, DWORD cch );
void collect_extra_appmodel_packages( struct registration *reg, const WCHAR *family,
                                      const WCHAR *name, const WCHAR *publisher );
HRESULT find_package_by_full_name( const WCHAR *full_name, IPackage **package );
HRESULT WINAPI package_manager_FindPackages( IPackageManager *iface, IIterable_Package **packages );
HRESULT WINAPI package_manager_FindPackagesByUserSecurityId( IPackageManager *iface, HSTRING sid,
                                                             IIterable_Package **packages );
HRESULT WINAPI package_manager_FindPackagesByNamePublisher( IPackageManager *iface, HSTRING name, HSTRING publisher,
                                                            IIterable_Package **packages );
HRESULT WINAPI package_manager_FindPackagesByUserSecurityIdNamePublisher( IPackageManager *iface, HSTRING sid,
                                                                          HSTRING name, HSTRING publisher,
                                                                          IIterable_Package **packages );
HRESULT WINAPI package_manager_FindUsers( IPackageManager *iface, HSTRING name,
                                          IIterable_PackageUserInformation **users );
HRESULT WINAPI package_manager_FindPackageByPackageFullName( IPackageManager *iface, HSTRING name, IPackage **package );
HRESULT WINAPI package_manager_FindPackagesByPackageFamilyName( IPackageManager *iface, HSTRING family_name,
                                                                IIterable_Package **packages );
HRESULT WINAPI package_manager_FindPackagesByUserSecurityIdPackageFamilyName( IPackageManager *iface, HSTRING sid,
                                                                              HSTRING family_name,
                                                                              IIterable_Package **packages );
HRESULT WINAPI package_manager_FindPackageByUserSecurityIdPackageFullName( IPackageManager *iface, HSTRING sid,
                                                                           HSTRING name, IPackage **package );
HRESULT WINAPI package_manager2_FindPackagesWithPackageTypes( IPackageManager2 *iface, PackageTypes types,
                                                                IIterable_Package **packages );
HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdWithPackageTypes( IPackageManager2 *iface, HSTRING sid,
                                                                                PackageTypes types,
                                                                                IIterable_Package **packages );
HRESULT WINAPI package_manager2_FindPackagesByNamePublisherWithPackageTypes( IPackageManager2 *iface, HSTRING name,
                                                                             HSTRING publisher, PackageTypes types,
                                                                             IIterable_Package **packages );
HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdNamePublisherWithPackageTypes( IPackageManager2 *iface,
                                                                                           HSTRING sid, HSTRING name,
                                                                                           HSTRING publisher,
                                                                                           PackageTypes types,
                                                                                           IIterable_Package **packages );
HRESULT WINAPI package_manager2_FindPackagesByPackageFamilyNameWithPackageTypes( IPackageManager2 *iface,
                                                                                   HSTRING family_name,
                                                                                   PackageTypes types,
                                                                                   IIterable_Package **packages );
HRESULT WINAPI package_manager2_FindPackagesByUserSecurityIdPackageFamilyNameWithPackageTypes( IPackageManager2 *iface,
                                                                                                 HSTRING sid,
                                                                                                 HSTRING family_name,
                                                                                                 PackageTypes types,
                                                                                                 IIterable_Package **packages );

/* package_catalog.c */
enum package_catalog_event_type
{
    PACKAGE_CATALOG_EVENT_STAGING,
    PACKAGE_CATALOG_EVENT_INSTALLING,
    PACKAGE_CATALOG_EVENT_UPDATING,
    PACKAGE_CATALOG_EVENT_UNINSTALLING,
    PACKAGE_CATALOG_EVENT_STATUS_CHANGED,
    PACKAGE_CATALOG_EVENT_CONTENT_GROUP_STAGING,
};

void package_catalog_notify( enum package_catalog_event_type event_type,
                             IPackage *package, IPackage *source_package, HRESULT error_code );

#endif
