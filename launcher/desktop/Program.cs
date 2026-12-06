using Avalonia;
using Kotonoha.Manager.Services;

namespace Kotonoha.Manager;

internal static class Program
{
    [STAThread]
    public static int Main(string[] args)
    {
        NativeLibraryResolver.Install();
        if (Array.Exists(args, a => a == "--check-native"))
        {
            Console.WriteLine($"NativeDirectory={NativeLibraryResolver.NativeDirectory ?? "(null)"}");
            Console.WriteLine($"NativeLibraryPath={NativeLibraryResolver.NativeLibraryPath ?? "(null)"}");
            Console.WriteLine($"DetachedHost={NativeLibraryResolver.DetachedHostPath ?? "(null)"}");
            var presets = Kotonoha.Launcher.KotonohaLauncher.UpscalePresets();
            Console.WriteLine($"UpscalePresetsLoaded={!string.IsNullOrWhiteSpace(presets)} ({presets.Length} chars)");
            var detached = Kotonoha.Launcher.KotonohaLauncher.LaunchGameDetachedJson(
                new Kotonoha.Launcher.KotonohaGameLaunchRequest { GamePath = "/tmp", DryRun = true });
            Console.WriteLine($"DetachedDryRun={detached}");
            bool detachedOk = detached.Contains("\"ok\":true", StringComparison.Ordinal);
            if (detachedOk)
            {
                using var doc = System.Text.Json.JsonDocument.Parse(detached);
                int pid = doc.RootElement.GetProperty("pid").GetInt32();
                string? logPath = doc.RootElement.TryGetProperty("logPath", out var lp) ? lp.GetString() : null;
                for (int i = 0; i < 40 && Kotonoha.Launcher.KotonohaLauncher.IsGameRunning(pid); i++)
                    System.Threading.Thread.Sleep(50);
                Console.WriteLine($"DetachedReaped={!Kotonoha.Launcher.KotonohaLauncher.IsGameRunning(pid)}");
                if (!string.IsNullOrEmpty(logPath) && File.Exists(logPath))
                {
                    Console.WriteLine($"DetachedLog={File.ReadAllText(logPath).Trim()}");
                    try { File.Delete(logPath); } catch { }
                }
            }
            return NativeLibraryResolver.NativeLibraryPath is not null && !string.IsNullOrWhiteSpace(presets) && detachedOk ? 0 : 1;
        }
        BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
        return 0;
    }

    // Necessario para o designer do Avalonia.
    public static AppBuilder BuildAvaloniaApp() => AppBuilder.Configure<App>()
        .UsePlatformDetect()
        .WithInterFont()
        .LogToTrace();
}
