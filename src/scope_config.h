#ifndef SCOPE_CONFIG_H
#define SCOPE_CONFIG_H

/* 500 samples/s, with 510 ms between the oldest and newest points. */
#define POINT_COUNT 256
#define SAMPLE_PERIOD_MS 2
#define DISPLAY_PERIOD_MS 50
#define VOLTAGE_MAX_MV 3300
#define TIME_SPAN_MS ((POINT_COUNT - 1) * SAMPLE_PERIOD_MS)

#define SAMPLE_QUEUE_CAPACITY (POINT_COUNT * 2)
#define SAMPLE_THREAD_PRIORITY 5
#define SAMPLE_STACK_SIZE 1024

#endif
