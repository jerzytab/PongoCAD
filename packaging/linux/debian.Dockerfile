# Debian with what PongoCAD is built from; used by make-release-linux.cmd.
ARG RELEASE=13
FROM docker.io/library/debian:${RELEASE}
COPY packaging/linux/debian-packages.txt /tmp/
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $(cat /tmp/debian-packages.txt) && rm -rf /var/lib/apt/lists/*
