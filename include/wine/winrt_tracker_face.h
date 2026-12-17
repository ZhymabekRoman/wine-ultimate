/*
 * Wine private helper: the CoreRT MDA IReferenceTracker face arm for WinRT
 * collection and async helper QueryInterface implementations.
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

#ifndef __WINE_WINRT_TRACKER_FACE_H
#define __WINE_WINRT_TRACKER_FACE_H

#include <guiddef.h>
#include <winerror.h>

/*
 * CoreRT's RCW queries {11d3b13a-180e-4789-a8be-7712882893e6} (Windows.
 * Foundation.IReferenceTracker) on every projected object it wraps; failing
 * the query makes the projection glue store the raw pointer as a managed
 * reference and the GC then walks the Wine vtable (failfast c0000005 in
 * mrt100_app).  combase's RoapiGetTrackerFace() builds the shared per-object
 * face every projected face answers; collection views, iterators and async
 * helpers must serve it the same way, with the IPropertyValue shape carrying
 * PropertyType.OtherType (the MDA's IndicativeUnknown) and count 0.
 *
 * Call this from a helper QueryInterface after the standard IID arms:
 * E_NOINTERFACE means "not this IID, keep the FIXME fallthrough"; any other
 * result (S_OK or E_OUTOFMEMORY) is final and must be returned as-is.
 */
extern HRESULT WINAPI RoapiGetTrackerFace( void *owner, INT32 type, UINT32 count, void **out );

/*
 * The single definition of the IReferenceTracker IID,
 * {11d3b13a-180e-4789-a8be-7712882893e6}.  Do not redefine this GUID, or any
 * IID_IReferenceTracker* alias of it, in a .c or .h file: include this header
 * and use IID_IReferenceTracker_wine.  The name is deliberately not
 * IID_IReferenceTracker, which some DLLs already define for other GUIDs.
 */
static const GUID IID_IReferenceTracker_wine __attribute__((unused)) =
    { 0x11d3b13a, 0x180e, 0x4789, {0xa8, 0xbe, 0x77, 0x12, 0x88, 0x28, 0x93, 0xe6} };

static inline HRESULT winrt_tracker_face_qi( void *iface, REFIID iid, void **out )
{
    if (!IsEqualGUID( iid, &IID_IReferenceTracker_wine )) return E_NOINTERFACE;
    return RoapiGetTrackerFace( iface, 20 /* PropertyType.OtherType */, 0, out );
}

#endif /* __WINE_WINRT_TRACKER_FACE_H */
