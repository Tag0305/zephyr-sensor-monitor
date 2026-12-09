/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/logging/log.h>

#include "monitor.h"
#include "simulator.h"

LOG_MODULE_REGISTER(monitor, LOG_LEVEL_INF);

#define MONITOR_STACK_SIZE 2048
#define MONITOR_PRIORITY   5
/* An alert clears only after the temperature drops this far below the threshold. */
#define THRESHOLD_HYSTERESIS_MC 500

static const struct device *const temp_dev = DEVICE_DT_GET(DT_ALIAS(temp_sensor));

K_THREAD_STACK_DEFINE(monitor_stack, MONITOR_STACK_SIZE);
static struct k_thread monitor_thread;

/* Serialises sensor access between the sampling thread and shell commands. */
static K_MUTEX_DEFINE(sensor_lock);
/* Protects the statistics and settings below. */
static K_MUTEX_DEFINE(state_lock);
/* Given when the interval changes, so the thread re-schedules immediately. */
static K_SEM_DEFINE(wake_sem, 0, 1);

static struct {
	struct monitor_stats stats;
	int64_t sum_mc;
	uint32_t interval_ms;
	bool threshold_enabled;
	int32_t threshold_mc;
	bool alert_active;
} state = {
	.interval_ms = MONITOR_INTERVAL_DEFAULT_MS,
};

static int read_sensor(int32_t *temp_mc)
{
	struct sensor_value val;
	int ret;

	k_mutex_lock(&sensor_lock, K_FOREVER);
	ret = sensor_sample_fetch(temp_dev);
	if (ret == 0) {
		ret = sensor_channel_get(temp_dev, SENSOR_CHAN_AMBIENT_TEMP, &val);
	}
	k_mutex_unlock(&sensor_lock);

	if (ret == 0) {
		*temp_mc = (int32_t)sensor_value_to_milli(&val);
	}

	return ret;
}

static void stats_reset_locked(void)
{
	state.stats = (struct monitor_stats){
		.min_mc = INT32_MAX,
		.max_mc = INT32_MIN,
	};
	state.sum_mc = 0;
}

static void check_threshold_locked(int32_t temp_mc)
{
	if (!state.threshold_enabled) {
		return;
	}

	if (!state.alert_active && temp_mc > state.threshold_mc) {
		state.alert_active = true;
		LOG_WRN("ALERT: %d.%03d C is above threshold %d.%03d C",
			temp_mc / 1000, abs(temp_mc % 1000),
			state.threshold_mc / 1000, abs(state.threshold_mc % 1000));
	} else if (state.alert_active &&
		   temp_mc < state.threshold_mc - THRESHOLD_HYSTERESIS_MC) {
		state.alert_active = false;
		LOG_INF("Alert cleared: %d.%03d C", temp_mc / 1000, abs(temp_mc % 1000));
	}
}

static void record_sample(int ret, int32_t temp_mc)
{
	k_mutex_lock(&state_lock, K_FOREVER);

	if (ret != 0) {
		state.stats.errors++;
		k_mutex_unlock(&state_lock);
		LOG_ERR("Sensor read failed (%d)", ret);
		return;
	}

	state.stats.last_mc = temp_mc;
	state.stats.last_uptime_ms = k_uptime_get();
	state.stats.min_mc = MIN(state.stats.min_mc, temp_mc);
	state.stats.max_mc = MAX(state.stats.max_mc, temp_mc);
	state.stats.samples++;
	state.sum_mc += temp_mc;
	state.stats.avg_mc = (int32_t)(state.sum_mc / state.stats.samples);

	check_threshold_locked(temp_mc);

	k_mutex_unlock(&state_lock);
}

static void monitor_thread_fn(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	while (true) {
		int32_t temp_mc = 0;
		uint32_t interval_ms;
		int ret;

		/* Move the emulated temperature, then sample it like a real sensor. */
		simulator_step();
		ret = read_sensor(&temp_mc);
		record_sample(ret, temp_mc);

		k_mutex_lock(&state_lock, K_FOREVER);
		interval_ms = state.interval_ms;
		k_mutex_unlock(&state_lock);

		/* Sleep for one interval, or wake early if the interval is changed. */
		(void)k_sem_take(&wake_sem, K_MSEC(interval_ms));
	}
}

int monitor_start(void)
{
	if (!device_is_ready(temp_dev)) {
		LOG_ERR("Sensor %s is not ready", temp_dev->name);
		return -ENODEV;
	}

	k_mutex_lock(&state_lock, K_FOREVER);
	stats_reset_locked();
	k_mutex_unlock(&state_lock);

	k_thread_create(&monitor_thread, monitor_stack, K_THREAD_STACK_SIZEOF(monitor_stack),
			monitor_thread_fn, NULL, NULL, NULL, MONITOR_PRIORITY, 0, K_NO_WAIT);
	k_thread_name_set(&monitor_thread, "temp_monitor");

	LOG_INF("Monitoring %s every %u ms", temp_dev->name, MONITOR_INTERVAL_DEFAULT_MS);
	return 0;
}

int monitor_read_now(int32_t *temp_mc)
{
	return read_sensor(temp_mc);
}

void monitor_get_stats(struct monitor_stats *out)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	*out = state.stats;
	k_mutex_unlock(&state_lock);
}

void monitor_reset_stats(void)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	stats_reset_locked();
	k_mutex_unlock(&state_lock);
}

int monitor_set_interval(uint32_t interval_ms)
{
	if (interval_ms < MONITOR_INTERVAL_MIN_MS || interval_ms > MONITOR_INTERVAL_MAX_MS) {
		return -EINVAL;
	}

	k_mutex_lock(&state_lock, K_FOREVER);
	state.interval_ms = interval_ms;
	k_mutex_unlock(&state_lock);

	k_sem_give(&wake_sem);
	return 0;
}

uint32_t monitor_get_interval(void)
{
	uint32_t interval_ms;

	k_mutex_lock(&state_lock, K_FOREVER);
	interval_ms = state.interval_ms;
	k_mutex_unlock(&state_lock);

	return interval_ms;
}

void monitor_set_threshold(int32_t temp_mc)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	state.threshold_enabled = true;
	state.threshold_mc = temp_mc;
	state.alert_active = false;
	k_mutex_unlock(&state_lock);
}

void monitor_clear_threshold(void)
{
	k_mutex_lock(&state_lock, K_FOREVER);
	state.threshold_enabled = false;
	state.alert_active = false;
	k_mutex_unlock(&state_lock);
}

bool monitor_get_threshold(int32_t *temp_mc)
{
	bool enabled;

	k_mutex_lock(&state_lock, K_FOREVER);
	enabled = state.threshold_enabled;
	*temp_mc = state.threshold_mc;
	k_mutex_unlock(&state_lock);

	return enabled;
}
