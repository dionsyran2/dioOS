PACKAGES += build_icewm

ICEWM_VERSION = 4.0.0
ICEWM_TARBALL = icewm-$(ICEWM_VERSION).tar.lz
ICEWM_URL = https://github.com/ice-wm/icewm/releases/download/$(ICEWM_VERSION)/$(ICEWM_TARBALL)


build_icewm: build_libxcomposite build_libxcursor build_libxdamage build_libxfixes build_libxrandr build_libxinerama build_imlib2
ifeq ($(CONFIG_ICEWM),y)

ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_ICEWM),y)
	$(MAKE) make_icewm
endif

else
	$(MAKE) make_icewm
endif
endif

make_icewm:
	@echo "Building icewm..."
	@if [ ! -f $(TMPDIR)/$(ICEWM_VERSION).tar.xz ]; then wget -P $(TMPDIR) $(ICEWM_URL); fi
	@if [ ! -d $(TMPDIR)/$(ICEWM_VERSION) ]; then tar -C $(TMPDIR) -xf $(TMPDIR)/$(ICEWM_TARBALL); fi
	cd $(TMPDIR)/icewm-$(ICEWM_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		--disable-fribidi \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
		CFLAGS="-O2 -I$(DISKDIR)/usr/include" \
		CXXFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu"

	$(MAKE) -C $(TMPDIR)/icewm-$(ICEWM_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/icewm-$(ICEWM_VERSION) DESTDIR=$(DISKDIR) install