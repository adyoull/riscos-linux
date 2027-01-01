# Changelog

## Since images 1.0.0020 (9 to 14 November 2026; through Updates)

RISC OS 5.31-29 (the `riscos-5.31-source` branch), NativeSupport 0.34 to
0.49, RiSH (the RISC Shell, `apps/RiSH`), interactive `*Linux` and
`*IXRun`, the Pi kernel's fan driver and the Pi's headphone socket.
riscos-rolpkg's CHANGELOG lists each package; the next images will
include them.

### CD, DVD and Blu-ray drives (1 Jan 2027; with ROM 5.31-64)

SCSILinux 0.04 (HardDisc4) and rol-usbd (riscos-support).

- **RISC OS has the machine's optical drives** (USB ones, and a PC's own):
  CDFS reads their discs through the ROM's CDFSSoftSCSI, `*CDDevices` lists
  them, and the icon is there from the desktop's start. rol-usbd lists the
  drives in /riscos/mediactl/optical and runs a process for each
  (`cd_serve`), which sends the drive the SCSI commands SCSILinux passes it
  through Linux's bsg device: no kernel change. Data go through a memory
  file, and SCSILinux waits in 10 ms steps with interrupts on.
- **Every command is passed on**, so programs that burn discs should work;
  not tried (no burner here). A write of over 64K goes in pieces, and waits
  between them while the drive says its buffer is full; slow commands
  (blank, close, format) have two hours unless the program says otherwise.
- A drive can be pulled out and put back. Refused commands are in the
  kernel's log, once each.
- QEMU's USB CD drive works: what it can't say (is this track data?) comes
  from the disc's contents list. Its SATA one doesn't with CDFS: it has no
  way to set its modes.
- SCSILinux: errors of units that aren't there, and REQUEST SENSE after
  them, are right.
- rol-usbd makes its lists in RISC OS's directory without following a link
  that's there.
- Tested in the A72 VM: 1 MB and 7 MB files and 8 MB in one read the same as
  the disc's image, scattered reads, MODE SELECT, eject and close, a disc
  changed, the drive unplugged and back; FileCore discs as before.

### NativeSupport 0.62: ADFFS's abort handler without signals (1 Jan 2027; with ROM 5.31-64)

Only with the page tables on (/riscos/page-tables).

- **Busy privileged instructions outside the ROM are done without a trap**
  (`fastpsr.c`, `header.s` ns_fp_tmpl): MSR of CPSR or SPSR, MRS of SPSR,
  MRC of DFAR, DFSR, IFAR or IFSR, MOVS and SUBS pc, lr. ADFFS's abort
  handler runs about ten for each abort and each was a signal. After 32
  (64 for those not in the table) at one place it becomes a branch to a
  veneer in the RMA stubs, and that goes to a stub in two pages before the
  SWI stubs, where the HAL holds interrupts back; all of them end in the
  port's SetCPSR_Restart, which takes an interrupt that's waiting. What a
  stub can't do (USR mode, SYS mode's SPSR, a return to Thumb code) still
  traps, as do LDM and STM with ^ and the ROM's own. `*NativeSupport`
  counts them.
- Two faults of the first version, found in review: an interrupt arriving
  in a stub with interrupts on lost the mode's r13 and r14, and one
  arriving on the way to the trap could be left waiting.
- Tested against the emulation (the ROM's own routine at the end of both):
  398,020 random cases, 76,139 with an interrupt arriving midway, all the
  same. In the A72 VM with ADFFS 2.89: Lemmings' clock runs at 48% of real
  time (33% before; 100% natively, on Pi4Emu), Manchester United Europe's
  black gap is 25 to 30 seconds (none natively). With the page tables off:
  the desktop, RTSupport's tests and T64 as before.
- **Open**: Lemmings stopped twice as a level started, RISC OS asleep, in
  about the first dozen runs, with the version that had those two faults.
  Not seen in about 24 runs since, nor in 12 more of that version, so the
  cause isn't known.

### NativeSupport 0.61: ADFFS's games run (31 Dec 2026; with ROM 5.31-64)

- **A patched MRS or MSR outside the ROM describes itself** (`sites.c`,
  psr_udf): the undefined instruction holds the mask or destination and
  the register, not a site number, so code that copies or edits its own
  templates (ADFFS's JIT ORs in the flags bit and Rd) still does what the
  edited instruction says. Before: "undefined instruction".
- **Privileged accesses to protected pages** (`faults.c`, priv_ldst): with
  5.31-64's page tables enforced, an LDR/STR/LDM/STM (and byte, halfword,
  doubleword) from a privileged mode to a page only privileged code may
  use is done here, with the page opened for it and always closed again.
  LDRT/STRT and user mode still abort, as natively. Counted in
  `*NativeSupport`. Does nothing without the page tables.
- **Synchronising code keeps SVC mode's r13, r14 and SPSR** (`modes.c`,
  svc_bank): NativeSupport's own SWIs changed SPSR_svc under the caller,
  and ADFFS returned to its game in SVC mode ("Modifying hardware
  vectors").
- **OS_SynchroniseCodeAreas undoes a self-describing word only at a site it
  knows** or in an exact copy (`sync.c`, orig_word), so data that looks
  like one isn't changed.
- **MSR CPSR after a negative-offset LDR isn't taken for a literal**
  (`scan.c`, literal_word).
- **A stub's own undefined instruction never becomes a stub** (`scan.c`,
  stub_hot; from 0.60, found in review): a busy `MSR CPSR` that its stub
  couldn't do made stubs leading to stubs until their 64KB was full, and
  no other code got one. Simulated with the real code: 60,000 traps filled
  it after 1,170 stubs; now one stub.
- **Code in a protected page is patched with the rest of its range**
  (`faults.c`), and an access over two pages aborts with the address of
  the page that refused it (both only with the page tables on).
- **A copied MRS/MSR given a condition by the program** still works
  (`sites.c`, site_at). One changed from CPSR to SPSR still doesn't.
- **A busy MRS in generated code becomes a stub** (`modes.c`, copy_trapped;
  only with the page tables on): ADFFS's JIT reads the flags for each
  26-bit subroutine call and each PC stored, and every read was a signal.
  In the loop where Lemmings waits for its start, nearly all the time went
  on that one trap, so interrupts nearly always arrived there, in ADFFS's
  generated block, and what the game waited for hardly ever came: about
  three minutes before its first logo, now a few seconds. After 64 traps
  at one place the MRS is a branch to a stub at &2000 (146 of them; later
  ones trap as before). Needs the HAL of the same ROM (5.31-64), which
  hides the stub from interrupts. The branch is put back as the MRS when a
  program saves that memory (`sync.c`, low_stub_of). Known limit: code
  copied again after that, by the program, would copy the branch.
- In the A72 VM: see ROM 5.31-64's changelog for the games. With the page
  tables off: desktop normal, no faults, RTSupport's tests and T64 pass,
  speed as 0.60 (MRS/MSR 114-117 cs against 111-117 for the same test
  under QEMU; an earlier run gave 123-133). Not yet on a Pi.

### NativeSupport 0.60 (cont.), rol-fb and init: what native RISC OS gives ADFFS, a screen's EDID, no log on the screen (31 Dec 2026; riscos-support 1.0.0115-1, with ROM 5.31-63)

David Sharp's tests of Jon Abbott's ADFFS found where RISC OS on Linux
differs from native RISC OS; an independent peer check verified each
claim against the code and chose the fix on our side (the owner's rule:
ADFFS shouldn't need changing). All of it is in ROL; ADFFS is unchanged.

- **No SWIs when code is synchronised from an abort or undefined
  instruction handler** (`sync.c`, `handler_mode`): ADFFS's JIT calls the
  OS_MMUControl cache routines from its own handlers, and the patching
  made SWIs inside the trap, reusing the interrupted handler's SVC
  registers and going through ADFFS's SWI vector again (the likely cause
  of David's Nevryon and SWIV crashes). In application space such code is
  left to trap; the RMA is patched as always. Counted in `*NativeSupport`.
- **`MSR CPSR_c, #i` with a rotated constant is patched** when it's always
  executed and sets a real mode (`scan.c`, `imm_mode`): an assembler may
  rotate it (extASM), and unpatched it does nothing in user mode. Over
  HardDisc4 this matches no new words (the only rotated matches were
  conditional data in !Folio, NetSurf and PDriverPS, still left).
- **IOC's timer from the data abort vector** (`header.s` ns_dab_vector,
  `faults.c` ioc_from_vector): NativeSupport claims the vector as it
  starts, so it's the last claimant before the kernel's, and answers
  timer 0 only for an abort that comes down to it. Before, the timer was
  answered before RISC OS saw the abort, so ADFFS's own IOC handler never
  ran; AcornSSL's timer reads still work with ADFFS loaded.
- **The SWI vector is claimed with bit 9** (ROM 5.31-63; ignored by older
  ROMs): the kernel's own SWIs needn't come through NativeSupport, but do
  go through any module that claims the vector after it, as natively
  (ADFFS sees *GO, *RMLoad and running a file).
- **rol-fb: a screen that names no preferred mode** gets its biggest at
  the rate nearest 60 Hz, not the first in Linux's list (Norman Lawrence's
  Lenovo on a RockPro64: 1920x1080 at 120 Hz, HDMI sound silent).
- **rol-fb logs the screen's EDID** once: maker, name, its own mode, and
  whether it takes sound over HDMI (`rol-fb: screen: ...`).
- **init: RISC OS's and rol-fb's messages go to a serial console only**:
  with the generic kernel's `console=tty0` they were written to the
  screen's text console, over the start-up and shutdown screens.
- **rol-fb survives a shrunk screen file** (`redraw`, `screen_bus`): a
  SIGBUS while a frame is read from RISC OS's screen memory (the file
  made shorter under it) drops that frame, logged once ("screen memory
  shorter than the mode"), and the next is drawn whole once the size is
  right; it killed rol-fb and RISC OS with it (status 135). A SIGBUS
  anywhere else still ends rol-fb as before.
- Tried in the A72 VM on 5.31-63: T64 (modes, OS_PlatformFeatures 34,
  OS_MMUControl, the IOC timer, a rotated MSR from SVC leaves USR mode, a
  claimed SWI vector sees *RMLoad's OS_Module, Edit/Draw/Paint start);
  ADFFS 2.88: a floppy image opens on a double-click. Lemmings' "Boot
  floppy" still stops: ADFFS walks the page tables (OS_ReadSysInfo 6 gives
  no L2PT on ROL), the remaining big piece. Not yet on a Pi.

### NativeSupport 0.60: ADFFS's floppy images open from the desktop (30 Dec 2026)

Double-clicking a floppy image with ADFFS loaded hung the desktop. Jon
Abbott found why: ADFFS copies its Error and Exit handlers into an RMA
block at start-up (without OS_SynchroniseCodeAreas), and the MRS R7, CPSR
in them had already been patched, when ADFFS loaded, into a branch to an
MRS stub. A branch is relative to where it is, so the copy jumped to
wherever it then pointed (ZeroPain's workspace), and the handlers, run
when ADFFS saw the Filer start the image, went wild.

- Outside the ROM, an MRS or MSR CPSR now starts as a UDF, which works
  wherever it is copied, and becomes a branch to a stub only once it has
  trapped 32 times from where it was patched (`stub_hot`, done from the
  trap). The ROM's sites get stubs straight away, as before.
- Code copied after it has become busy still copies the branch, as
  before; code copied once at start-up, as ADFFS's is, is the usual case.
- `*NativeSupport` shows how many sites were stubbed once busy.
- Tried in the A72 VM (5.31-61, ADFFS 2.88): the image's Filer window
  opens, no faults. Not yet on a Pi.

### System Info opens with a short "About this computer" window (30 Dec 2026; riscos-harddisc 1.0.0094-1)

radrestoration (issue 3) found System Info's window hard going. It
now opens on a short "About this computer" window. This has the big icon,
"RISC OS 5.31" in Homerton Bold, "on Linux, build 62 (30 Dec 2026)", then
Computer, Processor, Memory (RISC OS's) and Screen, and More info…,
Save as text and Close. More info… opens the full window as before, now
called "More about this computer". Closing the short window quits.

- `ROLAbout-icon/mksprites.py` (Strada's sprite tool) also makes the big
  icon, `rolabout_big` (96 pixels at 90 dpi, 192 at 180), in `Hero`,
  `Hero11` and `Hero22`. `!Run` loads it with IconSprites.
- `ROLAbout-icon/mktemplates.py` makes the new `about` window.
- The headline icon's font is set at run time (Font_FindFont, lost on
  exit). Messages version 1.02.
- Tried in the A72 VM on 5.31-62. Not yet on a Pi.

### The Argon ONE UP's battery icon is back (30 Dec 2026; riscos-kernel-pi 6.6.78-20.1)

Peter Noble (ROOL forum): no battery icon on his Argon ONE UP since
updating from 1.0.0098. His kernel log (6.6.78-v8-rol20) has no sign of
the battery gauge's driver: riscos-kernel-pi 6.6.78-17 to -20 went out
without `oneUpPower.ko` (Jeff Curless's driver, built out of tree for
6.6.78-16 and not again), so Linux had no `BAT0` and RISC OS no icon.

- `riscos-kernel-pi 6.6.78-20.1`: 6.6.78-20's files plus
  `extra/oneUpPower.ko` built against the same 6.6.78-v8-rol20 tree
  (vermagic 6.6.78-v8-rol20, aliases of:argon40,oneup-battery), and
  `depmod`'s files remade. Nothing else changes.
- `kernel/pi-6.6/argon-oneup/build.sh` builds it into a kernel's module
  tree; the README says to run it after every Pi kernel build.
- The machine still needs `dtparam=i2c_arm=on` and
  `dtoverlay=argon-oneup-battery` in config.txt (as since 6.6.78-16).
- Not tried on an Argon ONE UP.

### About this computer, NativeSupport 0.58, Ctrl+Break, *WimpMode (30 Dec 2026; RISC OS 5.31-62, riscos-support 1.0.0114-1, riscos-harddisc 1.0.0093-1)

From GitHub: radrestoration's issues 3 (About this computer) and 8
(*WimpMode), David Sharp's pull requests 6, 9 and 10 (merged as his
commits, with ours after them).

- **About this computer** (issue 3): Configure's new **System Info**
  plug-in (`harddisc/extras/!ROLAbout`; "About" in riscos-harddisc
  1.0.0092-1, delivered but not published) shows RISC OS's version, its memory and
  how much is free, NativeSupport's version and the screen mode; the
  machine, its processor (each kind of core, how many, and their top
  speed when Linux has cpufreq), Linux's memory, the displays connected
  and the sound cards; the distribution, the kernel and how long it has
  been running. Memory in GB to two places. **Save as text** opens it all
  in Edit for a bug report or a forum post. init writes what RISC OS
  can't see for itself to `/riscos/about` (`IXFS:$.riscos.about`, name=value
  lines; `*Type` it without the desktop) every 10 seconds, in the
  battery's loop: model=, cpu= (from each core's MIDR in sysfs, or a PC's
  /proc/cpuinfo), arch=, kernel=, linux= (os-release), memory=, free=,
  uptime=, display= (each connected DRM output and its first mode),
  sound= (/proc/asound/cards). The icon is the owner's artwork
  (`harddisc/extras/ROLAbout-icon`, made into sprites with Strada's sprite
  tool; 1.0.0092-1 had a stand-in). Configure's **Linux network**
  plug-in has the owner's new icon too (`harddisc/extras/LinuxNet-icon`:
  a network socket with Wi-Fi waves and a cog; it was InetSetup's with an
  orange badge). Updates' icon is the one 1.0.0091-1 brought.
- **NativeSupport 0.58** (David's PRs 9 and 10, then ours):
  - Changing processor mode (MSR CPSR_c, MSR CPSR_fsxc, CPS) no longer
    writes the six words below r13: in SYS mode r13 is the program's own,
    and its data was overwritten (or, with no memory there, the
    instruction failed). The trap's emulation switches the banked r13 and
    r14 itself; the MSR CPSR_fsxc stub (ARMEABISupport's busy one) checks
    r13 is one of RISC OS's stacks first and traps if not; MSR CPSR_c has
    no stub again (it keeps the flags, which the check would change), so
    it traps as before 0.53: about 1.5 us instead of 20 ns, on code that
    runs a few thousand times in a ROBench run. A waiting interrupt that
    the change lets in is taken exactly as the port's SetCPSR decides
    (pending & ~mode).
  - An interrupt waiting when a trap's handler calls a SWI is put aside
    for the SWI and given back after: it was taken inside the SWI, on the
    HAL's signal stack, where a C module's entry wrote at &20800000 and
    faulted (a full synchronise of a large slot, 0.4 s of scanning).
  - tools/nsscan builds again (22/22). A look-ahead to let MSR CPSR_c keep
    a stub where the flags it leaves are never read was tried and dropped:
    1 of the 39 in the modules riscos-harddisc ships qualified.
  - Tested in the native A72 VM (5.31-60/61): a SYS-mode program pointing
    r13 into a buffer and changing mode (CPSR_c and CPSR_fsxc, 200 times
    with interrupts on and off), from application space (traps) and the
    RMA (stubs): 0.57 overwrote 6 words each time, 0.58 none (3 runs
    each); 20 full synchronises of a 32 MB slot: no fault with either
    (the fault needs a C module's interrupt code, which the VM didn't
    give); the desktop starts. Not tried on a Pi.
- **NativeSupport 0.59** (Jon Abbott): MRC of ID_PFR0/1 and ID_ISAR0-5
  gives what every ARMv8-A processor has in AArch32 state (ISAR5's crypto
  and CRC32 from Linux's HWCAP2, read from /proc/self/auxv), the same as
  RISC OS 5.31-62 gives the kernel for OS_PlatformFeatures 34; they read
  0 while MIDR said Cortex-A72. In the VM: ISAR0-5 &2101110 &13112111
  &21232042 &1112131 &11142 &11121, PFR0/1 &131 &1. (0.58 was delivered
  in riscos-support 1.0.0113-1 but not published; 1.0.0114-1 has 0.59.)
- **rol-fb: Ctrl+Break could hang** with a second RISC OS thread busy
  (David's PR 6): the last look at the thread left it running, so
  PTRACE_DETACH failed and Linux held back RISC OS's end until that
  thread was waited for. The last look now leaves it stopped, and the
  SIGCHLD loop waits for every child and traced thread (`__WALL`). In a
  test program: the old code's end not reported 2 of 2, the new reported
  5 of 5.
- **RISC OS 5.31-62**: OS_PlatformFeatures 34 and OS_MMUControl (Jon
  Abbott; see riscos-5.31-source's CHANGELOG). 5.31-61 (issue 8, and
  RISCOSonLinux issue 6's sizes and frame rates): `*WimpMode` with a size not in the
  monitor file gave "This screen mode is unsuitable for displaying the
  desktop": SocketKVM's Service_ModeExtension compared the mode selector
  as a signed number, and *WimpMode's is on the SVC stack, above
  &80000000. In the VM: `*WimpMode X1000 Y700 C256` on 5.31-60 gave the
  error, on 5.31-61 the mode (1000x700, 256 colours).

### Sound on the RockPro64 (29 Dec 2026; riscos-support 1.0.0112-1, riscos-kernel-generic 7.2.0-12)

Norman Lawrence (ROOL forum): the RockPro64 image boots from SD, eMMC and
NVMe and his programs work, but there's no sound. The owner approved
both fixes.

- **The device tree in use** is U-Boot's: the image's FAT partition has
  no RockPro64 .dtb (riscos-kernel-generic carries only the Pinebooks'),
  so U-Boot passes its own. Decompiled from the 1.0.0098 RockPro64 image
  (Debian's U-Boot 2025.01, model "Pine64 RockPro64 v2.1", the upstream
  device tree): `hdmi-sound` (simple-audio-card, I2S2 and dw-hdmi) okay,
  hdmi, i2s1 and i2s2 okay, the ES8316 (codec@11) on I2S1 as the
  audio-graph-card "Analog"; spdif@ff870000 disabled. The kernel's own
  rk3399-rockpro64 device tree is the same.
- **Kernel** (`kernel/generic-7.2/config`): DRM_DW_HDMI_I2S_AUDIO, so
  dw-hdmi offers the hdmi-codec DAI and the hdmi-sound card appears (it
  waited for it for ever before); SND_SOC_ROCKCHIP_SPDIF too, though the
  RockPro64's S/PDIF header needs a device tree with spdif enabled.
  LOCALVERSION -rol12; nothing else changes. Built in, as the rest of the
  sound drivers are; `images/kernel-7.2-generic.config` is an older copy
  (-rol7) that the build doesn't use.
- **rol-snd** (riscos-support): the ES8316 starts with the Headphone
  Mixers' DAC switches off. rol-snd had a table for it (the Pinebook Pro)
  but chose it by "es8316" in the card's names, and the RockPro64's card
  is "Analog" (audio-graph-card). Codecs are now a table (`codecs[]`):
  known by their word in the card's names, a word in their PCM's name
  ("ES8316 HiFi") or controls only they have (for the ES8316: "Left
  Headphone Mixer Left DAC Switch", "Headphone Mixer Volume", "ALC Capture
  Noise Gate Type"). Its defaults: both DAC switches on, DAC Playback
  Volume 192 (0 dB), Headphone Mixer Volume 11 (0 dB), Headphone Playback
  Volume 2 (-12 dB), DAC Source Mux straight, Playback Polarity Normal. Its
  Headphone Muxes choose only the analogue input, so they're left be.
  The defaults are set the first time each card is opened after rol-snd
  starts, not at every open, so later alsamixer settings stay; `set=`
  lines still apply at every open. The log says which codec was found and
  each control set. Choosing the card: a card with a headphone codec
  counts as the headphone socket (200), so it's USB (400), then an HDMI
  port whose screen plays sound (300, from hdmi-codec's ELD control),
  then the ES8316, then anything else (100), then HDMI with no such
  screen (50).
- **Tests:** `tools/sndmixtest.c` includes rol-snd.c and fakes
  /proc/asound, /dev/snd and the control ioctls with the RockPro64's
  cards (the ES8316's controls from es8316.c, hdmi-codec's ELD) and a USB
  card. It checks the codec is found by controls, by PCM name and by the
  Pinebook Pro's card name, and the choice with and without a screen
  that plays sound and with a USB card. It also checks the settings on
  the first open, that a second open leaves the user's settings, that
  set= lines apply, and that the USB and HDMI cards aren't touched: 22
  passed, on the host and as an aarch64 build under qemu-aarch64. The
  kernel boots the generic image under QEMU (virt, AAVMF UEFI) to the
  desktop. Its configuration (/proc/config.gz's) has both options, and
  dw-hdmi-i2s-audio is in modules.builtin. The kernel's
  rk3399-rockpro64.dtb has the sound nodes. apt simulation from the live
  state: riscos-rom 5.31-60, riscos-support 1.0.0112-1,
  riscos-kernel-generic 7.2.0-12. **QEMU has no RK3399: not yet tried on
  a RockPro64.**

### Test bed: the lite ARMEABISupport 1.91 tells programs apart with any UnixLib (29 Dec 2026; GitHub issue 7)

- **`system` hung** (reported by radrestoration) when the test programs
  were linked with riscos-crossdev's own UnixLib rather than the test
  bed's patched one (`make unixlib`). The newer UnixLib's start-up asks
  for a 16-page signal-handler stack with a guard page; the lite module
  only took a 1-page stack with no guard as a program starting, so no
  program was ever counted and every block belonged to "no program"
  (id 0). When the child started by `system()` freed its own main stack
  as it ended, the module ended program 0, which freed every block: the
  parent's stacks and maps too. The parent then ran on unmapped stack
  pages, its abort handling faulted on its freed signal-handler stack,
  and the aborts nested until the abort stack (&FA300000-&FA302000) ran
  out: the endless SIGSEGV at &FA2FFFD0. Not a RISC OS (kernel) fault:
  shrinking the dynamic area did exactly what it was asked. The same
  freeing hung `desktop-vfp-two-tasks` when its task B ended.
- **ARMEABISupport (lite) 1.91**: a program starts with the first StackOp
  Alloc made while the caller's USR stack pointer (the port's PSR HAL
  device) is outside the module's stacks, whatever its size; the next
  such Alloc is that program's main stack (if it fails, the program is
  forgotten: UnixLib exits without Cleanup). Without the caller's stack
  pointer, the sizes both UnixLibs ask for. A program's end never frees
  the blocks of no known program (id 0).
- **Tests**: `system-tclib` and `desktop-vfp-two-tasks-tclib` run
  `t_system` and `t_wimp_vfp` linked with the toolchain's UnixLib
  (`tests/programs` builds `*_tclib`); both timed out before this change.

### The processor's caches passed to RISC OS (28 Dec 2026; riscos-support 1.0.0111-1, for RISC OS 5.31-59)

- **init** (`images/fe/init.c` set_cache_info) reads Linux's
  `/sys/devices/system/cpu/cpu0/cache/index*` (level, type, size,
  coherency_line_size) and passes them to RISC OS as `ROL_CACHEINFO`,
  one item per cache (`1D:32768:64,1I:49152:64,2U:1048576:64`), beside
  `ROL_RAMSIZE_MB`; the log has a "Processor caches:" line. RISC OS
  5.31-59 answers OS_PlatformFeatures 33 (cache information) from it;
  RISC OS runs in its own root without /sys, so it can't read them
  itself. Before 5.31-59 the call jumped to address 0 (found trying
  ADFFS); 5.31-59 with an older init gives level 1 as split 32K caches
  with 64-byte lines. An older ROM ignores the variable. Nothing else in
  riscos-support changes.

### The NativeSupport plug-in's icons as the Filer's; the owner's Updates icon (27 Dec 2026; riscos-harddisc 1.0.0091-1)

- **NativeApps 1.02** (owner: "why do icons look weird?"): the pane's
  icons are now the Filer's large icons exactly. The Filer's Templates
  (RISC OS 5.31's Filer, `directory` icon 2) make them 172 x 108 OS units,
  text and sprite, centred, not filled, 8 OS units around each (a 188 x
  124 grid); 1.01's were 232 x 128 on a 240 x 136 grid, so the name sat
  further below the sprite and the rows and columns further apart. The
  dialogue is 28 OS units wider so four fit in a row. A program taken out
  of the list (not yet Set) is no longer shown shaded as one a program
  added itself. The selected and shaded looks were checked against the
  Filer and a test window of the same sprites: they are the Wimp's own,
  the same as in the Filer (a selected sprite is drawn inverted; a sprite
  with an opaque background, such as the generic `application` sprite or
  !Squash's, shades to a pale square, as it would anywhere).
- **Updates icon**: Configure's Updates plug-in (!ROLUpdate) and the
  Updates launcher (Utilities.!Updates) have the owner's new icon
  (`harddisc/extras/ROLUpdate-icon`, made by the same sprite tool).
- Tested in the native test VM (5.31-58, NativeSupport 0.57): the pane
  beside a Filer window of the same applications (`docs/screenshots/
  nativesupport-0.57`), !OpenTTD selected and removed, Set with ADJUST,
  dragged back in, !ROBench dragged in and Cancel with ADJUST, the list
  after a restart; the Updates icon in Configure and the Filer.

### Configure's NativeSupport plug-in redesigned (27 Dec 2026; riscos-harddisc 1.0.0090-1)

The owner found 1.0.0089-1's window ugly (rows of white text boxes, a
typed-name field, a "Programs started" panel). NativeApps 1.01 is laid out
as Configure's own Boot plug-in's "Run at startup" / "Boot at startup"
windows:

- A Templates file (`!NativeApps.Templates`, made by
  `harddisc/extras/NativeApps-icon/mktemplates.py`): the dialogue with a
  sunken frame, Remove selection, Select all, Clear selection, Cancel and
  Set (the default action, R6) down the right in BootSetup's sizes and
  spacing, and one line under the frame ("Programs here run more slowly if
  they use privileged instructions often"); and a pane opened nested in
  the frame.
- The pane shows each program as the Filer does (large icons: the
  application's own sprite if the Filer has seen it, else the generic
  application or program sprite). SELECT selects one, ADJUST adds to or
  takes from the selection, a click on nothing clears it. Programs are
  added by dragging them in from the Filer; the typed name is gone.
- Names programs added themselves (in NativeSupport$LeaveApps, not in the
  list) are in the pane shaded, and can't be removed there.
- Interactive help for every part; Return is Set, Escape closes. The
  recent programs are left to `*NativeSupport Programs` (named in the
  window's help and !Help).
- Tested in the native test VM (5.31-58): three applications dragged in,
  one selected and one added with ADJUST, Remove selection, Set with
  ADJUST, one more dragged in and Cancel with ADJUST (back to the saved
  list), Set, `*Show NativeSupport$LeaveApps` (the program-named !Demo
  kept), the list and its sprites after a restart; beside Boot's window
  (`ns56b-side-by-side-boot.png`).

### ELF programs patched as they start: NativeSupport 0.57 (27 Dec 2026; riscos-support 1.0.0110-1)

A program in ELF form, started by `*SOMRun` (SOManager and ld-riscos:
GCCSDK's "mixed" and static programs, such as QEMU's qemu-i386 and its
Front, Mesa's gpuprobe, Octave), never had its own image patched: SOMRun
loads it at &8000 from its module and nothing synchronises it (SOManager
synchronises only the shared libraries and ld-riscos, in its dynamic area,
and they were patched). Its MRS and MSR ran as they were, where in Linux's
user mode an MRS's mode bits are UNKNOWN (a Pi 5 returned a privileged
mode) and an MSR to change mode does nothing. UnixLib linked into such a
program (in_usr_mode, `__ul_hold_released`) could then misjudge its mode
and core 0 could miss UnixLib's big lock with MWC threads (QEMU's crash on
Chris Gransden's Windows Dev Kit 2023). An AIF program's image has always
been patched at its start, so the same program built as AIF worked: RISC
OS on Linux now treats both alike, and programs need no change for it.

- **NativeSupport 0.57** (`sync.c` elf_start, `header.s`):
  - OS_FSControl 2 (start application), which SOMRun calls just before it
    loads the program, arms a check on the SWI vector; the next SWI from
    USR mode goes to NativeSupport, which patches the program's code there
    if &8000 holds an ARM ELF executable (ET_EXEC), and disarms it. That
    SWI is, for a static program, its own first one (UnixLib's OS_GetEnv
    in `__main`, after `_start`'s six instructions, none privileged); for
    a dynamic one ld-riscos's first, in SOManager's area, before any of
    the program's own code has run (SOMRun loads the program before
    ld-riscos; GCCSDK executables have no text relocations). A program
    whose UnixLib is a shared library is covered the same way, and one
    with the SharedCLibrary's stubs (neither tried). Not a SWI from elsewhere in
    application space (the check stays armed, for at most 64 of them);
    one with no ELF program at &8000 disarms it (an AIF started that
    way). Unarmed, two more instructions per SWI.
  - What is patched: each loadable segment with execute permission (PF_X),
    from its address to the end of its file contents, not the ELF and
    program headers nor the dynamic linker's tables before the code
    (0.51's ELF-table skip): what `tools/nsscan` counts in the file's code
    (qemu-i386 53, Front 51, gpuprobe 42, the static test 45 as its AIF
    form). The data segment isn't scanned (an AIF's whole image is).
  - Known as AIF programs are (0.56): by OS_GetEnv's first word, which
    SOMRun sets to the ELF file as it was run. They appear in
    `*NativeSupport Programs` with "(ELF)" after the name, are logged as
    `ns-prog` lines, and `NativeSupport$LeaveApps` can name one (its image
    is then left; its shared libraries are shared with other programs and
    are still patched). A later synchronisation of part of the program's
    own image is recognised as an AIF's is (the end of its last code
    segment; SOMRun's current active object can be anywhere in it).
  - A program, ELF or not, that synchronises an ELF image at &8000 itself
    is patched the same way. A Wimp task paged back in is not patched
    again (one start: the entry's start time).
  - `*NativeSupport`: "ELF programs patched at their start (*SOMRun)".
- **Tested** in the native test VM (qemu-system-aarch64 Cortex-A72, ROL
  natively, RISC OS 5.31-58, riscos-harddisc 1.0.0090-1, MesaLibs
  20.3.5-37):
  - The test programs that read back their own `mrs` word: static and
    dynamic main images now read the UDF form (0.56: E10F0000), the
    library still patched, the AIF unchanged; `Run` of the ELF
    (Alias$@RunType_E1F) as `SOMRun`; with the static one named in
    `NativeSupport$LeaveApps` it reads E10F0000 and is logged left, the
    dynamic one started next is patched; run again unnamed, patched
    again; `telf.dyn` named: its image left, its library patched.
  - pthread_yield's MRS (UnixLib 5.0.3.19 `pthread/_yield.s` saves an
    `MRS CPSR` as the thread's PSR; UnixLib 5.0.3.20-rc1 no longer does):
    patched in the static, dynamic and AIF test programs (the word at
    pthread_yield+&40, and a copy of the pattern in the test's own code),
    left with the program in `NativeSupport$LeaveApps`. scan.c patches
    every unconditional MRS but `_swix`'s flags-only one (0.4x: only NZCV
    kept, right in any mode), so AIF programs with 5.0.3.19's
    pthread_yield (OpenTTD, RiSH: nsscan) had it patched already.
  - AIF programs as 0.56: 115 words in new code (RPCEmu 38, RiSH 40,
    NetSurf 36, BASIC's assembler 1, Squash 0).
  - QEMU 10.2 beta3-test3: `qemu-i386 --version` and its Choices window
    (Front, static) start, 53 and 51 words; a PC with no discs and
    `QEMU$MWC 1` runs SeaBIOS to "No bootable device". That it didn't
    crash in a VM, where an A72 returns USR from MRS anyway, proves
    little: the change is that its UnixLib's MRS is now NativeSupport's.
    Mesa's gpuprobe (42 words) and Octave 11.3 (51 words; its console
    and Study windows) start.
  - **The cost:** patched MRS in application space is a UDF, so each one
    run is a signal (as in AIF programs; modules get a branch to a stub).
    The busiest are UnixLib 5.0.3.19's big-lock mode test
    (`__ul_bkl_disable_slow`): about 230 a second in QEMU at the SeaBIOS
    prompt, about 4,000 a second in Octave sitting at its prompt (two
    sites); before 0.57 they ran raw, unpatched and wrong where the
    processor's mode bits aren't USR. Nothing else changed in the trap
    counts. UnixLib 5.0.3.20 reads the mode through the HAL instead, so
    rebuilt programs have neither the MRS nor the signals.
  - Not tried on a Pi or the Dev Kit.

### Programs left unpatched: NativeSupport 0.56, NativeSupport$LeaveApps and a Configure plug-in (27 Dec 2026; riscos-support 1.0.0109-1, riscos-harddisc 1.0.0089-1)

RPCEmu 2.0.0.98's emulated machine stopped at "Starting DHCP" on RISC OS
on Linux running natively (Chris Gransden, Windows Dev Kit 2023): RPCEmu
carries its guest modules as bytes in its !RunImage, and NativeSupport's
patching of the program's image at its start changed three words of the
guest's EtherRPCEm (MRS/MSR to UDF), so the guest's podule interrupt was
never acknowledged. The patching can't tell code from data; modules could
already be left alone (NativeSupport$Leave, 0.45), programs couldn't.

- **NativeSupport 0.56** (`modules/NativeSupport/progs.c`, new; `sync.c`):
  - `NativeSupport$LeaveApps`: comma-separated programs whose image is
    left unpatched when they start. Their privileged instructions still
    work, through the processor's traps (slower). Unset (or naming
    nothing that matches), nothing changes: the same words are patched.
  - A program is known by the command that started it. FileSwitch copies
    the command to the environment string (StartUpTheApplication) before
    it loads the file and synchronises it, so at the synchronisation of
    the image at &8000 OS_GetEnv's first word is the file as it was run
    (`<Obey$Dir>.!RunImage` from an Obey file: expanded with OS_GSTrans).
    *Run, the Filer, Wimp_StartTask and UnixLib's child programs all get
    there. A name matches, without regard to case and with or without
    a leading `!`: the nearest application directory around the file
    (`!RPCEmu` or `RPCEmu` for `...!RPCEmu.!RunImage`), the file's leaf
    name, the directory holding it, or, for a name with `.` or `:`, the
    end of the file name from a `.` or `:`. Empty names and spaces are
    ignored, so `Set NativeSupport$LeaveApps <NativeSupport$LeaveApps>,!X`
    works with the variable unset.
  - Left with it: the start's synchronisations (FileSwitch makes two, one
    each side of Service_UKCompression: one start, by OS_GetEnv's start
    time), a squeezed program's late patching once unsqueezed, and the
    program's later synchronisations of parts of its own image (found by
    the same command).
  - `*NativeSupport Programs` (and the end of `*NativeSupport`): the last
    16 programs started, the words patched in each start or "left
    unpatched", how many times started, the command; "Programs left
    unpatched (NativeSupport$LeaveApps)". With NativeSupport$Debug
    (HardDisc4.NativeDebug) each start is logged as `ns-prog patched
    <words> <name> <file>`; a program left is always logged (`ns-prog
    left (NativeSupport$LeaveApps) <name> <file>`).
- **NativeBoot** (riscos-support's `/opt/riscos/NativeBoot`, now in the
  tree as `modules/NativeSupport/NativeBoot,feb`) runs
  `HardDisc4.!Boot.Choices.NativeSupport.LeaveApps` if it's there, before
  NativeSupport is loaded and before !Boot, so the list is in force from
  the first program.
- **NativeSupport** in Configure (`harddisc/extras/!NativeApps`,
  riscos-harddisc): a plug-in in BASIC, as Linux network. A list of the
  programs left (up to 10); Add (an application or program dragged in, a
  `!RunImage` adding its application, or a name typed); Remove; a note
  that they run more slowly if they use privileged instructions often;
  the last programs started from `*NativeSupport Programs` (refreshed
  every 3 seconds). Set saves `<Choices$Write>.NativeSupport.LeaveApps`
  (an Obey file setting the variable) and sets the variable at once,
  keeping names programs added themselves (shown on its note line);
  Adjust keeps the window open, Adjust on Cancel puts back the list as
  saved. Its icon is the owner's artwork (`harddisc/extras/NativeApps-icon`,
  made into sprites by Strada's mksprites.py, 32bpp with alpha masks).
- **Tested** in the native test VM (qemu-system-aarch64 Cortex-A72, ROL
  natively, RISC OS 5.31-58, released RPCEmu 2.0.0.98 !RunImage):
  - Variable unset: the patch counts are 0.55's (115 words in new code:
    RPCEmu 38, RiSH 40, NetSurf 36 (squeezed), BASIC's assembler 1,
    Squash 0), and the guest still hangs at DHCP.
  - `!RPCEmu` in the list (Choices file, read by NativeBoot): RPCEmu left
    unpatched (`ns-prog left`), the guest gets its lease (100.103.82.236),
    pings the gateway 3/3; taken out again in the plug-in and restarted:
    `ns-prog patched 38 !RPCEmu` and the hang is back.
  - The plug-in from Configure: added by typing and by dragging !RPCEmu,
    removed, Set (Select and Adjust), Cancel (Adjust), emptied; the list
    and the variable after a restart; a program's own
    `If "<X$NSLeft>"="" Then Set NativeSupport$LeaveApps <NativeSupport$LeaveApps>,!X`
    run twice adds it once, and Set keeps it.
  - `make nsscan-check` doesn't build (tools/nsscan.c lacks
    SETCPSR_*_UNSTACK and ns.psr_ok since 0.4x), with or without this
    change. Not tried on a Pi or the Dev Kit.

### Aemulor runs: NativeSupport 0.55, MemMapEntries 0.06, RISC OS 5.31-58 (27 Dec 2026; riscos-support 1.0.0108-1, riscos-harddisc 1.0.0088-1, riscos-rom 5.31-58)

Aemulor Pro 2.55 (Cortex-A72 build) starts on ROL and runs TechWriter
7.11 under QEMU. Aemulor itself is unchanged. With 0.54 (below) its
module started; these are what it needed next (traced with a debug
module on the SWI vector, not kept).

- **NativeSupport 0.55**
  - OS_Memory 0 for an address with nothing mapped (mincore fails) gives
    error &FC "Bad address", as the kernel's MemoryConvert does natively.
    Aemulor asks about address 0 and took the page number it got as
    something to unmap.
  - 26-bit code is left unpatched: an AIF image whose header's address
    mode isn't 32, and whatever Aemulor synchronises itself (the 26-bit
    modules in its RMA). Patched, their MRS/MSR went to veneers that push
    on the current stack, and a 26-bit task in SYS mode has sp = 0: the
    veneer aborted, Aemulor's abort handler aborted again, and the ABT
    stack ran out (the desktop hung at TechWriter's first start). Left,
    they trap and are emulated from the signal, on Linux's stack.
    `NativeSupport$Patch26` set brings back the old way. *NativeSupport:
    "26-bit code synchronised, left for Aemulor (traps)".
  - For RISC OS before 5.31-58 only (a rolled-back or not yet updated
    ROM; OS_Byte 0's version string decides, once): ranges wholly inside
    a dynamic area below 512MB are valid (Service_ValidateAddress, and
    OS_Memory 24 answered &FF). 5.31-58's kernel checks them itself with
    their real access, so it is left to it there.
  - OS_DynamicArea 26 with r1 = 0 is answered here (the limit from
    OS_ReadDynamicArea -1). Up to 5.31-57 the kernel set the limit to 0
    on that "read"; 5.31-58 gives the same answer, so this stays for older
    ROMs and changes nothing with the new one.
- **MemMapEntries 0.06**: OS_SetMemMapEntries changing only a page's
  protection level (address unchanged) is allowed anywhere (Aemulor sets
  level 1 on 20 pages of its stacks); application space, which the module
  won't move pages of, ends at its current maximum (OS_ReadDynamicArea -1,
  not OS_DynamicArea 26, 0) instead of always at &20000000: Aemulor
  lowers it to 28MB and has its own dynamic areas above.
- **RISC OS 5.31-58** (`riscos-5.31-source`): OS_DynamicArea 26 with 0
  reads the limit without changing it, refuses a limit below what
  application space holds or above 512MB, as natively; OS_Memory 24 and
  OS_ValidateAddress check ranges in address order, so dynamic areas
  below the kernel's workspace and zero page are valid. See its CHANGELOG.
- **Tested** under QEMU (Cortex-A72, 4 cores): Aemulor's module loads
  (`*Modules26`: ABCLibrary, SharedCLibrary, IRQUtils, BASIC), its desktop
  part, TechWriter on the icon bar, a document opened and typed into
  (lower and upper case); with 5.31-58 and with 5.31-46. Two limits:
  started immediately after `RMLoad` (before Aemulor's set-up callbacks
  have finished), TechWriter hangs the desktop in Aemulor's abort handler
  (also with the earlier test build); and once in three runs TechWriter
  stopped with an abort while typing (seen with the test build on
  5.31-46 too). `AemuExecute BASIC` still aborts. Without Aemulor:
  desktop, Edit, Paint, Draw, BASIC, Wimp slots up to 60MB, `memmap.bas`
  ("memmap ok"), LanManFS 3 copies byte-identical; `make check` 59
  passed as before (`system` fails with this tree's modules and with
  0.53 alike; three XPASS from the newer UnixLib). Photodesk not re-run:
  no copy of it is on the test machines here. Not yet on a Pi.

### NativeSupport 0.54: a start-up that reads its own code (26 Dec 2026; not released on its own: in riscos-support 1.0.0108-1 with 0.55)

Aemulor Pro 2.55 (the Cortex-A72 build) stopped in its module's start-up
with "Undefined instruction", at an STRHS in the loop that clears its RMA.
Its start-up decrypts the module in place and uses its own code as part
of the key: each word decrypted at offset A is XORed with the word at
A + &C9C, already decrypted or, near the top, the start-up code itself.
NativeSupport's Service_ModulePreInit patching had changed 7 words of that
code (3 MRS and 4 MSR CPSR_c, made branches to stubs), so every word on a
chain &C9C apart below each came out XORed with (original ^ patched): 905
wrong words. Its own check compares words the same distance apart, so a
changed word cancels out and it can't see it. (Proven by emulating the
start-up in unicorn with NativeSupport's exact stubs: the two wrong words
seen came out exactly, with the other 903.)

- **selfread.c** (new; included in native.c): at PreInit, for a start-up
  known by its title, init offset and the FNV-1a hash of its unpatched
  words (one entry: Aemulor 2.55 A72), only the start-up is patched (the
  still-encrypted body would decrypt wrongly) and each changed word is
  recorded. At the start-up's own OS_SynchroniseCodeAreas (after it has
  moved itself; not the kernel's sync of the still-encrypted module), each
  chain is XORed back, then the body is patched as any module's. Nothing
  of Aemulor's is in the module: a title, a hash and four constants.
- `*NativeSupport`: "Start-ups that read their own code, put right
  (Aemulor)". Other modules are unaffected (the counter stays 0).
- Tested: the real selfread.c built for ARM and run under qemu-arm on the
  start-up (`fault-selfread`, 7 sites, 904+1 words put right, 0 words
  different from an unpatched run, with and without
  `NativeSupport$NoStubs`); under QEMU with 0.55's further changes,
  Aemulor's module starts (see 0.55).

### The screen at start-up, and real screens on PCs (23 Dec 2026; riscos-support 1.0.0107-1; RISCOSonLinux issue 5, from Rad Restoration)

- **A window resized while RISC OS starts is followed.** rol-fb began
  listening for Linux's display hotplug events at its first check, two
  seconds after RISC OS started, so a window resized before then went
  unnoticed and the desktop came up at the old size, scaled into the
  bigger window. It now listens from the start, and its first check asks
  the displays afresh. Tested in a resizable QEMU (GTK) window, resized
  before Linux started, as rol-fb wrote the start-up mode, and during
  RISC OS's start-up modes: the desktop came up at the window's size each
  time (before: at 640 x 480, scaled).
- **No more jumps at start-up.** In a window, the display was set to each
  of RISC OS's start-up modes in turn (640 x 256, then 640 x 480, then the
  desktop's), so the window jumped. Until the desktop starts (SocketKVM's
  Resize task says so), those modes are now scaled into the window, and
  the window follows RISC OS's modes from then on (after 60 seconds
  without a desktop, it follows anyway).
- **A PC's or Pinebook's own screen is a real monitor.** Only a Pi or the
  Dev Kit was; anything else was taken for a virtual machine's window,
  given made-up timings for each RISC OS mode, and Configure had no list
  of the screen's own modes. Now a virtual GPU (virtio, Bochs, QXL, VMware,
  Cirrus, VirtualBox, Hyper-V) means a window and anything else a real
  screen: its own modes are listed, others are scaled to fit.
  `/riscos/real-monitor` saying `on` or `off` overrides the choice.
- **The screen's own resolution is marked "(Default)"** in Display
  Manager's and Configure's lists, so it can be found again after choosing
  another (Rad Restoration's suggestion).

### Memory over 4GB (23 Dec 2026; riscos-rom 5.31-48, riscos-support 1.0.0106-1)

- **RISC OS shows and uses all of the memory Linux has free for it**, not
  at most 4095MB: on an 8GB Pi, most of the 8GB. init (`set_ram_size`) passes
  up to 64GB as `ROL_RAMSIZE_MB`, and RISC OS 5.31-48 takes it (an older
  ROM stops at 4095MB itself, so the two can be updated in either order).
  RISC OS counts memory in pages, so `*Fx 0` and the Task Manager show it
  all; calls that answer in bytes stop at 2GB, as on an 8GB Pi with RISC OS
  Open's ROM. It can all be used, because each Wimp task's memory and each
  memory pool is its own Linux memory file, mapped in only while in use;
  one program still has RISC OS's 4GB of addresses.
- RISC OS 5.31-48 also gives a removed memory pool's pages back to the free
  pool (they were lost from the Task Manager's Free for good, though Linux
  had the memory back), lets one pool reach just under 4GB (2GB before),
  and keeps a dynamic area asked for with a maximum near 4GB from being
  made with no address space. See the ROM's CHANGELOG
  (`riscos-5.31-source`).
- riscos-support 1.0.0106-1 is also the first package with pull request
  #1's init and rol-snd changes (the console from the command line, the DMI
  model, `/riscos/ramsize`, waiting for rol-snd's lists, the HDA mixer).
- Tested under QEMU: 5586MB on a 6GB machine, 4608MB written across three
  pools held at once, Free back afterwards; a 3GB machine as before.

### x86-64 groundwork, from pull request #1; 21 Dec 2026)

radrestoration's work towards an x86-64 (PC and VM) image, merged:

- **Building for x86-64:** `make fe ARCH=x86_64` builds the Linux-side
  programs with the host's gcc (`make fe` alone: arm64, as before);
  `wifi/build.sh` and `images/kernel-modules.sh` take `ARCH`;
  `STATIC=1 qemu/build.sh` makes a static `qemu-arm-riscos-static` (the
  image has no glibc for it); a patch for glibc 2.41's `struct sched_attr`;
  QEMU's plug-ins left out (none is used); the module Makefile's pattern
  rules named exactly (Ubuntu 26.04's make took them for others).
- **The kernel:** `kernel/x86_64-7.2` (`x86_64_defconfig` plus `fragment`,
  then the modules, by `mkconfig.sh`), LOCALVERSION -rolx64, its command
  line built in.
- **The image:** `images/mkimage-x86_64.sh` (Debian 13 amd64 slim, made in a
  user namespace, no root) and `make image-x86_64` / `make run-x86_64`. It
  needs riscos-rolpkg with amd64 packages, which aren't published yet.
- **init** (every machine): the serial console is the kernel command line's
  (`rol.console=`, or its last `console=tty...` where there's no ttyAMA0),
  not always the Pi's ttyAMA0; on a machine without a device tree the
  model is the DMI vendor and product name; `/riscos/ramsize` (a number of
  MB) sets RISC OS's memory instead of the size worked out from Linux's;
  and RISC OS starts once rol-snd has written its lists of sound cards and
  rates afresh (up to 3 seconds), so it no longer starts with the previous
  start's lists, or none.
- **rol-cmd** (x86-64 only, `-DROL_BUILTIN_CRYPT`): checks and sets the root
  password with libcrypt where there's no perl.
- **rol-snd:** Intel HD Audio's outputs switched on and at about three
  quarters (they start off and silent, and there's no alsactl to restore
  them).
- **Added to it here:**
  - The x86-64 kernel has nftables and TUN, as the other three now have, so
    the firewall, the VPN and its kill switch work there too (fragment and
    config; the config checked stable through olddefconfig on mainline v7.2).
  - rol-cmd's own password setting takes /etc/shadow's lock (lckpwdf, as
    passwd and chpasswd do) and keeps the file's owner, group and mode
    (Debian's root:shadow 0640; it was made root-only). Checked with a
    built copy against a throwaway /etc/shadow: set, then the right and a
    wrong password; owner, group and mode kept.
  - mkimage-x86_64.sh's default RISC OS is 5.31-47.
  - README (Building) and this entry.
- **Built:** `make fe` for arm64 and x86_64. Not run here on a Pi or a PC:
  the start-up wait for rol-snd is the one change every machine gets.

### basicvfp/fetch.sh on a clean checkout (21 Dec 2026)

GitHub's CI failed at "basicvfp/fetch.sh: line 23: out/pirom/modules.list:
No such file or directory": the script wrote its list of modules before
making out/pirom, which only mattered where the folder wasn't there yet (a
fresh runner whose BASICVFP cache had expired). It now makes the folder
first. Checked with an empty output folder.

With that fixed, the run reached the tests and 13 failed: `rom/ROM` still
pinned Timothy Baldwin's prebuilt 5.29 ROM, and those tests check what
5.31 fixed (IXFS's big files, free space and disc name, the RAM disc,
*IXRun, the HAL counter, sockets, file types by extension). `rom/ROM` now
pins RISC OS 5.31-47, the riscos-rom package's, attached to the GitHub
release rom-5.31-47 (`RISCOS-5.31-47.IMG`). With it 75 of the 76 pass; the
last, ramdisc, wrote its first file to `IXFS:$.riscos.HardDisc4`, which is
there on the images and the build machine but not on a CI runner. It now
uses `IXFS:$.tmp`, as the other IXFS tests do, and says so if it can't
make the file.

### A firewall and a VPN, from Configure (21 Dec 2026; riscos-support 1.0.0105-1, riscos-harddisc 1.0.0086-1, riscos-kernel-generic 7.2.0-11, riscos-kernel-wdk2023 7.2.0-8, riscos-kernel-pi 6.6.78-20)

Chris asked for Configure plug-ins to manage Linux's firewall, coming in and
going out (UFW or nftables), and a VPN (he uses NordVPN: it stops his 5G
broadband being throttled, and adds to ROL's security). The owner chose
OpenVPN for the VPN (NordVPN's .ovpn files with its service credentials), a
simple firewall with an advanced option, and Debian's own nftables and
openvpn.

- **Kernels:** all three gain nftables (NF_TABLES with inet, IPv4 and IPv6
  where the kernel has IPv6, ct, log, limit, reject, fib); the Pi's also
  conntrack and TUN, which it lacked. Built in, as the rest of netfilter is.
  LOCALVERSION -rol11 (generic), -rol8 (Dev Kit), -v8-rol20 (Pi); nothing
  else in the configurations changes. The built-in firmware is cut out of
  the released kernels (-rol10, -v8-rol19) byte for byte by
  `images/kernel-firmware.py`, which reads the kernel's own table of it.
- **rol-netd** (riscos-support) does both, from files RISC OS writes in
  `/riscos/net`:
  - `firewall`: the settings, made into the nftables table `rol` (inet, or
    ip on a kernel without IPv6) and replaced whole whenever they change:
    coming in, block unless let in (ShareFS, LanMan, web, VNC, SSH, FTP) or
    let everything in; going out, let everything out or only what's let out
    (web, email, news, FTP, ShareFS, LanMan, NTP; name servers, DHCP and
    root's own traffic always go: it's about RISC OS, which runs as
    "riscos"); pings, the local network, logging; and up to 16 rules of
    the user's own (way, action, protocol, ports, address), checked first.
    Only digits, address characters and fixed words reach nft. Advanced
    users' own nftables file, `firewall.nft`, is included as it is; if it
    has a mistake the rest still goes in, and the status says where.
  - `vpn`: an OpenVPN profile from `vpnprofiles/` and the service user name
    and password. OpenVPN (Debian's) runs as root with a copy of the profile
    without the lines that would run programs or load plug-ins (up, down,
    plugin, script-security and the like: RISC OS's user writes the
    profiles), `--script-security 1`, `--auth-retry none`, its log in
    `/run/rol-vpn/log`; the password goes in a file only root can read,
    deleted when OpenVPN stops. Its log gives the state, the server, the
    address and the pushed name servers, which then replace the network's
    (`/etc/resolv.conf` and the status's `dns=`, so NetWatch gives them to
    RISC OS's Resolver) while it's connected. Restarted 15 s after it stops
    (60 s after a failure), not after a refused password.
  - **The kill switch** is a second output chain (so the firewall's own
    rules still apply): only OpenVPN's packets (marked 0x524f4c), the tunnel,
    root's name look-ups and DHCP leave, and optionally the local network,
    though not its name server unless the VPN gives none. In force while the
    VPN is turned on, connected or not.
  - `fwstatus`, `vpnstatus`; the request `fwdump` writes `nft list ruleset`
    to `fwrules`.
- **Linux firewall** and **Linux VPN** (`harddisc/extras/!LinuxFW`,
  `!LinuxVPN`, riscos-harddisc): Configure plug-ins in BASIC, as Linux
  network. The firewall's window has the simple settings, an advanced table
  (six rules), "Edit nftables rules..." and "Rules in use...". The VPN's
  takes an .ovpn file dragged to it (kept in `vpnprofiles`; Choose... picks
  one), the user name and password, the kill switch and the local network.
  Icons drawn by `mkfwvpn.py`.
- **nftables and openvpn** (Debian's) are installed by Updates once, just
  after riscos-support 1.0.0105-1 (its rol-info, as riscos-print is), with
  `--no-install-recommends`: openvpn recommends easy-rsa, which recommends
  a chain ending in pcscd, polkitd and elogind. Until then the plug-ins say
  they aren't installed.
- **Tested:**
  - In network namespaces with OpenVPN client and server: every simple
    setting, rules, firewall.nft (good, bad, turned off: its tables go), the
    VPN connecting, its name servers, a refused password, the kill switch
    with the server stopped and with OpenVPN killed (nothing of RISC OS's
    user leaves; the local network as chosen), and a profile with
    `script-security 2` and `up` (stripped: nothing ran). The inet ruleset
    with every option checked by `nft -c`.
  - Under QEMU (UTM-like, 7.2.0-rol11, RISC OS 5.31-47): both plug-ins from
    Configure; a profile dragged in; connected to an OpenVPN server on the
    host with its name servers shown; RISC OS's own TCP connections blocked
    and let through as set (a rule blocking port 25; the kill switch without
    the local network blocking the host). With the old kernel the firewall
    says the kernel has no nftables, and the VPN still connects.
  - The Pi kernel under QEMU as a Raspberry Pi 3: RISC OS on Linux started,
    the firewall went in (table ip) and logged what it blocked; TUN is
    there. Not tried on a Pi, the Dev Kit (its kernel is built only), or
    with NordVPN's own servers.

### 2, 4 and 16 colour screen modes, and the classic screen sizes (21 Dec 2026; riscos-support 1.0.0104-1, riscos-harddisc 1.0.0085-1, with RISC OS 5.31-46)

John (acorndave, Pinebook Pro): 6502Em's BBC emulation ran and made sound
but showed nothing. Looking into it: asked for any mode in 1, 2 or 4 bits a
pixel, RISC OS on Linux said "Screen mode not available" (5.31-45), as
SocketKVM offered only 8, 16 and 32 bits a pixel; and MODE 0 to 2 and the
other old numbered modes came out as 640 x 480 in 256 colours, as there was
no 640 x 256 mode either. Old games and emulators use these, and RISC OS
offers them on other machines. (6502Em itself isn't tried: it needs BBC
ROM images, which it doesn't come with, so this may or may not be all it
needed.)

- **rol-fb** (riscos-support): draws 1, 2 and 4 bit a pixel screens through
  the palette (the leftmost pixel in a byte's low bits, as RISC OS has it),
  and says so with front end version 4. The changed-area tracking works in
  bytes and turns them into pixels for any depth.
- **SocketKVM** (RISC OS 5.31-46): offers 2, 4 and 16 colour formats, and
  accepts those modes only from a front end of version 4 or later (older
  ones can't draw them).
- **Screen sizes:** the UTM monitor definition (riscos-harddisc) has 320 x
  256, 640 x 256, 640 x 500 and 640 x 512 too; rol-fb's own one for a real
  monitor (a Pi) adds the same sizes and 640 x 480 to 1280 x 1024 where Linux
  lists fewer, up to the monitor's own size. Each is scaled to fit the
  screen, as other modes are.
- **Tested** (QEMU, 5.31-46): MODE 0, 1 and 2 in 2, 4 and 16 colours with
  the right colours, at 640 x 256 and 320 x 256; OS_ScreenMode for 640 x 512
  in 1, 2, 4 and 8 bits a pixel; the desktop as before. rol-fb's monitor
  definition for a real monitor was not tried on a Pi.

### Sound: every Linux sound card a RISC OS controller, by its own name and rates, as it comes and goes (15 Dec 2026; riscos-support 1.0.0103-1, riscos-harddisc 1.0.0083-1: rol-snd, LinuxAudio 0.12)

Chris Gransden, Windows Dev Kit 2023 with USB sound devices (Behringer
UCA222, Sound Blaster Play! 4, Cambridge Audio DacMagic Plus): Configure's
Sound > Hardware settings > Controller offered one entry, "RISC OS for Linux
sound (to the Linux host)", with a fixed list of rates whatever the device;
he asked for the devices to be hot-pluggable, chosen from a list, named as
*USBDevices names them; and the DacMagic Plus played nothing.

- **rol-snd** (riscos-support):
  - A second thread looks at Linux's sound cards each second and lists the
    ones that play in `/riscos/sound/cards`: a location (8 hex digits,
    `&41xxxxxx`, from the card's USB ids and name, so the same each time it's
    plugged in; a second one of the same kind gets its own), the rates it
    plays (Hz), a tab and its name (a USB device's own: "Cambridge Audio USB
    Audio 2.0"). Cards and their rates are logged as they come and go.
  - The FIFO header can now be "RSNC" (16 bytes: also the location RISC OS
    chose; 0 for the automatic choice). "RSND" still works (an older
    LinuxAudio: the automatic choice, as before).
  - **24 and 32-bit cards:** the formats tried are 16-bit, then 32-bit,
    24-bit in 3 bytes, 24-bit in 4, then IEC958; the samples are widened
    (`widen`, unit-tested). The DacMagic Plus takes 24-bit only, so it had
    nothing it could open. The rates probe tries every format.
  - A card RISC OS chose that isn't there: "isn't there", once, and the
    sound is dropped at its pace; open failures for a card just taken out
    are logged once.
- **init:** the list goes into LOGS as `sound-controllers.txt`.
- **LinuxAudio 0.12** (riscos-harddisc): besides "Automatic: the best Linux
  sound device" (the controller there was, renamed; its ID unchanged), a HAL
  audio controller for each line of `/riscos/sound/cards`, with the card's
  name as its description and its own rates. Looked at each second (also
  with sound off, from the ticker's callback): a card plugged in is added
  (OS_Hardware 2), one taken out removed (3), as SoundDMA expects of
  hardware that comes and goes: Configure lists them all, Sound_SelectDefault
  Controller and *Audio <ID> choose one (IDs `SoundDMA#HAL_7F00_41xxxxxx`),
  taking the chosen one out turns sound off, and plugging it back in starts
  it again (SoundDMA starts the next device it's told about when it has
  none). The header names the active controller. Without the list (an older
  rol-snd): Automatic only, "RSND". *LinuxAudio lists the controllers.
- **Tested under QEMU** (the 1.0.0098 image, NativeSupport 0.53; two QEMU
  usb-audio devices, the second plugged and unplugged with QMP, each
  recording its USB traffic): SndTest (from the desktop boot) listed
  Automatic (8 rates) and "QEMU USB Audio" (48000); chose it (rol-snd
  "RISC OS chose sound card &41A91C5A", played at 48 kHz, the tone heard in
  its log); the second appeared as its own controller (&41E09613); chose
  it: it played (its USB traffic grew within 2 s); taken out: its controller
  went and SoundDMA turned sound off; plugged back in: the same ID, and it
  played again within 4 s without being chosen; Automatic chosen: back to
  rol-snd's own choice. Found by the test and fixed: the last rate before
  the name was dropped (a one-rate card wasn't offered).
- Not tried: a 24-bit-only card (QEMU's takes 16-bit only).

### MSR CPSR without a signal (14 Dec 2026; riscos-support 1.0.0102-1, NativeSupport 0.53)

RoWin: while a Quake 3 level loaded, *NativeSupport counted 1.3 million PSR
instructions in 81 seconds, 1.23 million of them one site, `MSR CPSR_fsxc,
r8` at ARMEABISupport+&2B8 (up to 50,000 a second): a signal, the handler
and a sigreturn each, about 8% of the loading time. MRS CPSR already had a
stub; MSR CPSR now has one too.

- **The stub** (scan.c msr_stub), 7 words like an MRS stub and in the same
  area (sync.c finds both at their 28-byte places and can put the original
  back): `push {r0-r3, ip, lr}`, the new PSR in r1 (`and r1, Rm, #&DF` for
  CPSR_c; `mov r1, #imm` + `bic #&20` for CPSR_c, #imm; `bic r1, Rm, #&FF00`
  + `bic #&20` for CPSR_fsxc, as psr.c), then `add lr, pc, #0; ldr pc,
  [pc, #-4]` to the port's SetCPSR_c_unstack or SetCPSR_fs_unstack, and `b`
  back. That is the call the emulation fakes in the signal frame, and the
  one the port's own PVOps code makes: the routine switches the banked sp
  and lr, keeps user mode's mode byte, delivers an interrupt that clearing
  I lets in, and restores r0-r3, ip and lr; the flags are kept (nothing in
  the stub sets them).
- Only for code in reach of the RMA stub area (RMA modules, as for MRS);
  the ROM's emulated modules (sound, MbufManager) and application space
  still trap. Other field masks and MSR SPSR trap as before.
- *NativeSupport: "MSR done without a signal (sites)". Off with
  `NativeSupport$NoStubs` or `NativeSupport$NoMSRStubs` (set before it
  loads), for comparison.
- **Tested under QEMU** (Cortex-A72, the 1.0.0098 image, MSRTest from
  NativeBoot): code assembled in the RMA, called from user mode, entering
  SVC: CPSR_fsxc with I set, CPSR_c #&DF (SYS, sp = the user sp), back to
  SVC, flags Z and C set through fsxc, an MSRNE not taken, fsxc restoring
  the start, CPSR_c #&10 back to user mode with the user sp: all as
  emulated. 20,000 `MSR CPSR_fsxc` in the RMA took 0.5 us each against 22 us
  through the trap (the same loop in application space) under emulation.
  18 MSR sites stubbed by the desktop; it started normally.

### MbufManager on a Pi 5: LanManFS's server list (14 Dec 2026; riscos-support 1.0.0101-1, NativeSupport 0.52)

David Pitt, Pi 5, LanManFS 3.01: opening the server list from the icon bar
gave "Internal error, no stack for trap handler: Internal error: undefined
instruction at &20ACECC8", then the same at &20ACEF30.

- Both addresses are in the ROM's MbufManager (+&914, +&B7C): the end of
  two of its entry points, which clients such as LanManFS call directly:
  `mrs lr, CPSR; tst lr, #&1C; popne {pc}; ldm sp!, {pc}^`. That is ANT's
  26/32-bit test; the LDM ^ is the 26-bit way back.
- NativeSupport left the ROM's modules unpatched apart from the sound
  modules, so the MRS read the processor's own mode, which at EL0 the
  architecture leaves UNKNOWN. On a Pi 4 (and QEMU) it reads user mode
  (&10) and the test passes; the Pi 5's Cortex-A76 evidently gives none,
  so the LDM ^ ran, undefined at EL0. 44 places in MbufManager do this; no
  other ROM module does (a scan of 5.31-39).
- **NativeSupport 0.52:** MbufManager is patched like the sound modules
  (106 instructions: its MRS read the vcpu's mode, and its MSR CPSR_c,
  which turned interrupts off around its lists and were ignored at EL0,
  are done too).
- Tested under QEMU (Cortex-A72, the 1.0.0098 image with 0.52): a session
  opened, 200 alloc/free pairs from user mode, an alloc from SVC mode
  returning in SVC with interrupts back on; 154 ROM instructions patched
  (48 sound, 106 MbufManager). nsscan: all 106 are code; its 22 cases
  pass. The Pi 5 behaviour can't be reproduced here (QEMU gives the mode).

### One network name that follows the interface: "rol0" (11 Dec 2026; riscos-support 1.0.0100-1, riscos-rom 5.31-37)

The owner asked to fix 1.0.0099's limitation: Inet$EtherType named the
interface in use at start, so after a move (Wi-Fi to a cable) a program
that started later (LanManFS) asked for the old one.

- **rol-netd (altname_move):** the interface in use gets Linux's
  alternative name "rol0" (rtnetlink RTM_NEWLINKPROP/RTM_DELLINKPROP,
  IFLA_PROP_LIST/IFLA_ALT_IFNAME), taken from the old one and given to the
  new one whenever rol-netd moves, and checked every 2 s (an adapter
  unplugged and back). A failure is logged once and tried again when
  something changes.
- **init:** Inet$EtherType is "rol0" (the interface's own name if rol-netd
  couldn't give it), so like a native driver's name it doesn't change.
- **riscos-rom 5.31-37 (LinuxInternet):** Linux finds an interface by an
  alternative name, but its address calls (SIOCGIFADDR and the rest) match
  the address's label, the interface's own name, and fail; RISC OS's
  Internet now asks those again by the own name. riscos-support 1.0.0100-1
  depends on riscos-rom >= 5.31-37 for this.
- **Tested** (QEMU, two network cards: QEMU's own network on eth0, a tap
  to a host with a NetBIOS name responder and Impacket's SMB server on
  eth1; manual address): started on eth0 with eth1's link off,
  Inet$EtherType "rol0"; eth0's link off and eth1's on; then LanManFS 2.70
  loaded: `*LMInfo` "Driver name : rol0", its name registered and WINPC
  looked up on eth1's network and answered, and the connection to it
  opened. Checked first that Linux 6.18 refuses SIOCGIFADDR by an
  alternative name (EADDRNOTAVAIL) and answers SIOCGIFINDEX by it.
- LanManFS still keeps the address it started with for its own name (as on
  native when the address changes) until it's restarted.

### LanManFS finds servers (11 Dec 2026; riscos-support 1.0.0099-1)

George (email): Omni/LanManFS (Steve Revill's SMB2 beta) says "server
can't be found" under RISC OS on Linux with the server details that work
on his native CM4.

- **Two causes, both in how RISC OS's network looked to LanManFS:**
  - LanManFS asks for its address by the interface name in
    Inet$EtherType, or with none, the first DCI driver to start; neither
    exists here, so it asked for "_default_", Linux had no such interface,
    and its NetBIOS over IP never started (`*LMInfo`: "Driver name :
    _default_"; no name query ever sent).
  - It then binds UDP port 137 (the NetBIOS name service); Linux keeps
    ports below 1024 for root, and RISC OS runs as "riscos".
- **init (images/fe/init.c, network_up):** writes 0 to
  /proc/sys/net/ipv4/ip_unprivileged_port_start (RISC OS has no
  privileged ports), and passes the interface rol-netd is using
  (status `interface=`) as RISC_OS_Inet_EtherType, so Inet$EtherType is
  set as InetSetup sets it on native RISC OS.
- **Tested** (QEMU, the 1.0.0098 generic image, a tap network to a host
  running a NetBIOS name responder for "WINPC" and Impacket's SMB server
  on port 139; LanManFS 2.70 from !Omni): before, Inet$EtherType unset,
  `*LMInfo` "_default_", `*LMConnect` "Bad parameters" with no name query
  on the wire; after, Inet$EtherType eth0, `*LMInfo` eth0, LanManFS
  registers its name, looks up WINPC, gets the answer and opens TCP 139
  to it (Impacket's own NetBIOS session handling then ends it: not tried
  against Windows). Not tried with the SMB2 beta.
- Still to do: Inet$EtherType is the interface at start; if rol-netd
  moves to another (a cable plugged in later), LanManFS keeps the old one
  until a restart.

### The Raspberry Pi 400's Wi-Fi (11 Dec 2026; riscos-kernel-pi 6.6.78-19)

Raik (ROOL forum, Pi 400): "A WiFi interface was not found ... works native
with 5.30". The Pi 400 (and the Compute Module 4) use the CYW43456; the Pi
kernel carried firmware only for the 43430, 43436 and 43455, and brcmfmac
is built in, so with no firmware there was no wlan0.

- **images/kernel-6.6-pi.config:** CONFIG_EXTRA_FIRMWARE gains
  brcm/brcmfmac43456-sdio.bin, .clm_blob and .txt, from Raspberry Pi's
  own Debian package (RPi-Distro firmware-nonfree, commit 5d2295b6,
  debian/added-firmware: sha256 ddf83f21..., 2dbd7d22..., 44e0bb32...;
  the Pi 400 and CM4 names are links to these), the source of the other
  Pi Wi-Fi firmware too. Debian's firmware-brcm80211 has no 43456 (it
  isn't in linux-firmware). The owner chose this source.
- **LOCALVERSION -v8-rol19**, otherwise the same configuration and tree as
  -rol18; built with `LOCALVERSION=` on make's command line (without it
  6.6 names itself 6.6.78-v8-rol19+).
- **Tested:** started under QEMU as a Raspberry Pi 3 (kernel, root
  mounted, init run); the image holds the 43456 files. Not tried on a Pi
  400 (it can't be emulated).

### Images 1.0.0098 (9 Dec 2026; RISC OS 5.31-36, riscos-support 1.0.0098-1, riscos-harddisc 1.0.0082-1)

The owner: "Produce new images for the other boards too" (after the
RockPro64 image), then to continue them after ROM 5.31-36.

- **Images:** generic, Dev Kit 2023, UTM ("RISC OS 1.0.0098.utm") and
  RockPro64 (the generic image with Debian's U-Boot, mkrockpro64.sh).
- **Roots:** 1.0.0093's (rootg93, rootw93) with riscos-rom 5.31-35,
  riscos-support 1.0.0098-1 and riscos-harddisc 1.0.0082-1 put in by
  `mkroot98.sh` (mkroot93's, which can now start from a root directory as
  well as an image), then `mkextras93.sh` (Debian's 11 updates since:
  libc6, OpenSSL, D-Bus), then riscos-rom 5.31-36 by preinstall.py. Disc
  images by mkgen93.sh / mkwdk93.sh unchanged; the UTM bundle from
  utm-config.plist.in (5.31-36).
- **READMEs:** 1.0.0098, 9 December, 5.31-36, "New in build 0098", the
  RockPro64's own image.
- **Tested (QEMU):** the generic image from AAVMF UEFI: desktop; RISC OS
  5.31-36, LinuxAudio 0.11, NativeSupport 0.51; the UTM qcow2 from UEFI:
  desktop, 5.31-36; the Dev Kit image with its own kernel on virt:
  desktop, 5.31-36. Nothing on real hardware.

### A RockPro64 image (9 Dec 2026; riscos-rockpro64.img.xz, with release 1.0.0093)

The owner: "add rockpro64 support"; a card image of its own (Debian's
U-Boot on the card), to be tried by a tester.

- **images/mkrockpro64.sh GENERIC.img U-BOOT-ROCKCHIP.deb OUT.img:** the
  generic image with `usr/lib/u-boot/rockpro64-rk3399/u-boot-rockchip.bin`
  from Debian's `u-boot-rockchip` (trixie, 2025.01-3+deb13u1, sha256
  5dade936...) written at sector 64, as Debian's README.Debian says. It
  checks that U-Boot ends before the first partition (sector 18718 against
  32768) and that the gap was empty. The image is otherwise byte for byte
  the generic one.
- **Why it should work:** the generic 7.2 kernel already has the RK3399's
  drivers (Rockchip VOP and dw-hdmi, dwmac, PCIe host and PHY, dw-mmc and
  arasan eMMC, inno USB2/Type-C PHYs, dwc3, RK808 PMIC, I2S/ES8316/simple
  card, pwm-fan, thermal); the Pinebook Pro (RK3399) runs the generic image.
  U-Boot boots EFI/BOOT/BOOTAA64.EFI with its own device tree.
- **Tested:** only that the result (sha256 of the image 4bebc8e2...) starts
  in QEMU as a UEFI machine as the generic image does, and the script
  reproduces it. Not run on a RockPro64.
- **riscos-rockpro64.img.xz** (1.0.0093's generic image; sha256
  8791d6dc...) joins release 1.0.0093; Updates brings it up to date.

### Every sample rate the sound card plays (9 Dec 2026; riscos-support 1.0.0098-1, riscos-harddisc 1.0.0082-1)

The owner: "support all sample rates supported by a sound card under Linux".

- **rol-snd** (`probe_rates`): with HW_REFINE (nothing set) it checks the
  chosen card for 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100,
  48000, 64000, 88200, 96000, 176400, 192000, 352800 and 384000 Hz, as
  16-bit stereo or IEC958 subframes, and writes the ones it takes to
  `/riscos/sound/rates` (only when they change; logged). It does this
  when it starts (before RISC OS, with the device opened O_NONBLOCK) and
  each time it opens a card. IEC958 channel status now names 176.4, 192,
  24 and 22.05 kHz too.
- **LinuxAudio 0.11:** the rate table it gives SoundDMA (the HAL audio
  device's) is its usual eight (8000-96000) plus the file's rates, sorted,
  at most 24, made when the module starts. The FIFO's pipe is 256K when a
  rate above 160 kHz is offered (50 ms at 384 kHz is 75K).
- A rate the card plays goes to it unresampled; others are resampled as
  before. A different card's rates are offered from RISC OS's next start.
- **Tested** (QEMU, virtio-sound-pci with an audiodev "none", the 1.0.0093
  image): /riscos/sound/rates "8000 11025 16000 22050 32000 44100 48000
  64000 88200 96000 176400 192000 384000"; Sound_SampleRate lists 13
  rates; at index 13 rol-snd logged "playing on card 0 ... at 384000 Hz
  (RISC OS: 384000 Hz)" and a SOUND reached it (peak 16302). Under TCG,
  *LinuxAudio counted 200 "too slow to keep up" at 384 kHz with SoundDMA's
  256-sample buffers (1,500 a second); not tried on hardware.

### A game controller's other drivers are taken off too (5 Dec 2026; riscos-support 1.0.0097-1)

Chris Gransden: a PlayStation 4 pad on the Dev Kit 2023 showed in
*USBDevices (rol-usbd's list of every USB device) but not in
*USBJoystick_List; the same pad works with USBJoystick 0.26 on native
RISC OS.

- **Cause (rol-usbd.c, release_controller):** only usbhid was unbound. A
  DualShock 4 is also a USB Audio device (headset socket): snd-usb-audio
  on interfaces 0-2, HID on 3. With snd-usb-audio left, release_controller
  returned 0 and the device was never given to RISC OS. Even given, it
  would have failed: USBJoystick (c/usb, usb_get_descriptor) asks for the
  HID report descriptor as GET_DESCRIPTOR, recipient interface, wIndex 0;
  through usbfs that claims interface 0, which fails while a kernel
  driver has it.
- **Change:** every driver on a game controller's interfaces is unbound
  (/sys/bus/usb/drivers/NAME/unbind), each one other than usbhid logged
  to the kernel log; the whole device is then RISC OS's, as on RISC OS
  itself. Which devices count as game controllers is unchanged.
- **Tested:** in a chroot with a mock sysfs (a DS4's layout: snd-usb-audio
  on 1-1:1.0-1.2, usbhid on 1-1:1.3, a gamepad input device): 1.0.0096's
  rol-usbd unbinds usbhid only and leaves the node root's; the new one
  unbinds all four, logs it and gives the node (uid 1000, 0660). USBJoystick
  0.26's source read: it opens devices#interface=N;endpoint=N;nopad;noblock
  and uses DeviceCall USBRequest, GetHandles, ClearStall and Service_USB 1,
  all in USBLinux. Not run with a real pad.

### The pointer above the desktop on the Dev Kit 2023 (5 Dec 2026; riscos-support 1.0.0096-1)

Chris Gransden: on the Windows Dev Kit 2023 only, the pointer vanished
after quitting a game (buttons and position still worked) until a
restart, and with a video from TubeSearch in Reel it showed only inside
Reel's window.

- **Cause (rol-fb.c):** since 1.0.0094-1 the pointer is the display's
  cursor plane. With an overlay open, ov_under puts the primary plane
  (the desktop) above the overlays: zpos OV_MAX, or 1. On msm (DPU) every
  plane's zpos starts at 0, ordered by id, so the cursor plane went under
  the desktop: it showed only where the desktop is see-through (the
  video's window), and the primary is never put back, so after a game the
  cursor stayed under it. The Pi (vc4) doesn't move its primary, and VMs
  have no zpos.
- **Change:** ov_find_planes notes the CRTC's cursor plane; cursor_on_top
  sets its zpos to the top of the property's range (unless immutable or
  already there) when the planes are found and after each ov_under
  (desk_setup's zpos on vc4 included). Logged: "rol-fb: cursor plane N:
  zpos M".
- **Tested:** QEMU (virtio-gpu, no zpos: nothing changes there; the
  1.0.0093 image boots to the desktop as before). Not run on a Dev Kit.

### Shared libraries' tables aren't patched (5 Dec 2026; NativeSupport 0.51, riscos-support 1.0.0095-1)

From riscos-mesa (handoff 2026-12-05), on Chris Gransden's report: every
program loading libMesaGPU 20.3.5-27 stopped on ROL (Pi 5, Dev Kit 2023)
with "Text relocation of data symbol '' found" at offset &E7F11BFC;
20.3.5-26 worked, and both worked on native RISC OS 5.

- **Cause (scan.c):** SOManager synchronises a library from its base (the
  ELF header) to the end of its read-execute segment, so the scan took in
  .hash, .dynsym, .dynstr, .rel.dyn and .rel.plt as well as the code.
  libMesaGPU 20.3.5-27's .rel.dyn has R_ARM_RELATIVE entries for
  &0125F000, &0125F004, &0125F008 and &0125F00C (&17 between them): each
  reads as MSREQ CPSR_sc with another such word two words away, which the
  veneer rule takes for code. One became a UDF site (&E7F11BFC is UDF
  #&11BC), and the loader checked base + &E7F11BFC against the data start.
  nsscan: 4 words in 20.3.5-27, none in 20.3.5-26.
- **Change:** patch_range starts after an ELF file's tables:
  elf_code_from reads the program headers (PT_LOAD from offset 0,
  PT_DYNAMIC), then the dynamic section (DT_REL/RELSZ, DT_JMPREL/PLTRELSZ,
  DT_STRTAB/STRSZ, DT_SYMTAB, DT_HASH, DT_GNU_HASH, DT_INIT; with safe_rd,
  as it is in the data segment, past the range synchronised), and skips
  from the header to the end of the last table, only if they all lie
  between the program headers and DT_INIT. .rodata after the code is still
  scanned, as before. `*NativeSupport`: "ELF files whose tables before the
  code were left". nsscan uses the same code (and its ELF segment note
  read e_shentsize as the number of program headers: fixed).
- **Tested:**
  - nsscan: libMesaGPU 20.3.5-27 4 words before, 0 after (the skip ends at
    &53700, .init); the other 249 programs, modules and libraries in the
    1.0.0093 image's HardDisc4 and MesaLibs -26/-27 give the same counts
    as before (25 ELF files skip their tables); nsscan's 22 cases pass.
  - QEMU (cortex-a72, the 1.0.0093 generic image, MesaLibs 20.3.5-27, a
    minimal !SharedLibs with -27's SOManager and loader): riscos-mesa's
    mixed gpu-glestest stopped with "Text relocation of data symbol ''
    found: MesaLibs:libMesaGPU/so/1 (offset 0xE7F105F2)" on 0.50; on
    0.51 the libraries loaded and it ran to its own check ("Needs the
    desktop", from the ShellCLI); `*NativeSupport` counted 4 ELF files.
  - Not run on a Pi, and `make check` not run here (the test bed's QEMU
    build isn't in this container).

### The pointer as the display's cursor on real hardware (2 Dec 2026; riscos-support 1.0.0094-1)

Egon Rath (ROOL forum, Pi 5 8GB): the pointer is "extremely jerky",
"updated at maximum 20 times per second", with two mice. David Pitt:
"very slightly jerky" on his Pi 4 and Pi 5.

- **Cause (rol-fb):** hwcur_ok was set only for virtio_gpu. Elsewhere the
  pointer was drawn into the picture, which redraw() refreshes every
  40 ms at best (25 frames a second), and less often when a big screen's
  copy takes longer. The position itself comes from RISC OS
  (C_POINTER_POS from SocketKVM's GraphicsV_UpdatePointer, the 50 Hz
  false VSync).
- **Change:** hwcur_ok for any DRM driver, unless /riscos/no-hw-pointer
  exists. A driver without a cursor fails the first DRM_IOCTL_MODE_CURSOR2
  (simpledrm: ENXIO), and the pointer is drawn as before. hwcur_shape
  returns -1 on EBUSY, EINTR or EAGAIN (a legacy cursor update while an
  overlay's atomic commit is under way), and hwcur_update tries again on
  the next loop, without turning the cursor off for good. Logged:
  "rol-fb: the pointer is the display's cursor (DRIVER)".
- **Tested (QEMU, the 1.0.0093 generic image with this rol-fb):**
  - virtio-gpu with only a USB mouse (relative, through RISC OS): the
    cursor; relative moves down to the icon bar and a click opened Apps.
  - ramfb (simpledrm): "no hardware cursor to hide (No such device or
    address)", the pointer drawn into the picture, and it moved by the
    relative counts sent.
  - **Not tried on a Pi** (vc4 on the Pi 4 and the Pi 5's HVS both list a
    cursor plane, zpos above the overlays).

### The Loader stays part of the RISC OS disc after Dismount (27 Nov 2026; riscos-support 1.0.0093-1)

The owner: "loader shouldnt appear as a disc of its own"; "its only the
FAT boot partition that shouldnt be a partition of its own and just live
inside !Boot.Loader".

- **rol-usbd:** a released whole disc (`is_released`) is never given or
  mounted whole, and its partitions are mounted only from the FileCore
  disc's end on (`inside` = the boot block's disc size, via
  `last_fc_bytes`, set by filecore_disc; /sys/block/DISC/PART/start × 512).
  A released partition isn't tried as a mount.
- **SCSILinux's** source comment is changed to match; the module is byte
  for byte 0.03.
- **Tested (QEMU, the 1.0.0092 generic image with this rol-usbd):** a
  256 MB card with a 64 MB FileCore disc, a FAT "LOADER" inside it at 8 MB,
  &AD to 64 MB and a FAT "DATA" at 128 MB: given whole as `:0`; after
  Dismount only DATA was mounted; unplugged and plugged in again: `:0`.
- **Images 1.0.0093** in place of 1.0.0092 (whose GitHub release the
  owner deleted): `mkroot93.sh`, `mkextras93.sh`, `mkgen93.sh`,
  `mkwdk93.sh` (renamed), with riscos-support 1.0.0093-1.

### Images 1.0.0092 with RISC3D 0.25 and printing (27 Nov 2026; riscos-harddisc 1.0.0081-1, riscos-risc3d 0.23-1)

The owner: "Build new images including latest RISC3D that we've pushed on
GitHub" (riscos-risc3d release v0.25: RISC3D-0.11-5.zip).

- **riscos-harddisc 1.0.0081-1:** PackMan's RISC3D 0.11.0.5-1 staged in
  /usr/share/riscos/packman/RISC3D (the zip's !RISC3D and !RISC3DSetup;
  Control's version; status; upgrade-from adds 0.10-2, 0.10.0.2-1 and
  0.11-1 to 0.11.0.4-1). The RISC3D handoffs for 0.21 to 0.25 are taken
  up by this one (0.25's replaces the others).
- **riscos-risc3d 0.23-1** in the pool (RISC3D's 19 Nov handoff: shared
  contexts, rol-3d 0.20).
- **Image scripts:**
  - `mkroot92.sh`: mkroot58's, refusing a ROOT with anything mounted in it
    (`rm -rf --one-file-system`). An `rm -rf` of a root whose /dev was
    still bind-mounted from a chroot emptied the build machine's /dev.
  - `mkextras92.sh` (new): in a chroot (qemu-aarch64-static): riscos-support's
    postinst; riscos-risc3d (dpkg -i, then its trixie-backports sources);
    `apt-get -f install` (dosfstools, which riscos-support depends on and
    the 1.0.0020 root lacks); `full-upgrade` (Debian's 12 updates);
    Debian's Mesa 26.1.6 (backports, as riscos-risc3d pins it) and
    riscos-print with CUPS (160 packages, --no-install-recommends);
    qcom-gpu-firmware's pruning on the Dev Kit root (firmware-qcom-soc,
    which riscos-kernel-wdk2023 depends on, kept to the GPU's two files);
    then apt-again removed and print-offered made. policy-rc.d stops the
    packages starting daemons; Debian through the proxy over https.
    Checks: dpkg --audit, nothing left for full-upgrade, no systemd,
    sysvinit or udev; `rol-3d --check`: llvmpipe, Mesa 26.1.6.
  - `mkgen92.sh`, `mkwdk92.sh`: mkgen58's and mkwdk58's.
  - `utm-config.plist.in`: the UTM bundle's config.plist, @VER@, @ROM@,
    @UUID@, @DRIVE@ and @MAC@ filled in per release.
- **Contents:** riscos-rom 5.31-33, riscos-support 1.0.0092-1,
  riscos-harddisc 1.0.0081-1, riscos-risc3d 0.23-1, riscos-print
  1.0.0090-1; kernels Pi 6.6.78-18.2 and generic 7.2.0-10.2 (generic and
  UTM), Dev Kit 7.2.0-7.3; Debian's firmware as before. Roots: generic
  1.1 GB, Dev Kit 1.0 GB, in the 3072 MB partition.
- **READMEs:** 1.0.0092, 27 November, 5.31-33, a "New in build 0092"
  paragraph.
- **Tested (QEMU):** the generic image from AAVMF UEFI: desktop;
  `*RISC3D`: Linux3D registered; dpkg shows the versions above; rol-3d,
  cupsd, avahi-daemon, dbus-daemon, ipp-usb and rol-print running. The
  Dev Kit image with its own kernel (-kernel BOOTAA64.EFI) on virt:
  desktop. The UTM qcow2 from AAVMF UEFI: desktop. Nothing on real
  hardware.

### David Sharp's notes: abort registers, big Pi cards, Dismount, IXFS (27 Nov 2026; riscos-support 1.0.0092-1, riscos-harddisc 1.0.0080-1, riscos-rom 5.31-33)

From David Sharp's notes from Runway (RoMac). Each claim checked against
the source first.

- **NativeSupport 0.50 (psr.c):** an MCR to DFAR, DFSR, IFAR or IFSR
  (c6,c0,0; c5,c0,0; c6,c0,2; c5,c0,1) is kept, and the MRC reads it back.
  Before, the MRC answered from the last fault and the MCR was dropped.
  An abort handler that chains to the next one restores them after a
  nested fault; with Rorth's handler in front of ARMEABISupport's, GCC 10
  stack growth read a stale DFAR ("EMT trap"). His `far` test prints
  "writable" under QEMU (FAR=&12345678 FSR=&F5 read back).
- **rol-usbd:** filecore_disc() takes a FileCore disc under half the
  device when ad_reaches(): an MBR &AD entry ending within 1 MB of the
  disc record's size. (A RISC OS Pi image on a bigger card, never grown.)
- **Dismount releases the disc (SCSILinux 0.03, rol-usbd):**
  - SCSILinux handles Service_DiscDismounted (&7D), "SCSI::name" or
    "SCSI::drive": a matching registered removable rol-usbd disc (by the
    list's name, case-folded; an unnamed one by being the only unnamed one;
    with no match, the only removable one, since the list has the boot
    block's name, which *NameDisc may leave) is marked. The next poll
    closes it, deregisters it, remembers it as released (not taken again
    while listed) and creates /riscos/mediactl/eject-DEV.
  - Service_ShutDown (&7E) clears the marks and stops further ones:
    FileCore dismounts every disc at shutdown.
  - SCSIFS itself never sends START STOP UNIT (its `Ejecting` is FALSE),
    so the service is the trigger.
  - rol-usbd: eject-DEV for a given disc takes it off the filecore list
    and into released[]; a released disc isn't given again (and a whole
    released disc's partitions are mounted) until /sys/block/DISC/size is
    0 or gone.
  - Tested under QEMU with a 256 MB USB card: 64 MB FileCore disc
    (nv512.img) at 0, MBR with a FAT "LOADER" at 8 MB and an &AD partition
    to 64 MB. Given whole (was refused); Dismount from the icon bar menu
    (the disc's map is named HardDisc4, its boot block unnamed: the
    fallback); LOADER mounted; device_del and device_add: given again.
- **IXFS (riscos-rom 5.31-33, mixed/Linux/IXSupport/c/fs):** any error from
  getxattr of user.RISC_OS.LoadExec is now ENODATA ("no type"). Before,
  errors other than EACCES, ENOENT, ENODATA, EOPNOTSUPP failed the read:
  a file with a 20-byte attribute (ERANGE) gave "ERANGE" for *FileInfo
  and a junk entry in *Ex (load &0000000D, exec &00000013, 4 Gbytes). On
  macOS (Runway) getxattr gives EPERM for protected items. Built with the
  DDE 32d in the QEMU build machine.

### Updates updates itself first; printing kept (26 Nov 2026; riscos-harddisc 1.0.0079-1, riscos-support 1.0.0091-1)

The owner asked for a way to make one update install before the others.
apt can't order packages within one run, so Updates now does it in two
runs.

- **Updates 1.04 (!ROLUpdate):**
  - Install updates first runs (mode 5): `apt list --upgradable | grep -qE
    '^riscos-(support|harddisc)/' || exit 3; apt-get install
    --only-upgrade riscos-support riscos-harddisc`.
  - On exit status 0, PROCagain starts `<ROLUpdate$Dir>.!Run -again
    CLOSING TOKEN -openat X Y` with Wimp_StartTask, then quits.
  - The new copy (PROCargs) skips the one-Updates check. It waits on null
    polls until FNcount (Updates tasks) is below 2, shows rol-info, then
    runs the full-upgrade (PROCrunfull, mode 2), with rol-cmd's token, so
    no password.
  - On exit status 3, it runs the full-upgrade at once.
  - FNbusy covers mode 5 and the wait, so a close or shutdown waits for
    both passes.
  - Updates 1.03 and older still do one pass. The two passes start with
    the update after 1.04 is installed.
- **riscos-support 1.0.0091-1 (rol-info):** the QEMU test found that the
  second pass's `autoremove --purge` removed riscos-print. It was
  Auto-Installed (1.0.0088-1's Recommends; nothing recommends it since
  1.0.0089-1). The new Updates' rol-info, before the full-upgrade, had
  already touched print-offered, so printing wasn't put back afterwards.
  - **Fix:** rol-info (as root) runs `apt-mark manual riscos-print` when it
    is marked automatic.
- **Tested** under QEMU from an image with support 1.0.0087-1, harddisc
  1.0.0074-1 and print 1.0.0086-1 (auto), against a local copy of the
  repository:
  - the first pass, the restart in place with no password, and the second pass;
  - a close during the first pass: it closed after the second;
  - Install with nothing to update first: one pass.

### Updates' memory (26 Nov 2026; riscos-harddisc 1.0.0078-1)

David Pitt started a Raspberry Pi 5 from the 0057 image. Its first update
stopped with "No room for function/procedure call (line 266/661)" and "Too
many nested structures (line 590)", and raising the WimpSlot let it finish.

- **Cause:** !ROLUpdate's BASIC keeps up to 800 detail lines (line$), 600
  changelog lines (cl$) and 300 change lines (chl$). The detail lines
  are shifted up as more arrive, which fragments BASIC's string heap.
  With a long first update (171+ packages with printing), all that
  outgrew 192K.
- **Fix:** WimpSlot 1024K; Updates 1.03.

### Ink and toner levels; the chosen printer kept in CUPS (25 Nov 2026; riscos-support 1.0.0090-1, riscos-print 1.0.0090-1, riscos-harddisc 1.0.0077-1)

A user found that Linux printing picked up an Epson WF-7520, and asked for
ink levels under Options. CUPS's web page had shown the printer, then lost it.

- **rol-print:**
  - ippfind now gives each found printer's {service_uri}, preferring
    ipp:// to ipps://, as ipptool would refuse a printer's own
    certificate. Queues without one use their lpstat -v device URI.
  - write_options adds the printer's supplies: `ipptool -tv -T 8 URI
    /usr/share/riscos/print/supplies.test`, a Get-Printer-Attributes
    request for the marker-* attributes and printer-supply with its
    description.
  - It reads marker-names, levels, colors and low-levels if the printer
    gives them, else PWG printer-supply. A level is turned into a
    percentage of maxcapacity, and named colorants into colours.
    ippeveprinter only gives printer-supply.
  - The plug-in's Options file gets `supply=NAME<tab>LEVEL<tab>#RRGGBB<tab>LOW`
    lines, or `supplies=none`. A printer that isn't IPP is asked
    through CUPS, at ipp://localhost:631/printers/NAME.
  - When the plug-in writes config, keep_chosen() makes the chosen
    printer a CUPS printer of its own, with `lpadmin -p NAME -E -v URI
    -m everywhere`, unless /etc/cups/printers.conf already has it.
    CUPS doesn't write temporary queues there, though lpstat -v shows
    one while it exists.
- **!LinuxPrint:**
  - an "Ink and toner" group under Settings, placed by
    PROCoptions_fit. Each supply has a name, a gauge, a fill (Wimp
    colour from #RRGGBB: black 7, yellow 9, cyan 15, magenta 11, else 4)
    and its level, with "Some left" (-3), "Not known" (-1/-2) and "(low)";
  - the CUPS web page note tells you to start the browser first when
    Alias$URLOpen_HTTP isn't set.
- **Tested under QEMU** with CUPS's ippeveprinter:
  - the Options window showed "Toner Waste Tank 25%" and "Black Toner
    75%";
  - Set logged "kept Example Printer as a printer of its own".

### ShareFS's Discs icon with a late network (25 Nov 2026; riscos-harddisc 1.0.0076-1)

David Pitt reported that on his Pi 5 the Discs icon and ShareFS's task were
missing, while ShareFS worked from the command line.

- **Reproduced under QEMU** by switching the network link off from QEMU
  (`set_link n0 off`) at start-up and back on after the desktop was up:
  - no Discs icon, even after the network came up;
  - `*Desktop_ShareFSFiler` said "ShareFS is not fully initialised ...
    Freeway is not running" until NetWatch had sent
    Service_InternetStatus, then "Window Manager is in use" (from the
    ShellCLI).
- **The fix, in NetWatch:** when the address changes, starting on the
  second 5 s check, it starts the task with Wimp_StartTask
  "Desktop_ShareFSFiler" if ShareFS is loaded and no task named
  "ShareFS" is running (TaskManager_EnumerateTasks). It tries for up to
  30 s.
- **Tested:** the Discs icon appeared about 20 s after the link came up,
  with no command window. A normal start still has one Discs icon.

### systemd kept out of Updates (25 Nov 2026; riscos-support 1.0.0089-1)

The owner's Pi went from riscos-support 1.0.0084-1 to 1.0.0088-1, and the
update failed: "Errors were encountered while processing: systemd-sysv".

- **Cause** (found with apt's Debug::pkgDepCache::AutoInstall): apt followed
  this chain of dependencies:
  - riscos-support Recommends riscos-print;
  - riscos-print Depends cups-daemon, which Recommends colord;
  - colord Depends polkitd, which Depends libpam-systemd;
  - libpam-systemd Depends systemd and systemd-sysv.

  riscos-support 1.0.0088-1 conflicts with these, so the problem
  resolver kept riscos-support back, but left the systemd chain marked.
  systemd was configured, and systemd-sysv failed on /usr/sbin/init
  (riscos-support 1.0.0084-1's file).
- **The earlier check missed it:** it was `apt-get install ./debs`, not
  Updates' full-upgrade.
- **The fix** (riscos-support 1.0.0089-1):
  - a Pin-Priority -1 for systemd, systemd-sysv, sysvinit-core and udev
    (/etc/apt/preferences.d/riscos-init, written by the postinst);
  - no Recommends of riscos-print; rol-info installs it once, after the
    update, when the pin is in place (/var/lib/riscos/print-offered);
  - Conflicts only with systemd-sysv and sysvinit-core.
- **Reproduced and tested** on a copy of an image root, with riscos-support
  1.0.0084-1 and riscos-harddisc 1.0.0072-1 (chroot, real apt):
  - final52's full-upgrade gave the Pi's failure exactly;
  - after purging the half-installed packages (see rolpkg's CHANGELOG),
    final53's full-upgrade gave riscos-support 1.0.0089-1;
  - rol-info then installed riscos-print, with colord left out as
    uninstallable and no systemd;
  - autoremove took the leftovers.
- A failed machine can't recover through Updates: apt-get full-upgrade
  stops at "Unmet dependencies" before anything is resolved.

### Inet$LocalDomain from DHCP (25 Nov 2026; riscos-support 1.0.0088-1, riscos-harddisc 1.0.0075-1)

The web browser project reported that some host names resolved to
127.0.0.1 on ROL.

- **Cause, found with a test name server on 10.0.2.2 under QEMU:**
  - Resolver 0.76 is a binary blob, the same as on native RISC OS.
  - After NXDOMAIN or SERVFAIL (but not a timeout), it retries the name
    with Inet$LocalDomain appended, or with "localhost" when
    Inet$LocalDomain is unset or empty.
  - Name servers answer *.localhost with 127.0.0.1 (RFC 6761), and the
    Resolver caches that answer for the original name.
  - Other values tested: Inet$LocalDomain "." retries the name itself;
    Inet$SearchDomains "lan" appends ".lan".
- **Native RISC OS** sets Inet$LocalDomain from DHCP option 15 (whoami's
  BOOTPDOMAINNAMEVAR). ROL never set it.
- **Concurrent lookups are not crossed:** 240 Resolver lookups, 10 at a
  time, with random answer delays and loopback, NXDOMAIN and dropped
  answers mixed in, gave no wrong address. The Resolver numbers queries
  0001, 0002 and so on.
- **The fix:**
  - rol-netd reads DHCP option 15 (letters, digits, "-" and "." only),
    writes `domain=` in its status file and `search` in resolv.conf.
  - init passes it as Inet$LocalDomain (RISC_OS_Inet_LocalDomain).
  - NetWatch sets Inet$LocalDomain when the domain changes, unsets one
    that a later lease removes, then runs ResolverConfig.
  - Manual addresses set no domain.
- **Tested** with QEMU's `domainname=home`: Inet$LocalDomain=home, a
  missing name was retried as NAME.home (which failed), and resolv.conf
  has "search home".

### ROL's own init kept (25 Nov 2026; riscos-support 1.0.0087-1)

The owner: "Can we add a guard that uninstalls systemd / udev and
reinstalled our initial if it occurs?"

- **riscos-support** conflicts with systemd, systemd-sysv, sysvinit-core
  and udev.
- **init-guard** (/usr/lib/riscos/init-guard; postinst's `setup` copies it
  and ROL's init to /var/lib/riscos, outside the package):
  - `check`: apt's DPkg::Pre-Install-Pkgs hook, version 2, run through
    `sh -c` so that it does nothing while there's no copy (apt keys a
    hook's Version option by its first word, hence
    `DPkg::Tools::Options::sh::Version`). It refuses a run that installs
    one of the four or removes riscos-support, before dpkg starts.
    `ROL_INIT_GUARD=off` lets it through and leaves
    /var/lib/riscos/init-guard-off, which turns the guard off.
  - `restore`: dpkg's post-invoke (/etc/dpkg/dpkg.cfg.d). ROL's init is a
    file, not a link, containing /opt/riscos/rol-fb (as every ROL init
    has). While /usr/sbin/init is ROL's, it refreshes the copy. When it
    isn't, the copy is put back and /var/lib/riscos/init-replaced is
    left. It never fails dpkg.
  - `repair`: run by init at each start, after cmd_up. With
    init-replaced, any of the four installed, or riscos-support not
    installed: `apt-get --allow-remove-essential purge` them (systemd-sysv
    is Essential in Debian), put the init back, then `apt-get install
    --reinstall riscos-support` (apt update is tried for up to two
    minutes, for DHCP). Otherwise it's retried at the next start. Logs
    "rol-init-guard: ..." to the kernel log.
- Tested in a chroot of a ROL disc copy (t10):
  - apt install systemd-sysv and udev: refused, nothing changed.
  - `dpkg -i --force-depends --force-conflicts --force-overwrite
    systemd-sysv`: init put back at once.
  - `repair`: systemd-sysv purged, riscos-support reinstalled;
    `dpkg -S /usr/sbin/init` is riscos-support again.
  - Then the disc started RISC OS under QEMU.
- rol-print's "printed" Log line no longer has CUPS's request id (it ran
  off the plug-in's line).

### Printing through Linux's CUPS (25 Nov 2026; riscos-support 1.0.0086-1, riscos-print 1.0.0086-1, riscos-harddisc 1.0.0074-1)

The owner: "Implement cups", then "an interface so you can configure the
Linux cups printer", the printer list design, and "a cups like
configuration option so we can change the settings like on cups".

- **rol-print** (images/fe/rol-print.c, started by init after rol-3d when
  it's there): starts dbus-daemon, avahi-daemon, cupsd and ipp-usb (no
  systemd; each restarted at most every 10 s) and watches /riscos/print
  (owned by HardDisc4's user) with inotify. A file written there is a
  job: `lp -d NAME` with NAME its leaf (",xxx" taken off); "Default" goes
  to the plug-in's choice (config "default="), else CUPS's default, else
  the first printer. A "Default" job with no printer yet (CUPS and avahi
  just started: switching on with a job left, or a network printer not
  yet found) waits as .wait-TIME-N-QUEUE, tried again every few seconds
  and given up after two minutes. Its own files (Printers, Log, Options, Found,
  config*, dot files) are never jobs. "request" files are the plug-in's
  verbs: setup, find (lpinfo, non-IPP devices), add NAME URI (lpadmin -m
  everywhere, else the generic PostScript PPD; a bare address becomes
  ipp://ADDR/ipp/print), remove, options NAME (lpoptions -l, labels from
  the PPD's English translations), set NAME K=V... (lpoptions -o), test.
  Printers: the queues (lpstat -e, named from ippfind's TXT ty, "USB"
  when the service is on localhost, "Added" with the queue name and host
  for the plug-in's), their states, CUPS's default and whether !Printers
  has Linux printer. Files are written whole, fsynced and renamed; CUPS's
  files are synced after a change (a Pi can be switched off at once).
- **Configure plug-in !LinuxPrint** ("Linux printing"): the printer list
  (name, state, connection; the radio is the one Linux printer uses) with
  Make default, Options..., Test page, Remove and Add...; an Add window
  (printers Linux found that need a driver, or an address and a name); an
  Options window with one pop-up menu per CUPS option, as tall as the
  printer's options, sending only the ones changed; Set up (when !Printers
  has no Linux printer), CUPS web page, Cancel and Set. Found in testing:
  a text line made after the rows took their clicks (the Wimp gives a
  click to the last icon made there), and BASIC's FOR runs once even for
  "FOR i%=2 TO 1", so the first tab field came back as the second.
- **riscos-print**: Depends on cups (its pstops, which the PostScript
  driver's jobs need: "Filter pstops not found" without it), cups-daemon,
  cups-client, cups-filters, ghostscript, avahi-daemon, dbus-daemon and
  ipp-usb; Conflicts with systemd, systemd-sysv, sysvinit-core and udev,
  which apt would otherwise bring as Recommends. Its postinst runs
  setup-linux-printer: ready-made !Printers choices (PostScript Level 2,
  File connection to IXFS:$.riscos.print.Default, as !Printers 1.95 saves
  them) when there are none, Linux printer added to choices that already
  have the PostScript Level 2 definition, else a message.
- **Tested in QEMU** (an ippeveprinter as the network printer): !Printers'
  Linux printer printed a text file, which reached the printer as a PDF;
  a PostScript job left in /riscos/print at switching on waited for the
  printer and was printed (the PDF has its text); CUPS's test page;
  the plug-in's list, row choice, Options (Media Type changed, kept,
  shown again), Add by address (ipp://localhost:8631/ipp/print as
  Office), Make default + Set (config default=Office, Printers
  chosen=Office), Remove and Test page. Not yet with a real printer, or
  on a Pi.

### Joysticks, ping, ShareFS, RISC3D 0.10 (25 Nov 2026; riscos-rom 5.31-32, riscos-support 1.0.0085-1, riscos-harddisc 1.0.0073-1)

From David Sharp's RoMac report, checked here first, then the owner: "Yes"
to each, joystick SWIs "the joystick USB ones ... so it can be used
without modification".

- **USB game controllers to RISC OS** (rol-usbd): a device with an
  interface on usbhid whose input devices (/sys/class/input, by realpath
  under the device) have a button in 0x120-0x13e and none has KEY_A or
  BTN_LEFT with REL_X is a game controller: usbhid is unbound from its
  interfaces (/sys/bus/usb/drivers/usbhid/unbind) and, with no driver,
  the usbfs node goes to RISC OS as before. RISC OS's USB joystick drivers
  (Richard Walker's USBJoystick 0.20: Joystick_Read through USBDriver)
  then work unchanged. Kernel log: "rol-usbd: 1-1: a game controller:
  given to RISC OS". Tested in a chroot with a made-up sysfs: a gamepad
  given (unbind written), a keyboard and a keyboard+joystick kept.
- **rol-fb leaves game controllers alone**: not opened as an input or
  grabbed (a pad's ABS_X/Y made it a vtablet: the stick moved the pointer
  and, from 1.0.0081-1, the mouse's moves went local). game_controller():
  BTN_JOYSTICK..BTN_THUMBR without BTN_TOOL_PEN, BTN_TOOL_FINGER or
  BTN_TOUCH; the nodes left alone are remembered by inode and ctime.
- **init**: net.ipv4.ping_group_range "0 2147483647", for RISC OS
  5.31-32's raw ICMP sockets (Linux ping sockets). Ping in QEMU: 3/3 from
  the gateway, 2/2 from 127.0.0.1.
- **!DiscIcon's !Run**: DiscIcon$Dir for the Filer_Run of NetWatch and
  Battery (Filer_Run keeps the name and starts the task later, after
  another Obey file can have changed Obey$Dir: SparkFS's AutoRun).
- **NetWatch** issues Service_InternetStatus 0 when the status file's
  address changes (and at its start when there is one), so Freeway
  re-reads the interfaces once DHCP is done.
- **ShareFS between two RISC OS on Linux VMs** (QEMU socket multicast,
  manual addresses): found within 10 s, catalogued and a file copied both
  ways.
- **riscos-harddisc 1.0.0073-1**: RISC3D 0.10.0.2-1 and MesaLibs
  20.3.5.0.23-1 staged as PackMan packages (from RISC3D-0.10-2.zip and
  riscos-packages' MesaLibs_20.3.5.0.23-1.zip); install-packman-packages
  maps PackMan's Resources to !Boot.Resources when looking for a copy
  already there (packages with an adopt list still replace hand copies).

### Network transfers at the line's speed (24 Nov 2026; riscos-rom 5.31-31)

Reports of slow networking on ROL, Ethernet too; Iris fetched at 11
Mbit/s. Measured on the owner's Pi 4 over Ethernet (thinkbroadband's 100
MB file, 8 s each, through TestAgent): Linux 160.8 Mbit/s over the whole
file; RISC OS's Internet module, non-blocking, with no buffer size set,
161.9. With SO_RCVBUF set (Linux doubles the size asked): 8 KB 1.2, 16 KB
4.0, 32 KB 13.9, 64 KB 27.7, against 84.5 for the same 8 s with none. On
Linux a buffer size set with setsockopt turns off the automatic sizing of
that socket's buffers for good, and RISC OS programs set 16 to 64 KB.

mixed/Linux/Internet c/main (riscos-5.31-source): struct socket keeps
sndbuf and rcvbuf; buffer_option() picks them for SOL_SOCKET SO_SNDBUF and
SO_RCVBUF on a SOCK_STREAM socket. Setsockopt stores the value (EINVAL if
the length is under 4) and doesn't call Linux; Getsockopt gives the stored
value back, or Linux's when none was set. UDP unchanged.

ROM 5.31-31 built with the DDE (32d) in the QEMU build VM (romlinker: 492609
bytes spare). Tested under QEMU (generic kernel, the t9 image) against a
local 100 MB file: 5.31-30 asked 8/16/32/64 KB gave 61.8/170.9/290.9/430.1
Mbit/s against 264.9 with none; 5.31-31 gave 379.1/347.8/358.7/350.9 against
220.4, and read back 8192/16384/32768/65536. Not yet run on a Pi.

### Sound to a Pi's HDMI screen (24 Nov 2026; riscos-support 1.0.0084-1)

Owner's Pi 4, screen with speakers on HDMI: sound-log "playing on card 0
(Headphones, bcm2835 Headphones)", silent screen. /proc/asound/card1
(vc4hdmi0) holds only id and pcm0p: vc4-hdmi (ASoC hdmi-codec) makes no
eld# file (those are the HDA driver's), so card_score gave every Pi HDMI
port 50, below Headphones (200), ever since the Headphones card appeared
(riscos-kernel-pi 6.6.78-8). With "device=vc4hdmi0" in /riscos/sound/config
rol-snd changed over at once ("as IEC958", period 220, buffer 1760) and
the owner heard Configure's Try and *Sound from the screen: the IEC958
packing of 1.0.0057-1 is right on real vc4.

rol-snd: for an HDMI card with no eld# file, eld_control() reads the
card's "ELD" control (PCM interface, bytes) from /dev/snd/controlC<n>:
all zero = no screen; byte 5 bits 4-7 = the number of sound formats.
Above 0 scores 300 as an eld# file with sad_count above 0 does. Logged
when it changes ("card 1: its screen plays sound (1 format in its ELD)").
Tested: eld_sound() on made-up ELDs (none, a screen without speakers, one
and three formats), a card with no control device. The control read is
NOT yet tried on a Pi (QEMU has no vc4 sound).

### Sound log: level and mixer (24 Nov 2026; riscos-support 1.0.0083-1)

George (Pi 4, headphones; Configure: mute off, volume full, beep loud):
sound-log "playing on card 0 (Headphones, bcm2835 Headphones) device 0 at
44100 Hz", but silent. rol-snd now logs, after mixer_setup, each control
with Playback/Speaker/Headphone/Master in its name (value, range; first
16), and the loudest |sample| RISC OS sent per 5 s for the first minute of
playing, then on each change between silence (<=16) and sound (first 200
lines). QEMU (qemu-xhci + usb-audio, audiodev none): mixer lines and
"loudest ... 0 of 32767 (silence)" every 5 s at the desktop.

### The running kernel's modules kept over an upgrade (24 Nov 2026; riscos-kernel-pi 6.6.78-18.2, -generic 7.2.0-10.2, -wdk2023 7.2.0-7.3)

Norman (Argon ONE UP, CM5): the battery icon gone. uname -r was still
6.6.78-v8-rol16, /sys/class/power_supply empty, no "oneup" in dmesg,
no IXFS:$.riscos.battery.status: the -17/-18 package had replaced -16
(dpkg removed /usr/lib/modules/6.6.78-v8-rol16) but its kernel never
reached the full boot partition (see 22 Nov), so -16 ran without
modules. New preinst (install/upgrade): if /usr/lib/modules/$(uname -r)
is this package's own (dpkg-query -L $DPKG_MAINTSCRIPT_PACKAGE), copy it
to /var/lib/riscos/kept-modules/VERSION. postinst (before
install-boot-files, so a failure there doesn't skip it): the running
version's copy put back if its folder is gone; copies for versions no
longer running removed, with a put-back folder no package owns
(dpkg-query -S). Same in all three kernel packages; wdk2023 now needs
riscos-support >= 1.0.0082-1 too. Tested by running the scripts with
paths moved to a scratch tree and stubbed uname/dpkg-query: upgrade
16->18 with install-boot-files failing left rol16 and rol18 (rol16 with
its modules); a later 18->19 upgrade, running 18, removed rol16 and its
copy; the generic package on a Pi kept nothing. Norman's own machine
needs the boot partition fix (riscos-support 1.0.0082-1) to start -18.

### Kernel updates and the 256 MB boot partition (22 Nov 2026; riscos-support 1.0.0082-1, kernels 6.6.78-18.1 and 7.2.0-10.1)

George (ROOL forum): "disc full" updating, 512 KB free on the FAT. Every
image's FAT is 256 MB (mkimage-generic.sh BOOT_MB) and every image has
both kernel packages: a fresh FAT holds about 123 MB (BOOTAA64.EFI 69 MB,
kernel8.img 33 MB, u-boot 13 MB). install-boot-files copied each replaced
file to NAME.old, then wrote NAME.new beside both: with .old copies from
an earlier update (225 MB used), writing BOOTAA64.EFI.new ran out. Now:
stale NAME.new removed; NAME.old removed before writing; NAME.new written
and synced; NAME renamed to NAME.old and NAME.new to NAME; if there's
still no room, the other files' .old copies go (said in the message).
Steady state 225 MB of 256. The kernel packages are repackaged (-18.1,
-10.1, same files) with Depends riscos-support (>= 1.0.0082-1), so apt
configures the new installer first. Test (tmpfs of 256 MB holding the
image's FAT tree plus .old copies of both kernels): the old script failed
with ENOSPC leaving BOOTAA64.EFI.new; the new one installed both with
32 MB left, and also recovered the old script's full state.

### The pointer in UTM with a busy RISC OS (20 Nov 2026; riscos-support 1.0.0081-1)

David (UTM, Mac mini M6, Bluetooth and wired mice; a screen recording):
smooth at first, jerky once NetSurf runs, smooth when it quits, then
jerky for good after e.g. StrongED. The 1.0.0020 UTM image: QEMU backend,
virtio-gpu-pci (hardware cursor), USB 3.0, no PS/2, 2 CPUs. rol-fb took
any REL_X/REL_Y (ro_version >= 3) as RISC OS's (R_MOUSE_REL, then drew
the pointer at C_POINTER_POS), so with UTM's relative moves the pointer
followed a busy RISC OS. rol-fb now marks a "VM's absolute pointer"
(vtablet: ABS_X/Y, not a touchpad, pen, finger device or DIRECT screen);
while one is there, REL_X/REL_Y move mx/my here (R_MOUSE, abs_seen=1,
rel_mouse=0), so later C_POINTER_POS doesn't pull it back. Owner chose
this over predicting RISC OS's position (which would jump on each
correction). Logged: "rol-fb: input eventN: ... (absolute pointer)" and
"rol-fb: pointer: ..." on each change of mode (first 100). QEMU (tablet +
virtio-mouse): abs to 300,300 then rel +200,+100 opened the Pinboard
menu around 500,400; the two mode lines logged. Not tried in UTM.

### Pinebook Pro Wi-Fi: no firmware WPA2 handshake (19 Nov 2026; riscos-kernel-generic 7.2.0-10)

Raik: Wi-Fi "unstable/slow like before" (power saving was already off,
1.0.0038-1). Owner: Pine64's Pinebook Pro page lists "Issues have been
reported with WPA2 networks" (forum thread 8822: brcmfmac "chip crash
eventing, reason=0x8001" after WPA2 authentication; no fix there).
CONFIG_CMDLINE (forced) gains brcmfmac.feature_disable=0x2000
(BRCMF_FEAT_FWSUP, bit 13): the firmware's 4-way handshake offload is not
used, wpa_supplicant does it. LOCALVERSION -rol10; same module list.
QEMU: boots to the desktop with the new command line. Not tried on a
Pinebook Pro; Raik's LOGS (wifi-log, network-log, kernel-log) asked for
to confirm. (The test bed's kernel-7.2-generic.config had stayed at -rol8;
now the same as riscos-linux's.)

### The FAT partition checked at start-up (19 Nov 2026; riscos-support 1.0.0080-1)

George (Pi 4): Updates failed in riscos-kernel-pi 6.6.78-18's and
riscos-kernel-generic's postinst, "cp: cannot create regular file
'/tmp/tmp.*/bcm2711-rpi-400.dtb.new': Read-only file system". His kernel
log: "FAT-fs (mmcblk0p1): Volume was not properly unmounted", then at
20 s (init's LOGS copy) "error, fat_free_clusters: deleting FAT entry
beyond EOF", "Filesystem has been set read-only". init's fat_check(),
from reset_root_password() before the first mount of the FAT: Debian's
fsck.fat -a -w on it (riscos-support Depends: dosfstools), output to
/riscos/fat-check.txt (LOGS/fat-check.txt), a kmsg line "rol-init: DEV:
FAT checked: ...", a line on the console for exit 1 or worse; killed
after 300 s (60 s was too short under QEMU TCG with 684 broken chains).
Linux leaves the dirty bit set after an error (a read-only superblock
isn't marked clean), so the next start-up checks it. Also fat_logs_once
syncfs()es /run/fatlog before umount: the partition is also mounted at
the Loader, so that umount wrote nothing and a power cut within ~30 s
broke LOGS' cluster chains (seen under QEMU: every killed run left
"Contains a free cluster" in LOGS). Tests (QEMU generic, t8 copy): a
partition with 684 broken chains repaired (67 s under TCG; 0.3 s on the
host); after the syncfs change, kill after 130 s left only the dirty
bit, checked in 1.3 s under TCG.

### PackMan put back when missing (19 Nov 2026; riscos-support 1.0.0079-1)

Owner: PackMan "seems to have vanished on my install"; "can we add it to
the support .deb so that if it is missing it is installed?". PackMan was
only ever in the images (HardDisc4.Apps.Admin.!PackMan, PackMan 0.9.8-1
with its own Status record), never in a package, and no package removes
it. riscos-support now has /usr/share/riscos/packman-app (the images'
!PackMan, its Info and Status line; Apache 2.0) and
/usr/lib/riscos/place-packman (riscos-rolpkg packages/riscos-support),
run by the postinst: only when no !PackMan directory with a !RunImage is
found in HardDisc4 (6 levels), it copies !PackMan to Apps.Admin (uid
1000), replaces Info.PackMan and sets or adds PackMan's Status line (in
place, no trailing newline). The image roots have both. Tried on copies
of the generic image's disc: present (Status unchanged), deleted,
deleted with Admin, Info gone and a 0.9.9-1 record, moved (left alone),
no record (line added); not run on a machine.

### HEVC: cacheable frames (19 Nov 2026; riscos-kernel-pi 6.6.78-18)

ReelHWAccel's results (owner's Pi 4, 6.6.78-17, HEVCTest 0.1.15): every
picture matched FFmpeg (8/10-bit, multi-slice, scaling lists, crops,
1080p and 4K, pipelined); decoding 85-90% of native; converting frames
with the CPU 3-4x slower than native, the CAPTURE mmap being
write-combined. kernel/pi-6.6/0202-rpivid-capture-cache-hints.patch:
`dst_vq->allow_cache_hints = 1` in rpivid_queue_init, so vb2 accepts
V4L2_MEMORY_FLAG_NON_COHERENT (dma_alloc_noncontiguous, cacheable mmap,
invalidate at DQBUF, clean at QBUF). OUTPUT queue unchanged.
LOCALVERSION -v8-rol18; oneUpPower.ko rebuilt; same module list. QEMU
raspi3b boot to the root mount; not run on a Pi 4 or 5.

### HEVC: the Pi's decoder for ReelHWAccel (18 Nov 2026; riscos-kernel-pi 6.6.78-17)

Owner: "How can we get HEVC working on ROL via Reelhwaccel". hevcdec
(ReelHWAccel) is a stateless decoder that drives the rpivid HEVC block's
registers itself (OS_Memory 13, BCMSupport's clock, PMP memory); under
ROL the block is Linux's. The Pi kernel now has CONFIG_VIDEO_RPIVID=y
(drivers/staging/media/rpivid, compatible raspberrypi,rpivid-vid-decoder:
codec@7eb10000 in bcm2711-rpi-4-b, codec@800000 "okay" in bcm2712-rpi-5-b
and the CM5's), with MEDIA_CONTROLLER_REQUEST_API; in kernel-modules.sh
too. Built in, so /dev/video* and /dev/media* exist when init's
protect_setup gives them to the video group (0660). LOCALVERSION
-v8-rol17; oneUpPower.ko rebuilt against it; the module list is the
same. The hevcdec back end (V4L2 request API through
IXSupport_LinuxSyscall) is handed to ReelHWAccel
(handoffs/2026-11-18-rol-hevcdec-linux-backend-rpivid.md). Booted under
QEMU raspi3b to the root mount (media and videodev initialise); not run
on a Pi 4 or 5.

### The current directory: HardDisc4 (18 Nov 2026; riscos-harddisc 1.0.0072-1)

Ralph (forum): crash dumps for ARM aborts never appeared; the CSD was
IXFS::ROL.$ (Linux's /, not writable by uid 1000). Native RISC OS starts
with the CSD at the boot disc's $. PreDesk.AArdvarkLoader now does
"X Dir <IXFS$HardDisc4>" before loading the TestBed list. QEMU: *Ex
after start-up: "CSD IXFS::ROL.$.riscos.HardDisc4".

### rol-fb: no connector probe every second; ahead of RISC OS (18 Nov 2026; riscos-support 1.0.0078-1)

RISC3D's handoff (2026-11-18-risc3d-pause-every-second-rol-fb-connector-
probe): games pause, picture and sound, every second on Chris's Dev Kit.
drm_check_resize (each second) -> drm_pick -> GETCONNECTOR with
count_modes 0, which in drm_mode_getconnector (drm_connector.c:3374)
calls fill_modes: detect + EDID over DDC/AUX for every connector, under
mode_config.mutex; rol-fb answers no overlay SHOW meanwhile. Now
drm_pick_probe(probe): the once-a-second check asks with room for 64
modes and 16 encoders at once (no probe, as drmModeGetConnectorCurrent),
probing only after a drm HOTPLUG=1 uevent (NETLINK_KOBJECT_UEVENT, group
1, read without waiting at the check). Start-up and mode choosing still
probe. A VM's resize is such an event (virtio-gpu re-probes itself).
Also: rol-fb setpriority(-10) after forking RISC OS (which keeps 0), for
David's UTM report that the pointer still stutters under load after the
display cursor change. QEMU: desktop as before; pointer moves reached the
host in 3 ms (median) idle and with BASIC drawing flat out (the stall
wasn't reproduced there: QEMU's probe is cheap, and its RISC OS isn't
emulated in user mode as UTM's is). Not tried on a Dev Kit or in UTM.

### 4K FileCore USB discs refused, with a message (18 Nov 2026; riscos-support 1.0.0077-1, riscos-harddisc 1.0.0071-1)

Chris (Dev Kit): a 4K WD SN570 in a USB adapter went to SCSIFS (which
takes 256/512/1024 only: "Sector size not supported"); the owner: "Add
the error and refuse". rol-usbd: filecore_disc() also returns the
record's sector size; give_if_filecore() reads BLKSSZGET and, when either
is over 1024, marks the disc refused (not given, not tried again),
writes a kmsg line and /riscos/mediactl/message (one line, < 230
characters, owned by RISC OS's user); the USB list text says "with
4096-byte sectors (SCSIFS can't use it)". !DiscIcon: each second, if
IXFS:$.riscos.mediactl.message exists, reads it, deletes it and shows it
(Wimp_ReportError). QEMU: usb-storage with logical_block_size=4096 on the
512 GiB 4K FileCore image, hot-plugged: the message once, no icon.

### rol-snd: a better card takes over while playing (18 Nov 2026; riscos-support 1.0.0076-1)

Chris (Dev Kit): no sound until *RMReInit LinuxAudio (which closes the
FIFO, so rol-snd chooses its card again). rol-snd chose at pcm_open only
(the first buffer, a rate change, or after the card failed), so a USB
adapter enumerated later was never used. The owner: "make it that usb
takes precedence over internal when plugged in". Now, while playing,
once a second better_card(): read_config, choose_card; the same card ->
nothing; a card named by device= that differs, or (auto) one scoring
higher -> "another sound card is preferred now: changing to it",
pcm_close, and the next buffer opens the new one. A card that goes
already failed the write and was chosen again. QEMU (-audiodev none,
intel-hda + hda-duplex, qemu-xhci; device_add usb-audio, then device_del):
HDA -> QEMU USB Audio within a second -> "write: No such device" -> HDA.

### The sound's logs in LOGS (18 Nov 2026; riscos-support 1.0.0075-1)

Chris's Dev Kit: still no sound after the CMA fix (7.2.0-7.2: no
allocation failures, the Burr-Brown adapter found), and LOGS had nothing
from rol-snd. init.c fat_logs_once(): copies /riscos/sound/log.txt,
/proc/asound/cards, /proc/asound/pcm and /riscos/sound/config to
LOGS/sound-log.txt, sound-cards.txt, sound-devices.txt, sound-config.txt,
removing an earlier copy when the source isn't there. QEMU (intel-hda +
hda-duplex): the four (three; no config) on the FAT after a periodic
copy. (Seen there: rol-snd "write: Input/output error" again and again
on QEMU's HDA with no audio back end: QEMU's, not looked into.)

### The Dev Kit's CMA 512 MiB (18 Nov 2026; riscos-kernel-wdk2023 7.2.0-7.2)

Chris Gransden: USB sound stopped (two adapters). kernel-log: "nvme nvme0:
allocated 128 MiB host memory buffer (32 segments)" (Phison E13T
1987:5013, DRAM-less), then "cma: ... alloc failed ... 0 free of 32768
total pages" during USB enumeration: the blackrock DT's linux,cma pool
(128 MiB) all taken by the HMB, so xhci/snd-usb-audio coherent
allocations failed. Patch 0003 (kernel/generic-7.2, the shared tree):
linux,cma size 0x20000000. Only the dtb rebuilt (dtc diff: just that
size); Image and modules are 7.2.0-7's (rol7), so the package is
7.2.0-7.2. Not booted on a Dev Kit.

### Touchpad: two fingers Adjust; a lost finger let go (18 Nov 2026; riscos-support 1.0.0074-1, riscos-kernel-generic 7.2.0-9)

Raik (Pinebook Pro): at first the pad works, then every click is Menu,
no drag or Select; he wants Select/Adjust from the pad (Menu on the Pine
key), as native RISC OS, where the pad is a USB mouse and two fingers
are its right button. Every click Menu = rol-fb counting two fingers
(BTN_TOOL_DOUBLETAP), so the kernel kept a contact the pad stopped
reporting: MT_CLS_PINEBOOK_PRO had STICKY_FINGERS (released only after
the pad goes quiet) but not NOT_SEEN_MEANS_UP (INPUT_MT_DROP_UNUSED:
a contact not in a frame is released). Kernel patch 0202 adds it;
7.2.0-rol9 (built with LOCALVERSION= so no "-dirty"); modules and dtbs
identical to rol8. rol-fb: clickpad press and tap with two fingers =
Adjust, three = Menu (were Menu, Adjust); the first 100 pad clicks
logged ("rol-fb: pad click N: F finger(s), touching T, slots k:x,y ..."),
so the next logs show any lost finger. QEMU boot with rol9 and the new
rol-fb: normal (no touchpad there to test).

### The pointer as a VM display's cursor (17 Nov 2026; riscos-support 1.0.0073-1)

UTM report (Mac mini, M-series): the pointer jerky, sometimes markedly.
rol-fb drew RISC OS's pointer into the picture at its 25 Hz redraw (and
hid the display's cursor); under UTM RISC OS is emulated (no AArch32),
so redraws lag further. rol-fb: on a virtio_gpu display (DRM_IOCTL_VERSION
name) the pointer goes to the display's cursor: hwcur_shape() builds a
64x64 ARGB image of ptr_shape/ptr_pal at the pointer scale (ps <= 2, else
the software pointer) into one of two dumb buffers in turn, with the
active point as hot spot (DRM_IOCTL_MODE_CURSOR2); an unchanged image is
only moved. hwcur_update() runs after every input read and moves the
cursor at once (top left plus hot spot, as the kernel's virtio-gpu
passes it to the host). out_rect() leaves the software pointer out and
redraw() ignores pointer moves while it's on. QEMU (-trace
virtio_gpu_update_cursor): tablet moves to 200,200 ... 47,766 gave one
MOVE each, immediately; idle desktop, no traffic; the hourglass's frames
are each an update. Not tried in UTM.

### Close windows on HardDisc4's menu (17 Nov 2026; riscos-harddisc 1.0.0070-1)

The owner: add Ralph's window-clearing back, as a menu item, for the IXFS
disc's windows only. !DiscIcon: HardDisc4's menu is Open '$', Free,
Close windows; PROCclosedirs(ROOT%): Filer_CloseDir IXFS:$ and its
canonical name IXFS::ROL.$ (OS_FSControl 37), each closing the
subdirectories' windows too, so HardDisc4, IXFS:$.riscos and USB media
windows (they're inside IXFS) go; SCSI::, RAM:, Resources: stay.

### No Dismount on HardDisc4 (17 Nov 2026; riscos-harddisc 1.0.0069-1)

Ralph (forum): HardDisc4's icon bar Dismount removed the icon (!DiscIcon
quit) and left its directory windows open. The owner: HardDisc4 isn't to
be dismountable from the desktop. !DiscIcon's HardDisc4 menu is now Open
'$' and Free, as IXFS:$'s; Eject stays for USB discs and cards. (A first
version that closed the windows instead was not delivered.) QEMU: the
menu has the two items, Free works, the icon stays.

### RISC OS Open's Iconv in place of the lite one (17 Nov 2026; riscos-harddisc 1.0.0068-1)

The owner's Pi 4: RiscOSM 2.36 "Bad memory access" at start-up, its
ErrorLog showing iconv_open() having returned -1 and RiscOSM passing that
to iconv() (in OvList_Initialise > Convert) and later iconv_close(). The
images had this test bed's modules/Iconv ("0.90 lite", from October) in
HardDisc4's !System.310.Modules, where RISC OS Open's distribution keeps
Iconv, and 0.91 in TestBed.Modules (used only by rol-run). With no Iconv
in !System.500.Modules ahead of it, UnixLib's "RMEnsure Iconv 0.04 RMLoad
System:Modules.Iconv" got the lite one. Reproduced under QEMU (500's
Iconv moved away: "SORRY! A serious internal error (5)"). riscos-rolpkg's
place-iconv (run by the postinst) puts RISC OS Open's Iconv 0.12 (taken
from !System.500.Modules at build time; build.sh refuses a lite one)
over every lite copy in !System, adds it to 310 if there's none, removes
the lite TestBed copy and any start-up line loading it. After it RiscOSM
started normally. The image roots (generic, Dev Kit) were fixed the same
way. modules/Iconv stays for rol-run.

### ROL$VideoCore: the VideoCore stand-ins only on a Pi 3 or 4 (17 Nov 2026; riscos-support 1.0.0072-1, riscos-harddisc 1.0.0067-1)

The owner's Pi 4 decodes H.264 in hardware under ROL (Reel, Matinee,
FFmpeg through LoadVC's VCHIQ, BCMSupport and PCI). TestBed loaded the
stand-ins wherever Linux has a /dev/vchiq, which the Pi 5 and CM5
kernels create too, though the BCM2712 has no H.264 decoder and VCHIQ
won't load there (andym's CM5). init.c: video_core(), after
read_model(), reads /proc/device-tree/compatible (NUL-separated) and
sets RISC_OS_ROL_VideoCore (ROL$VideoCore) to 1 for brcm,bcm2835/6/7 and
brcm,bcm2711, else 0. TestBed: "X If \"<ROL$VideoCore>\"<>\"0\" Then
IfThere IXFS:$.dev.vchiq Then Obey ...LoadVC": unset (an older init)
still loads, as before. riscos-harddisc's postinst changes the existing
line in place (once; its comment too); harddisc/extras TestBed,feb
source too. Checked: the function against the compatible lists of a Pi
3, 4 and 5, a Pinebook Pro and QEMU's virt (1, 1, 0, 0, 0; no file: 0);
under QEMU ROL$VideoCore : 0, a test line under the same condition didn't
run and VCHIQ wasn't loaded; *If with the variable unset, 0 and 1 (loads,
doesn't, loads). Not yet run on a Pi.

### AArdvarkLoader through *X (17 Nov 2026; riscos-harddisc 1.0.0066-1)

Forum (17 Nov): andym, Argon ONE UP (CM5), after harddisc 1.0.0064-1:
640x480, max 640x500; "Boot was clearly stopping at AardvarkLoader";
without it, *Linux "not found" (LinuxShell is in the TestBed list; David
Pitt pointed that out). Cause: PreDesk.!AArdvarkLoader runs in BootRun's
directories pass, before PreDesk.Configure (whose Monitor file does
LoadModeFile and WimpMode X<ROL$ScreenWidth> ...); an error from any
TestBed line ends the Obey file, the error ends Repeat, and Configure
never runs. Which line fails on the CM5 isn't known (no log yet); the
likeliest is LoadVC (IfThere IXFS:$.dev.vchiq: RMLoad VCHIQ, which
refuses where it can't use the VideoCore). Before 1.0.0063-1 the same
error ended only the PreDesk files after TestBed (none), unseen, but
also skipped the rest of the list (LinuxOverlay, SCSILinux,
MemMapEntries...). Fix: BootCmds' *X ("execute, ignoring errors") on
every command line of Choices:Boot.TestBed (postinst awk at the end,
idempotent), of TestBed.Codec.LoadVC and TestBed.NVMe.Load, and in
AArdvarkLoader ("IfThere Choices:Boot.TestBed Then X Obey
Choices:Boot.TestBed"). harddisc/extras TestBed,feb source too. QEMU:
"RMLoad Nowhere:Nothing" inserted before LinuxShell: no Repeat error;
SndSetup (RMEnsure SCSILinux ... Error) ran clean, Configure ran, rol-fb
1280x800. 1.0.0065-1 never published.

### rol-modd: the Huawei switch message corrected, sent as usb_modeswitch sends it (17 Nov 2026; riscos-support 1.0.0071-1)

The owner: "look at how armbian treats that USB modem". Armbian (like
Debian/Ubuntu) has usb-modeswitch + usb-modeswitch-data: udev rule
40-usb_modeswitch.rules runs usb_modeswitch for any 12d1 device's
interface 00 of class 08 (ATTR{bInterfaceNumber}=="00"), and
usb_modeswitch.d/12d1:1f01 ("Huawei E353 (3.se) and others",
TargetProductList 14db,14dc) says HuaweiNewMode=1: usb_modeswitch.c sends
"55534243123456780000000000000011062000000101000100000000000000" to the
bulk OUT endpoint, reads the 13-byte CSW from bulk IN, clears both
endpoints, releases the interface. rol-modd's message (since 1.0.0055-1)
had a stray 0: "...11 06 20 00 00 00 01 01 00 01..." against "...11 06
20 00 00 01 01 00 01...": the stick accepted the transfer and ignored
it. Fixed (checked byte for byte against the string), plus the CSW read
and CLEAR_HALTs. Sources: salsa.debian.org debian/usb-modeswitch and
usb-modeswitch-data (2026-05-01). 1.0.0070-1 (below) never published.

### rol-modd: a Huawei stick asked once, through interface 0 (17 Nov 2026; riscos-support 1.0.0070-1)

Raik's logs: "rol-modd: Huawei stick at USB 7/3: asked to switch to its
network mode" twice within 90 ms, no error, and the stick never
re-enumerated (no "USB disconnect"); no network. He says it is an E3272
acting as a router (HiLink, 192.168.8.1 by DHCP); "the old port" was
RISC OS on Linux on a distribution, where usb_modeswitch switched it.
The kernel's usb-storage only handles the old E220 IDs (SET_FEATURE),
not these. usb_modeswitch sends HuaweiNewMode (our message) once, to
interface 0. rol-modd now returns unless bInterfaceNumber is 0 (the
E3272 has two mass storage interfaces: CD and memory card) and remembers
the last bus/device it asked (its start-up scan and the kernel's event
can both report the interface). Built -O2 -static (aarch64-linux-gnu-gcc
13.3, as before). Not tried with a stick.

### PreDesk.AArdvarkLoader a plain file; the Pinebook Pro touchpad's sticky fingers (17 Nov 2026; riscos-harddisc 1.0.0065-1, riscos-kernel-generic 7.2.0-8)

Raik's logs (Pinebook Pro, after support 1.0.0069 / harddisc 1.0.0064):
Wi-Fi joins in 3-4 s every start; the internal NVMe went to NVMeFS ("512
byte sectors: given to RISC OS (NVMeFS)": the first real machine); his
PreDesk.SndSetup failed "Repeat: File 'MixVolume' not found" because
SoundControl (TestBed) loaded after the PreDesk files. The owner: "Move to
plain aardvark loader". harddisc/extras/AArdvarkLoader,feb ("IfThere
Choices:Boot.TestBed Then Obey Choices:Boot.TestBed") replaces
!AArdvarkLoader and mkaardvark.py; the postinst no longer deletes a
PreDesk.AArdvarkLoader (1.0.0063-1's cleanup of 1.0.0062-1's file, which
would now delete the packaged one). QEMU: AArdvarkLoader runs first; a
SndSetup with "RMEnsure SCSILinux 0 Error ..." and "MixVolume 0 0 0 0"
runs clean; with a failing SetUpNet too, the modules still load.

Touchpad: Raik's clicks became Menu then Adjust and the pointer moved only
with the pad held. rol-fb's finger count is the kernel's BTN_TOOL_*, and
BTN_TOUCH up resets it, so the kernel itself kept lifted contacts: the
HAILUCK pad (258a:001e, HID_GROUP_MULTITOUCH, MT_CLS_DEFAULT) drops
releases and only Win 8 classes have MT_QUIRK_STICKY_FINGERS. Patch
kernel/generic-7.2/0202 (riscos-linux): MT_CLS_PINEBOOK_PRO (0x0117:
ALWAYS_VALID, CONTACT_CNT_ACCURATE, STICKY_FINGERS) and an MT_USB_DEVICE
entry (group MULTITOUCH, so the keyboard interface isn't taken).
modules.builtin.modinfo has hid_multitouch.alias=hid:b0003g0002v0000258Ap0000001E.
7.2.0-rol8 (LOCALVERSION; config files updated); 2 min incremental build;
QEMU virt to the desktop. Risk: if the pad sends nothing while a finger
rests still, that finger is released after 100 ms (a still touch could
then be taken for a tap). Not on a Pinebook Pro yet. The wdk kernel
(7.2.0-7.1) is unchanged; the source tree now has the patch for its next build.

### The Dev Kit's GPU firmware: firmware-qcom-soc, two files kept (16 Nov 2026; riscos-kernel-wdk2023 7.2.0-7.1, riscos-support 1.0.0069-1)

The owner asked about GPU drivers in the Pinebook and Dev Kit kernels.
They are already built in (7.2.0-7): lima (Pinebook, Mali-400), panfrost
with devfreq (Pinebook Pro, Mali-T860), msm (Dev Kit, Adreno 690); the
Pinebook dtbs have the GPU on (A64 mali has no status line; the
Pinebook Pro's &gpu is okay). Debian's Mesa has panfrost, lima and
freedreno, and rol-3d opens /dev/dri card and render nodes generically,
so with riscos-risc3d (support 1.0.0068-1) they may draw already:
untested. The Dev Kit lacked a660_sqe.fw and a660_gmu.bin. Debian has
them only in firmware-qcom-soc (20250410-2: 92.5 MB, 305 MB installed,
224 entries; firmware-qcom-media is video only); postmarketOS's
firmware-qcom-adreno-a660 is not Debian's. The owner: do it with dpkg's
path-exclude.

riscos-support's /usr/lib/riscos/qcom-gpu-firmware (run by its postinst
and riscos-kernel-wdk2023's): only where /proc/device-tree/compatible
has microsoft,blackrock; writes /etc/dpkg/dpkg.cfg.d/riscos-qcom-firmware
(path-exclude /usr/lib/firmware/qcom/*, path-include the two files) and
deletes the package's other files already unpacked (from dpkg-query -L,
so init's zap shader in qcom/sc8280xp/microsoft/blackrock, which no
package owns, is kept), then empty directories. No installed firmware
package of the images has files in qcom/ (checked the wdk root's dpkg
lists). riscos-kernel-wdk2023 7.2.0-7.1: 7.2.0-7's files unchanged
(7.2.0-rol7: a repackage, hence .1), Depends riscos-support (>=
1.0.0069-1), firmware-qcom-soc. Tested with dpkg on a scratch root: 187
files removed, two kept, zap untouched, second run silent; a non-Dev-Kit
compatible does nothing; dpkg -i with the same exclusions unpacks only
the two (124K). apt simulation: the upgrade takes both.

### RISC3D part of ROL: riscos-risc3d in the repository, recommended by riscos-support; RISC3D 0.04-7 staged (16 Nov 2026; riscos-support 1.0.0068-1, riscos-harddisc 1.0.0064-1)

RISC3D's handoff (2026-11-16-risc3d-make-riscos-risc3d-part-of-rol.md,
the owner: nobody on ROL should need apt-get install riscos-risc3d) and
its staging requests 0.04-4 to 0.04-7. riscos-risc3d 0.22-1 (md5
5ae4bd15..., the RISC3D project's) is in rolpkg's pool; riscos-support
Recommends it (Depends would be a loop: riscos-risc3d depends on
riscos-support and riscos-harddisc). apt installs a new Recommends on
full-upgrade: simulated with apt from support 1.0.0067-1 and harddisc
1.0.0063-1, the full upgrade installs riscos-risc3d. riscos-risc3d's own
postinst sets apt-again, so rol-info's second pass reads trixie-backports
and Mesa 25.2 comes in under its src:mesa pin.

riscos-harddisc 1.0.0064-1 stages RISC3D 0.04-7 (RISC3D-0.04-7.zip, md5
782b7426...: Linux3D 0.04, the icon, V3DRender 0.15, GPU.Licences and
GPU.GPL-2; types from the zip's Acorn extra fields; Control 0.04-7,
Files with the three new files, Copyright noting V3DRender's GPL).
install-packman-packages gains "upgrade-from": when Status records a
version listed there (RISC3D: 0.04-3, which 1.0.0058-1 installed), the
package's files, record and Status version are updated in place. Without
it riscos-risc3d 0.22-1's restore would add 0.04-7's three new files
beside 0.04-3, unowned, and PackMan would refuse its own upgrade (files
conflict). Tried on copies of HardDisc4: 0.04-3 recorded (updated; a
second run does nothing), no record (installed), 0.04-8 recorded (left).
The staged tree lives in the image root (img/rootg58), not a repository.
Not tried: the whole update on a machine, Mesa from backports through
Updates. Images: to be built with riscos-risc3d installed (owner: no
image respins for now).

### PreDesk.TestBed never ran after a failing PreDesk file: !AArdvarkLoader (16 Nov 2026; riscos-harddisc 1.0.0063-1)

George Greenfield (Pi 4B, FileCore SSD on USB): no drive icon on 5.31-30,
fine on 5.31-29. His logs: Linux gives the disc to RISC OS (rol-usbd:
"given to RISC OS (SCSIFS)"); RISC OS's PreDesk run reads ARPlayer,
DALimit, DiscSetup, SetUpNet, then "Repeat: Syntax:*IfThere <file> then
<command> else <command>", then Configure. No TestBed: SCSILinux and the
rest never loaded. Repeat (BootCmds c/repeatcmd) stops at the first
command that errors unless given -continue; 5.31-30's IXFS gives names
sorted, so TestBed is after SetUpNet (up to -29: ext4's hash order, and
TestBed happened to be earlier). The owner: "can we add an
AArdvarkLoader? that loads before everything to load testbed?"

riscos-harddisc's postinst moves Choices/Boot/PreDesk/TestBed to
Choices/Boot/TestBed (with what users and earlier updates added) and
writes PreDesk/AArdvarkLoader,feb: "IfThere Choices:Boot.TestBed Then
Obey Choices:Boot.TestBed". Moved, not run from where it was: left in
PreDesk it would run twice (the sound modules re-initialised twice).
Its later additions go to the new place. Tried under QEMU: a PreDesk
SetUpNet with "IfThere Nowhere:Nothing" gives George's log and no NVMe
disc icon; with the postinst's step applied, AArdvarkLoader runs first
and the icon is there.

1.0.0063-1 (the owner: "Create an icon for AArdvarkLoader and add it to
sprites in its boot"): an application, harddisc/extras/!AArdvarkLoader
(!Boot: IconSprites; !Run: the same, then Choices:Boot.TestBed once,
AArdvarkLoader$Loaded; !Sprites, !Sprites22, !Sprites11 drawn by
mkaardvark.py: sprite names are 12 characters, so "!aardvarkloa" and
"sm!aardvarkl", which the Filer finds), in the package at
Choices/Boot/PreDesk. An application there is run in BootRun's second
pass ("Repeat BootRun ... -directories"), after the files, and that pass
runs even when the files' pass stopped at an error (George's log:
Configure ran). So it no longer runs before the other files, as
1.0.0062-1's file did, but after them and before Configure; "!A" is
first among the applications. 1.0.0062-1 was not published; the postinst
removes its file. Tried under QEMU with the failing SetUpNet: the log
shows PreDesk.!AArdvarkLoader after the Repeat error, the NVMe disc's
icon is there, and the Filer shows the aardvark. To do at the next image build: the image's own
start-up files (stage/root has PreDesk/TestBed; the postinst moves it
when the package is configured). Not known: what is in George's
SetUpNet (asked).

### A start-up stall: the timer signal left blocked after a trap; NVMe power saving off on a Pi 5 (16 Nov 2026; NativeSupport 0.49, riscos-support 1.0.0067-1)

About one start in 25 under QEMU stopped with the hourglass, in
PreDesk.TestBed or as the desktop started, RISC OS's thread asleep in
epoll_pwait with no timeout. Three were seen before any log was kept
(the owner: "you should have saved the logs"). Caught with a watcher in
the test image (the init wrapped by a script that samples
/proc/PID/task/*/status and syscall, each start's serial log kept): 57
starts, 2 stalls. In both the thread had the port's interrupt signals
blocked (SigBlk ffffffffbffbfa15) with the timer's signal (40) held by
Linux (ShdPnd bit 39), and vcpu->irq_pending 0, a state the HAL's own
code doesn't make: it keeps those signals blocked exactly while an
interrupt waits (irq_signal_handler leaves them blocked; HAL_IRQClear
unblocks). The stack: BASIC (TestBed.NVMe's Wait) in a SWI, the kernel
in Portable_Idle, __PVirt_WFI.

Cause: NativeSupport's SIGILL handler. OS_SynchroniseCodeAreas's cache
flush (a trap site; every module load and program start) is made with
interrupts off, so a tick that arrived just before is waiting and the
signals are blocked: that mask is saved in the trap's frame. The handler
runs RISC OS SWIs (sync_patch: OS_Module, OS_ChangeEnvironment;
da_place), the SWIs take the waiting interrupt, HAL_IRQClear unblocks
the signals, and the handler's sigreturn puts the saved mask back:
blocked, nothing waiting. No timer signal again; RISC OS runs on without
ticks and sleeps for good when it next idles.

0.49: ill_handler and fault_handler note irq_pending on entry, and when
it has changed by the time they return, set the frame's uc_sigmask to
match (sigmask_settle; both directions, counted, shown by
*NativeSupport). With a build that also wrote a line each time: 60
starts, 8 corrections (all in PreDesk.TestBed), no stalls. Not
explained at first: 8 in 60 is more often than the stall was seen (2 in
57). A second run of 0.48 with a 0.1 s watcher: 16 starts, 2 with the
signals blocked and a tick held, both stalls, none that recovered. So
the rate varies with timing and there is no recovery. Not
changed: the HAL (a ROM change; __PVirt_WFI could refuse to sleep with
the signals blocked and nothing pending, as a second defence).

riscos-support 1.0.0067-1's postinst also adds
"nvme_core.default_ps_max_latency_us=0 pcie_aspm=off" to cmdline.txt on
a Pi 5, 500 or CM5 (/proc/device-tree/model), once, keeping
cmdline.txt.old: andym's Argon ONE UP lost its NVMe drive when idle
(battery icon gone, "Disc Error") and ran for hours with them. Tried on
a copy of the file only (this container can't mount FAT).

### NVMe drives through NVMeFS, as on RISC OS itself; 4K sectors (16 Nov 2026; riscos-support 1.0.0066-1, riscos-harddisc 1.0.0061-1)

Chris Hall's internal NVMe drive has a RISC OS partition with 4K sectors;
SCSIFS takes 256, 512 and 1024 only, so 1.0.0061-1 left it alone. Chris
Gransden noted a 4K drive on a USB adapter gives SCSIFS's "Sector size
not supported" on RISC OS itself too; the owner, that RISC OS does read
4K internal drives with the right drivers: RISC OS Open's NVMeFS, with
NVMeDriver (the PCI hardware) under it and NVMeFiler for the icon
(ROOL's NVMeSupport archive; RISCOSbits, Stader Softwareentwicklung and
RISC OS Open; BSD). The owner supplied the archive and the sources of
NVMeFS and NVMeDriver.

Here Linux owns the hardware, so:

- **modules/NVMeLinux** (new; the module is called NVMeDriver, 0.52, and
  has NVMeDriver's SWI chunk &5A5C0): ControllerEnumerate,
  ControllerAccessInfo, ControllerInfo, GetResult and Transfer, as
  NVMeDriver's doc/Concept_Driver.txt describes them. Each drive is a
  controller with one namespace. Transfer does the command at once:
  Identify (namespace: size in sectors and one LBA format; controller)
  from what Linux says of the drive, Read, Write, Verify and Flush as
  pread64/pwrite64/fsync through IXSupport_LinuxSyscall, the data found
  from the command's PRP entries (system memory, one 4096 byte page an
  entry, the second entry a list when there are more than two, the
  last slot of a list page the next page). The result block gets NVMe's
  status; completion type 2's routine is called from a transient
  callback, 6's at once, 1 and 5 by Service_NVMeDriverTransferDone. At
  most 128 KB a command (NVMeFS splits). Service_NVMeDriverStarted is
  sent from a callback after it starts, Dying when it goes.
  `*NVMeDevices` lists the drives. `NVMeLinux$Test` (a Linux path) and
  `NVMeLinux$TestSector` make a disc image a drive, for testing.
- **OS_MMUControl 2**: NVMeFS calls it (flush) before copying data and
  takes an error as a failed transfer; the port's kernel has no
  OS_MMUControl at all (`MMUControlSWI * NoSuchSWI` in s/Linux). The
  module answers reason 2 with no error, on the SWI vector as
  MemMapEntries takes its SWIs, unless the kernel answers it. **To do in
  the ROM:** OS_MMUControl in the port's kernel (reason 2 at least).
- **rol-discd**: a FileCore disc on an NVMe drive is listed in
  /riscos/mediactl/nvme (device, bytes, name, sector size) and not in
  filecore-internal, so SCSILinux no longer sees it; its sector size and
  its disc record's must agree. The file is only there when there is
  one. Other internal discs as before (over 1024 byte sectors: left
  alone).
- **HardDisc4** `TestBed.NVMe`: ROOL's NVMeFS 0.05, NVMeFilerSA 1.16 and
  Wait (unchanged binaries), their LICENSE and ReadMe, our NVMeDriver,
  and `Load`; PreDesk's TestBed runs Load when mediactl.nvme is there.
  ROOL's own !Run (which wants BCMSupport and PCI, and loads the
  hardware driver) is not used.

Tested (QEMU, generic image; kernel 7.2.0-7):
- 512 byte sectors, a disc image through `NVMeLinux$Test`: HForm 2.78
  formats it through NVMeFS (it finds the drive, model and firmware
  strings from ControllerInfo); a 300 KB file and Utilities (227 files)
  copied on and back are identical; *Verify OK. 1163 reads, 811 writes.
- The same disc on an emulated NVMe drive (`-device nvme`): rol-discd
  gives it to NVMeFS, the modules load at start-up, NVMeFiler's icon
  appears, the file reads back identical; and identical again through
  SCSIFS (SCSILinux$Test on a copy).
- 4K sectors: 12 transfers of 4 KB to 266 KB written and read back with
  NVMeFS_DiscOp (a disc record given), on a disc image and on an
  emulated NVMe drive with 4096 byte blocks (a boot block made up to
  get it past rol-discd): all match, the image checked from outside too
  and nothing written elsewhere.
- **Not tested:** a real NVMe drive, a partition on one, more than one
  drive, background transfers (NVMeFS's experimental -bg).
- **A real 4K FileCore disc (later the same day).** The owner supplied
  RISCOSbits' formatter (!NVMe4kFmt 0.05, Anton Reiser) and their
  FreeNVMe modules (NVMeFS 0.04 of 25 Mar 2025, which has the
  NVMeFS_DriveDetach and DriveAttach SWIs the formatter needs; ROOL's
  0.05 has not). Neither is in any package. An emulated NVMe drive of
  512 GiB with 4096 byte blocks (a sparse file; a boot block made up to
  get it past rol-discd) with our NVMeDriver and FreeNVMe's NVMeFS:
  the formatter shows the drive (model, 512.0 GiB, LBA size 4096, one
  LBA format) and formats it ("FileCore drive found: 512GiB, 16k
  LFAU"; the disc record: log2 sector size 12, 1026 zones). Then, as
  shipped (rol-discd, our NVMeDriver, ROOL's NVMeFS 0.05 and filer):
  the icon at start-up; a 3 MB file, Utilities (227 files) and Apps
  (317 files, 39 MB) copied on and back, all identical; after a restart
  *CheckMap "Map good", *Free 536,779,712 KB free, *Count 545 files,
  the file identical again. *Verify of the whole 512 GiB wasn't waited
  for (and Escape doesn't stop it). The formatter's CHANGE (the drive's
  own LBA size: NVMe's Format command) is answered "invalid opcode":
  that is the drive's, and Linux's.
  The 2 GB limit of `NVMeLinux$Test` images (no O_LARGEFILE) was found
  here: "No NVMe drives" with a 2 GB image.
- **Seen three times today, not explained:** a start-up that sits with
  the hourglass and an idle processor (RISC OS in its idle wait), twice
  in PreDesk or at the desktop's start with a FileCore disc present,
  for minutes; one ended when Escape was pressed, one didn't end with
  Shift, the next start of the same image was normal. ROOL's Wait
  (51 BASIC WAITs: vertical syncs, which the port makes from its
  ticker) is in the NVMe start-up, but the first time was before NVMe
  existed here. To look into (the ticker, or a tick lost while a
  module is in a Linux call).
- **NVMeFS only sees a failure whose NVMe status code has one of its
  low seven bits set** (it masks the code with &7F; NVMe's is eight
  bits). NVMe's own "LBA out of range" (&80) and "write fault" (&280)
  therefore passed for success: found when a transfer past the end of a
  drive "worked" (NVMeFS handed back its own buffer). The driver (0.52)
  gives "invalid field" and "data transfer error" for those, and a
  compile-time check keeps every status it can return visible. Tested:
  a transfer past the end now gives "NVM operation Write failed on
  Drive 5".
- Built with riscos-crossdev 1.11's toolchain (GCCSDK GCC 10.2.0), the
  release tarball from GitHub (sha256 checked); SCSILinux rebuilt with
  it is byte for byte the shipped one. The first build (0.50, in
  riscos-harddisc 1.0.0060-1, never published) was made with Ubuntu's
  arm-linux-gnueabihf GCC 13, the toolchain not being on the build
  machine; all the tests above were run again with the crossdev build
  (the 512 byte copy and Verify on the emulated drive, the 4K sector
  transfers).

### The FAT partition as !Boot.Loader (16 Nov 2026; riscos-support 1.0.0065-1)

Asked on the ROOL forum: "is there an easy way to access the firmware
partition from within RISC OS?" There wasn't: init mounts partition 1 of
the disc Linux runs from only for a moment (the reset files at the
start, the logs now and then and at the end). On a Pi running RISC OS
itself it is !Boot.Loader, and the owner asked for the same, with no
icon. (A first version, riscos-support 1.0.0063-1 and riscos-harddisc
1.0.0059-1, had rol-usbd mount it as /riscos/media/Loader with a hard
disc icon from !DiscIcon; neither was published, and rol-usbd and
!DiscIcon are as they were.)

init (`loader_mount`, after `media_setup` and before RISC OS starts, so
that RISC OS's own view of the files has it) mounts the partition over
/riscos/HardDisc4/!Boot/Loader: vfat, RISC OS's user's (uid and gid
1000, fmask 0133, dmask 0022), shortname=mixed, flush. Being the first
and lasting mount, its options are the ones the partition keeps; init's
log-copying mounts and the kernel packages' install-boot-files share it
and write as root as before. `fat_umount_all` already unmounts every
mount of the partition at the end, so it is left clean.

The CMOS RAM file is /riscos/HardDisc4/!Boot/Loader/CMOS (rol-fb's
--nvram), so with the partition mounted there it is the partition's
file, as on a Pi. The first time, HardDisc4's copy is written to the
partition (read before mounting); at the end the partition's copy is
read while still mounted (`loader_keep_cmos`) and written to
HardDisc4's own directory underneath once it isn't (`loader_put_cmos`),
so a start without the partition (no FAT there, a write-protected card,
an older riscos-support) has the same settings. If the mount fails
RISC OS runs as before, from HardDisc4's directory.

Tested (QEMU, generic image): `*Cat` of !Boot.Loader lists the device
trees, config.txt, cmdline.txt, kernel8.img, LOGS, CMOS; `*Create`
there works and the file is on the partition afterwards;
`*Configure MouseStep 3` changed CMOS on the partition and the same
bytes were in HardDisc4's copy after shutdown; LOGS still written;
fsck.fat finds the partition clean. Not tried on a Pi or the Dev Kit,
nor a kernel update end to end. A file saved there with a RISC OS type
and no extension gets `,xxx` on its name, as on a USB FAT disc.

CMOS.bak (1.0.0065-1; 1.0.0064-1, without it, wasn't published): the
owner asked for a backup, to protect the CMOS over the move. When init
first puts HardDisc4's CMOS on the partition it also writes it there as
CMOS.bak, if there is none; and riscos-support's postinst copies
!Boot/Loader/CMOS to CMOS.bak at every update (whichever directory is
there at the time: HardDisc4's before the first restart, the
partition's after). Tested: CMOS removed from the partition, started,
shut down: CMOS and CMOS.bak there, identical to HardDisc4's; the
postinst lines run against a copy.

### Touchpads: hold with one finger, drag with another (16 Nov 2026; riscos-support 1.0.0062-1)

Raik (Pinebook Pro): "With Touchpad hold Select and move a window etc.
is not possible". rol-fb's touchpad code scrolled whenever two fingers
were on the pad, button down or not, and took positions from ABS_X and
ABS_Y alone, which are the first finger's: the one that holds the pad
down and stays still. Now, while the pad's button is down
(`pressed_bit`), movement moves the pointer however many fingers there
are; and each finger is followed in its own multi-touch slot
(ABS_MT_SLOT, ABS_MT_TRACKING_ID, ABS_MT_POSITION_X/Y; the current slot
read with EVIOCGABS at start), the pointer taking the movement of the
finger that moved most and scrolling the fingers' average. A pad with
no slots works from ABS_X/Y as before. Tested by compiling rol-fb.c
into a harness that feeds read_input made-up events through a pipe:
one finger moving, press then a second finger dragging (moves, no
wheel), two fingers without the button (wheel, no move), a tap, one
finger pressing and dragging, and a single-touch pad. Not yet on a real
pad.

### RISC3D staged as a PackMan package (16 Nov 2026; riscos-harddisc 1.0.0058-1)

RISC3D's handoff (`2026-11-16-risc3d-packman-on-rol-too.md`), at the
owner's direction: one PackMan package, RISC3D, on every system, and
RISC OS on Linux's distribution carries it as it does RDPServer and
Folio. `/usr/share/riscos/packman/RISC3D/`: the `!Boot/Resources/!RISC3D`
tree from `RISC3D-0.04-3.zip` (md5 6f1f84ca…: !Boot, !Run, !Help,
!Sprites, !Sprites11, RISC3D 0.04, GPU.Linux3D 0.03, GPU.ReadMe), Info
(Control written here to the package's description: Components
`Resources.!RISC3D (Movable)`, arm32, MIT; Copyright; Files), status
`RISC3D 0.04-3 installed`, and an adopt list of the files riscos-risc3d
0.19-1 to 0.21-1 put there unrecorded. No lookat: !Boot boots
Resources. (The staged trees live in the package, not in a repository:
the .deb is the record.) Tested: install-packman-packages on a fresh
HardDisc4 and on one with a 0.21-1-style copy (installed once, Status
line and Info written, second run does nothing); under QEMU without
rol-3d RISC OS starts cleanly and `*RISC3D` reports Linux3D registered,
"not known yet whether on a GPU". riscos-risc3d 0.22-1 (theirs) is to
drop its RISC OS files and depend on riscos-harddisc (>= 1.0.0058-1).

### Internal FileCore discs with sectors over 1024 bytes are left alone (15 Nov 2026; riscos-support 1.0.0061-1)

Chris Hall (CM5 Lite, now working with the update): his NVMe drive's
RISC OS partition (864 GB, 4K sectors) appears as SCSI::4 and says
"Sector size not supported". rol-discd's test (FileCore's boot block
checksum, a sensible disc record, a size that fits) accepted it:
rightly, it is FileCore, but SCSIFS (`s/ScsiFs20`) takes a READ
CAPACITY block size of 256, 512 or 1024 only (FileCore itself is built
with BigSectors, 2K and 4K). rol-discd now reads the device's sector
size (BLKSSZGET) and leaves a disc alone, with a line in the kernel
log, if that or its record's is over 1024. Tested (QEMU): a virtio disc
with 4096-byte logical blocks and a made-up boot block is not given; a
512-byte one beside it is. **To come:** SCSIFS taking 2048 and 4096
(a ROM change; it needs a real 4K FileCore disc image to test against
before anyone's drive is opened for writing). rol-usbd unchanged.

### Ovation Pro from HardDisc4: IXFS gives a directory's names in order (15 Nov 2026; riscos-rom 5.31-30)

George Greenfield and David Pitt: Ovation Pro started from HardDisc4
gives "Unknown identifier DOTTED at line 52 in
<OvationPro$Dir>.Library.!MenuLib", then eight more of the kind, and an
icon bar icon with no menu; from a RAM disc it runs ("an IXFS only
thing").

- **Cause:** Ovation Pro loads the script files of its `Library` and
  `AutoRun` directories in the order OS_GBPB gives them, and later ones
  use names earlier ones define. FileCore gives a directory sorted
  without regard to case. IXFS (`mixed/Linux/IXSupport`, `c/fs` and
  `c/read_directory`) handed over getdents' order, which on ext4 is by a
  hash of the name.
- **Fix (riscos-5.31-source):** the whole directory is read and sorted
  when a read of it starts (by the name as RISC OS sees it: no `,xxx`,
  '.' as '/', letters without case; equal names by Linux's own), and the
  place OS_GBPB hands back is a position in that order. A read of another
  directory in between makes it read and sort again and carry on from
  the same place (as it re-read and skipped before). The directory is
  closed at its end, as before, so nothing of ours keeps a disc busy.
- **Built** with RISC OS Open's DDE 32d under QEMU, in a 1.0.0057 image
  with the source at HardDisc4.ROLSrc and `nightly/BuildROM` run in a
  task window from a Tasks file: 105 minutes from nothing. (The build
  machine of 5.31-28 and -29 was lost with the container; this is how
  to make it again: the DDE's `AcornC/C++`, `Programming` and `Apps.DDE`
  beside ROLSrc, its `Developer.!System` modules merged into !System,
  `Kernel/hdr/AutoVersion` written by hand.)
- **Tested (QEMU):** `tests`-style BASIC program at start-up: a directory
  of 312 names read whole (OS_GBPB 9), 7 at a time (10) and one at a
  time with another directory read between every call: in order each
  time, all 312, and the other directory's 42. Desktop, Filer windows of
  HardDisc4 and IXFS:$, `*Cat` in order. The same code against a
  separate sort on Linux (713 names). **Not run with Ovation Pro.**

### A battery icon; I2C and multi-touch touchpads in the Pi kernel (15 Nov 2026; riscos-support 1.0.0058-1 and 1.0.0059-1, riscos-harddisc 1.0.0056-1, riscos-kernel-pi 6.6.78-15 and -16; images 1.0.0058)

Andy (an Argon ONE UP, a laptop round a Compute Module 5) asked for a
battery gauge (its gauge is on I2C at &64) and said the pointer follows
the pad absolutely. The owner: an icon beside the display's when a
battery is found, showing how full it is, changed when plugged in, with
a window like the Filer's free space one giving the percentage and time.

- **init: `battery_daemon`.** Every 10 s the first supply of type
  Battery in /sys/class/power_supply (not `scope` Device, not `present`
  0) is written to `/riscos/battery/status`: `percent=` (capacity, or
  energy or charge now over full), `state=` (charging, discharging, full,
  idle), `minutes=` (time_to_empty_now or time_to_full_now, or what is
  left over power_now or current_now; -1 unknown), `mains=` (any other
  supply online), `name=`. No battery: no file. Checked on Linux with
  stand-in directories (seven cases).
- **!Battery** (`harddisc/extras/!Battery`, BASIC; in
  !Boot.Resources, started by !DiscIcon's !Run as !NetWatch is): polls
  the file (10 s; 2 s with its window open). Icon made at the right of
  the bar (so beside the display's) only when the file is there, and
  removed if it goes: sprite `rolbat0`..`10` by tenths, `rolbatc0`..`10`
  with a flash when on the mains (charging, full, or idle with mains),
  the percentage as its text. Select or Adjust: a window above the bar
  with the charge as a bar (Wimp green, orange at 25% and under, red at
  15% and under), the state and "Time left" or "Time to full". Menu:
  Quit. Sprites drawn by `harddisc/extras/mkbattery.py`.
- **Tested (QEMU, stand-in status files):** 85% discharging (icon,
  window "2 h 15 min"), 12% charging (flash, red, "Time to full 48
  min"), 100% full on the mains, the menu; with the new init and no
  battery the file is removed and there is no icon. **No machine with a
  battery has run it.**
- **riscos-kernel-pi 6.6.78-15** (`6.6.78-v8-rol15`): I2C_CHARDEV,
  I2C_DESIGNWARE_PLATFORM (the Pi 5's I2C buses are the RP1's: there were
  none), HID_MULTITOUCH (off in the Pi kernel, on in the generic one:
  without it a precision touchpad is seen by rol-fb as a tablet),
  I2C_HID_OF, BATTERY_CW2015; in `kernel-modules.sh` too. Started under
  QEMU as a raspi3b: RISC OS starts, cdc_ether loads. Not tried on a
  Pi 5 or the Argon.
- **The Argon ONE UP's battery (riscos-kernel-pi 6.6.78-16,
  riscos-support 1.0.0059-1):** the owner pointed to Jeff Curless's
  driver (github.com/JeffCurless/argon-oneup, `battery/oneUpPower.c`,
  GPL-2.0-only): the gauge is a CW2217 at &64 on i2c1; the driver loads
  the battery's profile and registers `BAT0` and `AC0`. Kept unchanged
  in `images/argon-oneup/` (`kernel/pi-6.6/argon-oneup/` in
  riscos-linux) with its overlay source; built out of tree against the
  Pi kernel (`updates/oneUpPower.ko`, alias
  `of:N*T*Cargon40,oneup-battery`, so rol-modd loads it) and
  `overlays/argon-oneup-battery.dtbo` goes in the boot files. The user
  adds `dtparam=i2c_arm=on` and `dtoverlay=argon-oneup-battery` to
  config.txt: nothing tells an Argon from another CM5 carrier, so it
  isn't done for them. The driver gives `time_to_empty_avg`, not
  `_now`: init reads the average too. Its low-battery power-off
  (`orderly_poweroff` under 5% unplugged) is left on. 6.6.78-15 and
  1.0.0058-1 were delivered but not published; -16 and 1.0.0059-1
  replace them. **Built only: no Argon ONE UP here.** Andy's touchpad
  is still to be confirmed once the kernel has run.
- **Safe shutdown (riscos-harddisc 1.0.0057-1, riscos-support
  1.0.0060-1; the owner's request):** !Battery, on the battery (not
  plugged in): at 10% `VDU 7` and its window with "Battery low: plug in
  soon"; at 5% `TaskManager_Shutdown` with &48 (Message_Shutdown, power
  off; PreQuit is broadcast, so programs with unsaved work object as
  usual); at 3% &4A (no PreQuit). Without power-off support the same
  without bit 6. Each once, until plugged in or back above 10%. init
  writes 2 to `/sys/module/oneUpPower/parameters/soc_shutdown` so the
  Argon driver's own power-off (default 5%) is only a backstop. QEMU,
  stand-in figures: warning at 9%; at 5% and at 3% RISC OS shut down
  and the machine turned off (QEMU ended, 84 s from start). Not tried:
  a program objecting; a real battery. (BASIC note: a variable named
  FORCE% is FOR CE%: "Mistake"; the thresholds are lowat%, critat%,
  forceat%.)
- **Images 1.0.0058:** `mkroot58.sh`, `mkgen58.sh`, `mkwdk58.sh`
  (1.0.0057's with the packages above).

### Wimp$ScrapDir one character too long for the C library: temporary files in $.tmp (15 Nov 2026; riscos-harddisc 1.0.0055-1)

Chris Gransden: a ROM build on a RAM disc (which got "much further"
with 5.31-28's FileCore fixes) stops at Messages with "Internal error:
abort on data transfer at &2085C0E4" in the SharedCLibrary, then
srcbuild's "Error cannot open temp log file '$.tmp.xf701e467'".

- **The abort** (his log's fault reports): a C library stdio routine
  entered with a null FILE pointer: reads at &24 and &0 (the null
  pointer page's "!!!!NULL.POINTER.DEREFERENCE!!!!" text, r2 = "EFER"),
  then a read through that text as a pointer. The caller is perl
  (Messages' `Utils.HelpAppend`: `glob()` reads its result through a
  temporary file) printing "%s\n" to a file it failed to open.
- **Why it failed to open:** `_sys_tmpnam_` (RISC_OSLib c.armsys) reads
  `Wimp$ScrapDir` with `_kernel_getenv` into L_tmpnam - 10 = 70 bytes,
  69 characters, and on any error uses `$.tmp`. On RISC OS for Linux the
  variable is `IXFS::ROL.$.riscos.HardDisc4.!Boot.Resources.!Scrap.ScrapDirs.ScrapDir`:
  70 characters since discs got the name ROL (5.31-16); on a Pi it is 58.
  So every C program's tmpnam/tmpfile used `$.tmp` on the current disc:
  `IXFS::ROL.$.tmp` is Linux's /tmp, which exists, so builds on HardDisc4
  worked; a RAM disc has no `$.tmp`.
- **Fix:** riscos-harddisc's postinst adds two lines to
  `!Boot.Choices.Boot.PreDesk.TestBed` (which runs after !Scrap): where
  the two variables have exactly those values, they are set again from
  `<IXFS$HardDisc4>` (`IXFS:$.riscos.HardDisc4…`, 65 characters; + the
  10 of ".xNNNNNNNN" is inside the library's 80).
- **Tested (QEMU):** the lines in 1.0.0057's generic image: `*Show
  Wimp$Scrap*` gives the two short names. Not tested: a C program's
  tmpfile from a RAM disc, or the ROM build (Chris).
- Not changed: the C library's 69 characters (programs linked with
  ANSILib carry their own copy, so the variable is the place).

### Windows Dev Kit 2023: a GPU test image (15 Nov 2026; private test build 1, not a release)

The owner asked for a Dev Kit image with the graphics drivers in, for
Chris Gransden to try. The kernel side was already there (DRM_MSM with
the Adreno driver built in, the GPU and its zap shader enabled in
blackrock's device tree; Chris's build 7 log of October had the GPU
bound and only `a660_sqe.fw` missing). What was missing is user space
and firmware:

- **Firmware:** 7.2's Adreno 690 entry asks for `a660_sqe.fw` and
  `a660_gmu.bin` (not a690_gmu.bin), both in Debian's
  `firmware-qcom-soc` 20250410-2 (trixie, non-free-firmware; 305 MB
  installed, most of it other machines'). The zap shader
  (`qcdxkmsuc8280.mbn`) is Microsoft's and init already copies it from
  the Windows drive.
- **Mesa:** Debian's, 26.1.6-1~bpo13+1 from trixie-backports as
  riscos-risc3d 0.19-1 pins it (`msm_dri.so`, freedreno), without
  Recommends (no Vulkan drivers): 42 packages, 139 MB to download.
- **RISC3D:** riscos-risc3d 0.19-1 (rol-3d, the RISC3D and Linux3D
  modules, its PreDesk file), and RISC3D's test kit 34 as a zip in
  HardDisc4.TestBed.
- **How:** `images/mkwdk-gpu-test.sh`: the packages are worked out by
  apt on the build machine against the image's dpkg status, then
  installed by apt itself inside the image, started under QEMU with the
  Dev Kit's own kernel (it has virtio drivers) and a stand-in init;
  then the image is rebuilt from that root with `mkwdk57.sh`.
  `GPU-TEST.txt` on the EFI partition (`README-WDK2023-GPU-TEST.txt`)
  says what to try and which logs to send.
- **Checked:** apt exit 0, `dpkg --audit` clean, `rol-3d --check` in
  that machine: Mesa 26.1.6 loads and draws (llvmpipe, there being no
  GPU). **Nothing here has run on a Dev Kit**: the Adreno's start-up
  (firmware, zap, GMU), freedreno, and rol-fb's overlays on the DPU's
  planes are all untried. xz: 314 MB.

### Sound through a Raspberry Pi's HDMI ports: IEC958 subframes (15 Nov 2026; riscos-support 1.0.0057-1)

Norman Lawrence (ROOL forum; Pi 5, and a CM5 on a Waveshare board): sound
plays through a USB device and not through HDMI. The owner asked whether
only certain HDMI ports carry sound. Either does; the fault was ours and
on every Pi: vc4's HDMI sound device takes one format,
`SNDRV_PCM_FMTBIT_IEC958_SUBFRAME_LE` (vc4_hdmi.c, in the 6.6 Pi tree and
7.2 alike; ALSA programs get there through alsa-lib's iec958 plug-in),
and rol-snd, which talks to the kernel directly, only ever asked for
S16_LE, so HW_PARAMS failed ("won't take 16-bit stereo"). Sound had only
been tried under QEMU (HDA, virtio, USB audio) and with USB devices.

- **rol-snd** tries S16_LE at each rate as before, then
  IEC958_SUBFRAME_LE (32-bit subframes, 64-bit frames) at each rate, then
  each format with the card choosing the rest. For an IEC958 card it
  packs each sample as alsa-lib's plug-in does: preamble in bits 0 to 3
  (8 at the start of a block of 192 frames, 2 for a first subframe, 4 for
  a second), the 16-bit sample in bits 12 to 27, the channel status bit
  in 30 (consumer, PCM, original, the card's rate) and the parity of bits
  4 to 30 in 31. The log line says "as IEC958".
- Tested: the packing against a separate implementation of alsa-lib's
  rule (1000 subframes over a block boundary and split calls: identical);
  the 16-bit path under QEMU with a USB audio device (card opened at
  48000 Hz, sound written). **Not tested on a Pi's HDMI:** QEMU has no
  vc4 sound. If still silent, ask for `/riscos/sound/log.txt` and
  `/proc/asound/cards`.

### Driver modules: Wi-Fi, Ethernet and mobile broadband adapters; Compute Module USB (14 Nov 2026; riscos-kernel-pi 6.6.78-14, riscos-kernel-generic and -wdk2023 7.2.0-7, riscos-support 1.0.0055-1 and 1.0.0056-1; firmware from Debian; images 1.0.0056)

Raik (a Huawei stick that works only after Armbian has switched it; the
Pinebook Pro's own Wi-Fi unreliable) and the owner's question: can as
many Wi-Fi adapters as possible be supported. Until now the kernels had
no loadable modules and only the machines' own drivers.

- **Kernels with modules** (`kernel/pi-6.6/config`, `kernel/generic-7.2/config`, `kernel/wdk2023-7.2/config`; `kernel/generic-7.2/0100-build-trims.patch` no longer removes the other makers' Wi-Fi drivers from Kconfig). `images/kernel-modules.sh` makes each
  configuration from the one without: `CONFIG_MODULES` on (no versions,
  no signatures, no compression), the drivers in its list as modules, and
  a check that nothing built in was demoted to a module (Kconfig does
  that when a built-in driver's library is asked for as a module: they
  are put back). 162 modules in the Pi kernel (19 MB), 159 in the
  generic one (21 MB), 163 in the Dev Kit one (21 MB). Local versions `-v8-rol14` and `-rol7`, so the
  releases are `6.6.78-v8-rol14+` and `7.2.0-rol7` (build 7.2 with
  `LOCALVERSION=` on make's command line, or the tree's git state adds
  `-dirty`). Modules are staged with `INSTALL_MOD_STRIP=1
  modules_install` and shipped in the kernel packages at
  `/usr/lib/modules/<release>`.
- **Left out on purpose:** `cdc_subset`, `net1080`, `plusb`, `zaurus`,
  `int51x1`, `kalmia`, `cx82310_eth` (old host-to-host cables and
  oddities). With no udev there is no ordering between drivers that
  match the same device, and `cdc_subset` took QEMU's USB network
  adapter before `cdc_ether` could.
- **The built-in firmware is unchanged.** The files the kernels embed
  (`CONFIG_EXTRA_FIRMWARE`: the Pis' and Pinebooks' Wi-Fi, the regulatory
  database) were cut out of the released 6.6.78-11 and 7.2.0-4 images by
  the kernel's own table of them, so they are byte for byte the same.
- **`images/fe/rol-modd.c`** (new): reads `modules.dep` and
  `modules.alias`, matches each device's modalias (fnmatch), loads the
  module after what it depends on (finit_module). One pass over
  `/sys/devices` at start-up, then the kernel's uevents (netlink). init
  runs it once and waits (up to 10 s) before starting the network, then
  leaves one running. `/riscos/modules/blacklist`, `/riscos/modules/load`.
  Options `-v -1 -n -m DIR -a ALIAS`. Logs to `/dev/kmsg`.
- **Huawei sticks:** a Huawei (12d1) device whose only interfaces are
  mass storage is sent the usual switch message on its bulk OUT endpoint
  through usbfs. Not tried with a real stick.
- **`rol-netd`:** of several wired interfaces, the first with a link
  (each is brought up to see); of several Wi-Fi ones, a USB one first.
- **Compute Modules:** the kernel-pi package's postinst adds `[cm4]
  otg_mode=1` and `[cm5] dtoverlay=dwc2,dr_mode=host` to `config.txt`
  once (unless it has an `otg_mode` or `dtoverlay=dwc2` line), and the
  boot files gain `overlays/dwc2.dtbo`. Chris Hall's CM5 Lite: no
  keyboard or mouse, USB drives ignored, black screen starting from USB.
  The IO boards' USB sockets hang off the module's own (dwc2) port,
  which the firmware leaves as a device port. Untried on a Compute
  Module.
- **Firmware: Debian's packages.** The kernel packages depend on
  `firmware-realtek`, `firmware-mediatek`, `firmware-atheros`,
  `firmware-misc-nonfree` (and `firmware-iwlwifi`, generic and Dev Kit),
  from Debian's `non-free-firmware` section. The images' package
  sources had `main` only: riscos-support's postinst adds the section
  to Debian's entries, and leaves `/var/lib/riscos/apt-again`, on which
  `rol-info` (run by Updates when apt has finished) does `apt-get
  update` and a second `full-upgrade`: in the first the kernel is kept
  back (its dependencies can't be met yet), in the second it and the
  firmware go in. `CONFIG_FW_LOADER_COMPRESS` (xz, zstd) is on in case
  Debian's files are compressed. (The first build of the day, 6.6.78-12
  / 7.2.0-5 / support 1.0.0054-1, had firmware packages of our own made
  from linux-firmware, riscos-firmware and riscos-firmware-cards; they
  were never published, the owner preferring not to host firmware.)
- **6.6.78-14 and 7.2.0-7** add `firmware-ath9k-htc` and
  `firmware-carl9170` (Debian main) to the kernels' dependencies: every
  module's firmware names (modinfo) were checked against the file lists
  of Debian's packages, and ath9k_htc's and carl9170's were in none of
  the five. (Also in none, left: brcmsmac, mwifiex, bnx2, e100. Newer
  rtw89, iwlwifi and mt76 files than Debian's are asked for first, and
  the drivers fall back to the older ones Debian has.) Debian's files
  are not compressed. Real sizes: 73 MB to download, 283 MB installed.
- **riscos-support 1.0.0056-1 (15 Nov):** Debian's
  `firmware-misc-nonfree` Recommends `firmware-nvidia-graphics`,
  `firmware-intel-graphics` and `firmware-intel-misc`, and apt installs
  Recommends, so 1.0.0055-1's update brought in 48 MB (107 MB installed)
  of firmware for chips the kernels have no driver for; the owner saw
  them arrive. The stand-in Debian of the first tests held only the
  packages the kernels name, so it didn't show. Now the postinst writes
  `/etc/apt/preferences.d/riscos-firmware` (priority -1 for the three),
  and `rol-info`, after an install, purges those of the three that
  `apt-mark showauto` lists. Tested with the three real packages in the
  stand-in: with 1.0.0055-1 they are installed (the fault, reproduced);
  that machine updated to 1.0.0056-1 loses them; a 1.0.0020 machine
  updating straight to 1.0.0056-1 never gets them. The images (made
  with preinstall.py from named .debs) never had them.
- **Images 1.0.0057** (the number is riscos-support's, which the
  start-up screen shows; the last images were 1.0.0020. Built as
  1.0.0055 on the 14th and as 1.0.0056 on the 15th, neither uploaded;
  rebuilt later on the 15th with riscos-support 1.0.0057-1, for sound
  through a Pi's HDMI ports):
  the test bed's `images/mkroot57.sh` (the 1.0.0020 image's root, the packages put in
  with riscos-rolpkg's preinstall.py, Debian's firmware packages
  included, and `non-free-firmware` in the sources), `mkgen57.sh`
  (`config-pi.txt` is now the image's config.txt: audio before the
  overlays, the Compute Modules' USB lines), `mkwdk57.sh`. The generic
  image started under QEMU from UEFI firmware (AAVMF) to the desktop
  (1.0.0055's also as a raspi3b with its own kernel8.img); the Dev Kit
  image can't be started in emulation. xz: generic 205 MB, Dev Kit
  178 MB, UTM zip 361 MB (1.0.0020: 118, 98, 192).
- **Tested (QEMU):** the Pi kernel as a raspi3b: `cdc_ether` loaded for
  a USB network adapter present at start-up and for one added later
  (QMP `device_add`), and rol-netd then got an address on it; the
  packages installed with dpkg in that machine, `config.txt` edited as
  above. The generic kernel on `virt`: desktop reached, `8139cp` loaded
  for a PCI card, and with the first interface's link down the network
  came up on the second. **Not tested:** any real machine, any USB
  Wi-Fi adapter (QEMU has none), the Dev Kit kernel (no emulation of
  the Dev Kit), the Huawei switch.

### Compute Module 5: its device tree files and the D0 overlay in the Pi boot files (13 Nov 2026; riscos-kernel-pi 6.6.78-10 and -11)

andym (ROOL forum): the 8 Nov image on a Compute Module 5, from SD and
from NVMe, on Raspberry Pi's CM5 IO board and a Waveshare one: the
firmware says "the installed operating system does not indicate support
for the Raspberry Pi 5"; with `os_check=0` it starts and Linux panics
after a second.

- A CM5 that starts from SD or NVMe is a CM5 Lite (no eMMC), and the
  firmware asks for `bcm2712-rpi-cm5l-cm5io.dtb` (or `-cm4io`). The boot
  files had the eMMC CM5's (`cm5-cm5io`, `cm5-cm4io`) and not the Lite's:
  the kernel build makes all four, and the list copied into the image
  left two out. The firmware's check is for exactly that file; with the
  check off Linux is started without the right device tree.
- Added to the boot files (the same build's, so the kernel is
  6.6.78-9's). **Not tried on a CM5**, and whether that is all andym's
  board needs isn't known until he tries it.
- The 1.0.0020 image hasn't got them: `cm5-lite-dtbs.zip` (the two
  files) is for copying onto the card's FAT partition by hand.
- **6.6.78-11: `overlays/bcm2712d0.dtbo`.** With the two files andym's
  CM5 was recognised, and Linux stopped at 0.51 s with "Kernel panic -
  not syncing: Asynchronous SError Interrupt". Every CM5 (and the Pi 500,
  and Pi 5 boards from the 2 GB one on) has the D0 stepping of the
  BCM2712; the firmware applies the `bcm2712d0` overlay ("the BCM2712
  C0->D0 differences") to the board's device tree by itself when the
  file is in overlays/, and the boot files had only overlay_map and the
  three vc4-kms-v3d overlays. The kernel build makes it. Added; the zip
  for existing cards is now `cm5-boot-files.zip` (the two .dtb files and
  overlays/bcm2712d0.dtbo; RISCOSonLinux docs/files). Still not tried
  here. (A Pi 5 with the D0 chip has its own `bcm2712d0-rpi-5-b.dtb`,
  which was there: why Pi 5 owners hadn't met this.)

### MemMapEntries 0.05: Photodesk "unexpected error" on a large image (13 Nov 2026; riscos-harddisc 1.0.0054-1)

George Greenfield: Photodesk 3.22 starts and shows a sprite, Display >
Resize works, Image > Rotate aborts. Reproduced in the test VM with
Photodesk 3.14 and a 1280x800 24-bit sprite (a 32x32 one rotates):
"PhotoDesk has suffered an unexpected error", the fault inside the
module's own address table lookup (at_find), at an address inside the
staging space of the OS_SetMemMapEntries call.

- Cause: pages are put down from the staging space with mremap, which
  leaves nothing at the address moved from. When the address table grew
  during the put-down, Linux gave it that freed address space; the
  staging space was then given back whole, and the table went with it.
  Only a call that moves enough pages to grow the table does it, hence
  large images only.
- Fix (memmap.c `hold`): address space that pages are moved out of stays
  reserved until the staging space is given back. Also the whole staging
  space is given back when a move fails (it was only the part before the
  failure).
- riscos-harddisc 1.0.0054-1 also puts UnixLib's PThreadTicker 0.04
  (riscos-unixlib dist, sha256 eb185268...) in !System as
  System:Modules.PThrTicker (rolpkg `place-pthreadticker`: an older copy
  in !System is replaced, a newer one left; none: !System.310). TORCS's
  !Run asks for 0.04 and looks in System first; the copy inside !TORCS
  is 0.03.
- Tested: test VM, Photodesk 3.14, the same sprite rotated 45 degrees
  (1470x1470 result), no fault; `tests/run.sh memmap` passes.

### MemMapEntries 0.04: a module for OS_FindMemMapEntries, OS_SetMemMapEntries and OS_ReadMemMapEntries (13 Nov 2026; riscos-harddisc 1.0.0053-1)

Photodesk 3.14 (the owner's copy; George reported 3.22) stopped at start
with a "Message from PhotoDesk" box of two garbage characters, natively
and under the test bed's QEMU alike. Traced with `RISCOS_SWI_TRACE=1
bin/rol-run -d ...`: its module calls XOS_FindMemMapEntries on its
dynamic area's pages, the port's kernel has that, OS_ReadMemMapEntries
and OS_SetMemMapEntries as "SWI not known" (Kernel/s/Linux:
"Unimplemented paged memory SWIs"), the module doesn't check and returns
with V still set, and the application shows an error block that isn't
one. Photodesk reorders the 32K blocks of its image store by remapping
pages. (nsscan: its unsqueezed !RunImage has nothing to rewrite; not
NativeSupport.)

The owner asked for a module, not a ROM change.

- **modules/MemMapEntries** (memmap.c, header.s; 7 KB): takes the three
  SWIs on the SWI vector (OS_ClaimProcessorVector, as NativeSupport takes
  its few; all others go straight on) and does them with Linux: a
  dynamic area's memory is an anonymous mapping, and mremap() moves its
  pages without copying. It numbers a page when OS_FindMemMapEntries
  first asks about its address; the number stays with the memory. A
  whole OS_SetMemMapEntries list is one change (all pages lifted to a
  staging space, then put down), so a list that swaps pages works in any
  order; a page that was at a destination and isn't moved itself is put
  out of the way, not lost; address -1 puts a page out of the way.
  `*MemMapEntries` shows the counts. It won't start on a RISC OS that
  has the SWIs.
- **Not done:** enforcing protection levels (see 0.03); application
  space (refused: it is mapped again at each task switch); raising the
  error of a non-X SWI.
- **0.03: protection levels are remembered** (the owner asked whether
  they are needed: not by Photodesk, which hands back the 0 it was
  given; and levels 1 to 3 can't be enforced, as the port runs RISC OS's
  kernel and modules in Linux user mode with the programs, so a page
  made "no user access" would lock out the module that asked). The
  level OS_SetMemMapEntries gives a page is kept and is what
  OS_FindMemMapEntries and OS_ReadMemMapEntries report; pages stay
  readable and writable. Tested: memmap.bas (level 1 set, read back by
  number and by address, the page still writable, another page's still
  0), both routes; Photodesk natively as before (496 pages moved, none
  refused).
- **0.02: memory that goes takes its pages with it** (the owner: "fix
  this", of 0.01 not tidying when an area is removed). On
  Service_DynamicAreaRemove, and on Service_MemoryMoved when an area with
  numbered pages has got smaller, the module looks at the dynamic areas
  there are (OS_DynamicArea 3 and 2; not the free pool, whose "size" is
  all free memory and matched every address at first) and forgets each
  page whose address is in none of them: its number is then a bad page
  number. A page out of the way is given back to Linux when the address
  it was first found at is in no area. When none are left the numbers
  start again, so the tables don't grow with each run of a program. The
  areas with pages are remembered with their sizes, so the many
  Service_MemoryMoved calls that don't concern them cost one
  OS_DynamicArea 2 each. Tested: memmap.bas (an area made 4 pages
  smaller; a second area removed with one page in it and one out of the
  way; a new area afterwards), both routes; Photodesk natively: paint,
  Quit (3,016 pages forgotten), run again and paint (3,016 numbered
  afresh, none refused).
- **Tests:** `tests/programs/memmap.bas` (check `memmap`): 16 pages
  found, reversed in one call, read back, one out of the way and back
  onto another's address, bad page number, application space: passes
  under QEMU and natively (the native VM, NativeSupport 0.48). Photodesk
  3.14 with the module loaded: starts on both; natively a new image was
  made and painted on with the airbrush (2 Find calls, 8 Set calls, 496
  pages moved, none refused). Not tried: loading and saving pictures,
  big ones, a long session, a real Pi.

- **0.04, and packaged** (the owner: "package up for push"): on a RISC
  OS that has the SWIs the module now starts and does nothing (it gave
  an error, which would stop the start-up file it is loaded from).
  riscos-harddisc 1.0.0053-1 has it in TestBed.Modules, and its postinst
  adds `RMEnsure MemMapEntries 0 RMLoad ...` to
  !Boot.Choices.Boot.PreDesk.TestBed, as it does for LinuxOverlay and
  SCSILinux. Tested in the native VM with that line: loaded at start-up,
  Photodesk run from the Filer with nothing typed, paints (496 pages
  moved, none refused); memmap.bas on both routes.

### RISC OS 5.31-29: OS_RemoveTickerEvent turns interrupts off (13 Nov 2026; riscos-rom 5.31-29)

Ralph's report (RISCOSonLinux issue 3; Pi 4, ROM 5.31-24): some minutes
after stopping !ROBench with Escape the desktop stopped, and only
Ctrl-Break worked. rol-fb's Ctrl-Break samples in his riscos-log.txt all
have RISC OS at &20823180: the loop in the kernel's
RemoveTickerEvent_Code that walks the ticker chain, with r0 = &54F12828
and r1 = &24A858F4 (the event being removed), never finding it or the
end. The chain had become circular.

- **Cause:** the routine starts `MSR CPSR_c, #SVC32_mode+I32_bit`. In the
  port a bare MSR does nothing (user mode); the kernel's other such
  places are `pvMSR`. So the chain was walked, unlinked and the node
  freed with interrupts on. A tick after it reads a node's link and
  before it writes it into the node before (that one's own ticker
  firing and going back into the chain further down) leaves a node
  pointing at itself; a node can also be freed twice.
- **Fix** (rol/src b26db80f7, Kernel/s/TickEvents): `pvMSR`. The built
  ROM has the port's call before the MSR at &20823164.
- **Tests:** not reproduced on 5.31-28 (the window is a few instructions).
  `tests/programs/ticker.bas` (check `ticker`) is a soak test: one
  OS_CallEvery ticker, and OS_CallAfter + OS_RemoveTickerEvent as fast as
  they go for 40 s. Native suite on 5.31-29: 70 passed, 1 failed
  (ramdisc, which fails the same way on 5.31-28 in this VM); the desktop
  starts under QEMU and the test passes there (537,000 removals).
- **Found on the way, not fixed:** the ROM has more bare `MSR CPSR_c`
  that the port never converted and NativeSupport doesn't rewrite (it
  does disc modules and the ROM's sound modules): turning interrupts off
  in FileCore (9 places), the keyboard driver (1) and FSLock (1), and
  register forms in about sixty modules. Each is a place where code that
  believes interrupts are off runs with them on. The next ROM job.

### NativeSupport: the source in parts, and its scanner as a program for the build machine (13 Nov 2026; no new package: the module is the same, byte for byte)

native.c had grown to 5,564 lines, and the last two fixes (0.47, 0.48)
were both to the same thing: telling a privileged instruction from data
that reads like one, found one report at a time.

- **modules/NativeSupport** is thirteen files by job (sys, sites, scan,
  privform, psr, modes, aeabi, osmemory, sync, faults, kpmp, start,
  swistubs), each saying at its top what it is for. native.c keeps the
  description, the definitions and the list, and includes them in order:
  still one translation unit, so nothing about the code changes.
  **Checked: NativeSupport,ffa built from the parts is identical to
  0.48's as released** (sha256 776247c9...), so there is no 0.49 and
  nothing to install.
- **tools/nsscan** (`make out/bin/nsscan`; a 32-bit ARM Linux program, run
  through qemu-arm): the scanner's own code (sites.c, scan.c, privform.c,
  compiled in unchanged) run over files. It lists each word NativeSupport
  would rewrite: offset, the word, what it is, its neighbours, and for an
  AIF or ELF file whether it is in the code at all. 788 programs, modules
  and libraries here take 4 seconds.
- **tests/nsscan-cases.txt** (`make nsscan-check`; in tests/run.sh as
  nsscan-cases): 22 rows of words, one for each situation the rules were
  written for (ChartDraw's literal, OvationPro's table, Iris's Thumb-2
  branch, CMHG's and the RMA's veneers, UnixLib's thread switch, _swix's
  flags...), with the words that must be rewritten marked. A change to
  the rules that breaks an old fix now fails here.
- **Found by the first run, to look at:** of 3,924 words it would rewrite
  in those 788 files, 33 are in AIF images' read-write data and one is in
  what looks like a table in Folio's !RunImage (+&120C3C8: &210F0000
  beside &E20B0000). Whether NativeSupport ever scans those places (it
  scans what programs synchronise) is the next thing to check.

### Sound: the sound chip's mixer is set (Pinebook Pro, Pinebook) (13 Nov 2026; riscos-support 1.0.0053-1)

Raik's Pinebook Pro: Configure shows the sound device, and nothing is
heard. Looking at what Armbian does for the board (armbian/build:
config/boards/pinebook-pro.conf, packages/blobs/asound.state): it
restores a saved mixer state for the ES8316 codec, whose DAC isn't
joined to its headphone output (which also feeds the speaker amplifier)
until two switches are on. rol-snd plays through the kernel's PCM
interface and never touched a mixer, and there is no alsactl here.

- **rol-snd** sets a card's mixer controls each time it opens the card:
  a table for the Pinebook Pro's ES8316 (the two Headphone Mixer DAC
  switches and Speaker Switch on, DAC Playback Volume 192, Headphone
  Mixer Volume 11, Headphone Playback Volume 2) and the Pinebook's A64
  codec (AIF1 Slot 0 Digital DAC, DAC and Line Out switches on, Line Out
  Playback Volume 28): Armbian's values, but Headphone Playback Volume,
  which Armbian has at 0 (-48 dB by the driver's table) and is 2
  (-12 dB) here. Each entry is for the card whose id, driver or name has
  "es8316" or "sun50i" in it, so another card's control of the same name
  (a USB DAC's "DAC Playback Volume") is left alone.
- `set=Control's name=value` lines in /riscos/sound/config add to the
  table or change it, for any card (a number, on/off, or an enumerated
  control's item by name). What was set is in /riscos/log.txt
  ("rol-snd: mixer: ...").
- Tested under QEMU with its usb-audio device and a test build
  (-DROL_SND_MIXER_TEST): a table entry for "usb" sets the card's volume
  (240 to 50), one for "es8316" doesn't touch it, and set lines turn its
  switch off and set its volume; a control that isn't there is passed
  over. **Not tested on a Pinebook Pro or a Pinebook** (none here): the
  control names and values are from Armbian's files and the kernel's
  es8316 driver.

### Wi-Fi: wifi_pmf=off, and Linux network keeps other settings (13 Nov 2026; riscos-support 1.0.0052-1, riscos-harddisc 1.0.0052-1)

Raik's Pinebook Pro: with power saving off the Wi-Fi is "more stable"
but "still doesn't always work". No logs from it yet, so the cause isn't
known; this gives him something to try.

- **rol-netd:** `wifi_pmf=off` in /riscos/net/config makes the network
  block `key_mgmt=WPA-PSK` and `ieee80211w=0` (the default stays
  `WPA-PSK WPA-PSK-SHA256`, `ieee80211w=1`). Broadcom's FullMAC firmware
  and some access points don't agree on protected management frames or
  the SHA256 key type, which shows as joining and being dropped.
- **Linux network 1.01** (harddisc/extras/!LinuxNet, now in this tree: it
  was only in the image's root): Set rewrote the file with its own ten
  settings, so `wifi_powersave` and any other line were lost. Lines it
  has no field for are kept and written back.
- Tested: the two wpa_supplicant blocks from a host build of
  wpa_conf_text; under QEMU a config with wifi_powersave and wifi_pmf
  lines keeps them through Set, and the wired network still comes up
  with the new rol-netd. No Wi-Fi was tested (none under QEMU).

### NativeSupport 0.48: OvationPro starts (12 Nov 2026; riscos-support 1.0.0051-1)

OvationPro (the demo, 2.xx of 06-Apr-2010, from the owner) stopped as it
started with "Internal error: undefined instruction at &00008070", with
0.47 too; with `*NativeSupport SyncPatch Off` it ran.

- **Cause.** It is squeezed by an old squeeze, so the ROM's UnSqueezeAIF
  has it unsqueezed under its control: it puts `ldr pc, [pc, #-4]` and its
  own address at &800C, and that squeeze's decompressor synchronises the
  whole of application space (&8000 to &1A4000) while the image is being
  unsqueezed. The header no longer read as squeezed (the word at &8010
  wasn't SWI OS_Exit), so the range was scanned, and two words of it,
  &F10C0098 and &F10C0099 (a table), passed for CPS beside an AL
  instruction and were made UDF markers. The decompressed image came out
  16 bytes out below them: the header's zero-initialising loop at &8070
  was the text "(06-Apr-2010)".
- **Fixes.**
  1. A synchronisation over a program at &8000 that UnSqueezeAIF has in
     hand (&800C is `ldr pc, [pc, #-4]` and &8010 an address in the ROM)
     is left, as a squeezed program's is: FileSwitch synchronises the
     unsqueezed program afterwards (seen: &8000 to &1391B4).
  2. CPS is patched only if the processor would take it: enabling or
     disabling names at least one of A, I, F; a mode change alone names
     none; with no mode change the mode bits are zero.
- With the fault log on, the trace was: sync &8000-&A9313 (squeezed,
  FileSwitch), &A9160-&A916C and &800C-&8018 (UnSqueezeAIF's pokes),
  &8000-&1A4000 (the decompressor's: sites at &52E94 and &619A4), then
  &8000-&1391B4.
- Tested in the native VM with 0.48: OvationPro starts and opens a new
  document; ChartDraw beside it. `literal` has the two table words.
- Also with 0.48 in the native VM: Draw, Paint, Edit, Alarm, Chars, Help,
  Maestro, SciCalc, RiSH, MultiPlot running together; ROBench (52 checks,
  0 failed); Iris starts and shows its home page; CloseUp, Squash.
- The suite natively: the same 8 failures as 0.47 (that VM's own), and
  two time-outs (fp-conformance-exact, desktop-window) while a second VM
  was running ROBench on the build machine: both pass run alone (28 s,
  25 s).
- Seen and not looked into: Iris started while RiSH is running gives
  "There are still clients using ARMEABISupport".
- Photodesk (George's fourth) still not tried.

### NativeSupport 0.47: a number in a literal pool is not an instruction (12 Nov 2026; riscos-support 1.0.0050-1)

George Greenfield's report: ChartDraw 3.54 and MultiPlot 3.02 (Chris
Johnson's) didn't start on RISC OS on Linux; Photodesk 3.22 and OvationPro
neither.

- **Cause** (ChartDraw and MultiPlot, reproduced natively in the test VM):
  "Floating point exception: invalid operation" as each starts, in
  ChartDraw's `linewidth_du`: `ldfd f3, [pc, #28]; mufd f0, f2, f3;
  fixz r0, f0` with 256000.0 (draw units) as the literal. Its first word,
  &410F4000, is `MRSMI r4, CPSR`; it sits after the function's return, so
  between AL instructions, which the scan of a starting program took for
  the sign of an instruction: patched to a UDF marker, the number loaded
  was &E7F104FE.. and the FIX was invalid.
- **Fix:** `literal_word()`: a candidate (MRS, MSR, CPS forms; LDM/STM ^)
  that an instruction within reach loads pc-relative is data and is left:
  `ldr rX, [pc, #n]` (the word), `ldf/ldc [pc, #n]` (a double's or
  extended's first, second or third word). Looked for 1026 words either
  way, only for candidates. Counted ("Words loaded as literals left" in
  *NativeSupport's report; `fault-literal-left` with fault reports on).
- This doesn't make the scan able to tell every piece of data from an
  instruction (NativeSupport$Leave is still there for a module with
  tables of instructions); it removes the commonest case, a compiler's
  literal pool.
- The suite natively (tools/native-vm) with 0.47: 61 pass, 8 fail; the 8
  are that VM's own (its ROM and network: bigfile, freespace, discname,
  ramdisc, hal-counter, select-timeout, sockopt, mimetype) and the four
  of them tried again with 0.46 fail the same way, where `literal` also
  fails with 0.46 and passes with 0.47.
- Test: `tests/programs/literal.bas`, `check literal`. In the native VM
  with 0.47: ChartDraw and MultiPlot start, ChartDraw opens its example
  Finance chart. Photodesk and OvationPro (commercial) not tried: 256000
  is a usual constant in such programs, so the same cause is likely.

### init starting rol-3d is packaged (12 Nov 2026; riscos-support 1.0.0049-1)

- init from this tree (2da3406: rol-3d started at start-up if
  /opt/riscos/rol-3d is there, as rol-discd is) is in riscos-support
  1.0.0049-1. Until now the package's init was the one before that
  commit. The same binary has been the QEMU test image's init since it
  was written (it starts rol-3d there). Not yet started on a Pi.

### rol-fb overlays: the Pi 4's results, and planes set without waiting (12 Nov 2026; riscos-support 1.0.0048-1)

- **The first test build on the owner's Pi 4 (kernel 6.6.78-9, 1920x1200):**
  16 overlay planes, each taking YUV420, XRGB, ARGB, XBGR and ABGR, zpos
  1 to 16 (the primary 0, the cursor 17). RGB overlays showed, stacked in
  slot order under the desktop and through the key colour. But SETPLANE
  waits for the display's next frame (13.7 ms a SHOW): one overlay ran at
  58.7 frames a second, two at 28.1 each, three at 15.7 each, and rol-fb
  did nothing else meanwhile.
- **Planes are now set by atomic commits that don't wait**
  (DRM_CLIENT_CAP_ATOMIC; DRM_MODE_ATOMIC_NONBLOCK with a page-flip
  event): every SHOW that is waiting goes into one commit, and each is
  answered when the display's event says it is on screen, with that time.
  One SHOW at a time on a connection (-EBUSY before the last is
  answered). The old way is kept for a driver without atomic commits, if
  a commit fails, or if /riscos/overlay-legacy exists. Before anything
  still set the old way (a mode, a plane off, zpos) the commit that is
  out is waited for. Video (LinuxCodec) goes the same way.
- **Build 3 on the Pi 4** (atomic commits in use): 56.1 frames a second
  with one overlay, 27.9 each with two, 26.0 each with three. A commit
  was made as soon as one SHOW came, so the others' went into the next
  frame's, and they took turns. **Build 4: a commit waits** until every
  overlay that is showing has asked, or until 5 ms before the next frame
  is due (from the last flip's time and the mode's refresh rate).
- **Build 4 on the Pi 4:** 58.5 with one, 50.8 each with two, 40.2 each
  with three (the test program drew every overlay's picture itself, in
  turn, inside the frame: `ovtest show` is now a process for each), and a
  black flash as the first overlay opened. **Build 5: no flash**: when
  the desktop's buffer is remade at the same size (with or without an
  alpha channel) the picture is copied into the new one before it is
  shown, and the old buffer is let go only after the new one is up
  (letting it go first turned its plane off).
- **Build 5 on the Pi 4** (a process per overlay): 58.6 frames a second
  with one overlay; 56.0 and 55.4 with two; 56.5, 57.1 and 56.5 with
  three. About 15.5 ms from SHOW to the screen.
- **Checked by the owner on the Pi 4:** video as before (build 4);
  with RISC3D's kit 12 on build 5: several GL windows at once, a menu or
  window over one, dragging, a mode change while running. Build 5's
  rol-fb is riscos-support 1.0.0048-1's.
- **A window part of the way off the screen** shows the part that is on:
  rol-fb cuts the destination and the source to the screen; wholly off,
  the plane goes off and the SHOW is answered as shown.
- SHOW's `[10]` bit 8 (tests): no key, the rectangle shows through the
  desktop whatever is there. `ovtest show N` uses it (add `key` for the
  key), and now asks for every overlay's frame before taking the answers.
- **Tested:** QEMU test mode only ("ovtest ok"; the desktop starts with
  the atomic capability on). **The atomic path has not run on any real
  plane:** PlaneTest-3.

### Passwords: Show, a Caps Lock warning, and a log (12 Nov 2026; riscos-support 1.0.0047-1, riscos-harddisc 1.0.0051-1)

The report (George Greenfield, Raik: the password chosen at the first use
of Updates refused after the first update) isn't reproduced and its cause
isn't found; what is left is that different characters were typed the
second time, which stars hide. So:

- **Updates 1.02** (harddisc/extras/!ROLUpdate): the password window has a
  **Show** option (the fields' "D*" validation off and on; off each time
  the window opens) and says **"Caps Lock is on"** while it is (OS_Byte
  202, read on null events while the window is open).
- **rol-cmd** (images/fe/rol-cmd.c): `/var/log/rol-cmd.log` (mode 600,
  emptied past 64K) gets a line for each password set and each refused:
  the length, how many characters aren't ASCII, and for a refused one
  whether it would have been right with the letters' case swapped. Never
  the password.
- Nothing in how a password is stored (root's entry in /etc/shadow) or
  checked has changed: existing passwords are untouched.
- riscos-support 1.0.0047-1 has this rol-cmd and **1.0.0046's rol-fb**
  (the several-overlays rol-fb below waits for its Pi test).
- Tested under QEMU: set, a case-swapped try (refused, logged YES), a
  wrong one, the right one; the window with stars, shown, Caps Lock on.

### rol-fb: several overlays at once, and RGB ones (12 Nov 2026; test build 1; in riscos-support 1.0.0048-1 as built above)

For RISC3D (its handoff of 12 Nov): a GL window's frames shown straight
from the GPU's buffers on a hardware plane, as video is, instead of read
back and copied three times.

- **Each connection to "rol-fb-overlay" is an overlay with a plane of its
  own**, up to 4, freed when the connection closes. Before, there was one
  overlay and a new connection replaced it. A second *video* still takes
  over from the first (LinuxCodec's behaviour is unchanged: it sends no
  kind or version and gets the replies it always did).
- **RGB overlays**: OPEN with kind 1 picks a plane that takes XRGB8888,
  ARGB8888, XBGR8888 or ABGR8888 and says which; ADDBUF takes those
  fourccs and, optionally, a format modifier.
- **Stacking**: the overlays from the bottom in the order of their slots,
  the desktop above them all (on the Pi: overlays at zpos 1 to 4, the
  desktop's plane at 5; where a driver won't have that, one overlay at a
  time as before). The key colour clips every overlay, so no clip
  rectangles are needed.
- **SHOW's reply to a version 1 client** has the time the plane was set
  and how long setting it took. On vc4 that call waits for the display's
  next frame, so the reply paces a client to the display. Two overlays
  animating at once may therefore get half the display's rate each: the
  Pi test measures it, and atomic commits (several planes in one) are the
  answer if so.
- **Planes logged at start-up** (type, formats, zpos), and each overlay's
  average time to set its plane every 600 frames.
- A dmabuf's handle is closed when its last framebuffer here goes (it was
  closed with each).
- `tools/ovtest.c`: a Linux client. `ovtest` tests the protocol (three
  overlays at once, a video taking over, an old client, a fifth
  connection refused); `ovtest show N` shows N RGB overlays of moving
  bars for 10 seconds and prints the frame rate.
- **Tested:** under QEMU in rol-fb's test mode (/riscos/overlay-test; the
  virtual display has no overlay planes): "ovtest ok". **Not tested: any
  real plane** (the stacking, RGB buffers, and video as before): that is
  the PlaneTest kit for a Pi 4 or 5.

### Test: BPUT# of two strings, read back (12 Nov 2026)

- tests/programs/bput.bas, `check bput`: a new file written as Updates
  writes rol-cmd's requests (a password line, then the command with its
  newline), 9000 times with every write read back. From the report that
  the root password set at the first use of Updates was refused after
  the first update (George Greenfield, Raik): a lost first line would
  read to rol-cmd as no password. Passes under QEMU and natively
  (tools/native-vm, NativeSupport 0.46 with SWI stubs), so that isn't
  the cause; rol-cmd itself sets and checks a password with Latin-1
  characters correctly. The cause isn't found yet.

### Pi kernel 6.6.78-9: the GPU's driver, v3d (12 Nov 2026; riscos-kernel-pi 6.6.78-9)

- CONFIG_DRM_V3D=y (images/kernel-6.6-pi.config): Linux's driver for the
  Pi 4 and 5's 3D hardware. It was off, so Linux had the display (vc4)
  but no 3D: nothing could draw on the GPU. Needed by the RISC3D
  prototype's Linux3D driver; nothing in the images uses it yet. The
  device trees and overlays are unchanged (dtoverlay=vc4-kms-v3d already
  enables the node).
- Built (6.6.78-v8+ #12); v3d's symbols are in System.map. **Not booted:**
  no Pi here, and this kernel doesn't boot under QEMU's virt machine.

### init starts rol-3d, if it is there (12 Nov 2026; not packaged)

- For the RISC3D prototype (its own repository, risc3d): init starts
  `/opt/riscos/rol-3d` beside rol-usbd and rol-discd when the file
  exists. No image or package has the file yet.

### Internal FileCore discs (12 Nov 2026; riscos-support 1.0.0046-1, riscos-harddisc 1.0.0050-1)

- Open since 2 Nov (the owner then: rol-usbd shouldn't watch internal
  drives). The owner's choice now: automatic at start-up, read-write.
- **rol-discd** (new, `images/fe/rol-discd.c`; init starts it beside
  rol-usbd): looks once at start-up at every disc that isn't rol-usbd's
  (not on USB, not removable, not an SD card in a slot): NVMe, SATA,
  eMMC, virtio. A disc that is FileCore as a whole is given whole;
  otherwise each partition that is. Never the partition Linux runs from,
  anything mounted or swap, or Linux's own disc as a whole (a FileCore
  partition beside Linux's is given). The same boot block test as
  rol-usbd's. Lists them in /riscos/mediactl/filecore-internal (not
  removable) and serves "OPEN dev" on the abstract socket
  "rol-discd-discs" (O_RDWR, O_EXCL, O_DSYNC); it exits if there are
  none.
- **SCSILinux 0.02:** reads both lists and asks the right daemon.
  Internal discs are fixed discs: SCSI::4 onwards, with hard disc icons.
- **Tested** under QEMU (ROM 5.31-28) with extra virtio discs: a 64 MB
  FileCore image as a whole disc (vdb) and the same inside an MBR
  partition (vdc1): both listed "fixed", catalogued, a hard disc icon
  each; a file copied on is byte for byte in the host's image at the
  right place (partition: 1 MB further on); an application directory
  copied with its types and dates; the root disc (vda1, vda2) is not
  offered. Two discs with the same name and contents confuse FileCore
  (as on any RISC OS machine): tested one at a time.
- **Not tested:** real NVMe, SATA or eMMC; a FileCore partition on the
  disc Linux runs from; discs over 2 GB; 4K-sector discs.

### NativeSupport 0.46: a review's findings (12 Nov 2026; riscos-support 1.0.0045-1)

An outside review of header.s and native.c 0.45 (the owner passed it on).
Each point checked against the source and, where it could be, run:

- **Real, fixed: patched words in a file written in pieces.** A copy of
  a patched instruction at the first or last word of a write was left as
  its UDF marker (orig_word wanted both neighbours inside the write).
  The neighbours now come from memory when they are outside it (read
  safely, only compared). Test: LinuxAudio's code copied to a buffer and
  written in pieces of 4 to 20 bytes: 0.45 left 4, 4, 4, 3 and 2
  markers in the file; 0.46 none.
- **Real, fixed: an emulated LDM/STM ^ or SWP that faults is a data
  abort.** It went to RISC OS as an undefined instruction (and, a site,
  was put back for 10 s since 0.45). The fault the emulation took now
  goes to the port's abort handler with the instruction's registers
  (abort_instead); such a site is not put back. Test: LDMIA r0,{r1,r2}^
  at &1F000000 in SVC mode: "undefined instruction" on 0.45, "abort on
  data transfer" on 0.46. *NativeSupport counts them.
- **Real, fixed: a Linux call on every SWI while a site is put back.**
  ns_fixups_run read the clock each time, for 10 s; now on one SWI in
  256. Measured under QEMU (OS_ReadMonotonicTime in a loop for 2 s):
  0.45 34,744 while put back against 54,287 after; 0.46 no slower.
- **Not a bug: aeabi_clamp's 0.** RISC OS never has a clamp of 0
  (OS_DynamicArea 8 ignores anything under 1 MB, and they start at the
  RAM limit), so 0 can only mean "none saved".
- **Not a bug: ns_und_fast and the flags.** The kernel's fast entry
  changes only the pc and r0-r2; ns_und_fast uses no flag-setting
  instruction, so the vector is entered with the interrupted flags, as
  on hardware.
- **True, left: LOWSTUBS is unused** since application space went to
  UDF sites only (deliberately: a copied branch can't be told from any
  other). One spare 4 KB mapping; to be removed with the next change
  there. SUSPEND_MAX full leaves the ninth site's UDF showing: by
  design. The three tentative `debug` declarations: tidied later.
- Checked after: the desktop, Edit, Draw, Paint and RiSH start; failure
  counts 0 apart from the test's own fault.

### RISC OS 5.31-28: FileCore's compaction, pointers past the extent (11 Nov 2026; riscos-rom 5.31-28)

- Chris Gransden: a ROM build on a 2 GB RAM disc failed after seconds,
  then "FileCore in use". The web browser project: OS_Args 1 past the
  extent doesn't extend the file on IXFS and aborts on a RAM disc.
- One cause for the aborts: FileCore's CompactZone keeps its tables in
  ScratchSpace and was written for ScratchSpace at &4000 (bit addresses
  as address * 16 in 32 bits; reads a word or two past the end, into
  application space). On RISC OS on Linux ScratchSpace is at &20000000
  with nothing after it. Fixed in the ROM source (FileCore32; the HAL
  maps the page after ScratchSpace); IXSupport extends a file when its
  pointer is set past the extent. The detail is in the ROM's CHANGELOG.
- New test `tests/programs/ramdisc.bas` (check `ramdisc`): fails on
  5.31-24 (IXFS extent 0; abort at &209B029C), passes on 5.31-28.
- ROM builds over an earlier build: Edit must be relinked (BuildROM now
  does). 5.31-25 to 5.31-27 were test builds.

### RiSH 0.04: the system font's size is put back as it was (11 Nov 2026; riscos-harddisc 1.0.0049-1)

- Found testing a paste from Edit into RiSH under QEMU: after RiSH had
  redrawn, Edit's text (system font) was drawn half height. RiSH's
  redraw set the VDU 5 character size (VDU 23,17,7) to its own and then
  "restored" it to 8 by 8 pixels; the mode's own size is 8 by 16 in a
  90 dpi mode, and the setting is global, not the task's.
- redraw() now reads GCharSizeX/Y and GCharSpaceX/Y (VDU variables 162
  to 165) before changing them and puts those values back (size and
  spacing separately, as they can differ).
- Tested under QEMU (ROM 5.31-24): Edit open beside a RiSH window that
  redraws (ls --color, typing, the cursor): Edit's text stays full
  height.

### RiSH: its copyright and licence files (11 Nov 2026; riscos-harddisc 1.0.0048-1)

- The owner: RiSH is part of RISC OS on Linux, with his copyright and the
  licences. In the application now: `LICENSE` (MIT, Copyright (c) 2026
  Andrew Youll) and `UnixLib-COPYING` (the program is statically linked
  with UnixLib), named in !Help; copyright lines in !Run and !Boot.
  LICENCES.md has RiSH's row. The package's copyright file names RiSH and
  UnixLib, and Documents.Licences has UnixLib-COPYING with a row in its
  README. The program itself is 0.03, unchanged.

### RiSH 0.03: copy and paste (11 Nov 2026; riscos-harddisc 1.0.0047-1)

- **Selecting:** Select pressed in the window starts a selection and the
  pointer is followed on null polls while the button is held (Adjust moves
  the selection's end; past the top or bottom the window scrolls a line a
  poll). It runs from a cell to just before another, by line number
  counted from the first line ever shown, so it stays on its text as that
  scrolls into the history. A click without a drag, a resize, the
  alternate screen and clearing the history remove it.
- **Copy** (the menu; Ctrl-Shift-C, told from Ctrl-C by the Shift key's
  state): the text (Latin-1, LF line ends, trailing spaces left off,
  line-drawing characters as - | +) is kept, and the clipboard claimed
  (Message_ClaimEntity). Another program's paste (Message_DataRequest) is
  answered with DataSave, and the file written where its DataSaveAck
  says, then DataLoad. RAM transfer isn't offered.
- **Paste** (the menu; Ctrl-Shift-V; Shift-Insert): RiSH's own clipboard
  directly, else Message_DataRequest, the owner's DataSave answered with
  <Wimp$Scrap>, and the file's text (up to 1 MB) typed in: line ends as
  Return, Latin-1 as UTF-8, control codes dropped, inside ESC[200~ and
  ESC[201~ when the program asked for bracketed paste (bash does).
- **Tested** under QEMU: a drag selection, Copy and Paste from the menu
  within RiSH; Ctrl-V in !Edit pasted RiSH's text; text copied in !Edit
  pasted into RiSH with Ctrl-Shift-V. Not done: several lines, the
  scrolling drag, Adjust, a paste into vi.

### RiSH 0.02: "the RISC Shell" (11 Nov 2026; riscos-harddisc 1.0.0046-1)

- The owner: RiSH stands for RISC Shell. Its Info, !Help and file headers
  say so. Nothing else changed from 0.01.

### RiSH 0.01: a Linux terminal for the desktop (11 Nov 2026; riscos-harddisc 1.0.0045-1, riscos-support 1.0.0044-1)

- **apps/RiSH** (new; C, static UnixLib, built by apps/RiSH/build.sh into
  out/apps/!RiSH; the sprites are drawn by mksprites.py). A Wimp program:
  each window is an xterm-256color terminal on a rol-cmd terminal job.
  - Emulation: cursor movement, erase, insert and delete (characters and
    lines), scroll regions, index and reverse index, the alternate screen
    (47, 1047, 1049), origin, wrap and insert modes, save and restore,
    SGR (16, 256 and true colours, the last to the nearest of the 256),
    REP, tabs, DA and DSR replies, OSC 0/2 (the window's title), the
    VT100 line-drawing set and UTF-8 (Latin-1 as the system font has it;
    box-drawing and block characters are drawn; the rest is "?").
  - The window: VDU 5 system font at 8 by 16 pixels (VDU 23,17,7), twice
    that with "Large text"; rows redrawn as they change; 1000 lines of
    history above the screen in the same work area (the scroll bar); the
    terminal's size is the window's (Open_Window_Request), sent to Linux.
  - Keys as an xterm's, with application cursor keys; unknown function
    keys go back to the Wimp (F12).
  - A root terminal probes rol-cmd with no password, then asks in the
    window (password, or a new one twice) and keeps the token rol-cmd
    gives for the next root terminal. It is marked (the owner's request):
    a red title bar that always begins "ROOT:", a red cursor, and a bold
    banner when the shell starts.
- **rol-cmd:** `@tty COLUMNS ROWS NAME` sets TERM (and then leaves
  DEBIAN_FRONTEND unset); NAME.size changes the pty's size; NAME.trim
  punches the read part out of NAME.out (fallocate; the length stays, so
  offsets don't move); MAXJOBS 16.
- **Tested** under QEMU (ROM 5.31-24, NativeSupport 0.45, 1280x800): the
  shell, `ls --color`, busybox vi, less and top, an ncurses test program
  (boxes, 256 colours, a scrolling sub-window, key names for the cursor
  keys, Home, End, Delete, Page Up, F1 and F5), `seq 1 5000`, resizing by
  the size icon (stty size followed), the scroll bar, Large text and back,
  two windows at once, a root terminal with a new password, a second one
  on the token, exit and Close. On the host: NAME.trim freed blocks with
  the length kept. Not done: a Pi, a 4K screen, copy and paste, the mouse
  in programs, nano itself (no Debian mirror from here).
- One boot of the test image stopped on the start-up screen before RiSH
  was run (hourglass, nothing drawn); the next boots were fine. Not
  investigated.

### The Pi's headphone socket: config.txt's dtparam=audio=on was the overlay's (11 Nov 2026; riscos-kernel-pi 6.6.78-8)

- Ralph Barrett: still no sound from the Pi 4's headphone socket with
  rol-snd choosing it. Every Pi 4 kernel log we have (his and ours) has
  `snd_bcm2835.enable_headphones=0` with no `=1` after it on the firmware's
  command line, and ALSA lists only vc4-hdmi-0 and vc4-hdmi-1: there is no
  Headphones card for rol-snd to choose.
- Cause: the images' config.txt had `dtparam=audio=on` after
  `dtoverlay=vc4-kms-v3d`. A dtparam after an overlay belongs to that
  overlay (vc4-kms-v3d has an `audio` parameter, HDMI's), so the base
  device tree's audio stayed off.
- Fix: the image scripts write it before the overlay; riscos-kernel-pi's
  postinst moves the line in an installed card's config.txt (only when
  the line is there and only after a dtoverlay; config.txt.old kept).
  Installed under QEMU on the generic image: line moved, second run
  changes nothing. Sound on a Pi: not yet confirmed.

### An interactive terminal for Linux commands, and the Pi 5's fan (11 Nov 2026; riscos-support 1.0.0042-1, riscos-harddisc 1.0.0043-1, riscos-kernel-pi 6.6.78-7)

- **rol-cmd: terminal jobs.** A request whose first line is `@tty COLUMNS
  ROWS` runs on a pty: its output goes to NAME.out as before, and what
  RISC OS appends to NAME.in is typed into the terminal (only a regular
  file owned by RISC OS's user, never through a link; removed when the job
  ends). An empty command is a shell (`bash -i`, or `sh -i`). The job is
  its own session with the pty as its terminal, so Ctrl-C (byte 3 in
  NAME.in) reaches what the shell is running; NAME.kill hangs up on the
  terminal's foreground program and ends the shell (an interactive shell
  ignores SIGTERM). Who it runs as is unchanged (`@user`: uid 1000;
  otherwise root, with the password or a token). Requests without `@tty`
  are untouched.
- **LinuxShell 0.04.** *Linux and *LinuxUser (*IXRun) ask for a terminal
  job sized to the text screen, send the keys waiting (OS_Byte 129) to
  NAME.in each time round their loop (Return as CR, Delete as DEL, the
  cursor keys as their escape sequences, with *FX 4,1 for the job's
  length), and take no parameters for a shell. Escape sends Ctrl-C; a
  second within 1.5 s writes NAME.kill. Output is filtered for RISC OS's
  VDU: escape sequences dropped, tabs expanded, UTF-8 to Latin-1,
  "backspace space backspace" as VDU 127 and a lone CR as rubbing the line
  out (a task window acts on neither a bare backspace nor a bare CR),
  other control codes dropped (17 changed the text colour). *LinuxPassword
  is unchanged. A shell's exit status isn't reported.
- **Tested** under QEMU (ROM 5.31-24, NativeSupport 0.45) in a task window:
  *IXRun shell (id: riscos; `touch /etc/x`: permission denied), stty size,
  `read -p`, cat with Ctrl-D, history with cursor up, Delete, Escape on
  `sleep`, Escape twice, `exit 3`, one-off commands, *Linux with a new
  root password, then passwd, `rm -i` and apt-get's [Y/n]. Not done:
  full-screen programs (TERM=dumb), the F12 command line, a Pi.
- **Pi kernel 6.6.78-7** (images/kernel-6.6-pi.config):
  CONFIG_SENSORS_PWM_FAN and CONFIG_SENSORS_RASPBERRYPI_HWMON on. The Pi
  5's fan (a user's report: the official cooler never starts) is driven by
  pwm-fan from the board's device tree (trips at 50, 60, 67.5 and 75°C);
  the PWM, thermal sensor and governor it needs were already in. Untested:
  no Pi 5 here, and QEMU has no such fan.

### Packaged 11 Nov 2026: riscos-support 1.0.0041-1, riscos-harddisc 1.0.0040-1, riscos-rom 5.31-24

- **riscos-support 1.0.0041-1:** NativeSupport 0.45 (0.34 to 0.45 below: SWIs
  without a trap, the lost-write fix, files written without patch markers,
  the review's fixes) and rol-snd's choice of the headphone socket when the
  screen has no speakers (below). Tested natively under QEMU with riscos-rom
  5.31-24: the ROM applications, seven disc applications, and Iris loading
  and scrolling a saved copy of the BBC home page, with no faults on the
  serial log and NativeSupport's failure counts at 0. rol-snd's change is
  untried on a Pi.
- **riscos-harddisc 1.0.0040-1:** PackMan's own CaCertificates 1.00-6 in
  place of the images' hand-placed `!CaCertificates` (`harddisc/extras`,
  copied by `harddisc/fetch.sh`), with its PackMan record: installing Iris
  stopped with "files conflict" (Ralph Barrett). The image build still
  copies the hand-placed one; riscos-rolpkg's install-packman-packages then
  replaces it, so the next images are right without a change here.
- **riscos-rom 5.31-24** (ROL-ROM nightly-merge 2e219ea98): new dynamic
  areas at the lowest free address, as on native RISC OS, not where Linux
  chooses. `ROL-Testbed/MemCompare2` (a BASIC test of reads in and past
  dynamic areas) gives the same result on it as on native RISC OS 5.31 on
  the owner's Pi 4.

### The Pinebook Pro: its touchpad, and its Wi-Fi dropping (9 Nov 2026; riscos-support 1.0.0038-1)

Raik's report on 1.0.0020 on a Pinebook Pro: the touchpad is "a bit
special", and the Wi-Fi connects for a second, drops, and does it again.
- **rol-fb: touchpads move the pointer like a mouse.** A touchpad reports
  where the finger is on the pad (ABS_X/Y), as a tablet does, so rol-fb
  put the pointer at that place on the screen: it jumped wherever the
  finger landed, and tapping did nothing. A touchpad (a device with
  BTN_TOOL_FINGER that isn't a touchscreen or a pen tablet) now moves the
  pointer by how far the finger moves, as relative moves RISC OS scales by
  its mouse speed (about 8 counts a millimetre, up to 3 times that when
  fast). Two fingers scroll (a wheel notch every 4 mm, both ways). A quick
  touch (under 0.2 s, under 2 mm) is a click: one finger Select, two
  Menu, three Adjust; not within 0.3 s of a key (a palm while typing).
  Pressing the pad (a clickpad's button) is Select, with two fingers on
  it Menu, three Adjust. Tablets (UTM, QEMU) and touchscreens are as
  before. The log names a touchpad ("input event3: ... (touchpad)").
  Checked with a test harness feeding rol-fb a touchpad's events (moves,
  taps with 1 and 2 fingers, two-finger scroll, clicks), and under QEMU
  that a tablet still places the pointer; not yet on a Pinebook Pro.
- **rol-netd: Wi-Fi power saving off** (wpa_supplicant's `SET ps 0`, each
  time the link comes up). The Pinebook Pro's Broadcom Wi-Fi (AP6256,
  brcmfmac) is known to drop its connection with power saving on.
  `wifi_powersave=on` in /riscos/net/config keeps it on. Not checked on a
  Pinebook Pro yet (QEMU has no Wi-Fi).
- **The network's log.** rol-netd writes what happens (links up and down,
  addresses, wpa_supplicant starting and stopping, power saving) to
  /riscos/net/log.txt, and wpa_supplicant's own log (with times now, -t,
  so disconnections and their reasons show) stays in
  /run/wpa_supplicant.log. init copies both to the FAT partition's LOGS
  (network-log.txt, wifi-log.txt) with the others. Checked under QEMU: the
  wired network's lines reach LOGS/network-log.txt.

### NativeSupport 0.45: the audit's five open points (10 Nov 2026; release candidate)

- **NativeSupport$Leave**: module titles (comma-separated, read as each
  module is loaded) left unpatched, in the kernel's synchronisation of
  the module and at Service_ModulePreInit. The patching can't tell an
  instruction from data with the same bits (a debugger's, assembler's or
  emulator's instruction tables); this is the way out for such a module.
  *NativeSupport shows "Modules left unpatched".
- **An instruction that can't be done is shown as itself.** When both
  emulations fail for a site (MRS/MSR SPSR in user mode, a fault), the
  original word is put back before RISC OS gets the undefined
  instruction, so its handler, the error and a debugger see the
  instruction, not &E7Fxxxxx (Ralph Barrett's !ArmDebug32 report). It is
  made the site again by the first SWI 10 seconds later, if the word is
  still there (ns_fixups_run, from the SWI vector; Linux's clock).
- **SWI stubs: the SWI word and the branch back are outside the pages
  where the ROM holds interrupts back.** The area is 20 pages: the
  hook's, seven data/code pairs (held), then 8 bytes a stub {SWI, B site
  + 4}. A stub is now str lr; bl common; the return address. An
  interrupt arriving at the branch back used to stay pending, with
  Linux's signals blocked, until the program's next SWI.
- **Patched words written to a file: from a corrected copy.** OS_GBPB
  1/2 and OS_File 0/10 of any memory but the ROM: the data is scanned
  (through probe_call: no OS_GetEnv, no SWI at all unless something is
  found); if it has words of ours the write is made from a copy in the
  RMA with the originals. Memory is never changed (it was, for the
  write, and copies for good). Ours: a UDF at its site's address; a copy
  of one with the same words either side as the site has (not data that
  happens to match: any matching word of a live site used to be changed
  in the program's buffer); outside application space, the branch to
  that address's MRS stub and a never-run NOP (now recorded). OS_GBPB's
  r2-r4 and C come back as the kernel's; a plain (not X) SWI's error is
  raised (the SWI goes on as OS_GenerateError) instead of coming back
  as V set.
- **Test commands gone**: SWIStubs Count, NoCond, Fresh, Fix, NoFix.
Checked under QEMU: the desktop; BASIC's GenData right with the stubs
made during it; FrontEnd saved from the RMA has no UDF (2 in memory, 4
words put back); BASIC "MRS R0, SPSR" in user mode: the error, then
&E14F0000 in memory; Tinct left by NativeSupport$Leave; ROBench os.swi,
os.readvar, io.bput the same as 0.44 within the spread.
(Found on the way: the first version read the time with a SWI from the
SWI vector and looped; Linux's clock instead.)

### NativeSupport 0.44: from a read-through of the whole module (10 Nov 2026; test version)

- **Modules patched as they start reach the instruction cache.**
  Service_ModulePreInit's patches (the never-run NOPs, any site the
  kernel's own synchronisation hadn't shown, the ARMEABISupport 1.05
  fix) were written with no cache flush after them; now flushed.
- **OS_Memory 0's "physical" numbers for application space**: the 256th
  different file mapped there got number 0 (its 8 bits overflowed) and
  later ones the first's; now 255 at most, the oldest used again.
Read and left as they are (see the project's audit note): the interrupt
held back at a stub's last word until the next SWI (one instruction;
needs the stubs' return words outside the held area), data in modules
that looks like privileged instructions being patched (debuggers' and
assemblers' tables), patched words in a module saved to a file, the
write's C flag in write_unpatched, one squeezed program pending at a
time, the test commands (Count, NoCond, Fresh, NoFix) to come out before
release.

### NativeSupport 0.43: sites used again; stubs made only on a SWI from USR mode (10 Nov 2026; test version)

From reading the rest of the module after the lost BPUT# lines:
- **The site table filled up in ROM builds.** A program run again got new
  sites for the same instructions at the same addresses: the owner's
  reports show about 930 new sites in each short build and 4,000 in a
  full one, 11,183 of the 16,384 after StubTest41's twelve rounds. Full,
  later programs' privileged instructions were left unpatched (their
  mode changes then do nothing) until a restart. site_add now finds the
  site made before for the same address, word and kind (a hash table)
  and uses it again. *NativeSupport shows "Sites in use (of 16384)" and
  "Sites used again".
- **SWI stubs are made only on a SWI from USR mode** (ns_swi_vector's
  drain): then no other SWI can be on its way to the kernel with its
  site unread (ns_swi_c's own SWIs, an interrupt's and other modules'
  on the vector are all from privileged modes), so the 0.42 case can't
  arise. The 0.42 check stays as a second line.
- **The 0.42 check is exact**: the stub's last word must branch back to
  this SWI's return address, and the caller mustn't be Thumb code
  (whose halfwords could look like a branch; an empty stub slot's &FF
  words passed the old "is a SWI" test).
Checked under QEMU: stubs made from nothing (Fresh) with the 0.42 check
off and on, BASIC's GenData right both times (the USR-mode rule alone
stops the loss); ROBench run three times, 118 sites in use throughout, 80
used again.
Not changed, noted: write_unpatched doesn't pass back the write's C
flag; patched words in a module (RMA) saved to a file by a program stay
patched (only application space is put back).

### NativeSupport 0.42: the real cause of the lost BPUT# lines (10 Nov 2026; test version)

StubTest41 (twelve builds, SWIStubs Fresh each time, 0.41's check on and
off in turn) lost line 16 in every round, check on or off, and the check
caught nothing: not an interrupt, and not chance. Reproduced under QEMU
(robench first, so application space has patched code; then Fresh and
BASIC's GenData): the 16th BPUT# lost, every time.

The cause: on the 16th call BASIC's SWINE OS_GBPB is queued for a stub.
ns_swi_vector sends every OS_GBPB and OS_File to ns_swi_c, which (once
any application-space site exists) runs unpatch_copies over the data being
written, and that calls SWIs of its own (OS_GetEnv). Their ns_swi_vector
drains the queue, and ns_swiq_drain skips only *their* site, so the site of
the OS_GBPB on its way is given its stub. ns_swi_c returns, the kernel
reads the word before lr - now the branch to the stub - as the SWI number
(an X SWI that doesn't exist), and the write fails without a word. 0.41's
check ran only on the way into ns_swi_vector, before ns_swi_c.

- swis_fixlr (a macro): the 0.41 check, now made on the way in and again
  just before each jump to the kernel (after ns_swi_c, and on the plain
  path), so lr is moved to the stub's last word whenever the site was
  patched while its SWI was on its way, whoever patched it.
Checked under QEMU: Fresh + NoFix lost line 16; Fresh + Fix wrote all of
s.VFPData, the fix counted 1. StubTest42: six builds, Fix and NoFix.

### rol-snd: HDMI only when the screen lists sound formats (9 Nov 2026; for the next riscos-support)

Ralph Barrett on the forum (Pi 4, an HDMI monitor without speakers): no
sound from the headphone socket either. rol-snd chose HDMI whenever the
port's ELD said monitor_present 1, which a monitor without speakers also
reports; it now needs sad_count above 0 too (the screen lists at least
one sound format), otherwise the headphone socket comes first. Not yet
built or tried on a Pi. The way round meanwhile: device=Headphones in
/riscos/sound/config (IXFS:$.riscos.sound.config), then restart.

### NativeSupport 0.41: a SWI is no longer lost when its site gets a stub on the way (9 Nov 2026; test version)

StubTest40 (twelve builds, On and NoCond in turn) went wrong only in
round 1, the first build after a restart: s.VFPData lost line 16, the
16th BPUT#, the call on which BASIC's SWINE OS_GBPB (BASIC+&8E00) is
found busy and queued. 0.39's lost line 606 was the call that made 4096
(3490 in the round before + 606), when a site is queued again. The call
lost is always the one in flight as its own site is patched.

The cause: a trapped SWI goes through the ROM's SWI_handler (Linux's
SIGSYS, the vcpu still in the caller's mode with interrupts on) before
the kernel reads the SWI from the word before the return address. An
interrupt there runs RISC OS's handlers, and their SWIs drain the queue
(ns_swiq_drain skips only the site of the SWI doing the draining), so
the site of the SWI on its way can be patched before the kernel reads
it. The kernel then reads the branch to the stub as the SWI: for
&1A0A2033 that's SWI &0A2033, an X SWI that doesn't exist, so it failed
silently and the line wasn't written. Under QEMU the interrupt never
lands there.

- ns_swi_vector (before the kernel) checks the word before lr: a B or BL
  into the stub area whose stub holds a SWI means this case, and lr is
  set to the stub's last word, so the kernel reads the real SWI there
  and the SWI returns through the stub's branch to the site + 4.
  Counted: "Sites patched while their SWI was on its way, sent through
  the stub".
- For testing: *NativeSupport SWIStubs Fresh (every site back, counts
  from 0, on: stubs made again as programs run, as after start-up),
  SWIStubs NoFix and Fix (the check off and on). StubTest41: twelve
  builds, Fresh with Fix and NoFix in turn.

Checked under QEMU: stubs on with the check, Fresh remakes them, ROBench's
SWI tests.

### NativeSupport 0.40: *NativeSupport SWIStubs NoCond (9 Nov 2026; a test version, not in a package)

StubTest with 0.39 (the owner's ROM build six times: stubs Count, On,
Off, On, Count, Off) went wrong in round 2 (On): s.VFPData was 37 bytes
short, one BPUT# line ("VFP_BitFieldArgs VFP_Op_Vn, &10, 3") never
written. Count and Off were right, and no stub calls overlapped. BASIC
writes each BPUT# line with a conditional SWI (SUBS r3, ...; SWINE
OS_GBPB at BASIC+&8E00), given a stub as BNE stub. NoCond gives stubs
only to SWIs with the AL condition (conditional ones trap as before;
counted as "Conditional SWI sites left to trap"), to see whether the
conditional ones are the cause. Checked under QEMU: 322 sites given
stubs, 56 conditional ones left. StubTest40: twelve builds, On and NoCond
in turn.

### NativeSupport 0.39: SWI stub diagnostics (9 Nov 2026; a test version, not in a package)

The owner's ROM builds (5.31-21, -22) with SWI stubs on lost one line of
BASIC's s.VFPData (one BPUT#: "VFP_Op_cc EQU 2"), so the ROM had no
VFPData, and the task window's text turned blue partway through; with
*NativeSupport SWIStubs Off the same build is right. GenData run by
itself (Pi and QEMU, 2 MB and 33 MB slots, stubs on and off) is always
right. 0.39 adds two things to find which part does it:
- **Overlapping stub calls counted.** Each page pair's working words
  (the caller's lr, r0-r3, the return, the vector) are shared by its
  stubs; the common code now counts calls in progress (busy) and calls
  that start while another is (overlaps), without touching the caller's
  flags. *NativeSupport shows "Stub calls overlapping another (should be
  0)". The common code is 40 bytes longer, so stubs start at +&C0 (240 a
  page, was 244), and the working words are the data page's last 40 bytes.
- ***NativeSupport SWIStubs Count**: the fast SWI entry's counting hook
  runs (sites counted and queued) but no site gets a stub, to tell the
  hook's part from the stubs'.
Checked under QEMU: 319 ROM sites given stubs, ROBench's os tests, 0
overlaps. StubTest (the owner's ROLSrc: the ROM build six times, stubs
Count, On, Off, On, Count, Off, each BuildLog kept, then AutoBench) is
the test.

### NativeSupport 0.38: no abort copying files (9 Nov 2026; not yet in a package)

The owner copied a directory from LanMan98 to HardDisc4 with the Filer:
"Internal error, no stack for trap handler: Internal error: abort on data
transfer at &24925840" (NativeSupport+&7CAC). As a file is written,
NativeSupport looks in the data for its UDFs (patched instructions copied
as data, put back as written: unpatch_copies), and for each one checks the
word at the site it stands for. A site in application space can belong to
another program, run before with a bigger slot: its address can be past the
end of the program writing now (Filer_Action), and not mapped. The copy's
data held a word that looked like one of those UDFs, so reading the site
aborted. Now a site past the current program's end (OS_GetEnv) is skipped.
An old bug (since 0.23), not from 0.34-0.37.

### NativeSupport 0.37: UnixLib's _swix no longer traps; more never-run instructions (9 Nov 2026; not yet in a package)

From the owner's AutoBench run on a Pi 4 (5.31-20, 0.36, six ROBench runs):
- **_swix's MRS.** One site in ROBench's application space trapped 7.6
  million times a run: UnixLib's _swix, after its SWI, reads the flags the
  way that works on 26- and 32-bit processors: "mov ip, #0; mrs ip, CPSR;
  teq ip, #0; ...; andne ip, ip, #&F0000000". NativeSupport patches every
  MRS CPSR in application space to a UDF (so code in a privileged mode
  reads RISC OS's mode, not Linux's), a signal at each _swix. Only the
  flags are kept there, and the processor's own flags are right in any
  mode, so that pattern (MOV Rd, #0 before, TEQ Rd, #0 after, AND Rd, Rd,
  #&F0000000 within 6) is now left to run. *NativeSupport counts them.
  Under QEMU: ROBench os.readvar (OS_ReadVarVal through _swix) 28,000 a
  second with 0.36, 155,000 with 0.37.
- **More never-run instructions.** The never-run traps fell from 5 million
  to 980,000 with 0.36; almost all those left (ARMEABISupport's, 980,028,
  and IXSupport's, 267) are "teq pc, pc; ldmne sp!, {...}; orrnes pc, lr,
  #V_bit": the privileged one is the second NE instruction after the TEQ.
  Now up to two NE instructions that leave the flags and pc alone may come
  between (in the ROM, 103 places instead of 39).
Checked natively under QEMU (5.31-20): 109 made NOPs at start-up, the
HardDisc4 apps start, Iris loads a page over HTTP with its JavaScript,
CSS and images, no faults.

### NativeSupport 0.36: only in 32-bit code (9 Nov 2026; not yet in a package)

0.35 changed the never-run instruction in any module, and in any code
synchronised outside application space. A 26-bit module (Aemulor runs them,
emulating a 26-bit processor, where TEQ pc, pc leaves Z clear and the
LDMNE ^ is the way out) or code made at run time (Aemulor's, a JIT's)
could have been changed too. Now only in the ROM and in modules whose
flags word says they're 32-bit; one that traps all the same is changed
only in the ROM. Checked natively under QEMU: still 44 (the RMA's modules
are all 32-bit), the desktop runs. 0.35 went only into the ROMTest20 kit.

### NativeSupport 0.35: no more traps from a never-run instruction (9 Nov 2026; not yet in a package)

The owner's Pi 4 report on 5.31-20 (35 minutes' use): 5 million traps
(about 2,400 a second, each a signal costing about 5 us) on instructions
whose condition failed, all at "TEQ pc, pc; LDMNE sp!, {..., pc}^" in the
SWI and service exits of IXSupport (862,000), BufferManager (726,000) and
the Toolbox modules (Window, Menu, Iconbar, DCS: 600,000 each). The test
tells 26-bit from 32-bit: on a 32-bit processor TEQ pc, pc always sets Z,
so the LDMNE never runs, but the Pi's Cortex-A72 (like the A78C and X1C)
raises "undefined instruction" for it anyway, and NativeSupport skipped it
each time. A privileged instruction with condition NE straight after TEQ
pc, pc is now made a NOP (MOV r0, r0), so it never traps: in the ROM as
NativeSupport starts, in modules as their code is patched (at start and as
they're loaded), and any that still traps the first time it does. Only
outside application space, as with the other stubs. *NativeSupport counts
them; NativeSupport$NoCondNOP set before it loads leaves them as they were.
Checked natively under QEMU (which doesn't trap them, so the count of traps
can only be seen on a Pi): 44 made NOPs (39 in the ROM, 5 in RMA modules),
IXSupport's, BufferManager's and Window's read back as &E1A00000, the
desktop and the SWI benchmark run as before.

### NativeSupport 0.34: SWIs without a trap (9 Nov 2026; needs RISC OS 5.31-20 or later, not yet in a package)

The busiest SWIs in the ROM are made without a trap to Linux, a second go
at 5.31-6's fast SWI (that one pushed registers on the caller's stack,
which broke code with no room on it). With a ROM that has PVirt_SWIStubs
(5.31-20 onwards), NativeSupport finds 64 KB of the ROM's unused fill (all
&FF) within branch reach of all the ROM's code and puts its stubs there.
The fast SWI entry's handler counts the SWIs trapped at each ROM site;
after 16, the site's SWI is replaced by a branch to a stub of its own,
which switches to SVC mode the way the HAL does and enters the SWI handler
with the return address after the site. OS_WriteS, OS_EnterOS and
OS_BreakPt are left alone (they read or change what follows the SWI or the
mode). NativeSupport's FileSwitch checks see a stub's return address as
its site's. *NativeSupport SWIStubs On|Off; NativeSupport$NoSWIStubs set
before loading leaves it off; *NativeSupport lists the counts and the
sites still trapping most.
- Each stub's working words are in a page of their own next to its code:
  QEMU throws away a page's translated code at every write to it, which at
  first made a SWI three times as slow there.
- *NativeSupport SWIStubs On puts the stubs made before back at once.
Checked natively under QEMU on the 1.0.0020 image with 5.31-19 patched to
have PVirt_SWIStubs: 320 sites given stubs, the desktop runs; BASIC, 3 runs
each, stubs on against off: SYS OS_ReadMonotonicTime 26.1 against 31.1 µs,
SYS ColourTrans_SetGCOL 33.8 against 49.3 µs (QEMU makes a trap cheap, so
a Pi should gain more).

## 1.0 (2026-10-21 to 2026-11-08; images 1.0.0020, the first public release)

### 8 Nov 2026: images 1.0.0020

The images rebuilt from 1.0.0019's with riscos-rom 5.31-19, riscos-support
1.0.0037-1 (NativeSupport 0.33, rol-fb with the relative mouse) and
riscos-harddisc 1.0.0038-1 (`images/rebuild/mk*20.sh`). 1.0.0019 was never
published; 1.0.0020 is the first public release (RELEASE-NOTES.md).
Checked under QEMU: the generic image and the Dev Kit image's root reach
the desktop with RISC OS 5.31-19 and NativeSupport 0.33, natively.

From a test bed to RISC OS on Linux's images: the Linux side, the desktop
parts, and natively on real machines. What users get from this comes in
the images (1.0.0001 onwards) and through Updates (riscos-rolpkg's
CHANGELOG lists each package).

### 8 Nov 2026: RISC OS 5.31-19 and riscos-support 1.0.0037-1 (the mouse speed and 4K in 16 million colours, released)

- **RISC OS 5.31-19** (the owner's DDE build of rol/src 44da7369c) is
  packaged: the mouse speed applies to a mouse, the screen can be up to
  64 MB (4K and 5K in 16 million colours), programs moving the pointer move
  it on screen, a Thumb program's undefined instruction is reported at the
  right address. Checked under QEMU at 3840 x 2160 with a USB mouse and
  with a tablet; Iris 1.039 draws bbc.co.uk.
- **rol-fb** (riscos-support 1.0.0037-1): the pointer is drawn where RISC
  OS has it from the start, not only after the mouse first moves, and
  stays right when its shape changes.

### 8 Nov 2026: NativeSupport 0.32 and 0.33, making or removing a dynamic area no longer stops the desktop (riscos-support 1.0.0035-1, 1.0.0036-1)

- **The bug:** from NativeSupport 0.30 (riscos-support 1.0.0031-1), once
  a program had made a dynamic area, RISC OS could abort in NativeSupport
  at every address check, and the desktop stopped. EDT and crossdev both
  reported it.
- **The cause:** the PMP area nodes NativeSupport finds in the system
  heap could be a heap block that only looked like one.
- **The fix:** each one is now checked with OS_DynamicArea 2.
- **Also, for RISC OS 5.31-19:** an undefined instruction in Thumb code
  gives lr = the instruction + 2, as on a real ARM.

### 8 Nov 2026: the mouse speed, and 4K in 16 million colours (riscos-support 1.0.0034-1, riscos-harddisc 1.0.0038-1; RISC OS 5.31-19 to be built)

From Chris's report: on a Pi 5 with a 4K monitor, Configure's mouse
speed did nothing, the pointer was slow, and 4K had only 32 thousand
colours.
- **rol-fb 3:**
  - with RISC OS 5.31-19, a mouse's movement goes to RISC OS as relative
    moves, so the mouse speed applies;
  - the pointer is drawn where RISC OS has it;
  - tablets (UTM) and older ROMs carry on as before;
  - the Pi's monitor definition lists modes up to 64MB.
- **The UTM monitor definition** is kept in `harddisc/extras` now, with
  4K and 5K modes.
- **RISC OS 5.31-19** (the `nightly-merge` source; built with the DDE):
  - SocketKVM takes relative moves and tells the front end where the
    pointer is (protocol version 3);
  - the screen memory can be 64MB (was 16MB).
  - Checked here with 5.31-18 binary-patched to 64MB: 3840 x 2160 in 16
    million colours.

### 8 Nov 2026: riscos-support 1.0.0033-1 (the pointer on a 4K monitor)

- rol-fb scales the pointer with the desktop, in whole multiples. On a Pi
  with a 4K monitor, which shows the 1920 x 1080 desktop twice the size,
  the pointer was half the size of everything else. Images 1.0.0019 have
  1.0.0032-1; Updates brings this.

### 8 Nov 2026: images 1.0.0019, the first public release

- **The images rebuilt with the newest of everything:** RISC OS 5.31-18,
  riscos-support 1.0.0032-1 (NativeSupport 0.31), riscos-harddisc
  1.0.0037-1, and kernels 7.2.0-4 (generic and Dev Kit) and 6.6.78-6 (Pi).
  - They're made from the published 1.0.0018 images, without rebuilding
    Debian (`images/rebuild/`). The packages are put in as dpkg would, and
    their postinsts' work is done against the image. `/riscos` and
    HardDisc4's own directory now belong to RISC OS on the generic image
    too, as on the Dev Kit's.
  - The generic image boots to the desktop in QEMU (UEFI, Cortex-A76,
    natively) with the versions above, and the Dev Kit image's root boots
    with its own kernel.
  - A 1.0.0018 image updated through Configure → Updates from a copy of
    the repository gets the same versions, and Roll back is then offered.
- **RELEASE-NOTES.md** is 1.0.0019's:
  - the full history since the test bed began;
  - screenshots of what RISC OS on Linux adds to RISC OS
    (`docs/screenshots/1.0.0019`).
- **The `riscos-5.31-source` branch has RISC OS 5.31-18:** the HAL's
  GetVCPU/get_tls interrupt fix and the kernel keeping SPSR_svc.
- `images/README-*.txt` for 1.0.0019.

### 8 Nov 2026: the numbers RISC OS Open allocated (not yet packaged)

| What | Now | Was |
|---|---|---|
| NativeSupport_PMPOp, NativeSupport_AbortReturn (NativeSupport 0.31 has a SWI chunk with names) | &5AF40, &5AF41 | &C0002, &C0003 |
| LinuxCodec_Open … LinuxCodec_OverlayHide | &5AF00 … &5AF08 | &5A440 … &5A448 |
| Errors of LinuxAudio, LinuxCodec (with VCHIQ, BCMSupport, PCI), LinuxShell, NativeSupport | &8235xx, &8236xx, &8237xx, &8238xx | &81A0–1, &81A30–62, &81A70–77, &81A8–A |

- **The QEMU patch** answers NativeSupport's new SWI numbers, as the lite ARMEABISupport now uses them. It also gains 0.28's OS_Memory 24 / OS_ValidateAddress item, which this copy didn't have yet.

### 7 Nov 2026: riscos-support 1.0.0031-1 (NativeSupport 0.23 to 0.30)

- **NativeSupport 0.30: Thumb-2 code isn't patched as ARM.**
  - **The Iris crash:** a word that is also a Thumb-2 32-bit branch (`B<c>.W`, `B.W`, `BL`) is no longer taken for a conditional `MSR CPSR`. JavaScriptCore's interpreter in Iris 1.039 has two: `beq.w` after a call, `F000 812D`, read as `MSRHI CPSR_fsc, r0`. Patched to a UDF, the web process went to "throw" with no exception pending and aborted on bbc.co.uk.
  - **The neighbour rule:** a same-condition neighbour must be an MSR that sets the control field. Without this, a libwebkit2gtk `.rodata` table and NetSurf data were patched.
  - **The 5.31 ROM's PMP areas:** JIT code in the ROM's own `mmap#` areas is left alone. Before, MiniBrowser's links were dead with the JIT on.
- **NativeSupport 0.28: OS_Memory 24 and OS_ValidateAddress answer for PMP areas page by page**, as the kernel's CMA_AddRange does. Shared library code and thread stacks can now be checked (EDT); unmapped pages aren't accessible.
- **NativeSupport 0.27:**
  - **Thumb-2 IT state:** a return into a Thumb-2 IT block keeps its IT state, on all four routes back to Thumb code. This was WebKit's random crashes.
  - **SWIs inside the SIGILL handler** run with SIGILL, SIGSEGV and SIGBUS let in. EDT starts.
- **NativeSupport 0.23 to 0.26: the DDE's ROM build comes out unpatched.**
  - A program's own synchronisation of its data is left.
  - Patched words a program writes to a file are put back.
  - `MRS` in application space is a UDF site, not a branch to a stub.

### 6 Nov 2026: riscos-rom 5.31-18, riscos-support 1.0.0029-1, riscos-harddisc 1.0.0035-1, riscos-kernel-wdk2023 7.2.0-4

- **NativeSupport 0.21: programs over 64 MB are patched.** A program's own
  image (its AIF read-only and read-write areas) is patched whatever its
  size, not only up to 64 MB: the web browser (105 MB) wasn't, so
  UnixLib's `MSR CPSR_c` back to user mode did nothing and the desktop
  stopped. A synchronisation of part of the program's own image is patched
  too, but only while that program is running (the current active object
  is &8000): under BASIC, &8000 can still hold the last program's header.
  0.20's rule for the rest of application space stays (the DDE's buffers).
- **NativeSupport 0.22: code BASIC assembles is patched again.** 0.20 left
  every synchronisation in application space that didn't start a program
  (for the DDE's buffers), so Iris's AlignExOff (OS_EnterOS, MRC,
  `MSR CPSR_c,#&10` in a DIM block) stayed in SVC mode and Iris 1.0.29
  stopped at its banner (Chris's Pi 5). Now only FileSwitch's are left (a
  file loaded with OS_File's code flag: the DDE's case); the SWI vector
  notes who called OS_SynchroniseCodeAreas.
- **SPSR_svc is kept across interrupts.** The kernel's IRQ entry (the
  Linux build, 5.31-18) keeps SPSR_svc as it kept r14_svc: interrupt
  code's SWIs (CallEvery routines, ScreenBlanker's ticker) wrote it, so
  SVC mode code between setting SPSR_svc and `MOVS pc` came back in SVC
  mode with IRQs off; natively each of those instructions is a trap, and
  0.2% of such pairs made with IRQs on went wrong (UnixLib's mode changes).
  LinuxAudio's, USBDriver's and SCSILinux's ticker routines also keep it
  themselves (for older ROMs). Code should still keep IRQs off between the
  two, as RISC OS's own does.
- **rol-fb: Configure → Screen shows the monitor and the mode.** With a
  real monitor (`-n`), a monitor definition file from Linux's modes and
  the EDID's name (Monitors.Linux.Screen); each start writes the start-up
  mode file the way Configure does (a plain `LoadModeFile` and `WimpMode`
  with the frame rate), only while it's rol-fb's own, never once Configure
  has saved one.
- **riscos-rom 5.31-18** also stops the occasional stall on the start-up
  screen (an IRQ landing in `__PVirt_GetVCPU`).

### Native: the fast FPA entry (5 Nov 2026; riscos-support 1.0.0028-1, riscos-kernel-pi 6.6.78-6, riscos-kernel-generic 7.2.0-4)

- **FPA instructions (coprocessors 1 and 2: FPEmulator's) go to RISC OS's
  undefined instruction vector straight from Linux's trap**, instead of
  through a SIGILL, NativeSupport's and the port's handlers and a
  sigreturn. The kernel side, `kernel/*/0201-riscos-fast-fpa.patch` (on
  top of 0200): prctl PR_RISCOS_UND (0x524f5302) names the handler; the
  kernel skips an instruction whose condition fails, otherwise writes a
  SIGILL-shaped frame (siginfo, r0-r14, pc, CPSR) on the signal stack,
  sets the I bit of RISC OS's virtual CPU (the TLS block's byte 13, the
  old byte in si_errno) and jumps to the handler. Setting the I bit, as a
  real undefined instruction exception does, means an interrupt signal
  arriving in the handler is deferred by the port, as one in its SWI
  handler is (taken there, the RISC OS IRQ code's SWIs could overwrite
  the frame). The RISC OS side is NativeSupport 0.19's `ns_und_fast`
  fast entry` (riscos-linux-testbed): the port's ENTER_EXCEPTION(UND)
  done in place, then vectors[0]. `*NativeSupport FastFPA On|Off`,
  `NativeSupport$NoFastFPA`; other kernels and ROMs: the usual path.
- Tested natively (QEMU's Cortex-A76, the generic 7.2 kernel, the
  1.0.0018 image): testbed `tests/programs/fpa.bas` (FPA arithmetic,
  conversions, compares, conditions passing and failing, SFM/LFM, on 16
  awkward values) gives the same sum (&A4907357, as QEMU's own FPA
  emulation does) with the fast entry off and on, twice each; 500,000
  FPA instructions took 150 and 153 cs off, 60 and 65 cs on (2.4 times
  as fast under QEMU's emulation). On a Raspberry Pi 4 (6.6.78-6): the
  same sum, 27 cs off and 6 cs on, 4.5 times as fast (FPEmulator emulates
  a run of FPA instructions per trap: about 5 µs a trap through the
  signal, 1 µs through the fast entry).

### QEMU: cheaper TB lookups (4 Nov 2026)

- The VFP state the translated code depends on (short-vector length and
  stride, FPEXC.EN, the inline floating point's FZ and rounding mode) is
  kept with QEMU's cached TB flags, rebuilt when FPSCR or FPEXC is
  written, instead of being worked out at every jump through a register
  or return (`qemu/` patch item 13). Checked with QEMU's own debug build,
  which compares the cached flags at every lookup, over the whole suite.
- Direct jumps are chained across pages too (QEMU only chains within a
  page, for system emulation's sake; in user mode a page's code is
  invalidated, and the jumps into it unlinked, when it's unmapped,
  loses execute permission or is written). `RISCOS_NO_XPAGE_CHAIN=1`
  turns it off.
- FFmpeg's H.264 decoding (720p, one thread) 7.19 s -> 5.65 s (21%);
  ROBench: SWI calls 1.26x, LZ77 compress 1.37x (1.5x on an AArch64
  host), the rest within noise.

### QEMU: NEON integer inline (4 Nov 2026)

- The test bed's QEMU no longer calls a helper per lane for NEON's long
  and wide arithmetic (VADDL/W, VSUBL/W, VMULL, VMLAL, VMLSL, VABDL,
  VABAL), narrowing shifts (VSHRN, VQSHRN, VQRSHRUN and the rest; QC
  too), VSHLL/VMOVL, 16-bit multiply by scalar, VZIP/VUZP, and 8- and
  16-bit VLD2/VLD4/VST2/VST4: they're host vector instructions on x86-64
  and AArch64, through new TCG vector ops (`qemu/` patch item 12).
  ROBench neon: blend 3.4x, yuv2rgb 5.6x, sad 2.1x on x86-64 (2.3x,
  4.5x, 1.6x on an AArch64 host); FFmpeg's H.264 decoding 9% faster.
  `RISCOS_NO_INLINENEON=1` turns it off.
- Tests: `t_neonperm` (236 forms, `tests/gen-neonperm.py`); `t_neonint`
  and `t_neonperm` give the same CRCs with it, without it, and with
  QEMU's exact emulation, on both hosts.

### Running natively (NativeSupport 0.11 to 0.17)

- User-bank LDM/STM ^ (also next to an MRS already stubbed, conditional
  and single-register), returns to Thumb code (Iris's JavaScript), CP15
  barriers in user mode, squeezed programs patched once unsqueezed, abort
  handling that no longer loops or ends RISC OS on a bad stack.
- JIT code left alone; Reporter's SWIs ignored without Reporter;
  `*NativeSupport` lists the busiest patched sites, dynamic areas and free
  address space; the kernel's sites found by their code.
- ARMEABISupport 1.05's mmaps over 100MB; dynamic areas created without
  the Abortable flag; the kernel does physical memory pools itself from
  RISC OS 5.31-3.
- **0.16: the fast SWI entry.** With riscos-linux kernels that have it
  (`kernel/*/0200-riscos-fast-swi.patch`), RISC OS's SWIs go straight to
  the ROM's handler instead of through seccomp and a signal: about 2.4 µs
  down to 745 ns on a Raspberry Pi 4. `*NativeSupport FastSWI On|Off`,
  `NativeSupport$NoFastSWI`. Other kernels: the usual path.
  On a Raspberry Pi 4: ROBench's OS_SWI 3.3 times faster, OS_ReadVarVal
  2.4, BPUT 4.2, BGET 2.0, Draw strokes 2.8. It needs no change to the
  ROM. (ROL-ROM's CHANGELOG has the whole story, including the ROM-side
  patching it replaced.)
- **0.17: counting traps.** `*NativeSupport Reset` starts the counts again
  and the report says how many seconds they cover; each busy place is
  named by its module (`SoundScheduler+&628`); traps of instructions whose
  condition failed (which some processors, the Pi 4's Cortex-A72 among
  them, still trap) are listed by place, as other traps are. For finding
  what costs RISC OS on Linux time in a program (RiscOSM's map drawing).
- **0.18: returns to user mode without a signal.** The kernel returns to
  user mode through the port's LoadUsrRegisters; NativeSupport had made
  its first instruction trap (to fix up returns to Thumb code), so every
  return cost a signal: 2.3 million in a RiscOSM map draw, about 10 s on
  a Pi 4 (RiscOSM took 30 s, 17 s on native RISC OS). It now branches to
  a 7-instruction stub that does the same fix-up, in the ROM image's
  unused fill near its end (the trap is kept if there is none).
  `*NativeSupport` says which.

### Tests and tools (3 Nov 2026)

- `ixfs-freespace`: IXFS's free space (OS_FSControl 49 and 55), which
  failed before RISC OS 5.31-11 (StrongEd couldn't save to IXFS).
- `select-eof` (`t_eof`): the other end's close seen by `select()` and
  `read()`, which before RISC OS 5.31-12 waited out the timeout instead
  (ClawsMail's HTTP fetches took 60 s each; from riscos-gtk's handoff).
- USB discs: Eject retries for a second if the disc is busy, and if it's
  still in use (a file on it open) rol-usbd says so (`busy-NAME` in
  /riscos/mediactl) and !DiscIcon reports it, instead of nothing
  happening. !DiscIcon lists another directory before ejecting (IXFS keeps
  the directory it listed last open, which kept the disc busy), and a
  disc's directory windows close when it goes, ejected or pulled out.
- Updates: a Changes button under the RISC OS on Linux packages opens a
  window of what each version newer than the one installed changes (and
  what the installed one changed), from rol-info's `@changes` (the
  repository's changes.txt, fetched by Check for updates).
- `*IXRun` in protected RISC OS (where it always failed with ENOENT: no
  Linux programs or terminals in RISC OS's own view of the files) is an
  alias for LinuxShell 0.03's new `*LinuxUser`, which has rol-cmd run the
  command as RISC OS's own Linux user (riscos; rol-cmd's `@user` request:
  no password, no_new_privs, starts in HardDisc4), always: through the
  shell, so `*IXRun ls` works as well as `*IXRun /bin/ls` (IXSupport's own
  doesn't search the path, and needs Linux programs and a terminal in
  RISC OS's view).
- rol-kvm `-c` may name a regular file, followed as it grows, for
  tools/native-vm's VM (a FIFO can't be shared with it).

### The images' Linux side (images/fe)

- init: Debian 13 base; protected RISC OS (its own user and view of the
  files); the root file system fills the disc; logs on the FAT partition;
  NTP all the time and the time kept across starts; RISC OS's RAM from
  what Linux has free (`ROL_RAMSIZE_MB`); a start-up screen; devpts;
  restart restarts the machine; shutdown and restart leave the disc clean.
- rol-fb: the screen at the monitor's size (a mode saved in Configure
  kept); only what changed is redrawn; a clear hardware cursor (UTM);
  Alt+Shift+Backspace as Break; **video overlays** (LinuxCodec's and
  VideoOverlay's buffers on the display's video plane, under the desktop:
  on the Pi the desktop goes on a second plane over the video's, so the
  pointer, windows and menus stay on top); the keyboard LEDs as RISC OS
  has them (with SocketKVM's `c_leds`, RISC OS 5.31-9).
- rol-cmd and `*Linux` (LinuxShell) with a root password; output
  line-buffered for Updates.
- rol-usbd: RISC OS's USB device interface (USBDriver) for devices Linux
  has no driver for (PDFS); **USB discs and SD cards** mounted in
  `/riscos/media` (FAT, exFAT, NTFS, ext), with files not marked
  executable; a disc it can't mount described in the kernel log;
  `/riscos/mediactl/usb` for `*USBDevices`.

### Modules and the desktop (harddisc, modules)

- LinuxCodec 0.01 to 0.03: Linux's V4L2 video decoders (the Pi's H.264)
  for RISC OS programs.
- The VideoCore stand-ins (VCHIQ, BCMSupport, PCI) over `/dev/vchiq`, for
  ReelHWAccel.
- LinuxOverlay: VideoOverlay's GraphicsV calls (20-28) on rol-fb's
  overlay plane: Reel's hardware overlay.
- USBDriver: `*USBDevices` also lists Linux's own USB devices.
- !DiscIcon: HardDisc4 on the icon bar (Free, drag to copy), USB discs and
  cards with the removable drive icon.
- Configure: Updates (apt from the desktop, roll back), Linux network,
  Scroll wheel direction (KVMWheel).
- NetWatch: name servers follow the network.
- PackMan set up with riscos-packages and riscosdev.com's list.
- MbufManager (with MbufRes) for RISC OS before 5.31-7; GCCSDK's
  ARMEABISupport 1.05 installed (1.08 isn't stable on RISC OS on Linux);
  Iconv 0.91.

### FileCore discs (with RISC OS 5.31-10)

- rol-usbd recognises a disc or partition in RISC OS's FileCore format
  (the boot block's checksum and disc record), leaves it unmounted, lists
  it in `/riscos/mediactl/filecore` and hands it out, opened exclusively
  (`O_EXCL`, so Linux can't mount it meanwhile) with `O_DSYNC`, on the
  abstract socket `rol-usbd-discs`.
  Only USB discs, removable cards and SD cards in the machine's own slot
  (by the card's MMC type), never internal discs (eMMC, SATA, NVMe). A disc RISC OS
  set up (FileCore across the whole disc, even with a partition table: a
  Pi card or SSD with its FAT Loader inside) is given whole, none of its
  partitions mounted. The check also wants FileCore's ID length and a
  size that fits the disc (a FAT image is rejected).
- SCSILinux: the SCSISwitch driver (in place of SCSISoftUSB) that makes
  each one a SCSI device for RISC OS Open's SCSIFS and SCSIFiler, doing
  their commands on the disc (reads and writes of its sectors, its size,
  INQUIRY, sense data). `SCSILinux$Test` names a disc image file to use as
  a disc, for testing. One unit (LUN 0) per disc. A disc is removable (`SCSI::0` on) or fixed (`SCSI::4` on) as Linux says.
- `tests/filecore.sh`: HForm formats a disc image through SCSIFS and
  SCSILinux; a file and a directory copied on and back must be identical
  (contents and types); `*Verify`; a second boot reads again.

### Tests

- `t_select` (Socket_Select's timeout, 5.31-4), `t_sockopt` (5.31-6),
  `t_accept` (data sent before Socket_Accept, 5.31-7), `t_mimetype`
  (types from extensions, 5.31-8).

## 0.10 (2026-10-18)

Running natively: on a processor that runs 32-bit ARM Linux programs (a
Raspberry Pi 4 or 5), without QEMU, with what the test bed's QEMU adds.

- New module `NativeSupport` (C on the module framework; loaded first by
  `rol-run`, does nothing under QEMU). It patches the privileged PSR
  instructions in code loaded from disc (at Service_ModulePreInit and at
  each code synchronisation, through the kernel's cacheflush calls:
  application space, the RMA and dynamic areas, where SOManager puts
  shared libraries) into
  undefined instructions that its SIGILL handler emulates with the port's
  virtual CPU modes; `MRS Rd, CPSR` goes to a stub without a signal.
  Other privileged instructions are emulated when they trap (CP15
  including DFAR/DFSR/MIDR, SPSR, LDM/STM ^, `<op>S pc`, SWP, cache
  maintenance by address). The emulations run under a fault probe: a bad
  address fails the emulation instead of killing RISC OS.
- PMP dynamic areas (the kernel's PhysOp/LogOp/Resize/GetPages), OS_Memory
  0, OS_DynamicArea 22 and SWIs &C0002/&C0003 through the SWI vector, so
  both ARMEABISupports work; the data abort address and status; IXFS
  directory reads without gaps; the sound modules patched in the ROM.
- Whole-cache synchronisations (do_IMB_Full) are recognised: only the
  RMA is scanned for code then (code put there that isn't a module, as
  vector handlers are), not all of memory.
- VFPSupport: 32 D registers when Linux reports NEON (an arm64 kernel's
  32-bit HWCAP has no VFPD32).
- `ROL_VM=tools/native-vm/vmexec` runs `rol-run` (and `tests/run.sh`)
  natively in a virtual Cortex-A72 (`qemu-system-aarch64`), for checking
  on x86 or a Mac. All checks pass there (49, two FIFO ones skipped), and
  all 51 under QEMU.
- Iris (with GCCSDK's ARMEABISupport 1.08 and its shared libraries)
  starts natively.
- The Pi image runs the port natively; the UTM image (Apple Silicon has
  no AArch32) keeps QEMU.

## 0.9 (2026-10-18)

Floating point and NEON floating point inline: QEMU no longer calls a
helper for each VFP or NEON float instruction when the host FPU can be
shown to give the guest's exact result (`qemu/` patch item 11).

- New TCG vector opcodes (x86 AVX and aarch64 back ends): add, subtract,
  multiply, divide, square root, int/float conversions on float lanes, a
  32-bit store from a vector register, and two 64-bit halves joined. The
  ARM front end (`target/arm/tcg/riscos-fp.h`) uses them for VADD, VSUB,
  VMUL, VNMUL, VDIV, VSQRT, VMLA, VMLS, VNMLA, VNMLS (single and double),
  and NEON's VADD, VSUB, VMUL, VMLA, VMLS (also by scalar).
- A fast path is used only when its result is the guest's: the guest's
  inexact flag already set (an FPSCR write now sets it for NEON too),
  round to nearest, no denormal input where FZ would flush it, and each
  result a finite normal number (or an exact zero). Anything else runs
  the old helper, from code at the end of the translation block, so the
  fast paths run straight through from one instruction to the next.
- The VFP FZ bit and the rounding mode are part of a translation block's
  key, so "RunFast" programs (FZ set) get their own inline code, and code
  under another rounding mode the helpers as before. Code translated
  before a program's first inexact result keeps its slow paths inline
  (exact-only arithmetic doesn't leave the block on every instruction).
- Done with integer instructions: VCMP/VCMPE, VABS, VNEG, the VFP
  conversions (integer to float, single to double and back, float to
  integer toward zero), and NEON's compares (also with zero), VMAX, VMIN,
  VABD and float/integer conversions.
- NEON Q operands are loaded as their two D halves: VLD1 writes a Q
  register as two 64-bit stores, which a 128-bit load can't take from
  the store buffer (ROBench FIR 1.7x on its own).
- QEMU bug fixed on the way: its optimizer aborted on `0 - constant` for
  vectors on hosts with a vector negate (aarch64).
- Tests: `t_fpconform` covers more (NEON compares with zero, VACGT,
  64-bit NEON forms, VMUL/VMLS by scalar, VCMP with #0, VCVT.F64.U32,
  integer limits; CRC now c7541c16, 20.3 million results) and runs with
  QEMU's exact soft float, its host FPU helpers and the inline code;
  new `t_fpchain` runs long generated blocks of VFP and NEON
  instructions that feed each other, in ARM and Thumb (IT blocks), in 16
  FPSCR modes (CRC ce555057), and `t_fpchain_long`, blocks long enough
  for TCG to run out of temps and translate them again. 51 checks. Also checked under a
  `--enable-debug-tcg` build, and with two independent code reviews.
- A TB has at most 16 inline FP instructions: a slow path taken goes on
  in a new TB from the next instruction, so long straight-line FP code
  (with NaNs, say) would otherwise be translated again from each one.
- `RISCOS_NO_INLINEFP=1` turns the inline code off.
- ROBench on the Mac Studio's Linux VM (aarch64; release builds, LTO),
  against 0.8.1: Whetstone 1.4x, LINPACK 1.09x, FFT 1.3x, N-body 1.49x,
  Mandelbrot 1.13x, matrix multiply 1.26x; NEON saxpy 1.85x, FIR 1.71x,
  4x4 transform 2.35x. NEON integer code is unchanged.

## 0.8.1 (2026-10-18)

- SoundControl had the wrong SWI chunk (&51400): it is SoundCtrl's &50000,
  so Configure's Sound plug-in ("SWI &50000 not known") works. New check
  `soundctrl` calls the SWIs by name (45 checks).

## 0.8 (2026-10-18)

Sound. The port's ROM has RISC OS Open's SoundDMA (1.88, the HAL
version) and the sound modules above it, but no audio hardware, so it
never had sound. Now RISC OS Open's own modules make the sound and the
test bed passes it to Linux:

- `modules/LinuxAudio`: a HAL audio controller device (API 3, synchronous
  custom DMA) and mixer for SoundDMA, sending each buffer to a Linux FIFO
  (paced by its reader; dropped at the sample rate with none). `rol-run`
  loads it and restarts the ROM's SoundDMA, which finds it.
- `modules/SoundControl`: RISC OS Open's SoundControl 1.06 from source
  (the mixer interface: SoundCtrl SWIs, *MixVolume). SharedSound 1.20
  comes from the Pi ROM (`basicvfp/fetch.sh`), its Messages from
  LinuxAudio.
- `qemu/`: the ROM's sound modules change mode with plain MSRs, which
  Linux ignores (SoundScheduler crashed on its first event): QEMU emulates
  them, as it does for code from disc (`RISCOS_PSR_ROM_MODULES`).
  OS_Memory 0 gives the logical address for addresses outside application
  space, where the port refused (SoundDMA asks when it starts).
- `ROL_SOUND_WAV=FILE` saves the sound as a WAV file
  (`tools/rol-sndcap.py`); `ROL_SOUND=silent` keeps the silent stand-in.
- Tests: `sound-out` (a 440 Hz note panned left, a linear handler's output,
  a scheduled note, checked in the WAV file), `sounddma` now on the real
  SoundDMA (8 sample rates), `sounddma-silent`. 44 checks.

## 0.7.1 (2026-10-18)

- `modules/WindowScroll`: RISC OS Open's own WindowScroll 0.03 (source
  from gitlab.riscosopen.org, BSD-3-Clause, unchanged in `rool/`) built on
  the test bed's C module framework, with the pieces of the C library,
  RISC_OSLib and CMHG it needs (`port/`). It replaces 0.7's WheelScroll
  task: its task starts with the desktop (Service_StartWimp), it scrolls
  smoothly, follows panes to their parents, sends extended and line scroll
  requests where windows ask for them, and *WimpScroll sets the scroll
  type, line scrolling and speed as on a Pi. `tests/desktop-wheel.sh`
  tests it end to end.

## 0.7 (2026-10-18)

Floating point and NEON: the instructions go to the host's FPU and
vector unit where the answer can't differ from QEMU's exact emulation
(ROBench 1.01, which adds NEON tests). On an Apple Silicon Mac (the UTM
image): floating point 1.1-1.4 times as fast, NEON 1.9-4.7 times (FIR
filter 2.7x, 4x4 transforms 4.7x, YUV to RGB 2.0x); on x86 FP 1.2-1.4x,
NEON 1.3-3.7x. Before this, NEON code ran slower than the same code in
plain C under QEMU.

- `qemu/`: a host FPU fast path for add, subtract, multiply, divide and
  square root, single and double. The result is kept when it's a finite
  normal number (or an exact zero); the inexact flag is worked out
  exactly (TwoSum, exact products) when it isn't set yet. QEMU's own
  hardfloat only ran once inexact was already set, so exact arithmetic
  (integers held in floats) always took the soft path. NEON's four float
  lanes (VADD, VSUB, VMUL, VMLA, VMLS, by scalar too) go through the host's
  vector unit in one helper call. `RISCOS_NO_HOSTFP` turns it off.
- `qemu/`: VMRS APSR_nzcv (after every VCMP) sets the flags directly,
  without helper_cpsr_write.
- `qemu/`: one helper per instruction, vectorised by the host compiler,
  for the NEON 8- and 16-bit long ops (VADDL/VSUBL/VADDW/VSUBW, VABDL,
  VABAL, VMULL, VMLAL, VMLSL), narrowing shifts (VSHRN, VRSHRN, VQSHRUN,
  VQRSHRUN, VQSHRN, VQRSHRN), VMOVL/VSHLL and .I16 by-scalar multiplies;
  QEMU made two to six calls of 32 or 64 bits each.
  `RISCOS_NO_HOSTNEON` turns it off.
- `tests/programs/t_fpconform`: 14.4 million results (76 instructions x
  16 FPSCR modes, special values) and `t_neonint` (324 NEON integer
  instructions, every shift count), as CRCs; the same on x86-64 and
  aarch64 hosts, and the same as QEMU's exact emulation.
  (`tests/gen-neonint.py` writes t_neonint.c.)
- `modules/KVMWheel/WheelScroll`: the scroll wheel now scrolls windows.
  KVMWheel only told the kernel; scrolling windows is the job of RISC OS
  5's WindowScroll module, which the port's ROM doesn't have (the Pi
  ROM's copy is linked to its ROM's C library, so can't be loaded from
  disc). WheelScroll is a small task that does it: a Scroll_Request to
  windows that ask for them, otherwise an Open_Window_Request with the
  scroll offset moved. `tests/desktop-wheel.sh` checks it end to end.

## 0.6 (2026-10-18)

QEMU speed, profiled with perf while ROBench ran (the RISC OS benchmark,
riscos-robench). On the x86 test bed, against 0.5.1: SWIs 4.8 times as
fast, OS_ReadVarVal 2.6, byte-stream files 2.4-2.5, graphics 1.4,
BASIC 1.35, integer and floating point 1.1 (geometric means per group);
-O3 and LTO add 10-20% on top. On an Apple Silicon Mac (the UTM image):
SWIs 694k/s -> 3.4M/s.

- `qemu/`: the ROM's DynArea_PMP stubs are trapped when translated, not
  as breakpoints: with any breakpoint set QEMU checks every jump between
  translated blocks (a quarter of the time in integer code).
- `qemu/`: an SWI from RISC OS code no longer goes through a host signal
  (a signal frame and several host system calls each). The translated
  code calls a helper that does what the port's SIGSYS handler does
  (ENTER_EXCEPTION(SVC)) and carries on at the SWI vector.
  `RISCOS_NO_FASTSWI` and `RISCOS_NO_INLINE_SWI` turn it off.
- `qemu/`: __kernel_get_tls and __kernel_memory_barrier are generated
  inline (the port calls get_tls about five times per SWI), and so is
  MRS Rd, CPSR in code loaded from disc (UnixLib and SharedCLibrary read
  it often), instead of leaving the translated code.
- `qemu/`: MSR writing only the flags doesn't rebuild QEMU's cached CPU
  state.
- `qemu/build.sh`: -O3 and link-time optimisation.
- `RISCOS_EXCP_STATS` counts exits from the translated code by kind.

## 0.5.1 (2026-10-18)

- `qemu/`: MRC p15 c6 (DFAR) now gives the address of the fault being
  delivered, whatever raised it: a host SIGBUS or SIGSEGV as well as a
  data abort QEMU raises itself, and a signal frame that couldn't be
  written to the guest stack. Before, it gave the last data abort's.
  ARMEABISupport 1.08's abort handler maps a page at DFAR and retries,
  so with a stale address it mapped the same page for ever and the
  desktop stopped (TubeSearch's first HTTPS connection, through
  AcornSSL).
- `qemu/`: IOC timer 0 (&3200040, &3200044, &320004C) is emulated,
  counting down at 2 MHz from 19999. AcornSSL reads it for entropy; the
  port has no IOC, so a program's first secure connection got a data
  abort ("EMT trap" in UnixLib programs).
- `qemu/`: `RISCOS_SIG_DEBUG` lists the signals delivered to the port;
  `RISCOS_PMP_DEBUG=2` lists each abort and each pool page operation.

## 0.5 (2026-10-17)

GCCSDK's ARMEABISupport 1.08 runs on the port, and with it the Iris web
browser (riscosdev.com, April 2026: WebKit, GTK 3, Cairo).

- `qemu/`: what ARMEABISupport 1.08 needs from the kernel.
  - Physical memory pool (PMP) dynamic areas: the port creates them but
    its PhysOp, LogOp, Resize and GetPages are stubs that stop on an
    undefined instruction. Breakpoints on the stubs (found by name in the
    ROM) do them on a memfd per pool and keep the kernel node's sizes up
    to date.
  - OS_Memory 0 for application space gives a made-up physical address
    from the file the port maps at &8000 for the task: 1.08 tells
    programs apart by it.
  - MRC p15 c6/c5 read the last data abort's address and status (1.08's
    abort handler), MRC/MCR p15 c1 (SCTLR), c0 (MIDR, CTR, MPIDR).
  - An emulated exception return to Thumb code resumes in Thumb state
    (aborts taken in Iris's Thumb libraries came back in ARM state).
- `qemu/`: the port's IXFS numbered directory entries counting the
  host's "." and "..", which it hides, so OS_GBPB offsets had gaps.
  UnixLib's readdir needs them to go up by one per entry, so it saw an
  empty directory wherever it had more than about 25 entries: GTK found
  no icon theme, fontconfig no fonts. getdents now leaves "." and ".."
  out for the port. riscos-gtk's GTKThemeTest draws in full.
- `modules/ARMEABISupport` (lite): MemoryOp page allocators (as
  SOManager uses them) and AbortOp handlers, with the page mapping done
  by QEMU (SWI &C0002, abort handlers returning through SWI &C0003).
- `modules/Iconv`: new. UnixLib's iconv calls the Iconv module, which
  HardDisc4 hasn't got: UTF-8, ISO-8859-1/15, Windows-1252, ASCII,
  UTF-16 and UTF-32 (BOM or either byte order), //TRANSLIT, //IGNORE.
  `rol-run` loads it.
- `modules/KVMWheel`: the scroll wheel for SocketKVM front ends (the
  protocol has none): key numbers &1F0-&1F3 become PointerV WheelChange.
- `rol-run`: `ROL_MODULES=DIR` takes the modules from another directory
  (to run with ARMEABISupport 1.08, say).
- QEMU debugging: `RISCOS_SWI_TRACE` (every SWI RISC OS code calls),
  `RISCOS_SWI_RESULT=<hex>` (how one SWI returns), `RISCOS_PMP_DEBUG`,
  `RISCOS_REPORT` (Report_Text0 to stderr).
- Iris's JavaScript JIT works on the port too (the Thumb return fix):
  about 2.4 times faster than without on a test page.
- Tests: `iconv` (37 checks). With 1.08 in place of the lite module 33
  pass: the lite module's *ARMEABISupport_Info and nesting checks
  (`armeabisupport-info`, `system`) don't apply, and 1.08 doesn't unmap
  a hole in the middle of a mapping (`mmap`) or, in `files`, remove the
  directory (to look at).

## 0.4 (2026-10-17)

HardDisc4's applications run.

- `qemu/`: the rest of the privileged instructions code from disc uses
  are emulated with the port's virtual CPU: MRS/MSR SPSR, STM/LDM with ^,
  and exception returns (LDM {..., pc}^, MOVS/SUBS/ADDS pc). HardDisc4's
  SharedCLibrary 6.22 uses them to resume a program after a handler: the
  Mouse configuration plugin stopped with "undefined instruction". In USR
  mode, MSR and CPS now leave the mode and interrupt mask alone, as on a
  real CPU (BASIC VFP's CPSIE in USR mode crashed RISC OS, so !SciCalc
  and every *BASIC64 program in the desktop did). `RISCOS_PSR_DEBUG`
  reports undefined instructions that aren't emulated.
- `modules/SoundDMA`: a silent SoundDMA. The port has none, so programs
  that set sound up stopped with "SWI &4014x not known" (!Maestro, the
  QTM player in !Hopper). It keeps and returns the settings it's given;
  `rol-run` loads it and restarts the ROM's sound modules on it.
- `rol-run`: `ROL_KVM_CONTROL=FIFO` hands rol-kvm a control FIFO (mouse,
  keys, screenshots) in desktop mode.
- Tests: `priv-emulation`, `sounddma`, and `app-scicalc`, `app-maestro`,
  `app-hopper` (HardDisc4 applications that failed, running in the
  desktop): 36 checks. Every application on HardDisc4 was started and
  opened from its icon bar icon; all run but !Omni (its LanManager wants
  Internet 5; the port's Internet module is its own).

## 0.3.1 (2026-10-17)

- `qemu/`: where the host's `vm.mmap_min_addr` is above one page (65536
  on GitHub's runners), QEMU now maps the guest at an offset instead of at
  its own addresses. The port maps from 0x1000, which such a host refuses
  without CAP_SYS_RAWIO, so RISC OS stopped at once ("Failed to reserve
  address space") in containers, including the GitHub Actions jobs
  (outside a container, root could still map there). `RISCOS_IDENTITY_MAP`
  restores the old behaviour.
- `tests/programs/t_clib.c`: missing `<stdio.h>` (a warning).

## 0.3 (2026-10-17)

HardDisc4 5.30 runs unchanged.

- `qemu/`: privileged PSR instructions (`MRS CPSR`, `MSR CPSR` with the
  control field, `CPSID`/`CPSIE`) in code loaded from disc are emulated
  with the port's virtual CPU modes, through its PSR HAL routines (the
  port's own ROM code is unchanged). On Linux they read user mode and are
  ignored, so HardDisc4's SharedCLibrary 6.22, which enters USR mode with
  `MSR`, hung every C program. `RISCOS_NO_PSR_EMULATION` turns it off.
- `harddisc/fetch.sh`: no longer changes `!System` to keep the ROM's
  SharedCLibrary 6.15; HardDisc4's 6.22 is used.
- Tests: `psr-emulation` (MRS, MSR, CPS from BASIC's assembler, and a SWI
  back in USR mode) and `desktop-clib` (6.22 loaded by `!System`, and
  `BootVars` runs with it): 31 checks.

## 0.2 (2026-10-17)

The full RISC OS for Linux: the desktop, and threads.

- **Desktop mode** (`rol-run -d`, `-s FILE`, `-w SECONDS`, `-g WxH`): boots
  RISC OS Open's HardDisc4 (`!Boot`) into the desktop, headless, starts the
  program as a Wimp task, lets it run, and saves the screen as a PNG.
  Returns the program's status if it ended, 0 if it was still running.
  Programs can take more screenshots with `*TBShot`.
- `tools/rol-kvm.c`: a headless SocketKVM front end for the port (screen in
  memory, PNG on request, mouse and keys through a control FIFO).
- `tools/tbshot.s`: the `*TBShot` utility.
- `harddisc/`: HardDisc4 5.30 pinned by sha256 (`make harddisc`), unpacked
  in the port, filetypes as `,xxx` suffixes (`xattr2comma.py`), set up as
  the port's build does. HardDisc4's SharedCLibrary 6.22 hangs C programs
  on the port, so `!System` keeps the ROM's 6.15.
- `unixlib/`: UnixLib (riscos-unixlib edf6965) with the port's patch:
  thread switching and fault handling through the port's HAL routines
  instead of privileged instructions. `make unixlib` builds it; the test
  programs link with it; in the container image it replaces the
  toolchain's `libunixlib.a`.
- Tests: threads, VFP threads and the fault test now pass (they're
  ordinary tests when the patched UnixLib is built, XFAIL otherwise); three
  desktop tests (window in the screenshot, exit status, screen after
  close) with `tests/pngpixel.py`.
- **VFPSupport 0.91**: everything ROOL's VFPSupport 0.18 does that the
  port allows. ElementaryFunctions (ROOL's code, translated to GNU as, in
  a VFMA build and a software-FMA build chosen by HWCAP); ExceptionDump in
  full; switches atomic (interrupts off through the port's PSR device),
  so FastAPI works from interrupt code; one instance only;
  Service_ModulePostFinal on finalisation; Features 2 lists the
  elementary functions; MVFR2 on ARMv8; ROOL's errors. ROOL's own tests
  (`tests/rool`) pass but for lazy activation.
- `basicvfp/`: BASICVFP from RISC OS Open's Pi ROM (`make basicvfp`),
  loaded by rol-run, so `*BASIC64` works as on a Pi. Also takes ROOL's
  own VFPSupport out of the ROM, for a test that calls its elementary
  functions and ours on the same inputs: the same bits and flags.
- **ARMEABISupport**: a program's memory is now told apart by the stack
  the caller runs on (read through the port's PSR device), not by start
  order. Before, a desktop program that ended while one it had started was
  still running freed the other's stacks, and RISC OS hung. A program
  started by `system()` (which SharedUnixLibrary never "cleans up") now
  ends when it frees its own main stack, so its memory is freed and the
  nesting doesn't grow.
- New tests: elementary functions (both builds; correctly rounded results
  and ROOL's edge cases), switches from interrupts, two VFP desktop tasks,
  ROOL's VFPSupport tests, BASICVFP, one instance.
- riscos-crossdev 1.8.1 (its image has the autotools UnixLib's build
  needs). CI caches HardDisc4 and UnixLib; a secret `UNIXLIB_TOKEN` is used
  if riscos-unixlib is private.

## 0.1 (2026-10-15)

First version.

- `bin/rol-run`: runs an ELF (via elf2aif) or Absolute program, or a RISC OS
  command, in RISC OS for Linux, headless. It gives back the output and the
  exit status, with separate statuses for RISC OS errors, time-outs and a
  stop at the prompt.
- `qemu/`: Timothy Baldwin's QEMU changes for the port (SWI intercept,
  real-time signals, sparse ELF loading) ported to QEMU 8.2.2, on top of
  riscos-crossdev's alignment-trap patch.
- `modules/VFPSupport` 0.90: VFPSupport for the port (eager context
  switching, features from AT_HWCAP).
- `modules/ARMEABISupport` 1.90 (lite): stacks, mmap/mremap/munmap and
  Cleanup from one ordinary dynamic area. Programs are told apart by
  start-up and Cleanup, not physical pages.
- `modules/common`: building position-independent C modules with the
  riscos-crossdev compiler (GOT relocated at start, checked by
  `check-pic.py`).
- `rom/`: the ROM image pinned by sha256.
- `tests/`: 13 checks (mmap includes mremap zero-fill) and 3 known failures: pthreads and faults in UnixLib
  programs hang, because UnixLib uses privileged instructions the port
  runs in user mode.
- Container image (`docker/Dockerfile`) on riscos-crossdev 1.8; CI
  workflows.

Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
