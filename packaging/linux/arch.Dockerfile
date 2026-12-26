# Arch Linux with what PongoCAD is built from; used by make-release-linux.cmd.
ARG RELEASE=latest
FROM docker.io/library/archlinux:${RELEASE}
COPY packaging/linux/arch-packages.txt /tmp/
RUN pacman -Syu --noconfirm --needed $(cat /tmp/arch-packages.txt) && pacman -Scc --noconfirm
# makepkg refuses to work as root.
RUN useradd --create-home packager
