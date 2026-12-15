#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace td {
// Original Build v7 layouts from engine/BUILD.H, by Ken Silverman.
// See that source's copyright notice and BUILD license reference.
#pragma pack(push, 1)
struct Sector {
    int16_t wallptr, wallnum;
    int32_t ceilingz, floorz;
    int16_t ceilingstat, floorstat, ceilingpicnum, ceilingheinum;
    int8_t ceilingshade;
    uint8_t ceilingpal, ceilingxpanning, ceilingypanning;
    int16_t floorpicnum, floorheinum;
    int8_t floorshade;
    uint8_t floorpal, floorxpanning, floorypanning, visibility, filler;
    int16_t lotag, hitag, extra;
};
struct Wall {
    int32_t x, y;
    int16_t point2, nextwall, nextsector, cstat, picnum, overpicnum;
    int8_t shade;
    uint8_t pal, xrepeat, yrepeat, xpanning, ypanning;
    int16_t lotag, hitag, extra;
};
struct Sprite {
    int32_t x, y, z;
    int16_t cstat, picnum;
    int8_t shade;
    uint8_t pal, clipdist, filler, xrepeat, yrepeat;
    int8_t xoffset, yoffset;
    int16_t sectnum, statnum, ang, owner, xvel, yvel, zvel, lotag, hitag, extra;
};
#pragma pack(pop)
static_assert(sizeof(Sector)==40 && sizeof(Wall)==32 && sizeof(Sprite)==44, "Build map layouts");

struct Color { double r=0, g=0, b=0; };
struct Tile { int width=0, height=0; std::vector<uint8_t> pixels; };
struct Rule { int tile=0; std::string name, kind; double radius=2048, strength=12; int threshold=180; };
struct Emission { Color color; double coverage=0; std::vector<uint8_t> mask; };
struct Emitter {
    double x=0, y=0, z=0, nx=0, ny=0, nz=0;
    int sector=0, tile=0, owner=-1;
    std::string surface;
    double radius=2048, strength=12;
    Color color;
    bool directional=false;
};
struct Options { bool textureLights=true, occlusion=true, focus=true; int intensity=100, range=100, view=1; };

class Grp {
    struct Entry { uint64_t offset; uint32_t size; };
    std::filesystem::path path;
    std::map<std::string, Entry> entries;
public:
    explicit Grp(const std::filesystem::path &file);
    std::vector<uint8_t> read(const std::string &name) const;
};
class Scene {
public:
    std::vector<Sector> sectors;
    std::vector<Wall> walls;
    std::vector<Sprite> sprites;
    std::map<int, Tile> tiles;
    std::map<int, Rule> rules;
    std::map<int, Emission> emissions;
    std::vector<Emitter> emitters;
    Color palette[256];
    int32_t startx=0, starty=0, startz=0;
    int16_t startangle=0, startsector=0;
    double minx=0, miny=0, maxx=0, maxy=0;
    void load(const std::filesystem::path &grp, const std::filesystem::path &definitions);
    // Ports of Build's inside, getzsofslope and cansee algorithms. The map and
    // portal rules are preserved; products are widened for native 64-bit safety.
    bool inside(int32_t x, int32_t y, int sector) const;
    void heights(int sector, int32_t x, int32_t y, int32_t &ceiling, int32_t &floor) const;
    bool visible(int32_t x1,int32_t y1,int32_t z1,int s1,
                 int32_t x2,int32_t y2,int32_t z2,int s2) const;
    Color lightAt(double x, double y, double z, int sector, const Options &options) const;
    Emission classify(int tile) const;
    void rebuildEmitters();
};
struct Image { int width=0,height=0; std::vector<uint32_t> pixels; };
Image renderPlan(const Scene &scene, const Options &options, int size=480);
void writeBmp(const Image &image, const std::filesystem::path &path);
void writeReport(const Scene &scene, const std::filesystem::path &path);
}
