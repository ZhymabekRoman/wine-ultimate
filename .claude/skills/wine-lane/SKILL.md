---
name: wine-lane
description: "Isolate subagents across independent lanes (Store, Calculator, WhatsApp, WebView2) using dedicated git worktrees and isolated WINEPREFIX paths. Use whenever launching multi-agent workflows or parallel tasks."
---

# Wine Multi-Lane Isolation Protocol

When orchestrating or running parallel work across the codebase, every lane MUST be strictly isolated to prevent cross-agent lock contention, binary clobbering, and process cross-kills.

## 1. Git Worktree Isolation
When spawning agents via `Agent()` or `Workflow()`, specify `isolation: "worktree"`:
```javascript
agent("Implement feature in lane X", { isolation: "worktree", label: "lane-X" })
```
The agent receives an isolated working directory and branch. Changes do not collide in the working tree.

## 2. Lane-Specific WINEPREFIX & Locks
Never share `/var/tmp/wa-appgate/prefix` or `/tmp/wa/wine.lock` across different lanes.
Standard lane identifiers:
- `wa`: WhatsApp Desktop (`/home/olge/.wine-lanes/prefix_wa`, `/tmp/wa/wine_wa.lock`)
- `calc`: Windows Calculator (`/home/olge/.wine-lanes/prefix_calc`, `/tmp/wa/wine_calc.lock`)
- `store`: Microsoft Store (`/home/olge/.wine-lanes/prefix_store`, `/tmp/wa/wine_store.lock`)
- `wv2`: WebView2 smoke tests (`/home/olge/.wine-lanes/prefix_wv2`, `/tmp/wa/wine_wv2.lock`)

## 3. Non-Destructive Teardown
Never issue global kills (`pkill -f wine`, `pkill -9 wineserver`).
Always terminate only the lane's server:
```bash
WINEPREFIX=/home/olge/.wine-lanes/prefix_${LANE} /var/tmp/wine-installs/wbappgate/bin/wineserver -k
```
