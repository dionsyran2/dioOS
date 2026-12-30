LIBUDEV_KIND   = lib
LIBUDEV_CONFIG = CONFIG_X11
LIBUDEV_DEPS   = xorg
LIBUDEV_DIR    = $(TMPDIR)/libudev-zero
LIBUDEV_GIT    = https://github.com/illiliti/libudev-zero.git

LIBUDEV_FETCH_CMDS = \
	if [ ! -d $(LIBUDEV_DIR) ]; then git clone $(LIBUDEV_GIT) $(LIBUDEV_DIR); fi

LIBUDEV_BUILD_CMDS = \
	$(MAKE) -C $(LIBUDEV_DIR) -j$(NPROC) \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu" \
		CPPFLAGS="-I$(DISKDIR)/usr/include" \
		CFLAGS="-I$(DISKDIR)/usr/include" \
		AR="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ar" \
		PREFIX=/usr \
		all

LIBUDEV_INSTALL_CMDS = \
	$(MAKE) -C $(LIBUDEV_DIR) PREFIX=/usr DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/pkgconfig/ 2>/dev/null || true

$(eval $(call generic-package,libudev))