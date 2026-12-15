"""Install an optional 480x272 title card in each language texture."""
import argparse
import zlib
from pathlib import Path

LANGUAGES = ("en", "ja", "zhcn", "zhtw")
SCREEN = (480, 272)
TEXTURE = (512, 512)


def install(assets: Path, texture: bytes) -> None:
    if len(texture) != TEXTURE[0] * TEXTURE[1] * 4:
        raise ValueError("Expected a 512x512 RGBA texture")
    packed = zlib.compress(texture, 9)
    for language in LANGUAGES:
        path = assets / f"title_{language}.rgba8888"
        compressed = path.with_suffix(".rgba8888.z")
        if compressed.exists():
            compressed.write_bytes(packed)
        if path.exists() or not compressed.exists():
            path.write_bytes(texture)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    if not args.image.exists():
        return

    from PIL import Image

    with Image.open(args.image) as source:
        if source.size != SCREEN:
            parser.error("TITLE.PNG must be 480x272")
        texture = Image.new("RGBA", TEXTURE, (0, 0, 0, 255))
        texture.paste(source.convert("RGB"), (0, 0))
        install(args.assets, texture.tobytes())


if __name__ == "__main__":
    main()
