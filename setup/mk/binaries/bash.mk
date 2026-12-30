BASH_VERSION   = 5.3
BASH_SITE      = $(GNU_MIRROR)/gnu/bash
BASH_CONFIG    = CONFIG_BASH
BASH_CONF_OPTS = --build=x86_64-host-linux-gnu PKGCONFIGDIR=/usr/share/pkgconfig

$(eval $(call autotools-package,bash))