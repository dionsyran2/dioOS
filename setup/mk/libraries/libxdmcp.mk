LIBXDMCP_KIND         = lib
LIBXDMCP_VERSION      = 1.1.4
LIBXDMCP_TARBALL      = libXdmcp-$(LIBXDMCP_VERSION).tar.xz
LIBXDMCP_DIR          = $(TMPDIR)/libXdmcp-$(LIBXDMCP_VERSION)
LIBXDMCP_SITE         = https://www.x.org/archive/individual/lib
LIBXDMCP_CONFIG       = CONFIG_X11
LIBXDMCP_DEPS         = libx11
LIBXDMCP_CONF_OPTS    = --libdir=/lib/x86_64-dioOS-gnu --disable-docs --with-pkgconfigdir=/usr/share/pkgconfig
LIBXDMCP_INSTALL_OPTS = pkgconfigdir=/usr/share/pkgconfig

$(eval $(call autotools-package,libxdmcp))