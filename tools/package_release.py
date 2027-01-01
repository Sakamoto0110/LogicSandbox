"""Verify a Pixie shipping export and build the Windows release archive with its handbook."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
BOOK = Path("output/pdf/LogicSandbox-Handbook.pdf")
CPU8 = Path("starter/bundles/cpu8.json")


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def package(sdk, manifest_file, export, dist):
    manifest = json.loads(manifest_file.read_text(encoding="utf-8"))
    selection = json.loads((ROOT / ".pixie-code/sdk.json").read_text(encoding="utf-8"))
    if (manifest["development"] or manifest["dev_channel"] or manifest["sdkId"] != selection["sdkId"]
            or manifest["player"] != "LogicSandbox.exe" or manifest["project"] != "LogicSandbox.pixie"):
        raise ValueError("Expected this project's shipping manifest from the selected SDK.")
    subprocess.run([sdk / "tools/export/Release/pixie-export.exe", "--sdk", sdk, "--verify", manifest_file, export],
                   check=True)
    files = {}
    for item in manifest["files"]:
        name = item["destination"].replace("\\", "/")
        path = (export / name).resolve()
        if not path.is_relative_to(export) or path.is_symlink() or digest(path) != item["sha256"]:
            raise ValueError(f"Invalid export file {name}")
        if name in files:
            raise ValueError(f"Duplicate file {name}")
        files[name] = path

    # An export manifest names local source paths. Only its verified destinations go into the ZIP.
    for path in (ROOT / "starter").rglob("*.json"):
        name = path.relative_to(ROOT).as_posix()
        if name not in files or digest(path) != digest(files[name]):
            raise ValueError(f"Missing or stale catalog document {name}")
    for name in ("LogicSandbox.pixie", "scenes/start.scene", "assets/inter-regular.ttf", "assets/inter-license.txt"):
        if digest(ROOT / name) != digest(files[name]):
            raise ValueError(f"Stale project file {name}")
    for name in ("LICENSE", "GUIDE.md", "COMPONENTS.md", "PROCESSOR.md", "CPU8.md",
                 "docs/handbook/cpu-loop.png", "docs/handbook/stages.png", "docs/handbook/cpu8.png",
                 "docs/handbook/cpu8-irq.png", "docs/handbook/cpu8-editor.png", BOOK.as_posix(),
                 "programs/first-sum.asm", "programs/interrupts.asm", "programs/custom.asm", "programs/countdown.asm"):
        files[name] = ROOT / name
    for path in (sdk / "notices").rglob("*"):
        if path.is_file():
            files[path.relative_to(sdk).as_posix()] = path
    files["notices/LogicSandbox/nlohmann-LICENSE.MIT"] = ROOT / "third-party/nlohmann/LICENSE.MIT"

    dist.mkdir(parents=True, exist_ok=True)
    archive = dist / "LogicSandbox-Windows-x64.zip"
    cpu = dist / "LogicSandbox-CPU8.json"
    if any((dist / name).exists() for name in (archive.name, BOOK.name, cpu.name, "SHA256SUMS.txt")):
        raise FileExistsError("Choose a fresh distribution directory.")
    with ZipFile(archive, "x", ZIP_DEFLATED, compresslevel=9) as z:
        for name, path in sorted(files.items()):
            z.write(path, str(PurePosixPath("LogicSandbox") / name))
    shutil.copyfile(ROOT / BOOK, dist / BOOK.name)
    shutil.copyfile(ROOT / CPU8, cpu)
    with tempfile.TemporaryDirectory(prefix="logic-release-") as tmp:
        with ZipFile(archive) as z:
            if z.testzip() is not None or len(z.namelist()) != len(files):
                raise ValueError("Release archive validation failed.")
            z.extractall(tmp)
        for name, path in files.items():
            if digest(Path(tmp) / "LogicSandbox" / name) != digest(path):
                raise ValueError(f"Archive mismatch for {name}")
    (dist / "SHA256SUMS.txt").write_text(
        "".join(f"{digest(path)}  {path.name}\n" for path in (archive, dist / BOOK.name, cpu)),
        encoding="ascii", newline="\n")
    print(f"Verified {len(files)} files in {archive}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--export", type=Path, required=True)
    parser.add_argument("--dist", type=Path, default=ROOT / "dist")
    options = parser.parse_args()
    package(options.sdk.resolve(), options.manifest.resolve(), options.export.resolve(), options.dist.resolve())
