/*
 * Copyright 2017 Jactry Zeng for CodeWeavers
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

#include <windows.h>
#include <stdio.h>
#include <ctype.h>
#include <wchar.h>
#include <winhttp.h>

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(winepowershell);

HRESULT WINAPI AppxRegisterPackageManifest(const WCHAR *manifest_path);

static const WCHAR *get_command_arguments(const WCHAR *cmdline)
{
    BOOL in_quotes = FALSE;
    const WCHAR *p = cmdline;

    if (!p) return L"";
    while (*p && (*p == L' ' || *p == L'\t')) p++;
    while (*p)
    {
        if (*p == L'"') in_quotes = !in_quotes;
        else if (!in_quotes && (*p == L' ' || *p == L'\t'))
        {
            while (*p == L' ' || *p == L'\t') p++;
            return p;
        }
        p++;
    }
    return p;
}

static BOOL handle_add_appx_package(int argc, WCHAR *argv[])
{
    int i, j;
    BOOL found_cmd = FALSE;
    WCHAR path[MAX_PATH] = {0};

    for (i = 1; i < argc; i++)
    {
        if (!argv[i]) continue;
        if (wcsstr(argv[i], L"Add-AppxPackage") || wcsstr(argv[i], L"add-appxpackage") ||
            wcsstr(argv[i], L"ADD-APPXPACKAGE"))
        {
            found_cmd = TRUE;
            break;
        }
    }
    if (!found_cmd) return FALSE;

    /* Check 1: single quotes '...' inside a single argument or spanning arguments */
    for (i = 1; i < argc; i++)
    {
        const WCHAR *str = argv[i];
        const WCHAR *q1 = wcschr(str, L'\'');
        if (q1)
        {
            const WCHAR *q2 = wcschr(q1 + 1, L'\'');
            if (q2)
            {
                size_t n = q2 - q1 - 1;
                if (n < MAX_PATH)
                {
                    memcpy(path, q1 + 1, n * sizeof(WCHAR));
                    path[n] = 0;
                    break;
                }
            }
            else
            {
                lstrcpynW(path, q1 + 1, MAX_PATH);
                for (j = i + 1; j < argc; j++)
                {
                    const WCHAR *end_q = wcschr(argv[j], L'\'');
                    lstrcatW(path, L" ");
                    if (end_q)
                    {
                        size_t cur_len = lstrlenW(path);
                        size_t part_len = end_q - argv[j];
                        if (cur_len + part_len < MAX_PATH)
                        {
                            memcpy(path + cur_len, argv[j], part_len * sizeof(WCHAR));
                            path[cur_len + part_len] = 0;
                        }
                        break;
                    }
                    else
                    {
                        lstrcatW(path, argv[j]);
                    }
                }
                if (path[0]) break;
            }
        }

        /* Double quotes "..." */
        q1 = wcschr(str, L'"');
        if (q1)
        {
            const WCHAR *q2 = wcschr(q1 + 1, L'"');
            if (q2)
            {
                size_t n = q2 - q1 - 1;
                if (n < MAX_PATH)
                {
                    memcpy(path, q1 + 1, n * sizeof(WCHAR));
                    path[n] = 0;
                    break;
                }
            }
            else
            {
                lstrcpynW(path, q1 + 1, MAX_PATH);
                for (j = i + 1; j < argc; j++)
                {
                    const WCHAR *end_q = wcschr(argv[j], L'"');
                    lstrcatW(path, L" ");
                    if (end_q)
                    {
                        size_t cur_len = lstrlenW(path);
                        size_t part_len = end_q - argv[j];
                        if (cur_len + part_len < MAX_PATH)
                        {
                            memcpy(path + cur_len, argv[j], part_len * sizeof(WCHAR));
                            path[cur_len + part_len] = 0;
                        }
                        break;
                    }
                    else
                    {
                        lstrcatW(path, argv[j]);
                    }
                }
                if (path[0]) break;
            }
        }
    }

    /* Check 2: if no quoted string found, look for tokens following -Register or -Path */
    if (!path[0])
    {
        for (i = 1; i < argc; i++)
        {
            const WCHAR *arg = argv[i];
            if (!wcsicmp(arg, L"-Register") || !wcsicmp(arg, L"/Register") ||
                !wcsicmp(arg, L"-register") || !wcsicmp(arg, L"--register") ||
                !wcsicmp(arg, L"-Path") || !wcsicmp(arg, L"/Path") ||
                !wcsicmp(arg, L"-path"))
            {
                if (i + 1 < argc && argv[i + 1][0] != L'-' && argv[i + 1][0] != L'/')
                {
                    lstrcpynW(path, argv[i + 1], MAX_PATH);
                    for (j = i + 2; j < argc; j++)
                    {
                        if (argv[j][0] == L'-' || argv[j][0] == L'/') break;
                        lstrcatW(path, L" ");
                        lstrcatW(path, argv[j]);
                    }
                    break;
                }
            }
        }
    }

    /* Check 3: search for tokens containing path separators or .xml */
    if (!path[0])
    {
        for (i = 1; i < argc; i++)
        {
            const WCHAR *arg = argv[i];
            if (!wcsicmp(arg, L"-command") || !wcsicmp(arg, L"/command")) continue;
            if (!wcsicmp(arg, L"Add-AppxPackage")) continue;
            if (arg[0] == L'-' || arg[0] == L'/') continue;

            if (wcschr(arg, L'\\') || wcschr(arg, L'/') || wcsstr(arg, L".xml") || wcsstr(arg, L".XML"))
            {
                lstrcpynW(path, arg, MAX_PATH);
                for (j = i + 1; j < argc; j++)
                {
                    if (argv[j][0] == L'-' || argv[j][0] == L'/') break;
                    lstrcatW(path, L" ");
                    lstrcatW(path, argv[j]);
                }
                break;
            }
        }
    }

    /* Strip any leading or trailing quotes/spaces */
    while (path[0] == L' ' || path[0] == L'\'' || path[0] == L'"')
        memmove(path, path + 1, (lstrlenW(path)) * sizeof(WCHAR));
    while (path[0] && (path[lstrlenW(path) - 1] == L' ' ||
                       path[lstrlenW(path) - 1] == L'\'' ||
                       path[lstrlenW(path) - 1] == L'"'))
        path[lstrlenW(path) - 1] = 0;

    if (path[0])
    {
        HRESULT hr;
        WINE_TRACE("Add-AppxPackage intercepted, registering manifest: %s\n", wine_dbgstr_w(path));
        hr = AppxRegisterPackageManifest(path);
        WINE_TRACE("AppxRegisterPackageManifest returned hr=0x%08lx\n", hr);
        return TRUE;
    }

    return FALSE;
}

/* The real PowerShell (PowerShell Core is MIT open-source). The MSI's
 * default layout is %ProgramFiles%\PowerShell\<major>\pwsh.exe. */
static const WCHAR pwsh_msi_urlW[] =
    L"https://github.com/PowerShell/PowerShell/releases/download/"
    L"v7.7.1/PowerShell-7.7.1-win-x64.msi";

static BOOL pwsh_find( WCHAR *path, SIZE_T cap )
{
    static const WCHAR *candidates[] =
    {
        L"%ProgramFiles%\\PowerShell\\7\\pwsh.exe",
        L"%ProgramFiles%\\PowerShell\\6\\pwsh.exe",
        L"%ProgramFiles%\\PowerShell\\pwsh.exe",
    };
    WCHAR expanded[MAX_PATH];
    int i;

    for (i = 0; i < ARRAY_SIZE( candidates ); i++)
    {
        if (!ExpandEnvironmentStringsW( candidates[i], expanded, MAX_PATH )) continue;
        if (GetFileAttributesW( expanded ) == INVALID_FILE_ATTRIBUTES) continue;
        if (wcslen( expanded ) >= cap) continue;
        lstrcpyW( path, expanded );
        return TRUE;
    }

    /* MSIX-registered PowerShell (the Store/mirror installs): glob the
     * WindowsApps root for Microsoft.PowerShell_<ver> packages. */
    {
        WCHAR winapps[MAX_PATH];
        WIN32_FIND_DATAW fd;
        HANDLE h;

        if (!ExpandEnvironmentStringsW( L"%ProgramFiles%\\WindowsApps\\Microsoft.PowerShell_*",
                                        winapps, MAX_PATH )) return FALSE;
        h = FindFirstFileW( winapps, &fd );
        if (h == INVALID_HANDLE_VALUE) return FALSE;
        do
        {
            WCHAR probe[MAX_PATH], *slash;
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
            slash = wcsrchr( winapps, '\\' );
            if (!slash) continue;
            lstrcpynW( slash + 1, fd.cFileName, MAX_PATH - lstrlenW( winapps ) );
            lstrcpynW( probe, winapps, MAX_PATH );
            lstrcatW( probe, L"\\pwsh.exe" );
            if (GetFileAttributesW( probe ) == INVALID_FILE_ATTRIBUTES) continue;
            if (wcslen( probe ) >= cap) continue;
            lstrcpyW( path, probe );
            FindClose( h );
            return TRUE;
        } while (FindNextFileW( h, &fd ));
        FindClose( h );
    }
    return FALSE;
}

static BOOL download_file( const WCHAR *url, const WCHAR *dest_path )
{
    HINTERNET session, connect, request;
    BOOL ret = FALSE;
    HANDLE file;
    DWORD written;

    session = WinHttpOpen( L"winepowershell", WINHTTP_ACCESS_TYPE_NO_PROXY,
                           WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
    if (!session) return FALSE;

    connect = WinHttpConnect( session, L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0 );
    if (connect)
    {
        request = WinHttpOpenRequest( connect, L"GET",
                                      L"/PowerShell/PowerShell/releases/download/v7.7.1/PowerShell-7.7.1-win-x64.msi",
                                      NULL, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      WINHTTP_FLAG_SECURE );
        if (request)
        {
            if (WinHttpSendRequest( request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0 ) &&
                WinHttpReceiveResponse( request, NULL ))
            {
                file = CreateFileW( dest_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL );
                if (file != INVALID_HANDLE_VALUE)
                {
                    DWORD size;
                    char buffer[65536];
                    ret = TRUE;
                    while (WinHttpReadData( request, buffer, sizeof(buffer), &size ) && size)
                    {
                        if (!WriteFile( file, buffer, size, &written, NULL ) || written != size)
                        {
                            ret = FALSE;
                            break;
                        }
                    }
                    CloseHandle( file );
                    if (!ret) DeleteFileW( dest_path );
                }
            }
            WinHttpCloseHandle( request );
        }
        WinHttpCloseHandle( connect );
    }
    WinHttpCloseHandle( session );
    return ret;
}

static int pwsh_install_and_spawn( const WCHAR *pwsh_path, SIZE_T cap )
{
    WCHAR msi_path[MAX_PATH], cmd[MAX_PATH * 2];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    DWORD exit_code = 0;
    BOOL spawned;

    if (!GetTempPathW( MAX_PATH, msi_path )) return 1;
    lstrcatW( msi_path, L"PowerShell-7.7.1-win-x64.msi" );

    WINE_TRACE( "downloading the PowerShell installer\n" );
    if (!download_file( pwsh_msi_urlW, msi_path ))
    {
        WINE_ERR( "the PowerShell installer download failed\n" );
        return 1;
    }

    lstrcpyW( cmd, L"msiexec.exe /i \"" );
    lstrcatW( cmd, msi_path );
    lstrcatW( cmd, L"\" /qn" );

    memset( &si, 0, sizeof(si) );
    si.cb = sizeof(si);
    WINE_TRACE( "installing PowerShell via msiexec\n" );
    if (!CreateProcessW( NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi ))
    {
        WINE_ERR( "failed to spawn msiexec, err %lu\n", GetLastError() );
        DeleteFileW( msi_path );
        return 1;
    }
    WaitForSingleObject( pi.hProcess, INFINITE );
    CloseHandle( pi.hThread );
    CloseHandle( pi.hProcess );
    DeleteFileW( msi_path );

    if (!pwsh_find( (WCHAR *)pwsh_path, cap ))
    {
        WINE_ERR( "the PowerShell install did not produce pwsh.exe\n" );
        return 1;
    }
    return -1;  /* the caller spawns pwsh_path itself */
}

/* Delegate to the builtin cmd.exe console shell. The pseudoconsole/stdio
 * handles are inherited, so a terminal hosting this stub through a pty gets
 * a live interactive session instead of a stub exit. This is NOT PowerShell
 * semantics, but a live console shell beats a silent stub exit. */
static int delegate_to_cmd(void)
{
    static const WCHAR cmdlineW[] = L"cmd.exe";
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    DWORD exit_code = 0;

    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);

    if (!CreateProcessW( NULL, (WCHAR *)cmdlineW, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi ))
    {
        WINE_ERR( "failed to spawn cmd.exe, err %lu\n", GetLastError() );
        return 1;
    }
    WaitForSingleObject( pi.hProcess, INFINITE );
    GetExitCodeProcess( pi.hProcess, &exit_code );
    CloseHandle( pi.hThread );
    CloseHandle( pi.hProcess );
    return exit_code;
}

int __cdecl wmain(int argc, WCHAR *argv[])
{
    WCHAR pwsh_path[MAX_PATH];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    WCHAR *args;
    size_t cmd_len;
    WCHAR *child_cmd;
    DWORD res = 0;

    if (handle_add_appx_package(argc, argv))
        return 0;

    /* Already installed: spawn the real PowerShell directly. */
    if (pwsh_find( pwsh_path, ARRAY_SIZE( pwsh_path )))
    {
        res = 0;
    }
    else
    {
        if (MessageBoxW( NULL,
                L"The component 'PowerShell' is not available in this Wine prefix.\n\nInstall now?",
                L"Wine", MB_OKCANCEL | MB_ICONQUESTION ) != IDOK)
            return delegate_to_cmd();

        res = pwsh_install_and_spawn( pwsh_path, ARRAY_SIZE( pwsh_path ) );
        if (res != (DWORD)-1) return res;
    }

    args = get_command_arguments( GetCommandLineW() );
    cmd_len = lstrlenW( pwsh_path ) + lstrlenW( args ) + 16;
    child_cmd = malloc( cmd_len * sizeof(WCHAR) );
    if (!child_cmd) return 1;

    if (args && *args)
        swprintf( child_cmd, cmd_len, L"\"%s\" %s", pwsh_path, args );
    else
        swprintf( child_cmd, cmd_len, L"\"%s\" -NoLogo -NoExit", pwsh_path );

    WINE_TRACE( "spawning %s\n", wine_dbgstr_w(child_cmd) );
    memset( &si, 0, sizeof(si) );
    si.cb = sizeof(si);

    if (!CreateProcessW( NULL, child_cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi ))
    {
        WINE_ERR( "failed to spawn pwsh, err %lu\n", GetLastError() );
        free( child_cmd );
        return delegate_to_cmd();
    }
    WaitForSingleObject( pi.hProcess, INFINITE );
    GetExitCodeProcess( pi.hProcess, &res );
    CloseHandle( pi.hThread );
    CloseHandle( pi.hProcess );
    free( child_cmd );
    return res;
}
