/*
 * render1x1svideo.c - 1x1 and 2x1 S-Video (separate luma/chroma) signal renderer
 *
 * This file is part of VICE, the Versatile Commodore Emulator.
 * See README for copyright notice.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA
 *  02111-1307  USA.
 *
 */

/*
    The picture as it comes out of a monitor on the machine's S-Video (luma +
    chroma) output. After the "c64_svideo" shaders of the Denise emulator by
    PiCiJi (the shaders are public domain), written new in C on VICE's colour
    tables, so it works the same under every GPU renderer.

    For each raster line:

    1. palette index -> luma and the two chroma components. The PAL odd line
       phase, tint and saturation are already in VICE's tables.
    2. VIC-II only: the clock lines (PHI0, RAS, CAS) leak into the luma, as
       faint vertical stripes that repeat every 8 pixels
    3. random horizontal offset of the line
    4. luma rise and fall time: the level follows a change with a delay
    5. noise
    6. band limiting: one FIR low pass for luma, one for each chroma component
    7. PAL: chroma averaged with the previous line (delay line), odd line
       offset (Hanover bars). NTSC: no delay line.
    8. conversion to RGB, with VICE's gamma/brightness/contrast tables

    The filters work at two samples per pixel, as in Denise. With scale 2 both
    are kept (GTK3), with scale 1 they are averaged, which is folded into the
    filter coefficients.
*/

#include "vice.h"

#include <math.h>
#include <string.h>

#include "render1x1svideo.h"
#include "types.h"
#include "video.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* longest filter, in half pixels (<CHIP>CRTShaderSVideoBandwidth) */
#define TAPS_MAX    21
/* its reach to each side, in pixels */
#define REACH       ((TAPS_MAX / 2 + 1) / 2)
/* pixels of history the luma rise/fall looks at */
#define LATENCY     3
/* pixels needed on each side of the visible line */
#define PAD         (REACH + LATENCY)
#define LINE_MAX_PX (VIDEO_MAX_OUTPUT_WIDTH + 2 * PAD)

enum { CH_Y, CH_U, CH_V, CH_NUM };

typedef float kernel_t[2 * REACH + 1];  /* [REACH] is the pixel itself */

/* filter coefficients for the left and the right half of a pixel (scale 1: only
   the first is used), kept until the settings or the video standard change */
static kernel_t kernel[CH_NUM][2];
static int kernel_scale = -1;
static int kernel_taps = -1;
static int kernel_pal = -1;

static uint32_t noise_state = 0x2545f491;


/* -1 .. 1 */
static inline float noise(void)
{
    noise_state ^= noise_state << 13;
    noise_state ^= noise_state >> 17;
    noise_state ^= noise_state << 5;
    return (float)(int32_t)noise_state * (1.0f / 2147483648.0f);
}

static double chebyshev_poly(int n, double x)
{
    if (fabs(x) <= 1.0) {
        return cos(n * acos(x));
    }
    /* n is even here, so the sign of x does not matter */
    return cosh(n * acosh(fabs(x)));
}

/* Windowed sinc (Dolph-Chebyshev window, 50 dB) at 2 samples per pixel, then
   made to work on whole pixels. `taps' is odd. cutoff is relative to the sampling
   rate; as in Denise the response is down to half at cutoff / 2. */
static void make_kernel(kernel_t out[2], int taps, double cutoff, int scale)
{
    double fir[TAPS_MAX];
    double sum = 0.0;
    int half = taps / 2;
    int i, k;

    for (i = 0; i < taps; i++) {
        double x = M_PI * cutoff * (i - half);
        double w = 1.0;

        if (taps > 1) {
            double ripple = pow(10.0, 50.0 / 20.0);
            double x0 = cosh(acosh(ripple) / (taps - 1));

            w = ripple;
            for (k = 1; k <= half; k++) {
                w += 2.0 * chebyshev_poly(taps - 1, x0 * cos(M_PI * k / taps))
                     * cos(2.0 * M_PI * (i - half) * k / taps);
            }
        }
        fir[i] = w * (i == half ? 1.0 : sin(x) / x);
        sum += fir[i];
    }

    memset(out, 0, 2 * sizeof(kernel_t));
    /* Half pixel n away from the left half of a pixel lies floor(n / 2) pixels
       away, from the right half floor((n + 1) / 2). */
    for (i = 0; i < taps; i++) {
        int n = i - half + 2 * REACH;       /* never negative */
        float weight = (float)(fir[i] / sum);

        out[0][n / 2] += weight;
        out[1][(n + 1) / 2] += weight;
    }

    if (scale == 1) {
        for (i = 0; i <= 2 * REACH; i++) {
            out[0][i] = 0.5f * (out[0][i] + out[1][i]);
        }
    }
}

static void update_kernels(int taps, int pal, int scale)
{
    /* Denise's sampling rate: four times the colour subcarrier */
    double rate = 4.0 * (pal ? 4433618.75 : 3579545.0);

    taps |= 1;
    if (taps > TAPS_MAX) {
        taps = TAPS_MAX;
    }
    if (taps == kernel_taps && pal == kernel_pal && scale == kernel_scale) {
        return;
    }
    make_kernel(kernel[CH_Y], taps, (pal ? 5.0e6 : 4.2e6) / rate, scale);
    /* PAL U and V, NTSC I and Q */
    make_kernel(kernel[CH_U], taps, (pal ? 1.3e6 : 1.5e6) / rate, scale);
    make_kernel(kernel[CH_V], taps, (pal ? 1.3e6 : 0.5e6) / rate, scale);
    kernel_taps = taps;
    kernel_pal = pal;
    kernel_scale = scale;
}

static void band_limit(const float *in, float *out, int width, int scale, kernel_t *k)
{
    static float sum[VIDEO_MAX_OUTPUT_WIDTH];
    int half, x, i;

    for (half = 0; half < scale; half++) {
        for (x = 0; x < width; x++) {
            sum[x] = 0.0f;
        }
        for (i = 0; i <= 2 * REACH; i++) {
            const float *from = in + i - REACH;
            const float weight = k[half][i];

            if (weight == 0.0f) {
                continue;       /* short filters */
            }
            for (x = 0; x < width; x++) {
                sum[x] += from[x] * weight;
            }
        }
        for (x = 0; x < width; x++) {
            out[x * scale + half] = sum[x];
        }
    }
}

/* Luma of one pixel after the rise/fall delay. y[-3] .. y[0] are the levels
   sent; a change is followed in steps of 1/rise (or 1/fall) of its height. */
static inline float luma_follow(const float *y, float rise, float fall)
{
    float level = y[-LATENCY];
    float step = 0.0f;
    int i;

    for (i = -LATENCY + 1; i <= 0; i++) {
        float target = y[i];

        if (target != y[i - 1]) {
            step = target - level;
        }
        if (target > level) {
            level += step * rise;
            if (level > target) {
                level = target;
            }
        } else if (target < level) {
            level += step * fall;
            if (level < target) {
                level = target;
            }
        }
    }
    return level;
}

/* shift a line sideways by a fraction of a pixel or more */
static void shift_line(float *line, int total, float offset)
{
    static float tmp[LINE_MAX_PX];
    int whole = (int)floorf(offset);
    float frac = offset - (float)whole;
    int x;

    memcpy(tmp, line, total * sizeof(float));
    for (x = 0; x < total; x++) {
        int a = x + whole;
        int b = a + 1;

        a = a < 0 ? 0 : (a >= total ? total - 1 : a);
        b = b < 0 ? 0 : (b >= total ? total - 1 : b);
        line[x] = tmp[a] + (tmp[b] - tmp[a]) * frac;
    }
}

/* steps 1 to 6: one raster line to band limited luma and chroma, 0 .. 255 */
static void signal_line(const video_render_color_tables_t *color_tab,
                        const uint8_t *line, int xs, int width, int pitchs,
                        int odd, int pal, int scale, const video_render_config_t *config,
                        float out[CH_NUM][VIDEO_MAX_OUTPUT_WIDTH])
{
    static float sent[CH_NUM][LINE_MAX_PX];
    static float luma[LINE_MAX_PX];
    /* only PAL switches phase between the lines */
    const int32_t *utable = pal && odd ? color_tab->cbtable_odd : color_tab->cbtable;
    const int32_t *vtable = pal && odd ? color_tab->crtable_odd : color_tab->crtable;
    /* the NTSC tables have one bit less */
    const float yscale = pal ? 1.0f / 65536.0f : 1.0f / 32768.0f;
    const float cscale = pal ? 1.0f / 256.0f : 1.0f / 128.0f;
    const float rise = 10.0f / (float)config->crt_shader_svideo_rise;
    const float fall = 10.0f / (float)config->crt_shader_svideo_fall;
    const float ynoise = (float)config->crt_shader_svideo_luma_noise * 2.55f;
    const float cnoise = (float)config->crt_shader_svideo_chroma_noise * 2.55f;
    const int total = width + 2 * PAD;
    int x, ch;

    for (x = 0; x < total; x++) {
        int pos = xs - PAD + x;
        uint8_t c;

        pos = pos < 0 ? 0 : (pos >= pitchs ? pitchs - 1 : pos);
        c = line[pos];
        /* the weights of VICE's own luma blur add up to this: no blur */
        sent[CH_Y][x] = (float)(2 * color_tab->ytablel[c] + color_tab->ytableh[c]) * yscale;
        sent[CH_U][x] = (float)utable[c] * cscale;
        sent[CH_V][x] = (float)vtable[c] * cscale;
    }

    if (config->crt_shader_svideo_stripes > 0
        && config->chip_name != NULL && strcmp(config->chip_name, "VICII") == 0) {
        float amount = (float)config->crt_shader_svideo_stripes * 0.1f;
        float gain[8];

        /* the display window starts at a multiple of 8, with the second half
           (PHI0 high) of a clock cycle */
        amount = 1.0f - amount * amount * 0.0001f;
        for (x = 0; x < 8; x++) {
            gain[x] = 1.0f;
            if (x < 4) {            /* PHI0 */
                gain[x] *= amount;
            }
            if (x & 2) {            /* CAS */
                gain[x] *= amount;
            }
            if (x & 3) {            /* RAS */
                gain[x] *= amount;
            }
        }
        /* right to left: looks at the unchanged level two pixels before */
        for (x = total - 1; x >= 2; x--) {
            if (sent[CH_Y][x - 2] > 0.0f) {
                sent[CH_Y][x] *= gain[(xs - PAD + x) & 7];
            }
        }
    }

    if (config->crt_shader_svideo_jitter > 0) {
        float amount = (float)config->crt_shader_svideo_jitter * 0.1f;
        float offset = noise() * amount * amount * 0.0001f * (float)width;

        for (ch = 0; ch < CH_NUM; ch++) {
            shift_line(sent[ch], total, offset);
        }
    }

    for (x = LATENCY; x < total; x++) {
        luma[x] = luma_follow(&sent[CH_Y][x], rise, fall);
    }

    if (ynoise > 0.0f) {
        for (x = LATENCY; x < total; x++) {
            luma[x] += noise() * ynoise;
        }
    }
    if (cnoise > 0.0f) {
        for (x = LATENCY; x < total; x++) {
            sent[CH_U][x] += noise() * cnoise;
            sent[CH_V][x] += noise() * cnoise;
        }
    }

    band_limit(luma + PAD, out[CH_Y], width, scale, kernel[CH_Y]);
    band_limit(sent[CH_U] + PAD, out[CH_U], width, scale, kernel[CH_U]);
    band_limit(sent[CH_V] + PAD, out[CH_V], width, scale, kernel[CH_V]);
}

/* index into the gamma tables, which cover -256 .. 511 */
static inline int level(float v)
{
    int i = (int)(v + 256.0f + 1.0f / 256.0f);

    return i < 0 ? 0 : (i > 767 ? 767 : i);
}

void render_32_1x1_svideo(video_render_color_tables_t *color_tab,
                          const uint8_t *src, uint8_t *trg,
                          int width, int height,
                          int xs, int ys, int xt, int yt,
                          int pitchs, int pitcht,
                          int pal, int scale, video_render_config_t *config)
{
    static float lines[2][CH_NUM][VIDEO_MAX_OUTPUT_WIDTH];
    float (*now)[VIDEO_MAX_OUTPUT_WIDTH] = lines[0];
    float (*before)[VIDEO_MAX_OUTPUT_WIDTH] = lines[1];
    /* "U only" delay line (1084 style): V is not mixed */
    const int v_delay = config->video_resources.delaylinetype != 1;
    /* chroma gain of odd lines, as in render1x1pal.c */
    const float odd_gain = (float)config->video_resources.pal_oddlines_offset
                           * (1.5f / 2000.0f) + 0.25f;
    int pixels;     /* emulated pixels per line; width counts samples */
    int x, y;

    if (width > VIDEO_MAX_OUTPUT_WIDTH) {
        width = VIDEO_MAX_OUTPUT_WIDTH;
    }
    pixels = width / scale;
    width = pixels * scale;

    update_kernels(config->crt_shader_svideo_bandwidth, pal, scale);

    if (pal) {
        /* fill the delay line */
        int first = ys > 0 ? ys - 1 : ys;

        signal_line(color_tab, src + pitchs * first, xs, pixels, pitchs,
                    (ys - 1) & 1, pal, scale, config, before);
    }

    for (y = ys; y < ys + height; y++) {
        uint32_t *out = (uint32_t *)(trg + pitcht * (yt + y - ys)) + xt;
        const float *yl = now[CH_Y];
        const float *ul = now[CH_U];
        const float *vl = now[CH_V];

        signal_line(color_tab, src + pitchs * y, xs, pixels, pitchs, y & 1, pal, scale, config, now);

        if (pal) {
            const float *u0 = before[CH_U];
            const float *v0 = v_delay ? before[CH_V] : vl;
            const float gain = 0.5f * ((y & 1) ? odd_gain : 1.0f);
            float (*swap)[VIDEO_MAX_OUTPUT_WIDTH];

            for (x = 0; x < width; x++) {
                float u = (ul[x] + u0[x]) * gain;
                float v = (vl[x] + v0[x]) * gain;

                out[x] = color_tab->gamma_red[level(yl[x] + v)]
                         | color_tab->gamma_grn[level(yl[x] - (50.0f * u + 130.0f * v) * (1.0f / 256.0f))]
                         | color_tab->gamma_blu[level(yl[x] + u)]
                         | color_tab->alpha;
            }
            swap = before;
            before = now;
            now = swap;
        } else {
            for (x = 0; x < width; x++) {
                float i = ul[x];
                float q = vl[x];

                /* Sony matrix, the constants of render1x1ntsc.c */
                out[x] = color_tab->gamma_red[level(yl[x] + (209.0f * i + 41.0f * q) * (1.0f / 128.0f))]
                         | color_tab->gamma_grn[level(yl[x] - (48.0f * i + 69.0f * q) * (1.0f / 128.0f))]
                         | color_tab->gamma_blu[level(yl[x] - (139.0f * i - 215.0f * q) * (1.0f / 128.0f))]
                         | color_tab->alpha;
            }
        }
    }
}
