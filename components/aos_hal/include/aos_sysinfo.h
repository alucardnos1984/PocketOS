/* aos_sysinfo.h - PocketOS: facts about the flash for the System Monitor.
 *
 * Internal to the firmware: the aos_shell_ prefix keeps it out of the table
 * of symbols lent to modules (tools/gen_symbols.py), so it changes neither
 * the module ABI nor the compatibility identifier. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t chip_bytes;        /* the flash chip, 0 when unknown            */
    uint32_t app_part_bytes;    /* the partition the firmware runs from      */
    uint32_t app_image_bytes;   /* the firmware image in it, 0 when unknown  */
    char     app_label[17];     /* that partition's name ("ota_0")           */
} aos_shell_flash_t;

/* false when nothing could be read (always, in the simulator). */
bool aos_shell_flash_info(aos_shell_flash_t *out);
