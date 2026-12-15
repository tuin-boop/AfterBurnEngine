#include "td_scene.h"
#include <cassert>
#include <cmath>
#include <iostream>

td::Scene rooms() {
    td::Scene scene;
    scene.sectors.resize(2);
    for(int i=0;i<2;++i) {
        auto &s=scene.sectors[i];s.wallptr=int16_t(i*4);s.wallnum=4;s.ceilingz=-16384;s.floorz=16384;
    }
    scene.walls.resize(8);
    const int xy[8][2]={{0,0},{1024,0},{1024,1024},{0,1024},
                        {1024,0},{2048,0},{2048,1024},{1024,1024}};
    for(int i=0;i<8;++i) {
        auto &w=scene.walls[i];w.x=xy[i][0];w.y=xy[i][1];w.point2=int16_t(i/4*4+(i+1)%4);
        w.nextsector=-1;w.nextwall=-1;
    }
    scene.walls[1].nextsector=1;scene.walls[1].nextwall=7;
    scene.walls[7].nextsector=0;scene.walls[7].nextwall=1;
    return scene;
}
int main(int argc,char **argv) {
    auto scene=rooms();
    assert(scene.inside(512,512,0));assert(!scene.inside(1536,512,0));
    assert(scene.inside(1536,512,1));assert(!scene.inside(0,0,-1));
    assert(scene.visible(512,512,0,0,1536,512,0,1));
    assert(scene.visible(1536,512,0,1,512,512,0,0));
    scene.walls[1].cstat=32;
    assert(!scene.visible(512,512,0,0,1536,512,0,1));
    scene.walls[1].cstat=0;
    scene.sectors[1].ceilingz=scene.sectors[1].floorz;
    assert(!scene.visible(512,512,0,0,1536,512,0,1));
    scene.sectors[1].ceilingz=-16384;
    assert(scene.visible(512,512,0,0,1536,512,0,1));
    scene.sectors[1].ceilingstat=2;scene.sectors[1].ceilingheinum=16384;
    int32_t ceiling,floor;scene.heights(1,1536,512,ceiling,floor);
    assert(ceiling>0); // Raised slope closes portal at this ray's height.
    assert(!scene.visible(512,512,0,0,1536,512,0,1));

    td::Tile tile;tile.width=2;tile.height=2;tile.pixels={1,2,3,255};
    scene.tiles[120]=tile;scene.rules[120]={120,"TEST","lamp",1024,16,170};
    scene.palette[1]={1,1,1};scene.palette[2]={0.1,0.1,0.1};scene.palette[3]={0,1,0};scene.palette[255]={1,1,1};
    auto emission=scene.classify(120);
    assert(emission.mask[0]>0&&emission.mask[1]==0&&emission.mask[2]>0&&emission.mask[3]==0);
    assert(std::abs(emission.coverage-0.5)<0.001);
    scene.rules[120].kind="panel";emission=scene.classify(120);
    assert(emission.mask[0]==0&&emission.mask[2]>0);
    assert(emission.color.g>emission.color.r);
    scene.rules[120].kind="fire";emission=scene.classify(120);
    assert(emission.coverage==0); // Green panel pixels are not fire.

    scene=rooms();td::Emitter lamp;
    lamp.x=512;lamp.y=512;lamp.z=0;lamp.sector=0;lamp.radius=4096;lamp.strength=16;lamp.color={1,0.2,0.1};
    scene.emitters.push_back(lamp);td::Options options;
    auto light=scene.lightAt(1536,512,0,1,options);assert(light.r>light.g&&light.g>light.b);
    scene.walls[1].cstat=32;
    assert(scene.lightAt(1536,512,0,1,options).r==0);
    options.occlusion=false;assert(scene.lightAt(1536,512,0,1,options).r>0);
    options.textureLights=false;assert(scene.lightAt(1536,512,0,1,options).r==0);
    options.textureLights=true;options.intensity=0;assert(scene.lightAt(1536,512,0,1,options).r==0);
    options.intensity=100;scene.emitters[0].directional=true;scene.emitters[0].nx=1;
    assert(scene.lightAt(256,512,0,0,options).r==0); // Panel emits into its forward half-space.

    if(argc==3) {
        scene.load(argv[1],argv[2]);
        assert(scene.inside(scene.startx,scene.starty,scene.startsector));
        assert(!scene.emitters.empty());
        for(const auto &e:scene.emitters) {
            assert(scene.inside(int32_t(e.x),int32_t(e.y),e.sector));
            assert(scene.rules.count(e.tile));assert(e.strength>0);
            assert(scene.visible(int32_t(e.x),int32_t(e.y),int32_t(e.z),e.sector,
                                 int32_t(e.x),int32_t(e.y),int32_t(e.z),e.sector));
        }
        // Broken fixture tile IDs must not acquire intact lamp rules.
        for(int id:{121,123,125,501,702,704,706}) assert(!scene.rules.count(id));
        std::cout<<"Real GRP: "<<scene.sectors.size()<<" sectors, "<<scene.walls.size()
                 <<" walls, "<<scene.sprites.size()<<" sprites, "<<scene.emitters.size()<<" emitters.\n";
    }
    std::cout<<"Scene tests passed: sectors, portals, closed doors, slopes, masks, color, options.\n";
}
