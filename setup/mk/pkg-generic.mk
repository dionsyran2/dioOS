# Supports both kconfig (CONFIG_FOO=y) and CLI overrides:
#   make setup ONLY=bash,icewm
#   make setup DISABLE_ALL=y BUILD_BASH=y
define pkg_enabled
$(strip \
	$(if $(ONLY),\
		$(if $(filter $(1),$(subst $(comma), ,$(ONLY))),y,),\
		$(if $(filter y,$(DISABLE_ALL)),\
			$($(2)_BUILD_FLAG),\
			$(if $($(2)_CONFIG),$(filter y,$($($(2)_CONFIG))),y))))
endef
comma := ,

# Supports:
#   make setup
#   make setup ONLY=bash,icewm
#   make setup ONLY=*
#   make setup DISABLE_ALL=y BUILD_BASH=y
define pkg_enabled
$(strip \
	$(if $(ONLY),\
		$(if $(filter all *,$(ONLY)),y,\
			$(if $(filter $(1),$(subst $(comma), ,$(ONLY))),y,)),\
		$(if $(filter y,$(DISABLE_ALL)),\
			$(filter y,$($($(2)_BUILD_FLAG))),\
			$(if $($(2)_CONFIG),$(filter y,$($($(2)_CONFIG))),y))))
endef

# Helper: emit command + trailing ';' only when non-empty
define _run_step
$(if $(strip $(1)),$(1);,)
endef

define generic-package
$(eval _P := $(shell echo $(1) | tr 'a-z-' 'A-Z_'))
$(eval $(_P)_BUILD_FLAG ?= BUILD_$(_P))
$(eval $(_P)_DIR        ?= $(TMPDIR)/$(1)-$($(_P)_VERSION))
$(eval $(_P)_TARBALL    ?= $(1)-$($(_P)_VERSION).tar.xz)
$(eval $(_P)_STAMP      := $(STAMPDIR)/$(1).done)

ALL_HELP_FLAGS += $(1) ($($(_P)_BUILD_FLAG)=y)
$(if $(filter lib,$($(_P)_KIND)),LIB_PACKAGES,PACKAGES) += build_$(1)

build_$(1): $(addprefix build_,$($(_P)_DEPS))
ifeq ($$(call pkg_enabled,$(1),$(_P)),y)
	@mkdir -p $(STAMPDIR) $(TMPDIR)
	@if [ ! -f $($(_P)_STAMP) ]; then \
		set -e; \
		echo ">>> Building $(1)..."; \
		$$(if $$(strip $$($(_P)_FETCH_CMDS)),$$($(_P)_FETCH_CMDS);) \
		$$(if $$(strip $$($(_P)_EXTRACT_CMDS)),$$($(_P)_EXTRACT_CMDS);) \
		$$(if $$(strip $$($(_P)_CONFIGURE_CMDS)),$$($(_P)_CONFIGURE_CMDS);) \
		$$(if $$(strip $$($(_P)_BUILD_CMDS)),$$($(_P)_BUILD_CMDS);) \
		$$(if $$(strip $$($(_P)_INSTALL_CMDS)),$$($(_P)_INSTALL_CMDS);) \
		find $(DISKDIR)/usr/lib -name "*.la" -delete 2>/dev/null || true; \
		touch $($(_P)_STAMP); \
	fi
endif

$(1)-clean:
	@rm -f $($(_P)_STAMP)
	@rm -rf $($(_P)_DIR)

$(1)-rebuild: $(1)-clean
	@$$(MAKE) build_$(1) ONLY=$(1)
endef