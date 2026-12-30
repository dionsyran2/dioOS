OPENSSL_KIND = lib
OPENSSL_DEPS = glibc
OPENSSL_DIR  = $(TMPDIR)/openssl
OPENSSL_GIT  = https://github.com/openssl/openssl.git

OPENSSL_FETCH_CMDS = \
	if [ ! -d $(OPENSSL_DIR) ]; then git clone -b openssl-3.2 $(OPENSSL_GIT) $(OPENSSL_DIR); fi

OPENSSL_CONFIGURE_CMDS = \
	cd $(OPENSSL_DIR) && \
	./Configure \
		linux-x86_64 \
		--prefix=/usr \
		--libdir=lib/x86_64-dioOS-gnu \
		--openssldir=/etc/ssl \
		shared \
		zlib \
		--with-zlib-include=$(DISKDIR)/usr/include \
		--with-zlib-lib=$(DISKDIR)/usr/lib \
		--sysroot=$(DISKDIR) \
		-DOPENSSL_NO_CAPIENG

OPENSSL_BUILD_CMDS   = $(MAKE) -C $(OPENSSL_DIR) -j$(NPROC)
OPENSSL_INSTALL_CMDS = $(MAKE) -C $(OPENSSL_DIR) DESTDIR=$(DISKDIR) pcdir=/usr/share/pkgconfig install_sw

$(eval $(call generic-package,openssl))