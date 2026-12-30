LIBX11_KIND         = lib
LIBX11_VERSION      = 1.8.7
LIBX11_TARBALL      = libX11-$(LIBX11_VERSION).tar.xz
LIBX11_DIR          = $(TMPDIR)/libX11-$(LIBX11_VERSION)
LIBX11_SITE         = https://www.x.org/archive/individual/lib
LIBX11_CONFIG       = CONFIG_X11
LIBX11_DEPS         = libxcb
LIBX11_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --disable-specs --enable-ipv6=no --without-xmlto --with-pkgconfigdir=/usr/share/pkgconfig
LIBX11_BUILD_CMDS   = \
	$(MAKE) -C $(LIBX11_DIR)/src/util makekeys CC="gcc" CFLAGS="-O2" LDFLAGS="" CPPFLAGS="" && \
	$(MAKE) -C $(LIBX11_DIR) -j$(NPROC)
LIBX11_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libx11))