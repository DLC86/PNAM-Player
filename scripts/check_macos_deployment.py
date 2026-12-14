"""Reject macOS packages accidentally built for a newer OS."""
import plistlib
import re
import subprocess
import sys
from pathlib import Path


def version(text):
    parts = tuple(int(part) for part in text.split("."))
    return (parts + (0, 0))[:3]


def check(root):
    target = (12, 0, 0)
    for folder, suffix in (("Standalone", "app"), ("VST3", "vst3"), ("AU", "component")):
        bundle = root / folder / f"PNAM Player.{suffix}" / "Contents"
        with (bundle / "Info.plist").open("rb") as stream:
            info = plistlib.load(stream)
        binary = bundle / "MacOS" / info["CFBundleExecutable"]
        subprocess.run(["lipo", str(binary), "-verify_arch", "arm64", "x86_64"], check=True)
        for arch in ("arm64", "x86_64"):
            output = subprocess.check_output(["otool", "-arch", arch, "-l", str(binary)], text=True)
            match = re.search(r"cmd LC_BUILD_VERSION\s+cmdsize \d+\s+platform \S+\s+minos ([\d.]+)", output)
            if not match:
                match = re.search(r"cmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version ([\d.]+)", output)
            if not match or version(match.group(1)) != target:
                raise RuntimeError(f"{binary} {arch}: expected macOS 12.0, found {match.group(1) if match else 'unknown'}")
            declared = info.get("LSMinimumSystemVersionByArchitecture", {}).get(
                arch, info.get("LSMinimumSystemVersion", "12.0"))
            if version(declared) > target:
                raise RuntimeError(f"{binary} {arch}: Info.plist requires {declared}")
            print(f"{folder} {arch}: minimum macOS {match.group(1)}")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
