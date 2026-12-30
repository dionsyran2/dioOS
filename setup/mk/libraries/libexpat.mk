LIBEXPAT_KIND       = lib
LIBEXPAT_BUILD_FLAG = BUILD_EXPAT
LIBEXPAT_DEPS       = glibc
LIBEXPAT_DIR        = $(TMPDIR)/libexpat
LIBEXPAT_GIT        = https://github.com/libexpat/libexpat.git

LIBEXPAT_FETCH_CMDS = \
	if [ ! -d $(LIBEXPAT_DIR) ]; then git clone $(LIBEXPAT_GIT) $(LIBEXPAT_DIR); fi

LIBEXPAT_CONFIGURE_CMDS = \
	cd $(LIBEXPAT_DIR)/expat && \
	./buildconf.sh && \
	$(CROSS_ENV) \
	./configure \
		--prefix=/usr \
		--libdir=/lib \
		--with-pkgconfigdir=/usr/share/pkgconfig \
		--without-docbook \
		CPPFLAGS="-DXML_LARGE_SIZE"

LIBEXPAT_BUILD_CMDS   = $(MAKE) -C $(LIBEXPAT_DIR)/expat -j$(NPROC)
LIBEXPAT_INSTALL_CMDS = $(MAKE) -C $(LIBEXPAT_DIR)/expat DESTDIR=$(DISKDIR) pkgconfigdir=/usr/share/pkgconfig install

$(eval $(call generic-package,libexpat))