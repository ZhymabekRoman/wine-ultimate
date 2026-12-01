# Layer 2: CoreApplication & CoreWindow for Windows Calculator Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Enable pure UWP applications (specifically Microsoft Windows Calculator, `CalculatorApp.exe`) to initialize their application view, instantiate a backing `CoreWindow` with an interactive X11 window, and run the modal UWP application lifecycle under Wine.

**Architecture:** Implement the complete UWP application lifecycle in Wine: fix `CoreWindow::GetForCurrentThread()` to create and return a valid `CoreWindow` with Win32 HWND backing; fix `ICoreWindowInterop` GUID and message routing (`WM_SIZE`, `WM_SHOWWINDOW`, `WM_ACTIVATE`); implement `ApplicationView`, `ApplicationViewTitleBar`, and `ICoreApplicationView3` (`ExtendViewIntoTitleBar`) in `twinapi.appcore`; implement `ICoreApplication::Run()` to pump events via `CoreDispatcher`.

**Tech Stack:** C (Wine subsystem), WinRT / COM (MIDL, IDL), Win32 GDI/USER (`win32u`, `user32`), X11 (`winex11.drv`).

**Spec:** `/var/tmp/calc_research_layer2.md`

## Global Constraints
- Target prefix: `/var/tmp/wa-appgate/prefix`.
- Working worktree: `/var/tmp/wine-src-fix` (never edit `/tmp/wine/wine-src` directly).
- Build directory: `/var/tmp/wine-builds/wbmerge`.
- Install directory: `/var/tmp/wine-installs/wbappgate`.
- All wine execution must acquire `/tmp/wa/wine.lock` via `mkdir` and release via `rmdir` in a trap.
- `session.db*` in `/var/tmp/wa-appgate/prefix/drive_c/users/olge/AppData/Local/` must be stashed before running and restored after.
- Output display: `DISPLAY=:97`.

## Review Focus
1. `CoreWindow::GetForCurrentThread` called before window creation: must create a thread-local window or return the existing one, never return NULL with S_OK.
2. `ICoreWindowInterop` query from native C++ (`Microsoft.UI.Xaml.dll` / DirectComposition): must respond to official Windows SDK GUID `{45d64a29-a63e-4cb6-b498-5781d298cb4f}`.
3. `ApplicationView.GetForCurrentView()` called from XAML or App: must return non-NULL `IApplicationView` implementing `IApplicationView`, `IApplicationView2`, and `IApplicationView3` without `0x80070490`.
4. `CoreApplicationView.TitleBar` customization: must implement `ICoreApplicationViewTitleBar` and `ExtendViewIntoTitleBar` so Calculator layout bounds do not collapse.
5. Window resizing and mapping: `WM_SIZE` and `WM_SHOWWINDOW` delivered to `core_window_proc` must trigger `SizeChanged` and `VisibilityChanged` WinRT event handlers.

---

### Task 1: Fix `CoreWindow::GetForCurrentThread` and `ICoreWindowInterop` GUID in `dlls/windows.ui`

**Files:**
- Modify: `dlls/windows.ui/corewindow.c:120-130, 465-475, 615-625`
- Test: `dlls/windows.ui/tests/corewindow.c`

**Interfaces:**
- Consumes: `core_window_create()` in `dlls/windows.ui/corewindow.c:1084`
- Produces: `ICoreWindow` instance returned by `ICoreWindowStatic::GetForCurrentThread()`, responding to `IID_ICoreWindowInterop`

- [ ] **Step 1: Write failing test in `dlls/windows.ui/tests/corewindow.c`**

Test that `ICoreWindowStatic::GetForCurrentThread(&window)` returns `S_OK` with `window != NULL`, that `ICoreWindow::get_Dispatcher(&dispatcher)` returns `S_OK` with `dispatcher != NULL`, and that `window->QueryInterface(IID_ICoreWindowInterop, &interop)` returns `S_OK` and `interop->GetWindowHandle(&hwnd)` returns a valid non-NULL `HWND`.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui/tests/x86_64-windows/windows.ui_test.exe && /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/windows.ui/tests/x86_64-windows/windows.ui_test.exe corewindow`
Expected: FAIL (`GetForCurrentThread` returns NULL window, `IID_ICoreWindowInterop` query fails).

- [ ] **Step 3: Implement window retrieval and fix GUID in `dlls/windows.ui/corewindow.c`**

1. Fix `IID_ICoreWindowInterop` definition at line 468 to `{0x45d64a29, 0xa63e, 0x4cb6, {0xb4, 0x98, 0x57, 0x81, 0xd2, 0x98, 0xcb, 0x4f}}`.
2. In `corewindow_static_GetForCurrentThread()`:
   Check if thread already has `thread_core_window`. If not, call `core_window_create( &thread_core_window )`.
   Return `*windows = &thread_core_window->ICoreWindow_iface; ICoreWindow_AddRef( *windows ); return S_OK;`.
3. Ensure `core_window_QueryInterface` accepts both `IID_ICoreWindowInterop` and the SDK byte string.

- [ ] **Step 4: Run test to verify it passes**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui/x86_64-windows/windows.ui.dll dlls/windows.ui/tests/x86_64-windows/windows.ui_test.exe && /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/windows.ui/tests/x86_64-windows/windows.ui_test.exe corewindow`
Expected: PASS (all assertions pass, non-NULL window and HWND returned).

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add dlls/windows.ui/
git -C /var/tmp/wine-src-fix commit -m "windows.ui: Implement CoreWindow::GetForCurrentThread and fix ICoreWindowInterop GUID"
```

---

### Task 2: Implement `ApplicationView` and TitleBar in `dlls/twinapi.appcore`

**Files:**
- Modify: `dlls/twinapi.appcore/application_view.c:1-200`
- Modify: `include/windows.ui.viewmanagement.idl`
- Test: `dlls/twinapi.appcore/tests/application_view.c`

**Interfaces:**
- Consumes: WinRT activation for `Windows.UI.ViewManagement.ApplicationView`
- Produces: `IApplicationView`, `IApplicationView2`, `IApplicationView3`, `IApplicationViewTitleBar` interfaces

- [ ] **Step 1: Write failing test in `dlls/twinapi.appcore/tests/`**

Test that `IApplicationViewStatics2::GetForCurrentView(&view)` returns `S_OK` with non-NULL `view`, that `view->QueryInterface(IID_IApplicationView3)` succeeds, and that `view->get_TitleBar(&title_bar)` returns `S_OK` with non-NULL `title_bar`.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/twinapi.appcore/tests/x86_64-windows/twinapi.appcore_test.exe`
Expected: FAIL (`GetForCurrentView` returns `0x80070490`).

- [ ] **Step 3: Implement `struct application_view` in `dlls/twinapi.appcore/application_view.c`**

1. Implement `struct application_view` supporting:
   - `IApplicationView`: `get_Id(UINT32 *id)`, `get_Title(HSTRING *title)`, `put_Title(HSTRING title)`, `get_IsFullScreen(boolean *value)`.
   - `IApplicationView2`: `get_SuppressSystemOverlays`, `put_SuppressSystemOverlays`.
   - `IApplicationView3`: `get_TitleBar(IApplicationViewTitleBar **value)`.
2. Implement `struct application_view_title_bar` supporting `IApplicationViewTitleBar`:
   - `put_ForegroundColor`, `get_ForegroundColor`, `put_BackgroundColor`, `get_BackgroundColor`, `put_ButtonForegroundColor`, etc.
3. Update `application_view_statics2_GetForCurrentView` to return thread-local `application_view` singleton.

- [ ] **Step 4: Run test to verify it passes**

Run: `/var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/twinapi.appcore/tests/x86_64-windows/twinapi.appcore_test.exe application_view`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add dlls/twinapi.appcore/application_view.c include/windows.ui.viewmanagement.idl
git -C /var/tmp/wine-src-fix commit -m "twinapi.appcore: Implement ApplicationView and ApplicationViewTitleBar"
```

---

### Task 3: Implement `ICoreApplicationView3` and `ICoreApplicationViewTitleBar` in `dlls/twinapi.appcore`

**Files:**
- Modify: `dlls/twinapi.appcore/core_application.c:150-300`
- Modify: `include/windows.applicationmodel.core.idl`
- Test: `dlls/twinapi.appcore/tests/core_application.c`

**Interfaces:**
- Consumes: `ICoreApplicationView` in `core_application.c`
- Produces: `ICoreApplicationView2` (`get_Dispatcher`), `ICoreApplicationView3` (`get_TitleBar`), `ICoreApplicationViewTitleBar` (`ExtendViewIntoTitleBar`)

- [ ] **Step 1: Write failing test in `dlls/twinapi.appcore/tests/`**

Test that querying `ICoreApplicationView` for `IID_ICoreApplicationView3` (`{07ebe1b3-a4cf-4550-ab70-b07e85330bc8}`) succeeds, and calling `title_bar->put_ExtendViewIntoTitleBar(TRUE)` succeeds.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/twinapi.appcore/tests/x86_64-windows/twinapi.appcore_test.exe`
Expected: FAIL (`E_NOINTERFACE` for `IID_ICoreApplicationView3`).

- [ ] **Step 3: Implement `ICoreApplicationView3` in `dlls/twinapi.appcore/core_application.c`**

1. Declare `IID_ICoreApplicationView2` (`{68eb7adf-917f-4885-9e78-81b37b37f460}`) and `IID_ICoreApplicationView3` (`{07ebe1b3-a4cf-4550-ab70-b07e85330bc8}`).
2. In `core_application_view_QueryInterface`, add interfaces:
   - `ICoreApplicationView2`: slot `get_Dispatcher` (calls `CoreWindow::GetForCurrentThread` -> `get_Dispatcher`).
   - `ICoreApplicationView3`: slot `get_TitleBar(ICoreApplicationViewTitleBar **value)`.
3. Implement `struct core_application_view_title_bar` supporting `ICoreApplicationViewTitleBar` (`{08d17364-4e43-40e2-a470-3664f0e0b96c}`):
   - `get_ExtendViewIntoTitleBar(boolean *value)`
   - `put_ExtendViewIntoTitleBar(boolean value)`
   - `get_SystemOverlayLeftInset`, `get_SystemOverlayRightInset`, `get_Height`.
   - `add_IsVisibleChanged`, `remove_IsVisibleChanged`.

- [ ] **Step 4: Run test to verify it passes**

Run: `/var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/twinapi.appcore/tests/x86_64-windows/twinapi.appcore_test.exe core_application`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add dlls/twinapi.appcore/core_application.c include/windows.applicationmodel.core.idl
git -C /var/tmp/wine-src-fix commit -m "twinapi.appcore: Implement ICoreApplicationView3 and ICoreApplicationViewTitleBar"
```

---

### Task 4: Complete Event Routing and Window Procedure in `dlls/windows.ui/corewindow.c`

**Files:**
- Modify: `dlls/windows.ui/corewindow.c:980-1080`
- Test: `dlls/windows.ui/tests/corewindow.c`

**Interfaces:**
- Consumes: Win32 messages from `winex11.drv`
- Produces: Dispatches `SizeChanged`, `VisibilityChanged`, and `Activated` WinRT events

- [ ] **Step 1: Write failing test in `dlls/windows.ui/tests/corewindow.c`**

Test that resizing the HWND (`SetWindowPos` / `WM_SIZE`) triggers the registered `SizeChanged` event handler with the new dimensions.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui/tests/x86_64-windows/windows.ui_test.exe`
Expected: FAIL (`SizeChanged` handler not called on `WM_SIZE`).

- [ ] **Step 3: Implement Win32 message forwarding in `core_window_proc`**

1. In `core_window_proc()`:
   - Handle `WM_SIZE`: Compute width and height in DIPs, instantiate `IWindowSizeChangedEventArgs`, and invoke all registered handlers in `impl->size_changed_handlers`.
   - Handle `WM_SHOWWINDOW`: Instantiate `IVisibilityChangedEventArgs` with `wParam` visibility, invoke `impl->visibility_changed_handlers`.
   - Handle `WM_ACTIVATE`: If `LOWORD(wParam) != WA_INACTIVE`, invoke `impl->activated_handlers`.
   - Handle `WM_CLOSE`: Post `WM_QUIT` to exit `CoreDispatcher::ProcessEvents`.

- [ ] **Step 4: Run test to verify it passes**

Run: `/var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/windows.ui/tests/x86_64-windows/windows.ui_test.exe corewindow`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add dlls/windows.ui/corewindow.c
git -C /var/tmp/wine-src-fix commit -m "windows.ui: Dispatch WM_SIZE and WM_SHOWWINDOW to CoreWindow event handlers"
```

---

### Task 5: Integration Gate & Live Windows Calculator Validation

**Files:**
- Test: `/var/tmp/calculator/CalculatorApp.exe`
- Script: `/var/tmp/run_calc_gate.sh`

**Interfaces:**
- Consumes: Full Layer 1 and Layer 2 changes compiled in `wbmerge` and deployed to `wbappgate`.
- Produces: Live X11 window `Windows.UI.Core.CoreWindow` on `DISPLAY=:97`.

- [ ] **Step 1: Deploy all rebuilt modules to `wbappgate`**

Copy:
- `dlls/windows.ui/x86_64-windows/windows.ui.dll` -> `$INST/lib/wine/x86_64-windows/`
- `dlls/twinapi.appcore/x86_64-windows/twinapi.appcore.dll` -> `$INST/lib/wine/x86_64-windows/`
- Ensure `/var/tmp/calculator/mrt100.dll` is present.

- [ ] **Step 2: Execute 15-second Calculator gate test on `:97`**

```bash
DISPLAY=:97 WINEPREFIX=/var/tmp/wa-appgate/prefix WINEDLLPATH=/var/tmp/wine-installs/wbappgate/lib/wine \
  /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/calculator/CalculatorApp.exe
```

- [ ] **Step 3: Inspect X11 window tree**

Verify with `xwininfo -root -tree -display :97` that `Windows.UI.Core.CoreWindow` or `Calculator` window appears with `Map State: IsViewable` and non-zero dimensions.

- [ ] **Step 4: Capture screenshot of Calculator UI**

Capture screenshot via `import -window root -display :97 /var/tmp/calc_ui.png` and verify visually.

- [ ] **Step 5: Update project memory and finalize Layer 2 deliverable**

Update `MEMORY.md` with Layer 2 status and commit verified changes to `fix/queue-status-dispatch`.
