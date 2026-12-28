#include "../opengl_pacing.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static double schedule(opengl_pacing_t *p, double completed, double now, unsigned int queued)
{
    return opengl_pacing_schedule(p, completed, queued, now, 19.95, 4);
}

int main(void)
{
    opengl_pacing_t p;
    opengl_pacing_init(&p);
    p.period_ms = 20;
    p.display_hz = 144;
    assert(!opengl_pacing_should_double(&p, 0));
    assert(opengl_pacing_should_double(&p, 1));
    assert(opengl_pacing_should_double(&p, 3));
    assert(opengl_pacing_metal_drawable_count(&p, 3, true) == 2);
    assert(opengl_pacing_metal_drawable_count(&p, 0, true) == 2);
    assert(opengl_pacing_metal_drawable_count(&p, 1, true) == 3);
    assert(opengl_pacing_metal_drawable_count(&p, 2, true) == 3);
    for (int mode = 0; mode <= 3; mode++) {
        assert(opengl_pacing_metal_drawable_count(&p, mode, false) == 2);
    }
    p.display_hz = 60;
    assert(!opengl_pacing_should_double(&p, 1));
    assert(!opengl_pacing_should_double(&p, 3));
    assert(opengl_pacing_should_double(&p, 2));
    assert(opengl_pacing_metal_drawable_count(&p, 1, true) == 2);
    assert(opengl_pacing_metal_drawable_count(&p, 2, true) == 3);
    p.display_hz = 0;
    assert(!opengl_pacing_should_double(&p, 1));
    assert(opengl_pacing_should_double(&p, 2));
    assert(!opengl_pacing_should_double(&p, 0));
    assert(opengl_pacing_metal_drawable_count(&p, 2, true) == 3);
    opengl_pacing_init(&p);
    double previous = 0;
    for (int i = 0; i < 3000; i++) {
        double arrived = 1000 + ceil(i * 19.95 / 10) * 10;
        double target = schedule(&p, arrived, arrived, 0);
        if (i > 500) assert(fabs(target - previous - 19.95) < 0.051);
        previous = target;
    }
    double target = schedule(&p, previous, previous, 3);
    assert(target <= previous);
    opengl_pacing_stop(&p);
    assert(p.next_ms == 0);
    target = schedule(&p, 100000, 100000, 0);
    assert(target == 100006);
    target = schedule(&p, 200000, 200000, 0);
    assert(target == 200006 && p.frames == 1);

    opengl_pacing_init(&p);
    for (int i = 0; i < 4000; i++) schedule(&p, 1000 + i * 19.95 / 0.9, 1000 + i * 19.95 / 0.9, 0);
    assert(fabs(p.period_ms - 19.95 / 0.9) < 0.01);

    opengl_pacing_init(&p);
    for (int i = 0; i < 100; i++) schedule(&p, 1000 + i * 19.95, 1000 + i * 19.95, 0);
    double planned = p.planned_ms;
    double completed = p.last_completed_ms;
    schedule(&p, completed + 19.95 + 5, completed + 19.95 + 5, 0);
    p.adjust_ms = 0;
    opengl_pacing_ready(&p, planned, completed, 12);
    assert(fabs(p.adjust_ms - (2 - (planned - completed - 12))) < 1e-8);
    double next = p.next_ms;
    schedule(&p, completed + 2 * 19.95, completed + 2 * 19.95, 0);
    assert(fabs(p.next_ms - next - p.period_ms) <= 0.500001);

    opengl_pacing_init(&p);
    for (int i = 0; i < 100; i++) schedule(&p, 1000 + i * 19.95, 1000 + i * 19.95, 0);
    opengl_pacing_ready(&p, p.planned_ms, p.last_completed_ms, 50);
    double peak = 0;
    for (int i = 100; i < 4000; i++) {
        double old_next = p.next_ms;
        double arrival = 1000 + i * 19.95;
        target = schedule(&p, arrival, arrival, 0);
        double shift = p.next_ms - old_next - p.period_ms;
        assert(shift <= 0.500001 && shift >= -0.050001);
        if (target - arrival > peak) peak = target - arrival;
    }
    assert(peak > 40 && target - p.last_completed_ms < 3);
    /* a program changes the length of the frames (C128 $D030): follow it at once, also
       when long and short frames take turns */
    opengl_pacing_init(&p);
    double emulated = 1000;
    double previous_target = 0;
    for (int i = 0; i < 6000; i++) {
        double length = i < 1500 ? 19.95 : i < 3000 ? 16.69 : i < 4500 ? 20.33 : i % 2 ? 19 : 21;
        emulated += length;
        double arrived = ceil(emulated / 10) * 10;
        double frame = opengl_pacing_frame_ms(&p, emulated, 19.95);
        target = opengl_pacing_schedule(&p, arrived, 0, arrived, frame, 4);
        if (i > 500) assert(fabs(target - previous_target - length) < 0.051);
        previous_target = target;
    }
    puts("pacing: bursts, pressure, pause/warp restart, speed, frame length and delayed feedback passed");
    return 0;
}
