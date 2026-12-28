# Build Adult Enterprise 0.6.0 for Windows x64

[Player guide](README.md) · [Guia do jogador](LEIA-ME.md)

The source archive builds the native module, manifest, standalone Animation Manager, Setup with the same converter embedded, manual ZIP, source ZIP and SHA-256 index. The combined manual archive also requires the separately distributed Work Issues package. No runner or game is required to compile. The builder does not download or convert animations.

## Reference toolchain

- Visual Studio 2022, Desktop development with C++, MSVC v143 19.44.35228, Windows SDK 10.0.26100.0 and CMake 4.3.4.
- .NET SDK 10.0.302 for Roslyn and the 64-bit .NET Framework 4.8 assemblies.
- CPython 3.14.6 x64 with Tk on Windows and the exact packages in `requirements-build.txt`.

Extract into a short path. Keep file bytes and line endings intact. The CMake build creates its import library from the supplied interface definition. The VISE headers in `third_party/vise` are pinned to 1.1.0. Runtime DLLs are supplied separately with VISE.

## Build in PowerShell

```powershell
py -3.14 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements-build.txt
.\.venv\Scripts\python.exe -B -I build.py --work out\first
.\.venv\Scripts\python.exe -B -I tests\test_distribution.py
.\.venv\Scripts\python.exe -B -I tests\test_delivery.py out\first\release
```

Use a fresh work directory each time. `build.py` validates the native module, descriptor and headers before packaging. To use an existing verified build, add `--binaries` followed by the directory containing the matching ASI and manifest. `--part animations` builds only the Animation Manager. `--part setup` creates both Windows tools. A full run also packages the two archives and generates `SHA256SUMS.txt`.

For a native build alone, run the following commands from the extracted source folder.

```powershell
cmake -S . -B out\native -G "Visual Studio 17 2022" -A x64
cmake --build out\native --config Release --parallel 3
```

Use `out\native\Release` for the resulting module and manifest. The packaged installer checks the exact release pair. Modified source, toolchains and build environments can produce different bytes. If developing a fork, coordinate a new identity with all clients and the converter before distributing. Do not pass a modified module off as the official pair.

`source-list.txt` is the explicit source archive inventory and includes itself. `tests/test_distribution.py` checks the archive layout and metadata in memory. `tests/test_delivery.py` compares the contents and hashes of a finished build without running the applications.

See [NOTICE.md](NOTICE.md), [LICENSE](LICENSE), [VISE](third_party/vise/LICENSE) and the converter credits in `THIRD_PARTY.txt`.
