ICEWM_VERSION   = 4.0.0
ICEWM_TARBALL   = icewm-$(ICEWM_VERSION).tar.lz
ICEWM_SITE      = https://github.com/ice-wm/icewm/releases/download/$(ICEWM_VERSION)
ICEWM_CONFIG    = CONFIG_ICEWM
ICEWM_DEPS      = libxcomposite libxcursor libxdamage libxfixes libxrandr libxinerama imlib2
ICEWM_CONF_OPTS = --disable-fribidi

$(eval $(call autotools-package,icewm))