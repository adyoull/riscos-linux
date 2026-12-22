# RISC OS on Linux for x86-64 PCs: the USB stick and the installer

An image for ordinary PCs and laptops (Intel and AMD, 2010 onwards, BIOS or UEFI): RISC OS 5 running as it does on the Pi
and the other images, on Debian's own kernel, so the drivers a Debian or Ubuntu laptop has are there: graphics (Intel,
AMD, Nvidia's open driver), Wi-Fi and Ethernet, sound, USB, touchpads, SATA and NVMe. The same image runs from the stick
and, once `riscos-install` has copied it, from the disk.

    make image-x86_64         # the image (also what the VM, make run-x86_64, boots)
    make image-usb            # out/x86_64/riscos-x86_64-usb.img: that image, for a stick (3.2 GB, 1.9 GB of it used)

## Making the stick

Any stick of 4 GB or more (**everything on it is erased**):

    sudo dd if=riscos-x86_64-usb.img of=/dev/sdX bs=4M conv=fsync status=progress

(On Windows, Rufus's DD mode, or balenaEtcher.) On the first start the system partition grows to fill the stick; what you
do on the stick (Wi-Fi networks, files in `HardDisc4`) stays on it.

## Starting it

Choose the stick in the machine's boot menu (often F12, Esc or F2 at power-on). It starts either way, BIOS ("legacy",
"CSM") or UEFI, **with Secure Boot on or off**: UEFI starts Debian's own signed chain (Microsoft-signed shim, Debian-signed
GRUB and kernel), so there are no keys to enrol. (With Secure Boot on, Linux is "locked down": no unsigned kernel modules, no
`/dev/mem`, no kexec. Nothing here needs them.) A boot menu comes first (three seconds):
`RISC OS on Linux`, or the same with all of the kernel's messages if something is wrong. Then Linux starts, loads the
drivers the hardware asks for, and RISC OS follows.

Set Wi-Fi up from RISC OS as on the other images (the Configure plug-in for the Linux network, or the network icon).

## Putting it on the disk

In RISC OS, `*Linux` opens a Linux root shell (it asks for a new root password the first time); or log in over ssh.
Then:

    riscos-install

It lists the disks (not the stick), asks which one, asks you to type its name to be sure, and asks for the machine's
name and whether to run an SSH server (with a public key to allow in, or a root password). It then makes an MBR with a
128 MB FAT partition (the EFI program, logs) and the system partition, copies the running system (so a Wi-Fi network
you joined carries over), and installs GRUB for BIOS and for UEFI both: **the disk starts on either kind of machine**.
Remove the stick and restart. `riscos-install --help` has options that ask nothing (`--disk`, `--hostname`, `--ssh`,
`--ssh-key`, `--yes`).

**It erases the whole disk.** To keep another system on the machine, don't use this yet: it doesn't make room beside one.

## What is in the image, and how it differs from the other images

* Debian 13's kernel (`linux-image-amd64`), with all its modules and firmware (Intel, AMD, Realtek, Atheros, Broadcom,
  MediaTek Wi-Fi, graphics and sound firmware: about 750 MB of it). No udev: `rol-modd` loads the module the kernel's
  `modules.alias` names for each device, at the start and as devices are plugged in, as on the other images.
* The initramfs is `riscos-initramfs` (images/riscos-initramfs): busybox, `rol-modd`, the storage and file system modules, and
  a script that finds the root file system by its UUID. Debian's own initramfs-tools needs udev, which these images do
  without. It is a package (it provides `linux-initramfs-tool`), so a kernel upgraded with `apt` gets its initramfs made.
* GRUB 2.12, from `/boot/grub`. The kernel and initramfs are always `/boot/vmlinuz` and `/boot/initrd.img` (links that
  Debian's kernel package keeps pointing at the newest), so `grub.cfg` doesn't change when the kernel does.
* The disk is partitioned as the Pi images are: partition 1 FAT, partition 2 the system, grown to fill the disk at
  the first start.
* sshd is installed and **off**: `riscos-install` turns it on (the file `/etc/ssh/riscos-sshd`) if you ask.

## Not yet

* Installing beside another system, or to an existing partition.
* GPT disks over 2 TB (the MBR can't).
* Hibernate.
