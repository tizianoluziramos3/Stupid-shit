# comment out or override if you want to see the full output of each command
NOECHO ?= @

PICACHU_LIB := $(LK_TOP_DIR)/platform/$(PLATFORM)/lib/libpicachu.a

ifeq ($(HOST_OS),darwin)
MKIMAGE := ./scripts/mkimage.darwin
else
MKIMAGE := ./scripts/mkimage
endif

define check_lk_partition_size
if [ -n "$(LK_PARTITION_MAX_BYTES)" ] && [ "$$(wc -c < "$(1)")" -gt "$(LK_PARTITION_MAX_BYTES)" ]; then \
	echo "LK image exceeds the $(LK_PARTITION_MAX_BYTES)-byte partition: $(1)" >&2; exit 1; \
fi
endef

$(OUT_LK_PAYLOAD): $(OUTELF)
	@echo generating image: $@
	$(NOECHO)$(SIZE) $<
	$(NOECHO)$(OBJCOPY) -O binary "$<" "$@.tmp"
	$(NOECHO)mv "$@.tmp" "$@"

$(OUT_LK_MTK): $(OUT_LK_PAYLOAD) img_hdr_lk.cfg $(MKIMAGE)
	$(NOECHO)$(MKIMAGE) "$<" img_hdr_lk.cfg > "$@.tmp"
	$(NOECHO)mv "$@.tmp" "$@"

$(OUTBIN) $(OUTELF)-dtb.img: $(OUT_LK_MTK) $(LK_MAIN_DTB_IMAGE)
	@echo adding dtb: $@
	$(NOECHO)test -s "$(LK_MAIN_DTB_IMAGE)"
	$(NOECHO)cat "$<" "$(LK_MAIN_DTB_IMAGE)" > "$@.tmp"
	$(NOECHO)$(call check_lk_partition_size,$@.tmp)
	$(NOECHO)mv "$@.tmp" "$@"

$(OUTELF)-sign.img: $(OUTBIN)
	@echo signing image: $@
	$(NOECHO)set -eu; \
		stage=$$(mktemp -d "$(BUILDDIR)/sign.XXXXXX"); \
		trap 'rm -rf "$$stage"' EXIT; \
		cp "$<" "$$stage/lk.img"; \
		perl $(LK_TOP_DIR)/scripts/sign/SignTool.pl "$(PROJECT)" "$(PROJECT)" "$(LK_TOP_DIR)/certs" "yes" "2048" "true" "$$stage" "lk.img" "no"; \
		test -s "$$stage/lk-sign.img"; \
		$(call check_lk_partition_size,$$stage/lk-sign.img); \
		mv "$$stage/lk-sign.img" "$@"

ifeq ($(ENABLE_TRUSTZONE), 1)
$(OUTELF): $(ALLOBJS) $(LINKER_SCRIPT) $(OUTPUT_TZ_BIN)
ifeq ($(BUILD_SEC_LIB),yes)
	@echo delete old security library
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libcrypto.a
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libsec.a
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libsecplat.a
	@echo linking security library
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libcrypto.a $(CRYPTO_OBJS)
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libsec.a $(SEC_OBJS)
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libsecplat.a $(SEC_PLAT_OBJS)
endif
ifeq ($(BUILD_DEVINFO_LIB), yes)
	@echo delete old security library
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libdevinfo.a
	@echo linking security library
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libdevinfo.a $(DEVINFO_OBJS)
endif
	@echo linking $@
	$(NOECHO)$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) $(OUTPUT_TZ_BIN) $(ALLOBJS) $(LIBGCC) $(LIBSEC) $(LIBSEC_PLAT) $(wildcard $(PICACHU_LIB)) -o $@
else
$(OUTELF): $(ALLOBJS) $(LINKER_SCRIPT)
ifeq ($(BUILD_SEC_LIB),yes)
	@echo delete old security library
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libcrypto.a
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libsec.a
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libsecplat.a
	@echo linking security library
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libcrypto.a $(CRYPTO_OBJS)
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libsec.a $(SEC_OBJS)
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libsecplat.a $(SEC_PLAT_OBJS)
endif

ifeq ($(BUILD_DEVINFO_LIB), yes)
	@echo delete old security library
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libdevinfo.a
	@echo linking security library
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libdevinfo.a $(DEVINFO_OBJS)
endif

ifeq ($(BUILD_HW_CRYPTO_LIB),yes)
	@echo delete old hw crypto library
	@rm -rf $(LK_TOP_DIR)/app/mt_boot/lib/libhw_crypto.a
	@echo linking hw crypto library
	@ar cq $(LK_TOP_DIR)/app/mt_boot/lib/libhw_crypto.a $(HW_CRYPTO_OBJS)
endif
	@echo linking $@
	$(NOECHO)$(LD) $(LDFLAGS) -T $(LINKER_SCRIPT) $(ALLOBJS) $(LIBGCC) $(LIBSEC) $(LIBSEC_PLAT) $(LIBHW_CRYPTO) $(wildcard $(PICACHU_LIB)) -o $@
endif

$(OUTELF).sym: $(OUTELF)
	@echo generating symbols: $@
	$(NOECHO)$(OBJDUMP) -t $< | $(CPPFILT) > $@

$(OUTELF).lst: $(OUTELF)
	@echo generating listing: $@
	$(NOECHO)$(OBJDUMP) -Mreg-names-raw -d $< | $(CPPFILT) > $@

$(OUTELF).debug.lst: $(OUTELF)
	@echo generating listing: $@
	$(NOECHO)$(OBJDUMP) -Mreg-names-raw -S $< | $(CPPFILT) > $@

$(OUTELF).size: $(OUTELF)
	@echo generating size map: $@
	$(NOECHO)$(NM) -S --size-sort $< > $@

ifeq ($(ENABLE_TRUSTZONE), 1)
$(OUTPUT_TZ_BIN): $(INPUT_TZ_BIN)
	@echo generating TZ output from TZ input
	$(NOECHO)$(OBJCOPY) -I binary -B arm -O elf32-littlearm $(INPUT_TZ_BIN) $(OUTPUT_TZ_BIN)
endif

include arch/$(ARCH)/compile.mk

