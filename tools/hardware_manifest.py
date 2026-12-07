"""Check the frozen MCU inputs and the Git distribution's delivery manifest."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path

HARDWARE = Path(__file__).resolve().parents[1] / "hardware"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def inventory(root):
    return {
        p.relative_to(root).as_posix(): digest(p)
        for p in sorted(root.rglob("*"))
        if p.is_file()
        and not p.is_symlink()
        and p.name != "delivery_manifest.json"
        and not any(part in {"reports", "__pycache__"} for part in p.relative_to(root).parts)
        and p.suffix not in {".pyc", ".pyo"}
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--revision", choices=("r2d141", "r2d142"), default="r2d142")
    parser.add_argument("--write", action="store_true", help="Refresh tool/doc hashes after reviewing changes; never change frozen MCU hashes")
    args = parser.parse_args()
    root = HARDWARE / args.revision

    spec = importlib.util.spec_from_file_location("r2_release_manifest", root / "tools" / "release.py")
    release = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(release)
    expected_source = json.loads((root / "source_manifest.json").read_text(encoding="utf-8"))
    if release.sources() != expected_source:
        raise SystemExit("MCU_SOURCE_CHANGED: review as a new firmware revision; MCU hashes were not refreshed")
    path = root / "delivery_manifest.json"
    actual = inventory(root)
    if args.write:
        path.write_text(json.dumps(actual, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    elif json.loads(path.read_text(encoding="utf-8")) != actual:
        raise SystemExit("GIT_DELIVERY_CHANGED: review changes before explicitly refreshing the delivery manifest")
    release.check()
    print(f"GIT_DISTRIBUTION_PASS; MCU_INPUTS={len(expected_source)}; DELIVERY_FILES={len(actual)}")


if __name__ == "__main__":
    main()
