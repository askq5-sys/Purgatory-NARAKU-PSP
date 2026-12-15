"""Check the title override with both development and release asset layouts."""
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from prepare_title import LANGUAGES, install
from PIL import Image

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

with tempfile.TemporaryDirectory() as folder:
    assets = Path(folder)
    image = assets / "TITLE.PNG"
    script = Path(__file__).resolve().parents[1] / "tools" / "prepare_title.py"
    command = [sys.executable, str(script), str(assets), str(image)]
    subprocess.run(command, check=True)
    assert not list(assets.iterdir())
    source = Image.new("RGB", (480, 272), (16, 32, 64))
    source.putpixel((479, 271), (255, 0, 1))
    source.save(image)
    subprocess.run(command, check=True)
    data = (assets / "title_en.rgba8888").read_bytes()
    result = Image.frombytes("RGBA", (512, 512), data)
    assert result.crop((0, 0, 480, 272)).tobytes() == source.convert("RGBA").tobytes()
    assert result.getpixel((480, 271)) == (0, 0, 0, 255)
    assert result.getpixel((0, 272)) == (0, 0, 0, 255)
    Image.new("RGB", (480, 270)).save(image)
    invalid = subprocess.run(command, capture_output=True)
    assert invalid.returncode == 2 and b"480x272" in invalid.stderr
    assert (assets / "title_en.rgba8888").read_bytes() == data
print("PASS: menu PNG dimensions, colour channels, padding and missing artwork")
