using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace ReRiff {
    // All original UI/string/vector calls stay on the menu thread. Workers own
    // managed snapshots only and cannot publish into a later picker session.
    internal static class NativePickerSearch {
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)] private delegate int Callback(int operation,IntPtr menu,IntPtr text,int argument);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)] private delegate void One(IntPtr value);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)] private delegate void Two(IntPtr first,IntPtr second);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)] private delegate IntPtr Construct(IntPtr storage,IntPtr text);
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)] private delegate IntPtr ConvertPath(IntPtr menu,IntPtr storage,IntPtr text);
        [DllImport("ReRiff.Notify.dll",CallingConvention=CallingConvention.Cdecl,ExactSpelling=true)]
        private static extern int ReRiffConfigurePickerSearch(IntPtr callback);
        private static readonly Callback callback=Dispatch;
        private static Construct wideCtor,narrowCtor;
        private static One wideDtor,narrowDtor,vectorDtor,rebuild,visibility;
        private static Two push,swap,selected,rememberFolder;
        private static ConvertPath shortPath;
        private static Func<IntPtr> saveGame;
        private static readonly object gate=new object();
        private sealed class Session {
            internal IntPtr Menu,Saved;
            internal CancellationTokenSource Cancel=new CancellationTokenSource();
            internal PickerSearchIndex Index;
            internal LibrarySearchSong[] Songs,Shown,MatchedSongs;
            internal string Query="";
            internal int Revision,Published=-1,Applied=-1,Total;
            internal int[] Matches;
            internal bool Failed,Partial,Searching;
            // Per-folder shuffle candidates and their signature, so each roll
            // reuses the folder's already-filtered list and hash instead of
            // re-filtering every song and re-hashing every path.
            internal Dictionary<string,LibrarySearchSong[]> RollMatches=new Dictionary<string,LibrarySearchSong[]>(StringComparer.OrdinalIgnoreCase);
            internal Dictionary<string,ulong> RollSignatures=new Dictionary<string,ulong>(StringComparer.OrdinalIgnoreCase);
        }
        private static Session current;
        private static LibrarySearchSnapshot library;
        private static readonly Random random=new Random();
        private static string lastRandomPath;
        /* Strawberry-style shuffle bag: a permutation of the current folder is
         * consumed without replacement, and refilled only after every other
         * track has played. The current track is excluded from the new bag. */
        private static readonly List<string> shuffleBag=new List<string>();
        private static int shuffleBagPosition;
        private static string shuffleBagPrefix;
        private static ulong shuffleBagSignature;
        [DllImport("kernel32.dll",CharSet=CharSet.Unicode,ExactSpelling=true)]
        private static extern uint GetLongPathNameW(string path,StringBuilder output,uint capacity);
        private static string LongPath(string path) {
            var buffer=new StringBuilder(32768);uint size=GetLongPathNameW(path,buffer,(uint)buffer.Capacity);
            return size>0&&size<buffer.Capacity?buffer.ToString():path;
        }
        private static T Bind<T>(Module game,int token,string name) where T:class {
            var method=game.ResolveMethod(token) as MethodInfo;
            if(method==null||method.Name!=name)throw new IOException("Picker search binding differs");
            return NativeReelBridge.CreateCall(method,typeof(T),false) as T;
        }
        internal static void Configure(Module game) {
            const string wide="std.basic_string<wchar_t,std::char_traits<wchar_t>,std::allocator<wchar_t> >";
            const string narrow="std.basic_string<char,std::char_traits<char>,std::allocator<char> >";
            const string vector="std.vector<gaFileSelectInterface::dirEntry,std::allocator<gaFileSelectInterface::dirEntry> >";
            wideCtor=Bind<Construct>(game,0x06001060,wide+".{ctor}");wideDtor=Bind<One>(game,0x06000985,wide+".{dtor}");
            narrowCtor=Bind<Construct>(game,0x06000023,narrow+".{ctor}");narrowDtor=Bind<One>(game,0x06000024,narrow+".{dtor}");
            vectorDtor=Bind<One>(game,0x06001071,vector+".{dtor}");push=Bind<Two>(game,0x06001074,vector+".push_back");swap=Bind<Two>(game,0x0600109f,vector+".swap");
            rebuild=Bind<One>(game,0x0600105b,"gaFileSelectInterface.setupDirectoryList");
            visibility=Bind<One>(game,0x06001056,"gaFileSelectInterface.updateVisibility");
            selected=Bind<Two>(game,0x0600104f,"gaFileSelectInterface.onFileSelected");
            shortPath=Bind<ConvertPath>(game,0x0600105d,"gaFileSelectInterface.getSystemShortFilename");
            var remember=Array.Find(game.GetMethods(BindingFlags.Static|BindingFlags.Public|BindingFlags.NonPublic),method=>method.Name=="gaSaveGame.setLastFolderAccessed");
            if(remember==null)throw new IOException("Original last-folder setter missing");
            rememberFolder=NativeReelBridge.CreateCall(remember,typeof(Two),false) as Two;
            saveGame=ProgressionNative.Singleton(game,0x0400126f,"?ms_instance@gaSaveGame@@0PAV1@A");
            if(ReRiffConfigurePickerSearch(Marshal.GetFunctionPointerForDelegate(callback))!=1)throw new IOException("Picker search registration refused");
        }
        private static IntPtr Storage(int bytes) {var p=Marshal.AllocHGlobal(bytes);for(int i=0;i<bytes;i++)Marshal.WriteByte(p,i,0);return p;}
        private static string NativeString(IntPtr value,bool wide) {
            int length=Marshal.ReadInt32(value,16),capacity=Marshal.ReadInt32(value,20);
            if(length<0||length>32767||capacity<length)throw new IOException("Invalid native search string");
            var data=capacity<(wide?8:16)?value:Marshal.ReadIntPtr(value);
            if(wide)return Marshal.PtrToStringUni(data,length);
            byte[] bytes=new byte[length];Marshal.Copy(data,bytes,0,length);return new UTF8Encoding(false,true).GetString(bytes);
        }
        private static string[] Roots(IntPtr menu) {
            var roots=new List<string>();string music=Environment.GetFolderPath(Environment.SpecialFolder.MyMusic);if(music.Length>0)roots.Add(music);
            IntPtr save=saveGame();if(save!=IntPtr.Zero) {
                IntPtr begin=Marshal.ReadIntPtr(save,348),end=Marshal.ReadIntPtr(save,352);
                long bytes=end.ToInt64()-begin.ToInt64();if(bytes<0||bytes%48!=0||bytes/48>10000)throw new IOException("Invalid native music roots");
                for(int i=0;i<bytes/48;i++){string path=NativeString(IntPtr.Add(begin,i*48),false);if(path.StartsWith("hst:",StringComparison.Ordinal))path=path.Substring(4);if(path.Length>0)roots.Add(path);}
            }
            IntPtr first=Marshal.ReadIntPtr(menu,264),last=Marshal.ReadIntPtr(menu,268);
            long size=last.ToInt64()-first.ToInt64();if(size<0||size%24!=0||size/24>1024)throw new IOException("Invalid picker path");
            var folder=new StringBuilder();for(int i=0;i<size/24;i++)folder.Append(NativeString(IntPtr.Add(first,i*24),true)).Append('\\');
            if(folder.Length>0)roots.Add(folder.ToString());return roots.ToArray();
        }
        private static void Start(IntPtr menu) {
            Close(false);string[] roots=Roots(menu);var session=new Session {Menu=menu};lock(gate)current=session;
            ThreadPool.QueueUserWorkItem(_=>{
                try {
                    var cached=new LibrarySearchSong[0];byte[] catalogue=null;
                    string path=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),"Octane","DAT","cache.bin");
                    if(File.Exists(path))try{if(new FileInfo(path).Length<=16*1024*1024)if(!LibrarySearchCache.TryRead(catalogue=File.ReadAllBytes(path),out cached))NativeReelBridge.Log("Picker cache ignored: invalid catalogue; continuing filesystem search.");}catch(InvalidDataException){NativeReelBridge.Log("Picker cache ignored: invalid catalogue; continuing filesystem search.");}catch(IOException){}catch(UnauthorizedAccessException){}
                    // Resolve root directories only; do not stat every cached file.
                    // Completed snapshots retain their already-built search index.
                    var clock=System.Diagnostics.Stopwatch.StartNew();
                    cached=Array.FindAll(cached,song=>song!=null&&song.Filename.StartsWith("hst:",StringComparison.Ordinal));
                    var allRoots=new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                    foreach(string root in roots)if(!string.IsNullOrEmpty(root))allRoots.Add(LongPath(root));
                    foreach(var song in cached)if(song.Filename.StartsWith("hst:",StringComparison.Ordinal))try{string parent=Path.GetDirectoryName(song.Filename.Substring(4));if(!string.IsNullOrEmpty(parent))allRoots.Add(LongPath(parent));}catch(ArgumentException){}
                    string[] scanRoots=new List<string>(allRoots).ToArray();
                    LibrarySearchSnapshot previous;lock(gate)previous=library;
                    if(previous!=null&&!previous.Matches(scanRoots))previous=null;
                    if(previous!=null) {
                        string freshness=previous.Freshness(catalogue,DateTime.UtcNow);bool fresh=freshness=="fresh";
                        lock(gate){if(current!=session)return;session.Songs=previous.Songs;session.Index=previous.Index;session.Partial=!fresh||previous.LimitReached;session.Revision++;}
                        Search(session);
                        NativeReelBridge.Log("Picker index reused: tracks="+previous.Songs.Length+" refresh="+(!fresh)+" reason="+freshness);
                        if(fresh)return;
                    }else Publish(session,cached,true);
                    // Keep existing results visible during refresh. The final
                    // scan replaces, rather than merges, so deleted files vanish.
                    var visible=previous==null?cached:Merge(cached,previous.Songs);
                    var scan=LibrarySearchScan.Run(scanRoots,cached,session.Cancel.Token,100000,songs=>Publish(session,Merge(visible,songs),true));
                    // Inaccessible folders are stable and do not mark the scan
                    // partial; only a hit cap means more tracks may remain.
                    bool partial=scan.LimitReached;
                    Publish(session,scan.Songs,partial);
                    if(scan.UnreadableFolders.Length>0){
                        var sample=new StringBuilder();int shown=scan.UnreadableFolders.Length<5?scan.UnreadableFolders.Length:5;
                        for(int i=0;i<shown;i++){if(i>0)sample.Append("; ");sample.Append(scan.UnreadableFolders[i]);}
                        NativeReelBridge.Log("Picker unreadable: "+scan.UnreadableFolders.Length+" e.g. "+sample);
                    }
                    lock(gate){if(current==session&&!session.Cancel.IsCancellationRequested)library=new LibrarySearchSnapshot(scanRoots,catalogue,session.Songs,session.Index,scan.LimitReached,scan.UnreadableFolders,DateTime.UtcNow);}
                    NativeReelBridge.Log("Picker scan completed: tracks="+scan.Songs.Length+" unreadable="+scan.UnreadableFolders.Length+" elapsed_ms="+clock.ElapsedMilliseconds);
                }catch(OperationCanceledException){}catch(Exception error){lock(gate){if(current==session)session.Failed=true;}NativeReelBridge.Log("Picker worker failed: "+error.GetType().Name);}
            });
        }
        private static LibrarySearchSong[] Merge(LibrarySearchSong[] cached,LibrarySearchSong[] scanned) {
            var songs=new Dictionary<string,LibrarySearchSong>(StringComparer.OrdinalIgnoreCase);
            foreach(var song in cached)songs[song.Filename]=song;
            foreach(var song in scanned)if(!songs.ContainsKey(song.Filename))songs[song.Filename]=song;
            var result=new LibrarySearchSong[songs.Count];songs.Values.CopyTo(result,0);return result;
        }
        private static void Publish(Session session,LibrarySearchSong[] songs,bool partial) {
            session.Cancel.Token.ThrowIfCancellationRequested();
            string[] names=new string[songs.Length];for(int i=0;i<names.Length;i++)names[i]=songs[i].SearchText;
            PickerSearchIndex previous;
            lock(gate){if(current!=session)return;previous=session.Index;}
            var index=new PickerSearchIndex(names,previous,()=>session.Cancel.IsCancellationRequested);
            lock(gate){if(current!=session)return;session.Songs=songs;session.Index=index;session.Partial=partial;session.Revision++;}
            Search(session);
        }
        private static void Search(Session session) {
            lock(gate){if(current!=session||session.Index==null||session.Searching||session.Query.Length==0)return;session.Searching=true;}
            ThreadPool.QueueUserWorkItem(_=>{
                // One worker per session: new revisions replace pending work,
                // rather than filling the pool with obsolete full-library scans.
                for(;;) {
                    string query;int revision;PickerSearchIndex index;LibrarySearchSong[] songs;
                    lock(gate){
                        if(current!=session||session.Cancel.IsCancellationRequested||session.Query.Length==0||session.Published==session.Revision){session.Searching=false;return;}
                        query=session.Query;revision=session.Revision;index=session.Index;songs=session.Songs;
                    }
                    try {
                        int[] matches=index.Find(query,()=>{lock(gate)return current!=session||session.Cancel.IsCancellationRequested||session.Revision!=revision;});
                        lock(gate){if(current==session&&session.Revision==revision){session.Matches=matches;session.MatchedSongs=songs;session.Published=revision;}}
                    }catch(OperationCanceledException){}catch(Exception error){
                        lock(gate){session.Searching=false;if(current==session)session.Failed=true;}
                        NativeReelBridge.Log("Picker worker failed: "+error.GetType().Name);return;
                    }
                }
            });
        }

        private static void Restore(Session session,bool layout) {
            if(session.Saved==IntPtr.Zero)return;
            IntPtr saved=session.Saved;session.Saved=IntPtr.Zero;
            swap(IntPtr.Add(session.Menu,276),saved);vectorDtor(saved);Marshal.FreeHGlobal(saved);
            session.Shown=null;if(layout){rebuild(session.Menu);visibility(session.Menu);}
        }
        private static void Close(bool layout) {
            Session session;lock(gate){session=current;current=null;}
            if(session==null)return;session.Cancel.Cancel();Restore(session,layout);
            // Worker callbacks can still inspect the cancellation token.
        }
        private static void Apply(Session session,int[] matches,LibrarySearchSong[] songs) {
            const int maximumRows=200;int count=Math.Min(matches.Length,maximumRows);
            IntPtr vector=Storage(12),entry=Storage(28);
            var shown=new LibrarySearchSong[count];
            try {
                // Empty results deliberately use zero native entries, not a
                // synthetic file that the original picker might try to open.
                for(int i=0;i<count;i++) {
                    var song=songs[matches[i]];shown[i]=song;
                    string label=Path.GetFileName(song.Filename.Substring(4));
                    if(song.Artist.Length>0)label=song.Artist+" - "+song.Title+"  ("+label+")";
                    IntPtr text=Marshal.StringToHGlobalUni(label);
                    try{wideCtor(entry,text);try{Marshal.WriteInt32(entry,24,4);push(vector,entry);}finally{wideDtor(entry);}}finally{Marshal.FreeHGlobal(text);}
                }
                if(session.Saved==IntPtr.Zero){session.Saved=Storage(12);swap(IntPtr.Add(session.Menu,276),session.Saved);}
                swap(IntPtr.Add(session.Menu,276),vector);session.Shown=shown;session.Total=matches.Length;rebuild(session.Menu);visibility(session.Menu);
            }finally{vectorDtor(vector);Marshal.FreeHGlobal(vector);Marshal.FreeHGlobal(entry);}
        }
        private static void RememberFolder(IntPtr menu,string filename) {
            string parent=Path.GetDirectoryName(filename);
            if(String.IsNullOrEmpty(parent))throw new IOException("Search result has no parent folder");
            IntPtr save=saveGame();if(save==IntPtr.Zero)throw new IOException("Original library unavailable");
            IntPtr wide=Storage(24),narrow=Storage(24),text=Marshal.StringToHGlobalUni(parent);
            bool converted=false,consumed=false;
            try {
                wideCtor(wide,text);shortPath(menu,narrow,wide);converted=true;
                if(Marshal.ReadInt32(narrow,16)==0)throw new IOException("Search folder conversion failed");
                // Like native handleScreenInput: setter consumes its by-value string.
                consumed=true;rememberFolder(save,narrow);
            }finally{if(converted&&!consumed)narrowDtor(narrow);Marshal.FreeHGlobal(wide);Marshal.FreeHGlobal(narrow);Marshal.FreeHGlobal(text);}
        }
        private static int Select(Session session,int row) {
            if(session.Shown==null||row<0||row>=session.Shown.Length)return 0;
            return SelectSong(session,session.Shown[row]);
        }
        private static int SelectSong(Session session,LibrarySearchSong song) {
            string path=song.Filename.Substring(4);if(!File.Exists(path))return -2;
            IntPtr wide=Storage(24),narrow=Storage(24),chosen=Storage(24),text=Marshal.StringToHGlobalUni(path);
            bool converted=false,constructed=false;
            try {
                wideCtor(wide,text);
                // The original conversion consumes its by-value wide string.
                shortPath(session.Menu,narrow,wide);converted=true;
                int length=Marshal.ReadInt32(narrow,16);if(length==0)return -2;
                IntPtr data=Marshal.ReadInt32(narrow,20)<16?narrow:Marshal.ReadIntPtr(narrow);
                byte[] filename=new byte[length+5];filename[0]=(byte)'h';filename[1]=(byte)'s';filename[2]=(byte)'t';filename[3]=(byte)':';Marshal.Copy(data,filename,4,length);
                IntPtr bytes=Marshal.AllocHGlobal(filename.Length);try{Marshal.Copy(filename,0,bytes,filename.Length);narrowCtor(chosen,bytes);constructed=true;}finally{Marshal.FreeHGlobal(bytes);}
                RememberFolder(session.Menu,path);
                selected(session.Menu,chosen);
                lock(gate){
                    lastRandomPath=song.Filename;
                    for(int i=0;i<shuffleBag.Count;i++)if(string.Equals(shuffleBag[i],song.Filename,StringComparison.OrdinalIgnoreCase)){
                        shuffleBag.RemoveAt(i);if(i<shuffleBagPosition)shuffleBagPosition--;break;
                    }
                }
                return 1;
            }finally{if(constructed)narrowDtor(chosen);if(converted)narrowDtor(narrow);Marshal.FreeHGlobal(wide);Marshal.FreeHGlobal(narrow);Marshal.FreeHGlobal(chosen);Marshal.FreeHGlobal(text);}
        }
        private static int Roll(Session session,string folder) {
            LibrarySearchSong[] songs;
            lock(gate){if(session.Failed)return -2;songs=session.Songs;}
            if(songs==null)return -1;
            string prefix=(folder??"").TrimEnd('\\');
            if(prefix.Length>0)prefix+='\\';
            LibrarySearchSong[] matches;ulong signature;LibrarySearchSong chosen=null;
            lock(gate){
                if(!session.RollSignatures.TryGetValue(prefix,out signature)){
                    var candidates=new List<LibrarySearchSong>();
                    foreach(var song in songs) {
                        if(song==null||song.Filename==null||!song.Filename.StartsWith("hst:",StringComparison.Ordinal))continue;
                        string path=song.Filename.Substring(4);
                        if(prefix.Length>0&&!path.StartsWith(prefix,StringComparison.OrdinalIgnoreCase))continue;
                        candidates.Add(song);
                    }
                    matches=candidates.ToArray();session.RollMatches[prefix]=matches;
                    var paths=new List<string>(matches.Length);foreach(var song in matches)paths.Add(song.Filename);
                    signature=PickerShuffle.Signature(paths);session.RollSignatures[prefix]=signature;
                }else matches=session.RollMatches[prefix];
                if(matches.Length==0)return 0;
                if(shuffleBag.Count==0||shuffleBagPosition>=shuffleBag.Count
                    ||!string.Equals(shuffleBagPrefix,prefix,StringComparison.OrdinalIgnoreCase)
                    ||shuffleBagSignature!=signature){
                    var paths=new List<string>(matches.Length);foreach(var song in matches)paths.Add(song.Filename);
                    PickerShuffle.Refill(shuffleBag,paths,random,lastRandomPath);
                    shuffleBagPosition=0;shuffleBagPrefix=prefix;shuffleBagSignature=signature;
                }
                if(shuffleBag.Count==0)return 0;
                string chosenPath=shuffleBag[shuffleBagPosition++];
                for(int i=0;i<matches.Length;i++)if(string.Equals(matches[i].Filename,chosenPath,StringComparison.OrdinalIgnoreCase)){chosen=matches[i];break;}
                if(chosen==null)chosen=matches[0];
            }
            int result=SelectSong(session,chosen);
            if(result==1)NativeReelBridge.Log("Picker random roll: candidates="+matches.Length+" path="+chosen.Filename.Substring(4));
            return result;
        }
        private static int Dispatch(int operation,IntPtr menu,IntPtr text,int argument) {
            try {
                if(operation==0){Start(menu);return 1;}
                Session session;lock(gate)session=current;if(session==null||session.Menu!=menu)return -2;
                if(operation==3){Close(argument!=0);return 1;}
                if(operation==4)return Select(session,argument);
                if(operation==6)return Roll(session,Marshal.PtrToStringUni(text)??"");
                if(operation==1) {
                    string query=Marshal.PtrToStringUni(text)??"";
                    lock(gate){session.Query=query;session.Revision++;}
                    if(query.Length==0)Restore(session,true);else Search(session);
                }
                int[] matches=null;LibrarySearchSong[] songs=null;
                lock(gate) {
                    if(session.Failed)return -2;
                    if(session.Query.Length==0)return -3;
                    if(session.Index==null||session.Published!=session.Revision)return -1;
                    if(session.Applied!=session.Published){matches=session.Matches;songs=session.MatchedSongs;session.Applied=session.Published;}
                }
                if(matches!=null)Apply(session,matches,songs);
                return session.Partial?-(session.Total+10):session.Total;
            }catch(Exception error){lock(gate){if(current!=null&&current.Menu==menu)current.Failed=true;}NativeReelBridge.Log("Picker search operation failed: "+error.GetType().Name);return -2;}
        }
    }
    // Strawberry's shuffle-all semantics: shuffle the whole candidate list,
    // put the current track first, then play the rest without replacement.
    // Here the current track is removed from the bag for the upcoming cycle.
    internal static class PickerShuffle {
        internal static ulong Signature(IList<string> paths) {
            ulong hash=1469598103934665603UL;
            unchecked {
                for(int i=0;i<paths.Count;i++) {
                    string path=paths[i];
                    for(int c=0;c<path.Length;c++){hash^=path[c];hash*=1099511628211UL;}
                    hash^=0x9e3779b97f4a7c15UL;hash*=1099511628211UL;
                }
                hash^=(ulong)paths.Count*0x9e3779b97f4a7c15UL;
            }
            return hash;
        }
        internal static void Refill(List<string> bag,IList<string> paths,Random random,string last) {
            bag.Clear();
            for(int i=0;i<paths.Count;i++)bag.Add(paths[i]);
            for(int i=bag.Count-1;i>0;i--) {
                int j=random.Next(i+1);
                string value=bag[i];bag[i]=bag[j];bag[j]=value;
            }
            if(bag.Count>1&&!string.IsNullOrEmpty(last)) {
                for(int i=0;i<bag.Count;i++)if(string.Equals(bag[i],last,StringComparison.OrdinalIgnoreCase)){bag.RemoveAt(i);break;}
            }
        }
    }
}
