/* WinRT Windows.Media.SpeechRecognition implementation
 *
 * Copyright 2022 Bernhard Kölbl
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

#include "private.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(speech);

/*
 *
 * SpeechRecognitionListConstraint
 *
 */

static const struct winrt_type list_constraint_type;

struct list_constraint
{
    ISpeechRecognitionListConstraint ISpeechRecognitionListConstraint_iface;
    ISpeechRecognitionConstraint ISpeechRecognitionConstraint_iface;
    struct winrt_obj core;

    BOOLEAN enabled;
    IVector_HSTRING *commands;
};

static void WINAPI list_constraint_destroy( struct winrt_obj *obj )
{
    struct list_constraint *impl = CONTAINING_RECORD( obj, struct list_constraint, core );

    IVector_HSTRING_Release(impl->commands);
    free(impl);
}

/*
 *
 * ISpeechRecognitionListConstraint
 *
 */

static inline struct list_constraint *impl_from_ISpeechRecognitionListConstraint( ISpeechRecognitionListConstraint *iface )
{
    return CONTAINING_RECORD(iface, struct list_constraint, ISpeechRecognitionListConstraint_iface);
}

static HRESULT WINAPI list_constraint_QueryInterface( ISpeechRecognitionListConstraint *iface, REFIID iid, void **out )
{
    struct list_constraint *impl = impl_from_ISpeechRecognitionListConstraint(iface);

    TRACE("iface %p, iid %s, out %p.\n", iface, debugstr_guid(iid), out);

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI list_constraint_AddRef( ISpeechRecognitionListConstraint *iface )
{
    struct list_constraint *impl = impl_from_ISpeechRecognitionListConstraint(iface);
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG WINAPI list_constraint_Release( ISpeechRecognitionListConstraint *iface )
{
    struct list_constraint *impl = impl_from_ISpeechRecognitionListConstraint(iface);
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT WINAPI list_constraint_GetIids( ISpeechRecognitionListConstraint *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &list_constraint_type, iid_count, iids );
}

static HRESULT WINAPI list_constraint_GetRuntimeClassName( ISpeechRecognitionListConstraint *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Media.SpeechRecognition.SpeechRecognitionListConstraint";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI list_constraint_GetTrustLevel( ISpeechRecognitionListConstraint *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI list_constraint_get_Commands(  ISpeechRecognitionListConstraint *iface, IVector_HSTRING **value )
{
    struct list_constraint *impl = impl_from_ISpeechRecognitionListConstraint(iface);
    IIterable_HSTRING *iterable;
    HRESULT hr;

    TRACE("iface %p, value %p.\n", iface, value);

    hr = IVector_HSTRING_QueryInterface(impl->commands, &IID_IIterable_HSTRING, (void **)&iterable);
    if (FAILED(hr)) return hr;

    hr = vector_hstring_create_copy(iterable, value);
    IIterable_HSTRING_Release(iterable);

    return hr;
}

static const struct ISpeechRecognitionListConstraintVtbl speech_recognition_list_constraint_vtbl =
{
    /* IUnknown methods */
    list_constraint_QueryInterface,
    list_constraint_AddRef,
    list_constraint_Release,
    /* IInspectable methods */
    list_constraint_GetIids,
    list_constraint_GetRuntimeClassName,
    list_constraint_GetTrustLevel,
    /* ISpeechRecognitionListConstraint methods */
    list_constraint_get_Commands,
};

static const struct winrt_flat_face_entry list_constraint_faces[] =
{
    { &IID_ISpeechRecognitionListConstraint, offsetof( struct list_constraint, ISpeechRecognitionListConstraint_iface ) },
    { &IID_ISpeechRecognitionConstraint, offsetof( struct list_constraint, ISpeechRecognitionConstraint_iface ) },
};
static const struct winrt_type list_constraint_type =
{
    "Windows.Media.SpeechRecognition.SpeechRecognitionListConstraint",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, list_constraint_destroy, NULL, 0,
    list_constraint_faces, ARRAY_SIZE( list_constraint_faces ),
};

/*
 *
 * ISpeechRecognitionConstraint
 *
 */

DEFINE_IINSPECTABLE(constraint, ISpeechRecognitionConstraint, struct list_constraint, ISpeechRecognitionListConstraint_iface)

static HRESULT WINAPI constraint_get_IsEnabled( ISpeechRecognitionConstraint *iface, BOOLEAN *value )
{
    struct list_constraint *impl = impl_from_ISpeechRecognitionConstraint(iface);
    TRACE("iface %p, value %p.\n", iface, value);
    *value = impl->enabled;
    return S_OK;
}

static HRESULT WINAPI constraint_put_IsEnabled( ISpeechRecognitionConstraint *iface, BOOLEAN value )
{
    struct list_constraint *impl = impl_from_ISpeechRecognitionConstraint(iface);
    TRACE("iface %p, value %u.\n", iface, value);
    impl->enabled = value;
    return S_OK;
}

static HRESULT WINAPI constraint_get_Tag( ISpeechRecognitionConstraint *iface, HSTRING *value )
{
    FIXME("iface %p, value %p stub!\n", iface, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI constraint_put_Tag( ISpeechRecognitionConstraint *iface, HSTRING value )
{
    FIXME("iface %p, value %p stub!\n", iface, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI constraint_get_Type( ISpeechRecognitionConstraint *iface, SpeechRecognitionConstraintType *value )
{
    FIXME("iface %p, value %p stub!\n", iface, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI constraint_get_Probability( ISpeechRecognitionConstraint *iface, SpeechRecognitionConstraintProbability *value )
{
    FIXME("iface %p, value %p stub!\n", iface, value);
    return E_NOTIMPL;
}

static HRESULT WINAPI constraint_put_Probability( ISpeechRecognitionConstraint *iface, SpeechRecognitionConstraintProbability value )
{
    FIXME("iface %p, value %u stub!\n", iface, value);
    return E_NOTIMPL;
}

static const struct ISpeechRecognitionConstraintVtbl speech_recognition_constraint_vtbl =
{
    /* IUnknown methods */
    constraint_QueryInterface,
    constraint_AddRef,
    constraint_Release,
    /* IInspectable methods */
    constraint_GetIids,
    constraint_GetRuntimeClassName,
    constraint_GetTrustLevel,
    /* ISpeechRecognitionConstraint methods */
    constraint_get_IsEnabled,
    constraint_put_IsEnabled,
    constraint_get_Tag,
    constraint_put_Tag,
    constraint_get_Type,
    constraint_get_Probability,
    constraint_put_Probability,
};

/*
 *
 * Statics for SpeechRecognitionListConstraint
 *
 */

static const struct winrt_type listconstraint_statics_type;

struct listconstraint_statics
{
    IActivationFactory IActivationFactory_iface;
    ISpeechRecognitionListConstraintFactory ISpeechRecognitionListConstraintFactory_iface;
    struct winrt_obj core;
};

/*
 *
 * IActivationFactory
 *
 */

static inline struct listconstraint_statics *impl_from_IActivationFactory( IActivationFactory *iface )
{
    return CONTAINING_RECORD(iface, struct listconstraint_statics, IActivationFactory_iface);
}

static HRESULT WINAPI factory_QueryInterface( IActivationFactory *iface, REFIID iid, void **out )
{
    struct listconstraint_statics *impl = impl_from_IActivationFactory(iface);

    TRACE("iface %p, iid %s, out %p stub!\n", iface, debugstr_guid(iid), out);

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI factory_AddRef( IActivationFactory *iface )
{
    struct listconstraint_statics *impl = impl_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_addref( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static ULONG WINAPI factory_Release( IActivationFactory *iface )
{
    struct listconstraint_statics *impl = impl_from_IActivationFactory(iface);
    ULONG ref = winrt_obj_release( &impl->core );
    TRACE("iface %p, ref %lu.\n", iface, ref);
    return ref;
}

static HRESULT WINAPI factory_GetIids( IActivationFactory *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &listconstraint_statics_type, iid_count, iids );
}

static HRESULT WINAPI factory_GetRuntimeClassName( IActivationFactory *iface, HSTRING *class_name )
{
    static const WCHAR name[] = L"Windows.Media.SpeechRecognition.SpeechRecognitionListConstraint";

    return WindowsCreateString( name, ARRAY_SIZE( name ) - 1, class_name );
}

static HRESULT WINAPI factory_GetTrustLevel( IActivationFactory *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static HRESULT WINAPI factory_ActivateInstance( IActivationFactory *iface, IInspectable **instance )
{
    TRACE("iface %p, instance %p\n", iface, instance);
    return E_NOTIMPL;
}

static const struct IActivationFactoryVtbl activation_factory_vtbl =
{
    /* IUnknown methods */
    factory_QueryInterface,
    factory_AddRef,
    factory_Release,
    /* IInspectable methods */
    factory_GetIids,
    factory_GetRuntimeClassName,
    factory_GetTrustLevel,
    /* IActivationFactory methods */
    factory_ActivateInstance,
};

static const struct winrt_flat_face_entry listconstraint_statics_faces[] =
{
    { &IID_IActivationFactory, offsetof( struct listconstraint_statics, IActivationFactory_iface ) },
    { &IID_ISpeechRecognitionListConstraintFactory, offsetof( struct listconstraint_statics, ISpeechRecognitionListConstraintFactory_iface ) },
};
static const struct winrt_type listconstraint_statics_type =
{
    "Windows.Media.SpeechRecognition.SpeechRecognitionListConstraint",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, NULL, NULL, 0,
    listconstraint_statics_faces, ARRAY_SIZE( listconstraint_statics_faces ),
};

/*
 *
 * ISpeechRecognitionListConstraintFactory
 *
 */

DEFINE_IINSPECTABLE(constraint_factory, ISpeechRecognitionListConstraintFactory, struct listconstraint_statics, IActivationFactory_iface)

static HRESULT WINAPI constraint_factory_Create( ISpeechRecognitionListConstraintFactory *iface,
                                                 IIterable_HSTRING *commands,
                                                 ISpeechRecognitionListConstraint** listconstraint )
{
    TRACE("iface %p, commands %p, listconstraint %p.\n", iface, commands, listconstraint);
    return ISpeechRecognitionListConstraintFactory_CreateWithTag(iface, commands, NULL, listconstraint);
}

static HRESULT WINAPI constraint_factory_CreateWithTag( ISpeechRecognitionListConstraintFactory *iface,
                                                        IIterable_HSTRING *commands,
                                                        HSTRING tag,
                                                        ISpeechRecognitionListConstraint** listconstraint )
{
    struct list_constraint *impl;
    HRESULT hr;

    TRACE("iface %p, commands %p, tag %p, listconstraint %p.\n", iface, commands, tag, listconstraint);

    *listconstraint = NULL;

    if (!commands)
        return E_POINTER;

    if (!(impl = calloc(1, sizeof(*impl)))) return E_OUTOFMEMORY;
    if (FAILED(hr = vector_hstring_create_copy(commands, &impl->commands))) goto error;

    impl->ISpeechRecognitionListConstraint_iface.lpVtbl = &speech_recognition_list_constraint_vtbl;
    impl->ISpeechRecognitionConstraint_iface.lpVtbl = &speech_recognition_constraint_vtbl;
    winrt_obj_init_flat( &impl->core, &list_constraint_type, &impl->ISpeechRecognitionListConstraint_iface );

    TRACE("created SpeechRecognitionListConstraint %p.\n", impl);

    *listconstraint = &impl->ISpeechRecognitionListConstraint_iface;
    return S_OK;

error:
    if (impl->commands) IVector_HSTRING_Release(impl->commands);
    free(impl);
    return hr;
}

static const struct ISpeechRecognitionListConstraintFactoryVtbl speech_recognition_list_constraint_factory_vtbl =
{
    /* IUnknown methods */
    constraint_factory_QueryInterface,
    constraint_factory_AddRef,
    constraint_factory_Release,
    /* IInspectable methods */
    constraint_factory_GetIids,
    constraint_factory_GetRuntimeClassName,
    constraint_factory_GetTrustLevel,
    /* ISpeechRecognitionListConstraintFactory methods */
    constraint_factory_Create,
    constraint_factory_CreateWithTag,
};

/*
 *
 * ActivationFactory instances
 *
 */

static struct listconstraint_statics listconstraint_statics =
{
    .IActivationFactory_iface = {&activation_factory_vtbl},
    .ISpeechRecognitionListConstraintFactory_iface = {&speech_recognition_list_constraint_factory_vtbl},
};

void listconstraint_object_init( void )
{
    winrt_obj_init_flat( &listconstraint_statics.core, &listconstraint_statics_type,
                         &listconstraint_statics.IActivationFactory_iface );
}

IActivationFactory *listconstraint_factory  = &listconstraint_statics.IActivationFactory_iface;
