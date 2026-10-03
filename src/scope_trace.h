#ifndef SCOPE_TRACE_H
#define SCOPE_TRACE_H

#include <lvgl.h>
#include <stdint.h>

/* Trace operations must run on the main/UI thread. */
void scope_trace_init(lv_obj_t *chart);
void scope_trace_reset(void);
void scope_trace_append(int32_t millivolts);

#endif
