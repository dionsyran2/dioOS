# libXpm (X Pixmap Library)

LIB_PACKAGES += build_libxpm

LIBXPM_VERSION = libXpm-3.5.17
LIBXPM_URL = https://www.x.org/releases/individual/lib/$(LIBXPM_VERSION).tar.xz

build_libxpm: build_xorg build_libxt
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_LIBXPM),y)
	$(MAKE) make_libxpm
endif

else
	$(MAKE) make_libxpm
endif
endif

make_libxpm:
	@echo "Building libXpm..."
	@if [ ! -f $(TMPDIR)/$(LIBXPM_VERSION).tar.xz ]; then wget -P $(TMPDIR) $(LIBXPM_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBXPM_VERSION).tar.xz
	
	cd $(TMPDIR)/$(LIBXPM_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--libdir=/lib/x86_64-dioOS-gnu \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		--disable-open-zfile \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
		CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu"

	$(MAKE) -C $(TMPDIR)/$(LIBXPM_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(LIBXPM_VERSION) DESTDIR=$(DISKDIR) install

	@mkdir -p $(DISKDIR)/usr/share/pkgconfig
	@find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true
	@rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true