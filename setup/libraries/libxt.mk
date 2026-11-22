# libXt (X Toolkit Intrinsics)

LIB_PACKAGES += build_libxt

LIBXT_VERSION = libXt-1.3.0
LIBXT_URL = https://www.x.org/releases/individual/lib/$(LIBXT_VERSION).tar.xz

build_libxt: build_libice build_libsm
ifeq ($(CONFIG_X11),y)
ifeq ($(DISABLE_ALL),y)

ifeq ($(BUILD_LIBXT),y)
	$(MAKE) make_libxt
endif

else
	$(MAKE) make_libxt
endif
endif

make_libxt:
	@echo "Building libXt..."
	@if [ ! -f $(TMPDIR)/$(LIBXT_VERSION).tar.xz ]; then wget -P $(TMPDIR) $(LIBXT_URL); fi
	@tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBXT_VERSION).tar.xz
	
	cd $(TMPDIR)/$(LIBXT_VERSION) && \
	PKG_CONFIG_DIR="" \
	PKG_CONFIG_PATH="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_LIBDIR="$(DISKDIR)/usr/lib/pkgconfig:$(DISKDIR)/usr/share/pkgconfig" \
	PKG_CONFIG_SYSROOT_DIR="$(DISKDIR)" \
	./configure \
		--prefix=/usr \
		--libdir=/lib/x86_64-dioOS-gnu \
		--host=$(TARGET_ARCH) \
		--with-sysroot=$(DISKDIR) \
		--disable-malloc0returnsnull \
		PKG_CONFIG="pkg-config" \
		CPPFLAGS="--sysroot=$(DISKDIR) -I$(DISKDIR)/usr/include" \
		CFLAGS="--sysroot=$(DISKDIR) -O2 -I$(DISKDIR)/usr/include -std=gnu17" \
		LDFLAGS="-L$(DISKDIR)/lib/x86_64-dioOS-gnu -L$(DISKDIR)/usr/lib -Wl,-rpath-link=$(DISKDIR)/lib/x86_64-dioOS-gnu"

	$(MAKE) -C $(TMPDIR)/$(LIBXT_VERSION) -j$(NPROC)
	$(MAKE) -C $(TMPDIR)/$(LIBXT_VERSION) DESTDIR=$(DISKDIR) install

	@mkdir -p $(DISKDIR)/usr/share/pkgconfig
	@find $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true
	@rmdir --ignore-fail-on-non-empty $(DISKDIR)/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true