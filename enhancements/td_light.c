#include "td_light.h"

void td_light_begin(TDLightFrame *frame)
{
    frame->count = 0;
}

int td_light_add(TDLightFrame *frame, const TDLight *light)
{
    if (frame->count >= TD_MAX_LIGHTS || light->sector < 0 ||
        light->radius == 0 || light->strength == 0 ||
        light->strength > TD_MAX_BRIGHTEN)
        return 0;
    frame->lights[frame->count++] = *light;
    return 1;
}

int td_light_sample(const TDLightFrame *frame, long x, long y, long z,
    short sector, TDLightVisible visible, void *user)
{
    unsigned i;
    double dx, dy, dz, distance2, radius2, falloff, sum;
    const TDLight *light;

    if (sector < 0 || visible == 0) return 0;
    sum = 0.0;
    for (i = 0; i < frame->count; ++i) {
        light = &frame->lights[i];
        /* Convert before subtracting to avoid signed coordinate overflow. */
        dx = (double)x - (double)light->x;
        dy = (double)y - (double)light->y;
        dz = ((double)z - (double)light->z) / 16.0;
        radius2 = (double)light->radius * light->radius;
        distance2 = dx*dx + dy*dy + dz*dz;
        if (distance2 >= radius2) continue;
        if (!visible(light, x, y, z, sector, user)) continue;
        falloff = 1.0 - distance2 / radius2;
        sum += light->strength * falloff * falloff;
        if (sum >= TD_MAX_BRIGHTEN) return TD_MAX_BRIGHTEN;
    }
    return (int)(sum + 0.5);
}
