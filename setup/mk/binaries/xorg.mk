XORG_VERSION  = 21.1.11
XORG_TARBALL  = xorg-server-$(XORG_VERSION).tar.xz
XORG_DIR      = $(TMPDIR)/xorg-server-$(XORG_VERSION)
XORG_SITE     = https://www.x.org/archive/individual/xserver
XORG_CONFIG   = CONFIG_X11
XORG_DEPS     = libxau libx11 pixman libxfont libxdmcp libxcb zlib openssl libxcvt libpciaccess
XORG_CONF_ENV = \
	PKG_CONFIG_SYSROOT_DIR="" \
	CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/pixman-1" \
	CFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include -I$(DISKDIR)/usr/include/pixman-1" \
	LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -L$(DISKDIR)/usr/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu -Wl,-rpath-link=$(DISKDIR)/usr/lib/x86_64-dioOS-gnu"
XORG_CONF_OPTS = \
	--enable-xorg \
	--disable-glx \
	--disable-glamor \
	--disable-dri \
	--disable-dri2 \
	--disable-dri3 \
	--disable-config-udev \
	--disable-systemd-logind \
	--disable-libdrm \
	--disable-xshmfence \
	--with-sha1=libcrypto \
	--with-fontrootdir=/usr/share/fonts/X11 \
	--with-xkb-path=/usr/share/X11/xkb \
	--with-xkb-bin-directory=/usr/bin \
	--with-xkb-output=/var/lib/xkb

XORG_CONFIGURE_CMDS = \
	cd $(XORG_DIR) && \
	$(CROSS_ENV) $(XORG_CONF_ENV) \
	./configure $(AUTOTOOLS_BASE_ARGS) $(XORG_CONF_OPTS) && \
	sed -i 's|$(DISKDIR)||g' $(XORG_DIR)/include/xkb-config.h

XORG_INSTALL_CMDS = \
	$(MAKE) -C $(XORG_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,xorg))