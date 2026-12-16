"""Reject removed macOS exports on the supported ABI 2 maintenance line."""
import argparse
from pathlib import Path
import subprocess


def exports(folder: Path, module: str) -> set[str]:
    library = folder / f"libaria_{module}.dylib"
    output = subprocess.check_output(["nm", "-gUj", library], text=True)
    names = set(output.splitlines())
    if not names:
        raise ValueError(f"No exports found in {library}")
    return names


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    failures = 0
    for module in ("abi", "runtime", "binding", "i18n", "qt6"):
        previous = exports(args.baseline, module)
        current = exports(args.candidate, module)
        missing = previous - current
        print(f"{module}: {len(previous)} baseline, {len(current)} current, {len(missing)} removed")
        for name in sorted(missing):
            print(f"  missing: {name}")
        failures += len(missing)
    return int(failures != 0)


if __name__ == "__main__":
    raise SystemExit(main())
