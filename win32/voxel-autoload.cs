// Afterburn's local voxel-pack importer. GPL-2.0-or-later.
// Reads pack data only; never executes DEF or archive contents.
using System;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;
using System.Collections.Generic;
using System.Security.Cryptography;

static class VoxelAutoload {
    const string Version="afterburn-voxels-1";
    sealed class Pack : IDisposable {
        public string Name,Root; public ZipArchive Zip;
        Dictionary<string,ZipArchiveEntry> entries;
        public Pack(string path) {
            Name=path;
            if(Directory.Exists(path)){Root=Path.GetFullPath(path);return;}
            Zip=ZipFile.OpenRead(path);entries=new Dictionary<string,ZipArchiveEntry>(StringComparer.OrdinalIgnoreCase);
            string prefix=null;
            foreach(var e in Zip.Entries)if(e.FullName.Replace('\\','/').EndsWith("duke3d.def",StringComparison.OrdinalIgnoreCase)){
                string n=e.FullName.Replace('\\','/');if(n=="duke3d.def"||n.EndsWith("/duke3d.def",StringComparison.OrdinalIgnoreCase))
                    if(prefix==null||n.Length<prefix.Length+10)prefix=n.Substring(0,n.Length-10);
            }
            if(prefix==null)throw new Exception("No duke3d.def in pack");
            foreach(var e in Zip.Entries){string n=e.FullName.Replace('\\','/');if(n.StartsWith(prefix,StringComparison.OrdinalIgnoreCase))entries[n.Substring(prefix.Length)]=e;}
        }
        public byte[] Read(string name){
            name=name.Replace('\\','/');if(name.StartsWith("/")||name.Contains(":")||Array.IndexOf(name.Split('/'),"..")>=0)throw new Exception("Invalid pack path");
            if(Zip!=null){ZipArchiveEntry e;if(!entries.TryGetValue(name,out e))throw new FileNotFoundException(name);if(e.Length>16777216)throw new Exception("Oversized pack entry: "+name);
                using(var s=e.Open())using(var m=new MemoryStream()){s.CopyTo(m);return m.ToArray();}}
            string path=Path.GetFullPath(Path.Combine(Root,name));if(!path.StartsWith(Root+Path.DirectorySeparatorChar,StringComparison.OrdinalIgnoreCase))throw new Exception("Invalid pack path");
            if(new FileInfo(path).Length>16777216)throw new Exception("Oversized pack file");return File.ReadAllBytes(path);
        }
        public string Text(string name){return Encoding.UTF8.GetString(Read(name)).TrimStart('\ufeff');}
        public void Dispose(){if(Zip!=null)Zip.Dispose();}
    }
    static uint U(byte[] b,int o){return BitConverter.ToUInt32(b,o);}
    static int H(byte[] b,int o){return BitConverter.ToUInt16(b,o);}
    static string Clean(string s){return Regex.Replace(s,@"/\*.*?\*/|//[^\r\n]*","",RegexOptions.Singleline);}
    static uint Crc(byte[] b){uint v=0xffffffff;foreach(byte c in b){v^=c;for(int k=0;k<8;k++)v=(v>>1)^((v&1)!=0?0xedb88320u:0);}return ~v;}
    static uint Rol(uint x,int n){return (x<<n)|(x>>(32-n));}
    static string Hex(byte[] b){return BitConverter.ToString(b).Replace("-","").ToLowerInvariant();}
    static string Md4(byte[] data){unchecked {
        ulong bits=(ulong)data.Length*8;int len=(data.Length+9+63)&~63;byte[] p=new byte[len];Array.Copy(data,p,data.Length);p[data.Length]=128;Array.Copy(BitConverter.GetBytes(bits),0,p,len-8,8);
        uint[] state={0x67452301,0xefcdab89,0x98badcfe,0x10325476};int[][] order={new[]{0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15},new[]{0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15},new[]{0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15}};int[][] shifts={new[]{3,7,11,19},new[]{3,5,9,13},new[]{3,9,11,15}};
        for(int off=0;off<len;off+=64){uint a=state[0],b=state[1],c=state[2],d=state[3];
            for(int r=0;r<3;r++)for(int k=0;k<16;k++){
                uint f=r==0?((b&c)|(~b&d)):r==1?((b&c)|(b&d)|(c&d)):(b^c^d);
                uint v=Rol(a+f+U(p,off+order[r][k]*4)+(r==0?0u:r==1?0x5a827999u:0x6ed9eba1u),shifts[r][k%4]);a=d;d=c;c=b;b=v;
            }state[0]+=a;state[1]+=b;state[2]+=c;state[3]+=d;
        }byte[] result=new byte[16];for(int i=0;i<4;i++)Array.Copy(BitConverter.GetBytes(state[i]),0,result,i*4,4);return Hex(result);
    }}
    static void Validate(byte[] b){
        int o=0;for(int mip=0;mip<5;mip++){
            if(o+28>b.Length-768)throw new Exception("Truncated KVX");int end=checked(o+4+(int)U(b,o)),x=(int)U(b,o+4),y=(int)U(b,o+8),z=(int)U(b,o+12),start=o+28;
            if(x<1||x>256||y<1||y>256||z<1||z>256||end>b.Length-768)throw new Exception("Invalid KVX dimensions");
            int table=(x+1)*4+x*(y+1)*2;if(start+table>end)throw new Exception("Truncated KVX tables");
            for(int xx=0;xx<x;xx++){
                int a=(int)U(b,start+xx*4),next=(int)U(b,start+(xx+1)*4);if(a<table||next<a||start+next>end)throw new Exception("Invalid KVX X offsets");
                for(int yy=0;yy<y;yy++){
                    int t=start+(x+1)*4+xx*(y+1)*2,at=start+a+H(b,t+yy*2),stop=start+a+H(b,t+(yy+1)*2);
                    if(at<start+a||stop<at||stop>start+next)throw new Exception("Invalid KVX Y offsets");
                    while(at<stop){if(at+3>stop||b[at+1]==0||b[at]+b[at+1]>z||at+3+b[at+1]>stop)throw new Exception("Invalid KVX slab");at+=3+b[at+1];}
                }
            }o=end;
        }if(o+768!=b.Length)throw new Exception("Invalid KVX tail");
    }
    sealed class Importer {
        public Pack Pack;public string Output;public SortedDictionary<int,int[]> Tiles=new SortedDictionary<int,int[]>();
        Dictionary<string,int> models=new Dictionary<string,int>(StringComparer.OrdinalIgnoreCase);
        HashSet<string> included=new HashSet<string>(StringComparer.OrdinalIgnoreCase);List<Dictionary<string,string>> infos=new List<Dictionary<string,string>>();
        List<string> modelRows=new List<string>();
        public void Visit(string name){
            if(!included.Add(name))return;if(included.Count>4096)throw new Exception("Too many DEF includes");string text=Clean(Pack.Text(name));
            foreach(Match m in Regex.Matches(text,"\\binclude\\s+(?:\"([^\"]+)\"|([^\\s]+))"))Visit(m.Groups[1].Success?m.Groups[1].Value:m.Groups[2].Value);
            foreach(Match m in Regex.Matches(text,"\\bvoxel\\s+\"([^\"]+)\"\\s*\\{([^}]+)\\}")){
                string path=m.Groups[1].Value;string[] tokens=Regex.Split(m.Groups[2].Value.Trim(),@"\s+");List<int> tiles=new List<int>();int first=-1,last=-1,rotate=0;double scale=1;
                for(int i=0;i<tokens.Length;i++){string key=tokens[i];if(key=="rotate"){rotate=1;continue;}if(++i>=tokens.Length)throw new Exception("Incomplete voxel DEF");
                    if(key=="tile")tiles.Add(int.Parse(tokens[i]));else if(key=="tile0")first=int.Parse(tokens[i]);else if(key=="tile1")last=int.Parse(tokens[i]);else if(key=="scale")scale=double.Parse(tokens[i],System.Globalization.CultureInfo.InvariantCulture);else throw new Exception("Unsupported voxel DEF field: "+key);
                }
                if(first>=0||last>=0){if(first<0||last<first||last>=6144)throw new Exception("Invalid voxel tile range");for(int t=first;t<=last;t++)tiles.Add(t);}
                if(tiles.Count==0||!(scale>0&&scale<=16))throw new Exception("Invalid voxel scale/tiles");int model;
                if(!models.TryGetValue(path,out model)){
                    byte[] data=Pack.Read(path);Validate(data);model=models.Count;if(model>=2048)throw new Exception("Too many voxel models");models.Add(path,model);
                    File.WriteAllBytes(Path.Combine(Output,model.ToString("D4")+".kvx"),data);modelRows.Add(model+" "+data.Length+" "+Crc(data));
                }
                foreach(int tile in tiles){if(tile<0||tile>=6144)throw new Exception("Invalid voxel tile");Tiles[tile]=new[]{model,(int)Math.Round(scale*65536),rotate};}
            }
            foreach(Match m in Regex.Matches(text,@"\bmapinfo\s*\{([^}]+)\}")){
                var fields=new Dictionary<string,string>();foreach(Match f in Regex.Matches(m.Groups[1].Value,"(mapfile|mapmd4|mhkfile)\\s+(?:\"([^\"]+)\"|(\\S+))"))fields[f.Groups[1].Value]=f.Groups[2].Success?f.Groups[2].Value:f.Groups[3].Value;
                if(fields.Count!=3)throw new Exception("Incomplete mapinfo");infos.Add(fields);
            }
        }
        public void Finish(string grp){
            var rows=new List<string>();foreach(var t in Tiles)rows.Add(t.Key+" "+string.Join(" ",t.Value));
            File.WriteAllLines(Path.Combine(Output,"tiles.txt"),rows);File.WriteAllLines(Path.Combine(Output,"models.txt"),modelRows);
            var hacks=new List<string>();int matched=0;
            using(var f=new BinaryReader(File.OpenRead(grp))){
                if(Encoding.ASCII.GetString(f.ReadBytes(12))!="KenSilverman")throw new Exception("Invalid GRP");int n=f.ReadInt32();if(n<0||n>65536)throw new Exception("Invalid GRP directory");
                var names=new string[n];var sizes=new uint[n];for(int i=0;i<n;i++){names[i]=Encoding.ASCII.GetString(f.ReadBytes(12)).TrimEnd('\0');sizes[i]=f.ReadUInt32();}
                for(int i=0;i<n;i++){
                    if(!names[i].EndsWith(".MAP",StringComparison.OrdinalIgnoreCase)){f.BaseStream.Seek(sizes[i],SeekOrigin.Current);continue;}
                    if(sizes[i]>16777216)throw new Exception("Oversized map");byte[] data=f.ReadBytes((int)sizes[i]);if(data.Length!=sizes[i])throw new Exception("Truncated GRP");string digest=Md4(data);Dictionary<string,string> info=null;
                    foreach(var candidate in infos)if(string.Equals(candidate["mapfile"],names[i],StringComparison.OrdinalIgnoreCase)&&string.Equals(candidate["mapmd4"],digest,StringComparison.OrdinalIgnoreCase))info=candidate;
                    if(info==null)continue;matched++;
                    int at=22+H(data,20)*40;at+=2+H(data,at)*32;int count=H(data,at);at+=2;if(at+count*44!=data.Length)throw new Exception("Invalid map sprite table");
                    string text=Clean(Pack.Text(info["mhkfile"]));text=Regex.Replace(text,@"(?<=\d)/(?=\s|$)"," ");text=Regex.Replace(text,@"^\s*(KEYS|HIDDEN)\s*$","",RegexOptions.Multiline);
                    string[] tokens=Regex.Split(text.Trim(),@"\s+");int sprite=-1;var changes=new SortedDictionary<int,int[]>();
                    for(int t=0;t<tokens.Length;t++){
                        string key=tokens[t];if(key.Length==0)continue;if(key=="sprite"){sprite=int.Parse(tokens[++t]);if(sprite<0||sprite>=count)throw new Exception("Invalid maphack sprite");continue;}
                        if(sprite<0)throw new Exception("Maphack without sprite");if(!changes.ContainsKey(sprite))changes[sprite]=new int[5];
                        int k=key=="angoff"?0:key=="mdposxoff"?1:key=="mdposyoff"?2:key=="mdposzoff"?3:key=="notmd"?4:-1;
                        if(k<0)throw new Exception("Unsupported maphack field: "+key);changes[sprite][k]=k==4?1:int.Parse(tokens[++t]);
                    }
                    foreach(var change in changes)hacks.Add(names[i]+" "+Crc(data)+" "+data.Length+" "+change.Key+" "+H(data,at+change.Key*44+14)+" "+string.Join(" ",change.Value));
                }
            }
            File.WriteAllLines(Path.Combine(Output,"maphacks.txt"),hacks);try{File.WriteAllBytes(Path.Combine(Output,"pack-readme.txt"),Pack.Read("readme.txt"));}catch(FileNotFoundException){}catch(KeyNotFoundException){}
            File.WriteAllText(Path.Combine(Output,"import-summary.txt"),"models="+models.Count+"\ntiles="+Tiles.Count+"\nmatched_maps="+matched+"\n");
        }
    }
    static string Fingerprint(string path,string grp){
        using(var sha=SHA256.Create()){
            string source;
            if(File.Exists(path))using(var f=File.OpenRead(path))source=Hex(sha.ComputeHash(f));
            else{var files=Directory.GetFiles(path,"*",SearchOption.AllDirectories);Array.Sort(files,StringComparer.OrdinalIgnoreCase);var s=new StringBuilder();foreach(string file in files){string relative=file.Substring(path.Length).Replace('\\','/');if(relative.StartsWith("/.cache/",StringComparison.OrdinalIgnoreCase)||relative=="/autoload.log"||relative=="/active-voxels.txt")continue;var x=new FileInfo(file);s.Append(relative).Append('|').Append(x.Length).Append('|').Append(x.LastWriteTimeUtc.Ticks).Append('\n');}source=s.ToString();}
            var g=new FileInfo(grp);return Hex(sha.ComputeHash(Encoding.UTF8.GetBytes(Version+source+g.FullName+g.Length+g.LastWriteTimeUtc.Ticks)));
        }
    }
    static int Main(string[] args){
        string root=AppDomain.CurrentDomain.BaseDirectory,autoload=Path.Combine(root,"autoload"),active=Path.Combine(autoload,"active-voxels.txt");var log=new StringBuilder();
        try{
            if(args.Length!=1)throw new Exception("Expected GRP path");Directory.CreateDirectory(autoload);
            if(Md4(new byte[0])!="31d6cfe0d16ae931b73c59d7e0c089c0"||Md4(Encoding.ASCII.GetBytes("abc"))!="a448017aaf21d8525fc10ae87aa6729d")throw new Exception("MD4 self-check failed");
            var candidates=new List<string>(Directory.GetFiles(autoload,"*.zip"));
            if(File.Exists(Path.Combine(autoload,"duke3d.def")))candidates.Add(autoload);
            foreach(string d in Directory.GetDirectories(autoload))if(!Path.GetFileName(d).StartsWith(".")&&File.Exists(Path.Combine(d,"duke3d.def")))candidates.Add(d);
            candidates.Sort(StringComparer.OrdinalIgnoreCase);string selected=null;
            foreach(string candidate in candidates){try{
                using(var pack=new Pack(candidate)){
                    // Non-voxel ZIPs are ignored. Full validation occurs on first import.
                    string def=Clean(pack.Text("duke3d.def"));if(!Regex.IsMatch(def,@"\b(include|voxel)\b"))continue;
                    string key=Fingerprint(candidate,args[0]),destination=Path.Combine(autoload,".cache",key),ready=Path.Combine(destination,"ready.txt");
                    if(!File.Exists(ready)){
                        string staging=destination+".pending";if(Directory.Exists(staging))Directory.Delete(staging,true);Directory.CreateDirectory(staging);
                        var importer=new Importer{Pack=pack,Output=staging};importer.Visit("duke3d.def");if(importer.Tiles.Count==0)throw new Exception("No voxel definitions");importer.Finish(args[0]);
                        File.WriteAllText(Path.Combine(staging,"ready.txt"),Version);if(Directory.Exists(destination))Directory.Delete(destination,true);Directory.Move(staging,destination);log.AppendLine("Imported "+candidate);
                    }else log.AppendLine("Reused cache for "+candidate);
                    selected=destination;
                }
            }catch(Exception e){log.AppendLine("Ignored "+candidate+": "+e.Message);}}
            if(selected==null){if(File.Exists(active))File.Delete(active);}else File.WriteAllText(active,selected+"\n",new UTF8Encoding(false));
            File.WriteAllText(Path.Combine(autoload,"autoload.log"),log.ToString());return selected==null?1:0;
        }catch(Exception e){log.AppendLine(e.ToString());try{File.WriteAllText(Path.Combine(autoload,"autoload.log"),log.ToString());}catch{}return 2;}
    }
}
