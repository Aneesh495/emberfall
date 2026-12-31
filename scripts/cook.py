#!/usr/bin/env python3
"""Cook a bounded catalog and publish canonical scenes plus their source lineage."""
import sys
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

import gltf_import
import texture_cook


NAME = re.compile(r"[a-z0-9][a-z0-9._-]{0,79}")
GUID = re.compile(r"[0-9a-f]{32}")
LIMIT = 2_000_000
EXTENSIONS = {"scene": (".scene",), "prefab": (".prefab",), "mesh": (".gltf", ".glb"), "buffer": (".bin",), "image": (".png",)}
SOURCE_LIMITS = {"mesh": gltf_import.MAX_DOCUMENT + gltf_import.MAX_BINARY + 28, "buffer": gltf_import.MAX_BINARY,
                 "image": texture_cook.MAX_PNG}


def bounded(path, limit=LIMIT):
    with path.open("rb") as source:
        content = source.read(limit + 1)
    if len(content) > limit:
        raise ValueError(f"Input too large: {path}")
    return content


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encode(value):
    return (json.dumps(value, sort_keys=True, indent=2) + "\n").encode()


def atomic(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as out:
        temporary = Path(out.name)
        try:
            out.write(data)
            out.flush()
            os.fsync(out.fileno())
            os.replace(temporary, path)
        finally:
            temporary.unlink(missing_ok=True)


def load_catalog(source):
    rows = bounded(source / "ember.catalog", 32768).decode("ascii").splitlines()
    if not rows or rows[0] != "ember-content 1":
        raise ValueError("Unsupported catalog header")
    assets = {}
    placements = []
    mesh_inputs = {}
    for row in rows[1:]:
        if not row or row.startswith("#"):
            continue
        fields = row.split()
        if len(fields) == 3 and fields[0] in EXTENSIONS:
            kind, name, guid = fields
            if not NAME.fullmatch(name) or not name.endswith(EXTENSIONS[kind]) or not GUID.fullmatch(guid):
                raise ValueError(f"Invalid catalog asset: {row}")
            if name in assets or any(record["guid"] == guid for record in assets.values()):
                raise ValueError(f"Duplicate catalog asset: {row}")
            path = source / name
            if not path.is_file() or path.is_symlink():
                raise ValueError(f"Catalog input must be a regular file: {name}")
            data = bounded(path, SOURCE_LIMITS.get(kind, LIMIT))
            assets[name] = {"kind": kind, "guid": guid, "sha256": digest(data), "bytes": len(data)}
        elif len(fields) == 7 and fields[0] == "place":
            placements.append(fields[1:])
        elif len(fields) == 3 and fields[0] in ("mesh-buffer", "mesh-image"):
            mesh_inputs.setdefault(fields[1], []).append((fields[0][5:], fields[2]))
        else:
            raise ValueError(f"Invalid catalog record: {row}")
        if len(assets) > 128 or len(placements) > 256:
            raise ValueError("Catalog row limit")
    for level, prefab, *_ in placements:
        if assets.get(level, {}).get("kind") != "scene" or assets.get(prefab, {}).get("kind") != "prefab":
            raise ValueError("Invalid catalog placement dependency")
    for mesh, inputs in mesh_inputs.items():
        names = {name for _, name in inputs}
        if assets.get(mesh, {}).get("kind") != "mesh" or len(inputs) > 32 or len(inputs) != len(names):
            raise ValueError(f"Invalid mesh dependency list: {mesh}")
        if any(assets.get(name, {}).get("kind") != kind for kind, name in inputs):
            raise ValueError(f"Unknown mesh input dependency: {mesh}")
        if sum(assets[name]["bytes"] for kind, name in inputs if kind == "buffer") > gltf_import.MAX_BINARY:
            raise ValueError(f"Mesh buffers exceed total byte budget: {mesh}")
    return assets, placements, mesh_inputs


def campaign_index(source, assets):
    raw = bounded(source / "campaign.index", 32768)
    rows = raw.decode("ascii").splitlines()
    if not rows or rows[0] != "ember-campaign 1":
        raise ValueError("Unsupported campaign index")
    levels = {}
    district = 1
    for row in rows[1:]:
        if not row or row.startswith("#"):
            continue
        level, file, group, title, hint = shlex.split(row)
        if (len(row) > 512 or not re.fullmatch(r"[a-z0-9-]{1,64}", level)
                or level in levels or file in levels.values() or len(levels) >= 128
                or assets.get(file, {}).get("kind") != "scene" or not district <= int(group) <= min(6, district+1)
                or not 0 < len(title) <= 80 or not 0 < len(hint) <= 120):
            raise ValueError(f"Invalid campaign entry {row}")
        levels[level] = file
        district = int(group)
    if list(levels)[:3] != ["aperture", "prism-gallery", "meridian"]:
        raise ValueError("Campaign opening must preserve the three original stable IDs")
    return raw, levels


def cook(source, target, tool):
    target.mkdir(parents=True, exist_ok=True)
    assets, placements, mesh_inputs = load_catalog(source)
    index, levels = campaign_index(source, assets)
    prefab_sources = {}
    for name in sorted({row[1] for row in placements}):
        chain = subprocess.check_output([str(tool), "prefab-dependencies", source / name], text=True, timeout=15).splitlines()
        if not chain or len(chain) > 8 or chain[0] != name or len(set(chain)) != len(chain):
            raise ValueError(f"Invalid prefab lineage: {name}")
        if any(assets.get(dependency, {}).get("kind") != "prefab" for dependency in chain):
            raise ValueError(f"Uncataloged prefab base: {name}")
        prefab_sources[name] = chain
    tool_hash = digest(bounded(tool, 64_000_000))
    importer_hash = digest(Path(gltf_import.__file__).read_bytes() + Path(texture_cook.__file__).read_bytes())
    recipe_hash = digest(Path(__file__).read_bytes())
    cache_file = target / ".cook-cache.json"
    cache = {}
    if cache_file.is_file():
        try:
            cache = json.loads(bounded(cache_file))
            if not isinstance(cache, dict):
                cache = {}
        except (OSError, ValueError):
            pass

    rebuilt = []
    new_cache = {}
    manifest = {"version": 1, "sources": assets, "outputs": {},
                "campaign": {"index_sha256": digest(index), "levels": levels}}
    with tempfile.TemporaryDirectory(prefix=".cook-", dir=target) as staging:
        staged = Path(staging)
        for name, record in sorted(assets.items()):
            kind = record["kind"]
            if kind not in ("scene", "mesh"):
                continue
            uses = [row[1:] for row in placements if row[0] == name] if kind == "scene" else []
            dependencies = mesh_inputs.get(name, [])
            prefab_chain = {dependency for item in uses for dependency in prefab_sources[item[0]]}
            dep_names = sorted({name, *(item for _, item in dependencies), *prefab_chain})
            output = name if kind == "scene" else Path(name).stem + ".mesh"
            if output in new_cache:
                raise ValueError(f"Duplicate cooked output: {output}")
            lineage = {"kind": kind, "dependencies": dep_names, "placements": uses, "guid": record["guid"]}
            processor = tool_hash if kind == "scene" else importer_hash
            cache_key = digest(encode([recipe_hash, processor, lineage, [assets[item] for item in dep_names]]))
            path = target / output
            cached = cache.get(output, {})
            cache_hit = False
            if (isinstance(cached, dict) and cached.get("key") == cache_key
                    and path.is_file() and not path.is_symlink()):
                try:
                    cache_hit = cached.get("sha256") == digest(bounded(path))
                except ValueError:
                    # An oversized prior output is invalid cache, not an invalid source.
                    pass
            if cache_hit:
                output_hash = cached["sha256"]
            else:
                if kind == "scene":
                    command = [str(tool), "compose", str(source / name), str(staged / output)]
                    for prefab, *args in uses:
                        command.extend([str(source / prefab), *args])
                    subprocess.run(command, check=True, timeout=30)
                else:
                    inputs = {item: bounded(source / item, SOURCE_LIMITS[kind]) for kind, item in dependencies}
                    model = gltf_import.bake(bounded(source / name, SOURCE_LIMITS["mesh"]), inputs)
                    (staged / output).write_bytes(model)
                output_hash = digest(bounded(staged / output))
                rebuilt.append(output)
            lineage["sha256"] = output_hash
            manifest["outputs"][output] = lineage
            new_cache[output] = {"key": cache_key, "sha256": output_hash}
        for output, record in manifest["outputs"].items():
            if record["kind"] != "scene":
                continue
            path = staged / output if output in rebuilt else target / output
            refs = subprocess.check_output([str(tool), "mesh-references", path], text=True, timeout=15).splitlines()
            missing = [name for name in refs if manifest["outputs"].get(name, {}).get("kind") != "mesh"]
            if missing:
                raise ValueError(f"Scene {output} references uncataloged meshes: {', '.join(sorted(set(missing)))}")
            record["mesh_dependencies"] = sorted(set(refs))
        if (load_catalog(source) != (assets, placements, mesh_inputs)
                or bounded(source / "campaign.index", 32768) != index):
            raise RuntimeError("Catalog inputs changed during cooking")
        for name in rebuilt:
            os.replace(staged / name, target / name)
    for old in cache.keys() - new_cache.keys():
        if NAME.fullmatch(old) and old.endswith((".scene", ".mesh")):
            (target / old).unlink(missing_ok=True)
    atomic(target / "campaign.index", index)
    atomic(target / "manifest.json", encode(manifest))
    atomic(cache_file, encode(new_cache))
    print(json.dumps({"rebuilt": rebuilt, "total": len(new_cache)}))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("source", type=Path)
    parser.add_argument("target", type=Path)
    parser.add_argument("tool", type=Path)
    args = parser.parse_args()
    try:
        cook(args.source.resolve(), args.target.resolve(), args.tool.resolve())
    except subprocess.CalledProcessError as error:
        detail = (error.stderr or "").strip() or f"exit {error.returncode}"
        print(f"cook.py: {error.cmd[0]} failed: {detail}", file=sys.stderr)
        return 1
    except (OSError, ValueError, UnicodeError) as error:
        print(f"cook.py: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
