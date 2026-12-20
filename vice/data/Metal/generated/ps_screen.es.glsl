#version 300 es
/*
 * SPDX-License-Identifier: GPL-2.0-or-later
 * GPU CRT shader by Jarkko Lehti, part of VICE.
 */
precision mediump float;
precision highp int;

layout(std140) uniform params
{
    highp vec4 rect;
    highp vec4 bg;
    highp vec2 frame;
    highp vec2 flip;
    highp float decay;
    highp float gamma;
    highp float interlaced;
    highp float curvature;
    highp float corner;
    highp float scanlines;
    highp float sharpness;
    highp float beam_dark;
    highp float beam_bright;
    highp float mask_type;
    highp float mask_size;
    highp float mask_dark;
    highp float mask_light;
    highp float mask_spill;
    highp float halation;
    highp float vignette;
    highp float decay_g;
    highp float decay_b;
    highp float convergence;
    highp float mono;
    highp vec3 tint;
    highp float view_height;
    highp float mask_bend;
    highp float mask_pad0;
    highp float mask_pad1;
    highp float mask_pad2;
} _72;

uniform highp sampler2D SPIRV_Cross_CombinedhistorySPIRV_Cross_DummySampler;
uniform highp sampler2D SPIRV_Cross_CombinedglowSPIRV_Cross_DummySampler;

layout(location = 0) out highp vec4 _entryPointOutput;

highp vec3 texel(int x, int y)
{
    return texelFetch(SPIRV_Cross_CombinedhistorySPIRV_Cross_DummySampler, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_72.frame) - ivec2(1)), 0).xy, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_72.frame) - ivec2(1)), 0).z).xyz;
}

highp vec3 line_at(highp float x, int y)
{
    highp float fx = x - 0.5;
    highp float x0 = floor(fx);
    highp float t = clamp((((fx - x0) - 0.5) * _72.sharpness) + 0.5, 0.0, 1.0);
    int param = int(x0);
    int param_1 = y;
    int param_2 = int(x0) + 1;
    int param_3 = y;
    return mix(texel(param, param_1), texel(param_2, param_3), vec3(t));
}

highp vec3 beam(highp float d, highp vec3 c)
{
    highp vec3 sigma = mix(vec3(_72.beam_dark), vec3(_72.beam_bright), sqrt(c));
    sigma = max(sigma, c * 0.398942291736602783203125);
    return (c * exp(vec3((-0.5) * (d * d)) / (sigma * sigma))) / (sigma * 2.5066282749176025390625);
}

highp vec3 scan_light(highp vec2 s)
{
    highp float fy = s.y - 0.5;
    highp float y0 = floor(fy);
    highp float d = fy - y0;
    highp float param = s.x;
    int param_1 = int(y0);
    highp vec3 l0 = line_at(param, param_1);
    highp float param_2 = s.x;
    int param_3 = int(y0) + 1;
    highp vec3 l1 = line_at(param_2, param_3);
    highp vec3 flat_lines = mix(l0, l1, vec3(clamp(((d - 0.5) * _72.sharpness) + 0.5, 0.0, 1.0)));
    highp float param_4 = d;
    highp vec3 param_5 = l0;
    highp float param_6 = 1.0 - d;
    highp vec3 param_7 = l1;
    highp vec3 lines = beam(param_4, param_5) + beam(param_6, param_7);
    return mix(flat_lines, lines, vec3(_72.scanlines));
}

highp vec3 phosphor_at(highp vec2 p)
{
    highp float n = _72.mask_size;
    highp float x = p.x;
    highp float y = p.y;
    highp float gap = 0.0;
    if (_72.mask_type > 2.5)
    {
        x += (mod(floor(y / n), 2.0) * floor(n * 0.5));
        if ((n > 2.5) && (mod(y, n) > (n - 1.5)))
        {
            gap = 1.0;
        }
    }
    else
    {
        if (_72.mask_type > 1.5)
        {
            highp float h = n + 1.0;
            y += (mod(floor(x / n), 2.0) * floor(h * 0.5));
            if (mod(y, h) > (h - 1.5))
            {
                gap = 1.0;
            }
        }
    }
    highp float k = mod(x, n);
    highp vec3 m;
    if (n < 2.5)
    {
        bvec3 _330 = bvec3(k < 0.5);
        m = vec3(_330.x ? vec3(1.0, 0.0, 1.0).x : vec3(0.0, 1.0, 0.0).x, _330.y ? vec3(1.0, 0.0, 1.0).y : vec3(0.0, 1.0, 0.0).y, _330.z ? vec3(1.0, 0.0, 1.0).z : vec3(0.0, 1.0, 0.0).z);
    }
    else
    {
        highp float i = ((n > 3.5) && (n < 4.5)) ? k : floor((k * 3.0) / n);
        m = vec3(step(abs(i), 0.5), step(abs(i - 1.0), 0.5), step(abs(i - 2.0), 0.5));
    }
    return m * (1.0 - gap);
}

highp float stripe_weight(highp float d, highp float h)
{
    highp float w = max(1.0 - (abs(d) / h), 0.0);
    if (h > 1.0)
    {
        highp float f = d - floor(d);
        highp float norm = 0.0;
        for (int j = -2; j <= 2; j++)
        {
            norm += max(1.0 - (abs(f - float(j)) / h), 0.0);
        }
        w /= norm;
    }
    return w;
}

highp vec3 phosphor_bent(highp vec2 p, highp float centre, highp float stretch)
{
    highp float n = _72.mask_size;
    highp float h = (_72.mask_bend > 1.5) ? 1.5 : 1.0;
    highp float period = n / stretch;
    highp vec3 m = vec3(0.0);
    for (int i = 0; i < 6; i++)
    {
        if (float(i) < n)
        {
            highp vec2 param = vec2(float(i), 0.0);
            highp vec3 on = phosphor_at(param);
            for (int ch = 0; ch < 3; ch++)
            {
                highp float sub = (float(ch) + 0.5) / 3.0;
                highp float u = centre + (((p.x + sub) - centre) * stretch);
                highp float e = u - (float(i) + sub);
                highp float d = (e - (n * roundEven(e / n))) / stretch;
                highp float param_1 = d;
                highp float param_2 = h;
                highp float param_3 = d - period;
                highp float param_4 = h;
                highp float param_5 = d + period;
                highp float param_6 = h;
                highp float w = (stripe_weight(param_1, param_2) + stripe_weight(param_3, param_4)) + stripe_weight(param_5, param_6);
                if (ch == 0)
                {
                    m.x += (on.x * w);
                }
                else
                {
                    if (ch == 1)
                    {
                        m.y += (on.y * w);
                    }
                    else
                    {
                        m.z += (on.z * w);
                    }
                }
            }
        }
    }
    return m;
}

highp vec3 glow_texel(int x, int y)
{
    return texelFetch(SPIRV_Cross_CombinedglowSPIRV_Cross_DummySampler, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_72.frame) - ivec2(1)), 0).xy, ivec3(clamp(ivec2(x, y), ivec2(0), ivec2(_72.frame) - ivec2(1)), 0).z).xyz;
}

highp vec3 glow_at(highp vec2 s)
{
    highp vec2 f = s - vec2(0.5);
    highp vec2 i0 = floor(f);
    highp vec2 t = f - i0;
    int x = int(i0.x);
    int y = int(i0.y);
    int param = x;
    int param_1 = y;
    int param_2 = x + 1;
    int param_3 = y;
    highp vec3 top = mix(glow_texel(param, param_1), glow_texel(param_2, param_3), vec3(t.x));
    int param_4 = x;
    int param_5 = y + 1;
    int param_6 = x + 1;
    int param_7 = y + 1;
    highp vec3 bottom = mix(glow_texel(param_4, param_5), glow_texel(param_6, param_7), vec3(t.x));
    return mix(top, bottom, vec3(t.y));
}

highp vec4 _ps_screen(inout highp vec4 pos)
{
    pos.y = _72.view_height - pos.y;
    highp vec2 size = _72.rect.zw - _72.rect.xy;
    highp vec2 c = (((pos.xy - _72.rect.xy) / size) * 2.0) - vec2(1.0);
    bool inside = all(lessThanEqual(abs(c), vec2(1.0)));
    highp float stretch = 1.0 + ((_72.curvature * c.y) * c.y);
    c *= (vec2(1.0) + ((c.yx * _72.curvature) * c.yx));
    highp float r = (_72.corner * min(size.x, size.y)) * 0.5;
    highp vec2 q = (((abs(c) - vec2(1.0)) * size) * 0.5) + vec2(r);
    highp float dist = (length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0)) - r;
    highp float mask = clamp(0.5 - dist, 0.0, 1.0);
    highp vec2 uv = mix((c * 0.5) + vec2(0.5), vec2(0.5) - (c * 0.5), _72.flip);
    highp vec2 s = uv * _72.frame;
    highp vec2 param = s;
    highp vec3 lit = scan_light(param);
    if (_72.convergence > 0.0)
    {
        highp float off = _72.convergence * (0.300000011920928955078125 + (0.3499999940395355224609375 * dot(c, c)));
        highp vec2 param_1 = s + vec2(off, 0.0);
        lit.x = scan_light(param_1).x;
        highp vec2 param_2 = s - vec2(off, 0.0);
        lit.z = scan_light(param_2).z;
    }
    highp float vig = 1.0 - (_72.vignette * (1.0 - ((1.0 - ((0.5 * c.x) * c.x)) * (1.0 - ((0.5 * c.y) * c.y)))));
    lit *= vig;
    if (_72.mask_type > 0.5)
    {
        highp vec2 param_3 = floor(pos.xy);
        highp float param_4 = (_72.rect.x + _72.rect.z) * 0.5;
        highp float param_5 = stretch;
        highp vec3 _851 = phosphor_bent(param_3, param_4, param_5);
        highp vec2 param_6 = floor(pos.xy);
        highp vec3 _856 = phosphor_at(param_6);
        bvec3 _857 = bvec3((_72.mask_bend > 0.5) && (_72.mask_type < 1.5));
        highp vec3 ph = vec3(_857.x ? _851.x : _856.x, _857.y ? _851.y : _856.y, _857.z ? _851.z : _856.z);
        highp vec3 on = lit * _72.mask_light;
        highp vec3 spill = max(on - vec3(1.0), vec3(0.0)) * _72.mask_spill;
        lit = mix((lit * _72.mask_dark) + spill, min(on, vec3(1.0)), ph);
    }
    if (_72.halation > 0.0)
    {
        highp vec2 param_7 = s;
        lit = mix(lit, glow_at(param_7) * vig, vec3(_72.halation));
    }
    lit *= _72.tint;
    bvec3 _913 = bvec3(inside);
    highp vec3 outside = vec3(_913.x ? vec3(0.0).x : _72.bg.xyz.x, _913.y ? vec3(0.0).y : _72.bg.xyz.y, _913.z ? vec3(0.0).z : _72.bg.xyz.z);
    highp vec3 rgb = pow(clamp(lit, vec3(0.0), vec3(1.0)), vec3(1.0 / _72.gamma));
    return vec4(mix(outside, rgb, vec3(mask)), 1.0);
}

void main()
{
    highp vec4 pos = gl_FragCoord;
    highp vec4 param = pos;
    highp vec4 _945 = _ps_screen(param);
    _entryPointOutput = _945;
}
