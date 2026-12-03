/* Bitsy: tables from test/gen_tables.py (don't edit). */
#ifndef BS_TABLES_H
#define BS_TABLES_H
#include <stdint.h>
#define BS_NSYNC 11
#define BS_NTIME 59
/* TIME: 0 .. BS_NSYNC - 1 synced (beats, Q12), then free (a delay length in 44.1 kHz samples) */
static const uint32_t bs_time_val[BS_NTIME] = {
    256, 341, 512, 683, 1024, 1365, 2048, 2731, 4096, 5461, 8192, 88200,
    75030, 63826, 54296, 46188, 39291, 33424, 28433, 24188, 20576, 17503, 14890, 12666,
    10775, 9166, 7797, 6633, 5643, 4800, 4083, 3474, 2955, 2514, 2138, 1819,
    1547, 1316, 1120, 953, 810, 689, 586, 499, 424, 361, 307, 261,
    222, 189, 161, 137, 116, 99, 84, 72, 61, 52, 44,
};
static const char *const bs_time_name[BS_NTIME] = {
    "1/64", "1/32t", "1/32", "1/16t", "1/16", "1/8t", "1/8", "1/4t",
    "1/4", "1/2t", "1/2", "0.5 hz", "0.6 hz", "0.7 hz", "0.8 hz", "1.0 hz",
    "1.1 hz", "1.3 hz", "1.6 hz", "1.8 hz", "2.1 hz", "2.5 hz", "3.0 hz", "3.5 hz",
    "4.1 hz", "4.8 hz", "5.7 hz", "6.6 hz", "7.8 hz", "9.2 hz", "11 hz", "13 hz",
    "15 hz", "18 hz", "21 hz", "24 hz", "28 hz", "34 hz", "39 hz", "46 hz",
    "54 hz", "64 hz", "75 hz", "88 hz", "104 hz", "122 hz", "144 hz", "169 hz",
    "198 hz", "233 hz", "274 hz", "322 hz", "379 hz", "445 hz", "524 hz", "616 hz",
    "724 hz", "851 hz", "1.0 khz",
};
#define BS_NCLK 32
/* CLOCK: the delay's sample rate at each of its 32 steps, Q16 of 44.1 kHz */
static const uint32_t bs_clk_tab[BS_NCLK] = {
    743, 859, 992, 1146, 1324, 1530, 1768, 2043, 2361, 2728, 3152, 3642,
    4208, 4862, 5618, 6492, 7501, 8667, 10015, 11572, 13371, 15449, 17851, 20626,
    23833, 27538, 31820, 36766, 42482, 49087, 56718, 65536,
};
#endif
