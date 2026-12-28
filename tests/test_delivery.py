# SPDX-License-Identifier: GPL-3.0-only
"""Check the standalone release folder. Does not start either executable."""
from pathlib import Path
import json
import sys
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build


def check(folder):
    files = {build.STEM + s for s in ("-Setup.exe", "-Manual.zip", "-source.zip")}
    files.add(build.APP + ".exe")
    build.require({p.name for p in folder.iterdir()} == files | {"SHA256SUMS.txt"}, "Unexpected files.")
    sums = (folder / "SHA256SUMS.txt").read_text(encoding="ascii").splitlines()
    build.require(sorted(sums) == sorted(build.sha((folder / k).read_bytes()) + "  " + k
                                         for k in files), "Checksum mismatch.")
    src = build.sources()
    with zipfile.ZipFile(folder / (build.STEM + "-source.zip")) as z:
        prefix = build.STEM + "-source/"
        build.require(sorted(z.namelist()) == sorted(prefix + k for k in src), "Wrong source inventory.")
        for k, raw in src.items():
            build.require(z.read(prefix + k) == raw, k)
    with zipfile.ZipFile(folder / (build.STEM + "-Manual.zip")) as z:
        expected = {"LICENSE", "NOTICE.md", "README.md", "LEIA-ME.md", "CONTROLS.md",
                    "ANIMATIONS.md", "third_party/vise/LICENSE"}
        build.require(sorted(z.namelist()) == sorted(expected | {"plugins/" + k for k in build.BASE_FILES}),
                      "Wrong manual inventory.")
        for k in expected:
            build.require(z.read(k) == src[k], k)
        module, manifest = (z.read("plugins/" + k) for k in build.BASE_FILES)
        build.require(build.sha(module) == build.MODULE and build.sha(manifest) == build.DESCRIPTOR,
                      "Wrong module pair.")
        desc = json.loads(manifest)
        build.require(desc["sha256"] == build.MODULE and desc["version"] == build.VERSION and
                      desc["sdkSha256"] == build.sha(src["include/ae/runtime.h"]) and
                      desc["onlygramSdkSha256"] == build.sha(src["include/ae/onlygram.h"]),
                      "Descriptor and interfaces differ.")
    setup = (folder / (build.STEM + "-Setup.exe")).read_bytes()
    for resource in (module, manifest, (folder / (build.APP + ".exe")).read_bytes()):
        build.require(resource in setup, "Setup does not embed the exact public resource.")
    print(f"Verified {len(files)} assets and {len(src)} source entries.")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve(strict=True))
