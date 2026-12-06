using System.Reflection;
using System.Runtime.InteropServices;
using Kotonoha.Launcher;

namespace Kotonoha.Manager.Services;

/// <summary>
/// Resolves KotonohaLauncherCore (.dll / .dylib / .so / macOS .framework) and
/// KotonohaGameHost across Windows, Linux, and macOS build layouts (CMake
/// brew/vcpkg/mingw/gcc, Visual Studio, and Xcode .app bundles).
/// KOTONOHA_NATIVE_DIR overrides auto-detection and may point to a build root,
/// lib/, bin/, outputs/KotonohaLauncher, a .app bundle, or Contents/Frameworks.
/// </summary>
public static class NativeLibraryResolver
{
    public static string RepoRoot { get; } = ResolveRepoRoot();

    public static string? NativeDirectory { get; private set; }

    public static string? NativeLibraryPath { get; private set; }

    public static string? DetachedHostPath { get; private set; }

    private static string CoreFileName =>
        OperatingSystem.IsWindows() ? "KotonohaLauncherCore.dll" :
        OperatingSystem.IsMacOS() ? "libKotonohaLauncherCore.dylib" :
        "libKotonohaLauncherCore.so";

    public static void Install()
    {
        var overrideDir = Environment.GetEnvironmentVariable("KOTONOHA_NATIVE_DIR");
        if (!string.IsNullOrWhiteSpace(overrideDir) && !Path.IsPathRooted(overrideDir))
            overrideDir = Path.GetFullPath(Path.Combine(RepoRoot, overrideDir));

        var searchRoots = new List<string>();
        if (!string.IsNullOrWhiteSpace(overrideDir))
            searchRoots.Add(overrideDir);

        if (OperatingSystem.IsWindows())
        {
            var arch = RuntimeInformation.ProcessArchitecture == Architecture.Arm64
                ? "ARM64" : "x64";
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-mingw-system", "outputs", "KotonohaLauncher"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-mingw-system", "bin"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-msvc-vcpkg-release", "bin"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-msvc-vcpkg", "bin"));
            searchRoots.Add(Path.Combine(RepoRoot, "buildsystems", "visualstudio", "out", arch, "Release"));
            searchRoots.Add(Path.Combine(RepoRoot, "buildsystems", "visualstudio", "out", arch, "Debug"));
        }
        else if (OperatingSystem.IsMacOS())
        {
            var arch = RuntimeInformation.ProcessArchitecture == Architecture.Arm64
                ? "arm64" : "amd64";
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-brew", "lib"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-vcpkg", "lib"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-brew"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-vcpkg"));
        }
        else
        {
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-gcc-system", "outputs", "KotonohaLauncher"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-gcc-system", "lib"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-vcpkg", "lib"));
            searchRoots.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-vcpkg", "outputs", "KotonohaLauncher"));
        }

        // Also scan any preset directory under out/build as a fallback.
        var outBuild = Path.Combine(RepoRoot, "out", "build");
        if (Directory.Exists(outBuild))
        {
            foreach (var presetDir in Directory.GetDirectories(outBuild)
                         .OrderBy(d => d, StringComparer.OrdinalIgnoreCase))
            {
                searchRoots.Add(presetDir);
            }
        }

        foreach (var root in searchRoots.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            var found = FindCoreLibrary(root);
            if (found is null) continue;
            NativeLibraryPath = found;
            NativeDirectory = ResolveNativeDirectory(found);
            break;
        }

        if (NativeDirectory is not null)
        {
            // Os assets (fontes/shaders) ficam no output do dotnet, nao no
            // output nativo: o SDL/engine os abre relativos ao diretorio atual.
            Directory.SetCurrentDirectory(AppContext.BaseDirectory);
            // O host de jogo filho resolve DLLs/libs pelo PATH herdado (Windows).
            var path = Environment.GetEnvironmentVariable("PATH") ?? "";
            if (!path.Split(Path.PathSeparator).Contains(NativeDirectory,
                    StringComparer.OrdinalIgnoreCase))
            {
                Environment.SetEnvironmentVariable("PATH",
                    NativeDirectory + Path.PathSeparator + path);
            }
            PreloadDependencies(NativeDirectory, NativeLibraryPath!);
        }

        NativeLibrary.SetDllImportResolver(typeof(KotonohaLauncher).Assembly, Resolve);

        EnsureDetachedHost();
    }

    /// <summary>
    /// Searches a directory (build root, lib/, bin/, outputs/KotonohaLauncher,
    /// .app bundle, or Contents/Frameworks) for KotonohaLauncherCore.
    /// </summary>
    internal static string? FindCoreLibrary(string root)
    {
        if (File.Exists(root))
            return root;
        if (!Directory.Exists(root))
            return null;

        var candidates = new List<string>
        {
            Path.Combine(root, CoreFileName),
            Path.Combine(root, "lib", CoreFileName),
            Path.Combine(root, "bin", CoreFileName),
            Path.Combine(root, "outputs", "KotonohaLauncher", CoreFileName),
        };

        if (OperatingSystem.IsMacOS())
        {
            // Xcode / macOS framework bundle layouts
            candidates.Add(Path.Combine(root, "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "KotonohaLauncherCore.framework", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "Contents", "Frameworks", "KotonohaLauncherCore.framework", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "outputs", "KotonohaLauncher.app", "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
            candidates.Add(Path.Combine(root, "outputs", "Kotonoha.app", "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
            // Handle paths pointing inside a .app bundle (e.g. Contents/Frameworks/...)
            var cur = new DirectoryInfo(root);
            for (int depth = 0; depth < 6 && cur is not null; depth++, cur = cur.Parent)
            {
                if (cur.Name.EndsWith(".app", StringComparison.OrdinalIgnoreCase))
                {
                    candidates.Add(Path.Combine(cur.FullName, "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "KotonohaLauncherCore"));
                    var buildRoot = cur.Parent?.Parent?.FullName;
                    if (!string.IsNullOrEmpty(buildRoot))
                        candidates.Add(Path.Combine(buildRoot, "lib", CoreFileName));
                    break;
                }
            }
        }

        foreach (var candidate in candidates)
        {
            if (File.Exists(candidate))
                return Path.GetFullPath(candidate);
        }

        return null;
    }

    private static string ResolveNativeDirectory(string libraryPath)
    {
        var dir = Path.GetDirectoryName(libraryPath)!;
        // For a macOS framework binary (.../KotonohaLauncherCore.framework/Versions/A/KotonohaLauncherCore),
        // the parent Frameworks/ directory holds all sibling frameworks and dylibs.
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

    /// <summary>
    /// Points the core at KotonohaGameHost right before a detached launch.
    /// Safe to call repeatedly: build outputs may appear after startup.
    /// </summary>
    public static void EnsureDetachedHost()
    {
        var hostNames = OperatingSystem.IsWindows()
            ? new[] { "KotonohaGameHost.exe" }
            : new[] { "KotonohaGameHost" };

        var searchDirs = new List<string>();
        if (NativeDirectory is not null)
        {
            searchDirs.Add(NativeDirectory);
            var parent = Directory.GetParent(NativeDirectory);
            if (parent is not null)
            {
                searchDirs.Add(parent.FullName);
                if (parent.Parent is not null)
                    searchDirs.Add(parent.Parent.FullName);
            }
        }
        if (OperatingSystem.IsMacOS())
        {
            var arch = RuntimeInformation.ProcessArchitecture == Architecture.Arm64
                ? "arm64" : "amd64";
            searchDirs.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-brew"));
            searchDirs.Add(Path.Combine(RepoRoot, "out", "build", $"macos-{arch}-vcpkg"));
        }
        else if (OperatingSystem.IsWindows())
        {
            searchDirs.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-mingw-system"));
            searchDirs.Add(Path.Combine(RepoRoot, "out", "build", "windows-x64-msvc-vcpkg"));
            searchDirs.Add(Path.Combine(RepoRoot, "buildsystems", "visualstudio", "out", "x64", "Release"));
            searchDirs.Add(Path.Combine(RepoRoot, "buildsystems", "visualstudio", "out", "x64", "Debug"));
        }
        else
        {
            searchDirs.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-gcc-system"));
            searchDirs.Add(Path.Combine(RepoRoot, "out", "build", "linux-x64-vcpkg"));
        }

        foreach (var root in searchDirs.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            if (!Directory.Exists(root)) continue;
            var hostCandidates = new List<string>();
            foreach (var name in hostNames)
            {
                hostCandidates.Add(Path.Combine(root, name));
                hostCandidates.Add(Path.Combine(root, "KotonohaLauncherCore.framework", "Versions", "A", "Helpers", name));
                hostCandidates.Add(Path.Combine(root, "outputs", "KotonohaLauncher.app", "Contents", "MacOS", name));
                hostCandidates.Add(Path.Combine(root, "outputs", "Kotonoha.app", "Contents", "Frameworks", "KotonohaLauncherCore.framework", "Versions", "A", "Helpers", name));
                hostCandidates.Add(Path.Combine(root, "outputs", "KotonohaLauncher", name));
                hostCandidates.Add(Path.Combine(root, "bin", name));
            }
            var found = hostCandidates.FirstOrDefault(File.Exists);
            if (found is null) continue;
            DetachedHostPath = found;
            Environment.SetEnvironmentVariable("KOTONOHA_DETACHED_HOST", found);
            if (NativeLibraryPath is not null)
            {
                try { KotonohaLauncher.SetDetachedHost(found); }
                catch (Exception ex) when (ex is DllNotFoundException or EntryPointNotFoundException) { }
            }
            break;
        }
    }

    private static IntPtr Resolve(string libraryName, Assembly assembly,
                                  DllImportSearchPath? searchPath)
    {
        if (libraryName != "KotonohaLauncherCore" || NativeLibraryPath is null)
            return IntPtr.Zero;
        return NativeLibrary.Load(NativeLibraryPath);
    }

    private static void PreloadDependencies(string directory, string coreLibraryPath)
    {
        var dirsToScan = new List<string> { directory };
        var parent = Directory.GetParent(directory)?.FullName;
        if (!string.IsNullOrEmpty(parent))
        {
            var vcpkgRoot = Path.Combine(parent, "vcpkg_installed");
            if (Directory.Exists(vcpkgRoot))
            {
                foreach (var tripletDir in Directory.GetDirectories(vcpkgRoot))
                {
                    var libDir = Path.Combine(tripletDir, "lib");
                    if (Directory.Exists(libDir)) dirsToScan.Add(libDir);
                    var binDir = Path.Combine(tripletDir, "bin");
                    if (Directory.Exists(binDir)) dirsToScan.Add(binDir);
                }
            }
        }

        var candidates = new List<string>();
        foreach (var dir in dirsToScan.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            if (!Directory.Exists(dir)) continue;

            if (OperatingSystem.IsMacOS())
            {
                // Preload sibling Apple frameworks (e.g. Python.framework, KotonohaEngine.framework)
                foreach (var fwDir in Directory.GetDirectories(dir, "*.framework"))
                {
                    var fwName = Path.GetFileNameWithoutExtension(fwDir);
                    if (fwName.Equals("KotonohaLauncherCore", StringComparison.OrdinalIgnoreCase))
                        continue;
                    var fwBin = Path.Combine(fwDir, fwName);
                    if (File.Exists(fwBin))
                        candidates.Add(fwBin);
                }
            }

            foreach (var file in Directory.GetFiles(dir))
            {
                if (Path.GetFullPath(file).Equals(coreLibraryPath, StringComparison.OrdinalIgnoreCase))
                    continue;
                var ext = Path.GetExtension(file);
                bool isShared =
                    (OperatingSystem.IsWindows() && ext.Equals(".dll", StringComparison.OrdinalIgnoreCase)) ||
                    (OperatingSystem.IsMacOS() && ext.Equals(".dylib", StringComparison.OrdinalIgnoreCase)) ||
                    (OperatingSystem.IsLinux() && (ext.Equals(".so", StringComparison.OrdinalIgnoreCase) ||
                                                   Path.GetFileName(file).Contains(".so.", StringComparison.OrdinalIgnoreCase)));
                if (isShared)
                    candidates.Add(file);
            }
        }

        // Multi-pass loading resolves transitive @rpath / sibling dependencies
        // (e.g. libImgui -> libKotonohaEngine -> libKotonohaLauncherCore)
        // regardless of filename order.
        var pending = candidates
            .Distinct(StringComparer.OrdinalIgnoreCase)
            .OrderBy(p => p, StringComparer.OrdinalIgnoreCase)
            .ToList();
        for (int pass = 0; pass < 6 && pending.Count > 0; pass++)
        {
            var next = new List<string>();
            int loadedThisPass = 0;
            foreach (var path in pending)
            {
                try
                {
                    NativeLibrary.Load(path);
                    loadedThisPass++;
                }
                catch (Exception ex) when (ex is DllNotFoundException or BadImageFormatException)
                {
                    next.Add(path);
                }
            }
            if (loadedThisPass == 0)
                break;
            pending = next;
        }
    }

    private static string ResolveRepoRoot()
    {
        var fromEnv = Environment.GetEnvironmentVariable("KOTONOHA_REPO");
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
        return Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "../../../../../"));
    }
}
