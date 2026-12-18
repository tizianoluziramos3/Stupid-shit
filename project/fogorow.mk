
# Motorola Moto G24 / Moto G24 Power
# Codename: fogorow
# SoC: MediaTek MT6769Z (Helio G85)
# Platform: MT6768
# Experimental LK configuration

LOCAL_DIR := $(GET_LOCAL_DIR)
TARGET := fogorow
LK_PARTITION_MAX_BYTES := 2097152

# Modules
MODULES += app/mt_boot \
           dev/lcm

# Storage
MTK_EMMC_SUPPORT := yes
MTK_MMC_COMBO_DRV := yes

DEFINES += MTK_NEW_COMBO_EMMC_SUPPORT
DEFINES += MTK_GPT_SCHEME_SUPPORT

# Power management
# TODO: Verify PMIC and charger hardware
MTK_KERNEL_POWER_OFF_CHARGING := yes
MTK_CHARGER_NEW_ARCH := yes
MTK_PUMP_EXPRESS_PLUS_SUPPORT := no
MTK_CHARGER_INTERFACE := yes
MTK_MT6370_PMU_CHARGER_SUPPORT := yes
MTK_MT6370_PMU_BLED_SUPPORT := yes

DEFINES += MTK_MT6370_PMU

# System Memory Interface
MTK_SMI_SUPPORT := yes

# Display
LCM_WIDTH := 720
LCM_HEIGHT := 1612
MTK_LCM_PHYSICAL_ROTATION := 0

# The board driver probes both stock panel IDs.
CUSTOM_LK_LCM ?= fogorow_dsi

ifeq ($(strip $(CUSTOM_LK_LCM)),)
$(error Set CUSTOM_LK_LCM to the verified fogorow panel driver under dev/lcm)
endif
ifneq ($(filter dummy,$(CUSTOM_LK_LCM)),)
$(error The dummy LCM driver does not support a fogorow panel)
endif
FOGOROW_MISSING_LCM := $(foreach driver,$(CUSTOM_LK_LCM),$(if $(wildcard dev/lcm/$(driver)/$(driver).c),,$(driver)))
ifneq ($(strip $(FOGOROW_MISSING_LCM)),)
$(error Missing fogorow LK panel source for: $(strip $(FOGOROW_MISSING_LCM)))
endif

# Boot logo
BOOT_LOGO := fogorow

# Security
MTK_SECURITY_SW_SUPPORT := yes
MTK_VERIFIED_BOOT_SUPPORT := no
MTK_SEC_FASTBOOT_UNLOCK_SUPPORT := yes
MTK_AVB20_SUPPORT := yes
MTK_DM_VERITY_OFF := no
MTK_SMC_ID_MGMT := yes

# A/B partition support
MTK_AB_OTA_UPDATER := yes

# Trusted Execution Environment
# TODO: Verify against stock firmware
MTK_GOOGLE_TRUSTY_SUPPORT := no

# System Power Management
SPM_FW_USE_PARTITION := yes

# TinySys
MTK_TINYSYS_SCP_SUPPORT := yes
MTK_TINYSYS_SSPM_SUPPORT := yes

# Video Processing Unit
MTK_VPU_SUPPORT := no

# Modem
MTK_PROTOCOL1_RAT_CONFIG := C/Lf/Lt/W/T/G
MTK_DYNAMIC_CCB_BUFFER_GEAR_ID :=

# USB
CUSTOM_LK_USB_UNIQUE_SERIAL := no

# Development stage
DEVELOP_STAGE := SB

# Debugging
DEBUG := 2
DEFINES += WITH_DEBUG_UART=1

#DEFINES += WITH_DEBUG_DCC=1
#DEFINES += WITH_DEBUG_FBCON=1
