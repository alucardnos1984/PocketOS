/*
 * PocketOS - Speech on a board without audio output (Beta 1.1, D-1).
 *
 * The 1.91-M has no speaker or headphone output, so the PicoTTS engine
 * (aos_tts.c, components/picotts, about 160 KB of flash) is not built in:
 * CONFIG_AOS_BOARD_HAS_AUDIO_OUT is off (components/aos_board/Kconfig).
 *
 * The five functions stay, with the signatures aos_hal.h declares, because
 * they are in the table lent to modules (aos_symbols.c) and in the inputs
 * of the compatibility identifier. Removing them would make every module
 * incompatible although none of them speaks. Each one reports what is
 * true on this board: there is no voice, nothing is queued, nothing is
 * being said.
 */
#include "aos_hal.h"

bool aos_hal_say_has(const char *lang)
{
    (void)lang;
    return false;
}

bool aos_hal_say_lang(const char *text, const char *lang)
{
    (void)text;
    (void)lang;
    return false;
}

bool aos_hal_say(const char *text)
{
    (void)text;
    return false;
}

void aos_hal_say_stop(void)
{
}

bool aos_hal_say_busy(void)
{
    return false;
}
