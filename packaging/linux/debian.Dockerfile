# Debian with what PongoCAD is built from; used by make-release-linux.cmd.
FROM docker.io/library/debian:13@sha256:db311a288aef4e4e0a3c2c1de9a948150774c7a16ac449fc117c899faff8902c
COPY packaging/linux/debian-packages.txt /tmp/
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $(cat /tmp/debian-packages.txt) && rm -rf /var/lib/apt/lists/*
