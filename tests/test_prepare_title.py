"""Check the title override with both development and release asset layouts."""
import sys
import tempfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from prepare_title import LANGUAGES, install

with tempfile.TemporaryDirectory() as folder:
    assets = Path(folder)
    raw = bytes(range(256)) * 4096
    (assets / "title_ja.rgba8888.z").touch()
    (assets / "title_en.rgba8888").touch()
    (assets / "title_en.rgba8888.z").touch()
    for _ in range(2):
        install(assets, raw)
        for tag in LANGUAGES:
            plain = assets / f"title_{tag}.rgba8888"
            packed = assets / f"title_{tag}.rgba8888.z"
            assert plain.exists() == (tag != "ja")
            assert packed.exists() == (tag in ("ja", "en"))
            if plain.exists():
                assert plain.read_bytes() == raw
            if packed.exists():
                assert zlib.decompress(packed.read_bytes()) == raw
    try:
        install(assets, b"short")
    except ValueError:
        pass
    else:
        raise AssertionError("accepted an incomplete texture")
print("PASS: title texture sizes, compression and repeated updates")
