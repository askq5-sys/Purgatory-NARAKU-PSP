import os
import tempfile
import unittest
import zlib
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.pack_market_assets import pack_assets


class MarketAssetPackTests(unittest.TestCase):
    def test_compresses_supported_assets_losslessly_and_copies_others(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            source, dest = root / "source", root / "packed"
            source.mkdir()
            texture = bytes(range(256)) * 64
            audio = b"\0\0\x11\0" * 10000
            (source / "map001_atlas0.rgba8888").write_bytes(texture)
            (source / "bgm_low.pcm").write_bytes(audio)
            (source / "map001.bin").write_bytes(b"vm data")
            picture = b"NP50" + bytes(4 + 512 * 512 * 2)
            (source / "pic_001.p44").write_bytes(picture)

            count, _, _ = pack_assets(source, dest)
            self.assertEqual(count, 3)
            self.assertEqual(zlib.decompress((dest / "pic_001.p44.z").read_bytes()), picture)
            self.assertEqual(zlib.decompress((dest / "map001_atlas0.rgba8888.z").read_bytes()), texture)
            self.assertEqual(zlib.decompress((dest / "bgm_low.pcm.z").read_bytes()), audio)
            self.assertEqual((dest / "map001.bin").read_bytes(), b"vm data")
            self.assertFalse((dest / "map001_atlas0.rgba8888").exists())
            self.assertTrue((source / "map001_atlas0.rgba8888").is_file())

    def test_refuses_to_overwrite_existing_destination(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            source, dest = root / "source", root / "packed"
            source.mkdir()
            dest.mkdir()
            sentinel = dest / "keep.txt"
            sentinel.write_text("keep", encoding="utf-8")
            with self.assertRaises(FileExistsError):
                pack_assets(source, dest)
            self.assertEqual(sentinel.read_text(encoding="utf-8"), "keep")

    def test_keeps_incompressible_asset_raw(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            source, dest = root / "source", root / "packed"
            source.mkdir()
            raw = os.urandom(4096)
            (source / "se_exact_1000.pcm").write_bytes(raw)
            count, _, _ = pack_assets(source, dest)
            self.assertEqual(count, 0)
            self.assertEqual((dest / "se_exact_1000.pcm").read_bytes(), raw)

    def test_leaves_out_files_the_eboot_never_loads(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            source = root / "source"
            source.mkdir()
            for name in ("map001_vm.bin", "m001_e001_en.rgba8888", "opening1_en.rgba8888",
                         "audio_exact_v079.json"):
                (source / name).write_bytes(b"x")
            pack_assets(source, root / "release")
            self.assertEqual(sorted(p.name for p in (root / "release").iterdir()), ["map001_vm.bin"])
            pack_assets(source, root / "everything", keep_unused=True)
            self.assertEqual(len(list((root / "everything").iterdir())), 4)


if __name__ == "__main__":
    unittest.main()
