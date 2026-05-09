/**
 * @file wifi_station.c
 *
 * Small, readable Wi-Fi STA layer: NVS, default netif, event loop, connect.
 * Mirrors the vendor "03_WIFI_STA" example without extra components.
 */

#include "wifi_station.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <time.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "nvs_flash.h"

#include "sdkconfig.h"

#include "wifi_creds.h"

static const char *TAG = "wifi_station";

/** Set when we receive IP_EVENT_STA_GOT_IP; cleared on WIFI_EVENT_STA_DISCONNECTED. */
static volatile bool s_have_ip;

static void on_wifi_event(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;
    (void)event_data;

    if (event_id == WIFI_EVENT_STA_START) {
        /* Driver is up; begin association. */
        esp_wifi_connect();
    } else if (event_id == WIFI_EVENT_STA_DISCONNECTED) {
        s_have_ip = false;
        ESP_LOGW(TAG, "disconnected, retrying");
        esp_wifi_connect();
    }
}

static void on_ip_event(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data)
{
    (void)arg;
    (void)event_base;

    if (event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)event_data;
        s_have_ip = true;
        ESP_LOGI(TAG, "got ip: " IPSTR, IP2STR(&ev->ip_info.ip));
    }
}

void wifi_sta_app_start(void)
{
    /* NVS is required by Wi-Fi driver for calibration / PHY data (and many apps store prefs here). */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t wifi_any;
    esp_event_handler_instance_t ip_got;
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &on_wifi_event, NULL, &wifi_any));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &on_ip_event, NULL, &ip_got));

    wifi_config_t wifi_config = {0};
    strncpy((char *)wifi_config.sta.ssid, WIFI_SSID, sizeof(wifi_config.sta.ssid) - 1);
    strncpy((char *)wifi_config.sta.password, WIFI_PASSWORD, sizeof(wifi_config.sta.password) - 1);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Wi-Fi STA starting (SSID: %s)", WIFI_SSID);
}

esp_err_t wifi_station_wait_for_ip(TickType_t timeout_ticks)
{
    const TickType_t start = xTaskGetTickCount();

    while ((xTaskGetTickCount() - start) < timeout_ticks) {
        if (s_have_ip) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return ESP_ERR_TIMEOUT;
}

bool wifi_station_has_ip(void)
{
    return s_have_ip;
}

esp_err_t wifi_station_get_rssi(int8_t *rssi_dbm)
{
    if (rssi_dbm == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    wifi_ap_record_t ap = {0};
    esp_err_t err = esp_wifi_sta_get_ap_info(&ap);
    if (err != ESP_OK) {
        return err;
    }
    *rssi_dbm = ap.rssi;
    return ESP_OK;
}

void wifi_station_start_sntp(void)
{
    static bool started;
    if (started) {
        return;
    }
    started = true;
    setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1);
    tzset();
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_set_sync_mode(SNTP_SYNC_MODE_IMMED);
    esp_sntp_init();
    ESP_LOGI(TAG, "SNTP started");
}

esp_err_t wifi_station_get_connected_ssid(char *out, size_t outsz)
{
    if (out == NULL || outsz == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    out[0] = '\0';
    wifi_ap_record_t ap = {0};
    esp_err_t err = esp_wifi_sta_get_ap_info(&ap);
    if (err != ESP_OK) {
        return err;
    }
    size_t n = strnlen((const char *)ap.ssid, sizeof(ap.ssid));
    if (n >= outsz) {
        n = outsz - 1U;
    }
    memcpy(out, ap.ssid, n);
    out[n] = '\0';
    return ESP_OK;
}

esp_err_t wifi_station_get_sta_hostname(char *out, size_t outsz)
{
    if (out == NULL || outsz == 0U) {
        return ESP_ERR_INVALID_ARG;
    }
    out[0] = '\0';
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    if (netif != NULL) {
        const char *hn = NULL;
        if (esp_netif_get_hostname(netif, &hn) == ESP_OK && hn != NULL && hn[0] != '\0') {
            size_t n = strnlen(hn, 63U);
            if (n >= outsz) {
                n = outsz - 1U;
            }
            memcpy(out, hn, n);
            out[n] = '\0';
            return ESP_OK;
        }
    }
#ifdef CONFIG_LWIP_LOCAL_HOSTNAME
    strncpy(out, CONFIG_LWIP_LOCAL_HOSTNAME, outsz - 1U);
#else
    strncpy(out, "device", outsz - 1U);
#endif
    out[outsz - 1U] = '\0';
    return ESP_ERR_NOT_FOUND;
}
