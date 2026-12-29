/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * GPU CRT shader by Jarkko Lehti, part of VICE.
 */
#version 150
#if defined(GL_EXT_control_flow_attributes)
#extension GL_EXT_control_flow_attributes : require
#define SPIRV_CROSS_FLATTEN [[flatten]]
#define SPIRV_CROSS_BRANCH [[dont_flatten]]
#define SPIRV_CROSS_UNROLL [[unroll]]
#define SPIRV_CROSS_LOOP [[dont_unroll]]
#else
#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_UNROLL
#define SPIRV_CROSS_LOOP
#endif

layout(std140) uniform params
{
    vec4 rect;
    vec4 bg;
    vec2 frame;
    vec2 flip;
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
    vec3 tint;
    float view_height;
    float mask_bend;
    float edge_bow;
    float hscale;
    float cylinder;
    float damper;
    float damper_strength;
    float damper_pad0;
    float damper_pad1;
} _79;

uniform sampler2D SPIRV_Cross_CombinedhistorySPIRV_Cross_DummySampler;
uniform sampler2D SPIRV_Cross_CombinedglowSPIRV_Cross_DummySampler;

out vec4 _entryPointOutput;

vec3 texel(int x, int y)
{
    return texelFetch(SPIRV_Cross_CombinedhistorySPIRV_Cross_DummySampler, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_79.frame) - ivec2(1)), 0).xy, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_79.frame) - ivec2(1)), 0).z).xyz;
}

vec3 line_at(float x, int y)
{
    float fx = x - 0.5;
    float x0 = floor(fx);
    float t = (_79.hscale > 1.5) ? (fx - x0) : clamp((((fx - x0) - 0.5) * _79.sharpness) + 0.5, 0.0, 1.0);
    int param = int(x0);
    int param_1 = y;
    int param_2 = int(x0) + 1;
    int param_3 = y;
    return mix(texel(param, param_1), texel(param_2, param_3), vec3(t));
}

float samples()
{
    return max(_79.hscale, 1.0);
}

vec3 beam(float d, vec3 c)
{
    vec3 sigma = mix(vec3(_79.beam_dark), vec3(_79.beam_bright), sqrt(c));
    sigma = max(sigma, c * 0.398942291736602783203125);
    return (c * exp(vec3((-0.5) * (d * d)) / (sigma * sigma))) / (sigma * 2.5066282749176025390625);
}

vec3 scan_light(vec2 s)
{
    float fy = s.y - 0.5;
    float y0 = floor(fy);
    float d = fy - y0;
    float param = s.x;
    int param_1 = int(y0);
    vec3 l0 = line_at(param, param_1);
    float param_2 = s.x;
    int param_3 = int(y0) + 1;
    vec3 l1 = line_at(param_2, param_3);
    vec3 flat_lines = mix(l0, l1, vec3(clamp((((d - 0.5) * _79.sharpness) * samples()) + 0.5, 0.0, 1.0)));
    float param_4 = d;
    vec3 param_5 = l0;
    float param_6 = 1.0 - d;
    vec3 param_7 = l1;
    vec3 lines = beam(param_4, param_5) + beam(param_6, param_7);
    return mix(flat_lines, lines, vec3(_79.scanlines));
}

float filter_below(float t, float soft)
{
    if (soft < 0.5)
    {
        return clamp(t + 0.5, 0.0, 1.0);
    }
    float c = clamp(t, -1.0, 1.0);
    return (c < 0.0) ? ((0.5 * (c + 1.0)) * (c + 1.0)) : (1.0 - ((0.5 * (1.0 - c)) * (1.0 - c)));
}

vec3 phosphor_at(vec2 p)
{
    float n = max(_79.mask_size, 2.0);
    float x = p.x;
    float y = p.y;
    float gap = 0.0;
    if (_79.mask_type > 2.5)
    {
        x += (mod(floor(y / _79.mask_size), 2.0) * floor(n * 0.5));
        if ((n > 2.5) && (mod(y, n) > (n - 1.5)))
        {
            gap = 1.0;
        }
    }
    else
    {
        if (_79.mask_type > 1.5)
        {
            float h = n + 1.0;
            y += (mod(floor(x / n), 2.0) * floor(h * 0.5));
            if (mod(y, h) > (h - 1.5))
            {
                gap = 1.0;
            }
        }
    }
    float k = mod(x, n);
    vec3 m;
    if (n < 2.5)
    {
        bvec3 _354 = bvec3(k < 0.5);
        m = vec3(_354.x ? vec3(1.0, 0.0, 1.0).x : vec3(0.0, 1.0, 0.0).x, _354.y ? vec3(1.0, 0.0, 1.0).y : vec3(0.0, 1.0, 0.0).y, _354.z ? vec3(1.0, 0.0, 1.0).z : vec3(0.0, 1.0, 0.0).z);
    }
    else
    {
        float i = ((n > 3.5) && (n < 4.5)) ? k : floor((k * 3.0) / n);
        m = vec3(step(abs(i), 0.5), step(abs(i - 1.0), 0.5), step(abs(i - 2.0), 0.5));
    }
    return m * (1.0 - gap);
}

float stripe_weight(float d, float h)
{
    float w = max(1.0 - (abs(d) / h), 0.0);
    if (h > 1.0)
    {
        float f = d - floor(d);
        float norm = 0.0;
        SPIRV_CROSS_UNROLL
        for (int j = -2; j <= 2; j++)
        {
            norm += max(1.0 - (abs(f - float(j)) / h), 0.0);
        }
        w /= norm;
    }
    return w;
}

vec3 phosphor_bent(vec2 p, vec2 centre, vec2 stretch)
{
    float soft = float(_79.mask_bend > 1.5);
    float h = (soft > 0.5) ? 1.5 : 1.0;
    float v = (centre.y + (((p.y + 0.5) - centre.y) * stretch.y)) + 5040.0;
    float jb = floor(v);
    float ub = floor((centre.x + (((p.x + 0.5) - centre.x) * stretch.x)) + 5040.0);
    vec3 sub = vec3(0.16666667163372039794921875, 0.5, 0.833333313465118408203125);
    vec3 u = (vec3(centre.x) + (((vec3(p.x) + sub) - vec3(centre.x)) * stretch.x)) + vec3(5040.0);
    vec3 m = vec3(0.0);
    SPIRV_CROSS_UNROLL
    for (int dj = -2; dj <= 2; dj++)
    {
        float j = jb + float(dj);
        float param = ((j + 1.0) - v) / stretch.y;
        float param_1 = soft;
        float param_2 = (j - v) / stretch.y;
        float param_3 = soft;
        float wy = filter_below(param, param_1) - filter_below(param_2, param_3);
        SPIRV_CROSS_UNROLL
        for (int di = -2; di <= 2; di++)
        {
            float i = ub + float(di);
            vec2 param_4 = vec2(i, j);
            vec3 on = phosphor_at(param_4);
            vec3 d = (u - (vec3(i) + sub)) / vec3(stretch.x);
            float param_5 = d.x;
            float param_6 = h;
            float param_7 = d.y;
            float param_8 = h;
            float param_9 = d.z;
            float param_10 = h;
            vec3 wx = vec3(stripe_weight(param_5, param_6), stripe_weight(param_7, param_8), stripe_weight(param_9, param_10));
            m += ((on * wx) * wy);
        }
    }
    return m / vec3(stretch.x);
}

vec3 glow_texel(int x, int y)
{
    return texelFetch(SPIRV_Cross_CombinedglowSPIRV_Cross_DummySampler, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_79.frame) - ivec2(1)), 0).xy, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_79.frame) - ivec2(1)), 0).z).xyz;
}

vec3 glow_at(vec2 s)
{
    vec2 f = s - vec2(0.5);
    vec2 i0 = floor(f);
    vec2 t = f - i0;
    int x = int(i0.x);
    int y = int(i0.y);
    int param = x;
    int param_1 = y;
    int param_2 = x + 1;
    int param_3 = y;
    vec3 top = mix(glow_texel(param, param_1), glow_texel(param_2, param_3), vec3(t.x));
    int param_4 = x;
    int param_5 = y + 1;
    int param_6 = x + 1;
    int param_7 = y + 1;
    vec3 bottom = mix(glow_texel(param_4, param_5), glow_texel(param_6, param_7), vec3(t.x));
    return mix(top, bottom, vec3(t.y));
}

vec4 _ps_screen(inout vec4 pos)
{
    pos.y = _79.view_height - pos.y;
    vec2 size = _79.rect.zw - _79.rect.xy;
    vec2 c = (((pos.xy - _79.rect.xy) / size) * 2.0) - vec2(1.0);
    bool inside = all(lessThanEqual(abs(c), vec2(1.0)));
    vec2 bend = vec2((_79.cylinder > 0.5) ? 0.0 : 1.0, 1.0);
    vec2 stretch = vec2(1.0) + (((bend * _79.curvature) * c.yx) * c.yx);
    vec2 _809 = c * (vec2(1.0) + (((bend * (_79.curvature + _79.edge_bow)) * c.yx) * c.yx));
    vec2 _812 = c * stretch;
    bvec2 _813 = bvec2(_79.edge_bow > 0.0);
    vec2 ce = vec2(_813.x ? _809.x : _812.x, _813.y ? _809.y : _812.y);
    c *= stretch;
    float r = (_79.corner * min(size.x, size.y)) * 0.5;
    vec2 q = (((abs(ce) - vec2(1.0)) * size) * 0.5) + vec2(r);
    float dist = (length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0)) - r;
    float mask = clamp(0.5 - dist, 0.0, 1.0);
    vec2 uv = mix((c * 0.5) + vec2(0.5), vec2(0.5) - (c * 0.5), _79.flip);
    vec2 s = uv * _79.frame;
    vec2 param = s;
    vec3 lit = scan_light(param);
    if (_79.convergence > 0.0)
    {
        float off = _79.convergence * (0.300000011920928955078125 + (0.3499999940395355224609375 * dot(c, c)));
        off *= samples();
        vec2 param_1 = s + vec2(off, 0.0);
        lit.x = scan_light(param_1).x;
        vec2 param_2 = s - vec2(off, 0.0);
        lit.z = scan_light(param_2).z;
    }
    float vig = 1.0 - (_79.vignette * (1.0 - ((1.0 - ((0.5 * c.x) * c.x)) * (1.0 - ((0.5 * c.y) * c.y)))));
    lit *= vig;
    if (_79.mask_type > 0.5)
    {
        vec3 ph;
        SPIRV_CROSS_BRANCH
        if (_79.mask_bend > 0.5)
        {
            vec2 param_3 = floor(pos.xy);
            vec2 param_4 = (_79.rect.xy + _79.rect.zw) * 0.5;
            vec2 param_5 = stretch;
            ph = phosphor_bent(param_3, param_4, param_5);
        }
        else
        {
            vec2 param_6 = floor(pos.xy);
            ph = phosphor_at(param_6);
        }
        vec3 on = lit * _79.mask_light;
        vec3 spill = max(on - vec3(1.0), vec3(0.0)) * _79.mask_spill;
        lit = mix((lit * _79.mask_dark) + spill, min(on, vec3(1.0)), ph);
    }
    if (_79.damper > 0.5)
    {
        float wire = ((_79.damper > 1.5) ? abs(c.y) : c.y) - 0.3333333432674407958984375;
        float w = ((wire * size.y) * 0.5) / max(size.y * 0.00039999998989515006542205810546875, 0.60000002384185791015625);
        lit *= (1.0 - (_79.damper_strength * exp(((-0.5) * w) * w)));
    }
    if (_79.halation > 0.0)
    {
        vec2 param_7 = s;
        lit = mix(lit, glow_at(param_7) * vig, vec3(_79.halation));
    }
    lit *= _79.tint;
    bvec3 _1071 = bvec3(inside);
    vec3 outside = vec3(_1071.x ? vec3(0.0).x : _79.bg.xyz.x, _1071.y ? vec3(0.0).y : _79.bg.xyz.y, _1071.z ? vec3(0.0).z : _79.bg.xyz.z);
    vec3 rgb = pow(clamp(lit, vec3(0.0), vec3(1.0)), vec3(1.0 / _79.gamma));
    return vec4(mix(outside, rgb, vec3(mask)), 1.0);
}

void main()
{
    vec4 pos = gl_FragCoord;
    vec4 param = pos;
    vec4 _1103 = _ps_screen(param);
    _entryPointOutput = _1103;
}
