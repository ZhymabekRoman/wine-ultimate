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
| **Windows Package Manager (`winget.exe`)** | **PASS** | `winget source update` (`source2.msix` via `IAppxFactory` + `windows.web` + `cabinet` MSZIP), `winget search`, `winget list`, and E2E `winget install` (`--source winget` & `--source msstore` exit `0`, `.msix` / `.msixbundle` up to 2 GiB + Win32 installers) |
| **PowerShell 7** (`pwsh.exe`) | **PASS** | `pwsh.exe` `7.4.6` CLI execution (`rc=0`) |
| **AppInstaller** (`AppInstaller.exe`) | **PASS** | `.msix` & `.msixbundle` (`IAppxDigestProvider`, `IAppxManifestPackageId2`, PRI, `AddPackageOptions`, `AddPackageByUriAsync`) E2E |
| **WhatsApp Desktop** (`WhatsApp.Root.exe`) | **PASS (Startup / Onboarding)** | Reaches native `"Welcome to WhatsApp"` / `"Log in"` + SwapChain window (`28/28` host bridges `S_OK`, `IGridStatics` WinUI 3 MIDL3 ABI fixed, `wineserver` message-pump storm cut `−83.4%`) |
| **Microsoft Store** (`WinStore.App.exe`) | **PARTIAL** | Renders `Microsoft Store` titlebar, search box, profile icon, animated `ProgressRing` / skeleton cards, Search → PDP; Store auth/acquisition still partial |
| **Windows Media Player** (`Microsoft.Media.Player.exe` / `Music.UI.exe`) | **PARTIAL** | Installs via `winget`; framework check now passes: `MediaPlaybackList` + lazily synthesized `MediaPlaybackItem` (`windows.media` v3 list, QI-castable face + activation factory) clears the `Media Player cannot start` / `lack of media framework` page → white library root renders, exits ~6 s — `windows.media` answers `{11d3b13a}` (IReferenceTracker ∂ IApplicationDataContainerMethods) from a 21-slot projection singleton, full IObservableVector/`IMediaPlaybackItem` IDL slot order, empty ApplicationDataContainer/`IObservableMap` settings faces; combase routes `RoGetActivationFactory` through the app's own RHBinder `DllGetClassObject` (AppModel `__interop.<class>` CLSID+Server seed, Guid-heap exact-name key probe, generic-key refinement), `windows.media` MediaPlaybackItem answers `{11d3b13a}` from a 33-slot per-class projection vtable; lifetime 6 s → 61 s+ (timeout, no crash): shared 11-slot `{11d3b13a}` projection stub (IUnknown 3 + IReferenceTracker 3 + IApplicationDataContainerMethods 2 + IPropertyValue 3) at .rdata 0xa42e8, per-class records in .data point at it, slots 3-10 are Mda-dictionary thunks; `windows.media` CurrentItem hands out the binder's own projection instance, combase agile factory answers `{11d3b13a}` and adapts class factories lacking `IActivationFactory` (PlaybackRate), `windows.ui` CoreWindow + twinapi `activated_event_args` answer the 11-slot tracker; `{11d3b13a}` dictionary slots served as method records ([slot+0x10] = code, slots 3-4 direct RHBinder jumps) from twinapi `activated_event_args`/`windows.ui` CoreWindow/combase agile factory; `GetContainer`/`CreateContainer`/`Get_Value` hand out allocated `ApplicationDataContainer` + `IObservableMap`/`IMapView` faces; xaml factory + `application_inner` answer the `IMap`2`/`IMapView`2` Resources projections; `windows.globalization` ApplicationLanguages activation factory answers `{11d3b13a}` from a 9-slot Mda projection (IUnknown 3 + Enable/GetCounts + 4 statics methods as direct slots, guarded out regs) and advertises it in factory `GetIids`, its `hstring_vector` view/iterable/ivector faces carry per-face tracker slots — the app consumes `ApplicationLanguages.Languages`/`ManifestLanguages`, root maps light (white) page; wall: iterator projection (app calls `[obj]` of the QI'd `IIterable` face as Mda entry 0 → AV into vtable base, 1 failfast, ~3 s lifetime), then library page data (albums/artists grid) after view load |
| **Windows Terminal** (`WindowsTerminal.exe`) | **IN PROGRESS** | Installs v1.25.3131.0 via `msix-install.py`; tab strip band, pill and title text paint from the adopted app-side `ITabView` peer `TabItems` vector; WinUI framework `IXamlType`s resolve through a base-type map parsed from the installed `Microsoft.UI.Xaml.winmd` (InfoBar type-map AV down to zero, 0 in 3 runs); `IContentControl.Header` (slots 8/9) now stores the boxed header and mirrors strings into element text, and the tab-strip painter reads each item's header through its own `IContentControl` so native `TabViewItem` headers resolve; registering the bundled `OpenConsoleProxy` CLSID {177f0c4a-…} (LocalServer32 → OpenConsole.exe) starts the conpty host, and a newly attached console process now adopts its launch `lpTitle` (PEB WindowTitle) as the console title, so `Windows PowerShell` reaches the settings model's title chain; window + tab pill + content pane stable 121 s x3; next wall: native `TabView::Enroll` → `TitleChanged` → `TabViewItem.Header` subscription leaves the strip on its `Untitled` default |

<details>
<summary>Screenshots (click to expand)</summary>

### Windows Calculator
![Windows Calculator](docs/screenshots/calculator.png)

### Microsoft Paint
![Microsoft Paint](docs/screenshots/mspaint.png)

### WinUI 3 Gallery
![WinUI 3 Gallery](docs/screenshots/winui3_gallery.png)

### Windows Sound Recorder
![Windows Sound Recorder](docs/screenshots/sound_recorder.png)

### Windows Clock
![Windows Clock](docs/screenshots/clock.png)

### Microsoft Store
![Microsoft Store](docs/screenshots/store.png)

### Shapr3D
![Shapr3D](docs/screenshots/shapr3d.png)

### Windows Notepad
![Windows Notepad](docs/screenshots/notepad.png)

### Windows Media Player
![Windows Media Player](docs/screenshots/media_player.png)

### Windows Terminal
![Windows Terminal](docs/screenshots/windows_terminal.png)

</details>

---

## Architecture & Subsystem Stack (`ultimate-sync`)

### 1. Server Shared-Memory Arenas (`<server_dir>/*_shm` & `pe_reloc_*.shm`)
- **`server_create_shm_arena()` / `server_prealloc_fd()`** (`server/request.c`, `04a9307a775`): Unlinks stale arena files and preallocates the 6 `<server_dir>/*_shm` arenas (plus `pipe_shm` `memfd` via `server_prealloc_fd()` directly) using `posix_fallocate` with `ftruncate` fallback so tmpfs `ENOSPC` falls back to RPC instead of `SIGBUS`.
- **`reg_shm`** (`server/registry.c`, `dlls/ntdll/unix/registry.c`, `f07a07f44be`, `e6b4d0dee55`, `5779993189d`): Read-only `MAP_SHARED` registry snapshot (`8,192` value slots `≤ 128 B` name / `≤ 256 B` data, `4,096` handle slots, `2,048` negative-open slots, `8,192` per-key epoch + 64-bit `val_bloom`/`subkey_bloom` slots, `16` enumeration snapshots up to `3,072` values / `24` subkeys) serving `NtOpenKey*` negative lookups, `NtQueryValueKey`, `NtQueryKey`, `NtEnumerateKey`, and `NtEnumerateValueKey` zero-RPC; paired with `64`-entry deferred `close_handles` ring in `dlls/ntdll/unix/server.c` (`e56b1e2d96f`).
- **`alpc_shm`** (`server/alpc.c`, `dlls/ntdll/unix/alpc.c`, `c8a36a732f9`): `PROT_READ | PROT_WRITE` `MAP_SHARED` arena (`512` ports × `16` ring slots, `512 B` max inline payload, plus `4,096` handle slots) for zero-RPC ALPC query and datagram fast-paths.
- **`obj_shm`** (`server/handle.c`, `dlls/ntdll/unix/{server.c,file.c}`, `8a9dc2b5a53`, `e56b1e2d96f`): Read-only `MAP_SHARED` table with seqlocks (`8,192` handle slots + `4,096` object handle-count slots) for zero-RPC `NtQueryObject`, `NtCompareObjects`, and `is_deferrable_key_handle()` validation for batched `close_handles`.
- **`iocp_shm` + `io_uring`** (`server/completion.c`, `dlls/ntdll/unix/{sync.c,io_uring.h,file.c}`, `b2c255f71ac`, `aa4ebe0481b`): `PROT_READ | PROT_WRITE` `MAP_SHARED` arena (`256` IOCP ports × `256`-slot completion ring + `4,096` handle slots) fed directly by Linux `io_uring` CQEs (`32`-entry per-thread sync ring + `256`-entry `g_async_uring`, `pthread_atfork` reset, opt-out `WINE_IO_URING=0`).
- **`msg_shm`** (`server/queue.c`, `dlls/win32u/message.c`, `29a5bf6bfd3`, `f0b21885097`): `PROT_READ | PROT_WRITE` `MAP_SHARED` arena (`4,096` thread queue slots × `64`-entry posted-message ring, spinlock/seqlock + TLS slot cache) paired with masked `get_queue_status()` in `server/queue.c` and `QUEUE_MSG_WAKE_BITS` in `dlls/win32u/message.c`.
- **`win_tree_shm`** (`server/window.c`, `dlls/win32u/window.c`, `39e55361370`, `e5579e8b999`, `acaf5987ff0`): Read-only `MAP_SHARED` snapshot (`4,096`-node window tree + `8,192`-slot `hwnd` hash table, version `3` seqlock) for zero-RPC `get_relative`, `build_hwnd_list`, `children_from_point`, and `get_class_windows` (atom + string matching).
- **`pipe_shm`** (`server/named_pipe.c`, `dlls/ntdll/unix/file.c`, `dlls/rpcrt4/{rpc_transport.c,rpc_message.c}`, `f9925404d54`, `9d5c305631b`): Server-created `memfd_create("wine-pipe")` `MAP_SHARED` bidirectional ring (`end[2]`, `64 KiB` ring per side, `1,024`-entry client `pipe_shm_cache`) accelerating read/write/`FSCTL_PIPE_PEEK`/`FSCTL_PIPE_TRANSCEIVE`, paired with `rpcrt4` `4 KiB` stack-buffer single-fragment `ncalrpc`/`ncacn_np` fast-paths.
- **`pe_reloc_*.shm`** (`dlls/ntdll/unix/virtual.c`, `a6a16148801`): Cross-process `<server_dir>/pe_reloc_<hash>_<reloc_base>.shm` cache of relocated read-only PE sections (PEs ≥ `256 KiB`, up to `252` sections) keyed by FNV-1a `(dev, ino, size, mtime)` + `reloc_base` with atomic temp-file `rename()`.
- **`wine-vfs-dentry` SHM cache** (`dlls/ntdll/unix/file.c`, `596f5fbbfc0`, `7e3b277620d`, `385a252b6b1`, `21ea4553e00`): Inter-process `MAP_SHARED` `/dev/shm/wine-vfs-dentry-<uid>-<server_start_time>` dentry cache (`128` dirs × `512` hash buckets, `65,535` nodes, `2 MiB` name pool, nanosecond `mtime_ns` invalidation, `WINE_DISABLE_VFS_CACHE` opt-out).
- **`redhawk-en-us` CoW `memfd`** (`dlls/ntdll/unix/virtual.c`, `89e9fb1897b`): `64 KiB` `memfd_create("redhawk-en-us")` pattern backing mapped `MAP_PRIVATE | MAP_FIXED` across the `104 MiB` Redhawk `TypeManager` frozen-ref range (`[0x1801000000, 0x1807800000)`, leaving the `50 MiB` card mirror demand-zero) instead of a `154 MiB` eager `memcpy`.

### 2. Core `ntdll`, `kernelbase`, `win32u`, Graphics, Networking, CRT & COM
- **Client-local sync & file/dentry caches** (`dlls/ntdll/unix/{sync.c,file.c,server.c}`, `dlls/kernelbase/file.c`): `16,384`-slot (`32 × 512`) `0x40000000`-tagged unnamed Event/Semaphore futex pool with `server_promote_local_handles()` (`07a391474d4`, `156aa773246`); `2,048`-slot `path_cache` (`50 ms` lease, `dfecde55a51`), `2,048`-slot `xattr_neg_cache` (`134f12d3034`), `dos_drive_cache` + `64`-slot `fd_drive_cache` (`7153d8b32a9`), per-wineserver `/dev/shm/wine-vfs-dentry-<uid>-<server_start>` cache (`128` dirs, `65,535` nodes, `2 MiB` name pool) with truncation rollback (`21ea4553e00`), `dos_to_nt_path_fast()` stack path (`041e7ed13c5`), and `wine_cached_unix_pid()` (`6ee04394193`).
- **Virtual memory, loader, heap & CPU fast-paths** (`dlls/ntdll/{unix/virtual.c,loader.c,heap.c,signal_x86_64.c,sync.c,rtlstr.c}`, `dlls/kernelbase/{file.c,version.c,process.c,thread.c}`): Private `SEC_RESERVE` `VPROT_SEC_PRIVATE` committed-range tracking (`932e5874f93`); `DLL_INDEX_MAX_DIRS` (`64`-bit `dir_mask`) `WINEPATH`/`PATH`/package DLL directory index (`04cfe956a73`); 3-level `AppxManifest.xml` walk (exe dir + up to 2 parents) in `loader.c` and `init_appmodel_auto_identity()` + `<PackageDependency MinVersion="...">` `pkg_arch_score()`/`pkg_cmp_ver()` framework selection (`3a20a7687d2`, `73a46c5b791`); TEB-anchored lock-free `thread_heap_cache` (`8` size classes ≤ `512 B`, `32` entries/bucket, `56044aa58e0`) + `RtlFreeHeap` page-boundary guard (`156aa773246`); PE-side x86-64 `NtContinue` fast-path (`905d7161359`); direct `0x7ffe0000` `KUSER_SHARED_DATA` `GetSystemTimeAsFileTime` (`c65b684a4b9`) and native PE fast-paths (`RtlRunOnceExecuteOnce`, `RtlEnterCriticalSection`, SSE2 `RtlInitUnicodeString`/`RtlEqualUnicodeString`, `IsProcessorFeaturePresent`, `GetVersion`, `TlsSetValue`) replacing removed `inline_patch` trampolines (`9c56b15ba23`).
- **Graphics, DWrite & Input** (`win32u`, `dwrite`, `wined3d`, `dxgi`, `dcomp`, `d2d1`, `winex11.drv`, `winebus.sys`, `mfplat`, `winegstreamer`): `256` striped `gdi_buckets` (`cbdb59190cf`), `512`-slot seqlock `text_ext_cache` (`0b550626927`), non-blocking `window_from_point(..., FALSE)` in `apply_window_pos()` (`f872cb44e64`), Fontconfig `fc_cache` binary face cache (`880261c2cc9`), TLS `MakeCurrent` elision + split EGL init (`c76552d6801`); thread-safe `dwrite` `system_collections` and `eudc_collection` caching via `factory->cs` + `fontcollection_try_addref()` (`f872cb44e64`, `d693b76fcd1`); `wined3d` `inline_cs` Vulkan ring (`e19fcbf0bfc`), `dxgi_vk_exporter_init()` `GL_DEVICE_UUID_EXT` matching + `wined3d_texture_external_memory_failed()` / `dxgi_external_memory_failed()` POSIX SHM fallback (`803293c51b3`), and `dxgi` `dxgi_resource_create_shared_handle_impl()` `*handle` zeroing (`c2783a1c97c`); `dcomp` `surface_EndDraw()` `commit_pending` gating (`4b2c87e89f7`, `65318991427`), `DuplicateHandle` in `desktop_device_OpenSharedResourceHandle()` (`1c86f3477fe`), and `is_shared_proxy` handle-lifetime guard (`7ff025492da`); `d2d1` `d2d_surface_get_d3d_interface()` `IDXGISurface2::GetResource()` fallback (`4b2c87e89f7`), `d2d_color_context` + `CLSID_D2D1ColorManagement` (`3a20a7687d2`), and `D2D_TARGET_UNKNOWN` `DrawText`/`DrawTextLayout` state checks (`6d12dc7ff57`, `e62c8a6ad3c`); Vulkan Video / VA-API zero-copy `mfplat` (`dc869f41f6d`), lazy `SDL_Init` + `DisableUdevd=1` (`06a0e67923b`).
- **COM, Networking & CRT** (`combase`, `oleaut32`, `secur32`, `dnsapi`, `iphlpapi`, `ntdll/unix/socket.c`, `kernelbase/locale.c`, `msvcrt`): Split `roapi.c` + `roapi_manifest.c` (`c90b3e74097`) with `512`-bucket two-level `FACTORY_CACHE_SIZE` `RoGetActivationFactory` cache, `512`-bucket `CLASS_LIB_CACHE_SIZE` `AppxManifest.xml` `<InProcessServer>` cache, `ensure_dll_dir_in_path()` (`3a20a7687d2`), WinUI 2/3 vs UWP routing via `manifest_declares_winappsdk2()` / `manifest_declares_winui2()` / `g_native_winui3_xaml` (`3bb51f8f9ac`, `6d12dc7ff57`, `6d47ded990d`), and `Microsoft.UI.ColorHelper` WinAppSDK deferral (`c20f38b4ccd`); lockless `CoGetApartmentType`/GIT (`451124c94be`); `TLBFuncIndex` (`14a2bcc5920`); user-space `IOCTL_AFD_POLL` (`dlls/ntdll/unix/socket.c`, `38d4494a0a6`), Schannel TLS tickets (`e7669c4dbc2`), `DnsQueryEx` TTL cache (`e75b18d124c`), `iphlpapi` 2s snapshot (`cbc9a873a18`); AVX2/SSE2 `kernelbase` UTF-8 + `msvcrt` CRT kernels (`a4e8ecfb3fa`) with left-overlap `memmove` fix (`5f6ab5937f7`).

### 3. Clean-Room WinRT / UWP / WinUI / Packaging, Storage & ESE Stack
- **`windows.ui.xaml`** (modularized into 63 `.c` units, all ≤ 2,465 lines): XBF v2 parser and direct single-pass interpreter with a 512-slot parsed-header cache (`xbf_decode.c`, `xbf_instantiate.c`), GPU-native instanced SDF uber-shader + 4096×4096 glyph/image atlas (`gpu_renderer.c`) with `GetTickCount64()`-driven animated `ProgressRing` (`paint_gpu_controls.c`, GDI `Arc()` fallback), comma-separated `FontFamily` fallback with glyph-coverage probing, `GetCurrentPackagePath` bundled `.ttf` resolution, and `SymbolThemeFontFamily` mapping (`uwp_fonts.c`), centralized UWP vs WinUI 3 dialect/ABI routing (`xaml_dialect.c`, dual UWP/WinUI 3 `IGridStatics`, `IReferenceTracker` / `IReferenceTrackerManager`, `CustomXamlResourceLoader`), `NavigationView`, `MenuBar`, `TabView`, `IRichEditBox2` / `IInkCanvas` (paired with `RichEditD2DPT` in `riched20/txthost.c`), and the `CoreWebView2` host bridge (`webview2_bridge.c`, `wv2_host_sta.c`, `wv2_async_profile.c`, `wv2_events.c`).
- **`windows.ui.composition` + `dcomp` + `d2d1` + `wined3d`/`dxgi`**: WinUI 3 `ICompositor` / `ICompositor4–6`, `ICompositionDrawingSurface` / `ICompositionDrawingSurfaceInterop` backed by `IDCompositionDevice2::CreateVirtualSurface`, `CompositionGeometricClip`, `RedirectVisual`, `ShapeVisual`, `BooleanKeyFrameAnimation` (`IKeyFrameAnimation6`), `CLSID_D2D1ColorManagement`, `IDXGISurface2` subresource fallback, and zero-copy DComp external-memory UUID matching (`GL_DEVICE_UUID_EXT`) with automatic POSIX SHM fallback.
- **`windows.ui` + `windows.applicationmodel*` + `windows.system.threading` + `windows.media*` + `windows.globalization` + `twinapi.appcore` + `coremessaging` + `capabilityaccessmanagerclient` + `frameworkudk.system`**: `Microsoft.UI.Windowing.AppWindow` & `Windows.UI.WindowManagement.AppWindow` (`windowing.c`), `CoreWindow` (`corewindow.c`), `Windows.UI.Input.Inking` (`InkDrawingAttributes` / `InkStroke` / `InkManager` / `InkAnalyzer`), `NotesWindowManagerPreview` (`notes_preview.c`) and split Store stack (`store_install.c`, `store_collections.c`, `store_context.c`, `store_fe3.c`, `winappsdk_dd.c`), deduplicated PRI v2 (`mrm_pri2`) reader in `include/wine/winrt_pri.h` + Windows App SDK `IResourceManager` (`windows.applicationmodel.resources.core`), `ThreadPoolTimer` with `TimerDestroyedHandler` (wired in `configure.ac`), `windows.media*` (`AudioGraph`, `MediaTranscoder`, `MediaComposition`, `SystemMediaTransportControls`, `MediaPlaybackList`, `IMediaPlayer3` / `MediaPlaybackSession`, speech), `windows.globalization` (`ApplicationLanguages`, `CharacterGroupings`, `Calendar`, `NumberFormatter`), `twinapi.appcore` (`CoreApplication`, `ApplicationView`, `AppInstance`, `ToastNotificationManager`, `AppNotifications`, `BadgeUpdateManager`), `coremessaging` (`DispatcherQueueController`, `CoreUICall`), `capabilityaccessmanagerclient`, and `frameworkudk.system` (`Microsoft.Internal.FrameworkUdk.System`).
- **`appxdeploymentclient` + `windows.storage` + `windows.storage.applicationdata` + `windows.web` + `cabinet` + `esent`**: ZIP64 `CLSID_AppxFactory` / `CLSID_AppxBundleFactory` (up to 2 GiB `.msixbundle`), `IAppxDigestProvider`, `IAppxManifestPackageId2`, `<uap:Protocol>` registration (`PopulateProtocolAndFTA`), `MinVersion`-aware `<PackageDependency>` framework resolution in `ntdll/loader.c` (zero `WINE_PACKAGE_*` env vars), 7-file core `windows.storage` split (`storage.c`, `storage_file.c`, `storage_folder.c`, `storage_io.c`, `storage_search.c`, `storage_appdata.c`, `storage_library.c`: `AppDataPaths`, `QueryOptions`, `StorageFileQueryResult`, `KnownFolders`, `StorageLibrary`), registry-backed `ApplicationDataContainer` hierarchy + `ApplicationDataManager`, `windows.web` (`HttpClient`, `IHttpCacheDirectiveHeaderValueCollection`, `JsonValue`/`JsonObject`/`JsonArray`), `cabinet` `COMPRESS_ALGORITHM_MSZIP`, and a `CRITICAL_SECTION`-guarded in-memory `esent.dll` ESE engine (72 implemented `Jet*` APIs + `esent:esent` unit tests).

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
