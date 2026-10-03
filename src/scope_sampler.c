#include "scope_sampler.h"
#include "scope_config.h"

#include <errno.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/adc.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

static const struct adc_dt_spec input =
	ADC_DT_SPEC_GET_BY_IDX(DT_PATH(zephyr_user), 0);

K_MSGQ_DEFINE(samples, sizeof(int32_t), SAMPLE_QUEUE_CAPACITY, 4);
K_TIMER_DEFINE(sample_timer, NULL, NULL);
K_THREAD_STACK_DEFINE(sample_stack, SAMPLE_STACK_SIZE);
static struct k_thread sample_thread;
static atomic_t lost_samples;
static int16_t raw;
static struct adc_sequence sequence = {
	.buffer = &raw,
	.buffer_size = sizeof(raw),
};

static void enqueue_sample(int32_t value)
{
	if (k_msgq_put(&samples, &value, K_NO_WAIT) != 0) {
		atomic_set(&lost_samples, 1);
	}
}

static void sampling_thread(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);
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
			enqueue_sample(SCOPE_SAMPLE_MISSING);
		}

		int err = adc_read(input.dev, &sequence);
		int32_t mv = raw;
		if (err == 0) {
			err = adc_raw_to_millivolts_dt(&input, &mv);
		}
		enqueue_sample(err == 0 ? mv : SCOPE_SAMPLE_MISSING);
	}
}

int scope_sampler_init(void)
{
	if (!adc_is_ready_dt(&input)) {
		return -ENODEV;
	}
	int err = adc_channel_setup_dt(&input);
	if (err != 0) {
		return err;
	}
	return adc_sequence_init_dt(&input, &sequence);
}

void scope_sampler_start(void)
{
	k_thread_create(&sample_thread, sample_stack,
			K_THREAD_STACK_SIZEOF(sample_stack), sampling_thread,
			NULL, NULL, NULL, SAMPLE_THREAD_PRIORITY, 0, K_NO_WAIT);
}

bool scope_sampler_read(int32_t *millivolts)
{
	return k_msgq_get(&samples, millivolts, K_NO_WAIT) == 0;
}

bool scope_sampler_take_overrun(void)
{
	if (!atomic_set(&lost_samples, 0)) {
		return false;
	}
	k_msgq_purge(&samples);
	return true;
}
