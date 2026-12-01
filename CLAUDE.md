# Wine Staging & WhatsApp Decompile: Autonomous Multi-Lane Protocol

This repository contains Wine staging patches and UWP/WinRT support layers. To prevent systemic flow bottlenecks (stale binary shadowing, 58+ hours of dead sleeps, and concurrency collisions), all agents and developers must strictly follow this protocol.

---

## 1. Multi-Agent Disjoint Ownership Law (No Worktree Isolation)
Do **NOT** pass `isolation: "worktree"` when spawning `Agent()` subagents for `/var/tmp/wine-src-merge` work — `isolation: "worktree"` isolates `wine-staging-patches` instead of `/var/tmp/wine-src-merge` and blocks `bash -c` / shell loops with `$var` arguments.
- Instead, assign **strictly disjoint DLLs/files** to each parallel agent in its prompt (e.g. Agent A owns `dlls/dcomp/`+`dxgi/`, Agent B owns `dlls/coremessaging/`, Agent C owns `dlls/windows.web/`).
- Never run two agents editing the same DLL or file concurrently; wait or serialize via `SendMessage`.

---

## 2. Multi-Prefix & Lock Isolation Law
Never share `/var/tmp/wa-appgate/prefix` or `/tmp/wa/wine.lock` across different targets. Every lane runs completely detached:

| Target | Lane ID | Prefix Path | Lock File |
|---|---|---|---|
| WhatsApp Desktop | `wa` | `/home/olge/.wine-lanes/prefix_wa` | `/tmp/wa/wine_wa.lock` |
| Windows Calculator | `calc` | `/home/olge/.wine-lanes/prefix_calc` | `/tmp/wa/wine_calc.lock` |
| Microsoft Store | `store` | `/home/olge/.wine-lanes/prefix_store` | `/tmp/wa/wine_store.lock` |
| WebView2 Smoke Tests | `wv2` | `/home/olge/.wine-lanes/prefix_wv2` | `/tmp/wa/wine_wv2.lock` |

- **Non-Destructive Teardown**: Never run global process kills (`pkill -f wine`, `pkill -9 wineserver`). Terminate only the target prefix:
  `WINEPREFIX=/home/olge/.wine-lanes/prefix_${LANE} /var/tmp/wine-installs/wbappgate/bin/wineserver -k`

---

## 3. Atomic Deployment Law (Zero Stale-Binary Policy)
Never copy compiled binaries to `lib/wine/` alone. Physical DLLs in `system32` shadow builtin search paths and cause phantom regression loops.

Always use:
```bash
/var/tmp/wine-tools/deploy-dll.sh <target> [--prefix <prefix>]
```
- Copies to `wbmerge` build -> `wbappgate/lib/wine/` -> `<prefix>/drive_c/windows/system32/` (and `share/wine/` for `wine.inf`).
- Validates MD5 matches across all destinations before exiting.

---

## 4. Fast-Exit Gate Law (Zero Dead Sleeps)
Never run unconditional `sleep 90` or `sleep 150` in test gates.

Always use:
```bash
/var/tmp/wine-tools/gate-runner.sh --lane <lane> [--timeout <sec>] [--debug <channels>] -- <app_command>
```
- Active watchdog checks process table every 0.5 s and exits the moment the app exits.
- Writes disk-buffered logs and `WV2_CENSUS` markers. Never relies on stdout over display/daemon redirection.
