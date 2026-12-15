// Shared scene uses the resident texture SSBO's reserved four MiB prefix.
double sceneDouble(uint a){return packDouble2x32(uvec2(textures[a],textures[a+1u]));}
dvec4 sceneDvec4(uint a){return dvec4(sceneDouble(a),sceneDouble(a+2u),sceneDouble(a+4u),sceneDouble(a+6u));}
ivec4 sceneIvec4(uint a){return ivec4(textures[a],textures[a+1u],textures[a+2u],textures[a+3u]);}
Source sceneSource(int index){uint a=textures[6]+uint(index)*32u;Source s;s.position=sceneDvec4(a);s.normal=sceneDvec4(a+8u);s.color=sceneDvec4(a+16u);s.meta=sceneDvec4(a+24u);return s;}
Sector sceneSector(int index){uint a=textures[7]+uint(index)*16u;Sector s;s.heights=sceneIvec4(a);s.walls=sceneIvec4(a+4u);s.slope=sceneIvec4(a+8u);s.extra=sceneIvec4(a+12u);return s;}
Wall sceneWall(int index){uint a=textures[8]+uint(index)*8u;Wall w;w.point=sceneIvec4(a);w.flags=sceneIvec4(a+4u);return w;}
int sceneCandidate(int index){return int(textures[textures[9]+uint(index)]);}
uint worldFactorHash(ivec4 p,uint shape){uint h=uint(p.x)*73856093u^uint(p.y)*19349663u^uint(p.z)*83492791u^uint(p.w)*2246822519u^shape*2654435761u;h^=h>>16;h*=0x7feb352du;h^=h>>15;return h&262143u;}
bool worldFactorGet(ivec4 key,uint shape,uint stamp,out double value){
 if(worldCacheEnabled==0)return false;uint a=FACTOR_BASE+uint(worldCacheSide)*FACTOR_WORDS+worldFactorHash(key,shape)*8u;
 if(field[a+4u]==0u||field[a+5u]!=shape||field[a+6u]!=stamp||any(notEqual(uvec4(field[a],field[a+1u],field[a+2u],field[a+3u]),uvec4(key))))return false;
 value=double(uintBitsToFloat(field[a+7u]));return true;
}
void worldFactorPut(ivec4 key,uint shape,uint stamp,double value){
 if(worldCacheEnabled==0)return;uint a=FACTOR_BASE+uint(1-worldCacheSide)*FACTOR_WORDS+worldFactorHash(key,shape)*8u;
 if(atomicExchange(field[a+4u],uint(worldCacheTick))==uint(worldCacheTick))return;
 field[a]=uint(key.x);field[a+1u]=uint(key.y);field[a+2u]=uint(key.z);field[a+3u]=uint(key.w);field[a+5u]=shape;field[a+6u]=stamp;field[a+7u]=floatBitsToUint(float(value));
}
// ORIGINAL_VISIBILITY
// ORIGINAL_RADIANCE
bool sceneInside(ivec2 p,int sector){
 Sector s=sceneSector(sector);uint count=0u;
 for(int i=s.walls.x;i<s.walls.x+s.walls.y;i++){
  Wall w=sceneWall(i);ivec2 b=sceneWall(w.point.z).point.xy;int y1=w.point.y-p.y,y2=b.y-p.y;
  if((y1^y2)<0){int x1=w.point.x-p.x,x2=b.x-p.x;if((x1^x2)>=0)count^=uint(x1);else count^=(uint(x1)*uint(y2)-uint(x2)*uint(y1))^uint(y2);}
 }return (count>>31u)!=0u;
}
// Read only the previous dispatch cache, write only the other side. Exact
// request bits and scene revisions must match; collisions are plain misses.
uint radianceSlot(uint request){
 uint h=2166136261u;for(uint j=0u;j<10u;j++)h=(h^field[request+j])*16777619u;
 h^=h>>16u;return h&262143u;
}
bool radianceGet(uint request,uint slot){
 if(worldCacheEnabled==0)return false;
 uint a=RADIANCE_BASE+uint(worldCacheSide)*RADIANCE_WORDS+slot*20u;
 if(field[a+18u]==0u)return false;
 for(uint j=0u;j<10u;j++)if(field[a+j]!=field[request+j])return false;
 Sector sector=sceneSector(int(field[request+3u]));
 if(field[a+10u]!=textures[5]||field[a+11u]!=uint(sector.extra.z)||field[a+12u]!=textures[3]||field[a+13u]!=textures[4])return false;
 field[request+10u]=field[a+14u];for(uint j=0u;j<3u;j++)field[request+11u+j]=field[a+15u+j];return true;
}
void radiancePut(uint request,uint slot){
 if(worldCacheEnabled==0)return;
 uint a=RADIANCE_BASE+uint(1-worldCacheSide)*RADIANCE_WORDS+slot*20u;
 if(atomicExchange(field[a+18u],uint(worldCacheTick))==uint(worldCacheTick))return;
 for(uint j=0u;j<10u;j++)field[a+j]=field[request+j];
 Sector sector=sceneSector(int(field[request+3u]));
 field[a+10u]=textures[5];field[a+11u]=uint(sector.extra.z);field[a+12u]=textures[3];field[a+13u]=textures[4];
 field[a+14u]=field[request+10u];for(uint j=0u;j<3u;j++)field[a+15u+j]=field[request+11u+j];
}
// Same compact node table and 128/2048 grid used by the CPU level bake.
bool bakedLevelNode(uint request){
 uint capacity=bakedLevel[0];if(capacity==0u)return false;
 ivec3 position=ivec3(field[request],field[request+1u],field[request+2u]);int sector=int(field[request+3u]);
 ivec3 normal=ivec3(dvec3(packDouble2x32(uvec2(field[request+4u],field[request+5u])),packDouble2x32(uvec2(field[request+6u],field[request+7u])),packDouble2x32(uvec2(field[request+8u],field[request+9u])))*65536.0LF);
 uint h=uint(position.x)*73856093u^uint(position.y)*19349663u^uint(position.z)*83492791u^uint(sector)*2654435761u;
 h^=uint(normal.x)*2246822519u^uint(normal.y)*3266489917u^uint(normal.z);h^=h>>16u;h*=0x7feb352du;h^=h>>15u;
 Sector s=sceneSector(sector);
 for(uint probe=0u;probe<16u;probe++){
  uint index=bakedLevel[4u+((h+probe)&(capacity-1u))];if(index==0u)return false;if(index>bakedLevel[1])return false;
  uint a=4u+capacity+(index-1u)*12u;
  if(any(notEqual(ivec3(bakedLevel[a],bakedLevel[a+1u],bakedLevel[a+2u]),position))||any(notEqual(ivec3(bakedLevel[a+3u],bakedLevel[a+4u],bakedLevel[a+5u]),normal))||int(bakedLevel[a+8u]&65535u)!=sector)continue;
  if(bakedLevel[a+6u]!=uint(s.extra.z)||bakedLevel[a+7u]!=uint(s.extra.y))return false;
  field[request+10u]=bakedLevel[a+8u]>>16u;for(uint j=0u;j<3u;j++)field[request+11u+j]=bakedLevel[a+9u+j];
#ifdef WORLD_BAKE_STATS
  atomicAdd(field[6],1u);
#endif
  return true;
 }return false;
}
void worldNode(uint id){
 uint a=REQUEST_BASE+id*16u;if(bakedLevelNode(a))return;uint slot=radianceSlot(a);if(radianceGet(a,slot)){radiancePut(a,slot);return;}bool cacheable=true;ivec3 p=ivec3(field[a],field[a+1u],field[a+2u]);int sector=int(field[a+3u]);
 dvec3 normal=dvec3(packDouble2x32(uvec2(field[a+4u],field[a+5u])),packDouble2x32(uvec2(field[a+6u],field[a+7u])),packDouble2x32(uvec2(field[a+8u],field[a+9u])));
 dvec3 rgb=dvec3(0);bool valid=sceneInside(p.xy,sector);
 if(valid){ivec2 z=slopeHeights(sector,p.xy);if(z.y-z.x<32)valid=false;else{
  if(normal.z!=0.0LF)p.z=normal.z<0.0LF?z.y-16:z.x+16;else p.z=max(z.x+16,min(p.z,z.y-16));
  Request r;r.position=dvec4(dvec3(p),1.0LF);r.normal=dvec4(normal,double(sector));dvec4 result=worldEvaluate(r);
  if(result.w<0.0LF){atomicOr(field[3],16u);valid=false;cacheable=false;}else rgb=result.xyz;
 }}
 field[a+10u]=valid?1u:0u;for(uint j=0u;j<3u;j++)field[a+11u+j]=floatBitsToUint(float(rgb[j]));if(cacheable)radiancePut(a,slot);
}
void worldExact(uint id){
 uint a=EXACT_BASE+id*20u;Request r;
 r.position=dvec4(packDouble2x32(uvec2(field[a],field[a+1u])),packDouble2x32(uvec2(field[a+2u],field[a+3u])),packDouble2x32(uvec2(field[a+4u],field[a+5u])),0.0LF);
 r.normal=dvec4(packDouble2x32(uvec2(field[a+8u],field[a+9u])),packDouble2x32(uvec2(field[a+10u],field[a+11u])),packDouble2x32(uvec2(field[a+12u],field[a+13u])),packDouble2x32(uvec2(field[a+14u],field[a+15u])));
 if(field[a+17u]!=0u){ivec2 z=slopeHeights(int(r.normal.w),ivec2(r.position.xy));r.position.z=field[a+17u]==1u?double(z.x+16):double(z.y-16);}
 dvec4 result=worldEvaluate(r);if(result.w<0.0LF){atomicOr(field[3],16u);return;}uint destination=field[a+16u];for(uint j=0u;j<3u;j++)lightRGB[destination+j]=result[j];
}

