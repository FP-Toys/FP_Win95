/* Return to the boot menu (fpbin_t117/fpmain.bin) without restarting the phone.
 * Shared by Tiny386 and LibreturnOS, keep both copies identical.
 *
 * The menu (fpmenu) starts apps with its "readbin" part: a self-contained
 * routine stored at the start of fpmain.bin, copied to CHIPRAM_ADDR + 0x4000,
 * which reads a file from the SD card to 0x80100000 and jumps to it.
 * Here the same routine is taken from fpmain.bin to load the menu itself. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include "syscode.h"
#include "menu_return.h"

#if LIBC_SDIO
#include "fatfile.h"

#define MENU_BIN "/" FPBIN_DIR "fpmain.bin"
#define APP_ADDR ((uint8_t*)0x80100000)
#define READBIN_ADDR ((uint8_t*)CHIPRAM_ADDR + 0x4000)
#define READBIN_MAX 0x5000 /* up to the FAT buffer */
#define FATBUF_ADDR ((uint8_t*)CHIPRAM_ADDR + 0x9000)

/* fatdata_t as the menu's readbin sees it: fpmenu is built without FAT_WRITE,
 * the apps with it, which adds fields before csize (so the layouts differ).
 * readbin copies sizeof(fatdata_t) + 4 bytes (48), hence the padding. */
typedef struct {
	uint8_t *buf, *buf2;
	uint32_t buf_pos, buf2_pos;
	uint32_t fat1, fat2, data_seg;
	uint32_t root, curdir, cnum;
	uint8_t csize, csh, flags;
	uint32_t pad[4];
} readbin_fat_t;

typedef void (*readbin_t)(unsigned clust, unsigned size, uint8_t *ram,
		readbin_fat_t *fatdata);

/* offsets used by readbin's code: csize at 0x28, csh at 0x29 */
typedef char readbin_fat_check1[offsetof(readbin_fat_t, csize) == 0x28 ? 1 : -1];
typedef char readbin_fat_check2[sizeof(readbin_fat_t) >= 48 ? 1 : -1];

int menu_return(void) {
	fat_entry_t *p;
	unsigned clust, size, rsize;
	uint8_t *buf; FILE *f;
	readbin_fat_t fd;

	/* write the pending sectors (disk images); in SD card builds
	   fflush() is fat_fflush(), which flushes the shared buffers */
	fflush(NULL);

	p = fat_find_path(&fatdata_glob, MENU_BIN);
	if (!p || (p->entry.attr & FAT_ATTR_DIR)) goto err;
	clust = fat_entry_clust(p);
	size = p->entry.size;
	if (size < 0x210 || size > (2 << 20) - 0x10000) goto err;

	if (!(buf = malloc(size))) goto err;
	if (!(f = fopen(MENU_BIN, "rb"))) goto err_free;
	if (fread(buf, 1, size, f) != size) {
		fclose(f);
		goto err_free;
	}
	fclose(f);
	rsize = *(uint32_t*)(buf + 0x204);
	if (*(uint32_t*)buf != 0x42544844 /* DHTB */ ||
			rsize <= 0x208 || rsize > size || rsize - 0x208 > READBIN_MAX)
		goto err_free;

	/* nothing below may use the app's FAT state or files */
	memset(&fd, 0, sizeof(fd));
	fd.buf = FATBUF_ADDR;
	fd.buf2 = FATBUF_ADDR + 512;
	fd.buf_pos = ~0;
	fd.buf2_pos = ~0;
	fd.fat1 = fatdata_glob.fat1;
	fd.fat2 = fatdata_glob.fat2;
	fd.data_seg = fatdata_glob.data_seg;
	fd.root = fatdata_glob.root;
	fd.curdir = fatdata_glob.root;
	fd.cnum = fatdata_glob.cnum;
	fd.csize = fatdata_glob.csize;
	fd.csh = fatdata_glob.csh;
	fd.flags = 0;

	sys_wait_refresh();
	sys_brightness(0);
	/* The apps enable ACTLR.SMP, the menu is built without it (NO_ACTLR):
	 * "binaries don't start when ACTLR.SMP is enabled for fpmenu".
	 * Return to the state the menu runs in, after writing back the cache. */
	clean_invalidate_dcache();
	{
		uint32_t actlr;
		__asm__ __volatile__("mrc p15, 0, %0, c1, c0, 1" : "=r"(actlr));
		actlr &= ~0x40; /* SMP */
		__asm__ __volatile__("mcr p15, 0, %0, c1, c0, 1\n\tisb" :: "r"(actlr));
	}
	/* no arguments: the menu reads config.txt */
	*(short*)((char*)CHIPRAM_ADDR + 4) = 0;
	memcpy(READBIN_ADDR, buf + 0x208, rsize - 0x208);
	clean_dcache();
	invalidate_icache();
	((readbin_t)READBIN_ADDR)(clust, size, APP_ADDR, &fd);
	/* never returns */

err_free:
	free(buf);
err:
	fprintf(stderr, "!!! menu_return failed\n");
	return -1;
}
#else
int menu_return(void) { return -1; }
#endif

/* ---- long press on '#' ---- */

#define X(num, name) KEYPAD_##name = num,
enum { KEYPAD_ENUM(X) };
#undef X

/* not used by the apps: the code that '#' gets if the app ignores it */
#define MENU_KEY_PRIVATE 0x7ffe

static unsigned hash_code[2] = { ~0u, ~0u };
static int hash_private, hash_down;
static uint32_t hash_time;

void menu_key_init(const uint8_t *keymap) {
	unsigned i;
	hash_code[0] = hash_code[1] = ~0u;
	hash_private = 0;
	hash_down = 0;
	for (i = 0; i < 64; i++) {
		if (keymap[i] != KEYPAD_HASH) continue;
		if (!sys_data.keytrn[0][i]) {
			sys_data.keytrn[0][i] = MENU_KEY_PRIVATE;
			sys_data.keytrn[1][i] = MENU_KEY_PRIVATE;
			hash_private = 1;
		}
		hash_code[0] = sys_data.keytrn[0][i];
		hash_code[1] = sys_data.keytrn[1][i];
	}
}

int __real_sys_event(int *rkey);

int __wrap_sys_event(int *rkey) {
	for (;;) {
		int type = __real_sys_event(rkey);
		if (type == EVENT_KEYDOWN || type == EVENT_KEYUP) {
			unsigned k = *rkey;
			if (k == hash_code[0] || k == hash_code[1]) {
				hash_down = type == EVENT_KEYDOWN;
				if (hash_down) hash_time = sys_timer_ms();
				if (hash_private) continue;
			}
		} else if (type == EVENT_END) {
			if (hash_down && sys_timer_ms() - hash_time >= MENU_KEY_HOLD_MS) {
				hash_down = 0;
				menu_return();
			}
		}
		return type;
	}
}
