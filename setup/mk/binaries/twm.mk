TWM_VERSION = 1.0.12
TWM_TARBALL = twm-$(TWM_VERSION).tar.xz
TWM_SITE    = https://www.x.org/releases/individual/app
TWM_CONFIG  = CONFIG_TWM

$(eval $(call autotools-package,twm))