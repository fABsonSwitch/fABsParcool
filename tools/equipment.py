"""Generate linked Bedrock equipment packs from the local ParCool JAR."""
from hashlib import sha256
import json
from pathlib import Path
from zipfile import ZipFile
import zipline_assets
import traceur

SOURCE = "82363025dff28359d740c19457b37ce80fd142a1ebc75df96cd85e2dc12c05ef"
BP = "behavior_packs/ParCool/"
RP = "resource_packs/ParCool/"
PACK = {
    BP: ("data", "09cfd001-a45d-42c2-b33e-461eb7e93ea4", "758a4b74-7726-409a-ab07-7181641654cf"),
    RP: ("resources", "57463233-a265-48aa-9dfc-cd843634b335", "6943d229-544b-419b-b7b2-c5b43f0fc6b7"),
}
TEXTURES = {
    "traceur_boots": "468e8062a1cb233963f7717c47ceef4171118d8de5e6d32181dfcf8a3c9440c3",
    "traceur_gloves": "4ad7594f7dac3d309301d78293e1124798759a1b893f0a8709f947b48460d80b",
    "hook": "30f2c729421586c0f8131be8f3d69f7b8d5071e20a6d0757bfcd29edf1ac8d7a",
    "grappling_hook": "2cb2a7b4cfaf4336cc9a8eef6a8b0101e1e34f84e317f455471ff5a121369948",
}
FORMAT = "1.21.90"
ROPE_TEXTURES = ("misc/grapple_rope", "item/grappling_hook_model", "misc/grapple_target")
ATTACHMENT = RP+"attachables/parcool.grappling_hook.json"
GEOMETRY = RP+"models/entity/parcool.grappling_hook.geo.json"
GRIP = RP+"animations/parcool.grappling_hook.animation.json"
ROLLS = RP+"animations/parcool.epic.rolls.animation.json"
ROLL_DIGEST = "0c41db51881da7833072c6531793ab8149ab99ca54a0cc236990331199c2b66d"
SOUNDS = RP+"sounds/sound_definitions.json"
# One-shot start sounds whose samples are in the ParCool JAR.
ACTION_SOUNDS = ("breakfall", "charge_jump", "climb_up", "dodge", "hang_down", "hang_on", "long_jump", "vault",
                 "wall_jump", "wall_run")
SAMPLES = {k: RP+"sounds/parcool/"+k+".ogg" for k in ("breakfall", "grabbing", "steps", "steps_double", "vault")}
SKILL_KEYS = """breakfall castaway charge_jump climb_up crawl dive dodge fast_run fast_swim hang_down
hang_on hide_in_block horizontal_wall_run long_jump pole_climb skydive slide slide_down trick_jump
vault wall_jump wall_run""".split()
SKILL_ICONS = {k: RP+"textures/parcool/skills/"+k+".png" for k in SKILL_KEYS}
SKILL_DIGEST = "3a3fcad232e03f7f80e550a64c134bceaddb7f0af2d194438bd504bec7dda554"


def names():
    yield from SKILL_ICONS.values()
    yield from SAMPLES.values()
    yield from traceur.names()
    for item in traceur.GEAR:
        yield RP+f"textures/items/parcool/{item}_dyed.tga"
    yield from zipline_assets.names()
    yield from (ATTACHMENT, GEOMETRY, GRIP, SOUNDS, ROLLS)
    yield BP+"manifest.json"
    yield RP+"manifest.json"
    yield RP+"texts/languages.json"
    yield RP+"texts/en_US.lang"
    yield RP+"textures/item_texture.json"
    for texture in ROPE_TEXTURES:
        yield RP+"textures/parcool/"+texture+".png"
    for item in TEXTURES:
        yield BP+f"items/{item}.json"
        yield BP+f"recipes/{item}.json"
        yield RP+f"textures/items/parcool/{item}.png"


def encode(obj):
    return (json.dumps(obj, ensure_ascii=False, separators=(",", ":"))+"\n").encode()


def manifest(folder, version):
    kind, pack_id, module_id = PACK[folder]
    major, minor, patch = map(int, version.split("-")[0].split("."))
    build = int(version.split(".")[-1]) if "-" in version else 0
    stage = 0 if "-dev." in version else 1000 if "-beta." in version else 2000
    v = [major, minor, patch*3000+stage+build]
    if build >= 1000 or max(v)>65535:
        raise ValueError("Equipment pack version out of range")
    doc = {
        "format_version": 2,
        "header": {"name": "fABs’ ParCool", "description": "Parkour equipment and recipes",
                   "uuid": pack_id, "version": v, "min_engine_version": [1, 21, 90]},
        "modules": [{"type": kind, "uuid": module_id, "version": v}],
    }
    if folder == BP:
        doc["dependencies"] = [{"uuid": PACK[RP][1], "version": v}]
    return encode(doc)


def held_hook(z):
    name = "parcool:grappling_hook"
    shape = "geometry.parcool.grappling_hook"
    model = json.loads(z.read("assets/parcool/models/item/grappling_hook_in_hand.json"))
    cubes = []
    for part in model["elements"]:
        if part.get("rotation", {}).get("angle", 0):
            raise ValueError("Unexpected hook part rotation")
        start, end = part["from"], part["to"]
        size = [round(b-a, 4) for a, b in zip(start, end, strict=True)]
        origin = [round(8-end[0], 4), round(16+start[1], 4), round(start[2]-8, 4)]
        uv = {}
        for face, spec in part["faces"].items():
            if spec.get("rotation") or spec["texture"] != "#1":
                raise ValueError("Unsupported grappling hook UV")
            axis = {"east": 0, "west": 0, "up": 1, "down": 1, "north": 2, "south": 2}[face]
            if any(n == 0 for i, n in enumerate(size) if i != axis):
                continue
            u, v, x, y = [a*2 for a in spec["uv"]]
            if face in ("up", "down"):
                u, x, v, y = x, u, y, v
            target = {"east": "west", "west": "east"}.get(face, face)
            uv[target] = {"uv": [u, v], "uv_size": [x-u, y-v]}
        cubes.append({"origin": origin, "size": size, "uv": uv})
    if len(cubes) != 8 or model["texture_size"] != [32, 32]:
        raise ValueError("Unexpected grappling hook geometry")
    description = {"identifier": shape, "texture_width": 32, "texture_height": 32,
                   "visible_bounds_width": 4, "visible_bounds_height": 4, "visible_bounds_offset": [0, 1.5, 0]}
    grip = {"name": "grapple_grip", "pivot": [0, 24, 0],
            "binding": "q.item_slot_to_bone_name(c.item_slot)", "cubes": cubes}
    geometry = {"format_version": "1.16.0", "minecraft:geometry": [{"description": description, "bones": [grip]}]}
    # Transform the neutral Java camera pose into the Bedrock wrist basis.
    view = "animation.parcool.grappling_hook.view"
    pose = {"rotation": [82.34722, 61.29067, -52], "position": [-4.00907, .62590, -3.53266]}
    animation = {"format_version": "1.8.0", "animations": {
        view: {"loop": True, "bones": {"grapple_grip": pose}}}}
    desc = {"identifier": name, "materials": {"default": "entity_alphatest", "enchanted": "entity_alphatest_glint"},
            "textures": {"default": "textures/parcool/item/grappling_hook_model",
                         "enchanted": "textures/misc/enchanted_item_glint"},
            "geometry": {"default": shape}, "animations": {"view": view},
            "scripts": {"animate": [{"view": "c.is_first_person"}]},
            "render_controllers": ["controller.render.item_default"]}
    return {GEOMETRY: encode(geometry), GRIP: encode(animation),
            ATTACHMENT: encode({"format_version": "1.10.0", "minecraft:attachable": {"description": desc}})}


def hook_audio(z):
    source = json.loads(z.read("assets/parcool/sounds.json"))
    # Bedrock 26.60 has no fishing bobber retrieval samples. Map both
    # variants to the vanilla leash knot release and retain the JAR pitches.
    paths = {"item/crossbow/shoot": "crossbow/shoot", "block/chain/break": "dig/chain",
             "entity/bobber/retrieve": "leashknot/break",
             "entity/itemframe/rotate_item": "block/itemframe/rotate_item"}
    events = {}
    for event in ("grapple.shot", "grapple.attach", "grapple.detach", "grapple.cancel"):
        sounds = []
        for entry in source[event]["sounds"]:
            sound = {"name": entry} if isinstance(entry, str) else dict(entry)
            path = sound["name"]
            sound["name"] = "sounds/"+paths[path[:-1]]+path[-1]
            sounds.append(sound)
        events["parcool."+event] = {"category": "player", "sounds": sounds}
    events["parcool.grapple.swing"] = {"category": "player", "sounds": ["sounds/elytra/elytra_loop"]}
    events["parcool.action.dive"] = {"category":"player","sounds":["sounds/elytra/elytra_loop"]}
    events["parcool.action.ride_zipline"] = {"category":"player","sounds":["sounds/parcool/zipline.loop"]}
    events["parcool.zipline.set"] = {"category":"block","sounds":["sounds/leashknot/place"+str(i) for i in (1,2,3)]}
    events["parcool.zipline.remove"] = {"category":"block","sounds":["sounds/mob/sheep/shear"]}
    for action in ACTION_SOUNDS:
        entry, = source["action."+action]["sounds"]
        prefix, sample = entry.rsplit("/", 1)
        if prefix != "parcool:action" or sample not in SAMPLES:
            raise ValueError("Unexpected ParCool action sound")
        events["parcool.action."+action] = {"category": "player", "sounds": ["sounds/parcool/"+sample]}
    # The perfect landing reuses the vanilla anvil at the JAR's gain and pitch.
    entry, = source["action.breakfall.perfect"]["sounds"]
    if entry != {"name": "minecraft:random/anvil_land", "volume": .65, "pitch": 2}:
        raise ValueError("Unexpected ParCool perfect landing sound")
    events["parcool.action.breakfall.perfect"] = {"category": "player", "sounds": [
        {"name": "sounds/random/anvil_land", "volume": entry["volume"], "pitch": entry["pitch"]}]}
    return encode({"format_version": "1.14.0", "sound_definitions": events})


def generate(jar, version):
    if sha256(Path(jar).read_bytes()).hexdigest() != SOURCE:
        raise ValueError("Expected the ParCool 4.0.2.0 JAR for Minecraft 1.21.1")
    out = {folder+"manifest.json": manifest(folder, version) for folder in PACK}
    rolls = Path(__file__).resolve().parents[1]/"build/pose/rolls.animation.json"
    if not rolls.is_file():
        raise ValueError("Run tools/convert_epic_rolls.py to build/pose/rolls.animation.json first")
    out[ROLLS] = rolls.read_bytes()
    atlas, text = {}, []
    with ZipFile(jar) as z:
        for key, path in SKILL_ICONS.items():
            out[path] = z.read("assets/parcool/textures/parcool_actions/"+key+".png")
        out.update(traceur.generate(z, encode))
        out.update(held_hook(z))
        out[SOUNDS] = hook_audio(z)
        for sample, path in SAMPLES.items():
            out[path] = z.read("assets/parcool/sounds/action/"+sample+".ogg")
        for texture in ROPE_TEXTURES:
            out[RP+"textures/parcool/"+texture+".png"] = z.read("assets/parcool/textures/"+texture+".png")
        lang = json.loads(z.read("assets/parcool/lang/en_us.json"))
        out.update(zipline_assets.generate(z, encode, atlas, text, lang))
        for item in TEXTURES:
            key = f"parcool:{item}"
            token = f"item.{key}.name"
            texture = "parcool_"+item
            path = "textures/items/parcool/"+item
            atlas[texture] = {"textures": path}
            text.append(token+"="+lang["item.parcool."+item]+"\n")
            out[RP+path+".png"] = z.read("assets/parcool/textures/item/"+item+".png")
            textures = {"default": texture}
            if item in traceur.GEAR:
                textures["dyed"] = texture+"_dyed"
                atlas[texture+"_dyed"] = {"textures": path+"_dyed.tga"}
                out[RP+path+"_dyed.tga"] = zipline_assets.dye_icon(zipline_assets.sprite(out[RP+path+".png"]))
            recipe = json.loads(z.read("data/parcool/recipe/"+item+".json"))
            if recipe["type"] != "minecraft:crafting_shaped" or recipe["result"]["id"] != key:
                raise ValueError(f"Unexpected recipe for {key}")
            out[BP+f"recipes/{item}.json"] = encode({
                "format_version": FORMAT,
                "minecraft:recipe_shaped": {
                    "description": {"identifier": key}, "tags": ["crafting_table"],
                    "pattern": recipe["pattern"], "key": recipe["key"],
                    "unlock": {"context": "AlwaysUnlocked"},
                    "result": {"item": key, "count": recipe["result"]["count"]},
                },
            })
            out[BP+f"items/{item}.json"] = encode({
                "format_version": FORMAT,
                "minecraft:item": {
                    "description": {"identifier": key, "menu_category": {"category": "equipment"}},
                    "components": {
                        "minecraft:display_name": {"value": token},
                        "minecraft:icon": {"textures": textures},
                        "minecraft:max_stack_size": 64 if item == "hook" else 1,
                        "minecraft:allow_off_hand": True,
                        **traceur.components(item),
                    },
                },
            })
    out[RP+"textures/item_texture.json"] = encode({
        "resource_pack_name": "ParCool", "texture_name": "atlas.items", "texture_data": atlas,
    })
    out[RP+"texts/languages.json"] = encode(["en_US"])
    out[RP+"texts/en_US.lang"] = "".join(text).encode()
    return out


def validate(files, version):
    if sha256(b"".join(files[path] for path in SKILL_ICONS.values())).hexdigest() != SKILL_DIGEST:
        raise ValueError("Unexpected ParCool skill icon")
    for folder in PACK:
        if files[folder+"manifest.json"] != manifest(folder, version):
            raise ValueError("Incorrect ParCool pack identity or version")
    for item, expected in TEXTURES.items():
        if sha256(files[RP+f"textures/items/parcool/{item}.png"]).hexdigest() != expected:
            raise ValueError("Unexpected ParCool equipment sprite")
    # The four optional Epic Fight tracks have a separate source and fingerprint.
    if sha256(files[ROLLS]).hexdigest() != ROLL_DIGEST:
        raise ValueError("Unexpected Epic ParCool combat rolls")
    digest = sha256()
    for name in sorted(names()):
        if name != ROLLS and name not in SKILL_ICONS.values() and not name.endswith("/manifest.json"):
            digest.update(name.encode()+b"\0"+files[name]+b"\0")
    if digest.hexdigest() != EQUIPMENT_SHA:
        raise ValueError("Equipment files differ from the verified conversion")


EQUIPMENT_SHA = "3ece7de28cb9fa4e38d0d1425c3820fb0a12b80829ce39e56a35447b9d422e7e"
