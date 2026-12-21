# riscos-linux

The source of **RISC OS on Linux**: RISC OS 5 running on Linux (Debian 13)
on 64-bit ARM machines. The same image starts on a Raspberry Pi
3/4/5/Zero 2 W, in UTM on an Apple Silicon Mac, on other UEFI machines,
and on Pine64's Pinebook and Pinebook Pro. The Windows Dev Kit 2023 has
its own image. Where the processor runs 32-bit ARM code (a Pi, the Dev
Kit), RISC OS runs natively; elsewhere it runs under a patched QEMU.

RISC OS itself is RISC OS Open's, in Timothy Baldwin's
[Linux port](https://github.com/TimothyEBaldwin/RISC_OS_Linux_Source).
[What RISC OS on Linux adds to his port](docs/what-we-added.md) lists
it plainly, against his to-do list.
This repository holds everything else in the images, and how they're
built. Ready-built packages (RISC OS, the Linux side, the kernels) come
from [riscos-rolpkg](https://github.com/adyoull/riscos-rolpkg), which
Configure's Updates uses.

## Built on Timothy Baldwin's port

RISC OS on Linux is built on Timothy Baldwin's
[Linux port of RISC OS](https://github.com/TimothyEBaldwin/RISC_OS_Linux_Source).
It made it possible:
- the RISC OS "ROM" as a Linux program;
- its HAL on Linux's system calls;
- IXFS;
- the SDL front end;
- the sandbox and the build.

This is his to-do list, from his README, and where each item stands now:

| His to-do item | Status |
|---|---|
| Complete the key map | Done by Timothy |
| Fix the realtime clock | Done by Timothy |
| Make data aborts raise errors | Done by Timothy |
| Support writing timestamps in IXFS | Done by Timothy |
| Support reading timestamps in IXFS to centisecond resolution | Done by Timothy |
| Test timestamps | Done by Timothy |
| Add sound modules | Done by Timothy |
| **Add sound output** | **Done here:** RISC OS Open's sound modules play through Linux (HDMI, headphones, USB) |
| Officially allocate names and SWI numbers etc. | Done by Timothy (and RISC OS Open allocated ours for the new modules) |
| Fix failure to truncate unbuffered files opened for output, and the race | Done by Timothy |
| Fix spurious FSEntry_Args 6 (flush) calls when files are closed | Done by Timothy |
| **Perform proper error handling in IXFS** | **Done here:** RISC OS's own errors, the Locked attribute, files over 2 GB |
| Split the video, keyboard and mouse driver into a separate module | Done by Timothy |
| **Detect screen updates to avoid copying the full screen 20 times a second** | **Done here:** only what changed is redrawn |
| **Finish the video, keyboard and mouse driver** | **Done here, as a new front end:** rol-fb, on Linux's KMS (the monitor's own modes, hardware pointer, keyboard LEDs, scroll wheel, video overlay) |
| Fix overwriting of the ROM image when rebuilding RISC OS while it's running | Not addressed for building (Updates replaces the ROM safely on a running machine) |
| **Provide a means to run Linux programs** | **Done here:** `*Linux` (as root, with a password), `*LinuxUser` and `*IXRun` |
| **Implement PMP dynamic areas** | **Done here:** in RISC OS's kernel (5.31-3), so ARMEABISupport 1.08 and Iris work |
| Replace the changes labelled "Hack" | Done by Timothy |
| Replace the branch table at the beginning of the HAL | Done by Timothy |
| **Write test cases for VFP errors** | **Partly:** RISC OS Open's VFPSupport tests and ours; over 20 million floating point and NEON results checked bit for bit |
| **Implement VFPSupport** | **Done here:** everything RISC OS Open's VFPSupport 0.18 does that the port allows |
| **Possibly add a binary release** | **Done here:** these images, and a signed package repository for Updates |

**And beyond his list:**
- **A complete system:**
  - it starts straight into the desktop on Raspberry Pis, UEFI machines,
    the Windows Dev Kit 2023, the Pinebooks and Apple Silicon Macs, on
    Debian 13;
  - Updates and going back;
  - protected RISC OS.
- **RISC OS 5.31:** RISC OS Open's current sources merged into the port,
  which was 5.29, with 18 builds since.
- **NativeSupport:** programs run as they were compiled, natively. It
  patches privileged instructions into user mode ones on the fly while
  keeping programs compatible, so the DDE still compiles valid binaries.
- **VFP and NEON** for RISC OS programs (VFPSupport, which his port
  didn't have yet).
- **Speed**, against RISC OS on Linux before each change. Native RISC OS
  is still faster at most things; [the measured figures](docs/what-we-added.md#speed-measured) give
  native RISC OS's times too.
  - Natively on a Pi 4, SWIs are about 3× faster: 2.4 µs → 745 ns. Native
    RISC OS takes 162 ns.
  - Natively, FPA instructions are 4.5× faster.
  - Under QEMU on a Mac, SWIs are about 4.9× faster than with Timothy's QEMU
    changes alone.
  - Under QEMU, NEON is 1.9 to 4.7× faster than QEMU's standard emulation.
- **Hardware:**
  - networking and Wi-Fi;
  - USB discs and SD cards, including RISC OS's own format;
  - phones and cameras (PDFS);
  - the Pi's hardware video decoding and overlay;
  - GPIO;
  - the scroll wheel.
- **Programs:** NetSurf, RDPServer and Folio, and PackMan set up with
  RISC OS Open's lists, riscosdev.com's and riscos-packages.

Every item, in full: [What RISC OS on Linux adds to his port](docs/what-we-added.md).

## What's where

| Part of the image | Source here | Licence |
|---|---|---|
| RISC OS 5.31 (the ROM, `/opt/riscos/RISCOS.IMG`) | branch [`riscos-5.31-source`](../../tree/riscos-5.31-source): RISC OS Open's sources of 29 October 2026 merged into the Linux port | Apache-2.0 (most), BSD-3-Clause (some); see each component's LICENSE |
| The Linux side: `init`, `rol-fb` (screen, keyboard, mouse), `rol-snd` (sound), `rol-netd` (network, Wi-Fi), `rol-cmd` (Linux commands, root password), `rol-usbd` (USB for RISC OS), `rol-modd` (loads Linux's driver modules) | `images/fe/` | MIT |
| `qemu-arm-riscos` (RISC OS on machines without 32-bit ARM) | `qemu/` (patch to QEMU 8.2.2, `build.sh`) | GPL-2.0-or-later, as QEMU |
| RISC OS modules: NativeSupport, VFPSupport, ARMEABISupport, LinuxAudio, LinuxShell (`*Linux`), USBDriver, KVMWheel, Iconv, LinuxCodec and the VideoCore stand-ins (VCHIQ, BCMSupport, PCI), SoundControl, WindowScroll | `modules/` | MIT, except RISC OS Open's code where marked (`LICENCES.md`) |
| Desktop parts: Configure's Updates, Linux network and Scroll wheel plug-ins, the hard disc icon, CaCertificates, PackMan's sources | `harddisc/extras/` (and `harddisc/fetch.sh`, which builds HardDisc4 from RISC OS Open's) | MIT; Mozilla's certificates MPL-2.0 |
| RiSH, the RISC Shell (the Linux terminal in Apps) | `apps/RiSH/` | MIT; the built program is linked with UnixLib (`licences/UnixLib-COPYING`) |
| ROBench | `robench/` | MIT |
| Linux 7.2 for UEFI machines and the Pinebooks | `kernel/generic-7.2/` (patches to mainline v7.2, config) | GPL-2.0 |
| Linux 7.2 for the Windows Dev Kit 2023 | `kernel/wdk2023-7.2/` (the same patches, config) | GPL-2.0 |
| Linux 6.6 for the Raspberry Pi | `kernel/pi-6.6/` (raspberrypi/linux unchanged at the commit in `BASE`, config) | GPL-2.0 |
| wpa_supplicant 2.11 with libnl 3.11 (static) | `wifi/` (`build.sh`, libnl's source) | BSD-3-Clause; libnl LGPL-2.1 |
| Debian 13 | Debian's own (https://www.debian.org) | as each package says |
| U-Boot for the Pinebooks | Ubuntu's `u-boot-sunxi`, `u-boot-rockchip` 2025.10-0ubuntu2.2 (source: Ubuntu) | GPL-2.0 |
| Firmware (Wi-Fi, Raspberry Pi) | linux-firmware, raspberrypi/firmware (`kernel/pi-6.6/BASE`) | as each LICENCE file says (`licences/`) |
| PDFS | [riscos-pdfs](https://github.com/adyoull/riscos-pdfs) | MIT |

The licence texts are in `licences/` and on each image's FAT partition.

## Building

- **The images:** `images/mkimage-generic.sh` (the generic image) and `images/mkimage-wdk2023.sh`
  (the Dev Kit's), from a staged Debian root. See `images/README.md`.
- **The kernels:**
  - **Generic and Dev Kit:** check out mainline v7.2, apply `kernel/generic-7.2/*.patch`, copy the config, then
    `make ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- Image`.
  - **Raspberry Pi:** raspberrypi/linux at the commit in `kernel/pi-6.6/BASE`, with `kernel/pi-6.6/config`.
  - **Firmware:** `CONFIG_EXTRA_FIRMWARE_DIR` points at `firmware/`: put the Wi-Fi firmware listed in the config there
    (`images/kernel-firmware.py` copies it out of a released kernel, byte for byte).
  - **Modules:** add `modules` to the make targets (for 7.2 also `LOCALVERSION=`, or the release gains
    `-dirty`), then `make ... INSTALL_MOD_PATH=<dir> INSTALL_MOD_STRIP=1 modules_install`; the kernel packages
    carry `<dir>/lib/modules/<release>` as `/usr/lib/modules/<release>`. The configs were made from the ones
    without modules by `images/kernel-modules.sh`, which holds the list of drivers built as modules. Their
    firmware comes from Debian's `firmware-*` packages, which the kernel packages depend on.
- **The Linux side:** `aarch64-linux-gnu-gcc -O2 -static images/fe/NAME.c -o NAME`, or `make fe`
  (`make fe ARCH=x86_64` for the x86-64 image: the host's gcc, with libcrypt).
- **x86-64 (work in progress, Peter Naulls):** `kernel/x86_64-7.2` (mainline v7.2,
  `mkconfig.sh` from `x86_64_defconfig` and `fragment`), `STATIC=1 qemu/build.sh`,
  `images/mkimage-x86_64.sh` (it needs riscos-rolpkg with amd64 packages, not yet
  published), `make run-x86_64`.
- **RISC OS modules, QEMU, tests:** `make RCD_DIR=...` (needs
  [riscos-crossdev](https://github.com/adyoull/riscos-crossdev)); see `TESTBED.md`.
- **RISC OS 5.31:** the `riscos-5.31-source` branch, built as the Linux port's
  own README says.

`TESTBED.md` describes the test bed this grew from: running RISC OS programs
on Linux headless, for CI.

Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
