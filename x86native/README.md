# x86-64 programs running natively in RISC OS on Linux

On an x86-64 machine RISC OS itself (an ARM ROM) runs under `qemu-arm-riscos`.
A program here is different: an ordinary RISC OS program, in RISC OS's own
memory, started like any other (double-click, `*Run`, Filer_Run), whose code
is x86-64 machine code that the host CPU runs directly, with no ARM
emulation. It makes RISC OS calls (SWIs) as any program does.

## How it is run

- Its file is an x86-64 ELF (`-pie`, no dynamic linker, no libc). With the
  executable bit set IXFS gives it the type `&FE6` (UnixEx), and the run
  type for `&FE6` is `x86run` (`Alias$@RunType_FE6`).
- `x86run` (an ordinary ARM program, `loader/x86run.c`) checks the ELF header
  (64-bit, little endian, `e_machine` x86-64, `ET_DYN`), loads the segments
  into a dynamic area of their own with a stack on top, applies the relative
  relocations and enters it with `NativeSupport_X86Enter` (&5AF42).
- qemu (`qemu/qemu-8.2.2-riscos-x86-native.patch`, `linux-user/arm/cpu_loop.c`)
  makes those pages executable on the host and runs the program on its own
  stack, in the dynamic area. A SWI is a call through the gate (`rox_swi`):
  qemu has the emulated RISC OS run it (stubs in the loader:
  `OS_CallASWI`, then `NativeSupport_X86Resume`, &5AF44), and the results go
  back to the native code. `OS_Exit` runs the loader's exit stub, which
  removes the area and exits.
- **x32 and 64-bit programs both run.** `x86run` reads an ELF32 file (x32: 64-bit code, 32-bit
  pointers, what the `x86_64-unknown-riscos` cross compiler builds by default) or an ELF64 one
  (ET_DYN, 64-bit, from a host gcc). The gate (ABI 2) and a small stub that jumps to qemu's host
  function are put by qemu in guest memory, at the bottom of the program's stack region, so the
  gate's address and its `swi` entry fit in 32 bits (an x32 program's pointers are).
  The `rox.h` gate struct is the same for both.
- The guest has to be at its own addresses (the image's kernel allows it;
  `x86run` says so if not): the program uses RISC OS addresses as its own
  pointers.

## Building

    make RCD_DIR=<riscos-crossdev>    out/x86run,ff8 (the loader), out/hello, out/wimp

A program: `include/rox.h` and `runtime/rox.c` (the entry point and gate), compiled
freestanding (`-ffreestanding -nostdlib -fPIE`) as in the Makefile, which uses the
`x86_64-unknown-riscos` cross compiler (riscos-crossdev, `toolchain/x86_64/build.sh`) when it
has been built, else the host's `gcc`. A change to the qemu patch needs the image's qemu
rebuilt (`STATIC=1 qemu/build.sh`, then `make image-x86_64`): the new qemu runs old and new programs.

## Trying it

    tests/run-vm.sh 'IXFS:$.job.hello' out/hello out/x86run,ff8     (a command, headless)
    tests/desktop-vm.sh shot.png out/wimp                           (a Wimp task, a screenshot)

## Benchmark

Two small Wimp applications, `!BenchARM` (ARM, emulated) and `!BenchX86` (x86-64, native):
a window with a Go button; Go runs four kernels (`bench/bench.h`) and then CoreMark
(EEMBC's, fetched by `bench/coremark/fetch.sh` when you build, not kept here; only its
`core_portme` files are ours), and the output appears in the window. The window resizes
and scrolls; the run doesn't multitask, so the window waits until it is done. The same
kernels and CoreMark run as ordinary Linux programs on this machine (`out/bench-linux`,
`out/cm-linux`), for the native figure.

    make RCD_DIR=<riscos-crossdev> bench
    make run-x86_64 HOST_SHARE=$PWD/x86native/out     # then double-click them in HardDisc4.Host

The loader `x86run` lives in the shared folder too, beside the applications:
`!BenchX86`'s `!Run` sets the run type for x86-64 programs to the loader next to it, so the
image needs nothing. `tests/gui-vm.sh arm|x86 PREFIX` runs one in a VM and saves screenshots
of the VM's screen (with `AUTORUN=1` the program presses Go itself, by the system variable
`Bench$AutoRun`: for a VM whose mouse isn't reachable).

## Long-term plan

This is what we want it to become (decided 19 Dec 2026): x86-64 programs
recognised by RISC OS the way ELF programs already are, with no run type of
our own.

- **ELF is `&E1F`.** RISC OS has no native ELF loader; ELF files (type `&E1F`)
  are run by the Shared Object Manager (!SharedLibs, `Alias$@RunType_E1F`,
  `SOMRun`), and static programs are converted at the last step with `elf2aif`.
  The `&FE6` alias used here (IXFS's type for any executable Linux file) is a
  stop-gap, and it also catches shell scripts.
- **One loader on `&E1F`, decided by the ELF header.** It reads `e_machine`:
  62 (x86-64) is run natively as here, an ARM ELF goes to SOManager as now.
  A program is built with an external toolchain or sysroot and started like
  any other RISC OS program.
- **A sysroot and a C library** for x86-64 RISC OS programs, so they aren't
  freestanding (the "Not done" list below).
- **Later:** the native work in ROOL's NativeSupport chunk (the SWI numbers),
  callbacks and a crash guard, and the loader as a module, not an application.

## Not done

- Handlers a program registers with RISC OS (error, escape, exit, vectors) would
  be called as ARM code at an x86-64 address: they need ARM stubs that call back.
- A crash in the native code takes the whole qemu process down: it needs a
  guard that turns it into an abort of that program.
- Memory: only dynamic areas of its own; no `Wimp_SlotSize` use.
- The SWI numbers (&5AF42, &5AF44) are provisional: NativeSupport's chunk is ROOL's.
- No C library for these programs (UnixLib is ARM).
- A program killed from outside (Task Manager) leaves its area behind.

## Faults in native code

A fault in the program (a bad pointer, a divide by zero) is caught by qemu's host signal handler
(`linux-user/signal.c`, hook `rx86_native_signal` in `arm/cpu_loop.c`), on the program's stack. For a
memory fault above the first page, RISC OS is asked (`OS_ValidateAddress`) whether it counts the
address as valid: if so the emulated side touches it (an ARM `LDRB` in the gate's page), so RISC
OS's own abort handling maps the page as it would for ARM code, and the instruction is retried
(this is what lets native code use the RMA and other memory RISC OS maps on first use). Otherwise
the program's handler is called, if it registered one in the gate (`reserved[0]`, `void (*)(int
sig, uintptr_t addr, uintptr_t pc)`; UnixLib's is `__x86_fault`, which raises a Unix signal), else
RISC OS is given an error (`OS_GenerateError`: "Native code fault: ..."), which stops the program.
