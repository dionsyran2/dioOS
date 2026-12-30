ALSA_UTILS_VERSION   = 1.2.16
ALSA_UTILS_TARBALL   = alsa-utils-$(ALSA_UTILS_VERSION).tar.bz2
ALSA_UTILS_DIR       = $(TMPDIR)/alsa-utils-$(ALSA_UTILS_VERSION)
ALSA_UTILS_SITE      = https://www.alsa-project.org/files/pub/utils
ALSA_UTILS_CONFIG    = CONFIG_ALSA
ALSA_UTILS_DEPS      = alsa_lib ncurses
ALSA_UTILS_CONF_OPTS = \
	--disable-alsamixer \
	--disable-nls \
	--disable-xmlto \
	--disable-rst2man \
	--with-curses=ncurses

$(eval $(call autotools-package,alsa_utils))