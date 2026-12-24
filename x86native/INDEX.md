# Native x86-64 on RISC OS: an index

What there is, where it lives, how to build and test it, every patch and what it is for, and what
is known not to work. The design is in [README.md](README.md) (the loader, the gate, faults); this
file is the map. Paths are from `~/riscos/`; the three repositories are `riscos-linux` (this one),
`riscos-crossdev` (the toolchain) and `riscos-rolpkg` (packages).

## The pieces

| Piece | Where | What it is |
|---|---|---|
| qemu patch | `riscos-linux/qemu/qemu-8.2.2-riscos-x86-native.patch` | Makes `NativeSupport_X86Enter` run x86-64 code on the host CPU: the gate (ABI 2), SWIs, faults in native code; the reverse gate (`X86Call`), the 5 ms tick, `X86Spawn` (Linux processes) and `X86ModuleLoad/Free` (modules). Rebuild: `STATIC=1 qemu/build.sh`, then `make image-x86_64` |
| Loader | `riscos-linux/x86native/loader/x86run.c` | `x86run`: an ARM program that loads an x32 or 64-bit PIE ELF into a dynamic area and enters it. Closes its own stdin/stdout/stderr before it does, so the program opens redirections itself |
| Run type | `riscos-linux/harddisc/extras/Choices/Boot/PreDesk/TestBed,feb`, `images/mkimage-x86_64.sh` | The image puts `x86run` in `HardDisc4.!Boot.Library` (on `Library$Path`, so it is also a command) and the boot file sets `Alias$@RunType_FE6` to it, so `&FE6` programs run by double-click |
| Toolchain | `riscos-crossdev/toolchain/x86_64/` | GCC 16.2 + binutils 2.45 for `x86_64-unknown-riscos` (x32 default, `-m64` multilib), with C++ (libstdc++, exceptions) |
| C library | `riscos-crossdev/toolchain/x86_64/unixlib/` | UnixLib (pinned GCCSDK 64c6f81) ported to x86-64, `-m64` and `-mx32`, installed into the sysroot |
| OSLib, SFLib | `riscos-crossdev/toolchain/x86_64/oslib/`, `.../sflib/` | OSLib r477 (headers and SWI veneers generated from its own `.swi` definitions by DefMod, with a new `-x86c` output that writes the veneers as C over the gate) with OSLibSupport, and Steve Fryatt's SFLib 925544b with a malloc-based `flex`; installed in the sysroot (`include/oslib`, `include/sflib`, `libOSLib32.a`, `libOSLibSupport32.a`, `libSFLib32.a`, `libflex.a`). ARM Wimp programs written with them compile unchanged for x86-64; **use `-mx32`** (OSLib's structures hold 32-bit pointers; see `oslib/README.md`) |
| NetSurf | `riscos-crossdev/toolchain/x86_64/netsurf/` | NetSurf master (RISC OS frontend, OSLib) built for x86-64 (`-mx32`) with its libraries (libcss, libdom, hubbub, libpng, jpeg, expat, c-ares...), window Templates made by CCres run in the VM; starts in the desktop and passes `tests/desktop.sh` (windows, resources, PNG icon). network works too (libcurl + OpenSSL: http and https, tested), JavaScript (Duktape, off unless `enable_javascript:1` in Choices) and WebP, in the image as `Demo64-x86.!NetSurf`; see its `README.md` |
| Libraries | `riscos-recipes/` | recipes (`rr build`, `rr pack`) for the libraries x86-64 programs use; one target file per processor (only `x86_64-x32` so far); see its `README.md` |
| Modules | `riscos-linux/x86native/modules/` | RISC OS modules written in x86-64 code: `mkx86mod.py` makes a normal module (an ARM shim with the ELF embedded), `x86mod.h`/`runtime/` for the C side, `examples/x86test/`; qemu's `NativeSupport_X86ModuleLoad/Free` (&5AF47/&5AF48) load the ELF as a parked native context that the shim calls with `X86Call`. See `modules/README.md` |
| Magnetoids | `riscos-linux/x86native/ports/magnetoids/` | dpt/Magnetoids-in-C with a RISC OS host; `Demo64-x86.!Magnetoids`; needs the game's own files; see its `README.md` |
| OpenTTD | `riscos-linux/x86native/ports/openttd/` | OpenTTD 16.0 on SDL 2 with Andrew's RISC OS Wimp driver; runs in a desktop window |
| Demos, bench | `x86native/demo`, `x86native/bench` | `hello`, a Wimp window, CoreMark and the benchmark kernels |

## Building

    riscos-crossdev/toolchain/x86_64/build.sh            # binutils, then GCC (+ libgcc, libstdc++ once UnixLib is installed)
    riscos-crossdev/toolchain/x86_64/unixlib/build.sh -m64; unixlib/build.sh -mx32; unixlib/install.sh all   # rebuild both after a change
    riscos-crossdev/toolchain/x86_64/check-isolation.sh  # the compiler never looks at the host's headers or libraries
    make -C riscos-linux/x86native                        # x86run, demos, bench
    riscos-linux/x86native/ports/openttd/x86/make-app.sh  # (after build-openttd, which builds its libraries from riscos-recipes) !OpenTTD

GCC has to be rebuilt after UnixLib's headers are first installed (C++), and again if its patches
change; `build.sh gcc` does both languages and both ABIs.

## The image: one for the VM, the tests and real machines

`make image-x86_64` builds `out/x86_64/build/riscos-x86_64.img` (`images/mkimage-x86_64.sh`): Debian's kernel, boots by BIOS
or UEFI from USB, SATA, NVMe or virtio, with the development login. `make run-x86_64` boots it through
`out/x86_64/run.qcow2`, so the image stays as built (VM changes are kept until the next build; `FRESH=1` drops them).
`make image-usb` copies the same build to `out/x86_64/riscos-x86_64-usb.img` for a stick (`images/finish-usb.sh`;
`DEV_TOOLS=0` removes the development login). `riscos-install` copies a booted stick to a disk. User's guide:
`images/README-x86_64-usb.md`. (Until 21 Dec the VM had its own image with a trimmed Linux 7.2, `kernel/x86_64-7.2`:
no longer used.)

| What | Where |
|---|---|
| Debian 13's kernel, all its modules, ~750 MB of firmware | `debian_kernel` in `images/mkimage-x86_64.sh` |
| The initramfs: busybox + `rol-modd` + the storage/USB/file system modules, found by UUID; no udev (these images can't have it: `riscos-support` pins it out, `riscos-print` conflicts). A package, `riscos-initramfs`, providing `linux-initramfs-tool`, with the kernel hooks, so `apt` kernel upgrades work | `images/riscos-initramfs/` |
| `rol-modd` loads compressed modules (`.ko.xz`: `finit_module` with `MODULE_INIT_COMPRESSED_FILE`) | `images/fe/rol-modd.c` |
| GRUB 2.12: the EFI program (`grub-mkstandalone`, searches the root by UUID), and the BIOS boot sector and core image written into the MBR and the 1 MiB gap (`images/grub-bios-embed.py`: `grub-bios-setup` can't run unprivileged); a fixed `grub.cfg` using `/boot/vmlinuz` and `/boot/initrd.img` (the links Debian's kernel package keeps current) | `mkimage-x86_64.sh`, `images/grub-bios-embed.py` |
| The installer: MBR with a 128 MB FAT (type EF) and a system partition, `rsync` of the running system, GRUB for both firmwares with the new UUID; options for no prompts | `images/riscos-install` |
| sshd: installed, started by `init` only if `/etc/ssh/riscos-sshd` exists (the dev image has it; the installer makes it if asked) | `images/fe/init.c`, `riscos-install` |

Tests (the development image, over ssh): `tests/image-boot.sh IMAGE [uefi|bios] [usb|sata|nvme]` (one combination; `NOSSH=1` for the
production image, judged from the console), `tests/install-test.sh` (the installer, then the installed disk booted alone by both
firmwares), `tests/images.sh` (all six combinations and the installer). `tests/lib.sh` and `clean.sh` apply as before.

**Decision (20 Dec, user): the initramfs stays udev-free (`riscos-initramfs`), for now.** `riscos-support` pins `udev` (and
systemd, systemd-sysv, sysvinit-core) out of apt, `riscos-print` conflicts with it, and `riscos-support` removes them again if
they get in; Debian's `initramfs-tools` needs udev, so `riscos-initramfs` is a replacement for it, not Debian's tool.
Andrew's reason for the udev pin isn't written down (the commit is about systemd arriving through CUPS's colord). Likely
places to hit trouble on real machines, where the answer may be to revisit this (real udev, which means changing
`riscos-support`, `riscos-print` and `init`): packages with `initramfs-tools` hooks (encrypted or LVM or RAID roots), things that use
udev's database (some touchpads and input devices, ALSA mixer restore, backlight), a display driver that finishes loading after `rol-fb`
looks for a display. `riscos-support`'s second pin (`/etc/apt/preferences.d/riscos-firmware`: nvidia, intel-graphics and
intel-misc firmware) refuses packages the Debian kernel does use, so the image build empties that file (not deletes it: the postinst
rewrites a missing one) and marks the three packages manual (`rol-info` purges automatic ones while the file exists). Verified 20 Dec:
`i915` firmware is there; the image is 100 MB bigger (850 MB of firmware).

**Secure Boot works** (Debian's signed shim, GRUB and kernel; `SECBOOT=1 tests/image-boot.sh`: OVMF with Microsoft's keys, Linux reports it enabled and locked down; verified 20 Dec; the installer's output not yet tried with it on). **Not yet:** installing beside another system, GPT disks over 2 TB.

## What the build and the tests leave behind, and clearing it

- **The proxy demo** (`tests/wimp/proxy-hog.c`, `proxy-observer.c`, `proxy-demo/Proxy*,feb`; in the images at `HardDisc4.TestBed.x86native.ProxyDemo`):
  run `ProxyLinux` and `ProxyInProcess` (double-click, in the desktop); each leaves `Result-linux` / `Result-inprocess` there, about 15 s later:
  the null events the observer got per quarter second while the hog computed for 4 s. In process: a run of zeros. As a Linux
  process: hundreds throughout. (The observer shows the per-program way to ask for the mode: set `X86Run$Linux`, start the task, wait
  half a second for the loader to read it, unset it.)
- **The HardDisc4 overlay:** the image build copies the folder `OVERLAY` (default `out/x86_64/harddisc`, laid out as HardDisc4 is) over
  HardDisc4 at the end, so anything put there is in the image. `make -C x86native overlay` (run by `make image-x86_64`) fills it with `Demo64-x86/` (`!BenchARM`, `!BenchX86`, `!OpenTTD`, `!NetSurf`, `!Paint`, `!Magnetoids`, whichever are built, and a ReadMe) and `TestBed/x86native/` (the test programs,
  modules, `LinuxOn`/`LinuxOff`). Verified 20 Dec in a booted image.
- **The image** is built in `out/x86_64/build` (`WORK=`), not `/tmp`: on this machine `/tmp` is RAM, and the
  image, its root tree and the downloads came to 2.3 GB there. `make run-x86_64` and the tests find it there (or
  at the old `/tmp/riscos-x86_64-build` if that is all there is). When it is made, `mkimage-x86_64.sh` removes its
  intermediates (the Debian root tree, the stage directories); `KEEP_WORK=1` keeps them. The downloads stay
  (about 100 MB), so the next build needs no network.
- **The tests** make their temporary directories in `out/x86_64/test-tmp` (`TESTTMP=`), through
  `tests/lib.sh`: removed when a script ends, is interrupted (Ctrl-C, `kill`) or fails, with `KEEP=1` to keep one
  for a look; anything a SIGKILL left is removed (after 6 hours) by the next test. `tests/run-vm.sh` doesn't copy
  the image at all: qemu runs it read-only with a temporary overlay (`snapshot=on`), so a test VM costs no
  gigabyte and can't change the image. `tests/desktop-run.sh` does need a copy (it puts files in it) and checks the
  disk first.
- **`x86native/clean.sh [--do] [tests] [image] [qemu] [openttd] [toolchain] [all]`** says what each kind is and how
  big, and removes it with `--do` (`make clean-x86 WHAT=all` is the same). `all` doesn't include the image (`image-all`).
  The big ones: the compiler's build trees (about 5 GB in `riscos-crossdev/toolchain/work-x86_64`, only needed to
  rebuild GCC), qemu's (0.5 GB), OpenTTD's and SDL's (0.6 GB).

## Patches

Every patch starts with a description. The series are applied in name order by the build scripts,
and each series has a generator, so that a change is made in one place and the patches regenerated.

| Patch | For | What it does |
|---|---|---|
| `qemu/qemu-8.2.2-riscos-x86-native.patch` | qemu 8.2.2 | the whole native-x86 feature: `linux-user/arm/cpu_loop.c` (gate, SWIs, faults, memory probing) and `linux-user/signal.c` (the fault hook). The hook only takes SEGV, BUS, FPE, ILL and TRAP, never qemu's own signals, and leaves qemu a write to a page it protects because it holds translated ARM code (`handle_sigsegv_accerr_write`), and the reverse gate: the `NativeSupport_X86Call` SWI (&5AF45), nested native calls on the stack below the parked program, and a 5 ms tick that gives RISC OS a turn while native code runs. **The reverse gate and the tick work (verified 20 Dec, both ABIs).** qemu's own `host_signal_handler` rewrites the mask it returns to as all-blocked until the CPU loop unblocks it, which native code never reaches: `rx86_keep_tick` (called from there) keeps the tick out of that mask |
| `toolchain/x86_64/patches/binutils-01-target.patch` | binutils 2.45.1 | `x86_64-*-riscos` in bfd, gas, ld; x32 the default |
| `.../gcc-01-target.patch` | GCC 16.2.0 | the target: `riscos.h` (macros, `_GNU_SOURCE` for C++, start files, PIE, no interpreter), x32 default, `-m64` multilib |
| `.../gcc-02-libgcc.patch` | GCC | `crtbeginS.o` and `crtendS.o` for exception frames |
| `.../gcc-03-libstdcxx.patch` | GCC | libstdc++ configured like GNU/Linux |
| `toolchain/x86_64/unixlib/patches/unixlib-01-types.patch` | UnixLib | word size, `intptr_t`, `jmp_buf`, floating point definitions |
| `.../unixlib-02-swi-gate.patch` | UnixLib | SWIs through the gate: `os-x86.h`, `x86gate.h`, sockets, iconv, time, environment variables |
| `.../unixlib-03-startup.patch` | UnixLib | `_start`, the heap dynamic area, the static process structure, what was ARM assembler, stubs |
| `.../unixlib-04-signals.patch` | UnixLib | signals and faults |
| `.../unixlib-05-threads.patch` | UnixLib | cooperative threads: `x86/threads.c` (register save and restore, yield, thread start, the scheduler on its own stack), the saved-context layout, sleep that yields | (UnixLib 5.0.3.14, riscos-crossdev 1.16: its ARM-only `UnixLib$CtxCheck` code is kept compiling with dummy context fields and forced off)
| `.../unixlib-06-reverse-gate.patch` | UnixLib | `__x86_thunk` (`unixlib/x86.h`): ARM thunks that call functions of the program (callbacks, timers, handlers) through qemu's `NativeSupport_X86Call`. **Verified 20 Dec (`callback` test, both ABIs)** |
| `.../unixlib-07-sound.patch` | UnixLib | `/dev/dsp` over SharedSound: `x86/ssound.c`, an ARM handler (`ss-handler.s`, assembled into `ss-handler.h` by `ss-handler.sh`) that reads a ring buffer, `sound/dsp.c` compiled for x86, DigitalRenderer stubbed |
| `.../unixlib-09-process-memory.patch` | UnixLib | in Linux-process mode `mmap` fails (RISC OS-made memory isn't in the child); the heap is the shared region (in `x86/start.c`, unixlib-03) |
| `.../unixlib-08-libc-fixes.patch` | UnixLib | `wchar.h` in C++, a clearer redirection error (for upstream) |
| `ports/openttd/x86/patches/x86-01-pointers.patch` | OpenTTD 16.0 | a pointer cast to `int` in the Wimp icon block |

Regenerating: GCC and binutils `toolchain/x86_64/patches/mkpatches.py` (new files are in
`toolchain/x86_64/src/`); UnixLib edit `toolchain/work-x86_64/unixlib/src` and run
`unixlib/mkpatch.py` (it refuses a changed file that belongs to no patch). Upstream OpenTTD patches
that this port leaves out, with reasons: `ports/openttd/x86/patches/skipped-upstream`.

## Tests

| Test | Run | Checks |
|---|---|---|
| UnixLib in the VM | `unixlib/tests/run.sh [-m64\|-mx32] [hello stdlib signals fault cxx dir redirect threads cxxthreads sound callback]` | printf, malloc, qsort, libm, file I/O, signals and faults (null, wild, divide by zero, with recovery), C++ with exceptions, directories |
| Any command in the VM | `x86native/tests/run-vm.sh 'COMMAND' [FILES...]` | headless qemu with the image, files copied to `IXFS:$.job`; needs `make image-x86_64` |
| **Everything** | `QEMU=<qemu> x86native/tests/regress.sh [quick]` | every UnixLib test on both ABIs, in qemu's process and as Linux processes, each checked for what it must print, and the modules on both ABIs (48 checks; about 15 minutes) |
| Stress, leaks | `QEMU=<qemu> x86native/tests/stress.sh` | 40 runs in each mode (no leaked slot, pipe or process), 40 module load/kill cycles, a module called from a Linux process, 3M SWIs then 1.5G of computing with the tick on |
| Proxy | `QEMU=<qemu> X86RUN=<loader> tests/proxy.sh` | in the desktop (`tests/desktop-run.sh`), an observer Wimp task counts null events while a hog task computes for 4 s: starved when the hog runs in qemu's process, not when it is a Linux process (about 4 minutes) |
| Redraw | `QEMU=<qemu> tests/redraw.sh` | a Wimp task run as a Linux process computes inside its redraw loop; every `Wimp_GetRectangle` must succeed |
| x86-64 modules | `QEMU=<qemu> x86native/tests/modules.sh [-m64\|-mx32]` (the module's ABI) | RMLoad, the module's commands, SWIs from a native program (a module making SWIs inside a SWI: nesting), a service call, faults in module code (12 in a row, then it still works), RMKill, reload |
| Linux process | `LINUXPROC=<heap MB, or 1> QEMU=<qemu> unixlib/tests/run.sh process` (any test: the variable runs it that way) | the program is a separate Linux process (`raw getpid`/`getppid` differ from qemu's), RISC OS reads its stack, heap and data buffers and writes into its heap. All tests pass this way, `callback` included; `threads`, `cxxthreads` and `sound` need `LINUXPROC=384` (heap) |
| Reverse gate | `QEMU=<qemu> unixlib/tests/run.sh callback` | OS_AddCallBack into the program (with a SWI inside), and OS_CallEvery calling it while it computes. Needs a qemu with `X86Call`: `QEMU=` copies it to the job disk, which an image made after 20 Dec 2026 runs in place of its own. Routines for `OS_CallEvery`: R0 = interval, R1 = routine, R2 = R12 |
| Toolchain isolation | `toolchain/x86_64/check-isolation.sh` | sysroot, include and library search paths, target macros, an x32 object |
| SDL audio | `ports/openttd/x86/tests/sdlaudio.c` (build as in its header, run with the sound modules loaded, see `unixlib/tests/sound.cmd`) | SDL's OSS driver over `/dev/dsp`, its audio thread, the callback rate |
| OpenTTD, headless | `ports/openttd/x86/stage-run.sh`, then `run-vm.sh` with `openttd -v null:ticks=N -g` | map generation, a game year, a save |

## Linux-process mode (milestone 1, 20 Dec 2026)

In the shared folder: `LinuxOn,feb` (optional heap MB) and `LinuxOff,feb` set and unset `X86Run$Linux` (from `scripts/`).

`Set X86Run$Linux 1` (or a heap size in MB: default 128, up to 1024) makes `x86run` start the
program with `NativeSupport_X86Spawn` (&5AF46) instead of `X86Enter`: qemu makes the program's area
(code, stack and heap, contiguous) a `memfd` mapped shared over the dynamic area (same addresses),
then forks (the raw `fork` system call: qemu's own fork handlers refuse inside the CPU loop). The
child runs the program on its own stack; the gate's stub is the same, but `rx86_gate_swi` writes the
request to a pipe and waits for the reply. The parent (`rx86_run` waiting on the pipe) runs the SWI as
before. The program and UnixLib are unchanged apart from the heap: the gate names a fixed region
(`reserved[2]`, `[3]`) and UnixLib uses it as the application-space heap, with `malloc` never using
`mmap`. The process is named for the application (the innermost `!Name` directory in the program's path other than `!Boot` and `!System`, else the file, without the `!`: a guess): the loader gives qemu the program's path (r8 of X86Spawn) and the child sets its name (`ps`, `top`: e.g. `OpenTTD`) and its command line (`OpenTTD (RISC OS x86-64 task: <path>)`).

**The proxy (so the desktop goes on while the process computes).** `X86Spawn` returns at once, and `x86run` becomes the process's
proxy: a small ARM loop (`x86_proxy_loop`) that calls `NativeSupport_X86Wait` (&5AF49). If the process has asked for a SWI, qemu
runs it through the stub as before. If it is computing and is a Wimp task (qemu sees its `Wimp_Initialise`), `X86Wait` returns the
pollword's address and the loop calls `Wimp_Poll` for the pollword alone (events 0-19 masked), which gives every other task the
machine. A watcher thread in qemu (`rx86_watch`) sets the pollword when the process's pipe has something (a request, or its end);
the proxy polls with `Wimp_PollIdle`, so it looks again within a centisecond even when the Wimp does not scan the pollword (with no other
task busy the Wimp sleeps in the machine's idle state and never does: found when OpenTTD, which had no other task to keep the Wimp awake,
waited for ever on its first request). `X86Wait` also waits 2 ms for a request before it yields, if the program's last request came soon
enough (`spinning`): a program that makes SWIs one after another, as OpenTTD does at start-up (thousands), would otherwise pay a timer
tick for each. A process that isn't a Wimp task still blocks the CPU thread in
`X86Wait`, as a command-line program has always held the machine. Test: `tests/proxy.sh` (an observer task counts its null events in
quarter seconds while a hog computes 4 s without polling: starved for 4 s when the hog is in qemu's process, never when it is a
Linux process). **Limits:** Wimp events for the process's windows (clicks, redraws, messages) wait while it computes, because the proxy
masks them (the process sees them at its next `Wimp_Poll`): not tested with real clicks. **Not in a redraw loop:** the Wimp allows no `Wimp_Poll` between
`Wimp_RedrawWindow` (or `Wimp_UpdateWindow`) and the last `Wimp_GetRectangle`, so qemu notes that a redraw is open and `X86Wait` waits for
the process there instead of yielding (the desktop waits with it). Without this `Wimp_GetRectangle` failed and NetSurf, which doesn't check,
redrew for ever under the hourglass. Test: `tests/redraw.sh`. **The reverse gate works for a process** (`X86Call` sends the process a call, which it runs
inside its SWI wait or, if it is computing, from a `SIGUSR1` handler on its own stack; a fault in it ends the call with the error block;
a command-line process's `X86Wait` returns every 10 ms so RISC OS's `OS_CallEvery` routines run meanwhile; verified 20 Dec, both ABIs,
`callback` test). No tick for a process (not needed: it is a real process), no Escape. Memory RISC OS makes for the program
(RMA, dynamic areas) isn't shared: `mmap` fails and the heap is the fixed region (`X86Run$Linux` = MB); a 1 GB heap can't be
made in the 2 GB test VM (a clear message from `x86run`); running out of the heap faults instead of failing `malloc`.

## Debugging

- **Tracing a native program's SWIs (no rebuild needed):** in the VM, attach gdb to the emulator with a breakpoint
  on `rx86_gate_swi` that prints `swi` and `regs[0..3]` and continues (start the script with `handle all nostop
  noprint pass`, or gdb stops on qemu's own signals and detaches). That is how the Wimp-task hang below was found:
  the trace showed `Filter_RegisterPreFilter/PostFilter` (SWIs `0x42640`/`0x42641`) just before a `Wimp_Poll`
  that never returned. UnixLib's pthread ticker registers Wimp filters whose routines are ARM code (the Wimp
  calls them), and on x86-64 there is no ARM code: the start/stop/recheck entry points of `pthread/ticker.c` are
  now no-ops there (unixlib-05). Anything that hands RISC OS a routine address must go through `__x86_thunk`.

- **Looking at the Linux side of a running VM:** the image has sshd (openssh-server, `procps`,
  `psmisc`, `strace`, `gdb`, `iproute2`): root, password `riscos` (`ROOT_PW=` and `DEV_TOOLS=0` at image
  build). `make run-x86_64` forwards `127.0.0.1:2222` to it: `ssh -p 2222 root@127.0.0.1`.
  init starts it after the network (`sshd_up`, fe/init.c; log `/var/log/sshd.log`); host keys are made on
  first boot. For a hung program: `ps -eo pid,ppid,stat,wchan:20,cmd`, `top -H`, `cat
  /proc/<qemu pid>/stack`, `gdb -p <qemu pid>` then `thread apply all bt`, `strace -f -p <pid>`.

- `Set X86_FAULT_TRACE 1`: a native fault prints the code addresses on the stack, as offsets from
  the load address (look them up with `x86_64-unknown-riscos-addr2line` on the unstripped file).
- `SetEval <program>$HeapMax <MB>`: the size of the program's heap dynamic area (default 128).
- The program's name is that of its file: OpenTTD's `OpenTTD` folder and an `openttd` file clash,
  since RISC OS ignores case.

## Known gaps

- **Threads:** cooperative only. A thread runs until it blocks (contended mutex, condition wait,
  join, sleep) or calls `pthread_yield`; nothing preempts it. A thread that computes without ever
  blocking starves the rest, and one that makes a long blocking SWI (`Wimp_Poll`) stops them all
  while it waits. UnixLib's thread ticker and its Wimp filters are off on x86-64 (the Wimp calls a
  filter as ARM code). Real threads would need the Linux-process mode (below) extended.
- **Linux-process mode (`X86Run$Linux`):** works for every test and for OpenTTD in a window; a Wimp task that is a Linux process no
  longer stops the desktop while it computes (the proxy, above). The reverse gate works for a process. Still missing: Escape; memory RISC OS makes isn't shared (`mmap` fails; the heap is the fixed region); Wimp events for
  its windows wait while it computes (not tested with real clicks); running out of the heap faults instead of failing `malloc`.
- **Modules:** `modules/README.md`. Calls come in the CPU thread one at a time; no IRQ-context calls, no GSTrans
  command flags, `*Configure`, or messages files; ELF relocations must be RELATIVE; `X86ModuleFree` while the
  module is inside a call is refused without telling the shim.
- **Timers and signals:** the reverse gate and the 5 ms tick exist, so `alarm`/`setitimer`/Escape could be
  built on them; they aren't. No `SA_ONSTACK`, or `ucontext` for `SA_SIGINFO`.
- **Sound:** `/dev/dsp` (so SDL's OSS driver, so OpenTTD's sound) plays through SharedSound, so
  the image's sound modules (LinuxAudio, SoundControl, SharedSound: `HardDisc4.TestBed`) have to
  be loaded, as the desktop boot does. Buffers are filled while RISC OS's code runs: at the program's
  SWIs, and now at the 5 ms tick. No recording (`O_RDONLY`), no volume mixer, nearest-frame
  resampling. The music (MIDI) driver isn't ported.
- **SWI flags:** done 21 Dec: the gate has a `flags` word (N, Z, C, V as in the CPSR) written after every SWI, in both modes; `_kernel_swi_c`, `_swix`'s flags pointer, `_kernel_osbyte` and OSLib's `psr` use it.
- **Return codes:** `Sys$ReturnCode` after an x86 program is always 137, whatever it returns.
- **Not supported:** `fork`, `exec`, `wait`, `gmon`, `mmap` backends, real `fenv`.
- **libstdc++:** the C++23 `std.compat` module fails to build (libstdc++ stubs it; harmless).
- **Wimp:** a task's `Wimp$ScrapDir` folder wasn't created on the test image; writing files in
  the `HardDisc4.Host` share failed once (not investigated).
- **Image:** `DEV_TOOLS=1` (the default) puts sshd with root login by password in the image: for bench
  images only (`DEV_TOOLS=0` for others).
