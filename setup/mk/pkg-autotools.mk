define autotools-package
$(eval _P := $(shell echo $(1) | tr 'a-z-' 'A-Z_'))
$(eval $(_P)_TARBALL ?= $(1)-$($(_P)_VERSION).tar.gz)
$(eval $(_P)_DIR     ?= $(TMPDIR)/$(1)-$($(_P)_VERSION))
$(eval $(_P)_BUILDDIR ?= $($(_P)_DIR))
$(eval $(_P)_URL     ?= $($(_P)_SITE)/$($(_P)_TARBALL))

$(_P)_FETCH_CMDS ?= \
	if [ ! -f $(TMPDIR)/$($(_P)_TARBALL) ]; then wget -P $(TMPDIR) $($(_P)_URL); fi

$(_P)_EXTRACT_CMDS ?= \
	rm -rf $($(_P)_DIR) && \
	tar -C $(TMPDIR) -xf $(TMPDIR)/$($(_P)_TARBALL)

$(_P)_CONFIGURE_CMDS ?= \
	mkdir -p $($(_P)_BUILDDIR) && \
	cd $($(_P)_BUILDDIR) && \
	$(CROSS_ENV) $($(_P)_CONF_ENV) \
	$($(_P)_DIR)/configure $(AUTOTOOLS_BASE_ARGS) $($(_P)_CONF_OPTS)

$(_P)_BUILD_CMDS ?= \
	$(MAKE) -C $($(_P)_BUILDDIR) -j$(NPROC) $($(_P)_MAKE_OPTS)

$(_P)_INSTALL_CMDS ?= \
	$($(_P)_INSTALL_PREFIX) $(MAKE) -C $($(_P)_BUILDDIR) DESTDIR=$(DISKDIR) $($(_P)_INSTALL_OPTS) install

$(call generic-package,$(1))
endef