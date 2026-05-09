/**
 * @file i2c_sensor_hub.c
 *
 * I2C checks for screen 1. Behaviour is driven by `sensor_bench_config.h`.
 */

#include "i2c_sensor_hub.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "sensor_bench_config.h"

static const char *TAG = "i2c_hub";

#define REG_CHIP_ID 0xD0

static i2c_master_bus_handle_t s_bus = NULL;

static const char *const I2C_MASTER_LOG_TAG = "i2c.master";

static void dev_cfg_fill(i2c_device_config_t *cfg, uint16_t addr7)
{
    cfg->dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg->device_address = addr7;
    cfg->scl_speed_hz = SENSOR_BENCH_I2C_HZ;
    cfg->scl_wait_us = SENSOR_BENCH_I2C_SCL_WAIT_US;
    cfg->flags.disable_ack_check = 0;
}

/** BME280/BMP280: reset register 0xE0, value 0xB6 (ignored if NACK). */
static void bosch_try_soft_reset(uint16_t addr7)
{
    i2c_master_dev_handle_t dev = NULL;
    i2c_device_config_t dev_cfg = {0};
    dev_cfg_fill(&dev_cfg, addr7);
    if (i2c_master_bus_add_device(s_bus, &dev_cfg, &dev) != ESP_OK) {
        return;
    }
    uint8_t buf[2] = {0xE0, 0xB6};
    (void)i2c_master_transmit(dev, buf, sizeof(buf), pdMS_TO_TICKS(80));
    i2c_master_bus_rm_device(dev);
}

static esp_err_t read_reg_u8(uint16_t addr7, uint8_t reg, uint8_t *out)
{
    if (s_bus == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    i2c_master_dev_handle_t dev = NULL;
    i2c_device_config_t dev_cfg = {0};
    dev_cfg_fill(&dev_cfg, addr7);
    esp_err_t err = i2c_master_bus_add_device(s_bus, &dev_cfg, &dev);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_transmit_receive(dev, &reg, 1, out, 1, pdMS_TO_TICKS(150));
    i2c_master_bus_rm_device(dev);
    return err;
}

#if SENSOR_BENCH_BOSCH_ENV_SAMPLE
static esp_err_t read_reg_burst(uint16_t addr7, uint8_t reg, uint8_t *out, size_t len)
{
    if (s_bus == NULL || out == NULL || len == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    i2c_master_dev_handle_t dev = NULL;
    i2c_device_config_t dev_cfg = {0};
    dev_cfg_fill(&dev_cfg, addr7);
    esp_err_t err = i2c_master_bus_add_device(s_bus, &dev_cfg, &dev);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_transmit_receive(dev, &reg, 1, out, len, pdMS_TO_TICKS(120));
    i2c_master_bus_rm_device(dev);
    return err;
}

static esp_err_t write_reg_u8(uint16_t addr7, uint8_t reg, uint8_t val)
{
    if (s_bus == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t buf[2] = { reg, val };
    i2c_master_dev_handle_t dev = NULL;
    i2c_device_config_t dev_cfg = {0};
    dev_cfg_fill(&dev_cfg, addr7);
    esp_err_t err = i2c_master_bus_add_device(s_bus, &dev_cfg, &dev);
    if (err != ESP_OK) {
        return err;
    }
    err = i2c_master_transmit(dev, buf, sizeof(buf), pdMS_TO_TICKS(80));
    i2c_master_bus_rm_device(dev);
    return err;
}
#endif

static esp_err_t probe_quiet(uint16_t addr7)
{
    esp_log_level_t prev = esp_log_level_get(I2C_MASTER_LOG_TAG);
    esp_log_level_set(I2C_MASTER_LOG_TAG, ESP_LOG_NONE);
    esp_err_t e = i2c_master_probe(s_bus, addr7, pdMS_TO_TICKS(120));
    esp_log_level_set(I2C_MASTER_LOG_TAG, prev);
    return e;
}

static void append_line(char *buf, size_t cap, size_t *off, const char *fmt, ...)
{
    if (*off >= cap - 2U) {
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + *off, cap - *off, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    size_t room = cap - *off - 1U;
    size_t add = (size_t)n < room ? (size_t)n : room;
    *off += add;
    if (*off < cap - 1U) {
        buf[(*off)++] = '\n';
        buf[*off] = '\0';
    }
}

static const char *name_bosch_id(uint8_t id)
{
    switch (id) {
        case 0x55:
            return "BMP180";
        case 0x58:
            return "BMP280";
        case 0x60:
            return "BME280";
        case 0x61:
            return "BME68x";
        default:
            return "?";
    }
}

#if SENSOR_BENCH_BOSCH_ENV_SAMPLE
/**
 * Forced T+P (+H on BME280); append compact lines (T in °C, P/H raw ADC — see Bosch datasheet).
 */
static void bosch_env_readings(char *buf, size_t cap, size_t *o, uint16_t addr7, uint8_t id)
{
    uint8_t cal[6];
    esp_err_t e = read_reg_burst(addr7, 0x88, cal, sizeof cal);
    if (e != ESP_OK) {
        append_line(buf, cap, o, "cal:%s", esp_err_to_name(e));
        return;
    }
    uint16_t dig_T1 = (uint16_t)((uint16_t)cal[0] | ((uint16_t)cal[1] << 8));
    int16_t dig_T2 = (int16_t)((uint16_t)cal[2] | ((uint16_t)cal[3] << 8));
    int16_t dig_T3 = (int16_t)((uint16_t)cal[4] | ((uint16_t)cal[5] << 8));

    if (id == 0x60U) {
        (void)write_reg_u8(addr7, 0xF2, 0x01);
    }
    e = write_reg_u8(addr7, 0xF4, 0x25);
    if (e != ESP_OK) {
        append_line(buf, cap, o, "meas:%s", esp_err_to_name(e));
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(25));

    uint8_t raw[8];
    const size_t rd = (id == 0x60U) ? 8U : 6U;
    e = read_reg_burst(addr7, 0xF7, raw, rd);
    if (e != ESP_OK) {
        append_line(buf, cap, o, "data:%s", esp_err_to_name(e));
        return;
    }

    const int32_t adc_T =
        ((int32_t)raw[3] << 12) | ((int32_t)raw[4] << 4) | ((int32_t)raw[5] >> 4);
    const int32_t adc_P =
        ((int32_t)raw[0] << 12) | ((int32_t)raw[1] << 4) | ((int32_t)raw[2] >> 4);

    int32_t var1 = ((((adc_T >> 3) - ((int32_t)dig_T1 << 1))) * ((int32_t)dig_T2)) >> 11;
    int32_t var2 =
        (((((adc_T >> 4) - ((int32_t)dig_T1)) * ((adc_T >> 4) - ((int32_t)dig_T1))) >> 12) *
        ((int32_t)dig_T3)) >>
        14;
    int32_t t_fine = var1 + var2;
    int32_t T_centi = (t_fine * 5 + 128) >> 8;

    const int neg = (T_centi < 0);
    if (neg) {
        T_centi = -T_centi;
    }

    if (id == 0x60U) {
        const int32_t adc_H = ((int32_t)raw[6] << 8) | (int32_t)raw[7];
        append_line(buf, cap, o, "T=%s%ld.%02ldC P=%ld H=%ld", neg ? "-" : "", (long)(T_centi / 100),
                    (long)(T_centi % 100), (long)adc_P, (long)adc_H);
    } else {
        append_line(buf, cap, o, "T=%s%ld.%02ldC P=%ld", neg ? "-" : "", (long)(T_centi / 100),
                    (long)(T_centi % 100), (long)adc_P);
    }
}
#endif

static void err_short(esp_err_t e, char *out, size_t outsz)
{
    const char *n = esp_err_to_name(e);
    if (outsz == 0U) {
        return;
    }
    snprintf(out, outsz, "%.14s", n);
}

static void run_bosch_checks(char *buf, size_t cap, size_t *o)
{
#if SENSOR_BENCH_CHECK_BOSCH
    const uint8_t addrs[] = {
        SENSOR_BENCH_BOSCH_ADDR_0,
        SENSOR_BENCH_BOSCH_ADDR_1,
        SENSOR_BENCH_BOSCH_ADDR_2,
    };
    uint8_t env_addr = 0U;
    uint8_t env_id = 0U;

    for (unsigned i = 0; i < sizeof(addrs); i++) {
        uint8_t a = addrs[i];
        if (a == 0xFFU) {
            continue;
        }
        bosch_try_soft_reset(a);
        vTaskDelay(pdMS_TO_TICKS(15));

        uint8_t id = 0;
        esp_err_t e = read_reg_u8(a, REG_CHIP_ID, &id);
        if (e == ESP_OK && (id == 0U || id == 0xFFU)) {
            e = read_reg_u8(a, REG_CHIP_ID, &id);
        }
        if (e != ESP_OK) {
            char es[20];
            err_short(e, es, sizeof es);
            append_line(buf, cap, o, "0x%02x %s", a, es);
            continue;
        }

        if (id != 0x55U && id != 0x58U && id != 0x60U && id != 0x61U) {
            ESP_LOGW(TAG, "addr 0x%02x reg 0xD0 -> 0x%02x (expect 55/58/60/61)", (int)a, (int)id);
            append_line(buf, cap, o, "0x%02x badId 0x%02x", a, id);
            continue;
        }

        append_line(buf, cap, o, "0x%02x %s 0x%02x", a, name_bosch_id(id), id);
        if (id == 0x61U) {
            append_line(buf, cap, o, "(BME680/688: not BMP280)");
        } else if (id == 0x55U) {
            append_line(buf, cap, o, "(BMP180 no T/P here)");
        } else if (env_addr == 0U && (id == 0x58U || id == 0x60U)) {
            env_addr = a;
            env_id = id;
        }
    }
#if SENSOR_BENCH_BOSCH_ENV_SAMPLE
    if (env_addr != 0U) {
        append_line(buf, cap, o, "---");
        bosch_env_readings(buf, cap, o, env_addr, env_id);
    } else {
        append_line(buf, cap, o, "No BMP280/BME280");
        append_line(buf, cap, o, "Hint:4k7 PU GND/VCC");
        append_line(buf, cap, o, "SDA7 SCL8 swap?");
    }
#endif
#endif
}

static void run_bh1750_checks(char *buf, size_t cap, size_t *o)
{
#if SENSOR_BENCH_CHECK_BH1750
    const uint8_t addrs[] = {
        SENSOR_BENCH_BH1750_ADDR_0,
        SENSOR_BENCH_BH1750_ADDR_1,
        SENSOR_BENCH_BH1750_ADDR_2,
    };
    char line[56];
    size_t p = (size_t)snprintf(line, sizeof line, "BH1750");
    for (unsigned i = 0; i < sizeof(addrs); i++) {
        uint8_t a = addrs[i];
        if (a == 0xFFU) {
            continue;
        }
        esp_err_t e = probe_quiet(a);
        const char y = (e == ESP_OK) ? 'Y' : '-';
        int n = snprintf(line + p, sizeof(line) - p, " %02x:%c", (int)a, y);
        if (n > 0 && (size_t)n < sizeof(line) - p) {
            p += (size_t)n;
        }
    }
    append_line(buf, cap, o, "%s", line);
#endif
}

esp_err_t i2c_sensor_hub_init(void)
{
    if (s_bus != NULL) {
        return ESP_OK;
    }
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = SENSOR_BENCH_I2C_PORT,
        .sda_io_num = SENSOR_BENCH_PIN_SDA,
        .scl_io_num = SENSOR_BENCH_PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = SENSOR_BENCH_I2C_QUEUE_DEPTH,
        .flags = {.enable_internal_pullup = true},
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c_new_master_bus: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "I2C hub SDA=%d SCL=%d", (int)SENSOR_BENCH_PIN_SDA, (int)SENSOR_BENCH_PIN_SCL);
    return ESP_OK;
}

void i2c_sensor_hub_fill_report(char *buf, size_t cap)
{
    if (buf == NULL || cap < 16U) {
        return;
    }
    buf[0] = '\0';
    size_t o = 0;

    if (s_bus == NULL) {
        append_line(buf, cap, &o, "I2C bus not init");
        return;
    }

    append_line(buf, cap, &o, "SDA%d SCL%d ms=%lu", (int)SENSOR_BENCH_PIN_SDA, (int)SENSOR_BENCH_PIN_SCL,
                (unsigned long)(esp_log_timestamp()));

    run_bosch_checks(buf, cap, &o);
    run_bh1750_checks(buf, cap, &o);
}
