#!/bin/bash
# The x86-64 image: one MBR disk for UEFI PCs and VMs (qemu-system-x86_64
# with OVMF). Partition 1 (FAT32) holds EFI/BOOT/BOOTX64.EFI, the kernel
# (its EFI stub, command line built in); partition 2 is the root file
# system (ext4): Debian 13 (trixie) slim for amd64, the official build
# (debuerreotype), with RISC OS on Linux's packages from riscos-rolpkg
# installed as on the Pi image (riscos-rom, riscos-support,
# riscos-kernel-x86-64, riscos-harddisc), so that Configure, Updates works.
# Same layout as mkimage-generic.sh (disk id 5249534f,
# root=PARTUUID=5249534f-02).
#
#   make fe ARCH=x86_64 && STATIC=1 qemu/build.sh     (the programs)
#   kernel: kernel/x86_64-7.2/mkconfig.sh $LINUX, then in $LINUX:
#           make O=build-x86_64 bzImage modules
#   images/mkimage-x86_64.sh                          (needs no root)
#
# No root: the root file system is made in a user namespace (unshare with
# your subuid range, /etc/subuid), where the Debian packages' scripts run
# in a chroot and the files get their real owners.
#
# riscos-rolpkg has no amd64 packages yet: the ones for this image are built
# here from a clone of it with the x86-64 changes (ARCH=amd64 in tools/,
# riscos-kernel-x86-64). The published packages with nothing to do with the
# processor (riscos-harddisc, "all"; PackMan and NativeBoot from riscos-support)
# are fetched from its site, checked against its Packages index.
#
# Where things are (override from the environment):
#   TOP        this repository
#   WORK       a work directory (default /tmp/riscos-x86_64-build)
#   ROLPKG     riscos-rolpkg with the x86-64 changes (default ~/riscos/riscos-rolpkg)
#   LINUX      mainline Linux 7.2 and LKBUILD its build directory
#   ROM        RISCOS.IMG (default ~/riscos/rom531/opt/riscos/RISCOS.IMG)
#   HARDDISC   HardDisc4 (default ~/riscos/HardDisc4)
#   MODOUT     the RISC OS modules built (default $TOP/out/modules; make modules basicvfp)
#   ROBENCH_NATIVE   robench/'s native build (make -C robench native RCD_DIR=...)
#   RCD_DIR    riscos-crossdev (its SharedUnixLibrary goes in HardDisc4.TestBed)
#   OUTIMG     the image written (default $WORK/riscos-x86_64.img)
#   V_ROM, V_SUPPORT, V_KERNEL, V_PRINT   the packages' versions
set -euo pipefail
: "${TOP:=$(cd "$(dirname "$0")/.." && pwd)}" "${WORK:=/tmp/riscos-x86_64-build}"
: "${RCD_DIR:=$HOME/riscos/riscos-crossdev}" "${ROLPKG:=$HOME/riscos/riscos-rolpkg}" "${MODOUT:=$TOP/out/modules}"
: "${LINUX:=$HOME/riscos/linux-7.2}" "${LKBUILD:=$LINUX/build-x86_64}"
: "${ROM:=$HOME/riscos/rom531/opt/riscos/RISCOS.IMG}" "${HARDDISC:=$HOME/riscos/HardDisc4}"
: "${OUTIMG:=$WORK/riscos-x86_64.img}" "${ROBENCH_NATIVE:=$TOP/robench/out/robench-native}"
: "${V_ROM:=5.31-47}" "${V_SUPPORT:=1.0.0103-1~x86.1}" "${V_KERNEL:=7.2.0-1~x86.1}" "${V_PRINT:=1.0.0090-1~x86.1}"
: "${SITE_URL:=https://adyoull.github.io/riscos-rolpkg}"
: "${DEBIAN_ROOTFS_URL:=https://github.com/debuerreotype/docker-debian-artifacts/raw/dist-amd64/trixie/slim/oci/blobs/rootfs.tar.gz}"
FE=$TOP/out/fe/x86_64; ST=$WORK/stage
QEMU=$TOP/out/bin/qemu-arm-riscos-static
BZ=$LKBUILD/arch/x86/boot/bzImage
DISKID=5249534f
START_MB=1; BOOT_MB=128; ROOT_MB=${ROOT_MB:-3072}
export ROBENCH_NATIVE RCD_DIR ST TOP WORK ROLPKG MODOUT LINUX LKBUILD ROM HARDDISC OUTIMG V_ROM V_SUPPORT V_KERNEL V_PRINT SITE_URL FE QEMU BZ DISKID START_MB BOOT_MB ROOT_MB

# --- inside the user namespace: the root file system ------------------------
if [ "${1:-}" = --root ]; then
  R=$WORK/root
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
  in_root () { chroot "$R" env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root TERM=dumb \
      DEBIAN_FRONTEND=noninteractive LC_ALL=C "$@"; }
  APT="apt-get -o APT::Sandbox::User=root -y --no-install-recommends"
  in_root $APT update
  in_root $APT install dosfstools ca-certificates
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
  cp -a "$pm/Resources/!Packages/." "$hd/!Boot/Resources/!Packages/"
  cp "$TOP/images/packman/Paths,fff" "$hd/!Boot/Resources/!Packages/Paths,fff"
  cp "$TOP/harddisc/extras/Choices/PackMan/Sources,fff" "$hd/!Boot/Choices/PackMan/Sources,fff"
  mkdir -p "$hd/!Boot/Resources/!Packages"/{Lists,Cache}
  # the test bed's modules and the file that loads them at start-up
  # (riscos-harddisc's postinst moves it out of PreDesk and brings it up to
  # date): what the Pi image has in HardDisc4.TestBed (same files, by checksum)
  tb=$hd/TestBed/Modules; mkdir -p "$tb"
  for m in VFPSupport SoundControl WindowScroll BASICVFP SharedSound; do cp "$MODOUT/$m,ffa" "$tb/"; done
  cp "$RCD_DIR/toolchain/env/bin/arm-riscos-gnueabihf-sul" "$tb/SharedULib,ffa"
  cp "$TOP/licences/Apache-2.0" "$tb/SoundControl-Licence,fff"
  cp "$TOP/licences/RISCOS-Open-BSD-3-Clause" "$tb/WindowScroll-Licence,fff"
  cp "$TOP/modules/LinuxAudio/rool-sharedsound/LICENSE" "$tb/SharedSound-Licence,fff"
  mkdir -p "$hd/Apps"; cp -a "$TOP/robench/app/!ROBench" "$hd/Apps/"; mkdir -p "$hd/Apps/!ROBench/Results"
  cp "$TOP/harddisc/extras/Choices/Boot/PreDesk/TestBed,feb" "$hd/!Boot/Choices/Boot/PreDesk/TestBed,feb"
  chown -R 1000:1000 "$R/riscos"
  mkdir -p "$R/opt/riscos" "$R/tmp/rol"
  cp "$WORK/site/pool/"*_amd64.deb "$WORK/site/pool/"*_all.deb "$R/tmp/rol/" 2>/dev/null || true
  cp "$WORK/debs/riscos-harddisc_"*_all.deb "$R/tmp/rol/"
  in_root sh -c 'dpkg -i /tmp/rol/riscos-rom_*.deb /tmp/rol/riscos-support_*.deb /tmp/rol/riscos-harddisc_*.deb'
  # printing (CUPS and the rest from Debian, which riscos-print depends on)
  in_root $APT update
  in_root sh -c "$APT install /tmp/rol/riscos-print_*.deb"
  # the kernel's package: put in place without its scripts, as the Pi image
  # does (the boot files go to the FAT partition below)
  python3 "$ROLPKG/tools/preinstall.py" "$R" "$WORK"/site/pool/riscos-kernel-x86-64_*.deb
  # the firmware its adapters need (the package sources have the non-free-firmware
  # section now: riscos-support added it)
  in_root $APT update
  in_root $APT install firmware-realtek firmware-misc-nonfree firmware-atheros firmware-iwlwifi \
      firmware-ath9k-htc firmware-carl9170 firmware-mediatek
  in_root $APT clean
  rm -rf "$R/var/lib/apt/lists/"* "$R/tmp/rol" "$R/var/lib/riscos/apt-again"
  rm -f "$R/etc/resolv.conf"; mv "$R/etc/resolv.conf.image" "$R/etc/resolv.conf"; rm -f "$R/etc/resolv.conf.host"
  umount -l "$R/dev"; umount -l "$R/proc"
  RT=$WORK/root.ext4; rm -f "$RT"
  mkfs.ext4 -q -F -L riscos -d "$R" "$RT" ${ROOT_MB}M
  exit 0
fi

# --- outside -----------------------------------------------------------------
for f in "$FE/init" "$QEMU" "$BZ" "$ROM" "$ROLPKG/tools/build.sh"; do [ -e "$f" ] || { echo "missing $f" >&2; exit 1; }; done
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
MS=$WORK/modstage; rm -rf "$MS"; mkdir -p "$MS"
make -C "$LINUX" O="$LKBUILD" LOCALVERSION= INSTALL_MOD_PATH="$MS" INSTALL_MOD_STRIP=1 modules_install >/dev/null
B=$WORK/boot; rm -rf "$B"; mkdir -p "$B/EFI/BOOT"
cp "$BZ" "$B/EFI/BOOT/BOOTX64.EFI"
rm -rf "$WORK/site"; mkdir -p "$WORK/site/pool"
ARCH=amd64 ROOT="$ST" BOOT="$B" MODULES="$MS" "$ROLPKG/tools/build.sh" "$WORK/site" \
  riscos-rom="$V_ROM" riscos-support="$V_SUPPORT" riscos-kernel-x86-64="$V_KERNEL" riscos-print="$V_PRINT" >/dev/null
echo "RISC OS for Linux, x86-64: EFI/BOOT/BOOTX64.EFI is the Linux kernel (root=PARTUUID=$DISKID-02)." > "$B/README.txt"
# the licences, and where the source is (as the generic image has them)
mkdir -p "$B/LICENCES"; cp "$TOP"/licences/* "$B/LICENCES/"; cp "$TOP/licences/SOURCE.txt" "$B/SOURCE.txt"

# the root file system (a user namespace: your subuids; see above)
unshare --map-users=auto --map-groups=auto --map-root-user --mount "$0" --root

rm -f "$OUTIMG"
truncate -s $(( START_MB + BOOT_MB + ROOT_MB ))M "$OUTIMG"
python3 "$TOP/images/mbr.py" "$OUTIMG" $DISKID $BOOT_MB $ROOT_MB $START_MB
FAT=$WORK/boot.img; rm -f "$FAT"
mkfs.vfat -F 32 -C -n RISCOS "$FAT" $((BOOT_MB * 1024)) >/dev/null
mcopy -s -i "$FAT" "$B"/* ::/
dd if="$FAT" of="$OUTIMG" bs=1M seek=$START_MB conv=notrunc status=none; rm -f "$FAT"
RT=$WORK/root.ext4
dd if="$RT" of="$OUTIMG" bs=1M seek=$((START_MB + BOOT_MB)) conv=notrunc,sparse status=none; rm -f "$RT"
e2fsck -fn "$OUTIMG?offset=$(( (START_MB + BOOT_MB) * 1048576 ))" 2>&1 | tail -1
ls -lh "$OUTIMG"; du -h "$OUTIMG"
