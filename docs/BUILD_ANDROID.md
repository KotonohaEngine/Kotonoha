# Android build

**English (US)** | [Português (Brasil)](BUILD_ANDROID.pt-BR.md)

Android uses `buildsystems/android/`, with one Gradle product flavor per game. Requirements: Android Studio (or SDK command-line tools), **JDK 17**, **SDK 36**, **NDK 30.0.16248370**, **CMake 3.22.1**, Git, and vcpkg.

```sh
export VCPKG_ROOT=/path/to/vcpkg
cd buildsystems/android
./gradlew :app:assembleExampleDebug
./gradlew :app:assembleRealLiveDebug -Pabis=armeabi-v7a
```

On Windows, use `gradlew.bat` and set `VCPKG_ROOT` in the environment. Gradle reads the SDK location from Android Studio/`local.properties`. The default ABIs are `arm64-v8a,armeabi-v7a,x86_64`. Select ARMv7 NEON with `-Pabis=armeabi-v7a`, ARM64 with `-Pabis=arm64-v8a`, or both ARM ABIs with `-Pabis=arm64-v8a,armeabi-v7a`. The NDK uses `ANDROID_ARM_NEON=ON` and vcpkg uses `arm-neon-android` for ARMv7; the 32-bit device must support NEON.

### Windows host: vcpkg python3 overlay

On a Windows host the pinned vcpkg `python3` port cross-compiles CPython for
Android with two Windows-specific problems: it passes
`--with-build-python=.../python3.14` although the host tools directory only has
`python.exe`, and CPython's Windows `sysconfig` looks for `PC/pyconfig.h` while
POSIX `configure` writes `pyconfig.h` at the build root.

`CMakeLists.txt` automatically enables
`vcpkg-overlays/windows-host-python` for Android builds when
`CMAKE_HOST_WIN32` is true. That overlay fixes the interpreter name, the
`pyconfig.h` lookup and the POSIX sysconfig initialization, so no manual alias
or copied header is needed:

```sh
./gradlew.bat assembleDebug assembleRelease assembleDist -Pabis=arm64-v8a,armeabi-v7a,x86,x86_64
```

Other hosts keep the upstream port unchanged.

All 17 product flavors: `Launcher` (Unified Hub), `Example`, `Amagami`, `ZeroNoTsukaima`, `SnowRadish`, `SummerRadish`, `MEO`, `KatawaShoujo`, `DokiDoki`, `SchoolDays`, `RealLive`, `Kirikiri`, `LucaSystem`, `Pmail`, `Ponscripter`, `N2System`, and `Artemis`. Install a variant using `:app:install<Flavor>Debug`.

By default Gradle **does not** package the selected flavor's retail `game-assets` (the free Example remains bundled). For private testing with properly authorized data, explicitly pass `-PbundleGameAssets=true`; the `dist` build type always excludes retail assets. Never redistribute proprietary game files without permission or commit them. See [Android project details](../buildsystems/android/README.md).
