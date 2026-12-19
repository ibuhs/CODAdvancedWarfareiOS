#!/usr/bin/env python3
"""Copy Call of Duty: Advanced Warfare's two content packages out of the second disc's image.

The app installs each package on its next launch when the file is in its Documents folder under its
own name (4156091407406280 and 41560914051BF3C0).
"""

import argparse
import hashlib
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
from verify_disc import DiscImage

PACKAGES = {
    "4156091407406280": (1981456384, "ae16d83c26b701ba51bec80c759c813245147d9767e891a2d887dfbb32c64f70"),
    "41560914051BF3C0": (2133819392, "e14e191bd7a9d8218b03e9346ddc6e0bc175f22952ce904e0e6299e515896acd"),
}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install_disc", type=Path, help="the second disc's ISO")
    parser.add_argument("destination", type=Path, help="folder to write the packages into")
    args = parser.parse_args()
    try:
        with args.install_disc.open("rb") as stream:
            image = DiscImage(stream, args.install_disc.stat().st_size)
            args.destination.mkdir(parents=True, exist_ok=True)
            for name, (size, sha256) in PACKAGES.items():
                # find_file reports a missing file, as on the game disc, which has no packages.
                entry = image.find_file(f"content/0000000000000000/41560914/00000002/{name}")
                if entry.length != size:
                    raise ValueError(f"unexpected size {entry.length} for {name}")
                target = args.destination / name
                digest = hashlib.sha256()
                stream.seek(entry.offset)
                left = entry.length
                with target.open("wb") as out:
                    while left:
                        block = stream.read(min(left, 64 << 20))
                        if not block:
                            raise ValueError("the image ended inside a package")
                        digest.update(block)
                        out.write(block)
                        left -= len(block)
                if digest.hexdigest() != sha256:
                    target.unlink()
                    raise ValueError(f"{name} differs from the one this port was tested with")
                print(f"Wrote {target} ({size} bytes)")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
