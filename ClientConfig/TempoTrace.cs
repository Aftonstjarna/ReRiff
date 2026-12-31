using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

namespace ReRiff {
    // Opt-in, startup-only diagnostic. Keep original rhythm/adjustment calls,
    // branch targets, EH tables and progress values. Replace only discarded
    // timing queries plus their following progress stores with trace callbacks.
    internal static class TempoTrace {
        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        internal delegate void Observer(IntPtr analysis,IntPtr progress);
        [UnmanagedFunctionPointer(CallingConvention.ThisCall)]
        internal delegate void FinalObserver(IntPtr analysis);
        private static readonly Observer Before=(a,p)=>Observe(a,p,75,"before-rhythm");
        private static readonly Observer Raw=(a,p)=>Observe(a,p,98,"tracker-output");
        private static readonly Observer After=(a,p)=>Observe(a,p,100,"after-adjustBpm");
        private static readonly FinalObserver Final=a=>DiagnosticDump.Final(a);
        [DllImport("kernel32.dll",SetLastError=true)] private static extern bool VirtualProtect(IntPtr p,UIntPtr n,uint flags,out uint old);
        private static byte[] Hex(string s){return Enumerable.Range(0,s.Length/2).Select(i=>Convert.ToByte(s.Substring(i*2,2),16)).ToArray();}
        internal static byte[] Wrapper(IntPtr callback){
            // ldarg.0; conv.i; ldarg.s 5; conv.i; ldc.i4 callback;
            // conv.i; calli existing cdecl void(native int,pointer); nop; nop.
            byte[] code=Hex("02d30e05d32000000000d3290c0500110000");
            Array.Copy(BitConverter.GetBytes(callback.ToInt32()),0,code,6,4);return code;
        }
        internal static byte[] Wrapper1(IntPtr callback){
            // ldarg.0; ldc.i4 callback; calli existing thiscall void(native int); nop.
            byte[] code=Hex("022000000000290100001100");
            Array.Copy(BitConverter.GetBytes(callback.ToInt32()),0,code,2,4);return code;
        }
        internal static void Configure(Module game){
            string setting;var config=ConfigFiles.Read(Path.GetDirectoryName(typeof(ClientConfig).Assembly.Location),"diagnostics");
            if(!config.TryGetValue("trace_tempo",out setting)||(setting!="1"&&!setting.Equals("true",StringComparison.OrdinalIgnoreCase)))return;
            if(IntPtr.Size!=4)throw new IOException("Tempo tracing requires the original x86 game.");
            var method=game.ResolveMethod(0x06000ec9) as MethodInfo;
            if(method==null||method.Name!="gaAudioAnalysis.analyse")throw new IOException("Unexpected audio analyser.");
            byte[] original=method.GetMethodBody().GetILAsByteArray();
            using(var sha=SHA256.Create())if(!sha.ComputeHash(original).SequenceEqual(Hex("5c1260c795e9ba55df3179484059931b2dc05a8df25dc4f3055523ca75f0f65c")))throw new IOException("Original analyser IL differs.");
            IntPtr header=IntPtr.Add(Marshal.GetHINSTANCE(game),0x2c7c74);
            if(!ProgressionNative.Read(header,12).SequenceEqual(Hex("0b3004008e020000910f0011")))throw new IOException("Analyser header differs.");
            IntPtr body=IntPtr.Add(header,12);if(!ProgressionNative.Read(body,original.Length).SequenceEqual(original))throw new IOException("Analyser memory differs.");
            int[] offsets={0xc5,0x11e,0x175};Observer[] callbacks={Before,Raw,After};
            string[] expected={"2895170006260e052c080e05220000964256","2895170006260e052c080e05220000c44256","2895170006260e052c080e05220000c84256"};
            var patched=(byte[])original.Clone();
            for(int i=0;i<3;i++){
                if(!original.Skip(offsets[i]).Take(18).SequenceEqual(Hex(expected[i])))throw new IOException("Tempo trace site differs.");
                Array.Copy(Wrapper(Marshal.GetFunctionPointerForDelegate(callbacks[i])),0,patched,offsets[i],18);
            }
            // Two discarded timer queries at the end of analyse(), after beats,
            // sections, bars and loudness are complete.
            if(!original.Skip(0x251).Take(12).SequenceEqual(Hex("289517000626289517000626")))throw new IOException("Final trace site differs.");
            Array.Copy(Wrapper1(Marshal.GetFunctionPointerForDelegate(Final)),0,patched,0x251,12);
            uint old;if(!VirtualProtect(body,(UIntPtr)(uint)original.Length,0x40,out old))throw new IOException("Cannot enable tempo trace.");
            try{Marshal.Copy(patched,0,body,patched.Length);}finally{uint ignored;VirtualProtect(body,(UIntPtr)(uint)original.Length,old,out ignored);}
            NativeReelBridge.Log("TEMPO trace enabled: before-rhythm / tracker-output / after-adjustBpm / final-analysis; original Degara range=80..208 and correction threshold=100 unchanged.");
        }
        private static string F(double value){return value.ToString("R",CultureInfo.InvariantCulture);}
        private static IntPtr Pointer(byte[] b,int offset){return new IntPtr(BitConverter.ToInt32(b,offset));}
        private static string DebugName(byte[] b){
            int length=BitConverter.ToInt32(b,192),capacity=BitConverter.ToInt32(b,196);
            if(length<0||length>4096||capacity<length)return "<unavailable>";
            byte[] text=capacity<16?b.Skip(176).Take(length).ToArray():ProgressionNative.Read(Pointer(b,176),length);
            return Encoding.UTF8.GetString(text).Replace("\r"," ").Replace("\n"," ");
        }
        private static void Observe(IntPtr analysis,IntPtr progress,float value,string stage){
            // Exactly preserve the original progress store, even if tracing fails.
            if(progress!=IntPtr.Zero)Marshal.Copy(new[]{value},0,progress,1);
            try {
                byte[] state=ProgressionNative.Read(analysis,200);
                string line="TEMPO stage="+stage+" object=0x"+analysis.ToInt32().ToString("x8")+" song="+DebugName(state)+" duration="+F(BitConverter.ToSingle(state,16))+" bpm="+F(BitConverter.ToSingle(state,20));
                if(stage!="before-rhythm"){
                    uint first=BitConverter.ToUInt32(state,24),last=BitConverter.ToUInt32(state,28),end=BitConverter.ToUInt32(state,32);
                    if(last<first||end<last||(last-first)%12!=0||(last-first)/12>1000000)throw new IOException("Invalid beat vector.");
                    int count=(int)((last-first)/12);byte[] data=count==0?new byte[0]:ProgressionNative.Read(new IntPtr(unchecked((int)first)),count*12);
                    var beats=new double[count];for(int i=0;i<count;i++)beats[i]=BitConverter.ToSingle(data,i*12);
                    line+=" beats="+count;
                    if(count>1){var intervals=Enumerable.Range(1,count-1).Select(i=>beats[i]-beats[i-1]).OrderBy(v=>v).ToArray();line+=" first="+F(beats[0])+" last="+F(beats[count-1])+" grid_bpm="+F((count-1)*60/(beats[count-1]-beats[0]))+" interval_min="+F(intervals[0])+" interval_median="+F(intervals[intervals.Length/2])+" interval_max="+F(intervals[intervals.Length-1])+" first_beats="+String.Join(",",beats.Take(12).Select(F).ToArray());}
                }
                NativeReelBridge.Log(line);
            }catch(Exception e){NativeReelBridge.Log("TEMPO stage="+stage+" trace failed: "+e.Message);}
        }
    }
}
