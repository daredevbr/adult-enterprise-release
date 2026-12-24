# SPDX-License-Identifier: GPL-3.0-only
"""Windows distribution builder. Does not install, run the game or search for game data."""
from pathlib import Path
import argparse
import hashlib
from importlib.metadata import distribution
import json
import os
import re
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parent
VERSION = "0.5.1"
RUNTIME_VERSION = "0.5.0"  # This release updates the tools and file layout only.
STEM = "AdultEnterprise-" + VERSION
APP = "AE-Animation-Manager"
TOOLS = ROOT / "tools/manager"
BASE_FILES = ("AdultEnterprise.asi", "AdultEnterprise.manifest.json")
MODULE = "46342cd93b0c6ae5d5d566314e64c3bd2bb0ef30604589b5f894a647245b4017"
DESCRIPTOR = "dceeae5ac37cba520e627a09b532dbc4df7f5abb53489ac6dfc875fe6816b4b3"
REFERENCES = ("mscorlib", "System", "System.Core", "System.Drawing", "System.Windows.Forms",
              "System.Web.Extensions")


def require(value, msg):
    if not value:
        raise RuntimeError(msg)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def run(folder, *args):
    subprocess.run([str(x) for x in args], cwd=folder, check=True)


def compiler():
    sdks = {}
    for line in subprocess.check_output(["dotnet", "--list-sdks"], text=True).splitlines():
        m = re.fullmatch(r"(\d+\.\d+\.\d+) \[(.+)\]", line)
        if m:
            version, parent = m.groups()
            dll = Path(parent) / version / "Roslyn/bincore/csc.dll"
            if dll.is_file():
                sdks[tuple(int(n) for n in version.split("."))] = dll
    require(sdks, "Install a .NET SDK including Roslyn.")
    return sdks[max(sdks)]


def check_module(path):
    module, manifest = ((path / name).read_bytes() for name in BASE_FILES)
    require((sha(module), sha(manifest)) == (MODULE, DESCRIPTOR),
            "Different build. The official packages pin the tested module and manifest. See BUILD.md.")
    meta = json.loads(manifest)
    require(meta["version"] == RUNTIME_VERSION and meta["abi"] == 2 and meta["onlygramAbi"] == 1
            and meta["sha256"] == MODULE and not meta.get("laboratory") and
            meta["sdkSha256"] == sha((ROOT / "include/ae/runtime.h").read_bytes()) and
            meta["onlygramSdkSha256"] == sha((ROOT / "include/ae/onlygram.h").read_bytes()),
            "Provider or public headers do not match.")
    return meta


def setup(binaries, work, output):
    compile_dir = work / "setup"
    compile_dir.mkdir()
    values = check_module(binaries)
    fields = dict(Version=VERSION, Module=MODULE, Manifest=DESCRIPTOR,
                  Header=values["sdkSha256"], Phone=values["onlygramSdkSha256"])
    code = ("namespace AdultEnterprise.Setup { internal static class Build {\n" +
            "".join('internal const string ' + name + ' = "' + val + '";\n'
                    for name, val in fields.items()) + "} }\n")
    (compile_dir / "Build.cs").write_bytes(code.encode("ascii"))
    framework = Path(os.environ["SystemRoot"]) / "Microsoft.NET/Framework64/v4.0.30319"
    exe = output / (STEM + "-Setup.exe")
    args = ["/nologo", "/noconfig", "/nostdlib+", "/target:exe", "/platform:x64", "/langversion:7.3",
            "/utf8output", "/codepage:65001", "/optimize+", "/deterministic+", "/warn:4",
            "/warnaserror+", "/out:" + str(exe), "/win32manifest:" + str(TOOLS / "app.manifest"),
            f"/pathmap:{compile_dir}=/build,{ROOT}=/adult-enterprise-release"]
    args.extend("/reference:" + str(framework / (name + ".dll")) for name in REFERENCES)
    resources = {name: (binaries / name).read_bytes() for name in BASE_FILES}
    resources.update({k: (ROOT / k).read_bytes() for k in ("LICENSE", "NOTICE.md")})
    resources["THIRD_PARTY.txt"] = (ROOT / "third_party/vise/LICENSE").read_bytes()
    for name, data in resources.items():
        (compile_dir / name).write_bytes(data)
        args.append(f"/resource:{name},{name},private")
    run(compile_dir, "dotnet", compiler(), *args, "Build.cs", *sorted(TOOLS.glob("*.cs")))


def app_licenses():
    files = []
    for title, path in (
        ("Adult Enterprise", ROOT / "NOTICE.md"),
        ("GNU General Public License", ROOT / "LICENSE"),
        ("VISE", ROOT / "third_party/vise/LICENSE"),
        ("Python", Path(sys.base_prefix) / "LICENSE.txt"),
        ("Tk", Path(sys.base_prefix) / "tcl/tk8.6/license.terms"),
    ):
        files.append((title, path))
    for p in sorted((ROOT / "licenses").glob("*.txt")):
        files.append((p.name, p))
    for req in (ROOT / "requirements-build.txt").read_text().splitlines():
        name, version = req.split("==")
        pkg = distribution(name)
        require(pkg.version == version, "Run pip install -r requirements-build.txt before freezing.")
        for f in sorted(pkg.files or [], key=str):
            if ".dist-info/" in str(f) and re.search(r"licen[cs]e|copying|notice", f.name, re.I):
                files.append((f"{name} {version} / {f.name}", pkg.locate_file(f)))
    return "\n\n".join(title + "\n\n" + path.read_text(encoding="utf-8", errors="replace")
                       for title, path in files)


def freeze(work, output):
    require(sys.version_info[:2] == (3, 14), "Use CPython 3.14 x64 for the standalone converter.")
    tmp = work / "freezer"
    tmp.mkdir()
    notices = tmp / "THIRD_PARTY.txt"
    notices.write_text(app_licenses(), encoding="utf-8", newline="\n")
    os.environ["SOURCE_DATE_EPOCH"] = "1797984000"
    os.environ["PYTHONHASHSEED"] = "0"
    os.environ["PYTHONNOUSERSITE"] = "1"
    os.environ["PYTHONDONTWRITEBYTECODE"] = "1"
    os.environ["PYINSTALLER_CONFIG_DIR"] = str(tmp / "cache")
    run(tmp, sys.executable, "-B", "-m", "PyInstaller", "--onefile", "--name", APP,
        "--noupx", "--console", "--hide-console", "hide-early", "--log-level", "WARN",
        "--workpath", tmp / "work", "--specpath", tmp, "--distpath", output,
        "--add-data", f"{notices}{os.pathsep}.", "--exclude-module", "pytest",
        "--exclude-module", "matplotlib", "--exclude-module", "IPython",
        ROOT / "tools/library/main.py")


def zip_to(path, entries):
    with zipfile.ZipFile(path, "x") as archive:
        for name, content in sorted(entries.items()):
            info = zipfile.ZipInfo(name, (2026, 12, 24, 0, 0, 0))
            info.create_system, info.external_attr = 0, 0x20
            archive.writestr(info, content, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)


def sources():
    names = (ROOT / "source-list.txt").read_text(encoding="utf-8").splitlines()
    result = {}
    for name in names:
        f = ROOT / name
        require(f.resolve().is_relative_to(ROOT) and not f.is_symlink() and name not in result
                and f.is_file() and f.relative_to(ROOT).as_posix() == name, "Invalid source entry.")
        result[name] = f.read_bytes()
    return result


def package(binaries, src, output):
    check_module(binaries)
    manual = {"plugins/" + k: (binaries / k).read_bytes() for k in BASE_FILES}
    manual.update({k: src[k] for k in ("LICENSE", "NOTICE.md", "README.md", "ANIMATIONS.md",
                                       "CONTROLS.md", "third_party/vise/LICENSE")})
    zip_to(output / (STEM + "-Manual.zip"), manual)
    zip_to(output / (STEM + "-source.zip"), {STEM + "-source/" + k: v for k, v in src.items()})
    require(len(list(output.iterdir())) == 4, "Wrong number of assets.")
    sums = "".join(sha(p.read_bytes()) + "  " + p.name + "\n" for p in sorted(output.iterdir()))
    (output / "SHA256SUMS.txt").write_bytes(sums.encode("ascii"))
    print(sums, end="")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--work", type=Path, default=ROOT / "out/public")
    parser.add_argument("--part", choices=("all", "setup", "animations"), default="all")
    parser.add_argument("--binaries", type=Path, help="Directory with the exact compiled ASI and manifest")
    args = parser.parse_args()
    require(os.name == "nt" and sys.maxsize > 2**32, "Build on 64-bit Windows.")
    work = args.work.resolve()
    work.mkdir(parents=True)
    output = work / "release"
    output.mkdir()
    src = sources() if args.part == "all" else {}
    if args.part in ("all", "setup"):
        binaries = args.binaries
        if not binaries:
            run(ROOT, "cmake", "-S", ROOT, "-B", work / "native", "-G", "Visual Studio 17 2022", "-A", "x64")
            run(ROOT, "cmake", "--build", work / "native", "--config", "Release", "--parallel", "3")
            binaries = work / "native/Release"
        setup(binaries.resolve(), work, output)
    if args.part in ("all", "animations"):
        freeze(work, output)
    if args.part == "all":
        require(sources() == src, "Source changed during build.")
        package(binaries.resolve(), src, output)


if __name__ == "__main__":
    main()
