/*
 * Security functions
 *
 * Copyright 1996-1998 Marcus Meissner
 * Copyright 2003 CodeWeavers Inc. (Ulrich Czekalla)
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

#if 0
#pragma makedep unix
#endif

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#ifdef __linux__
#include <sys/syscall.h>
#include <sys/prctl.h>
#ifdef __NR_landlock_create_ruleset
#include <linux/landlock.h>
#define HAVE_LANDLOCK 1
#endif
#ifndef O_PATH
#define O_PATH 010000000
#endif
#endif

#include "ntstatus.h"

extern pid_t wine_cached_unix_pid(void);
#include "windef.h"
#include "winternl.h"
#include "unix_private.h"
#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(ntdll);

static const SID_IDENTIFIER_AUTHORITY mandatory_label_authority = SECURITY_MANDATORY_LABEL_AUTHORITY;

static inline size_t token_sid_size( const SID *sid )
{
    return offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
}

#ifdef HAVE_LANDLOCK

static BOOL landlock_applied = FALSE;

/* Restrict filesystem writes with Landlock for low integrity / appcontainer tokens.
 * Best effort: kernels without Landlock keep the default unrestricted behaviour. */
static void apply_landlock_sandbox( void )
{
    static const char *const writable_dirs[] = { "WINEPREFIX", "TMPDIR", "HOME" };
    static const char *const fallback_dirs[] = { "/tmp" };
    struct landlock_ruleset_attr ruleset_attr;
    struct landlock_path_beneath_attr path_attr;
    unsigned int i;
    const char *path;
    int fd;

    if (landlock_applied) return;
    landlock_applied = TRUE;

    if (syscall( __NR_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION ) < 0)
        return;

    ruleset_attr.handled_access_fs = LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_REMOVE_FILE |
                                     LANDLOCK_ACCESS_FS_REMOVE_DIR | LANDLOCK_ACCESS_FS_MAKE_CHAR |
                                     LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG;

    if ((fd = syscall( __NR_landlock_create_ruleset, &ruleset_attr, sizeof(ruleset_attr), 0 )) < 0)
        return;

    for (i = 0; i < ARRAY_SIZE( writable_dirs ); i++)
    {
        if (!(path = getenv( writable_dirs[i] ))) continue;
        path_attr.allowed_access = ruleset_attr.handled_access_fs;
        if ((path_attr.parent_fd = open( path, O_PATH | O_CLOEXEC )) != -1)
        {
            syscall( __NR_landlock_add_rule, fd, LANDLOCK_RULE_PATH_BENEATH, &path_attr, 0 );
            close( path_attr.parent_fd );
        }
    }

    for (i = 0; i < ARRAY_SIZE( fallback_dirs ); i++)
    {
        path_attr.allowed_access = ruleset_attr.handled_access_fs;
        if ((path_attr.parent_fd = open( fallback_dirs[i], O_PATH | O_CLOEXEC )) != -1)
        {
            syscall( __NR_landlock_add_rule, fd, LANDLOCK_RULE_PATH_BENEATH, &path_attr, 0 );
            close( path_attr.parent_fd );
        }
    }

    /* landlock_restrict_self() requires no_new_privs to be set first */
    prctl( PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0 );
    syscall( __NR_landlock_restrict_self, fd, 0 );
    close( fd );
}

#else

static void apply_landlock_sandbox( void ) {}

#endif
/***********************************************************************
 *             NtCreateToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtCreateToken( HANDLE *handle, ACCESS_MASK access, OBJECT_ATTRIBUTES *attr,
                               TOKEN_TYPE type, LUID *auth_id, LARGE_INTEGER *expire, TOKEN_USER *user,
                               TOKEN_GROUPS *groups, TOKEN_PRIVILEGES *privs, TOKEN_OWNER *owner,
                               TOKEN_PRIMARY_GROUP *group, TOKEN_DEFAULT_DACL *dacl, TOKEN_SOURCE *source)
{
    SECURITY_IMPERSONATION_LEVEL level = SecurityAnonymous;
    unsigned int status, i, *attrs;
    data_size_t objattr_size, sid_size, size;
    struct object_attributes *objattr;
    void *sid_info;
    BYTE *p;
    SID *sid;

    TRACE( "(%p,0x%08x,%p,%d,%p,%p,%p,%p,%p,%p,%p,%p,%p)\n", handle, access, attr,
            type, auth_id, expire, user, groups, privs, owner, group, dacl, source );

    *handle = 0;
    if ((status = wine_server_alloc_object_attributes( attr, &objattr, &objattr_size ))) return status;

    if (attr->SecurityQualityOfService)
    {
        SECURITY_QUALITY_OF_SERVICE *qos = attr->SecurityQualityOfService;
        TRACE( "ObjectAttributes->SecurityQualityOfService = {%d, %d, %d, %s}\n",
               qos->Length, qos->ImpersonationLevel, qos->ContextTrackingMode,
               qos->EffectiveOnly ? "TRUE" : "FALSE");
        level = qos->ImpersonationLevel;
    }

    /* User SID + Owner SID + Primary group SID + Group attribute array + Group SID array */
    sid = user->User.Sid;
    sid_size = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );

    sid = owner->Owner;
    sid_size += offsetof( SID, SubAuthority[sid->SubAuthorityCount] );

    sid = group->PrimaryGroup;
    sid_size += offsetof( SID, SubAuthority[sid->SubAuthorityCount] );

    sid_size += groups->GroupCount * sizeof( attrs[0] );

    for (i = 0; i < groups->GroupCount; i++)
    {
        sid = groups->Groups[i].Sid;
        sid_size += offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
    }

    sid_info = malloc( sid_size );
    if (!sid_info)
    {
        free( objattr );
        return STATUS_NO_MEMORY;
    }

    p = sid_info;
    sid = user->User.Sid;
    size = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
    memcpy( p, sid, size );
    p += size;

    sid = owner->Owner;
    size = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
    memcpy( p, sid, size );
    p += size;

    sid = group->PrimaryGroup;
    size = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
    memcpy( p, sid, size );
    p += size;

    attrs = (unsigned int *)p;
    p = (BYTE *)&attrs[groups->GroupCount];
    for (i = 0; i < groups->GroupCount; i++)
    {
        sid = groups->Groups[i].Sid;
        attrs[i] = groups->Groups[i].Attributes;
        size = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
        memcpy( p, sid, size );
        p += size;
    }

    SERVER_START_REQ( create_token )
    {
        req->auth_id.low_part = auth_id->LowPart;
        req->auth_id.high_part = auth_id->HighPart;
        req->access = access;
        req->primary = (type == TokenPrimary);
        req->impersonation_level = level;
        req->expire = expire->QuadPart;

        wine_server_add_data( req, objattr, objattr_size );

        req->group_count = groups->GroupCount;
        wine_server_add_data( req, sid_info, sid_size );

        req->priv_count = privs->PrivilegeCount;
        wine_server_add_data( req, privs->Privileges, privs->PrivilegeCount * sizeof(privs->Privileges[0]) );

        if (dacl && dacl->DefaultDacl)
            wine_server_add_data( req, dacl->DefaultDacl, dacl->DefaultDacl->AclSize );

        status = wine_server_call( req );
        if (!status) *handle = wine_server_ptr_handle( reply->token );
    }
    SERVER_END_REQ;

    free( sid_info );
    free( objattr );

    return status;
}


/***********************************************************************
 *             NtOpenProcessToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtOpenProcessToken( HANDLE process, DWORD access, HANDLE *handle )
{
    return NtOpenProcessTokenEx( process, access, 0, handle );
}


/***********************************************************************
 *             NtOpenProcessTokenEx  (NTDLL.@)
 */
NTSTATUS WINAPI NtOpenProcessTokenEx( HANDLE process, DWORD access, DWORD attributes, HANDLE *handle )
{
    unsigned int ret;

    TRACE( "(%p,0x%08x,0x%08x,%p)\n", process, access, attributes, handle );

    *handle = 0;

    SERVER_START_REQ( open_token )
    {
        req->handle     = wine_server_obj_handle( process );
        req->access     = access;
        req->attributes = attributes;
        req->flags      = 0;
        ret = wine_server_call( req );
        if (!ret) *handle = wine_server_ptr_handle( reply->token );
    }
    SERVER_END_REQ;
    return ret;
}


/***********************************************************************
 *             NtOpenThreadToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtOpenThreadToken( HANDLE thread, DWORD access, BOOLEAN self, HANDLE *handle )
{
    return NtOpenThreadTokenEx( thread, access, self, 0, handle );
}


/***********************************************************************
 *             NtOpenThreadTokenEx  (NTDLL.@)
 */
NTSTATUS WINAPI NtOpenThreadTokenEx( HANDLE thread, DWORD access, BOOLEAN self, DWORD attributes,
                                     HANDLE *handle )
{
    unsigned int ret;

    TRACE( "(%p,0x%08x,%u,0x%08x,%p)\n", thread, access, self, attributes, handle );

    *handle = 0;

    SERVER_START_REQ( open_token )
    {
        req->handle     = wine_server_obj_handle( thread );
        req->access     = access;
        req->attributes = attributes;
        req->flags      = OPEN_TOKEN_THREAD;
        if (self) req->flags |= OPEN_TOKEN_AS_SELF;
        ret = wine_server_call( req );
        if (!ret) *handle = wine_server_ptr_handle( reply->token );
    }
    SERVER_END_REQ;
    return ret;
}


/***********************************************************************
 *             NtDuplicateToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtDuplicateToken( HANDLE token, ACCESS_MASK access, OBJECT_ATTRIBUTES *attr,
                                  BOOLEAN effective_only, TOKEN_TYPE type, HANDLE *handle )
{
    SECURITY_IMPERSONATION_LEVEL level = SecurityAnonymous;
    unsigned int status;
    data_size_t len;
    struct object_attributes *objattr;

    if (effective_only)
        FIXME( "ignoring effective-only flag\n" );

    *handle = 0;
    if ((status = wine_server_alloc_object_attributes( attr, &objattr, &len ))) return status;

    if (attr && attr->SecurityQualityOfService)
    {
        SECURITY_QUALITY_OF_SERVICE *qos = attr->SecurityQualityOfService;
        TRACE( "ObjectAttributes->SecurityQualityOfService = {%d, %d, %d, %s}\n",
               qos->Length, qos->ImpersonationLevel, qos->ContextTrackingMode,
               qos->EffectiveOnly ? "TRUE" : "FALSE");
        level = qos->ImpersonationLevel;
    }

    SERVER_START_REQ( duplicate_token )
    {
        req->handle              = wine_server_obj_handle( token );
        req->access              = access;
        req->primary             = (type == TokenPrimary);
        req->impersonation_level = level;
        wine_server_add_data( req, objattr, len );
        status = wine_server_call( req );
        if (!status) *handle = wine_server_ptr_handle( reply->new_handle );
    }
    SERVER_END_REQ;
    free( objattr );
    return status;
}

static const char *debugstr_TokenInformationClass( TOKEN_INFORMATION_CLASS class )
{
    static const char * const names[] =
    {
        NULL,
        "TokenUser",
        "TokenGroups",
        "TokenPrivileges",
        "TokenOwner",
        "TokenPrimaryGroup",
        "TokenDefaultDacl",
        "TokenSource",
        "TokenType",
        "TokenImpersonationLevel",
        "TokenStatistics",
        "TokenRestrictedSids",
        "TokenSessionId",
        "TokenGroupsAndPrivileges",
        "TokenSessionReference",
        "TokenSandBoxInert",
        "TokenAuditPolicy",
        "TokenOrigin",
        "TokenElevationType",
        "TokenLinkedToken",
        "TokenElevation",
        "TokenHasRestrictions",
        "TokenAccessInformation",
        "TokenVirtualizationAllowed",
        "TokenVirtualizationEnabled",
        "TokenIntegrityLevel",
        "TokenUIAccess",
        "TokenMandatoryPolicy",
        "TokenLogonSid",
        "TokenIsAppContainer",
        "TokenCapabilities",
        "TokenAppContainerSid",
        "TokenAppContainerNumber",
        "TokenUserClaimAttributes",
        "TokenDeviceClaimAttributes",
        "TokenRestrictedUserClaimAttributes",
        "TokenRestrictedDeviceClaimAttributes",
        "TokenDeviceGroups",
        "TokenRestrictedDeviceGroups",
        "TokenSecurityAttributes",
        "TokenIsRestricted",
        "TokenProcessTrustLevel",
        "TokenPrivateNameSpace",
        "TokenSingletonAttributes",
        "TokenBnoIsolation",
        "TokenChildProcessFlags",
        "TokenIsLessPrivilegedAppContainer",
        "TokenIsSandboxed",
        "TokenIsAppSilo",
        "TokenLoggingInformation",
    };

    if (class < ARRAY_SIZE(names) && names[class]) return names[class];
    return wine_dbg_sprintf( "%u", class );
}

/***********************************************************************
 *             NtQueryInformationToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtQueryInformationToken( HANDLE token, TOKEN_INFORMATION_CLASS class,
                                         void *info, ULONG length, ULONG *retlen )
{
    static const ULONG info_len [] =
    {
        0,
        0,    /* TokenUser */
        0,    /* TokenGroups */
        0,    /* TokenPrivileges */
        0,    /* TokenOwner */
        0,    /* TokenPrimaryGroup */
        0,    /* TokenDefaultDacl */
        sizeof(TOKEN_SOURCE), /* TokenSource */
        sizeof(TOKEN_TYPE),  /* TokenType */
        sizeof(SECURITY_IMPERSONATION_LEVEL), /* TokenImpersonationLevel */
        sizeof(TOKEN_STATISTICS), /* TokenStatistics */
        0,    /* TokenRestrictedSids */
        sizeof(DWORD), /* TokenSessionId */
        0,    /* TokenGroupsAndPrivileges */
        0,    /* TokenSessionReference */
        sizeof(DWORD), /* TokenSandBoxInert */
        0,    /* TokenAuditPolicy */
        0,    /* TokenOrigin */
        sizeof(TOKEN_ELEVATION_TYPE), /* TokenElevationType */
        sizeof(TOKEN_LINKED_TOKEN), /* TokenLinkedToken */
        sizeof(TOKEN_ELEVATION), /* TokenElevation */
        sizeof(DWORD), /* TokenHasRestrictions */
        0,    /* TokenAccessInformation */
        0,    /* TokenVirtualizationAllowed */
        sizeof(DWORD), /* TokenVirtualizationEnabled */
        sizeof(TOKEN_MANDATORY_LABEL) + sizeof(SID), /* TokenIntegrityLevel [sizeof(SID) includes one SubAuthority] */
        sizeof(DWORD), /* TokenUIAccess */
        0,    /* TokenMandatoryPolicy */
        0,    /* TokenLogonSid */
        sizeof(DWORD), /* TokenIsAppContainer */
        0,    /* TokenCapabilities */
        sizeof(TOKEN_APPCONTAINER_INFORMATION) + sizeof(SID), /* TokenAppContainerSid */
        sizeof(DWORD), /* TokenAppContainerNumber */
        sizeof(TOKEN_SECURITY_ATTRIBUTES_INFORMATION), /* TokenUserClaimAttributes */
        sizeof(TOKEN_SECURITY_ATTRIBUTES_INFORMATION), /* TokenDeviceClaimAttributes */
        sizeof(TOKEN_SECURITY_ATTRIBUTES_INFORMATION), /* TokenRestrictedUserClaimAttributes */
        sizeof(TOKEN_SECURITY_ATTRIBUTES_INFORMATION), /* TokenRestrictedDeviceClaimAttributes */
        0,    /* TokenDeviceGroups */
        0,    /* TokenRestrictedDeviceGroups */
        sizeof(TOKEN_SECURITY_ATTRIBUTES_INFORMATION), /* TokenSecurityAttributes */
        sizeof(DWORD), /* TokenIsRestricted */
        0,    /* TokenProcessTrustLevel */
        0,    /* TokenPrivateNameSpace  */
        0,    /* TokenSingletonAttributes */
        0,    /* TokenBnoIsolation */
        0,    /* TokenChildProcessFlags */
        0,    /* TokenIsLessPrivilegedAppContainer */
        0,    /* TokenIsSandboxed */
        0,    /* TokenIsAppSilo  */
        0,    /* TokenLoggingInformation */
        0,    /* TokenLearningMode */
    };

    ULONG len = 0;
    unsigned int status = STATUS_SUCCESS;

    TRACE( "(%p,%s,%p,%d,%p)\n", token, debugstr_TokenInformationClass(class), info, length, retlen );

    if (class < ARRAY_SIZE(info_len)) len = info_len[class];
    if (retlen) *retlen = len;
    if (length < len) return STATUS_BUFFER_TOO_SMALL;

    switch (class)
    {
    case TokenUser:
        SERVER_START_REQ( get_token_sid )
        {
            TOKEN_USER *tuser = info;
            PSID sid = tuser + 1;
            DWORD sid_len = length < sizeof(TOKEN_USER) ? 0 : length - sizeof(TOKEN_USER);

            req->handle = wine_server_obj_handle( token );
            req->which_sid = class;
            wine_server_set_reply( req, sid, sid_len );
            status = wine_server_call( req );
            if (retlen) *retlen = reply->sid_len + sizeof(TOKEN_USER);
            if (status == STATUS_SUCCESS)
            {
                tuser->User.Sid = sid;
                tuser->User.Attributes = 0;
            }
        }
        SERVER_END_REQ;
        break;

    case TokenGroups:
    case TokenLogonSid:
    {
        /* reply buffer is always shorter than output one */
        void *buffer = malloc( length );
        TOKEN_GROUPS *groups = info;
        ULONG i, count, needed_size;

        SERVER_START_REQ( get_token_groups )
        {
            req->handle = wine_server_obj_handle( token );
            req->attr_mask = (class == TokenLogonSid) ? SE_GROUP_LOGON_ID : 0;
            wine_server_set_reply( req, buffer, length );
            status = wine_server_call( req );

            count = reply->attr_len / sizeof(unsigned int);
            needed_size = offsetof( TOKEN_GROUPS, Groups[count] ) + reply->sid_len;
            if (status == STATUS_SUCCESS && needed_size > length) status = STATUS_BUFFER_TOO_SMALL;

            if (status == STATUS_SUCCESS)
            {
                unsigned int *attr = buffer;
                SID *sids = (SID *)&groups->Groups[count];

                groups->GroupCount = count;
                memcpy( sids, attr + count, reply->sid_len );
                for (i = 0; i < count; i++)
                {
                    groups->Groups[i].Attributes = attr[i];
                    groups->Groups[i].Sid = sids;
                    sids = (SID *)((char *)sids + offsetof( SID, SubAuthority[sids->SubAuthorityCount] ));
                }
             }
            else if (status != STATUS_BUFFER_TOO_SMALL) needed_size = 0;
        }
        SERVER_END_REQ;
        free( buffer );
        if (retlen) *retlen = needed_size;
        break;
    }

    case TokenPrimaryGroup:
        SERVER_START_REQ( get_token_sid )
        {
            TOKEN_PRIMARY_GROUP *tgroup = info;
            PSID sid = tgroup + 1;
            DWORD sid_len = length < sizeof(TOKEN_PRIMARY_GROUP) ? 0 : length - sizeof(TOKEN_PRIMARY_GROUP);

            req->handle = wine_server_obj_handle( token );
            req->which_sid = class;
            wine_server_set_reply( req, sid, sid_len );
            status = wine_server_call( req );
            if (retlen) *retlen = reply->sid_len + sizeof(TOKEN_PRIMARY_GROUP);
            if (status == STATUS_SUCCESS) tgroup->PrimaryGroup = sid;
        }
        SERVER_END_REQ;
        break;

    case TokenPrivileges:
        SERVER_START_REQ( get_token_privileges )
        {
            TOKEN_PRIVILEGES *tpriv = info;
            req->handle = wine_server_obj_handle( token );
            if (tpriv && length > FIELD_OFFSET( TOKEN_PRIVILEGES, Privileges ))
                wine_server_set_reply( req, tpriv->Privileges, length - FIELD_OFFSET( TOKEN_PRIVILEGES, Privileges ) );
            status = wine_server_call( req );
            if (retlen) *retlen = FIELD_OFFSET( TOKEN_PRIVILEGES, Privileges ) + reply->len;
            if (tpriv) tpriv->PrivilegeCount = reply->len / sizeof(LUID_AND_ATTRIBUTES);
        }
        SERVER_END_REQ;
        break;

    case TokenOwner:
        SERVER_START_REQ( get_token_sid )
        {
            TOKEN_OWNER *towner = info;
            PSID sid = towner + 1;
            DWORD sid_len = length < sizeof(TOKEN_OWNER) ? 0 : length - sizeof(TOKEN_OWNER);

            req->handle = wine_server_obj_handle( token );
            req->which_sid = class;
            wine_server_set_reply( req, sid, sid_len );
            status = wine_server_call( req );
            if (retlen) *retlen = reply->sid_len + sizeof(TOKEN_OWNER);
            if (status == STATUS_SUCCESS) towner->Owner = sid;
        }
        SERVER_END_REQ;
        break;

    case TokenImpersonationLevel:
        SERVER_START_REQ( get_token_info )
        {
            SECURITY_IMPERSONATION_LEVEL *level = info;
            req->handle = wine_server_obj_handle( token );
            if (!(status = wine_server_call( req )))
            {
                if (!reply->primary) *level = reply->impersonation_level;
                else status = STATUS_INVALID_PARAMETER;
            }
        }
        SERVER_END_REQ;
        break;

    case TokenStatistics:
        SERVER_START_REQ( get_token_info )
        {
            TOKEN_STATISTICS *statistics = info;
            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (status == STATUS_SUCCESS)
            {
                statistics->TokenId.LowPart  = reply->token_id.low_part;
                statistics->TokenId.HighPart = reply->token_id.high_part;
                statistics->AuthenticationId.LowPart  = 0; /* FIXME */
                statistics->AuthenticationId.HighPart = 0; /* FIXME */
                statistics->ExpirationTime.u.HighPart = 0x7fffffff;
                statistics->ExpirationTime.u.LowPart  = 0xffffffff;
                statistics->TokenType = reply->primary ? TokenPrimary : TokenImpersonation;
                statistics->ImpersonationLevel = reply->impersonation_level;

                /* kernel information not relevant to us */
                statistics->DynamicCharged = 0;
                statistics->DynamicAvailable = 0;

                statistics->GroupCount = reply->group_count;
                statistics->PrivilegeCount = reply->privilege_count;
                statistics->ModifiedId.LowPart  = reply->modified_id.low_part;
                statistics->ModifiedId.HighPart = reply->modified_id.high_part;
            }
        }
        SERVER_END_REQ;
        break;

    case TokenType:
        SERVER_START_REQ( get_token_info )
        {
            TOKEN_TYPE *type = info;
            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (status == STATUS_SUCCESS) *type = reply->primary ? TokenPrimary : TokenImpersonation;
        }
        SERVER_END_REQ;
        break;

    case TokenDefaultDacl:
        SERVER_START_REQ( get_token_default_dacl )
        {
            TOKEN_DEFAULT_DACL *default_dacl = info;
            ACL *acl = (ACL *)(default_dacl + 1);
            DWORD acl_len = length < sizeof(TOKEN_DEFAULT_DACL) ? 0 : length - sizeof(TOKEN_DEFAULT_DACL);

            req->handle = wine_server_obj_handle( token );
            wine_server_set_reply( req, acl, acl_len );
            status = wine_server_call( req );
            if (retlen) *retlen = reply->acl_len + sizeof(TOKEN_DEFAULT_DACL);
            if (status == STATUS_SUCCESS)
            {
                if (reply->acl_len)
                    default_dacl->DefaultDacl = acl;
                else
                    default_dacl->DefaultDacl = NULL;
            }
        }
        SERVER_END_REQ;
        break;

    case TokenElevationType:
        SERVER_START_REQ( get_token_info )
        {
            TOKEN_ELEVATION_TYPE *type = info;

            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (!status) *type = reply->elevation_type;
        }
        SERVER_END_REQ;
        break;

    case TokenElevation:
        SERVER_START_REQ( get_token_info )
        {
            TOKEN_ELEVATION *elevation = info;

            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (!status) elevation->TokenIsElevated = reply->is_elevated;
        }
        SERVER_END_REQ;
        break;

    case TokenSessionId:
        SERVER_START_REQ( get_token_info )
        {
            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (!status) *(DWORD *)info = reply->session_id;
        }
        SERVER_END_REQ;
        break;

    case TokenVirtualizationEnabled:
        {
            *(DWORD *)info = 0;
            TRACE("QueryInformationToken( ..., TokenVirtualizationEnabled, ...) semi-stub\n");
        }
        break;

    case TokenIntegrityLevel:
        {
            TOKEN_MANDATORY_LABEL *tml = info;
            SID *psid = (SID *)(tml + 1);

            tml->Label.Sid = psid;
            tml->Label.Attributes = SE_GROUP_INTEGRITY | SE_GROUP_INTEGRITY_ENABLED;

            SERVER_START_REQ( get_token_info )
            {
                req->handle = wine_server_obj_handle( token );
                status = wine_server_call( req );
                if (!status)
                {
                    psid->Revision = SID_REVISION;
                    psid->SubAuthorityCount = 1;
                    psid->IdentifierAuthority = mandatory_label_authority;
                    psid->SubAuthority[0] = reply->integrity_rid;
                }
            }
            SERVER_END_REQ;
        }
        break;

    case TokenUIAccess:
        *(DWORD *)info = 1;
        FIXME("TokenUIAccess stub!\n");
        break;

    case TokenAppContainerSid:
        {
            TOKEN_APPCONTAINER_INFORMATION *container = info;
            PSID psid = container + 1;
            ULONG sid_space = length - sizeof(*container);

            container->TokenAppContainer = NULL;
            SERVER_START_REQ( get_token_info )
            {
                req->handle = wine_server_obj_handle( token );
                wine_server_set_reply( req, psid, sid_space );
                status = wine_server_call( req );
                if (!status)
                {
                    if (reply->appcontainer_sid_len > sid_space) status = STATUS_BUFFER_TOO_SMALL;
                    else if (reply->appcontainer_sid_len)
                    {
                        container->TokenAppContainer = psid;
                        if (retlen) *retlen = sizeof(*container) + reply->appcontainer_sid_len;
                    }
                }
            }
            SERVER_END_REQ;
        }
        break;

    case TokenIsAppContainer:
        SERVER_START_REQ( get_token_info )
        {
            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (!status) *(DWORD *)info = reply->is_appcontainer;
        }
        SERVER_END_REQ;
        break;

    case TokenAppContainerNumber:
        {
            BYTE sid_buf[32];

            SERVER_START_REQ( get_token_info )
            {
                /* the appcontainer number (LC number) is the last subauthority of the appcontainer sid */
                SID *sid = (SID *)sid_buf;

                req->handle = wine_server_obj_handle( token );
                wine_server_set_reply( req, sid_buf, sizeof(sid_buf) );
                status = wine_server_call( req );
                if (!status)
                    *(DWORD *)info = sid->SubAuthorityCount ?
                        sid->SubAuthority[sid->SubAuthorityCount - 1] : 0;
            }
            SERVER_END_REQ;
        }
        break;

    case TokenCapabilities:
    {
        /* reply buffer is always shorter than output one */
        void *buffer = malloc( length );
        TOKEN_GROUPS *caps = info;
        ULONG count = 0, needed_size = sizeof(TOKEN_GROUPS);

        SERVER_START_REQ( get_token_capabilities )
        {
            req->handle = wine_server_obj_handle( token );
            wine_server_set_reply( req, buffer, length );
            status = wine_server_call( req );

            count = reply->attr_len / sizeof(unsigned int);
            needed_size = offsetof( TOKEN_GROUPS, Groups[count] ) + reply->sid_len;
            if (status == STATUS_SUCCESS && needed_size > length) status = STATUS_BUFFER_TOO_SMALL;

            if (status == STATUS_SUCCESS && caps)
            {
                unsigned int *attr = buffer;
                SID *sids = (SID *)&caps->Groups[count];

                caps->GroupCount = count;
                memcpy( sids, attr + count, reply->sid_len );
                for (count = 0; count < caps->GroupCount; count++)
                {
                    caps->Groups[count].Attributes = attr[count];
                    caps->Groups[count].Sid = sids;
                    sids = (SID *)((char *)sids + offsetof( SID, SubAuthority[sids->SubAuthorityCount] ));
                }
            }
            else if (status != STATUS_BUFFER_TOO_SMALL) needed_size = sizeof(TOKEN_GROUPS);
        }
        SERVER_END_REQ;

        free( buffer );
        if (retlen) *retlen = needed_size;
        break;
    }

    case TokenLinkedToken:
        SERVER_START_REQ( create_linked_token )
        {
            TOKEN_LINKED_TOKEN *linked = info;

            req->handle = wine_server_obj_handle( token );
            status = wine_server_call( req );
            if (!status) linked->LinkedToken = wine_server_ptr_handle( reply->linked );
        }
        SERVER_END_REQ;
        break;

    case TokenRestrictedSids:
    {
        void *buffer = malloc( length );
        TOKEN_GROUPS *groups = info;
        ULONG i, count = 0, needed_size;

        SERVER_START_REQ( get_token_groups )
        {
            req->handle = wine_server_obj_handle( token );
            req->attr_mask = SE_GROUP_USE_FOR_DENY_ONLY;
            wine_server_set_reply( req, buffer, length );
            status = wine_server_call( req );

            count = reply->attr_len / sizeof(unsigned int);
            needed_size = offsetof( TOKEN_GROUPS, Groups[count] ) + reply->sid_len;
            if (needed_size < sizeof(TOKEN_GROUPS)) needed_size = sizeof(TOKEN_GROUPS);
            if (status == STATUS_SUCCESS && needed_size > length) status = STATUS_BUFFER_TOO_SMALL;

            if (status == STATUS_SUCCESS && groups)
            {
                unsigned int *attr = buffer;
                SID *sids = (SID *)&groups->Groups[count];

                groups->GroupCount = count;
                memcpy( sids, attr + count, reply->sid_len );
                for (i = 0; i < count; i++)
                {
                    groups->Groups[i].Attributes = attr[i];
                    groups->Groups[i].Sid = sids;
                    sids = (SID *)((char *)sids + offsetof( SID, SubAuthority[sids->SubAuthorityCount] ));
                }
            }
            else if (status != STATUS_BUFFER_TOO_SMALL) needed_size = sizeof(TOKEN_GROUPS);
        }
        SERVER_END_REQ;

        free( buffer );
        if (retlen) *retlen = needed_size;
        break;
    }

    case TokenHasRestrictions:
    case TokenIsRestricted:
    {
        DWORD *is_restricted = info;

        *is_restricted = 0;
        SERVER_START_REQ( get_token_groups )
        {
            req->handle = wine_server_obj_handle( token );
            req->attr_mask = SE_GROUP_USE_FOR_DENY_ONLY;
            status = wine_server_call( req );
            if (reply->attr_len > 0) *is_restricted = 1;
            status = STATUS_SUCCESS;
        }
        SERVER_END_REQ;
        break;
    }

    case TokenSandBoxInert:
    {
        *(DWORD *)info = 0;
        status = STATUS_SUCCESS;
        break;
    }

    case TokenSource:
    {
        TOKEN_SOURCE *source = info;
        static const char default_source[TOKEN_SOURCE_LENGTH] = "*SYSTEM*";
        memcpy( source->SourceName, default_source, sizeof(source->SourceName) );
        source->SourceIdentifier.LowPart = 0;
        source->SourceIdentifier.HighPart = 0;
        status = STATUS_SUCCESS;
        break;
    }

    case TokenUserClaimAttributes:
    case TokenDeviceClaimAttributes:
    case TokenRestrictedUserClaimAttributes:
    case TokenRestrictedDeviceClaimAttributes:
    case TokenSecurityAttributes:
    {
        TOKEN_SECURITY_ATTRIBUTES_INFORMATION *attrs = info;

        /* A token that is not running inside an appcontainer carries no security
         * attributes; report an empty attribute list. */
        attrs->Version = TOKEN_SECURITY_ATTRIBUTES_INFORMATION_VERSION;
        attrs->Reserved = 0;
        attrs->AttributeCount = 0;
        attrs->AttributeList.pAttributeListV1 = NULL;
        status = STATUS_SUCCESS;
        break;
    }

    default:
        ERR( "Unhandled token information class %s\n", debugstr_TokenInformationClass(class) );
        return STATUS_NOT_IMPLEMENTED;
    }
    return status;
}


/***********************************************************************
 *             NtSetInformationToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtSetInformationToken( HANDLE token, TOKEN_INFORMATION_CLASS class,
                                       void *info, ULONG length )
{
    unsigned int ret = STATUS_NOT_IMPLEMENTED;

    TRACE( "%p %d %p %u\n", token, class, info, length );

    switch (class)
    {
    case TokenDefaultDacl:
        if (length < sizeof(TOKEN_DEFAULT_DACL))
        {
            ret = STATUS_INFO_LENGTH_MISMATCH;
            break;
        }
        if (!info)
        {
            ret = STATUS_ACCESS_VIOLATION;
            break;
        }
        SERVER_START_REQ( set_token_default_dacl )
        {
            ACL *acl = ((TOKEN_DEFAULT_DACL *)info)->DefaultDacl;
            WORD size;

            if (acl) size = acl->AclSize;
            else size = 0;
            req->handle = wine_server_obj_handle( token );
            wine_server_add_data( req, acl, size );
            ret = wine_server_call( req );
        }
        SERVER_END_REQ;
        break;

    case TokenSessionId:
        if (length < sizeof(DWORD))
        {
            ret = STATUS_INFO_LENGTH_MISMATCH;
            break;
        }
        if (!info)
        {
            ret = STATUS_ACCESS_VIOLATION;
            break;
        }
        FIXME("TokenSessionId stub!\n");
        ret = STATUS_SUCCESS;
        break;

    case TokenIntegrityLevel:
        if (length < sizeof(TOKEN_MANDATORY_LABEL))
        {
            ret = STATUS_INFO_LENGTH_MISMATCH;
            break;
        }
        if (!info)
        {
            ret = STATUS_ACCESS_VIOLATION;
            break;
        }
        {
            const SID *label = ((const TOKEN_MANDATORY_LABEL *)info)->Label.Sid;

            if (!label)
            {
                ret = STATUS_INVALID_PARAMETER;
                break;
            }
            SERVER_START_REQ( set_token_integrity )
            {
                req->handle = wine_server_obj_handle( token );
                req->integrity_rid = label->SubAuthority[0];
                ret = wine_server_call( req );
                if (!ret && label->SubAuthority[0] <= SECURITY_MANDATORY_LOW_RID)
                    apply_landlock_sandbox();
            }
            SERVER_END_REQ;
        }
        break;

    default:
        FIXME( "unimplemented class %u\n", class );
        break;
    }
    return ret;
}


/***********************************************************************
 *             NtCreateLowBoxToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtCreateLowBoxToken( HANDLE *token_handle, HANDLE token, ACCESS_MASK access,
                                     OBJECT_ATTRIBUTES *attr, SID *sid, ULONG count,
                                     SID_AND_ATTRIBUTES *capabilities, ULONG handle_count, HANDLE *handle )
{
    data_size_t objattr_size, size, caps_size = 0;
    struct object_attributes *objattr;
    NTSTATUS status;
    unsigned int i;
    BYTE *data, *p;

    TRACE("(%p, %p, %x, %p, %p, %u, %p, %u, %p)\n",
          token_handle, token, access, attr, sid, count, capabilities, handle_count, handle );

    /* we need to return a NULL handle since later it will be passed to NtClose and that must not fail */
    *token_handle = NULL;

    if (!sid || (count && !capabilities)) return STATUS_INVALID_PARAMETER;
    for (i = 0; i < count; i++) if (!capabilities[i].Sid) return STATUS_INVALID_PARAMETER;

    if ((status = wine_server_alloc_object_attributes( attr, &objattr, &objattr_size ))) return status;
    if (!objattr_size) objattr_size = sizeof(*objattr);  /* send an empty object attributes structure */

    for (i = 0; i < count; i++) caps_size += token_sid_size( capabilities[i].Sid );

    /* request data layout: object attributes, appcontainer sid, capability attrs, capability sids */
    size = objattr_size + token_sid_size( sid ) + count * sizeof(DWORD) + caps_size;
    if (!(data = malloc( size )))
    {
        free( objattr );
        return STATUS_NO_MEMORY;
    }

    p = data;
    if (objattr) memcpy( p, objattr, objattr_size );
    else memset( p, 0, objattr_size );  /* empty object attributes */
    p += objattr_size;
    free( objattr );
    memcpy( p, sid, token_sid_size( sid ));
    p += token_sid_size( sid );
    for (i = 0; i < count; i++)
    {
        *(DWORD *)p = capabilities[i].Attributes;
        p += sizeof(DWORD);
    }
    for (i = 0; i < count; i++)
    {
        size_t sid_size = token_sid_size( capabilities[i].Sid );
        memcpy( p, capabilities[i].Sid, sid_size );
        p += sid_size;
    }

    SERVER_START_REQ( create_lowbox_token )
    {
        req->handle = wine_server_obj_handle( token );
        req->access = access;
        req->appcontainer_num = sid->SubAuthorityCount ? sid->SubAuthority[sid->SubAuthorityCount - 1] : 0;
        req->cap_count = count;
        wine_server_add_data( req, data, size );
        status = wine_server_call( req );
        if (!status)
        {
            *token_handle = wine_server_ptr_handle( reply->token );
            apply_landlock_sandbox();
        }
    }
    SERVER_END_REQ;

    free( data );
    return status;
}


/***********************************************************************
 *             NtAdjustGroupsToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtAdjustGroupsToken( HANDLE token, BOOLEAN reset, TOKEN_GROUPS *groups,
                                     ULONG length, TOKEN_GROUPS *prev, ULONG *retlen )
{
    FIXME( "%p %d %p %u %p %p\n", token, reset, groups, length, prev, retlen );
    return STATUS_NOT_IMPLEMENTED;
}


/***********************************************************************
 *             NtAdjustPrivilegesToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtAdjustPrivilegesToken( HANDLE token, BOOLEAN disable, TOKEN_PRIVILEGES *privs,
                                         DWORD length, TOKEN_PRIVILEGES *prev, DWORD *retlen )
{
    unsigned int ret;

    TRACE( "(%p,0x%08x,%p,0x%08x,%p,%p)\n", token, disable, privs, length, prev, retlen );

    SERVER_START_REQ( adjust_token_privileges )
    {
        req->handle = wine_server_obj_handle( token );
        req->disable_all = disable;
        req->get_modified_state = (prev != NULL);
        if (!disable)
            wine_server_add_data( req, privs->Privileges,
                                  privs->PrivilegeCount * sizeof(privs->Privileges[0]) );
        if (prev && length >= FIELD_OFFSET( TOKEN_PRIVILEGES, Privileges ))
            wine_server_set_reply( req, prev->Privileges,
                                   length - FIELD_OFFSET( TOKEN_PRIVILEGES, Privileges ) );
        ret = wine_server_call( req );
        if (prev)
        {
            if (retlen) *retlen = reply->len + FIELD_OFFSET( TOKEN_PRIVILEGES, Privileges );
            prev->PrivilegeCount = reply->len / sizeof(LUID_AND_ATTRIBUTES);
        }
    }
    SERVER_END_REQ;
    return ret;
}


/***********************************************************************
 *             NtFilterToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtFilterToken( HANDLE token, ULONG flags, TOKEN_GROUPS *disable_sids,
                               TOKEN_PRIVILEGES *privileges, TOKEN_GROUPS *restrict_sids, HANDLE *new_token )
{
    data_size_t privileges_len = 0;
    data_size_t sids_len = 0;
    SID *sids = NULL;
    unsigned int status;

    TRACE( "%p %#x %p %p %p %p\n", token, flags, disable_sids, privileges,
           restrict_sids, new_token );

    if (flags & ~(DISABLE_MAX_PRIVILEGE | SANDBOX_INERT | LUA_TOKEN | WRITE_RESTRICTED))
        FIXME( "flags %#x unsupported\n", (unsigned int)flags );

    if (privileges)
        privileges_len = privileges->PrivilegeCount * sizeof(LUID_AND_ATTRIBUTES);

    if (disable_sids || restrict_sids)
    {
        DWORD len, i;
        BYTE *tmp;

        if (disable_sids)
        {
            for (i = 0; i < disable_sids->GroupCount; i++)
            {
                SID *sid = disable_sids->Groups[i].Sid;
                sids_len += offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
            }
        }
        if (restrict_sids)
        {
            for (i = 0; i < restrict_sids->GroupCount; i++)
            {
                SID *sid = restrict_sids->Groups[i].Sid;
                sids_len += offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
            }
        }

        sids = malloc( sids_len );
        if (!sids) return STATUS_NO_MEMORY;

        tmp = (BYTE *)sids;
        if (disable_sids)
        {
            for (i = 0; i < disable_sids->GroupCount; i++)
            {
                SID *sid = disable_sids->Groups[i].Sid;
                len = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
                memcpy( tmp, disable_sids->Groups[i].Sid, len );
                tmp += len;
            }
        }
        if (restrict_sids)
        {
            for (i = 0; i < restrict_sids->GroupCount; i++)
            {
                SID *sid = restrict_sids->Groups[i].Sid;
                len = offsetof( SID, SubAuthority[sid->SubAuthorityCount] );
                memcpy( tmp, restrict_sids->Groups[i].Sid, len );
                tmp += len;
            }
        }
    }

    SERVER_START_REQ( filter_token )
    {
        req->handle          = wine_server_obj_handle( token );
        req->flags           = flags;
        req->privileges_size = privileges_len;
        wine_server_add_data( req, privileges ? privileges->Privileges : NULL, privileges_len );
        wine_server_add_data( req, sids, sids_len );
        status = wine_server_call( req );
        if (!status) *new_token = wine_server_ptr_handle( reply->new_handle );
    }
    SERVER_END_REQ;

    free( sids );
    return status;
}



/***********************************************************************
 *             NtPrivilegeCheck  (NTDLL.@)
 */
NTSTATUS WINAPI NtPrivilegeCheck( HANDLE token, PRIVILEGE_SET *privs, BOOLEAN *res )
{
    unsigned int status;

    SERVER_START_REQ( check_token_privileges )
    {
        req->handle = wine_server_obj_handle( token );
        req->all_required = (privs->Control & PRIVILEGE_SET_ALL_NECESSARY) != 0;
        wine_server_add_data( req, privs->Privilege, privs->PrivilegeCount * sizeof(privs->Privilege[0]) );
        wine_server_set_reply( req, privs->Privilege, privs->PrivilegeCount * sizeof(privs->Privilege[0]) );
        status = wine_server_call( req );
        if (status == STATUS_SUCCESS) *res = reply->has_privileges != 0;
    }
    SERVER_END_REQ;
    return status;
}


/***********************************************************************
 *             NtImpersonateAnonymousToken  (NTDLL.@)
 */
NTSTATUS WINAPI NtImpersonateAnonymousToken( HANDLE thread )
{
    FIXME( "(%p): stub\n", thread );
    return STATUS_NOT_IMPLEMENTED;
}


/***********************************************************************
 *             NtAccessCheck  (NTDLL.@)
 */
NTSTATUS WINAPI NtAccessCheck( PSECURITY_DESCRIPTOR descr, HANDLE token, ACCESS_MASK access,
                               GENERIC_MAPPING *mapping, PRIVILEGE_SET *privs, ULONG *retlen,
                               ULONG *access_granted, NTSTATUS *access_status)
{
    struct object_attributes *objattr;
    data_size_t len;
    OBJECT_ATTRIBUTES attr;
    unsigned int status;
    ULONG priv_len;

    TRACE( "(%p, %p, %08x, %p, %p, %p, %p, %p)\n",
           descr, token, access, mapping, privs, retlen, access_granted, access_status );

    if (!privs || !retlen) return STATUS_ACCESS_VIOLATION;
    priv_len = *retlen;

    /* reuse the object attribute SD marshalling */
    InitializeObjectAttributes( &attr, NULL, 0, 0, descr );
    if ((status = wine_server_alloc_object_attributes( &attr, &objattr, &len ))) return status;

    SERVER_START_REQ( access_check )
    {
        req->handle = wine_server_obj_handle( token );
        req->desired_access = access;
        req->mapping.read = mapping->GenericRead;
        req->mapping.write = mapping->GenericWrite;
        req->mapping.exec = mapping->GenericExecute;
        req->mapping.all = mapping->GenericAll;
        wine_server_add_data( req, objattr + 1, objattr->sd_len );
        wine_server_set_reply( req, privs->Privilege, priv_len - offsetof( PRIVILEGE_SET, Privilege ) );

        status = wine_server_call( req );

        if (status == STATUS_SUCCESS)
        {
            *retlen = max( offsetof( PRIVILEGE_SET, Privilege ) + reply->privileges_len, sizeof(PRIVILEGE_SET) );
            if (priv_len >= *retlen)
            {
                privs->PrivilegeCount = reply->privileges_len / sizeof(LUID_AND_ATTRIBUTES);
                *access_status = reply->access_status;
                *access_granted = reply->access_granted;
            }
            else status = STATUS_BUFFER_TOO_SMALL;
        }
    }
    SERVER_END_REQ;
    free( objattr );
    return status;
}


/***********************************************************************
 *             NtAccessCheckAndAuditAlarm  (NTDLL.@)
 */
NTSTATUS WINAPI NtAccessCheckAndAuditAlarm( UNICODE_STRING *subsystem, HANDLE handle,
                                            UNICODE_STRING *typename, UNICODE_STRING *objectname,
                                            PSECURITY_DESCRIPTOR descr, ACCESS_MASK access,
                                            GENERIC_MAPPING *mapping, BOOLEAN creation,
                                            ACCESS_MASK *access_granted, NTSTATUS *access_status,
                                            BOOLEAN *onclose )
{
    FIXME( "(%s, %p, %s, %p, 0x%08x, %p, %d, %p, %p, %p), stub\n",
           debugstr_us(subsystem), handle, debugstr_us(typename), descr, access,
           mapping, creation, access_granted, access_status, onclose );
    return STATUS_NOT_IMPLEMENTED;
}


/***********************************************************************
 *             NtAccessCheckByTypeAndAuditAlarm  (NTDLL.@)
 */
NTSTATUS WINAPI NtAccessCheckByTypeAndAuditAlarm( UNICODE_STRING *subsystem, HANDLE handle,
                                                  UNICODE_STRING *typename, UNICODE_STRING *objectname,
                                                  PSECURITY_DESCRIPTOR descr, PSID sid, ACCESS_MASK access,
                                                  AUDIT_EVENT_TYPE audit_type, ULONG flags,
                                                  OBJECT_TYPE_LIST *obj_list, ULONG list_len,
                                                  GENERIC_MAPPING *mapping, BOOLEAN creation,
                                                  ACCESS_MASK *access_granted, NTSTATUS *access_status,
                                                  BOOLEAN *onclose )
{
    FIXME( "(%s, %p, %s, %s, %p, 0x%08x, %u, %x, %p, %u, %p, %d, %p, %p, %p), stub\n",
           debugstr_us(subsystem), handle, debugstr_us(typename), debugstr_us(objectname),
           descr, access, audit_type, flags, obj_list, list_len,
           mapping, creation, access_granted, access_status, onclose );
    return STATUS_NOT_IMPLEMENTED;
}


/***********************************************************************
 *             NtCloseObjectAuditAlarm  (NTDLL.@)
 */
NTSTATUS WINAPI NtCloseObjectAuditAlarm( UNICODE_STRING *subsystem, HANDLE handle, BOOLEAN onclose )
{
    FIXME( "%s %p %u: stub\n", debugstr_us(subsystem), handle, onclose );
    return STATUS_NOT_IMPLEMENTED;
}


/***********************************************************************
 *             NtQuerySecurityObject  (NTDLL.@)
 */
NTSTATUS WINAPI NtQuerySecurityObject( HANDLE handle, SECURITY_INFORMATION info,
                                       PSECURITY_DESCRIPTOR descr, ULONG length, ULONG *retlen )
{
    SECURITY_DESCRIPTOR_RELATIVE *psd = descr;
    unsigned int status;
    void *buffer;
    unsigned int buffer_size = 512;

    TRACE( "(%p,0x%08x,%p,0x%08x,%p)\n", handle, info, descr, length, retlen );

    for (;;)
    {
        if (!(buffer = malloc( buffer_size ))) return STATUS_NO_MEMORY;

        SERVER_START_REQ( get_security_object )
        {
            req->handle = wine_server_obj_handle( handle );
            req->security_info = info;
            wine_server_set_reply( req, buffer, buffer_size );
            status = wine_server_call( req );
            buffer_size = reply->sd_len;
        }
        SERVER_END_REQ;

        if (status == STATUS_BUFFER_TOO_SMALL)
        {
            free( buffer );
            continue;
        }
        if (status == STATUS_SUCCESS)
        {
            struct security_descriptor *sd = buffer;

            if (!buffer_size) memset( sd, 0, sizeof(*sd) );
            *retlen = sizeof(*psd) + sd->owner_len + sd->group_len + sd->sacl_len + sd->dacl_len;
            if (length >= *retlen)
            {
                DWORD len = sizeof(*psd);
                memset( psd, 0, len );
                psd->Revision = SECURITY_DESCRIPTOR_REVISION;
                psd->Control = sd->control | SE_SELF_RELATIVE;
                if (sd->owner_len) { psd->Owner = len; len += sd->owner_len; }
                if (sd->group_len) { psd->Group = len; len += sd->group_len; }
                if (sd->sacl_len) { psd->Sacl = len; len += sd->sacl_len; }
                if (sd->dacl_len) { psd->Dacl = len; len += sd->dacl_len; }
                /* owner, group, sacl and dacl are the same type as in the server
                 * and in the same order so we copy the memory in one block */
                memcpy( psd + 1, sd + 1, len - sizeof(*psd) );
            }
            else status = STATUS_BUFFER_TOO_SMALL;
        }
        free( buffer );
        return status;
    }
}


/***********************************************************************
 *             NtSetSecurityObject  (NTDLL.@)
 */
NTSTATUS WINAPI NtSetSecurityObject( HANDLE handle, SECURITY_INFORMATION info, PSECURITY_DESCRIPTOR descr )
{
    struct object_attributes *objattr;
    struct security_descriptor *sd;
    data_size_t len;
    OBJECT_ATTRIBUTES attr;
    unsigned int status;

    TRACE( "%p 0x%08x %p\n", handle, info, descr );

    if (!descr) return STATUS_ACCESS_VIOLATION;

    /* reuse the object attribute SD marshalling */
    InitializeObjectAttributes( &attr, NULL, 0, 0, descr );
    if ((status = wine_server_alloc_object_attributes( &attr, &objattr, &len ))) return status;
    sd = (struct security_descriptor *)(objattr + 1);
    if (info & OWNER_SECURITY_INFORMATION && !sd->owner_len)
    {
        free( objattr );
        return STATUS_INVALID_SECURITY_DESCR;
    }
    if (info & GROUP_SECURITY_INFORMATION && !sd->group_len)
    {
        free( objattr );
        return STATUS_INVALID_SECURITY_DESCR;
    }
    if (info & (SACL_SECURITY_INFORMATION | LABEL_SECURITY_INFORMATION)) sd->control |= SE_SACL_PRESENT;
    if (info & DACL_SECURITY_INFORMATION) sd->control |= SE_DACL_PRESENT;

    SERVER_START_REQ( set_security_object )
    {
        req->handle = wine_server_obj_handle( handle );
        req->security_info = info;
        wine_server_add_data( req, sd, objattr->sd_len );
        status = wine_server_call( req );
    }
    SERVER_END_REQ;
    free( objattr );
    return status;
}


/***********************************************************************
 *             NtAllocateLocallyUniqueId  (NTDLL.@)
 */
NTSTATUS WINAPI NtAllocateLocallyUniqueId( LUID *luid )
{
    unsigned int status;

    TRACE( "%p\n", luid );

    if (!luid) return STATUS_ACCESS_VIOLATION;

    SERVER_START_REQ( allocate_locally_unique_id )
    {
        status = wine_server_call( req );
        if (!status)
        {
            luid->LowPart = reply->luid.low_part;
            luid->HighPart = reply->luid.high_part;
        }
    }
    SERVER_END_REQ;
    return status;
}


/***********************************************************************
 *             NtAllocateUuids  (NTDLL.@)
 *
 * Returns the state of the system time + sequence that is used to build
 * time-based UUIDs: a 60-bit unique id derived from the machine and boot
 * time (pTimeLimit), the high bits of the time value (pHighTime), a
 * monotonically increasing sequence number (pLastCounter) and a random
 * seed (pLastId).  The id is stable for the lifetime of the process and
 * differs across processes on the same machine.
 */
static ULONGLONG splitmix64_next( ULONGLONG *state )
{
    ULONGLONG z = *state += 0x9e3779b97f4a7c15;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9;
    z = (z ^ (z >> 27)) * 0x94d049bb133111eb;
    return z ^ (z >> 31);
}

NTSTATUS WINAPI NtAllocateUuids( ULARGE_INTEGER *time, ULONG *delta, ULONG *sequence, UCHAR *seed )
{
    static ULARGE_INTEGER time_limit;
    static ULONG delta_high;
    static ULONG sequence_number;
    static ULONG seed_value;
    static int initialized;

    TRACE( "%p %p %p %p\n", time, delta, sequence, seed );

    if (!time || !delta || !sequence || !seed) return STATUS_INVALID_PARAMETER;

    if (!initialized)
    {
        ULONGLONG state, machine = (ULONGLONG)(unsigned int)gethostid();
        struct stat st;
        struct timeval tv;

        /* mix in machine identity, process start time and current time */
        if (stat( "/proc/self", &st ) != -1) machine ^= (ULONGLONG)st.st_ctime << 17;
        if (gettimeofday( &tv, NULL ) != -1) machine ^= ((ULONGLONG)tv.tv_sec << 7) ^ tv.tv_usec;
        state = (machine ^ ((ULONGLONG)wine_cached_unix_pid() * 0x9e3779b97f4a7c15)) | 1;

        time_limit.QuadPart = splitmix64_next( &state ) & 0x0fffffffffffffffull;  /* 60-bit unique id */
        if (!time_limit.QuadPart) time_limit.QuadPart = 1;
        delta_high = (ULONG)(splitmix64_next( &state ) >> 40) | 1;
        seed_value = (ULONG)splitmix64_next( &state );
        sequence_number = 1;
        initialized = 1;
    }

    time->QuadPart = time_limit.QuadPart;
    *delta = delta_high;
    *sequence = sequence_number++;
    *(ULONG *)seed = seed_value;

    return STATUS_SUCCESS;
}
