/*
 * PocketOS - the inherited built-in faces' entry points, kept (Beta 1.1, D-3).
 *
 * Analog, Binary, Digital, Cards (flip), Nixie and Rings left the firmware:
 * they are face modules on the card now (faces/face_<id>/, docs/LOCKSCREEN.md),
 * and Minimal is the only built-in lock screen.
 *
 * Their six aos_face_*_get() functions are in the table lent to modules
 * (aos_symbols.c) and so among the inputs of the compatibility identifier.
 * No module calls them, but removing the names would change the identifier
 * and make every module on every card incompatible. So they stay, with
 * their signatures, and each one describes Minimal: whoever registered one
 * would get a working lock screen, never a half-filled descriptor.
 */
#include "aos_watchface.h"

void aos_face_digital_get(aos_watchface_t *face)
{
    aos_face_minimal_get(face);
}

void aos_face_analog_get(aos_watchface_t *face)
{
    aos_face_minimal_get(face);
}

void aos_face_rings_get(aos_watchface_t *face)
{
    aos_face_minimal_get(face);
}

void aos_face_flip_get(aos_watchface_t *face)
{
    aos_face_minimal_get(face);
}

void aos_face_binary_get(aos_watchface_t *face)
{
    aos_face_minimal_get(face);
}

void aos_face_nixie_get(aos_watchface_t *face)
{
    aos_face_minimal_get(face);
}
