/**
 * @file wifi_station.h
 *
 * Minimal station (STA) Wi-Fi bring-up for the ESP32-C6-GEEK flow demo.
 * Logic is adapted from the vendor bundle example:
 *   home-devkit-ai/firmware/ESP32-C6-GEEK/ESP32-C6-GEEK-examples-main/ESP-IDF/03_WIFI_STA
 *
 * Edit SSID/password in wifi_creds.h before flashing.
 */

#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Call once after boot (NVS + netif + Wi-Fi start).
 * Named wifi_sta_app_start (not "wifi_station_*") to avoid a linker clash with
 * ESP-IDF's internal wifi_station_start symbol in libnet80211.
 */
void wifi_sta_app_start(void);

/**
 * Block until the STA has received an IPv4 address, or until timeout.
 *
 * @param timeout_ticks FreeRTOS ticks (use pdMS_TO_TICKS(ms) from caller).
 * @return ESP_OK if connected, ESP_ERR_TIMEOUT on failure.
 */
esp_err_t wifi_station_wait_for_ip(TickType_t timeout_ticks);

/** True after IP_EVENT_STA_GOT_IP until disconnect. */
bool wifi_station_has_ip(void);

/**
 * Read RSSI of the current AP (only valid while associated).
 *
 * @param[out] rssi_dbm Signal strength in dBm (typically about -30 … -90).
 */
esp_err_t wifi_station_get_rssi(int8_t *rssi_dbm);

/** Start SNTP (pool.ntp.org) and set TZ for Europe/Berlin. Call after STA has IP. */
void wifi_station_start_sntp(void);

/**
 * SSID of the current AP when associated; NUL-terminated.
 * @return ESP_OK if associated, else ESP_ERR_INVALID_STATE (out cleared).
 */
esp_err_t wifi_station_get_connected_ssid(char *out, size_t outsz);

/**
 * lwIP / STA interface hostname (e.g. menuconfig `CONFIG_LWIP_LOCAL_HOSTNAME`).
 * @return ESP_OK if copied, else fallback to a short placeholder.
 */
esp_err_t wifi_station_get_sta_hostname(char *out, size_t outsz);

#ifdef __cplusplus
}
#endif
