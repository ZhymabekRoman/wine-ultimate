---
name: wine-gate
description: "Execute Wine test gates with active process monitoring, condition-driven early exit (zero dead sleeps), and disk-buffered logging. Use whenever running verification gates or application probes."
---

# Wine Fast-Exit Gate Protocol

Never execute fixed unconditional `sleep 90` or `sleep 150` inside test gates. 65% of test runs die in under 15 seconds; unconditional sleeps waste dozens of wall-clock hours.

## Mandatory Tool
Execute:
```bash
/var/tmp/wine-tools/gate-runner.sh --lane <lane> [--timeout <sec>] [--debug <channels>] -- <app_command>
```

## Features
1. **Isolated Prefix & Lock**: Uses `/var/tmp/wa-lanes/prefix_${LANE}` and `/tmp/wa/wine_${LANE}.lock`. Allows multiple lanes to run gates simultaneously without lock contention.
2. **Active Watchdog**: Checks process table every 0.5 s. The instant the process exits, the gate concludes immediately.
3. **Disk-Buffered Observability**: Redirects stdout/stderr directly to persistent log files and writes `WV2_CENSUS` markers. Never relies on volatile stdout.
4. **Isolated Teardown**: Tears down only the lane-specific wineserver upon exit. Never kills sibling sessions.
