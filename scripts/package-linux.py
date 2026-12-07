#!/usr/bin/env python3
"""Package a Release Linux build, failing if a plug-in or notice is missing."""

import argparse
from pathlib import Path
import tarfile

from release_metadata import package_prefix, project_version

PROJECT_DIR = Path(__file__).resolve().parent.parent
FORMATS = ("VST3/Keyra.vst3", "CLAP/Keyra.clap", "Standalone/Keyra")


def notices() -> list[tuple[Path, str]]:
    return [
        (PROJECT_DIR / "LICENSE", "LICENSE"),
        (PROJECT_DIR / "THIRD_PARTY_NOTICES.md", "THIRD_PARTY_NOTICES.md"),
        (PROJECT_DIR / "External/ProtocodusDSP/LICENSE", "ProtocodusDSP-LICENSE.txt"),
        (PROJECT_DIR / "External/ProtocodusDSP/THIRD_PARTY_NOTICES.md", "ProtocodusDSP-THIRD_PARTY_NOTICES.md"),
        *((path, path.name) for path in sorted((PROJECT_DIR / "ThirdParty").iterdir())),
    ]


def package(build_dir: Path, config: str) -> Path:
    artefacts = build_dir / "Keyra_artefacts" / config
    notice_entries = notices()
    archive_notice_names = [archive_name for _, archive_name in notice_entries]
    if len(set(archive_notice_names)) != len(archive_notice_names):
        raise ValueError("Duplicate notice archive name")
    for required in (artefacts / "VST3/Keyra.vst3/Contents/x86_64-linux/Keyra.so",
                     artefacts / "CLAP/Keyra.clap", artefacts / "Standalone/Keyra",
                     *(source for source, _ in notice_entries)):
        if not required.is_file() or required.stat().st_size == 0:
            raise FileNotFoundError(f"Missing or empty distribution file: {required}")

    dist = build_dir / "dist"
    dist.mkdir(parents=True, exist_ok=True)
    # Wildcard-driven publication must not upload a previous build as well.
    for stale in dist.glob("Keyra-*-Linux-x64.tar.gz"):
        stale.unlink()
    archive_path = dist / f"{package_prefix(project_version(build_dir))}-Linux-x64.tar.gz"
    with tarfile.open(archive_path, "w:gz") as archive:
        for name in FORMATS:
            archive.add(artefacts / name, name)
        for source, archive_name in notice_entries:
            archive.add(source, archive_name)
    with tarfile.open(archive_path) as archive:
        names = archive.getnames()
    for name in (*FORMATS, *archive_notice_names):
        if name not in names:
            raise ValueError(f"{archive_path} is missing {name}")
    return archive_path


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=Path("build-plugin"))
    parser.add_argument("--config", default="Release")
    args = parser.parse_args()
    print(f"Packaged {package(args.build_dir, args.config)}")
