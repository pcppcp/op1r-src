#ifndef ESC_MOD_RANGE_H
#define ESC_MOD_RANGE_H

/* Base is already within [minimum, maximum]. Depth is in thousandths;
 * 1000 uses all available travel in the direction of the signal.
 * Both signed Q15 peaks map to full travel. The depth conversion rounds
 * 32768/1000 in fixed point with less than one Q15 step of error.
 */
static inline int esc_mod_range(int base, int minimum, int maximum,
                                int signal, int depth)
{
    if (depth <= 0 || signal == 0)
        return base;
    unsigned headroom = (unsigned)(signal < 0 ? base - minimum : maximum - base);
    unsigned magnitude = (unsigned)(signal < 0 ? -signal : signal);
    if (magnitude == 32767u)
        ++magnitude;
    unsigned depth_q15 = (unsigned)(depth >= 1000 ? 32768 : (depth * 33554 + 512) >> 10);
    unsigned strength_q15 = (magnitude * depth_q15 + 16384u) >> 15;
    int offset = (int)((headroom * strength_q15 + 16384u) >> 15);
    return signal < 0 ? base - offset : base + offset;
}
#endif
