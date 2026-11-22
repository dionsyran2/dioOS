LIB_PACKAGES += build_mtdev

MTDEV_VERSION = mtdev-1.1.6
MTDEV_URL = http://bitmath.org/code/mtdev/$(MTDEV_VERSION).tar.bz2

build_mtdev:
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)
ifeq ($(BUILD_MTDEV),y)
	$(MAKE) make_mtdev
endif
else
	$(MAKE) make_mtdev
endif
endif

make_mtdev:
	@echo "Building mtdev..."
	@if [ ! -f $(TMPDIR)/$(MTDEV_VERSION).tar.bz2 ]; then wget -P $(TMPDIR) $(MTDEV_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(MTDEV_VERSION).tar.bz2
	
	cd $(TMPDIR)/$(MTDEV_VERSION) && \
	CC="$(CROSS_GCC)" \
	LD="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ld" \
	./configure --host=$(TARGET_ARCH) --prefix=/usr --disable-static

	$(MAKE) -C $(TMPDIR)/$(MTDEV_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(MTDEV_VERSION) DESTDIR=$(DISKDIR) install