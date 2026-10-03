#include "scope_trace.h"
#include "scope_config.h"
#include "scope_sampler.h"

#include <stdbool.h>
#include <zephyr/sys/util.h>

static lv_obj_t *chart;
static lv_chart_series_t *trace;
static bool have_voltage;
static int32_t last_voltage;
static uint32_t pending_gap;

void scope_trace_append(int32_t mv)
{
	if (mv == SCOPE_SAMPLE_MISSING) {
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

void scope_trace_init(lv_obj_t *chart_obj)
{
	chart = chart_obj;
	trace = lv_chart_add_series(chart, lv_color_hex(0x00E676),
				    LV_CHART_AXIS_PRIMARY_Y);
	scope_trace_reset();
}

void scope_trace_reset(void)
{
	lv_chart_set_all_value(chart, trace, LV_CHART_POINT_NONE);
	have_voltage = false;
	pending_gap = 0;
}
