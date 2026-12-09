/*
 * "tempmon" shell commands.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <ctype.h>
#include <string.h>
#include <stdlib.h>

#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#include "monitor.h"
#include "simulator.h"

/*
 * Parse a Celsius value such as "27", "-3.5" or "31.125" into millidegrees,
 * without floating point. Accepts up to three decimal places.
 */
static int parse_celsius(const char *str, int32_t *out_mc)
{
	bool negative = false;
	int64_t whole = 0;
	int32_t frac = 0;
	int frac_digits = 0;
	bool any_digit = false;

	if (*str == '-' || *str == '+') {
		negative = (*str == '-');
		str++;
	}

	while (isdigit((unsigned char)*str)) {
		whole = whole * 10 + (*str - '0');
		if (whole > 1000) {
			return -ERANGE;
		}
		any_digit = true;
		str++;
	}

	if (*str == '.') {
		str++;
		while (isdigit((unsigned char)*str)) {
			if (frac_digits == 3) {
				return -EINVAL;
			}
			frac = frac * 10 + (*str - '0');
			frac_digits++;
			any_digit = true;
			str++;
		}
	}

	if (!any_digit || *str != '\0') {
		return -EINVAL;
	}

	while (frac_digits++ < 3) {
		frac *= 10;
	}

	*out_mc = (int32_t)(whole * 1000 + frac);
	if (negative) {
		*out_mc = -*out_mc;
	}

	return 0;
}

/* Print millidegrees as "-3.500" without needing float printf. */
#define MC_FMT       "%s%d.%03d"
#define MC_ARGS(mc)  ((mc) < 0 ? "-" : ""), abs((mc) / 1000), abs((mc) % 1000)

static int cmd_read(const struct shell *sh, size_t argc, char **argv)
{
	int32_t temp_mc;
	int ret;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	ret = monitor_read_now(&temp_mc);
	if (ret != 0) {
		shell_error(sh, "Read failed (%d)", ret);
		return ret;
	}

	shell_print(sh, "Temperature: " MC_FMT " C", MC_ARGS(temp_mc));
	return 0;
}

static int cmd_stats(const struct shell *sh, size_t argc, char **argv)
{
	struct monitor_stats st;
	int32_t threshold_mc;

	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	monitor_get_stats(&st);

	shell_print(sh, "Samples   : %u (errors: %u)", st.samples, st.errors);
	if (st.samples == 0) {
		shell_print(sh, "No samples yet");
		return 0;
	}

	shell_print(sh, "Last      : " MC_FMT " C at %lld ms uptime", MC_ARGS(st.last_mc),
		    st.last_uptime_ms);
	shell_print(sh, "Min / Max : " MC_FMT " C / " MC_FMT " C", MC_ARGS(st.min_mc),
		    MC_ARGS(st.max_mc));
	shell_print(sh, "Average   : " MC_FMT " C", MC_ARGS(st.avg_mc));
	shell_print(sh, "Interval  : %u ms", monitor_get_interval());
	shell_print(sh, "Mode      : %s", simulator_is_auto() ? "auto (drifting)" : "fixed");

	if (monitor_get_threshold(&threshold_mc)) {
		shell_print(sh, "Threshold : " MC_FMT " C", MC_ARGS(threshold_mc));
	} else {
		shell_print(sh, "Threshold : off");
	}

	return 0;
}

static int cmd_reset(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	monitor_reset_stats();
	shell_print(sh, "Statistics cleared");
	return 0;
}

static int cmd_interval(const struct shell *sh, size_t argc, char **argv)
{
	char *end;
	unsigned long ms;
	int ret;

	if (argc == 1) {
		shell_print(sh, "Sampling interval: %u ms", monitor_get_interval());
		return 0;
	}

	ms = strtoul(argv[1], &end, 10);
	if (*end != '\0') {
		shell_error(sh, "Not a number: %s", argv[1]);
		return -EINVAL;
	}

	ret = monitor_set_interval((uint32_t)ms);
	if (ret != 0) {
		shell_error(sh, "Interval must be %u-%u ms", MONITOR_INTERVAL_MIN_MS,
			    MONITOR_INTERVAL_MAX_MS);
		return ret;
	}

	shell_print(sh, "Sampling interval set to %lu ms", ms);
	return 0;
}

static int cmd_threshold(const struct shell *sh, size_t argc, char **argv)
{
	int32_t temp_mc;

	if (argc == 1) {
		if (monitor_get_threshold(&temp_mc)) {
			shell_print(sh, "Alert threshold: " MC_FMT " C", MC_ARGS(temp_mc));
		} else {
			shell_print(sh, "Alert threshold: off");
		}
		return 0;
	}

	if (strcmp(argv[1], "off") == 0) {
		monitor_clear_threshold();
		shell_print(sh, "Alert threshold disabled");
		return 0;
	}

	if (parse_celsius(argv[1], &temp_mc) != 0) {
		shell_error(sh, "Invalid temperature: %s", argv[1]);
		return -EINVAL;
	}

	monitor_set_threshold(temp_mc);
	shell_print(sh, "Alert when temperature goes above " MC_FMT " C", MC_ARGS(temp_mc));
	return 0;
}

static int cmd_sim_set(const struct shell *sh, size_t argc, char **argv)
{
	int32_t temp_mc;
	int ret;

	ARG_UNUSED(argc);

	if (parse_celsius(argv[1], &temp_mc) != 0) {
		shell_error(sh, "Invalid temperature: %s", argv[1]);
		return -EINVAL;
	}

	ret = simulator_set_fixed(temp_mc);
	if (ret == -ERANGE) {
		shell_error(sh, "Out of sensor range (-40 to 150 C)");
		return ret;
	} else if (ret != 0) {
		shell_error(sh, "Emulator update failed (%d)", ret);
		return ret;
	}

	shell_print(sh, "Emulated sensor held at " MC_FMT " C", MC_ARGS(temp_mc));
	return 0;
}

static int cmd_sim_auto(const struct shell *sh, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	simulator_set_auto();
	shell_print(sh, "Emulated sensor back to automatic drift");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(sub_sim,
	SHELL_CMD_ARG(set, NULL, "Hold the emulated sensor at a value: set <celsius>",
		      cmd_sim_set, 2, 0),
	SHELL_CMD(auto, NULL, "Return to automatic temperature drift", cmd_sim_auto),
	SHELL_SUBCMD_SET_END);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_tempmon,
	SHELL_CMD(read, NULL, "Read the sensor now", cmd_read),
	SHELL_CMD(stats, NULL, "Show last/min/max/average readings", cmd_stats),
	SHELL_CMD(reset, NULL, "Clear the statistics", cmd_reset),
	SHELL_CMD_ARG(interval, NULL, "Show or set the sampling interval: interval [ms]",
		      cmd_interval, 1, 1),
	SHELL_CMD_ARG(threshold, NULL, "Show or set the alert threshold: threshold [celsius|off]",
		      cmd_threshold, 1, 1),
	SHELL_CMD(sim, &sub_sim, "Control the emulated sensor", NULL),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(tempmon, &sub_tempmon, "Temperature monitor commands", NULL);
