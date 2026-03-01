/*
 * SPDX-FileCopyrightText: 2015-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdio.h>
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"

#include <string.h>
#include "esp_log.h"
#include "esp_system.h"
#include "esp_event.h"
#include "nvs_flash.h"

#include "esp_netif.h"
#include "esp_wifi.h"

#include "esp_https_ota.h"
#include "esp_http_client.h"
#include "esp_ota_ops.h"

#define LED_GPIO 2   // Built-in LED pin (usually GPIO2)
static const char *TAG = "HTTPS_OTA";
#define OTA_FIRMWARE_URL "https://your-domain.com/firmware.bin"

// 2) If you want to verify TLS using a pinned server certificate,
//    paste your server root CA cert here (PEM).
//    If you don't have it yet, see notes below.
static const char server_cert_pem[] =
"-----BEGIN CERTIFICATE-----\n"
"...PASTE YOUR ROOT/CHAIN CERT HERE...\n"
"-----END CERTIFICATE-----\n";

// ---------------- WiFi (simple) ----------------
#define WIFI_SSID "Pyramids Company"
#define WIFI_PASS "Ptc@2195#"

static void wifi_init_sta(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = { 0 };
    strncpy((char *)wifi_config.sta.ssid, WIFI_SSID, sizeof(wifi_config.sta.ssid));
    strncpy((char *)wifi_config.sta.password, WIFI_PASS, sizeof(wifi_config.sta.password));
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_connect());

    ESP_LOGI(TAG, "WiFi connecting...");
}

// Simple wait until connected (quick + practical)
static void wait_for_ip(void)
{
    esp_netif_ip_info_t ip;
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    while (1) {
        if (netif && esp_netif_get_ip_info(netif, &ip) == ESP_OK && ip.ip.addr != 0) {
            ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&ip.ip));
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    // Optional: useful logs
    switch (evt->event_id) {
        case HTTP_EVENT_ON_CONNECTED: ESP_LOGI(TAG, "HTTP connected"); break;
        case HTTP_EVENT_DISCONNECTED: ESP_LOGI(TAG, "HTTP disconnected"); break;
        default: break;
    }
    return ESP_OK;
}

static void ota_task(void *arg)
{
    (void)arg;

    ESP_LOGI(TAG, "Starting HTTPS OTA from: %s", OTA_FIRMWARE_URL);

    esp_http_client_config_t http_cfg = {
        .url = OTA_FIRMWARE_URL,
        .event_handler = http_event_handler,
        .timeout_ms = 15000,

        // Best practice: verify TLS with server cert
        .cert_pem = server_cert_pem,
    };

    esp_https_ota_config_t ota_cfg = {
        .http_config = &http_cfg,
    };

    esp_err_t ret = esp_https_ota(&ota_cfg);

    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "OTA successful! Marking app valid and rebooting...");

        // Good practice if rollback is enabled
        esp_ota_mark_app_valid_cancel_rollback();

        vTaskDelay(pdMS_TO_TICKS(1000));
        esp_restart();
    } else {
        ESP_LOGE(TAG, "OTA failed: %s", esp_err_to_name(ret));
    }

    vTaskDelete(NULL);
}

void app_main(void)
{
	esp_ota_mark_app_valid_cancel_rollback();
    /**
     * Nothing special is done here, everything interesting in this example
     * is done in the custom bootloader code, located in:
     * `bootloader_components/main/bootloader_start.c`
     */
    printf("OTA V1.0\n");
    
    ESP_ERROR_CHECK(nvs_flash_init());
    wifi_init_sta();
    wait_for_ip();

    // Start OTA after WiFi is ready
   xTaskCreatePinnedToCore(
    ota_task,        // Task function
    "ota_task",      // Name
    8192,            // Stack size
    NULL,            // Parameter
    5,               // Priority
    NULL,            // Task handle
    1                // Core ID (0 or 1)
	);
    
    // Configure GPIO as output
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << LED_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
	
    while (1) 
    {
        gpio_set_level(LED_GPIO, 1);   // LED ON
        vTaskDelay(pdMS_TO_TICKS(2000));

        gpio_set_level(LED_GPIO, 0);   // LED OFF
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
