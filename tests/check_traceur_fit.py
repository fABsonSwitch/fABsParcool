"""Check the equipped Traceur models against two unpacked client packages."""

import argparse
import json
from pathlib import Path


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def models(path):
    return {g["description"]["identifier"]: g["bones"] for g in read(path)["minecraft:geometry"]}


def check(parcool, epic):
    pc = parcool / "resource_packs/ParCool"
    ef = epic / "resource_packs/EpicFight"
    gear = models(pc / "models/entity/parcool.traceur.geo.json")
    rigs = models(ef / "models/entity/epicfight.player.geo.json")
    player = read(ef / "entity/player.entity.json")["minecraft:client_entity"]["description"]
    controllers = read(pc / "render_controllers/parcool.traceur.json")["render_controllers"]
    controller = "controller.render.parcool.traceur_combat"
    if controllers[controller]["geometry"] != "c.owning_entity->v.ef_narrow ? Geometry.combat_slim : Geometry.combat":
        raise ValueError("Check the combat model selector against the Epic Fight arm width")
    for variant in ("", "_slim"):
        rig = rigs[player["geometry"]["epicfight" + variant]]
        joints = {joint["name"].lower(): joint for joint in rig}
        for item, limb in (("gloves", "forearm"), ("boots", "shin")):
            attach = read(pc / f"attachables/parcool.traceur_{item}.json")["minecraft:attachable"]["description"]
            if not any(isinstance(entry, dict) and controller in entry for entry in attach["render_controllers"]):
                raise ValueError(f"Combat controller missing for {item}")
            bones = gear[attach["geometry"]["combat" + variant]]
            names = {f"'{side}{limb}'" for side in ("left", "right")}
            if len(bones) != 2 or {b["binding"] for b in bones} != names:
                raise ValueError(f"{item}{variant} must cover each {limb} exactly once")
            for bone in bones:
                joint = joints[bone["binding"].strip("'")]
                # Subtract each pivot to compare the cuboids in joint space.
                # Skin inflation and the small anti-flicker offsets are intentional.
                body, = joint["cubes"]
                layer, = bone["cubes"]
                for axis in range(3):
                    delta = (layer["origin"][axis] - bone["pivot"][axis]
                             - body["origin"][axis] + joint["pivot"][axis])
                    far = delta + layer["size"][axis] - body["size"][axis]
                    if max(abs(delta), abs(far)) > 0.05:
                        raise ValueError(f"{item}{variant} {joint['name']} axis {axis} edges {delta}, {far}")
                    pad = layer.get("inflate", 0) - body.get("inflate", 0)
                    if delta >= pad or far <= -pad:
                        raise ValueError(f"{item}{variant} intersects {joint['name']} on axis {axis}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("parcool", type=Path, help="Extracted fABsParcool folder")
    parser.add_argument("epic", type=Path, help="Extracted fABsEpicFight folder")
    args = parser.parse_args()
    check(args.parcool, args.epic)
    print("Glove and boot bindings and all eight joint envelopes passed on classic and slim rigs.")
