"""Build or check a single fABsParcool client ZIP without loading the DLL. Python 3.11+."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import re
from string import Template
import struct
import tomllib
from zipfile import ZIP_DEFLATED, BadZipFile, ZipFile, ZipInfo

import equipment

ROOT = Path(__file__).resolve().parents[1]
NAME = "fABsParcool"
DLL = NAME + ".dll"
LOGO = NAME + ".jpg"
ART_SHA = "491e67f3e3dd44f4372436dc3893b253ef290f9aef96e0cc091e498107c3d2a6"
REPO = "github.com/fABsonSwitch/" + NAME
DEST = "mods/" + NAME + "/"
CONTENTS = ("manifest.json", DLL, LOGO, *equipment.names())


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def metadata(root=ROOT):
    spec = tomllib.loads((root / "lip.toml").read_text("utf-8-sig"))
    version = spec["version"]
    require(re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-(dev|beta)\.[0-9]+)?", version), "invalid version")
    build = (root / "xmake.lua").read_text("utf-8-sig")
    require(re.findall(r'(?m)^local version = "([^"]+)"', build) == [version], "xmake version mismatch")
    require('target("fABsParcool")' in build and 'set_values("client")' in build
            and 'add_requires("levilamina 26.60.14"' in build, "xmake client target")
    require(spec["format"] == 4 and spec["id"] == REPO, "lip identity")
    require(set(spec["variants"]) == {""}, "unexpected variants")
    variant, = spec["variants"][""]
    require((variant["side"], variant["platform"]) == ("client", "win-x64"), "client-only build")
    require(variant["deps"] == {"github.com/LiteLDev/LeviLamina": "26.60.14"}, "loader dependency")
    require(variant["preserve"] == [DEST+"config/parcool.json"], "settings preservation")
    asset, = variant["assets"]
    require(asset["type"] == "zip" and asset["place"] == [{"src":NAME+"/", "dest":DEST}], "lip placement")
    filename = f"{NAME}-{version}-client.zip"
    url, = asset["urls"]
    require(url.replace("{{id}}", REPO).replace("{{version}}", version) ==
            f"https://{REPO}/releases/download/v{version}/{filename}", "lip download URL")
    require(spec["info"]["logo"].replace("{{version}}", version) ==
            f"https://raw.githubusercontent.com/fABsonSwitch/{NAME}/v{version}/{LOGO}", "lip logo URL")
    icon = (root / LOGO).read_bytes()
    require(sha256(icon).hexdigest() == ART_SHA, "supplied JPEG changed")
    template = Template((root / "manifest.json").read_text("utf-8-sig"))
    manifest = json.loads(template.substitute(modName=NAME, modFile=DLL, modVersion=version, modPlatform="client"))
    identity = dict(name=NAME, entry=DLL, version=version, type="native", platform="client")
    require(identity.items() <= manifest.items() and not manifest.get("dependencies"), "manifest identity")
    require(manifest["modmenu"]["icon"] == LOGO and manifest["modmenu"]["name"] == spec["info"]["name"],
            "ModMenuBE name or icon")
    return version, filename, manifest, icon


def check_binary(data, version):
    """Inspect the PE export table directly. No execution or dynamic loading."""
    def number(pos, layout="<I"):
        return struct.unpack_from(layout, data, pos)[0]

    require(len(data) >= 256 and data[:2] == b"MZ", "missing native DLL")
    pe = number(60)
    require(pe >= 64 and data[pe:pe+6] == b"PE\0\0\x64\x86" and number(pe+22,"<H") & 0x2000
            and number(pe+24,"<H") == 0x20B, "expected an x64 DLL")
    sections = pe + 24 + number(pe+20,"<H")

    def offset(rva):
        for i in range(number(pe+6,"<H")):
            start, size, pos = struct.unpack_from("<III", data, sections+40*i+12)
            if start <= rva < start+size and pos+rva-start < len(data):
                return pos+rva-start
        raise ValueError("invalid PE section address")

    table = offset(number(pe+24+112))
    count = number(table+24)
    require(0 < count <= 65536, "missing DLL exports")
    names = offset(number(table+32))
    require(any(data.startswith(b"ll_mod_load\0", offset(number(names+4*i))) for i in range(count)),
            "missing LeviLamina ll_mod_load export")
    require(b"levilamina.dll\0" in data.lower(), "missing LeviLamina linkage")
    marker = re.escape((NAME+" "+version).encode()) + rb"(?![a-zA-Z0-9.+-])"
    require(re.search(marker, data), "missing or stale PARCOOL_BUILD version marker")
    text = data.replace(b"\0", b"").lower()
    require(not re.search(rb"[a-z]:[\\/]+users[\\/]|qa[0-9]{2,4}[-._ ]|parcool_trace",text),
            "private path or diagnostic marker in DLL")


def verify_bytes(raw, root=ROOT):
    version, _, manifest, icon = metadata(root)
    with ZipFile(BytesIO(raw)) as archive:
        entries = archive.infolist()
        expected = {NAME+"/"+name for name in CONTENTS}
        require(len(entries) == len(expected) and set(archive.namelist()) == expected, "unexpected ZIP layout")
        require(all(e.orig_filename == e.filename and 0 < e.file_size <= 64*1024*1024
                    and (e.external_attr >> 16) & 0o170000 in (0,0o100000)
                    and not e.external_attr & 0x410 and not e.flag_bits & 1 for e in entries), "invalid ZIP member")
        files = {name: archive.read(NAME+"/"+name) for name in CONTENTS}
    require(json.loads(files["manifest.json"]) == manifest, "built manifest differs from source")
    require(files[LOGO] == icon, "packaged JPEG differs from source")
    equipment.validate(files, version)
    check_binary(files[DLL], version)
    return sha256(raw).hexdigest()


def verify(path, root=ROOT):
    _, filename, _, _ = metadata(root)
    require(path.name == filename and path.stat().st_size < 80*1024*1024, "wrong client ZIP name or size")
    digest = verify_bytes(path.read_bytes(), root)
    receipt = path.with_suffix(".zip.sha256").read_text("ascii").rstrip("\r\n")
    require(receipt == digest+"  "+filename, "SHA256 sidecar mismatch")
    return digest


def package(root=ROOT, output=None):
    version, filename, _, _ = metadata(root)
    folder = root / "bin" / NAME
    require((folder / DLL).is_file(), "build the real client first")
    jar = os.environ.get("PARCOOL_JAR")
    require(jar, "Set PARCOOL_JAR to the local ParCool 4.0.2.0 JAR")
    assets = equipment.generate(jar, version)
    equipment.validate(assets, version)
    for name, data in assets.items():
        path = folder / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    stream = BytesIO()
    with ZipFile(stream, "w") as archive:
        for name in CONTENTS:
            path = folder / name
            require(path.is_file(), f"build the real client first, missing {path}")
            entry = ZipInfo(NAME+"/"+name, (2020,1,1,0,0,0))
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, path.read_bytes(), compress_type=ZIP_DEFLATED, compresslevel=9)
    raw = stream.getvalue()
    digest = verify_bytes(raw, root)
    path = (output or root / "build/dist") / filename
    path.parent.mkdir(parents=True, exist_ok=True)
    for dest, content in ((path, raw), (path.with_suffix(".zip.sha256"), (digest+"  "+filename+"\n").encode())):
        if dest.exists():
            require(dest.read_bytes() == content, f"{dest} differs, use a new --out-dir or bump the version")
        else:
            with dest.open("xb") as f:
                f.write(content)
    return path


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--metadata", action="store_true", help="check source files only, no compiled DLL needed")
    mode.add_argument("--verify", type=Path, help="verify an existing client ZIP and its adjacent .zip.sha256")
    mode.add_argument("--out-dir", type=Path, help="package to an alternate directory")
    args = parser.parse_args()
    try:
        if args.metadata:
            print("Source metadata checked only", metadata()[1], "->", DEST)
        else:
            path = args.verify or package(output=args.out_dir)
            print(verify(path), path)
    except (OSError, KeyError, ValueError, TypeError, BadZipFile, struct.error) as error:
        parser.error(str(error))
