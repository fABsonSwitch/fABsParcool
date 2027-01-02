"""The hook model must stay readable for grappleModel in Punchy 0.2.0-beta.6."""
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile
import json
import os
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
import equipment as eq

MODEL = "assets/parcool/models/item/grappling_hook_in_hand.json"
AXES = {"north": 2, "south": 2, "east": 0, "west": 0, "up": 1, "down": 1}


def read(files):
    """Punchy's own checks. Returns the number of visible faces."""
    root = "resource_packs/ParCool/"
    entity = files[root+"attachables/parcool.grappling_hook.json"]
    geometry = files[root+"models/entity/parcool.grappling_hook.geo.json"]
    assert len(entity) <= 16384 and len(geometry) <= 32768, "file size"
    item = json.loads(entity)["minecraft:attachable"]["description"]
    assert item["identifier"] == "parcool:grappling_hook", "item id"
    assert item["textures"]["default"] == "textures/parcool/item/grappling_hook_model", "texture"
    assert item["geometry"]["default"] == "geometry.parcool.grappling_hook", "geometry id"
    shape, = json.loads(geometry)["minecraft:geometry"]
    desc = shape["description"]
    assert desc["identifier"] == "geometry.parcool.grappling_hook", "geometry id"
    assert (desc["texture_width"], desc["texture_height"]) == (32, 32), "texture size"
    bone, = shape["bones"]
    assert bone["name"] == "grapple_grip" and bone["pivot"] == [0, 24, 0] and "rotation" not in bone, "bone"
    assert len(bone["cubes"]) == 8, "parts"
    faces = 0
    for cube in bone["cubes"]:
        assert not {"rotation", "inflate", "mirror"} & cube.keys(), "part options"
        size = cube["size"]
        assert all(abs(n) <= 32 for n in cube["origin"]) and all(0 <= n <= 16 for n in size), "part size"
        for name, axis in AXES.items():
            if size[(axis+1) % 3] and size[(axis+2) % 3]:
                uv = cube["uv"][name]
                assert all(0 <= n <= 32 for a, d in zip(uv["uv"], uv["uv_size"]) for n in (a, a+d)), "UV"
                faces += 1
    return faces


class PunchyHook(unittest.TestCase):
    def sample(self):
        # Two solid parts and six flat ones, like the real hook.
        faces = {name: {"uv": [0, 0, 4, 4], "texture": "#1"} for name in AXES}
        sizes = [(2, 4, 2)]*2+[(0, 4, 2), (2, 4, 0), (2, 0, 2)]*2
        parts = [{"from": [8, 8, 8], "to": [8+n for n in size], "faces": faces} for size in sizes]
        data = BytesIO()
        with ZipFile(data, "w") as z:
            z.writestr(MODEL, json.dumps({"texture_size": [32, 32], "elements": parts}))
        with ZipFile(data) as z:
            return eq.held_hook(z)

    def test_contract(self):
        self.assertEqual(read(self.sample()), 24)
        self.assertIn("resource_packs/ParCool/textures/parcool/item/grappling_hook_model.png", set(eq.names()))

    def test_rename_is_caught(self):
        for old, new in ((b"parcool:grappling_hook", b"parcool:grapple"), (b"grappling_hook_model", b"hook_model"),
                         (b"geometry.parcool.grappling_hook", b"geometry.parcool.hook"), (b"grapple_grip", b"grip")):
            files = {path: data.replace(old, new) for path, data in self.sample().items()}
            with self.subTest(old=old), self.assertRaises(AssertionError):
                read(files)

    @unittest.skipUnless(os.environ.get("PARCOOL_TEST_JAR"), "provide the ParCool 4.0.2.0 JAR for the real model")
    def test_real_model(self):
        with ZipFile(os.environ["PARCOOL_TEST_JAR"]) as z:
            self.assertEqual(read(eq.held_hook(z)), 24)


if __name__ == "__main__":
    unittest.main()
