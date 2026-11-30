/* ESC_CODE's Delay Trio screens on op1r: the few OPUS names their native screen code (native_screen.c, *_art.c, used
 * unchanged but for the include) needs, and the firmware 246 functions it calls (addresses as in the OPUS kit's
 * op1fw.h). Display thread only. Used with the author's permission (his original graphics).
 * Copyright (C) 2026 pcppcp (this header). GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef ESC_NATIVE_H
#define ESC_NATIVE_H
struct opl_self { int unused; };
#define OPUS_COLOR_E(i)   (-10 - (i))
#define OPUS_COLOR_E1     (-10)
#define OPUS_COLOR_E2     (-11)
#define OPUS_COLOR_E3     (-12)
#define OPUS_COLOR_E4     (-13)
#define OPUS_COLOR_TEXT   14
#define OPUS_COLOR_DIM    12
#define OPUS_COLOR_BACK   1
#define OPUS_COLOR_OFF    4
#define OPUS_CAP_BUTT     0
#define OPUS_CAP_ROUND    1
#define OPUS_JOIN_ROUND   1
static inline void *opus_alloc(struct opl_self *self, unsigned n)   /* one allocation (the texts), from a static pool */
{
    static unsigned pool[1024];
    (void)self;
    return n <= sizeof pool ? (void *)pool : 0;
}
#define fw_text_new         ((void *(*)(void *, int, int, int, const unsigned char *, int))0x01A61904)
#define fw_set_text         ((void (*)(void *, const char *))0x01A61AAC)
#define fw_text_draw        ((void (*)(void *, void *, const int *))0x01A6259C)
#define fw_screen_raster    ((void *(*)(void))0x01A3B490)
#define fw_svg_node_find    ((void *(*)(void *, const char *, int))0x019EB8AC)
#define fw_group_draw       ((void (*)(void *, void *, const int *, void *))0x019EB818)
#define fw_screen_line_style ((void *(*)(void *, const char *))0x01A3B854)
#define fw_screen_fill      ((void *(*)(void *, const char *))0x01A3B96C)
#define fw_path_init        ((void (*)(void *))0x019F9FD6)
#define fw_path_move_to     ((void (*)(void *, const int *, int))0x01A070A4)
#define fw_path_line_to     ((void (*)(void *, const int *, int))0x01A0712C)
#define fw_path_cubic       ((void (*)(void *, int, int, int, int, int, int, int))0x01A06EAC)
#define fw_path_close       ((void (*)(void *))0x01A0722E)
#define fw_path_finish      ((void (*)(void *, int, int))0x01A062D8)
#define fw_path_clear       ((void (*)(void *))0x01A072E8)
#define fw_line_style_make  ((void *(*)(void *, const unsigned char *, int, int, int, int))0x019D1C70)
#define fw_stroke_path      ((void (*)(void *, int, const void *, void *, const int *, int))0x01A2758C)
#define fw_draw_path        ((void (*)(void *, int, const void *, const void *, void *, const int *, int, int))0x01A27368)
#define fw_snprintf         ((int (*)(char *, unsigned, const char *, ...))0x01A9CE04)
#endif
