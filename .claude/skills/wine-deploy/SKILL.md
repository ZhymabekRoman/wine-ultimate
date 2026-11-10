---
name: wine-deploy
description: "Atomic Wine binary deployment across build, install staging, prefix system32, and share/wine directories with MD5 checksum verification. Use whenever compiling or updating any Wine DLL, program, or loader binary."
---

# Wine Atomic Deployment Protocol

Never copy compiled binaries to `lib/wine/` alone. Physical DLLs in `system32` and `share/wine/` shadow builtin search paths and cause hundreds of turns of stale-binary ghost debugging.

## Mandatory Tool
Always execute:
```bash
/var/tmp/wine-tools/deploy-dll.sh <target> [--prefix <prefix_path>]
```

## Supported Targets
- **DLLs**: `/var/tmp/wine-tools/deploy-dll.sh webview2loader` (copies to `lib/wine/x86_64-windows/` AND `<prefix>/drive_c/windows/system32/`)
- **Preloader**: `/var/tmp/wine-tools/deploy-dll.sh loader/wine-preloader` (copies to `bin/wine-preloader` AND `bin/wine64-preloader`)
- **Server**: `/var/tmp/wine-tools/deploy-dll.sh server/wineserver` (copies to `bin/wineserver`)
- **Setup Registry**: `/var/tmp/wine-tools/deploy-dll.sh wine.inf` (copies to `lib/wine/wine.inf` AND `share/wine/wine.inf`)

## Verification Rule
The tool verifies matching MD5 checksums across all target destinations before returning exit code 0. If MD5 check fails, the gate must not run.
