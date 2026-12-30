LIBCAP_KIND    = lib
LIBCAP_VERSION = 2.71
LIBCAP_TARBALL = libcap-$(LIBCAP_VERSION).tar.xz
LIBCAP_DIR     = $(TMPDIR)/libcap-$(LIBCAP_VERSION)
LIBCAP_URL     = https://www.kernel.org/pub/linux/libs/security/linux-privs/libcap2/$(LIBCAP_TARBALL)
LIBCAP_DEPS    = glibc

LIBCAP_FETCH_CMDS = \
	if [ ! -f $(TMPDIR)/$(LIBCAP_TARBALL) ]; then wget -P $(TMPDIR) $(LIBCAP_URL); fi

LIBCAP_EXTRACT_CMDS = \
	rm -rf $(LIBCAP_DIR) && tar -C $(TMPDIR) -xf $(TMPDIR)/$(LIBCAP_TARBALL)

LIBCAP_BUILD_CMDS = \
	$(MAKE) -C $(LIBCAP_DIR) -j$(NPROC) \
		AR="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ar" \
		RANLIB="$(TOOLCHAIN_DIR)/bin/$(TARGET_ARCH)-ranlib" \
		prefix=/usr lib=/lib/ SBINDIR=/usr/sbin PAM_CAP=no GOLANG=no

LIBCAP_INSTALL_CMDS = \
	$(MAKE) -C $(LIBCAP_DIR) \
		prefix=/usr lib=/lib/ SBINDIR=/usr/sbin \
		DESTDIR=$(DISKDIR) PKGCONFIGDIR=/usr/share/pkgconfig install

$(eval $(call generic-package,libcap))