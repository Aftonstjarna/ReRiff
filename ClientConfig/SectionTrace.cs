using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace ReRiff {
    // Opt-in runtime capture for the complete gaAudioAnalysis track-generation
    // pipeline. The SBic hook replaces the original reset/compute pair with an
    // equivalent managed wrapper; the final hook replaces two discarded timer
    // queries at the end of analyse(). No analysis value is altered.
    internal static class DiagnosticDump {
        private static readonly object Gate = new object();
        private static string folder;

        internal static string Folder() {
            if (folder != null) return folder;
            string root = Path.GetDirectoryName(typeof(ClientConfig).Assembly.Location);
            folder = Path.Combine(root ?? ".", "analysis-dump");
            Directory.CreateDirectory(folder);
            return folder;
        }

        internal static string Stamp(string kind, int index) {
            string name = kind + "-" + DateTime.UtcNow.ToString("yyyyMMdd'T'HHmmssfff'Z'", CultureInfo.InvariantCulture);
            if (index >= 0) name += "-" + index.ToString(CultureInfo.InvariantCulture);
            return Path.Combine(Folder(), name);
        }

        internal static void Write(string path, string text) {
            lock (Gate) File.WriteAllText(path, text, new UTF8Encoding(false));
        }

        internal static void Append(string path, string text) {
            lock (Gate) File.AppendAllText(path, text, new UTF8Encoding(false));
        }

        internal static string Name(IntPtr analysis) {
            try {
                int length = I32(new IntPtr(analysis.ToInt32() + 192));
                int capacity = I32(new IntPtr(analysis.ToInt32() + 196));
                if (length < 0 || length > 4096 || capacity < length) return "<unavailable>";
                IntPtr text = capacity < 16 ? new IntPtr(analysis.ToInt32() + 176) : Ptr(new IntPtr(analysis.ToInt32() + 176));
                return Encoding.UTF8.GetString(ProgressionNative.Read(text, length)).Replace("\r", " ").Replace("\n", " ");
            } catch (Exception) { return "<unavailable>"; }
        }

        internal static void Final(IntPtr analysis) {
            try {
                int i, count;
                var sb = new StringBuilder();
                sb.AppendLine("FINAL utc=" + DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture));
                sb.AppendLine("analysis=0x" + analysis.ToInt32().ToString("x8"));
                sb.AppendLine("song=" + Name(analysis));
                sb.AppendLine("raw_duration=" + F(new IntPtr(analysis.ToInt32() + 16)));
                sb.AppendLine("end=" + F(new IntPtr(analysis.ToInt32() + 168)));
                sb.AppendLine("tempo=" + F(new IntPtr(analysis.ToInt32() + 20)));
                sb.AppendLine("time_signature=" + I32(new IntPtr(analysis.ToInt32() + 160)));
                sb.AppendLine("first_bar=" + I32(new IntPtr(analysis.ToInt32() + 172)));
                sb.AppendLine("first_beat=" + F(new IntPtr(analysis.ToInt32() + 200)));

                IntPtr beats = new IntPtr(analysis.ToInt32() + 24);
                IntPtr begin = Ptr(beats), end = Ptr(new IntPtr(beats.ToInt32() + 4));
                count = Span(begin, end, 12);
                sb.AppendLine("beats=" + count);
                for (i = 0; i < count; i++) {
                    IntPtr at = new IntPtr(begin.ToInt32() + i * 12);
                    sb.AppendLine("beat[" + i + "]=" + F(at) + "," + F(new IntPtr(at.ToInt32() + 8)));
                }

                IntPtr sections = new IntPtr(analysis.ToInt32() + 84);
                begin = Ptr(sections); end = Ptr(new IntPtr(sections.ToInt32() + 4));
                count = Span(begin, end, 12);
                sb.AppendLine("sections=" + count);
                for (i = 0; i < count; i++) {
                    IntPtr at = new IntPtr(begin.ToInt32() + i * 12);
                    sb.AppendLine("section[" + i + "]=" + F(at) + "," + F(new IntPtr(at.ToInt32() + 4)) + "," + I32(new IntPtr(at.ToInt32() + 8)));
                }
                sb.AppendLine("hex=" + BitConverter.ToString(ProgressionNative.Read(analysis, 224)).Replace("-", "").ToLowerInvariant());
                Write(Stamp("final", -1) + ".txt", sb.ToString());
            } catch (Exception e) {
                NativeReelBridge.Log("ANALYSIS final trace failed: " + e.Message);
            }
        }

        internal static int Span(IntPtr begin, IntPtr end, int width) {
            long delta = (long)end.ToInt64() - (long)begin.ToInt64();
            if (delta < 0 || width <= 0 || delta % width != 0) throw new IOException("Invalid vector span");
            long count = delta / width;
            if (count > 2000000) throw new IOException("Oversized vector");
            return (int)count;
        }

        internal static int I32(IntPtr p) { return BitConverter.ToInt32(ProgressionNative.Read(p, 4), 0); }
        internal static float F32(IntPtr p) { return BitConverter.ToSingle(ProgressionNative.Read(p, 4), 0); }
        internal static IntPtr Ptr(IntPtr p) { return new IntPtr(BitConverter.ToInt32(ProgressionNative.Read(p, 4), 0)); }
        internal static string F(IntPtr p) { return F32(p).ToString("R", CultureInfo.InvariantCulture); }
    }

    internal static class SectionTrace {
        [UnmanagedFunctionPointer(CallingConvention.ThisCall)]
        private delegate IntPtr ComputeHook(IntPtr algorithm, uint analysis);

        private static readonly ComputeHook Hook = Invoke;
        private static int calls;

        internal static void Configure(Module game) {
            string setting;
            var config = ConfigFiles.Read(Path.GetDirectoryName(typeof(ClientConfig).Assembly.Location), "diagnostics");
            if (!config.TryGetValue("trace_sections", out setting) || (setting != "1" && !setting.Equals("true", StringComparison.OrdinalIgnoreCase))) return;
            if (IntPtr.Size != 4) throw new IOException("Section tracing requires the original x86 game.");
            var method = game.ResolveMethod(0x06000eae) as MethodInfo;
            if (method == null || method.Name != "gaAudioAnalysis.analyse_sections") throw new IOException("Unexpected section analyser.");
            byte[] original = method.GetMethodBody().GetILAsByteArray();
            IntPtr header = IntPtr.Add(Marshal.GetHINSTANCE(game), 0x2c753c);
            if (!ProgressionNative.Read(header, 12).SequenceEqual(Hex("0b300d00750500008f0f0011"))) throw new IOException("Section analyser header differs.");
            IntPtr body = IntPtr.Add(header, 12);
            if (!ProgressionNative.Read(body, original.Length).SequenceEqual(original)) throw new IOException("Section analyser memory differs.");
            byte[] site = Hex("07254a1f14584a29010000110717074a4a2904000011");
            if (!original.Skip(0x33c).Take(site.Length).SequenceEqual(site)) throw new IOException("Section trace site differs.");
            var patched = (byte[])original.Clone();
            // ldloc.1; ldarg.0; ldc.i4 hook; calli thiscall(void*, int, uint); nops.
            byte[] code = Hex("0702200000000029040000110000000000000000000000");
            Array.Copy(BitConverter.GetBytes(Marshal.GetFunctionPointerForDelegate(Hook).ToInt32()), 0, code, 3, 4);
            Array.Copy(code, 0, patched, 0x33c, code.Length);
            uint old;
            if (!VirtualProtect(body, (UIntPtr)(uint)original.Length, 0x40, out old)) throw new IOException("Cannot enable section trace.");
            try { Marshal.Copy(patched, 0, body, patched.Length); }
            finally { uint ignored; VirtualProtect(body, (UIntPtr)(uint)original.Length, old, out ignored); }
            Directory.CreateDirectory(DiagnosticDump.Folder());
            NativeReelBridge.Log("SECTION trace enabled: SBic feature matrix, raw segmentation and retry parameters will be dumped to analysis-dump.");
        }

        private static IntPtr Invoke(IntPtr algorithm, uint analysis) {
            int index = Interlocked.Increment(ref calls);
            IntPtr at = new IntPtr(unchecked((int)analysis));
            try { Dump(algorithm, at, index); }
            catch (Exception e) { NativeReelBridge.Log("SECTION trace dump failed call=" + index + ": " + e.Message); }
            // Slot 5 is SBic::compute (no stack args); slot 0 is the deleting
            // destructor (this + flags). Both receive `this` in ECX, so use
            // explicit thunks instead of ThisCall delegate marshaling.
            IntPtr vtable = Marshal.ReadIntPtr(algorithm);
            IntPtr compute = Marshal.ReadIntPtr(vtable, 20);
            IntPtr destroy = Marshal.ReadIntPtr(vtable, 0);
            if (computeThunk == IntPtr.Zero) computeThunk = Thunk(compute, false);
            if (destroyThunk == IntPtr.Zero) destroyThunk = Thunk(destroy, true);
            Call1(computeThunk, algorithm);
            try { DumpSegments(algorithm, at, index); }
            catch (Exception e) { NativeReelBridge.Log("SECTION trace output failed call=" + index + ": " + e.Message); }
            return Call2(destroyThunk, algorithm, 1);
        }

        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate void Call1Delegate(IntPtr self);
        [UnmanagedFunctionPointer(CallingConvention.StdCall)]
        private delegate IntPtr Call2Delegate(IntPtr self, uint argument);
        private static IntPtr computeThunk, destroyThunk;

        private static void Call1(IntPtr thunk, IntPtr self) {
            var call = (Call1Delegate)Marshal.GetDelegateForFunctionPointer(thunk, typeof(Call1Delegate));
            call(self);
        }

        private static IntPtr Call2(IntPtr thunk, IntPtr self, uint argument) {
            var call = (Call2Delegate)Marshal.GetDelegateForFunctionPointer(thunk, typeof(Call2Delegate));
            return call(self, argument);
        }

        private static IntPtr Thunk(IntPtr target, bool withArgument) {
            IntPtr memory = VirtualAlloc(IntPtr.Zero, (UIntPtr)64, 0x3000, 0x40);
            if (memory == IntPtr.Zero) throw new IOException("Cannot allocate call thunk");
            byte[] code;
            int immediate;
            if (withArgument) {
                // mov ecx,[esp+4]; mov eax,[esp+8]; push eax; mov eax,target;
                // call eax; ret 8
                code = Hex("8b4c24048b44240850b800000000ffd0c20800");
                immediate = 10;
            } else {
                // mov ecx,[esp+4]; mov eax,target; call eax; ret 4
                code = Hex("8b4c2404b800000000ffd0c20400");
                immediate = 5;
            }
            Array.Copy(BitConverter.GetBytes(target.ToInt32()), 0, code, immediate, 4);
            Marshal.Copy(code, 0, memory, code.Length);
            return memory;
        }

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr VirtualAlloc(IntPtr address, UIntPtr size, uint type, uint protect);

        private static void Dump(IntPtr algorithm, IntPtr analysis, int index) {
            IntPtr matrix = DiagnosticDump.Ptr(new IntPtr(algorithm.ToInt32() + 0x84));
            int features = DiagnosticDump.I32(new IntPtr(matrix.ToInt32() + 0x20));
            int frames = DiagnosticDump.I32(new IntPtr(matrix.ToInt32() + 0x24));
            if (features < 0 || features > 64 || frames < 0 || frames > 2000000) throw new IOException("Invalid feature matrix dimensions");
            IntPtr rows = DiagnosticDump.Ptr(new IntPtr(matrix.ToInt32() + 0x1c));
            byte[] data = new byte[features * frames * 4];
            for (int i = 0; i < features; i++) {
                IntPtr row = DiagnosticDump.Ptr(new IntPtr(rows.ToInt32() + i * 4));
                Marshal.Copy(row, data, i * frames * 4, frames * 4);
            }
            string path = DiagnosticDump.Stamp("section", index);
            var sb = new StringBuilder();
            sb.AppendLine("SECTION utc=" + DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture));
            sb.AppendLine("call=" + index);
            sb.AppendLine("analysis=0x" + analysis.ToInt32().ToString("x8"));
            sb.AppendLine("sbic=0x" + algorithm.ToInt32().ToString("x8"));
            IntPtr vtable = DiagnosticDump.Ptr(algorithm);
            sb.AppendLine("vtable=0x" + vtable.ToInt32().ToString("x8"));
            for (int v = 0; v < 8; v++) sb.AppendLine("vt[" + v + "]=0x" + DiagnosticDump.Ptr(new IntPtr(vtable.ToInt32() + v * 4)).ToInt32().ToString("x8"));
            sb.AppendLine("song=" + DiagnosticDump.Name(analysis));
            sb.AppendLine("raw_duration=" + DiagnosticDump.F(new IntPtr(analysis.ToInt32() + 16)));
            sb.AppendLine("end=" + DiagnosticDump.F(new IntPtr(analysis.ToInt32() + 168)));
            sb.AppendLine("tempo=" + DiagnosticDump.F(new IntPtr(analysis.ToInt32() + 20)));
            sb.AppendLine("size1=" + DiagnosticDump.I32(new IntPtr(algorithm.ToInt32() + 0xac)));
            sb.AppendLine("size2=" + DiagnosticDump.I32(new IntPtr(algorithm.ToInt32() + 0xb0)));
            sb.AppendLine("inc1=" + DiagnosticDump.I32(new IntPtr(algorithm.ToInt32() + 0xb4)));
            sb.AppendLine("inc2=" + DiagnosticDump.I32(new IntPtr(algorithm.ToInt32() + 0xb8)));
            sb.AppendLine("cpw=" + DiagnosticDump.F(new IntPtr(algorithm.ToInt32() + 0xbc)));
            sb.AppendLine("minLength=" + DiagnosticDump.I32(new IntPtr(algorithm.ToInt32() + 0xc0)));
            sb.AppendLine("cp=" + DiagnosticDump.F(new IntPtr(algorithm.ToInt32() + 0xc4)));
            sb.AppendLine("features=" + features + "x" + frames);
            DiagnosticDump.Write(path + ".txt", sb.ToString());
            File.WriteAllBytes(path + ".f32", data);
        }

        private static void DumpSegments(IntPtr algorithm, IntPtr analysis, int index) {
            IntPtr vector = DiagnosticDump.Ptr(new IntPtr(algorithm.ToInt32() + 0xa8));
            IntPtr begin = DiagnosticDump.Ptr(vector), end = DiagnosticDump.Ptr(new IntPtr(vector.ToInt32() + 4));
            int count = DiagnosticDump.Span(begin, end, 4);
            var sb = new StringBuilder();
            sb.AppendLine("SEGMENTS call=" + index + " utc=" + DateTime.UtcNow.ToString("o", CultureInfo.InvariantCulture));
            sb.AppendLine("song=" + DiagnosticDump.Name(analysis));
            sb.AppendLine("count=" + count);
            for (int i = 0; i < count; i++) sb.AppendLine("seg[" + i + "]=" + DiagnosticDump.F(new IntPtr(begin.ToInt32() + i * 4)));
            DiagnosticDump.Append(DiagnosticDump.Stamp("segments", index) + ".txt", sb.ToString());
        }

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool VirtualProtect(IntPtr address, UIntPtr size, uint flags, out uint old);
        private static byte[] Hex(string s) { return Enumerable.Range(0, s.Length / 2).Select(i => Convert.ToByte(s.Substring(i * 2, 2), 16)).ToArray(); }
    }
}
