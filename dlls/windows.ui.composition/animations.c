/* WinRT Windows.UI.Composition composition objects implementation: animations,
 * easing functions, clips, brushes, targets, surfaces, graphics devices and batches
 *
 * Copyright 2026 wine-ultimate contributors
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

WINE_DEFAULT_DEBUG_CHANNEL(composition);


/*
 * ICompositionAnimation methods, shared by the keyframe and expression
 * animation roots. Animation parameters are accepted and discarded: there is
 * no animation engine, the objects exist to keep the WinAppSDK render path
 * from failing.
 */
#define COMP_ANIM_METHODS( pfx )                                                                   \
    static HRESULT WINAPI pfx##_ClearAllParameters( struct ICompositionAnimation *iface )          \
    {                                                                                              \
        TRACE( "iface %p stub!\n", iface );                                                        \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_ClearParameter( struct ICompositionAnimation *iface, HSTRING key ) \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetColorParameter( struct ICompositionAnimation *iface,            \
            HSTRING key, Color value )                                                             \
    {                                                                                              \
        TRACE( "iface %p, key %s, value %08x stub!\n", iface, debugstr_hstring( key ),             \
                *(const UINT32 *)&value );                                                         \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetMatrix3x2Parameter( struct ICompositionAnimation *iface,        \
            HSTRING key, Matrix3x2 value )                                                         \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetMatrix4x4Parameter( struct ICompositionAnimation *iface,        \
            HSTRING key, Matrix4x4 value )                                                         \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetQuaternionParameter( struct ICompositionAnimation *iface,       \
            HSTRING key, Quaternion value )                                                        \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetReferenceParameter( struct ICompositionAnimation *iface,        \
            HSTRING key, struct ICompositionObject *object )                                       \
    {                                                                                              \
        TRACE( "iface %p, key %s, object %p stub!\n", iface, debugstr_hstring( key ), object );    \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetScalarParameter( struct ICompositionAnimation *iface,           \
            HSTRING key, FLOAT value )                                                             \
    {                                                                                              \
        TRACE( "iface %p, key %s, value %g stub!\n", iface, debugstr_hstring( key ), value );      \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetVector2Parameter( struct ICompositionAnimation *iface,          \
            HSTRING key, Vector2 value )                                                           \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetVector3Parameter( struct ICompositionAnimation *iface,          \
            HSTRING key, Vector3 value )                                                           \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }                                                                                              \
    static HRESULT WINAPI pfx##_SetVector4Parameter( struct ICompositionAnimation *iface,          \
            HSTRING key, Vector4 value )                                                           \
    {                                                                                              \
        TRACE( "iface %p, key %s stub!\n", iface, debugstr_hstring( key ) );                       \
        return S_OK;                                                                               \
    }

/*
 * Keyframe animations.
 */

static const GUID IID_IKeyFrameAnimation_local =
    { 0x126e7f22, 0x3ae9, 0x4540, { 0x9a, 0x8a, 0xde, 0xae, 0x8a, 0x4a, 0x4a, 0x84 } };
static const GUID IID_IKeyFrameAnimation2_local =
    { 0x369b603e, 0xa80f, 0x4948, { 0x93, 0xe3, 0xed, 0x23, 0xfb, 0x38, 0xc6, 0xcb } };
static const GUID IID_IKeyFrameAnimation3_local =
    { 0xd51e030d, 0x7da4, 0x4bd7, { 0xbc, 0x2d, 0xf4, 0x51, 0x75, 0x29, 0xf4, 0x3a } };
static const GUID IID_IKeyFrameAnimation4_local =
    { 0x464c4c2c, 0x1caa, 0x4061, { 0x9b, 0x40, 0xe1, 0x3f, 0xde, 0x15, 0x03, 0xca } };
static const GUID IID_IKeyFrameAnimation5_local =
    { 0x770137be, 0x76bc, 0x4e23, { 0xbf, 0xed, 0xfe, 0x9c, 0xc2, 0x0f, 0x6e, 0xc9 } };
static const GUID IID_IKeyFrameAnimation6_local =
    { 0xf4b488bb, 0x2940, 0x4ec0, { 0xa4, 0x1a, 0xeb, 0x6d, 0x80, 0x1a, 0x2f, 0x18 } };
static const GUID IID_IKeyFrameAnimation7_local =
    { 0x845bf0b4, 0xd8de, 0x462f, { 0x87, 0x53, 0xc8, 0x0d, 0x43, 0xc6, 0xff, 0x5a } };

static const GUID IID_IPathKeyFrameAnimation_local =
    { 0x9d0d18c9, 0x1576, 0x4b3f, { 0xbe, 0x60, 0x1d, 0x50, 0x31, 0xf5, 0xe7, 0x1b } };
static const GUID IID_IBooleanKeyFrameAnimation_local =
    { 0x95e23a08, 0xd1f4, 0x4972, { 0x97, 0x70, 0x3e, 0xfe, 0x68, 0xd8, 0x2e, 0x14 } };

static const GUID IID_IKeyFrameAnimation_WinUI =
    { 0x5a8f57f0, 0xf059, 0x5b47, { 0xb3, 0x08, 0xc4, 0xc8, 0x0f, 0xc7, 0x12, 0x48 } };
static const GUID IID_ICompositionAnimation_WinUI =
    { 0xa829ccc8, 0x6fde, 0x5b90, { 0xad, 0x37, 0xef, 0xd3, 0x07, 0xe1, 0xb6, 0x31 } };
static const GUID IID_ICompositionAnimation_WinUI_anim =
    { 0xc4101447, 0xdfe4, 0x597f, { 0xb5, 0xbc, 0x96, 0x44, 0x3f, 0x5d, 0x18, 0xa1 } };
static const GUID IID_ICompositionAnimation2_WinUI =
    { 0x0926eb58, 0x8965, 0x5c74, { 0xbd, 0xac, 0x85, 0x2e, 0xbb, 0x5e, 0x85, 0x42 } };
static const GUID IID_ICompositionAnimationBase_WinUI =
    { 0xa77c0e5a, 0xf059, 0x4e85, { 0xbc, 0xef, 0xc0, 0x68, 0x69, 0x4c, 0xec, 0x78 } };
static const GUID IID_ICompositionEasingFunction_WinUI =
    { 0x8e1ecd0d, 0x57d8, 0x5bc9, { 0x9b, 0xcd, 0xe4, 0x3d, 0x0d, 0xd7, 0x33, 0xc4 } };
static const GUID IID_ICompositionObject_WinUI =
    { 0x0e583d49, 0xfb5e, 0x5481, { 0xa4, 0x26, 0xd3, 0xc4, 0x1e, 0x05, 0x9a, 0x5a } };
static const GUID IID_ICompositionObject2_local =
    { 0x3052b611, 0x56c3, 0x4c3e, { 0x8b, 0xf3, 0xf6, 0xe1, 0xad, 0x47, 0x3f, 0x06 } };

static inline struct keyframe_animation *impl_from_ICompositionAnimation( struct ICompositionAnimation *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, ICompositionAnimation_iface );
}

#define KEYFRAME_COMMON_FACES                                                                     \
    { &IID_ICompositionAnimation, offsetof( struct keyframe_animation, ICompositionAnimation_iface ) }, \
    { &IID_ICompositionAnimation_WinUI, offsetof( struct keyframe_animation, ICompositionAnimation_iface ) }, \
    { &IID_ICompositionAnimationBase, offsetof( struct keyframe_animation, ICompositionAnimationBase_iface ) }, \
    { &IID_ICompositionAnimationBase_WinUI, offsetof( struct keyframe_animation, ICompositionAnimationBase_iface ) }, \
    { &IID_IKeyFrameAnimation_local, offsetof( struct keyframe_animation, IKeyFrameAnimation_iface ) }, \
    { &IID_IKeyFrameAnimation4_local, offsetof( struct keyframe_animation, IKeyFrameAnimation_iface ) }, \
    { &IID_IKeyFrameAnimation_WinUI, offsetof( struct keyframe_animation, IKeyFrameAnimation_iface ) }, \
    { &IID_IKeyFrameAnimation2_local, offsetof( struct keyframe_animation, IKeyFrameAnimation2_iface ) }, \
    { &IID_ICompositionAnimation2_WinUI, offsetof( struct keyframe_animation, IKeyFrameAnimation2_iface ) }, \
    { &IID_ICompositionAnimation_WinUI_anim, offsetof( struct keyframe_animation, IKeyFrameAnimation2_iface ) }, \
    { &IID_IKeyFrameAnimation3_local, offsetof( struct keyframe_animation, IKeyFrameAnimation3_iface ) }, \
    { &IID_IKeyFrameAnimation5_local, offsetof( struct keyframe_animation, IKeyFrameAnimation6_iface ) }, \
    { &IID_IKeyFrameAnimation6_local, offsetof( struct keyframe_animation, IKeyFrameAnimation6_iface ) }, \
    { &IID_IKeyFrameAnimation7_local, offsetof( struct keyframe_animation, IKeyFrameAnimation6_iface ) }, \
    { &IID_ICompositionObject, offsetof( struct keyframe_animation, ICompositionObject_iface ) }, \
    { &IID_ICompositionObject_WinUI, offsetof( struct keyframe_animation, ICompositionObject_iface ) }, \
    { &IID_IClosable, offsetof( struct keyframe_animation, IClosable_iface ) }

static void WINAPI keyframe_destroy( struct winrt_obj *obj );
static const struct winrt_flat_face_entry keyframe_color_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IColorKeyFrameAnimation, offsetof( struct keyframe_animation, IColorKeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_scalar_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IScalarKeyFrameAnimation, offsetof( struct keyframe_animation, IScalarKeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_vector2_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IVector2KeyFrameAnimation, offsetof( struct keyframe_animation, IVector2KeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_vector3_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IVector3KeyFrameAnimation, offsetof( struct keyframe_animation, IVector3KeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_vector4_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IVector4KeyFrameAnimation, offsetof( struct keyframe_animation, IVector4KeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_quaternion_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IQuaternionKeyFrameAnimation, offsetof( struct keyframe_animation, IQuaternionKeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_path_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IPathKeyFrameAnimation_local, offsetof( struct keyframe_animation, IPathKeyFrameAnimation_iface ) },
};
static const struct winrt_flat_face_entry keyframe_boolean_faces[] =
{
    KEYFRAME_COMMON_FACES,
    { &IID_IBooleanKeyFrameAnimation_local, offsetof( struct keyframe_animation, IBooleanKeyFrameAnimation_iface ) },
};
static const struct winrt_type keyframe_color_type =
{
    "Windows.UI.Composition.ColorKeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_color_faces, ARRAY_SIZE( keyframe_color_faces ),
};
static const struct winrt_type keyframe_scalar_type =
{
    "Windows.UI.Composition.ScalarKeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_scalar_faces, ARRAY_SIZE( keyframe_scalar_faces ),
};
static const struct winrt_type keyframe_vector2_type =
{
    "Windows.UI.Composition.Vector2KeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_vector2_faces, ARRAY_SIZE( keyframe_vector2_faces ),
};
static const struct winrt_type keyframe_vector3_type =
{
    "Windows.UI.Composition.Vector3KeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_vector3_faces, ARRAY_SIZE( keyframe_vector3_faces ),
};
static const struct winrt_type keyframe_vector4_type =
{
    "Windows.UI.Composition.Vector4KeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_vector4_faces, ARRAY_SIZE( keyframe_vector4_faces ),
};
static const struct winrt_type keyframe_quaternion_type =
{
    "Windows.UI.Composition.QuaternionKeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_quaternion_faces, ARRAY_SIZE( keyframe_quaternion_faces ),
};
static const struct winrt_type keyframe_path_type =
{
    "Windows.UI.Composition.PathKeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_path_faces, ARRAY_SIZE( keyframe_path_faces ),
};
static const struct winrt_type keyframe_boolean_type =
{
    "Windows.UI.Composition.BooleanKeyFrameAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, keyframe_destroy, NULL, 0,
    keyframe_boolean_faces, ARRAY_SIZE( keyframe_boolean_faces ),
};

static const struct winrt_type *keyframe_type_for_kind( enum animation_kind kind )
{
    switch (kind)
    {
        case ANIM_COLOR_KEY: return &keyframe_color_type;
        case ANIM_SCALAR_KEY: return &keyframe_scalar_type;
        case ANIM_VECTOR2_KEY: return &keyframe_vector2_type;
        case ANIM_VECTOR3_KEY: return &keyframe_vector3_type;
        case ANIM_VECTOR4_KEY: return &keyframe_vector4_type;
        case ANIM_QUATERNION_KEY: return &keyframe_quaternion_type;
        case ANIM_PATH_KEY: return &keyframe_path_type;
        case ANIM_BOOLEAN_KEY: return &keyframe_boolean_type;
    }
    return NULL;
}

static const WCHAR *keyframe_kind_class_name( enum animation_kind kind )
{
    switch (kind)
    {
        case ANIM_COLOR_KEY: return RuntimeClass_Windows_UI_Composition_ColorKeyFrameAnimation;
        case ANIM_SCALAR_KEY: return RuntimeClass_Windows_UI_Composition_ScalarKeyFrameAnimation;
        case ANIM_VECTOR2_KEY: return RuntimeClass_Windows_UI_Composition_Vector2KeyFrameAnimation;
        case ANIM_VECTOR3_KEY: return RuntimeClass_Windows_UI_Composition_Vector3KeyFrameAnimation;
        case ANIM_VECTOR4_KEY: return RuntimeClass_Windows_UI_Composition_Vector4KeyFrameAnimation;
        case ANIM_QUATERNION_KEY: return RuntimeClass_Windows_UI_Composition_QuaternionKeyFrameAnimation;
        case ANIM_PATH_KEY: return L"Windows.UI.Composition.PathKeyFrameAnimation";
        case ANIM_BOOLEAN_KEY: return L"Windows.UI.Composition.BooleanKeyFrameAnimation";
    }
    return NULL;
}

static HRESULT WINAPI keyframe_QueryInterface( struct ICompositionAnimation *iface, REFIID iid, void **out )
{
    struct keyframe_animation *impl = impl_from_ICompositionAnimation( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI keyframe_AddRef( struct ICompositionAnimation *iface )
{
    struct keyframe_animation *impl = impl_from_ICompositionAnimation( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI keyframe_Release( struct ICompositionAnimation *iface )
{
    struct keyframe_animation *impl = impl_from_ICompositionAnimation( iface );
    return winrt_obj_release( &impl->core );
}

static void WINAPI keyframe_destroy( struct winrt_obj *obj )
{
    struct keyframe_animation *impl = CONTAINING_RECORD( obj, struct keyframe_animation, core );

    comp_release_refs( impl->compositor, impl->properties );
    free( impl );
}

static HRESULT WINAPI keyframe_GetIids( struct ICompositionAnimation *iface, ULONG *iid_count, IID **iids )
{
    struct keyframe_animation *impl = impl_from_ICompositionAnimation( iface );
    return winrt_obj_get_iids( impl->core.type, iid_count, iids );
}

static HRESULT WINAPI keyframe_GetRuntimeClassName( struct ICompositionAnimation *iface, HSTRING *class_name )
{
    struct keyframe_animation *impl = impl_from_ICompositionAnimation( iface );
    const WCHAR *name = keyframe_kind_class_name( impl->kind );

    return WindowsCreateString( name, lstrlenW( name ), class_name );
}

static HRESULT WINAPI keyframe_GetTrustLevel( struct ICompositionAnimation *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

COMP_ANIM_METHODS( keyframe )

static const struct ICompositionAnimationVtbl keyframe_vtbl =
{
    keyframe_QueryInterface,
    keyframe_AddRef,
    keyframe_Release,
    keyframe_GetIids,
    keyframe_GetRuntimeClassName,
    keyframe_GetTrustLevel,
    keyframe_ClearAllParameters,
    keyframe_ClearParameter,
    keyframe_SetColorParameter,
    keyframe_SetMatrix3x2Parameter,
    keyframe_SetMatrix4x4Parameter,
    keyframe_SetQuaternionParameter,
    keyframe_SetReferenceParameter,
    keyframe_SetScalarParameter,
    keyframe_SetVector2Parameter,
    keyframe_SetVector3Parameter,
    keyframe_SetVector4Parameter,
};

DEFINE_INHERITED_PROLOGUE( keyframe_base, ICompositionAnimationBase, struct keyframe_animation,
        ICompositionAnimation_iface )

static const struct ICompositionAnimationBaseVtbl keyframe_base_vtbl =
{
    keyframe_base_QueryInterface,
    keyframe_base_AddRef,
    keyframe_base_Release,
    keyframe_base_GetIids,
    keyframe_base_GetRuntimeClassName,
    keyframe_base_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( scalarkey, IScalarKeyFrameAnimation, struct keyframe_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI scalarkey_InsertKeyFrame( struct IScalarKeyFrameAnimation *iface, FLOAT key, FLOAT value )
{
    TRACE( "iface %p, key %g stub!\n", iface, key );
    return S_OK;
}

static HRESULT WINAPI scalarkey_InsertKeyFrameWithEasingFunction( struct IScalarKeyFrameAnimation *iface,
        FLOAT key, FLOAT value, struct ICompositionEasingFunction *function )
{
    TRACE( "iface %p, key %g, function %p stub!\n", iface, key, function );
    return S_OK;
}

static const struct IScalarKeyFrameAnimationVtbl scalarkey_vtbl =
{
    scalarkey_QueryInterface,
    scalarkey_AddRef,
    scalarkey_Release,
    scalarkey_GetIids,
    scalarkey_GetRuntimeClassName,
    scalarkey_GetTrustLevel,
    scalarkey_InsertKeyFrame,
    scalarkey_InsertKeyFrameWithEasingFunction,
};

DEFINE_INHERITED_PROLOGUE( vector2key, IVector2KeyFrameAnimation, struct keyframe_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI vector2key_InsertKeyFrame( struct IVector2KeyFrameAnimation *iface, FLOAT key, Vector2 value )
{
    TRACE( "iface %p, key %g stub!\n", iface, key );
    return S_OK;
}

static HRESULT WINAPI vector2key_InsertKeyFrameWithEasingFunction( struct IVector2KeyFrameAnimation *iface,
        FLOAT key, Vector2 value, struct ICompositionEasingFunction *function )
{
    TRACE( "iface %p, key %g, function %p stub!\n", iface, key, function );
    return S_OK;
}

static const struct IVector2KeyFrameAnimationVtbl vector2key_vtbl =
{
    vector2key_QueryInterface,
    vector2key_AddRef,
    vector2key_Release,
    vector2key_GetIids,
    vector2key_GetRuntimeClassName,
    vector2key_GetTrustLevel,
    vector2key_InsertKeyFrame,
    vector2key_InsertKeyFrameWithEasingFunction,
};

DEFINE_INHERITED_PROLOGUE( vector3key, IVector3KeyFrameAnimation, struct keyframe_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI vector3key_InsertKeyFrame( struct IVector3KeyFrameAnimation *iface, FLOAT key, Vector3 value )
{
    TRACE( "iface %p, key %g stub!\n", iface, key );
    return S_OK;
}

static HRESULT WINAPI vector3key_InsertKeyFrameWithEasingFunction( struct IVector3KeyFrameAnimation *iface,
        FLOAT key, Vector3 value, struct ICompositionEasingFunction *function )
{
    TRACE( "iface %p, key %g, function %p stub!\n", iface, key, function );
    return S_OK;
}

static const struct IVector3KeyFrameAnimationVtbl vector3key_vtbl =
{
    vector3key_QueryInterface,
    vector3key_AddRef,
    vector3key_Release,
    vector3key_GetIids,
    vector3key_GetRuntimeClassName,
    vector3key_GetTrustLevel,
    vector3key_InsertKeyFrame,
    vector3key_InsertKeyFrameWithEasingFunction,
};

DEFINE_INHERITED_PROLOGUE( vector4key, IVector4KeyFrameAnimation, struct keyframe_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI vector4key_InsertKeyFrame( struct IVector4KeyFrameAnimation *iface, FLOAT key, Vector4 value )
{
    TRACE( "iface %p, key %g stub!\n", iface, key );
    return S_OK;
}

static HRESULT WINAPI vector4key_InsertKeyFrameWithEasingFunction( struct IVector4KeyFrameAnimation *iface,
        FLOAT key, Vector4 value, struct ICompositionEasingFunction *function )
{
    TRACE( "iface %p, key %g, function %p stub!\n", iface, key, function );
    return S_OK;
}

static const struct IVector4KeyFrameAnimationVtbl vector4key_vtbl =
{
    vector4key_QueryInterface,
    vector4key_AddRef,
    vector4key_Release,
    vector4key_GetIids,
    vector4key_GetRuntimeClassName,
    vector4key_GetTrustLevel,
    vector4key_InsertKeyFrame,
    vector4key_InsertKeyFrameWithEasingFunction,
};

DEFINE_INHERITED_PROLOGUE( quatkey, IQuaternionKeyFrameAnimation, struct keyframe_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI quatkey_InsertKeyFrame( struct IQuaternionKeyFrameAnimation *iface, FLOAT key,
        Quaternion value )
{
    TRACE( "iface %p, key %g stub!\n", iface, key );
    return S_OK;
}

static HRESULT WINAPI quatkey_InsertKeyFrameWithEasingFunction( struct IQuaternionKeyFrameAnimation *iface,
        FLOAT key, Quaternion value, struct ICompositionEasingFunction *function )
{
    TRACE( "iface %p, key %g, function %p stub!\n", iface, key, function );
    return S_OK;
}

static const struct IQuaternionKeyFrameAnimationVtbl quatkey_vtbl =
{
    quatkey_QueryInterface,
    quatkey_AddRef,
    quatkey_Release,
    quatkey_GetIids,
    quatkey_GetRuntimeClassName,
    quatkey_GetTrustLevel,
    quatkey_InsertKeyFrame,
    quatkey_InsertKeyFrameWithEasingFunction,
};

DEFINE_INHERITED_PROLOGUE( colorkey, IColorKeyFrameAnimation, struct keyframe_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI colorkey_get_InterpolationColorSpace( struct IColorKeyFrameAnimation *iface,
        enum CompositionColorSpace *value )
{
    if (!value) return E_POINTER;
    *value = CompositionColorSpace_Auto;
    return S_OK;
}

static HRESULT WINAPI colorkey_put_InterpolationColorSpace( struct IColorKeyFrameAnimation *iface,
        enum CompositionColorSpace value )
{
    TRACE( "iface %p, value %u stub!\n", iface, value );
    return S_OK;
}

static HRESULT WINAPI colorkey_InsertKeyFrame( struct IColorKeyFrameAnimation *iface, FLOAT key,
        Color value )
{
    TRACE( "iface %p, key %g stub!\n", iface, key );
    return S_OK;
}

static HRESULT WINAPI colorkey_InsertKeyFrameWithEasingFunction( struct IColorKeyFrameAnimation *iface,
        FLOAT key, Color value, struct ICompositionEasingFunction *function )
{
    TRACE( "iface %p, key %g, function %p stub!\n", iface, key, function );
    return S_OK;
}

static const struct IColorKeyFrameAnimationVtbl colorkey_vtbl =
{
    colorkey_QueryInterface,
    colorkey_AddRef,
    colorkey_Release,
    colorkey_GetIids,
    colorkey_GetRuntimeClassName,
    colorkey_GetTrustLevel,
    colorkey_get_InterpolationColorSpace,
    colorkey_put_InterpolationColorSpace,
    colorkey_InsertKeyFrame,
    colorkey_InsertKeyFrameWithEasingFunction,
};

/*
 * BooleanKeyFrameAnimation. Compositor::CreateBooleanKeyFrameAnimation
 * (ICompositor6, UniversalApiContract 7.0) returns this object. Its default
 * interface IBooleanKeyFrameAnimation {95e23a08-d1f4-4972-9770-3efe68d82e14}
 * is not in include/windows.ui.composition.idl, so it is answered through a
 * struct IInspectable plus a function-pointer vtable: IInspectable prologue
 * followed by the single InsertKeyFrame(normalizedProgress, value) slot. There
 * is no animation engine, so the frames are accepted and discarded.
 */

static inline struct keyframe_animation *impl_from_booleankey( void *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, IBooleanKeyFrameAnimation_iface );
}
static HRESULT WINAPI booleankey_QueryInterface( void *iface, REFIID iid, void **out ) { return keyframe_QueryInterface( &impl_from_booleankey(iface)->ICompositionAnimation_iface, iid, out ); }
static ULONG WINAPI booleankey_AddRef( void *iface ) { return keyframe_AddRef( &impl_from_booleankey(iface)->ICompositionAnimation_iface ); }
static ULONG WINAPI booleankey_Release( void *iface ) { return keyframe_Release( &impl_from_booleankey(iface)->ICompositionAnimation_iface ); }
static HRESULT WINAPI booleankey_GetIids( void *iface, ULONG *c, IID **i ) { return keyframe_GetIids( &impl_from_booleankey(iface)->ICompositionAnimation_iface, c, i ); }
static HRESULT WINAPI booleankey_GetRuntimeClassName( void *iface, HSTRING *n ) { return keyframe_GetRuntimeClassName( &impl_from_booleankey(iface)->ICompositionAnimation_iface, n ); }
static HRESULT WINAPI booleankey_GetTrustLevel( void *iface, TrustLevel *l ) { return keyframe_GetTrustLevel( &impl_from_booleankey(iface)->ICompositionAnimation_iface, l ); }

static HRESULT WINAPI booleankey_InsertKeyFrame( void *iface, FLOAT key, BOOLEAN value )
{
    TRACE( "iface %p, key %g, value %d stub!\n", iface, key, value );
    return S_OK;
}

static const void *booleankey_vtbl[] =
{
    booleankey_QueryInterface,
    booleankey_AddRef,
    booleankey_Release,
    booleankey_GetIids,
    booleankey_GetRuntimeClassName,
    booleankey_GetTrustLevel,
    booleankey_InsertKeyFrame,
};

static inline struct keyframe_animation *impl_from_pathkey( void *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, IPathKeyFrameAnimation_iface );
}
static HRESULT WINAPI pathkey_QueryInterface( void *iface, REFIID iid, void **out ) { return keyframe_QueryInterface( &impl_from_pathkey(iface)->ICompositionAnimation_iface, iid, out ); }
static ULONG WINAPI pathkey_AddRef( void *iface ) { return keyframe_AddRef( &impl_from_pathkey(iface)->ICompositionAnimation_iface ); }
static ULONG WINAPI pathkey_Release( void *iface ) { return keyframe_Release( &impl_from_pathkey(iface)->ICompositionAnimation_iface ); }
static HRESULT WINAPI pathkey_GetIids( void *iface, ULONG *c, IID **i ) { return keyframe_GetIids( &impl_from_pathkey(iface)->ICompositionAnimation_iface, c, i ); }
static HRESULT WINAPI pathkey_GetRuntimeClassName( void *iface, HSTRING *n ) { return keyframe_GetRuntimeClassName( &impl_from_pathkey(iface)->ICompositionAnimation_iface, n ); }
static HRESULT WINAPI pathkey_GetTrustLevel( void *iface, TrustLevel *l ) { return keyframe_GetTrustLevel( &impl_from_pathkey(iface)->ICompositionAnimation_iface, l ); }

static HRESULT WINAPI pathkey_InsertKeyFrame( void *iface, FLOAT key, void *path )
{
    TRACE( "iface %p, key %g, path %p stub!\n", iface, key, path );
    return S_OK;
}
static HRESULT WINAPI pathkey_InsertKeyFrameWithEasingFunction( void *iface, FLOAT key, void *path, void *easing )
{
    TRACE( "iface %p, key %g, path %p, easing %p stub!\n", iface, key, path, easing );
    return S_OK;
}

static const void *pathkey_vtbl[] =
{
    pathkey_QueryInterface,
    pathkey_AddRef,
    pathkey_Release,
    pathkey_GetIids,
    pathkey_GetRuntimeClassName,
    pathkey_GetTrustLevel,
    pathkey_InsertKeyFrame,
    pathkey_InsertKeyFrameWithEasingFunction,
};

static inline struct keyframe_animation *impl_from_kfa( void *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, IKeyFrameAnimation_iface );
}
static HRESULT WINAPI kfa_QueryInterface( void *iface, REFIID iid, void **out ) { return keyframe_QueryInterface( &impl_from_kfa(iface)->ICompositionAnimation_iface, iid, out ); }
static ULONG WINAPI kfa_AddRef( void *iface ) { return keyframe_AddRef( &impl_from_kfa(iface)->ICompositionAnimation_iface ); }
static ULONG WINAPI kfa_Release( void *iface ) { return keyframe_Release( &impl_from_kfa(iface)->ICompositionAnimation_iface ); }
static HRESULT WINAPI kfa_GetIids( void *iface, ULONG *c, IID **i ) { return keyframe_GetIids( &impl_from_kfa(iface)->ICompositionAnimation_iface, c, i ); }
static HRESULT WINAPI kfa_GetRuntimeClassName( void *iface, HSTRING *n ) { return keyframe_GetRuntimeClassName( &impl_from_kfa(iface)->ICompositionAnimation_iface, n ); }
static HRESULT WINAPI kfa_GetTrustLevel( void *iface, TrustLevel *l ) { return keyframe_GetTrustLevel( &impl_from_kfa(iface)->ICompositionAnimation_iface, l ); }

static HRESULT WINAPI kfa_get_DelayTime( void *iface, struct TimeSpan *value )
{
    struct keyframe_animation *impl = impl_from_kfa( iface );
    if (value) *value = impl->delay;
    return S_OK;
}
static HRESULT WINAPI kfa_put_DelayTime( void *iface, struct TimeSpan value )
{
    struct keyframe_animation *impl = impl_from_kfa( iface );
    impl->delay = value;
    return S_OK;
}
static HRESULT WINAPI kfa_get_Duration( void *iface, struct TimeSpan *value )
{
    struct keyframe_animation *impl = impl_from_kfa( iface );
    if (value) *value = impl->duration;
    return S_OK;
}
static HRESULT WINAPI kfa_put_Duration( void *iface, struct TimeSpan value )
{
    struct keyframe_animation *impl = impl_from_kfa( iface );
    TRACE( "iface %p, duration %s\n", iface, wine_dbgstr_longlong( value.Duration ) );
    impl->duration = value;
    return S_OK;
}
static HRESULT WINAPI kfa_get_IterationBehavior( void *iface, UINT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI kfa_put_IterationBehavior( void *iface, UINT32 value ) { TRACE( "iface %p, val %u\n", iface, value ); return S_OK; }
static HRESULT WINAPI kfa_get_IterationCount( void *iface, INT32 *value )
{
    struct keyframe_animation *impl = impl_from_kfa( iface );
    if (value) *value = impl->iteration_count;
    return S_OK;
}
static HRESULT WINAPI kfa_put_IterationCount( void *iface, INT32 value )
{
    struct keyframe_animation *impl = impl_from_kfa( iface );
    impl->iteration_count = value;
    return S_OK;
}
static HRESULT WINAPI kfa_get_KeyFrameCount( void *iface, INT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI kfa_InsertExpressionKeyFrame( void *iface, FLOAT key, HSTRING value ) { return S_OK; }
static HRESULT WINAPI kfa_InsertExpressionKeyFrameWithEasingFunction( void *iface, FLOAT key, HSTRING value, void *easing ) { return S_OK; }
static HRESULT WINAPI kfa_get_StopBehavior( void *iface, UINT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI kfa_put_StopBehavior( void *iface, UINT32 value ) { return S_OK; }

static const void *kfa_vtbl[] =
{
    kfa_QueryInterface,
    kfa_AddRef,
    kfa_Release,
    kfa_GetIids,
    kfa_GetRuntimeClassName,
    kfa_GetTrustLevel,
    kfa_get_DelayTime,
    kfa_put_DelayTime,
    kfa_get_Duration,
    kfa_put_Duration,
    kfa_get_IterationBehavior,
    kfa_put_IterationBehavior,
    kfa_get_IterationCount,
    kfa_put_IterationCount,
    kfa_get_KeyFrameCount,
    kfa_get_StopBehavior,
    kfa_put_StopBehavior,
    kfa_InsertExpressionKeyFrame,
    kfa_InsertExpressionKeyFrameWithEasingFunction,
};

static inline struct keyframe_animation *impl_from_kfa2( void *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, IKeyFrameAnimation2_iface );
}
static HRESULT WINAPI kfa2_QueryInterface( void *iface, REFIID iid, void **out ) { return keyframe_QueryInterface( &impl_from_kfa2(iface)->ICompositionAnimation_iface, iid, out ); }
static ULONG WINAPI kfa2_AddRef( void *iface ) { return keyframe_AddRef( &impl_from_kfa2(iface)->ICompositionAnimation_iface ); }
static ULONG WINAPI kfa2_Release( void *iface ) { return keyframe_Release( &impl_from_kfa2(iface)->ICompositionAnimation_iface ); }
static HRESULT WINAPI kfa2_GetIids( void *iface, ULONG *c, IID **i ) { return keyframe_GetIids( &impl_from_kfa2(iface)->ICompositionAnimation_iface, c, i ); }
static HRESULT WINAPI kfa2_GetRuntimeClassName( void *iface, HSTRING *n ) { return keyframe_GetRuntimeClassName( &impl_from_kfa2(iface)->ICompositionAnimation_iface, n ); }
static HRESULT WINAPI kfa2_GetTrustLevel( void *iface, TrustLevel *l ) { return keyframe_GetTrustLevel( &impl_from_kfa2(iface)->ICompositionAnimation_iface, l ); }
static HRESULT WINAPI kfa2_get_Direction( void *iface, UINT32 *value ) { TRACE( "iface %p\n", iface ); if (value) *value = 0; return S_OK; }
static HRESULT WINAPI kfa2_put_Direction( void *iface, UINT32 value ) { TRACE( "iface %p, val %u\n", iface, value ); return S_OK; }
static HRESULT WINAPI kfa2_slot8( void *iface, void *a ) { TRACE( "iface %p, a %p\n", iface, a ); return S_OK; }
static HRESULT WINAPI kfa2_slot9( void *iface, void *a ) { TRACE( "iface %p, a %p\n", iface, a ); return S_OK; }
static const void *kfa2_vtbl[] =
{
    kfa2_QueryInterface,
    kfa2_AddRef,
    kfa2_Release,
    kfa2_GetIids,
    kfa2_GetRuntimeClassName,
    kfa2_GetTrustLevel,
    kfa2_get_Direction,
    kfa2_put_Direction,
    kfa2_slot8,
    kfa2_slot9,
    kfa2_slot8,
    kfa2_slot8,
    kfa2_slot8,
    kfa2_slot8,
};

static inline struct keyframe_animation *impl_from_kfa3( void *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, IKeyFrameAnimation3_iface );
}
static HRESULT WINAPI kfa3_QueryInterface( void *iface, REFIID iid, void **out ) { return keyframe_QueryInterface( &impl_from_kfa3(iface)->ICompositionAnimation_iface, iid, out ); }
static ULONG WINAPI kfa3_AddRef( void *iface ) { return keyframe_AddRef( &impl_from_kfa3(iface)->ICompositionAnimation_iface ); }
static ULONG WINAPI kfa3_Release( void *iface ) { return keyframe_Release( &impl_from_kfa3(iface)->ICompositionAnimation_iface ); }
static HRESULT WINAPI kfa3_GetIids( void *iface, ULONG *c, IID **i ) { return keyframe_GetIids( &impl_from_kfa3(iface)->ICompositionAnimation_iface, c, i ); }
static HRESULT WINAPI kfa3_GetRuntimeClassName( void *iface, HSTRING *n ) { return keyframe_GetRuntimeClassName( &impl_from_kfa3(iface)->ICompositionAnimation_iface, n ); }
static HRESULT WINAPI kfa3_GetTrustLevel( void *iface, TrustLevel *l ) { return keyframe_GetTrustLevel( &impl_from_kfa3(iface)->ICompositionAnimation_iface, l ); }
static HRESULT WINAPI kfa3_get_DelayBehavior( void *iface, UINT32 *value ) { if (value) *value = 0; return S_OK; }
static HRESULT WINAPI kfa3_put_DelayBehavior( void *iface, UINT32 value ) { return S_OK; }
static const void *kfa3_vtbl[] =
{
    kfa3_QueryInterface,
    kfa3_AddRef,
    kfa3_Release,
    kfa3_GetIids,
    kfa3_GetRuntimeClassName,
    kfa3_GetTrustLevel,
    kfa3_get_DelayBehavior,
    kfa3_put_DelayBehavior,
};

static inline struct keyframe_animation *impl_from_kfa6( void *iface )
{
    return CONTAINING_RECORD( iface, struct keyframe_animation, IKeyFrameAnimation6_iface );
}
static HRESULT WINAPI kfa6_QueryInterface( void *iface, REFIID iid, void **out ) { return keyframe_QueryInterface( &impl_from_kfa6(iface)->ICompositionAnimation_iface, iid, out ); }
static ULONG WINAPI kfa6_AddRef( void *iface ) { return keyframe_AddRef( &impl_from_kfa6(iface)->ICompositionAnimation_iface ); }
static ULONG WINAPI kfa6_Release( void *iface ) { return keyframe_Release( &impl_from_kfa6(iface)->ICompositionAnimation_iface ); }
static HRESULT WINAPI kfa6_GetIids( void *iface, ULONG *c, IID **i ) { return keyframe_GetIids( &impl_from_kfa6(iface)->ICompositionAnimation_iface, c, i ); }
static HRESULT WINAPI kfa6_GetRuntimeClassName( void *iface, HSTRING *n ) { return keyframe_GetRuntimeClassName( &impl_from_kfa6(iface)->ICompositionAnimation_iface, n ); }
static HRESULT WINAPI kfa6_GetTrustLevel( void *iface, TrustLevel *l ) { return keyframe_GetTrustLevel( &impl_from_kfa6(iface)->ICompositionAnimation_iface, l ); }
static HRESULT WINAPI kfa6_get_prop0( void *iface, UINT32 *val ) { TRACE( "iface %p, val %p stub.\n", iface, val ); if (val) *val = 0; return S_OK; }
static HRESULT WINAPI kfa6_put_prop0( void *iface, UINT32 val ) { TRACE( "iface %p, val %u stub.\n", iface, val ); return S_OK; }
static HRESULT WINAPI kfa6_get_prop1( void *iface, UINT32 *val ) { TRACE( "iface %p, val %p stub.\n", iface, val ); if (val) *val = 0; return S_OK; }
static HRESULT WINAPI kfa6_put_prop1( void *iface, UINT32 val ) { TRACE( "iface %p, val %u stub.\n", iface, val ); return S_OK; }
static HRESULT WINAPI kfa6_get_prop2( void *iface, UINT32 *val ) { TRACE( "iface %p, val %p stub.\n", iface, val ); if (val) *val = 0; return S_OK; }
static HRESULT WINAPI kfa6_put_prop2( void *iface, UINT32 val ) { TRACE( "iface %p, val %u stub.\n", iface, val ); return S_OK; }
static const void *kfa6_vtbl[] =
{
    kfa6_QueryInterface,
    kfa6_AddRef,
    kfa6_Release,
    kfa6_GetIids,
    kfa6_GetRuntimeClassName,
    kfa6_GetTrustLevel,
    kfa6_get_prop0,
    kfa6_put_prop0,
    kfa6_get_prop1,
    kfa6_put_prop1,
    kfa6_get_prop2,
    kfa6_put_prop2,
};

DEFINE_INHERITED_PROLOGUE( keyframe_object, ICompositionObject, struct keyframe_animation,
        ICompositionAnimation_iface )
COMP_OBJECT_IMPL( keyframe_object, struct keyframe_animation )

static const struct ICompositionObjectVtbl keyframe_object_vtbl =
{
    keyframe_object_QueryInterface,
    keyframe_object_AddRef,
    keyframe_object_Release,
    keyframe_object_GetIids,
    keyframe_object_GetRuntimeClassName,
    keyframe_object_GetTrustLevel,
    keyframe_object_get_Compositor,
    keyframe_object_get_Dispatcher,
    keyframe_object_get_Properties,
    keyframe_object_StartAnimation,
    keyframe_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( keyframe_closable, IClosable, struct keyframe_animation,
        ICompositionAnimation_iface )
COMP_CLOSABLE_IMPL( keyframe_closable, struct keyframe_animation )

static const struct IClosableVtbl keyframe_closable_vtbl =
{
    keyframe_closable_QueryInterface,
    keyframe_closable_AddRef,
    keyframe_closable_Release,
    keyframe_closable_GetIids,
    keyframe_closable_GetRuntimeClassName,
    keyframe_closable_GetTrustLevel,
    keyframe_closable_Close,
};

struct keyframe_animation *keyframe_animation_create( struct compositor *compositor, enum animation_kind kind )
{
    struct keyframe_animation *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionAnimation_iface.lpVtbl = &keyframe_vtbl;
    impl->ICompositionAnimationBase_iface.lpVtbl = &keyframe_base_vtbl;
    impl->IColorKeyFrameAnimation_iface.lpVtbl = &colorkey_vtbl;
    impl->IScalarKeyFrameAnimation_iface.lpVtbl = &scalarkey_vtbl;
    impl->IVector2KeyFrameAnimation_iface.lpVtbl = &vector2key_vtbl;
    impl->IVector3KeyFrameAnimation_iface.lpVtbl = &vector3key_vtbl;
    impl->IVector4KeyFrameAnimation_iface.lpVtbl = &vector4key_vtbl;
    impl->IQuaternionKeyFrameAnimation_iface.lpVtbl = &quatkey_vtbl;
    impl->IBooleanKeyFrameAnimation_iface.lpVtbl = (const struct IInspectableVtbl *)booleankey_vtbl;
    impl->IPathKeyFrameAnimation_iface.lpVtbl = (const struct IInspectableVtbl *)pathkey_vtbl;
    impl->IKeyFrameAnimation_iface.lpVtbl = (const struct IInspectableVtbl *)kfa_vtbl;
    impl->IKeyFrameAnimation2_iface.lpVtbl = (const struct IInspectableVtbl *)kfa2_vtbl;
    impl->IKeyFrameAnimation3_iface.lpVtbl = (const struct IInspectableVtbl *)kfa3_vtbl;
    impl->IKeyFrameAnimation6_iface.lpVtbl = (const struct IInspectableVtbl *)kfa6_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &keyframe_object_vtbl;
    impl->IClosable_iface.lpVtbl = &keyframe_closable_vtbl;
    winrt_obj_init_flat( &impl->core, keyframe_type_for_kind( kind ), &impl->ICompositionAnimation_iface );
    impl->compositor = compositor;
    impl->kind = kind;
    impl->iteration_count = 1;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * Expression animation.
 */

static void WINAPI expression_destroy( struct winrt_obj *obj );
static const struct winrt_flat_face_entry expression_faces[] =
{
    { &IID_ICompositionAnimation, offsetof( struct expression_animation, ICompositionAnimation_iface ) },
    { &IID_ICompositionAnimation_WinUI, offsetof( struct expression_animation, ICompositionAnimation_iface ) },
    { &IID_ICompositionAnimationBase, offsetof( struct expression_animation, ICompositionAnimationBase_iface ) },
    { &IID_ICompositionAnimationBase_WinUI, offsetof( struct expression_animation, ICompositionAnimationBase_iface ) },
    { &IID_IExpressionAnimation, offsetof( struct expression_animation, IExpressionAnimation_iface ) },
    { &IID_ICompositionObject, offsetof( struct expression_animation, ICompositionObject_iface ) },
    { &IID_ICompositionObject_WinUI, offsetof( struct expression_animation, ICompositionObject_iface ) },
    { &IID_IKeyFrameAnimation2_local, offsetof( struct expression_animation, ICompositionAnimation5_iface ) },
    { &IID_IKeyFrameAnimation5_local, offsetof( struct expression_animation, ICompositionAnimation5_iface ) },
    { &IID_ICompositionAnimation2_WinUI, offsetof( struct expression_animation, ICompositionAnimation5_iface ) },
    { &IID_ICompositionAnimation_WinUI_anim, offsetof( struct expression_animation, ICompositionAnimation5_iface ) },
    { &IID_ICompositionObject2_local, offsetof( struct expression_animation, ICompositionObject2_iface ) },
    { &IID_IClosable, offsetof( struct expression_animation, IClosable_iface ) },
};
static const struct winrt_type expression_type =
{
    "Windows.UI.Composition.ExpressionAnimation",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, expression_destroy, NULL, 0,
    expression_faces, ARRAY_SIZE( expression_faces ),
};

static inline struct expression_animation *impl_from_expression_animation( struct ICompositionAnimation *iface )
{
    return CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation_iface );
}

static HRESULT WINAPI expression_QueryInterface( struct ICompositionAnimation *iface, REFIID iid, void **out )
{
    struct expression_animation *impl = impl_from_expression_animation( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI expression_AddRef( struct ICompositionAnimation *iface )
{
    struct expression_animation *impl = impl_from_expression_animation( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI expression_Release( struct ICompositionAnimation *iface )
{
    struct expression_animation *impl = impl_from_expression_animation( iface );
    return winrt_obj_release( &impl->core );
}

static void WINAPI expression_destroy( struct winrt_obj *obj )
{
    struct expression_animation *impl = CONTAINING_RECORD( obj, struct expression_animation, core );

    WindowsDeleteString( impl->expression );
    comp_release_refs( impl->compositor, impl->properties );
    free( impl );
}

static HRESULT WINAPI expression_GetIids( struct ICompositionAnimation *iface, ULONG *iid_count, IID **iids )
{
    return winrt_obj_get_iids( &expression_type, iid_count, iids );
}

static HRESULT WINAPI expression_GetRuntimeClassName( struct ICompositionAnimation *iface, HSTRING *class_name )
{
    return WindowsCreateString( RuntimeClass_Windows_UI_Composition_ExpressionAnimation,
            ARRAYSIZE( RuntimeClass_Windows_UI_Composition_ExpressionAnimation ) - 1, class_name );
}

static HRESULT WINAPI expression_GetTrustLevel( struct ICompositionAnimation *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

COMP_ANIM_METHODS( expression )

static const struct ICompositionAnimationVtbl expression_vtbl =
{
    expression_QueryInterface,
    expression_AddRef,
    expression_Release,
    expression_GetIids,
    expression_GetRuntimeClassName,
    expression_GetTrustLevel,
    expression_ClearAllParameters,
    expression_ClearParameter,
    expression_SetColorParameter,
    expression_SetMatrix3x2Parameter,
    expression_SetMatrix4x4Parameter,
    expression_SetQuaternionParameter,
    expression_SetReferenceParameter,
    expression_SetScalarParameter,
    expression_SetVector2Parameter,
    expression_SetVector3Parameter,
    expression_SetVector4Parameter,
};

DEFINE_INHERITED_PROLOGUE( expression_base, ICompositionAnimationBase, struct expression_animation,
        ICompositionAnimation_iface )

static const struct ICompositionAnimationBaseVtbl expression_base_vtbl =
{
    expression_base_QueryInterface,
    expression_base_AddRef,
    expression_base_Release,
    expression_base_GetIids,
    expression_base_GetRuntimeClassName,
    expression_base_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( expression_iface, IExpressionAnimation, struct expression_animation,
        ICompositionAnimation_iface )

static HRESULT WINAPI expression_iface_get_Expression( struct IExpressionAnimation *iface, HSTRING *value )
{
    struct expression_animation *impl = impl_from_expression_iface( iface );

    TRACE( "iface %p, value %p.\n", iface, value );

    if (!value) return E_POINTER;
    return WindowsDuplicateString( impl->expression, value );
}

static HRESULT WINAPI expression_iface_put_Expression( struct IExpressionAnimation *iface, HSTRING value )
{
    struct expression_animation *impl = impl_from_expression_iface( iface );
    HSTRING copy;

    TRACE( "iface %p, value %s.\n", iface, debugstr_hstring( value ) );

    WindowsDuplicateString( value, &copy );
    WindowsDeleteString( impl->expression );
    impl->expression = copy;
    return S_OK;
}

static const struct IExpressionAnimationVtbl expression_iface_vtbl =
{
    expression_iface_QueryInterface,
    expression_iface_AddRef,
    expression_iface_Release,
    expression_iface_GetIids,
    expression_iface_GetRuntimeClassName,
    expression_iface_GetTrustLevel,
    expression_iface_get_Expression,
    expression_iface_put_Expression,
};

DEFINE_INHERITED_PROLOGUE( expression_object, ICompositionObject, struct expression_animation,
        ICompositionAnimation_iface )
COMP_OBJECT_IMPL( expression_object, struct expression_animation )

static const struct ICompositionObjectVtbl expression_object_vtbl =
{
    expression_object_QueryInterface,
    expression_object_AddRef,
    expression_object_Release,
    expression_object_GetIids,
    expression_object_GetRuntimeClassName,
    expression_object_GetTrustLevel,
    expression_object_get_Compositor,
    expression_object_get_Dispatcher,
    expression_object_get_Properties,
    expression_object_StartAnimation,
    expression_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( expression_closable, IClosable, struct expression_animation,
        ICompositionAnimation_iface )
COMP_CLOSABLE_IMPL( expression_closable, struct expression_animation )

static HRESULT WINAPI expression_anim5_QueryInterface( void *iface, REFIID iid, void **out )
{
    struct expression_animation *impl = CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation5_iface );
    return expression_QueryInterface( &impl->ICompositionAnimation_iface, iid, out );
}
static ULONG WINAPI expression_anim5_AddRef( void *iface )
{
    struct expression_animation *impl = CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation5_iface );
    return expression_AddRef( &impl->ICompositionAnimation_iface );
}
static ULONG WINAPI expression_anim5_Release( void *iface )
{
    struct expression_animation *impl = CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation5_iface );
    return expression_Release( &impl->ICompositionAnimation_iface );
}
static HRESULT WINAPI expression_anim5_GetIids( void *iface, ULONG *c, IID **i )
{
    struct expression_animation *impl = CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation5_iface );
    return expression_GetIids( &impl->ICompositionAnimation_iface, c, i );
}
static HRESULT WINAPI expression_anim5_GetRuntimeClassName( void *iface, HSTRING *n )
{
    struct expression_animation *impl = CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation5_iface );
    return expression_GetRuntimeClassName( &impl->ICompositionAnimation_iface, n );
}
static HRESULT WINAPI expression_anim5_GetTrustLevel( void *iface, TrustLevel *l )
{
    struct expression_animation *impl = CONTAINING_RECORD( iface, struct expression_animation, ICompositionAnimation5_iface );
    return expression_GetTrustLevel( &impl->ICompositionAnimation_iface, l );
}
static HRESULT WINAPI expression_anim5_stub( void *iface, void *a1, void *a2 )
{
    return S_OK;
}
static const void *expression_anim5_vtbl[] =
{
    expression_anim5_QueryInterface,
    expression_anim5_AddRef,
    expression_anim5_Release,
    expression_anim5_GetIids,
    expression_anim5_GetRuntimeClassName,
    expression_anim5_GetTrustLevel,
    expression_anim5_stub,
    expression_anim5_stub,
    expression_anim5_stub,
    expression_anim5_stub,
    expression_anim5_stub,
    expression_anim5_stub,
    expression_anim5_stub,
    expression_anim5_stub,
};

static const struct IClosableVtbl expression_closable_vtbl =
{
    expression_closable_QueryInterface,
    expression_closable_AddRef,
    expression_closable_Release,
    expression_closable_GetIids,
    expression_closable_GetRuntimeClassName,
    expression_closable_GetTrustLevel,
    expression_closable_Close,
};

struct expression_animation *expression_animation_create( struct compositor *compositor, HSTRING expression )
{
    struct expression_animation *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionAnimation_iface.lpVtbl = &expression_vtbl;
    impl->ICompositionAnimationBase_iface.lpVtbl = &expression_base_vtbl;
    impl->IExpressionAnimation_iface.lpVtbl = &expression_iface_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &expression_object_vtbl;
    impl->ICompositionObject2_iface.lpVtbl = expression_anim5_vtbl;
    impl->ICompositionAnimation5_iface.lpVtbl = expression_anim5_vtbl;
    impl->IClosable_iface.lpVtbl = &expression_closable_vtbl;
    winrt_obj_init_flat( &impl->core, &expression_type, &impl->ICompositionAnimation_iface );
    impl->compositor = compositor;
    WindowsDuplicateString( expression, &impl->expression );
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

/*
 * Easing functions: CubicBezierEasingFunction and LinearEasingFunction share
 * one object; the QI chain answers the derived interface matching the kind.
 */

static void WINAPI easing_destroy( struct winrt_obj *obj );
#define EASING_COMMON_FACES                                                                       \
    { &IID_ICompositionEasingFunction, offsetof( struct easing_function, ICompositionEasingFunction_iface ) }, \
    { &IID_ICompositionEasingFunction_WinUI, offsetof( struct easing_function, ICompositionEasingFunction_iface ) }, \
    { &IID_ICompositionObject, offsetof( struct easing_function, ICompositionObject_iface ) }, \
    { &IID_ICompositionObject_WinUI, offsetof( struct easing_function, ICompositionObject_iface ) }, \
    { &IID_IClosable, offsetof( struct easing_function, IClosable_iface ) }

static const struct winrt_flat_face_entry easing_cubic_faces[] =
{
    EASING_COMMON_FACES,
    { &IID_ICubicBezierEasingFunction, offsetof( struct easing_function, ICubicBezierEasingFunction_iface ) },
};
static const struct winrt_flat_face_entry easing_linear_faces[] =
{
    EASING_COMMON_FACES,
    { &IID_ILinearEasingFunction, offsetof( struct easing_function, ILinearEasingFunction_iface ) },
};
static const struct winrt_type easing_cubic_type =
{
    "Windows.UI.Composition.CubicBezierEasingFunction",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, easing_destroy, NULL, 0,
    easing_cubic_faces, ARRAY_SIZE( easing_cubic_faces ),
};
static const struct winrt_type easing_linear_type =
{
    "Windows.UI.Composition.LinearEasingFunction",
    NULL, 0, WINRT_FLAG_FLAT | WINRT_FLAG_AGILE,
    NULL, easing_destroy, NULL, 0,
    easing_linear_faces, ARRAY_SIZE( easing_linear_faces ),
};

static inline struct easing_function *impl_from_ICompositionEasingFunction(
        struct ICompositionEasingFunction *iface )
{
    return CONTAINING_RECORD( iface, struct easing_function, ICompositionEasingFunction_iface );
}

static HRESULT WINAPI easing_QueryInterface( struct ICompositionEasingFunction *iface, REFIID iid, void **out )
{
    struct easing_function *impl = impl_from_ICompositionEasingFunction( iface );

    TRACE( "iface %p, iid %s, out %p.\n", iface, debugstr_guid( iid ), out );

    if (!out) return E_POINTER;
    return winrt_obj_qi( &impl->core, iface, iid, out );
}

static ULONG WINAPI easing_AddRef( struct ICompositionEasingFunction *iface )
{
    struct easing_function *impl = impl_from_ICompositionEasingFunction( iface );
    return winrt_obj_addref( &impl->core );
}

static ULONG WINAPI easing_Release( struct ICompositionEasingFunction *iface )
{
    struct easing_function *impl = impl_from_ICompositionEasingFunction( iface );
    return winrt_obj_release( &impl->core );
}

static void WINAPI easing_destroy( struct winrt_obj *obj )
{
    struct easing_function *impl = CONTAINING_RECORD( obj, struct easing_function, core );

    comp_release_refs( impl->compositor, impl->properties );
    free( impl );
}

static HRESULT WINAPI easing_GetIids( struct ICompositionEasingFunction *iface, ULONG *iid_count, IID **iids )
{
    struct easing_function *impl = impl_from_ICompositionEasingFunction( iface );
    return winrt_obj_get_iids( impl->core.type, iid_count, iids );
}

static HRESULT WINAPI easing_GetRuntimeClassName( struct ICompositionEasingFunction *iface, HSTRING *class_name )
{
    struct easing_function *impl = impl_from_ICompositionEasingFunction( iface );
    const WCHAR *name = impl->is_cubic ? RuntimeClass_Windows_UI_Composition_CubicBezierEasingFunction
            : RuntimeClass_Windows_UI_Composition_LinearEasingFunction;

    return WindowsCreateString( name, lstrlenW( name ), class_name );
}

static HRESULT WINAPI easing_GetTrustLevel( struct ICompositionEasingFunction *iface, TrustLevel *trust_level )
{
    if (trust_level) *trust_level = BaseTrust;
    return S_OK;
}

static const struct ICompositionEasingFunctionVtbl easing_vtbl =
{
    easing_QueryInterface,
    easing_AddRef,
    easing_Release,
    easing_GetIids,
    easing_GetRuntimeClassName,
    easing_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( cubic, ICubicBezierEasingFunction, struct easing_function,
        ICompositionEasingFunction_iface )

static HRESULT WINAPI cubic_get_ControlPoint1( struct ICubicBezierEasingFunction *iface, Vector2 *value )
{
    struct easing_function *impl = impl_from_cubic( iface );
    if (!value) return E_POINTER;
    *value = impl->control_point1;
    return S_OK;
}

static HRESULT WINAPI cubic_get_ControlPoint2( struct ICubicBezierEasingFunction *iface, Vector2 *value )
{
    struct easing_function *impl = impl_from_cubic( iface );
    if (!value) return E_POINTER;
    *value = impl->control_point2;
    return S_OK;
}

static const struct ICubicBezierEasingFunctionVtbl cubic_vtbl =
{
    cubic_QueryInterface,
    cubic_AddRef,
    cubic_Release,
    cubic_GetIids,
    cubic_GetRuntimeClassName,
    cubic_GetTrustLevel,
    cubic_get_ControlPoint1,
    cubic_get_ControlPoint2,
};

DEFINE_INHERITED_PROLOGUE( linear, ILinearEasingFunction, struct easing_function,
        ICompositionEasingFunction_iface )

static const struct ILinearEasingFunctionVtbl linear_vtbl =
{
    linear_QueryInterface,
    linear_AddRef,
    linear_Release,
    linear_GetIids,
    linear_GetRuntimeClassName,
    linear_GetTrustLevel,
};

DEFINE_INHERITED_PROLOGUE( easing_object, ICompositionObject, struct easing_function,
        ICompositionEasingFunction_iface )
COMP_OBJECT_IMPL( easing_object, struct easing_function )

static const struct ICompositionObjectVtbl easing_object_vtbl =
{
    easing_object_QueryInterface,
    easing_object_AddRef,
    easing_object_Release,
    easing_object_GetIids,
    easing_object_GetRuntimeClassName,
    easing_object_GetTrustLevel,
    easing_object_get_Compositor,
    easing_object_get_Dispatcher,
    easing_object_get_Properties,
    easing_object_StartAnimation,
    easing_object_StopAnimation,
};

DEFINE_INHERITED_PROLOGUE( easing_closable, IClosable, struct easing_function,
        ICompositionEasingFunction_iface )
COMP_CLOSABLE_IMPL( easing_closable, struct easing_function )

static const struct IClosableVtbl easing_closable_vtbl =
{
    easing_closable_QueryInterface,
    easing_closable_AddRef,
    easing_closable_Release,
    easing_closable_GetIids,
    easing_closable_GetRuntimeClassName,
    easing_closable_GetTrustLevel,
    easing_closable_Close,
};

static struct easing_function *easing_function_create( struct compositor *compositor, BOOL is_cubic,
        Vector2 point1, Vector2 point2 )
{
    struct easing_function *impl;

    if (!(impl = calloc( 1, sizeof(*impl) ))) return NULL;
    impl->ICompositionEasingFunction_iface.lpVtbl = &easing_vtbl;
    impl->ICubicBezierEasingFunction_iface.lpVtbl = &cubic_vtbl;
    impl->ILinearEasingFunction_iface.lpVtbl = &linear_vtbl;
    impl->ICompositionObject_iface.lpVtbl = &easing_object_vtbl;
    impl->IClosable_iface.lpVtbl = &easing_closable_vtbl;
    winrt_obj_init_flat( &impl->core, is_cubic ? &easing_cubic_type : &easing_linear_type,
                         &impl->ICompositionEasingFunction_iface );
    impl->compositor = compositor;
    impl->is_cubic = is_cubic;
    impl->control_point1 = point1;
    impl->control_point2 = point2;
    if (compositor) IInspectable_AddRef( (IInspectable *)&compositor->ICompositor_iface );
    return impl;
}

struct easing_function *cubic_bezier_easing_create( struct compositor *compositor, Vector2 point1, Vector2 point2 )
{
    return easing_function_create( compositor, TRUE, point1, point2 );
}

struct easing_function *linear_easing_create( struct compositor *compositor )
{
    Vector2 zero = { 0, 0 };

    return easing_function_create( compositor, FALSE, zero, zero );
}

