"""Embed the original-engine lighting compute program in the native executable."""
import json,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]
shader=(root/'win32/shaders/lighting.comp').read_text()
out=root/'build/playable/src/lighting_shader.h'
out.write_text('/* Generated from win32/shaders/lighting.comp */\nstatic const char *td_lighting_compute=\n'+
               '\n'.join(json.dumps(line+'\n') for line in shader.splitlines())+';\n')

world=(root/'win32/shaders/world.comp').read_text()
structs=shader[shader.index('struct Request'):shader.index('layout(std430')]
visibility=shader[shader.index('// Estimate the integer quotient'):shader.index('void main()')]
body=shader[shader.index('    Request r=requests[id];'):]
body=body.replace('Request r=requests[id];','int intensity=int(textures[3]);')
start=body.index('        bool cached=');end=body.index('            t=0.0LF;',start)
body=body[:start]+'        double cachedFactor;bool cached=r.position.w!=0.0LF&&worldFactorGet(key,shape,stamp,cachedFactor);\n        if(cached)t=cachedFactor;else{\n'+body[end:]
start=body.index('        if(r.position.w!=0.0LF&&nodeCache');end=body.index('        if(t<=0.0LF)',start)
body=body[:start]+'        if(r.position.w!=0.0LF)worldFactorPut(key,shape,stamp,t);\n'+body[end:]
body=body.replace(',slot=factorHash(key,shape)','').replace('results[id]=dvec4(0.0LF,0.0LF,0.0LF,-1.0LF);return;','return dvec4(0.0LF,0.0LF,0.0LF,-1.0LF);').replace('results[id]=dvec4(rgb,1.0LF);','return dvec4(rgb,1.0LF);')
radiance='dvec4 worldEvaluate(Request r){\n'+body
for name,replacement in [('candidates','sceneCandidate'),('sources','sceneSource'),('sectors','sceneSector'),('walls','sceneWall')]:
 visibility=re.sub(r'\b'+name+r'\[([^\[\]]+)\]',lambda m:replacement+'('+m[1]+')',visibility)
 radiance=re.sub(r'\b'+name+r'\[([^\[\]]+)\]',lambda m:replacement+'('+m[1]+')',radiance)
helper=structs+(root/'win32/shaders/world_lighting.glsl').read_text().replace('// ORIGINAL_VISIBILITY',visibility).replace('// ORIGINAL_RADIANCE',radiance)
world=world.replace('// WORLD_LIGHTING',helper)
(root/'build/playable/src/world_shader.h').write_text('/* Generated world renderer */\nstatic const char *td_world_compute=\n'+'\n'.join(json.dumps(line+'\n') for line in world.splitlines())+';\n')
