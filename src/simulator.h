/*
 * Drives the emulated ADT7420 through Zephyr's emul_sensor backend API,
 * so the readings change over time like a real room-temperature sensor.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SIMULATOR_H_
#define SIMULATOR_H_

#include <stdbool.h>
#include <stdint.h>

/* ADT7420 measurement range, in millidegrees Celsius. */
#define SIM_TEMP_MIN_MC (-40000)
#define SIM_TEMP_MAX_MC 150000

/* Advance the simulated temperature by one step (called before each sample). */
void simulator_step(void);

/* Hold the sensor at a fixed temperature until simulator_set_auto() is called. */
int simulator_set_fixed(int32_t temp_mc);

/* Return to the automatic drifting temperature. */
void simulator_set_auto(void);

bool simulator_is_auto(void);

#endif /* SIMULATOR_H_ */
