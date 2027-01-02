"""Transfer ParCool's inner equipment layer and its two dyable items."""
from hashlib import sha256

RP = "resource_packs/ParCool/"
GEAR = {
    "traceur_gloves": ("chest", "#ffdd93", "5fa237f0db8a72dc94d9952176c030a2306bc331fd091101235aaa8b27f402fe"),
    "traceur_boots": ("feet", "#e0bd70", "c359e54d49abcfcf6eaadf4d22c5cb5039af176f74223173f50fec9cc672d103"),
}
COMBAT = "controller.render.parcool.traceur_combat"
HAND = "controller.render.parcool.traceur_held"
CONTROLLERS = RP+"render_controllers/parcool.traceur.json"
MODEL = RP+"models/entity/parcool.traceur.geo.json"


def components(item):
    if item not in GEAR:
        return {}
    slot, tint, _ = GEAR[item]
    return {"minecraft:wearable": {"slot": "slot.armor."+slot},
            "minecraft:dyeable": {"default_color": tint}}


def names():
    yield CONTROLLERS
    yield MODEL
    for item in GEAR:
        yield RP+"textures/parcool/equipment/"+item+".png"
        yield RP+"attachables/parcool."+item+".json"


def shape(key, bones, width=64, height=32):
    return {"description": {"identifier": "geometry.parcool."+key, "texture_width": width,
                            "texture_height": height, "visible_bounds_width": 4,
                            "visible_bounds_height": 4, "visible_bounds_offset": [0, 1, 0]},
            "bones": bones}


def wearable(item):
    arms = item == "traceur_gloves"
    bones = []
    # Bound pivots are relative to the simulated parent limb. Do not add
    # the player's shoulder/hip offset a second time.
    for side, x in (("right", -3), ("left", -1)):
        limb = side + ("arm" if arms else "leg")
        cube = {"origin": [x, 14, -2] if arms else [-2, 12, -2], "size": [4, 12, 4],
                "uv": [40, 16] if arms else [0, 16], "inflate": 0.1, "mirror": side == "left"}
        bones.append({"name": "traceur_"+limb, "binding": "'"+limb+"'",
                      "pivot": [0, 24, 0], "cubes": [cube]})
    return shape(item, bones)


def combat_wearable(item, slim=False):
    """The jointed player has separate forearms and shins, centred at the hinge."""
    arms = item == "traceur_gloves"
    limb = "forearm" if arms else "shin"
    start = 40 if arms else 0
    # Lower six rows and sole of the Java inner layer. The top is transparent.
    length = 17.49683 - 12 if arms else 6.18274
    bones = []
    for side in ("right", "left"):
        left = side == "left"
        def face(offset, bottom=False):
            return {"uv": [start + offset + (4 if left else 0), 20 if bottom else 26],
                    "uv_size": [-4 if left else 4, -4 if bottom else 6]}
        uv = {"north": face(4), "south": face(12), "down": face(8, True),
              "west": face(0 if left else 8), "east": face(8 if left else 0)}
        joint = side + limb
        x = -1 if slim and not left else -2
        pad = 0.30 if arms else 0.34
        # Keep the inner faces distinct when the feet touch at rest.
        if left and not arms:
            pad += 0.018
        cube = {"origin": [x, 24-length, -2], "size": [3 if slim else 4, length, 4],
                "uv": uv, "inflate": pad}
        bones.append({"name": "traceur_"+joint, "binding": "'"+joint+"'",
                      "pivot": [0, 24, 0], "cubes": [cube]})
    return shape(item+("_combat_slim" if slim else "_combat"), bones)


def held():
    # Ordinary held boots or a spare pair of gloves, outside the worn layer.
    faces = {"north": {"uv": [0, 0], "uv_size": [16, 16]},
             "south": {"uv": [16, 0], "uv_size": [-16, 16]}}
    return shape("traceur_held", [{"name": "traceur_item", "pivot": [0, 24, 0],
        "binding": "q.item_slot_to_bone_name(c.item_slot)",
        "cubes": [{"origin": [-5, 19, 0], "size": [10, 10, 0], "uv": faces}]}], 16, 16)


def attachment(item):
    main = "(c.item_slot == 'main_hand')"
    off = "(c.item_slot == 'off_hand')"
    hand = f"({main} || {off})"
    layer = "!c.is_first_person"
    if item == "traceur_gloves":
        chest = "(c.owning_entity->q.is_item_name_any('slot.armor.chest',0,'parcool:traceur_gloves'))"
        main_pair = "(c.owning_entity->q.is_item_name_any('slot.weapon.mainhand',0,'parcool:traceur_gloves'))"
        # Chest takes priority. With both hands occupied, draw just one pair.
        layer += f" && (!{hand} || (!{chest} && !({off} && {main_pair})))"
        hand += f" && {chest}"
    else:
        layer += f" && !{hand}"
    base = "geometry.parcool."+item
    combat = "!q.is_in_ui && (c.owning_entity->v.ef_equipment)"
    ordinary = "(q.is_in_ui || !(c.owning_entity->v.ef_equipment))"
    return {"identifier": "parcool:"+item,
            "materials": {"default": "armor_leather", "enchanted": "armor_leather_enchanted",
                          "held": "entity_alphatest"},
            "textures": {"default": "textures/parcool/equipment/"+item,
                         "enchanted": "textures/misc/enchanted_actor_glint",
                         "held": "textures/items/parcool/"+item},
            "geometry": {"default": base, "held": "geometry.parcool.traceur_held",
                         "combat": base+"_combat",
                         "combat_slim": base+("_combat_slim" if item == "traceur_gloves" else "_combat")},
            "render_controllers": [{"controller.render.armor": layer+" && "+ordinary},
                                   {COMBAT: layer+" && "+combat}, {HAND: hand}]}


def generate(z, encode):
    models = [held()]
    result = {}
    for item, (_, _, expected) in GEAR.items():
        pixels = z.read("assets/parcool/textures/models/equipment/"+item+".png")
        if sha256(pixels).hexdigest() != expected:
            raise ValueError("Unexpected ParCool inner equipment layer")
        result[RP+"textures/parcool/equipment/"+item+".png"] = pixels
        models.extend((wearable(item), combat_wearable(item)))
        if item == "traceur_gloves":
            models.append(combat_wearable(item, slim=True))
        result[RP+"attachables/parcool."+item+".json"] = encode({
            "format_version": "1.10.0", "minecraft:attachable": {"description": attachment(item)}})
    result[MODEL] = encode({"format_version": "1.16.0", "minecraft:geometry": models})
    result[CONTROLLERS] = encode({"format_version": "1.8.0", "render_controllers": {
        COMBAT: {"geometry": "c.owning_entity->v.ef_narrow ? Geometry.combat_slim : Geometry.combat",
                 "materials": [{"*": "v.is_enchanted ? Material.enchanted : Material.default"}],
                 "textures": ["Texture.default", "Texture.enchanted"]},
        HAND: {"geometry": "Geometry.held", "materials": [{"*": "Material.held"}],
               "textures": ["Texture.held"]}}})
    return result
