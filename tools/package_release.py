"""Package PSPDEV binaries with local media and game data from release 1.7.16."""
import argparse
from pathlib import Path
import struct
from zipfile import ZipFile, ZIP_DEFLATED


def parts(data):
    if data[:4] != b"\0PBP" or len(data) < 40:
        raise ValueError("Invalid PBP header")
    offsets = (*struct.unpack_from("<8I", data, 8), len(data))
    if offsets[0] != 40 or list(offsets) != sorted(offsets):
        raise ValueError("Invalid PBP offsets")
    return [data[a:b] for a, b in zip(offsets, offsets[1:])]


def package(build, release, output):
    boot = (build / "EBOOT.PBP").read_bytes()
    led = (build / "naraku_led.prx").read_bytes()
    entries = parts(boot)
    if not led or not entries[6] or b"Purgatory -NARAKU-\0" not in entries[0]:
        raise ValueError("Expected a NARAKU build with the LED module")
    with ZipFile(release) as source:
        media = parts(source.read("NARAKU/EBOOT.PBP"))
        assets = source.read("NARAKU/assets/assets.pak")
    if not assets.startswith(b"NPK1") or not all(media[i] for i in (1, 4, 5)):
        raise ValueError("Missing 1.7.16 media or asset pack")

    # Preserve the new PARAM.SFO, executable and PSAR. Only reuse XMB media.
    entries[1:6] = media[1:6]
    offsets = [40 + sum(map(len, entries[:i])) for i in range(8)]
    result = boot[:8] + struct.pack("<8I", *offsets) + b"".join(entries)
    if parts(result) != entries:
        raise ValueError("PBP verification failed")
    with ZipFile(output, "x", compression=ZIP_DEFLATED, compresslevel=1) as archive:
        archive.writestr("NARAKU/EBOOT.PBP", result)
        archive.writestr("NARAKU/naraku_led.prx", led)
        archive.writestr("NARAKU/assets/assets.pak", assets)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="Directory with EBOOT.PBP and naraku_led.prx")
    parser.add_argument("release", type=Path, help="Original 1.7.16 game ZIP")
    parser.add_argument("output", type=Path, help="New ZIP path")
    args = parser.parse_args()
    package(args.build, args.release, args.output)
