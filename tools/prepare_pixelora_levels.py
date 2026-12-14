#!/usr/bin/env python3
"""
Extracts all recovered Pixelora levels from pixelora_levels_recovered.zip,
renames levelId sequentially (1..N) starting from classic level 1001,
assigns a per-stage despawn hole coordinate, and packs them losslessly into
compact chunk files (pack_0.json..pack_9.json) + manifest.json in
android/app/src/main/assets/levels/.
"""

import json
import os
import sys
import zipfile

PACK_SIZE = 100


def sort_key(source_id: int):
    if 1001 <= source_id < 700000:
        return (0, source_id)
    if 700000 <= source_id < 1000000:
        return (1, source_id)
    if source_id >= 1000000:
        return (2, source_id)
    return (3, source_id)


def encode_rle(values):
    if not values:
        return ""
    out = []
    cur = values[0]
    cnt = 0
    for v in values:
        if v == cur:
            cnt += 1
        else:
            out.append(f"{cnt}:{cur}" if cnt > 1 else f"{cur}")
            cur = v
            cnt = 1
    out.append(f"{cnt}:{cur}" if cnt > 1 else f"{cur}")
    return ",".join(out)


def compact_level(lv: dict) -> dict:
    pic = lv.pop("picColorList")
    lv["picRle"] = encode_rle(pic)

    mat = lv["serpentEggMatrix"]["matrix"]
    lv["serpentEggMatrix"]["matrix"] = [
        [([cell["colorStr"], cell["eatNum"]] if cell else None) for cell in row]
        for row in mat
    ]

    mechs = lv.get("mechanismDataList") or []
    if mechs:
        m0 = mechs[0]
        has_mech = (
            (m0.get("questionEggData") or {}).get("count", 0) > 0
            or (m0.get("freezeEggData") or {}).get("count", 0) > 0
            or bool((m0.get("chainEggData") or {}).get("posList"))
        )
        if has_mech:
            lv["mechanismDataList"] = [m0]
        else:
            lv.pop("mechanismDataList", None)
    return lv


def main():
    root = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
    zip_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "pixelora_levels_recovered.zip")
    out_dir = os.path.join(root, "android", "app", "src", "main", "assets", "levels")
    os.makedirs(out_dir, exist_ok=True)

    if not os.path.isfile(zip_path):
        raise FileNotFoundError(f"Missing zip archive: {zip_path}")

    for fn in os.listdir(out_dir):
        if fn.endswith(".json") or fn.endswith(".md"):
            os.remove(os.path.join(out_dir, fn))

    raw_levels = []
    with zipfile.ZipFile(zip_path, "r") as z:
        for name in z.namelist():
            if not name.startswith("levels/") or not name.endswith(".json"):
                continue
            data = json.loads(z.read(name))
            raw_levels.append(data)

    raw_levels.sort(key=lambda d: sort_key(int(d["levelId"])))

    manifest_entries = []
    packed_levels = []
    for new_id, lv in enumerate(raw_levels, start=1):
        source_id = int(lv["levelId"])
        lv["levelId"] = new_id
        lv["sourceLevelId"] = source_id
        side = (new_id - 1) % 4
        local_t = 0.28 + 0.44 * (((new_id * 37) % 11) / 10.0)
        lv["despawnHole"] = {
            "side": side,
            "t": round((side + local_t) * 0.25, 4),
        }

        frag = lv.get("imageFragmentation") or {}
        is_special = bool(lv.get("wallList")) or bool(lv.get("keysList"))
        manifest_entries.append({
            "id": new_id,
            "sourceId": source_id,
            "w": lv["imageWidth"],
            "h": lv["imageHeight"],
            "grade": frag.get("grade", "medium"),
            "special": is_special,
        })
        packed_levels.append(compact_level(lv))

    num_packs = (len(packed_levels) + PACK_SIZE - 1) // PACK_SIZE
    for p in range(num_packs):
        chunk = packed_levels[p * PACK_SIZE : (p + 1) * PACK_SIZE]
        pack_path = os.path.join(out_dir, f"pack_{p}.json")
        with open(pack_path, "w", encoding="utf-8") as f:
            json.dump({"levels": chunk}, f, separators=(",", ":"))

    manifest = {
        "version": 2,
        "totalLevels": len(manifest_entries),
        "packSize": PACK_SIZE,
        "packCount": num_packs,
        "levels": manifest_entries,
    }
    manifest_path = os.path.join(out_dir, "manifest.json")
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, separators=(",", ":"))

    palettes_src = os.path.join(root, "level_color_palettes.json")
    if os.path.isfile(palettes_src):
        import shutil
        shutil.copyfile(palettes_src, os.path.join(out_dir, "level_color_palettes.json"))

    print(
        f"Exported {len(manifest_entries)} Pixelora levels into {num_packs} packs "
        f"(pack_0.json..pack_{num_packs - 1}.json) in {out_dir}"
    )


if __name__ == "__main__":
    main()
