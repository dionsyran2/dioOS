UTIL_DIR = $(TMPDIR)/util-linux
UTIL_GIT = https://github.com/util-linux/util-linux.git

UTIL_FETCH_CMDS = \
	if [ ! -d $(UTIL_DIR) ]; then git clone -b stable/v2.39 $(UTIL_GIT) $(UTIL_DIR); fi

UTIL_CONFIGURE_CMDS = \
	cd $(UTIL_DIR) && ./autogen.sh && \
	mkdir -p $(UTIL_DIR)/build && \
	cd $(UTIL_DIR)/build && \
	$(CROSS_ENV) \
	../configure $(AUTOTOOLS_BASE_ARGS) \
		--libdir=/lib/x86_64-dioOS-gnu \
		--disable-use-tty-group \
		--disable-makeinstall-chown \
		--disable-makeinstall-setuid \
		--disable-nls \
		--without-python \
		--without-systemd \
		--without-udev \
		--without-utmp \
		--without-ncursesw

UTIL_BUILD_CMDS   = $(MAKE) -C $(UTIL_DIR)/build -j$(NPROC)
UTIL_INSTALL_CMDS = $(MAKE) -C $(UTIL_DIR)/build DESTDIR=$(DISKDIR) install

$(eval $(call generic-package,util))