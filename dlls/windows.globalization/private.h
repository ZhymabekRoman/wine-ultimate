/* WinRT Windows.Globalization implementation
 *
 * Copyright 2021 Rémi Bernon for CodeWeavers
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
#include <stddef.h>

#include "windef.h"
#include "winbase.h"

#define COBJMACROS
#include "winstring.h"
#include "activation.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#define WIDL_using_Windows_Foundation_Numerics
#include "windows.foundation.h"

#define WIDL_using_Windows_Globalization
#define WIDL_using_Windows_System_UserProfile
#include "windows.globalization.h"
#include "windows.system.userprofile.h"

extern IActivationFactory *geographic_region_factory;
extern IActivationFactory *calendar_factory;
extern IActivationFactory *userprofile_preferences_factory;
extern IActivationFactory *language_activation_factory;
extern IActivationFactory *font_group_factory;
extern IActivationFactory *character_groupings_factory;

/* winrt_object kernel init for migrated static factory objects (called from DllMain). */
extern void calendar_object_init(void);
extern void geographic_region_object_init(void);
extern void userprofile_object_init(void);
extern void language_factory_object_init(void);
extern void application_languages_object_init(void);
extern IActivationFactory *application_languages_factory;
extern IActivationFactory *decimal_formatter_factory;
extern IActivationFactory *currency_formatter_factory;
extern IActivationFactory *percent_formatter_factory;
extern IActivationFactory *permille_formatter_factory;
extern IActivationFactory *calendar_identifiers_factory;
extern IActivationFactory *clock_identifiers_factory;
extern IActivationFactory *datetime_formatter_factory;
extern IActivationFactory *increment_rounder_factory;
extern IActivationFactory *significant_digits_rounder_factory;
extern const GUID IID_IReferenceTrackerTarget_glob;
extern const GUID IID_IReferenceTracker_glob;
/* combase's shared {11d3b13a} CoreRT projection tracker face (IUnknown 3 +
 * IReferenceTracker 3 + IApplicationDataContainerMethods 2 + IPropertyValue 3,
 * slots 5-10 method records).  type/count seed the IPropertyValue answers for
 * the projected object (String/length for HSTRINGs, IndicativeUnknown/size for
 * vector views — app-metadata PropertyValueType values). */
#define GLOB_PROPERTY_TYPE_STRING 12
#define GLOB_PROPERTY_TYPE_INDICATIVE_UNKNOWN 20
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );
HRESULT hstring_vector_create(HSTRING *values, SIZE_T count, IVectorView_HSTRING **out);
void hstring_vector_release(IVectorView_HSTRING *iface); /* Mda face-aware: Release = face entry 6 */
IVectorView_HSTRING *hstring_vector_com_iface(IVectorView_HSTRING *face);
HSTRING hstring_rcw_unwrap(HSTRING s); /* projected-string RCW -> plain HSTRING, passthrough */

#include "wine/debug.h"
#include "wine/winrt_tracker_face.h"
#include "wine/winrt_object.h"
#include "wine/list.h"

#define DEFINE_IINSPECTABLE_( pfx, iface_type, impl_type, impl_from, iface_mem, expr )             \
    static inline impl_type *impl_from( iface_type *iface )                                        \
    {                                                                                              \
        return CONTAINING_RECORD( iface, impl_type, iface_mem );                                   \
    }                                                                                              \
    static HRESULT WINAPI pfx##_QueryInterface( iface_type *iface, REFIID iid, void **out )        \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_QueryInterface( (IInspectable *)(expr), iid, out );                    \
    }                                                                                              \
    static ULONG WINAPI pfx##_AddRef( iface_type *iface )                                          \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_AddRef( (IInspectable *)(expr) );                                      \
    }                                                                                              \
    static ULONG WINAPI pfx##_Release( iface_type *iface )                                         \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_Release( (IInspectable *)(expr) );                                     \
    }                                                                                              \
    static HRESULT WINAPI pfx##_GetIids( iface_type *iface, ULONG *iid_count, IID **iids )         \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_GetIids( (IInspectable *)(expr), iid_count, iids );                    \
    }                                                                                              \
    static HRESULT WINAPI pfx##_GetRuntimeClassName( iface_type *iface, HSTRING *class_name )      \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_GetRuntimeClassName( (IInspectable *)(expr), class_name );             \
    }                                                                                              \
    static HRESULT WINAPI pfx##_GetTrustLevel( iface_type *iface, TrustLevel *trust_level )        \
    {                                                                                              \
        impl_type *impl = impl_from( iface );                                                      \
        return IInspectable_GetTrustLevel( (IInspectable *)(expr), trust_level );                  \
    }
#define DEFINE_IINSPECTABLE( pfx, iface_type, impl_type, base_iface )                              \
    DEFINE_IINSPECTABLE_( pfx, iface_type, impl_type, impl_from_##iface_type, iface_type##_iface, &impl->base_iface )
#define DEFINE_IINSPECTABLE_OUTER( pfx, iface_type, impl_type, outer_iface )                       \
    DEFINE_IINSPECTABLE_( pfx, iface_type, impl_type, impl_from_##iface_type, iface_type##_iface, impl->outer_iface )
