/*
 * tools/compat_test: the firmware's own reader (aos_dynapp_compat.c) on
 * modules that must be accepted and modules that must be refused. Runs in
 * QEMU (run.ps1) or on a board; prints one line a case and a summary, then
 * restarts, which ends a QEMU started with -no-reboot.
 */
#include <stdio.h>
#include <string.h>

#include "compat_cases.h"
#include "aos_compat_id.h"
#include "esp_system.h"

static const char *const NAMES[] = { "OK", "MISSING", "MALFORMED", "MISMATCH", "UNREADABLE" };

void app_main(void)
{
    unsigned pass = 0, total = 0;
    printf("COMPAT TEST: firmware %s, %u cases\n", aos_dynapp_compat_id(), compat_case_count + 1);
    for (unsigned i = 0; i < compat_case_count; i++) {
        const compat_case_t *c = &compat_cases[i];
        FILE *f = fmemopen((void *)c->data, c->len, "rb");
        char found[72];
        aos_compat_t got = aos_dynapp_compat_check_stream(f, found, sizeof found);
        if (f) {
            fclose(f);
        }
        bool ok = got == c->want;
        pass += ok;
        total++;
        printf("COMPAT %s  %-26s %-10s (expected %s)%s%s\n", ok ? "PASS" : "FAIL", c->name, NAMES[got],
               NAMES[c->want], found[0] ? "  id " : "", found);
    }
    /* and a path that is not there */
    aos_compat_t got = aos_dynapp_compat_check_file("/nowhere/x.so", NULL, 0);
    bool ok = got == AOS_COMPAT_UNREADABLE;
    pass += ok;
    total++;
    printf("COMPAT %s  %-26s %-10s (expected UNREADABLE)\n", ok ? "PASS" : "FAIL", "missing file", NAMES[got]);
    printf("COMPAT TEST RESULT: %u/%u passed\n", pass, total);
    fflush(stdout);
    esp_restart();
}
