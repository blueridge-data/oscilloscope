#include "scope_ui.h"
#include "scope_config.h"
#include "scope_sampler.h"
#include "scope_trace.h"

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>
#include <lvgl.h>

LOG_MODULE_REGISTER(scope_ui);

static const struct device *const display =
	DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
static lv_obj_t *voltage_label;

static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
			    lv_align_t align, lv_coord_t x, lv_coord_t y)
{
	lv_obj_t *label = lv_label_create(parent);
	lv_label_set_text(label, text);
	lv_obj_set_style_text_font(label, &lv_font_unscii_8, 0);
	lv_obj_set_style_text_color(label, lv_color_white(), 0);
	lv_obj_align(label, align, x, y);
	return label;
}

static void create_chart(lv_obj_t *parent)
{
	lv_obj_t *chart = lv_chart_create(parent);
	/* Reserve a header, voltage scale, and footer on the 320 x 240 TFT. */
	lv_obj_set_size(chart, 286, 192);
	lv_obj_align(chart, LV_ALIGN_TOP_LEFT, 32, 18);
	lv_obj_clear_flag(chart, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_set_style_pad_all(chart, 0, LV_PART_MAIN);
	lv_obj_set_style_radius(chart, 0, LV_PART_MAIN);
	lv_obj_set_style_bg_color(chart, lv_color_black(), LV_PART_MAIN);
	lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, LV_PART_MAIN);
	lv_obj_set_style_border_width(chart, 1, LV_PART_MAIN);
	lv_obj_set_style_border_color(chart, lv_color_hex(0x008040), LV_PART_MAIN);
	lv_obj_set_style_line_color(chart, lv_color_hex(0x004020), LV_PART_MAIN);
	lv_obj_set_style_line_width(chart, 1, LV_PART_MAIN);
	/* LVGL connects adjacent samples with solid, overlapping line segments. */
	lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
	lv_obj_set_style_line_opa(chart, LV_OPA_COVER, LV_PART_ITEMS);
	lv_obj_set_style_line_dash_width(chart, 0, LV_PART_ITEMS);
	lv_obj_set_style_line_dash_gap(chart, 0, LV_PART_ITEMS);
	lv_obj_set_style_line_rounded(chart, true, LV_PART_ITEMS);
	/* Hide sample markers so only the connected waveform is visible. */
	lv_obj_set_style_size(chart, 0, LV_PART_INDICATOR);
	lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
	lv_chart_set_point_count(chart, POINT_COUNT);
	lv_chart_set_update_mode(chart, LV_CHART_UPDATE_MODE_SHIFT);
	lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, VOLTAGE_MAX_MV);
	lv_chart_set_div_line_count(chart, 4, 11);
	scope_trace_init(chart);
}

static lv_obj_t *create_screen(void)
{
	lv_obj_t *screen = lv_scr_act();
	lv_obj_set_style_bg_color(screen, lv_color_black(), 0);
	lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
	lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

	make_label(screen, "O-SCOPE", LV_ALIGN_TOP_LEFT, 2, 2);
	make_label(screen, "0-3.3 V", LV_ALIGN_TOP_RIGHT, -2, 2);
	make_label(screen, "3.3", LV_ALIGN_TOP_LEFT, 2, 20);
	make_label(screen, "0 V", LV_ALIGN_BOTTOM_LEFT, 2, -26);

	create_chart(screen);

	lv_obj_t *time_label = make_label(screen, "", LV_ALIGN_BOTTOM_LEFT, 2, -3);
	lv_label_set_text_fmt(time_label, "%d ms  %d ms/div", TIME_SPAN_MS,
			     TIME_SPAN_MS / 10);
	lv_obj_t *readout = make_label(screen, "-- mV",
					    LV_ALIGN_BOTTOM_RIGHT, -2, -3);
	lv_obj_set_style_text_color(readout, lv_color_hex(0xFFFF00), 0);
	return readout;
}

int scope_ui_init(void)
{
	if (!device_is_ready(display)) {
		return -ENODEV;
	}
	voltage_label = create_screen();
	scope_ui_render();
	int err = display_blanking_off(display);
	if (err != 0) {
		LOG_WRN("Display blanking control failed (%d)", err);
	}
	return 0;
}

void scope_ui_append(int32_t millivolts)
{
	scope_trace_append(millivolts);
	/* Interpolation changes the line, not the latest measured readout. */
	if (millivolts != SCOPE_SAMPLE_MISSING) {
		lv_label_set_text_fmt(voltage_label, "%d mV", (int)millivolts);
	}
}

void scope_ui_reset(void)
{
	scope_trace_reset();
	lv_label_set_text(voltage_label, "OVERRUN");
}

void scope_ui_render(void)
{
	lv_timer_handler();
}
