#ifndef VICE_CRT_SHADER_CONSTANTS_H
#define VICE_CRT_SHADER_CONSTANTS_H

typedef struct {
    float rect[4], bg[4], frame[2], flip[2];
    float decay, gamma, interlaced, curvature;
    float corner, scanlines, sharpness, beam_dark;
    float beam_bright, mask_type, mask_size, mask_dark;
    float mask_light, mask_spill, halation, vignette;
    float decay_g, decay_b, convergence, mono;
    float tint[3], view_height;
    float mask_bend;                /* mask 0 = straight, 1 = bent crisp, 2 = bent soft */
    float edge_bow;                 /* extra curvature of the picture's edge */
    float hscale;                   /* frame samples per emulated pixel across, 2 = S-Video, 0 = 1 */
    float cylinder;                 /* 1 = curved sideways only (Trinitron), 0 = both ways */
    float damper;                   /* damper wires of an aperture grille: 0, 1 or 2 */
    float damper_strength;          /* how dark their shadow is, 0..1 */
    float damper_pad[2];
} crt_shader_constants_t;

#endif
