/* aos_sysinfo.c - PocketOS: facts about the flash for the System Monitor
 * (aos_sysinfo.h). Read only: nothing here writes to the flash. */

#include "aos_sysinfo.h"

#include <stdio.h>
#include <string.h>

#include "esp_flash.h"
#include "esp_ota_ops.h"
#include "esp_image_format.h"

bool aos_shell_flash_info(aos_shell_flash_t *out)
{
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    uint32_t chip = 0;
    if (esp_flash_get_size(NULL, &chip) == ESP_OK) {
        out->chip_bytes = chip;
    }
    const esp_partition_t *p = esp_ota_get_running_partition();
    if (p) {
        out->app_part_bytes = p->size;
        snprintf(out->app_label, sizeof(out->app_label), "%s", p->label);
        esp_partition_pos_t pos = { .offset = p->address, .size = p->size };
        esp_image_metadata_t md;
        if (esp_image_get_metadata(&pos, &md) == ESP_OK) {
            out->app_image_bytes = md.image_len;
        }
    }
    return out->chip_bytes || out->app_part_bytes;
}
