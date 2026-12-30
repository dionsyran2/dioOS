PYTHON3_VERSION = $(shell python3 -c "import platform; print(platform.python_version())")
PYTHON3_TARBALL = Python-$(PYTHON3_VERSION).tar.xz
PYTHON3_DIR     = $(TMPDIR)/Python-$(PYTHON3_VERSION)
PYTHON3_SITE    = https://www.python.org/ftp/python/$(PYTHON3_VERSION)
PYTHON3_DEPS    = openssl
PYTHON3_CONF_OPTS = \
	--build=x86_64-pc-linux-gnu \
	--enable-shared \
	--with-build-python=python3 \
	--disable-ipv6 \
	--with-openssl=$(DISKDIR)/usr \
	--with-openssl-rpath=no \
	--with-system-ffi \
	--without-ensurepip \
	ac_cv_file__dev_ptmx=yes \
	ac_cv_file__dev_ptc=no \
	ac_cv_have_long_long_format=yes

PYTHON3_INSTALL_CMDS = \
	$(MAKE) -C $(PYTHON3_DIR) DESTDIR=$(DISKDIR) install && \
	mkdir -p $(DISKDIR)/usr/share/pkgconfig && \
	find $(DISKDIR)/usr/lib/pkgconfig/ -name "*.pc" -exec mv -t $(DISKDIR)/usr/share/pkgconfig/ {} + 2>/dev/null || true && \
	rmdir --ignore-fail-on-non-empty $(DISKDIR)/usr/lib/x86_64-dioOS-gnu/pkgconfig/ 2>/dev/null || true

$(eval $(call autotools-package,python3))