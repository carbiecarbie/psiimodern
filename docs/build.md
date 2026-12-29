# Build the Windows player

[Home](../README.md) · [How the checks work](development.md) · [Source and licences](credits.md)

If you just want to play, [download the Windows ZIP](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Windows-x64.zip). The instructions below produce the same kind of standalone player from source. You don't need a cartridge until you start the game.

## Tools

Use [MSYS2](https://www.msys2.org/) with the **UCRT64** toolchain. The Windows build uses GCC 16.2.0, CMake 4.4.2, Ninja 1.13.2 and SDL **2.32.10**. Use the SDL2 package even if you also have SDL3. GCC needs C++20 and support for `#embed`. The release used 64-bit Python 3.13.15 for the optional preparation and verification tools.

In an MSYS2 UCRT64 terminal, install the tools if needed.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,SDL2}
```

MSYS2 is a rolling distribution. If the current SDL2 package has changed, use the [UCRT64 package archive](https://repo.msys2.org/mingw/ucrt64/) to get the matching build. See the [exact runtime versions](credits.md#windows-libraries).

## Prepare the source

The [1.1.1 source bundle](https://github.com/carbiecarbie/psiimodern/releases/download/v1.1.1/PSIIModern-1.1.1-Source.zip) includes two folders, `PSIIModern` and `components`. Extract both together. Open **PowerShell** in the folder with `CMakeLists.txt`. Adjust the toolchain path if you installed MSYS2 elsewhere.

```powershell
$env:Path = "C:\msys64\ucrt64\bin;$env:Path"
$inputs = [IO.Path]::GetFullPath((Join-Path $PWD '..\components'))
```

If you cloned the repository or downloaded GitHub’s automatic source archive, use Python 3.11 or later to fetch the one missing component into a **new folder outside the repository**. Skip this command if you extracted the source bundle above.

```powershell
python -B tools/components.py "$inputs" --only Nuked-OPN2 --download
```

The CMake build verifies the library against its manifest. It never downloads dependencies.

## Compile and run

```powershell
cmake -S . -B build -G Ninja -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DPSII_INPUTS=$inputs" "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -g0" "-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -g0"
cmake --build build --target psiimodern --parallel 5
.\build\psiimodern.exe
```

Keep the four DLLs beside the executable. For Portuguese translated from Japanese, choose the [text pack](../translations/PSIIModern-pt-BR-2.psiitext) in the source folder when the app asks. A ROM path can also be passed as the only argument.

The [verification guide](development.md) covers the additional dependencies and tests for development. The player uses neither of the reference CPU cores.

## Link your own version of Nuked-OPN2

The normal build checks the original library files to keep the reference reproducible. To change the sound library, leave that copy intact and work in a separate directory. From the same PowerShell session, start with a fresh copy.

```powershell
$fm = [IO.Path]::GetFullPath((Join-Path $PWD '..\my-opn2'))
Copy-Item -LiteralPath "$inputs\Nuked-OPN2" -Destination $fm -Recurse
```

Edit `ym3438.c` and, if needed, `ym3438.h` there. Keep the interface compatible with [the sound board](../src/console/sound.h). Configure the [alternate build](../extras/relink/CMakeLists.txt) in a new folder. It compiles and links your modified library with the player. The normal player steps the chip with [a faster arrangement of the same library](../src/console/fm_fast.cpp). This build leaves it out, so your changes are heard, and runs slower.

```powershell
cmake -S extras/relink -B build-fm -G Ninja -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo "-DPSII_INPUTS=$inputs" "-DPSII_FM_SOURCE=$fm" "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -g0" "-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -g0"
cmake --build build-fm --target psiimodern --parallel 5
.\build-fm\player\psiimodern.exe
```

The second build prints the selected source path. Its executable and DLLs live under `build-fm\player`. Changes to the library may change the sound, timing or compatibility. The verification results for the distributed player apply to the original library.

## Build the Android package

The [package script](../tools/package_android.py) needs Python 3.11 or later, JDK 21, Git and the Android SDK with `platforms;android-36`, `build-tools;36.0.0`, `ndk;28.2.13676358` and `cmake;3.22.1`. Download [SDL2-2.32.10.tar.gz](https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz) and set `$inputs` as [above](#prepare-the-source). The script checks the SDL file, copies the committed source to a new folder outside the repository and builds there.

```powershell
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"
python -B tools/package_android.py build C:\psii-package --version 1.2.0-beta.2 --sdl C:\Downloads\SDL2-2.32.10.tar.gz --inputs "$inputs"
```

It then checks the package: the exact list of files, permissions, version, licences, 16 KiB pages and the absence of both reference processors, keys and folders of your computer. Add `--cartridge` with a ROM to prove that none of its data is inside. A phone only installs a signed package. Create a key once with `keytool`, which comes with the JDK, and keep it outside the repository. The script never sees its password. Android's own tool asks for it.

```powershell
python -B tools/package_android.py sign C:\psii-package --key C:\keys\my-key.p12
```

Android accepts an update only with the same key. Yours is not the project's, so uninstall the published app first. [That deletes its saves](android.md#saves).

### With your own Nuked-OPN2

Make the copy described in [the section above](#link-your-own-version-of-nuked-opn2), then run Gradle yourself. `PSII_SDL` is the folder extracted from the SDL archive. Sign the result with `apksigner` from the build tools.

```powershell
$env:PSII_SDL = 'C:\SDL2-2.32.10'
$env:PSII_INPUTS = $inputs
$env:PSII_FM_SOURCE = $fm
$env:PSII_ANDROID_BUILD = 'C:\psii-android'
cd android
.\gradlew assembleRelease
```

## Launcher artwork

Open [artwork/index.html](../artwork/index.html) locally in a Chromium-based browser. It draws the skyline, planets, logo, icons and text atlas from the included source and font files. Use **Save r4.bmp** to export the sheet. Text rasterization and color rounding can differ between browsers. Compare the output with the [shipped bitmap](../src/app/art/r4.bmp) before replacing it. If you change the glyphs, check the widths in [artwork.cpp](../src/app/artwork.cpp) and rebuild.

**Save Android icon** exports the icon of the Android player. Its three files belong in the `drawable-nodpi` and `mipmap-xxxhdpi` folders of [the Android resources](../android/src/main/res).
