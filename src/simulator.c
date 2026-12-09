/*
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/drivers/emul.h>
#include <zephyr/drivers/emul_sensor.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/dsp/types.h>
#include <zephyr/logging/log.h>

#include "simulator.h"

LOG_MODULE_REGISTER(simulator, LOG_LEVEL_INF);

static const struct emul *const temp_emul = EMUL_DT_GET(DT_ALIAS(temp_sensor));

/*
 * The emulator takes values as Q31 fixed point with a shift:
 * physical value = q31 * 2^shift / 2^31.
 * A shift of 8 covers +/-256 C, which includes the full ADT7420 range.
 */
#define SIM_Q31_SHIFT 8

/* Automatic mode: drift between 22 C and 30 C with a little noise. */
#define AUTO_LOW_MC   22000
#define AUTO_HIGH_MC  30000
#define AUTO_STEP_MC  250
#define AUTO_NOISE_MC 60

static K_MUTEX_DEFINE(sim_lock);
static bool auto_mode = true;
static int32_t current_mc = 25000;
static int32_t direction = 1;
static uint32_t lcg_state = 0x1234abcdU;

static int32_t noise_mc(void)
{
	/* Small linear congruential generator: deterministic and libc-free. */
	lcg_state = lcg_state * 1664525U + 1013904223U;
	return (int32_t)((lcg_state >> 16) % (2 * AUTO_NOISE_MC + 1)) - AUTO_NOISE_MC;
}

static int push_to_emulator(int32_t temp_mc)
{
	struct sensor_chan_spec chan = {
		.chan_type = SENSOR_CHAN_AMBIENT_TEMP,
		.chan_idx = 0,
	};
	/* milli-C -> Q31 with shift 8: q = mC * 2^31 / (1000 * 2^8) = mC * 2^23 / 1000 */
	/* Keep the arithmetic signed: BIT() is unsigned long, which is 64-bit on some hosts. */
	q31_t value = (q31_t)(((int64_t)temp_mc * (int64_t)BIT(31 - SIM_Q31_SHIFT)) / 1000);

	return emul_sensor_backend_set_channel(temp_emul, chan, &value, SIM_Q31_SHIFT);
}

void simulator_step(void)
{
	int ret;

	k_mutex_lock(&sim_lock, K_FOREVER);

	if (auto_mode) {
		current_mc += direction * AUTO_STEP_MC;
		if (current_mc >= AUTO_HIGH_MC || current_mc <= AUTO_LOW_MC) {
			direction = -direction;
		}
		ret = push_to_emulator(current_mc + noise_mc());
	} else {
		ret = push_to_emulator(current_mc);
	}

	k_mutex_unlock(&sim_lock);

	if (ret != 0) {
		LOG_ERR("Emulator update failed (%d)", ret);
	}
}

int simulator_set_fixed(int32_t temp_mc)
{
	int ret;

	if (temp_mc < SIM_TEMP_MIN_MC || temp_mc > SIM_TEMP_MAX_MC) {
		return -ERANGE;
	}

	k_mutex_lock(&sim_lock, K_FOREVER);
	auto_mode = false;
	current_mc = temp_mc;
	ret = push_to_emulator(current_mc);
	k_mutex_unlock(&sim_lock);

	return ret;
}

void simulator_set_auto(void)
{
	k_mutex_lock(&sim_lock, K_FOREVER);
	auto_mode = true;
	current_mc = CLAMP(current_mc, AUTO_LOW_MC, AUTO_HIGH_MC);
	k_mutex_unlock(&sim_lock);
}

bool simulator_is_auto(void)
{
	bool mode;

	k_mutex_lock(&sim_lock, K_FOREVER);
	mode = auto_mode;
	k_mutex_unlock(&sim_lock);

	return mode;
}
