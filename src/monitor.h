/*
 * Temperature monitor: a sampling thread that reads the sensor through
 * Zephyr's sensor API and keeps running statistics.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef MONITOR_H_
#define MONITOR_H_

#include <stdbool.h>
#include <stdint.h>

#define MONITOR_INTERVAL_MIN_MS     100U
#define MONITOR_INTERVAL_MAX_MS     60000U
#define MONITOR_INTERVAL_DEFAULT_MS 1000U

/* All temperatures are in millidegrees Celsius (25.5 C == 25500). */
struct monitor_stats {
	int32_t last_mc;
	int32_t min_mc;
	int32_t max_mc;
	int32_t avg_mc;
	uint32_t samples;
	uint32_t errors;
	int64_t last_uptime_ms;
};

int monitor_start(void);

/* Read the sensor immediately (outside the sampling schedule). */
int monitor_read_now(int32_t *temp_mc);

void monitor_get_stats(struct monitor_stats *out);
void monitor_reset_stats(void);

int monitor_set_interval(uint32_t interval_ms);
uint32_t monitor_get_interval(void);

void monitor_set_threshold(int32_t temp_mc);
void monitor_clear_threshold(void);
bool monitor_get_threshold(int32_t *temp_mc);

#endif /* MONITOR_H_ */
