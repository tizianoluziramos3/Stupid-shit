/* Copyright Statement:
 *
 * This software/firmware and related documentation ("MediaTek Software") are
 * protected under relevant copyright laws. The information contained herein
 * is confidential and proprietary to MediaTek Inc. and/or its licensors.
 * Without the prior written permission of MediaTek inc. and/or its licensors,
 * any reproduction, modification, use or disclosure of MediaTek Software,
 * and information contained herein, in whole or in part, shall be strictly prohibited.
 */
/* MediaTek Inc. (C) 2015. All rights reserved.
 *
 * BY OPENING THIS FILE, RECEIVER HEREBY UNEQUIVOCALLY ACKNOWLEDGES AND AGREES
 * THAT THE SOFTWARE/FIRMWARE AND ITS DOCUMENTATIONS ("MEDIATEK SOFTWARE")
 * RECEIVED FROM MEDIATEK AND/OR ITS REPRESENTATIVES ARE PROVIDED TO RECEIVER ON
 * AN "AS-IS" BASIS ONLY. MEDIATEK EXPRESSLY DISCLAIMS ANY AND ALL WARRANTIES,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE OR NONINFRINGEMENT.
 * NEITHER DOES MEDIATEK PROVIDE ANY WARRANTY WHATSOEVER WITH RESPECT TO THE
 * SOFTWARE OF ANY THIRD PARTY WHICH MAY BE USED BY, INCORPORATED IN, OR
 * SUPPLIED WITH THE MEDIATEK SOFTWARE, AND RECEIVER AGREES TO LOOK ONLY TO SUCH
 * THIRD PARTY FOR ANY WARRANTY CLAIM RELATING THERETO. RECEIVER EXPRESSLY ACKNOWLEDGES
 * THAT IT IS RECEIVER'S SOLE RESPONSIBILITY TO OBTAIN FROM ANY THIRD PARTY ALL PROPER LICENSES
 * CONTAINED IN MEDIATEK SOFTWARE. MEDIATEK SHALL ALSO NOT BE RESPONSIBLE FOR ANY MEDIATEK
 * SOFTWARE RELEASES MADE TO RECEIVER'S SPECIFICATION OR TO CONFORM TO A PARTICULAR
 * STANDARD OR OPEN FORUM. RECEIVER'S SOLE AND EXCLUSIVE REMEDY AND MEDIATEK'S ENTIRE AND
 * CUMULATIVE LIABILITY WITH RESPECT TO THE MEDIATEK SOFTWARE RELEASED HEREUNDER WILL BE,
 * AT MEDIATEK'S OPTION, TO REVISE OR REPLACE THE MEDIATEK SOFTWARE AT ISSUE,
 * OR REFUND ANY SOFTWARE LICENSE FEES OR SERVICE CHARGE PAID BY RECEIVER TO
 * MEDIATEK FOR SUCH MEDIATEK SOFTWARE AT ISSUE.
 */

#include <string.h>
#include <stdlib.h>
#include <pal_typedefs.h>
#include <pal_log.h>
#include <pal_assert.h>

#include <load_vfy_boot.h>
#include <boot_info.h>
#include <bootimg.h>
#include <boot_opt.h>
#include <img_workbuf.h>
#include <memory_layout.h>
#include <platform/boot_mode.h>
#include <part_interface.h>
#include <mkimg.h>
#include <odm_mdtbo.h>
#include <ufdt_overlay.h>
#include <platform/errno.h>
#include <mt_boot.h>
#include <target.h>

static struct boot_info g_boot_info;
static const uint8_t *vendor_ramdisk;
static const uint8_t *init_boot_ramdisk;
static const uint8_t *vendor_bootconfig;
static uint32_t vendor_bootconfig_size;
static bool vendor_bootconfig_has_trailer;

#define BOOTCONFIG_MAGIC "#BOOTCONFIG\n"
#define BOOTCONFIG_MAGIC_SIZE (sizeof(BOOTCONFIG_MAGIC) - 1)
#define BOOTCONFIG_TRAILER_SIZE (2 * sizeof(uint32_t) + BOOTCONFIG_MAGIC_SIZE)

/* get ramdisk image address when it's loaded */
static uint32_t get_bootimg_ramdisk_load_addr(void)
{
	int32_t kernel_sz = 0;
	uint32_t ramdisk_addr = 0;

	PAL_ASSERT(g_boot_info.hdr_loaded);
	PAL_ASSERT(g_boot_info.img_loaded);

	kernel_sz = get_kernel_sz();
	if (kernel_sz == 0)
		return 0;

	ramdisk_addr = g_boot_info.bootimg_load_addr + g_boot_info.page_sz +
			(uint32_t)kernel_sz;

	if (g_boot_info.kernel_with_mkimg_hdr)
		ramdisk_addr -= MKIMG_HDR_SZ;

	return (uint32_t)ramdisk_addr;
}

int relocate_ramdisk(uint32_t *ramdisk_addr, uint32_t *ramdisk_real_sz)
{
	uint32_t ramdisk_load_addr = get_bootimg_ramdisk_load_addr();
	uint32_t vendor_size = g_boot_info.vendorboot_ramdisk_sz;
	uint32_t generic_size = g_boot_info.bootimg_ramdisk_sz;
	uint8_t *dest = (uint8_t *)g_boot_info.ramdisk_addr;
	const void *generic_ramdisk = init_boot_ramdisk ? init_boot_ramdisk : (const void *)ramdisk_load_addr;

	switch (g_boot_info.bootimg_hdr_version){
	case BOOT_HEADER_VERSION_FOUR:
	case BOOT_HEADER_VERSION_THREE:
		if (!dest || !vendor_ramdisk || (generic_size && !generic_ramdisk))
			return -EINVAL;
		if (vendor_size)
			memcpy(dest, vendor_ramdisk, vendor_size);
		if (generic_size)
			memcpy(dest + vendor_size, generic_ramdisk, generic_size);
		*ramdisk_real_sz = vendor_size + generic_size;
		if (vendor_bootconfig_size) {
			uint8_t *bootconfig = dest + *ramdisk_real_sz;

			memcpy(bootconfig, vendor_bootconfig, vendor_bootconfig_size);
			*ramdisk_real_sz += vendor_bootconfig_size;
			if (!vendor_bootconfig_has_trailer) {
				uint32_t padded_size = ROUNDUP(vendor_bootconfig_size, sizeof(uint32_t));
				uint32_t checksum = 0;
				uint32_t i;

				for (i = 0; i < vendor_bootconfig_size; i++)
					checksum += bootconfig[i];
				memset(bootconfig + vendor_bootconfig_size, 0,
					padded_size - vendor_bootconfig_size);
				memcpy(bootconfig + padded_size, &padded_size, sizeof(padded_size));
				memcpy(bootconfig + padded_size + sizeof(padded_size),
					&checksum, sizeof(checksum));
				memcpy(bootconfig + padded_size + 2 * sizeof(uint32_t),
					BOOTCONFIG_MAGIC, BOOTCONFIG_MAGIC_SIZE);
				*ramdisk_real_sz += padded_size - vendor_bootconfig_size + BOOTCONFIG_TRAILER_SIZE;
			}
			cmdline_append("bootconfig");
		}
		break;
	case BOOT_HEADER_VERSION_TWO:
	case BOOT_HEADER_VERSION_ONE:
	case BOOT_HEADER_VERSION_ZERO:
		PAL_ASSERT(g_boot_info.ramdisk_addr != 0);
		PAL_ASSERT(ramdisk_load_addr != 0);
#if (!defined(SYSTEM_AS_ROOT) && !defined(MTK_RECOVERY_RAMDISK_SPLIT))
		PAL_ASSERT(g_boot_info.bootimg_ramdisk_sz != 0);
#endif
		*ramdisk_real_sz = generic_size;
		memcpy(dest, (const void *)ramdisk_load_addr, generic_size);
		break;
	default:
		pal_log_err("invalid boot image version\n");
		return -EINVAL;
	}
	*ramdisk_addr = g_boot_info.ramdisk_addr;
	return 0;
}

char *get_bootimg_partition_name(uint32_t bootimg_type)
{
	char *result = NULL;

	switch (bootimg_type) {
	case BOOTIMG_TYPE_RECOVERY:
#ifndef RECOVERY_AS_BOOT
#ifdef MTK_GPT_SCHEME_SUPPORT
		result = "recovery";
#else
		result = "RECOVERY";
#endif
		break;
#endif
	case BOOTIMG_TYPE_BOOT:
#ifdef MTK_GPT_SCHEME_SUPPORT
		result = "boot";
#else
		result = "BOOTIMG";
#endif
		break;
	default:
		break;
	}

	return result;
}
static int decap_dtb_from_kernel(void *bootimg_addr)
{
	unsigned int zimage_size;
	char *dtb_ptr;
	const char *dtb_sz;
	int ret = 0;
	uint32_t kernel_load_addr;
	const uint32_t fdt_magic_num = FDT_MAGIC;
	int i;

	if (!g_boot_info.hdr_loaded)
		return -2;

	if (g_is_64bit_kernel) {
		zimage_size = g_boot_info.kernel_sz;
		pal_log_info("64 bits kernel\n");
		pal_log_err("%s:boot image kernel_sz=0x%08x\n", __func__, zimage_size);
		dtb_ptr = (char *)(get_kernel_addr() + zimage_size);
		dtb_ptr -= 4;
		for (i = 0; i < (DTB_MAX_SIZE - 4); i++, dtb_ptr--) {
			/*
			  * dtb append after image.gz may not 4 byte alignment
			  */
			if (*(dtb_ptr + 3) == EXTRACT_UBYTE(fdt_magic_num, 0) &&
				*(dtb_ptr + 2) == EXTRACT_UBYTE(fdt_magic_num, 1) &&
				*(dtb_ptr + 1) == EXTRACT_UBYTE(fdt_magic_num, 2) &&
				*(dtb_ptr + 0) == EXTRACT_UBYTE(fdt_magic_num, 3)) {
				g_boot_info.dtb_load_addr = (uint32_t)dtb_ptr;
				break;
			}
		}
		if (g_boot_info.dtb_load_addr == 0) {
			pal_log_err("Can't find main device tree!\n");
			ret = -1;
			goto fail;
		}
		dtb_sz = dtb_ptr + 4;
		g_boot_info.dtb_img_size = (uint32_t)(*(dtb_sz) << 24) + (uint32_t)(*(dtb_sz + 1) << 16) +
					(uint32_t)(*(dtb_sz + 2) << 8) + (uint32_t)(*(dtb_sz + 3));
		zimage_size -= g_boot_info.dtb_img_size;
		g_boot_info.kernel_sz = zimage_size;
		pal_log_err("%s:zimage_size=0x%08x, g_boot_info.dtb_img_size=0x%08x\n", __func__,
				zimage_size, g_boot_info.dtb_img_size);
	} else {
		kernel_load_addr = get_kernel_addr();
		zimage_size = *(uint32_t *)((uint32_t)kernel_load_addr + 0x2c) -
			  *(uint32_t *)((uint32_t)kernel_load_addr + 0x28);
		g_boot_info.kernel_sz = zimage_size;
		dtb_ptr = (char *)(get_kernel_addr() + zimage_size);
		g_boot_info.dtb_load_addr = (uint32_t)dtb_ptr;
		/* It is not sure zImage is four byte alignment */
		if (!(*(dtb_ptr + 3) == EXTRACT_UBYTE(fdt_magic_num, 0) &&
			*(dtb_ptr + 2) == EXTRACT_UBYTE(fdt_magic_num, 1) &&
			*(dtb_ptr + 1) == EXTRACT_UBYTE(fdt_magic_num, 2) &&
			*(dtb_ptr + 0) == EXTRACT_UBYTE(fdt_magic_num, 3))) {
				pal_log_err("Can't find main device tree!\n");
				ret = -1;
				goto fail;
			}
			dtb_sz = dtb_ptr + 4;
			g_boot_info.dtb_img_size = (uint32_t)(*(dtb_sz) << 24) + (uint32_t)(*(dtb_sz + 1) << 16) +
						(uint32_t)(*(dtb_sz + 2) << 8) + (uint32_t)(*(dtb_sz + 3));
		pal_log_err("%s:zimage_size=0x%08x, g_boot_info.dtb_img_size=0x%08x\n", __func__,
				zimage_size, g_boot_info.dtb_img_size);
	}
fail:
	return ret;
}
static int decap_dtb_from_bootimg(void *bootimg_addr)
{
	char *dtb_ptr;
	int ret = 0;

	if (!g_boot_info.hdr_loaded)
		return -2;

	dtb_ptr = (char *)(bootimg_addr + g_boot_info.page_sz
				+ ROUNDUP(g_boot_info.kernel_sz, g_boot_info.page_sz)
				+ ROUNDUP(g_boot_info.bootimg_ramdisk_sz, g_boot_info.page_sz)
				+ ROUNDUP(g_boot_info.second_sz, g_boot_info.page_sz)
				+ ROUNDUP(g_boot_info.recovery_dtbo_size, g_boot_info.page_sz));
	if (g_boot_info.dtb_img_size == 0) {
		pal_log_err("can't find v2 dtb\n");
		ret = -1;
		goto fail;
	}
	/* Check dtb format comes with mkdtimg (table_header+table_entry+fdt_body) */
	if (DT_TABLE_MAGIC == fdt_magic(dtb_ptr))
	{
		struct dt_table_header *dt_tbl_hdr = (struct dt_table_header *)dtb_ptr;
		uint32_t dt_entry_count = fdt32_to_cpu(dt_tbl_hdr->dt_entry_count);
		g_boot_info.dtb_load_addr = (uint32_t)dtb_ptr + sizeof(struct dt_table_header)
			+ dt_entry_count * sizeof(struct dt_table_entry);
	}
	else if (FDT_MAGIC == fdt_magic(dtb_ptr))
		g_boot_info.dtb_load_addr = (uint32_t)dtb_ptr;
	else {
		pal_log_err("main dtb is not packed with valid fdt format!\n");
		ret = -2;
		goto fail;
	}
	g_boot_info.dtb_img_size = fdt_totalsize(g_boot_info.dtb_load_addr);
fail:
	return ret;
}
static int decap_dtbo_from_bootimg(void *bootimg_addr)
{
	struct dt_table_header *dt_tbl_hdr_buffer;
	uint32_t dtbo_idx;
	uint32_t dtbo_offset = 0;
	int ret = 0;

	if (!g_boot_info.hdr_loaded)
		return -2;

	/* this boot image is recovery image if recovery_dtbo_offset is not 0 */
	if (g_boot_info.recovery_dtbo_offset) {
		dt_tbl_hdr_buffer = (struct dt_table_header *)(g_boot_info.bootimg_load_addr + (uint32_t) g_boot_info.recovery_dtbo_offset);
		ret = parse_dtbo_tbl(dt_tbl_hdr_buffer, (uint32_t)get_odm_mdtbo_index(),
				&dtbo_idx,
				(uint32_t *)&(g_boot_info.dtbo_img_size), (uint32_t *)&dtbo_offset);
		if (ret == 0) {
			pal_log_err("%s dtbo_offset: %d, dtbo_size: %d\n", __func__, dtbo_offset, g_boot_info.dtbo_img_size);
			g_boot_info.dtbo_load_addr = g_boot_info.bootimg_load_addr + g_boot_info.recovery_dtbo_offset + dtbo_offset;
		} else {
			pal_log_err("parse_dtbo_tbl fail!\n");
			ret = -1;
			return ret;
		}
	}
	return ret;
}

static int decap_dtb_from_vendorbootimg(const uint8_t *dtb, uint32_t size)
{
	if (size < sizeof(struct fdt_header))
		return -EINVAL;

	if (fdt_magic(dtb) == DT_TABLE_MAGIC) {
		const struct dt_table_header *table = (const struct dt_table_header *)dtb;
		const struct dt_table_entry *entry;
		uint32_t offset = fdt32_to_cpu(table->dt_entries_offset);
		uint32_t dtb_offset, dtb_size;

		if (!fdt32_to_cpu(table->dt_entry_count) || offset % sizeof(uint32_t) ||
		    offset > size - sizeof(*entry))
			return -EINVAL;
		entry = (const struct dt_table_entry *)(dtb + offset);
		dtb_offset = fdt32_to_cpu(entry->dt_offset);
		dtb_size = fdt32_to_cpu(entry->dt_size);
		if (dtb_offset > size || dtb_size > size - dtb_offset ||
		    dtb_size < sizeof(struct fdt_header))
			return -EINVAL;
		dtb += dtb_offset;
		size = dtb_size;
	}

	if (fdt_check_header(dtb) || fdt_totalsize(dtb) < sizeof(struct fdt_header) ||
	    fdt_totalsize(dtb) > size)
		return -EINVAL;

	g_boot_info.dtb_load_addr = (uint32_t)dtb;
	g_boot_info.dtb_img_size = fdt_totalsize(dtb);
	return 0;
}

static int vendorbootimg_decap(struct vendor_boot_img_hdr_v3 *header, uint32_t size)
{
	const struct vendor_boot_img_hdr_v4 *v4 = (const struct vendor_boot_img_hdr_v4 *)header;
	const uint8_t *image = (const uint8_t *)header;
	uint64_t page_size, ramdisk_offset, dtb_offset, bootconfig_offset, ramdisk_total;
	uint32_t header_size = sizeof(*header);
	uint32_t bootconfig_size = 0;
	bool has_trailer = false;

	if (g_boot_info.bootimg_hdr_version == BOOT_HEADER_VERSION_FOUR)
		header_size = sizeof(*v4);
	if (!header || size < header_size ||
	    memcmp(header->magic, VENDOR_BOOT_MAGIC, VENDOR_BOOT_MAGIC_SIZE) ||
	    header->header_version != g_boot_info.bootimg_hdr_version ||
	    header->header_size != header_size)
		return -EINVAL;

	page_size = header->page_size;
	if (!page_size || page_size > size || (page_size & (page_size - 1)))
		return -EINVAL;
	ramdisk_offset = ROUNDUP(header_size, page_size);
	dtb_offset = ramdisk_offset + ROUNDUP(header->vendor_ramdisk_size, page_size);
	if (dtb_offset + header->dtb_size > size)
		return -EINVAL;

	bootconfig_offset = dtb_offset + ROUNDUP(header->dtb_size, page_size);
	if (header->header_version == BOOT_HEADER_VERSION_FOUR) {
		if ((uint64_t)v4->vendor_ramdisk_table_entry_num *
		    v4->vendor_ramdisk_table_entry_size != v4->vendor_ramdisk_table_size ||
		    bootconfig_offset + v4->vendor_ramdisk_table_size > size)
			return -EINVAL;
		bootconfig_offset += ROUNDUP(v4->vendor_ramdisk_table_size, page_size);
		bootconfig_size = v4->bootconfig_size;
		if (bootconfig_size && bootconfig_offset + bootconfig_size > size)
			return -EINVAL;
		if (bootconfig_size >= BOOTCONFIG_TRAILER_SIZE)
			has_trailer = !memcmp(image + bootconfig_offset + bootconfig_size -
				BOOTCONFIG_MAGIC_SIZE, BOOTCONFIG_MAGIC, BOOTCONFIG_MAGIC_SIZE);
	}

	ramdisk_total = (uint64_t)header->vendor_ramdisk_size + g_boot_info.bootimg_ramdisk_sz;
	if (bootconfig_size) {
		if (has_trailer)
			ramdisk_total += bootconfig_size;
		else
			ramdisk_total += ROUNDUP(bootconfig_size, (uint64_t)sizeof(uint32_t)) +
				BOOTCONFIG_TRAILER_SIZE;
	}
	if (ramdisk_total > LK_RAMDISK_MAX_SIZE ||
	    decap_dtb_from_vendorbootimg(image + dtb_offset, header->dtb_size))
		return -EINVAL;

	vendor_ramdisk = image + ramdisk_offset;
	vendor_bootconfig_size = bootconfig_size;
	vendor_bootconfig = bootconfig_size ? image + bootconfig_offset : NULL;
	vendor_bootconfig_has_trailer = has_trailer;
	g_boot_info.tags_addr = header->tags_addr;
	g_boot_info.page_sz = BOOT_IMAGE_HEADER_V3_PAGESIZE;
	g_boot_info.kernel_addr = header->kernel_addr;
	g_boot_info.vendorboot_ramdisk_sz = header->vendor_ramdisk_size;
	g_boot_info.ramdisk_addr = header->ramdisk_addr;
	header->cmdline[sizeof(header->cmdline) - 1] = '\0';
	platform_parse_bootopt(header->cmdline);
	return 0;
}

static int bootimg_decap(void *bootimg_addr, uint32_t work_buf_size)
{
	struct bootimg_hdr *pbootimg = bootimg_addr;
	struct boot_img_hdr_v3 *bootimg_v3_ptr = (struct boot_img_hdr_v3 *)bootimg_addr;
	struct vendor_boot_img_hdr_v3 *vendorboot_v3_ptr = (struct vendor_boot_img_hdr_v3 *)get_img_work_buf("vendor_boot");
	int ret = 0;

	if (!pbootimg) {
		pal_log_err("boot image is NULL\n");
		ret = -3;
		goto end;
	}
	if (FALSE == bootimg_hdr_valid((uint8_t *)pbootimg)) {
		pal_log_err("invalid boot image header\n");
		ret = -1;
		goto end;
	}
	g_boot_info.bootimg_hdr_version = pbootimg->header_version;
	g_boot_info.bootimg_load_addr = (uint32_t)pbootimg;
	init_boot_ramdisk = NULL;
	g_boot_info.vendorboot_ramdisk_sz = 0;
	switch (pbootimg->header_version) {
	case BOOT_HEADER_VERSION_FOUR:
	case BOOT_HEADER_VERSION_THREE:
	{
		const struct boot_img_hdr_v4 *v4 = bootimg_addr;
		uint64_t page_size = BOOT_IMAGE_HEADER_V3_PAGESIZE;
		uint32_t header_size = sizeof(*bootimg_v3_ptr);
		uint64_t image_size;

		if (pbootimg->header_version == BOOT_HEADER_VERSION_FOUR)
			header_size = sizeof(*v4);
		if (work_buf_size < header_size ||
		    bootimg_v3_ptr->header_size != header_size || !bootimg_v3_ptr->kernel_size)
			return -EINVAL;
		image_size = page_size + ROUNDUP(bootimg_v3_ptr->kernel_size, page_size)
			+ bootimg_v3_ptr->ramdisk_size;
		if (pbootimg->header_version == BOOT_HEADER_VERSION_FOUR && v4->signature_size)
			image_size = ROUNDUP(image_size, page_size) + v4->signature_size;
		if (image_size > work_buf_size)
			return -EINVAL;

		g_boot_info.kernel_sz = bootimg_v3_ptr->kernel_size;
		g_boot_info.bootimg_ramdisk_sz = bootimg_v3_ptr->ramdisk_size;
		if (pbootimg->header_version == BOOT_HEADER_VERSION_FOUR &&
		    !g_boot_info.bootimg_ramdisk_sz) {
			const struct boot_img_hdr_v4 *init = get_img_work_buf("init_boot");
			uint32_t init_size = get_img_work_buf_size("init_boot");

			if (init) {
				if (init_size < sizeof(*init) ||
				    !bootimg_hdr_valid((uint8_t *)init) ||
				    init->v3.header_version != BOOT_HEADER_VERSION_FOUR ||
				    init->v3.header_size != sizeof(*init) ||
				    init->v3.kernel_size || !init->v3.ramdisk_size)
					return -EINVAL;
				image_size = page_size + init->v3.ramdisk_size;
				if (init->signature_size)
					image_size = ROUNDUP(image_size, page_size) + init->signature_size;
				if (image_size > init_size)
					return -EINVAL;
				init_boot_ramdisk = (const uint8_t *)init + page_size;
				g_boot_info.bootimg_ramdisk_sz = init->v3.ramdisk_size;
			} else if (partition_exists("init_boot") == PART_OK) {
				return -EINVAL;
			}
		}
		g_boot_info.bootimg_os_version = bootimg_v3_ptr->os_version;
		g_boot_info.second_addr = 0;
		g_boot_info.second_sz= 0;
		if (vendorbootimg_decap(vendorboot_v3_ptr, get_img_work_buf_size("vendor_boot")) < 0) {
			pal_log_err("invalid vendorboot image header\n");
			ret = -4;
			goto end;
		}
		/* concat boot cmdline to vendor_boot cmdline */
		bootimg_v3_ptr->cmdline[sizeof(bootimg_v3_ptr->cmdline) - 1] = '\0';
		cmdline_append((const char *)vendorboot_v3_ptr->cmdline);
		cmdline_append((const char *)bootimg_v3_ptr->cmdline);
		break;
	}
	case BOOT_HEADER_VERSION_TWO:
		g_boot_info.dtb_img_size = pbootimg->dtb_size;
	case BOOT_HEADER_VERSION_ONE:
		g_boot_info.recovery_dtbo_offset = pbootimg->recovery_dtbo_offset;
		g_boot_info.recovery_dtbo_size = pbootimg->recovery_dtbo_size;
	case BOOT_HEADER_VERSION_ZERO:
		g_boot_info.tags_addr = pbootimg->tags_addr;
		g_boot_info.page_sz = pbootimg->page_sz;
		g_boot_info.kernel_sz = pbootimg->kernel_sz;
		g_boot_info.kernel_addr = pbootimg->kernel_addr;
		g_boot_info.second_addr = pbootimg->second_addr;
		g_boot_info.second_sz= pbootimg->second_sz;
		g_boot_info.ramdisk_addr = pbootimg->ramdisk_addr;
		g_boot_info.bootimg_ramdisk_sz = pbootimg->ramdisk_sz;
		g_boot_info.bootimg_os_version = pbootimg->os_version;
		/* parse cmdline */
		platform_parse_bootopt(pbootimg->cmdline);
		/* ensure commandline is terminated */
		pbootimg->cmdline[BOOTIMG_ARGS_SZ - 1] = 0;
		/* append cmdline from bootimg hdr */
		cmdline_append((const char *)pbootimg->cmdline);
		break;
	default:
		pal_log_err("invalid boot image version\n");
		ret = -2;
	}
	g_boot_info.hdr_loaded = 1;
end:
	return ret;
}
int load_bootinfo_bootimg(void *bootimg_addr)
{
	int ret = 0;
	struct bootimg_hdr boot_hdr;
	void *bootimg_ptr;
	uint32_t bootimg_size;

	bootimg_ptr = get_img_work_buf("boot");
	bootimg_size = get_img_work_buf_size("boot");

	if (!bootimg_ptr)
		bootimg_ptr = bootimg_addr;
	if ((bootimg_size && bootimg_size < sizeof(struct boot_img_hdr_v3)) ||
	    bootimg_decap(bootimg_ptr, bootimg_size))
		return -EINVAL;

	boot_hdr.kernel_addr = g_boot_info.kernel_addr;
	boot_hdr.kernel_sz = g_boot_info.kernel_sz;
	boot_hdr.ramdisk_addr = g_boot_info.ramdisk_addr;
#ifdef LK_RAMDISK_MAX_SIZE
	boot_hdr.ramdisk_sz = LK_RAMDISK_MAX_SIZE;
#else
	boot_hdr.ramdisk_sz = g_boot_info.bootimg_ramdisk_sz + g_boot_info.vendorboot_ramdisk_sz;
#endif
	boot_hdr.tags_addr = g_boot_info.tags_addr;

	if (g_boot_info.bootimg_hdr_version >= BOOT_HEADER_VERSION_THREE) {
		if (!boot_hdr.kernel_addr)
			boot_hdr.kernel_addr = g_is_64bit_kernel ? LK_KERNEL_64_BASE : LK_KERNEL_32_BASE;
		if (!boot_hdr.ramdisk_addr)
			boot_hdr.ramdisk_addr = LK_RAMDISK_BASE;
		if (!boot_hdr.tags_addr)
			boot_hdr.tags_addr = LK_DT_BASE;
	} else {
		if (!boot_hdr.kernel_addr)
#ifdef LK_DYNAMIC_KERNEL_64_MAX_SIZE
			boot_hdr.kernel_addr = KERNEL_MBLOCK_LIMIT - LK_DYNAMIC_KERNEL_64_MAX_SIZE;
#else
			boot_hdr.kernel_addr = KERNEL_MBLOCK_LIMIT - LK_KERNEL_64_MAX_SIZE;
#endif
		if (!boot_hdr.ramdisk_addr)
			boot_hdr.ramdisk_addr = KERNEL_MBLOCK_LIMIT - ROUNDUP(boot_hdr.ramdisk_sz, PAGE_SIZE);
		if (!boot_hdr.tags_addr)
			boot_hdr.tags_addr = KERNEL_MBLOCK_LIMIT - DTB_MAX_SIZE;
	}

	mboot_allocate_bootimg_from_mblock(&boot_hdr);

	g_boot_info.kernel_addr = boot_hdr.kernel_addr;
	g_boot_info.ramdisk_addr = boot_hdr.ramdisk_addr;
	g_boot_info.tags_addr = boot_hdr.tags_addr;

	setup_kernel_fdt((void *)g_boot_info.tags_addr);
	switch(g_boot_info.bootimg_hdr_version) {
	case BOOT_HEADER_VERSION_FOUR:
	case BOOT_HEADER_VERSION_THREE:
		break;
	case BOOT_HEADER_VERSION_TWO:
		ret = decap_dtb_from_bootimg((void *)g_boot_info.bootimg_load_addr);
		ret += decap_dtbo_from_bootimg((void *)g_boot_info.bootimg_load_addr);
		break;
	case BOOT_HEADER_VERSION_ONE:
		ret = decap_dtb_from_kernel((void *)g_boot_info.bootimg_load_addr);
		ret += decap_dtbo_from_bootimg((void *)g_boot_info.bootimg_load_addr);
		break;
	case BOOT_HEADER_VERSION_ZERO:
		ret = decap_dtb_from_kernel((void *)g_boot_info.bootimg_load_addr);
		break;
	}
	return ret;
}

uint32_t bootimg_hdr_valid(uint8_t *buf)
{
	if (strncmp((char *)buf, BOOTIMG_MAGIC, BOOTIMG_MAGIC_SZ) == 0)
		return 1;
	else
		return 0;
}

uint32_t mkimg_hdr_valid(uint8_t *buf)
{
	union mkimg_hdr *l_mkimg_hdr = (union mkimg_hdr *)buf;

	if (l_mkimg_hdr->info.magic == MKIMG_MAGIC)
		return 1;
	else
		return 0;
}

uint32_t load_bootimg_hdr(uint32_t bootimg_type)
{
	uint32_t ret = 0;
	char *part_name = NULL;
	unsigned long len;
	union mkimg_hdr mkimg_hdr_inst;
	struct bootimg_hdr boot_hdr;

	/* boot image header could be loaded only once */
	if (g_boot_info.hdr_loaded)
		return 0;

	part_name = get_bootimg_partition_name(bootimg_type);
	if (part_name == NULL) {
		pal_log_err("unknown boot image type: 0x%x\n", bootimg_type);
		return -1;
	}

	len = partition_read(part_name,
				(off_t)0,
				(uint8_t *)&boot_hdr,
				sizeof(boot_hdr));
	if (len != sizeof(boot_hdr)) {
		pal_log_err("boot image load fail: 0x%lu\n", len);
		return -1;
	}

	len = partition_read(part_name,
				(off_t)BOOTIMG_HDR_SZ,
				(uint8_t *)&mkimg_hdr_inst,
				sizeof(mkimg_hdr_inst.info));
	if (len != sizeof(mkimg_hdr_inst.info)) {
		pal_log_err("mkimg header load fail: 0x%lu\n", len);
		return -1;
	}

	if (FALSE == bootimg_hdr_valid((uint8_t *)&boot_hdr)) {
		pal_log_err("invalid boot image header\n");
		return -1;
	}

	if (mkimg_hdr_valid((uint8_t *)&mkimg_hdr_inst))
		g_boot_info.kernel_with_mkimg_hdr = 1;

	if (0 == ret) {
		g_boot_info.hdr_loaded = 1;
		g_boot_info.type = bootimg_type;
	}
	platform_parse_bootopt(boot_hdr.cmdline);
	return ret;
}

uint32_t get_recovery_dtbo_sz(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);

	return (uint32_t)g_boot_info.recovery_dtbo_size;
}

uint64_t get_recovery_dtbo_offset(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);

	return (uint64_t)g_boot_info.recovery_dtbo_offset;
}

uint32_t get_page_sz(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);

	return (uint32_t)g_boot_info.page_sz;
}

/* get final kernel image location (after relocation) */
uint32_t get_kernel_target_addr(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);

	return (uint32_t)g_boot_info.kernel_addr;
}

/* get kernel image address when it's loaded */
uint32_t get_kernel_addr(void)
{
	uint32_t kernel_addr = 0;

	PAL_ASSERT(g_boot_info.hdr_loaded);

	kernel_addr = g_boot_info.bootimg_load_addr + g_boot_info.page_sz;

	return (uint32_t)kernel_addr;
}

int32_t get_kernel_sz(void)
{
	uint32_t page_sz = 0;
	uint32_t kernel_sz = 0;
	int32_t out_kernel_sz = 0;

	PAL_ASSERT(g_boot_info.hdr_loaded);

	kernel_sz = g_boot_info.kernel_sz;
	page_sz = g_boot_info.page_sz;

	out_kernel_sz = (int32_t)(((kernel_sz + page_sz - 1) / page_sz) *
				page_sz);
	return out_kernel_sz;
}

uint32_t get_kernel_real_sz(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);
	return g_boot_info.kernel_sz;
}

/* get final ramdisk image location (after relocation) */
uint32_t get_ramdisk_target_addr(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);

	return (uint32_t)g_boot_info.ramdisk_addr;
}

uint32_t get_tags_addr(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);
	return (uint32_t)g_boot_info.tags_addr;
}

uint32_t get_os_version(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);
	return (uint32_t)g_boot_info.bootimg_os_version;
}

uint32_t get_header_version(void)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);
	return (uint32_t)g_boot_info.bootimg_hdr_version;
}

uint32_t get_main_dtb_size(void)
{
	if (!g_boot_info.hdr_loaded)
		pal_log_err("%s: g_boot_info.hdr_loaded is 0\n", __func__);
	return (uint32_t)g_boot_info.dtb_img_size;
}

uint32_t get_main_dtb_load_addr(void)
{
	if (!g_boot_info.hdr_loaded)
		pal_log_err("%s: g_boot_info.hdr_loaded is 0\n", __func__);
	return (uint32_t)g_boot_info.dtb_load_addr;
}

uint32_t get_dtbo_load_addr(void)
{
	return g_boot_info.dtbo_load_addr;
}

uint32_t get_dtbo_img_size(void)
{
	return g_boot_info.dtbo_img_size;
}

void set_bootimg_loaded(uint32_t addr)
{
	PAL_ASSERT(g_boot_info.hdr_loaded);

	g_boot_info.img_loaded = 1;
}

void set_recovery_dtbo_loaded(void)
{
	g_boot_info.recovery_dtbo_loaded = 1;
	return;
}

uint32_t get_recovery_dtbo_loaded(void)
{
	return (uint32_t)g_boot_info.recovery_dtbo_loaded;
}

void set_bootimg_verified(void)
{
	g_boot_info.verified = 1;
	return;
}

void set_bootimg_verify_skipped(void)
{
	g_boot_info.vfy_skipped = 1;
	return;
}

void set_dtbo_load_addr(uint32_t dtbo_load_addr)
{
	assert(dtbo_load_addr != 0);
	g_boot_info.dtbo_load_addr = dtbo_load_addr;
}

void set_dtbo_img_size(uint32_t dtbo_img_size)
{
	assert(dtbo_img_size != 0);
	g_boot_info.dtbo_img_size = dtbo_img_size;
}
void set_recovery_img_loaded(void)
{
	g_boot_info.recovery_img_loaded = 1;
}

uint32_t get_recovery_img_loaded(void)
{
	return (uint32_t)g_boot_info.recovery_img_loaded;
}

