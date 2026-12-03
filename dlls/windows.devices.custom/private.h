/*
 * Windows.Devices.Custom runtime classes
 *
 * Copyright 2026 Zhymabek Roman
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

#ifndef __WINE_WINDOWS_DEVICES_CUSTOM_PRIVATE_H
#define __WINE_WINDOWS_DEVICES_CUSTOM_PRIVATE_H

#include <stdarg.h>
#include <stdint.h>

#include "initguid.h"

#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "activation.h"
#include "roapi.h"

#include "wine/debug.h"
#include "wine/asm.h"

/* Interface IIDs of the Windows.Devices.Custom namespace (Windows SDK metadata,
 * cross-checked live against Media Player's RoGetActivationFactory request). */
static const GUID IID_ICustomDevice =
    { 0xdd30251f, 0xc48b, 0x43bd, { 0xbc, 0xb1, 0xde, 0xc8, 0x8f, 0x15, 0x14, 0x3e } };
static const GUID IID_ICustomDeviceStatics =
    { 0xc8220312, 0xef4c, 0x46b1, { 0xa5, 0x8e, 0xee, 0xb3, 0x08, 0xdc, 0x89, 0x17 } };
static const GUID IID_IIOControlCode =
    { 0x0e9559e7, 0x60c8, 0x4375, { 0xa7, 0x61, 0x7f, 0x88, 0x08, 0x06, 0x6c, 0x60 } };
static const GUID IID_IIOControlCodeFactory =
    { 0x856a7cf0, 0x4c11, 0x44ae, { 0xaf, 0xc6, 0xb8, 0xd4, 0xa2, 0x12, 0x78, 0x8f } };
static const GUID IID_IKnownDeviceTypesStatics =
    { 0xee5479c2, 0x5448, 0x45da, { 0xad, 0x1b, 0x24, 0x94, 0x8c, 0x23, 0x90, 0x94 } };

/* Windows.Foundation.IAsyncOperation<CustomDevice> — the canonical parameterized
 * instance IID from the OS metadata. */
static const GUID PIID_IAsyncOperation_CustomDevice =
    { 0x2a6344aa, 0x0568, 0x548e, { 0xa1, 0xa2, 0xb6, 0xbb, 0x45, 0x1d, 0x22, 0x8c } };

#endif /* __WINE_WINDOWS_DEVICES_CUSTOM_PRIVATE_H */
