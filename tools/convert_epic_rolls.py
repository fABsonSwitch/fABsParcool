"""Convert the optional Epic ParCool 21.1.0 rolls using the jointed Epic Fight exporter."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

BASE = "b6437157657c6f2b1152acd5ea002b2324960156f6e55e157ff6aa53fe2578dd"
ADDON = "9c568902094862d1f15c4c7f6271915876d6b1b4aa22816a08326c6edcf6a6f2"
# ParCoolAnimations uses the Epic Fight forward/backward resources at 1.5x.
CLIPS = {"biped/skill/roll_forward": (.6333, 1.5), "biped/skill/roll_backward": (.6333, 1.5),
         "biped/roll_left": (.4, 1.), "biped/roll_right": (.4, 1.)}
SIDES = ("left", "right")
BONES = {"waist", "body", "head"} | {s+b for s in SIDES for b in
                                     ("arm", "forearm", "elbow", "item", "leg", "shin", "knee")}
POSITIONS = BONES - {"head", "leftforearm", "rightforearm", "leftshin", "rightshin"}


def parse(rows):
    clips = {}
    path = None
    for row in rows.splitlines():
        tokens = row.split()
        if tokens[0] == "clip":
            _, path, duration, steps, loop, _, _ = tokens
            if path not in CLIPS or path in clips:
                raise ValueError("Unexpected clip " + path)
            seconds, speed = CLIPS[path]
            steps = int(steps)
            if float(duration) != seconds or steps != 4*round(seconds*60) or loop != "0":
                raise ValueError("Invalid roll timing")
            length = round(seconds / speed, 6)
            times = [str(round(i*length/steps, 6)) for i in range(steps+1)]
            bones = {}
            clips[path] = dict(animation_length=length, loop=False,
                               override_previous_animation=True, bones=bones)
            continue
        if path is None:
            raise ValueError("Missing clip header")
        offset = tokens[0] == "offset"
        frame, bone, x, y, z = tokens[int(offset):]
        if bone not in (POSITIONS if offset else BONES) or not 0 <= int(frame) <= steps:
            raise ValueError("Unexpected joint sample " + row)
        x, y, z = map(float, (x, y, z))
        vec = (x, y, z) if offset else (-x, y, -z)
        keys = bones.setdefault(bone, {}).setdefault("position" if offset else "rotation", {})
        t = times[int(frame)]
        if t in keys or not all(math.isfinite(v) for v in vec):
            raise ValueError("Invalid joint sample " + row)
        keys[t] = [round(v, 4) for v in vec]
    if clips.keys() != CLIPS.keys():
        raise ValueError("Missing combat rolls")
    result = {}
    for name, clip in clips.items():
        bones = clip["bones"]
        if bones.keys() != BONES:
            raise ValueError("Missing joints")
        count = 4*round(CLIPS[name][0]*60)+1
        for bone, channels in bones.items():
            required = {"rotation", "position"} if bone in POSITIONS else {"rotation"}
            if channels.keys() != required or any(len(k) != count for k in channels.values()):
                raise ValueError("Incomplete " + name + " " + bone)
        result["animation.parcool.epic."+name.split("/")[-1]] = clip
    return {"format_version": "1.8.0", "animations": result}


def check_tools(animations, player_rig):
    """Measure both back-mounted item pivots and three one-block axes relative to the chest."""
    from pose_math import apply, transform
    peak, samples = 0., 0
    for slim in (False, True):
        rig = {b["name"].lower(): b for b in player_rig.geometry(slim)["minecraft:geometry"][0]["bones"]}
        for name, clip in animations.items():
            tracks = clip["bones"]
            if not tracks.keys() <= rig.keys():
                raise ValueError(f"Unbound bones in {name}: {tracks.keys() - rig.keys()}")
            times = list(tracks["waist"]["position"])
            probes = times + [(a, b, i/8) for a, b in zip(times, times[1:]) for i in range(1, 8)]
            for side in ("leftitem", "rightitem"):
                x, y, z = rig[side]["pivot"]
                points = ((x,y,z), (x+16,y,z), (x,y+16,z), (x,y,z+16))
                rest = transform(rig, tracks, side, times[0], False, stop="body")
                target = [apply(p, rest) for p in points]
                for t in probes:
                    local = transform(rig, tracks, side, t, False, stop="body")
                    error = max(math.dist(a, apply(p, local)) for a,p in zip(target, points, strict=True))
                    if not math.isfinite(error) or error > .2:
                        raise ValueError(f"Tool drift {name} {side} at {t}: {error}")
                    samples += len(points)
                    peak = max(peak, error)
    print(f"Checked {samples} back-mounted tool points, maximum drift {peak:.4f} model pixels")


def main():
    cmd = argparse.ArgumentParser(description=__doc__)
    for arg in ("epic_tools", "exporter", "base_jar", "addon_jar", "output"):
        cmd.add_argument(arg, type=Path)
    args = cmd.parse_args()
    sys.path.insert(0, str(args.epic_tools))
    import convert
    import rig_cache
    import player_rig
    for jar, expected in [(args.base_jar, BASE), (args.addon_jar, ADDON)]:
        if hashlib.sha256(jar.read_bytes()).hexdigest() != expected:
            raise ValueError("Unexpected source version " + jar.name)
    with TemporaryDirectory() as folder, ZipFile(args.base_jar) as base, ZipFile(args.addon_jar) as addon:
        rig = Path(folder)/"player.efrg"
        library = Path(folder)/"rolls.efac"
        rig.write_bytes(rig_cache.encode({"entity/biped": json.loads(base.read(convert.PREFIX+"entity/biped.json"))}))
        clips = {}
        for path in CLIPS:
            source, domain = (base, "epicfight") if "/skill/" in path else (addon, "epicparcool")
            clips[path] = json.loads(source.read(f"assets/{domain}/animmodels/animations/{path}.json"))
        library.write_bytes(convert.encode(clips))
        rows = subprocess.check_output([args.exporter.resolve(), rig, library, "--parcool-rolls"], text=True)
        data = parse(rows)
    for clip in data["animations"].values():
        player_rig.ground_roll(clip["bones"], smooth=True)
        player_rig.bridge_knees(clip["bones"])
    check_tools(data["animations"], player_rig)
    args.output.write_text(json.dumps(data, allow_nan=False, separators=(",", ":")), encoding="utf8")


if __name__ == "__main__":
    main()
