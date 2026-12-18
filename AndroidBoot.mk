
#
# Android bootloader build integration
# Motorola Moto G24 / G24 Power (fogorow)
# MediaTek MT6768 / MT6769Z
#

# Project configuration
FOGOROW_LK_DIR := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
FOGOROW_LK_PROJECT := fogorow

# Toolchain
FOGOROW_CROSS_TOOL ?= $(FOGOROW_LK_DIR)/gcc/bin/arm-linux-androideabi-
FOGOROW_PYTHON ?= python2
FOGOROW_LK_DTB_IMAGE ?= $(FOGOROW_LK_DIR)/main_dtb_header.bin

# Build directories
FOGOROW_LK_OUT ?= $(if $(strip $(TARGET_OUT_INTERMEDIATES)),$(abspath $(TARGET_OUT_INTERMEDIATES))/FOGOROW_LK_OBJ,$(FOGOROW_LK_DIR))

FOGOROW_LK_BUILD_DIR := $(abspath $(FOGOROW_LK_OUT))/build-$(FOGOROW_LK_PROJECT)

# Artifact directory
FOGOROW_LK_DIST ?= $(if $(strip $(PRODUCT_OUT)),$(abspath $(PRODUCT_OUT))/fogorow-lk,$(FOGOROW_LK_DIR)/out/fogorow-lk)

# Generated images
FOGOROW_BUILT_LK := $(FOGOROW_LK_BUILD_DIR)/lk.img
FOGOROW_BUILT_SIGNED_LK := $(FOGOROW_LK_BUILD_DIR)/lk-sign.img
FOGOROW_BUILT_LOGO := $(FOGOROW_LK_BUILD_DIR)/logo.bin

# Build options
FOGOROW_LK_MAKE_OPTIONS := \
    TOOLCHAIN_PREFIX=$(FOGOROW_CROSS_TOOL) \
    BOOTLOADER_OUT=$(abspath $(FOGOROW_LK_OUT)) \
    LK_MAIN_DTB_IMAGE="$(abspath $(FOGOROW_LK_DTB_IMAGE))" \
    MTK_EMMC_SUPPORT=yes \
    MTK_MMC_COMBO_DRV=yes \
    LCM_WIDTH=720 \
    LCM_HEIGHT=1612

# Optional Android build integration
FOGOROW_ATTACH_DROIDCORE ?= no

.PHONY: fogorow-lk clean-fogorow-lk check-fogorow-lk

# Check project and build environment
check-fogorow-lk:
	@test -f "$(FOGOROW_LK_DIR)/project/$(FOGOROW_LK_PROJECT).mk"
	@test -f "$(FOGOROW_LK_DIR)/target/fogorow/rules.mk"
	@command -v "$(FOGOROW_CROSS_TOOL)gcc" >/dev/null
	@command -v python3 >/dev/null
	@test -s "$(FOGOROW_LK_DTB_IMAGE)"

# Build Little Kernel
fogorow-lk: check-fogorow-lk
	@echo "Building Little Kernel for fogorow"
	@mkdir -p "$(FOGOROW_LK_OUT)"
	@mkdir -p "$(FOGOROW_LK_DIST)"
	python="$(FOGOROW_PYTHON)" $(MAKE) \
		-C "$(FOGOROW_LK_DIR)" \
		$(FOGOROW_LK_MAKE_OPTIONS) \
		$(FOGOROW_LK_PROJECT)
	@test -s "$(FOGOROW_BUILT_LK)"
	@cp -f "$(FOGOROW_BUILT_LK)" "$(FOGOROW_LK_DIST)/lk.img"
	@if [ -s "$(FOGOROW_BUILT_SIGNED_LK)" ]; then \
		cp -f "$(FOGOROW_BUILT_SIGNED_LK)" "$(FOGOROW_LK_DIST)/lk-sign.img"; \
	fi
	@if [ -s "$(FOGOROW_BUILT_LOGO)" ]; then \
		cp -f "$(FOGOROW_BUILT_LOGO)" "$(FOGOROW_LK_DIST)/logo.bin"; \
	fi
	@echo "Build complete: $(FOGOROW_LK_DIST)"

# Clean generated bootloader files
clean-fogorow-lk:
	@rm -rf -- "$(FOGOROW_LK_BUILD_DIR)"
	@rm -f -- "$(FOGOROW_LK_DIST)/lk.img"
	@rm -f -- "$(FOGOROW_LK_DIST)/lk-sign.img"
	@rm -f -- "$(FOGOROW_LK_DIST)/logo.bin"

# Attach to Android build only when explicitly enabled
ifeq ($(FOGOROW_ATTACH_DROIDCORE),yes)
droidcore: fogorow-lk
endif
