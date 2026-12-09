/* stock-font page text (screens/stxt.c): slot ranges per page; a slot keeps its position / colour from its first use */
#include <stdint.h>
enum { ST_SETTINGS = 0, ST_USBOUT = 6, ST_SCALE = 12, ST_FXROUTE = 18, ST_USBOUT2 = 23, ST_SCENES = 25, ST_SCNHOLD = 34, ST_SLOTS = 60 };
#ifdef OP1_HOST
__attribute__((weak)) void host_st_text(int32_t x_q10, int32_t y_px, const uint8_t *rgba, const char *s);   /* a preview records it */
static inline void st_text(void *r, int slot, int32_t x, int32_t y, const uint8_t *c, const char *s)
{ (void)r; (void)slot; if (host_st_text) host_st_text(x, y, c, s); }   /* host tests: logic only; previews: the text */
#else
void st_text(void *r, int slot, int32_t x_q10, int32_t y_px, const uint8_t *rgba, const char *s);
#endif
