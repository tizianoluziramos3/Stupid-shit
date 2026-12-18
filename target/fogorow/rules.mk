# Motorola Moto G24 / G24 Power (fogorow)
LOCAL_DIR := $(GET_LOCAL_DIR)

# Platform
PLATFORM := mt6768
MACH_TYPE := mt6768
DUMMY_AP := no

DEFINES += BUILD_LK
# Retain original BSP partition-header behavior; exact stock flag unverified.
DEFINES += SKIP_MTK_PARTITION_HEADER_CHECK \
           MTK_GPT_SCHEME_SUPPORT

MODULES += \
    dev/keys \
    lib/ptable \
    dev/lcm

# fogorow uses eMMC; NAND modes from the generic BSP do not apply.
ifneq ($(filter yes,$(MTK_MLC_NAND_SUPPORT) $(MTK_TLC_NAND_SUPPORT)),)
$(error NAND storage modes are not supported for fogorow)
endif

# Memory: verified in the binary mapping table at file offsets
# 0xCE670..0xCE69F and the Thumb-2 reservation function at 0x4C4279B0.
# LK RAM: [0x4C400000, 0x4C800000)
# Download/scratch: [0x4E000000, 0x56000000)
MEMBASE      := 0x4C400000
MEMSIZE      := 0x00400000
SCRATCH_ADDR := 0x4E000000
SCRATCH_SIZE := 0x08000000

# Stock image contains FDT, Fastboot, profiling, DLPT and USB2JTAG code.
# Exact preprocessor settings and remaining BSP features are not recoverable
# solely from these strings; retain the reference BSP configuration.
HAVE_CACHE_PL310 := no
MTK_LM_MODE := yes
MTK_FASTBOOT_SUPPORT := yes
LK_PROFILING := yes
DEVICE_TREE_SUPPORT := yes
MTK_DLPT_SUPPORT := yes
MTK_USB2JTAG_SUPPORT := yes

DEFINES += \
    MEMBASE=$(MEMBASE) \
    MEMSIZE=$(MEMSIZE) \
    SCRATCH_ADDR=$(SCRATCH_ADDR) \
    SCRATCH_SIZE=$(SCRATCH_SIZE) \
    KERNEL_DECOMPRESS_SIZE=LK_KERNEL_64_MAX_SIZE

ifeq ($(HAVE_CACHE_PL310),yes)
DEFINES += HAVE_CACHE_PL310
endif

ifeq ($(MTK_LM_MODE),yes)
DEFINES += MTK_LM_MODE
endif

ifeq ($(DEVICE_TREE_SUPPORT),yes)
DEFINES += DEVICE_TREE_SUPPORT
endif

ifeq ($(MTK_FASTBOOT_SUPPORT),yes)
DEFINES += MTK_FASTBOOT_SUPPORT
endif

ifeq ($(LK_PROFILING),yes)
DEFINES += LK_PROFILING
endif

ifeq ($(MTK_DLPT_SUPPORT),yes)
DEFINES += MTK_DLPT_SUPPORT
endif

INCLUDES += \
    -I$(LOCAL_DIR)/include \
    -I$(LOCAL_DIR)/include/target \
    -I$(LOCAL_DIR)/inc

OBJS += \
    $(LOCAL_DIR)/init.o \
    $(LOCAL_DIR)/cust_display.o \
    $(LOCAL_DIR)/cust_leds.o \
    $(LOCAL_DIR)/power_off.o \
    $(LOCAL_DIR)/fastboot_oem_commands.o
