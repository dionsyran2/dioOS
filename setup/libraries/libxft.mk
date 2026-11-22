LIB_PACKAGES += build_libxft

LIBXFT_VERSION = 2.3.8
LIBXFT_URL = https://www.x.org/releases/individual/lib/libXft-$(LIBXFT_VERSION).tar.xz

build_libxft: build_xorg build_libexpat build_libxrenderer
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_LIBXFT),y)
	$(MAKE) make_libxft
endif

else
	$(MAKE) make_libxft
endif
endif

make_libxft:
	@echo "Building libXft..."
	@if [ ! -f $(TMPDIR)/libXft-$(LIBXFT_VERSION).tar.xz ]; then wget -P $(TMPDIR) $(LIBXFT_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/libXft-$(LIBXFT_VERSION).tar.xz
	
	cd $(TMPDIR)/libXft-$(LIBXFT_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--libdir=/lib/x86_64-dioOS-gnu \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
		CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu"

	$(MAKE) -C $(TMPDIR)/libXft-$(LIBXFT_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/libXft-$(LIBXFT_VERSION) DESTDIR=$(DISKDIR) install

	@mkdir -p $(DISKDIR)/usr/share/pkgconfig
	@find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true
	@rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true