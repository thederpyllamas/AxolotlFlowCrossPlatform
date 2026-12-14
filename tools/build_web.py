#!/usr/bin/env python3
"""
Builds the WebAssembly + WebGL port of Axolotl Flow and packages either:
  1. public/axolotl-wasm.js + public/axolotl-assets.js (for Vite dev/build), and
  2. dist-singlefile/AxolotlFlow-web.html (a single self-contained HTML file
     designed to run offline via double-click / file:// with zero hosting).

Usage:
  python3 tools/build_web.py --assets-only          # Pack compressed assets only (no emcc needed)
  python3 tools/build_web.py --singlefile           # Compile Wasm via emcc + build AxolotlFlow-web.html
"""

import argparse
import base64
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ASSETS_DIR = ROOT / "android" / "app" / "src" / "main" / "assets"
PUBLIC_DIR = ROOT / "public"
SINGLEFILE_OUT = ROOT / "dist-singlefile" / "AxolotlFlow-web.html"

CPP_SOURCES = [
    ROOT / "shared" / "cpp" / "engine" / "LevelLoader.cpp",
    ROOT / "shared" / "cpp" / "engine" / "GameSimulation.cpp",
    ROOT / "shared" / "cpp" / "gfx" / "PngLoader.cpp",
    ROOT / "shared" / "cpp" / "gfx" / "AxolotlMeshBuilder.cpp",
    ROOT / "shared" / "cpp" / "gfx" / "Renderer3D.cpp",
    ROOT / "shared" / "cpp" / "gfx" / "SpriteBatch2D.cpp",
    ROOT / "shared" / "cpp" / "audio" / "PcmAudioMixer.cpp",
    ROOT / "shared" / "cpp" / "app" / "AxolotlApp.cpp",
    ROOT / "web" / "WebMain.cpp",
]

EXPORTED_FUNCTIONS = [
    "_axolotl_load_asset_pack",
    "_axolotl_init",
    "_axolotl_resize",
    "_axolotl_render_frame",
    "_axolotl_touch_down",
    "_axolotl_touch_dragged",
    "_axolotl_touch_up",
    "_axolotl_scroll",
    "_axolotl_render_audio",
    "_axolotl_export_save_json",
    "_axolotl_import_save_json",
    "_axolotl_on_save_export_done",
    "_axolotl_on_save_import_done",
    "_axolotl_open_save_modal",
    "_axolotl_get_progress_summary",
    "_axolotl_pause",
    "_axolotl_resume",
    "_malloc",
    "_free",
]


def collect_runtime_assets():
    entries = []
    for sub in ("levels", "ui"):
        base = ASSETS_DIR / sub
        if not base.is_dir():
            raise FileNotFoundError(f"Missing runtime asset folder: {base}")
        for path in sorted(base.rglob("*")):
            if path.is_file():
                rel = f"{sub}/{path.relative_to(base).as_posix()}"
                entries.append((rel, path.read_bytes()))
    return entries


def build_compressed_asset_pack():
    entries = collect_runtime_assets()
    buf = bytearray()
    buf.extend(struct.pack("<I", len(entries)))
    for rel, data in entries:
        rel_bytes = rel.encode("utf-8")
        buf.extend(struct.pack("<I", len(rel_bytes)))
        buf.extend(rel_bytes)
        buf.extend(struct.pack("<I", len(data)))
        buf.extend(data)
    raw = bytes(buf)
    compressed = zlib.compress(raw, level=9)
    b64 = base64.b64encode(compressed).decode("ascii")
    return b64, len(raw), len(compressed), len(entries)


def write_asset_js(out_path: Path, b64: str, raw_len: int, comp_len: int, count: int):
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(
        f"window.__AXOLOTL_ASSET_PACK = {{\n"
        f"  fileCount: {count},\n"
        f"  rawBytes: {raw_len},\n"
        f"  compressedBytes: {comp_len},\n"
        f"  base64: \"{b64}\"\n"
        f"}};\n",
        encoding="utf-8",
    )


def compile_emscripten_wasm(out_js: Path):
    emcc = shutil.which("em++") or shutil.which("emcc")
    if not emcc:
        raise RuntimeError(
            "Emscripten (em++) was not found in PATH. "
            "Install/activate emsdk or run this via GitHub Actions."
        )
    out_js.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        emcc,
        "-std=c++14",
        "-O3",
        "-Wall",
        "-Wextra",
        "-Werror",
        f"-I{ROOT / 'shared' / 'cpp'}",
        "-DAXOLOTL_WEB=1",
        *[str(p) for p in CPP_SOURCES],
        "-sUSE_ZLIB=1",
        "-sSINGLE_FILE=1",
        "-sFULL_ES2=1",
        "-sMAX_WEBGL_VERSION=1",
        "-sMIN_WEBGL_VERSION=1",
        "-sALLOW_MEMORY_GROWTH=1",
        "-sINITIAL_MEMORY=33554432",
        "-sFILESYSTEM=0",
        "-sMODULARIZE=1",
        "-sEXPORT_ES6=0",
        "-sEXPORT_NAME=createAxolotlModule",
        f"-sEXPORTED_FUNCTIONS={','.join(EXPORTED_FUNCTIONS)}",
        "-sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPU8,HEAP16",
        "-o",
        str(out_js),
    ]
    print("Running Emscripten:", " ".join(cmd[:10]), "...")
    subprocess.run(cmd, check=True)


def build_singlefile_html(asset_js_path: Path, wasm_js_path: Path, out_html: Path):
    template_path = ROOT / "web" / "singlefile_template.html"
    if not template_path.is_file():
        raise FileNotFoundError(f"Missing single-file HTML template: {template_path}")

    html = template_path.read_text(encoding="utf-8")
    asset_js = asset_js_path.read_text(encoding="utf-8")
    wasm_js = wasm_js_path.read_text(encoding="utf-8")

    # Escape </script> sequences safely inside inline JS payloads
    asset_js_safe = asset_js.replace("</script>", "<\\/script>")
    wasm_js_safe = wasm_js.replace("</script>", "<\\/script>")

    if "<!--AXOLOTL_ASSETS_SCRIPT-->" not in html or "<!--AXOLOTL_WASM_SCRIPT-->" not in html:
        raise ValueError("Template missing required script insertion markers")

    html = html.replace("<!--AXOLOTL_ASSETS_SCRIPT-->", f"<script>\n{asset_js_safe}\n</script>", 1)
    html = html.replace("<!--AXOLOTL_WASM_SCRIPT-->", f"<script>\n{wasm_js_safe}\n</script>", 1)

    out_html.parent.mkdir(parents=True, exist_ok=True)
    out_html.write_text(html, encoding="utf-8")
    size_mb = out_html.stat().st_size / (1024.0 * 1024.0)
    print(f"Created self-contained offline release: {out_html} ({size_mb:.2f} MB)")


def main():
    parser = argparse.ArgumentParser(description="Build Axolotl Flow WebAssembly + single-file HTML")
    parser.add_argument("--assets-only", action="store_true", help="Only build public/axolotl-assets.js")
    parser.add_argument("--singlefile", action="store_true", help="Compile Wasm + produce dist-singlefile/AxolotlFlow-web.html")
    args = parser.parse_args()

    b64, raw_len, comp_len, count = build_compressed_asset_pack()
    asset_js_path = PUBLIC_DIR / "axolotl-assets.js"
    write_asset_js(asset_js_path, b64, raw_len, comp_len, count)
    print(f"Packed {count} runtime assets: {raw_len / 1024:.1f} KB raw -> {comp_len / 1024:.1f} KB zlib ({asset_js_path})")

    if args.assets_only:
        return

    wasm_js_path = PUBLIC_DIR / "axolotl-wasm.js"
    compile_emscripten_wasm(wasm_js_path)
    print(f"Compiled WebAssembly module: {wasm_js_path} ({wasm_js_path.stat().st_size / 1024:.1f} KB)")

    if args.singlefile:
        build_singlefile_html(asset_js_path, wasm_js_path, SINGLEFILE_OUT)


if __name__ == "__main__":
    main()
