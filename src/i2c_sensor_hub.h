/**
 * @file i2c_sensor_hub.h
 *
 * Shared I2C master (STEMMA: SDA=GPIO7, SCL=GPIO8 by default; see SENSOR_BENCH_I2C_SWAP_SDA_SCL). Used for
 * boot bring-up and the on-device "sensor checker" screen (BME280, BH1750, BMP…).
 */

#pragma once

#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Create I2C bus once (safe before LCD init). */
esp_err_t i2c_sensor_hub_init(void);

/**
 * Build a compact multi-line report into @a buf (NUL-terminated, truncated at @a cap).
 * Bosch: chip ID @ 0xD0 on configured addresses, then one forced sample (T, raw P/H)
 * for the first BMP280/BME280 found. BH1750: one summary line. See sensor_bench_config.h.
 */
void i2c_sensor_hub_fill_report(char *buf, size_t cap);

#ifdef __cplusplus
}
#endif
