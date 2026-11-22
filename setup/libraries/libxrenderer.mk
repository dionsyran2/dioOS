LIB_PACKAGES += build_libxrenderer

LIBXRENDER_VERSION = libXrender-0.9.11
LIBXRENDER_URL = https://www.x.org/archive/individual/lib/$(LIBXRENDER_VERSION).tar.xz

build_libxrenderer: build_libx11
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_LIBXRENDERER),y)
	$(MAKE) make_libxrenderer
endif

else
	$(MAKE) make_libxrenderer
endif
endif

make_libxrenderer:
	@echo "Building libXrender..."
	@if [ ! -f $(TMPDIR)/$(LIBXRENDER_VERSION).tar.xz ]; then wget -P $(TMPDIR) $(LIBXRENDER_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBXRENDER_VERSION).tar.xz
	
	cd $(TMPDIR)/$(LIBXRENDER_VERSION) && \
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

	$(MAKE) -C $(TMPDIR)/$(LIBXRENDER_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(LIBXRENDER_VERSION) DESTDIR=$(DISKDIR) install

	@mkdir -p $(DISKDIR)/usr/share/pkgconfig
	@find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true
	@rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true