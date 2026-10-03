#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/display.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <lvgl.h>

LOG_MODULE_REGISTER(app);

/* 500 samples/s, with 510 ms between the oldest and newest points. */
#define POINT_COUNT 256
#define SAMPLE_PERIOD_MS 2
#define DISPLAY_PERIOD_MS 20
#define VOLTAGE_MAX_MV 3300
#define TIME_SPAN_MS ((POINT_COUNT - 1) * SAMPLE_PERIOD_MS)

static const struct adc_dt_spec input =
	ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0);
static const struct device *const display =
	DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

/* The sampler never calls LVGL; the main thread owns all display objects. */
K_MSGQ_DEFINE(samples, sizeof(int32_t), POINT_COUNT * 2, 4);
K_TIMER_DEFINE(sample_timer, NULL, NULL);
K_THREAD_STACK_DEFINE(sample_stack, 1024);
static struct k_thread sample_thread;
static atomic_t lost_samples;
static lv_obj_t *chart;
static lv_chart_series_t *trace;
static bool have_voltage;
static int32_t last_voltage;
static uint32_t pending_gap;

static void append_voltage(int32_t mv)
{
	if (mv == LV_CHART_POINT_NONE) {
		/* Extend the last voltage until another measured endpoint arrives. */
		lv_chart_set_next_value(chart, trace,
				       have_voltage ? last_voltage : LV_CHART_POINT_NONE);
		if (have_voltage && pending_gap < UINT32_MAX - 1) {
			pending_gap++;
		}
		return;
	}

	if (have_voltage && pending_gap != 0) {
		/* Fill missing time slots with a straight line between measurements.
		 * Only repair points that will remain visible after the next append.
		 */
		uint32_t visible = MIN(pending_gap, POINT_COUNT - 1);
		uint16_t next = lv_chart_get_x_start_point(chart, trace);
		for (uint32_t i = 0; i < visible; i++) {
			uint32_t step = pending_gap - visible + i + 1;
			int32_t value = last_voltage +
				(int64_t)(mv - last_voltage) * step / (pending_gap + 1);
			uint16_t index = (next + POINT_COUNT - visible + i) % POINT_COUNT;
			lv_chart_set_value_by_id(chart, trace, index, value);
		}
	}
	lv_chart_set_next_value(chart, trace, mv);
	last_voltage = mv;
	have_voltage = true;
	pending_gap = 0;
}

static void enqueue_sample(int32_t value)
{
	if (k_msgq_put(&samples, &value, K_NO_WAIT) != 0) {
		atomic_set(&lost_samples, 1);
	}
}

static void sample_voltage(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
	int16_t raw = 0;
	struct adc_sequence sequence = {
		.buffer = &raw,
		.buffer_size = sizeof(raw),
	};

	int err = adc_sequence_init_dt(&input, &sequence);
	if (err != 0) {
		LOG_ERR("ADC sequence setup failed (%d)", err);
		return;
	}

	k_timer_start(&sample_timer, K_MSEC(SAMPLE_PERIOD_MS),
		      K_MSEC(SAMPLE_PERIOD_MS));
	while (1) {
		uint32_t elapsed = k_timer_status_sync(&sample_timer);
		/* Preserve missing time slots for interpolation by the display thread. */
		if (elapsed > POINT_COUNT) {
			atomic_set(&lost_samples, 1);
			elapsed = POINT_COUNT;
		}
		for (uint32_t i = 1; i < elapsed; i++) {
			enqueue_sample(LV_CHART_POINT_NONE);
		}

		err = adc_read(input.dev, &sequence);
		int32_t mv = raw;
		if (err == 0) {
			err = adc_raw_to_millivolts_dt(&input, &mv);
		}
		enqueue_sample(err == 0 ? mv : LV_CHART_POINT_NONE);
	}
}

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

	chart = lv_chart_create(screen);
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
	trace = lv_chart_add_series(chart, lv_color_hex(0x00E676),
				    LV_CHART_AXIS_PRIMARY_Y);
	lv_chart_set_all_value(chart, trace, LV_CHART_POINT_NONE);

	lv_obj_t *time_label = make_label(screen, "", LV_ALIGN_BOTTOM_LEFT, 2, -3);
	lv_label_set_text_fmt(time_label, "%d ms  %d ms/div", TIME_SPAN_MS,
			     TIME_SPAN_MS / 10);
	lv_obj_t *voltage_label = make_label(screen, "-- mV",
					    LV_ALIGN_BOTTOM_RIGHT, -2, -3);
	lv_obj_set_style_text_color(voltage_label, lv_color_hex(0xFFFF00), 0);
	return voltage_label;
}

int main(void)
{
	if (!device_is_ready(display) || !adc_is_ready_dt(&input)) {
		LOG_ERR("Display or ADC is not ready");
		return 1;
	}
	int err = adc_channel_setup_dt(&input);
	if (err != 0) {
		LOG_ERR("ADC channel setup failed (%d)", err);
		return 1;
	}

	lv_obj_t *voltage_label = create_screen();
	lv_timer_handler();
	err = display_blanking_off(display);
	if (err != 0) {
		LOG_WRN("Display blanking control failed (%d)", err);
	}
	k_thread_create(&sample_thread, sample_stack,
			K_THREAD_STACK_SIZEOF(sample_stack), sample_voltage,
			NULL, NULL, NULL, 5, 0, K_NO_WAIT);

	while (1) {
		if (atomic_set(&lost_samples, 0)) {
			/* Queue overflow breaks continuity; start a fresh trace. */
			k_msgq_purge(&samples);
			lv_chart_set_all_value(chart, trace, LV_CHART_POINT_NONE);
			have_voltage = false;
			pending_gap = 0;
			lv_label_set_text(voltage_label, "OVERRUN");
		}
		int32_t mv;
		/* Bound work per frame even if the sampler keeps producing data. */
		for (size_t i = 0; i < POINT_COUNT * 2; i++) {
			if (k_msgq_get(&samples, &mv, K_NO_WAIT) != 0) {
				break;
			}
			append_voltage(mv);
			/* Keep the readout at the latest measured voltage. */
			if (mv != LV_CHART_POINT_NONE) {
				lv_label_set_text_fmt(voltage_label, "%d mV", (int)mv);
			}
		}
		lv_timer_handler();
		k_sleep(K_MSEC(DISPLAY_PERIOD_MS));
	}
}

/* Give the ILI9341 power rails time to settle before display initialization. */
static int early_display_settle(void)
{
	k_busy_wait(150000);
	return 0;
}

SYS_INIT(early_display_settle, POST_KERNEL, 0);
