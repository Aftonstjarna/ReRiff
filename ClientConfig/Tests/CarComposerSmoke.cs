using System;
using System.IO;
using System.IO.Compression;
using System.Collections.Generic;
using System.Linq;
using ReRiff;
class CarComposerSmoke {
 static void Check(bool b,string s){if(!b)throw new Exception(s);}
 static void Main(string[] args){
  using(var z=ZipFile.OpenRead(args[0])){
   var entries=z.Entries.ToDictionary(e=>e.FullName.ToLowerInvariant(),StringComparer.Ordinal);Func<string,byte[]> read=delegate(string path){ZipArchiveEntry e;if(!entries.TryGetValue(path,out e))return null;using(var s=e.Open())using(var m=new MemoryStream()){s.CopyTo(m);return m.ToArray();}};
   var a=new CarModComposer.Package{Folder="a",Assets=new Dictionary<string,byte[]>(),Cars=CarSlotRegistry.Package("a","overwrite=0\n[origins]\nalf=alf")};
   var b=new CarModComposer.Package{Folder="b",Assets=new Dictionary<string,byte[]>(),Cars=CarSlotRegistry.Package("b","overwrite=0\n[origins]\nalf=alf")};
   a.Assets["graphics/shared/car-test.texture"]=new byte[]{1,2,3};
   a.Assets["scripts/config/customs_unlocks.txt"]=System.Text.Encoding.ASCII.GetBytes("stale-a\n");
   b.Assets["scripts/config/customs_unlocks.txt"]=System.Text.Encoding.ASCII.GetBytes("stale-b\n");
   var list=new List<CarModComposer.Package>{a,b};var state=CarSlotRegistry.Plan(null,a.Cars.Concat(b.Cars));CarModComposer.DonorPaths=id=>entries.Keys.Where(p=>p.StartsWith("graphics/vehicles/"+id+"/")||p.StartsWith("graphics/vehicles/decals/"+id+"_")||p.StartsWith("graphics/be/hud/car/"+id+"/"));
   var output=CarModComposer.Compose(read,list,state);Check(output["graphics/shared/car-test.texture"].SequenceEqual(new byte[]{1,2,3}),"auxiliary textures retained");
   string[] marker=System.Text.Encoding.ASCII.GetString(output["scripts/config/customs_unlocks.txt"]).TrimEnd('\n').Split('\n');
   Check(marker.Length==3&&marker[0]=="reriff-customs-unlocks-v1","unlock marker regenerated");
   using(var hash=System.Security.Cryptography.SHA256.Create()){
    Func<byte[],string> hex=delegate(byte[] value){return BitConverter.ToString(hash.ComputeHash(value)).Replace("-","").ToLowerInvariant();};
    Check(marker[1]==hex(output["scripts/config/unlocks_pc.cfg"])&&marker[2]==hex(output["scripts/config/unlocks_pc.luac"]),"unlock marker matches composed tables");
   }var roster=NativeCarConfig.Find(NativeCarConfig.Read(output["scripts/config/vehicleselect.cfg"]),"carNames");Check(roster.Children.Count==18,"two appended cars");Check(roster.Children[16].Text=="r00"&&roster.Children[17].Text=="r01","native slot identities");Check(output.ContainsKey("graphics/vehicles/r00/lod0_livery.bdae")&&output.ContainsKey("graphics/vehicles/r01/lod0_livery.bdae"),"both model copies");
   var strings=CarModStrings.Build(read,entries.Keys,list,state);Check(strings["strings/tokens.dat"].Length>read("strings/tokens.dat").Length,"new name tokens");
   Check(strings["strings/common/us.str"].SequenceEqual(read("strings/common/us.str")),"stock common bank unchanged");
   Check(strings.ContainsKey("strings/frontend/us.str")&&!strings["strings/frontend/us.str"].SequenceEqual(read("strings/frontend/us.str")),"added tokens use an empty bank");
   var composedPaints=NativeCarConfig.Find(NativeCarConfig.Read(output["scripts/config/paint.cfg"]),"Paints");
   foreach(string native in new[]{"r00","r01"}){
    var painted=NativeCarConfig.Find(composedPaints.Children,native);Check(painted!=null&&painted.Children.Count>0,"composed paint entry "+native);
    var label=NativeCarConfig.Find(painted.Children[0].Children,"packName");Check(label!=null&&label.Type==0&&label.Text.EndsWith("_"+native),"paint pack token is per car "+native);
   }
   foreach(var p in output.Where(e=>e.Key.EndsWith(".cfg"))){var nodes=NativeCarConfig.Read(p.Value);Check(NativeCarConfig.Write(nodes).SequenceEqual(p.Value),"config roundtrip");}
   a.Cars=CarSlotRegistry.Package("a","overwrite=1\n[origins]\nalf=alf");list=new List<CarModComposer.Package>{a};state=CarSlotRegistry.Plan(null,a.Cars);output=CarModComposer.Compose(read,list,state);Check(NativeCarConfig.Find(NativeCarConfig.Read(output["scripts/config/vehicleselect.cfg"]),"carNames").Children.Count==16,"replacement consumes no new slot");Check(output.ContainsKey("graphics/vehicles/alf/lod0_livery.bdae"),"replacement donor model");
   var authored=new CarModComposer.Package{Folder="authored",Assets=new Dictionary<string,byte[]>(),Cars=CarSlotRegistry.Package("authored","overwrite=0\n[origins]\ndod=mot")};list=new List<CarModComposer.Package>{authored};state=CarSlotRegistry.Plan(null,authored.Cars);output=CarModComposer.Compose(read,list,state);
   Check(state.Cars[0].Native=="dod","authored non-roster identity reused");var authoredRoster=NativeCarConfig.Find(NativeCarConfig.Read(output["scripts/config/vehicleselect.cfg"]),"carNames");Check(authoredRoster.Children.Count==17&&authoredRoster.Children[16].Text=="dod","authored identity appended once");Check(output.ContainsKey("graphics/vehicles/dod/lod0_livery.bdae"),"authored identity donor model");
   var authoredStrings=CarModStrings.Build(read,entries.Keys,list,state);Check(authoredStrings["strings/common/us.str"].SequenceEqual(read("strings/common/us.str")),"reused stock identity keeps common bank byte-identical");Check(!authoredStrings["strings/frontend/us.str"].SequenceEqual(read("strings/frontend/us.str")),"authored paint tokens use the empty bank");
   var authoredPaints=NativeCarConfig.Find(NativeCarConfig.Read(output["scripts/config/paint.cfg"]),"Paints");var authoredPaint=NativeCarConfig.Find(authoredPaints.Children,"dod");Check(authoredPaint!=null&&authoredPaint.Children.Count>0,"authored paint entry");
   var authoredLabel=NativeCarConfig.Find(authoredPaint.Children[0].Children,"packName");Check(authoredLabel!=null&&authoredLabel.Text.EndsWith("_dod"),"authored paint pack token is per car");
   var negative=NativeCarConfig.Number("livery",-1);CarModComposer.NormalizeLivery(negative);Check(negative.Number==0,"negative livery normalized to native no-decal value");
   Console.WriteLine("PASS: two donor clones, distinct native IDs/localization, CFG roundtrips and overwrite without roster growth");
  }
 }
}
