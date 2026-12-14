#!/bin/sh
# Usage: build_qnx.sh [--arch x86_64|aarch64le]
set -eu
cd "$(dirname "$0")/.."
arch=x86_64
if [ "${1:-}" = "--arch" ]; then arch="${2:?missing arch}"; fi
case "$arch" in x86_64|aarch64le) ;; *) echo "error: unknown arch $arch" >&2; exit 2 ;; esac
: "${QNX_HOST:?source qnxsdp-env.sh first}" "${QNX_TARGET:?source qnxsdp-env.sh first}"
make -C qnx QNX_ARCH="$arch"
file qnx/build/"$arch"/*
