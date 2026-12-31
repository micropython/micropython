# MicroPython unix port, QNX Neutrino (SDP 8.0) variant.
# Build (with qnxsdp-env.sh sourced, so the nto*-gcc cross compilers are on PATH):
#   make VARIANT=qnx QNX_ARCH=x86_64      (or QNX_ARCH=aarch64le)
QNX_ARCH ?= x86_64
CROSS_COMPILE ?= nto$(patsubst %le,%,$(QNX_ARCH))-
FROZEN_MANIFEST ?= $(VARIANT_DIR)/../standard/manifest.py

# Features that need libraries the QNX target does not ship by default.
MICROPY_PY_FFI = 0
MICROPY_PY_SSL = 0
MICROPY_PY_BTREE = 0
MICROPY_VFS_FAT = 0
MICROPY_VFS_LFS1 = 0
MICROPY_VFS_LFS2 = 0

# pthreads are in libc on QNX; sockets are in libsocket.
override LIBPTHREAD =
LDFLAGS_EXTRA += -lsocket -lm
