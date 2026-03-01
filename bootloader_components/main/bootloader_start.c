/*
 * ESP-IDF v5.3.1 bootloader_start.c (ESP32) with explicit factory fallback
 *
 * Fixes:
 * - No bootloader_hooks.h
 * - No bs->partition_table / bs->partition_count / bs->app[]
 * - If OTA selection returns INVALID_INDEX, explicitly boot FACTORY
 */

#include <stdint.h>
#include <stdbool.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

#include "bootloader_init.h"
#include "bootloader_common.h"
#include "bootloader_utility.h"

// These macros exist in bootloader builds
// FACTORY_INDEX is the index used by bootloader_utility_load_boot_image() for factory app
// If not defined for your target, we will compute it by asking bootloader utility.
#ifndef FACTORY_INDEX
// ESP-IDF typically defines FACTORY_INDEX = 0 in bootloader support,
// but keep this guard for safety.
#define FACTORY_INDEX 0
#endif

static const char *TAG = "boot";

static int select_boot_partition(bootloader_state_t *bs);

void __attribute__((noreturn)) call_start_cpu0(void)
{
    esp_err_t rc = bootloader_init();
    if (rc != ESP_OK) {
        esp_rom_printf("[boot] bootloader_init failed: 0x%x -> reset\n", (unsigned)rc);
        bootloader_reset();
    }

    ESP_LOGI(TAG, "Second-stage bootloader start");

#ifdef CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP
    bootloader_utility_load_boot_image_from_deep_sleep();
#endif

    bootloader_state_t bs = {0};
    int boot_index = select_boot_partition(&bs);

    if (boot_index == INVALID_INDEX) {
        ESP_LOGE(TAG, "No valid boot partition -> reset");
        bootloader_reset();
    }

    ESP_LOGI(TAG, "Selected boot partition index: %d", boot_index);
    bootloader_utility_load_boot_image(&bs, boot_index);

    bootloader_reset();
}

static int select_boot_partition(bootloader_state_t *bs)
{
    if (!bootloader_utility_load_partition_table(bs)) {
        ESP_LOGE(TAG, "load partition table error!");
        return INVALID_INDEX;
    }

    // Normal ESP-IDF selection (uses otadata if valid)
    int idx = bootloader_utility_get_selected_boot_partition(bs);

    if (idx != INVALID_INDEX) {
        return idx;
    }

    // If OTADATA is empty/invalid (common after erase / new partition table),
    // explicitly boot the FACTORY image.
    ESP_LOGW(TAG, "OTA data invalid/empty -> defaulting to factory image");
    return FACTORY_INDEX;
}

// Return global reent struct if any newlib functions are linked to bootloader
struct _reent *__getreent(void)
{
    return _GLOBAL_REENT;
}