# Compilação Android

[English (US)](BUILD_ANDROID.md) | **Português (Brasil)**

Android usa `buildsystems/android/`, com uma variante Gradle por jogo. Requisitos: Android Studio (ou ferramentas SDK), **JDK 17**, **SDK 36**, **NDK 30.0.16248370**, **CMake 3.22.1**, Git e vcpkg.

```sh
export VCPKG_ROOT=/caminho/para/vcpkg
cd buildsystems/android
./gradlew :app:assembleExampleDebug
./gradlew :app:assembleRealLiveDebug -Pabis=armeabi-v7a
```

No Windows, use `gradlew.bat` e defina `VCPKG_ROOT` no ambiente. O Gradle obtém o SDK pelo Android Studio/`local.properties`. As ABIs padrão são `arm64-v8a,armeabi-v7a,x86_64`. Selecione ARMv7 com NEON usando `-Pabis=armeabi-v7a`, ARM64 com `-Pabis=arm64-v8a` ou ambas as ABIs ARM com `-Pabis=arm64-v8a,armeabi-v7a`. O NDK usa `ANDROID_ARM_NEON=ON`, e o vcpkg usa `arm-neon-android` para ARMv7; o dispositivo de 32 bits precisa suportar NEON.

### Host Windows: overlay do python3 do vcpkg

Em um host Windows, o port `python3` fixado pelo vcpkg compila CPython de forma
cruzada para Android com dois problemas específicos do Windows: ele passa
`--with-build-python=.../python3.14` embora o diretório de ferramentas do host
tenha apenas `python.exe`, e o `sysconfig` do CPython para Windows procura
`PC/pyconfig.h` enquanto o `configure` POSIX grava `pyconfig.h` na raiz do
diretório de build.

O `CMakeLists.txt` habilita automaticamente
`vcpkg-overlays/windows-host-python` para builds Android quando
`CMAKE_HOST_WIN32` é verdadeiro. Esse overlay corrige o nome do interpretador,
a busca por `pyconfig.h` e a inicialização POSIX do sysconfig, sem exigir alias
manual nem cópia de arquivo:

```sh
./gradlew.bat assembleDebug assembleRelease assembleDist -Pabis=arm64-v8a,armeabi-v7a,x86,x86_64
```

Outros hosts continuam usando o port upstream sem alteração.

Todos os 17 flavors: `Launcher` (Hub Unificado), `Example`, `Amagami`, `ZeroNoTsukaima`, `SnowRadish`, `SummerRadish`, `MEO`, `KatawaShoujo`, `DokiDoki`, `SchoolDays`, `RealLive`, `Kirikiri`, `LucaSystem`, `Pmail`, `Ponscripter`, `N2System` e `Artemis`. Instale com `:app:install<Flavor>Debug`.

Por padrão, o Gradle **não inclui** `game-assets` comerciais (o Example continua incluído). Para testes privados com arquivos cuja utilização seja autorizada, passe explicitamente `-PbundleGameAssets=true`; a variante `dist` sempre exclui dados comerciais. Não redistribua dados proprietários sem permissão nem os versione. Consulte os [detalhes do projeto Android](../buildsystems/android/README.pt-BR.md).
