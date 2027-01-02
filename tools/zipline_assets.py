"""Convert ParCool's two placeable hooks and zipline rope."""
import json
import struct
import zlib

BP = "behavior_packs/ParCool/"
RP = "resource_packs/ParCool/"
HOOKS = ("wooden_zipline_hook", "iron_zipline_hook")
ROPE = "zipline_rope"
ICON = RP+"textures/items/parcool/zipline_rope.png"
WOOD = RP+"textures/blocks/parcool/wooden_zipline_hook.png"
CABLE = RP+"textures/parcool/misc/zipline.png"
TERRAIN = RP+"textures/terrain_texture.json"
LOOP = RP+"sounds/parcool/zipline.loop.ogg"


def names():
    yield from (ICON, ICON[:-4]+"_dyed.tga", WOOD, CABLE, TERRAIN, LOOP, RP+"blocks.json", BP+"items/zipline_rope.json")
    for block in HOOKS:
        yield BP+"blocks/"+block+".json"
        yield BP+"loot_tables/blocks/"+block+".json"
        yield RP+"models/blocks/"+block+".geo.json"
    for recipe in (*HOOKS, ROPE, "reset_zipline_rope"):
        yield BP+"recipes/"+recipe+".json"


def sprite(image):
    """Read the pinned 16 by 16 indexed and grayscale-alpha item sprites."""
    pos, chunks = 8, {}
    while pos < len(image):
        size = int.from_bytes(image[pos:pos+4], "big")
        chunks[image[pos+4:pos+8]] = image[pos+8:pos+8+size]
        pos += size+12
    pixels = zlib.decompress(chunks[b"IDAT"])
    if len(pixels) == 272 and not any(pixels[::17]) and set(chunks[b"tRNS"]) == {0, 255}:
        palette = chunks[b"PLTE"]
        return [palette[i*3:i*3+3] if chunks[b"tRNS"][i] else b"" for j, i in enumerate(pixels) if j%17]
    if len(pixels) != 528 or chunks[b"IHDR"][9] != 4:
        raise ValueError("Unexpected item format")
    # The boots use two bytes per pixel with Sub, Up and Paeth row filters.
    result, prev = [], bytes(32)
    for offset in range(0, len(pixels), 33):
        row = bytearray(pixels[offset+1:offset+33])
        kind = pixels[offset]
        for x, value in enumerate(row):
            a, b, c = row[x-2] if x >= 2 else 0, prev[x], prev[x-2] if x >= 2 else 0
            if kind == 4:
                estimate = a+b-c
                delta = min((a, b, c), key=lambda v: abs(estimate-v))
            else:
                delta = (0, a, b, (a+b)//2)[kind]
            row[x] = (value+delta) & 255
        result.extend(bytes([row[x]])*3 if row[x+1] else b"" for x in range(0, 32, 2))
        prev = row
    return result


def dye_icon(base, overlay=None):
    """Uncompressed BGRA with the rope fittings kept separate from the dye mask."""
    data = bytearray(struct.pack("<BBB9xHHBB", 0, 0, 2, 16, 16, 32, 40))
    for color, fitting in zip(base, overlay or [b""]*256, strict=True):
        if fitting:
            data.extend(fitting[::-1]+b"\x00")
        elif color:
            data.extend(color[::-1]+b"\xff")
        else:
            data.extend(bytes(4))
    return bytes(data)


def icon(z):
    def layer(name):
        return sprite(z.read("assets/parcool/textures/item/zipline_rope_"+name+".png"))

    def chunk(kind, data):
        return struct.pack(">I", len(data))+kind+data+struct.pack(">I", zlib.crc32(kind+data))

    # ZiplineRopeItem.getDefaultColor() = 5013478. The overlay stays untinted.
    raw = bytearray()
    for i, (a, b) in enumerate(zip(layer("base"), layer("overlay"), strict=True)):
        if i%16 == 0:
            raw.append(0)
        rgb = b or bytes(v*c//255 for v,c in zip(a, (76,127,230)))
        raw.extend(rgb+b"\xff" if rgb else bytes(4))
    return (b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR", struct.pack(">IIBBBBB",16,16,8,6,0,0,0))
            +chunk(b"IDAT", zlib.compress(raw, 0))+chunk(b"IEND", b""))


def model(z, name):
    doc = json.loads(z.read("assets/parcool/models/block/"+name+".json"))
    cubes = []
    for part in doc["elements"]:
        if part.get("rotation", {}).get("angle", 0):
            raise ValueError("Rotated zipline component")
        a,b = part["from"],part["to"]
        uv = {}
        for face, spec in part["faces"].items():
            if spec.get("rotation"):
                raise ValueError("Rotated hook texture")
            u,v,x,y = spec["uv"]
            if face in ("up","down"):
                u,v,x,y = x,y,u,v
            uv[{"east":"west","west":"east"}.get(face, face)] = {"uv":[u,v],"uv_size":[x-u,y-v]}
        cubes.append({"origin":[8-b[0],a[1],a[2]-8],"size":[h-l for h,l in zip(b,a)],"uv":uv})
    return {"description":{"identifier":"geometry.parcool."+name,"texture_width":16,"texture_height":16},
            "bones":[{"name":"mount","pivot":[0,8,0],"cubes":cubes}]}


def block(name):
    wood = name == HOOKS[0]
    box = {"origin":[-3,8,-3],"size":[6,8,6]} if wood else {"origin":[-2,11,-2],"size":[4,5,4]}
    components = {"minecraft:geometry":"geometry.parcool."+name,
                  "minecraft:material_instances":{"*":{"texture":"parcool_"+name,"render_method":"opaque"}},
                  "minecraft:collision_box":box, "minecraft:selection_box":box,
                  "minecraft:light_dampening":0, "minecraft:destructible_by_mining":{"seconds_to_destroy":1},
                  "minecraft:movable":{"movement_type":"immovable"},
                  "minecraft:loot":"loot_tables/blocks/"+name+".json"}
    traits = {"minecraft:placement_position":{"enabled_states":["minecraft:block_face"]}}
    if not wood:
        traits["minecraft:placement_direction"] = {"enabled_states":["minecraft:cardinal_direction"]}
    desc = {"identifier":"parcool:"+name,"menu_category":{"category":"items"},"traits":traits}
    variants = []
    for face, rot in {"down":[0,0,0],"up":[180,0,0],"south":[90,0,0],"north":[-90,0,0],
                      "east":[0,0,-90],"west":[0,0,90]}.items():
        variants.append({"condition":"q.block_state('minecraft:block_face') == '"+face+"'",
                         "components":{"minecraft:transformation":{"rotation":rot},
                                       "minecraft:placement_filter":{"conditions":[{"allowed_faces":[face]}]}}})
    if not wood:
        variants.append({"condition":"q.block_state('minecraft:cardinal_direction') == 'east' || "
                                      "q.block_state('minecraft:cardinal_direction') == 'west'",
                         "components":{"minecraft:geometry":"geometry.parcool."+name+"_orthogonal"}})
    # movable requires experiments below 1.21.100, which rejects both hook blocks.
    return {"format_version":"1.21.100","minecraft:block":{"description":desc,"components":components,
                                                          "permutations":variants}}


def generate(z, encode, atlas, text, lang):
    out = {ICON:icon(z), WOOD:z.read("assets/parcool/textures/block/wooden_zipline_hook.png"),
           CABLE:z.read("assets/parcool/textures/misc/zipline.png"),
           LOOP:z.read("assets/parcool/sounds/action/zipline.loop.ogg")}
    out[TERRAIN] = encode({"resource_pack_name":"ParCool","texture_name":"atlas.terrain",
                           "padding":8,"num_mip_levels":4,
                           "texture_data":{"parcool_"+HOOKS[0]:{"textures":"textures/blocks/parcool/"+HOOKS[0]},
                                           "parcool_"+HOOKS[1]:{"textures":"textures/blocks/iron_block"}}})
    out[RP+"blocks.json"] = encode({"format_version":"1.1.0","parcool:"+HOOKS[0]:{"sound":"wood"},
                                    "parcool:"+HOOKS[1]:{"sound":"metal"}})
    for name in HOOKS:
        models = [model(z,name)]
        if name == HOOKS[1]:
            models.append(model(z,name+"_orthogonal"))
        out[RP+"models/blocks/"+name+".geo.json"] = encode({"format_version":"1.21.0","minecraft:geometry":models})
        out[BP+"blocks/"+name+".json"] = encode(block(name))
        out[BP+"loot_tables/blocks/"+name+".json"] = encode({"pools":[{"rolls":1,"entries":[
            {"type":"item","name":"parcool:"+name}]}]})
        text.append("tile.parcool:"+name+".name="+lang["block.parcool."+name]+"\n")
    out[ICON[:-4]+"_dyed.tga"] = dye_icon(
        sprite(z.read("assets/parcool/textures/item/zipline_rope_base.png")),
        sprite(z.read("assets/parcool/textures/item/zipline_rope_overlay.png")))
    atlas["parcool_zipline_rope_dyed"] = {"textures": "textures/items/parcool/zipline_rope_dyed.tga"}
    atlas["parcool_zipline_rope"] = {"textures":"textures/items/parcool/zipline_rope"}
    text.append("item.parcool:zipline_rope.name="+lang["item.parcool.zipline_rope"]+"\n")
    out[BP+"items/zipline_rope.json"] = encode({"format_version":"1.21.90","minecraft:item":{
        "description":{"identifier":"parcool:zipline_rope","menu_category":{"category":"equipment"}},
        "components":{"minecraft:display_name":{"value":"item.parcool:zipline_rope.name"},
                      "minecraft:icon":{"textures":{"default":"parcool_zipline_rope","dyed":"parcool_zipline_rope_dyed"}},
                      "minecraft:dyeable":{"default_color":"#4c7fe6"},
                      "minecraft:max_stack_size":64}}})
    for name in (*HOOKS, ROPE, "reset_zipline_rope"):
        doc = json.loads(z.read("data/parcool/recipe/"+name+".json"))
        result = doc["result"]
        recipe = {"description":{"identifier":"parcool:"+name},"tags":["crafting_table"],
                  "unlock":{"context":"AlwaysUnlocked"},"result":{"item":result["id"],"count":result.get("count",1)}}
        kind = "recipe_shaped" if "pattern" in doc else "recipe_shapeless"
        for k in ("pattern","key","ingredients"):
            if k in doc:
                recipe[k] = doc[k]
        out[BP+"recipes/"+name+".json"] = encode({"format_version":"1.21.90","minecraft:"+kind:recipe})
    return out
