#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include "td_light.h"

static int visibility_calls;
static int visibility(const TDLight *light, long x, long y, long z,
    short sector, void *user)
{
    (void)light; (void)x; (void)y; (void)z; (void)sector;
    ++visibility_calls;
    return *(int *)user;
}

int main(void)
{
    TDLightFrame frame;
    TDLight light;
    int open, i, near_value, far_value;
    open = 1;
    light.x = light.y = light.z = 0;
    light.sector = 0; light.radius = 1024; light.strength = 16;
    td_light_begin(&frame);
    assert(td_light_sample(&frame, 0, 0, 0, 0, visibility, &open) == 0);
    assert(td_light_add(&frame, &light));
    assert(td_light_sample(&frame, 0, 0, 0, 0, visibility, &open) == 16);
    near_value = td_light_sample(&frame, 256, 0, 0, 0, visibility, &open);
    far_value = td_light_sample(&frame, 768, 0, 0, 0, visibility, &open);
    assert(near_value > far_value && far_value > 0);
    assert(td_light_sample(&frame, 0, 0, 256*16, 0, visibility, &open) == near_value);
    visibility_calls = 0;
    assert(td_light_sample(&frame, 1024, 0, 0, 0, visibility, &open) == 0);
    assert(visibility_calls == 0);
    open = 0;
    assert(td_light_sample(&frame, 0, 0, 0, 0, visibility, &open) == 0);
    assert(visibility_calls == 1); /* Same-sector occlusion still gets checked. */
    open = 1;
    assert(td_light_sample(&frame, 0, 0, 0, 1, visibility, &open) == 16);
    assert(td_light_sample(&frame, 0, 0, 0, 0, 0, 0) == 0);
    assert(td_light_sample(&frame, 0, 0, 0, -1, visibility, &open) == 0);
    assert(td_light_add(&frame, &light));
    assert(td_light_sample(&frame, 0, 0, 0, 0, visibility, &open) == 31);
    for (i = 2; i < TD_MAX_LIGHTS; ++i) assert(td_light_add(&frame, &light));
    assert(!td_light_add(&frame, &light));
    assert(frame.count == TD_MAX_LIGHTS);
    td_light_begin(&frame);
    assert(frame.count == 0);
    light.radius = 0; assert(!td_light_add(&frame, &light));
    light.radius = 1024; light.strength = 32;
    assert(!td_light_add(&frame, &light));
    light.strength = 0; assert(!td_light_add(&frame, &light));
    light.strength = 16; light.sector = -1;
    assert(!td_light_add(&frame, &light));
    light.sector = 0; light.x = LONG_MIN;
    assert(td_light_add(&frame, &light));
    assert(td_light_sample(&frame, LONG_MAX, 0, 0, 0, visibility, &open) == 0);
    puts("Lighting tests passed: falloff, scale, occlusion, overlap, bounds, reset.");
    return 0;
}
