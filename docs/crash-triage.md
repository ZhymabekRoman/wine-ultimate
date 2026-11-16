# Crash → Minidump → Flight-Recorder Triage Runbook

This runbook documents the automated crash-capture and post-mortem triage pipeline in the `ultimate-sync` tree (`/var/tmp/wine-src-merge`, built at `/var/tmp/wine-builds/wbmerge`, installed at `/var/tmp/wine-installs/wbappgate`).

---

## 1. Artifact Locations, Naming, and Trigger Conditions

### 1.1 Output Directory and File Naming
Whenever a process hits a fatal exception, fail-fast interrupt, or unhandled second-chance exception, `ntdll` automatically writes two paired artifacts into `/var/tmp/wa-lanes/dumps/` (creating the directory with `0755` permissions if absent):

1. **Windows Minidump (`.dmp`)**:
   ```text
   /var/tmp/wa-lanes/dumps/<proc>_<pid>_<ts>.dmp
   ```
   - `<proc>`: Basename extracted from `PEB->ProcessParameters->ImagePathName` (sanitized to `[A-Za-z0-9._-]`; falls back to `"process"` if PEB is unreadable).
   - `<pid>`: Decimal Win32 Process ID (`GetCurrentProcessId()`, corresponding to hex `pid=%04x` in trace logs).
   - `<ts>`: Unix epoch timestamp in seconds (`time(NULL)`).

2. **Flight-Recorder Ring Buffer Trace (`_trace.txt`)**:
   ```text
   /var/tmp/wa-lanes/dumps/<proc>_<pid>_trace.txt
   ```
   - Flushed immediately after closing the `.dmp` descriptor by `flight_recorder_dump()` (`dlls/ntdll/unix/flight_recorder.c`, commit `e09ced88d`).
   - Contains up to the last `1000` committed events (`FLIGHT_RECORDER_DUMP_TAIL`) leading up to the fault.

3. **Stderr Notification**:
   ```text
   <tid>:err:seh:write_crash_minidump Crash minidump written to /var/tmp/wa-lanes/dumps/<proc>_<pid>_<ts>.dmp (code=<hex> rip=<ptr> rsp=<ptr>)
   ```

### 1.2 Trigger Hooks (`dlls/ntdll/unix/signal_x86_64.c`, `dlls/ntdll/unix/thread.c`)
`write_crash_minidump()` is guarded by `InterlockedCompareExchange(&dump_written, 1, 0)` so at most one minidump is emitted per process lifetime. It fires at:

- **First-chance fatal / fail-fast dispatch (`call_user_exception_dispatcher` in `signal_x86_64.c`)**:
  - `STATUS_FAIL_FAST_EXCEPTION` (`0xc0000602`)
  - `STATUS_STACK_BUFFER_OVERRUN` (`0xc0000409`, including `int 0x29` `__fastfail`)
  - `STATUS_BREAKPOINT` (`0x80000003`)
  - Null-pointer `STATUS_ACCESS_VIOLATION` (`0xc0000005` where `ExceptionInformation[1] == 0`)
  - CLR fail-fast exception `0xe0464645`
  - Any `NtSetContextThread` failure during user exception dispatch (`DISPATCH_FAIL`)
- **Second-chance unhandled exception (`NtRaiseException` in `thread.c` & `call_unhandled_exception_handler` in `exception.c`)**:
  - Any exception reaching `NtRaiseException(..., first_chance=FALSE)` prior to `NtTerminateProcess`.

### 1.3 Minidump Stream Layout (`09645a5ee`)
`write_crash_minidump()` writes a self-contained `MDMP` (`0x504d444d`, version `42899`, flags `0x00000005` = `MiniDumpWithDataSegs | MiniDumpWithHandleData`) directly from the Unix signal/exception context using `virtual_uninterrupted_read_memory`:

| Directory Index | Stream ID | Stream Name | Contents |
|---|---|---|---|
| `0` | `7` | `SystemInfoStream` | `PROCESSOR_ARCHITECTURE_AMD64` (`9`), processor count, OS version (`10.0.19045` or PEB override). |
| `1` | `15` | `MiscInfoStream` | `MINIDUMP_MISC1_PROCESS_ID` (`ProcessId = cur_pid`). |
| `2` | `6` | `ExceptionStream` | Faulting `ThreadId`, `ExceptionRecord` (`ExceptionCode`, `ExceptionFlags`, `ExceptionAddress`, parameters), and RVA to full `CONTEXT_AMD64_ALL`. |
| `3` | `3` | `ThreadListStream` | Crashing thread descriptor (`ThreadId`, `Teb`, stack memory range `[RSP & ~7, StackBase]` capped at `128 KB`, `ThreadContext` RVA). |
| `4` | `4` | `ModuleListStream` | Up to 64 loaded modules walked from `PEB->LdrData->InLoadOrderModuleList` (`BaseOfImage`, `SizeOfImage`, PE `TimeDateStamp`, `CheckSum`, `FullDllName`). |
| `5` | `5` | `MemoryListStream` | Crashing thread stack bytes (up to `0x20000` bytes) + 256-byte instruction window `[RIP - 0x80, RIP + 0x80)`. |
| `6` | `12` | `HandleDataStream` | `MINIDUMP_HANDLE_DATA_STREAM` header (16 bytes). |

In addition, user-mode `MiniDumpWriteDump()` in `dlls/dbghelp/minidump.c` supports `ModuleWriteCvRecord` (`IMAGE_DEBUG_TYPE_CODEVIEW` extraction), `ModuleWriteDataSeg` (writable `.data`/`.bss` section snapshots), and `MiniDumpWithHandleData` (`NtQuerySystemInformation(SystemHandleInformation)`).

---

## 2. Flight-Recorder Ring Buffer Format (`e09ced88d`)

Implemented in `dlls/ntdll/unix/flight_recorder.c`, the flight recorder maintains a lock-free 4 MB ring buffer in `ntdll.so`:

- **Ring size**: `FLIGHT_RECORDER_RING_BYTES = 4 * 1024 * 1024` (4 MB)
- **Slot count**: `FLIGHT_RECORDER_SLOTS = 16384` (power-of-two index mask `idx & 0x3fff`)
- **Flush tail**: `FLIGHT_RECORDER_DUMP_TAIL = 1000` entries written on crash

### 2.1 Binary Record Layout (`256` bytes)
```c
struct flight_recorder_entry
{
    UINT64 seq;          /* 0x00 (8B): 1-based monotonic sequence once committed; 0 while writing */
    UINT64 timestamp_ns; /* 0x08 (8B): CLOCK_MONOTONIC nanoseconds */
    DWORD  pid;          /* 0x10 (4B): Win32 process ID (fallback getpid()) */
    DWORD  tid;          /* 0x14 (4B): Win32 thread ID (get_thread_data()->tid) */
    char   text[232];    /* 0x18 (232B): single-line null-terminated event text (\r/\n -> ' ') */
};
C_ASSERT( sizeof(struct flight_recorder_entry) == 256 );
```

Writers reserve a slot via `InterlockedExchangeAdd64(&flight_write_idx, 1)`, zero `e->seq` with `__ATOMIC_RELEASE`, populate the fields, and publish `e->seq = seq` with `__ATOMIC_RELEASE`. Readers in `flight_recorder_dump()` bracket the `memcpy` with two `__ATOMIC_ACQUIRE` loads of `slot->seq` (`seq1 == s + 1 && seq2 == seq1`) to skip in-flight slots without locks.

### 2.2 Text Output Format in `<proc>_<pid>_trace.txt`
```text
# Wine Flight Recorder trace (pid=<dec_pid> total_events=<total_seq> dumped=<count>)
[<secs>.<usecs>] #<seq> pid=<hex_pid> tid=<hex_tid> <text>
```

### 2.3 Built-In Instrumented Events
Even when `WINEDEBUG=-all` is set, the flight recorder captures:
- `PROC_START exe=<path>` (`start_main_thread` in `dlls/ntdll/unix/loader.c`)
- `SPAWN_PROC child_pid=<pid> exe=<unix_name>` (`NtCreateUserProcess` in `dlls/ntdll/unix/process.c`)
- `TERMINATE_PROC handle=<h> exit=<code_hex>` (`NtTerminateProcess` in `dlls/ntdll/unix/process.c`)
- `ABORT_PROCESS status=<status_hex>` (`abort_process` in `dlls/ntdll/unix/thread.c`)
- `SIG_EXC code=<hex> flags=<hex> addr=<ptr> rip=<ptr> rsp=<ptr>` (`setup_raise_exception` in `dlls/ntdll/unix/signal_x86_64.c`)
- `FASTFAIL rcx=<u64> rip=<ptr> rsp=<ptr>` (`int 0x29` in `dlls/ntdll/unix/signal_x86_64.c`)
- `FAILFAST code=<hex> rip=<ptr> rsp=<ptr>` / `DISPATCH_FAIL status=<hex> code=<hex> rip=<ptr>` (`call_user_exception_dispatcher` in `dlls/ntdll/unix/signal_x86_64.c`)
- `RAISE_EXC code=<hex> flags=<hex> addr=<ptr> [fa=<ptr>] first=<0|1> rip=<ptr> rsp=<ptr>` (`NtRaiseException` in `dlls/ntdll/unix/thread.c`)
- `FATAL_EXC code=<hex> flags=<hex> addr=<ptr> rip=<ptr> rsp=<ptr>` (`NtRaiseException` unhandled path in `dlls/ntdll/unix/thread.c`)
- `DBG_PRINT <msg>` (`OutputDebugStringA` / `DBG_PRINTEXCEPTION_C` in `thread.c` and `vDbgPrintExWithPrefix` in `dlls/ntdll/rtl.c`)
- Every enabled `WINEDEBUG` line emitted via `unixcall_wine_dbg_write`, `wow64_wine_dbg_write`, and `__wine_dbg_output` (`dlls/ntdll/unix/debug.c`).

---

## 3. Opening Minidumps with `winedbg` (Batch Mode)

### 3.1 Command-Line Invocation Rules
1. **Always specify `C:\windows\system32\winedbg.exe` (with `.exe`) and `Z:\...` DOS paths**:
   Invoking bare `winedbg` without `.exe` causes `build_initial_params()` to fall back through `start.exe /exec`, which truncates the final character of `.dmp`.
2. **`--file` vs `--minidump`**:
   - Passing `<file.dmp>` as the positional target to `winedbg.exe` invokes `minidump_start()` → `minidump_reload()`, which reloads the saved dump, prints the faulting register/stack context and initial backtrace, and executes commands from `--file`.
   - Note that `winedbg.exe --minidump <pid>` is for *writing* a new minidump from a live process ID (`dbg_active_minidump()`), not for reading an existing `.dmp` file.
   - Note that `--file <path>` opens the command script with `GENERIC_READ | DELETE`, so copy or regenerate the command file before each run.

### 3.2 Batch Triage Recipe
```bash
printf "bt\ninfo threads\ninfo share\nq\n" > /tmp/wdbg_cmds.txt
WINEPREFIX=/home/olge/.wine-lanes/prefix_calc DISPLAY=:97 WINEDEBUG=-all \
  /var/tmp/wine-installs/wbappgate/bin/wine C:\\windows\\system32\\winedbg.exe \
  --file Z:\\tmp\\wdbg_cmds.txt \
  Z:\\var\\tmp\\wa-lanes\\dumps\\<proc>_<pid>_<ts>.dmp
WINEPREFIX=/home/olge/.wine-lanes/prefix_calc \
  /var/tmp/wine-installs/wbappgate/bin/wineserver -k 2>/dev/null || true
```

### 3.3 Quick Header & Exception Inspection (No Wine Process Needed)
To scan all `.dmp` files in `/var/tmp/wa-lanes/dumps/` for exception codes and fault addresses without spawning Wine:
```bash
python3 -c '
import glob, struct
for p in sorted(glob.glob("/var/tmp/wa-lanes/dumps/*.dmp")):
    data = open(p, "rb").read()
    if data[:4] != b"MDMP": continue
    nstreams, dir_rva = struct.unpack_from("<II", data, 8)
    for i in range(nstreams):
        stype, dsize, rva = struct.unpack_from("<III", data, dir_rva + i*12)
        if stype == 6:
            tid, _, code, flags, rec, addr = struct.unpack_from("<IIIIQQ", data, rva)
            print(f"{p}: tid={tid:#x} code={code:#010x} addr={addr:#x}")
'
```

---

## 4. End-to-End Controlled Proof (`crashme.exe` on `calc` Lane)

### 4.1 Reproducer (`crashme.c`)
Compiled with `-O1 -fno-omit-frame-pointer -gdwarf-4 -nostdlib -Wl,-e,crashme_entry -Wl,--export-all-symbols`:
```bash
x86_64-w64-mingw32-gcc -O1 -fno-omit-frame-pointer -gdwarf-4 -nostdlib \
  -Wl,-e,crashme_entry -Wl,--export-all-symbols /tmp/crashme.c -lkernel32 -o /tmp/crashme.exe
/var/tmp/wine-tools/gate-runner.sh --lane calc --timeout 15 \
  --debug err+seh,+heap,+virtual --tag calc_crashme -- Z:\\tmp\\crashme.exe
```

### 4.2 Captured Artifacts
```text
-rw-r--r-- 1 olge olge  3016 Nov 16 08:46 /var/tmp/wa-lanes/dumps/crashme.exe_276_1794800819.dmp
-rw-r--r-- 1 olge olge 65557 Nov 16 08:46 /var/tmp/wa-lanes/dumps/crashme.exe_276_trace.txt
```

### 4.3 `winedbg.exe` Batch Triage Output
```text
WineDbg starting minidump on pid 0114
  crashme.exe was running on #16 X86_64 CPUs on Windows Win10 (26100)
Register dump:
 rip:0000000140001021 rsp:000000100090fea0 rbp:000000100090fec0 eflags:00010202 (  R- --  I   - - - )
 rax:0000000000000005 rbx:0000000000000006 rcx:00000000deadbef4 rdx:0000000000000000
 rsi:0000000000000300 rdi:0000001000930000  r8:000000000000003c  r9:000000000000003c r10:00000000c0000001
 r11:0000000170086f20 r12:0000000000000005 r13:000000017800f1d8 r14:00000001780232b0 r15:000000017001d5e0
Backtrace:
=>0 0x00000140001021 trigger_null_deref+0x21(step=0x5) [/tmp/crashme.c:8] in crashme (0x0000100090fec0)
  1 0x000001400010e7 run_workload+0xb9(count=0x5) [/tmp/crashme.c:24] in crashme (0x0000100090ff00)
  2 0x00000140001116 crashme_entry+0x1d() [/tmp/crashme.c:32] in crashme (0x0000100090ff70)
  3 0x00000178011699 in kernel32 (+0x11699) (0000000000000000)
8	    *null_ptr = 0xdeadbeef + step;
process  tid      prio    name (all IDs are in hex)
00000114 (D) crashme.exe
	00000118    ? <==
Module  Address                                 Debug info      Name (4 modules)
PE             140000000-       14000d000       Dwarf-4         crashme
PE-Wine        170000000-       170458000       Deferred        ntdll
PE-Wine        174000000-       1746c5000       Deferred        kernelbase
PE-Wine        178000000-       1781cf000       Dwarf-4         kernel32
```

### 4.4 Paired Flight-Recorder Tail (`crashme.exe_276_trace.txt`, Last 20 Entries)
```text
[503438.190775] #471 pid=0114 tid=0118 0118:trace:heap:RtlFreeHeap handle 0000001000930000, flags 0, ptr 0000001000966B80, return 1, status 0.
[503438.190926] #472 pid=0114 tid=0118 0118:trace:heap:RtlAllocateHeap handle 0000001000930000, flags 0x8, size 0x100, return 0000001000966C30, status 0.
[503438.191049] #473 pid=0114 tid=0118 0118:trace:heap:RtlFreeHeap handle 0000001000930000, flags 0, ptr 0000001000966C30, return 1, status 0.
[503438.191200] #474 pid=0114 tid=0118 0118:trace:heap:RtlAllocateHeap handle 0000001000930000, flags 0x8, size 0x180, return 0000001000966D60, status 0.
[503438.191317] #475 pid=0114 tid=0118 0118:trace:heap:RtlFreeHeap handle 0000001000930000, flags 0, ptr 0000001000966D60, return 1, status 0.
[503438.191467] #476 pid=0114 tid=0118 0118:trace:heap:RtlAllocateHeap handle 0000001000930000, flags 0x8, size 0x200, return 0000001000966F10, status 0.
[503438.191584] #477 pid=0114 tid=0118 0118:trace:heap:RtlFreeHeap handle 0000001000930000, flags 0, ptr 0000001000966F10, return 1, status 0.
[503438.191742] #478 pid=0114 tid=0118 0118:trace:heap:RtlAllocateHeap handle 0000001000930000, flags 0x8, size 0x280, return 0000001000967140, status 0.
[503438.191872] #479 pid=0114 tid=0118 0118:trace:heap:RtlFreeHeap handle 0000001000930000, flags 0, ptr 0000001000967140, return 1, status 0.
[503438.191875] #480 pid=0114 tid=0118 0118:trace:virtual:NtFreeVirtualMemory 0xffffffffffffffff 0x1000fc0000 00000000 8000
[503438.191893] #481 pid=0114 tid=0118 SIG_EXC code=c0000005 flags=00000000 addr=0x140001021 rip=0x140001021 rsp=0x100090fea0
[503438.191897] #482 pid=0114 tid=0118 0118:trace:virtual:NtQueryVirtualMemory (0xffffffffffffffff, (nil), info_class=0, 0x100090e800, 48, 0x100090e658)
[503438.191899] #483 pid=0114 tid=0118 RAISE_EXC code=c0000005 flags=00000000 addr=0x140001021 fa=(nil) first=0 rip=0x140001021 rsp=0x100090fea0
[503438.191900] #484 pid=0114 tid=0118 0118:trace:virtual:NtAllocateVirtualMemory 0xffffffffffffffff (nil) 00010000 3000 00000004
[503438.191902] #485 pid=0114 tid=0118 0118:trace:virtual:map_view got mem in reserved area 0x1000fc0000-0x1000fd0000
[503438.191904] #486 pid=0114 tid=0118 0118:trace:virtual:seed_card_shadow card-table seed hi 0x80fe2000 size 0xfa0000000 skipped, errno 17
[503438.191905] #487 pid=0114 tid=0118 0118:trace:virtual:dump_view View: 0x1000fc0000 - 0x1000fcffff c-rw- (valloc)
[503438.191906] #488 pid=0114 tid=0118 0118:trace:virtual:dump_view       0x1000fc0000 - 0x1000fcffff c-rw-
[503438.191907] #489 pid=0114 tid=0118 0118:err:seh:NtRaiseException Unhandled exception code c0000005 flags 0 addr 0x140001021
[503438.191908] #490 pid=0114 tid=0118 FATAL_EXC code=c0000005 flags=00000000 addr=0x140001021 rip=0x140001021 rsp=0x100090fea0
```
The trace pinpoints:
1. Five consecutive `RtlAllocateHeap` / `RtlFreeHeap` pairs (`#470`–`#479`, sizes `0x80`..`0x280` on heap `0x1000930000`).
2. `NtFreeVirtualMemory` (`#480`) releasing the `0x1000fc0000` `VirtualAlloc` page.
3. Hardware page fault `SIG_EXC code=c0000005` (`#481`) at `rip=0x140001021` (`trigger_null_deref+0x21`).
4. `NtQueryVirtualMemory` (`#482`) and second-chance `RAISE_EXC` (`#483`, `first=0`, `fa=(nil)`) followed by `FATAL_EXC` (`#490`).

---

## 5. Mapping Stripped `msedge.dll+offset` to Chromium Source

When triaging WebView2 (`msedgewebview2.exe`) crashes without Microsoft's private `.pdb` symbol server, map `msedge.dll+<RVA>` to Chromium source functions in four steps.

### 5.1 Step 1: Read PE Section Headers (`llvm-readobj --sections` / `objdump -h`)
For `msedge.dll` (`156.0.4314.42`, `355,157,320` bytes, `ImageBase = 0x180000000`):

```text
Section   VirtualAddress (RVA)   VirtualSize   PointerToRawData   Formula (File Offset -> RVA)
.text     0x00001000             0x11272924    0x00000600         RVA = file_off + 0x0a00
.rdata    0x11274000             0x02f7e658    0x11273000         RVA = file_off + 0x1000
.data     0x141f3000             0x00356ad8    0x141f1800         RVA = file_off + 0x1800
.pdata    0x1454a000             0x00b94b58    0x143bfe00         RVA = file_off + 0x18a200
```

### 5.2 Step 2: Resolve Exact Function Bounds via `.pdata` (`RUNTIME_FUNCTION`)
Every non-leaf x64 function in `msedge.dll` has a 12-byte `IMAGE_RUNTIME_FUNCTION_ENTRY` (`{BeginAddress, EndAddress, UnwindInfoAddress}`) in `.pdata`:

```bash
python3 -c '
import struct
p = "/home/olge/.wine-lanes/prefix_wa/drive_c/Program Files (x86)/Microsoft/EdgeWebView/Application/156.0.4314.42/msedge.dll"
data = open(p, "rb").read()
pdata_raw, pdata_sz = 0x143bfe00, 0x00b94c00
for rva in [0x23f7f0, 0x23fd69, 0x4e73233, 0x5482c6b]:
    for off in range(pdata_raw, pdata_raw + pdata_sz, 12):
        b, e, u = struct.unpack_from("<III", data, off)
        if b <= rva < e:
            print(f"RVA {rva:#x} -> RUNTIME_FUNCTION [{b:#x} .. {e:#x}) unwind={u:#x}")
            break
'
```
Output:
```text
RVA 0x23f7f0 -> RUNTIME_FUNCTION [0x23eed0 .. 0x23f91c) unwind=0x13e81204
RVA 0x23fd69 -> RUNTIME_FUNCTION [0x23f920 .. 0x240275) unwind=0x13e79564
RVA 0x4e73233 -> RUNTIME_FUNCTION [0x4e73233 .. 0x4e73660) unwind=0x1417ac58
RVA 0x5482c6b -> RUNTIME_FUNCTION [0x5482c30 .. 0x5482c72) unwind=0x13e79f14
```

### 5.3 Step 3: Disassemble and Cross-Reference `.rdata` Constants / Strings (`strings -t x`)
Disassemble the `RUNTIME_FUNCTION` range using `objdump` (passing `0x180000000 + RVA` as `--start-address`):
```bash
objdump -d -M intel --start-address=0x18023f700 --stop-address=0x18023fe00 \
  "/home/olge/.wine-lanes/prefix_wa/drive_c/Program Files (x86)/Microsoft/EdgeWebView/Application/156.0.4314.42/msedge.dll"
```
To convert any RIP-relative `.rdata` target `0x180000000 + rdata_rva` to a file offset for `strings -t x` or `dd`:
```text
rdata_file_offset = rdata_rva - 0x1000
```

### 5.4 Worked Example: `msedge.dll+0x23f7f0` (`ThreadCache::FillBucket`) & `0xc000001d` / `0x80000003` PartitionAlloc Crash Family
1. **Locating `ThreadCache::FillBucket` (`[0x23eed0 .. 0x23f91c)`)**:
   - At `0x18023f70b` (`RVA 0x23f70b`), the function calls `0x18023f920` (`PartitionBucket::SlowPathAlloc`, `RUNTIME_FUNCTION [0x23f920 .. 0x240275)`) to refill an empty thread-cache bucket.
   - At `0x18023f7e8..0x18023f7f0`:
     ```text
     18023f7e8: f3 0f 6f 05 00 da 7b 12   movdqu xmm0, XMMWORD PTR [rip+0x127bda00] # 0x1929fd1f0
     18023f7f0: 66 0f 7f 02               movdqa XMMWORD PTR [rdx], xmm0
     ```
     Reading `.rdata` RVA `0x129fd1f0` (`file_off = 0x129fc1f0`) yields `00 ad db ba 00 ad db ba ...` (`0xbadbad00badbad00`, PartitionAlloc's `kFreelistZap` / poison pattern in `ThreadCache::FillBucket`).
   - At `0x18023f750..0x18023f76b`, `FillBucket` writes the byte-swapped encoded freelist next pointer (`bswap rax; mov [r14], rax; not rax; mov [r14+8], rax`).

2. **Tracing the Fault into `PartitionBucket::SlowPathAlloc` (`msedge.dll+0x23fd69`) and the `0xc000001d` / `0x80000003` Cold Traps**:
   - Inside `0x18023f920` (`PartitionBucket::SlowPathAlloc`), while initializing a newly provisioned slot span, RVA `0x23fd60..0x23fd72` (`file_off = 0x23f360..0x23f372`) links slots onto the freelist:
     ```text
     18023fd60: 49 f7 d0       not    r8
     18023fd63: 49 21 e8       and    r8, rbp
     18023fd66: 49 0f c8       bswap  r8
     18023fd69: 4c 89 02       mov    QWORD PTR [rdx], r8
     18023fd6c: 49 f7 d0       not    r8
     18023fd6f: 4c 89 42 08    mov    QWORD PTR [rdx+0x8], r8
     ```
   - When `VirtualAlloc(..., MEM_COMMIT, ...)` re-committed a previously decommitted PartitionAlloc page that retained non-zero bytes, `cmp QWORD PTR [r14], 0` at `0x18023fd9c` saw a stale non-zero head while `rdx` (previous slot pointer) was `0`, faulting at `0x18023fd69` (`mov [rdx], r8` with `rdx=0`).
   - Similarly, when PartitionAlloc's encoded-freelist shadow check (`xor rdx, r8; cmp rdx, -1`) or slot-span check fails, execution jumps to the out-of-line PartitionAlloc corruption traps:
     - `0x185482c30` (`RVA 0x5482c30`), which loads crash-key string `"slotsize"` from `.rdata` RVA `0x130c2f68` (`file_off = 0x130c1f68`, verifiable via `strings -t x`) and executes `int3; ud2; ud1` at `msedge.dll+0x5482c6a..0x5482c6d` (logged in `wa_qrz_whl2_run.log`: `BREAKPOINT hit! rip=0x1ef0032c6b (mod=msedge.dll +5482c6b)`).
     - `0x184e73233` (`RVA 0x4e73233`), which executes `0f 0b` (`ud2`), raising `0xc000001d` (`STATUS_ILLEGAL_INSTRUCTION`, logged in `wa_sdiag_run.log`: `code=c000001d (EXCEPTION_ILLEGAL_INSTRUCTION) flags=0 addr=0000001EEFA23233`, where `msedge.dll` base is `0x1eeac70000` + `0x4e73233`).

3. **Wine Fix & SEH-Recovery (`ce5f91f36`)**:
   - **Root fix (`dlls/ntdll/unix/virtual.c`)**:
     - `allocate_virtual_memory()` now issues `madvise(p, range_len, MADV_DONTNEED)` on uncommitted `valloc` pages before setting `VPROT_COMMITTED`, guaranteeing zero-filled pages on re-commit.
     - `fill_basic_memory_info()` (`VirtualQuery`) coalesces adjacent uncommitted pages using `vprot_mask = VPROT_COMMITTED` when the base page is uncommitted.
   - **SEH-recovery fallback (`dlls/ntdll/unix/signal_x86_64.c:2952`)**:
     - If `segv_handler()` catches a write fault to `0x0` (`rec.ExceptionInformation[0] == EXCEPTION_WRITE_FAULT && !rec.ExceptionInformation[1]`) with `RDX == 0` at the 10-byte instruction sequence `4c 89 02 49 f7 d0 4c 89 42 08`, it writes `RBP` directly into `*(void **)R14` (`head_ptr`), advances `RIP += 10`, and resumes execution cleanly.

### 5.5 Real-World Dump Examples from `/var/tmp/wa-lanes/dumps/` and Crashpad
1. **`WhatsApp.Root.exe_376_1794762482.dmp` (`28,984` bytes, `code=0xc0000005`) & `WhatsApp.Root.exe_372_1794763383.dmp` (`31,600` bytes, `code=0xc0000409`)**:
   - Paired with `/var/tmp/wa-lanes/dumps/WhatsApp.Root.exe_372_trace.txt` (`36,889` bytes):
     ```text
     [468540.714755] #295 pid=0174 tid=02f4 02f4:trace:dcomp:device_QueryInterface iface 00000010AA79C270, iid {c37ea93a-e7aa-450d-b16f-9746cb0407f3}, out 000079D0001304C8
     [468540.714760] #296 pid=0174 tid=02f4 02f4:trace:dcomp:device_AddRef iface 00000010AA79C270, ref 3.
     [468540.724074] #297 pid=0174 tid=0178 FASTFAIL rcx=2 rip=0x1effc0bd3d rsp=0x100090c410
     [468540.724075] #298 pid=0174 tid=0178 RAISE_EXC code=c0000409 flags=00000001 addr=0x1effc0bd3d first=0 rip=0x1effc0bd3d rsp=0x100090c410
     [468540.724077] #299 pid=0174 tid=0178 FATAL_EXC code=c0000409 flags=00000001 addr=0x1effc0bd3d rip=0x1effc0bd3d rsp=0x100090c410
     ```
   - `winedbg.exe` resolves both the stripped `coreclr.dll` module offsets and the DWARF-4 `ntdll.dll` loader frames:
     ```text
     =>0 0x00001effc0bd3d in coreclr (+0x15bd3d) (0x0000100090c580)
       1 0x00001effab6df2 in coreclr (+0x6df2) (0x0000100090c580)
       2 0x00001effab7b30 in coreclr (+0x7b30) (0x0000100090c580)
       3 0x00001effab70c5 in coreclr (+0x70c5) (0x0000100090d7c0)
       4 0x000001700119e9 in ntdll (+0x119e9) (0x0000100090d7c0)
       5 0x0000017004b467 set_security_cookie+0xff [/var/tmp/wine-src-merge/dlls/ntdll/loader.c:2273] in ntdll (0x0000100090d7c0)
     ```
2. **`msedgewebview2.exe` Crashpad/Minidump Triage**:
   - Note that Chromium registers a Vectored Exception Handler (`Crashpad`) that intercepts `0xc000001d` (`ud2`) on first chance and terminates the renderer before second-chance `NtRaiseException`, whereas `0x80000003` (`STATUS_BREAKPOINT`), `0xc0000409` (`STATUS_STACK_BUFFER_OVERRUN`), `0xc0000602` (`STATUS_FAIL_FAST_EXCEPTION`), and null-pointer `0xc0000005` are captured immediately on first-chance entry in `call_user_exception_dispatcher()`.
   - Both `/var/tmp/wa-lanes/dumps/*.dmp` and Chromium's `EBWebView/Crashpad/reports/*.dmp` open directly in `winedbg.exe`:
     ```text
     WineDbg starting minidump on pid 03ec
       msedgewebview2.exe was running on #16 X86_64 CPUs on Windows Win10 (26100)
     Backtrace:
     =>0 0x006fffeb53d2a3 in msedge (+0x487d2a3) (0x000000fb10f100)
       1 0x006fffea207653 in msedge (+0x3547653) (0x000000fb10f100)
       2 0x006fffea20330c in msedge (+0x354330c) (0x000000fb10f100)
     ```

---

## 6. Environment Gates and Sampling Recipes

### 6.1 `WINEDEBUG` Sampling Recipe for Crash Triage
- **Recommended Crash-Capture Channel Set**:
  ```bash
  WINEDEBUG=-all,err+seh,+virtual,+heap
  ```
  or process-scoped for multi-process WebView2 runs:
  ```bash
  WINEDEBUG=-all,err+seh,msedgewebview2.exe:+virtual
  ```
- **Why `err+seh` instead of `+seh` (`trace+seh`)**:
  - `err+seh` emits `Crash minidump written to ...` and unhandled exception summaries with zero hot-loop overhead.
  - Full `+seh` (`trace+seh`) activates the `FIRST_CHANCE_AV` register-state dumper in `NtRaiseException` (`dlls/ntdll/unix/thread.c:1734`), which raw-dereferences any 8-byte-aligned value `< 0x7fffffff0000` in `rbx/rbp/r12/r13/r14/r15` (such as a small aligned allocation size like `0x280`), causing a nested `handle_syscall_fault` inside `NtRaiseException` that aborts exception dispatch before `write_crash_minidump()` runs.
  - Because `d2f067762` demoted routine first-chance AV diagnostics from `ERR_(seh)` to `TRACE_(seh)`, keeping `err+seh` avoids log storms while preserving all fatal crash diagnostics.
- **Ring Buffer Retention**:
  - Every enabled `WINEDEBUG` line consumes one 256-byte slot in the 16,384-slot ring buffer, and `flight_recorder_dump()` writes the final 1,000 slots on crash. Keep noisy channels (`+relay`, `+all`) off so the 1,000-entry window spans a meaningful time horizon before the fault.

### 6.2 Virtual Memory & DEP Environment Gates
| Environment Variable | Source Location | Behavior & When to Use |
|---|---|---|
| `WINE_DISABLE_VPROT_LAYER2=1` | `dlls/ntdll/unix/virtual.c:280` (`layer2_disabled()`) | Disables Layer-2 `VPROT_EXEC_SUSPENDED` fault-driven exec/write alternation for private `EXEC+WRITE` pages while keeping Layer-1 (compound `PAGE_*` normalization in `get_vprot_flags`) active. Use for A/B bisecting JIT/R2R page-protection faults. |
| `WINE_DEP_THAW_EXES=<exe1>:<exe2>` | `dlls/ntdll/unix/signal_x86_64.c:2865` (`thaw_allowed()`) | Colon-separated per-image allowlist for the DEP-off `PAGE_READWRITE` → `PAGE_EXECUTE_READWRITE` thaw shim on `EXCEPTION_EXECUTE_FAULT` (up to 16 regions). Never enable for `msedgewebview2.exe` (V8/PartitionAlloc guard pages rely on execute faults). |
| `WINE_DISABLE_VFS_CACHE=1` | `dlls/ntdll/unix/file.c:3395` | Bypasses the in-process VFS negative/stat lookup cache when diagnosing missing file dispositions. |
