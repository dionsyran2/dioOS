LIBXCB_KIND    = lib
LIBXCB_VERSION = 1.16.1
LIBXCB_TARBALL = libxcb-$(LIBXCB_VERSION).tar.xz
LIBXCB_DIR     = $(TMPDIR)/libxcb-$(LIBXCB_VERSION)
LIBXCB_SITE    = https://xorg.freedesktop.org/archive/individual/lib
LIBXCB_CONFIG  = CONFIG_X11
LIBXCB_DEPS    = glibc util_macros xcbproto
LIBXCB_CONF_OPTS = \
	--libdir=/lib/x86_64-dioOS-gnu \
	--enable-xkb \
	--disable-devel-docs \
	XCBPROTO_XCBINCLUDEDIR="/usr/share/xcb" \
	--with-pkgconfigdir=/usr/share/pkgconfig

LIBXCB_CONFIGURE_CMDS = \
	sed -i 's|/lib/x86_64-dioOS-gnu/||g; s|/usr/lib/x86_64-dioOS-gnu/||g; s|/lib/||g; s|/usr/lib/||g' \
		$(DISKDIR)/usr/lib/libc.so $(DISKDIR)/lib/x86_64-dioOS-gnu/libc.so \
		$(DISKDIR)/usr/lib/libm.so $(DISKDIR)/lib/x86_64-dioOS-gnu/libm.so \
		$(DISKDIR)/usr/lib/libpthread.so $(DISKDIR)/lib/x86_64-dioOS-gnu/libpthread.so 2>/dev/null || true && \
	if [ -f $(DISKDIR)/usr/share/pkgconfig/xcb-proto.pc ]; then \
		sed -i 's|^prefix=.*|prefix=/usr|' $(DISKDIR)/usr/share/pkgconfig/xcb-proto.pc; \
		sed -i 's|^xcbincludedir=.*|xcbincludedir=/usr/share/xcb|' $(DISKDIR)/usr/share/pkgconfig/xcb-proto.pc; \
	fi && \
	cd $(LIBXCB_DIR) && \
	$(CROSS_ENV) \
	./configure $(AUTOTOOLS_BASE_ARGS) $(LIBXCB_CONF_OPTS)

LIBXCB_BUILD_CMDS = \
	cd $(LIBXCB_DIR) && \
	PYTHON_PKG_DIR=$$(find $(DISKDIR)/usr/lib -type d -name "*packages" | grep python | head -n 1) && \
	PYTHONPATH="$$PYTHON_PKG_DIR" $(MAKE) -j$(NPROC)

LIBXCB_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxcb))