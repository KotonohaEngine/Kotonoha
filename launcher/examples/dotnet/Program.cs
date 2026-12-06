using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using Avalonia;
using Kotonoha.Launcher;

namespace KotonohaBridgeTest;

internal static class Program
{
    // Repo local do exemplo (launcher/examples/dotnet). KOTONOHA_REPO pode
    // sobrescrever; o fallback sobe seis niveis a partir de bin/Debug/net10.0.
    public static readonly string RepoRoot = ResolveRepoRoot();

    private static readonly string BuildRoot = ResolveBuildRoot();

    public static readonly string NativeLibraryPath = ResolveNativeLibraryPath();

    private static string CoreFileName =>
        OperatingSystem.IsWindows() ? "KotonohaLauncherCore.dll" :
        OperatingSystem.IsMacOS() ? "libKotonohaLauncherCore.dylib" :
        "libKotonohaLauncherCore.so";

    private static string ResolveBuildRoot()
    {
        if (Environment.GetEnvironmentVariable("KOTONOHA_BUILD_ROOT") is { Length: > 0 } root)
            return Path.IsPathRooted(root) ? root : Path.GetFullPath(Path.Combine(RepoRoot, root));

        var candidates = new List<string>();
        if (OperatingSystem.IsWindows())
        {
            candidates.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-mingw-system"));
            candidates.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-msvc-vcpkg"));
            candidates.Add(Path.Combine(RepoRoot, "buildsystems", "visualstudio", "out", "x64", "Release"));
        }
        else if (OperatingSystem.IsMacOS())
        {
            var arch = RuntimeInformation.ProcessArchitecture == Architecture.Arm64
                ? "arm64" : "amd64";
            candidates.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-brew"));
            candidates.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-vcpkg"));
        }
        else
        {
            candidates.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-gcc-system"));
            candidates.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-vcpkg"));
        }
        return candidates.FirstOrDefault(Directory.Exists) ?? candidates[0];
    }

    private static string ResolveNativeLibraryPath()
    {
        var roots = new List<string>();
        if (Environment.GetEnvironmentVariable("KOTONOHA_NATIVE_DIR") is { Length: > 0 } nativeDir)
        {
            roots.Add(Path.IsPathRooted(nativeDir)
                ? nativeDir
                : Path.GetFullPath(Path.Combine(RepoRoot, nativeDir)));
        }
        roots.Add(BuildRoot);

        foreach (var root in roots)
        {
            var found = ResolveNativeLibrary(root);
            if (File.Exists(found)) return found;
        }
        return ResolveNativeLibrary(roots[0]);
    }

    private static string ResolveNativeLibrary(string root)
    {
        if (File.Exists(root)) return Path.GetFullPath(root);
        var candidates = new List<string>
        {
            Path.Combine(root, CoreFileName),
            Path.Combine(root, "lib", CoreFileName),
            Path.Combine(root, "bin", CoreFileName),
            Path.Combine(root, "outputs", "KotonohaLauncher", CoreFileName),
        };
        if (OperatingSystem.IsMacOS())
        {
            candidates.Add(Path.Combine(root, "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "outputs", "KotonohaLauncher.app", "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
        }
        return candidates.FirstOrDefault(File.Exists) ?? candidates[0];
    }

    public static readonly string BuildBin = Path.Combine(BuildRoot, "bin");

    // --attached runs the game inside the example process; the window is
    // hidden while SDL owns the main thread and restored when the game exits.
    public static bool AttachedMode { get; private set; }

    // Uma pasta com varios jogos: o scan e' recursivo no core.
    public static readonly string[] DefaultRoots = ResolveRoots("KOTONOHA_SCAN_ROOT",
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile),
                     "Documents", "Kotonoha", "games"));

    public static readonly string[] DdlcTestRoots =
        ResolveRoots("KOTONOHA_DDLC_ROOT", Path.Combine(DefaultRoots.FirstOrDefault() ?? "", "DDLC"));

    private static string[] ResolveRoots(string variable, string fallback)
    {
        var configured = Environment.GetEnvironmentVariable(variable);
        if (!string.IsNullOrWhiteSpace(configured))
            return configured.Split(Path.PathSeparator,
                StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
        return new[] { fallback };
    }

    [STAThread]
    public static int Main(string[] args)
    {
        AttachedMode = Array.Exists(args, a => a == "--attached");
        // O motor procura assets/fonts no diretorio de trabalho.
        if (Directory.Exists(BuildBin))
            Directory.SetCurrentDirectory(BuildBin);
        EnsureNativeDependencies();
        NativeLibrary.SetDllImportResolver(
            typeof(KotonohaLauncher).Assembly, ResolveKotonohaCore);
        if (Environment.GetEnvironmentVariable("KOTONOHA_DETACHED_HOST") is { Length: > 0 } hostPath)
        {
            try { KotonohaLauncher.SetDetachedHost(hostPath); }
            catch (Exception ex) when (ex is DllNotFoundException or EntryPointNotFoundException) { }
        }

        if (Array.Exists(args, a => a is "--selftest" or "--headless"))
            return HeadlessSelfTest.Run(args);

        BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
        return 0;
    }

    private static string ResolveRepoRoot()
    {
        string? fromEnv = Environment.GetEnvironmentVariable("KOTONOHA_REPO");
        if (!string.IsNullOrWhiteSpace(fromEnv))
            return Path.GetFullPath(fromEnv);
        foreach (var start in new[] { AppContext.BaseDirectory, Directory.GetCurrentDirectory() })
        {
            var cur = new DirectoryInfo(start);
            while (cur is not null)
            {
                if (File.Exists(Path.Combine(cur.FullName, "CMakeLists.txt")) &&
                    Directory.Exists(Path.Combine(cur.FullName, "launcher")))
                {
                    return cur.FullName;
                }
                cur = cur.Parent;
            }
        }
        return Path.GetFullPath(Path.Combine(
            AppContext.BaseDirectory, "../../../../../.."));
    }

    private static string ResolveNativeDirectory(string libraryPath)
    {
        var dir = Path.GetDirectoryName(libraryPath) ?? Path.Combine(BuildRoot, "lib");
        if (OperatingSystem.IsMacOS())
        {
            var cur = new DirectoryInfo(dir);
            for (int i = 0; i < 4 && cur is not null; i++, cur = cur.Parent)
            {
                if (cur.Name.EndsWith(".framework", StringComparison.OrdinalIgnoreCase) &&
                    cur.Parent is not null)
                {
                    return cur.Parent.FullName;
                }
            }
        }
        return dir;
    }

    // O dylib do Kotonoha referencia dependencias via @rpath e nao tem
    // LC_RPATH. Pre-carrega-las em multiplas passagens para que o dyld as
    // reutilize quando resolver o core (alternativa ao DYLD_LIBRARY_PATH).
    private static void EnsureNativeDependencies()
    {
        string nativeDir = ResolveNativeDirectory(NativeLibraryPath);
        string parentDir = Directory.GetParent(nativeDir)?.FullName ?? BuildRoot;

        var hostName = OperatingSystem.IsWindows() ? "KotonohaGameHost.exe" : "KotonohaGameHost";
        var hostCandidates = new[]
        {
            Path.Combine(nativeDir, hostName),
            Path.Combine(nativeDir, "KotonohaLauncherCore.framework", "Versions", "A", "Helpers", hostName),
            Path.Combine(parentDir, "outputs", "KotonohaLauncher.app", "Contents", "MacOS", hostName),
            Path.Combine(parentDir, "outputs", "KotonohaLauncher", hostName),
            Path.Combine(parentDir, "bin", hostName),
            Path.Combine(BuildRoot, "outputs", "KotonohaLauncher.app", "Contents", "MacOS", hostName),
            Path.Combine(BuildRoot, "outputs", "KotonohaLauncher", hostName),
            Path.Combine(BuildRoot, "bin", hostName),
        };
        foreach (string host in hostCandidates)
        {
            if (!File.Exists(host)) continue;
            Environment.SetEnvironmentVariable("KOTONOHA_DETACHED_HOST", host);
            break;
        }

        if (OperatingSystem.IsWindows())
        {
            var path = Environment.GetEnvironmentVariable("PATH") ?? "";
            if (!path.Split(Path.PathSeparator).Contains(nativeDir, StringComparer.OrdinalIgnoreCase))
                Environment.SetEnvironmentVariable("PATH", nativeDir + Path.PathSeparator + path);
        }

        var dirsToScan = new List<string> { nativeDir };
        var vcpkgRoot = Path.Combine(parentDir, "vcpkg_installed");
        if (Directory.Exists(vcpkgRoot))
        {
            foreach (var triplet in Directory.GetDirectories(vcpkgRoot))
            {
                var vcpkgLib = Path.Combine(triplet, "lib");
                if (Directory.Exists(vcpkgLib)) dirsToScan.Add(vcpkgLib);
            }
        }

        var pending = new List<string>();
        foreach (var dir in dirsToScan.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            if (!Directory.Exists(dir)) continue;
            if (OperatingSystem.IsMacOS())
            {
                foreach (var fwDir in Directory.GetDirectories(dir, "*.framework"))
                {
                    var fwName = Path.GetFileNameWithoutExtension(fwDir);
                    if (fwName.Equals("KotonohaLauncherCore", StringComparison.OrdinalIgnoreCase)) continue;
                    var fwBin = Path.Combine(fwDir, fwName);
                    if (File.Exists(fwBin)) pending.Add(fwBin);
                }
            }
            foreach (var file in Directory.GetFiles(dir))
            {
                if (Path.GetFullPath(file).Equals(Path.GetFullPath(NativeLibraryPath), StringComparison.OrdinalIgnoreCase))
                    continue;
                var ext = Path.GetExtension(file);
                bool isShared =
                    (OperatingSystem.IsWindows() && ext.Equals(".dll", StringComparison.OrdinalIgnoreCase)) ||
                    (OperatingSystem.IsMacOS() && ext.Equals(".dylib", StringComparison.OrdinalIgnoreCase)) ||
                    (OperatingSystem.IsLinux() && (ext.Equals(".so", StringComparison.OrdinalIgnoreCase) ||
                                                   Path.GetFileName(file).Contains(".so.", StringComparison.OrdinalIgnoreCase)));
                if (isShared) pending.Add(file);
            }
        }

        pending = pending.Distinct(StringComparer.OrdinalIgnoreCase)
            .OrderBy(p => p, StringComparer.OrdinalIgnoreCase)
            .ToList();
        for (int pass = 0; pass < 6 && pending.Count > 0; pass++)
        {
            var next = new List<string>();
            int loaded = 0;
            foreach (var path in pending)
            {
                try { NativeLibrary.Load(path); loaded++; }
                catch (Exception ex) when (ex is DllNotFoundException or BadImageFormatException) { next.Add(path); }
            }
            if (loaded == 0) break;
            pending = next;
        }
    }

    private static IntPtr ResolveKotonohaCore(
        string libraryName, Assembly assembly, DllImportSearchPath? searchPath)
    {
        if (libraryName == "KotonohaLauncherCore")
            return NativeLibrary.Load(NativeLibraryPath);
        return IntPtr.Zero;
    }

    // Configuracao do Avalonia, nao remover (usada tambem pelo designer).
    public static AppBuilder BuildAvaloniaApp() => AppBuilder.Configure<App>()
        .UsePlatformDetect()
        .WithInterFont()
        .LogToTrace();
}
