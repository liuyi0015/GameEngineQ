#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""薄荷楼（钟楼广场东侧 (-24, -45.5)）预制体库与室内场景 JSON 生成器。

运行方式：python games/cityblock/tools/gen_showcase_assets.py
输出：
  assets/prefabs/*.json          纯数据预制体定义（外观零件/碰撞/灯光/交互元数据）
  assets/scenes/mint_house.json  整栋楼 20 个故事房间的预制体实例摆放与文案覆盖

所有交互逻辑都在 C++（PrefabRuntime）中实现；这里只声明参数与房间构图。
坐标约定（prefab local）：原点 (0,0,0) 为落地底面中心，+Y 向上，局部 +Z 为家具正面。
场景实例 posMode="room" 时 pos 为相对房间中心的规范局部偏移 [dx, dy, dz]（yaw 也在规范局部系）。
"""

import json
import math
import os
import random

HERE = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.dirname(HERE)
PREFAB_DIR = os.path.join(GAME_DIR, "assets", "prefabs")
SCENE_DIR = os.path.join(GAME_DIR, "assets", "scenes")
os.makedirs(PREFAB_DIR, exist_ok=True)
os.makedirs(SCENE_DIR, exist_ok=True)


def B(x, y, z, sx, sy, sz, col, **kw):
    d = {"pos": [round(x, 4), round(y, 4), round(z, 4)], "size": [round(sx, 4), round(sy, 4), round(sz, 4)], "color": col}
    for k in ("id", "yaw", "pivot", "solid", "unlit", "faceMask"):
        if k in kw:
            v = kw[k]
            if k == "pivot":
                v = [round(t, 4) for t in v]
            d[k] = v
    return d


def CYL(x, y, z, dia, h, col, seg=12, **kw):
    d = B(x, y, z, dia, h, dia, col, **kw)
    d["shape"] = "cylinder"
    d["segments"] = seg
    return d


def P(defs):
    out = {}
    for item in defs:
        out[item[0]] = item[1]
    return out


def make_interact(prompt, on_use, prompt_off=None, state=0, radius=2.4, note=None, note_title=None):
    d = {"prompt": prompt, "state": state, "radius": radius, "onUse": on_use}
    if prompt_off:
        d["promptOff"] = prompt_off
    if note is not None:
        d["note"] = note
    if note_title is not None:
        d["noteTitle"] = note_title
    return d


def light_effect(target):
    return {"type": "light", "target": target}


def color_effect(target, on=(1, 1, 1, 1), off=(0.16, 0.16, 0.18, 1)):
    return {"type": "color", "target": target, "colorOn": list(on), "colorOff": list(off)}


def sound_effect(file, text=None, off_file=None):
    d = {"type": "sound", "sound": file}
    if text:
        d["text"] = text
    if off_file:
        d["soundOff"] = off_file
    return d


# 常用色板
OAK = "#B98856"
WALNUT = "#6B4830"
BIRCH = "#DCC094"
WHITE = "#F1EFE8"
CREAM = "#E8DCC8"
METAL = "#5B626B"
CHROME = "#BEC5CC"
DARK = "#252A33"
BLACK = "#171A20"

PALETTE_BOOKS = ["#C94C4C", "#3F7E8C", "#E0A84B", "#5A6FB0", "#7FA86B", "#8A5D8F", "#D97B5A", "#4C5B68", "#D8C9A8"]
PALETTE_CLOTH = ["#D96B5F", "#5A8FB8", "#E5B45C", "#76A68A", "#B07BA8", "#E8DFC8"]


# =====================================================================
# 1) 门、墙面装饰、窗帘、吸顶/台灯/落地灯
# =====================================================================

def build_door_and_decor():
    # 门：原点在铰链处地面，门扇沿 +X 延伸宽 1.18，高 2.26，厚 0.045；同 id 零件合成一个可动门扇子实体
    leaf = []
    piv = [0, 0, 0]
    leaf.append(B(0.59, 1.13, 0, 1.18, 2.26, 0.045, "#C69A68", id="leaf", pivot=piv, solid=False))
    for sgn in (1, -1):
        zz = sgn * 0.026
        leaf.append(B(0.59, 1.58, zz, 0.86, 0.78, 0.01, "#B8895A", id="leaf", pivot=piv, solid=False))
        leaf.append(B(0.59, 0.52, zz, 0.86, 0.68, 0.01, "#B8895A", id="leaf", pivot=piv, solid=False))
        # 锁具面板与把手
        leaf.append(B(1.04, 1.02, sgn * 0.032, 0.06, 0.22, 0.018, "#3B3E45", id="leaf", pivot=piv, solid=False))
        leaf.append(B(1.04, 1.05, sgn * 0.07, 0.04, 0.035, 0.09, "#D8C27A", id="leaf", pivot=piv, solid=False))
        leaf.append(B(1.0, 1.05, sgn * 0.105, 0.13, 0.035, 0.035, "#D8C27A", id="leaf", pivot=piv, solid=False))
    door = {
        "parts": leaf,
        "interact": make_interact("打开房门", [
            {"type": "rotate", "target": "leaf", "angleOn": 85, "angleOff": 0, "collides": True},
            sound_effect("door_open.wav", off_file="door_close.wav"),
        ], prompt_off="关上房门", state=0, radius=2.6),
    }

    def pixel_poster(name, w, h, bg, cells):
        # 像素画海报：外框 + 底 + 像素色块，原点为海报底边中心，挂在 z≈0 墙面、朝向 +Z
        parts = [
            B(0, h * 0.5, 0, w + 0.07, h + 0.07, 0.025, WALNUT, solid=False),
            B(0, h * 0.5, 0.012, w, h, 0.014, bg, solid=False),
        ]
        nx, ny = 16, 20
        grid = [[bg for _ in range(nx)] for _ in range(ny)]
        for gx, gy, col in cells:
            if 0 <= gx < nx and 0 <= gy < ny:
                grid[gy][gx] = col
        cw, ch = w / nx, h / ny
        # 按行合并连续同色像素为一条盒，消除同面重叠闪烁并大幅减少顶点数
        for gy in range(ny):
            gx = 0
            while gx < nx:
                col = grid[gy][gx]
                run = 1
                while gx + run < nx and grid[gy][gx + run] == col:
                    run += 1
                px = -w * 0.5 + (gx + run * 0.5) * cw
                py = (gy + 0.5) * ch
                parts.append(B(px, py, 0.024, run * cw, ch, 0.012, col, solid=False))
                gx += run
        return (name, {"parts": parts})

    sunset_cells = []
    for gy in range(20):
        col = "#2B3A67" if gy < 7 else ("#5A4E7C" if gy < 11 else ("#D47A6A" if gy < 15 else "#F4B26A"))
        for gx in range(16):
            sunset_cells.append((gx, gy, col))
    for gx, gy in [(10, 8), (11, 8), (10, 9), (11, 9), (9, 8), (12, 8), (10, 7), (11, 7), (9, 9), (12, 9), (10, 10), (11, 10)]:
        sunset_cells.append((gx, gy, "#FFE7A8"))
    for gy in range(5, 12):
        for gx in range(2, 7 - (gy - 5) // 2):
            sunset_cells.append((gx, gy, "#333D4F"))
    for gy in range(4, 10):
        for gx in range(11 + (gy - 4) // 3, 15):
            sunset_cells.append((gx, gy, "#3A4458"))

    cat_cells = []
    for gx in range(16):
        for gy in range(20):
            cat_cells.append((gx, gy, "#F3E5CF"))
    # 像素橘猫脸
    for gy in range(5, 14):
        for gx in range(4, 12):
            if 5 <= gy <= 12 or gx in (5, 6, 9, 10):
                cat_cells.append((gx, gy, "#E58B3A"))
    for gx, gy in [(4, 13), (4, 14), (5, 14), (11, 13), (11, 14), (10, 14)]:
        cat_cells.append((gx, gy, "#E58B3A"))
    for gx, gy in [(6, 10), (9, 10)]:
        cat_cells.append((gx, gy, "#20242C"))
    for gx, gy in [(7, 8), (8, 8), (5, 6), (6, 6), (9, 6), (10, 6)]:
        cat_cells.append((gx, gy, "#FFFFFF"))
    cat_cells.append((7, 7, "#C95A5A"))

    space_cells = []
    for gx in range(16):
        for gy in range(20):
            space_cells.append((gx, gy, "#131B33"))
    rng = random.Random(7)
    for _ in range(26):
        space_cells.append((rng.randint(0, 15), rng.randint(0, 19), "#FFE9B0"))
    for gx in range(3, 11):
        for gy in range(10, 16):
            if (gx - 6.5) ** 2 / 14 + (gy - 12.5) ** 2 / 5 < 1.3:
                space_cells.append((gx, gy, "#E59A5B" if gy % 2 == 0 else "#B9644B"))
    for gx in range(1, 14):
        if 2 <= gx <= 12:
            space_cells.append((gx, 12, "#D8C9A8"))

    music_cells = []
    for gx in range(16):
        for gy in range(20):
            music_cells.append((gx, gy, "#1E1B2E" if gy < 13 else "#C84B6B"))
    for gx, gy in [(4, 14), (5, 14), (6, 14), (6, 13), (6, 12), (6, 11), (6, 10), (5, 10), (4, 9), (3, 9), (3, 10), (4, 10),
                   (10, 15), (11, 15), (12, 15), (12, 14), (12, 13), (12, 12), (12, 11), (11, 11), (10, 10), (9, 10), (9, 11), (10, 11)]:
        music_cells.append((gx, gy, "#F6E7B2"))

    # 抽象挂画
    abstract = [
        B(0, 0.5, 0, 1.1, 1.0, 0.03, "#E8DCC0", solid=False),
        B(0, 0.5, -0.005, 1.16, 1.06, 0.02, OAK, solid=False),
        B(-0.22, 0.62, 0.02, 0.42, 0.5, 0.01, "#D8644C", solid=False),
        B(0.24, 0.38, 0.02, 0.36, 0.56, 0.01, "#3F7C86", solid=False),
        CYL(0.18, 0.73, 0.026, 0.26, 0.01, "#F0B64B", seg=10, solid=False),  # 平放当色块底座效果一般，改小方点
    ]
    abstract[-1] = B(0.2, 0.74, 0.02, 0.24, 0.18, 0.01, "#F0B64B", solid=False)

    curtain = [B(0, 2.32, 0, 2.4, 0.05, 0.05, CHROME, solid=False)]
    for side in (-1, 1):
        baseX = side * 0.92
        for k in range(5):
            xx = baseX + (k - 2) * 0.11
            col = "#E2B86B" if k % 2 == 0 else "#CFA457"
            curtain.append(B(xx, 1.15, 0.02 if k % 2 == 0 else 0.06, 0.115, 2.3, 0.07, col, solid=False))

    shelf_wall = [B(0, 0.025, 0.12, 1.2, 0.05, 0.26, OAK, solid=False)]
    bx = -0.52
    rng = random.Random(19)
    for i in range(14):
        bw = rng.uniform(0.035, 0.065)
        bh = rng.uniform(0.22, 0.32)
        shelf_wall.append(B(bx + bw * 0.5, 0.05 + bh * 0.5, 0.12, bw * 0.94, bh, 0.22, PALETTE_BOOKS[i % len(PALETTE_BOOKS)], solid=False))
        bx += bw + 0.004

    mirror = [
        B(0, 0.7, 0, 0.84, 1.44, 0.03, "#C8A45C", solid=False),
        B(0, 0.7, 0.018, 0.72, 1.32, 0.015, "#AFC7D4", solid=False, unlit=True),
    ]
    clock_w = [
        B(0, 0.22, 0, 0.42, 0.44, 0.04, WHITE, solid=False),
        B(0, 0.22, 0.022, 0.36, 0.38, 0.015, "#FBF8EE", solid=False),
        B(0, 0.26, 0.035, 0.022, 0.12, 0.01, DARK, solid=False),
        B(0.055, 0.22, 0.035, 0.12, 0.022, 0.01, DARK, solid=False),
        B(0, 0.22, 0.04, 0.03, 0.03, 0.012, "#C94C4C", solid=False),
    ]
    plaque_note = {
        "parts": [
            B(0, 0.21, 0, 0.32, 0.42, 0.02, "#F7F1DE", solid=False),
            B(0, 0.34, 0.012, 0.22, 0.018, 0.005, "#8C7B68", solid=False),
            B(-0.02, 0.28, 0.012, 0.24, 0.012, 0.005, "#B4A591", solid=False),
            B(0.01, 0.23, 0.012, 0.2, 0.012, 0.005, "#B4A591", solid=False),
            B(-0.01, 0.18, 0.012, 0.22, 0.012, 0.005, "#B4A591", solid=False),
        ],
        "interact": make_interact("读墙上的纸条", [
            {"type": "note"},
            sound_effect("page.wav"),
        ], note="便签内容", note_title="墙上的便签"),
    }

    return {
        "door_interior": door,
        **dict([
            pixel_poster("poster_sunset", 0.95, 1.25, "#2B3A67", sunset_cells),
            pixel_poster("poster_cat", 0.95, 1.2, "#F3E5CF", cat_cells),
            pixel_poster("poster_space", 0.95, 1.25, "#131B33", space_cells),
            pixel_poster("poster_music", 0.95, 1.25, "#1E1B2E", music_cells),
        ]),
        "painting_abstract": {"parts": abstract},
        "curtain_pair": {"parts": curtain},
        "shelf_wall_books": {"parts": shelf_wall},
        "mirror_wall": {"parts": mirror},
        "clock_wall": {"parts": clock_w},
        "note_wall": plaque_note,
    }


def build_lamps():
    # 房间吸顶灯：pos.y 放在天花板下沿，光源 offset 向下 0.15
    ceil_round = {
        "parts": [
            CYL(0, 0.045, 0, 0.56, 0.08, WHITE, solid=False),
            CYL(0, 0.008, 0, 0.48, 0.05, "#FFF1CC", id="bulb", unlit=True, solid=False),
        ],
        "lights": [{"id": "main", "offset": [0, -0.15, 0], "color": "#FFE3B3", "intensity": 0.85, "range": 8.5}],
        "interact": make_interact("打开顶灯", [
            light_effect("main"),
            color_effect("bulb", (1, 1, 1, 1), (0.14, 0.14, 0.16, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉顶灯", state=1, radius=3.0),
    }
    ceil_pendant = {
        "parts": [
            B(0, 0.62, 0, 0.025, 0.8, 0.025, DARK, solid=False),
            CYL(0, 0.13, 0, 0.5, 0.22, "#3B7D78", solid=False),
            CYL(0, 0.015, 0, 0.36, 0.04, "#FFE6B5", id="bulb", unlit=True, solid=False),
        ],
        "lights": [{"id": "main", "offset": [0, -0.18, 0], "color": "#FFD59A", "intensity": 0.85, "range": 8.5}],
        "interact": make_interact("打开吊灯", [
            light_effect("main"),
            color_effect("bulb", (1, 1, 1, 1), (0.15, 0.15, 0.17, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉吊灯", state=1, radius=3.0),
    }
    desk_lamp = {
        "parts": [
            CYL(0, 0.02, 0, 0.22, 0.04, "#3B5568", solid=False),
            B(0, 0.24, -0.05, 0.035, 0.42, 0.035, METAL, solid=False),
            B(0, 0.44, 0.04, 0.035, 0.035, 0.22, METAL, solid=False),
            CYL(0, 0.40, 0.15, 0.2, 0.16, "#3B5568", solid=False),
            CYL(0, 0.31, 0.15, 0.14, 0.03, "#FFF0C8", id="bulb", unlit=True, solid=False),
        ],
        "lights": [{"id": "desk", "offset": [0, 0.24, 0.16], "color": "#FFE2AC", "intensity": 0.65, "range": 4.4}],
        "interact": make_interact("打开台灯", [
            light_effect("desk"),
            color_effect("bulb", (1, 1, 1, 1), (0.16, 0.16, 0.18, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉台灯", state=1, radius=2.4),
    }
    floor_lamp = {
        "parts": [
            CYL(0, 0.025, 0, 0.34, 0.05, DARK, solid=False),
            CYL(0, 0.75, 0, 0.04, 1.45, CHROME, solid=False),
            CYL(0, 1.48, 0, 0.46, 0.34, "#EED9B5", solid=False),
            CYL(0, 1.36, 0, 0.3, 0.08, "#FFF0C8", id="bulb", unlit=True, solid=False),
        ],
        "lights": [{"id": "floor", "offset": [0, 1.3, 0], "color": "#FFD9A0", "intensity": 0.62, "range": 5.8}],
        "interact": make_interact("打开落地灯", [
            light_effect("floor"),
            color_effect("bulb", (1, 1, 1, 1), (0.16, 0.16, 0.18, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉落地灯", state=1, radius=2.5),
    }
    # 纸灯笼吊灯（茶室用）
    lantern = {
        "parts": [
            B(0, 0.45, 0, 0.02, 0.9, 0.02, DARK, solid=False),
            CYL(0, -0.08, 0, 0.44, 0.36, "#F4D9A6", id="bulb", unlit=True, solid=False, seg=14),
            CYL(0, 0.11, 0, 0.3, 0.04, DARK, solid=False),
            CYL(0, -0.27, 0, 0.3, 0.04, DARK, solid=False),
        ],
        "lights": [{"id": "main", "offset": [0, -0.32, 0], "color": "#FFCF8C", "intensity": 0.85, "range": 8.2}],
        "interact": make_interact("点亮纸灯笼", [
            light_effect("main"),
            color_effect("bulb", (1, 0.95, 0.85, 1), (0.3, 0.26, 0.2, 1)),
            sound_effect("click.wav"),
        ], prompt_off="吹熄纸灯笼", state=1, radius=3.0),
    }
    # 吊扇：扇叶组 id="blades" 旋转 spin，附带顶灯可另配
    fan = {
        "parts": [
            CYL(0, 0.18, 0, 0.24, 0.12, "#D8D4CC", solid=False),
            CYL(0, -0.05, 0, 0.05, 0.42, CHROME, solid=False),
            CYL(0, -0.24, 0, 0.26, 0.12, "#C9B48C", id="blades", solid=False),
            *[B(0, -0.24, 0, 1.24, 0.025, 0.18, OAK, id="blades", yaw=a, solid=False) for a in (0, 45, 90, 135)],
        ],
        "interact": make_interact("打开吊扇", [
            {"type": "spin", "target": "blades", "angleOn": 320},
            sound_effect("click.wav"),
        ], prompt_off="关掉吊扇", state=0, radius=3.2),
    }
    # 暗房红色安全灯（特殊氛围）
    red_lamp = {
        "parts": [
            B(0, 0.06, 0, 0.24, 0.12, 0.12, DARK, solid=False),
            B(0, -0.02, 0.04, 0.2, 0.12, 0.08, "#FF4B3E", id="bulb", unlit=True, solid=False),
        ],
        "lights": [{"id": "red", "offset": [0, -0.12, 0.25], "color": "#FF3B2F", "intensity": 0.9, "range": 6.0}],
        "interact": make_interact("打开暗房安全灯", [
            light_effect("red"),
            color_effect("bulb", (1, 1, 1, 1), (0.15, 0.05, 0.05, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉暗房安全灯", state=1, radius=2.8),
    }
    # 星空小夜灯
    night_lamp = {
        "parts": [
            CYL(0, 0.12, 0, 0.26, 0.24, "#3C4C86", solid=False),
            CYL(0, 0.25, 0, 0.2, 0.04, "#A9B8FF", id="bulb", unlit=True, solid=False),
        ],
        "lights": [{"id": "star", "offset": [0, 0.4, 0], "color": "#7E93FF", "intensity": 0.95, "range": 6.5}],
        "interact": make_interact("打开星空夜灯", [
            light_effect("star"),
            color_effect("bulb", (1, 1, 1, 1), (0.18, 0.2, 0.28, 1)),
            sound_effect("chime.wav"),
        ], prompt_off="关掉星空夜灯", state=1, radius=2.6),
    }
    # 小太阳电暖气（顶楼观星/冬夜）
    heater = {
        "parts": [
            B(0, 0.26, 0, 0.62, 0.5, 0.24, "#E6E2D8", solid=True),
            B(0, 0.26, 0.125, 0.52, 0.38, 0.015, DARK, solid=False),
            *[B(x, 0.26, 0.14, 0.025, 0.32, 0.012, "#FF7A2E", id="wire", unlit=True, solid=False) for x in (-0.18, -0.06, 0.06, 0.18)],
        ],
        "lights": [{"id": "warm", "offset": [0, 0.3, 0.55], "color": "#FF8A3D", "intensity": 0.85, "range": 4.5}],
        "interact": make_interact("打开电暖气", [
            light_effect("warm"),
            color_effect("wire", (1, 1, 1, 1), (0.14, 0.12, 0.12, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉电暖气", state=1, radius=2.2),
    }
    return P([
        ("lamp_ceiling_round", ceil_round),
        ("lamp_pendant", ceil_pendant),
        ("lamp_desk", desk_lamp),
        ("lamp_floor", floor_lamp),
        ("lamp_lantern", lantern),
        ("fan_ceiling", fan),
        ("lamp_darkroom_red", red_lamp),
        ("lamp_starry_night", night_lamp),
        ("heater_electric", heater),
    ])


if __name__ == "__main__":
    pass


# =====================================================================
# 2) 床、桌椅、沙发、柜架（多零件组合 + 真实挡人碰撞盒）
# =====================================================================

def make_bed(name, w, l, blanket, wood=OAK, pillow="#F5F1E8", accent=None):
    parts = [
        # 床架四框（视觉）+ 床垫（唯一实心碰撞盒，顶高 0.49m 挡人并可跳上）
        B(0, 0.14, 0, w, 0.22, l, wood, solid=False),
        B(0, 0.38, 0, w - 0.06, 0.22, l - 0.06, "#F2EFE6", solid=True),
        B(0, 0.60, -l * 0.5 + 0.05, w, 0.98, 0.09, wood, solid=False),
        B(0, 0.505, l * 0.13, w - 0.02, 0.05, l * 0.66, blanket, solid=False),
        B(0, 0.53, -l * 0.5 + 0.34, w * 0.36 if w > 1.3 else w * 0.68, 0.09, 0.46, pillow, solid=False),
    ]
    if w > 1.3:
        parts.append(B(w * 0.25, 0.535, -l * 0.5 + 0.34, w * 0.34, 0.09, 0.46, pillow, solid=False))
    parts.append(B(0, 0.54, l * 0.44, w + 0.02, 0.07, 0.22, accent or wood, solid=False))
    return (name, {"parts": parts})


def make_table(name, w, d, h, col=OAK, solid_top=True):
    parts = [B(0, h - 0.025, 0, w, 0.05, d, col, solid=solid_top)]
    for sx in (-1, 1):
        for sz in (-1, 1):
            parts.append(B(sx * (w * 0.5 - 0.06), (h - 0.05) * 0.5, sz * (d * 0.5 - 0.06), 0.07, h - 0.05, 0.07, WALNUT if col == OAK else col, solid=False))
    if solid_top and w >= 1.2:
        parts.append(B(0, h - 0.11, 0, w - 0.16, 0.12, 0.04, col, solid=False))
    return (name, {"parts": parts})


def make_chair(name, col=OAK, cushion=None, arms=False):
    parts = [
        B(0, 0.45, 0, 0.46, 0.05, 0.46, col, solid=True),
        B(0, 0.77, -0.205, 0.44, 0.58, 0.05, col, solid=False),
    ]
    for sx in (-1, 1):
        for sz in (-1, 1):
            parts.append(B(sx * 0.19, 0.215, sz * 0.19, 0.045, 0.43, 0.045, col, solid=False))
    if cushion:
        parts.append(B(0, 0.49, 0.01, 0.40, 0.035, 0.40, cushion, solid=False))
    if arms:
        for sx in (-1, 1):
            parts.append(B(sx * 0.23, 0.64, 0.0, 0.05, 0.05, 0.42, col, solid=False))
            parts.append(B(sx * 0.23, 0.55, 0.17, 0.04, 0.18, 0.04, col, solid=False))
    return (name, {"parts": parts})


def make_sofa(name, w, col, pillow_cols):
    d = 0.88
    parts = [
        B(0, 0.22, 0, w, 0.44, d, col, solid=True),  # 座箱顶 0.44 挡人且可坐/跳
        B(0, 0.72, -d * 0.5 + 0.11, w, 0.58, 0.22, col, solid=False),
        B(0, 0.46, 0.06, w - 0.36, 0.08, d - 0.26, "#FFFFFF", solid=False) if False else
        B(0, 0.47, 0.06, w - 0.34, 0.07, d - 0.24, col, solid=False),
        B(0, 0.98, -d * 0.5 + 0.12, w - 0.1, 0.07, 0.18, col, solid=False),
    ]
    for sx in (-1, 1):
        parts.append(B(sx * (w * 0.5 - 0.09), 0.58, 0.02, 0.18, 0.30, d - 0.08, col, solid=False))
        parts.append(B(sx * (w * 0.5 - 0.08), 0.02, -d * 0.5 + 0.1, 0.06, 0.04, 0.06, DARK, solid=False))
    n = max(2, int(w / 0.75))
    for i in range(n):
        xx = -w * 0.5 + 0.34 + i * ((w - 0.68) / max(1, n - 1)) if n > 1 else 0
        parts.append(B(xx, 0.68, -d * 0.5 + 0.26, 0.42, 0.38, 0.14, pillow_cols[i % len(pillow_cols)], yaw=(i % 2 - 0.5) * 10, solid=False))
    return (name, {"parts": parts})


def make_bookshelf(name, w, h, d, seed):
    rng = random.Random(seed)
    parts = [
        B(-w * 0.5 + 0.02, h * 0.5, 0, 0.04, h, d, OAK, solid=False),
        B(w * 0.5 - 0.02, h * 0.5, 0, 0.04, h, d, OAK, solid=False),
        B(0, h * 0.5, -d * 0.5 + 0.015, w, h, 0.03, WALNUT, solid=False),
        B(0, h - 0.02, 0, w, 0.04, d, OAK, solid=False),
        # 下柜门（实心碰撞盒挡人）
        B(0, 0.21, 0, w - 0.05, 0.42, d - 0.04, WALNUT, solid=True),
        B(-w * 0.22, 0.22, d * 0.5 - 0.015, w * 0.42, 0.36, 0.02, OAK, solid=False),
        B(w * 0.22, 0.22, d * 0.5 - 0.015, w * 0.42, 0.36, 0.02, OAK, solid=False),
    ]
    # 柜门下沿到 0.42，再加一层书立挡板把整体碰撞高度抬到 0.46 以上（已在上方 solid box 覆盖到 0.42，需 >0.37 已足够挡人）
    rows = 4
    zStart = 0.44
    shelfH = (h - 0.46) / rows
    for r in range(rows):
        yy = zStart + r * shelfH
        parts.append(B(0, yy, 0, w - 0.06, 0.03, d - 0.03, OAK, solid=False))
        x = -w * 0.5 + 0.06
        right = w * 0.5 - 0.08
        while x < right - 0.06:
            if rng.random() < 0.12 and x < right - 0.26:
                # 横放书堆或小摆件空档
                bw = rng.uniform(0.18, 0.26)
                for k in range(3):
                    parts.append(B(x + bw * 0.5, yy + 0.03 + k * 0.038, 0.0, bw, 0.034, 0.22, PALETTE_BOOKS[rng.randrange(len(PALETTE_BOOKS))], solid=False))
                x += bw + 0.03
            else:
                bw = rng.uniform(0.028, 0.058)
                bh = rng.uniform(shelfH * 0.55, shelfH * 0.84)
                parts.append(B(x + bw * 0.5, yy + 0.015 + bh * 0.5, 0.01, bw * 0.92, bh, d * 0.68, PALETTE_BOOKS[rng.randrange(len(PALETTE_BOOKS))], solid=False))
                x += bw + 0.004
    return (name, {"parts": parts})


def make_wardrobe(name, w, h, d, col=OAK, clothes=None):
    # 衣柜外壳（无背板封死视线问题：用背板+侧板+顶底板拼装，开门能看到里面挂的衣服和层板）
    parts = [
        B(0, h * 0.5, -d * 0.5 + 0.02, w, h, 0.04, WALNUT, solid=False),
        B(-w * 0.5 + 0.025, h * 0.5, 0, 0.05, h, d, col, solid=False),
        B(w * 0.5 - 0.025, h * 0.5, 0, 0.05, h, d, col, solid=False),
        B(0, h - 0.03, 0, w, 0.06, d, col, solid=False),
        B(0, 0.03, 0, w, 0.06, d, col, solid=False),
        B(0, 0.48, 0, w - 0.1, 0.04, d - 0.06, col, solid=False),
        # 内部碰撞底座（兼作衣柜底柜屉面，顶高 0.46 挡人且不穿模内部视线）
        B(0, 0.24, -0.02, w - 0.12, 0.46, d - 0.12, col, solid=True),
        B(0, 1.72, 0, w - 0.12, 0.035, d - 0.08, col, solid=False),  # 顶隔板
        B(0, 1.64, 0, w - 0.16, 0.025, 0.025, CHROME, solid=False),   # 挂衣杆
    ]
    cloths = clothes or ["#4C6FA8", "#C85B4E", "#E5C07B", "#7BA37B", "#8C6BA8", "#EAE2D2"]
    for i, c in enumerate(cloths):
        xx = -w * 0.5 + 0.22 + i * ((w - 0.44) / max(1, len(cloths) - 1))
        parts.append(B(xx, 1.22, 0, 0.13, 0.78, 0.42, c, solid=False))
        parts.append(B(xx, 1.58, 0, 0.04, 0.06, 0.06, CHROME, solid=False))
    # 左右对开门（铰链在外侧边缘，门扇向 -X / +X 内伸）
    zc = d * 0.5 - 0.03
    for tag, px, sgn in (("doorL", -w * 0.5 + 0.015, 1), ("doorR", w * 0.5 - 0.015, -1)):
        piv = [px, 0.0, zc]
        cx = px + sgn * (w * 0.25 - 0.015)
        parts.append(B(cx, h * 0.5, zc, w * 0.5 - 0.03, h - 0.06, 0.045, col, id=tag, pivot=piv, solid=False))
        parts.append(B(cx, h * 0.68, zc + 0.026, w * 0.34, h * 0.32, 0.012, "#D9C3A0" if col == OAK else "#D6D2C8", id=tag, pivot=piv, solid=False))
        parts.append(B(px + sgn * (w * 0.5 - 0.13), 1.05, zc + 0.05, 0.035, 0.26, 0.04, CHROME, id=tag, pivot=piv, solid=False))
    return (name, {
        "parts": parts,
        "interact": make_interact("打开衣柜", [
            {"type": "rotate", "target": "doorL", "angleOn": -105, "angleOff": 0},
            {"type": "rotate", "target": "doorR", "angleOn": 105, "angleOff": 0},
            sound_effect("door_open.wav", off_file="door_close.wav"),
        ], prompt_off="合上衣柜", state=0, radius=2.6),
    })


def make_drawer_unit(name, w, h, d, drawers=3, col=OAK):
    # 抽屉柜：外壳 + N 个独立抽屉（抽盒+面板+拉手），move 沿 +Z 拉出
    parts = [
        B(0, h * 0.5, -d * 0.5 + 0.02, w, h, 0.04, col, solid=False),
        B(-w * 0.5 + 0.025, h * 0.5, 0, 0.05, h, d, col, solid=False),
        B(w * 0.5 - 0.025, h * 0.5, 0, 0.05, h, d, col, solid=False),
        B(0, h - 0.025, 0, w + 0.03, 0.05, d + 0.03, col, solid=False),
        # 下部实心屉框挡人（不占视觉前脸，抽屉关合时齐平）
        B(0, 0.24, -0.05, w - 0.1, 0.48, d * 0.5, col, solid=True),
    ]
    gap = 0.012
    dh = (h - 0.08) / drawers
    effects = []
    for i in range(drawers):
        tag = "drawer" + str(i + 1)
        yc = 0.05 + (i + 0.5) * dh
        zc = d * 0.5 - 0.02
        piv = [0.0, yc, zc]
        # 面板中心 (0, yc, zc)，抽盒向 pivot 后方（-Z）延伸
        parts.append(B(0, yc, zc, w - 0.06, dh - gap * 2, 0.04, col, id=tag, pivot=piv, solid=False))
        parts.append(B(0, yc - dh * 0.3, zc - 0.20, w - 0.14, 0.03, 0.36, BIRCH, id=tag, pivot=piv, solid=False))
        for sx in (-1, 1):
            parts.append(B(sx * (w * 0.5 - 0.08), yc - dh * 0.1, zc - 0.20, 0.025, dh * 0.42, 0.36, BIRCH, id=tag, pivot=piv, solid=False))
        parts.append(B(0, yc, zc + 0.045, min(0.24, w * 0.3), 0.03, 0.05, CHROME, id=tag, pivot=piv, solid=False))
        effects.append({"type": "move", "target": tag, "toOn": [0, 0, 0.26 + i * 0.06], "toOff": [0, 0, 0]})
    effects.append(sound_effect("door_open.wav", off_file="door_close.wav"))
    return (name, {
        "parts": parts,
        "interact": make_interact("拉开抽屉", effects, prompt_off="推回抽屉", state=0, radius=2.4),
    })


def build_core_furniture():
    defs = [
        make_bed("bed_single_blue", 1.05, 2.05, "#5B84B8", OAK, accent="#E8B54B"),
        make_bed("bed_single_green", 1.05, 2.05, "#7CA982", OAK, accent="#F1E3C3"),
        make_bed("bed_double_rose", 1.55, 2.1, "#C96F6B", WALNUT, accent="#F2D7C2"),
        make_bed("bed_double_amber", 1.55, 2.1, "#D6A148", WALNUT, accent="#5A6B52"),
        make_bed("bed_patchwork", 1.55, 2.1, "#B85D7B", OAK, accent="#5BA3A0"),
        make_table("table_dining_oak", 1.5, 0.86, 0.75, OAK),
        make_table("table_dining_walnut", 1.6, 0.9, 0.76, WALNUT),
        make_table("table_coffee_low", 1.1, 0.62, 0.46, OAK),
        make_table("table_work_big", 2.2, 1.0, 0.82, WALNUT),
        make_table("table_desk_oak", 1.32, 0.66, 0.75, BIRCH),
        make_table("table_desk_white", 1.36, 0.68, 0.75, WHITE),
        make_table("table_small_side", 0.52, 0.52, 0.56, WALNUT),
        make_chair("chair_wood_oak", OAK),
        make_chair("chair_wood_sage", "#6E9678", "#E9DCC5"),
        make_chair("chair_arm_walnut", WALNUT, "#C96A5B", arms=True),
        make_sofa("sofa_sage_2", 1.75, "#7FA88A", ["#F1D18A", "#D97E6C"]),
        make_sofa("sofa_rust_3", 2.35, "#B96852", ["#F2DFC4", "#5E7F8C", "#E4B45A"]),
        make_sofa("sofa_navy_2", 1.85, "#4B648A", ["#E7B96A", "#D97762"]),
        make_bookshelf("bookshelf_oak_a", 1.45, 1.98, 0.36, 101),
        make_bookshelf("bookshelf_oak_b", 1.25, 1.86, 0.34, 202),
        make_bookshelf("bookshelf_wide_c", 1.65, 1.96, 0.38, 303),
        make_wardrobe("wardrobe_oak", 1.36, 2.0, 0.6, OAK),
        make_wardrobe("wardrobe_white", 1.4, 2.02, 0.6, WHITE, ["#E9B8C4", "#B8D0E8", "#F5E8B8", "#D8C8EE", "#C8E4D8"]),
        make_drawer_unit("drawer_chest_3", 0.86, 0.98, 0.5, 3, OAK),
        make_drawer_unit("drawer_chest_white", 0.95, 0.82, 0.48, 3, WHITE),
        make_drawer_unit("nightstand_drawer", 0.46, 0.56, 0.42, 2, WALNUT),
        make_drawer_unit("nightstand_oak", 0.46, 0.56, 0.42, 2, OAK),
        ("bedside_stool_round", {"parts": [CYL(0, 0.43, 0, 0.36, 0.05, BIRCH, solid=True), CYL(0, 0.2, 0, 0.06, 0.4, WALNUT, solid=False)]}),
    ]
    # 文件柜与开放置物架
    shelf_metal = [B(0, 0.9, 0, 1.3, 0.04, 0.45, METAL, solid=False)]
    for sx in (-1, 1):
        for sz in (-1, 1):
            shelf_metal.append(B(sx * 0.62, 0.95, sz * 0.2, 0.05, 1.9, 0.05, DARK, solid=False))
    for lv in (0.05, 0.5, 0.95, 1.4, 1.85):
        shelf_metal.append(B(0, lv, 0, 1.3, 0.035, 0.45, METAL, solid=(lv < 0.2)))
        # 上两层盒上加实心后挡板让货架整体挡人（用中框实心小盒到 0.55）
    shelf_metal.append(B(0, 0.26, 0, 1.24, 0.52, 0.40, "#7D858E", solid=True))
    for k, c in enumerate(["#B88B5A", "#D1B38A", "#8A6A4B", "#C4A078"]):
        shelf_metal.append(B(-0.42 + k * 0.28, 1.09, 0.0, 0.24, 0.24, 0.32, c, solid=False))
        shelf_metal.append(B(-0.42 + k * 0.28, 1.54, 0.0, 0.24, 0.24, 0.32, PALETTE_CLOTH[k], solid=False))
    defs.append(("shelf_metal_storage", {"parts": shelf_metal}))
    return P(defs)


# =====================================================================
# 3) 电子/家电、厨房卫浴、商店与各类故事道具
# =====================================================================

def build_electronics():
    # 电脑桌套装：桌 + 显示器（仅发光屏为命名组 screen）+ 键盘键帽 + 鼠标 + 主机（静态 RGB）
    desk_pc_parts = []
    tw, td, th = 1.38, 0.68, 0.75
    desk_pc_parts += make_table("_t", tw, td, th, DARK)[1]["parts"]
    # 显示器底座与边框（lit）
    desk_pc_parts += [
        B(0, th + 0.015, -0.1, 0.34, 0.03, 0.22, DARK, solid=False),
        B(0, th + 0.14, -0.14, 0.06, 0.24, 0.04, METAL, solid=False),
        B(0, th + 0.31, -0.14, 0.72, 0.44, 0.04, DARK, solid=False),
        # 发光屏幕面板（独立 id，材质全 unlit）
        B(0, th + 0.31, -0.116, 0.65, 0.37, 0.01, "#6FC4FF", id="screen", unlit=True, solid=False),
        # 屏幕里的代码行色块（放进 screen 组同步变色？不行，unlit 同组颜色 tint 是整体 frag 乘色，加色块会跟着变亮暗——正好）
        *[B(-0.22 + (i % 2) * 0.06, th + 0.42 - i * 0.04, -0.109, 0.30 - (i % 3) * 0.07, 0.018, 0.004, "#E9F6FF", id="screen", unlit=True, solid=False) for i in range(6)],
        # 键盘与彩色键帽行
        B(-0.06, th + 0.012, 0.16, 0.46, 0.024, 0.16, "#30353E", solid=False),
        *[B(-0.25 + k * 0.036, th + 0.028, 0.12 + r * 0.034, 0.03, 0.01, 0.028, "#D8D4CC" if (k + r) % 7 else "#F28C52", solid=False) for r in range(3) for k in range(12)],
        B(0.27, th + 0.014, 0.16, 0.07, 0.028, 0.12, "#3A414C", solid=False),
        # RGB 主机箱
        B(0.56, th + 0.24, -0.12, 0.22, 0.48, 0.44, "#232730", solid=False),
        B(0.56, th + 0.38, 0.105, 0.16, 0.05, 0.01, "#63F2C8", unlit=True, solid=False),
        B(0.56, th + 0.22, 0.105, 0.16, 0.05, 0.01, "#B46BFF", unlit=True, solid=False),
    ]
    desk_pc = {
        "parts": desk_pc_parts,
        "interact": make_interact("打开工作站电脑", [
            light_effect("pc"),
            color_effect("screen", (1, 1, 1, 1), (0.06, 0.07, 0.1, 1)),
            sound_effect("click.wav", text=None),
        ], prompt_off="关闭工作站电脑", state=1, radius=2.5),
        "lights": [{"id": "pc", "offset": [0, 1.05, 0.25], "color": "#7EC8FF", "intensity": 0.55, "range": 3.5}],
    }

    # 复古游戏 CRT 电视 + 木电视柜
    crt_parts = [
        B(0, 0.24, 0, 1.32, 0.48, 0.52, WALNUT, solid=True),
        B(0, 0.44, 0.265, 1.2, 0.06, 0.02, OAK, solid=False),
        # CRT 厚机壳
        B(0, 0.86, -0.04, 0.86, 0.68, 0.62, "#B8AD97", solid=False),
        B(-0.06, 0.88, 0.275, 0.68, 0.52, 0.02, DARK, solid=False),
        B(-0.06, 0.88, 0.29, 0.60, 0.44, 0.01, "#5DE2D6", id="screen", unlit=True, solid=False),
        # 像素游戏机画面角色
        B(-0.12, 0.82, 0.298, 0.09, 0.11, 0.006, "#FF5964", id="screen", unlit=True, solid=False),
        B(0.1, 0.74, 0.298, 0.16, 0.04, 0.006, "#FFF27D", id="screen", unlit=True, solid=False),
        # 旋钮按钮
        B(0.32, 0.96, 0.28, 0.06, 0.06, 0.03, CHROME, solid=False),
        B(0.32, 0.84, 0.28, 0.06, 0.06, 0.03, CHROME, solid=False),
        # 游戏机主机与手柄
        B(-0.35, 0.52, 0.05, 0.34, 0.07, 0.26, "#8C939E", solid=False),
        B(0.28, 0.50, 0.12, 0.16, 0.05, 0.10, "#E14B4B", solid=False),
    ]
    crt_tv = {
        "parts": crt_parts,
        "interact": make_interact("打开老式电视", [
            light_effect("tv"),
            color_effect("screen", (1, 1, 1, 1), (0.08, 0.09, 0.11, 1)),
            sound_effect("chime.wav"),
        ], prompt_off="关闭老式电视", state=0, radius=2.6),
        "lights": [{"id": "tv", "offset": [-0.06, 0.9, 0.75], "color": "#5DE2D6", "intensity": 0.85, "range": 4.6}],
    }

    # 大屏平板电视 + 双抽屉电视柜（抽屉可拉）
    flat_tv = {
        "parts": [
            B(0, 0.24, 0, 1.8, 0.44, 0.46, OAK, solid=True),
            B(-0.44, 0.24, 0.235, 0.82, 0.36, 0.02, BIRCH, id="drawer1", pivot=[-0.44, 0.24, 0.235], solid=False),
            B(0.44, 0.24, 0.235, 0.82, 0.36, 0.02, BIRCH, id="drawer2", pivot=[0.44, 0.24, 0.235], solid=False),
            B(0, 0.54, -0.05, 0.5, 0.16, 0.05, DARK, solid=False),
            B(0, 1.08, -0.05, 1.52, 0.86, 0.06, DARK, solid=False),
            B(0, 1.08, -0.016, 1.44, 0.78, 0.01, "#9B7BFF", id="screen", unlit=True, solid=False),
            B(-0.25, 1.0, -0.008, 0.5, 0.36, 0.004, "#FF7B9C", id="screen", unlit=True, solid=False),
            B(0.32, 1.22, -0.008, 0.42, 0.22, 0.004, "#7CE8FF", id="screen", unlit=True, solid=False),
        ],
        "interact": make_interact("打开投影电视", [
            light_effect("tv"),
            color_effect("screen", (1, 1, 1, 1), (0.08, 0.08, 0.12, 1)),
            sound_effect("chime.wav"),
        ], prompt_off="关闭投影电视", state=0, radius=2.6),
        "lights": [{"id": "tv", "offset": [0, 1.05, 0.85], "color": "#B59CFF", "intensity": 0.9, "range": 5.0}],
    }
    # 修一下 drawer1/drawer2 同 pivot 问题：面板中心与 pivot 各自一致即可（上面 cx 与 pivot.x 相等，y 相等，z 相等 -> OK！）

    # 老式收音机（播放 Lo-Fi 循环）
    radio = {
        "parts": [
            B(0, 0.15, 0, 0.56, 0.3, 0.22, WALNUT, solid=False),
            B(-0.09, 0.14, 0.112, 0.28, 0.2, 0.01, "#C7A878", solid=False),
            *[B(-0.09 + (k - 3) * 0.038, 0.14, 0.12, 0.012, 0.18, 0.006, WALNUT, solid=False) for k in range(7)],
            B(0.17, 0.21, 0.112, 0.15, 0.055, 0.01, "#FFCC66", id="dial", unlit=True, solid=False),
            CYL(0.14, 0.11, 0.125, 0.055, 0.03, CHROME, solid=False),
            CYL(0.21, 0.11, 0.125, 0.055, 0.03, CHROME, solid=False),
            B(0.14, 0.11, 0.145, 0.045, 0.045, 0.01, CHROME, yaw=90, solid=False),
        ],
        "interact": make_interact("打开收音机", [
            {"type": "music", "music": "radio.wav"},
            color_effect("dial", (1, 1, 1, 1), (0.25, 0.22, 0.16, 1)),
        ], prompt_off="关掉收音机", state=0, radius=2.8),
    }
    # 黑胶唱机
    turntable = {
        "parts": [
            B(0, 0.045, 0, 0.52, 0.09, 0.4, WALNUT, solid=False),
            CYL(-0.04, 0.105, 0, 0.34, 0.03, "#C8CCD2", solid=False),
            CYL(-0.04, 0.126, 0, 0.31, 0.012, "#16181D", solid=False),
            CYL(-0.04, 0.133, 0, 0.10, 0.008, "#E85D75", solid=False),
            B(0.18, 0.14, -0.12, 0.03, 0.08, 0.03, CHROME, solid=False),
            B(0.13, 0.17, -0.04, 0.02, 0.02, 0.22, CHROME, yaw=22, solid=False),
        ],
        "interact": make_interact("播放黑胶唱片", [
            {"type": "music", "music": "radio.wav"},
            {"type": "sound", "sound": "chime.wav", "text": "针尖落下，暖呼呼的爵士旋律填满了房间。"},
        ], prompt_off="停下黑胶唱片", state=0, radius=2.4),
    }
    # 立式钢琴：琴身（底框实心挡人）+ 黑白琴键 + 琴谱
    piano_parts = [
        B(0, 0.55, -0.04, 1.48, 1.1, 0.58, DARK, solid=True),   # 实心主体碰撞盒
        B(0, 1.34, -0.08, 1.52, 0.48, 0.5, "#23262E", solid=False),
        B(0, 1.59, -0.06, 1.56, 0.05, 0.56, "#3B2F2A", solid=False),
        B(0, 0.76, 0.24, 1.36, 0.04, 0.16, WHITE, solid=False),
    ]
    for k in range(28):
        xx = -0.63 + k * 0.047
        piano_parts.append(B(xx, 0.79, 0.26, 0.042, 0.02, 0.13, "#FAF8F0", solid=False))
        if k % 7 not in (2, 6) and k < 27:
            piano_parts.append(B(xx + 0.023, 0.81, 0.225, 0.026, 0.028, 0.075, BLACK, solid=False))
    piano_parts += [
        B(0, 1.12, 0.19, 0.62, 0.34, 0.03, "#8A5B3B", solid=False),
        B(0, 1.14, 0.21, 0.52, 0.28, 0.012, "#FAF4DF", solid=False),
        B(-0.12, 1.14, 0.218, 0.02, 0.22, 0.004, "#3B332C", solid=False),
        B(0.12, 1.14, 0.218, 0.02, 0.22, 0.004, "#3B332C", solid=False),
        B(0, 0.08, 0.22, 0.42, 0.16, 0.22, DARK, solid=False),
        B(-0.08, 0.06, 0.32, 0.05, 0.04, 0.12, "#D8B45C", solid=False),
        B(0.08, 0.06, 0.32, 0.05, 0.04, 0.12, "#D8B45C", solid=False),
    ]
    piano = {
        "parts": piano_parts,
        "interact": make_interact("弹一段钢琴", [
            sound_effect("piano.wav", text="♪ C-E-G-C 和弦在指尖散开——琴凳上留着一张写了一半的琴谱。"),
        ], state=0, radius=2.5),
    }
    # 电子合成器（桌面/琴架）
    synth = {
        "parts": [
            B(0, 0.06, 0, 1.12, 0.12, 0.36, "#2B303A", solid=False),
            *[B(-0.48 + k * 0.043, 0.13, 0.08, 0.037, 0.02, 0.18, WHITE, solid=False) for k in range(23)],
            *[B(-0.46 + k * 0.043, 0.145, 0.035, 0.022, 0.024, 0.1, BLACK, solid=False) for k in range(22) if k % 7 not in (2, 6)],
            B(0, 0.125, -0.1, 0.44, 0.015, 0.09, "#5CF2B8", unlit=True, solid=False),
            *[B(-0.42 + k * 0.09, 0.13, -0.1, 0.035, 0.025, 0.035, CHROME, solid=False) for k in range(9)],
        ],
        "interact": make_interact("弹一段合成器", [
            sound_effect("piano.wav", text="♪ 合成器响起清亮的琶音——耳机里循环了整晚的旋律原来在这里。"),
        ], state=0, radius=2.2),
    }
    # 常开故障插排：独立非碰撞小预制体，粒子发射器由 CityApplication 按实例绑定。
    # 局部 +Z 是插孔正面；火花原点取 (0, 0.16, 0.16)，位于外壳之外。
    sparking_strip_parts = [
        B(0, 0.075, 0, 0.64, 0.15, 0.10, "#C9C5B8", solid=False),
        B(0, 0.075, 0.055, 0.58, 0.115, 0.012, "#EEE9D9", solid=False),
    ]
    for x in (-0.19, 0.0):
        sparking_strip_parts += [
            B(x - 0.026, 0.078, 0.064, 0.014, 0.052, 0.008, BLACK, solid=False),
            B(x + 0.026, 0.078, 0.064, 0.014, 0.052, 0.008, BLACK, solid=False),
            B(x, 0.035, 0.064, 0.035, 0.012, 0.008, BLACK, solid=False),
        ]
    sparking_strip_parts += [
        B(0.23, 0.075, 0.066, 0.075, 0.065, 0.014, "#FF6048", unlit=True, solid=False),
        B(-0.39, 0.055, -0.01, 0.18, 0.035, 0.035, DARK, solid=False),
        B(-0.47, -0.16, -0.01, 0.035, 0.42, 0.035, DARK, solid=False),
        B(-0.11, 0.145, 0.075, 0.055, 0.018, 0.018, "#FFF0A8", unlit=True, solid=False),
    ]
    sparking_strip = {
        "parts": sparking_strip_parts,
        "lights": [{"id": "arc", "offset": [0, 0.18, 0.16], "color": "#FFB45C", "intensity": 0.35, "range": 1.8}],
    }
    return P([
        ("desk_pc_setup", desk_pc),
        ("tv_crt_retro", crt_tv),
        ("tv_flat_console", flat_tv),
        ("radio_vintage", radio),
        ("turntable_vinyl", turntable),
        ("piano_upright", piano),
        ("synth_keyboard", synth),
        ("power_strip_sparking", sparking_strip),
    ])


def build_kitchen_shop_bath():
    # 双门冰箱：内部可见层架与食物 + 可开合门 + 开门亮冷光
    fw, fh, fd = 0.82, 1.88, 0.74
    fparts = [
        B(0, fh * 0.5, -fd * 0.5 + 0.03, fw, fh, 0.06, "#D7DDE2", solid=False),
        B(-fw * 0.5 + 0.035, fh * 0.5, 0, 0.07, fh, fd, WHITE, solid=False),
        B(fw * 0.5 - 0.035, fh * 0.5, 0, 0.07, fh, fd, WHITE, solid=False),
        B(0, fh - 0.04, 0, fw, 0.08, fd, WHITE, solid=False),
        B(0, 0.06, 0, fw, 0.12, fd, WHITE, solid=False),
        # 内腔层板与食物
        *[B(0, yy, -0.02, fw - 0.14, 0.025, fd - 0.14, "#EAF4FA", solid=False) for yy in (0.55, 0.92, 1.28, 1.55)],
        # 底柜碰撞芯（高度 0.46 挡人，藏在底层抽屉位置）
        B(0, 0.25, -0.04, fw - 0.14, 0.5, fd - 0.2, "#DCE7EE", solid=True),
    ]
    rng = random.Random(77)
    food_cols = ["#F4F1E6", "#E86A5A", "#F5C14E", "#6BB8E8", "#7FCB7E", "#D48BE8"]
    for lv, yy in enumerate((0.58, 0.95, 1.31, 1.58)):
        for k in range(4):
            xx = -0.24 + k * 0.16
            hh = rng.uniform(0.12, 0.2)
            fparts.append(B(xx, yy + hh * 0.5, 0.0, 0.11, hh, 0.14, food_cols[(lv + k) % len(food_cols)], solid=False))
    # 门在铰链 x=-fw/2 左侧，向右沿 +X 伸，外摆 +Z
    pivF = [-fw * 0.5 + 0.02, 0.0, fd * 0.5 - 0.02]
    zc = pivF[2]
    fparts += [
        B(0.02, fh * 0.5, zc, fw - 0.04, fh - 0.05, 0.07, WHITE, id="door", pivot=pivF, solid=False),
        B(0.14, fh * 0.5, zc - 0.04, fw - 0.2, fh - 0.16, 0.02, "#E8F2F8", id="door", pivot=pivF, solid=False),
        B(fw * 0.5 - 0.1, 1.22, zc + 0.07, 0.035, 0.44, 0.04, CHROME, id="door", pivot=pivF, solid=False),
        # 冰箱贴与小照片
        B(-0.02, 1.42, zc + 0.04, 0.12, 0.14, 0.01, "#F7E9B8", id="door", pivot=pivF, solid=False),
        B(0.2, 1.2, zc + 0.04, 0.09, 0.09, 0.01, "#E86A6A", id="door", pivot=pivF, solid=False),
    ]
    fridge = {
        "parts": fparts,
        "lights": [{"id": "cold", "offset": [0, 1.5, 0.1], "color": "#C8EEFF", "intensity": 0.9, "range": 3.2, "on": False}],
        "interact": make_interact("打开冰箱门", [
            {"type": "rotate", "target": "door", "angleOn": -102, "angleOff": 0},
            light_effect("cold"),
            sound_effect("door_open.wav", off_file="door_close.wav"),
        ], prompt_off="关上冰箱门", state=0, radius=2.5),
    }
    # 验证 pivot 一致性：上面 pivot=pivF（pivF[0]=-0.39），门 slab center.x=0.02 是预制体局部坐标 ✓

    stove = {
        "parts": [
            B(0, 0.44, 0, 0.88, 0.88, 0.62, "#D8DCE0", solid=True),
            B(0, 0.38, 0.315, 0.68, 0.48, 0.02, "#22262E", solid=False),
            B(0, 0.68, 0.32, 0.76, 0.08, 0.03, CHROME, solid=False),
            *[CYL(x, 0.90, z, 0.22, 0.02, DARK, solid=False) for x in (-0.2, 0.2) for z in (-0.14, 0.14)],
            *[CYL(x, 0.915, z, 0.14, 0.012, "#FF5B2E", id="fire", unlit=True, solid=False) for x in (-0.2, 0.2) for z in (-0.14, 0.14)],
            # 上面汤锅
            CYL(-0.2, 1.05, -0.14, 0.24, 0.26, "#3B414B", solid=False),
            CYL(-0.2, 1.19, -0.14, 0.26, 0.025, CHROME, solid=False),
        ],
        "lights": [{"id": "burn", "offset": [0, 1.15, 0.1], "color": "#FF7A36", "intensity": 0.65, "range": 3.0}],
        "interact": make_interact("开火煮汤", [
            light_effect("burn"),
            color_effect("fire", (1, 1, 1, 1), (0.1, 0.1, 0.12, 1)),
            sound_effect("click.wav", text="汤锅里咕嘟咕嘟冒出番茄牛腩的香气。"),
        ], prompt_off="关掉炉火", state=0, radius=2.3),
    }
    sink = {
        "parts": [
            B(0, 0.43, 0, 1.0, 0.86, 0.6, "#C9D2D6", solid=True),
            B(0, 0.86, 0, 1.04, 0.04, 0.64, WHITE, solid=False),
            B(0, 0.87, 0.02, 0.56, 0.03, 0.42, "#8FAAB8", solid=False),
            B(0, 1.02, -0.2, 0.05, 0.3, 0.05, CHROME, solid=False),
            B(0, 1.16, -0.12, 0.04, 0.04, 0.18, CHROME, solid=False),
        ]
    }
    # 卫生间组合：马桶 + 浴缸 + 滚筒洗衣机 + 洗手台各自独立小预制体方便摆位
    toilet = {
        "parts": [
            B(0, 0.22, 0.04, 0.4, 0.44, 0.5, WHITE, solid=True),
            CYL(0, 0.45, 0.08, 0.42, 0.05, WHITE, solid=False),
            B(0, 0.62, -0.2, 0.42, 0.46, 0.18, WHITE, solid=False),
            CYL(0.12, 0.86, -0.2, 0.05, 0.03, CHROME, solid=False),
        ]
    }
    bathtub = {
        "parts": [
            B(0, 0.29, -0.38, 1.66, 0.58, 0.08, WHITE, solid=True),
            B(0, 0.29, 0.38, 1.66, 0.58, 0.08, WHITE, solid=True),
            B(-0.79, 0.29, 0, 0.08, 0.58, 0.7, WHITE, solid=False),
            B(0.79, 0.29, 0, 0.08, 0.58, 0.7, WHITE, solid=False),
            B(0, 0.06, 0, 1.5, 0.12, 0.68, "#BFE3EE", solid=False),
            B(0, 0.34, 0, 1.48, 0.04, 0.64, "#8ED0E8", solid=False),
            B(0.7, 0.76, -0.32, 0.06, 0.36, 0.06, CHROME, solid=False),
        ]
    }
    washer = {
        "parts": [
            B(0, 0.43, 0, 0.62, 0.86, 0.6, WHITE, solid=True),
            B(0, 0.43, 0.302, 0.44, 0.44, 0.02, DARK, solid=False),
            B(0, 0.43, 0.316, 0.3, 0.3, 0.01, "#4A6478", solid=False),
            B(-0.18, 0.76, 0.305, 0.14, 0.07, 0.015, "#7FC7FF", unlit=True, solid=False),
        ]
    }
    vanity = {
        "parts": [
            B(0, 0.42, 0, 0.76, 0.84, 0.48, "#8AB6B8", solid=True),
            B(0, 0.85, 0, 0.8, 0.05, 0.52, WHITE, solid=False),
            B(0, 0.87, 0.02, 0.48, 0.03, 0.34, "#B8D4E0", solid=False),
            B(0, 1.35, -0.22, 0.62, 0.72, 0.025, OAK, solid=False),
            B(0, 1.35, -0.205, 0.54, 0.64, 0.01, "#BFE0EA", unlit=True, solid=False),
            B(0.28, 0.94, -0.12, 0.06, 0.14, 0.06, "#4E9ED8", solid=False),
        ]
    }

    # 便利店货架：金属框 + 4 层密集彩色零食盒
    shop_shelf_parts = [
        B(-0.85, 0.9, -0.22, 0.05, 1.8, 0.05, METAL, solid=False),
        B(0.85, 0.9, -0.22, 0.05, 1.8, 0.05, METAL, solid=False),
        B(-0.85, 0.9, 0.22, 0.05, 1.8, 0.05, METAL, solid=False),
        B(0.85, 0.9, 0.22, 0.05, 1.8, 0.05, METAL, solid=False),
        B(0, 0.26, 0, 1.68, 0.52, 0.48, "#4B5866", solid=True),  # 底层挡板/货箱（挡人）
    ]
    pack_cols = ["#F0564B", "#F7C948", "#4CA6E8", "#68C47A", "#B378E8", "#FF8C42", "#F7F0E0"]
    rng = random.Random(2026)
    for lv in range(4):
        yy = 0.52 + lv * 0.32
        shop_shelf_parts.append(B(0, yy, 0, 1.74, 0.03, 0.5, "#DCE2E8", solid=False))
        for side in (-1, 1):
            for k in range(9):
                xx = -0.76 + k * 0.19
                hh = rng.uniform(0.18, 0.25)
                shop_shelf_parts.append(B(xx, yy + 0.015 + hh * 0.5, side * 0.12, 0.15, hh, 0.2, pack_cols[(k + lv + (0 if side > 0 else 3)) % len(pack_cols)], solid=False))
    shop_shelf = {"parts": shop_shelf_parts}

    drink_fridge = {
        "parts": [
            B(0, 1.0, -0.33, 1.06, 2.0, 0.06, "#2D3B48", solid=True),
            B(-0.5, 1.0, 0, 0.08, 2.0, 0.68, "#2D3B48", solid=False),
            B(0.5, 1.0, 0, 0.08, 2.0, 0.68, "#2D3B48", solid=False),
            B(0, 0.06, 0, 1.04, 0.12, 0.68, "#2D3B48", solid=False),
            B(0, 1.95, 0, 1.08, 0.22, 0.7, "#3AE0E8", unlit=True, solid=False),
            B(0, 1.25, 0.08, 0.86, 1.2, 0.2, "#23404E", solid=True),  # 内背货托架（挡人且支撑饮料视觉）
            *[B(0, yy, 0, 0.96, 0.025, 0.62, "#E8F8FF", solid=False) for yy in (0.3, 0.64, 0.98, 1.32, 1.66)],
            *[B(-0.38 + k * 0.125, yy + 0.12, 0.14, 0.09, 0.22, 0.09, pack_cols[k % len(pack_cols)], solid=False) for yy in (0.315, 0.655, 0.995, 1.335) for k in range(7)],
            B(0, 1.0, 0.34, 0.98, 1.68, 0.012, "#BFE9F5", solid=False),
        ]
    }
    # 饮料柜前片玻璃用 unlit 会挡内部，改 lit 浅蓝框？直接去掉前玻璃改为敞开冷柜门洞感
    drink_fridge["parts"][-1] = B(0, 1.82, 0.33, 0.94, 0.03, 0.03, "#BFE9F5", solid=False)

    counter_shop = {
        "parts": [
            B(0, 0.46, 0, 1.9, 0.92, 0.68, "#6E8C7A", solid=True),
            B(0, 0.93, 0, 1.96, 0.04, 0.74, OAK, solid=False),
            # 收银机与钱箱
            B(-0.45, 1.05, -0.05, 0.36, 0.2, 0.32, "#2F353D", solid=False),
            B(-0.45, 1.22, -0.1, 0.32, 0.16, 0.04, "#8CF2C0", unlit=True, solid=False),
            # 扫码枪与小糖架
            B(0.1, 0.98, 0.12, 0.08, 0.08, 0.12, DARK, solid=False),
            B(0.55, 1.12, -0.1, 0.42, 0.36, 0.24, "#D9C6A3", solid=False),
            *[B(0.42 + k * 0.11, 1.14, 0.04, 0.09, 0.14, 0.08, pack_cols[k % 5], solid=False) for k in range(3)],
        ]
    }
    cafe_bar = {
        "parts": [
            B(0, 0.5, 0, 2.4, 1.0, 0.72, WALNUT, solid=True),
            B(0, 1.02, 0, 2.5, 0.05, 0.8, OAK, solid=False),
            B(0, 0.55, 0.37, 2.2, 0.5, 0.02, "#3B2B20", solid=False),
            # 意式咖啡机
            B(-0.6, 1.26, -0.05, 0.68, 0.44, 0.44, CHROME, solid=False),
            B(-0.6, 1.44, 0.17, 0.62, 0.06, 0.03, DARK, solid=False),
            B(-0.74, 1.08, 0.2, 0.05, 0.1, 0.12, DARK, solid=False),
            B(-0.46, 1.08, 0.2, 0.05, 0.1, 0.12, DARK, solid=False),
            *[CYL(-0.75 + k * 0.15, 1.53, -0.05, 0.09, 0.1, WHITE, solid=False) for k in range(4)],
            # 蛋糕玻璃罩展示盒（透明感用浅蓝框 + 蛋糕色块）
            B(0.55, 1.15, 0.02, 0.62, 0.22, 0.36, "#F2D06B", solid=False),
            B(0.55, 1.29, 0.02, 0.64, 0.05, 0.38, "#E887A2", solid=False),
            B(0.55, 1.23, 0.22, 0.68, 0.38, 0.015, "#A8DDE8", solid=False),
        ]
    }
    # 咖啡圆桌（圆台面 solid 顶高 0.74 挡人）+ 吧凳
    cafe_round = {
        "parts": [
            CYL(0, 0.73, 0, 0.82, 0.05, WALNUT, seg=16, solid=True),
            CYL(0, 0.36, 0, 0.08, 0.72, DARK, solid=False),
            CYL(0, 0.02, 0, 0.44, 0.04, DARK, solid=False),
            CYL(-0.14, 0.79, 0.08, 0.09, 0.09, WHITE, solid=False),
            CYL(0.16, 0.78, -0.06, 0.11, 0.06, "#E8B86A", solid=False),
        ]
    }
    bar_stool = {
        "parts": [
            CYL(0, 0.73, 0, 0.36, 0.06, "#B96852", seg=12, solid=True),
            CYL(0, 0.36, 0, 0.05, 0.72, CHROME, solid=False),
            CYL(0, 0.02, 0, 0.32, 0.04, DARK, solid=False),
        ]
    }
    return P([
        ("fridge_double", fridge),
        ("stove_unit", stove),
        ("sink_counter", sink),
        ("bath_toilet", toilet),
        ("bath_tub", bathtub),
        ("bath_washer", washer),
        ("bath_vanity", vanity),
        ("shelf_convenience", shop_shelf),
        ("fridge_drinks", drink_fridge),
        ("counter_cashier", counter_shop),
        ("counter_cafe_bar", cafe_bar),
        ("table_cafe_round", cafe_round),
        ("stool_bar_red", bar_stool),
    ])


# =====================================================================
# 4) 植物、猫咪、手作/音乐/观星/儿童/旅行等故事道具
# =====================================================================

def make_plant(name, pot_col, leaf_cols, height=1.3, style="bush"):
    parts = [
        CYL(0, 0.18, 0, 0.36, 0.36, pot_col, seg=10, solid=True),
        CYL(0, 0.36, 0, 0.33, 0.03, "#4A3628", solid=False),
    ]
    if style == "cactus":
        parts.append(B(0, 0.82, 0, 0.16, 0.86, 0.16, leaf_cols[0], solid=False))
        parts.append(B(0.14, 0.88, 0, 0.14, 0.12, 0.12, leaf_cols[0], solid=False))
        parts.append(B(0.19, 1.0, 0, 0.11, 0.32, 0.12, leaf_cols[1 % len(leaf_cols)], solid=False))
        parts.append(B(-0.13, 0.72, 0, 0.12, 0.12, 0.12, leaf_cols[0], solid=False))
        parts.append(B(-0.18, 0.82, 0, 0.1, 0.26, 0.12, leaf_cols[0], solid=False))
    elif style == "tree":
        parts.append(B(0, 0.72, 0, 0.1, 0.8, 0.1, "#6B4B32", solid=False))
        clusters = [(0, 1.18, 0, 0.68), (0.2, 0.95, 0.14, 0.46), (-0.22, 1.02, -0.12, 0.48), (0, 1.46, 0, 0.44), (0.1, 1.3, -0.2, 0.4)]
        for i, (x, y, z, s) in enumerate(clusters):
            parts.append(B(x, y, z, s, s * 0.78, s, leaf_cols[i % len(leaf_cols)], solid=False))
    elif style == "bonsai":
        parts.append(B(0, 0.52, 0, 0.09, 0.34, 0.09, "#5C4030", yaw=20, solid=False))
        parts.append(B(0.12, 0.7, 0, 0.24, 0.06, 0.06, "#5C4030", solid=False))
        for i, (x, z, s) in enumerate([(-0.16, 0.04, 0.36), (0.18, -0.05, 0.32), (0.02, 0.1, 0.28)]):
            parts.append(B(x, 0.82 + i * 0.06, z, s, 0.16, s, leaf_cols[i % len(leaf_cols)], solid=False))
    else:  # bush 大叶
        for i in range(7):
            a = i * 0.9
            r = 0.13 + (i % 2) * 0.07
            lx, lz = math.cos(a) * r, math.sin(a) * r
            ly = 0.46 + (i % 3) * 0.18 * (height / 1.3)
            parts.append(B(lx * 0.4, ly - 0.06, lz * 0.4, 0.035, 0.22, 0.035, "#4D6B3C", solid=False))
            parts.append(B(lx, ly + 0.05, lz, 0.3, 0.055, 0.2, leaf_cols[i % len(leaf_cols)], yaw=math.degrees(a), solid=False))
    return (name, {"parts": parts})


def build_hobby_story():
    # 熟睡橘猫（可摸）：原地趴着，不需要交互碰撞（solid=False 不挡脚）
    cat_parts = [
        B(0, 0.11, 0, 0.34, 0.18, 0.44, "#E8933E", solid=False),
        B(0, 0.19, 0.16, 0.25, 0.22, 0.22, "#F09C46", solid=False),
        B(-0.08, 0.33, 0.16, 0.07, 0.08, 0.06, "#E8933E", solid=False),
        B(0.08, 0.33, 0.16, 0.07, 0.08, 0.06, "#E8933E", solid=False),
        B(-0.055, 0.2, 0.272, 0.05, 0.012, 0.01, "#3B2A20", solid=False),
        B(0.055, 0.2, 0.272, 0.05, 0.012, 0.01, "#3B2A20", solid=False),
        B(0, 0.17, 0.275, 0.035, 0.025, 0.01, "#D96B6B", solid=False),
        *[B(0, 0.2, -0.12 + k * 0.07, 0.345, 0.012, 0.025, "#C9782B", solid=False) for k in range(4)],
        B(0.2, 0.07, -0.12, 0.12, 0.06, 0.07, "#D98635", solid=False),
        B(0.26, 0.07, -0.03, 0.07, 0.06, 0.14, "#D98635", solid=False),
    ]
    cat_sleep = {
        "parts": cat_parts,
        "interact": make_interact("轻轻摸摸橘猫", [
            sound_effect("chime.wav", text="橘猫“喵”了一声，翻过肚皮发出呼噜呼噜的震动——毛茸茸暖洋洋。"),
        ], state=0, radius=2.0),
    }
    cat_tree_parts = [
        CYL(0, 0.03, 0, 0.62, 0.06, OAK, solid=False),
        CYL(0, 0.78, 0, 0.1, 1.5, "#C7A87B", solid=False),   # 剑麻柱
        B(0, 0.52, 0, 0.56, 0.05, 0.48, "#E4D5B7", solid=False),
        B(0, 1.02, -0.05, 0.48, 0.05, 0.44, "#E4D5B7", solid=False),
        B(0.04, 1.52, 0, 0.62, 0.06, 0.56, "#D8C7A6", solid=True),  # 顶板实心挡柱体中心? 1.52 在 1.68 以下可挡身
        # 猫窝与吊球
        B(-0.1, 1.61, -0.1, 0.32, 0.12, 0.3, "#C96E5B", solid=False),
        B(0.22, 1.2, 0.2, 0.012, 0.3, 0.012, WHITE, solid=False),
        B(0.22, 1.03, 0.2, 0.08, 0.08, 0.08, "#E85D75", solid=False),
        # 底座小碰撞芯挡人不挡外观
        B(0, 0.24, 0, 0.34, 0.48, 0.34, "#C7A87B", solid=True),
    ]
    cat_tree = {"parts": cat_tree_parts}

    # 画架与画布油画
    easel = {
        "parts": [
            B(-0.3, 0.8, -0.02, 0.06, 1.62, 0.06, OAK, yaw=8, solid=False),
            B(0.3, 0.8, -0.02, 0.06, 1.62, 0.06, OAK, yaw=-8, solid=False),
            B(0, 0.72, -0.26, 0.06, 1.46, 0.06, WALNUT, solid=False),
            B(0, 0.72, 0.05, 0.92, 0.06, 0.08, OAK, solid=False),
            B(0, 1.24, 0.04, 0.88, 1.02, 0.035, "#F7F1E3", solid=True),  # 画布中心立板（高度>0.37 挡人）
            # 画中的黄昏街景色块
            B(0, 1.42, 0.062, 0.8, 0.28, 0.01, "#F2A66B", solid=False),
            B(0, 1.14, 0.062, 0.8, 0.28, 0.01, "#6C7FA8", solid=False),
            B(0, 0.9, 0.062, 0.8, 0.2, 0.01, "#4A5568", solid=False),
            B(-0.2, 1.16, 0.07, 0.2, 0.3, 0.012, "#C85A4A", solid=False),
            B(0.22, 1.2, 0.07, 0.24, 0.22, 0.012, "#3D6E7A", solid=False),
            # 颜料盒与调色板
            B(-0.3, 0.76, 0.12, 0.22, 0.02, 0.16, OAK, solid=False),
            B(-0.34, 0.78, 0.13, 0.04, 0.015, 0.04, "#E84848", solid=False),
            B(-0.28, 0.78, 0.13, 0.04, 0.015, 0.04, "#3B88E8", solid=False),
            B(-0.24, 0.78, 0.1, 0.04, 0.015, 0.04, "#F4D03F", solid=False),
            CYL(0.5, 0.06, 0.25, 0.18, 0.12, "#E8E2D0", solid=False),
            CYL(0.5, 0.135, 0.25, 0.15, 0.04, "#D85B48", solid=False),
        ]
    }
    # 漫画原稿桌：大桌面、满桌原稿纸与分镜格、墨水笔、数位板、原稿堆
    manga_desk_parts = make_table("_t", 1.7, 0.86, 0.76, "#D9C29C")[1]["parts"]
    for i in range(5):
        manga_desk_parts.append(B(-0.5 + i * 0.22, 0.768 + (i % 2) * 0.004, 0.05 - (i % 3) * 0.08, 0.2, 0.004, 0.28, "#FCFAF2", yaw=(i - 2) * 6, solid=False))
    for i in range(3):
        manga_desk_parts.append(B(-0.5 + i * 0.22, 0.773, 0.05, 0.012, 0.003, 0.22, DARK, solid=False))
        manga_desk_parts.append(B(-0.5 + i * 0.22, 0.773, 0.05, 0.16, 0.003, 0.012, DARK, solid=False))
    # 数位板与笔
    manga_desk_parts += [
        B(0.48, 0.775, 0.12, 0.38, 0.018, 0.26, "#262B34", solid=False),
        B(0.48, 0.787, 0.12, 0.3, 0.006, 0.2, "#46525E", solid=False),
        B(0.66, 0.79, 0.08, 0.012, 0.012, 0.14, BLACK, yaw=18, solid=False),
        # 墨水小瓶与笔插
        CYL(-0.7, 0.82, -0.22, 0.07, 0.1, "#1C2026", solid=False),
        CYL(0.72, 0.82, -0.22, 0.1, 0.1, "#C9654B", solid=False),
        B(0.71, 0.93, -0.22, 0.01, 0.16, 0.01, BIRCH, solid=False),
        B(0.74, 0.92, -0.2, 0.01, 0.14, 0.01, DARK, solid=False),
        # 右侧码放的原稿堆与漫画书
        B(-0.62, 0.82, -0.24, 0.26, 0.11, 0.34, "#F4EFE2", solid=False),
        B(0.05, 0.80, -0.28, 0.22, 0.08, 0.3, "#D85858", solid=False),
    ]
    manga_desk = {"parts": manga_desk_parts}

    # 望远镜（三脚架 + 斜指上方镜筒用阶梯盒逼近）
    tele_parts = [
        CYL(0, 1.12, 0, 0.12, 0.16, METAL, solid=True),
    ]
    for a in (0, 120, 240):
        rad = math.radians(a)
        for s in range(4):
            rr = 0.08 + s * 0.11
            yy = 1.0 - s * 0.27
            tele_parts.append(B(math.cos(rad) * rr, yy, math.sin(rad) * rr, 0.055, 0.32, 0.055, DARK, solid=False))
    # 镜筒阶梯抬高指向 +Z
    for s in range(5):
        tele_parts.append(B(0, 1.18 + s * 0.07, -0.24 + s * 0.14, 0.15 - s * 0.008, 0.14 - s * 0.006, 0.18, "#E8EEF2" if s % 2 == 0 else "#3B6E8C", solid=False))
    tele_parts.append(B(0, 1.52, 0.48, 0.12, 0.1, 0.14, DARK, solid=False))
    telescope = {
        "parts": tele_parts,
        "interact": make_interact("透过望远镜看星星", [
            sound_effect("chime.wav", text="镜筒里星河清晰得不像话：木星的四颗伽利略卫星排成一条细线。"),
        ], state=0, radius=2.4),
    }
    # 地球仪（可转动底座方位）—— 用方块拼出球形近似 + 大陆色块
    globe = {
        "parts": [
            CYL(0, 0.02, 0, 0.28, 0.04, WALNUT, solid=False),
            B(0, 0.24, -0.1, 0.04, 0.42, 0.04, CHROME, solid=False),
            B(0, 0.46, 0, 0.38, 0.38, 0.38, "#5BA4D9", id="ball", solid=False),
            B(0, 0.46, 0, 0.43, 0.28, 0.28, "#6FB6E8", id="ball", solid=False),
            B(0, 0.46, 0, 0.28, 0.43, 0.28, "#6FB6E8", id="ball", solid=False),
            B(0.12, 0.52, 0.14, 0.16, 0.14, 0.14, "#8CC47B", id="ball", solid=False),
            B(-0.14, 0.4, -0.12, 0.14, 0.16, 0.14, "#8CC47B", id="ball", solid=False),
        ],
        "interact": make_interact("转动地球仪", [
            {"type": "rotate", "target": "ball", "angleOn": 145, "angleOff": 0},
            sound_effect("page.wav", text="地球仪吱呀转动，停在东经 116° 的一片蓝色海岸。"),
        ], state=0, radius=2.0),
    }

    # 木工工作台（台钳 + 半成品木料 + 刨花）
    workbench_parts = make_table("_t", 2.1, 0.95, 0.84, "#B58652")[1]["parts"]
    workbench_parts += [
        B(-0.75, 0.9, 0.44, 0.28, 0.14, 0.16, "#3E5A73", solid=False),  # 台钳
        B(-0.75, 0.82, 0.56, 0.04, 0.04, 0.24, CHROME, solid=False),
        B(0.2, 0.88, -0.05, 0.9, 0.08, 0.28, BIRCH, solid=False),
        B(0.55, 0.98, 0.12, 0.26, 0.12, 0.12, OAK, solid=False),         # 半成品木马身
        B(0.44, 1.06, 0.12, 0.08, 0.18, 0.09, OAK, solid=False),
        B(-0.1, 0.88, 0.25, 0.32, 0.04, 0.14, CHROME, yaw=15, solid=False), # 锯子片
        B(-0.28, 0.89, 0.27, 0.12, 0.07, 0.05, WALNUT, yaw=15, solid=False),
    ]
    for i in range(14):
        workbench_parts.append(B(-0.4 + (i % 5) * 0.16, 0.86, -0.28 + (i // 5) * 0.14, 0.05, 0.012, 0.04, "#E8C98E", yaw=i * 23, solid=False))
    workbench = {"parts": workbench_parts}

    pegboard = [B(0, 0.9, 0, 1.8, 1.2, 0.03, "#B98C5A", solid=False)]
    # 挂在洞洞板上的工具（扳手/锯/锤/尺）
    for i in range(6):
        xx = -0.7 + i * 0.28
        pegboard.append(B(xx, 1.0 + (i % 2) * 0.12, 0.035, 0.045, 0.36, 0.02, CHROME if i % 2 else DARK, solid=False))
        pegboard.append(B(xx, 1.2 + (i % 2) * 0.12, 0.04, 0.1, 0.06, 0.025, CHROME, solid=False))
    pegboard.append(B(0.45, 0.65, 0.04, 0.6, 0.1, 0.02, CHROME, yaw=6, solid=False))
    pegboard = {"parts": pegboard}  # 名字 pegboard_tools 在 P() 中指定

    # 缝纫机与布卷架
    sewing = {
        "parts": [
            *make_table("_t", 1.2, 0.56, 0.74, WHITE)[1]["parts"],
            B(0.05, 0.79, -0.06, 0.56, 0.07, 0.24, "#F4F1EA", solid=False),
            B(0.24, 0.94, -0.1, 0.14, 0.26, 0.2, "#F4F1EA", solid=False),
            B(0.02, 1.04, -0.1, 0.38, 0.08, 0.16, "#F4F1EA", solid=False),
            B(-0.14, 0.9, -0.06, 0.03, 0.22, 0.03, CHROME, solid=False),
            B(0.32, 0.94, -0.22, 0.05, 0.12, 0.03, DARK, solid=False),
            CYL(-0.05, 1.14, -0.1, 0.06, 0.1, "#E86A7B", solid=False),
            B(-0.22, 0.785, 0.08, 0.36, 0.012, 0.24, "#6FB3A8", yaw=8, solid=False),
        ]
    }
    fabric_rack_parts = [
        B(-0.52, 0.8, 0, 0.05, 1.6, 0.42, WALNUT, solid=False),
        B(0.52, 0.8, 0, 0.05, 1.6, 0.42, WALNUT, solid=False),
        B(0, 0.26, 0, 1.08, 0.52, 0.4, WALNUT, solid=True),
    ]
    for lv, yy in enumerate((0.53, 1.0, 1.45)):
        fabric_rack_parts.append(B(0, yy, 0, 1.08, 0.03, 0.42, OAK, solid=False))
        for k in range(6):
            col = PALETTE_CLOTH[(lv * 2 + k) % len(PALETTE_CLOTH)]
            fabric_rack_parts.append(CYL(-0.42 + k * 0.17, yy + 0.21, 0, 0.13, 0.4, col, seg=10, solid=False))
    fabric_rack = {"parts": fabric_rack_parts}

    # 儿童尖顶帐篷与玩具火箭、积木堆、小木马
    tent_parts = []
    # 帐篷用逐级收窄的方框近似尖顶（布面色块 + 正面三角开口深色）
    for lv in range(8):
        t = lv / 8.0
        w = 1.5 * (1.0 - t * 0.88)
        yy = 0.12 + lv * 0.22
        tent_parts.append(B(0, yy, -w * 0.5 + 0.04, w, 0.22, 0.08, "#E86F5A" if lv % 2 else "#F2B84B", solid=False))
        for sx in (-1, 1):
            tent_parts.append(B(sx * (w * 0.5 - 0.04), yy, 0, 0.08, 0.22, w, "#E86F5A" if lv % 2 else "#F2B84B", solid=False))
        # 前面两片帘留出中央门缝
        tent_parts.append(B(-w * 0.34, yy, w * 0.5 - 0.04, w * 0.3, 0.22, 0.08, "#E86F5A" if lv % 2 else "#F2B84B", solid=False))
        tent_parts.append(B(w * 0.34, yy, w * 0.5 - 0.04, w * 0.3, 0.22, 0.08, "#E86F5A" if lv % 2 else "#F2B84B", solid=False))
    tent_parts += [
        B(0, 0.02, 0, 1.45, 0.04, 1.45, "#5A78A8", solid=False),
        CYL(0, 1.95, 0, 0.04, 0.4, OAK, solid=False),
        B(0.09, 2.06, 0, 0.18, 0.12, 0.02, "#FFE066", solid=False),
        B(0, 0.3, 0, 0.5, 0.6, 0.5, "#3A2E3E", solid=True),  # 内部小坐垫碰撞芯（门口仍可绕开/钻不进去，帐篷门侧空）
    ]
    tent = {"parts": tent_parts}
    rocket = {
        "parts": [
            CYL(0, 0.1, 0, 0.4, 0.04, DARK, solid=False),
            B(0, 0.08, 0, 0.46, 0.16, 0.46, "#5B6770", solid=True),
            CYL(0, 0.86, 0, 0.34, 1.3, "#F4F4EE", seg=12, solid=False),
            CYL(0, 1.56, 0, 0.26, 0.18, "#E84C4C", seg=10, solid=False),
            CYL(0, 1.72, 0, 0.14, 0.16, "#E84C4C", seg=8, solid=False),
            B(0, 1.86, 0, 0.05, 0.14, 0.05, "#E84C4C", solid=False),
            CYL(0, 0.98, 0.165, 0.16, 0.04, "#4C8FD8", yaw=90, solid=False),
            *[B(math.cos(math.radians(a)) * 0.2, 0.36, math.sin(math.radians(a)) * 0.2, 0.06, 0.42, 0.16, "#E84C4C", yaw=a, solid=False) for a in (0, 90, 180, 270)],
        ]
    }
    blocks_parts = []
    rng = random.Random(88)
    bcols = ["#E84C4C", "#4C8FE8", "#F2C94C", "#68C47A", "#B57AE8", "#F28C42"]
    for i in range(22):
        xx, zz = rng.uniform(-0.7, 0.7), rng.uniform(-0.65, 0.65)
        col = bcols[i % len(bcols)]
        if i % 3 == 0:
            blocks_parts.append(B(xx, 0.05, zz, 0.16, 0.1, 0.08, col, yaw=rng.randint(0, 90), solid=False))
        elif i % 3 == 1:
            blocks_parts.append(B(xx, 0.06, zz, 0.1, 0.12, 0.1, col, yaw=rng.randint(0, 90), solid=False))
        else:
            blocks_parts.append(B(xx, 0.07, zz, 0.12, 0.14, 0.06, col, yaw=rng.randint(0, 90), solid=False))
    # 拼一座已经搭好的小城堡
    blocks_parts += [
        B(0.0, 0.08, -0.05, 0.36, 0.16, 0.16, "#4C8FE8", solid=False),
        B(-0.2, 0.12, -0.05, 0.14, 0.24, 0.14, "#F2C94C", solid=False),
        B(0.2, 0.12, -0.05, 0.14, 0.24, 0.14, "#F2C94C", solid=False),
        B(0.0, 0.24, -0.05, 0.2, 0.08, 0.14, "#E84C4C", solid=False),
    ]
    blocks = {"parts": blocks_parts}

    # 摊开的行李箱（内有叠好的衣物与相机）
    luggage = {
        "parts": [
            B(0, 0.1, 0, 0.78, 0.2, 0.56, "#5B8C85", solid=True),
            B(0, 0.2, -0.34, 0.78, 0.44, 0.1, "#5B8C85", yaw=0, solid=False),  # 掀开的箱盖斜靠（阶梯盒表示）
            B(0, 0.4, -0.4, 0.78, 0.44, 0.08, "#4A746E", solid=False),
            B(-0.2, 0.22, 0.05, 0.32, 0.08, 0.36, "#E86A5A", solid=False),
            B(0.18, 0.21, 0.08, 0.28, 0.06, 0.32, "#F2D57E", solid=False),
            B(0.18, 0.26, 0.06, 0.24, 0.06, 0.28, "#6E8FD8", solid=False),
            B(0, 0.06, 0.33, 0.24, 0.08, 0.04, DARK, solid=False),
        ],
        "interact": make_interact("翻看摊开的行李箱", [
            sound_effect("page.wav", text="箱子里是叠好的冲锋衣、一本盖满印章的旅行手账，还有半袋没吃完的火车饼干。"),
        ], state=0, radius=2.2),
    }
    # 世界地图墙（像素大陆色块，非碰撞）
    map_parts = [
        B(0, 0.7, 0, 2.3, 1.42, 0.025, "#DCEBF2", solid=False),
        B(0, 0.7, -0.005, 2.38, 1.5, 0.02, WALNUT, solid=False),
        B(0, 0.7, 0.012, 2.26, 1.38, 0.01, "#BFE0EE", solid=False),
    ]
    # 简化大陆像素轮廓（16x10 格）
    land_rows = [
        "................",
        ".##...#####.##..",
        ".####.#######...",
        "..###.######.##.",
        "...##..###...#..",
        "...##..####.....",
        "....#...##......",
        "........#....##.",
        "............###.",
        "................",
    ]
    for r, row in enumerate(land_rows):
        for c, ch in enumerate(row):
            if ch == "#":
                map_parts.append(B(-1.05 + c * 0.14, 1.3 - r * 0.13, 0.022, 0.14, 0.13, 0.006, "#8CC27E", solid=False))
    # 图钉红线与标记
    for x, y in [(-0.3, 0.95), (0.25, 1.1), (0.75, 0.65), (-0.7, 0.8), (0.45, 0.55)]:
        map_parts.append(B(x, y, 0.032, 0.04, 0.04, 0.012, "#E84C4C", solid=False))
    world_map = {"parts": map_parts}

    # 彩纸串灯（非碰撞小彩灯挂在墙上/天花边）
    string_lights = {
        "parts": [B(0, 0, 0, 1.8, 0.012, 0.012, DARK, solid=False)]
            + [B(-0.8 + k * 0.2, -0.09 - (k % 2) * 0.04, 0, 0.055, 0.065, 0.055, ["#FF6B6B", "#FFD93D", "#6BCB77", "#4D96FF", "#C780FA"][k % 5], id="bulbs", unlit=True, solid=False) for k in range(9)]
            + [B(-0.8 + k * 0.2, -0.03, 0, 0.008, 0.06, 0.008, DARK, solid=False) for k in range(9)],
        "lights": [{"id": "warm", "offset": [0, -0.3, 0.4], "color": "#FFB870", "intensity": 0.55, "range": 5.5}],
        "interact": make_interact("打开彩色串灯", [
            light_effect("warm"),
            color_effect("bulbs", (1, 1, 1, 1), (0.2, 0.2, 0.24, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉彩色串灯", state=1, radius=3.2),
    }

    # 霓虹招牌（墙面悬挂）
    neon = {
        "parts": [
            B(0, 0.32, -0.01, 1.2, 0.64, 0.04, "#1B1D28", solid=False),
            B(0, 0.32, 0.018, 1.1, 0.54, 0.02, "#2C2140", solid=False),
            B(0, 0.55, 0.035, 0.96, 0.05, 0.02, "#FF5CB8", id="tube", unlit=True, solid=False),
            B(0, 0.1, 0.035, 0.96, 0.05, 0.02, "#FF5CB8", id="tube", unlit=True, solid=False),
            B(-0.45, 0.32, 0.035, 0.05, 0.5, 0.02, "#5CE8FF", id="tube", unlit=True, solid=False),
            B(0.45, 0.32, 0.035, 0.05, 0.5, 0.02, "#5CE8FF", id="tube", unlit=True, solid=False),
            B(0, 0.32, 0.04, 0.56, 0.16, 0.02, "#FFE66D", id="tube", unlit=True, solid=False),
        ],
        "lights": [{"id": "neon", "offset": [0, 0.3, 0.6], "color": "#FF6BC8", "intensity": 0.95, "range": 6.5}],
        "interact": make_interact("打开霓虹招牌灯", [
            light_effect("neon"),
            color_effect("tube", (1, 1, 1, 1), (0.16, 0.12, 0.22, 1)),
            sound_effect("click.wav"),
        ], prompt_off="关掉霓虹招牌灯", state=1, radius=3.0),
    }

    # 电吉他 + 木吉他 + 音箱 + 架子鼓（方筒低多边形鼓腔）
    guitar = {
        "parts": [
            B(0, 0.03, 0, 0.38, 0.06, 0.32, DARK, solid=False),
            B(0, 0.36, 0, 0.05, 0.68, 0.05, METAL, solid=False),
            # 吉他琴身（双缺角方块拼）与琴颈
            B(0, 0.42, 0.04, 0.38, 0.44, 0.1, "#D94C4C", solid=True),
            B(0, 0.65, 0.04, 0.3, 0.2, 0.09, "#D94C4C", solid=False),
            B(0, 1.05, 0.04, 0.1, 0.68, 0.05, WALNUT, solid=False),
            B(0, 1.43, 0.04, 0.12, 0.14, 0.05, DARK, solid=False),
            B(0, 0.42, 0.1, 0.22, 0.08, 0.015, WHITE, solid=False),
            B(0, 0.56, 0.1, 0.24, 0.04, 0.015, WHITE, solid=False),
        ]
    }
    amp = {
        "parts": [
            B(0, 0.32, 0, 0.66, 0.64, 0.34, "#23262C", solid=True),
            B(0, 0.3, 0.172, 0.56, 0.48, 0.01, "#8E8678", solid=False),
            B(0, 0.58, 0.172, 0.56, 0.08, 0.012, "#C8B89A", solid=False),
            *[CYL(-0.2 + k * 0.1, 0.58, 0.185, 0.035, 0.03, CHROME, solid=False) for k in range(5)],
        ]
    }
    drums = {
        "parts": [
            # 底鼓（竖直圆鼓箱用方筒叠）+ 地鼓 + 军鼓 + 踩镲圆盘
            B(0, 0.32, -0.1, 0.62, 0.64, 0.56, "#C94C4C", solid=True),
            CYL(0, 0.32, 0.19, 0.56, 0.03, "#F5F2EA", seg=12, solid=False),
            CYL(-0.55, 0.42, -0.15, 0.36, 0.42, "#D85A4E", seg=10, solid=False),
            B(-0.55, 0.2, -0.15, 0.04, 0.4, 0.04, CHROME, solid=False),
            CYL(0.58, 0.52, -0.1, 0.34, 0.28, "#D85A4E", seg=10, solid=False),
            B(0.58, 0.26, -0.1, 0.04, 0.52, 0.04, CHROME, solid=False),
            CYL(0, 0.95, 0.22, 0.48, 0.015, "#E8C86B", seg=14, solid=False),
            B(0, 0.55, 0.22, 0.03, 0.8, 0.03, CHROME, solid=False),
            CYL(-0.42, 1.05, -0.35, 0.4, 0.015, "#E8C86B", seg=12, solid=False),
            B(-0.42, 0.6, -0.35, 0.03, 0.9, 0.03, CHROME, solid=False),
        ]
    }
    speaker = {
        "parts": [
            B(0, 0.42, 0, 0.36, 0.84, 0.32, DARK, solid=True),
            CYL(0, 0.28, 0.165, 0.22, 0.02, "#3A3F4A", seg=10, solid=False),
            CYL(0, 0.6, 0.165, 0.12, 0.02, "#3A3F4A", seg=8, solid=False),
        ]
    }

    # 可读的桌面便签本（共用 prefab，实例覆盖 note/noteTitle/prompt）
    desk_note = {
        "parts": [
            B(0, 0.006, 0, 0.28, 0.012, 0.36, "#FBF3D2", solid=False),
            B(0, 0.014, -0.06, 0.2, 0.004, 0.012, "#9C8F7A", solid=False),
            B(-0.02, 0.014, 0.0, 0.18, 0.004, 0.01, "#B5A78F", solid=False),
            B(0.01, 0.014, 0.06, 0.19, 0.004, 0.01, "#B5A78F", solid=False),
        ],
        "interact": make_interact("读桌上的便签", [
            {"type": "note"},
            sound_effect("page.wav"),
        ], note="纸条上的字迹被灯光晒得暖暖的。", note_title="桌上的便签", radius=2.3),
    }
    # 一本书/日记（稍微厚一点带封面）
    book_note = {
        "parts": [
            B(0, 0.024, 0, 0.32, 0.048, 0.42, "#8A4B3B", solid=False),
            B(0, 0.026, 0.008, 0.29, 0.04, 0.4, "#F4EFE0", solid=False),
            B(0, 0.05, 0, 0.32, 0.008, 0.42, "#A65B46", solid=False),
            B(0, 0.055, -0.08, 0.18, 0.003, 0.06, "#F2D38B", solid=False),
        ],
        "interact": make_interact("翻开这本笔记", [
            {"type": "note"},
            sound_effect("page.wav"),
        ], note="扉页上写着一行小字。", note_title="旧笔记", radius=2.3),
    }

    return P([
        *[
            make_plant("plant_fiddle", "#C96F4B", ["#4F8A52", "#3E7543", "#67A362"], 1.5, "tree"),
            make_plant("plant_monstera", "#E8E2D4", ["#3F7F50", "#2E6A40", "#58A065"], 1.25, "bush"),
            make_plant("plant_cactus", "#D88B52", ["#5C9E64", "#74B67A"], 0.9, "cactus"),
            make_plant("plant_bonsai", "#5D6E78", ["#4E8A5A", "#67A66E"], 0.8, "bonsai"),
            make_plant("plant_pink_pot", "#E8A2B4", ["#4F8E58", "#69AC74"], 0.95, "bush"),
        ],
        ("cat_sleeping", cat_sleep),
        ("cat_tree", cat_tree),
        ("easel_oil_painting", easel),
        ("desk_manga_artist", manga_desk),
        ("telescope_tripod", telescope),
        ("globe_table", globe),
        ("workbench_wood", workbench),
        ("pegboard_tools", pegboard),
        ("sewing_machine_table", sewing),
        ("fabric_roll_rack", fabric_rack),
        ("tent_kids_star", tent),
        ("toy_rocket", rocket),
        ("toy_blocks", blocks),
        ("luggage_open", luggage),
        ("wall_world_map", world_map),
        ("string_lights_fest", string_lights),
        ("neon_wall_sign", neon),
        ("guitar_stand_red", guitar),
        ("speaker_amp", amp),
        ("drum_kit_red", drums),
        ("studio_monitor_speaker", speaker),
        ("note_desk_paper", desk_note),
        ("note_book_open", book_note),
    ])


# =====================================================================
# 5) 地毯/软装/杂货补充
# =====================================================================

def make_rug(name, w, d, base_col, border_col, motif_col=None):
    parts = [
        B(0, 0.008, 0, w, 0.016, d, base_col, solid=False),
        # 四边镶边
        B(0, 0.017, -d * 0.5 + 0.06, w, 0.004, 0.1, border_col, solid=False),
        B(0, 0.017, d * 0.5 - 0.06, w, 0.004, 0.1, border_col, solid=False),
        B(-w * 0.5 + 0.06, 0.017, 0, 0.1, 0.004, d - 0.2, border_col, solid=False),
        B(w * 0.5 - 0.06, 0.017, 0, 0.1, 0.004, d - 0.2, border_col, solid=False),
    ]
    if motif_col:
        for k in range(4):
            parts.append(B(-w * 0.28 + k * (w * 0.19), 0.018, 0, 0.16, 0.004, d * 0.45, motif_col, yaw=45, solid=False))
    return (name, {"parts": parts})


def build_extra_comfort():
    tatami = []
    for ix in range(2):
        for iz in range(2):
            tatami.append(B(-0.9 + ix * 1.8, 0.02, -0.9 + iz * 1.8, 1.76, 0.04, 1.76, "#D9CF9B" if (ix + iz) % 2 else "#CFC38E", solid=False))
            tatami.append(B(-0.9 + ix * 1.8, 0.041, -0.9 + iz * 1.8, 1.76, 0.002, 0.04, "#6B7A52", solid=False))
    tatami_mat = {"parts": tatami}

    # 矮茶几茶席套装：茶桌 + 茶壶茶杯 + 四个蒲团（非碰撞小坐垫方便围坐，茶桌自身 solid 挡人）
    tea_set = {
        "parts": [
            *make_table("_t", 1.24, 0.68, 0.42, WALNUT)[1]["parts"],
            CYL(0, 0.52, 0, 0.18, 0.16, "#5C4335", solid=False),
            B(0.11, 0.52, 0, 0.06, 0.04, 0.04, "#5C4335", solid=False),
            *[CYL(-0.36 + k * 0.24, 0.465, 0.2 if k % 2 else -0.18, 0.08, 0.06, "#E8E2D0", solid=False) for k in range(4)],
            CYL(0.38, 0.48, -0.12, 0.13, 0.1, "#8A5A3B", solid=False),  # 茶罐
            # 四块蒲团
            *[B(0, 0.06, sz * 0.62, 0.52, 0.12, 0.48, "#B9564C" if sz > 0 else "#4F7A68", solid=False) for sz in (-1, 1)],
        ]
    }

    go_board = {
        "parts": [
            B(0, 0.06, 0, 0.48, 0.12, 0.46, "#E5C47E", solid=False),
            *[B(-0.18 + i * 0.05, 0.122, 0, 0.006, 0.002, 0.4, "#3A2D20", solid=False) for i in range(8)],
            *[B(0, 0.122, -0.2 + i * 0.056, 0.4, 0.002, 0.006, "#3A2D20", solid=False) for i in range(8)],
            *[B(-0.12 + (k % 5) * 0.05, 0.13, -0.1 + (k // 5) * 0.055, 0.032, 0.016, 0.032, "#222222" if k % 2 else "#F8F6EE", solid=False) for k in range(12)],
        ]
    }

    def flower_bucket(name, bucket_col, flower_cols):
        p = [CYL(0, 0.2, 0, 0.28, 0.4, bucket_col, seg=10, solid=True)]
        for i in range(6):
            a = i * 1.047
            fx, fz = math.cos(a) * 0.08, math.sin(a) * 0.08
            p.append(B(fx, 0.54, fz, 0.015, 0.36, 0.015, "#4B8A4C", solid=False))
            p.append(B(fx, 0.74, fz, 0.11, 0.1, 0.11, flower_cols[i % len(flower_cols)], solid=False))
        return (name, {"parts": p})

    flower_stand = {
        "parts": [
            B(-0.56, 0.8, 0, 0.05, 1.6, 0.36, OAK, solid=False),
            B(0.56, 0.8, 0, 0.05, 1.6, 0.36, OAK, solid=False),
            B(0, 0.26, 0, 1.16, 0.52, 0.34, OAK, solid=True),
        ]
    }
    for lv, yy in enumerate((0.54, 0.98, 1.42)):
        flower_stand["parts"].append(B(0, yy, 0, 1.16, 0.03, 0.36, BIRCH, solid=False))
        for k in range(3):
            xx = -0.34 + k * 0.34
            flower_stand["parts"].append(CYL(xx, yy + 0.11, 0, 0.18, 0.2, "#C97954", solid=False))
            flower_stand["parts"].append(B(xx, yy + 0.3, 0, 0.24, 0.2, 0.24, ["#5A9E62", "#74B874", "#498C58"][(k + lv) % 3], solid=False))
            flower_stand["parts"].append(B(xx, yy + 0.41, 0, 0.12, 0.08, 0.12, ["#F26B7A", "#FFD15C", "#B57BEE"][(k + lv) % 3], solid=False))

    folding_cot = {
        "parts": [
            B(0, 0.32, 0, 0.78, 0.08, 1.88, "#5C7A62", solid=True),
            B(0, 0.38, -0.7, 0.66, 0.08, 0.36, "#EFECE2", solid=False),
            B(0, 0.37, 0.24, 0.76, 0.05, 1.2, "#496B52", solid=False),
            *[B(sx * 0.34, 0.15, sz * 0.82, 0.04, 0.3, 0.04, CHROME, solid=False) for sx in (-1, 1) for sz in (-1, 1)],
        ]
    }
    beanbag = {
        "parts": [
            CYL(0, 0.14, 0, 0.92, 0.28, "#C96858", seg=12, solid=False),
            CYL(0, 0.32, 0, 0.74, 0.16, "#D77868", seg=12, solid=False),
            CYL(0, 0.43, 0, 0.46, 0.08, "#DE8A7A", seg=10, solid=False),
        ]
    }
    cushion = {
        "parts": [
            B(0, 0.06, 0, 0.62, 0.12, 0.62, "#D8A24B", solid=False),
            B(0, 0.125, 0, 0.54, 0.015, 0.54, "#E6B85C", solid=False),
        ]
    }

    photo_line = [B(0, 0.85, 0, 1.6, 0.01, 0.01, DARK, solid=False)]
    for k in range(6):
        xx = -0.65 + k * 0.26
        photo_line.append(B(xx, 0.81, 0, 0.012, 0.08, 0.012, BIRCH, solid=False))
        photo_line.append(B(xx, 0.66, 0, 0.2, 0.22, 0.01, "#FBF8F0", solid=False))
        photo_line.append(B(xx, 0.68, 0.008, 0.16, 0.14, 0.006, ["#5C7EA8", "#D88C6A", "#7CA882", "#B87B9E", "#E4B85A", "#587C8A"][k], solid=False))
    photo_line_prefab = {"parts": photo_line}

    # 纸箱堆与手推车
    boxes_stack = {
        "parts": [
            B(0, 0.26, 0, 0.85, 0.52, 0.65, "#C49A62", solid=True),
            B(-0.08, 0.72, -0.02, 0.62, 0.4, 0.5, "#D4AE78", solid=True),
            B(0.08, 1.04, 0.0, 0.48, 0.24, 0.4, "#B88B56", solid=False),
            B(0, 0.52, 0, 0.06, 0.01, 0.66, "#E8D5A8", solid=False),
            B(-0.08, 0.925, -0.02, 0.06, 0.01, 0.51, "#F2E8CC", solid=False),
            B(-0.22, 0.32, 0.33, 0.22, 0.14, 0.01, "#F7F2E6", solid=False),
            B(0.18, 0.74, 0.235, 0.18, 0.1, 0.01, "#F7F2E6", solid=False),
        ]
    }
    # 同一预制体两个 solid 盒上下叠放不重叠（maxY 0.52 vs minY 0.52）✓

    shoe_rack = {
        "parts": [
            B(0, 0.28, -0.16, 0.92, 0.56, 0.04, OAK, solid=True),
            B(-0.44, 0.28, 0, 0.04, 0.56, 0.34, OAK, solid=False),
            B(0.44, 0.28, 0, 0.04, 0.56, 0.34, OAK, solid=False),
            B(0, 0.28, 0, 0.88, 0.03, 0.34, OAK, solid=False),
            B(0, 0.03, 0, 0.88, 0.04, 0.34, OAK, solid=False),
            *[B(-0.3 + k * 0.2, 0.09, 0.03, 0.12, 0.09, 0.26, ["#D94C4C", "#2F3540", "#F2EFE6", "#4A7EC2"][k], solid=False) for k in range(4)],
        ]
    }

    # 画具/摆件：吉他盒、人台、伞桶、牛奶箱
    dress_form = {
        "parts": [
            CYL(0, 0.03, 0, 0.36, 0.06, DARK, solid=False),
            B(0, 0.5, 0, 0.04, 0.9, 0.04, METAL, solid=False),
            B(0, 0.98, 0, 0.32, 0.58, 0.24, "#D8C2A8", solid=False),
            B(0, 1.3, 0, 0.2, 0.12, 0.16, "#C4AC90", solid=False),
            B(0, 1.4, 0, 0.05, 0.08, 0.05, WALNUT, solid=False),
            B(0, 0.76, 0, 0.48, 0.24, 0.34, "#B85D7B", solid=False),  # 半成品裙摆
        ]
    }

    # 取暖/火盆/落地大书堆
    floor_books = {"parts": []}
    rng = random.Random(33)
    for stack in range(4):
        sx = -0.42 + stack * 0.28
        h = 0.0
        for k in range(rng.randint(5, 9)):
            bh = rng.uniform(0.035, 0.055)
            bw = rng.uniform(0.22, 0.3)
            floor_books["parts"].append(B(sx, h + bh * 0.5, rng.uniform(-0.05, 0.05), bw, bh, 0.28, PALETTE_BOOKS[(stack + k) % len(PALETTE_BOOKS)], yaw=rng.uniform(-12, 12), solid=False))
            h += bh

    return P([
        make_rug("rug_terracotta", 2.6, 1.8, "#B85D4B", "#F1DFC2", "#E6C27A"),
        make_rug("rug_sage_green", 2.8, 1.9, "#7FA88C", "#F0E8D4", "#D6A75A"),
        make_rug("rug_indigo_wave", 3.0, 2.0, "#3E5A80", "#E8DFC8", "#8CB6C9"),
        make_rug("rug_kids_rainbow", 2.4, 1.8, "#F2C94C", "#FFFFFF", "#E86A5A"),
        ("mat_tatami", tatami_mat),
        ("tea_set_low_table", tea_set),
        ("go_board_set", go_board),
        *[
            flower_bucket("flower_bucket_red", "#9AA6B0", ["#E84C5B", "#FF7B88", "#C93244"]),
            flower_bucket("flower_bucket_sun", "#B8A27A", ["#FFD23F", "#FFAE34", "#FFF0A6"]),
            flower_bucket("flower_bucket_lav", "#8E9AA8", ["#B57BEE", "#D6A8FF", "#8F63D8"]),
        ],
        ("flower_stand", flower_stand),
        ("folding_cot", folding_cot),
        ("beanbag_coral", beanbag),
        ("zabuton_cushion", cushion),
        ("photo_line_drying", photo_line_prefab),
        ("cardboard_boxes_stack", boxes_stack),
        ("shoe_rack_entry", shoe_rack),
        ("dress_form_tailor", dress_form),
        ("floor_books_piles", floor_books),
    ])


# =====================================================================
# 6) 场景构建器：薄荷楼 4 层 × 5 房间 = 20 个故事空间
# =====================================================================

# 房间规范局部矩形（必须与 generateBuilding 对 iw=16.5, id=20, lw=8.4 的结果一致）
ROOM_RECTS = {
    0: (2.8, 8.8, 8.4, 14.4),   # L0 5.6×5.6
    1: (2.8, 14.4, 8.4, 20.0),  # L1 5.6×5.6
    2: (8.4, 0.0, 16.5, 8.8),   # R0 8.1×8.8（仅南墙 z=8.8 通 R1）
    3: (8.4, 8.8, 16.5, 14.4),  # R1 8.1×5.6（西通 L0、北通 R0）
    4: (8.4, 14.4, 16.5, 20.0), # R2 8.1×5.6（西通 L1）
}

# 常用墙靠家具的进深（front-to-back 厚度），供自动贴墙定位
PDEPTH = {
    "bookshelf_oak_a": 0.36, "bookshelf_oak_b": 0.34, "bookshelf_wide_c": 0.38,
    "wardrobe_oak": 0.6, "wardrobe_white": 0.6,
    "drawer_chest_3": 0.5, "drawer_chest_white": 0.48, "nightstand_drawer": 0.42, "nightstand_oak": 0.42,
    "sofa_sage_2": 0.88, "sofa_rust_3": 0.88, "sofa_navy_2": 0.88,
    "bed_single_blue": 2.05, "bed_single_green": 2.05, "bed_double_rose": 2.1, "bed_double_amber": 2.1, "bed_patchwork": 2.1,
    "table_dining_oak": 0.86, "table_dining_walnut": 0.9, "table_desk_oak": 0.66, "table_desk_white": 0.68, "table_work_big": 1.0,
    "shelf_metal_storage": 0.45, "shelf_convenience": 0.5, "fridge_drinks": 0.68, "counter_cashier": 0.68, "counter_cafe_bar": 0.72,
    "fridge_double": 0.74, "stove_unit": 0.62, "sink_counter": 0.6, "bath_toilet": 0.56, "bath_washer": 0.6, "bath_vanity": 0.52,
    "cat_tree": 0.62, "plant_fiddle": 0.36, "plant_monstera": 0.36, "plant_cactus": 0.62, "plant_bonsai": 0.62, "plant_pink_pot": 0.62,
    "sewing_machine_table": 0.56, "fabric_roll_rack": 0.42, "flower_stand": 0.36, "shoe_rack_entry": 0.34,
    "drum_kit_red": 0.9, "speaker_amp": 0.34, "guitar_stand_red": 0.32, "piano_upright": 0.6,
    "tea_set_low_table": 0.68, "easel_oil_painting": 0.4, "desk_manga_artist": 0.86, "desk_pc_setup": 0.68,
}


class SceneBuilder:
    def __init__(self):
        self.instances = []
        self.room_titles = {}

    def title(self, floor, room, text):
        # JSON 键 "m:roomIdx" 中 m 为 0 起始楼层
        self.room_titles[f"{floor - 1}:{room}"] = text

    def add(self, prefab, floor, dx=0.0, dz=0.0, yaw=0.0, room=None, dy=0.0, pos_mode=None,
            state=None, tint=None, angle_on=None, prompt=None, prompt_off=None, note=None, note_title=None, iid=None):
        it = {"prefab": prefab, "floor": floor}
        if iid:
            it["id"] = iid
        if room is not None:
            it["room"] = room
        mode = pos_mode or ("room" if room is not None else "local")
        it["posMode"] = mode
        if mode == "room":
            it["pos"] = [round(dx, 4), round(dy, 4), round(dz, 4)]
        else:
            # local 模式下 dx/dz 直接当作规范局部 lx/lz 使用
            it["pos"] = [round(dx, 4), round(dy, 4), round(dz, 4)]
        if abs(yaw) > 1e-4:
            it["yaw"] = round(yaw % 360, 3)
        if state is not None:
            it["state"] = state
        if angle_on is not None:
            it["angleOn"] = angle_on
        if tint is not None:
            it["tint"] = tint
        ovr = {}
        if prompt is not None:
            ovr["prompt"] = prompt
        if prompt_off is not None:
            ovr["promptOff"] = prompt_off
        if note is not None:
            ovr["note"] = note
        if note_title is not None:
            ovr["noteTitle"] = note_title
        if ovr:
            it["interact"] = ovr
        self.instances.append(it)

    def at(self, prefab, floor, room, dx, dz, **kw):
        self.add(prefab, floor, dx=dx, dz=dz, room=room, pos_mode="room", **kw)

    def wall(self, prefab, floor, room, side, along=0.0, depth=None, yaw_off=0.0, **kw):
        x0, z0, x1, z1 = ROOM_RECTS[room]
        cx, cz = (x0 + x1) * 0.5, (z0 + z1) * 0.5
        d = depth if depth is not None else PDEPTH.get(prefab, 0.5)
        inset = 0.17 if ((side == "N" and abs(z0) < 1e-4) or (side == "S" and abs(z1 - 20.0) < 1e-4) or
                         (side == "W" and abs(x0) < 1e-4) or (side == "E" and abs(x1 - 16.5) < 1e-4)) else 0.11
        if side == "N":
            z = z0 + inset + d * 0.5
            self.at(prefab, floor, room, along, z - cz, yaw=yaw_off, **kw)
        elif side == "S":
            z = z1 - inset - d * 0.5
            self.at(prefab, floor, room, along, z - cz, yaw=180.0 + yaw_off, **kw)
        elif side == "W":
            x = x0 + inset + d * 0.5
            self.at(prefab, floor, room, x - cx, along, yaw=90.0 + yaw_off, **kw)
        elif side == "E":
            x = x1 - inset - d * 0.5
            self.at(prefab, floor, room, x - cx, along, yaw=270.0 + yaw_off, **kw)

    def ceiling_lamp(self, floor, room, kind="lamp_ceiling_round", dy=None, state=None):
        y = dy if dy is not None else (2.35 if kind == "lamp_pendant" else (2.44 if kind == "lamp_lantern" else 3.28))
        self.at(kind, floor, room, 0.0, 0.0, dy=y, state=state)

    def door(self, floor, lx, lz, along_x, angle_on, yaw, state=1, label=None, prompt=None, prompt_off=None):
        kw = {}
        if prompt:
            kw["prompt"] = prompt
        if prompt_off:
            kw["prompt_off"] = prompt_off
        self.add("door_interior", floor, dx=lx, dz=lz, room=None, pos_mode="local", yaw=yaw,
                 state=state, angle_on=angle_on, **kw)

    def doors_for_floor(self, floor, closed_pairs=(), custom_labels=None):
        # 走廊楼梯门 x=CORR_W, z=7.7：沿 Z 墙 -> yaw=270（局部 +X -> 规范 +Z），angleOn=+85 向 +X（楼梯侧）开
        closed_set = set(closed_pairs)
        def open_state(ri, wall_tag):
            return 0 if (ri, wall_tag) in closed_set else 1
        custom_labels = custom_labels or {}
        # 楼梯门常开
        self.door(floor, 2.8, 7.7 - 0.6, False, 85, 270, state=1, prompt="推开楼梯间防火门", prompt_off="带上楼梯间防火门")
        # L0 走廊门 (2.8, 11.6)、L1 走廊门 (2.8, 17.2)
        zc0, zc1 = 11.6, 17.2
        self.door(floor, 2.8, zc0 - 0.6, False, 85, 270, state=open_state(0, "C"),
                  prompt=custom_labels.get((0, "C"), "推开 0 号房间门"), prompt_off="带上左侧房间门")
        self.door(floor, 2.8, zc1 - 0.6, False, 85, 270, state=open_state(1, "C"),
                  prompt=custom_labels.get((1, "C"), "推开走廊尽头房间门"), prompt_off="带上走廊房间门")
        # 左右分隔门 x=lw=8.4（L0<->R1 在 z=11.6，L1<->R2 在 z=17.2）：向 +X（东侧房间）开
        self.door(floor, 8.4, zc0 - 0.6, False, 85, 270, state=open_state(0, "D"),
                  prompt="推开里侧连通门", prompt_off="带上里侧连通门")
        self.door(floor, 8.4, zc1 - 0.6, False, 85, 270, state=open_state(1, "D"),
                  prompt="推开里侧连通门", prompt_off="带上里侧连通门")
        # R0<->R1 门 z=STAIR_SD=8.8，x=rxMid=12.45：沿 X 墙 yaw=0，angleOn=+85 向 -Z（R0 北房内）开
        self.door(floor, 12.45 - 0.6, 8.8, True, 85, 0, state=open_state(2, "D"),
                  prompt="推开北屋大套间门", prompt_off="带上北屋大套间门")


def build_floors_1_and_2(s: SceneBuilder):
    # ========================= 1F：烟火街市层 =========================
    # L0 便利店卖场
    f = 1
    s.title(f, 0, "晚风杂货铺 · 便利店卖场")
    s.ceiling_lamp(f, 0)
    s.at("rug_sage_green", f, 0, 0, 0)
    # 两组双面货架沿南北墙摆（货架深 0.5，厚 1.7m 宽）
    s.wall("shelf_convenience", f, 0, "N", along=-1.1)
    s.wall("shelf_convenience", f, 0, "N", along=1.05)
    # 东侧墙（朝向走廊门 x=2.8，但东墙 x=8.4 上有到 R1 的门在 z=11.6，门缓冲 dz±0.36）：沿 E 墙南端摆饮料冷柜避开 dz∈[-0.5,0.5]
    s.wall("fridge_drinks", f, 0, "E", along=-1.65, depth=0.68)
    s.wall("counter_cashier", f, 0, "S", along=-0.9, depth=0.68)
    # 收银台面上放小笔记与玩偶盆栽（桌面 y≈0.95，非碰撞）
    s.wall("note_desk_paper", f, 0, "S", along=-1.1, depth=0.2, dy=0.95,
           prompt="读收银员留下的交接便签", note_title="便利店交接班便签",
           note="阿澄姐：晚上十点后来取橘子汽水的那个穿校服的孩子说找零多给了五块，钱压在收银机下面了。对了，四楼星仔的作文本落在这儿，记得提醒他妈妈来拿。—— 晚班小林")
    s.at("plant_pink_pot", f, 0, 1.55, -2.2, dy=0.98)  # 放不到台面就摆角落地面 -> 改放地面角落
    # 修正刚才误放到空中的盆栽：直接删掉最后一项用地面盆栽代替
    s.instances.pop()
    s.wall("plant_pink_pot", f, 0, "S", along=1.9, depth=0.78)
    s.wall("poster_cat", f, 0, "E", along=1.9, depth=0.05, dy=1.25)
    s.wall("shoe_rack_entry", f, 0, "W", along=-1.9, depth=0.34)  # 放购物篮架在西墙北段（门 z=11.6 远离）

    # 正门内侧走廊左墙：B 到正门后直走进楼即可看到持续电弧火花，不需要交互触发。
    s.add("power_strip_sparking", f, dx=0.13, dz=19.0, yaw=90, room=None, pos_mode="local", dy=1.05,
          iid="mint_entry_sparking_power_strip")

    # L1 房东收发室（门默认关着，引导体验 E 开门）
    s.title(f, 1, "房东的收发小站")
    s.ceiling_lamp(f, 1)
    s.at("rug_terracotta", f, 1, 0.1, 0)
    s.wall("shelf_metal_storage", f, 1, "N", along=-1.2, depth=0.45)
    s.wall("shoe_rack_entry", f, 1, "N", along=0.6, depth=0.34)
    s.wall("sofa_sage_2", f, 1, "E", along=-1.45, depth=0.88)  # E 墙 zc=17.2 门缓冲 dz±0.36 -> along=-1.45 时沿 Z 长 1.75 范围 [-2.325,-0.575] 避开门区
    s.at("cardboard_boxes_stack", f, 1, -1.45, 1.55)  # 西南角箱堆（远离门线 z=17.2）
    s.wall("table_desk_oak", f, 1, "W", along=-1.75, depth=0.66)  # W 墙北段（远离走廊门）
    # 桌上房东登记簿（W 墙桌中心：计算桌面高度 0.75）
    s.at("note_book_open", f, 1, -2.05, -1.65, dy=0.76, yaw=90,
         prompt="翻开房东的包裹登记簿", note_title="薄荷楼收发登记簿",
         note="薄荷楼老房东手记：1F 杂货铺的小林总是帮三楼护士小周收快递；2F 画漫画的姑娘上月电费又忘了交；4F 跳交谊舞的老师傅每天傍晚准时弹琴。这栋楼旧是旧了点，可灯一亮，谁都有个家。—— 薄荷奶奶")
    s.wall("clock_wall", f, 1, "S", along=0.0, depth=0.04, dy=1.7)

    # R1 白昼咖啡馆客座与吧台（西接 L0、北通 R0 茶室）
    s.title(f, 3, "白昼咖啡馆 · 客座与吧台")
    s.ceiling_lamp(f, 1, kind="lamp_pendant", dy=2.35)
    s.at("rug_terracotta", f, 3, 0.6, 0.35)
    # 吧台沿 S 墙中段偏东摆（避开中心通路？R1 通路只有西到中心 dz=0、北到中心 dx=0 -> S 墙 dz=+2.2 完全安全）
    s.wall("counter_cafe_bar", f, 3, "S", along=0.6, depth=0.72)
    # 圆桌椅三组（避免西到中心线 dz≈0、北到中心线 dx≈0）
    s.at("table_cafe_round", f, 3, 2.1, -0.55)
    s.at("stool_bar_red", f, 3, 2.1, 0.05)
    s.at("table_cafe_round", f, 3, 2.2, 1.35)
    s.at("stool_bar_red", f, 3, 2.2, 0.85)
    s.at("table_cafe_round", f, 3, -1.9, -1.35)  # NW 角：dx=-1.9 远离 dx=0 北线，dz=-1.35 远离 dz=0 西线
    s.at("stool_bar_red", f, 3, -1.9, -0.78)     # 凳子 dz=-0.78 离 dz=0 线盒边 0.58m 安全
    s.wall("bookshelf_oak_b", f, 3, "E", along=0.8, depth=0.34)
    s.wall("note_wall", f, 3, "E", along=-1.65, depth=0.05, dy=1.35,
           prompt="读咖啡馆门后的黑板菜单", note_title="「白昼」咖啡馆手写字板",
           note="今日手冲：哥伦比亚栀子花（莓果尾韵）。隐藏菜单是后屋茶室爷爷教的陈皮老白茶。楼上的漫画家常点「加浓美式 + 不切蛋糕」，她说切开会吃掉构图灵感。")
    s.at("plant_monstera", f, 3, -3.1, 1.9)

    # R0 后巷老茶馆雅间（71㎡ 大套间，从 R1 北门进入）
    s.title(f, 2, "后巷老茶馆 · 松风茶室")
    s.ceiling_lamp(f, 2, kind="lamp_lantern", dy=2.44)
    s.at("mat_tatami", f, 2, -1.4, -0.7)
    # 中央偏北茶席（通路沿 dx=0 从 dz=3.45 到 0 -> 把主茶桌放在偏西榻榻米 (-1.3, -0.7) 完全避开中央走道）
    s.at("tea_set_low_table", f, 2, -1.45, -0.7, yaw=90)
    s.at("tea_set_low_table", f, 2, 1.7, -2.1, yaw=0)
    s.at("go_board_set", f, 2, 1.7, -2.05, dy=0.44)  # 围棋盘放在茶桌面上
    # 北墙博古书架、茶水柜、字画
    s.wall("bookshelf_wide_c", f, 2, "N", along=-1.9, depth=0.38)
    s.wall("drawer_chest_3", f, 2, "N", along=0.0, depth=0.5)
    s.wall("painting_abstract", f, 2, "N", along=0.0, depth=0.03, dy=1.35)
    s.wall("sofa_rust_3", f, 2, "E", along=-1.9, depth=0.88)  # 东墙北段沙发（不挡南门通路）
    s.wall("lamp_floor", f, 2, "E", along=-3.2, depth=0.3, state=1)
    s.wall("note_wall", f, 2, "W", along=-2.4, depth=0.05, dy=1.35,
           prompt="读茶室楹联旁的小笺", note_title="松风茶室主人笺",
           note="这间后屋原本堆杂物，梁伯退休后一砖一瓦盘成了茶室。梁伯说：「外头咖啡馆再时髦，也代替不了慢慢泡开的一壶茶。年轻人推门进来坐坐，不收茶钱。」")
    s.at("plant_bonsai", f, 2, 2.8, -3.4, dy=0.0)

    # R2 花店与街角绿植前厅（临正门外墙、东外墙）
    s.title(f, 4, "青葵街角花房")
    s.ceiling_lamp(f, 4)
    s.at("rug_kids_rainbow", f, 4, 0.3, 0.1, tint=[0.9, 1.0, 0.92])
    s.wall("flower_stand", f, 4, "N", along=-2.0, depth=0.36)
    s.wall("flower_stand", f, 4, "N", along=-0.55, depth=0.36)
    s.wall("flower_bucket_red", f, 4, "S", along=-1.2, depth=0.28)
    s.wall("flower_bucket_sun", f, 4, "S", along=-0.75, depth=0.28)
    s.wall("flower_bucket_lav", f, 4, "S", along=-0.3, depth=0.28)
    # 东墙工作花台与花桶（R2 只有西墙门，E 墙全部可用）
    s.wall("table_work_big", f, 4, "E", along=-1.2, depth=1.0)
    s.at("plant_monstera", f, 4, 3.45, -2.25, dy=0.0)
    s.at("plant_fiddle", f, 4, 3.45, 0.3, dy=0.0)
    s.at("plant_pink_pot", f, 4, 3.55, 1.85, dy=0.0)
    s.at("plant_cactus", f, 4, 2.5, -2.15, dy=0.0)
    s.wall("lamp_floor", f, 4, "S", along=2.4, depth=0.3)
    s.wall("note_desk_paper", f, 4, "E", along=-1.2, depth=0.2, dy=0.85,
           prompt="读花店包扎台上的手写卡", note_title="花房今日订单卡",
           note="「请包一束向日葵，送到 3 楼左手边最里面的房间——给那个总说‘不辛苦’的夜班姑娘。」（下面一行小字：已让跑腿小哥放在她门口，还附了一小包薄荷糖。）")
    # ========================= 2F：创作者楼层 =========================
    f = 2
    # L0 漫画家雨夜工作室（门默认关着）
    s.title(f, 0, "雨夜赶稿 · 漫画家工作室")
    s.ceiling_lamp(f, 0, state=0)  # 顶灯关着，配台灯/屏幕光更有氛围
    s.at("rug_indigo_wave", f, 0, 0, 0)
    # 漫画家专用大原稿桌沿 N 墙偏西，椅子、台灯、原稿堆
    s.wall("desk_manga_artist", f, 0, "N", along=-1.05, depth=0.86)
    s.at("lamp_desk", f, 0, -0.45, -2.2, dy=0.76, state=1)
    s.at("note_desk_paper", f, 0, -1.45, -2.05, dy=0.77, prompt="读压在墨水瓶下的编辑催稿条",
         note_title="连载编辑部催稿便签", note="「林老师！下周三截稿，第 14 话结尾的分镜您已经鸽了三天了！拜托别再画雨夜的猫了，主角已经在雨里站了四页了（哭）。—— 编辑小杜」\n纸角画了一只撑伞的小猫。")
    s.at("chair_arm_walnut", f, 0, -1.05, -1.25, yaw=180)
    # 南墙画稿架、书架、沙发角（南墙 dz≈+2.2 不占门线）
    s.wall("easel_oil_painting", f, 0, "S", along=-1.4, depth=0.4)
    s.wall("bookshelf_oak_a", f, 0, "E", along=1.85, depth=0.36)  # E 墙偏南段（门在 dz=0，along=1.85 使 Z 范围远离门）
    s.wall("floor_books_piles", f, 0, "W", along=1.85, depth=0.4)
    s.wall("lamp_floor", f, 0, "S", along=2.0, depth=0.3, state=1)
    s.wall("poster_space", f, 0, "S", along=0.4, depth=0.04, dy=1.35)
    s.at("plant_monstera", f, 0, 2.15, -2.2)

    # L1 独立游戏开发者代码洞穴
    s.title(f, 1, "霓虹与代码 · 独立游戏开发屋")
    s.ceiling_lamp(f, 1)
    s.at("rug_indigo_wave", f, 1, 0.1, 0)
    s.wall("desk_pc_setup", f, 1, "N", along=-0.9, depth=0.68, state=1)
    s.at("note_desk_paper", f, 1, -0.35, -2.1, dy=0.77, prompt="读显示器边贴着的像素便签",
         note_title="写给未来自己的便签", note="如果这个游戏发售后只有 10 个人买，那第 3 个人一定就是我（笑）。—— 阿凯，凌晨 3:12 第 47 次调光影失败留念")
    s.at("chair_wood_sage", f, 1, -0.9, -1.2, yaw=180)
    s.wall("bookshelf_wide_c", f, 1, "E", along=1.75, depth=0.38)
    s.wall("folding_cot", f, 1, "S", along=-1.1, depth=0.78)  # 折叠床靠南墙横放（床长 1.88 沿 S 墙 X 展开）
    # folding_cot 默认长轴沿 Z，靠 S 墙 yaw=180 床长沿 Z 会伸到 dz=-1.1 附近 -> 改用 yaw 90/270 横放
    s.instances.pop()
    s.wall("folding_cot", f, 1, "S", along=-1.1, depth=0.78, yaw_off=-90)
    s.wall("poster_sunset", f, 1, "S", along=0.9, depth=0.04, dy=1.45)
    s.wall("lamp_desk", f, 1, "E", along=-1.85, depth=0.24, dy=0.0, state=0)  # 落地放小夜灯不如直接用落地灯 -> 改落地灯
    s.instances.pop()
    s.wall("lamp_floor", f, 1, "E", along=-1.85, depth=0.3, state=1)

    # R1 胶片摄影师暗房与客厅（2F R1）
    s.title(f, 3, "红色安全灯 · 胶片暗房与客厅")
    s.ceiling_lamp(f, 3, state=0)
    s.at("lamp_darkroom_red", f, 3, 2.8, -2.35, dy=1.9, yaw=0, state=1)
    s.at("rug_indigo_wave", f, 3, 0.8, 0.3)
    s.wall("photo_line_drying", f, 3, "N", along=-2.1, depth=0.05, dy=1.35)
    s.wall("photo_line_drying", f, 3, "N", along=1.4, depth=0.05, dy=1.15)
    # 暗房工作台沿 S 墙
    s.wall("table_work_big", f, 3, "S", along=0.8, depth=1.0)
    s.at("globe_table", f, 3, 1.6, 2.05, dy=0.85)  # 放大机造型用小件组合不够，换相机与底片箱摆件 -> globe 换成书架书与收音机等
    s.instances.pop()
    s.at("radio_vintage", f, 3, 1.4, 2.05, dy=0.85)
    s.wall("drawer_chest_white", f, 3, "E", along=1.55, depth=0.48)
    s.wall("sofa_navy_2", f, 3, "E", along=-1.35, depth=0.88)  # E 墙北段沙发（远离门区）
    s.wall("bookshelf_oak_b", f, 3, "W", along=-1.8, depth=0.34)  # 西墙北段书架（远离通往 L0 的门 z=11.6）
    s.at("note_desk_paper", f, 3, 0.2, 2.05, dy=0.85, prompt="读压在相纸下的暗房便签",
         note_title="第 17 卷胶片显影笔记", note="ISO 400，显影 11 分钟，停显 30 秒。最满意的一张是昨晚在钟楼广场拍的：那个总穿薄荷绿裙子的奶奶坐在喷泉边喂鸽子。她想让我教她调焦，我答应了，下周二。")
    s.at("plant_cactus", f, 3, -3.2, 2.1)

    # R0 地下乐队排练室（71㎡ 大套间）
    s.title(f, 2, "地下室声波 · 乐队排练大套间")
    s.ceiling_lamp(f, 2)
    s.at("rug_terracotta", f, 2, 0.8, -1.2)
    # 隔音棉墙贴（深色方板阵）用海报与书架构造 + 鼓组、吉他、音箱、合成器、串灯
    s.at("drum_kit_red", f, 2, -2.1, -2.3, yaw=0)
    s.at("synth_keyboard", f, 2, 0.0, -3.7, dy=0.0)  # 合成器直接落地稍矮 -> 放桌子承托
    s.instances.pop()
    s.wall("table_desk_white", f, 2, "N", along=0.1, depth=0.68)
    s.at("synth_keyboard", f, 2, 0.1, -3.85, dy=0.75, state=0, prompt="弹一段乐队的demo合成器旋律")
    s.at("guitar_stand_red", f, 2, -0.9, -3.7)
    s.at("speaker_amp", f, 2, -1.7, -3.7)
    s.at("speaker_amp", f, 2, 1.65, -3.65)
    # 两侧墙音箱/书/沙发
    s.wall("sofa_rust_3", f, 2, "E", along=-2.0, depth=0.88)
    s.wall("sofa_sage_2", f, 2, "W", along=-1.5, depth=0.88)  # W 墙邻楼梯间墙，远离南门 dx=0 通路
    s.wall("shelf_metal_storage", f, 2, "W", along=0.6, depth=0.45)
    # 彩色串灯挂西墙高处
    s.wall("string_lights_fest", f, 2, "W", along=-1.6, depth=0.05, dy=2.5, state=1)
    s.wall("string_lights_fest", f, 2, "N", along=1.9, depth=0.05, dy=2.55, state=1)
    s.wall("neon_wall_sign", f, 2, "S", along=-1.9, depth=0.06, dy=1.5, state=1)
    s.wall("poster_music", f, 2, "S", along=2.1, depth=0.05, dy=1.4)
    # 中央偏东歌词本小桌
    s.at("table_cafe_round", f, 2, 1.85, -0.5)
    s.at("note_desk_paper", f, 2, 1.85, -0.5, dy=0.76, prompt="读谱架上夹着的歌词草稿",
         note_title="未命名新歌 · 第一稿", note="「我们曾在薄荷色的黄昏里，把未说出口的话调成静音。地铁末班车开走以后，整条街都是我们的观众。」\n—— 涂掉又重写的一行：改成‘整条街都在替我们记得’怎么样？")

    # R2 插画师与猫共居的阳光客厅
    s.title(f, 4, "猫与调色盘 · 插画师阳光客厅")
    s.ceiling_lamp(f, 4)
    s.at("rug_sage_green", f, 4, 0.6, 0.2)
    s.wall("sofa_sage_2", f, 4, "S", along=-1.5, depth=0.88)
    s.wall("table_coffee_low" if "table_coffee_low" in PDEPTH else "table_small_side", f, 4, "S", along=-1.5, depth=0.62, dy=0.0)  # 放沙发正前方偏南？会被通路或家具检查 -> 移中央偏南不跨线处
    s.instances.pop()
    s.at("table_coffee_low", f, 4, -1.35, 1.0, yaw=0)
    s.at("cat_sleeping", f, 4, -0.15, 1.25)
    s.wall("cat_tree", f, 4, "E", along=-1.75, depth=0.62)
    s.at("cat_sleeping", f, 4, 2.9, -1.2, yaw=-35, prompt="摸摸趴在猫爬架旁的橘猫", )  # 第二只猫
    s.wall("easel_oil_painting", f, 4, "E", along=1.35, depth=0.4)
    s.wall("bookshelf_oak_b", f, 4, "N", along=2.1, depth=0.34)
    s.wall("lamp_floor", f, 4, "N", along=-2.2, depth=0.3, state=1)
    s.at("plant_monstera", f, 4, -2.6, 2.0)
    s.at("plant_cactus", f, 4, -3.0, 1.4)
    s.wall("poster_cat", f, 4, "S", along=1.4, depth=0.05, dy=1.45)
    s.at("note_desk_paper", f, 4, -1.35, 1.05, dy=0.47, prompt="读茶几上画着猫爪印的便签",
         note_title="猫主子饮食记录", note="‘年糕’今天吃了半碗三文鱼粮，打翻了阳台上第三杯水，在画稿角落踩了一朵梅花印——我决定把那幅改名叫《猫星来客》。\nP.S. 猫爬架顶层的吊球松了，记得加固。")


def build_floors_3_and_4(s: SceneBuilder):
    # ========================= 3F：住户生活楼层 =========================
    f = 3
    # L0 夜班护士的单人宿舍
    s.title(f, 0, "夜班之后 · 护士小周的单人房")
    s.ceiling_lamp(f, 0)
    s.at("rug_sage_green", f, 0, 0, 0)
    # 床沿北墙贴（床长 2.05 沿 Z 伸出 -> N 墙 depth=2.05 会让床沿 Z 伸到 dz≈-1.1，避开中心 dz=0 线？床中心 dz=-2.2+1.025 -> 床 Z 范围 [-2.45, -0.4]，离 dz=0 线留 0.3m 净空（路径检查 shrink 0.1 后仍相交吗：线 dz=0 与床 max dz=-0.4 不相交 ✓））
    s.wall("bed_single_blue", f, 0, "N", along=-1.35, depth=2.05)
    s.wall("nightstand_drawer", f, 0, "N", along=-0.05, depth=0.42)
    s.at("lamp_desk", f, 0, -0.05, -2.25, dy=0.57, state=1)
    # 抽屉柜当药箱柜放在东墙北段
    s.wall("drawer_chest_white", f, 0, "E", along=-1.85, depth=0.48)
    s.wall("wardrobe_white", f, 0, "S", along=-1.3, depth=0.6)
    s.at("folding_cot" if False else "chair_wood_sage", f, 0, 1.9, 1.85, yaw=225)  # 陪护小椅子放东南角（远离门线）
    s.wall("clock_wall", f, 0, "E", along=0.85, depth=0.04, dy=1.75)
    s.wall("poster_sunset", f, 0, "E", along=1.75, depth=0.05, dy=1.25)
    s.at("note_desk_paper", f, 0, -0.05, -2.22, dy=0.575, prompt="读压在保温杯旁的字条",
         note_title="妈妈塞在保温杯底下的字条", note="小周：汤在冰箱第二层，回来热三分钟再喝，不许直接吃凉的。你总说夜班不累，可门口放花的小姑娘都说你黑眼圈重了。抽屉里有新换的暖宝宝。—— 妈")

    # L1 考研自习卧室
    s.title(f, 1, "还有 42 天 · 考研自习室")
    s.ceiling_lamp(f, 1)
    s.at("rug_terracotta", f, 1, 0, 0)
    s.wall("table_desk_white", f, 1, "N", along=-1.1, depth=0.68)
    s.at("lamp_desk", f, 1, -1.75, -2.2, dy=0.75, state=1)
    s.at("floor_books_piles", f, 1, -0.2, -2.05, dy=0.76)  # 桌面上的书山（缩小？直接放桌角稍挤，移地面书堆到桌边）
    s.instances.pop()
    s.at("floor_books_piles", f, 1, 0.45, -2.1)  # 桌旁地面书堆（solid=False 不挡路）
    s.at("bookshelf_oak_b", f, 1, 1.55, -2.2)  # 书架在北墙偏东（离 dz=0 门线远）
    s.instances.pop()
    s.wall("bookshelf_oak_b", f, 1, "N", along=1.55, depth=0.34)
    s.at("chair_arm_walnut", f, 1, -1.1, -1.2, yaw=180)
    # 床/折叠床靠南墙横放
    s.wall("folding_cot", f, 1, "S", along=-0.9, depth=0.78, yaw_off=-90)
    # 倒计时便利贴墙：用 note_wall 和彩色海报组成
    s.wall("note_wall", f, 1, "E", along=-1.4, depth=0.05, dy=1.45,
           prompt="读贴在墙上的倒计时便签", note_title="第 1093 天 · 倒计时便签",
           note="「距离初试还有 42 天。今天背完了第二轮专业课名词解释，数学真题终于上 110 了。如果撑不住，就去楼下买一杯热豆浆。薄荷楼的灯亮着，你也不是一个人。」")
    s.wall("note_wall", f, 1, "E", along=-0.95, depth=0.05, dy=1.7, prompt="读另一张小便签", note_title="便签 · 休息提醒", note="「每学 50 分钟起来倒水喝，颈椎比多刷十道题重要。—— 贴给自己的」")
    s.at("drawer_chest_3", f, 1, 2.05, 1.85, yaw=270)

    # R0 老夫妇的木工与修缮工坊（71㎡）
    s.title(f, 2, "刨花与木香 · 老夫妇木工坊")
    s.ceiling_lamp(f, 2)
    s.at("mat_tatami", f, 2, -1.6, -1.2, tint=[0.85, 0.8, 0.72])
    # 中央偏西大木工台（通路 dx=0 从 dz=3.45 到 0 保持畅通 -> 工作台放在 dx=-1.6）
    s.at("workbench_wood", f, 2, -1.65, -1.2, yaw=90)
    s.wall("pegboard_tools", f, 2, "N", along=-1.4, depth=0.05, dy=1.0)
    s.wall("pegboard_tools", f, 2, "W", along=-1.8, depth=0.05, dy=1.0)
    s.wall("shelf_metal_storage", f, 2, "N", along=1.6, depth=0.45)
    # 木料堆放北墙偏东地面
    s.at("table_work_big", f, 2, 2.1, -2.5)  # 东侧另一张木料处理台（远离 dx=0 通道）
    s.wall("sewing_machine_table", f, 2, "E", along=-1.7, depth=0.56)  # 老缝纫机在东北角（东墙偏北）
    s.wall("drawer_chest_3", f, 2, "E", along=1.6, depth=0.5)
    s.wall("sofa_sage_2", f, 2, "S", along=-2.3, depth=0.88)  # 西南角旧沙发（避开南门 dz>3.85 门区）
    s.at("stool_bar_red", f, 2, -0.3, -1.6)
    s.at("stool_bar_red", f, 2, -2.9, -0.3)
    s.wall("lamp_floor", f, 2, "E", along=2.8, depth=0.3)
    s.wall("note_wall", f, 2, "S", along=1.85, depth=0.05, dy=1.4,
           prompt="读木工作坊门口挂着的铅笔字条", note_title="给孙女做木马的字条",
           note="「朵朵六岁生日想要一只不会倒的小木马。白蜡木晾了三天，打磨到第四遍，这回连一根毛刺都没有了。—— 爷爷 十月十六夜」旁边摆着一小罐清漆和砂纸。")

    # R1 旅行摄影师的地图客厅
    s.title(f, 3, "行囊与远方 · 旅行摄影师客厅")
    s.ceiling_lamp(f, 3)
    s.at("rug_indigo_wave", f, 3, 0.8, 0.2)
    s.wall("wall_world_map", f, 3, "S", along=0.4, depth=0.04, dy=1.1)
    # 摊开的行李箱放南墙地图前偏东（避开 dz=0 西通路）
    s.at("luggage_open", f, 3, 0.4, 1.45, yaw=0)
    s.wall("telescope_tripod", f, 3, "E", along=-1.5, depth=0.45)
    s.wall("sofa_navy_2", f, 3, "W", along=1.65, depth=0.88)  # 西墙南段沙发（西墙门在 dz=0 的 11.6，along=1.65 是沙发中心相对房间中心 dz=1.65，沙发沿 Z 长 1.85 范围 [0.72,2.58] 远离门区 ±0.36 ✓）
    s.wall("bookshelf_wide_c", f, 3, "W", along=-1.8, depth=0.38)  # 西墙北段书架
    s.wall("table_desk_oak", f, 3, "E", along=1.7, depth=0.66)
    s.at("globe_table", f, 3, 3.55, 1.45, dy=0.75)
    s.at("plant_fiddle", f, 3, -3.0, -2.0)
    s.wall("poster_sunset", f, 3, "N", along=-2.2, depth=0.05, dy=1.35)
    s.wall("lamp_floor", f, 3, "S", along=2.6, depth=0.3)
    s.at("note_book_open", f, 3, -2.55, 1.65, dy=0.56, prompt="读茶几上的盖章旅行手账",
         note_title="第 41 座城的黄昏", note="「在敦煌的戈壁滩上看日落时，风沙把相机镜头吹得全是细纹，可晚霞红得像着了火。还是想念薄荷楼楼下那碗热汤面——旅行最迷人的地方，原来是回家。」")
    # 把旅行手账放到西墙沙发前？手账 dy=0.56 悬空在半空不好，挪到 E 墙书桌上（dy=0.76）
    s.instances.pop()
    s.at("note_book_open", f, 3, 3.45, 1.85, dy=0.76, yaw=270, prompt="读书桌上的盖章旅行手账",
         note_title="第 41 座城的黄昏", note="「在敦煌的戈壁滩上看日落时，风沙把相机镜头吹得全是细纹，可晚霞红得像着了火。还是想念薄荷楼楼下那碗热汤面——旅行最迷人的地方，原来是回家。」")

    # R2 阳台花园与香草厨房（带可开关吊扇！）
    s.title(f, 4, "香草与微风 · 空中花园厨房")
    s.ceiling_lamp(f, 4)
    s.at("fan_ceiling", f, 4, 0.6, 0.0, dy=3.12, state=1)
    s.at("rug_sage_green", f, 4, 0.6, 0)
    s.wall("table_dining_oak", f, 4, "S", along=0.9, depth=0.86)
    # 餐桌上的早餐花瓶与书
    s.at("plant_bonsai", f, 4, 0.9, 2.0, dy=0.76)
    s.wall("chair_wood_oak", f, 4, "S", along=0.25, depth=0.46)  # 椅子塞进餐桌下会重叠椅背？椅背 solid=False、座面 0.47 与桌面 0.70 无重叠 ✓
    s.wall("chair_wood_oak", f, 4, "S", along=1.55, depth=0.46)
    s.wall("stove_unit", f, 4, "N", along=-2.3, depth=0.62)
    s.wall("sink_counter", f, 4, "N", along=-1.2, depth=0.6)
    s.wall("fridge_double", f, 4, "E", along=-1.7, depth=0.74)
    s.wall("plant_stand" if "plant_stand" in PDEPTH else "flower_stand", f, 4, "E", along=1.6, depth=0.36)
    s.wall("flower_stand", f, 4, "S", along=-2.4, depth=0.36)
    s.at("plant_monstera", f, 4, -2.4, -1.5)
    s.at("plant_cactus", f, 4, -2.85, -0.55)
    s.at("plant_pink_pot", f, 4, -0.2, -2.2)
    s.at("plant_bonsai", f, 4, -2.5, 1.7)
    s.wall("note_desk_paper", f, 4, "N", along=-1.2, depth=0.2, dy=0.88, prompt="读香草架上的园艺手账",
         note_title="阳台香草与晚霞手账", note="「薄荷又爆盆了，剪一把送给一楼咖啡师做冰薄荷拿铁；罗勒是给楼下老爷爷做意面酱留的。浇水时间：早上七点半之前，太阳还温柔的时候。」")

    # ========================= 4F：星空与旧物楼层 =========================
    f = 4
    # L0 小朋友的星空秘密基地
    s.title(f, 0, "银河基地 · 小朋友的星空房")
    s.ceiling_lamp(f, 0, state=0)
    s.at("rug_kids_rainbow", f, 0, 0.2, 0)
    s.wall("tent_kids_star", f, 0, "N", along=-1.2, depth=1.5)
    s.wall("lamp_starry_night", f, 0, "N", along=0.4, depth=0.26, dy=0.0, state=1)  # 夜灯放地面太矮改放小桌上 -> 摆地面旁也好，但改放床头柜
    s.instances.pop()
    s.wall("nightstand_oak", f, 0, "N", along=0.25, depth=0.42)
    s.at("lamp_starry_night", f, 0, 0.25, -2.3, dy=0.56, state=1)
    s.wall("toy_rocket", f, 0, "E", along=-1.7, depth=0.46)
    s.at("toy_blocks", f, 0, 1.2, 1.65)
    s.wall("bed_single_green", f, 0, "S", along=-1.15, depth=2.05)  # 儿童床靠南墙，长轴沿 Z（z 范围离门线 dz=0 有 0.3m 余量？床中心 z≈14.4-0.11-1.025=13.265，床 Z [12.24,14.29] 穿过 dz=0 的 z=11.6? 12.24 > 11.6+0.1 线没相交 ✓ 但床 maxZ 14.29 超出南墙内面 14.4? 14.29 < 14.29 刚好贴墙 ✓）
    s.wall("poster_space", f, 0, "E", along=1.6, depth=0.05, dy=1.25)
    s.wall("note_wall", f, 0, "W", along=1.9, depth=0.05, dy=1.15,
           prompt="读贴在帐篷旁的儿童画", note_title="蜡笔画下面的拼音字条",
           note="「zuò tiān wǎn shang，bà ba（出差的宇航员爸爸）sòng de xiǎo huǒ jiàn fā guāng le！wǒ shuì zài zhàng peng lǐ，shù xīng xing shǔ dào 48 kē jiù shuì zháo le。」（昨天晚上的拼音：爸爸送的玩具火箭发光了！）")

    # L1 复古游戏收藏室
    s.title(f, 1, "像素时光 · 复古游戏收藏室")
    s.ceiling_lamp(f, 1)
    s.at("rug_terracotta", f, 1, 0, 0)
    s.wall("tv_crt_retro", f, 1, "N", along=-0.6, depth=0.62, state=1)
    s.wall("drawer_chest_3", f, 1, "N", along=1.2, depth=0.5)
    s.at("beanbag_coral", f, 1, -0.8, -0.6)
    s.wall("bookshelf_wide_c", f, 1, "E", along=1.65, depth=0.38)
    s.wall("shelf_metal_storage", f, 1, "W", along=-1.8, depth=0.45)
    s.wall("neon_wall_sign", f, 1, "S", along=-1.2, depth=0.06, dy=1.5, state=1)
    s.wall("poster_music", f, 1, "S", along=1.4, depth=0.05, dy=1.4)
    s.at("note_desk_paper", f, 1, 1.2, -2.05, dy=0.995, prompt="读卡带收藏册上的留言",
         note_title="1998 年的卡带收藏册", note="「第 37 号卡带：电池终于换好了，存档还在！十年前我以为游戏里最酷的装备是圣剑，现在觉得最酷的是当年借我这张卡带、还没还给我的同桌。」")

    # R1 手作拼布与羊毛毡小作坊
    s.title(f, 3, "针线与暖色 · 手作拼布坊")
    s.ceiling_lamp(f, 3)
    s.at("rug_terracotta", f, 3, 0.6, 0.2)
    s.wall("bed_patchwork", f, 3, "S", along=1.3, depth=2.1)  # 拼布被大床靠南墙偏东（S 墙内面 19.89，床中心 z=19.89-1.05=18.84，Z 范围 [17.79,19.89] 远离 dz=0 的 17.2 线？17.79 > 17.2 有 0.59m ✓ 但 R1 是 ri=3 z∈[8.8,14.4]，4F R1 是 ri=3！）
    s.instances.pop()  # 4F R1 是 ri=3（z∈[8.8,14.4]），注意别用错房间号；把床放到 S 墙 along=1.5
    s.wall("bed_patchwork", f, 3, "S", along=1.35, depth=2.1)
    # 上面床长 2.1 沿 Z -> Z 范围中心 dz = +2.2 减 depth/2... wall 用 depth=2.1 计算中心 dz = 2.8-0.11-1.05 = +1.64 -> 床 Z 范围 dz∈[0.59, 2.69]，dz=0 通路安全 ✓
    s.wall("sewing_machine_table", f, 3, "N", along=-1.8, depth=0.56)
    s.wall("fabric_roll_rack", f, 3, "E", along=-1.4, depth=0.42)
    s.wall("fabric_roll_rack", f, 3, "E", along=0.55, depth=0.42)  # 第二个布卷架在东墙南段（东墙 E 无内门 -> 安全）
    s.wall("dress_form_tailor", f, 3, "W", along=-1.75, depth=0.4)
    s.wall("drawer_chest_white", f, 3, "W", along=1.75, depth=0.48)
    s.wall("note_wall", f, 3, "N", along=1.2, depth=0.05, dy=1.45,
           prompt="读缝纫机旁的手作订单板", note_title="手作坊本周订单",
           note="「3F 小周护士的睡裤腰头改松两寸（夜班穿宽松点舒服）；2F 乐队主唱的演出外套补一颗星形扣子；还有楼顶天文小伙订的‘星云同款’抱枕套——紫色渐变布终于找到了！」")

    # R2 天文爱好者的阁楼观星室
    s.title(f, 4, "小行星 2026-X · 阁楼观星室")
    s.ceiling_lamp(f, 4, state=0)
    s.at("rug_indigo_wave", f, 4, 0.4, 0)
    s.wall("telescope_tripod", f, 4, "E", along=-0.9, depth=0.45)
    s.at("telescope_tripod", f, 4, -2.2, 1.5, yaw=45)  # 第二台小望远镜对西南窗？保留一台主镜 + 星象摆件更干净 -> pop 多余那台
    s.instances.pop()
    s.wall("table_work_big", f, 4, "N", along=1.1, depth=1.0)
    s.at("globe_table", f, 4, 0.6, -2.05, dy=0.83)
    s.at("lamp_desk", f, 4, 1.75, -2.1, dy=0.83, state=1)
    s.wall("heater_electric", f, 4, "N", along=-1.2, depth=0.26, state=1)
    s.at("beanbag_coral", f, 4, 2.2, 0.9)
    s.wall("drawer_chest_3", f, 4, "E", along=1.65, depth=0.5)
    s.wall("bookshelf_oak_a", f, 4, "S", along=-1.6, depth=0.36)
    s.wall("floor_books_piles", f, 4, "W", along=-1.85, depth=0.4)
    s.wall("poster_space", f, 4, "S", along=1.2, depth=0.05, dy=1.35)
    s.wall("lamp_starry_night", f, 4, "E", along=2.1, depth=0.26, dy=0.99, state=1)  # 放抽屉柜顶（0.98 高）E 墙 south along=2.1
    s.at("note_desk_paper", f, 4, 1.15, -1.95, dy=0.85, prompt="读摊开的天文观测日志",
         note_title="观测日志 · 一颗会闪的光点",
         note="「12 月 26 日 晴，22:40。在双子座附近确认了一颗之前星图里没有的慢速移动光点，亮度 11.4 等。查了一晚上轨道资料——也许它真的会是发现名单里的新成员。楼下花店老板娘说，发现那天请她喝桂花茶。」")

    # R0 顶楼旧时光舞厅与钢琴室（71㎡ 大套间，从 R1 连通门进入）
    s.title(f, 2, "薄荷色慢四步 · 顶楼舞厅与琴房")
    s.ceiling_lamp(f, 2, kind="lamp_pendant", dy=2.35)
    s.at("rug_terracotta", f, 2, 0.0, -0.6, tint=[0.85, 0.75, 0.7])
    # 立式钢琴沿 N 墙偏西（不挡中央通路 dx=0）
    s.wall("piano_upright", f, 2, "N", along=-2.2, depth=0.62)
    s.wall("nightstand_oak", f, 2, "N", along=-0.95, depth=0.42)  # 充当琴凳（43cm 高） -> 用 bedside stool 更合适但 nightstand 也行，换 stool
    s.instances.pop()
    s.at("stool_bar_red", f, 2, -2.2, -3.4, yaw=0)  # 琴凳在钢琴正前方
    s.wall("turntable_vinyl", f, 2, "W", along=-2.2, depth=0.45)  # 黑胶唱机放在西墙北段小柜上? turntable 无桌腿 -> 放柜顶
    s.instances.pop()
    s.wall("table_dining_walnut", f, 2, "W", along=-1.5, depth=0.9)
    s.at("turntable_vinyl", f, 2, -3.3, -1.5, dy=0.76, yaw=90, state=0)
    s.wall("sofa_navy_2", f, 2, "E", along=-2.1, depth=0.88)
    s.wall("mirror_wall", f, 2, "E", along=0.0, depth=0.04, dy=0.65)
    s.wall("mirror_wall", f, 2, "E", along=1.1, depth=0.04, dy=0.65)
    s.wall("lamp_floor", f, 2, "W", along=-2.1, depth=0.3, state=1)
    s.wall("lamp_floor", f, 2, "E", along=-2.1, depth=0.3, state=1)
    s.wall("string_lights_fest", f, 2, "S", along=-2.0, depth=0.05, dy=2.5, state=1)
    s.wall("string_lights_fest", f, 2, "S", along=2.0, depth=0.05, dy=2.5, state=1)
    s.wall("plant_fiddle", f, 2, "S", along=2.9, depth=0.82)
    s.at("note_desk_paper", f, 2, -3.25, -1.15, dy=0.77, prompt="读压在黑胶套下的舞会请柬",
         note_title="一张 1987 年的舞会请柬", note="「诚邀林淑琴女士于本周六晚七点，莅临文化宫二楼舞厅，跳一曲慢四步。—— 老周」\n背面有一行很新的钢笔字：『今年的纪念日，我把舞厅搬回了我们的家。淑琴腿脚不好，我们就慢慢地跳。』")


def polish_door_prompts(s: SceneBuilder):
    # 根据 door 位置把门提示改写成房间名，既好看又方便玩家认路
    label_by_ri = {}
    for floor in range(1, 5):
        for ri in range(5):
            label_by_ri[(floor, ri)] = s.room_titles[f"{floor - 1}:{ri}"].split(" · ")[-1]
    for it in s.instances:
        if it["prefab"] != "door_interior":
            continue
        x, _, z = it["pos"]
        f = it["floor"]
        # 判定门邻接的房间
        if abs(x - 2.8) < 0.05:
            if abs(z - 7.1) < 0.05:
                target = "楼梯间"
            elif abs(z - 11.0) < 0.05:
                target = label_by_ri[(f, 0)]
            else:
                target = label_by_ri[(f, 1)]
        elif abs(x - 8.4) < 0.05:
            target = label_by_ri[(f, 3 if abs(z - 11.0) < 0.05 else 4)]
        else:
            target = label_by_ri[(f, 2)]
        it.setdefault("interact", {})
        it["interact"]["prompt"] = f"推开房门 · {target}" if it.get("state", 0) == 0 else f"推开看看 · {target}"
        it["interact"]["promptOff"] = f"带上房门（{target}）"


def main():
    lib = {}
    for part in (build_door_and_decor(), build_lamps(), build_core_furniture(),
                 build_electronics(), build_kitchen_shop_bath(), build_hobby_story(), build_extra_comfort()):
        for k, v in part.items():
            if k in lib:
                raise RuntimeError(f"预制体重复: {k}")
            lib[k] = v

    # 分组写出多个 JSON 文件，方便按主题查阅
    groups = {
        "01_doors_decor.json": ["door_interior", "poster_sunset", "poster_cat", "poster_space", "poster_music", "painting_abstract",
                                "curtain_pair", "shelf_wall_books", "mirror_wall", "clock_wall", "note_wall"],
        "02_lamps.json": ["lamp_ceiling_round", "lamp_pendant", "lamp_desk", "lamp_floor", "lamp_lantern", "fan_ceiling",
                          "lamp_darkroom_red", "lamp_starry_night", "heater_electric"],
        "03_furniture.json": [k for k in build_core_furniture().keys()] + ["shelf_metal_storage"],
        "04_electronics.json": [k for k in build_electronics().keys()],
        "05_kitchen_shop_bath.json": [k for k in build_kitchen_shop_bath().keys()],
        "06_story_props.json": [k for k in build_hobby_story().keys() if k not in build_core_furniture()],
        "07_comfort_textile.json": [k for k in build_extra_comfort().keys()],
    }
    assigned = set()
    for fname, keys in groups.items():
        payload = {"prefabs": {k: lib[k] for k in keys}}
        assigned.update(keys)
        with open(os.path.join(PREFAB_DIR, fname), "w", encoding="utf-8") as fp:
            json.dump(payload, fp, ensure_ascii=False, indent=1)
    missing = set(lib) - assigned
    if missing:
        raise RuntimeError(f"有预制体未分配进输出文件: {missing}")

    s = SceneBuilder()
    build_floors_1_and_2(s)
    build_floors_3_and_4(s)
    # 门放在房间之后生成：读取 roomTitles 写精确门提示（这里手写调用 doors_for_floor 并在 polish 统一命名）
    for floor, closed in [(1, {(1, "C")}), (2, {(0, "C")}), (3, {(1, "D")}), (4, {(3, "C")})]:
        s.doors_for_floor(floor, closed_pairs=closed)
    polish_door_prompts(s)

    scene = {
        "name": "薄荷楼 · 夕坂广场东街 4 号（20 个故事房间）",
        "buildingCenter": [-24.0, -45.5],
        "roomTitles": s.room_titles,
        "instances": s.instances,
    }
    with open(os.path.join(SCENE_DIR, "mint_house.json"), "w", encoding="utf-8") as fp:
        json.dump(scene, fp, ensure_ascii=False, indent=1)
    print(f"生成完成：{len(lib)} 个预制体，{len(s.instances)} 个场景实例，{len(s.room_titles)} 个故事房间标题")


if __name__ == "__main__":
    main()
