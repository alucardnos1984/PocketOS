/*
 * PocketOS - Storage on the 1.91-M V2: the internal SPIFFS partition and the
 * microSD over SDMMC 1-bit (CLK 9, CMD 42, D0 8).
 *
 * THE CARD IS NEVER FORMATTED. format_if_mount_failed is false here and in
 * every other place that touches the card: a card that does not mount is
 * reported and left exactly as it is, and the device runs without it.
 */
#include "aos_board_hw.h"
#include "aos_board_pins.h"

#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "esp_spiffs.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"

static const char *TAG = "aos_storage";

AOS_PIN_ASSERT_USABLE_OUTPUT(9);    /* AOS_PIN_SD_CLK */
AOS_PIN_ASSERT_USABLE_OUTPUT(42);   /* AOS_PIN_SD_CMD */
AOS_PIN_ASSERT_USABLE_OUTPUT(8);    /* AOS_PIN_SD_D0  */
_Static_assert(AOS_PIN_SD_CLK == 9 && AOS_PIN_SD_CMD == 42 && AOS_PIN_SD_D0 == 8,
               "update the assertions above with the pin map");

static sdmmc_card_t *s_card;

esp_err_t aos_board_spiffs_mount(void)
{
    const esp_vfs_spiffs_conf_t conf = {
        .base_path              = AOS_BOARD_SPIFFS_MOUNT_POINT,
        .partition_label        = AOS_BOARD_SPIFFS_LABEL,
        .max_files              = 2,
        /* The firmware's own partition: after the first flash it holds
         * whatever the previous firmware left there, and only formatting
         * makes it usable. This is internal flash, never the card. */
        .format_if_mount_failed = true,
    };
    esp_err_t e = esp_vfs_spiffs_register(&conf);
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "SPIFFS \"%s\": %s", AOS_BOARD_SPIFFS_LABEL, esp_err_to_name(e));
        return e;
    }
    size_t total = 0, used = 0;
    if (esp_spiffs_info(AOS_BOARD_SPIFFS_LABEL, &total, &used) == ESP_OK) {
        ESP_LOGI(TAG, "SPIFFS: %u of %u bytes used", (unsigned)used, (unsigned)total);
    }
    return ESP_OK;
}

void aos_board_sd_slot(sdmmc_host_t *host, sdmmc_slot_config_t *slot)
{
    if (host) {
        sdmmc_host_t h = SDMMC_HOST_DEFAULT();
        h.max_freq_khz = CONFIG_AOS_BOARD_SD_FREQ_KHZ;
        *host = h;
    }
    if (slot) {
        sdmmc_slot_config_t s = SDMMC_SLOT_CONFIG_DEFAULT();
        s.clk   = AOS_PIN_SD_CLK;
        s.cmd   = AOS_PIN_SD_CMD;
        s.d0    = AOS_PIN_SD_D0;
        s.d1    = GPIO_NUM_NC;
        s.d2    = GPIO_NUM_NC;
        s.d3    = GPIO_NUM_NC;
        s.d4    = GPIO_NUM_NC;
        s.d5    = GPIO_NUM_NC;
        s.d6    = GPIO_NUM_NC;
        s.d7    = GPIO_NUM_NC;
        s.cd    = SDMMC_SLOT_NO_CD;
        s.wp    = SDMMC_SLOT_NO_WP;
        s.width = 1;
        /* As the factory firmware sets them: the board's own pull-ups are
         * not confirmed on all three lines. */
        s.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
        *slot = s;
    }
}

esp_err_t aos_board_sd_mount(void)
{
    if (s_card) {
        return ESP_OK;
    }
    sdmmc_host_t host;
    sdmmc_slot_config_t slot;
    aos_board_sd_slot(&host, &slot);
    const esp_vfs_fat_sdmmc_mount_config_t mount = {
        .format_if_mount_failed = false,        /* NEVER */
        .max_files              = 5,
        .allocation_unit_size   = 16 * 1024,
    };
    esp_err_t e = esp_vfs_fat_sdmmc_mount(AOS_BOARD_SD_MOUNT_POINT, &host, &slot, &mount, &s_card);
    if (e != ESP_OK) {
        s_card = NULL;
        if (e == ESP_FAIL) {
            ESP_LOGW(TAG, "microSD present but its filesystem does not mount; "
                          "it is left as it is (PocketOS never formats a card)");
        } else {
            ESP_LOGI(TAG, "no microSD (%s)", esp_err_to_name(e));
        }
        return e;
    }
    ESP_LOGI(TAG, "microSD \"%s\" %llu MB, SDMMC 1-bit at %d kHz, mounted at %s",
             s_card->cid.name,
             (unsigned long long)((uint64_t)s_card->csd.capacity * s_card->csd.sector_size >> 20),
             s_card->real_freq_khz, AOS_BOARD_SD_MOUNT_POINT);
    return ESP_OK;
}

sdmmc_card_t *aos_board_sd_card(void)
{
    return s_card;
}

esp_err_t aos_board_sd_unmount(void)
{
    if (!s_card) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t e = esp_vfs_fat_sdcard_unmount(AOS_BOARD_SD_MOUNT_POINT, s_card);
    if (e == ESP_OK) {
        s_card = NULL;
    }
    return e;
}
