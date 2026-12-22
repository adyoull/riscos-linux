# x86-64 RISC OS modules

A RISC OS module (type &FFA, loaded with `RMLoad` or from a !Boot like any other) whose code is x86-64
and runs natively on the machine's CPU, in RISC OS on Linux on x86-64. Everything RISC OS sees is
ordinary: `*Modules`, `*Help`, `*RMKill`, SWIs with a chunk of their own, commands, service calls.

    make -C x86native/modules          # builds out/modules/X86Test,ffa, the example
    x86native/tests/modules.sh [-m64|-mx32]   # the test in the VM

## Writing one

You write C (freestanding: no C library, `rox_swi` for RISC OS calls: see `include/x86mod.h`) with the
handlers a CMunge module has (`Mod_Init`, `Mod_Final`, `Mod_Service`, `SWI_Call`, `Mod_Command`; all
optional), and a JSON description (title, SWI chunk
and names, commands, the service calls to pass on, the vectors to claim): `examples/x86test/` is a complete example. Compile with
`runtime/x86mod.c` using the flags in the Makefile (`-fPIE -pie -nostdlib -ffreestanding -Wl,-e,x86mod_entry`),
then `mkx86mod.py module.json module.elf -o Name,ffa`.

## How it works

* **The module is an ARM shim with the ELF embedded.** `mkx86mod.py` writes the module header, an ARM
  stub for each entry point (initialisation, finalisation, service calls, the SWI handler, each command) and
  the ELF's bytes, and assembles it (about 4 KB plus the ELF). Nothing in it needs the ARM toolchain at
  run time.
* **Initialisation:** the shim claims workspace (OS_Module), makes a dynamic area (the image, then 256K for
  the stack), and calls `NativeSupport_X86ModuleLoad` (&5AF47): qemu loads and relocates the ELF in the area and
  makes it a parked native context, with a gate for its own SWIs. The shim then calls the ELF with
  reason `X86MOD_INIT`, which becomes `Mod_Init`.
* **Every entry point** pushes r0-r12 and calls the ELF's `x86mod_entry` through `NativeSupport_X86Call`
  (the reverse gate), nested on the module's own stack. `runtime/x86mod.c` calls the handler, which may change
  the registers (SWI results, claiming a service call by clearing r1) and returns NULL or an error block.
* **The module's own SWIs** (to RISC OS) go through the gate as an x86-64 program's do, so a module may call
  any SWI, including ones that end in another module's entry points, or in this one's.
* **Faults:** a fault in the module's code (a bad address, a divide by zero) ends that call and returns an
  error (`Native code fault: ...`) to its caller; the module stays loaded.
* **Finalisation:** `Mod_Final`; an error refuses the kill. Then the context, the
  area and the workspace go.

* **Vectors:** list the numbers in `"vectors"` and write `Mod_Vector (vector, r, pw)`. The shim claims each with
  OS_Claim after `Mod_Init` succeeds, and releases it before `Mod_Final` (and claims it again if `Mod_Final` refuses).
  Return `X86MOD_VECTOR_CLAIM` (0), `X86MOD_VECTOR_PASSON` (1: the registers as you leave them go on, and the caller's
  flags are kept) or an error block (claim, V set, r0 = the error): the convention of UnixLib's `__x86_vector`.
  Tested on UserV in `tests/modules.sh`: claim, pass on, error, the handler calling its own vector, 500 calls in a
  row, release at RMKill.

## Limits

* Calls are made as RISC OS makes them: in the CPU thread, one at a time. Module code runs like an interrupt
  routine or a signal handler: no blocking, and no C library. It has 128K of stack for a call (the nesting depth
  is 4 calls, counting the module being called from its own SWIs).
* An error block you return must stay valid after the call (static, in the module's image).
* Only RELATIVE relocations are supported in the ELF (what a static PIE with no libraries has).
* A vector handler runs like the rest of the module: in the CPU thread, not from an IRQ routine, and it counts
  towards the nesting depth (4 calls).
* Not yet: module help/commands with GSTrans flags and `*Configure` options, messages files, the module being
  called from an interrupt (IRQ) context.
