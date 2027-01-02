"""Check packaging rules without compiling, loading or fabricating a DLL."""
from io import BytesIO
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import json
import os
import shutil
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import package as client


class ClientPackage(unittest.TestCase):
    def setUp(self):
        work = ROOT / "build"
        work.mkdir(exist_ok=True)
        folder = TemporaryDirectory(dir=work)
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root/"server").mkdir()
        for name in ("xmake.lua", "manifest.json", "lip.toml", client.LOGO, "server/xmake.lua", "server/manifest.json"):
            shutil.copyfile(ROOT / name, self.root / name)

    def test_identity(self):
        version, filename, manifest, _ = client.metadata(self.root)
        self.assertEqual(filename, f"fABsParcool-{version}-client.zip")
        self.assertEqual(manifest["entry"], "fABsParcool.dll")
        self.assertEqual(manifest["platform"], "client")
        self.assertEqual(manifest["version"], version)
        self.assertEqual(manifest["modmenu"]["icon"], "fABsParcool.jpg")

    def test_server_identity(self):
        version, filename, manifest, _ = client.metadata(self.root, "server")
        self.assertEqual(filename, f"fABsParcool-{version}-server.zip")
        self.assertEqual((manifest["entry"], manifest["platform"], manifest["version"]),
                         ("fABsParcool.dll", "server", version))
        self.assertNotIn("modmenu", manifest)

    def test_reject_server_version_drift(self):
        path = self.root / "server/xmake.lua"
        version = client.metadata(self.root)[0]
        path.write_text(path.read_text("utf-8").replace(version,"0.0.0"),"utf-8")
        with self.assertRaisesRegex(ValueError,"xmake version"):
            client.metadata(self.root)

    @unittest.skipUnless(os.environ.get("PARCOOL_TEST_SERVER_ZIP"), "provide the compiled server ZIP for release checks")
    def test_staged_server(self):
        path = Path(os.environ["PARCOOL_TEST_SERVER_ZIP"])
        client.verify(path, self.root, "server")
        with self.assertRaises(ValueError):
            client.verify_bytes(path.read_bytes(), self.root)
        with ZipFile(path) as archive, ZipFile(os.environ["PARCOOL_TEST_ZIP"]) as other:
            for name in client.CONTENTS:
                data = archive.read(client.NAME+"/"+name)
                self.assertEqual(data, (ROOT / "server/bin" / client.NAME / name).read_bytes())
                if name not in ("manifest.json", client.DLL):
                    self.assertEqual(data, other.read(client.NAME+"/"+name))

    def test_reject_launcher_drift(self):
        path = self.root / "lip.toml"
        original = path.read_text("utf-8")
        for old,new in (('side = "client"', 'side = "server"'), ('win-x64', 'win-arm64'),
                        ('26.60.14', '26.60.13'), ('client.zip', 'server.zip'), ('server.zip', 'client.zip'), ('config/server.json', 'config/'),
                        ('dest = "mods/', 'dest = "mods/fABsParcool/'),
                        ('config/parcool.json', 'config/'), ('fABsParcool.jpg', 'icon.png')):
            with self.subTest(old=old):
                self.assertIn(old,original)
                path.write_text(original.replace(old,new),"utf-8")
                with self.assertRaises(ValueError):
                    client.metadata(self.root)

    def test_reject_modified_logo(self):
        path = self.root / client.LOGO
        path.write_bytes(path.read_bytes()[:-1])
        with self.assertRaisesRegex(ValueError,"JPEG"):
            client.metadata(self.root)

    def test_reject_version_drift(self):
        path = self.root / "xmake.lua"
        version = client.metadata(self.root)[0]
        path.write_text(path.read_text("utf-8").replace(version,"0.0.0"),"utf-8")
        with self.assertRaisesRegex(ValueError,"xmake version"):
            client.metadata(self.root)

    def test_missing_build_never_creates_zip(self):
        with self.assertRaisesRegex(ValueError,"build the real client"):
            client.package(self.root)
        self.assertFalse((self.root/"build/dist").exists())

    def test_reject_extra_or_loose_files(self):
        for path in ("manifest.json", "fABsParcool/fABsParcool/manifest.json",
                     "fABsParcool/config/parcool.json", "fABsParcool/../manifest.json"):
            raw = BytesIO()
            with ZipFile(raw,"w") as z:
                z.writestr(path, (self.root/"manifest.json").read_bytes())
            with self.assertRaisesRegex(ValueError,"ZIP layout"):
                client.verify_bytes(raw.getvalue(),self.root)

    @unittest.skipUnless(os.environ.get("PARCOOL_TEST_ZIP"), "provide the compiled client ZIP for release checks")
    def test_staged_archive(self):
        path = Path(os.environ["PARCOOL_TEST_ZIP"])
        client.verify(path, self.root)
        with ZipFile(path) as archive:
            for name in client.CONTENTS:
                self.assertEqual(archive.read(client.NAME+"/"+name),
                                 (ROOT / "bin" / client.NAME / name).read_bytes())

    def test_hooks_without_experiments(self):
        import zipline_assets
        for name in zipline_assets.HOOKS:
            hook = zipline_assets.block(name)
            self.assertGreaterEqual(tuple(map(int,hook["format_version"].split("."))), (1,21,100))
            components = hook["minecraft:block"]["components"]
            self.assertEqual(components["minecraft:movable"]["movement_type"], "immovable")

    def test_action_sounds(self):
        eq = client.equipment
        samples = {"breakfall": "breakfall", "charge_jump": "steps", "climb_up": "steps_double", "dodge": "steps",
                   "hang_down": "grabbing", "hang_on": "grabbing", "long_jump": "steps", "vault": "vault",
                   "wall_jump": "steps", "wall_run": "steps_double"}
        source = {"action."+key: {"sounds": ["parcool:action/"+value]} for key, value in samples.items()}
        source.update({"grapple."+key: {"sounds": []} for key in ("shot", "attach", "detach", "cancel")})
        anvil = {"name": "minecraft:random/anvil_land", "volume": .65, "pitch": 2}
        source["action.breakfall.perfect"] = {"sounds": [anvil]}
        def build():
            with TemporaryDirectory() as folder:
                path = Path(folder)/"sounds.zip"
                with ZipFile(path, "w") as z:
                    z.writestr("assets/parcool/sounds.json", json.dumps(source))
                with ZipFile(path) as z:
                    return json.loads(eq.hook_audio(z))["sound_definitions"]
        events = build()
        self.assertEqual(events["parcool.action.dive"]["sounds"], ["sounds/elytra/elytra_loop"])
        packed = set(eq.names())
        for key, value in samples.items():
            with self.subTest(action=key):
                event = events["parcool.action."+key]
                self.assertEqual(event, {"category": "player", "sounds": ["sounds/parcool/"+value]})
                self.assertIn(eq.RP+event["sounds"][0]+".ogg", packed)
        self.assertEqual(events["parcool.action.breakfall.perfect"], {"category": "player", "sounds": [
            {"name": "sounds/random/anvil_land", "volume": .65, "pitch": 2}]})
        source["action.breakfall.perfect"]["sounds"] = [dict(anvil, pitch=1)]
        with self.assertRaises(ValueError):
            build()
        source["action.breakfall.perfect"]["sounds"] = [anvil]
        source["action.dodge"]["sounds"] = ["parcool:action/unknown"]
        with self.assertRaises(ValueError):
            build()

    def test_equipment_visibility_fallback(self):
        import traceur
        for item in traceur.GEAR:
            controllers = traceur.attachment(item)["render_controllers"]
            # A pointer can read a public variable, but cannot contain or be
            # the left operand of a null-coalescing expression.
            condition = controllers[0]["controller.render.armor"]
            self.assertIn("!(c.owning_entity->v.ef_equipment)", condition)
            self.assertNotIn("??", condition)

    @unittest.skipUnless(os.environ.get("PARCOOL_TEST_ZIP"), "provide the compiled client ZIP for release checks")
    def test_traceur_equipment(self):
        eq = client.equipment
        with ZipFile(os.environ["PARCOOL_TEST_ZIP"]) as archive:
            def unpack(path):
                return json.loads(archive.read(client.NAME+"/"+path))
            models = unpack(eq.traceur.MODEL)["minecraft:geometry"]
            shapes = {model["description"]["identifier"]: model["bones"] for model in models}
            self.assertEqual(len(shapes), 6)
            self.assertEqual(shapes["geometry.parcool.traceur_held"][0]["binding"],
                             "q.item_slot_to_bone_name(c.item_slot)")
            atlas = unpack(eq.RP+"textures/item_texture.json")["texture_data"]
            for item in (*eq.traceur.GEAR, "zipline_rope"):
                components = unpack(eq.BP+"items/"+item+".json")["minecraft:item"]["components"]
                key = components["minecraft:icon"]["textures"]["dyed"]
                icon = archive.read(client.NAME+"/"+eq.RP+atlas[key]["textures"])
                self.assertEqual(icon[12:17], bytes((16, 0, 16, 0, 32)))
                self.assertEqual(len(icon), 18+16*16*4)
                self.assertEqual(set(icon[21::4]), {0, 255})
            rope = unpack(eq.BP+"items/zipline_rope.json")["minecraft:item"]["components"]
            self.assertEqual(rope["minecraft:dyeable"], {"default_color": "#4c7fe6"})
            for key, slot, tint, limb, uv, pattern in (
                ("traceur_boots", "feet", "#e0bd70", "leg", [0, 16], ["l l", "n n"]),
                ("traceur_gloves", "chest", "#ffdd93", "arm", [40, 16], [" n ", "nln", "nn "]),
            ):
                item = unpack(eq.BP+"items/"+key+".json")["minecraft:item"]["components"]
                self.assertEqual(item["minecraft:wearable"]["slot"], "slot.armor."+slot)
                self.assertEqual(item["minecraft:dyeable"]["default_color"], tint)
                recipe = unpack(eq.BP+"recipes/"+key+".json")["minecraft:recipe_shaped"]
                self.assertEqual(recipe["pattern"], pattern)
                self.assertEqual(recipe["result"], {"item": "parcool:"+key, "count": 1})
                self.assertEqual(recipe["key"], {"n": {"item": "minecraft:iron_nugget"},
                                                  "l": {"item": "minecraft:leather"}})
                desc = unpack(eq.RP+"attachables/parcool."+key+".json")["minecraft:attachable"]["description"]
                for field in ("held", "default"):
                    self.assertIn(client.NAME+"/"+eq.RP+desc["textures"][field]+".png", archive.namelist())
                layer, combat, sprite = desc["render_controllers"]
                active = combat[eq.traceur.COMBAT]
                self.assertIn("!c.is_first_person", active)
                self.assertIn("!q.is_in_ui && (c.owning_entity->v.ef_equipment)", active)
                self.assertIn("q.is_in_ui || !", layer["controller.render.armor"])
                for kind in ("combat", "combat_slim"):
                    gear = shapes[desc["geometry"][kind]]
                    self.assertEqual(len(gear), 2)
                    joint = "forearm" if limb == "arm" else "shin"
                    for side, part in zip(("right", "left"), gear):
                        self.assertEqual(part["binding"], "'"+side+joint+"'")
                        block, = part["cubes"]
                        self.assertEqual(block["size"][0], 3 if joint == "forearm" and kind == "combat_slim" else 4)
                        self.assertAlmostEqual(block["origin"][1]+block["size"][1], 24)
                        self.assertEqual(block["uv"]["north"]["uv"][1], 26)
                        self.assertEqual(block["uv"]["down"]["uv_size"][1], -4)
                visible = layer["controller.render.armor"]
                self.assertIn("!c.is_first_person", visible)
                self.assertIn("ef_equipment", visible)
                self.assertEqual("slot.armor.chest" in sprite[eq.traceur.HAND], limb == "arm")
                self.assertEqual("slot.weapon.mainhand" in visible, limb == "arm")
                bones = shapes[desc["geometry"]["default"]]
                self.assertEqual(len(bones), 2)
                for side, bone in zip(("right", "left"), bones):
                    self.assertEqual(bone["binding"], "'"+side+limb+"'")
                    cube, = bone["cubes"]
                    self.assertEqual(cube["uv"], uv)
                    self.assertEqual(cube["mirror"], side == "left")
                    self.assertEqual(cube["inflate"], 0.1)

    @unittest.skipUnless(os.environ.get("PARCOOL_TEST_ZIP"), "provide the compiled client ZIP for release checks")
    def test_reject_bad_equipment(self):
        eq = client.equipment
        with ZipFile(os.environ["PARCOOL_TEST_ZIP"]) as archive:
            staged = {name: archive.read(client.NAME+"/"+name) for name in client.CONTENTS}
        for target, replacement, problem in (
            (eq.BP+"items/hook.json", None, "ZIP layout"),
            (eq.BP+"manifest.json", eq.manifest(eq.BP, "0.0.0"), "pack identity"),
            (eq.RP+"manifest.json", eq.manifest(eq.RP, "0.0.0"), "pack identity"),
            (eq.RP+"textures/items/parcool/hook.png", b"bad", "equipment sprite"),
            (eq.SKILL_ICONS["vault"], b"bad", "skill icon"),
            (eq.SKILL_ICONS["wall_jump"], None, "ZIP layout"),
            (eq.BP+"recipes/grappling_hook.json", b"{}", "verified conversion"),
            (eq.GEOMETRY, b"{}", "verified conversion"),
            (eq.ATTACHMENT, None, "ZIP layout"),
            (eq.GRIP, b"{}", "verified conversion"),
            (eq.SOUNDS, b"{}", "verified conversion"),
            (eq.traceur.MODEL, b"{}", "verified conversion"),
            (eq.RP+"textures/parcool/equipment/traceur_gloves.png", b"bad", "verified conversion"),
            (eq.RP+"attachables/parcool.traceur_boots.json", None, "ZIP layout"),
            (eq.RP+"texts/en_US.lang", b"bad", "verified conversion"),
        ):
            with self.subTest(target=target):
                raw = BytesIO()
                with ZipFile(raw, "w") as z:
                    for name, data in staged.items():
                        if name == target:
                            if replacement is None:
                                continue
                            data = replacement
                        z.writestr(client.NAME+"/"+name, data)
                with self.assertRaisesRegex(ValueError, problem):
                    client.verify_bytes(raw.getvalue(), self.root)


if __name__ == "__main__":
    unittest.main()
