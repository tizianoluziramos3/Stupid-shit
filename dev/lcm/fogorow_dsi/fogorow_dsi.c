#include <debug.h>
#include <string.h>
#include <platform/mt_gpio.h>
#include <platform/mt_i2c.h>
#include "lcm_drv.h"

/* GPIOs, panel IDs and DSI sequences from the p325a UTAS34.82-106-3
 * lk.img and dtbo.img shipped for fogorow.
 */
enum {
	PANEL_VDDIO = 12,
	PANEL_BIAS_POS = 20,
	PANEL_BACKLIGHT = 37,
	PANEL_RESET = 45,
	PANEL_BIAS_NEG = 151,
	PANEL_DELAY = 0xfffc,
};

struct panel_command {
	unsigned int command;
	unsigned char count;
	unsigned char params[12];
};

static LCM_UTIL_FUNCS lcm_util;
static bool bias_enabled;

static struct panel_command boe_init_commands[] = {
	{0xff, 3, {0x98, 0x83, 0x00}},
	{0x35, 1, {0x00}},
	{0x51, 2, {0x00, 0x00}},
	{0x53, 1, {0x2c}},
	{0x11, 0, {0}},
	{PANEL_DELAY, 80, {0}},
	{0x29, 0, {0}},
	{PANEL_DELAY, 20, {0}},
};

static struct panel_command djin_init_commands[] = {
	{0x00, 1, {0x00}},
	{0xff, 3, {0x80, 0x57, 0x01}},
	{0x00, 1, {0x80}},
	{0xff, 2, {0x80, 0x57}},
	{0x00, 1, {0x90}},
	{0xe9, 1, {0x10}},
	{0x00, 1, {0x80}},
	{0xca, 12, {0xe8, 0xd5, 0xc4, 0xb7, 0xad, 0xa3, 0x9c, 0x96, 0x90, 0x8b, 0x87, 0x83}},
	{0x00, 1, {0x90}},
	{0xca, 9, {0xfd, 0xff, 0xea, 0xfc, 0xff, 0xcc, 0xfa, 0xff, 0x66}},
	{0x00, 1, {0xb0}},
	{0xca, 3, {0x01, 0x01, 0x0c}},
	{0x00, 1, {0xb5}},
	{0xca, 1, {0x04}},
	{0x00, 1, {0xa0}},
	{0xca, 3, {0x04, 0x04, 0x04}},
	{0x51, 2, {0x00, 0x00}},
	{0x53, 1, {0x2c}},
	{0x55, 1, {0x00}},
	{0x35, 1, {0x00}},
	{0x11, 0, {0}},
	{PANEL_DELAY, 90, {0}},
	{0x29, 0, {0}},
	{PANEL_DELAY, 5, {0}},
};

static struct panel_command boe_suspend_commands[] = {
	{PANEL_DELAY, 2, {0}},
	{0x28, 0, {0}},
	{PANEL_DELAY, 40, {0}},
	{0x10, 0, {0}},
	{PANEL_DELAY, 100, {0}},
};

static struct panel_command djin_suspend_commands[] = {
	{0x28, 0, {0}},
	{PANEL_DELAY, 20, {0}},
	{0x10, 0, {0}},
	{PANEL_DELAY, 120, {0}},
	{0x00, 1, {0x00}},
	{0xf7, 4, {0x5a, 0xa5, 0x95, 0x27}},
	{PANEL_DELAY, 3, {0}},
};

static void set_util_funcs(const LCM_UTIL_FUNCS *util)
{
	memcpy(&lcm_util, util, sizeof(lcm_util));
}

static void panel_gpio(unsigned int pin, unsigned int value)
{
	pin |= 0x80000000;
	mt_set_gpio_mode(pin, GPIO_MODE_00);
	mt_set_gpio_dir(pin, GPIO_DIR_OUT);
	mt_set_gpio_out(pin, value);
}

static void send_commands(struct panel_command *table, unsigned int count)
{
	unsigned int i;

	for (i = 0; i < count; i++) {
		if (table[i].command == PANEL_DELAY) {
			if (table[i].count < 11)
				lcm_util.udelay(table[i].count * 1000);
			else
				lcm_util.mdelay(table[i].count);
		} else {
			lcm_util.dsi_set_cmdq_V2(table[i].command, table[i].count, table[i].params, 1);
			if (table[i].count > 1)
				lcm_util.mdelay(1);
		}
	}
}

static void power_on(unsigned int rail_delay)
{
	struct mt_i2c_t bias = {.id = I2C0, .addr = 0x3e, .mode = ST_MODE, .speed = 100};
	unsigned char write_data[] = {0x00, 0x14};
	int status;

	if (bias_enabled)
		return;

	status = i2c_write(&bias, write_data, sizeof(write_data));
	lcm_util.mdelay(2);
	write_data[0] = 0x01;
	status |= i2c_write(&bias, write_data, sizeof(write_data));
	lcm_util.mdelay(2);
	if (status) {
		dprintf(CRITICAL, "[LCM] fogorow: failed to program LCD bias\n");
		return;
	}

	panel_gpio(PANEL_VDDIO, 1);
	lcm_util.mdelay(rail_delay);
	panel_gpio(PANEL_BIAS_POS, 1);
	lcm_util.mdelay(rail_delay == 1 ? 2 : rail_delay);
	panel_gpio(PANEL_BIAS_NEG, 1);
	lcm_util.mdelay(5);
	bias_enabled = true;
}

static void boe_power_on(void) { power_on(1); }
static void djin_power_on(void) { power_on(5); }

static void power_off(unsigned int bias_delay, unsigned int vddio_delay)
{
	panel_gpio(PANEL_RESET, 0);
	lcm_util.mdelay(10);
	panel_gpio(PANEL_BIAS_NEG, 0);
	lcm_util.mdelay(bias_delay);
	panel_gpio(PANEL_BIAS_POS, 0);
	lcm_util.mdelay(vddio_delay);
	panel_gpio(PANEL_VDDIO, 0);
	bias_enabled = false;
}

static void reset_panel(unsigned int high_delay, unsigned int low_delay, unsigned int ready_delay)
{
	panel_gpio(PANEL_RESET, 1);
	lcm_util.mdelay(high_delay);
	panel_gpio(PANEL_RESET, 0);
	lcm_util.mdelay(low_delay);
	panel_gpio(PANEL_RESET, 1);
	lcm_util.mdelay(ready_delay);
}

static unsigned int compare_id(unsigned char expected)
{
	unsigned int max_return_packet = 0x00013700;
	unsigned char id = 0;

	if (!bias_enabled)
		return 0;
	reset_panel(10, 5, 30);
	lcm_util.dsi_set_cmdq(&max_return_packet, 1, 1);
	return lcm_util.dsi_dcs_read_lcm_reg_v2(0xa1, &id, 1) == 1 && id == expected;
}

static unsigned int boe_compare_id(void) { return compare_id(0x02); }
static unsigned int djin_compare_id(void) { return compare_id(0x0d); }

static void get_params(LCM_PARAMS *params, bool boe)
{
	memset(params, 0, sizeof(*params));
	params->type = LCM_TYPE_DSI;
	params->width = 720;
	params->height = 1612;
	params->dsi.mode = SYNC_PULSE_VDO_MODE;
	params->dsi.LANE_NUM = LCM_FOUR_LANE;
	params->dsi.data_format.format = LCM_DSI_FORMAT_RGB888;
	params->dsi.PS = LCM_PACKED_PS_24BIT_RGB888;
	params->dsi.packet_size = 256;
	params->dsi.vertical_sync_active = boe ? 2 : 6;
	params->dsi.vertical_backporch = boe ? 30 : 28;
	params->dsi.vertical_frontporch = boe ? 1370 : 1274;
	params->dsi.vertical_active_line = 1612;
	params->dsi.horizontal_sync_active = boe ? 8 : 6;
	params->dsi.horizontal_backporch = boe ? 12 : 24;
	params->dsi.horizontal_frontporch = boe ? 20 : 36;
	params->dsi.horizontal_active_pixel = 720;
	params->dsi.PLL_CLOCK = 454;
	params->dsi.esd_check_enable = 1;
	params->dsi.customization_esd_check_enable = 1;
	params->dsi.lcm_esd_check_table[0].cmd = 0x0a;
	params->dsi.lcm_esd_check_table[0].count = 1;
	params->dsi.lcm_esd_check_table[0].para_list[0] = 0x9c;
}

static void boe_get_params(LCM_PARAMS *params) { get_params(params, true); }
static void djin_get_params(LCM_PARAMS *params) { get_params(params, false); }

static void boe_init(void)
{
	if (!bias_enabled)
		return;
	reset_panel(5, 5, 0);
	panel_gpio(PANEL_BACKLIGHT, 0);
	lcm_util.mdelay(10);
	send_commands(boe_init_commands, countof(boe_init_commands));
}

static void djin_init(void)
{
	if (!bias_enabled)
		return;
	reset_panel(5, 2, 15);
	panel_gpio(PANEL_BACKLIGHT, 0);
	send_commands(djin_init_commands, countof(djin_init_commands));
}

static void set_backlight(unsigned int level)
{
	unsigned char value = level > 255 ? 255 : level;

	if (!bias_enabled)
		return;
	lcm_util.dsi_set_cmdq_V2(0x51, 1, &value, 1);
	panel_gpio(PANEL_BACKLIGHT, value != 0);
}

static void boe_suspend(void)
{
	set_backlight(0);
	send_commands(boe_suspend_commands, countof(boe_suspend_commands));
	power_off(2, 3);
}

static void djin_suspend(void)
{
	set_backlight(0);
	send_commands(djin_suspend_commands, countof(djin_suspend_commands));
	power_off(5, 5);
}

LCM_DRIVER ili9883c_dsi_vdo_boe = {
	.name = "ili9883c_dsi_vdo_boe",
	.set_util_funcs = set_util_funcs,
	.get_params = boe_get_params,
	.init_power = boe_power_on,
	.resume_power = boe_power_on,
	.compare_id = boe_compare_id,
	.init = boe_init,
	.suspend = boe_suspend,
	.resume = boe_init,
	.set_backlight = set_backlight,
};

LCM_DRIVER ft8057s_dsi_vdo_djin = {
	.name = "ft8057s_dsi_vdo_djin",
	.set_util_funcs = set_util_funcs,
	.get_params = djin_get_params,
	.init_power = djin_power_on,
	.resume_power = djin_power_on,
	.compare_id = djin_compare_id,
	.init = djin_init,
	.suspend = djin_suspend,
	.resume = djin_init,
	.set_backlight = set_backlight,
};
