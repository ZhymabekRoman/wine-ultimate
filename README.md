# wine-ultimate — WinUI 3 / Windows App SDK & Performance Stack for Wine

> **Honest disclaimer:** `wine-ultimate` is an experimental AI-assisted Wine fork ("AI-slop" by traditional Wine upstream standards — large, rapidly-iterated C/ASM subsystems built and verified with automated profiling, Wine test suites, and live WinUI 3 / UWP app gates, not upstream-reviewed patches). It is **not** clean upstream Wine and should be evaluated by its measured benchmarks, Wine test results, and clean-room legality below.
>
> **Goals & Direction:** Our goals are getting real UWP / WinUI 3 apps working, increasing Windows compatibility, and making Wine faster — which has led to aggressive and sometimes questionable low-level designs (~880+ commits on top of upstream Wine 11.10: custom shared-memory arenas, inline ASM fast-paths, and rapid WinRT surface stubs). Most architectural directions and priorities were human-advised by the repository author (not a C developer), with AI agents handling C/ASM implementation, profiling, and test verification.
>
> **Models used:** `gemini-4-hydrogen`, `gemini-4-argon`, `gemini-3.8-flash`, and a local custom `strata` model (`heretic-v2-iq4_xs-plus`, `IQ4_XS` 4-bit quantization with `k8v4` KV cache).

---

## Why `wine-ultimate` is Legal (Clean-Room Builtin Implementation)

`wine-ultimate` was implemented as an explicit clean-room alternative to [designgears/wine-uwp](https://github.com/designgears/wine-uwp) — while `wine-uwp` harvests Microsoft's own system frameworks (`Windows.UI.Xaml.dll`, `CoreMessaging.dll`, app-model DLLs) locally from a Windows 11 evaluation ISO on the user's machine, we reject relying on Microsoft ISO system DLLs and instead reimplement the WinRT/XAML/DComp stack as clean-room Wine builtins.

1. **Zero Microsoft binaries redistributed**: This repository contains only LGPL-2.1+ Wine C/header/IDL source code (`dlls/`, `server/`, `include/`, `loader/`). No Windows DLLs, `.winmd` files, or proprietary Microsoft binaries are committed, linked, or shipped.
2. **Clean-room API/ABI reimplementation**: Every WinRT/UWP/WinUI/DirectComposition interface (`windows.ui.xaml`, `windows.ui.composition`, `dcomp`, `windows.storage`, `windows.web`, `windows.applicationmodel`, `appxdeploymentclient`, `cabinet` MSZIP) is implemented from scratch in C against public Windows SDK IDL/WinMD interface contracts, documented COM vtable slot layouts, and observed runtime error/query behavior (`QueryInterface`, `RoGetActivationFactory`).
3. **User-supplied app packages at runtime**: Any UWP/WinUI 3/DesktopBridge app (`Calculator`, `Notepad`, `Winget`, `Clock`, `Store`, `Paint`, `WhatsApp`) is supplied by the user's own local prefix/MSIX packages at runtime; `AppxManifest.xml` `<InProcessServer>` resolution (`combase`) simply loads the user's existing package DLLs the same way Windows `combase.dll` does.

---

## Verified App Status (`ultimate-sync`, Dec 2026)

| App | Status | Verified Behavior & Evidence |
|---|---|---|
| **Windows Calculator** (`CalculatorApp.exe`) | **PASS** | Full GPU SDF + Glyph Atlas + AOT XBF (`7 + 8 = 15` via mouse & keyboard, Hamburger menu, Programmer mode `HEX/DEC/BIN/QWORD`); cold TTW cut `1,130 ms → 625–669 ms` (`396–408 ms` warm server), `2560×1376` crisp on Xorg `:1` |
| **Windows 11 Notepad** (`Notepad.exe`) | **PASS** | `TabView` (`Untitled` + `+`), `MenuBar` (`File / Edit / View`), Settings gear, `RichEditD2DPT` typing, `Ctrl+S` save/reopen, status bar (`Ln 1, Col 1 \| 100% \| Windows (CRLF) \| UTF-8`); `923 ms` cold TTW |
| **Microsoft Paint** (`mspaint.exe`) | **PASS** | Full WinUI 3 ribbon (`File / Edit / View`, `Selection`, `Image`, `Tools`, `Brushes`, `Shapes`, 30-color palette + color wheel, `Copilot`, `Layers`), rulers, canvas sliders (`1260×791` SwapChain present) |
| **WinUI 3 Gallery** (`WinUIGallery.exe`, WASDK 2.5) | **PASS** | Full native WinUI 3 showcase via `winget`: titlebar + search box, 18-icon `NavigationView` rail + Settings gear, hero banner, sample cards (`Getting started`, `Design`, `WinUI on GitHub`, `Community Toolkit`), `Recent`/`Favorites` pills, `AcrylicBrush`/`AppWindow`/`Badge notifications` grid |
| **Windows Sound Recorder** (`VoiceRecorder.exe`) | **PASS** | Full UI (`1020×740`) via `winget`: titlebar + microphone icon, microphone selector + chevron, red circular record button, `0 : 0 : 0 . 0 / 0 : 0 : 0` timer readout |
| **Windows Clock** (`Time.exe`) | **PASS** | `MinVersion` framework dependency resolution selects `Microsoft.VCLibs.140.00` `14.0.33519.0`, unblocking Win2D `CanvasGeometry`; renders full Clock window (`Stay on track with focus sessions` / `Get started`), alive 16s, 0 crashes |
| **Microsoft Photos** (`Photos.exe`) | **PASS** | D2D1 → `CLSID_D2D1ColorManagement` → `D2DCompositionDrawingSurface` → `DComp` pipeline decodes and renders PNG images in the viewer + empty-state gallery UI, alive 15s, 0 crashes |
| **Snipping Tool** (`SnippingTool.exe`) | **PASS** | 824 MiB `.msixbundle` installs via `winget`; renders dark `#202020` `500×200` Fluent toolbar (`+ New`, `ToggleSwitch`, two `DropDownButton`s, Text Actions, Smart Snip); `+ New` delivers `Click[0]` (`hr=0`) cleanly |
| **Sticky Notes** (`Microsoft.Notes.exe`) | **PASS (UI)** | Installs via `winget`, launches with zero env vars; all 3 windows (`MainView`, `#FFF7D1` `NoteWindow`, `OnboardingWindow`) render concurrently (`IRichEditBox2`, `Windows.UI.Input.Inking`, `IInkCanvas`, `AppWindow`); sync gated on OS account (`WebAuthenticationCoreManager`) |
| **Shapr3D** (`Shapr3D.exe`) | **PASS (Onboarding)** | Renders `Shapr3D` window (`1010×740`): `Accelerated Design Flow Across Devices`, `Get Started`, `Log In`, `English` selector |
| **Windows Package Manager (`winget.exe`)** | **PASS** | `winget source update` (`source2.msix` via `IAppxFactory` + `windows.web` + `cabinet` MSZIP), `winget search`, `winget list`, and E2E `winget install` (`.msix` / `.msixbundle` up to 2 GiB + Win32 installers) |
| **PowerShell 7** (`pwsh.exe`) | **PASS** | `pwsh.exe` `7.4.6` CLI execution (`rc=0`) |
| **AppInstaller** (`AppInstaller.exe`) | **PASS** | `.msix` & `.msixbundle` (`IAppxDigestProvider`, `IAppxManifestPackageId2`, PRI, `AddPackageOptions`, `AddPackageByUriAsync`) E2E |
| **WhatsApp Desktop** (`WhatsApp.Root.exe`) | **PASS (Startup / Onboarding)** | Reaches native `"Welcome to WhatsApp"` / `"Log in"` + SwapChain window (`28/28` host bridges `S_OK`, `IGridStatics` WinUI 3 MIDL3 ABI fixed, `wineserver` message-pump storm cut `−83.4%`) |
| **Microsoft Store** (`WinStore.App.exe`) | **PARTIAL** | Renders `Microsoft Store` titlebar, search box, profile icon, animated `ProgressRing` / skeleton cards, Search → PDP; Store auth/acquisition still partial |
| **Windows Media Player** (`Music.UI.exe`) | **PARTIAL** | Installs via `winget`; `App.xbf` + `IXamlMetadataProvider` + `CustomXamlResourceLoader` + in-memory `esent.dll` (`EntClientDb.edb` / `tblStatus`, 42 `Jet*` APIs) initialize with 0 crashes; renders dark `#1f1f1f` frame (`1012×706`) |
| **Windows Terminal** (`WindowsTerminal.exe`) | **IN PROGRESS** | Installs v1.25.3131.0 via `winget --source winget`; passes `AttachToWindow` and `RowDefinition` QI; currently blocked on `TerminalApp.XamlMetaDataProvider` standalone activation (`TerminalApp.dll+0x6daa4`) |

<details>
<summary>Screenshots (click to expand)</summary>

### Windows Calculator
![Windows Calculator](docs/screenshots/calculator.png)

### Microsoft Paint
![Microsoft Paint](docs/screenshots/mspaint.png)

### Windows Clock
![Windows Clock](docs/screenshots/clock.png)

### Microsoft Store
![Microsoft Store](docs/screenshots/store.png)

### Shapr3D
![Shapr3D](docs/screenshots/shapr3d.png)

</details>

---

## Architecture & Subsystem Stack (`ultimate-sync`)

### 1. Server Shared-Memory Arenas (`<server_dir>/*_shm` & `pe_reloc_*.shm`)
- **`reg_shm`** (`server/registry.c`, `dlls/ntdll/unix/registry.c`): Read-only `MAP_SHARED` snapshot of registry keys, values, handle map, negative opens, and per-key enumeration snapshots (`NtEnumerateKey` / `NtEnumerateValueKey` `e6b4d0dee`).
- **`alpc_shm`** (`server/alpc.c`, `dlls/ntdll/unix/alpc.c`): Shared `PROT_READ | PROT_WRITE` arena (`512` ports × `16` ring slots) for zero-RPC ALPC query and datagram fast-paths.
- **`obj_shm`** (`server/handle.c`, `dlls/ntdll/unix/server.c`): Read-only `MAP_SHARED` handle/object table with seqlocks for zero-RPC `NtQueryObject` / `NtCompareObjects`.
- **`iocp_shm` + `io_uring`** (`server/completion.c`, `dlls/ntdll/unix/{sync.c,io_uring.h,file.c}`): Shared `256 × 256` IOCP completion ring fed directly by Linux `io_uring` CQEs (`aa4ebe048`).
- **`msg_shm`** (`server/queue.c`, `dlls/win32u/message.c`): Per-thread `64`-slot `MAP_SHARED` posted-message ring + masked `get_queue_status()` wait-mask fix (`f0b218850`).
- **`win_tree_shm`** (`server/window.c`, `dlls/win32u/window.c`): Read-only `4,096`-node `MAP_SHARED` window tree for zero-RPC hierarchy and hit-test queries.
- **`pipe_shm`** (`server/named_pipe.c`, `dlls/ntdll/unix/file.c`): Per-pipe `64 KiB` `MAP_SHARED` bidirectional ring for `ncalrpc`/`ncacn_np`.
- **`pe_reloc_*.shm`** (`dlls/ntdll/unix/virtual.c`): Cross-process shared relocated read-only PE sections keyed by `(dev, ino, size, mtime, reloc_base)`.

### 2. Core `ntdll`, `kernelbase`, `win32u`, Networking & Media Fast-Paths
- **Client-local sync handles** (`dlls/ntdll/unix/sync.c`, `156aa7732`): `16,384`-slot `0x40000000`-tagged unnamed Event/Semaphore futex pool with automatic promotion via `server_promote_local_handles()`.
- **File & path caches** (`dlls/ntdll/unix/file.c`, `kernelbase/file.c`): `50 ms` `path_cache` lease, `2048`-slot negative xattr cache (`134f12d30`), `dos_drive_cache` + `fd_drive_cache` (`7153d8b32`), `dos_to_nt_path_fast()` stack path (`041e7ed13`), `wine_cached_unix_pid()` (`6ee043941`).
- **Virtual memory & loader** (`dlls/ntdll/{unix/virtual.c,loader.c,heap.c,signal_x86_64.c}`): Private `SEC_RESERVE` commit bitmap (`932e5874f`), `WINEPATH`/`PATH` directory-indexed DLL lookup (`04cfe956a`), TEB lock-free small-block heap magazine (`56044aa58`), PE-side x86-64 `NtContinue` fast-path (`905d71613`), direct `KUSER_SHARED_DATA` `GetSystemTimeAsFileTime` + opt-in `inline_patch` (`c65b684a4`).
- **Graphics, Font & Input** (`win32u`, `wined3d`, `winex11.drv`, `winebus.sys`, `mfplat`, `winegstreamer`): `256` striped `gdi_buckets` (`cbdb59190`), `512`-slot `TextExtent` cache, Fontconfig binary face cache (`880261c2c`), TLS `MakeCurrent` elision + split EGL init (`c76552d68`), `wined3d` `inline_cs` Vulkan ring (`e19fcbf0b`), Vulkan Video / VA-API zero-copy `MFPlat` (`dc869f41f`), lazy `SDL_Init` + `DisableUdevd=1` (`06a0e6792`), user-space `IOCTL_AFD_POLL` (`38d4494a0`).
- **COM / Networking / CRT** (`combase`, `oleaut32`, `secur32`, `dnsapi`, `iphlpapi`, `msvcrt`): `RoGetActivationFactory` 512-bucket cache + `AppxManifest.xml` `<InProcessServer>` auto-registration (`eb416adad`, `6a7739fac`), lockless `CoGetApartmentType`/GIT (`451124c94`), `TLBFuncIndex` (`14a2bcc59`), Schannel TLS tickets (`e7669c4db`), `DnsQueryEx` TTL (`e75b18d12`), `iphlpapi` 2s snapshot (`cbc9a873a`), AVX2/SSE2 UTF-8 + CRT (`a4e8ecfb3`).

### 3. Clean-Room WinRT / UWP / WinUI / Packaging & Storage Stack
- **`windows.ui.xaml`** (modularized — all `.c` units ≤ 2,465 lines): XBF v2 parser + AOT `'XBFA'` disk cache, GPU-native instanced SDF + glyph atlas renderer (`gpu_renderer.c`), full `FontFamily` fallback + bundled `.ttf` resolution (`uwp_fonts.c`), centralized UWP vs WinUI 3 dialect/ABI routing (`xaml_dialect.c`, MIDL3 `IGridStatics`, `IReferenceTracker`), `NavigationView`, `MenuBar`, `TabView`, `RichEditD2DPT` / `IRichEditBox2` / `IInkCanvas` / `CoreWebView2` host bridge, `CustomXamlResourceLoader`, and animated `ProgressRing`.
- **`windows.ui.composition` + `dcomp` + `d2d1` + `wined3d`/`dxgi`**: WinUI 3 `ICompositor` / `ICompositor4–6`, `ICompositionDrawingSurface` (`CreateVirtualSurface`), `CompositionGeometricClip`, `RedirectVisual`, `ShapeVisual`, `CLSID_D2D1ColorManagement`, `IDXGISurface2` subresource fallback, and zero-copy DComp external-memory UUID matching with automatic POSIX SHM fallback.
- **`windows.ui` + `windows.applicationmodel` + `windows.system.threading` + `windows.media*`**: `Microsoft.UI.Windowing.AppWindow` & `Windows.UI.WindowManagement.AppWindow` (`windowing.c`), `NotesWindowManagerPreview`, `Windows.UI.Input.Inking`, `ThreadPoolTimer` (`TimerDestroyedHandler`, wired into `configure.ac`), `MediaPlaybackList`, `IMediaPlayer3`/`MediaPlaybackSession`, and `CharacterGroupings`.
- **`appxdeploymentclient` + `windows.storage` + `windows.storage.applicationdata` + `windows.web` + `cabinet` + `esent`**: ZIP64 `CLSID_AppxFactory` / `CLSID_AppxBundleFactory` (up to 2 GiB `.msixbundle`), `uap:Protocol` registration, `MinVersion`-aware `<PackageDependency>` framework resolution in `ntdll/loader.c` (zero `WINE_PACKAGE_*` env vars), modularized 7-file `windows.storage` (`AppDataPaths`, `QueryOptions`, `StorageFileQueryResult`, `KnownFolders`, `StorageLibrary`), registry-backed `ApplicationDataContainer` hierarchy, `COMPRESS_ALGORITHM_MSZIP`, and a thread-safe in-memory `esent.dll` ESE engine (42 `Jet*` APIs + `esent:esent` unit tests).

---

## Measured Performance & Test Results (`ultimate-sync`)

- **WhatsApp `wineserver` Message-Pump Storm (`f0b218850`)**: `get_message` `124,158 → 42` (**−99.97%**), `set_queue_mask` `46,862 → 16` (**−99.97%**), `event_op` `41,412 → 22` (**−99.95%**); total startup RPCs `270,970 → 44,912` (**−83.4%**).
- **`reg_shm` Enumeration Snapshots (`e6b4d0dee`)**: `CalculatorApp.exe` `enum_key_value` `46,038 → 6,660` (**−85.5%**), total RPCs `88,460 → 50,992` (**−42%**), cold TTW `1,130 ms → 669 ms` (**−41%**).
- **Cold-Start Syscall Cuts (`06a0e6792`, `880261c2c`, `134f12d30`, `7153d8b32`)**: `openat` `77,098 → 15,306`, `newfstatat` `97,767 → 28,738`, `getxattr` `11,806 → 0`, `dosdevices/c:` `readlink` `496 → 14` (**−97%**).
- **PE-Side `NtContinue` Fast-Path (`905d71613`)**: `RaiseException + VEH` (`N=50,000`): `210.5 ns → 48.6 ns/exception` (**4.33× speedup**).
- **`GetSystemTimeAsFileTime` + Opt-In `inline_patch` (`c65b684a4`)**: `Tick64+Time+Heap` `66.39 ns → 3.31 ns/iter` (**20× faster** without IAT patching); `CalculatorApp.exe` cold start `-107 ms` (`731–734 ms → 625–626 ms`).
- **256 Striped `gdiobj` Bucket Locks (`cbdb59190`)**: 4-thread GDI throughput `0.69 M → 2.63 M iters/s` (**3.83× higher**).
- **Client-Side `SEC_RESERVE` Commit Bitmap (`932e5874f`)**: `WhatsApp` `add_mapping_committed_range` RPCs `3,009 → 0` (**−100%**).
- **`WINEPATH`/`PATH` DLL Directory Index (`04cfe956a`)**: `CalculatorApp.exe` `.dll` `c0000034` probes `130 → 67` (**−48.5%**); 50-round bench `10.74 ms → 6.11 ms` (**−43.1%**).
- **Wine Test Suites & Automated Gate (0 regressions on modified lanes)**:
  - `gate-all.sh --backend xvfb`: **12/12 PASS** (`ntdll-loader` 70/0, `appxdeployment` 139/0, `windows-ui` 226/0, `winsec-credentials` 170/0, `twinapi-appcore` 734/0, `wam-dataexchange` 589/0, `dataexchange` 46/0, `windows-system-launcher` 42/0, `windows-system-user` 103/0, `graphics` 50/0, `textinput` 89/0, `mediacontrol` 134/0).
  - Unit suites: `windows.ui.xaml:xaml` **354/0**, `dcomp:dcomp` **1,529/0** (25 todo), `dxgi:dxgi` **8,269/0**, `combase:roapi` **1,018/0** (16 todo), `resources.core:core` **334/0**, `windows.storage:storage` **168/0**, `appxdeploymentclient:deployment` **139/0**, `windows.ui:corewindow` **96/0**, `windows.storage.applicationdata:data` **27/0** (2 todo), `windows.media.playback.mediaplayer:mediaplayer` **20/0**, `windows.system.threading:threading` **18/0**, `esent:esent` **0 failures**, `cabinet_test` **506/506**, `ntdll:thread` 67/67, `ntdll:time` 10,662/10,662, `kernel32:time` 2,358/2,358, `gdi32:bitmap` 1,549,034/1,549,034, `gdi32:dc` 1,657/1,657, `gdi32:gdiobj` 170/170, `ws2_32:sock` 0 failures.

---

## Build

Canonical branch: [`ultimate-sync`](../../tree/ultimate-sync) (upstream Wine 11.10 base + full stack as real commits; historical patch series live on `patches-archive`).

```bash
git clone -b ultimate-sync git@github.com:ZhymabekRoman/wine-ultimate.git
cd wine-ultimate
mkdir build && cd build
../configure --prefix=/usr/local/wine-ultimate --enable-archs=i386,x86_64
make -j"$(nproc)"
```
