/* Build configuration and libc glue for Tiny386 sources (force-included). */
#ifndef FP_BOARD_H
#define FP_BOARD_H

/* VGA output: RGB565, 640x480 downscaled 2:1 to 320x240 */
#define BPP 16
#define SCALE_2_1
#define LCD_WIDTH 320
#define LCD_HEIGHT 240

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>

#ifdef __cplusplus
extern "C" {
#endif

/* fpdoom's libc has no 64-bit file offsets, images are limited to 2GB */
#define fseeko fseek
#define ftello ftell

__attribute__((noreturn)) void abort(void);
/* debug log redirection, unused */
#define freopen(name, mode, f) ((FILE*)0)
#define setlinebuf(f) ((void)0)
#define perror(s) fprintf(stderr, "!!! %s: error\n", s)

#ifndef EINTR
#define EINTR 4
#endif
#ifndef EIO
#define EIO 5
#endif

#ifndef CLOCK_MONOTONIC
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
typedef int clockid_t;
struct timespec { time_t tv_sec; long tv_nsec; };
int clock_gettime(clockid_t clk, struct timespec *ts);
#endif

struct tm {
	int tm_sec, tm_min, tm_hour, tm_mday, tm_mon;
	int tm_year, tm_wday, tm_yday, tm_isdst;
};
struct tm *gmtime_r(const time_t *t, struct tm *tm);

#ifdef __cplusplus
}
#endif

#endif /* FP_BOARD_H */
