# Arch Linux with what PongoCAD is built from; used by make-release-linux.cmd.
# Without a checksum: Arch has no releases, and an old image could not install new packages.
FROM docker.io/library/archlinux:latest
COPY packaging/linux/arch-packages.txt /tmp/
RUN pacman -Syu --noconfirm --needed $(cat /tmp/arch-packages.txt) && pacman -Scc --noconfirm
# makepkg refuses to work as root.
RUN useradd --create-home packager
