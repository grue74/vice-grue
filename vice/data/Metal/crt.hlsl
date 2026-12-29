/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * GPU CRT shader by Jarkko Lehti, part of VICE.
 */
cbuffer params : register(b0)
{
    float4 rect;
    float4 bg;
    float2 frame;
    float2 flip;
    float decay;
    float gamma;
    float interlaced;
    float curvature;
    float corner;
    float scanlines;
    float sharpness;
    float beam_dark;
    float beam_bright;
    float mask_type;
    float mask_size;
    float mask_dark;
    float mask_light;
    float mask_spill;
    float halation;
    float vignette;
    float decay_g;
    float decay_b;
    float convergence;
    float mono;
    float3 tint;
    float view_height;
    float mask_bend;
    float edge_bow;
    float hscale;
    float cylinder;
    float damper;
    float damper_strength;
    float damper_pad0;
    float damper_pad1;
};
Texture2D<float4> frame0 : register(t0);
Texture2D<float4> frame1 : register(t1);
Texture2D<float4> history : register(t2);
Texture2D<float4> glow : register(t3);

float4 vs_main(uint id : SV_VertexID) : SV_Position
{
    float2 uv = float2((id << 1) & 2, id & 2);
    return float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float4 ps_afterglow(float4 pos : SV_Position) : SV_Target
{
    int3 p = int3(pos.xy, 0);
    float4 c = frame0.Load(p);
    float3 rgb = c.rgb;
    if (interlaced > 0.5) rgb = lerp(frame1.Load(p).rgb, c.rgb, c.a);
    if (mono > 0.5) rgb = dot(rgb, float3(0.299, 0.587, 0.114));
    float3 lit = pow(saturate(rgb), gamma);
    return float4(max(lit, history.Load(p).rgb * float3(decay, decay_g, decay_b)), 1.0);
}

float3 texel(int x, int y)
{
    return history.Load(int3(clamp(int2(x, y), int2(0, 0), int2(frame) - 1), 0)).rgb;
}

/* samples of the emulated frame per emulated pixel across: 2 with the S-Video
   emulation (half pixels), otherwise 1 (or 0, not set) */
float samples()
{
    return max(hscale, 1.0);
}

float3 line_at(float x, int y)
{
    float fx = x - 0.5;
    float x0 = floor(fx);
    /* half pixels are samples of a band limited signal: no hard pixel edges */
    float t = hscale > 1.5 ? fx - x0 : saturate((fx - x0 - 0.5) * sharpness + 0.5);
    return lerp(texel((int)x0, y), texel((int)x0 + 1, y), t);
}

float3 beam(float d, float3 c)
{
    float3 sigma = lerp(beam_dark, beam_bright, sqrt(c));
    sigma = max(sigma, c * 0.3989423);
    return c * exp(-0.5 * (d * d) / (sigma * sigma)) / (sigma * 2.5066283);
}

float3 scan_light(float2 s)
{
    float fy = s.y - 0.5;
    float y0 = floor(fy);
    float d = fy - y0;
    float3 l0 = line_at(s.x, int(y0));
    float3 l1 = line_at(s.x, int(y0) + 1);
    float3 flat_lines = lerp(l0, l1, saturate((d - 0.5) * sharpness * samples() + 0.5));
    float3 lines = beam(d, l0) + beam(1.0 - d, l1);
    return lerp(flat_lines, lines, scanlines);
}

float3 phosphor_at(float2 p)
{
    /* size 1 (dot mask only): size 2 with its rows one pixel high */
    float n = max(mask_size, 2.0);
    float x = p.x;
    float y = p.y;
    float gap = 0.0;
    if (mask_type > 2.5) {
        x += fmod(floor(y / mask_size), 2.0) * floor(n * 0.5);
        if (n > 2.5 && fmod(y, n) > n - 1.5) gap = 1.0;
    } else if (mask_type > 1.5) {
        float h = n + 1.0;
        y += fmod(floor(x / n), 2.0) * floor(h * 0.5);
        if (fmod(y, h) > h - 1.5) gap = 1.0;
    }
    float k = fmod(x, n);
    float3 m;
    if (n < 2.5) {
        m = k < 0.5 ? float3(1.0, 0.0, 1.0) : float3(0.0, 1.0, 0.0);
    } else {
        float i = n > 3.5 && n < 4.5 ? k : floor(k * 3.0 / n);
        m = float3(step(abs(i), 0.5), step(abs(i - 1.0), 0.5), step(abs(i - 2.0), 0.5));
    }
    return m * (1.0 - gap);
}

/* A bent stripe's share of one subpixel, d screen pixels from it: a tent of
   half-width h. Wider than the subpixel spacing (h > 1) it is divided by the
   sum of its samples at this position, so every stripe gives the same light
   wherever it falls. */
float stripe_weight(float d, float h)
{
    float w = max(1.0 - abs(d) / h, 0.0);
    if (h > 1.0) {
        float f = d - floor(d);
        float norm = 0.0;
        [unroll] for (int j = -2; j <= 2; j++) {
            norm += max(1.0 - abs(f - (float)j) / h, 0.0);
        }
        w /= norm;
    }
    return w;
}

/* Share of a screen-space filter (in pixels) that lies below t: crisp is a
   one pixel box, soft a tent of half-width 1. */
float filter_below(float t, float soft)
{
    if (soft < 0.5) {
        return saturate(t + 0.5);
    }
    float c = clamp(t, -1.0, 1.0);
    return c < 0.0 ? 0.5 * (c + 1.0) * (c + 1.0) : 1.0 - 0.5 * (1.0 - c) * (1.0 - c);
}

/* The phosphor mask bent with the picture (mask_bend 1 = crisp, 2 = soft).
   The phosphors are on the glass, so they follow the picture's curvature:
   the straight mask's pattern is laid out in picture coordinates (on the
   picture's centre lines exactly where the straight mask has it) and
   filtered onto the screen. Across, each phosphor stripe goes onto its
   channel's own subpixels (R, G, B from left to right in a window pixel)
   with a tent, so stripes slide a third of a pixel at a time. Down, each
   row of the pattern counts by how much of the filter it covers, so the
   gaps of the slot and dot masks slide between pixel rows instead of
   jumping; these shares add up to 1, so the grille's continuous stripes
   are unchanged. A stripe's light is divided by the picture's horizontal
   squeeze, keeping the mask's average brightness. stretch is the picture's
   scale at this pixel (x: 1 + curvature * y^2, y: 1 + curvature * x^2).
   5040 is a multiple of every pattern's period, keeping the coordinates
   positive for fmod() without moving the pattern. */
float3 phosphor_bent(float2 p, float2 centre, float2 stretch)
{
    float soft = mask_bend > 1.5 ? 1.0 : 0.0;
    float h = soft > 0.5 ? 1.5 : 1.0;
    float v = centre.y + (p.y + 0.5 - centre.y) * stretch.y + 5040.0;
    float jb = floor(v);
    float ub = floor(centre.x + (p.x + 0.5 - centre.x) * stretch.x + 5040.0);
    float3 sub = float3(0.5, 1.5, 2.5) / 3.0;
    float3 u = centre.x + (p.x + sub - centre.x) * stretch.x + 5040.0;
    float3 m = float3(0.0, 0.0, 0.0);
    [unroll] for (int dj = -2; dj <= 2; dj++) {
        float j = jb + (float)dj;
        float wy = filter_below((j + 1.0 - v) / stretch.y, soft) - filter_below((j - v) / stretch.y, soft);
        [unroll] for (int di = -2; di <= 2; di++) {
            float i = ub + (float)di;
            float3 on = phosphor_at(float2(i, j));
            float3 d = (u - (i + sub)) / stretch.x;
            float3 wx = float3(stripe_weight(d.r, h), stripe_weight(d.g, h), stripe_weight(d.b, h));
            m += on * wx * wy;
        }
    }
    return m / stretch.x;
}

float3 glow_blur(Texture2D<float4> src, float2 p, float2 dir)
{
    float sigma = frame.x / samples() * 0.02;
    float3 sum = float3(0.0, 0.0, 0.0);
    float wsum = 0.0;
    [loop] for (int i = -24; i <= 24; i++) {
        float w = exp(-0.5 * (float)(i * i) / (sigma * sigma));
        int2 q = clamp((int2)(p + dir * (float)i), int2(0, 0), (int2)frame - 1);
        sum += src.Load(int3(q, 0)).rgb * w;
        wsum += w;
    }
    return sum / wsum;
}

float4 ps_glow_h(float4 pos : SV_Position) : SV_Target
{
    return float4(glow_blur(history, floor(pos.xy), float2(samples(), 0.0)), 1.0);
}

float4 ps_glow_v(float4 pos : SV_Position) : SV_Target
{
    return float4(glow_blur(glow, floor(pos.xy), float2(0.0, 1.0)), 1.0);
}

float3 glow_texel(int x, int y)
{
    return glow.Load(int3(clamp(int2(x, y), int2(0, 0), int2(frame) - 1), 0)).rgb;
}

float3 glow_at(float2 s)
{
    float2 f = s - 0.5;
    float2 i0 = floor(f);
    float2 t = f - i0;
    int x = int(i0.x);
    int y = int(i0.y);
    float3 top = lerp(glow_texel(x, y), glow_texel(x + 1, y), t.x);
    float3 bottom = lerp(glow_texel(x, y + 1), glow_texel(x + 1, y + 1), t.x);
    return lerp(top, bottom, t.y);
}

float4 ps_screen(float4 pos : SV_Position) : SV_Target
{
#ifdef VICE_OPENGL
    pos.y = view_height - pos.y;
#endif
    float2 size = rect.zw - rect.xy;
    float2 c = (pos.xy - rect.xy) / size * 2.0 - 1.0;
    bool inside = all(abs(c) <= 1.0);
    /* a cylindrical tube (Trinitron) is straight from top to bottom: only
       the rows bend, the sides and the grille's stripes stay straight */
    float2 bend = float2(cylinder > 0.5 ? 0.0 : 1.0, 1.0);
    float2 stretch = 1.0 + curvature * bend * c.yx * c.yx;
    /* the edge of the lit area: like the picture, or bowed further in
       towards the corners (edge_bow); the middle of each side stays */
    float2 ce = edge_bow > 0.0 ? c * (1.0 + (curvature + edge_bow) * bend * c.yx * c.yx) : c * stretch;
    c *= stretch;
    float r = corner * min(size.x, size.y) * 0.5;
    float2 q = (abs(ce) - 1.0) * size * 0.5 + r;
    float dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
    float mask = saturate(0.5 - dist);
    float2 uv = lerp(c * 0.5 + 0.5, 0.5 - c * 0.5, flip);
    float2 s = uv * frame;
    float3 lit = scan_light(s);
    if (convergence > 0.0) {
        float off = convergence * (0.3 + 0.35 * dot(c, c));
        off *= samples();
        lit.r = scan_light(s + float2(off, 0.0)).r;
        lit.b = scan_light(s - float2(off, 0.0)).b;
    }
    float vig = 1.0 - vignette * (1.0 - (1.0 - 0.5 * c.x * c.x) * (1.0 - 0.5 * c.y * c.y));
    lit *= vig;
    if (mask_type > 0.5) {
        /* a real branch: ?: would run both, and the bent mask is costly */
        float3 ph;
        [branch] if (mask_bend > 0.5) {
            ph = phosphor_bent(floor(pos.xy), (rect.xy + rect.zw) * 0.5, stretch);
        } else {
            ph = phosphor_at(floor(pos.xy));
        }
        float3 on = lit * mask_light;
        float3 spill = max(on - 1.0, 0.0) * mask_spill;
        lit = lerp(lit * mask_dark + spill, min(on, 1.0), ph);
    }
    if (damper > 0.5) {
        /* shadow of the damper wires across an aperture grille: one wire two
           thirds down, or two at a third and two thirds. The light scattered
           in the glass (halation) comes on top. */
        float wire = (damper > 1.5 ? abs(c.y) : c.y) - 1.0 / 3.0;
        float w = wire * size.y * 0.5 / max(size.y * 0.0004, 0.6);
        lit *= 1.0 - damper_strength * exp(-0.5 * w * w);
    }
    if (halation > 0.0) lit = lerp(lit, glow_at(s) * vig, halation);
    lit *= tint;
    float3 outside = inside ? float3(0.0, 0.0, 0.0) : bg.rgb;
    float3 rgb = pow(saturate(lit), 1.0 / gamma);
    return float4(lerp(outside, rgb, mask), 1.0);
}
