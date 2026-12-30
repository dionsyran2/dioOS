GNU_MIRROR    ?= https://mirror.clientvps.com
NPROC         := $(shell nproc)

TOOLCHAIN_DIR := $(SETUPDIR)/../toolchain
TARGET_ARCH   := x86_64-linux-gnu
CROSS_GCC     := $(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-gcc
CROSS_GXX     := $(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-g++

STAMPDIR      := $(TMPDIR)/stamps
SYSROOT_DIR   := $(DISKDIR)

PKG_CONFIG_DIRS := $(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig

CROSS_ENV := \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(PKG_CONFIG_DIRS)" \
	PKG_CONFIG_LIBDIR="$(PKG_CONFIG_DIRS)" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	PKG_CONFIG="pkg-config" \
	CC="$(CROSS_GCC)" \
	CXX="$(CROSS_GXX)" \
	LD="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ld" \
	AR="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ar" \
	RANLIB="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ranlib" \
	NM="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-nm" \
	STRIP="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-strip" \
	CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
	CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
	CXXFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
	LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/lib -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib"

AUTOTOOLS_BASE_ARGS := \
	--prefix=/usr \
	--host=$(TARGET_ARCH) \
	--with-sysroot=$(DISKDIR)