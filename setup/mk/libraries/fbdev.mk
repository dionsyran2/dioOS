FBDEV_KIND   = lib
FBDEV_CONFIG = CONFIG_X11
FBDEV_DEPS   = xorg
FBDEV_DIR    = $(TMPDIR)/xf86-video-fbdev
FBDEV_GIT    = https://gitlab.freedesktop.org/xorg/driver/xf86-video-fbdev.git

FBDEV_FETCH_CMDS = \
	if [ ! -d $(FBDEV_DIR) ]; then git clone $(FBDEV_GIT) $(FBDEV_DIR); fi

FBDEV_CONFIGURE_CMDS = \
	cd $(FBDEV_DIR) && \
	$(CROSS_ENV) \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/share/pkgconfig" \
	ACLOCAL="aclocal -I /usr/local/share/aclocal -I $(DISKDIR)/usr/share/aclocal" \
	CFLAGS="-I$(DISKDIR)/usr/include/xorg -I$(DISKDIR)/usr/include/pixman-1 -I$(DISKDIR)/usr/include -DXFree86LOADER -DIN_MODULE -DXFree86Server" \
	./autogen.sh --host=$(TARGET_ARCH) --prefix=/usr

FBDEV_BUILD_CMDS   = $(MAKE) -C $(FBDEV_DIR) -j$(NPROC)
FBDEV_INSTALL_CMDS = $(MAKE) -C $(FBDEV_DIR) pkgconfigdir=/usr/share/pkgconfig DESTDIR=$(DISKDIR) install

$(eval $(call generic-package,fbdev))