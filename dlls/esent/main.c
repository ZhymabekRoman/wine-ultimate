/*
 * Extensible Storage Engine (esent.dll) stubs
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

#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(esent);

typedef LONG JET_ERR;
typedef ULONG_PTR JET_INSTANCE;
typedef ULONG_PTR JET_SESID;
typedef unsigned long JET_GRBIT;

#define JET_errSuccess 0
#define JET_errFeatureNotAvailable (-1)

JET_ERR WINAPI JetCreateInstance2W( JET_INSTANCE *instance, const WCHAR *name, const WCHAR *display_name, JET_GRBIT grbit )
{
    FIXME( "instance %p, name %s, display_name %s, grbit %#lx stub!\n",
           instance, debugstr_w(name), debugstr_w(display_name), grbit );
    if (instance) *instance = 1;
    return JET_errSuccess;
}

JET_ERR WINAPI JetSetSystemParameterW( JET_INSTANCE *instance, JET_SESID sesid, unsigned long paramid,
                                       ULONG_PTR param_val, const WCHAR *param_str )
{
    FIXME( "instance %p, sesid %Iu, paramid %lu stub!\n", instance, sesid, paramid );
    return JET_errSuccess;
}

JET_ERR WINAPI JetInit3W( JET_INSTANCE *instance, void *rstinfo, JET_GRBIT grbit )
{
    FIXME( "instance %p, rstinfo %p, grbit %#lx stub!\n", instance, rstinfo, grbit );
    return JET_errFeatureNotAvailable;
}

JET_ERR WINAPI JetTerm2( JET_INSTANCE instance, JET_GRBIT grbit )
{
    FIXME( "instance %Iu, grbit %#lx stub!\n", instance, grbit );
    return JET_errSuccess;
}

JET_ERR WINAPI JetStopServiceInstance2( JET_INSTANCE instance, JET_GRBIT grbit )
{
    FIXME( "instance %Iu, grbit %#lx stub!\n", instance, grbit );
    return JET_errSuccess;
}

JET_ERR WINAPI JetGetErrorInfoW( void *context, void *pv_result, unsigned long cb_max,
                                 unsigned long info_level, unsigned long err_type )
{
    FIXME( "context %p, pv_result %p, cb_max %lu, info_level %lu stub!\n",
           context, pv_result, cb_max, info_level );
    if (pv_result && cb_max) memset( pv_result, 0, cb_max );
    return JET_errSuccess;
}
