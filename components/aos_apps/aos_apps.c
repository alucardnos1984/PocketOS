/* AmoledOS - Registry of the built-in apps. */
#include "aos_apps.h"
#include "aos_ui.h"
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif

void aos_apps_register_builtin(void)
{
    void (*const getters[])(aos_app_t *) = {
        aos_app_activity_get,
        aos_app_stopwatch_get,
        aos_app_timer_get,
        aos_app_pomodoro_get,
        aos_app_worldclock_get,
        aos_app_alarm_get,
        aos_app_calendar_get,
        aos_app_music_get,
        aos_app_remote_get,     /* the phone's music over Apple AMS */
        aos_app_pcremote_get,
        aos_app_pato_get,
        aos_app_link_get,
        aos_app_photos_get,
        aos_app_flashlight_get,
        aos_app_level_get,
        aos_app_calc_get,
        aos_app_convert_get,
        aos_app_life_get,
        aos_app_notifs_get,     /* the iPhone's notifications over Apple ANCS */
        aos_app_settings_get,
    };

    /* The loader's ceiling is what is left of AOS_MAX_APPS after this
     * reservation: a built-in app past it would silently take a card app's
     * slot. */
    _Static_assert(sizeof(getters) / sizeof(getters[0]) <= AOS_BUILTIN_RESERVE,
                   "more built-in apps than AOS_BUILTIN_RESERVE");

    for (unsigned i = 0; i < sizeof(getters) / sizeof(getters[0]); i++) {
#ifndef CONFIG_AOS_PHONE_LINK
        /* PocketOS is not a phone companion (CONFIG_AOS_PHONE_LINK): the two
         * phone apps are not registered. They stay in this table on purpose:
         * the getters are in the table lent to modules, and only a reference
         * from here makes the linker keep them. */
        if (getters[i] == aos_app_remote_get || getters[i] == aos_app_notifs_get) {
            continue;
        }
#endif
        aos_app_t app;
        getters[i](&app);
        aos_ui_register_app(&app);
    }
}
