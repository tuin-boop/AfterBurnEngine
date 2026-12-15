/* New TuinDukeEnhanced code. Portable C89; no game-state dependencies. */
#ifndef TD_LIGHT_H
#define TD_LIGHT_H

#define TD_MAX_LIGHTS 32
#define TD_MAX_BRIGHTEN 31

typedef struct TDLight {
    long x, y, z; /* Build coordinates: z has 16 units per horizontal unit. */
    short sector;
    unsigned short radius; /* Horizontal world units, > 0. */
    unsigned char strength; /* Palette shade steps, 1..31. */
} TDLight;

typedef struct TDLightFrame {
    TDLight lights[TD_MAX_LIGHTS];
    unsigned count;
} TDLightFrame;

/* Test visibility even within a sector: sectors may be concave. */
typedef int (*TDLightVisible)(const TDLight *source,
    long x, long y, long z, short sector, void *user);

void td_light_begin(TDLightFrame *frame);
/* Returns 0 on invalid input or capacity exhaustion; never overwrites a light. */
int td_light_add(TDLightFrame *frame, const TDLight *light);
/* Returns additive shade reduction, clamped to 0..31. Missing visibility
   callback fails closed. Authored shade and distance fog remain caller-owned. */
int td_light_sample(const TDLightFrame *frame, long x, long y, long z,
    short sector, TDLightVisible visible, void *user);

#endif
