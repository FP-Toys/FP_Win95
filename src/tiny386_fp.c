/*
 * Tiny386 (x86 PC emulator) port for feature phones.
 * Platform glue: timer, memory, ROM loading, LCD output and keypad input.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "syscode.h"
#include "fp_board.h"
#include "pc.h"
#include "menu_return.h"

#define SCR_W LCD_WIDTH
#define SCR_H LCD_HEIGHT

/* ---------------- timer ---------------- */

/* The system timer has 1ms resolution, the emulated PIT/RTC want
 * microseconds, so the CPU cycle counter (PMU) is used between ticks. */

static uint32_t cyc_per_us, cyc_last, cyc_rem;
static uint32_t ms_last, us_now;

static inline uint32_t read_ccnt(void) {
	uint32_t v;
	__asm__ __volatile__("mrc p15, 0, %0, c9, c13, 0" : "=r"(v));
	return v;
}

static void uticks_init(void) {
	uint32_t v, t0, c0, c1;
	__asm__ __volatile__("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
	v = (v & ~8) | 1 | 4; /* enable, count every cycle, reset CCNT */
	__asm__ __volatile__("mcr p15, 0, %0, c9, c12, 0" :: "r"(v));
	__asm__ __volatile__("mcr p15, 0, %0, c9, c12, 1" :: "r"(1u << 31));

	t0 = sys_timer_ms();
	while (sys_timer_ms() == t0);
	c0 = read_ccnt(); t0 = sys_timer_ms();
	while (sys_timer_ms() - t0 < 50);
	c1 = read_ccnt();
	cyc_per_us = (c1 - c0) / 50000;
	printf("tiny386: CPU clock %u MHz\n", (unsigned)cyc_per_us);
	cyc_last = read_ccnt();
	ms_last = sys_timer_ms();
	us_now = ms_last * 1000;
}

uint32_t get_uticks(void) {
	uint32_t ms = sys_timer_ms();
	uint32_t dms = ms - ms_last;
	ms_last = ms;
	if (!cyc_per_us || dms > 2000) {
		/* no cycle counter, or a long gap (the counter may wrap) */
		if (cyc_per_us) cyc_last = read_ccnt(), cyc_rem = 0;
		us_now += dms * 1000;
		if (!cyc_per_us && !dms) us_now++; /* keep time moving */
		return us_now;
	} else {
		uint32_t c = read_ccnt(), n;
		cyc_rem += c - cyc_last;
		cyc_last = c;
		n = cyc_rem / cyc_per_us;
		cyc_rem -= n * cyc_per_us;
		us_now += n;
	}
	return us_now;
}

int clock_gettime(clockid_t clk, struct timespec *ts) {
	uint32_t us = get_uticks();
	(void)clk;
	ts->tv_sec = us / 1000000;
	ts->tv_nsec = us % 1000000 * 1000;
	return 0;
}

time_t time(time_t *tloc) {
	/* no RTC access, start at 1998-01-01 */
	time_t t = sys_timer_ms() / 1000 + 883612800;
	if (tloc) *tloc = t;
	return t;
}

struct tm *gmtime_r(const time_t *tp, struct tm *tm) {
	uint32_t t = *tp, days = t / 86400, rem = t % 86400;
	int y = 1970;
	static const uint8_t mdays[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
	tm->tm_sec = rem % 60; rem /= 60;
	tm->tm_min = rem % 60;
	tm->tm_hour = rem / 60;
	tm->tm_wday = (days + 4) % 7;
	for (;;) {
		unsigned n = (y & 3) ? 365 : 366;
		if (days < n) break;
		days -= n; y++;
	}
	tm->tm_year = y - 1900;
	tm->tm_yday = days;
	for (tm->tm_mon = 0; tm->tm_mon < 11; tm->tm_mon++) {
		unsigned n = mdays[tm->tm_mon] + (tm->tm_mon == 1 && !(y & 3));
		if (days < n) break;
		days -= n;
	}
	tm->tm_mday = days + 1;
	tm->tm_isdst = 0;
	return tm;
}

void abort(void) {
	fprintf(stderr, "!!! tiny386: abort\n");
	exit(1);
}

static int errno_val;
int *__errno(void) { return &errno_val; }

int usleep(unsigned us) {
	sys_wait_us(us);
	return 0;
}

char *fgets(char *buf, int size, FILE *f) {
	int i = 0, c;
	if (size <= 0) return NULL;
	while (i < size - 1) {
		c = fgetc(f);
		if (c == EOF) break;
		buf[i++] = c;
		if (c == '\n') break;
	}
	if (!i) return NULL;
	buf[i] = 0;
	return buf;
}

/* ---------------- memory and files ---------------- */

/* Over USB, libc_server opens files read-only, so the hard disk image
 * runs in snapshot mode: written sectors are kept in RAM and lost on exit.
 * From the SD card the image is written directly. */
#if LIBC_SDIO
int ide_hdd_snapshot = 0;
#else
int ide_hdd_snapshot = 1;
#endif

void *bigmalloc(size_t size) {
	void *p = malloc(size);
	if (p) memset(p, 0, size);
	return p;
}

void *pcmalloc(long size) {
	return bigmalloc(size);
}

int load_rom(void *phys_mem, const char *file, uword addr, int backward) {
	FILE *fp = fopen(file, "rb");
	long len;
	if (!fp) {
		fprintf(stderr, "!!! load_rom: can't open %s\n", file);
		exit(1);
	}
	fseek(fp, 0, SEEK_END);
	len = ftell(fp);
	fseek(fp, 0, SEEK_SET);
	printf("load_rom: %s, len %ld\n", file, len);
	if (backward)
		fread((char*)phys_mem + addr - len, 1, len, fp);
	else
		fread((char*)phys_mem + addr, 1, len, fp);
	fclose(fp);
	return len;
}

/* ---------------- display ---------------- */

static void *framebuf_mem;
static uint16_t *framebuf;
static int scr_dirty;

void lcd_appinit(void) {
	struct sys_display *disp = &sys_data.display;
	if (disp->w1 < disp->h1)
		printf("tiny386: portrait screen, use --rotate 1 or 3\n");
	disp->w2 = SCR_W;
	disp->h2 = SCR_H;
}

static void framebuf_init(void) {
	uint8_t *p = malloc(SCR_W * SCR_H * 2 + 31);
	if (!p) {
		fprintf(stderr, "!!! framebuf malloc failed\n");
		exit(1);
	}
	framebuf_mem = p;
	p += -(intptr_t)p & 31;
	memset(p, 0, SCR_W * SCR_H * 2);
	framebuf = (uint16_t*)p;
	sys_framebuffer(framebuf);
	sys_start();
}

static void redraw(void *opaque, int x, int y, int w, int h) {
	(void)opaque; (void)x; (void)y; (void)w; (void)h;
	scr_dirty = 1;
}

/* ---------------- input ---------------- */

#define X(num, name) KEYPAD_##name = num,
enum { KEYPAD_ENUM(X) };
#undef X

/* Linux input keycodes, as expected by ps2_put_keycode() */
enum {
	K_ESC = 1, K_1 = 2, K_0 = 11, K_BACKSPACE = 14, K_TAB = 15,
	K_Y = 21, K_N = 49, K_ENTER = 28, K_LCTRL = 29, K_LSHIFT = 42,
	K_LALT = 56, K_SPACE = 57, K_F1 = 59, K_F10 = 68,
	K_HOME = 102, K_UP = 103, K_PGUP = 104, K_LEFT = 105, K_RIGHT = 106,
	K_END = 107, K_DOWN = 108, K_PGDN = 109, K_DELETE = 111,
	K_LMETA = 125
};

/* app actions, above the keycode range */
enum {
	A_KEY = 0x000,		/* 0x001..0x0ff: send keycode */
	A_BTN_LEFT = 0x100, A_BTN_RIGHT,
	A_MODE, A_EXIT, A_CTRL_ALT_DEL,
	A_MOUSE_DIRS = 0x200	/* | direction bits */
};

#define POWER_FLAG 0x40

/* keypad rotation (from --rotate S,K), applied only to directions */
static unsigned key_rot;

void keytrn_init(void) {
	uint8_t keymap[64];
	uint8_t rotate = sys_data.rotate;
	int i;
	/* sys_getkeymap() also turns the digit keys, which is good for games,
	 * but digits must stay digits here: get the unrotated map */
	key_rot = rotate >> 4 & 3;
	sys_data.rotate = rotate & 0x0f;
	sys_getkeymap(keymap);
	sys_data.rotate = rotate;
	/* pass through the phone key codes, the mapping depends on the mode */
	for (i = 0; i < 64; i++) {
		unsigned a = keymap[i];
		if (a >= 64) a = 0;
		sys_data.keytrn[0][i] = a;
		sys_data.keytrn[1][i] = a ? a | POWER_FLAG : 0;
	}
}

/* direction bits: 1 = up, 2 = down, 4 = left, 8 = right */
static unsigned turn_dirs(unsigned m) {
	/* same turn as in sys_getkeymap(): up, down, left, right */
	static const uint8_t turn[4][4] = {
		{ 1, 2, 4, 8 }, { 8, 4, 1, 2 }, { 2, 1, 8, 4 }, { 4, 8, 2, 1 }
	};
	unsigned r = 0, i;
	for (i = 0; i < 4; i++)
		if (m >> i & 1) r |= turn[key_rot][i];
	return r;
}

static unsigned dir_of_key(unsigned k) {
	switch (k) {
	case KEYPAD_UP: return 1;
	case KEYPAD_DOWN: return 2;
	case KEYPAD_LEFT: return 4;
	case KEYPAD_RIGHT: return 8;
	}
	return 0;
}

static int mode_kbd = 1; /* 0 = mouse mode, 1 = keyboard mode */

static unsigned map_key(unsigned k) {
	if (k & POWER_FLAG) {
		k &= ~POWER_FLAG;
		if (k >= KEYPAD_1 && k <= KEYPAD_9) return K_F1 + (k - KEYPAD_1);
		switch (turn_dirs(dir_of_key(k))) {
		case 1: return K_PGUP;
		case 2: return K_PGDN;
		case 4: return K_HOME;
		case 8: return K_END;
		}
		switch (k) {
		case KEYPAD_0: return K_F10;
		case KEYPAD_CENTER: return K_SPACE;
		case KEYPAD_LSOFT: return A_CTRL_ALT_DEL;
		case KEYPAD_RSOFT: return K_DELETE;
		case KEYPAD_DIAL: return A_EXIT;
		case KEYPAD_STAR: return K_Y;
		case KEYPAD_HASH: return K_N;
		}
		return 0;
	}
	/* common keys */
	switch (k) {
	case KEYPAD_LSOFT: return K_ENTER;
	case KEYPAD_RSOFT: return K_ESC;
	case KEYPAD_STAR: return A_MODE;
	case KEYPAD_VOLUP: return K_PGUP;
	case KEYPAD_VOLDOWN: return K_PGDN;
	}
	if (!mode_kbd) {
		/* digits are laid out on the phone, turn them like the D-pad */
		static const uint8_t num_dirs[9] = {
			1|4, 1, 1|8, 4, 0, 8, 2|4, 2, 2|8 };
		unsigned d = dir_of_key(k);
		if (k >= KEYPAD_1 && k <= KEYPAD_9) d = num_dirs[k - KEYPAD_1];
		if (d) return A_MOUSE_DIRS | turn_dirs(d);
		switch (k) {
		case KEYPAD_CENTER: case KEYPAD_5: return A_BTN_LEFT;
		case KEYPAD_0: return A_BTN_RIGHT;
		case KEYPAD_DIAL: return K_TAB;
		case KEYPAD_HASH: return K_LMETA;
		}
	} else {
		if (k >= KEYPAD_1 && k <= KEYPAD_9) return K_1 + (k - KEYPAD_1);
		switch (turn_dirs(dir_of_key(k))) {
		case 1: return K_UP;
		case 2: return K_DOWN;
		case 4: return K_LEFT;
		case 8: return K_RIGHT;
		}
		switch (k) {
		case KEYPAD_0: return K_0;
		case KEYPAD_CENTER: return K_ENTER;
		case KEYPAD_DIAL: return K_TAB;
		case KEYPAD_HASH: return K_BACKSPACE;
		}
	}
	return 0;
}

static PC *pc;
static int app_quit;
static uint32_t flash_until;
static int ind_dirty = 1;

/* Mode indicator in the top right corner (drawn over the VGA output):
 * blue = keyboard mode, yellow = mouse mode, white = key pressed. */
#define IND_SIZE 6
static void draw_indicator(void) {
	uint16_t c = mode_kbd ? 0x001f : 0xffe0, *p;
	int x, y;
	if ((int32_t)(flash_until - sys_timer_ms()) > 0) c = 0xffff;
	p = framebuf + SCR_W - IND_SIZE - 1;
	for (y = 0; y < IND_SIZE; y++, p += SCR_W)
		for (x = 0; x < IND_SIZE; x++) p[x] = c;
}
static int mouse_cnt[4];
static unsigned mouse_btns, mouse_speed;
static uint32_t exit_timer;
/* what each phone key is doing now, to release the same thing */
static uint16_t key_action[128];

static void send_key(int code, int down) {
	ps2_put_keycode(pc->kbd, down, code);
}

static void do_action(unsigned a, int down) {
	if (a == 0) return;
	if (a < 0x100) { send_key(a, down); return; }
	if (a & A_MOUSE_DIRS) {
		/* up, down, left, right */
		unsigned i;
		for (i = 0; i < 4; i++)
			if (a >> i & 1) mouse_cnt[i] += down ? 1 : -1;
		if (!(mouse_cnt[0] | mouse_cnt[1] | mouse_cnt[2] | mouse_cnt[3]))
			mouse_speed = 0;
		return;
	}
	switch (a) {
	case A_BTN_LEFT: case A_BTN_RIGHT: {
		unsigned m = 1 << (a - A_BTN_LEFT);
		mouse_btns = down ? mouse_btns | m : mouse_btns & ~m;
		ps2_mouse_event(pc->mouse, 0, 0, 0, mouse_btns);
		break;
	}
	case A_MODE:
		if (down) {
			mode_kbd ^= 1;
			ind_dirty = 1;
			printf("tiny386: %s mode\n", mode_kbd ? "keyboard" : "mouse");
		}
		break;
	case A_EXIT:
		exit_timer = down ? sys_timer_ms() | 1 : 0;
		break;
	case A_CTRL_ALT_DEL:
		send_key(K_LCTRL, down);
		send_key(K_LALT, down);
		send_key(K_DELETE, down);
		break;
	}
}

static void mouse_step(void) {
	int dx = 0, dy = 0, v;
	if (!(mouse_cnt[0] | mouse_cnt[1] | mouse_cnt[2] | mouse_cnt[3]))
		return;
	if (mouse_speed < 24) mouse_speed++;
	v = 1 + mouse_speed / 3; /* host pixels, the guest moves 2x */
	if (mouse_cnt[0] > 0) dy -= v;
	if (mouse_cnt[1] > 0) dy += v;
	if (mouse_cnt[2] > 0) dx -= v;
	if (mouse_cnt[3] > 0) dx += v;
	/* PS/2: positive dy is up */
	ps2_mouse_event(pc->mouse, dx * 2, -dy * 2, 0, mouse_btns);
}

static void input_poll(void) {
	for (;;) {
		int key, event = sys_event(&key);
		if (event == EVENT_END) break;
		if (event == EVENT_QUIT) { app_quit = 1; break; }
		if (key <= 0 || key >= 128) continue;
		if (event == EVENT_KEYDOWN) {
			unsigned a = map_key(key);
			key_action[key] = a;
			/* log and flash the indicator, to see that keys arrive */
			printf("key 0x%02x -> 0x%03x\n", key, a);
			flash_until = sys_timer_ms() + 150;
			ind_dirty = 1;
			do_action(a, 1);
		} else if (event == EVENT_KEYUP) {
			do_action(key_action[key], 0);
			key_action[key] = 0;
			/* the power modifier may be released first */
			key ^= POWER_FLAG;
			if (key_action[key]) {
				do_action(key_action[key], 0);
				key_action[key] = 0;
			}
		}
	}
	if (exit_timer && sys_timer_ms() - exit_timer > 1000)
		app_quit = 1;
}

/* ---------------- main ---------------- */

/* The compiler vectorizes the emulator code with NEON, make sure
 * VFP/NEON is enabled (this file itself is built with -mfpu=none). */
static void enable_neon(void) {
	uint32_t v;
	__asm__ __volatile__("mrc p15, 0, %0, c1, c0, 2" : "=r"(v));
	v |= 0xf << 20; /* cp10, cp11: full access */
	v &= ~(3u << 30); /* allow Advanced SIMD and D16-D31 */
	__asm__ __volatile__("mcr p15, 0, %0, c1, c0, 2\n\tisb" :: "r"(v));
	__asm__ __volatile__(".fpu neon\n\tvmsr fpexc, %0" :: "r"(1u << 30));
}

int main(int argc, char **argv) {
	PCConfig conf;
	const char *ini = "tiny386.ini";
	uint32_t t_input, t_lcd, now;
	int err;

	enable_neon();
	/* long press on '#' returns to the boot menu (SD card builds);
	 * here and not in keytrn_init(), which runs in the first stage.
	 * keytrn holds the phone key codes as is, so it is the keymap. */
	{
		uint8_t keymap[64]; int i;
		for (i = 0; i < 64; i++) {
			unsigned a = sys_data.keytrn[0][i];
			keymap[i] = a && a < 64 ? a : 0xff;
		}
		menu_key_init(keymap);
	}
	/* --mouse: start in mouse mode (for Windows) */
	if (argc > 1 && !strcmp(argv[1], "--mouse")) {
		mode_kbd = 0;
		argc--; argv++;
	}
	if (argc > 1) ini = argv[1];

	uticks_init();

	memset(&conf, 0, sizeof(conf));
	conf.mem_size = 8 << 20;
	conf.vga_mem_size = 256 << 10;
	conf.cpu_gen = 4;
	conf.fpu = 0;
	conf.vga_force_8dm = 1; /* 720-pixel text modes don't fit */
	err = ini_parse(ini, parse_conf_ini, &conf);
	if (err) {
		fprintf(stderr, "!!! can't parse %s (error %d)\n", ini, err);
		return 1;
	}
	/* the framebuffer size is fixed, VGA output is scaled down 2:1 */
	conf.width = SCR_W;
	conf.height = SCR_H;

	framebuf_init();
	pc = pc_new(redraw, NULL, (u8*)framebuf, &conf);
	if (!pc) {
		fprintf(stderr, "!!! pc_new failed\n");
		return 1;
	}
	load_bios_and_reset(pc);
	pc->boot_start_time = get_uticks();

	t_input = t_lcd = sys_timer_ms();
	while (!app_quit && pc->shutdown_state != 8) {
		pc_step(pc);
		pc_vga_step(pc);
		now = sys_timer_ms();
		if (now - t_input >= 16) {
			t_input = now;
			input_poll();
			mouse_step();
		}
		/* the flash has ended, redraw the indicator */
		if (flash_until && (int32_t)(flash_until - now) <= 0)
			flash_until = 0, ind_dirty = 1;
		if ((scr_dirty || ind_dirty) && now - t_lcd >= 40) {
			t_lcd = now;
			scr_dirty = ind_dirty = 0;
			sys_wait_refresh();
			draw_indicator();
			sys_start_refresh();
		}
	}
	sys_wait_refresh();
#if LIBC_SDIO
	/* write the pending sectors of the disk image
	   (in SD card builds fflush() is fat_fflush()) */
	fflush(NULL);
#endif
	free(framebuf_mem);
	return 0;
}
