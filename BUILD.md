# Build 0.5.1 for LARP from source

This is a build guide for developers. For a normal install, start with [the player guide](README.md). Building or testing here doesn't install anything and requires no game files, runner, animation library or Skyrim installation.

## Toolchain

The Windows x64 release was built with the following tools.

- Visual Studio 2022, Desktop development with C++, MSVC v143 (19.44.35228), Windows SDK 10.0.26100.0 and CMake 4.3.4.
- .NET SDK 10.0.302 for Roslyn and the 64-bit .NET Framework 4.8 assemblies for the setup application.
- CPython 3.14.6 x64 with Tk and the versions in `requirements-build.txt` for the archive builder, conversion tools and PyInstaller.

Use a short empty working directory. Keep checkout bytes unchanged. The import library is generated locally from the included VISE interface files. Keep the license texts with the source.

## Build and test

Open PowerShell at the root of this source tree.

```powershell
py -3.14 -m venv .venv
$python = '.\.venv\Scripts\python.exe'
& $python -m pip install -r requirements-build.txt
& $python -I -B -X utf8 tests/test_library.py
& $python -I -B -X utf8 tests/test_distribution.py
& $python -B -X utf8 build.py
```

The tests use temporary fixtures, including interrupted library changes, invalid archives and modified files. The full build produces the native module, its manifest, the setup application, the standalone animation manager, a manual archive, a corresponding source archive and checksums. The player files are in `out/public/release`. Use a new work directory for another pass, for example `--work out/second`. The build refuses an existing work directory. `source-list.txt` is the complete list for this release.

Use `--part animations --work out/converter` to build just the animation manager. Use `--part setup --work out/installer` to build the native module and its installer. To build **only the native module**, use these commands.

```powershell
cmake -S . -B out/native -G "Visual Studio 17 2022" -A x64
cmake --build out/native --config Release --parallel 3
Get-FileHash out/native/Release/AdultEnterprise.asi -Algorithm SHA256
```

Package **0.5.1** ships the original **0.5.0** native module and descriptor. Release numbering for the tools and the plugin is intentionally separate. This preserves the scene and phone APIs. The default manual ZIP places the module and descriptor under `plugins/`. You can also pass `--binaries <folder>` containing that exact pair to `build.py` to package it without recompiling. The official build expects `46342cd93b0c6ae5d5d566314e64c3bd2bb0ef30604589b5f894a647245b4017` for the module. Builds with another compiler or SDK may differ. `build.py` checks the exact release module, manifest and public headers before packaging. If the package step stops, compare the toolchain and the file hashes. The native build can still be inspected independently.

## Working on a fork

Choose your own version and regenerate the metadata for your build. Include any new source files in `source-list.txt`. Update the checks in `build.py` and `tools/library/game.py` and review every consumer that checks the provider identity. A shared ABI number alone doesn't guarantee compatibility. Keep your own builds and libraries separate from an existing installation. Never ship the player's game data, converted assets or backups.

The optional two-mod archive on the release page combines the two manual distributions. [Work Issues has its own source and build guide](https://github.com/daredevbr/work-issues-release/blob/v0.5.1/BUILD.md). The code licenses, credits and third-party notices are in [NOTICE.md](NOTICE.md) and the files it references.
