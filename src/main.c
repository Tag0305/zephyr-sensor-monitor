/*
 * Emulated sensor monitor on Zephyr RTOS.
 *
 * An ADT7420 temperature sensor is declared in Devicetree on an emulated I2C
 * bus. Zephyr's real ADT7420 driver reads it through the sensor API, a
 * background thread samples it, and the "tempmon" shell commands expose the
 * readings.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "monitor.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

int main(void)
{
	int ret;

	LOG_INF("Zephyr emulated sensor monitor on %s", CONFIG_BOARD_TARGET);

	ret = monitor_start();
	if (ret != 0) {
		LOG_ERR("Failed to start monitor (%d)", ret);
		return ret;
	}

	LOG_INF("Type 'tempmon help' or 'sensor get adt7420@48' in the shell");
	return 0;
}
