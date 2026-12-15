"""Add subtexel precision without changing Build's logical tile/map geometry."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
p=root/'build/playable/src/engine.c';s=p.read_text()
def change(a,b):
 global s
 if a not in s:raise RuntimeError('Missing original artwork hook: '+a[:90])
 s=s.replace(a,b)
change('prepwall(long z, walltype *wal)','long td_lwall4[MAXXDIM];\nprepwall(long z, walltype *wal)')
for at,expr,extra in [('x','l>>18','l>>16'),('x+4','l>>18','l>>16'),('x+2','l>>18','l>>16'),('x+2','i>>18','i>>16'),('x+1','(ol+i)>>19','(ol+i)>>17'),('x+3','(l+i)>>19','(l+i)>>17'),('x+1','(l+ol)>>19','(l+ol)>>17')]:
 change(f'lwall[{at}] = ({expr});',f'lwall[{at}] = ({expr});td_lwall4[{at}]=({extra});')
change('lwall[x+1] = mulscale18(l,walxrepeat);','lwall[x+1] = mulscale18(l,walxrepeat);td_lwall4[x+1]=mulscale16(l,walxrepeat);')
change('if (wal->cstat&8)','if(td_lwall4[xb1[z]]<0)td_lwall4[xb1[z]]=0;if(walxrepeat&&td_lwall4[xb2[z]]>=walxrepeat*4)td_lwall4[xb2[z]]=walxrepeat*4-1;\n if (wal->cstat&8)')
change('for(x=xb1[z];x<=xb2[z];x++) lwall[x] = walxrepeat-lwall[x];','for(x=xb1[z];x<=xb2[z];x++){lwall[x] = walxrepeat-lwall[x];td_lwall4[x]=(walxrepeat+1)*4-1-td_lwall4[x];}')
change('qinterpolatedown16((long)&lwall[lx],rx-lx+1,linum,linuminc);','qinterpolatedown16((long)&lwall[lx],rx-lx+1,linum,linuminc);for(x=lx;x<=rx;x++)td_lwall4[x]=(linum+(x-lx)*linuminc)>>14;')
for at,expr,extra in [('xb1[MAXWALLSB-1]','z>>8','z>>6'),('x','z>>8','z>>6'),('x-2','i>>8','i>>6'),('x-3','(i+zz)>>9','(i+zz)>>7'),('x-1','(i+z)>>9','(i+z)>>7')]:
 change(f'lwall[{at}] = ({expr});',f'lwall[{at}] = ({expr});td_lwall4[{at}]=({extra});')
change('j = xspan-1;','if(td_lwall4[xb1[MAXWALLSB-1]]<0)td_lwall4[xb1[MAXWALLSB-1]]=0;if(td_lwall4[xb2[MAXWALLSB-1]]>=xspan*4)td_lwall4[xb2[MAXWALLSB-1]]=xspan*4-1;\n j = xspan-1;')
change('lwall[x] = j-lwall[x];','{lwall[x] = j-lwall[x];td_lwall4[x]=(j+1)*4-1-td_lwall4[x];}')
change('if (lwall[xb2[MAXWALLSB-1]] >= xspan) lwall[xb2[MAXWALLSB-1]] = xspan-1;', 'if (lwall[xb2[MAXWALLSB-1]] >= xspan) lwall[xb2[MAXWALLSB-1]] = xspan-1;if(td_lwall4[xb1[MAXWALLSB-1]]<0)td_lwall4[xb1[MAXWALLSB-1]]=0;if(td_lwall4[xb2[MAXWALLSB-1]]>=xspan*4)td_lwall4[xb2[MAXWALLSB-1]]=xspan*4-1;')
change('if ((vidoption == 1) && (origbuffermode == 0))','''if((a&1023)==0){
 unsigned char *art=td_texture_get(picnum,2);TDArtSprite draw;
 if(art){
  draw.x1=x1;draw.x2=x2;draw.bx=bx;draw.by=by;draw.xv=xv;draw.yv=yv;draw.xv2=xv2;draw.yv2=yv2;
  draw.width=xsiz;draw.height=ysiz;draw.stride=ylookup[1];draw.flags=dastat;
  draw.top=uplc;draw.bottom=dplc;draw.cliptop=startumost;draw.clipbottom=startdmost;
  draw.texture=art;draw.lookup=(unsigned char *)palookupoffs;draw.destination=(unsigned char *)frameplace;draw.translucency=(unsigned char *)transluc;
  if(td_draw_art_sprite(&draw))return;
 }
}
if ((vidoption == 1) && (origbuffermode == 0))''')
# Masked face/wall sprites retain the original clipping and palette choice.
change('maskwallscan(long x1, long x2, short *uwal, short *dwal, long *swal, long *lwal)','td_original_maskwallscan(long x1, long x2, short *uwal, short *dwal, long *swal, long *lwal)')
pos=s.index('td_original_maskwallscan(long')
s=s[:pos]+'''maskwallscan(long x1,long x2,short *uwal,short *dwal,long *swal,long *lwal)
{
 unsigned char *art;long x,top,bottom,u,vinc,vis,w,h;TDWallColumn column;
 if(!waloff[globalpicnum])loadtile(globalpicnum);art=td_texture_get(globalpicnum,0);
 if(!art||lwal!=lwall){td_original_maskwallscan(x1,x2,uwal,dwal,swal,lwal);return;}
 w=tilesizx[globalpicnum]*4;h=tilesizy[globalpicnum]*4;
 for(x=x1;x<=x2;x++){
  top=max(uwal[x],startumost[x+windowx1]-windowy1);bottom=min(dwal[x],startdmost[x+windowx1]-windowy1);if(bottom<=top)continue;
  u=((lwal[x]<<2)+(td_lwall4[x]&3)+globalxpanning*4)%w;if(u<0)u+=w;vinc=swal[x]*globalyscale;vis=mulscale16(swal[x],globvis);
  column.x=x;column.top=top;column.bottom=bottom;column.v=globalzd+vinc*(top-globalhoriz+1);column.increment=vinc;
  column.pal=globalpal;column.ambient=getpalookup(vis,globalshade);column.shade=globalshade;column.visibility=vis;
  column.shift=globalshiftval-2;column.stride=ylookup[1];column.texture=art+u*h;
  column.destination=(unsigned char *)(x+frameoffset+ylookup[top]);column.filtered=2;column.texture_height=h;column.lit=0;
  if(!td_draw_wall_column(&column)){td_original_maskwallscan(x,x,uwal,dwal,swal,lwal);}
 }
 faketimerhandler();
}
'''+s[pos:]
p.write_text(s)
