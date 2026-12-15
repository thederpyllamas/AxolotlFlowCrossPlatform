#!/usr/bin/env python3
"""
Packs Axolotl Flow UI sprites into a lean 1024x512 RGBA PNG atlas,
bakes an anti-aliased 512x256 DejaVuSans-Bold bitmap font atlas,
converts SFX MP3s to 22050 Hz mono 16-bit WAVs for the shared PCM mixer,
and prepares raw PNG app icons for the iOS Theos bundle.
"""

import ctypes
import glob
import os
import struct
import subprocess
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UI_SRC_DIR = os.path.join(ROOT, "android/app/src/main/assets/ui/basic_blue")
UI_OUT_DIR = os.path.join(ROOT, "android/app/src/main/assets/ui")
KENNEY_UI_SRC_DIR = os.path.join(ROOT, "tools/assets/kenney_ui_pack/PNG")
KENNEY_FISH_SRC_DIR = os.path.join(ROOT, "tools/assets/kenney_fish_pack/PNG/Default")
SFX_DIR = os.path.join(ROOT, "android/app/src/main/assets/sfx")
GFX_HDR_DIR = os.path.join(ROOT, "shared/cpp/gfx")
IOS_RES_DIR = os.path.join(ROOT, "ios/Resources")
ANDROID_ICON = os.path.join(ROOT, "android/app/src/main/res/mipmap-xxhdpi/ic_launcher.png")


def paeth(a, b, c):
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def decode_png_rgba(path):
    with open(path, "rb") as f:
        data = f.read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"Invalid PNG: {path}"
    pos = 8
    w = h = bit_depth = color_type = 0
    idat = bytearray()
    plte = None
    trns = None
    while pos < len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        ctype = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            w, h, bit_depth, color_type, comp, filt, interlace = struct.unpack(">IIBBBBB", chunk)
            supported_depth = bit_depth == 8 or (color_type == 3 and bit_depth in (1, 2, 4))
            assert supported_depth and interlace == 0, f"Unsupported PNG format in {path}"
        elif ctype == b"PLTE":
            plte = chunk
        elif ctype == b"tRNS":
            trns = chunk
        elif ctype == b"IDAT":
            idat.extend(chunk)
        elif ctype == b"IEND":
            break

    raw = zlib.decompress(bytes(idat))
    channel_count = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    bpp = max(1, (channel_count * bit_depth + 7) // 8)
    stride = (w * channel_count * bit_depth + 7) // 8
    recon = bytearray(h * stride)
    in_pos = 0
    for y in range(h):
        ftype = raw[in_pos]
        in_pos += 1
        row_start = y * stride
        prev_start = (y - 1) * stride
        for x in range(stride):
            val = raw[in_pos + x]
            a = recon[row_start + x - bpp] if x >= bpp else 0
            b = recon[prev_start + x] if y > 0 else 0
            c = recon[prev_start + x - bpp] if (y > 0 and x >= bpp) else 0
            if ftype == 0:
                r = val
            elif ftype == 1:
                r = (val + a) & 0xFF
            elif ftype == 2:
                r = (val + b) & 0xFF
            elif ftype == 3:
                r = (val + ((a + b) >> 1)) & 0xFF
            elif ftype == 4:
                r = (val + paeth(a, b, c)) & 0xFF
            else:
                raise ValueError(f"Unsupported PNG filter {ftype}")
            recon[row_start + x] = r
        in_pos += stride

    rgba = bytearray(w * h * 4)
    if color_type == 6:
        rgba[:] = recon
    elif color_type == 2:
        for i in range(w * h):
            rgba[i * 4:i * 4 + 3] = recon[i * 3:i * 3 + 3]
            rgba[i * 4 + 3] = 255
    elif color_type == 0:
        for i in range(w * h):
            g = recon[i]
            rgba[i * 4:i * 4 + 4] = bytes((g, g, g, 255))
    elif color_type == 4:
        for i in range(w * h):
            g = recon[i * 2]
            a = recon[i * 2 + 1]
            rgba[i * 4:i * 4 + 4] = bytes((g, g, g, a))
    elif color_type == 3:
        assert plte is not None
        for y in range(h):
            for x in range(w):
                if bit_depth == 8:
                    idx = recon[y * stride + x]
                else:
                    bit_offset = x * bit_depth
                    shift = 8 - bit_depth - (bit_offset % 8)
                    idx = (recon[y * stride + bit_offset // 8] >> shift) & ((1 << bit_depth) - 1)
                i = y * w + x
                r, g, b = plte[idx * 3:idx * 3 + 3]
                a = trns[idx] if (trns is not None and idx < len(trns)) else 255
                rgba[i * 4:i * 4 + 4] = bytes((r, g, b, a))
    return w, h, rgba


def encode_png_rgba(path, w, h, rgba):
    def chunk(ctype, payload):
        crc = zlib.crc32(ctype + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + ctype + payload + struct.pack(">I", crc)

    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)  # Filter None (sub-optimal but simple; zlib handles well)
        raw.extend(rgba[y * stride:(y + 1) * stride])
    comp = zlib.compress(bytes(raw), 9)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", comp))
        f.write(chunk(b"IEND", b""))


def trim_nine_patch(w, h, rgba, l, r, t, b, target_w, target_h):
    """Preserves exact outer 9-patch borders while trimming uniform interior spans."""
    if w <= target_w and h <= target_h:
        return w, h, rgba
    nw = min(w, target_w)
    nh = min(h, target_h)
    out = bytearray(nw * nh * 4)

    def map_x(nx):
        if nx < l:
            return nx
        if nx >= nw - r:
            return w - (nw - nx)
        mid_src = max(1, w - l - r)
        mid_dst = max(1, nw - l - r)
        return l + ((nx - l) * mid_src) // mid_dst

    def map_y(ny):
        if ny < t:
            return ny
        if ny >= nh - b:
            return h - (nh - ny)
        mid_src = max(1, h - t - b)
        mid_dst = max(1, nh - t - b)
        return t + ((ny - t) * mid_src) // mid_dst

    x_map = [map_x(nx) for nx in range(nw)]
    for ny in range(nh):
        sy = map_y(ny)
        dst_row = ny * nw * 4
        src_row = sy * w * 4
        for nx in range(nw):
            sx = x_map[nx]
            out[dst_row + nx * 4:dst_row + nx * 4 + 4] = rgba[src_row + sx * 4:src_row + sx * 4 + 4]
    return nw, nh, out


def pack_ui_atlas():
    patch_sources = {
        "square_blue": ("Blue/Default/button_square_depth_flat.png", 12, 12, 12, 12, 64, 64),
        "square_green": ("Green/Default/button_square_depth_flat.png", 12, 12, 12, 12, 64, 64),
        "square_yellow": ("Yellow/Default/button_square_depth_flat.png", 12, 12, 12, 12, 64, 64),
        "wide_blue": ("Blue/Default/button_rectangle_depth_flat.png", 16, 16, 12, 12, 192, 64),
        "wide_green": ("Green/Default/button_rectangle_depth_flat.png", 16, 16, 12, 12, 192, 64),
        "wide_yellow": ("Yellow/Default/button_rectangle_depth_flat.png", 16, 16, 12, 12, 192, 64),
        "panel_blue": ("Blue/Default/button_rectangle_depth_border.png", 16, 16, 12, 12, 192, 64),
        "scrollbar_horizontal": ("", 22, 22, 18, 18, 80, 60),
        "scrollbar_vertical": ("", 18, 18, 22, 22, 60, 80),
        "scrollbar_slider": ("", 18, 18, 22, 22, 60, 80),
        "toggle_box": ("", 22, 22, 20, 20, 88, 72),
    }
    patches = [
        ("button_square_idle", "square_blue"),
        ("button_square_hover", "square_green"),
        ("button_square_clicked", "square_yellow"),
        ("button_wide_idle", "wide_blue"),
        ("button_wide_hover", "wide_green"),
        ("button_wide_clicked", "wide_yellow"),
        ("button_wider_idle", "wide_green"),
        ("button_wider_hover", "wide_yellow"),
        ("button_wider_clicked", "wide_blue"),
        ("icon_panel_small", "square_blue"),
        ("icon_panel_big", "square_blue"),
        ("pop_up_window", "panel_blue"),
        ("ribbon", "wide_blue"),
        ("scrollbar_horizontal", "scrollbar_horizontal"),
        ("scrollbar_vertical", "scrollbar_vertical"),
        ("scrollbar_slider", "scrollbar_slider"),
        ("toggle_box", "toggle_box"),
    ]
    icon_sources = {
        "icons_home": (UI_SRC_DIR, "icons_home.png"),
        "icons_play": (UI_SRC_DIR, "icons_play.png"),
        "icons_restart": (UI_SRC_DIR, "icons_restart.png"),
        "icons_sound_on": (UI_SRC_DIR, "icons_sound_on.png"),
        "icons_sound_off": (UI_SRC_DIR, "icons_sound_off.png"),
        "icons_settings": (UI_SRC_DIR, "icons_settings.png"),
        "icons_tick": (KENNEY_UI_SRC_DIR, "Blue/Default/icon_checkmark.png"),
        "icons_cross": (KENNEY_UI_SRC_DIR, "Blue/Default/icon_cross.png"),
        "icons_question": (UI_SRC_DIR, "icons_question.png"),
        "star_filled": (KENNEY_UI_SRC_DIR, "Blue/Default/star.png"),
        "star_empty": (KENNEY_UI_SRC_DIR, "Blue/Default/star_outline.png"),
        "fish_blue": (KENNEY_FISH_SRC_DIR, "fish_blue.png"),
        "fish_orange": (KENNEY_FISH_SRC_DIR, "fish_orange.png"),
        "seaweed_green": (KENNEY_FISH_SRC_DIR, "seaweed_green_a.png"),
        "bubble": (KENNEY_FISH_SRC_DIR, "bubble_a.png"),
    }

    items = []
    for name, (relative_path, l, r, t, b, tw, th) in patch_sources.items():
        base_dir = UI_SRC_DIR if not relative_path else KENNEY_UI_SRC_DIR
        path = os.path.join(base_dir, relative_path or f"{name}.png")
        w, h, rgba = decode_png_rgba(path)
        nw, nh, nrgba = trim_nine_patch(w, h, rgba, l, r, t, b, tw, th)
        items.append((name, nw, nh, nrgba, l, r, t, b))
    for name, (base_dir, filename) in icon_sources.items():
        w, h, rgba = decode_png_rgba(os.path.join(base_dir, filename))
        items.append((name, w, h, rgba, 0, 0, 0, 0))

    white_rgba = bytearray([255, 255, 255, 255] * 16)
    items.append(("white_pixel", 4, 4, white_rgba, 0, 0, 0, 0))

    # Sort tallest first for compact shelf packing
    items.sort(key=lambda x: (-x[2], -x[1]))

    atlas_w, atlas_h = 1024, 512
    atlas = bytearray(atlas_w * atlas_h * 4)
    pad = 2
    cx, cy, row_h = pad, pad, 0
    entries = {}

    for name, w, h, rgba, l, r, t, b in items:
        if cx + w + pad > atlas_w:
            cx = pad
            cy += row_h + pad
            row_h = 0
        assert cy + h + pad <= atlas_h, f"UI atlas overflow on {name}!"
        for y in range(h):
            dst = ((cy + y) * atlas_w + cx) * 4
            src = y * w * 4
            atlas[dst:dst + w * 4] = rgba[src:src + w * 4]
        entries[name] = (cx, cy, w, h, l, r, t, b)
        cx += w + pad
        row_h = max(row_h, h)

    os.makedirs(UI_OUT_DIR, exist_ok=True)
    atlas_png = os.path.join(UI_OUT_DIR, "ui_atlas.png")
    encode_png_rgba(atlas_png, atlas_w, atlas_h, atlas)
    print(f"Generated {atlas_png} ({atlas_w}x{atlas_h}, used height={cy + row_h + pad}px)")

    os.makedirs(GFX_HDR_DIR, exist_ok=True)
    hdr_path = os.path.join(GFX_HDR_DIR, "UiAtlasData.hpp")
    icon_order = list(icon_sources)
    order = [p[0] for p in patches] + icon_order + ["white_pixel"]
    with open(hdr_path, "w") as f:
        f.write("#pragma once\n\nnamespace axolotl {\n\n")
        f.write("struct UiRegionDef {\n")
        f.write("    float u0, v0, u1, v1;\n")
        f.write("    float w, h;\n")
        f.write("    float padL, padR, padT, padB;\n")
        f.write("};\n\n")
        f.write("enum UiRegionId {\n")
        for idx, name in enumerate(order):
            enum_name = "UI_" + name.upper()
            f.write(f"    {enum_name} = {idx},\n")
        f.write(f"    UI_REGION_COUNT = {len(order)}\n")
        f.write("};\n\n")
        f.write("inline const UiRegionDef* getUiRegions() {\n")
        f.write("    static const UiRegionDef kRegions[UI_REGION_COUNT] = {\n")
        patch_regions = dict(patches)
        for name in order:
            asset_name = patch_regions.get(name, name)
            x, y, w, h, l, r, t, b = entries[asset_name]
            if name == "white_pixel":
                # Sample center texel of white_pixel
                u0 = (x + 1.5) / atlas_w
                v0 = (y + 1.5) / atlas_h
                u1 = (x + 2.5) / atlas_w
                v1 = (y + 2.5) / atlas_h
            else:
                u0 = x / atlas_w
                v0 = y / atlas_h
                u1 = (x + w) / atlas_w
                v1 = (y + h) / atlas_h
            f.write(
                f"        {{{u0:.6f}f, {v0:.6f}f, {u1:.6f}f, {v1:.6f}f, "
                f"{w:.1f}f, {h:.1f}f, {l:.1f}f, {r:.1f}f, {t:.1f}f, {b:.1f}f}}, // {name}\n"
            )
        f.write("    };\n")
        f.write("    return kRegions;\n")
        f.write("}\n\n}  // namespace axolotl\n")
    print(f"Generated {hdr_path}")


def bake_font_atlas():
    font_path = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    assert os.path.isfile(font_path), "DejaVuSans-Bold.ttf not found"

    ft = ctypes.CDLL("libfreetype.so.6")
    FT_Library = ctypes.c_void_p
    FT_Face = ctypes.c_void_p

    class FT_Vector(ctypes.Structure):
        _fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]

    class FT_Bitmap(ctypes.Structure):
        _fields_ = [
            ("rows", ctypes.c_uint),
            ("width", ctypes.c_uint),
            ("pitch", ctypes.c_int),
            ("buffer", ctypes.POINTER(ctypes.c_ubyte)),
            ("num_grays", ctypes.c_ushort),
            ("pixel_mode", ctypes.c_ubyte),
            ("palette_mode", ctypes.c_ubyte),
            ("palette", ctypes.c_void_p),
        ]

    class FT_GlyphSlotRec(ctypes.Structure):
        _fields_ = [
            ("library", ctypes.c_void_p),
            ("face", ctypes.c_void_p),
            ("next", ctypes.c_void_p),
            ("glyph_index", ctypes.c_uint),
            ("generic_data", ctypes.c_void_p),
            ("generic_finalizer", ctypes.c_void_p),
            ("metrics", ctypes.c_long * 8),
            ("linearHoriAdvance", ctypes.c_long),
            ("linearVertAdvance", ctypes.c_long),
            ("advance", FT_Vector),
            ("format", ctypes.c_uint),
            ("bitmap", FT_Bitmap),
            ("bitmap_left", ctypes.c_int),
            ("bitmap_top", ctypes.c_int),
        ]

    class FT_SizeMetrics(ctypes.Structure):
        _fields_ = [
            ("x_ppem", ctypes.c_ushort),
            ("y_ppem", ctypes.c_ushort),
            ("x_scale", ctypes.c_long),
            ("y_scale", ctypes.c_long),
            ("ascender", ctypes.c_long),
            ("descender", ctypes.c_long),
            ("height", ctypes.c_long),
            ("max_advance", ctypes.c_long),
        ]

    class FT_SizeRec(ctypes.Structure):
        _fields_ = [
            ("face", ctypes.c_void_p),
            ("generic_data", ctypes.c_void_p),
            ("generic_finalizer", ctypes.c_void_p),
            ("metrics", FT_SizeMetrics),
        ]

    # Use offsets via known FT_FaceRec layout or simpler: query glyph slot pointer after FT_Load_Char
    # FT_FaceRec fields up to glyph/size on 64-bit:
    # long num_faces, long face_index, long face_flags, long style_flags, long num_glyphs,
    # char* family_name, char* style_name, int num_fixed_sizes, void* available_sizes,
    # int num_charmaps, void* charmaps, FT_Generic(2 ptrs), FT_BBox(4 longs),
    # ushort units_per_EM, short ascender, short descender, short height,
    # short max_advance_width, short max_advance_height, short underline_position, short underline_thickness,
    # FT_GlyphSlot glyph, FT_Size size
    class FT_FaceRec(ctypes.Structure):
        _fields_ = [
            ("num_faces", ctypes.c_long),
            ("face_index", ctypes.c_long),
            ("face_flags", ctypes.c_long),
            ("style_flags", ctypes.c_long),
            ("num_glyphs", ctypes.c_long),
            ("family_name", ctypes.c_char_p),
            ("style_name", ctypes.c_char_p),
            ("num_fixed_sizes", ctypes.c_int),
            ("available_sizes", ctypes.c_void_p),
            ("num_charmaps", ctypes.c_int),
            ("charmaps", ctypes.c_void_p),
            ("generic_data", ctypes.c_void_p),
            ("generic_finalizer", ctypes.c_void_p),
            ("bbox_xMin", ctypes.c_long),
            ("bbox_yMin", ctypes.c_long),
            ("bbox_xMax", ctypes.c_long),
            ("bbox_yMax", ctypes.c_long),
            ("units_per_EM", ctypes.c_ushort),
            ("ascender", ctypes.c_short),
            ("descender", ctypes.c_short),
            ("height", ctypes.c_short),
            ("max_advance_width", ctypes.c_short),
            ("max_advance_height", ctypes.c_short),
            ("underline_position", ctypes.c_short),
            ("underline_thickness", ctypes.c_short),
            ("glyph", ctypes.POINTER(FT_GlyphSlotRec)),
            ("size", ctypes.POINTER(FT_SizeRec)),
        ]

    lib = FT_Library()
    assert ft.FT_Init_FreeType(ctypes.byref(lib)) == 0
    face = FT_Face()
    assert ft.FT_New_Face(lib, font_path.encode("utf-8"), 0, ctypes.byref(face)) == 0
    px_height = 32
    assert ft.FT_Set_Pixel_Sizes(face, 0, px_height) == 0

    face_rec = ctypes.cast(face, ctypes.POINTER(FT_FaceRec)).contents
    ascender = face_rec.size.contents.metrics.ascender / 64.0
    line_height = face_rec.size.contents.metrics.height / 64.0

    atlas_w, atlas_h = 512, 256
    atlas = bytearray(atlas_w * atlas_h * 4)
    pad = 2
    cx, cy, row_h = pad, pad, 0
    glyphs = []
    FT_LOAD_RENDER = 4

    for code in range(32, 127):
        err = ft.FT_Load_Char(face, code, FT_LOAD_RENDER)
        assert err == 0
        slot = face_rec.glyph.contents
        bm = slot.bitmap
        gw = bm.width
        gh = bm.rows
        adv = slot.advance.x / 64.0
        bleft = float(slot.bitmap_left)
        btop = float(slot.bitmap_top)

        if cx + gw + pad > atlas_w:
            cx = pad
            cy += row_h + pad
            row_h = 0
        assert cy + gh + pad <= atlas_h, f"Font atlas overflow at char {code}"

        for y in range(gh):
            for x in range(gw):
                alpha = bm.buffer[y * bm.pitch + x]
                idx = ((cy + y) * atlas_w + (cx + x)) * 4
                atlas[idx] = 255
                atlas[idx + 1] = 255
                atlas[idx + 2] = 255
                atlas[idx + 3] = alpha

        glyphs.append((code, cx, cy, gw, gh, bleft, btop, adv))
        cx += gw + pad
        row_h = max(row_h, gh)

    # Also bake bullet '•' (U+2022) into index 95 (127th slot)
    ft.FT_Load_Char(face, 0x2022, FT_LOAD_RENDER)
    slot = face_rec.glyph.contents
    bm = slot.bitmap
    gw, gh = bm.width, bm.rows
    if cx + gw + pad > atlas_w:
        cx = pad
        cy += row_h + pad
        row_h = 0
    for y in range(gh):
        for x in range(gw):
            alpha = bm.buffer[y * bm.pitch + x]
            idx = ((cy + y) * atlas_w + (cx + x)) * 4
            atlas[idx:idx + 4] = bytes((255, 255, 255, alpha))
    glyphs.append((0x2022, cx, cy, gw, gh, float(slot.bitmap_left), float(slot.bitmap_top), slot.advance.x / 64.0))

    ft.FT_Done_Face(face)
    ft.FT_Done_FreeType(lib)

    font_png = os.path.join(UI_OUT_DIR, "font_atlas.png")
    encode_png_rgba(font_png, atlas_w, atlas_h, atlas)
    print(f"Generated {font_png} ({atlas_w}x{atlas_h}, used height={cy + row_h + pad}px)")

    hdr_path = os.path.join(GFX_HDR_DIR, "FontAtlasData.hpp")
    with open(hdr_path, "w") as f:
        f.write("#pragma once\n\nnamespace axolotl {\n\n")
        f.write("struct FontGlyphDef {\n")
        f.write("    float u0, v0, u1, v1;\n")
        f.write("    float w, h;\n")
        f.write("    float bearingX, bearingY;\n")
        f.write("    float advance;\n")
        f.write("};\n\n")
        f.write(f"static constexpr float kFontBasePixelSize = {px_height:.1f}f;\n")
        f.write(f"static constexpr float kFontAscender = {ascender:.2f}f;\n")
        f.write(f"static constexpr float kFontLineHeight = {line_height:.2f}f;\n")
        f.write(f"static constexpr int kFontGlyphCount = {len(glyphs)};\n\n")
        f.write("inline const FontGlyphDef* getFontGlyphs() {\n")
        f.write("    static const FontGlyphDef kGlyphs[kFontGlyphCount] = {\n")
        for code, x, y, w, h, bl, bt, adv in glyphs:
            u0 = x / atlas_w
            v0 = y / atlas_h
            u1 = (x + w) / atlas_w
            v1 = (y + h) / atlas_h
            label = chr(code) if 32 <= code < 127 else "BULLET"
            if label == "\\":
                label = "BACKSLASH"
            f.write(
                f"        {{{u0:.6f}f, {v0:.6f}f, {u1:.6f}f, {v1:.6f}f, "
                f"{w:.1f}f, {h:.1f}f, {bl:.1f}f, {bt:.1f}f, {adv:.2f}f}}, // {code} {label}\n"
            )
        f.write("    };\n")
        f.write("    return kGlyphs;\n")
        f.write("}\n\n}  // namespace axolotl\n")
    print(f"Generated {hdr_path}")


def convert_sfx_to_wav():
    for mp3 in sorted(glob.glob(os.path.join(SFX_DIR, "*.mp3"))):
        wav = os.path.splitext(mp3)[0] + ".wav"
        subprocess.run(
            ["ffmpeg", "-y", "-loglevel", "error", "-i", mp3, "-ar", "22050", "-ac", "1", "-c:a", "pcm_s16le", wav],
            check=True,
        )
        print(f"Converted {os.path.basename(mp3)} -> {os.path.basename(wav)} ({os.path.getsize(wav)} B)")


def generate_ios_icons():
    if not os.path.isfile(ANDROID_ICON):
        print("Warning: Android launcher icon not found, skipping iOS icons.")
        return
    os.makedirs(IOS_RES_DIR, exist_ok=True)
    targets = [
        ("Icon-60@2x.png", 120),
        ("Icon-60@3x.png", 180),
        ("Icon-76.png", 76),
        ("Icon-76@2x.png", 152),
    ]
    for name, sz in targets:
        out = os.path.join(IOS_RES_DIR, name)
        subprocess.run(
            ["ffmpeg", "-y", "-loglevel", "error", "-i", ANDROID_ICON, "-vf", f"scale={sz}:{sz}:flags=lanczos", out],
            check=True,
        )
        print(f"Generated iOS icon {name} ({sz}x{sz})")


if __name__ == "__main__":
    pack_ui_atlas()
    bake_font_atlas()
    convert_sfx_to_wav()
    generate_ios_icons()
