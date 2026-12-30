"""Generate linked Bedrock equipment packs from the local ParCool JAR."""
from hashlib import sha256
import json
from pathlib import Path
from zipfile import ZipFile

SOURCE = "82363025dff28359d740c19457b37ce80fd142a1ebc75df96cd85e2dc12c05ef"
BP = "behavior_packs/ParCool/"
RP = "resource_packs/ParCool/"
PACK = {
    BP: ("data", "09cfd001-a45d-42c2-b33e-461eb7e93ea4", "758a4b74-7726-409a-ab07-7181641654cf"),
    RP: ("resources", "57463233-a265-48aa-9dfc-cd843634b335", "6943d229-544b-419b-b7b2-c5b43f0fc6b7"),
}
TEXTURES = {
    "hook": "30f2c729421586c0f8131be8f3d69f7b8d5071e20a6d0757bfcd29edf1ac8d7a",
    "grappling_hook": "2cb2a7b4cfaf4336cc9a8eef6a8b0101e1e34f84e317f455471ff5a121369948",
}
FORMAT = "1.21.90"


def names():
    yield BP+"manifest.json"
    yield RP+"manifest.json"
    yield RP+"texts/languages.json"
    yield RP+"texts/en_US.lang"
    yield RP+"textures/item_texture.json"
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


def generate(jar, version):
    if sha256(Path(jar).read_bytes()).hexdigest() != SOURCE:
        raise ValueError("Expected the ParCool 4.0.2.0 JAR for Minecraft 1.21.1")
    out = {folder+"manifest.json": manifest(folder, version) for folder in PACK}
    atlas, text = {}, []
    with ZipFile(jar) as z:
        lang = json.loads(z.read("assets/parcool/lang/en_us.json"))
        for item in TEXTURES:
            key = f"parcool:{item}"
            token = f"item.{key}.name"
            texture = "parcool_"+item
            path = "textures/items/parcool/"+item
            atlas[texture] = {"textures": path}
            text.append(token+"="+lang["item.parcool."+item]+"\n")
            out[RP+path+".png"] = z.read("assets/parcool/textures/item/"+item+".png")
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
                        "minecraft:icon": {"textures": {"default": texture}},
                        "minecraft:max_stack_size": 64 if item == "hook" else 1,
                        "minecraft:allow_off_hand": True,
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
    for folder in PACK:
        if files[folder+"manifest.json"] != manifest(folder, version):
            raise ValueError("Incorrect ParCool pack identity or version")
    for item, expected in TEXTURES.items():
        if sha256(files[RP+f"textures/items/parcool/{item}.png"]).hexdigest() != expected:
            raise ValueError("Unexpected ParCool equipment sprite")
    # Pin every non-versioned file, including recipes and localisation.
    digest = sha256()
    for name in sorted(names()):
        if not name.endswith("/manifest.json"):
            digest.update(name.encode()+b"\0"+files[name]+b"\0")
    if digest.hexdigest() != EQUIPMENT_SHA:
        raise ValueError("Equipment files differ from the verified conversion")


EQUIPMENT_SHA = "4d46f902ecd447d075bde1393c5c2c13b64fbcf26805e043df61c1d60068f483"
