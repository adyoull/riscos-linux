# Changelog

What each RISC OS on Linux ROM build changed. The ROM reports itself as
"RISC OS 5.31-N (date)". Each change is one commit on `nightly-merge`
(the commit message has the detail); `NIGHTLY-MERGE.md` says where each
one is and what to watch when maintaining it. ROL installs the ROM as the
`riscos-rom` package.

## 5.31-64 (built 31 Dec 2026)

5.31-63 plus emulated page tables, phases 1 and 2, **off unless the file
/riscos/page-tables exists** (the owner: a switch first, on for everyone
once Aemulor and other readers are checked).

- **OS_ReadSysInfo 6 items 13 (L1PT) and 14 (L2PT)** give fake tables
  laid out as native short-descriptor ones (`c/LinuxC`, ptemu_*;
  `s/Middle`): 4096 coarse L1 entries, a 4MB L2PT of small-page entries.
  A page's "physical address" is its home address (application space's
  Wimp slot file, the screen area's file). Without the switch they give
  0, as before.
- **The TLB_Invalidate* and MMU_Changing* ARMops apply changes** a program
  made (`s/Linux` PT_All/PT_Entry/PT_Entries): each changed page in
  application space is mapped again from the file page its entry names,
  or made inaccessible (and a whole MB when its L1 entry is cleared).
  Access bits: phase 2, below. The tables follow
  application space (AMBControl, OS_DynamicArea 26, slot size) and the
  screen area; entries a program pointed elsewhere (ADFFS's second
  mapping of the screen) are put back after a task swap.
- **GraphicsV 9 (FramestoreAddress)** is answered by SocketKVM, as a Pi's
  GPU driver does: the screen area's base and all its room (`OS_DynamicArea
  2`: 64MB here), the first part being the screen. The kernel doesn't ask
  (DisplayFeatures has no separate framestore); ADFFS does.
- **OS_Memory 13 (map in IO)** works on RISC OS on Linux (`s/MemInfo`,
  `ptemu_mapio`): a "physical" address is a page's own address, so it
  comes back as given if it lies in application space or a dynamic area
  (either copy of a doubly mapped one); room past an area's size is made
  usable (its file lengthened, and kept so when the area changes size).
  Before, reason 13 was an unknown reason.
- **VSync** (`mixed/Linux/SocketKVM`): GraphicsV 1 every 2 cs (50 Hz) from
  an OS_CallEvery ticker, and DisplayFeatures no longer says there's none
  (NoVsyncIRQ): OS_Byte 19 waits for it, Event 4 comes, and programs that
  draw on VSync can.
- **An area's file isn't cut below room OS_Memory 13 gave out**: a shrink
  and grow again there gave rol-fb, reading the screen, a bus error, which
  ended RISC OS (status 135).
- Tested in the A72 VM: without the switch, T64 as on 5.31-63 (with VSync
  on). GraphicsV 9 and OS_Memory 13 give the screen (GVT test). With it:
  below, phase 2.
- **OS_Release (and other frees of the kernel's small blocks) from IRQ
  mode no longer change r14_irq** (`s/ChangeDyn`): Claim/FreeChocolateBlock
  turned IRQs off with `SEI IRQ32_mode`, which on RISC OS on Linux (where
  SEI is an MSR, not CPSID) switched into IRQ mode, and Free used lr as a
  scratch register there. Now `SEI ,lr,r4` (IRQs off, mode kept), as CPSID
  does on ARMv6 and later. Found through RTSupport, whose scheduler calls
  OS_Release in IRQ mode and relies on r14_irq afterwards.
- **RTSupport is in the ROM and works on RISC OS on Linux** (last in
  `Components/ROOL/Linux`, so that the places of the others, by which
  *Unplug settings are kept, don't change): the kernel there saves r14_svc and
  SPSR_svc below each IRQ frame, so RTSupport now finds the frame past
  them (`ISFExtra`, 8 when OS_PlatformFeatures says no physical pages,
  else 0), copies them with the frame, and restores them when a
  pre-empted routine resumes. Together with c34984f (no MRC CPU check, no
  sparse area there). In the VM with it in the ROM: its Test/test1 and a
  test where a routine pre-empts the foreground 150 times pass, no faults.
- **CDFS is in the ROM: CDFSDriver, CDFSSoftSCSI, CDFS and CDFSFiler**, as
  in a native Pi's, after RTSupport so that nobody's *Unplug settings move.
  CDFSSoftSCSI 0.06 (drives on SCSI) is RISC OS Open's, from their GitLab;
  the drives are SCSILinux 0.04's. One CD drive is configured unless the
  user says otherwise, so CDFSFiler (`CheckForDrive`, set for Linux only)
  puts its icon up at the desktop's start only if drive 0 is there.
  Tested: no drive, no icon; an emulated USB drive: the icon, files copied
  off the same, discs changed and ejected.
  An existing build tree needs RISC_OSLib's `s.swioptions`, `o.swis*` and
  `derived.swis*` deleted once, so that `swis.h` gets the CD_ SWIs.
- **Disc errors reach SCSIFS** (SCSISwitch, `do_foreground_cmd`): with a
  driver that only works in the foreground (SCSILinux), an error the disc
  itself reported (a bad sector, write protected, past the end) was worked
  out and then lost: the command returned as done with nothing moved, and
  SCSIFS did it again for ever. It is returned now, as it is for drivers
  that work in the background (a native Pi's). Tested with a FileCore disc:
  reading past the end (before: never came back) and writing to a protected
  disc give their errors; copying, CheckMap and Dismount as before.
- **The screen's "physical" address is the screen area's base** on RISC OS
  on Linux (`s/vdu/vdudriver`, TrueVideoPhysAddr), as OS_Memory 13 and
  GraphicsV 9 already have it, so the GraphicsV 6 addresses the kernel gives
  and those a program builds from GraphicsV 9 are in one space. Before, the
  kernel's were 0-based: ADFFS's blitter showing its screen banks (GraphicsV
  6 with &38800000 + n x bank size) made rol-fb look &38800000 past the
  screen and stop drawing. Now (VM, logged) rol-fb gets start &38800000
  and ADFFS's banks &38800000/&38850500/&388A0A00 in turn at 50 Hz.
- **GraphicsV 9 gives a framestore apart from the screen memory**
  (`mixed/Linux/SocketKVM`): the upper half of the screen area's room
  (base + 32MB here), as a Pi's GPU framestore is apart from the screen
  area. With the area's base, ADFFS's blitter drew its banks over the
  game's own screen (the area's pages, which ADFFS maps at the old screen
  address), all black. Now the blit shows (VM): what Lemmings has in its
  screen memory reaches the display.
- **The screen area's first copy gives its pages' second-copy addresses as
  their "physical" ones** (`c/LinuxC`, pt_da_entries), as natively both
  copies hold one physical page. The first copy moves when the area
  changes size, so entries copied from it would have named other pages
  after a resize.
- **Page tables, phase 2: access bits are enforced in application space**
  (`c/LinuxC`, pt_prot): a page's AP and XN bits become its Linux
  protection, so ADFFS's ARM3 JIT gets the aborts it asks for (code run
  for the first time, code that changes itself). RISC OS runs in Linux's
  user mode, so an access only privileged code may make faults too;
  NativeSupport 0.61 does it instead. Needs NativeSupport 0.61. Still
  behind /riscos/page-tables.
- **A page's entry is kept while the page stays mapped** (pt_app_entries):
  a slot growing, or another task's slot being freed, no longer resets
  what a program set. Only a task swap (AMBControl's remaps) and pages new
  to the slot start afresh, as natively.
- **GraphicsV 6 sends the screen's own base as the start** for addresses
  in the GraphicsV 9 framestore (`SocketKVM`): ADFFS gives its
  framestore's base as the start, so its first bank was shown as offset 0,
  the game's raw screen memory ("noise").
  Only for addresses in that framestore: a screen bank past the area's base
  (screen memory grown without a mode change, then OS_Byte 113) is the
  kernel's and shows as before (found in review; tested with a second bank
  in the VM: wrong bank shown before, right now).
- **An interrupt in one of NativeSupport's low MRS stubs is seen at the
  MRS** (`HAL c/Main`, irq_signal_handler): the pc goes back to it and it's
  done again afterwards. ADFFS's IRQ handler looks at whether its generated
  code was interrupted.
- **RTSupport leaves the foreground alone while it has data on the IRQ
  stack** (`s/scheduler`, MyUnthreadV): SoundDMA's fill for a synchronous
  device (LinuxAudio calls it from a callback) has its data there with IRQs
  on, in IRQ mode and, to oversample, in SVC mode. RTSupport flattened the
  stack under it; a first check, of the mode, left about one start of ADFFS
  in 30 stopping with an abort at SoundDMA +&237C. With a delay put in that
  code for a test, the old check failed 3 starts of 3 and this one none.
- In the A72 VM with the switch on, RTSupport in the ROM and stock ADFFS
  2.88: Lemmings' level 1 plays, with sound, at about a third of full speed
  there; Manchester United Europe gets to its language flags, slowly, and
  can stop at its title. Not yet on a Pi. With the
  switch off: the desktop, RTSupport's tests, T64 and timings as before.
- Known gaps: Linux calls given a protected page return EFAULT; VFP,
  LDREX, Thumb and LDM/STM ^ accesses to one still abort; IFAR and IFSR
  aren't set.
- Published with riscos-support 1.0.0115-1 on 1 January 2027 (the ROM says 31 Dec 2026).
  ROM sha256 289c5e31832489d286fc2d8331dfc91a83b267ceb0a20b7f434115ad64e5f678.

## 5.31-63 (built 31 Dec 2026)

5.31-62 plus the changes below, from David Sharp's tests of ADFFS (Jon
Abbott's) on RISC OS on Linux and the peer check of his report (the
owner's rule: ROL behaves as native RISC OS does, so ADFFS needs no
changes), and the owner's report of odd start-up and shutdown screens.

- **The kernel's own SWIs reach a claimed SWI vector** (`s/Kernel`, KSVC):
  natively KSWI is a real SWI, so a module on the SWI processor vector
  sees *GO's, *RMLoad's and running a file's OS_FSControl and OS_Module
  (ADFFS catches them there); here they went straight to the kernel. Now,
  if the vector holds anything but the kernel's own handler or the
  claimant that said it needn't see them, the SWI after the BL is made for
  real. The test changes no flags.
- **OS_ClaimProcessorVector bit 9** (`s/ExtraSWIs`, ZeroPage
  `SWIVec_Quiet`): claiming the SWI vector with it says the claimant
  needn't see the kernel's own SWIs (NativeSupport 0.60), so nothing slows
  down until another module claims the vector.
- **OS_MMUControl 2's MMU_Changing* routines are a DSB** (`s/Linux`): they
  were do_IMB_Full, which had NativeSupport rescan the whole RMA after
  every page ADFFS's JIT maps. There are no RISC OS page tables to have
  changed; code is synchronised through IMB_Range and IMB_List.
- **SocketKVM's answer to a mode selector** (`mixed/Linux/SocketKVM`):
  format 0 selectors only, their NColour and ModeFlags passed on in the
  VIDC list's control list (`ControlList_*`), and 60 Hz for "any frame
  rate" (-1 gave a negative pixel rate).
- Tested in the native A72 VM with NativeSupport 0.60 (T64): modes and odd
  sizes as 5.31-62, OS_PlatformFeatures 34, OS_MMUControl (indices 10-17
  give the DSB), a claimed SWI vector counts *RMLoad's OS_Module (1),
  the desktop and Edit/Draw/Paint. ADFFS 2.88: a floppy image's
  double-click opens it. ROM sha256 2acea4b8888f35682ef2847be0da1009c0b82f5ad129b7419b894ed9d0aac8aa.

## 5.31-62 (built 30 Dec 2026)

5.31-61 plus two from Jon Abbott (ADFFS, trying RoWin; RISC OS on Linux
had the same gaps):

- **OS_PlatformFeatures 34 gives the CPU's features** (`Kernel/s/CPUFeatures`,
  `Kernel/s/Linux` ARM_Analyse, HAL `c/Main` read_cpuid, `HALSyms`). Every
  flag was 0 with every flag marked known: natively `s.HAL` calls
  ReadCPUFeatures only with PagedMemory, and RISC OS on Linux can't read
  the ID registers with MRC anyway. ARM_Analyse now calls it, and on Linux
  it takes the ID registers from the HAL (`__HAL_cpuid`): the MIDR from
  Linux's sysfs (a Cortex-A72's if there's none), ID_ISAR0-5 and ID_PFR0/1
  as every ARMv8-A processor has them in AArch32 state, with ISAR5's
  crypto and CRC32 from Linux's HWCAP2, and no Security or Virtualization
  extensions (RISC OS is in Linux's user mode: no HVC, SMC or banked
  MRS/MSR). CTR and MPIDR as ARMv7+'s with multiprocessing extensions.
  In the A72 VM: flags F3BF59FF FBDE7FFF 1; clear: ERET_MSR_MRS_banked,
  HVC, LDM_STM_continuable/restartable, the ARMv4-6 restrictions, SWP,
  TEQP, Rotated_loads.
- **OS_MMUControl** (`Kernel/s/Linux`; it was NoSuchSWI): reason 2 gives
  the ARMop routines (the MMU_Changing* ones, UND_Op here so the kernel
  can't call them by mistake, give the full IMB instead), reason 1
  flushes through the ARMops, reason 0 changes only a soft copy (a typical
  ARMv7 control register value, &00C5187D: Linux owns the MMU and keeps
  the caches on). In the VM: indices 0-21 give routines, 22 "Bad reason
  code"; reason 0 reads &C5187D; reason 1 flushes.
- Also checked with this ROM (RISCOSonLinux issue 6, David Sharp): sizes
  not in the monitor file (X1000 Y900, X996 Y908, X1512 Y945) and frame
  rates other than 60 Hz (F72, F70, F75, and a selector of 72 Hz in
  application space) are all made: 5.31-61's SocketKVM fix covers them.

ROM sha256 f68745fffd98a200...

## 5.31-61 (built 30 Dec 2026)

5.31-60 plus the change below, from radrestoration's report (GitHub
adyoull/riscos-linux issue 8: a QEMU window resized to a size not in the
monitor file started RISC OS in 640x480 with "This screen mode is
unsuitable for displaying the desktop").

- **SocketKVM claims any size again** (`mixed/Linux/SocketKVM/c/main`,
  Service_ModeExtension). It told a mode number (0-255) from a mode
  selector's address with `r->r[2] <= 255`, but `_kernel_swi_regs` holds
  ints: a selector above &80000000, as `*WimpMode` makes on the SVC stack
  (at &FA2xxxxx since 5.31-45), is negative, so it was taken for a mode
  number and never claimed. Now compared unsigned. Tested in the native
  A72 VM: `*WimpMode X1000 Y700 C256` on 5.31-60 gave the error and kept
  1280x800; on 5.31-61 the mode is 1000x700 in 256 colours, and
  `*WimpMode X1280 Y800 C16M` goes back. ROM sha256 1f5bd4b3fd4d320b...

## 5.31-60 (built 29 Dec 2026)

5.31-59 plus the change below, from David Sharp's report (GitHub
adyoull/RISCOSonLinux issue 7: FFmpeg encodes one after another in a
task window ended, after 5 to 25, with "abort on data transfer" in
OS_Heap).

- **TaskWindow no longer overwrites the word before a program's
  callback buffer** (`Desktop/TaskWindow/s/Taskman`, the chaining code
  before "enter callback routine in SVC mode"). When TaskWindow passes a
  callback on to the program's own handler it copies its saved
  registers (`CallBackRegs`: r0-r15, and the CPSR on a 32-bit OS, in
  words 0-16) to the program's buffer. Both pointers were set to word 12
  where word 13 was meant, so `LDMDB {r0-r12}` (13 words, ending below
  word 12) read and wrote words -1 to 11 and `LDMIA {r1-r4}` words 12-15:
  r0-r15 landed in the right words, but the word before the buffer was
  overwritten with the word before `CallBackRegs` (a return address
  TaskWindow keeps there: &20A979E4 in the test build below, &20A97998 in David's
  log), and the CPSR word wasn't written. UnixLib's pthread buffer is at
  the start of a module area block, where that word is the block's
  size, so freeing the block damaged the heap and a later claim
  aborted. Both pointers are now at word 13 (`ADRL`, as
  `CallBackRegs + 13 * 4` is out of `ADR`'s range): r13, r14, pc and the
  CPSR go to words 13-16 (13-15 on a 26-bit OS, where the pc holds the
  PSR) and r0-r12 to words 0-12.
- **The USR r13 and r14 at the program's handler are the interrupted
  program's**, loaded from `CallBackRegs` words 13 and 14. The old code
  loaded them (`LDMIA r1, {r13, r14}^`, `__PVirt_LoadUsr` on Linux) from
  the program's buffer before anything had been copied into it, so with
  the offset alone corrected it would still have read what the buffer
  held from an earlier callback. The kernel enters a callback handler
  with the program's own banked r13/r14, and RISC OS Open's TaskWindow
  0.85 (commit 6ab98bd) stores the current USR registers into the
  buffer (`STMIA r14, {r0-r14}^`) on the same assumption. Here they
  have to be set: on this path TaskWindow has itself been in USR mode
  (`ADR r13, MyVecStack...`, BL), so the banked ones are TaskWindow's.
  They are now the same values as written to buffer words 13 and 14.
- **A callback that is pending as TaskWindow checks for one is no
  longer lost** (`checkcallback`). It installed its own handler
  (`callbackchecker`, which sets `callbackflag`) with
  OS_ChangeEnvironment and then cleared the flag. checkcallback runs in
  USR mode, so a callback already pending is taken as that SWI returns
  to USR mode, sets the flag, and was then cleared: the program never
  got its callback. The flag is now cleared before the
  OS_ChangeEnvironment. This differs from RISC OS Open's TaskWindow,
  which has the same order as before. It also makes TaskWindow use the
  chaining code above more often, which is why that code's fault was
  rare before.

Tested under QEMU (Cortex-A72), with a watcher program in a task window
(BASIC assembler, CBWatch): its callback buffer sits between two guard
words; for 15 s a ticker asks for a callback every 2 cs while a loop
holds known registers, and its escape handler, with the escape condition
left set, asks for one at each task switch (TaskWindow re-raises the
escape after each Wimp_Poll, as for a C program's SIGINT handler, so the
callback is pending at `checkcallback`). The handler checks every word
delivered (r0-r15, the CPSR) and the USR r13/r14 it's entered with, then
overwrites the buffer so a word not written next time shows.
- 5.31-60: 902 callbacks, every one right, CPSR word always written,
  guard words never changed.
- A test build with only the flag order changed (the copy as in 5.31-59):
  902 callbacks, 150 of them through the chaining code, each overwriting
  the guard before the buffer (with &20A979E4), leaving the CPSR word
  unwritten and entering the handler with stale USR r13/r14.
- 5.31-59: 747 callbacks: the 150 or so the escape handler asked for
  were lost, so the chaining code didn't run and the guard didn't change
  (as David found, the fault needed a callback in the few instructions
  after the OS_ChangeEnvironment).

A UnixLib program with four threads (malloc/free and a mutex) run 50
times one after another in a task window: all 50 completed. BASIC
programs, Escape in a BASIC loop and in a UnixLib program in a task
window, `*Help`, Edit's task window, Edit, Paint and Draw as on 5.31-59.
TaskWindow still reports 0.85.

## 5.31-59 (built 28 Dec 2026)

5.31-58 plus the change below, found trying ADFFS 2.88.

- **OS_PlatformFeatures 33 (read cache information) answers on Linux**
  (`Kernel/s/Linux` Cache_Examine_Linux, `mixed/Linux/HAL/c/Main`
  read_cacheinfo). The call goes through the kernel's Cache_Examine
  ARMop, which Linux's ARM_Analyse never filled: it jumped to address 0,
  "Internal error: abort on instruction fetch at &00000000" (ADFFS's
  start-up asks). RISC OS's kernel reads the cache ID registers (CLIDR,
  CCSIDR), which a Linux program can't, and CTR can't be read in user
  mode on a 32-bit ARM kernel; the figures come from Linux's
  `/sys/devices/system/cpu/cpu0/cache/index*` (level, type, size,
  coherency_line_size) instead. RISC OS runs in its own root without
  /sys, so riscos-support 1.0.0111-1's init reads them and passes them
  as `ROL_CACHEINFO` (`1D:32768:64,1I:49152:64,2U:1048576:64`: level,
  type, size, line length), as it passes `ROL_RAMSIZE_MB`; the HAL takes
  that, else reads /sys itself (RISC OS started by hand), else gives
  level 0 as split 32K caches with 64-byte lines (an older init). The
  ARMop answers as natively: r0 = type (1 instruction, 2 data, 3 split,
  4 unified), r1/r2 = data line length and size, r3/r4 = instruction
  line length and size, all 0 past the last level (up to 7 levels: the
  Pi 5's and Snapdragon's level 3 is there). The kernel's level 1 sizes
  in zero page (DCache_LineLen, DCache_Size, ICache_LineLen, ICache_Size,
  DCache_RangeThreshold) are filled from the same.
- **No ARMop slot is left 0** (`Kernel/s/Linux` ARM_Analyse). Also 0
  were Cache_CleanInvalidateRange, Cache_CleanRange,
  Cache_InvalidateRange, ICache_InvalidateAll, ICache_InvalidateRange,
  DSB_ReadWrite, DSB_Read, DMB_ReadWrite, DMB_Write, DMB_Read and
  IMB_List. OS_MMUControl (which hands ARMops out natively) is
  "No such SWI" here, so only the kernel's own calls reach them, but
  now: barriers are real DSB SY / DMB SY; operations that also do the
  instruction cache (CleanInvalidate*, Invalidate*All, ICache_*,
  IMB_List) go to Linux's cacheflush; data-cache-only ones and TLB ones
  stay no-ops (Linux keeps data caches coherent and does its own page
  table maintenance); the MMU_* ones stay an undefined instruction, to
  catch a caller.
- **The IMB_Range ARMop synchronises the range it's given** (`do_IMB_Range`).
  It passed start and end to do_IMB one register early (do_IMB's first
  argument is the SWI's flags), so it synchronised from the end address
  to whatever was in a3. OS_SynchroniseCodeAreas wasn't affected (it
  calls do_IMB itself); the kernel's FIQ claim was.
- **Cache_RangeThreshold returns a threshold** (the level 1 data cache
  size). It was the no-op, which returned a1 as it came in.

Tested under QEMU (Cortex-A72, 3GB): with riscos-support 1.0.0111-1's
init, OS_PlatformFeatures 33 gives level 0 split (64-byte lines, 32K
data, 48K instruction), level 1 unified 1MB, then 0s, when init passes
those (QEMU's virt machine gives Linux no cache sizes, so this was with
a test build of init passing the A72's; the released init then logs
"Linux doesn't give their sizes" and the fallback is given); reasons 0,
32, 34 and 35 as before, 1 and 36 "Unknown OS_PlatformFeatures reason";
generated code runs and OS_SynchroniseCodeAreas works; ADFFS 2.88
loads unchanged, `*ADFMount`, a Filer window of the image, files copied
in and out; Edit, Paint, Draw, BASIC and UnixLib programs (static and
dynamic ELF, AIF) as on 5.31-58. `*ADFOpen` (double-clicking an image)
stops the desktop on the test machine with 5.31-58 too (an endless data
abort in module code); not looked into further here.

Looked at, not changed: `SYS "OS_EnterOS"` typed at BASIC in a task
window stops the whole desktop, as it does on RISC OS natively. BASIC
then runs in SVC mode, where a SWI overwrites R14: its character output
(`CHOUTS1`: `SWI OS_WriteC` / `MOV PC,R14`) loops on itself for ever,
and in SVC mode no callbacks are taken, so the task window (which
pre-empts with callbacks on return to user mode) and the Wimp never run
again.

## 5.31-58 (built 27 Dec 2026)

5.31-51 to 5.31-57 were test builds of per-task dynamic area paging
(the `da-paging-test` branch), not packaged; none of that is here.
This build is 5.31-50 plus the two changes below, found getting Aemulor
2.55 (the 26-bit emulator) to run.

- **OS_DynamicArea 26 with r1 = 0 reads the application space limit
  and leaves it alone** (`Kernel/c/LinuxC` do_DynArea_AplSpaceLimit).
  It stored the 0 it was given as the new limit, so the next task
  switch's mmap of the slot (size limit - &8000) failed with ENOMEM and
  the old task's slot stayed mapped: SIGBUS in a loop, a grey hung
  desktop (Aemulor's start-up reads the limit). As natively
  (`s.ChangeDyn` DynArea_AplSpaceLimit): r1 = 0 or the current value
  returns at once; a new limit above the hard limit (AplWorkMaxSize,
  512MB) is "Parameters not recognised" (before, the mmap decided); one
  below AplWorkSize (what application space holds now) is "Overlapping
  areas" (before, only other tasks' slots were checked); r1 out is the
  old limit.
- **OS_Memory 24 (and OS_ValidateAddress through it) checks every range
  in address order** (`Kernel/s/MemInfo` CheckMemoryAccess, Linux
  branch). Dynamic areas were added after all the fixed ranges, so an
  area below the kernel's workspace (&20100000: Aemulor's heap, RMA and
  stacks at 28-48MB, made at chosen addresses after lowering the limit)
  came out as a gap: invalid, and OS_Heap 0 there failed "Can't
  initialise heap". Now: application space, areas below HALWorkspace,
  HALWorkspace, zero page, Kbuffs, the cursor chunk, the ROM, areas up
  to the processor stacks, the stacks, areas above. The area walk stops
  at r7 on Linux as it stops at IOAllocLimit natively (the macro's
  `PagedMemory` conditions take `:LOR: Linux`; nothing changes for
  other machines). Zero page was also out of order (after the cursor
  chunk, though below Kbuffs), so a range in it came out invalid; it is
  now valid (privileged read/write, user read: &DD), and the stacks are
  checked for a range starting below them too.
- **Tested** (QEMU Cortex-A72, test program Test.T58, with NativeSupport
  0.53, which doesn't answer these itself, and 0.55): the limit read
  twice is &20000000 both times and equals OS_ReadDynamicArea -1's
  maximum + &8000, and the desktop carries on (Edit, Paint, Draw
  started); &A7000 (below an &A8000 slot) refused "Overlapping areas";
  &20001000 refused "Parameters not recognised"; lowering to &1C00000
  and back works; lowering to &1C00000 with a 40MB slot refused; an
  area made at &1E00000 is &00FF (all read/write) to OS_Memory 24 and
  valid to OS_ValidateAddress, and OS_Heap 0 and 2 work in it; app
  space &FF, zero page &DD (valid), Kbuffs and HAL workspace &DD, ROM
  &55, an RMA block &FF, the SVC stack &44CC, unmapped addresses
  invalid. 40MB and 60MB Wimp slots filled in a task window. Aemulor
  2.55 with TechWriter 7.11 (NativeSupport 0.55, MemMapEntries 0.06)
  starts and types. LanManFS 3: connect, list, 2.5MB copied both ways
  byte-identical. riscos-linux's tests (qemu-arm-riscos) the same with
  this ROM as with 5.31-47 (59 passed; `system` fails with both). The
  ROM's modules the same as 5.31-50's.

## 5.31-50 (built 23 Dec 2026)

- **Freed mmap blocks and thread stacks give their address space back**
  (Multicore's handoff of 23 Dec: each freed thread stack left an empty
  100MB area behind, until threads could no longer start, with or without
  MWC). ARMEABISupport makes a PMP dynamic area for each mmap and removes
  it when its last block is unmapped. The native kernel removes a PMP by
  unmapping and releasing its pages (OS_DynamicArea 22 and 21), which
  doesn't call the area's handler; that code is under `DA_Batman`, off on
  Linux, so here the removal first resized the area with
  OS_ChangeDynamicArea, which calls the handler, and ARMEABISupport's
  handler always refuses. The removal stopped there, and the area stayed,
  reserving its 100MB of addresses. `Kernel/s/ChangeDyn`: on Linux a PMP
  goes straight to being taken off the list; do_PMP_Free (5.31-48) gives
  its pages back to the free pool, and its file and addresses are released
  as for any area. As natively, a PMP's handler isn't called to remove it.
- **Tested** (QEMU, ARMEABISupport 1.05, Multicore's test): 5.31-49 failed
  at map 25 ("Unable to allocate logical address space") and left 25 areas
  `mmap#0` to `mmap#24` behind; 5.31-50 did all four rounds of 400 maps,
  each at the same address, three runs in a row, with no areas left over.
  5.31-48's memory pool test as before (Free back afterwards); the ROM's
  modules the same as 5.31-49's.

## 5.31-49 (built 23 Dec 2026)

- **OS_Memory 8 tells programs how much memory there is** (Andrew, after
  5.31-48's test showed it). On Linux the kernel switched off OS_Memory's
  physical-memory reasons as a block (0, 6-9, 12-15, 19-23), and 8 went
  with them, so a program asking how much RAM there is got "Bad reason
  code". The others really can't work here (Linux has the physical pages),
  but 8 only reports amounts, and its code was already in the ROM:
  `Kernel/s/MemInfo` now sends it to MemoryAmounts. DRAM (type 1) is RISC
  OS's memory in pages, the whole of it beyond 4GB too (5.31-48); VRAM
  (2), ROM (3) and I/O space (4) are 0, as there are none (the ROM and
  I/O parts asked the HAL and kernel for things the Linux build doesn't
  have, so they answer 0 before reaching that); soft ROM (5) is the ROM
  image's size, as it is loaded into memory, as on a Raspberry Pi. So the
  start-up banner now counts the ROM image too, as on a Pi.
- **Tested** (QEMU, 6GB): type 1 1428736 pages (5581MB, all of RISC OS's
  memory), types 2-4 0, type 5 1024 pages (4MB), type 0 "Parameters not
  recognised" as the specification says (5.31-48: "Bad reason code" for
  all); the rest of 5.31-48's memory test as before; the ROM's modules the
  same as 5.31-48's.

## 5.31-48 (built 23 Dec 2026)

- **RISC OS sees and uses all of a machine's memory, past 4GB** (Andrew:
  "how do we get RISC OS on Linux to show and use 8GB?"). The HAL took
  RISC OS's RAM size from Linux (`ROL_RAMSIZE_MB`) but stopped at 4095MB,
  "the kernel's sums are 32-bit". They aren't, where it matters: RISC OS
  counts RAM in pages, and RISC OS Open's kernel already copes with more
  than 4GB for its 8GB Pi ROM (the calls that give bytes stop at 2GB,
  `DynArea_PMP_BigByteCount`; the Task Manager and the Wimp ask in pages).
  And on Linux the memory beyond RISC OS's 4GB of addresses can really be
  used: each Wimp task's memory and each physical memory pool (PMP) is a
  Linux memory file, mapped in only while it's in use. The HAL now takes
  up to 64GB (`mixed/Linux/HAL/c/Main`; riscos-support 1.0.0106-1's init
  passes more than 4095MB). One program still has RISC OS's 4GB of
  addresses, as on an 8GB Pi.
- **Removing a physical memory pool gives its memory back to the free
  pool** (`Kernel/c/LinuxC` do_PMP_Free; since 5.31-3). The native kernel
  releases a pool's pages one by one before removing it, but that code is
  under `DA_Batman`, which is off on Linux, so a pool removed with pages
  still in it (UnixLib's heaps when a program ends) took them out of the
  free pool's count for good. Linux had the memory back, but the Task
  Manager's Free went down and stayed down, and once it reached nothing,
  areas and Wimp slots could no longer grow. Found by this build's test:
  three 1.5GB pools, removed, left Free at 960MB of 5573MB.
- **A dynamic area asked for with a maximum near 4GB no longer gets none**
  (`Kernel/s/ChangeDyn`, Linux only). With RAM at 4GB or more, nothing
  clamped such a maximum (R5 = -1 with the -1 clamp turned off, or
  &FFFFF001 upwards), and rounding it up to a page wrapped it to 0: an area
  with no address space. It is now kept at 4GB - 4KB, so the request fails
  for want of address space, as the kernel's own comment says it should.
  RISC OS Open's kernel has the same wrap on an 8GB Pi.
- **A physical memory pool can hold up to 4GB, not 2GB** (`Kernel/c/LinuxC`,
  `s/ChangeDyn`). A pool's Linux memory file stopped at 2GB, so pool pages
  above that weren't in it, and touching one would have been a SIGBUS. The file now
  goes to just under 4GB (ftruncate64 takes an unsigned length), and a
  pool can't be made or grown past what the file holds.
- **Tested** (QEMU, a 6GB virtual Pi-like machine, riscos-support
  1.0.0106-1's init): RISC OS's memory 5586MB; OS_ReadMemMapInfo and the
  free pool in pages give the whole amount, the byte calls 2GB, and the
  Task Manager shows Free 5705424K. Three 1.5GB pools, each written page by
  page and all held at once: 4608MB written (5.31-47: stopped at 4032MB,
  the free pool empty), and Free back to where it was after removing them
  (5.31-47: 960MB left). One 2.5GB pool written whole. A dynamic area with
  maximum -1 and the clamp off fails for address space instead of being
  made with none. On a 3GB machine everything is as in 5.31-47; the ROM's
  modules are the same as 5.31-47's, and !Edit, !Draw, !Paint, !Alarm and
  !Chars start. 5.31-47 with the new init stays at 4095MB.

## 5.31-47 (built 21 Dec 2026)

- **Non-blocking connect returns EINPROGRESS** (John, NewsHound 1.52-1.55:
  "connect() error - stack problem? (No error)"). Linux's sockets are always
  non-blocking here, and connect waited for the connection even on a socket
  RISC OS had made non-blocking (FIONBIO), then said it was made; NewsHound
  expects EINPROGRESS there, as RISC OS gives it, and waits with select. A
  non-blocking socket now gets EINPROGRESS straight away.
- **A blocking connect that fails says so.** It always returned success,
  even when the connection was refused; it now gives the error
  (ECONNREFUSED and so on).
- **select reports a failed connection as writable**, as RISC OS's own stack
  does (an error or hang-up on a socket now marks it writable as well as
  readable); before, a refused non-blocking connect was never reported and a
  program waited out its time-out.
- **getsockopt SO_ERROR** gives RISC OS's error number (61 for a refused
  connection): it gave -134656, the conversion being handed Linux's number
  with the wrong sign.
- **Tested** (QEMU, Samba listening on port 139, nothing on port 9): a
  non-blocking connect to each gives EINPROGRESS, select says writable, and
  SO_ERROR is 0 and 61 (5.31-46: success at once, and for port 9 select
  never said, SO_ERROR -134656); a blocking connect to port 9 gives
  ECONNREFUSED (5.31-46: success). George's EasiDoc files read through
  LanManFS 3.00 byte-identical, 300 random reads each, none wrong. NewsHound
  itself not run (it needs a news server set up).

## 5.31-46 (built 20 Dec 2026)

- **2, 4 and 16 colour screen modes.** SocketKVM offered only 8, 16 and 32
  bits a pixel, so any mode in 1, 2 or 4 bits a pixel was "Screen mode not
  available" and the old numbered modes came out in 256 colours. It now
  offers 2, 4 and 16 colour formats and accepts those modes from a front end
  that draws them (rol-fb 4, riscos-support 1.0.0104-1; older front ends get
  the 8-bit modes as before). For old games and emulators (John, 6502Em on
  a Pinebook Pro).
- **Tested** (QEMU; riscos-support 1.0.0104-1's rol-fb): MODE 0, 1 and 2 in
  2, 4 and 16 colours with the right colours; OS_ScreenMode for 640 x 512 in
  1, 2, 4 and 8 bits a pixel. *ROMModules as 5.31-45's; !Edit, !Draw,
  !Paint, !Alarm, !Chars and !Help re-initialise and start.

## 5.31-45 (built 20 Dec 2026)

- **The processor stacks are where native RISC OS 5 has them.** The IRQ,
  SVC, abort and undefined-instruction stacks were in ROL's low kernel
  workspace (the SVC stack at about &20300000); they are now at &FA100000,
  &FA200000, &FA300000 and &FA400000, as on the other RISC OS 5 machines
  (their old places stay reserved, so nothing else in the workspace moves).
  Software can tell: Aemulor's start-up code checks that its SVC stack is
  above &80000000, and on ROL said "This copy of Aemulor is not suitable
  for this processor/machine". (That check now passes; Aemulor doesn't run
  on ROL yet: its start-up goes wrong further on, still being looked at.)
- **OS_Memory 24 and OS_ValidateAddress for the stacks.** Ranges are
  checked in address order, and dynamic areas can be above 2GB on ROL, so
  the stacks are checked before the dynamic areas for an address at or
  above them. Without that, a buffer on the SVC stack failed
  OS_ValidateAddress, FileSwitch refused it, and the Wimp looped reading
  the font directories as the desktop started.
- **Tested** (QEMU; 1.0.0098 generic image, riscos-support 1.0.0103-1):
  boots to the desktop; OS_Memory 24 gives the SVC stack privileged
  read/write and the gap between the stacks no access; OS_ValidateAddress
  accepts the SVC stack; George's three EasiDoc files read through LanManFS 3.00 byte-identical,
  300 random reads each, none wrong. *ROMModules as 5.31-44's; !Edit,
  !Draw, !Paint, !Alarm, !Chars and !Help re-initialise and start.

## 5.31-44 (built 17 Dec 2026)

- **"Bad file handle" copying large files with LanManFS 3** (Chris, 5.31-42,
  LanManFS 3.01, Samba 4.19.5, files over 8 MB). 5.31-42 checked readiness
  with Linux only in select's wait; a select with a zero timeout (a poll)
  skipped that and still answered from the signal-set word, which can be
  stale. LanManFS 3 polls that way before taking frames the server sent
  unasked, then gives them 1 s: on a stale "readable" it marked the server
  dead and reconnected, and the file open across the reconnect gave "Bad
  file handle". A zero-timeout select now checks with Linux too.
- **Tested** (QEMU; 1.0.0098 generic image, riscos-support 1.0.0103-1;
  LanManFS 3.00 against Samba 4.19 with SMB2 only): a 12 MB file copied
  from the share and back 16 times: 5.31-43 failed the 1st of 16 rounds
  with "Bad file handle" (capture: all data read, 1 s idle, the client
  closed and reconnected); 5.31-44: all 32 copies byte-identical, one
  connection throughout. *ROMModules as 5.31-39's; !Edit, !Draw, !Paint,
  !Alarm, !Chars and !Help re-initialise and start.

## 5.31-43 (built 17 Dec 2026)

- **!Edit back** (Kees, on a CM5): in 5.31-41 and 5.31-42 !Edit was
  dormant and `*RMReInit !Edit` said "ROM application !Edit cannot be RAM
  loaded". Edit is linked for its address in the ROM; those two ROMs were
  built over earlier builds with an old copy of BuildROM that doesn't
  relink it (nightly/BuildROM,feb has done so since 5.31-28), and the
  kernel had grown, so Edit's address had moved. Built with the repo's
  BuildROM; no source change from 5.31-42 (its LanManFS fixes are here).
- **Checked** (QEMU, the 1.0.0098 generic image): *ROMModules is the same
  as 5.31-39's (100 modules, versions and states); *RMReInit of !Edit,
  !Draw, !Paint, !Alarm, !Chars and !Help gives no error (5.31-42: !Edit
  "cannot be RAM loaded", dormant), and !Edit, !Draw, !Paint, !Chars and
  !Help start in the desktop; !Edit opens a text file.

## 5.31-42 (built 17 Dec 2026)

- **select reports only what Linux confirms** (`mixed/Linux/Internet`
  c/main, confirm_ready in do_select). The readiness words are set by
  Linux's signals, which reach RISC OS late: data that came in while a recv
  was running has often been read by it before its signal is handled, and
  the signal then marked the socket readable with nothing left. LanManFS 3
  (SMB2) keeps its socket non-blocking, so the recv after select failed
  with EWOULDBLOCK and it dropped the connection part way through reading a
  file: George's "Connection to server failed" opening an ArtWorks file, a
  JPEG cut short, "Bad file handle" copying from a share. Now, before
  select reports a socket readable or writable, it asks Linux (poll); a
  word is cleared before asking, so a signal during the check still counts.
- **Tested** (QEMU; the 1.0.0098 generic image with riscos-support
  1.0.0103-1; LanManFS 3.00 (21 Oct 2026, from RISC OS Open's nightly
  HardDisc4) against Samba 4.19 with SMB2 only, on a tap network):
  - a 2.7 MB file loaded whole (OS_File 255) again and again: 5.31-40
    failed 3 of 15, 5.31-41 1 of 15 (and 2 of 7 earlier), each "Connection
    to server failed" (a capture showed the client resetting the connection
    4 ms into a 1 MB read reply, not a timeout); 5.31-42: 45 of 45 loaded;
  - with 5.31-42: a 2.5 MB file copied from the share and back, a 300 KB
    file to the share, and the 2.7 MB file loaded and saved to the share:
    all byte-identical (with 5.31-40, copying to the share gave "Bad file
    handle", then "Connection to server failed", and saving to it failed,
    as George saw);
  - 5.31-41's send tests again: non-blocking sends to a server that never
    reads, 4 short sends, 0 times select said writable and the next send
    failed; blocking sends of 40 x 64 KB all whole and all received.

## 5.31-41 (built 17 Dec 2026)

- **Sends that fill Linux's buffer** (`mixed/Linux/Internet` c/main,
  do_msg). George (LanManFS on 5.31-39, riscos-support 1.0.0103-1): uploads
  to a share "Connection to server failed", downloads "Bad file handle",
  a JPEG cut off, an ArtWorks file "Connection to server failed". Two
  faults in how a send was handed to Linux (always without waiting):
  - after any send that went through, the socket was marked writable, even
    when that send had just filled Linux's buffer; select then said
    "ready", and the next send failed with EWOULDBLOCK. LanManFS 3's SMB2
    transport waits for select and takes a failed send as a lost
    connection. Now a socket is marked writable after a send only if
    Linux has room (poll), which also arms Linux's signal for when room
    comes.
  - a send on a blocking socket could go only in part, when Linux's buffer
    filled; LanManFS's SMB1 transport takes a short Socket_Writev as a
    lost connection. A blocking send now sends the whole message (waiting
    for room as needed), as RISC OS's own Internet module does; a short
    count comes back only after an error part way.
- **Tested** (QEMU, the 1.0.0098 generic image with riscos-support
  1.0.0103-1 and this ROM; a tap network to Samba 4.19 and to a server
  that accepts and never reads):
  - non-blocking sends until the server's side is full: with 5.31-40,
    after each of 3 short sends select said writable and the next send
    failed (3 of 3); with 5.31-41, 3 short sends and 0 such failures;
  - blocking sends of 40 x 64 KB to a slow reader: all whole
    (2,621,440 bytes, 0 short, 0 errors), all received;
  - LanManFS 2.70 (SMB1): a 2.5 MB file copied from the share and back,
    a 300 KB file to the share, and a whole-file load (OS_File 255) and
    save (OS_File 10) of 2.5 MB: all identical to the originals.
  - Not tested: LanManFS 3 with an SMB2 server (Windows 10 and 11), which
    George's failures point to; LanManFS 3 needs libraries our sources
    don't have to build.

## 5.31-40 (built 15 Dec 2026)

- **OS_AMBControl no longer ends RISC OS** (Kernel `s.Linux`
  AMBControlSWI, `c.LinuxC` do_AMBControlSWI). Multicore: under ROL,
  `SYS "XOS_AMBControl",5,-1` (is lazy task swapping on?) printed "Bad
  AMBControl_SWI" and then "RISC OS has ended: powering off", the X form
  too; MWC's `capture` calls reason 5 around each thread start
  (`5,0` and `5,1`), and MWCTest29 asked for the lazy state. Now, as the
  native kernel: reason 5 answers r1 = 0 (never lazy here) and ignores a
  request to change it; reasons above 5 give "Bad AMBControl reason code"
  (V set, so the X form returns it); reasons 0-4 are done in C as before,
  and a flag combination the C code doesn't handle is only logged, not the
  end of RISC OS.
- **Tested** (QEMU, the 1.0.0098 generic image with NativeSupport 0.52 and
  this ROM): XOS_AMBControl 5 with r1 = -1, 0 and 1 returns r0 = 5,
  r1 = 0, V clear; OS_AMBControl 5,-1 the same; 1,000 pairs of 5,0 and 5,1
  run; reasons 6, 7 and 9 return "Bad AMBControl reason code" (X form: V
  set; non-X: BASIC reports it and carries on), and RISC OS keeps running.
  The ROM has the same 102 modules at the same versions as 5.31-39; only
  the kernel differs. Built with RISC OS Open's DDE 32d in a ROL build
  machine under QEMU.

## 5.31-39 (built 13 Dec 2026)

- **Socket_Readv and Socket_Writev** (`mixed/Linux/Internet` c/main; and
  Socket_Gettsize). David Pitt (ROOL forum, LanManFS 3.01, Driver name
  rol0) and George: "Connection to server failed". Reproduced with Samba
  4.19 on a tap network and LanManFS 2.70: the server answered the NetBIOS
  session request (82 00 00 00) and LanManFS closed the connection 3 ms
  later without sending its SMB negotiate; the serial log said "Unhandled
  Internet SWI: 23", Socket_Writev, which LanManFS sends each SMB message
  with (NetBIOS header and message). Readv and Writev go to Linux's
  recvmsg/sendmsg with the caller's iovec array (RISC OS's struct iovec is
  Linux's), blocking or not as the socket is; Gettsize gives the number of
  socket numbers (512).
- **Tested** (QEMU, the 1.0.0098 generic image with this ROM, a tap
  network to Samba 4.19 with a guest share; LanManFS 2.70 from !Omni):
  `*LMConnect` succeeds, `*Cat` lists the share, `*Type` reads a file, and
  a 3,000,000-byte file copied from the share and back again is the same;
  no "Unhandled Internet SWI" in the log. (With 5.31-38 the same set-up
  failed with "Connection to server failed".)

## 5.31-38 (built 11 Dec 2026)

- **A native network driver's name answers for the network in use**
  (`mixed/Linux/Internet` c/main if_ioctl, if_ioctl_as). George (Pi,
  Steve Revill's LanManFS SMB2 beta, after 1.0.0100/5.31-37): still "server
  cannot be found"; `*LMInfo` "Driver name : ppp0", "Receive datagrams :
  0". LanManFS takes its driver from Inet$EtherType or else the first DCI
  driver to announce itself (the PPP module calls itself ppp0; !System has
  it), and Linux has no ppp0, so its address call failed and its NetBIOS
  over IP never started. An address, netmask, broadcast or destination
  address call (SIOCGIFADDR, SIOCGIFNETMASK, SIOCGIFBRDADDR,
  SIOCGIFDSTADDR) by a name Linux has no interface for (ENODEV) is now
  answered for "rol0", the interface in use, as the named driver would
  answer on native RISC OS, where it's the one network. Names Linux has
  are answered as before, and other calls (flags) still say there's no
  such interface.

## 5.31-37 (built 11 Dec 2026)

- **An interface's alternative name works for its address**
  (`mixed/Linux/Internet` c/main if_ioctl; George's LanManFS, with
  riscos-support 1.0.0100-1). rol-netd gives the Linux interface in use
  the alternative name "rol0" and moves it when it moves to another (Wi-Fi
  to a cable), and Inet$EtherType holds "rol0", so the name RISC OS's
  programs know the network by stays the same, as a native driver's does.
  Linux finds an interface by an alternative name, but its address calls
  (SIOCGIFADDR, SIOCGIFBRDADDR, SIOCGIFNETMASK, SIOCGIFDSTADDR) compare
  the address's label, the interface's own name, and fail with
  EADDRNOTAVAIL. Such a call is now asked again by the interface's own
  name (SIOCGIFINDEX, then SIOCGIFNAME), and the caller's name is put
  back.

## 5.31-36 (built 9 Dec 2026)

- **Which addresses each map change covered** (`Kernel` c/LinuxC
  map_changed, map_span; s/Linux rol_dmb; MWC's ask from its speed
  review: a full resync of /proc/PID/maps after each bump takes 2.5-4.3 ms
  under QEMU, and Strada's run had 789). The "ROL map generation" page now
  holds, after the word, a ring of the last 64 changes: +4 64 (entries),
  +8 16 (bytes each), +12 16 (where entry 0 is); entry g MOD 64 =
  {g, start, end (exclusive), kind}, kind bits 1 pages mapped (reason 22),
  2 unmapped (22, or 21 releasing a mapped page), 4 pool pages claimed or
  released (21), 8 an area's file replaced (29), 16 a PMP's records freed
  as it goes. One span per change, lowest to highest address; 0..0 when no
  address changed. Written in order: the entry's first word 0, its
  fields, its first word g, then the generation word g, with DMB SY
  between each (rol_dmb), then the futex wake as before. A reader up to
  date at h, seeing G <= h + 64, takes entries h+1..G, each only if its
  first word is that number before and after reading it; otherwise it
  resyncs in full. Nothing in RISC OS reads it; no interface added.
- **Tested** (QEMU, the 1.0.0098 generic image with this ROM): RING36: the
  header; a PMP's PhysOp claim (0..0, 4), LogOp map (page 3, 1), move
  (page 3, 1), map and unmap together (pages 3..5, 3), PhysOp release of a
  mapped page (page 5, 6); 70 more changes: the last 64 entries hold their
  own numbers and the newest its span; removing the PMP (the whole area,
  16). PASS. The desktop starts.

## 5.31-35 (built 9 Dec 2026)

- **The map generation word** (`Kernel` c/LinuxC map_changed; for MWC on
  RISC OS on Linux): a word in a small shared memory file, `ROL map
  generation` (found through /proc/PID/maps), goes up by one whenever RISC
  OS changes a mapping that a process sharing its memory can't see for
  itself: a PMP's pages claimed, released, mapped, moved or unmapped
  (OS_DynamicArea 21, 22), a PMP removed, an area's file changed
  (AlterFile). Each change also does a shared FUTEX_WAKE on the word, so a
  helper waiting on it hears at once. The file is made at the first change.
  Nothing in RISC OS reads it; no RISC OS interface is added.
  (`ix_futex` added to `mixed/Linux/Syscalls/GenSyscall`.)
- **A PMP's file is numbered from 1024 too**, like other areas' (it was a
  low number: MWC found UnixLib's PMP areas there).
- The RLIMIT_NOFILE calls pass `void *` (Norcroft reported an error for the
  struct pointer in 5.31-34, though the code was right).

## 5.31-34 (built 8 Dec 2026)

- **Every dynamic area is a Linux memory file** (`Kernel`, `s/ChangeDyn`
  DynArea_Create, `c/LinuxC` DA_MakeFile; for MWC on RISC OS on Linux).
  An area that isn't a PMP or sparse is now a memfd, named after the area,
  mapped MAP_SHARED over its whole maximum size when it's created; growing
  and shrinking it are ftruncate (as for application space and PMPs,
  which already were). Another Linux process that maps the file (MWC's
  helper process, which runs a task's threads on the other cores) sees the
  same memory. It finds the file through /proc/PID/maps and /proc/PID/fd;
  nothing is added to RISC OS's interface (OS_DynamicArea 11-19 are RISC
  OS Select's), and what RISC OS programs see is unchanged: past an area's
  end is still an abort (SIGBUS now, as a data abort).
  - The file numbers are 1024 and up (F_DUPFD_CLOEXEC; the soft
    RLIMIT_NOFILE is raised to the hard one, at most 65536): lower numbers
    are device (IRQ) numbers and Wimp slot handles (AMBControl_ws has
    MaxInterrupts words).
  - The name passed to Linux stops at the first control character: the
    Wimp's clipboard area is named by MessageTrans text ending in a
    newline, and memfd_create refused it (a first build stopped at
    WindowManager's start with "Untranslated Linux Error -1").
  - If Linux gives no file (or no number above 1024), the area is private
    memory as before, and the reason is logged.
  - Sparse areas (OS_DynamicArea 9/10) and PMPs are unchanged.
- Built with the DDE 32d in the QEMU build machine.

## 5.31-33 (built 27 Nov 2026; released as riscos-rom 5.31-33)

- **IXFS: a file whose RISC OS type can't be read** (`mixed/Linux/IXSupport`,
  `c/fs`; David Sharp). Any error from getxattr of user.RISC_OS.LoadExec
  now means "no RISC OS type" (the file is typed from its name). Before,
  only EACCES, ENOENT, ENODATA and EOPNOTSUPP did; anything else (ERANGE
  for a value of the wrong size; EPERM from macOS for protected items, or
  from FUSE file systems) failed the read: *FileInfo gave "ERANGE", and a
  directory listing showed junk for the file (load &0000000D, 4 Gbytes).
- Built with the DDE 32d in the QEMU build machine.

## 5.31-32 (built 25 Nov 2026; released as riscos-rom 5.31-32)

- **Ping: raw ICMP sockets** (`mixed/Linux/Internet`, `c/main`; David
  Sharp: "ping: ssend socket: EPROTONOSUPPORT"). Socket_Creat refused
  everything but TCP and UDP, and Linux gives raw sockets only to root.
  AF_INET, SOCK_RAW, IPPROTO_ICMP is now a Linux ping socket (SOCK_DGRAM,
  IPPROTO_ICMP; riscos-support 1.0.0085-1's init puts every group in
  net.ipv4.ping_group_range), made to behave as a raw socket:
  - Linux gives a reply only to the socket that sent the request; Ping
    (FreeBSD's) sends on one socket and reads on another. Replies from all
    the ICMP sockets are gathered in a ring of 32 (1480 bytes kept of
    each), and each socket reads every packet that came after it was made;
    SIGIO on any of them marks them all readable.
  - A made-up IP header goes before each message (version 4, length,
    TTL from IP_RECVTTL, protocol 1, the sender, the checksum).
  - The socket is bound to the program's ident at its first send (a Bind
    before that is kept until then); if the ident is taken, Linux's is
    rewritten to the program's in the replies (RFC 1624 checksum update).
  - Getsockopt SO_TYPE says SOCK_RAW. Only echo requests can be sent.
- **Freeway's interface ioctls** (`c/main`): SIOCGIFCONF, SIOCGIFFLAGS,
  SIOCGIFADDR, SIOCGIFDSTADDR, SIOCGIFBRDADDR and SIOCGIFNETMASK go to
  Linux (struct ifreq is 32 bytes in both; addresses turned from Linux's
  16-bit family to RISC OS's length and family bytes; Linux's NOTRAILERS,
  MASTER and SLAVE flags dropped, MULTICAST moved to RISC OS's bit). The
  SIOCS ones give EPERM: Linux sets its own network up.
- **Freeway and ShareFS in the ROM** (`BuildSys/Components/ROOL/Linux`),
  as in the BCM2835 ROM, and **socklib built** (it was headers only;
  Freeway links socklib5zm). Freeway 0.43, ShareFS 3.65.
- Checked under QEMU with two machines on one network (QEMU's socket
  multicast, addresses 10.9.0.1 and 10.9.0.2): *FwShow on each listed
  both hosts and both shared discs within 10 s; *Cat Share::Docs?.$
  listed the other's disc and *Copy brought a file across unchanged, both
  ways. Ping: 3 of 3 replies from the QEMU gateway (ttl 255), 2 of 2 from
  127.0.0.1. Not yet on a Pi or with a native RISC OS machine.

## 5.31-31 (built 24 Nov 2026; released as riscos-rom 5.31-31)

- **Downloads are no longer held back by a program's own buffer sizes**
  (`mixed/Linux/Internet`, `c/main`): SO_SNDBUF and SO_RCVBUF set on a TCP
  socket were passed to Linux, and on Linux a size set by a program turns
  off the automatic sizing of that socket's buffers for good. RISC OS
  programs commonly set 16 or 32 KB, right for RISC OS's own stack, but
  on Linux that caps a download well below the line's speed. Measured on
  a Pi 4 over Ethernet (a 100 MB file, 8 s each): no size set 84.5 Mbit/s
  (161 over the whole file); 8 KB 1.2; 16 KB 4.0; 32 KB 13.9; 64 KB 27.7.
  Iris got 11 Mbit/s. On a TCP socket the two sizes are now kept by the
  module and not given to Linux, which sizes the buffers to the
  connection; Getsockopt gives back the size that was set (or Linux's if
  none was). UDP sockets pass both on as before.
  - Checked under QEMU against a local server (a 100 MB file, 8 s each):
    with 5.31-30 a size of 8 KB ran at 61.8 Mbit/s against 264.9 with
    none; with 5.31-31 every size ran as fast as none (347.8 to 379.1),
    and Getsockopt read back the size that was set. Not yet measured on a
    Pi or with Iris.

## 5.31-30 (built 15 Nov 2026; released as riscos-rom 5.31-30)

- **IXFS gives a directory's names in order** (`mixed/Linux/IXSupport`,
  `c/fs` and `c/read_directory`): OS_GBPB 9 to 12 gave them as Linux
  does, which on ext4 is by a hash of the name, where FileCore gives them
  sorted without regard to case. Programs rely on that: **Ovation Pro**
  loads the script files in its `Library` and `AutoRun` directories in
  the order OS_GBPB gives them, and a later one uses names an earlier one
  defines, so from HardDisc4 it started with "Unknown identifier DOTTED
  at line 52 in <OvationPro$Dir>.Library.!MenuLib" and eight more, and an
  icon with no menu, while from a RAM disc it ran (George Greenfield,
  David Pitt: "an IXFS only thing"). `*Cat` and `*Ex` listed in that
  order too.
  - The whole directory is now read and sorted when a read of it starts
    (as FileCore compares: the name as RISC OS sees it, without its
    `,xxx` type, letters without case), and the place in it that OS_GBPB
    hands back is a position in that order. If another directory is read
    in between, it is read and sorted again and carries on from the same
    place. The directory is closed at its end, as before.
  - Built with the DDE (32d) under QEMU. Tested there: a directory of
    312 names read whole, 7 at a time, and one at a time with another
    directory read between every call: in order each time; the desktop
    and the Filer as before. The same code was checked on Linux against
    a sort written separately (713 names). Not run with Ovation Pro.

## 5.31-29 (built 13 Nov 2026; released as riscos-rom 5.31-29)

- **OS_RemoveTickerEvent turns interrupts off** (`Kernel/s/TickEvents`):
  it did so with a bare `MSR CPSR_c`, which does nothing in the port's
  user mode (the rest of the kernel uses `pvMSR`), so the ticker chain was
  walked, unlinked and its node freed with interrupts on. A tick between
  reading a node's link and writing it to the node before (whose own
  ticker had just fired and been put back further down) left the chain
  circular, and a node could be freed twice. The next
  OS_RemoveTickerEvent for an event not in the loop never returned, with
  no way out but Ctrl-Break: Ralph's report (RISCOSonLinux issue 3; a
  Pi 4, some minutes after !ROBench was stopped with Escape), whose log
  has the kernel going round at &20823180, in this loop, at every sample.
  - Not reproduced here (the window is a few instructions wide); the fix
    is checked by the built code, and `ticker.bas` (testbed) runs
    OS_CallAfter and OS_RemoveTickerEvent against a firing ticker for
    40 s as a soak test.
- **Still to do:** the ROM has other bare `MSR CPSR_c` instructions that
  were never converted, some of them turning interrupts off: FileCore
  (9), the keyboard driver (1), FSLock (1), and register forms in many
  modules. Natively NativeSupport rewrites those of disc modules and the
  ROM's sound modules only.

## 5.31-28 (built 11 Nov 2026; released as riscos-rom 5.31-28)

- **FileCore's zone compaction no longer aborts** (RAM discs, and SCSI
  discs in FileCore format): two places in `CompactZone`
  (`FileCore/s/FileCore32`) were only right with ScratchSpace in low
  memory (&4000, as on every other machine); on RISC OS on Linux it is at
  &20000000.
  - "Double exact fit" worked out a bit address as the size table's
    address times 16, modulo 2^32, and so read &1800 instead of &20001800:
    a data abort inside FileCore, which was then left threaded ("FileCore
    in use" for every later call). The lost top bits of the byte address
    are put back. Chris Gransden's report: a ROM build on a 2 GB RAM disc
    failed after a few seconds (1,312 aborts in his log, all at
    &209AFB88).
  - Ordering the moves read one word at or just past the end of
    ScratchSpace before testing for the end: at &8000 that is the start of
    application space and can be read; here nothing is mapped at
    &20004000 (abort at &209B029C). The read is now conditional. The web
    browser project's report: OS_Args 1 past the extent of a new file on
    a RAM disc, after 100 files had been written and deleted.
  - The same code reads further words past ScratchSpace's end where a
    table fills it (found with the new test, `ramdisc.bas`: abort at
    &209B0244 in 5.31-26). Rather than change FileCore's algorithm, the
    page after ScratchSpace is now memory, as on other machines
    (`HAL/c/Main`).
- **IXFS: a pointer set past the extent extends the file at once, with
  zeros**, as RISC OS does (PRM, OS_Args 1): it left the file's length
  alone until something was written, as Linux does. `IXSupport/c/fs`
  (FSEntry_Args, fsargs_SetPTR): regular files only, and left alone where
  the file can't be extended (open for reading). The web browser
  project's report (UnixLib's lseek and SQLite behaved differently here
  and on a Pi).
- **BuildROM relinks Edit every time:** Edit is linked for its address in
  the ROM, and its makefile doesn't notice when that address moves in a
  build over an earlier one (5.31-26: "ROM application !Edit cannot be
  RAM loaded", and no Edit). BuildROM removes `EditApp.linked.!RunImage`
  first.
- Tested under QEMU (DDE 32d build): the testbed's new `ramdisc.bas`
  (pointer past the extent on IXFS and a RAM disc; 600 steps of files
  written, extended, checked and deleted on an 8 MB RAM disc) fails on
  5.31-24 as reported and passes; 1,644 files copied to a 512 MB RAM
  disc; Edit, Draw and Paint start.
- 5.31-25 (the first FileCore fix only) and 5.31-26 (both FileCore fixes
  and IXFS, without the page after ScratchSpace) were test builds; not
  packaged. 5.31-27 mapped the page at the wrong address (ADDRESS is the
  ROM's base, not ScratchSpace's) and didn't start; not packaged.

## 5.31-24 (built 11 Nov 2026; released as riscos-rom 5.31-24)

- **A new dynamic area goes where it would on any other RISC OS machine:**
  at the lowest free address, working upwards (first fit through the area
  list, from the RMA up), as the kernel does everywhere else. The Linux
  build let Linux choose, which packs areas from the top down, each new
  one directly below the last: running off the end of an area then read
  or wrote the area made before it, where real RISC OS aborts (the owner's
  MemCompare2 logs, native against ROL, 11 Nov 2026; the web browser
  project's report). Areas also no longer start at top-bit-set addresses.
  If Linux has something at a candidate address the search moves up 1MB;
  after 64 refusals, or past &C0000000, Linux chooses as before.
  `Kernel/s/ChangeDyn` (AllocateAreaAddress, GetNextRange).

## 5.31-23 (built 11 Nov 2026)

- **BuildROM works with DDE 32d.** Its !SetPaths reaches the tools through
  `Tools:`, which the build's own set-up repoints at ROLSrc's Library, so
  amu was "not found". BuildROM now puts the DDE's tool folders on
  Run$Path by name. DDE 31d is unaffected. No change to the ROM's source.

## 5.31-22 (to be built)

The number after 5.31 now counts builds: each ROM built and tested gets
the next one, released or not. 5.31-20 was built (09 Nov 2026) and tested
but not released: its RAM disc couldn't be given any size (below). 5.31-21
(09 Nov 2026, the same source with that fixed) was built and tested but
not released: it had no Resources.BASIC.VFPData, as the s.VFPData that
BASIC's GenData wrote during the build lacked one line ("VFP_Op_cc EQU 2")
and objasm failed on it. GenData run again six times on the same Pi
(NativeSupport 0.38, SWI stubs on and off) and under QEMU made the whole
file every time, so 5.31-22 is the same source built again.

- **The RAM disc can be up to 2 GB** (it was 128 MB), as on native RISC OS
  5.3x: the kernel makes it a physical memory pool area (PMPRAMFS), which
  Timothy Baldwin's port had turned off on Linux (2017) because it had no
  PMP areas then. The kernel has done PMP areas itself since 5.31-3, and
  RISC OS Open's RAMFS uses either kind. Chris Gransden's report.
  OS_ChangeDynamicArea now hands PMP areas to their handlers on Linux too,
  as on native RISC OS (the Linux build has no sparse areas, DA_Batman,
  and the check was inside that): the 5.31-20 build (09 Nov) gave
  "Unable to move memory" for any RAM disc size, from Configure, the Task
  Manager or *ChangeDynamicArea. Checked with that build patched the same
  way, natively under QEMU: the RAM disc grows to 64 MB and 1 GB, a 4 MB
  file copies in, it refuses to change size while it has files ("can only
  be changed when it is empty", as native), and goes back to 0.
  Checked before building, on 5.31-19 natively under QEMU: a PMP area with
  a 1 GB physical pool (262,144 pages claimed one block at a time, 0.6 s)
  maps and reads back. To check on the build: Configure's RAM disc at
  1 GB and more, files copied in, the RAM disc made smaller and larger.
- **A pointer turned off goes off** (SocketKVM): when a program turns the
  pointer off (`*FX 106 0`, as !RDPClient does over its window, where it
  draws the remote computer's pointer itself), the screen kept showing the
  last pointer, frozen where it was since 5.31-19 (before, it followed the
  mouse). The kernel gives SocketKVM no shape then, and SocketKVM passed the
  pointer's visibility on only with a new shape. Front ends from version 3
  (rol-fb) are now told once, with a pointer message that has no rows; the
  SDL front ends aren't (they'd read rows from a height of 0). Chris
  Gransden's report, found with !RDPClient's developers.
- **Room for SWIs without a trap** (for NativeSupport 0.34): the HAL's
  pvops table gets an entry, PVirt_SWIStubs (offset 140, after
  VModeOffsets), pointing at a block of three words: "SWIS", then the
  start and end of an area of code. NativeSupport puts stubs there that
  enter the SWI handler directly from the busiest SWIs in the ROM, so no
  trap to Linux and back. The HAL's IRQ signal handler now leaves an IRQ
  pending (as it does when the I bit is set) while the interrupted code is
  in that area, since a stub is half-way through switching to SVC mode;
  the IRQ is taken when the stub's SWI handler next sets the PSR. With the
  block left at zero (no NativeSupport, or an older one) nothing changes.
  Tried before building on 5.31-19 with the same change patched into the
  ROM, natively under QEMU: 320 ROM SWI sites given stubs, the desktop and
  BASIC's SYS run through them, and SYS ColourTrans_SetGCOL takes about
  30% less time (QEMU makes the trap cheap; a Pi should gain more).

## 5.31-19 (8 November 2026)

- **The mouse speed in Configure works** (and *Configure MouseStep): a
  mouse's movement reaches RISC OS as a relative move (SocketKVM's new
  ev_mouse_rel), which the kernel scales by the mouse speed and keeps in
  the pointer's bounding box. The front end used to add the movement up
  itself and give RISC OS the pointer's position, which the mouse speed
  never applies to: on a 4K screen the pointer crawled. SocketKVM now
  tells the front end where the pointer is as it moves (c_pointer_pos),
  so it's drawn where RISC OS has it, and a program that moves the
  pointer moves it on the screen too. Front ends say they can (version 3,
  rol-fb from riscos-support 1.0.0034-1); older ones, and tablets (UTM),
  go on as before. SocketKVM's version to the front end is 3.

- **An undefined instruction in Thumb code gives lr = the instruction + 2**,
  as on a real ARM (it was + 4, the ARM state's offset, for both): the
  HAL's SIGILL handler now takes the state into account. Debuggers that
  put undefined instructions in Thumb code as breakpoints (EDT) saw the
  wrong address.

- **4K in 16 million colours:** the screen memory can be 64MB (it was
  16MB), enough for 3840 x 2160 in 16 million colours (31.6MB). The memory
  comes from Linux as it's used, so this costs nothing until a big mode is
  chosen.

- **OS_Memory 24 (and OS_ValidateAddress) answer for a PMP area page by
  page**, as RISC OS does from its page tables: only the pages mapped in
  the area are accessible, with the area's access privilege, and the
  internal flags no longer leak into bits 26-31 of the answer. Debuggers
  and anything else checking addresses got the wrong answer for
  ARMEABISupport 1.08's stacks and mmaps and SOManager's shared libraries.
  (NativeSupport 0.28 answers these checks itself natively, so this
  matters under QEMU.) Its code is a macro of its own (CheckMemoryAccess_LinuxPMP):
  inside CheckMemoryAccess_DynamicAreas it took that macro past objasm's
  size limit ("Macro definition too big"). objasm's numbered labels don't
  reach across macros, so it ends with the Z flag saying whether the area is
  done, and CheckMemoryAccess_DynamicAreas branches on that.

## 5.31-18 (6 November 2026)

- **An interrupt no longer changes SPSR_svc under the code it interrupts.**
  The kernel's IRQ entry, in the Linux build, already kept r14_svc across
  the interrupt's handlers; it now keeps SPSR_svc too. Their SWIs
  (CallEvery routines' OS_AddCallBack, ScreenBlanker's ticker, TickerV
  claimants) write it, and the kernel's tick code doesn't keep it, so SVC
  mode code between setting SPSR_svc and its MOVS pc came back in SVC mode
  with IRQs off. On a real ARM that's a two-instruction window; natively
  each instruction is a trap, and 0.2% of MSR SPSR, MOVS pc pairs run with
  IRQs on went wrong (UnixLib's mode changes, the web browser's test
  program: a SWI then loops). Checked with a binary-patched 5.31-17.1:
  none in 20,000 (31-66 before).

- **The desktop no longer stops now and then as it starts** (the RISC OS 5
  banner stays, usually under QEMU/UTM, more rarely natively). Sound's
  Level1 fill runs voice code in IRQ mode with IRQs enabled; its mode
  changes go through SetCPSR_c_unstack, which calls __PVirt_GetVCPU (LDR
  pc, =&FFFF0FE0) with IRQ mode's lr holding the return address. An IRQ
  landing on GetVCPU's instruction (the kuser helper itself was already
  protected, GetVCPU wasn't) was taken from IRQ mode, and its return left
  lr = pc, so get_tls returned to itself for ever. The IRQ handler now
  finishes a GetVCPU/get_tls call it lands in (r0 = vcpu, pc = lr; every
  BL to GetVCPU has lr dead afterwards) and takes the IRQ, or defers it
  inside SetCPSR as before, at the return address.

## 5.31-17 (4 November 2026)

- **GPIO HAL devices on a Raspberry Pi 3 or 4**, as RISC OS's own BCM2835
  HAL has them (HALDeviceComms_GPIO, HALDeviceID_GPIO_BCM2835, API 1.0:
  pins 0-31 and 32-53): Linux's /dev/gpiomem maps the board's GPIO
  registers, which are each device's Address, and the functions (data,
  direction, modes, pulls, edges, Enumerate) work on them as the BCM2835
  HAL's do. Only the pins the board brings out can be changed (the 40-pin
  header's GPIO 0-27; all of them on a Compute Module 3, GPIO 2-27 on a
  CM4), so Linux's own (the SD card's, Wi-Fi's) are left alone. Programs
  that look for the Pi's GPIO device find it: the Raspberry Pi edition of
  ROOL's DDE (cc, objasm) checks for it and refused to run. Needs the Pi
  kernel with /dev/gpiomem (riscos-kernel-pi 6.6.78-5) and, protected,
  riscos-support 1.0.0025-1. Elsewhere there are no GPIO devices, as
  before.

## 5.31-16 (4 November 2026)

- **IXFS has a disc name, ROL, as FileCore's discs do.** Full (canonical)
  names are now `IXFS::ROL.$.path`, like `SDFS::RISCOSpi.$.path`, where
  they were `IXFS:$.path`. Some programs take a name with `.$.` in it as
  the sign of a full path: StrongEd 4.70 refused to save anywhere on IXFS
  (HardDisc4, USB discs and SD cards included) with "Don't know where to
  save", shown in its own window. A disc name given (`IXFS::Other.$.x`)
  is ignored as before, and `IXFS:$.path` still works everywhere.

## 5.31-15 (4 November 2026)

- **The HAL counter reloads at each centisecond tick, as on hardware.**
  HAL_CounterPeriod said one second (equal to the 1 GHz rate), so the
  counter counted down for a whole second: the Internet module's
  microtime added up to a second (0 to 999,999 µs, and tv_usec could
  reach about 1,990,000) to its centisecond time, and programs that
  check the counter's period (UnixLib's clock_gettime, Mesa's tests,
  DrawSpy 0.01) only got centiseconds. The counter is now timer 0's
  countdown at nanosecond resolution (Linux's timer_gettime: time to the
  next tick), period rate/100 with the usual 10 ms tick, reading
  period-1 down to 0; before timer 0 runs it reloads every 10 ms of
  CLOCK_MONOTONIC. The rate and the readings both come from
  CLOCK_MONOTONIC (the rate came from CLOCK_MONOTONIC_RAW).

## 5.31-14 (3 November 2026)

- ***IXRun runs Linux commands through rol-cmd**, as RISC OS's own Linux
  user (riscos), the way *LinuxUser does: no password and no privileges,
  through `/bin/sh -c`, so a command's name is enough (`*IXRun ls -l`), in
  protected RISC OS too (whose view of the files has no Linux programs or
  /dev/ptmx, so IXSupport's own *IXRun always gave ENOENT there). It needs
  nothing loaded at start-up (until now riscos-harddisc set an alias for
  *LinuxUser in the boot sequence). Output is printed as it comes; Escape
  stops the command; a non-zero exit status gives "(exit status N)" and
  "The Linux command failed". Without rol-cmd (no /riscos/cmd, or nothing
  takes the request in 5 seconds) *IXRun works through a terminal as
  before, but now looks for a command name without a "/" in /usr/local/bin,
  /usr/bin, /bin, /usr/sbin and /sbin (it ran only full paths, so
  `*IXRun ls` always gave ENOENT).

## 5.31-13 (3 November 2026)

- **IXFS files over 2GB** (up to RISC OS's 4GB - 1). IXFS opened files
  without O_LARGEFILE and moved through them with the 32-bit lseek and
  ftruncate, so natively a file stopped at 2GB ("File too large"; LanMan98
  copies failed there) and its pointer couldn't be put past 2GB (EINVAL).
  Now O_LARGEFILE, _llseek and ftruncate64, with the pointer, extent and
  sizes as unsigned 32 bits (a file over 4GB reads as 4GB - 1). Test:
  riscos-linux-testbed `ixfs-bigfile`.
- Tested in the test bed: 61/61 under QEMU; `ixfs-bigfile` natively too
  (it fails there on 5.31-12).

## 5.31-12 (3 November 2026)

- **A connection closed by the other end is seen.** After a read, the
  Internet module kept a socket readable only if more data was waiting,
  so a close that had already arrived was never reported: Socket_Select
  (UnixLib's `select()`) waited out its timeout instead of the program's
  `read()` getting 0. ClawsMail's HTTP fetches (feeds, calendars) each
  took 60 s. A close or an error now also raises an async socket's
  Internet event. Test: riscos-linux-testbed `select-eof` (`t_eof`).
- **IXFS free space** (OS_FSControl 49 and 55) works; it always failed,
  so editors that check the space before saving (StrongEd) couldn't save
  to HardDisc4. Test: `ixfs-freespace`. (5.31-11's change; 5.31-12
  includes it.)
- Tested in the test bed: 60/60 under QEMU (`select-eof` and
  `ixfs-freespace` pass; they fail on 5.31-10).

## 5.31-10 (2 November 2026)

- **FileCore discs (USB sticks and SD cards formatted on RISC OS).** The
  ROM has RISC OS Open's SCSI layers as a native Raspberry Pi ROM does:
  SCSISwitch, SCSIFS and SCSIFiler (`SCSI::` drives with their icon-bar
  icons). ROL's SCSILinux module, loaded from HardDisc4, takes the place
  of SCSISoftUSB and passes the discs' commands to Linux.
- Tested in the test bed (riscos-linux-testbed `tests/filecore.sh`): HForm
  formats a disc image through SCSIFS and SCSILinux; files and a directory
  copy on and back identical, with their types; `*Verify` passes; a second
  boot reads them again.
- Includes 5.31-9's keyboard LEDs.

## 5.31-9 (2 November 2026, not built: its change is in 5.31-10)

- **Keyboard LEDs.** Caps Lock, Num Lock and Scroll Lock light as RISC OS
  has them: SocketKVM passes KeyV_NotifyLEDState to the front end
  (`c_leds`, to front ends that report protocol version 2 or later: ROL's
  rol-fb sets them on the keyboards it has). Before, nothing passed them
  on, and the LEDs never changed.

## 5.31-8 (2 November 2026)

- **Files get the type of their extension.** A regular file that isn't
  executable and has no RISC OS type (no `,xxx` and no extended
  attribute: files on FAT, exFAT and NTFS discs, files Linux programs
  wrote) gets the type MimeMap gives its extension, as DOSFS does:
  `photo.jpg` (`photo/jpg`) is a JPEG. Names never change. Saving where
  the type can't be stored adds `,xxx` only when the name doesn't already
  say the type. `M` in the special field turns it off.
- IXFS asks MimeMap first when the desktop starts, and again whenever
  MimeMap starts, from a callback: MimeMap reads its table on first use,
  usually from IXFS itself, so it is never asked from inside IXFS until
  its table is in.

## 5.31-7 (2 November 2026)

- **MbufManager in the ROM** (RISC OS Open's MManagerBlob 0.30, as in
  every RISC OS 5 ROM): !Omni's LanManFS and Access need it.
- **Network servers answer their clients.** Socket_Select reported
  nothing on an accepted connection whose client had sent its first data
  before the accept (RDP and TLS clients do): Linux signals only new
  events, and the signal was set up in Socket_Accept. Socket_Accept now
  checks what's already there. RDPServer had accepted connections and
  then never answered ("server not responding").

## 5.31-6 (1 November 2026)

- Socket_Getsockopt answers SO_TYPE (GLib's `g_socket_new_from_fd()`
  needs it); an unknown TCP option is refused instead of being taken as a
  socket-level one; Socket_Sendmsg_1 (UnixLib's `sendmsg()`), and
  Socket_Sendmsg's flags from R2.

## 5.31-5 (31 October 2026)

- The Internet module reports version 5.73 (it said 0.00), so
  `RMEnsure Internet 5.xx` checks pass (!Omni, !Internet).

## 5.31-4 (31 October 2026)

- Socket_Select returns 0 when its timeout runs out. It spun forever,
  hanging the machine in TubeSearch and Reel. Timeouts under a
  centisecond round up.
- IXFS: a locked item can't be renamed.

## 5.31-3 (31 October 2026)

- IXFS gives RISC OS's filing system errors (Disc full, Locked, Already
  open, Directory not empty...) instead of Linux's names, enforces the L
  (locked) attribute, and Delete's errors are no longer lost.
- Physical memory pool dynamic areas (OS_DynamicArea 21-23, 25) in the
  kernel, for GCCSDK's ARMEABISupport 1.08.
- Build fixes from the first native builds (FPEmulator's workspace
  anchor, the Internet module's handlers).

## 5.31-2 (31 October 2026)

- RAM from Linux: `ROL_RAMSIZE_MB` (up to 4095MB) sets RISC OS's RAM
  (3GB if not given), and the free pool counts the memory not yet used,
  so the Task Manager's Free is right.
- Network statistics in Internet 5's layouts (Socket_Sysctl for the
  interface list, routes, ARP and TCP/UDP/IP counters and connections;
  Socket_InternalLookup), from Linux: NetStats and InetStat work.
- The version string with the build number: "RISC OS 5.31-2 (29 Oct
  2026)".

## 5.31-1 (30 October 2026): from 5.29 to 5.31

The first build: Timothy Baldwin's Linux port, which was RISC OS 5.29
(its kernel 6.57 of April 2021, last updated in December 2022), brought
up to RISC OS Open's 5.31 development sources (the nightly of 29 October
2026), and built natively with the DDE on a Raspberry Pi. Released as
`riscos-rom` 1.0.0001-1 in the first images. What it took:

**The merge** (`NIGHTLY-MERGE.md` has the detail)

- Baldwin's own "merge with RISC OS Open" commits carry Linux changes of
  their own, so every file was merged three ways against the version first
  imported into the port (2017), not against a later upstream. Of the
  files that differ: 669 taken from upstream (the port never changed
  them), 128 kept from the port (upstream never changed them), 155 merged
  cleanly, **266 conflicts resolved by hand**, and 21 that both had added
  taken from upstream. Lines that carry the port's Linux structure
  (`[ Linux`, `[ PagedMemory`, KSWI, ROMLimit...) were never resolved
  automatically, and every changed assembler file was checked to have the
  same `[`/`]` nesting as the port's.
- Kernel: KernelWS rebuilt as upstream's plus the port's Linux layout;
  `s.HAL` is the port's with upstream's later changes; Linux keeps its own
  abort veneers (upstream's AbortTrap ones are for real hardware);
  upstream's new separate RW/ZI data segment placed at &24400000 for
  Linux, with the link address to match; KSWI restored wherever the port
  had it; raw MSR/MRS that upstream added in code Linux runs converted to
  the port's PVOps macros; `TaskControl_ResetStacks` from upstream, in
  PVOps form.
- The port's copies of files upstream has since renamed or retyped
  dropped (they collide on RISC OS's case-insensitive discs), 77 files
  upstream had deleted removed, and 110 files the port never changed taken
  at upstream's current version.

**Building it natively** (the DDE runs only on the machine it's installed
on, so the first builds were on Andrew's Raspberry Pi)

- `nightly/BuildROM`: an Obey file that builds the ROM from RISC OS
  itself, from a source zip: checks for files lost in unzipping, finds the
  DDE's C library, runs RISC OS Open's `srcbuild` once per phase and stops
  at the first failure. The port's build-it-first `srcbuild` wrapper
  replaced by upstream's binary; BuildSys makefiles back to upstream's.
- First build: `Hdr:CPU.PVOps` back in Generic32 (behind most of the
  "Unknown opcode pvMSR/pvMRS" errors); DAReason_AlterFile back for
  SocketKVM; FileSwitch's internal `object_image` renamed (upstream now
  defines one); CModule accepts the port's `CUSTOMEXP=no`.
- Second build: PVOps import and jump-table lines the merge had lost
  (RISC_OSLib, TaskWindow, FileSwitch, BufferManager, DeviceFS,
  FPEmulator); `s.MemInfo`'s OS_Memory 64+ dispatch and ReservePages the
  merge had duplicated; L1PT only with ShortDesc.
- Linking as the port did: modules that call the Linux HAL can't be
  linked at base 0, so the `rom` phase only assembles and linking waits
  for `rom_link` with the ROM address; RISC_OSLib's linked libraries
  relinked when the ROM address changes.
- TerritoryManager: the port's assembler version, since upstream's C one
  needs a newer cmhg than DDE 31's.

**Fixes from the first runs on a real Pi**

- Boot hung in AbortTrap's set-up: reading CP15's MIDR raises SIGILL in
  user mode before RISC OS's handler exists (QEMU emulates the read, so
  it had booted there). Not read on Linux.
- Errors reported "abort on data transfer at &FFFFFFF8": the undefined
  instruction handler reset the stacks over its own register dump. The
  dump is copied first on Linux.
- Abortable dynamic areas created as ordinary ones (aborts reach the port
  through its own veneers, not AbortTrap): ARMEABISupport 1.08 had relied
  on their handlers and Iris failed with "Internal error".
- BASIC's RENUMBER message and modulewrap's error path as upstream's.
- RAM: 3GB instead of 1GB.
- The version: "RISC OS 5.31 (29 Oct 2026) nightly", the nightly's date
  instead of the kernel module's own (24 Apr 2024).

## Faster SWIs (31 October to 2 November 2026)

SWIs (RISC OS's system calls) were the biggest cost of running RISC OS on
Linux. This is what was found and done.

**Why they were slow.** RISC OS's SWI instruction is the one Linux uses
for its own system calls, so each SWI went: Linux's seccomp filter →
a SIGSYS signal (a full signal frame with all the registers and the
floating point state, the signal mask) → the HAL's SWI handler → RISC OS.
Measured with SWICost on the same Raspberry Pi 4: native RISC OS 5.31
does `XOS_ReadMonotonicTime` in 206 ns and `OS_Byte 135` in 1.9 µs; ROL
5.31-6 took 2.6 µs and 3.1 µs - about 2.4 µs more for every SWI, roughly
twelve times native. A Linux system call through the HAL's own gateway
cost 0.6 µs, so the signal delivery was what cost.

**First try: patching the ROM's SWIs (the `swi-fastpath` branch, builds
`5.31-N-swi`).** Each ROM SWI that traps is rewritten once to branch to a
stub that enters RISC OS directly (`*ROLSWIPatch On|Count|Off`). It took
five rounds to work natively:

- the 128KB of stubs moved to the end of the kernel, and a literal pool
  before them (they had put other code's ADRLs and literals out of reach);
- the hook kept out of line, so the HAL's SWI handler and the test bed's
  QEMU and NativeSupport still find the routines they look for;
- `*ROLSWIPatch` reads the HAL's counts through functions (a C module
  can't address the HAL's variables directly);
- the SWI that has just been patched returns through its stub (the
  kernel reads the SWI number from the word before the return address,
  which had just become the branch: the first patched SWI jumped to 0);
- an interrupt arriving while the HAL's patching code was on the signal
  stack is left pending (it had been taken as RISC OS's own, which put the
  signal stack into the SVC registers: random aborts);
- only SWIs made in a privileged mode are patched, never OS_EnterOS (the
  stub pushes on the caller's stack, which user-mode code may not have).

It worked (the suites passed natively and under QEMU, and every
application tried started), but counting with `*ROLSWIPatch` across six
applications showed 85–95% of SWIs come from outside the ROM - the
applications, UnixLib, modules from disc - and most of the ROM's own are
made in user mode, so it sped up a few percent of them.

**Then: a fast SWI entry in Linux itself.** A small patch to the Pi's
(6.6) and the other machines' (7.2) kernels, `0200-riscos-fast-swi.patch`
in riscos-linux: RISC OS's process registers its SWI handler and its one
gateway for real Linux calls once (`prctl PR_RISCOS_SWI`), and from then
on any other SVC goes straight to the handler with a small frame of just
the registers - no seccomp, no signal frame, no floating point state, no
signal mask. Linux calls from the gateway are untouched, and no other
process is affected. NativeSupport 0.16 turns it on at start-up
(`*NativeSupport FastSWI On|Off`; on other kernels it says so and SWIs go
the usual way). It needs no change to the ROM: it works with any ROM.

**Results on the Raspberry Pi 4:**

- a SWI: about 2.4 µs down to 745 ns (SWICost);
- ROBench: OS_SWI 3.3 times faster, OS_ReadVarVal 2.4, BPUT 4.2,
  BGET 2.0, Draw strokes 2.8; the CPU, floating point, memory and NEON
  tests unchanged, as they make no SWIs.

Released as riscos-support 1.0.0017-1 (NativeSupport 0.16) and the
kernels riscos-kernel-pi 6.6.78-4, riscos-kernel-generic and
riscos-kernel-wdk2023 7.2.0-3. (riscos-support 1.0.0015-1 and 1.0.0016-1
had shipped NativeSupport 0.15, which replaced a 0.16 installed by hand:
a ROBench on 5.31-8 showed SWIs back at the slow speed.)

## The `swi-fastpath` test branch

Builds `5.31-N-swi` (from 5.31-3): the ROM's own SWIs that trap are
patched to go straight to RISC OS (`*ROLSWIPatch On|Count|Off`). Measured
in applications, 85–95% of SWIs come from outside the ROM, so this helps
little; on the Raspberry Pi the kernel's fast SWI entry (riscos-linux
kernels with NativeSupport 0.16) speeds up every SWI instead, with any
ROM. The branch carries every `nightly-merge` change.

Copyright (c) 2026 Andrew Youll.
