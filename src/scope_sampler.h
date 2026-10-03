#ifndef SCOPE_SAMPLER_H
#define SCOPE_SAMPLER_H

#include <stdbool.h>
#include <stdint.h>

/* A missing time slot, independent of the display library's sentinel. */
#define SCOPE_SAMPLE_MISSING INT32_MAX

/* Configure the ADC before starting the sampling thread. */
int scope_sampler_init(void);
void scope_sampler_start(void);
/* Nonblocking; false means the queue is empty. */
bool scope_sampler_read(int32_t *millivolts);
/* Consume an overrun notification and discard queued history if necessary. */
bool scope_sampler_take_overrun(void);

#endif
