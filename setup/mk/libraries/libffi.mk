LIBFFI_KIND = lib
LIBFFI_DEPS = glibc
LIBFFI_DIR  = $(TMPDIR)/libffi
LIBFFI_GIT  = https://github.com/libffi/libffi.git

LIBFFI_FETCH_CMDS = \
	if [ ! -d $(LIBFFI_DIR) ]; then git clone $(LIBFFI_GIT) $(LIBFFI_DIR); fi

LIBFFI_CONFIGURE_CMDS = \
	cd $(LIBFFI_DIR) && \
	./autogen.sh && \
	$(CROSS_ENV) \
	./configure \
		--prefix=/usr \
		--libdir=/usr/lib \
		--disable-static \
		--with-gcc-arch=x86_64 \
		--with-pkgconfigdir=/usr/share/pkgconfig

LIBFFI_BUILD_CMDS   = $(MAKE) -C $(LIBFFI_DIR) -j$(NPROC)
LIBFFI_INSTALL_CMDS = $(MAKE) -C $(LIBFFI_DIR) DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install

$(eval $(call generic-package,libffi))