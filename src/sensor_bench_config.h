/**
 * @file sensor_bench_config.h
 *
 * Edit this file when you change wiring or which quick-checks run on screen 1.
 * Rebuild + flash after changes (`pio run -t upload`).
 *
 * Bosch BME280 / BMP280 / BMP180: chip-id register **0xD0** on 7-bit **0x76** / **0x77**:
 *   0x60 = BME280, 0x58 = BMP280, 0x55 = BMP180.
 * Waveshare’s Arduino “BME68x” example is **BME680/BME688** (id **0x61**) — not the same as BME280.
 *
 * Use **0xFF** in an address slot to skip that slot.
 */

#pragma once

#include "driver/gpio.h"
#include "driver/i2c_types.h"

/* ---- I2C bus wiring (Waveshare GEEK: STEMMA pin3=SDA, pin4=SCL; schematic lists GPIO7, GPIO8) ---- */
#define SENSOR_BENCH_I2C_PORT I2C_NUM_0
/** Set to 1 to swap SDA/SCL if your cable or breakout does not match the board silk. */
#define SENSOR_BENCH_I2C_SWAP_SDA_SCL 0

#if SENSOR_BENCH_I2C_SWAP_SDA_SCL
#define SENSOR_BENCH_PIN_SDA GPIO_NUM_8
#define SENSOR_BENCH_PIN_SCL GPIO_NUM_7
#else
#define SENSOR_BENCH_PIN_SDA GPIO_NUM_7
#define SENSOR_BENCH_PIN_SCL GPIO_NUM_8
#endif
/** Bus clock (Hz). 50 kHz is robust on breadboards; raise to 100000 if wiring is short. */
#define SENSOR_BENCH_I2C_HZ         50000U
/** SCL stretch timeout (µs) for `i2c_device_config_t` — Bosch parts can stretch the clock. */
#define SENSOR_BENCH_I2C_SCL_WAIT_US 80000U
/** New I2C master driver async queue; increase if you see "ops list is full". */
#define SENSOR_BENCH_I2C_QUEUE_DEPTH 32

/* ---- Bosch family: read reg 0xD0 at each non-0xFF address ---- */
#define SENSOR_BENCH_CHECK_BOSCH    1
/** After chip id, run one forced T/P(/H) sample for BMP280 (0x58) / BME280 (0x60). BMP180 skipped. */
#define SENSOR_BENCH_BOSCH_ENV_SAMPLE 1
/* Many BME280 breakouts default to 0x77 (SDO high); 0x76 if SDO is tied to GND. */
#define SENSOR_BENCH_BOSCH_ADDR_0   0x77U
#define SENSOR_BENCH_BOSCH_ADDR_1   0x76U
#define SENSOR_BENCH_BOSCH_ADDR_2   0xFFU

/* ---- BH1750: probe-only at each non-0xFF address (0x23 / 0x5C per ADDR pin) ---- */
#define SENSOR_BENCH_CHECK_BH1750   1
#define SENSOR_BENCH_BH1750_ADDR_0  0x23U
#define SENSOR_BENCH_BH1750_ADDR_1  0x5CU
#define SENSOR_BENCH_BH1750_ADDR_2  0xFFU
