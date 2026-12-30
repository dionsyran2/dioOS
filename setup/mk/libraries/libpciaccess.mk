LIBPCIACCESS_KIND         = lib
LIBPCIACCESS_VERSION      = 0.17
LIBPCIACCESS_TARBALL      = libpciaccess-$(LIBPCIACCESS_VERSION).tar.xz
LIBPCIACCESS_SITE         = https://www.x.org/releases/individual/lib
LIBPCIACCESS_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --with-pkgconfigdir=/usr/share/pkgconfig
LIBPCIACCESS_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libpciaccess))