IMLIB2_KIND         = lib
IMLIB2_VERSION      = 1.12.1
IMLIB2_TARBALL      = imlib2-$(IMLIB2_VERSION).tar.xz
IMLIB2_SITE         = https://downloads.sourceforge.net/project/enlightenment/imlib2-src/$(IMLIB2_VERSION)
IMLIB2_CONFIG       = CONFIG_X11
IMLIB2_DEPS         = xorg libexpat
IMLIB2_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --disable-static --x-includes=$(DISKDIR)/usr/include --x-libraries=$(DISKDIR)/usr/lib --with-pkgconfigdir=/usr/share/pkgconfig
IMLIB2_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,imlib2))