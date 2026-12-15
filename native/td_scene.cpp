#include "td_scene.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace td {
namespace {
template<class T> T take(const std::vector<uint8_t> &data, size_t &at) {
    if(at>data.size() || sizeof(T)>data.size()-at) throw std::runtime_error("Truncated game data");
    T value; std::memcpy(&value,data.data()+at,sizeof value); at+=sizeof value; return value;
}
template<class T> std::vector<T> array(const std::vector<uint8_t> &data,size_t &at,int limit) {
    const int count=take<int16_t>(data,at);
    if(count<0 || count>limit) throw std::runtime_error("Map exceeds original Build limits");
    std::vector<T> result; result.reserve(count);
    for(int i=0;i<count;++i) result.push_back(take<T>(data,at));
    return result;
}
std::string upper(std::string name) {
    for(char &c:name) if(c>='a'&&c<='z') c=static_cast<char>(c-'a'+'A');
    return name;
}
double maximum(Color c) { return std::max({c.r,c.g,c.b}); }
uint32_t pixel(Color c) {
    auto channel=[](double v) { return uint32_t(std::clamp(v,0.0,1.0)*255.0+0.5); };
    return (channel(c.r)<<16)|(channel(c.g)<<8)|channel(c.b);
}
void line(Image &im,int x1,int y1,int x2,int y2,uint32_t color) {
    const int dx=std::abs(x2-x1), sx=x1<x2?1:-1;
    const int dy=-std::abs(y2-y1), sy=y1<y2?1:-1;
    int err=dx+dy;
    for(;;) {
        if(x1>=0&&y1>=0&&x1<im.width&&y1<im.height) im.pixels[size_t(y1)*im.width+x1]=color;
        if(x1==x2&&y1==y2) break;
        const int e=err*2;
        if(e>=dy) {err+=dy;x1+=sx;}
        if(e<=dx) {err+=dx;y1+=sy;}
    }
}
}

Grp::Grp(const std::filesystem::path &file):path(file) {
    std::ifstream in(path,std::ios::binary);
    if(!in) throw std::runtime_error("Cannot open the selected GRP file");
    in.seekg(0,std::ios::end); const auto length=in.tellg(); in.seekg(0);
    if(length<16) throw std::runtime_error("Truncated GRP header");
    char magic[12]; uint32_t count;
    in.read(magic,12); in.read(reinterpret_cast<char*>(&count),4);
    uint64_t offset=16ULL+uint64_t(count)*16;
    if(std::memcmp(magic,"KenSilverman",12)!=0 || offset>uint64_t(length))
        throw std::runtime_error("Invalid GRP directory");
    for(uint32_t i=0;i<count;++i) {
        char name[13]={}; uint32_t size;
        in.read(name,12); in.read(reinterpret_cast<char*>(&size),4);
        if(!in||offset+size>uint64_t(length)||!name[0]) throw std::runtime_error("Invalid GRP entry");
        if(!entries.emplace(upper(name),Entry{offset,size}).second) throw std::runtime_error("Duplicate GRP entry");
        offset+=size;
    }
    if(offset!=uint64_t(length)) throw std::runtime_error("GRP size does not match directory");
}
std::vector<uint8_t> Grp::read(const std::string &name) const {
    const auto entry=entries.find(upper(name));
    if(entry==entries.end()) throw std::runtime_error("Missing GRP entry: "+name);
    std::ifstream in(path,std::ios::binary); in.seekg(entry->second.offset);
    std::vector<uint8_t> bytes(entry->second.size);
    in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    if(!in) throw std::runtime_error("Cannot read GRP entry: "+name);
    return bytes;
}

void Scene::load(const std::filesystem::path &grpPath,const std::filesystem::path &definitions) {
    *this=Scene{};
    Grp grp(grpPath);
    const auto pal=grp.read("PALETTE.DAT");
    if(pal.size()<768) throw std::runtime_error("Truncated palette");
    for(int i=0;i<256;++i) palette[i]={pal[i*3]/63.0,pal[i*3+1]/63.0,pal[i*3+2]/63.0};
    std::ifstream config(definitions);
    if(!config) throw std::runtime_error("Missing texture-lights.csv beside the executable");
    std::string row;
    while(std::getline(config,row)) {
        if(row.empty()||row[0]=='#') continue;
        std::replace(row.begin(),row.end(),',',' ');
        Rule rule; std::istringstream input(row);
        if(!(input>>rule.tile>>rule.name>>rule.kind>>rule.radius>>rule.strength>>rule.threshold))
            throw std::runtime_error("Invalid texture light definition");
        if(rule.tile<0||rule.tile>=9216||rule.radius<=0||rule.radius>65535||
           rule.strength<0||rule.strength>31||rule.threshold<0||rule.threshold>=255||
           (rule.kind!="lamp"&&rule.kind!="panel"&&rule.kind!="neon"&&rule.kind!="fire"&&
            rule.kind!="screen"&&rule.kind!="security"&&rule.kind!="pickup"&&rule.kind!="control"))
            throw std::runtime_error("Texture light definition outside supported range");
        if(!rules.emplace(rule.tile,rule).second) throw std::runtime_error("Duplicate texture light definition");
    }
    // Read only the original ART tiles used by the definitions, in memory.
    for(int file=0;file<20;++file) {
        std::ostringstream name; name<<"TILES"<<std::setw(3)<<std::setfill('0')<<file<<".ART";
        const auto art=grp.read(name.str()); size_t at=0;
        if(take<int32_t>(art,at)!=1) throw std::runtime_error("Unsupported ART version");
        take<int32_t>(art,at);
        const int first=take<int32_t>(art,at),last=take<int32_t>(art,at);
        if(first<0||last<first||last>=9216) throw std::runtime_error("Invalid ART range");
        const int n=last-first+1;
        std::vector<int16_t> widths(n),heights(n);
        for(auto &w:widths) w=take<int16_t>(art,at);
        for(auto &h:heights) h=take<int16_t>(art,at);
        for(int i=0;i<n;++i) take<int32_t>(art,at); // Original picanm.
        for(int i=0;i<n;++i) {
            if(widths[i]<0||heights[i]<0) throw std::runtime_error("Negative ART dimensions");
            const size_t count=size_t(widths[i])*heights[i];
            if(count>art.size()-at) throw std::runtime_error("Truncated ART pixels");
            if(rules.count(first+i)&&count) {
                Tile tile; tile.width=widths[i];tile.height=heights[i];
                tile.pixels.assign(art.begin()+at,art.begin()+at+count);
                tiles.emplace(first+i,std::move(tile));
            }
            at+=count;
        }
    }
    const auto map=grp.read("E1L1.MAP"); size_t at=0;
    if(take<int32_t>(map,at)!=7) throw std::runtime_error("Only original Build v7 maps are supported");
    startx=take<int32_t>(map,at);starty=take<int32_t>(map,at);startz=take<int32_t>(map,at);
    startangle=take<int16_t>(map,at);startsector=take<int16_t>(map,at);
    sectors=array<Sector>(map,at,1024);walls=array<Wall>(map,at,8192);sprites=array<Sprite>(map,at,4096);
    if(sectors.empty()||walls.empty()||startsector<0||size_t(startsector)>=sectors.size())
        throw std::runtime_error("Invalid map start or empty map");
    for(const auto &s:sectors)
        if(s.wallptr<0||s.wallnum<3||size_t(s.wallptr)+s.wallnum>walls.size()) throw std::runtime_error("Invalid sector wall range");
    for(const auto &w:walls)
        if(w.point2<0||size_t(w.point2)>=walls.size()||w.nextsector<-1||
           (w.nextsector>=0&&size_t(w.nextsector)>=sectors.size())) throw std::runtime_error("Invalid wall link");
    for(const auto &sp:sprites)
        if(sp.sectnum<0||size_t(sp.sectnum)>=sectors.size()) throw std::runtime_error("Invalid sprite sector");
    minx=maxx=walls[0].x;miny=maxy=walls[0].y;
    for(const auto &w:walls) { minx=std::min(minx,double(w.x));maxx=std::max(maxx,double(w.x));
        miny=std::min(miny,double(w.y));maxy=std::max(maxy,double(w.y)); }
    for(const auto &[id,tile]:tiles) { (void)tile; emissions[id]=classify(id); }
    rebuildEmitters();
}

// Adapted from engine/ENGINE.C: inside (Ken Silverman).
bool Scene::inside(int32_t x,int32_t y,int sect) const {
    if(sect<0||size_t(sect)>=sectors.size()) return false;
    bool odd=false; const auto &s=sectors[sect];
    for(int i=s.wallptr;i<s.wallptr+s.wallnum;++i) {
        const auto &a=walls[i], &b=walls[a.point2];
        const int64_t y1=int64_t(a.y)-y,y2=int64_t(b.y)-y;
        if((y1<0)==(y2<0)) continue;
        const int64_t x1=int64_t(a.x)-x,x2=int64_t(b.x)-x;
        if((x1<0)==(x2<0)) odd^=x1<0;
        else odd^=((x1*y2-x2*y1)<0)!=(y2<0);
    }
    return odd;
}

// Adapted from engine/ENGINE.C: getzsofslope (Ken Silverman).
void Scene::heights(int sect,int32_t x,int32_t y,int32_t &ceiling,int32_t &floor) const {
    const auto &s=sectors.at(sect);ceiling=s.ceilingz;floor=s.floorz;
    if(!((s.ceilingstat|s.floorstat)&2)) return;
    const auto &a=walls[s.wallptr],&b=walls[a.point2];
    const int64_t dx=int64_t(b.x)-a.x,dy=int64_t(b.y)-a.y;
    const int64_t length=int64_t(std::sqrt(double(dx*dx+dy*dy)))*32;
    if(!length) return;
    const int64_t cross=(dx*(int64_t(y)-a.y)-dy*(int64_t(x)-a.x))>>3;
    if(s.ceilingstat&2) ceiling+=int32_t(int64_t(s.ceilingheinum)*cross/length);
    if(s.floorstat&2) floor+=int32_t(int64_t(s.floorheinum)*cross/length);
}

// Adapted from engine/ENGINE.C: cansee (Ken Silverman). Preserves one-way
// walls and checks BOTH portal heights, including sloping floors/ceilings.
bool Scene::visible(int32_t x1,int32_t y1,int32_t z1,int s1,
                    int32_t x2,int32_t y2,int32_t z2,int s2) const {
    if(s1<0||s2<0||size_t(s1)>=sectors.size()||size_t(s2)>=sectors.size()) return false;
    if(x1==x2&&y1==y2) return s1==s2;
    const int64_t x21=int64_t(x2)-x1,y21=int64_t(y2)-y1,z21=int64_t(z2)-z1;
    int queue[1024],count=1; bool visited[1024]={};queue[0]=s1;visited[s1]=true;
    for(int qi=0;qi<count;++qi) {
        const int sect=queue[qi];const auto &s=sectors[sect];
        for(int wi=s.wallptr;wi<s.wallptr+s.wallnum;++wi) {
            const auto &a=walls[wi],&b=walls[a.point2];
            const int64_t x31=int64_t(a.x)-x1,y31=int64_t(a.y)-y1;
            const int64_t x34=int64_t(a.x)-b.x,y34=int64_t(a.y)-b.y;
            const int64_t bot=y21*x34-x21*y34;
            if(bot<=0) continue;
            const int64_t u=y21*x31-x21*y31,t=y31*x34-x31*y34;
            if(u<0||u>=bot||t<0||t>=bot) continue;
            if(a.nextsector<0||(a.cstat&32)) return false;
            const int64_t fraction=(t*16777216)/bot;
            const int32_t x=x1+int32_t((x21*fraction)>>24),y=y1+int32_t((y21*fraction)>>24);
            const int32_t z=z1+int32_t((z21*fraction)>>24);
            int32_t ceiling,floor;heights(sect,x,y,ceiling,floor);
            if(z<=ceiling||z>=floor) return false;
            heights(a.nextsector,x,y,ceiling,floor);
            if(z<=ceiling||z>=floor) return false;
            if(!visited[a.nextsector]) { visited[a.nextsector]=true;queue[count++]=a.nextsector; }
        }
    }
    return visited[s2];
}

Emission Scene::classify(int id) const {
    Emission result;
    const auto &rule=rules.at(id);const auto &tile=tiles.at(id);
    result.mask.resize(tile.pixels.size());
    double weight=0;
    for(size_t i=0;i<tile.pixels.size();++i) {
        const auto index=tile.pixels[i];
        if(index==255) continue; // Build transparency is never luminous.
        const Color c=palette[index];const double high=maximum(c),low=std::min({c.r,c.g,c.b});
        if(high*255<=rule.threshold) continue;
        // Small saturated pixels may illuminate screens; grey housings may not.
        if((rule.kind=="panel"||rule.kind=="neon")&&high-low<0.18) continue;
        if(rule.kind=="fire"&&(c.r<c.g+0.08||c.r<c.b+0.12)) continue;
        const double amount=(high*255-rule.threshold)/(255-rule.threshold);
        result.mask[i]=uint8_t(std::clamp(amount*255.0,0.0,255.0));
        weight+=amount;result.color.r+=c.r*amount;result.color.g+=c.g*amount;result.color.b+=c.b*amount;
    }
    result.coverage=weight/tile.pixels.size();
    if(weight>0) {
        result.color.r/=weight;result.color.g/=weight;result.color.b/=weight;
        const double high=maximum(result.color);
        if(high>0) {result.color.r/=high;result.color.g/=high;result.color.b/=high;}
    }
    return result;
}

void Scene::rebuildEmitters() {
    emitters.clear();
    auto add=[&](int tile,int sect,double x,double y,double z,const char *surface,int owner,
                 double nx,double ny,double nz,bool directional) {
        const auto found=emissions.find(tile);
        if(found==emissions.end()||found->second.coverage<=0) return;
        if(!inside(int32_t(x),int32_t(y),sect)) return;
        int32_t ceiling,floor;heights(sect,int32_t(x),int32_t(y),ceiling,floor);
        if(floor-ceiling<64) return;
        z=std::clamp(z,double(ceiling+16),double(floor-16));
        const auto &r=rules.at(tile);
        Emitter e;e.x=x;e.y=y;e.z=z;e.sector=sect;e.tile=tile;e.owner=owner;e.surface=surface;
        e.radius=r.radius;e.color=found->second.color;
        // A handful of screen LEDs must not be as powerful as a whole lamp.
        e.strength=r.strength*std::clamp(std::sqrt(found->second.coverage)*2.0,0.0,1.0);
        e.nx=nx;e.ny=ny;e.nz=nz;e.directional=directional;emitters.push_back(e);
    };
    for(size_t si=0;si<sectors.size();++si) {
        const auto &s=sectors[si];double lx=1e30,ly=1e30,hx=-1e30,hy=-1e30;
        for(int wi=s.wallptr;wi<s.wallptr+s.wallnum;++wi) {
            const auto &a=walls[wi],&b=walls[a.point2];
            lx=std::min(lx,double(a.x));ly=std::min(ly,double(a.y));hx=std::max(hx,double(a.x));hy=std::max(hy,double(a.y));
            const double length=std::hypot(double(b.x)-a.x,double(b.y)-a.y);
            if(length<1) continue;
            double nx=-(double(b.y)-a.y)/length,ny=(double(b.x)-a.x)/length;
            const double x=(double(a.x)+b.x)*0.5,y=(double(a.y)+b.y)*0.5;
            if(!inside(int32_t(x+nx*8),int32_t(y+ny*8),int(si))) {nx=-nx;ny=-ny;}
            int32_t ceiling,floor;heights(int(si),int32_t(x),int32_t(y),ceiling,floor);
            const double z=ceiling+(double(floor)-ceiling)*0.35;
            add(a.picnum,int(si),x+nx*8,y+ny*8,z,"wall",wi,nx,ny,0,true);
            // Masked textures are separate visible surfaces, not every overpicnum.
            if(a.cstat&16) add(a.overpicnum,int(si),x+nx*8,y+ny*8,z,"masked-wall",wi,nx,ny,0,true);
        }
        for(int ceiling=0;ceiling<2;++ceiling) {
            const int tile=ceiling?s.ceilingpicnum:s.floorpicnum;
            const int stat=ceiling?s.ceilingstat:s.floorstat;
            if(!emissions.count(tile)||(stat&1)) continue; // Never emit from sky tiles.
            // One source per fixture-sized cell; no centroid assumed in concave sectors.
            const int cellsX=std::clamp(int(std::ceil((hx-lx)/2048)),1,8);
            const int cellsY=std::clamp(int(std::ceil((hy-ly)/2048)),1,8);
            for(int gy=0;gy<cellsY;++gy) for(int gx=0;gx<cellsX;++gx) {
                const double x=lx+(gx+0.5)*(hx-lx)/cellsX,y=ly+(gy+0.5)*(hy-ly)/cellsY;
                int32_t cz,fz;heights(int(si),int32_t(x),int32_t(y),cz,fz);
                add(tile,int(si),x,y,ceiling?cz+32:fz-32,ceiling?"ceiling":"floor",int(si),0,0,ceiling?1.0:-1.0,true);
            }
        }
    }
    for(size_t i=0;i<sprites.size();++i) {
        const auto &s=sprites[i];
        if((uint16_t(s.cstat)&32768)||!s.xrepeat||!s.yrepeat||!tiles.count(s.picnum)) continue;
        const auto &tile=tiles.at(s.picnum);
        double z=s.z;
        if(!(s.cstat&128)&&!(s.cstat&32)) z-=tile.height*s.yrepeat*2.0;
        add(s.picnum,s.sectnum,s.x,s.y,z,"sprite",int(i),0,0,0,false);
    }
}

Color Scene::lightAt(double x,double y,double z,int sect,const Options &o) const {
    Color result;
    if(!o.textureLights) return result;
    for(const auto &e:emitters) {
        const double dx=x-e.x,dy=y-e.y,dz=(z-e.z)/16.0;
        const double radius=e.radius*o.range/100.0;
        const double distance2=dx*dx+dy*dy+dz*dz;
        if(distance2>=radius*radius) continue;
        double facing=1.0;
        if(e.directional) {
            const double dot=dx*e.nx+dy*e.ny+dz*e.nz;
            if(dot<0) continue;
            facing=0.25+0.75*dot/std::max(1.0,std::sqrt(distance2));
        }
        if(o.occlusion&&!visible(int32_t(e.x),int32_t(e.y),int32_t(e.z),e.sector,
                                int32_t(x),int32_t(y),int32_t(z),sect)) continue;
        const double falloff=1.0-distance2/(radius*radius);
        const double value=e.strength/16.0*falloff*falloff*facing*o.intensity/100.0;
        result.r+=e.color.r*value;result.g+=e.color.g*value;result.b+=e.color.b*value;
    }
    return result;
}

Image renderPlan(const Scene &scene,const Options &o,int size) {
    Image im;im.width=im.height=size;im.pixels.assign(size_t(size)*size,0x10141b);
    double minx=scene.minx,miny=scene.miny,maxx=scene.maxx,maxy=scene.maxy;
    if(o.focus&&!scene.emitters.empty()) {
        minx=miny=1e30;maxx=maxy=-1e30;
        for(const auto &e:scene.emitters) {
            minx=std::min(minx,e.x-e.radius);miny=std::min(miny,e.y-e.radius);
            maxx=std::max(maxx,e.x+e.radius);maxy=std::max(maxy,e.y+e.radius);
        }
    }
    const double extent=std::max({1.0,maxx-minx,maxy-miny})*1.06;
    const double scale=(size-1)/extent,cx=(minx+maxx)*0.5,cy=(miny+maxy)*0.5;
    auto screenX=[&](double x){return int((x-cx)*scale+size*0.5);};
    auto screenY=[&](double y){return int((y-cy)*scale+size*0.5);};
    for(size_t si=0;si<scene.sectors.size();++si) {
        const auto &s=scene.sectors[si];int x0=size,y0=size,x1=0,y1=0;
        for(int wi=s.wallptr;wi<s.wallptr+s.wallnum;++wi) {
            const auto &w=scene.walls[wi];x0=std::min(x0,screenX(w.x));x1=std::max(x1,screenX(w.x));
            y0=std::min(y0,screenY(w.y));y1=std::max(y1,screenY(w.y));
        }
        for(int py=std::max(0,y0);py<=std::min(size-1,y1);++py)
            for(int px=std::max(0,x0);px<=std::min(size-1,x1);++px) {
                const int32_t x=int32_t((px-size*0.5)/scale+cx),y=int32_t((py-size*0.5)/scale+cy);
                if(!scene.inside(x,y,int(si))) continue;
                int32_t ceiling,floor;scene.heights(int(si),x,y,ceiling,floor);
                // Map view samples an interior horizontal slice, not a 3D framebuffer.
                const double z=ceiling+(double(floor)-ceiling)*0.6;
                Color c=scene.lightAt(x,y,z,int(si),o);
                const double ambient=std::clamp((32.0-s.floorshade)/32.0,0.08,1.0)*0.14;
                c.r=ambient+c.r*0.8;c.g=ambient+c.g*0.8;c.b=ambient+c.b*0.8;
                if(o.view==0) c={ambient,ambient,ambient};
                im.pixels[size_t(py)*size+px]=pixel(c);
            }
    }
    for(const auto &w:scene.walls) {
        const auto &b=scene.walls[w.point2];
        line(im,screenX(w.x),screenY(w.y),screenX(b.x),screenY(b.y),w.nextsector<0?0x71818e:0x303f4b);
    }
    if(o.view!=0&&o.textureLights) for(const auto &e:scene.emitters) {
        const int px=screenX(e.x),py=screenY(e.y);const auto color=pixel(e.color);
        line(im,px-2,py,px+2,py,color);line(im,px,py-2,px,py+2,color);
    }
    const int sx=screenX(scene.startx),sy=screenY(scene.starty);
    line(im,sx-4,sy-4,sx+4,sy+4,0xffffff);line(im,sx-4,sy+4,sx+4,sy-4,0xffffff);
    return im;
}

void writeBmp(const Image &im,const std::filesystem::path &path) {
    // 32-bit uncompressed, top-down BMP. No game assets are written separately.
    std::ofstream out(path,std::ios::binary);
    auto u16=[&](uint16_t v){out.write(reinterpret_cast<const char*>(&v),2);};
    auto u32=[&](uint32_t v){out.write(reinterpret_cast<const char*>(&v),4);};
    u16(0x4d42);u32(54+uint32_t(im.pixels.size()*4));u32(0);u32(54);
    u32(40);u32(uint32_t(im.width));u32(uint32_t(-im.height));u16(1);u16(32);
    u32(0);u32(uint32_t(im.pixels.size()*4));u32(2835);u32(2835);u32(0);u32(0);
    out.write(reinterpret_cast<const char*>(im.pixels.data()),std::streamsize(im.pixels.size()*4));
    if(!out) throw std::runtime_error("Cannot write lighting preview");
}
void writeReport(const Scene &scene,const std::filesystem::path &path) {
    std::ofstream out(path);out<<"surface,owner,sector,tile,name,x,y,z,radius,strength,r,g,b\n";
    for(const auto &e:scene.emitters) out<<e.surface<<','<<e.owner<<','<<e.sector<<','<<e.tile<<','
        <<scene.rules.at(e.tile).name<<','<<e.x<<','<<e.y<<','<<e.z<<','<<e.radius<<','<<e.strength
        <<','<<e.color.r<<','<<e.color.g<<','<<e.color.b<<'\n';
    if(!out) throw std::runtime_error("Cannot write emitter report");
}
}
