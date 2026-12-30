ZLIB_KIND    = lib
ZLIB_TARBALL = zlib.tar.gz
ZLIB_DIR     = $(TMPDIR)/zlib
ZLIB_URL     = https://zlib.net/$(ZLIB_TARBALL)
ZLIB_DEPS    = glibc

ZLIB_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(ZLIB_TARBALL) ]; then wget -P $(TMPDIR) $(ZLIB_URL); fi

ZLIB_EXTRACT_CMDS = \
	rm -rf $(ZLIB_DIR) && mkdir -p $(ZLIB_DIR) && \
	tar -C $(ZLIB_DIR) --strip-components=1 -xf $(TMPDIR)/$(ZLIB_TARBALL)

ZLIB_CONFIGURE_CMDS = \
	cd $(ZLIB_DIR) && \
	CHOST="$(TARGET_ARCH)" \
	CC="$(CROSS_GCC)" \
	AR="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ar" \
	RANLIB="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ranlib" \
	CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
	LDFLAGS="--sysroot=$(DISKDIR) -L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib" \
	./configure \
		--prefix=/usr \
		--libdir=/lib/x86_64-dioOS-gnu \
		--shared

ZLIB_BUILD_CMDS   = $(MAKE) -C $(ZLIB_DIR) -j$(NPROC)
ZLIB_INSTALL_CMDS = $(MAKE) -C $(ZLIB_DIR) DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install

$(eval $(call generic-package,zlib))