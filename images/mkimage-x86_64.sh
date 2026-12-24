#!/bin/bash
# The x86-64 image: one disk for PCs, laptops and VMs, starting by BIOS or
# UEFI from USB, SATA, NVMe or virtio. Partition 1 (FAT32) holds GRUB's EFI
# programs; partition 2 is the root file system (ext4): Debian 13 (trixie)
# slim for amd64, the official build (debuerreotype), with Debian's kernel
# (all its drivers, as modules, with an initramfs and the firmware) and RISC
# OS on Linux's packages from riscos-rolpkg installed as on the Pi image
# (riscos-rom, riscos-support, riscos-harddisc), so that Configure, Updates
# works. The same image is what `make run-x86_64` and the tests boot, what is
# written to a USB stick, and what images/riscos-install copies to a disk.
#
#   make fe ARCH=x86_64 && STATIC=1 qemu/build.sh     (the programs)
#   images/mkimage-x86_64.sh                          (needs no root)
#
# The root file system is made in a user namespace (unshare with your subuid
# range, /etc/subuid), where the Debian packages' scripts run in a chroot and
# the files get their real owners, so it needs no root. Where unshare isn't
# allowed (an AppArmor restriction on user namespaces, for one), it falls back
# to sudo for that one step, until there is something better (ROOTLESS=0 to
# go straight to sudo).
#
# riscos-rolpkg has no amd64 packages yet: the ones for this image are built
# here from a clone of it with the x86-64 changes (ARCH=amd64 in tools/,
# riscos-kernel-x86-64). The published packages with nothing to do with the
# processor (riscos-harddisc, "all"; PackMan and NativeBoot from riscos-support)
# are fetched from its site, checked against its Packages index.
#
# Where things are (override from the environment):
#   TOP        this repository
#   WORK       a work directory (default out/x86_64/build here: the disk, not /tmp, which is RAM on many machines)
#   (apt's downloads are kept in WORK/aptcache between builds: clean.sh image removes them)
#   KEEP_WORK  1: keep the build's intermediates (the Debian root tree, the stage directories); without it they
#              are removed when the image is made, and only the image and the downloads (the Debian root file system,
#              the published packages: ~100 MB) stay
#   ROLPKG     riscos-rolpkg with the x86-64 changes (default ~/riscos/riscos-rolpkg)
#   ROM        RISCOS.IMG (default out/rom/RISCOS.IMG: the one rom/ROM names, make rom)
#   HARDDISC   HardDisc4 (default out/harddisc/HardDisc4: RISC OS Open's, set up by harddisc/fetch.sh, make harddisc)
#   MODOUT     the RISC OS modules built (default $TOP/out/modules; make modules basicvfp)
#   OVERLAY    a folder laid out as HardDisc4, copied over it at the end (default out/x86_64/harddisc; x86native: make overlay)
#   ROBENCH_NATIVE   robench/'s native build (make -C robench native RCD_DIR=...)
#   RISC3D     riscos-risc3d (rol-3d and the package files; default ~/riscos/riscos-risc3d)
#   RCD_DIR    riscos-crossdev (its SharedUnixLibrary goes in HardDisc4.TestBed)
#   OUTIMG     the image written (default $WORK/riscos-x86_64.img)
#   V_ROM, V_SUPPORT, V_PRINT   the packages' versions
set -euo pipefail
: "${TOP:=$(cd "$(dirname "$0")/.." && pwd)}" "${WORK:=$TOP/out/x86_64/build}"
: "${RCD_DIR:=$HOME/riscos/riscos-crossdev}" "${ROLPKG:=$HOME/riscos/riscos-rolpkg}" "${MODOUT:=$TOP/out/modules}"
: "${ROM:=$TOP/out/rom/RISCOS.IMG}" "${HARDDISC:=$TOP/out/harddisc/HardDisc4}"
: "${RISC3D:=$HOME/riscos/riscos-risc3d}" "${OUTIMG:=$WORK/riscos-x86_64.img}" "${ROBENCH_NATIVE:=$TOP/robench/out/robench-native}"
: "${X86RUN:=$TOP/x86native/out/x86run,ff8}" "${OVERLAY:=$TOP/out/x86_64/harddisc}"
: "${V_ROM:=5.31-49}" "${V_SUPPORT:=1.0.0106-1~x86.1}" "${V_PRINT:=1.0.0090-1~x86.1}"
: "${SITE_URL:=https://adyoull.github.io/riscos-rolpkg}"
: "${DEBIAN_ROOTFS_URL:=https://github.com/debuerreotype/docker-debian-artifacts/raw/dist-amd64/trixie/slim/oci/blobs/rootfs.tar.gz}"
FE=$TOP/out/fe/x86_64; ST=$WORK/stage
QEMU=$TOP/out/bin/qemu-arm-riscos-static
DISKID=5249534f
ROOT_UUID=${ROOT_UUID:-$(uuidgen)}
START_MB=1; BOOT_MB=128; ROOT_MB=${ROOT_MB:-3072}
export ROOT_UUID OVERLAY X86RUN RISC3D ROBENCH_NATIVE RCD_DIR ST TOP WORK ROLPKG MODOUT ROM HARDDISC OUTIMG V_ROM V_SUPPORT V_PRINT SITE_URL FE QEMU DISKID START_MB BOOT_MB ROOT_MB


# the disk: the MBR, the FAT partition from a directory, the root file system from an image of it (done inside the
# namespace, where GRUB's tools are, before the BIOS boot sector)
assemble_image () {
  local bootdir=$1 rt=$2 fat=$WORK/boot.img
  rm -f "$OUTIMG"
  truncate -s $(( START_MB + BOOT_MB + ROOT_MB ))M "$OUTIMG"
  ESP_TYPE=0xef python3 "$TOP/images/mbr.py" "$OUTIMG" $DISKID $BOOT_MB $ROOT_MB $START_MB
  rm -f "$fat"
  mkfs.vfat -F 32 -C -n RISCOS "$fat" $((BOOT_MB * 1024)) >/dev/null
  mcopy -s -i "$fat" "$bootdir"/* ::/
  dd if="$fat" of="$OUTIMG" bs=1M seek=$START_MB conv=notrunc status=none; rm -f "$fat"
  dd if="$rt" of="$OUTIMG" bs=1M seek=$((START_MB + BOOT_MB)) conv=notrunc,sparse status=none; rm -f "$rt"
}


# Debian's own kernel, all of it: its drivers are modules (rol-modd loads what the hardware asks for), an initramfs finds the
# root file system by UUID, and GRUB, for BIOS and UEFI, starts it. Run in the chroot, with the root tree at $R.
debian_kernel () {
  # /boot/vmlinuz and /boot/initrd.img follow the newest kernel (so the one grub.cfg never changes)
  printf 'do_symlinks = yes\nlink_in_boot = yes\n' > "$R/etc/kernel-img.conf"
  # the initramfs maker is ours (images/riscos-initramfs: Debian's needs udev, which these images do without), as a
  # package that provides what the kernel's package asks of one
  ip=$R/tmp/initramfs-pkg; rm -rf "$ip"
  mkdir -p "$ip/DEBIAN" "$ip/usr/sbin" "$ip/usr/share/riscos/initramfs" "$ip/etc/kernel/postinst.d" "$ip/etc/kernel/postrm.d" "$R/tmp/rol"
  ri=$TOP/images/riscos-initramfs
  install -m755 "$ri/riscos-mkinitramfs" "$ip/usr/sbin/riscos-mkinitramfs"
  install -m755 "$ri/init" "$ip/usr/share/riscos/initramfs/init"
  install -m755 "$ri/kernel-postinst" "$ip/etc/kernel/postinst.d/zz-riscos-initramfs"
  install -m755 "$ri/kernel-postrm" "$ip/etc/kernel/postrm.d/zz-riscos-initramfs"
  cat > "$ip/DEBIAN/control" <<CTL
Package: riscos-initramfs
Version: 1.0.0001-1
Architecture: all
Maintainer: RISC OS on Linux <contact@radrestoration.com>
Section: kernel
Priority: optional
Depends: busybox-static, cpio, kmod, riscos-support
Recommends: zstd
Provides: linux-initramfs-tool
Conflicts: initramfs-tools, initramfs-tools-core, dracut
Description: initramfs for the RISC OS on Linux images (no udev)
 Makes the initramfs of each kernel as it is installed: busybox, rol-modd (which loads the drivers the hardware asks
 for, as it does after the boot), the modules a machine needs to find its root file system, and an init that
 finds it by UUID. Debian's initramfs-tools needs udev, which these images don't have.
CTL
  dpkg-deb --root-owner-group -Zxz --build "$ip" "$R/tmp/rol/riscos-initramfs_1.0.0001-1_all.deb" >/dev/null
  rm -rf "$ip"
  in_root $APT install zstd /tmp/rol/riscos-initramfs_1.0.0001-1_all.deb
  in_root $APT install linux-image-amd64 e2fsprogs kmod
  # riscos-support pins out three firmware packages (nvidia, intel-graphics, intel-misc: no driver in the Pi kernels). The
  # Debian kernel has those drivers (i915, nouveau, ...), so the pin goes: emptied, not deleted (riscos-support's postinst
  # writes it only if it is missing), and the three are marked manually installed below (rol-info purges the automatic ones
  # while the file exists)
  : > "$R/etc/apt/preferences.d/riscos-firmware"
  # firmware, the broad set (a name that isn't in this release is said and skipped, not fatal)
  for fw in firmware-linux firmware-iwlwifi firmware-realtek firmware-atheros firmware-ath9k-htc firmware-carl9170 \
            firmware-mediatek firmware-brcm80211 firmware-misc-nonfree firmware-amd-graphics firmware-intel-graphics \
            firmware-intel-misc firmware-intel-sound firmware-sof-signed firmware-nvidia-graphics firmware-bnx2 \
            firmware-bnx2x firmware-libertas firmware-qcom-soc firmware-ti-connectivity; do
    in_root $APT install "$fw" || echo "mkimage: no package $fw here: skipped" >&2
  done
  in_root apt-mark manual firmware-nvidia-graphics firmware-intel-graphics firmware-intel-misc
  [ -e "$R/usr/lib/firmware/i915" ] || [ -e "$R/lib/firmware/i915" ] || { echo "mkimage: no i915 firmware: the pin is still in the way?" >&2; exit 1; }
  # GRUB's files (its boot images for this image are made here, and put on the disk when it is made), and what the
  # installer (riscos-install, which makes them again for a disk) uses; sshd is there, and off unless asked for
  in_root $APT install grub-pc-bin grub-efi-amd64-bin grub-common grub2-common fdisk rsync util-linux
  # Secure Boot: Debian's signed chain (shim: signed by Microsoft; GRUB and the kernel: by Debian, whose key the shim carries)
  in_root $APT install shim-signed grub-efi-amd64-signed
  # for finding out what a machine's hardware is doing (this image has no udev, and little else)
  in_root $APT install iw rfkill pciutils usbutils less
  # Wi-Fi: rol-netd runs /opt/riscos/wpa_supplicant (the Pi images carry their own build of it; riscos-support's x86
  # package has none), so Debian's
  in_root $APT install wpasupplicant wireless-regdb      # (the kernel looks for /lib/firmware/regulatory.db: the country's channels and power)
  in_root sh -c 'mkdir -p /opt/riscos && ln -sf "$(command -v wpa_supplicant)" /opt/riscos/wpa_supplicant'
  [ -x "$R/usr/sbin/wpa_supplicant" ] || [ -x "$R/sbin/wpa_supplicant" ] || { echo "mkimage: no wpa_supplicant" >&2; exit 1; }
  [ "${DEV_TOOLS:-1}" = 1 ] || in_root $APT install openssh-server
  rm -f "$R"/etc/ssh/ssh_host_*_key "$R"/etc/ssh/ssh_host_*_key.pub
  install -m755 "$TOP/images/riscos-install" "$R/usr/sbin/riscos-install"
  # the Linux shell's reboot, poweroff and halt: Debian's are systemd's (not here), and init (not systemd) owns the machine, so
  # these call the kernel straight, after a sync. (The clean way is RISC OS's Shutdown box or *Reset: init then saves the
  # clock and the logs too.)
  for c in reboot poweroff halt; do
    printf '#!/bin/sh\n# RISC OS on Linux: no systemd here. Restarts or switches off at once, after sync. (RISC OS'"'"'s Shutdown box or *Reset also saves the clock and logs.)\nsync\nexec /usr/bin/busybox %s -f\n' "$c" > "$R/usr/sbin/$c"
    chmod 755 "$R/usr/sbin/$c"
  done
  rel=$(cd "$R/lib/modules" && ls | sort -V | tail -1)
  [ -e "$R/boot/vmlinuz-$rel" ] && [ -e "$R/boot/initrd.img-$rel" ] || { echo "mkimage: the kernel or its initramfs is missing" >&2; exit 1; }
  [ -L "$R/boot/vmlinuz" ] && [ -L "$R/boot/initrd.img" ] || { echo "mkimage: no /boot/vmlinuz and /boot/initrd.img links" >&2; exit 1; }
  mkdir -p "$R/boot/grub"
  cp -a "$R/usr/lib/grub/i386-pc" "$R/boot/grub/"       # the modules the BIOS core image loads
  CMDLINE="rootfstype=ext4 rw rootwait console=tty0 console=ttyS0,115200 loglevel=3 vt.global_cursor_default=0 fbcon=nodefer"
  cat > "$R/boot/grub/grub.cfg" <<GRUBCFG
# RISC OS on Linux: written by mkimage-x86_64.sh, and again by riscos-install for the disk it installs to
set default=0
set timeout=3
menuentry 'RISC OS on Linux' {
  search --no-floppy --fs-uuid --set=root $ROOT_UUID
  linux /boot/vmlinuz root=UUID=$ROOT_UUID $CMDLINE
  initrd /boot/initrd.img
}
menuentry 'RISC OS on Linux (all the kernel messages)' {
  search --no-floppy --fs-uuid --set=root $ROOT_UUID
  linux /boot/vmlinuz root=UUID=$ROOT_UUID rootfstype=ext4 rw rootwait console=tty0 console=ttyS0,115200 loglevel=7
  initrd /boot/initrd.img
}
GRUBCFG
  mkdir -p "$WORK/grubout"
  # UEFI, Secure Boot: Debian's signed shim (EFI/BOOT/BOOTX64.EFI, the name every UEFI machine tries) starts the signed GRUB next to it
  # (grubx64.efi), which reads EFI/debian/grub.cfg (its built-in prefix), which finds the root file system and goes on to its
  # grub.cfg. The kernel is Debian's, signed. Nothing here is ours to sign: no keys, no MOK.
  for f in /usr/lib/shim/shimx64.efi.signed /usr/lib/shim/mmx64.efi.signed /usr/lib/grub/x86_64-efi-signed/grubx64.efi.signed; do
    [ -f "$R$f" ] || { echo "mkimage: no $f (shim-signed, grub-efi-amd64-signed)" >&2; exit 1; }
  done
  cp "$R/usr/lib/shim/shimx64.efi.signed" "$WORK/grubout/BOOTX64.EFI"
  cp "$R/usr/lib/shim/mmx64.efi.signed" "$WORK/grubout/mmx64.efi"
  cp "$R/usr/lib/grub/x86_64-efi-signed/grubx64.efi.signed" "$WORK/grubout/grubx64.efi"
  cat > "$WORK/grubout/efi-grub.cfg" <<EFICFG
search --no-floppy --fs-uuid --set=root $ROOT_UUID
set prefix=(\$root)/boot/grub
configfile \$prefix/grub.cfg
EFICFG
  # BIOS: the core image (it finds /boot/grub on the second partition of the disk it was started from)
  in_root grub-mkimage -O i386-pc -d /usr/lib/grub/i386-pc -p '(,msdos2)/boot/grub' -o /tmp/core.img \
      biosdisk part_msdos ext2 search search_fs_uuid
  cp "$R/tmp/core.img" "$WORK/grubout/core.img"
  cp "$R/usr/lib/grub/i386-pc/boot.img" "$WORK/grubout/boot.img"
  rm -f "$R/tmp/core.img"
  echo "mkimage: Debian kernel $rel, $(du -sh "$R/boot" | cut -f1) in /boot, $(du -sh "$R/usr/lib/modules" | cut -f1) of modules, $(du -sh "$R/usr/lib/firmware" 2>/dev/null | cut -f1) of firmware" >&2
}

# GRUB's BIOS boot sector and core image, written into the disk image: the MBR's first 440 bytes and the gap between the
# MBR and the first partition (grub-bios-embed.py: grub-bios-setup can't run unprivileged)
bios_boot_sector () {
  python3 "$TOP/images/grub-bios-embed.py" "$OUTIMG" "$WORK/grubout/boot.img" "$WORK/grubout/core.img"
}

# --- inside the user namespace: the root file system ------------------------
if [ "${1:-}" = --root ]; then
  R=$WORK/root
  # (run by sudo: what is made in WORK is root's; give it back however this ends, or the rest of the build and the next
  # one can't remove it. Not the root tree: it has /dev and /proc mounted in it while this runs)
  if [ -n "${SUDO_UID:-}" ]; then
    hand_back () {
      local f
      for f in "$WORK/boot" "$WORK/grubout" "$WORK/aptcache" "$WORK/root.ext4" "$OUTIMG"; do
        if [ -e "$f" ]; then chown -R "$SUDO_UID:${SUDO_GID:-$SUDO_UID}" "$f"; fi
      done
    }
    trap hand_back EXIT
  fi
  rm -rf "$R"; mkdir -p "$R"
  tar -xzf "$WORK/debian/rootfs.tar.gz" -C "$R"
  rm -f "$R/etc/dpkg/dpkg.cfg.d/docker-apt-speedup"
  # RISC OS on Linux's own: the user riscos (uid 1000; RISC OS's files are its),
  # and the name
  echo "riscos:x:1000:1000:RISC OS:/riscos:/usr/sbin/nologin" >> "$R/etc/passwd"
  echo "riscos:x:1000:" >> "$R/etc/group"
  sed -i 's/^video:x:44:$/video:x:44:riscos/' "$R/etc/group"
  echo riscos > "$R/etc/hostname"
  # for the chroot: the host's name server and devices
  cp -L /etc/resolv.conf "$R/etc/resolv.conf.host"
  mv "$R/etc/resolv.conf" "$R/etc/resolv.conf.image"; cp "$R/etc/resolv.conf.host" "$R/etc/resolv.conf"
  mount --rbind /dev "$R/dev"; mount --rbind /proc "$R/proc"
  # the downloaded packages are kept between builds (the Debian kernel's firmware alone is 700 MB), outside the tree
  mkdir -p "$WORK/aptcache/partial" "$R/var/cache/apt/archives"
  mount --bind "$WORK/aptcache" "$R/var/cache/apt/archives"
  # (Debian's docker image deletes each package once it is installed: this keeps them, for the next build; put back below)
  mv "$R/etc/apt/apt.conf.d/docker-clean" "$R/etc/apt/apt.conf.d/docker-clean.off" 2>/dev/null || true
  printf 'APT::Keep-Downloaded-Packages "true";\nBinary::apt::APT::Keep-Downloaded-Packages "true";\n' > "$R/etc/apt/apt.conf.d/99riscos-keep"
  in_root () { chroot "$R" env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root TERM=dumb \
      DEBIAN_FRONTEND=noninteractive LC_ALL=C "$@"; }
  APT="apt-get -o APT::Sandbox::User=root -y --no-install-recommends"
  in_root $APT update
  in_root $APT install dosfstools ca-certificates
  # Development access (DEV_TOOLS=0 leaves it out): sshd with root login by password (ROOT_PW,
  # default "riscos": not for an image that leaves the bench), and the tools for watching the Linux
  # side from it. init starts sshd once the network is up (fe/init.c).
  if [ "${DEV_TOOLS:-1}" = 1 ]; then
    in_root $APT install openssh-server procps psmisc strace gdb iproute2 less
    mkdir -p "$R/etc/ssh/sshd_config.d"
    printf 'PermitRootLogin yes\nPasswordAuthentication yes\n' > "$R/etc/ssh/sshd_config.d/00-riscos-dev.conf"
    echo "root:${ROOT_PW:-riscos}" | in_root chpasswd
    rm -f "$R"/etc/ssh/ssh_host_*_key "$R"/etc/ssh/ssh_host_*_key.pub	# made on first boot, per machine
    : > "$R/etc/ssh/riscos-sshd"	# init starts sshd if this is there
    echo "*** DEV_TOOLS: this image has sshd with root login by password (${ROOT_PW:-riscos}): a bench image, not for a machine on a network you don't trust. DEV_TOOLS=0 leaves it out." >&2
  fi
  # RISC OS on Linux's packages, with their scripts (RISC OS's files in
  # /riscos belong to uid 1000)
  mkdir -p "$R/riscos"; cp -a "$HARDDISC" "$R/riscos/HardDisc4"
  # PackMan's own state, as PackMan sets it up on first use (its Resources
  # folder holds the starting !Packages, with PackMan's own record), with
  # the Paths and package Sources of the Pi image (images/packman/Paths,fff, from it):
  # riscos-harddisc's postinst installs the PackMan packages it brings
  # (NetSurf, Folio, RDPServer, MesaLibs, RISC3D, CaCertificates) only when
  # this is there
  hd=$R/riscos/HardDisc4; pm=$ST/usr/share/riscos/packman-app/'!PackMan'
  mkdir -p "$hd/!Boot/Resources/!Packages" "$hd/!Boot/Choices/PackMan"
  # (a HardDisc4 with disc layers, DISC=full, already has records of its own packages: their Status lines are kept
  # after PackMan's own, the last line with no newline, as PackMan writes it)
  pst="$hd/!Boot/Resources/!Packages/Status,fff"; old_st=
  [ -f "$pst" ] && old_st=$(cat "$pst")
  cp -a "$pm/Resources/!Packages/." "$hd/!Boot/Resources/!Packages/"
  if [ -n "$old_st" ]; then
    printf '%s\n' "$old_st" | while IFS=$'\t' read -r n rest; do
      [ -n "$n" ] && ! cut -f1 "$pst" | grep -qxF "$n" || continue
      if [ -s "$pst" ] && [ -n "$(tail -c1 "$pst")" ]; then printf '\n' >> "$pst"; fi
      printf '%s\t%s' "$n" "$rest" >> "$pst"
    done
  fi
  cp "$TOP/images/packman/Paths,fff" "$hd/!Boot/Resources/!Packages/Paths,fff"
  cp "$TOP/harddisc/extras/Choices/PackMan/Sources,fff" "$hd/!Boot/Choices/PackMan/Sources,fff"
  mkdir -p "$hd/!Boot/Resources/!Packages"/{Lists,Cache}
  # the test bed's modules and the file that loads them at start-up
  # (riscos-harddisc's postinst moves it out of PreDesk and brings it up to
  # date): what the Pi image has in HardDisc4.TestBed (same files, by checksum)
  tb=$hd/TestBed/Modules; mkdir -p "$tb"
  for m in VFPSupport SoundControl WindowScroll BASICVFP SharedSound; do cp "$MODOUT/$m,ffa" "$tb/"; done
  # the loader for x86-64 programs: in !Boot.Library; TestBed,feb sets the &FE6 run type to it at start-up
  mkdir -p "$hd/!Boot/Library"; cp "$X86RUN" "$hd/!Boot/Library/x86run,ff8"      # (!Boot.Library: on Library$Path, so it is also a command)
  cp "$RCD_DIR/toolchain/env/bin/arm-riscos-gnueabihf-sul" "$tb/SharedULib,ffa"
  cp "$TOP/licences/Apache-2.0" "$tb/SoundControl-Licence,fff"
  cp "$TOP/licences/RISCOS-Open-BSD-3-Clause" "$tb/WindowScroll-Licence,fff"
  cp "$TOP/modules/LinuxAudio/rool-sharedsound/LICENSE" "$tb/SharedSound-Licence,fff"
  mkdir -p "$hd/Apps"; cp -a "$TOP/robench/app/!ROBench" "$hd/Apps/"; mkdir -p "$hd/Apps/!ROBench/Results"
  cp "$TOP/harddisc/extras/Choices/Boot/PreDesk/TestBed,feb" "$hd/!Boot/Choices/Boot/PreDesk/TestBed,feb"
  # the overlay: whatever is in it (out/x86_64/harddisc: x86native's `make overlay`, and anything else) goes over HardDisc4
  if [ -d "$OVERLAY" ]; then cp -a "$OVERLAY/." "$hd/"; echo "mkimage: HardDisc4 overlay from $OVERLAY: $(du -sh "$OVERLAY" | cut -f1)" >&2; fi
  # the network's settings as rol-netd would first write them, but with no Wi-Fi country (it writes GB, which is wrong for
  # most of the places this runs): the kernel then takes the country from the access points (802.11d) and keeps to the
  # world-safe channels until it hears one. Set it in !LinuxNet (Wi-Fi: Country) or wifi_country= in /riscos/net/config.
  mkdir -p "$R/riscos/net"
  printf 'interface=auto\nmode=dhcp\nhostname=riscos\nwifi_country=\n' > "$R/riscos/net/config"
  chown -R 1000:1000 "$R/riscos"
  mkdir -p "$R/opt/riscos" "$R/tmp/rol"
  cp "$WORK/site/pool/"*_amd64.deb "$WORK/site/pool/"*_all.deb "$R/tmp/rol/" 2>/dev/null || true
  cp "$WORK/debs/riscos-harddisc_"*_all.deb "$R/tmp/rol/"
  in_root sh -c 'dpkg -i /tmp/rol/riscos-rom_*.deb /tmp/rol/riscos-support_*.deb /tmp/rol/riscos-harddisc_*.deb'
  # printing (CUPS and the rest from Debian, which riscos-print depends on)
  in_root $APT update
  in_root sh -c "$APT install /tmp/rol/riscos-print_*.deb"
  # the firewall's and the VPN's programs (on the Pi, Updates installs them after riscos-support)
  in_root $APT install nftables openvpn
  # RISC3D's Linux side, and Mesa from trixie-backports (its package adds
  # the source and pins Mesa to it), for the drivers it draws with
  in_root sh -c "$APT install /tmp/rol/riscos-risc3d_amd64.deb"
  in_root $APT update
  in_root $APT install libegl1 libgles2 libgl1 libopengl0 libgbm1 libgl1-mesa-dri
  # the kernel, its firmware and the boot loader (the package sources have the non-free-firmware section now:
  # riscos-support added it)
  in_root $APT update
  debian_kernel
  rm -rf "$R/var/lib/apt/lists/"* "$R/tmp/rol" "$R/var/lib/riscos/apt-again"
  rm -f "$R/etc/resolv.conf"; mv "$R/etc/resolv.conf.image" "$R/etc/resolv.conf"; rm -f "$R/etc/resolv.conf.host"
  rm -f "$R/etc/apt/apt.conf.d/99riscos-keep"; mv "$R/etc/apt/apt.conf.d/docker-clean.off" "$R/etc/apt/apt.conf.d/docker-clean" 2>/dev/null || true
  umount -l "$R/var/cache/apt/archives"; umount -l "$R/dev"; umount -l "$R/proc"
  RT=$WORK/root.ext4; rm -f "$RT"
  mkfs.ext4 -q -F -L riscos -U "$ROOT_UUID" -d "$R" "$RT" ${ROOT_MB}M
  # the whole disk here, because GRUB's boot sector is written by the Debian tree's own tools
  mkdir -p "$WORK/boot/EFI/debian"
  cp "$WORK/grubout/BOOTX64.EFI" "$WORK/grubout/mmx64.efi" "$WORK/grubout/grubx64.efi" "$WORK/boot/EFI/BOOT/"
  cp "$WORK/grubout/efi-grub.cfg" "$WORK/boot/EFI/debian/grub.cfg"
  ESP_TYPE=0xef assemble_image "$WORK/boot" "$RT"
  bios_boot_sector
  [ -n "${KEEP_WORK:-}" ] || rm -rf "$R"	# (its files are the namespace's: only here can they be removed)
  [ -z "${SUDO_UID:-}" ] || rm -rf "$R"     # (run by sudo: the next build may not be, and couldn't remove it)
  exit 0
fi

# --- outside -----------------------------------------------------------------
for f in "$FE/init" "$QEMU" "$ROM" "$X86RUN" "$ROLPKG/tools/build.sh"; do [ -e "$f" ] || { echo "missing $f" >&2; exit 1; }; done
[ -d "$HARDDISC" ] || { echo "missing $HARDDISC" >&2; exit 1; }
for f in "$ROBENCH_NATIVE" "$MODOUT/BASICVFP,ffa" "$MODOUT/SharedSound,ffa" "$MODOUT/SoundControl,ffa" "$RCD_DIR/toolchain/env/bin/arm-riscos-gnueabihf-sul"; do
  [ -e "$f" ] || { echo "missing $f (make modules basicvfp; riscos-crossdev in RCD_DIR)" >&2; exit 1; }
done
mkdir -p "$WORK/debian" "$WORK/debs"

# Debian's rootfs (checked against the layer digest of its OCI manifest)
if [ ! -f "$WORK/debian/rootfs.tar.gz" ]; then
  base=${DEBIAN_ROOTFS_URL%/blobs/rootfs.tar.gz}
  curl -fsSL -o "$WORK/debian/rootfs.tar.gz" "$DEBIAN_ROOTFS_URL"
  curl -fsSL -o "$WORK/debian/image-manifest.json" "$base/blobs/image-manifest.json"
  want=$(grep -o 'sha256:[0-9a-f]*' "$WORK/debian/image-manifest.json" | sed -n 2p | cut -d: -f2)
  got=$(sha256sum "$WORK/debian/rootfs.tar.gz" | cut -d' ' -f1)
  [ "$want" = "$got" ] || { rm -f "$WORK/debian/rootfs.tar.gz"; echo "Debian rootfs: sha256 $got is not $want" >&2; exit 1; }
fi

# riscos-rolpkg's published packages that don't depend on the processor,
# from its site, checked against its Packages index
for spec in all:riscos-harddisc arm64:riscos-support; do
  arch=${spec%%:*}; pk=${spec#*:}
  [ -n "$(ls "$WORK/debs/${pk}_"*.deb 2>/dev/null)" ] && continue
  idx=$(curl -fsSL "$SITE_URL/dists/rol/main/binary-$arch/Packages" | awk -v p="$pk" '
    /^Package: /{ok=($2==p)} ok&&/^Version: /{v=$2} ok&&/^Filename: /{f=$2} ok&&/^SHA256: /{print v, f, $2}' | sort -V | tail -1)
  set -- $idx; f=$2; want=$3
  curl -fsSL -o "$WORK/debs/$(basename "$f")" "$SITE_URL/$f"
  [ "$(sha256sum "$WORK/debs/$(basename "$f")" | cut -d' ' -f1)" = "$want" ] || { echo "$f: wrong sha256" >&2; rm -f "$WORK/debs/$(basename "$f")"; exit 1; }
done

# the packages for amd64
ST=$WORK/stage; rm -rf "$ST"; mkdir -p "$ST/opt/riscos" "$ST/usr/sbin" "$ST/usr/share/riscos"
install -m755 "$FE/init" "$ST/usr/sbin/init"
for p in rol-cmd rol-discd rol-fb rol-modd rol-netd rol-print rol-snd rol-usbd; do
  install -m755 "$FE/$p" "$ST/opt/riscos/$p"
done
install -m755 "$QEMU" "$ST/opt/riscos/qemu-arm-riscos"
install -m755 "$ROM" "$ST/opt/riscos/RISCOS.IMG"   # executable: qemu-user refuses it otherwise
install -m755 "$MODOUT/NativeSupport,ffa" "$ST/opt/riscos/NativeSupport,ffa"
# ROBench run natively (HardDisc4.NativeBench; init runs it): robench/'s host build
install -m755 "$ROBENCH_NATIVE" "$ST/opt/riscos/robench-native"
# what's data, from the published riscos-support: NativeBoot and PackMan
sup=$(ls "$WORK"/debs/riscos-support_*_arm64.deb | sort -V | tail -1)
tmp=$(mktemp -d); dpkg-deb -x "$sup" "$tmp"
cp -a "$tmp/opt/riscos/NativeBoot,feb" "$ST/opt/riscos/"
cp -a "$tmp/usr/share/riscos/packman-app" "$ST/usr/share/riscos/"
rm -rf "$tmp"
B=$WORK/boot; rm -rf "$B"; mkdir -p "$B/EFI/BOOT"
rm -rf "$WORK/site"; mkdir -p "$WORK/site/pool"
pkgs=(riscos-rom="$V_ROM" riscos-support="$V_SUPPORT" riscos-print="$V_PRINT")
ARCH=amd64 ROOT="$ST" BOOT="$B" "$ROLPKG/tools/build.sh" "$WORK/site" "${pkgs[@]}" >/dev/null
printf 'RISC OS for Linux, x86-64: Debian kernel, started by GRUB (UEFI: EFI/BOOT/BOOTX64.EFI; BIOS: the boot sector).\r\nThe root file system is the second partition, found by its UUID. riscos-install (in the image) copies this system to a disk.\r\n' > "$B/README.txt"
# the licences, and where the source is (as the generic image has them)
mkdir -p "$B/LICENCES"; cp "$TOP"/licences/* "$B/LICENCES/"; cp "$TOP/licences/SOURCE.txt" "$B/SOURCE.txt"

# riscos-risc3d: rol-3d for the host (built as its build.sh builds out/rol-3d-host),
# in a package made from the repository's packaging/ as the published one is
R3=$WORK/risc3d; rm -rf "$R3"; mkdir -p "$R3/gen" "$R3/pkg/DEBIAN" "$R3/pkg/opt/riscos" "$R3/pkg/etc/apt/sources.list.d" \
  "$R3/pkg/etc/apt/preferences.d" "$R3/pkg/usr/share/doc/riscos-risc3d"
python3 "$RISC3D/proto/gen.py" "$R3/gen" >/dev/null
gcc -O2 -Wall -Wextra -I"$RISC3D/include" -I"$RISC3D/lib" -I"$R3/gen" -I"$RISC3D/proto" \
  -o "$R3/pkg/opt/riscos/rol-3d" "$RISC3D/linux/rol-3d.c" -ldl -lpthread
pk=$RISC3D/packaging/riscos-risc3d
cp "$pk/apt/debian-backports.sources" "$R3/pkg/etc/apt/sources.list.d/"
cp "$pk/apt/riscos-risc3d-mesa" "$R3/pkg/etc/apt/preferences.d/"
cp "$pk/README" "$pk/copyright" "$R3/pkg/usr/share/doc/riscos-risc3d/"; gzip -9n < "$pk/changelog" > "$R3/pkg/usr/share/doc/riscos-risc3d/changelog.gz"
printf '/etc/apt/sources.list.d/debian-backports.sources\n/etc/apt/preferences.d/riscos-risc3d-mesa\n' > "$R3/pkg/DEBIAN/conffiles"
for f in postinst prerm postrm; do install -m755 "$pk/$f" "$R3/pkg/DEBIAN/$f"; done
sed -e 's/^Architecture: .*/Architecture: amd64/' -e '/^Version:/s/$/~x86.1/' "$pk/control" > "$R3/pkg/DEBIAN/control"
chmod 644 "$R3/pkg/DEBIAN/conffiles"
dpkg-deb --root-owner-group -Zxz --build "$R3/pkg" "$WORK/site/pool/riscos-risc3d_amd64.deb" >/dev/null

# the root file system: in a user namespace (your subuids; see above) if this machine lets you make
# one, else, for now, as real root with sudo (in a private mount namespace, so its mounts of /dev and
# /proc go away with it). The second needs your password; ROOTLESS=0 goes straight to it.
UNSHARE="unshare --map-users=auto --map-groups=auto --map-root-user --mount"
if [ "${ROOTLESS:-1}" = 1 ] && $UNSHARE true 2> "$WORK/unshare.err"; then
  $UNSHARE "$0" --root
else
  [ "${ROOTLESS:-1}" = 1 ] && echo "mkimage: no user namespace here ($(head -1 "$WORK/unshare.err")): using sudo"
  passenv=("HOME=$HOME" "PATH=$PATH" "ROOT_MB=$ROOT_MB")
  for v in $(sed -n '1,/^if \[ "\${1:-}" = --root \]/p' "$0" | grep -o '"\${[A-Z_0-9]*:=' | tr -d '"${:='); do
    passenv+=("$v=${!v}")
  done
  for v in ROOT_UUID DEV_TOOLS ROOT_PW KEEP_WORK; do   # (set by the caller or above, not by a := default)
    [ -n "${!v:-}" ] && passenv+=("$v=${!v}")
  done
  sudo env "${passenv[@]}" unshare --mount "$0" --root
fi

e2fsck -fn "$OUTIMG?offset=$(( (START_MB + BOOT_MB) * 1048576 ))" 2>&1 | tail -1
ls -lh "$OUTIMG"; du -h "$OUTIMG"
# what was only made on the way
if [ -z "${KEEP_WORK:-}" ]; then
  rm -rf "$WORK/stage" "$WORK/boot" "$WORK/risc3d" "$WORK/unshare.err" "$WORK/debian/amd64"
  echo "kept in $WORK: the image and the downloads ($(du -sh --exclude=riscos-x86_64.img "$WORK" | cut -f1)); KEEP_WORK=1 keeps the rest"
fi
