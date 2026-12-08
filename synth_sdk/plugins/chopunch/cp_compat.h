/* Chop And Punch (kennel tape feature, lessavyfav/chop-and-punch) on op1r: the kennel names its unchanged sources use
 * beyond op1r's headers (included at the end of the op1_feature.h beside it; that and op1_feature_tape.h are kennel
 * 3.3.2's). The services are op1r core exports (tape/tapesvc.c), the hooks in cp_tool.c.
 * Copyright (C) 2026 pcppcp. GPL-3.0-or-later with the OP-1 firmware permission. */
#ifndef CP_COMPAT_H
#define CP_COMPAT_H
#include "../../hvnsg8s/compat/kn_compat.h"                 /* op1_text_ctor_a, op1_dev_scale */
#include <stdint.h>
/* kennel's pool buffer: op1r has no pool, cp_tool.c gives it one (op1_big_alloc, heap 1) at the first service pass */
typedef struct { uint32_t magic, version, min, max; void *ptr; uint32_t size; } op1_bigbuf_t;
#define OP1_BIGBUF(name, mn, mx) op1_bigbuf_t name = { 0x42424E4Bu, 1, (mn), (mx), 0, 0 }
#endif
