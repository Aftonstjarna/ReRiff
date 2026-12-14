using System;
using System.IO;
using ReRiff;
class ModCacheSmoke {
    static void Check(bool pass,string label){if(!pass)throw new Exception(label);}
    static void Asset(string root,string mod,string name,string text){string path=Path.Combine(root,mod,"assets",name);Directory.CreateDirectory(Path.GetDirectoryName(path));File.WriteAllText(path,text);}
    static void Main(string[] args){
        string root=Path.GetFullPath(args[0]);Directory.CreateDirectory(root);
        Asset(root,"a-first","graphics/vehicles/decals/alf_01/batchtextures.brres","first mod");
        Asset(root,"z-last","graphics/vehicles/decals/alf_01/batchtextures.brres","second mod");Asset(root,"z-last","second.txt","second only");
        Asset(root,".disabled/ignored","hidden.txt","disabled");
        var initial=ModArchiveCache.Prepare(root,1);Check(initial.Count==2,"two mods");
        Check(Path.GetDirectoryName(initial[0].Stem)==Path.Combine(root,"a-first"),"individual cache is in mod");
        DateTime stamp=File.GetLastWriteTimeUtc(initial[0].Stem+".zip");int fast=ModArchiveCache.FastPathReuses;var warm=ModArchiveCache.Prepare(root,1);
        Check(initial[0].Stem==warm[0].Stem&&stamp==File.GetLastWriteTimeUtc(warm[0].Stem+".zip"),"reuse without rewrite");
        Check(ModArchiveCache.FastPathReuses>fast,"second prepare reuses cache via stat fast path");
        // Only slot 31 available. Merged output MUST be directly under mods root.
        var merged=ModArchiveCache.Prepare(root,0x7fffffffu);Check(merged.Count==1&&merged[0].Id==31,"reserve numbered slots");
        Check(Path.GetDirectoryName(merged[0].Stem)==root,"root-level merged cache");
        string changed=Path.Combine(root,"z-last","assets","second.txt");DateTime savedTime=File.GetLastWriteTimeUtc(changed);
        File.WriteAllText(changed,"second best");File.SetLastWriteTimeUtc(changed,savedTime);
        Check(ModArchiveCache.Prepare(root,1)[1].Stem!=initial[1].Stem,"same-size same-time edit detected");
        File.WriteAllText(changed,"second only");
        string old=merged[0].Stem;Check(ModArchiveCache.Prepare(root,0x7fffffffu)[0].Stem==old,"merge reused");
        Asset(root,"a-first","unique.txt","changed");Check(ModArchiveCache.Prepare(root,0x7fffffffu)[0].Stem!=old,"merge invalidated on add");
        File.Delete(Path.Combine(root,"a-first","assets","unique.txt"));Check(ModArchiveCache.Prepare(root,0x7fffffffu)[0].Stem==old,"source restoration reuses cache");
        // Convert one mod to legacy pair, then exercise mixed merge.
        Directory.Delete(Path.Combine(root,"a-first","assets"),true);
        File.Copy(initial[0].Stem+".dat",Path.Combine(root,"a-first","vfs.dat"));File.Copy(initial[0].Stem+".zip",Path.Combine(root,"a-first","vfs.zip"));
        merged=ModArchiveCache.Prepare(root,0x7fffffffu);Check(merged.Count==1,"mixed loose/archive merge");
        File.WriteAllText(Path.Combine(root,"plan.txt"),merged[0].Stem);
        bool rejected=false;try{ModArchiveCache.Prepare(root,uint.MaxValue);}catch(IOException){rejected=true;}Check(rejected,"no free slots rejected");
        Asset(root,"bad","Upper.txt","invalid");var upper=ModArchiveCache.Prepare(root,1);Check(ModArchiveCache.Resource(upper,"upper.txt")!=null,"uppercase loose name normalized");
        // Windows cannot store both spellings, so the duplicate check only runs
        // on a case-sensitive filesystem.
        Asset(root,"bad","Case.txt","one");
        if(!File.Exists(Path.Combine(root,"bad","assets","case.txt"))){Asset(root,"bad","case.txt","two");rejected=false;try{ModArchiveCache.Prepare(root,1);}catch(IOException){rejected=true;}Check(rejected,"case-only duplicate rejected");}
        Directory.Delete(Path.Combine(root,"bad"),true);
        // More than 31 mods: earlier mods retain individual priority, tail merges.
        for(int i=0;i<33;i++)Asset(root,"m"+i.ToString("D2"),"common.txt",i.ToString());
        var many=ModArchiveCache.Prepare(root,1);Check(many.Count==31,"over 31 merges");Check(Path.GetDirectoryName(many[30].Stem)==root,"overflow merge stays at root");
        // A corrupt cache must not be reused or overwritten.
        var repaired=ModArchiveCache.Prepare(root,1);
        var loose=many[1];File.AppendAllText(loose.Stem+".zip","bad");repaired=ModArchiveCache.Prepare(root,1);Check(repaired[1].Stem!=loose.Stem,"corrupt cache replaced safely");
        Check(ModArchiveCache.Prepare(root,1)[1].Stem==repaired[1].Stem,"repaired cache reused");
        string last=Path.Combine(root,"z-last"),disabled=Path.Combine(root,".disabled","z-last");Directory.Move(last,disabled);
        var off=ModArchiveCache.Prepare(root,0x7fffffffu);Check(off[0].Stem!=merged[0].Stem,"disabling invalidates merge");Directory.Move(disabled,last);
        // Fast-path stat sidecar: reuse on unchanged inputs, rebuild on any
        // loose-file size/mtime change or on a touched/corrupted archive.
        string fastRoot=Path.Combine(Path.GetDirectoryName(root),"fastpath-"+Guid.NewGuid().ToString("N"));Directory.CreateDirectory(fastRoot);
        try {
            Asset(fastRoot,"fp","one.txt","one");
            var first=ModArchiveCache.Prepare(fastRoot,1);Check(first.Count==1,"fast path initial build");
            int hits=ModArchiveCache.FastPathReuses;var second=ModArchiveCache.Prepare(fastRoot,1);
            Check(second[0].Stem==first[0].Stem&&ModArchiveCache.FastPathReuses>hits,"fast path stat reuse");
            Asset(fastRoot,"fp","one.txt","resized");Check(ModArchiveCache.Prepare(fastRoot,1)[0].Stem!=first[0].Stem,"loose size/mtime change rebuilds");
            string rebuilt=ModArchiveCache.Prepare(fastRoot,1)[0].Stem;
            File.AppendAllText(rebuilt+".zip","bad");Check(ModArchiveCache.Prepare(fastRoot,1)[0].Stem!=rebuilt,"corrupt zip size/mtime rebuilds");
            string fixedStem=ModArchiveCache.Prepare(fastRoot,1)[0].Stem;int hits2=ModArchiveCache.FastPathReuses;
            Check(ModArchiveCache.Prepare(fastRoot,1)[0].Stem==fixedStem&&ModArchiveCache.FastPathReuses>hits2,"repaired cache reused via stat fast path");
            // A cache written before the .stat sidecar existed still reuses via
            // the receipt digest, and that reuse materializes the sidecar so the
            // following launch takes the fast path without re-hashing the zip.
            File.Delete(fixedStem+".stat");int hits3=ModArchiveCache.FastPathReuses;
            Check(ModArchiveCache.Prepare(fastRoot,1)[0].Stem==fixedStem&&ModArchiveCache.FastPathReuses==hits3,"digest fallback reuses pre-stat cache");
            Check(File.Exists(fixedStem+".stat"),"stat sidecar materialized on digest fallback");
            Check(ModArchiveCache.Prepare(fastRoot,1)[0].Stem==fixedStem&&ModArchiveCache.FastPathReuses>hits3,"next prepare hits stat fast path");
        }finally{Directory.Delete(fastRoot,true);}
        Console.WriteLine("PASS cache reuse, root merge, invalidation, mixed archives, slot budget, disabled mods, invalid paths, corruption, stat fast path");
    }
}
