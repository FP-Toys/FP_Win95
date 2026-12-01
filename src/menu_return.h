/* Return to the boot menu (fpbin_t117/fpmain.bin) without restarting the phone.
 * Shared by Tiny386 and LibreturnOS, keep both copies identical. */
#ifndef MENU_RETURN_H
#define MENU_RETURN_H

#include <stdint.h>

/* how long '#' must be held */
#define MENU_KEY_HOLD_MS 1500

/* Loads the menu from the SD card and runs it, returns only on error.
 * Only SD card builds (LIBC_SDIO) can do it, others return -1. */
int menu_return(void);

/* Long press detection on '#' for apps that read keys with sys_event().
 * Call after every change of sys_data.keytrn (keytrn_init() of each app),
 * keymap is the result of sys_getkeymap() taken before the change
 * (keymap.bin is loaded into sys_data.keytrn, so it's gone afterwards).
 * If '#' is not mapped by the app, it gets a private code that the
 * sys_event() wrapper hides from the app.
 * The wrapper is enabled with the linker option -Wl,--wrap=sys_event */
void menu_key_init(const uint8_t *keymap);

#endif
