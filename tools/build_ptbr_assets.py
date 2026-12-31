#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

"""
Build embedded Brazilian Portuguese (PT-BR) translation assets for Minish Cap HD-2D:
  1. assets/lang/pt_br/texts_ptbr.bin        (exact GBA gTranslations[1] binary layout)
  2. assets/lang/pt_br/hud_actions_ptbr.bin  (15 x 12 4bpp GBA tiles for R/A/B HUD buttons)
  3. Mirrors both binaries to android/app/src/main/assets/lang/pt_br/ (NO commercial ROM data).

Reads:
  - dist/USA/baserom.gba (for exact Capcom font glyph bitmaps & pixel widths, plus original baseline)
  - dumps/validacao/fase_complementar/ptbr/skeleton.json
  - dumps/validacao/fase_complementar/ptbr/chunks/chunk_00.json .. chunk_11.json
  - dumps/validacao/fase_complementar/ptbr/translated/chunk_00.json .. chunk_11.json
"""

import json
import os
import re
import shutil
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROM_PATH = os.path.join(ROOT, "dist", "USA", "baserom.gba")
PTBR_WORK_DIR = os.path.join(ROOT, "dumps", "validacao", "fase_complementar", "ptbr")
SKELETON_PATH = os.path.join(PTBR_WORK_DIR, "skeleton_v2.json")
ORIG_ALL_PATH = os.path.join(PTBR_WORK_DIR, "v2_orig_all.json")
REUSED_PATH = os.path.join(PTBR_WORK_DIR, "v2_reused.json")
V2_TRANS_DIR = os.path.join(PTBR_WORK_DIR, "v2_translated")

OUT_PC_DIR = os.path.join(ROOT, "assets", "lang", "pt_br")

BANK0_OFF = 0x692F60
BANK2_OFF = 0x6978E0

TAG_RE = re.compile(r"<C:([0-9A-Fa-f]+)>")
TOKEN_RE = re.compile(r"(<C:[0-9A-Fa-f]+>|\n|[^\n<]+|<)")

# 15 dynamic HUD action labels (actionId 1..15)
HUD_ACTIONS_PTBR = [
    (0x01, "Voltar"),    # Cancel
    (0x02, "Soltar"),    # Drop
    (0x03, "Jogar"),     # Throw
    (0x04, "Ler"),       # Read
    (0x05, "Ver"),       # Check
    (0x06, "Abrir"),     # Open
    (0x07, "Falar"),     # Speak
    (0x08, "Puxar"),     # Grab
    (0x09, "Erguer"),    # Lift
    (0x0A, "Crescer"),   # Grow
    (0x0B, "Encolher"),  # Shrink
    (0x0C, "Rolar"),     # Roll
    (0x0D, "Escolher"),  # Choose
    (0x0E, "Voltar"),    # Return
    (0x0F, "OPÇÕES"),    # OPTIONS
]

# Tile layout for Sprite 322 (48x16 = 6x2 tiles of 8x8)
HUD_TILE_LAYOUT = [
    [0, 1, 2, 3, 8, 9],
    [4, 5, 6, 7, 10, 11],
]


class FontMetrics:
    def __init__(self, rom: bytes):
        self.rom = rom
        self.widths = {}
        self.glyphs = {}
        for b in range(0x20, 0x100):
            base = BANK0_OFF + b * 64 if b < 0x80 else BANK2_OFF + (b - 0x80) * 64
            rows = [struct.unpack_from("<I", rom, base + r * 4)[0] for r in range(16)]
            row0 = rows[0]
            i = 0
            while i < 8 and ((row0 >> (i * 4)) & 0xF) == 0xF:
                i += 1
            j = i
            while i < 8 and ((row0 >> (i * 4)) & 0xF) != 0xF:
                i += 1
            w = i - j
            if w <= 0:
                w = 4 if b == 0x20 else 6
            self.widths[b] = w
            self.glyphs[b] = (j, w, rows)

    def char_width(self, ch: str) -> int:
        b = ch.encode("latin-1")[0]
        return self.widths.get(b, 6)

    def tag_width_px(self, tag_hex: str) -> int:
        # Estimate dynamic substitution widths for safe word wrapping
        h = tag_hex.upper()
        if h.startswith("0100"):  # Player name (up to 6 chars ~42px)
            return 42
        if h.startswith("01"):    # Dynamic number/variable
            return 22
        if h.startswith("0C"):    # Button icon (16px wide)
            return 16
        return 0

    def line_width_px(self, line: str) -> int:
        total = 0
        pos = 0
        for m in TAG_RE.finditer(line):
            for ch in line[pos:m.start()]:
                total += self.char_width(ch)
            total += self.tag_width_px(m.group(1))
            pos = m.end()
        for ch in line[pos:]:
            total += self.char_width(ch)
        return total


def normalize_latin1_text(s: str) -> str:
    """Replace any accidental typographic Unicode punctuation with exact Latin-1 equivalents."""
    repl = {
        "\u2018": "'",
        "\u2019": "'",
        "\u201C": '"',
        "\u201D": '"',
        "\u2013": "-",
        "\u2014": "-",
        "\u2026": "...",
        "\u00A0": " ",
    }
    for k, v in repl.items():
        s = s.replace(k, v)
    return s


def encode_tagged_string(text: str) -> bytes:
    """Convert tagged PT-BR string back into raw GBA byte stream (without trailing NUL)."""
    out = bytearray()
    pos = 0
    for m in TAG_RE.finditer(text):
        seg = text[pos:m.start()]
        if seg:
            out.extend(seg.encode("latin-1"))
        out.extend(bytes.fromhex(m.group(1)))
        pos = m.end()
    tail = text[pos:]
    if tail:
        out.extend(tail.encode("latin-1"))
    return bytes(out)


def is_page_break_tag(tag: str) -> bool:
    # 0411 / 0412 / 0413 wait-for-button / page clear; 05FF choice separator; 0410xx wait
    h = tag[3:-1].upper()
    return h in ("0411", "0412", "0413", "05FF") or h.startswith("0410") or h.startswith("05")


def wrap_segment_by_px(seg: str, font: FontMetrics, max_px: int) -> str:
    """Wrap a single line (no newlines inside) so its rendered pixel width <= max_px.
    Preserves all <C:XXXX> tags verbatim in exact order."""
    if font.line_width_px(seg) <= max_px:
        return seg

    # Split into atomic pieces preserving spaces between words, keeping tags attached to words
    # A word is any run of non-space chars (with any <C:...> tags intact)
    words = []
    cur = []
    i = 0
    n = len(seg)
    while i < n:
        if seg[i] == "<":
            m = TAG_RE.match(seg, i)
            if m:
                cur.append(m.group(0))
                i = m.end()
                continue
        if seg[i] == " ":
            if cur:
                words.append("".join(cur))
                cur = []
            # Preserve multiple spaces only if leading indentation
            if not words:
                cur.append(" ")
            i += 1
        else:
            cur.append(seg[i])
            i += 1
    if cur:
        words.append("".join(cur))

    if len(words) <= 1:
        return seg

    lines = []
    cur_line = words[0]
    for w in words[1:]:
        cand = cur_line + " " + w
        if font.line_width_px(cand) <= max_px:
            cur_line = cand
        else:
            lines.append(cur_line)
            cur_line = w
    lines.append(cur_line)
    return "\n".join(lines)


def smart_wrap_translation(orig_text: str, ptbr_text: str, font: FontMetrics, max_px: int) -> str:
    """Apply pixel-width-aware wrapping ONLY to multiline text lines that exceed max_px.
    Single-line labels (items, locations, menu headers, credits) stay single-line unless > 214px."""
    orig_has_nl = "\n" in orig_text
    ptbr_has_nl = "\n" in ptbr_text

    # Single-line UI labels / item names / area names: never wrap unless truly a dialogue line
    if not orig_has_nl and not ptbr_has_nl:
        if font.line_width_px(ptbr_text) <= max(max_px, 212):
            return ptbr_text

    # Process line by line, never crossing page-break tags
    raw_lines = ptbr_text.split("\n")
    out_lines = []
    for line in raw_lines:
        if font.line_width_px(line) <= max_px:
            out_lines.append(line)
        else:
            # If the line contains a choice/page tag mid-line, don't shuffle across it
            wrapped = wrap_segment_by_px(line, font, max_px)
            out_lines.append(wrapped)
    return "\n".join(out_lines)


def render_hud_action_4bpp(label: str, font: FontMetrics) -> bytes:
    """Render a PT-BR HUD action label into 12 GBA 4bpp tiles (384 bytes) matching Sprite 322 style.
    Canvas: 48x16 pixels, right-aligned (hugging R/A/B button), white fill (0xE/0xD),
    black 1px outline (0xF), drop shadow (0xB)."""
    W, H = 48, 16

    def extract_char_bitmap(ch: str):
        b = ch.encode("latin-1")[0]
        j, w, rows = font.glyphs[b]
        # Build tight foreground bitmap (rows 1..15)
        cols = []
        for c in range(j, min(8, j + w)):
            col_bits = []
            for r in range(1, 16):
                px = (rows[r] >> (c * 4)) & 0xF
                col_bits.append(1 if (px != 0 and px != 0xF) else 0)
            cols.append(col_bits)
        # Trim empty right columns (font kerning padding) while keeping space width
        if ch == " ":
            return 3, [[0] * 15 for _ in range(3)]
        while len(cols) > 1 and not any(cols[-1]):
            cols.pop()
        while len(cols) > 1 and not any(cols[0]):
            cols.pop(0)
        return len(cols), cols

    glyph_cols = [extract_char_bitmap(ch) for ch in label]

    # Try 1px kerning first; if wider than 44px (48 - 2px outline - 2px margin), use 0px or slight tighten
    spacing = 1
    total_w = sum(w for w, _ in glyph_cols) + spacing * max(0, len(glyph_cols) - 1)
    if total_w > 44:
        spacing = 0
        total_w = sum(w for w, _ in glyph_cols)
    if total_w > 45:
        # Very tight (e.g. Escolher/Encolher): overlap 1px where adjacent columns don't collide
        pass

    # Compose fg mask on 48x16 canvas
    fg = [[0] * W for _ in range(H)]
    # Right-align near x = 46 (leaving 1px for right outline + 1px shadow)
    # Find vertical bounding box of all glyphs to center cleanly in y=2..13
    min_r, max_r = 15, 0
    for w, cols in glyph_cols:
        for col in cols:
            for r, v in enumerate(col):
                if v:
                    if r < min_r:
                        min_r = r
                    if r > max_r:
                        max_r = r
    glyph_h = max(1, max_r - min_r + 1)
    # Target baseline matching original Cancel/Open/Roll (top around y=2..3, bottom around y=11..12)
    y_offset = max(1, (14 - glyph_h) // 2) - min_r
    if y_offset + min_r < 1:
        y_offset = 1 - min_r
    if y_offset + max_r > 13:
        y_offset = 13 - max_r

    # Place glyphs left-to-right starting at x_start (right-aligned)
    # Use smart kerning if total_w > 45 so every letter stays crisp & legible
    x_positions = []
    cx = 0
    for idx, (w, cols) in enumerate(glyph_cols):
        if idx > 0 and total_w > 45:
            # Check if we can tuck 1px without merging filled pixels
            prev_w, prev_cols = glyph_cols[idx - 1]
            collide = any(prev_cols[-1][r] and cols[0][r] for r in range(15))
            if not collide and cx > 0:
                cx -= 1
        x_positions.append(cx)
        cx += w + spacing
    actual_w = cx - spacing if glyph_cols else 0
    x_start = max(1, (W - 2) - actual_w)

    for (w, cols), rel_x in zip(glyph_cols, x_positions):
        for dx, col in enumerate(cols):
            gx = x_start + rel_x + dx
            if not (1 <= gx < W - 1):
                continue
            for r, v in enumerate(col):
                if v:
                    gy = r + y_offset
                    if 1 <= gy < H - 2:
                        fg[gy][gx] = 1

    # Build 4bpp indexed image: 0=transparent, 0xE=white fill, 0xF=outline, 0xB=drop shadow
    img = [[0] * W for _ in range(H)]
    # 1) Drop shadow (1px below + 1px right-below of outline)
    outline = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            if fg[y][x]:
                continue
            has_nb = False
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    if dy == 0 and dx == 0:
                        continue
                    ny, nx = y + dy, x + dx
                    if 0 <= ny < H and 0 <= nx < W and fg[ny][nx]:
                        has_nb = True
                        break
                if has_nb:
                    break
            if has_nb:
                outline[y][x] = 1

    for y in range(H):
        for x in range(W):
            if outline[y][x]:
                if y + 1 < H and not fg[y + 1][x] and not outline[y + 1][x]:
                    img[y + 1][x] = 0xB
                if y + 1 < H and x + 1 < W and not fg[y + 1][x + 1] and not outline[y + 1][x + 1]:
                    img[y + 1][x + 1] = 0xB

    for y in range(H):
        for x in range(W):
            if outline[y][x]:
                img[y][x] = 0xF

    for y in range(H):
        for x in range(W):
            if fg[y][x]:
                # Slight shading on very bottom row of glyph like original sprites
                img[y][x] = 0xD if (y + 1 < H and not fg[y + 1][x]) else 0xE

    # Encode 12 tiles in Sprite 322 layout order
    tiles = [bytearray(32) for _ in range(12)]
    for tr in range(2):
        for tc in range(6):
            tid = HUD_TILE_LAYOUT[tr][tc]
            buf = tiles[tid]
            for py in range(8):
                for px in range(0, 8, 2):
                    lo = img[tr * 8 + py][tc * 8 + px] & 0xF
                    hi = img[tr * 8 + py][tc * 8 + px + 1] & 0xF
                    buf[py * 4 + px // 2] = lo | (hi << 4)

    return b"".join(tiles)


def main():
    if not os.path.exists(ROM_PATH):
        print(f"ERROR: ROM not found at {ROM_PATH}", file=sys.stderr)
        sys.exit(1)

    rom = open(ROM_PATH, "rb").read()
    font = FontMetrics(rom)

    skeleton = json.load(open(SKELETON_PATH, encoding="utf-8"))
    orig_map = json.load(open(ORIG_ALL_PATH, encoding="utf-8"))
    trans_map = json.load(open(REUSED_PATH, encoding="utf-8"))
    for i in range(8):
        tp = os.path.join(V2_TRANS_DIR, f"fix_{i:02d}.json")
        trans_map.update(json.load(open(tp, encoding="utf-8")))

    assert len(orig_map) == len(trans_map), f"Key count mismatch: {len(orig_map)} vs {len(trans_map)}"

    # Measure max original line width per table (for safe wrap threshold)
    tables = skeleton["tables"]
    num_tables = skeleton["num_tables"]
    assert num_tables == len(tables) == 80

    table_max_px = []
    for t_idx, slots in enumerate(tables):
        mx = 0
        for s in slots:
            if "uid" in s:
                ot = orig_map[s["uid"]]
                for ln in ot.split("\n"):
                    w = font.line_width_px(ln)
                    if w > mx:
                        mx = w
        # Standard Minish Cap dialogue box holds ~204..212px safely
        cap = 204 if mx <= 204 else min(214, mx + 2)
        table_max_px.append(cap)

    # Encode all tables in exact GBA gTranslations[1] binary format
    # Layout:
    #   [0 .. num_tables*4): u32 offset of each sub-table from file start
    #   For each sub-table:
    #     [0 .. num_slots*4): u32 offset of each string from sub-table start
    #     [strings...]: NUL-terminated raw bytes (4-byte aligned between tables)
    table_blobs = []
    wrapped_count = 0
    total_non_empty = 0
    max_rendered_px = 0

    for t_idx, slots in enumerate(tables):
        n_slots = len(slots)
        str_blobs = []
        cap_px = table_max_px[t_idx]
        for s in slots:
            if "raw_hex" in s:
                raw = bytes.fromhex(s["raw_hex"])
                str_blobs.append(raw)
            else:
                uid = s["uid"]
                orig_t = orig_map[uid]
                pt_t = normalize_latin1_text(trans_map[uid])
                # Verify control tag sequence matches original
                if TAG_RE.findall(orig_t) != TAG_RE.findall(pt_t):
                    raise ValueError(f"Tag mismatch on {uid} (table {t_idx}): orig={TAG_RE.findall(orig_t)} pt={TAG_RE.findall(pt_t)}")
                wrapped_t = smart_wrap_translation(orig_t, pt_t, font, cap_px)
                if wrapped_t != pt_t:
                    wrapped_count += 1
                for ln in wrapped_t.split("\n"):
                    lw = font.line_width_px(ln)
                    if lw > max_rendered_px:
                        max_rendered_px = lw
                raw = encode_tagged_string(wrapped_t)
                str_blobs.append(raw)
                total_non_empty += 1

        # Deduplicate identical strings within the same sub-table to keep binary compact
        header_size = n_slots * 4
        offsets = []
        body = bytearray()
        dedup = {}
        for raw in str_blobs:
            if raw in dedup:
                offsets.append(dedup[raw])
            else:
                off = header_size + len(body)
                dedup[raw] = off
                offsets.append(off)
                body.extend(raw)
                body.append(0x00)
        # Pad sub-table to 4-byte alignment
        while (header_size + len(body)) % 4 != 0:
            body.append(0x00)
        blob = struct.pack(f"<{n_slots}I", *offsets) + bytes(body)
        table_blobs.append(blob)

    # Assemble root table
    root_header_size = num_tables * 4
    root_offsets = []
    cur_off = root_header_size
    for blob in table_blobs:
        root_offsets.append(cur_off)
        cur_off += len(blob)
    texts_bin = struct.pack(f"<{num_tables}I", *root_offsets) + b"".join(table_blobs)

    # Build 15 HUD action 4bpp sprites
    hud_chunks = []
    for aid, label in HUD_ACTIONS_PTBR:
        tile_bytes = render_hud_action_4bpp(label, font)
        assert len(tile_bytes) == 12 * 32
        hud_chunks.append(tile_bytes)
    hud_bin = b"".join(hud_chunks)
    assert len(hud_bin) == 15 * 12 * 32 == 5760

    os.makedirs(OUT_PC_DIR, exist_ok=True)
    with open(os.path.join(OUT_PC_DIR, "texts_ptbr.bin"), "wb") as f:
        f.write(texts_bin)
    with open(os.path.join(OUT_PC_DIR, "hud_actions_ptbr.bin"), "wb") as f:
        f.write(hud_bin)

    print(f"Built PT-BR assets successfully!")
    print(f"  texts_ptbr.bin:       {len(texts_bin):,} bytes ({num_tables} tables, {total_non_empty} non-empty slots)")
    print(f"  lines auto-wrapped:   {wrapped_count} (max line width: {max_rendered_px}px)")
    print(f"  hud_actions_ptbr.bin: {len(hud_bin):,} bytes ({len(HUD_ACTIONS_PTBR)} sprites x 12 tiles)")
    print(f"  Output dir: {OUT_PC_DIR} (auto-staged into Android APK via stagePublicAssets & PC dist via build.py)")


if __name__ == "__main__":
    main()
