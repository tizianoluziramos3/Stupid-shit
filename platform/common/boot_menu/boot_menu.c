/* Copyright Statement:
*
* This software/firmware and related documentation ("MediaTek Software") are
* protected under relevant copyright laws. The information contained herein
* is confidential and proprietary to MediaTek Inc. and/or its licensors.
* Without the prior written permission of MediaTek inc. and/or its licensors,
* any reproduction, modification, use or disclosure of MediaTek Software,
* and information contained herein, in whole or in part, shall be strictly prohibited.
*/
/* MediaTek Inc. (C) 2019. All rights reserved.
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

*
* The following software/firmware and/or related documentation ("MediaTek Software")
* have been modified by MediaTek Inc. All revisions are subject to any receiver\'s
* applicable license agreements with MediaTek Inc.
*/

/*This file implements MTK boot menu.*/

#include <compiler.h>
#include <debug.h>
#include <err.h>
#include <platform/mt_typedefs.h>
#include <platform/boot_mode.h>
#include <platform/mtk_key.h>
#include <platform/mt_gpt.h>
#include <string.h>
#include <sys/types.h>
#include <target/cust_key.h>
#include <video.h>

#ifdef MTK_DROIDBOOT_SUPPORT
#include <droidboot_platforms/lk/common_mtk/src/lk_mtk_common.h>
#endif

void boot_menu_select(void)
{
#ifdef MTK_DROIDBOOT_SUPPORT
	g_boot_mode = droidboot_mtk_show_boot_mode_menu();
#else
	static const char *const labels[] = {"Normal", "Recovery", "Fastboot"};
	static const BOOTMODE modes[] = {NORMAL_BOOT, RECOVERY_BOOT, FASTBOOT};
	unsigned int selection = 0;
	bool select_held = true;
	bool confirm_held = true;
	ulong begin = get_timer(0);

	video_printf("Vol+: next   Vol-: select\n");
	video_printf("> %s\n", labels[selection]);
	while (get_timer(begin) < 10000) {
		bool select = mtk_detect_key(MT65XX_MENU_SELECT_KEY);
		bool confirm = mtk_detect_key(MT65XX_MENU_OK_KEY);

		if (confirm && !confirm_held) {
			g_boot_mode = modes[selection];
			return;
		}
		if (select && !select_held) {
			selection = (selection + 1) % countof(modes);
			video_printf("> %s\n", labels[selection]);
			begin = get_timer(0);
		}
		select_held = select;
		confirm_held = confirm;
		mdelay(30);
	}
	g_boot_mode = NORMAL_BOOT;
#endif
}
