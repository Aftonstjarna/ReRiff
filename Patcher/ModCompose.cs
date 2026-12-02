using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

// Standalone mod-composition host: rebuilds the content-addressed mod caches
// (decompress + compose + hash) ahead of game startup so the injected client
// reuses them instead of recomposing. Progress is written as a single 0-100
// integer to the --progress file for the launcher's progress bar.
internal static class ModCompose
{
    static void Atomic(string path, byte[] data) {
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        string temp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try { File.WriteAllBytes(temp, data); if (File.Exists(path)) File.Replace(temp, path, null); else File.Move(temp, path); }
        finally { if (File.Exists(temp)) File.Delete(temp); }
    }
    static void Result(string result, bool ok, string message) {
        if (result == "") return;
        Atomic(result, Encoding.Unicode.GetPreamble().Concat(Encoding.Unicode.GetBytes("[result]\nok=" + (ok ? "true" : "false") + "\nmessage=" + message.Replace('\n',' ').Replace('\r',' ') + "\n")).ToArray());
    }
    internal static int Run(string[] args) {
        string game = "", result = "", progress = "";
        try {
            var options = new Dictionary<string, string>();
            for (int i = 0; i < args.Length; i += 2) {
                if (i + 1 >= args.Length || options.ContainsKey(args[i])) throw new ArgumentException("Invalid mod-compose option.");
                options.Add(args[i], args[i + 1]);
            }
            game = Path.GetFullPath(options["--game-dir"]);
            if (options.ContainsKey("--result")) result = Path.GetFullPath(options["--result"]);
            if (options.ContainsKey("--progress")) progress = Path.GetFullPath(options["--progress"]);
            ReRiff.ModArchiveCache.Progress = (pct, phase) => {
                if (progress == "") return;
                try { Atomic(progress, Encoding.ASCII.GetBytes(pct.ToString())); } catch (IOException) { }
            };
            ReRiff.ModArchiveCache.Prepare(Path.Combine(game, "mods"), 1);
            Result(result, true, "Mod composition complete.");
            return 0;
        }
        catch (Exception error) {
            Console.Error.WriteLine(error);
            Result(result, false, error.Message);
            return 1;
        }
    }
}
