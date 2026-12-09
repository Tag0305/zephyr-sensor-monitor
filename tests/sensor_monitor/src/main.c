/*
 * Tests for the monitor and simulator, run against the emulated ADT7420.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdlib.h>

#include <zephyr/kernel.h>
#include <zephyr/ztest.h>

#include "monitor.h"
#include "simulator.h"

/* 16-bit ADT7420 resolution is 1/128 C, about 7.8 millidegrees. */
#define TOLERANCE_MC 8

static void assert_reads(int32_t expected_mc)
{
	int32_t got_mc = 0;

	zassert_ok(simulator_set_fixed(expected_mc), "could not set %d mC", expected_mc);
	zassert_ok(monitor_read_now(&got_mc), "sensor read failed");
	zassert_within(got_mc, expected_mc, TOLERANCE_MC, "expected %d mC, read %d mC",
		       expected_mc, got_mc);
}

ZTEST(sensor_monitor, test_reads_positive_values)
{
	assert_reads(0);
	assert_reads(25000);
	assert_reads(31250);
	assert_reads(149875);
}

ZTEST(sensor_monitor, test_reads_negative_values)
{
	assert_reads(-500);
	assert_reads(-3500);
	assert_reads(-40000);
}

ZTEST(sensor_monitor, test_rejects_out_of_range)
{
	zassert_equal(simulator_set_fixed(SIM_TEMP_MAX_MC + 1), -ERANGE);
	zassert_equal(simulator_set_fixed(SIM_TEMP_MIN_MC - 1), -ERANGE);
}

ZTEST(sensor_monitor, test_interval_bounds)
{
	zassert_equal(monitor_set_interval(MONITOR_INTERVAL_MIN_MS - 1), -EINVAL);
	zassert_equal(monitor_set_interval(MONITOR_INTERVAL_MAX_MS + 1), -EINVAL);

	zassert_ok(monitor_set_interval(250));
	zassert_equal(monitor_get_interval(), 250);

	zassert_ok(monitor_set_interval(MONITOR_INTERVAL_DEFAULT_MS));
}

ZTEST(sensor_monitor, test_threshold_set_and_clear)
{
	int32_t mc;

	monitor_set_threshold(35000);
	zassert_true(monitor_get_threshold(&mc));
	zassert_equal(mc, 35000);

	monitor_clear_threshold();
	zassert_false(monitor_get_threshold(&mc));
}

ZTEST(sensor_monitor, test_sampling_thread_collects_stats)
{
	struct monitor_stats st;

	zassert_ok(simulator_set_fixed(27500));
	zassert_ok(monitor_set_interval(MONITOR_INTERVAL_MIN_MS));
	monitor_reset_stats();

	k_msleep(5 * MONITOR_INTERVAL_MIN_MS + 50);

	monitor_get_stats(&st);
	zassert_true(st.samples >= 4, "only %u samples", st.samples);
	zassert_equal(st.errors, 0);
	zassert_within(st.last_mc, 27500, TOLERANCE_MC);
	zassert_within(st.min_mc, 27500, TOLERANCE_MC);
	zassert_within(st.max_mc, 27500, TOLERANCE_MC);
}

static void *suite_setup(void)
{
	zassert_ok(monitor_start(), "monitor failed to start");
	return NULL;
}

ZTEST_SUITE(sensor_monitor, NULL, suite_setup, NULL, NULL, NULL);
