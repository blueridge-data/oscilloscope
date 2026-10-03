#include "scope_config.h"
#include "scope_sampler.h"
#include "scope_ui.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(app);

static void update_display(void)
{
	if (scope_sampler_take_overrun()) {
		scope_ui_reset();
	}

	/* Bound work per frame while the sampler continues producing data. */
	for (size_t i = 0; i < SAMPLE_QUEUE_CAPACITY; i++) {
		int32_t millivolts;
		if (!scope_sampler_read(&millivolts)) {
			break;
		}
		scope_ui_append(millivolts);
	}
	scope_ui_render();
}

int main(void)
{
	int err = scope_sampler_init();
	if (err != 0) {
		LOG_ERR("ADC initialization failed (%d)", err);
		return 1;
	}
	err = scope_ui_init();
	if (err != 0) {
		LOG_ERR("Display initialization failed (%d)", err);
		return 1;
	}
	scope_sampler_start();

	while (1) {
		update_display();
		k_sleep(K_MSEC(DISPLAY_PERIOD_MS));
	}
}
