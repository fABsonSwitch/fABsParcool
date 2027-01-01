"""Compare packaged ParCool icons, skill definitions and prices to the supplied Java archive."""
import argparse
import json
from pathlib import Path
import re
import subprocess
from zipfile import ZipFile


def verify(jar, client, javap):
    root = Path(__file__).resolve().parents[1]
    source = (root / "src/Learning.h").read_text("utf-8")
    nodes = re.findall(r'\{Skill::(\w+), "(\w+)", "[^"]+", (\d+), Skill::(\w+)\}', source)
    keys = {id_: key for id_, key, _, _ in nodes}
    prices = {key: int(cost) for _, key, cost, _ in nodes}
    parents = {key: None if parent == "None" else keys[parent] for _, key, _, parent in nodes}
    order = (root / "src/SkillTree.h").read_text("utf-8").split("array order{")[1].split("};")[0]
    sequence = [keys[id_] for id_ in re.findall(r"Skill::(\w+)", order)]
    expected = {}

    def walk(entry, parent=None):
        if isinstance(entry, str):
            entry = {"action": entry}
        key = entry["action"].removeprefix("parcool:")
        if key in expected:
            raise ValueError("Duplicate tree entry " + key)
        expected[key] = parent
        for child in entry.get("children", ()):
            walk(child, key)

    with ZipFile(jar) as java, ZipFile(client) as bedrock:
        for branch in ("runs", "crawl", "hang"):
            walk(json.loads(java.read(f"data/parcool/parcool/skilltree/{branch}.json")))
        if parents != expected or list(expected) != sequence or len(expected) != len(nodes):
            raise ValueError("Prerequisite, ordering or node count mismatch")
        for key in expected:
            original = java.read(f"assets/parcool/textures/parcool_actions/{key}.png")
            staged = bedrock.read(f"fABsParcool/resource_packs/ParCool/textures/parcool/skills/{key}.png")
            if original != staged:
                raise ValueError("Icon differs for " + key)
    bytecode = subprocess.check_output(
        [javap, "-classpath", str(jar), "-p", "-c", "com.alrex.parcool.common.action.ParCoolActions"],
        text=True, encoding="utf-8", errors="replace"
    )
    java_costs = {}
    for section in bytecode.split("// String ")[1:]:
        match = re.search(r"(?:iconst_(\d)|bipush\s+(\d+))\s+\d+: invokevirtual [^\n]+ActionOption.learningCost:", section)
        if match:
            java_costs[section.split()[0]] = int(match[1] or match[2])
    if prices != java_costs:
        raise ValueError(f"Skill price mismatch {prices.items() ^ java_costs.items()}")
    print(f"PASS {len(expected)} original icons, skill order, parent links and costs ({sum(prices.values())} levels)")
    defaults = (root / "src/ActionCosts.h").read_text("utf-8")
    costs = {key: (int(a), int(b), int(c)) for key, a, b, c in
             re.findall(r"Cost (\w+)\{(\d+),(\d+),(\d+)\}", defaults)}
    java_stamina = {}
    for section in bytecode.split("// String ")[1:]:
        if "ActionGroup$Builder.add:" not in section:
            continue
        key = section.split()[0]
        body = section.split("ActionGroup$Builder.add:")[0]
        before, prop, _ = body.partition("StaminaConsumption.get:(III)")
        if prop:
            values = re.findall(r"(?:iconst_|bipush\s+|sipush\s+)(\d+)", before)
            java_stamina[key] = tuple(map(int, values[-3:]))
        elif "ActionOption.cost:" in body:
            raise ValueError("Unknown cost for "+key)
        else:
            java_stamina[key] = (0, 0, 0)
    if costs != java_stamina or len(costs) != 25:
        raise ValueError(f"Stamina mismatch {costs.items() ^ java_stamina.items()}")
    print(f"PASS {len(costs)} stamina triples (start, working, finish)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("jar", type=Path)
    parser.add_argument("client", type=Path)
    parser.add_argument("--javap", default="javap")
    args = parser.parse_args()
    verify(args.jar, args.client, args.javap)
