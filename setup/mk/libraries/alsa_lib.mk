ALSA_LIB_KIND      = lib
ALSA_LIB_VERSION   = 1.2.16.1
ALSA_LIB_TARBALL   = alsa-lib-$(ALSA_LIB_VERSION).tar.bz2
ALSA_LIB_DIR       = $(TMPDIR)/alsa-lib-$(ALSA_LIB_VERSION)
ALSA_LIB_SITE      = https://www.alsa-project.org/files/pub/lib
ALSA_LIB_CONFIG    = CONFIG_ALSA
ALSA_LIB_DEPS      = glibc
ALSA_LIB_CONF_OPTS = \
	--libdir=/lib/x86_64-dioOS-gnu \
	--disable-python \
	--with-pkgconfigdir=/usr/share/pkgconfig
ALSA_LIB_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,alsa_lib))