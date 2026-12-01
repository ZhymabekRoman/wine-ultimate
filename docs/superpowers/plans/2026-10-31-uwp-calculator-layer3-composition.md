# Layer 3: WinUI 2.8 & DirectComposition Pipeline for Windows Calculator Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement the WinUI 2.8 DirectComposition and DirectX SwapChain pipeline in Wine so UWP applications (like Windows Calculator) can render hardware-accelerated Direct3D 11/Direct2D surfaces and present them to a `CoreWindow`.

**Architecture:** Connect the WinUI 2.8 composition stack to Wine's DirectComposition and DXGI subsystems:
1. Define `ISwapChainPanelNative` (`{F92F19D2-3ADE-45A6-A20C-F6F1EA90554B}`) and `ISwapChainPanelNative2` in Wine headers (`include/windows.ui.xaml.media.dxinterop.idl`).
2. Implement `Windows.UI.Xaml.Controls.SwapChainPanel` native interop in `dlls/windows.ui.xaml/` allowing `GraphControl.dll` to bind its `IDXGISwapChain1` to the XAML visual tree.
3. Bridge `Windows.UI.Composition` visual trees in `dlls/windows.ui.composition/objects.c` to `dlls/dcomp/`: attach an `IDCompositionVisual` to each WinRT `struct visual`, wire `target_put_Root` to `IDCompositionTarget::SetRoot()`, and hook DXGI swapchain composition presents to `CoreWindow`.
4. Ensure `IDXGIFactory2::CreateSwapChainForComposition` in `dlls/dxgi/factory.c` correctly presents frames via `CoreWindow` HWND composition fallback.

**Tech Stack:** C (Wine core/unixlib), Direct3D 11, Direct2D (`d2d1`), DXGI (`dxgi.dll`), DirectComposition (`dcomp.dll`), WinRT Composition (`windows.ui.composition.dll`).

**Spec:** `/var/tmp/calc_research_layer3.md`

## Global Constraints
- Target prefix: `/var/tmp/wa-appgate/prefix`.
- Working worktree: `/var/tmp/wine-src-fix` (never edit `/tmp/wine/wine-src` directly).
- Build directory: `/var/tmp/wine-builds/wbmerge`.
- Install directory: `/var/tmp/wine-installs/wbappgate`.
- All wine execution must acquire `/tmp/wa/wine.lock` via `mkdir` and release via `rmdir` in a trap.
- Stash/restore `session.db*` in `/var/tmp/wa-appgate/prefix/drive_c/users/olge/AppData/Local/`.
- Output display: `DISPLAY=:97`.

## Review Focus
1. `ISwapChainPanelNative` query from C++ (`GraphControl.dll`): must answer GUID `{F92F19D2-3ADE-45A6-A20C-F6F1EA90554B}` with S_OK.
2. `ISwapChainPanelNative::SetSwapChain`: must accept valid `IDXGISwapChain*` without crashing, add ref, and attach to composition target.
3. `target_put_Root`: must invoke `IDCompositionTarget_SetRoot` when a root visual is assigned, rather than dropping the visual on the floor.
4. DXGI swapchain presentation: `IDXGISwapChain::Present` calls must blit rendered D3D11 frames to the `CoreWindow` top-level window.
5. Direct2D factory creation: `D2D1CreateFactory` calls by `Microsoft.UI.Xaml.dll` must produce working `ID2D1Factory` instances.

---

### Task 1: Define `ISwapChainPanelNative` and Implement `SwapChainPanel` Interop in `dlls/windows.ui.xaml`

**Files:**
- Create: `include/windows.ui.xaml.media.dxinterop.idl`
- Modify: `dlls/windows.ui.xaml/main.c:1-50`
- Create: `dlls/windows.ui.xaml/swapchain_panel.c`
- Modify: `dlls/windows.ui.xaml/Makefile.in`
- Modify: `dlls/windows.ui.xaml/private.h`
- Test: `dlls/windows.ui.xaml/tests/dxinterop.c`

**Interfaces:**
- Consumes: `IDXGISwapChain` in `dxgi.idl`
- Produces: `ISwapChainPanelNative` (`SetSwapChain(IDXGISwapChain *swapChain)`), `ISwapChainPanelNative2` (`SetSwapChainHandle(HANDLE handle)`), WinRT activation for `Windows.UI.Xaml.Controls.SwapChainPanel`

- [ ] **Step 1: Write failing test for `ISwapChainPanelNative` in `dlls/windows.ui.xaml/tests/`**

Test that activating `Windows.UI.Xaml.Controls.SwapChainPanel` yields an instance, that querying for `IID_ISwapChainPanelNative` (`{F92F19D2-3ADE-45A6-A20C-F6F1EA90554B}`) returns `S_OK`, and calling `SetSwapChain(NULL)` returns `S_OK`.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui.xaml/tests/x86_64-windows/windows.ui.xaml_test.exe`
Expected: FAIL (`RoGetActivationFactory` returns `E_NOINTERFACE` for `SwapChainPanel`).

- [ ] **Step 3: Define IDL and implement `swapchain_panel.c` in `dlls/windows.ui.xaml`**

1. Create `include/windows.ui.xaml.media.dxinterop.idl`:
   ```idl
   [
       uuid(f92f19d2-3ade-45a6-a20c-f6f1ea90554b),
       local,
       object
   ]
   interface ISwapChainPanelNative : IUnknown
   {
       HRESULT SetSwapChain([in] IDXGISwapChain *swapChain);
   }

   [
       uuid(d2521730-6d90-4ae7-af63-400949bf6b9d),
       local,
       object
   ]
   interface ISwapChainPanelNative2 : ISwapChainPanelNative
   {
       HRESULT SetSwapChainHandle([in] HANDLE swapChainHandle);
   }
   ```
2. In `dlls/windows.ui.xaml/swapchain_panel.c`:
   Implement `struct swapchain_panel` with:
   - `ISwapChainPanelNative`: `SetSwapChain(IDXGISwapChain *swapChain)`: retains `swapChain` ref, retrieves underlying texture or surface, and registers it with the visual compositor.
   - `ISwapChainPanelNative2`: `SetSwapChainHandle(HANDLE handle)`.
3. In `dlls/windows.ui.xaml/main.c`:
   Add `RuntimeClass_Windows_UI_Xaml_Controls_SwapChainPanel` to `DllGetActivationFactory`.

- [ ] **Step 4: Run test to verify it passes**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui.xaml/x86_64-windows/windows.ui.xaml.dll dlls/windows.ui.xaml/tests/x86_64-windows/windows.ui.xaml_test.exe && /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/windows.ui.xaml/tests/x86_64-windows/windows.ui.xaml_test.exe dxinterop`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add include/windows.ui.xaml.media.dxinterop.idl dlls/windows.ui.xaml/
git -C /var/tmp/wine-src-fix commit -m "windows.ui.xaml: Implement ISwapChainPanelNative and SwapChainPanel activation"
```

---

### Task 2: Bridge `Windows.UI.Composition` to DirectComposition in `dlls/windows.ui.composition`

**Files:**
- Modify: `dlls/windows.ui.composition/objects.c:2230-2260`
- Modify: `dlls/windows.ui.composition/visual.c:1-150`
- Modify: `dlls/windows.ui.composition/compositor.c:1-100`
- Test: `dlls/windows.ui.composition/tests/composition.c`

**Interfaces:**
- Consumes: `IDCompositionDevice`, `IDCompositionTarget`, `IDCompositionVisual` from `dlls/dcomp/`
- Produces: Working `target_put_Root` that calls `IDCompositionTarget_SetRoot` and connects visual properties to DirectComposition.

- [ ] **Step 1: Write failing test in `dlls/windows.ui.composition/tests/`**

Test that creating a `Compositor`, calling `CreateContainerVisual`, creating a `DesktopWindowTarget`, and calling `target->put_Root(visual)` propagates the root visual and succeeds without losing the visual hierarchy.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui.composition/tests/x86_64-windows/windows.ui.composition_test.exe`
Expected: FAIL (`IDCompositionTarget_SetRoot` not invoked).

- [ ] **Step 3: Connect `struct visual` to `IDCompositionVisual` in `dlls/windows.ui.composition`**

1. In `dlls/windows.ui.composition/visual.c`:
   In `visual_init()`, if a backing DComp device is available from the compositor, create a backing `IDCompositionVisual` via `IDCompositionDevice_CreateVisual()`.
   Mirror `put_Offset()`, `put_Size()`, `put_Opacity()` to `IDCompositionVisual_SetOffsetX()`, `SetOffsetY()`, etc.
2. In `dlls/windows.ui.composition/objects.c`:
   In `target_put_Root()`:
   If `impl->dcomp_target` and `root->dcomp_visual` are present, call `IDCompositionTarget_SetRoot(impl->dcomp_target, root->dcomp_visual)`.

- [ ] **Step 4: Run test to verify it passes**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/windows.ui.composition/x86_64-windows/windows.ui.composition.dll dlls/windows.ui.composition/tests/x86_64-windows/windows.ui.composition_test.exe && /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/windows.ui.composition/tests/x86_64-windows/windows.ui.composition_test.exe composition`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add dlls/windows.ui.composition/
git -C /var/tmp/wine-src-fix commit -m "windows.ui.composition: Bridge WinRT visual tree to DirectComposition target"
```

---

### Task 3: DXGI Composition SwapChain Present to `CoreWindow` HWND in `dlls/dxgi`

**Files:**
- Modify: `dlls/dxgi/factory.c:420-450`
- Modify: `dlls/dxgi/swapchain.c:1200-1250`
- Test: `dlls/dxgi/tests/dxgi.c`

**Interfaces:**
- Consumes: `IDXGIFactory2::CreateSwapChainForComposition`
- Produces: Direct presentation of D3D11 frames onto `CoreWindow` HWND via `wined3d`

- [ ] **Step 1: Write failing test in `dlls/dxgi/tests/`**

Test that calling `CreateSwapChainForComposition` with a valid `ID3D11Device`, followed by `swapchain->Present(1, 0)` renders without error and updates the active target window.

- [ ] **Step 2: Run test to verify it fails**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/dxgi/tests/x86_64-windows/dxgi_test.exe`
Expected: FAIL (`CreateSwapChainForComposition` fails or presentation is discarded).

- [ ] **Step 3: Implement window binding and present in `dlls/dxgi`**

1. In `dlls/dxgi/factory.c`:
   In `dxgi_factory_CreateSwapChainForComposition`:
   Ensure `FindWindowW(L"Windows.UI.Core.CoreWindow", NULL)` is prioritized.
   When found, configure the `wined3d_swapchain_desc` to bind to that window and set `SWAP_EFFECT_FLIP_SEQUENTIAL`.
2. In `dlls/dxgi/swapchain.c`:
   Ensure `d3d11_swapchain_present` triggers `wined3d_swapchain_present()` and signals any attached compositor update event.

- [ ] **Step 4: Run test to verify it passes**

Run: `make -C /var/tmp/wine-builds/wbmerge -j12 dlls/dxgi/x86_64-windows/dxgi.dll dlls/dxgi/tests/x86_64-windows/dxgi_test.exe && /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/wine-builds/wbmerge/dlls/dxgi/tests/x86_64-windows/dxgi_test.exe dxgi`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git -C /var/tmp/wine-src-fix add dlls/dxgi/
git -C /var/tmp/wine-src-fix commit -m "dxgi: Prioritize CoreWindow HWND in CreateSwapChainForComposition presentation"
```

---

### Task 4: Full End-to-End Rendering Gate Validation for Calculator

**Files:**
- Test: `/var/tmp/calculator/CalculatorApp.exe`
- Script: `/var/tmp/run_calc_render_gate.sh`

**Interfaces:**
- Consumes: Complete Layer 1, Layer 2, and Layer 3 patches compiled and deployed to `/var/tmp/wine-installs/wbappgate`.
- Produces: Live hardware-rendered Windows Calculator window on `DISPLAY=:97`.

- [ ] **Step 1: Deploy all Layer 3 modules to `wbappgate`**

Deploy:
- `dlls/windows.ui.xaml/x86_64-windows/windows.ui.xaml.dll`
- `dlls/windows.ui.composition/x86_64-windows/windows.ui.composition.dll`
- `dlls/dxgi/x86_64-windows/dxgi.dll`
- `dlls/dcomp/x86_64-windows/dcomp.dll`

- [ ] **Step 2: Run Calculator under Wine on `:97` for 20 seconds**

```bash
DISPLAY=:97 WINEPREFIX=/var/tmp/wa-appgate/prefix WINEDLLPATH=/var/tmp/wine-installs/wbappgate/lib/wine \
  /var/tmp/wine-installs/wbappgate/bin/wine /var/tmp/calculator/CalculatorApp.exe
```

- [ ] **Step 3: Verify X11 window properties and dimensions**

Query: `xwininfo -root -tree -display :97`
Verify that `Windows.UI.Core.CoreWindow` or `Calculator` has state `IsViewable` and dimensions ≥ 500x500.

- [ ] **Step 4: Capture screenshot and check rendered pixels**

Capture: `import -window root -display :97 /var/tmp/calc_rendered.png`
Verify visually with Read tool that the Calculator keypad, display, and buttons are visible and non-black.

- [ ] **Step 5: Finalize Layer 3 and update project memory**

Record findings in `MEMORY.md` and commit verified work.
