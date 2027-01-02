#!/usr/bin/env python3
"""Draws the simple picture set of Knomira: every sprite the database names, as plain shapes.

Original work of this repository, made by code alone. No picture of another game is read.
It lets the game start without an Ingnomia or Gnomoria tilesheet folder, and is used only
when the player has not chosen or installed better pictures.

    python3 prototype/rmlui/art/make_simple_tiles.py content/db/ingnomia.db.sql content/simple-tiles

A tile is 32 by 36: the floor is the diamond in the lower 16 rows, a wall rises 20 rows above it.
"""
import collections
import colorsys
import math
import random
import re
import sqlite3
import sys
import zlib
from pathlib import Path

from PIL import Image, ImageDraw

FLOOR, TOP = 20, 0            # first row of the diamond on the ground and on top of a wall
WOOD, DARKWOOD, STONE = (150, 108, 66), (104, 72, 44), (142, 142, 140)
METAL, CLAY, SOIL = (172, 178, 186), (168, 112, 78), (122, 88, 58)
SKIN, GOBLIN, BONE, LEAF = (226, 178, 140), (104, 148, 74), (222, 214, 190), (74, 128, 58)
CLOTH, GOLD, FIRE = (198, 188, 168), (226, 184, 72), (255, 168, 48)
MONTH = [(104, 158, 66), (98, 158, 60), (92, 156, 54), (88, 150, 50), (94, 146, 48), (112, 146, 50),
         (142, 142, 56), (160, 132, 56), (150, 126, 70), (196, 204, 208), (224, 230, 236), (176, 190, 176)]
MONTHS = {"Spring": 0, "April": 1, "May": 2, "June": 3, "Summer": 4, "August": 5, "September": 6,
          "Autumn": 7, "November": 8, "December": 9, "Winter": 10, "February": 11}
HUES = {"Red": (206, 62, 54), "Blue": (82, 116, 212), "Yellow": (232, 206, 74), "Purple": (154, 86, 190),
        "Orange": (236, 146, 50), "Green": (84, 158, 74), "White": (236, 236, 230), "Pink": (232, 168, 168),
        "Cyan": (92, 196, 204), "Black": (58, 56, 60), "Grey": (150, 156, 162), "Brown": (120, 84, 56)}
PLANTS = {"Carrot": (236, 130, 40), "Onion": (222, 190, 130), "Potato": (176, 136, 84), "Cabbage": (132, 184, 92),
          "Tomato": (214, 58, 44), "Strawberry": (222, 48, 62), "Apple": (206, 48, 42), "Orange": (240, 146, 36),
          "Pumpkin": (232, 126, 32), "Corn": (240, 208, 80), "Grape": (118, 66, 148), "Blackberry": (70, 50, 96),
          "Wheat": (220, 184, 84), "Barley": (212, 188, 104), "Oat": (210, 192, 130), "Millet": (200, 164, 76),
          "Cotton": (240, 240, 236), "Flax": (110, 140, 214), "Woad": (72, 96, 190), "BeetRoot": (150, 42, 82),
          "Radish": (222, 60, 92), "Turnip": (214, 190, 206), "Melon": (126, 176, 70), "Pineapple": (226, 176, 54),
          "Capsicum": (210, 52, 40), "Cauliflower": (236, 232, 212), "Garlic": (238, 232, 222), "Tobacco": (126, 142, 66),
          "DyersWeed": (224, 212, 70), "Sugarbeet": (222, 206, 180), "Rice": (222, 210, 150), "Artichoke": (110, 140, 96)}
ANIMALS = {"Panda": (232, 232, 232), "Rabbit": (176, 150, 122), "Chicken": (240, 236, 226), "Woodlouse": (112, 116, 124),
           "Badger": (110, 110, 112), "Lizzard": (110, 158, 78), "BlackBear": (62, 54, 50), "Llama": (222, 200, 164),
           "Yak": (98, 70, 52), "Emu": (116, 96, 78), "Spider": (60, 50, 62), "Beetle": (52, 70, 58), "Cow": (206, 196, 184),
           "Duck": (222, 214, 120), "Goose": (236, 236, 232), "Shepherd": (150, 108, 62), "CatTabby": (190, 138, 76),
           "CatBlack": (52, 50, 54), "Porcupine": (120, 98, 78), "Fox": (214, 112, 46), "Wolf": (134, 138, 146),
           "Stag": (162, 112, 68), "Roe": (182, 132, 84), "Goat": (216, 208, 192), "Squirrel": (176, 92, 46),
           "Snake": (126, 146, 62), "Donkey": (142, 132, 124), "Sheep": (234, 230, 220), "Mammoth": (120, 82, 56),
           "Sabretooth": (206, 160, 92)}


def shade(color, factor):
    return tuple(max(0, min(255, int(v * factor))) for v in color[:3]) + (255,)


def rng(name):
    return random.Random(zlib.crc32(name.encode()))


def own(name, light=0.72, strong=0.42):
    """A color of its own for everything that has no better one."""
    r, g, b = colorsys.hsv_to_rgb(rng(name).random(), strong, light)
    return int(r * 255), int(g * 255), int(b * 255)


def diamond(y, inset=0):
    return [(15.5, y + inset / 2), (31 - inset, y + 7.5), (15.5, y + 15 - inset / 2), (inset, y + 7.5)]


class Tile:
    def __init__(self, name):
        self.image = Image.new("RGBA", (32, 36), (0, 0, 0, 0))
        self.draw = ImageDraw.Draw(self.image)
        self.random = rng(name)

    def poly(self, points, color, edge=0.6):
        self.draw.polygon(points, fill=shade(color, 1), outline=shade(color, edge) if edge else None)

    def box(self, x0, y0, x1, y1, color, edge=0.55):
        self.draw.rectangle((x0, y0, x1, y1), fill=shade(color, 1), outline=shade(color, edge) if edge else None)

    def ball(self, x, y, rx, ry, color, edge=0.55):
        self.draw.ellipse((x - rx, y - ry, x + rx, y + ry), fill=shade(color, 1), outline=shade(color, edge) if edge else None)

    def line(self, points, color, width=1):
        self.draw.line(points, fill=shade(color, 1), width=width)

    def grain(self, amount=14):
        """A little noise, so that large areas do not look like paper."""
        pixels = self.image.load()
        for y in range(36):
            for x in range(32):
                r, g, b, a = pixels[x, y]
                if a:
                    d = self.random.randint(-amount, amount)
                    pixels[x, y] = tuple(max(0, min(255, v + d)) for v in (r, g, b)) + (a,)

    def floor(self, color, y=FLOOR, edge=0.84):
        self.poly(diamond(y), color, edge)

    def block(self, color, high=20, inset=0):
        """A solid piece on the ground: left side lit, right side in shade."""
        top = FLOOR - high
        a, b, c, d = diamond(top, inset)
        drop = high
        self.poly([d, c, (c[0], c[1] + drop), (d[0], d[1] + drop)], shade(color, .78), .7)
        self.poly([c, b, (b[0], b[1] + drop), (c[0], c[1] + drop)], shade(color, .58), .7)
        self.poly([a, b, c, d], color, .72)

    def bricks(self, high=20):
        for row in range(4, high, 5):
            self.line([(0, FLOOR - high + 7.5 + row), (15.5, FLOOR - high + 15 + row), (31, FLOOR - high + 7.5 + row)], (70, 66, 64))
        for i, x in enumerate((5, 10, 21, 26)):
            base = FLOOR - high + 7.5 + (x / 2 if x < 16 else (31 - x) / 2)
            for row in range(i % 2 * 5, high - 4, 10):
                self.line([(x, base + row), (x, base + row + 4)], (70, 66, 64))

    def ramp(self, color, direction):
        """Solid below a sloping face. The letters say which side is high."""
        high = {"FL": (3, 2), "FR": (1, 2), "BL": (3, 0), "BR": (0, 1)}[direction]
        ground, top = diamond(FLOOR), diamond(TOP)
        face = [top[i] if i in high else ground[i] for i in range(4)]
        self.poly([ground[3], ground[2], face[2], face[3]], shade(color, .76), .7)
        self.poly([ground[2], ground[1], face[1], face[2]], shade(color, .58), .7)
        self.poly(face, shade(color, .92), .72)


def material(name):
    for words, color in (
            (("Grass",), MONTH[4]), (("Soil", "Tilled", "Planted"), SOIL), (("Clay", "Ceramic"), CLAY),
            (("Thatch", "Straw", "Hay"), (204, 176, 96)), (("Bone", "Skull", "Skeleton"), BONE),
            (("Metal", "Steam", "Pipe", "Valve", "Gear", "Anvil", "Axle", "Iron"), METAL),
            (("Plank", "Wood", "Log", "Scaffold", "Picket", "Crate", "Barrel", "Keg", "Table", "Bench", "Stand", "Rack",
              "Chair", "Stool", "Cart", "Loom", "Shelf", "Cabinet", "Dresser", "Chest", "Stall", "Wheel", "Windmill", "Stock"), WOOD),
            (("Stone", "Block", "Rock", "Carved", "Engraved", "Statue", "Furnace", "Kiln", "Forge", "Hearth", "Stove", "Well"), STONE)):
        if any(w in name for w in words):
            return color
    return own(name)


def month(name):
    for word, number in MONTHS.items():
        if f"_{word}" in name:
            return MONTH[number]
    return None


def direction(name):
    found = re.search(r"(FL|FR|BL|BR)$", name)
    return found.group(1) if found else "FR"


def person(t, name, skin, cloth):
    """Parts of a body, drawn where they meet: everybody is put together from these."""
    back = "Back" in name or name.endswith("BR")
    left = "Left" in name
    armor = METAL if "Plate" in name or "Chain" in name else (122, 84, 52) if "Leather" in name else None
    if "Head" in name or "Helmet" in name:
        if armor or "Helmet" in name:
            t.draw.pieslice((10, 9, 21, 21), 180, 360, fill=shade(armor or METAL, 1), outline=shade(armor or METAL, .5))
        else:
            t.ball(15.5, 15, 5, 5, skin)
            if not back:
                for x in (13, 17):
                    t.draw.point((x, 15), fill=(30, 24, 22, 255))
                t.draw.point((15, 17), fill=shade(skin, .75))
    elif "FacialHair" in name or "Beard" in name:
        size = 1 + rng(name).randint(1, 4)
        t.draw.pieslice((12, 14 - size // 2, 19, 18 + size), 0, 180, fill=(236, 236, 236, 255), outline=(150, 150, 150, 255))
    elif "Hair" in name:
        kind = rng(name.replace("Back", "")).randint(0, 3)
        t.draw.pieslice((10, 8 - kind % 2, 21, 20 + kind), 180, 360, fill=(236, 236, 236, 255), outline=(150, 150, 150, 255))
        if kind > 1 or back:
            t.box(10, 14, 11 + 9 * back, 18, (226, 226, 226), .7)
    elif "Arm" in name and "Armor" != name[-5:] or "Hand" in name or "ArmArmor" in name:
        x = 20 if left else 9
        y0, y1 = (27, 29) if "Hand" in name else (21, 27)
        t.box(x, y0, x + 2, y1, armor or (skin if "Hand" in name else cloth))
    elif any(w in name for w in ("Foot", "Feet", "Leg", "Boots")):
        for x in ([17] if left else [12] if "Right" in name else [12, 17]):
            t.box(x, 30, x + 3, 33, armor or (88, 62, 42))
    else:
        t.poly([(12, 20), (19, 20), (21, 30), (10, 30)], armor or cloth, .5)
        if not back and not armor:
            t.line([(11, 27), (20, 27)], DARKWOOD)


def animal(t, name, color):
    back, young = "Back" in name or name.endswith(("BL", "BR")), "Young" in name
    size = .68 if young or any(w in name for w in ("Rabbit", "Chicken", "Duck", "Squirrel", "Woodlouse", "Cat", "Snake", "Beetle", "Porcupine")) else 1
    if name.startswith("Mammoth"):
        size = 1.4
    w, h = 8 * size, 4.5 * size
    x, y = 15.5, 28 - h
    for leg in (-.7, -.3, .35, .7):
        t.line([(x + leg * w, y + h * .5), (x + leg * w, 32)], shade(color, .6), 2 if size >= 1 else 1)
    t.ball(x, y, w, h, color)
    side = 1 if back else -1
    t.ball(x + side * w * .95, y - h * .8, 3.2 * size, 2.9 * size, color)
    if not back:
        t.draw.point((int(x + side * w * 1.1), int(y - h * .9)), fill=(20, 18, 18, 255))
    if name.startswith(("Stag", "Goat", "Cow", "Yak")) and not young:
        t.line([(x + side * w, y - h * 1.3), (x + side * w * 1.25, y - h * 2.2)], BONE)
        t.line([(x + side * w * .8, y - h * 1.3), (x + side * w * .6, y - h * 2.2)], BONE)


def tree(t, name):
    """Parts of large trees fill their tile, so that a crown is one body of leaves."""
    color = {"Pine": (48, 96, 62), "Oak": (72, 118, 48), "Willow": (116, 146, 72), "Birch": (120, 158, 70)}.get(
        re.match(r"(Pine|Oak|Willow|Birch|Apple|Orange)", name).group(1) if re.match(r"(Pine|Oak|Willow|Birch|Apple|Orange)", name) else "", (82, 132, 52))
    bark = (222, 218, 206) if name.startswith("Birch") else DARKWOOD
    fruit = HUES["Red"] if name.startswith("Apple") else HUES["Orange"]
    if name == "Sapling" or name.endswith("Sapling"):
        t.line([(15, 33), (15, 25)], DARKWOOD)
        t.ball(15, 24, 4, 5, LEAF)
    elif "Trunk" in name or name.endswith(("Bottom",)) or name == "Oak":
        t.box(12, 2, 19, 31, bark, .6)
        t.line([(14, 4), (14, 28)], shade(bark, .8))
    elif re.search(r"(Apples|Oranges|Apple\d|Orange\d)$", name):
        for _ in range(4):
            t.ball(t.random.randint(7, 24), t.random.randint(8, 26), 1.6, 1.6, fruit)
    elif "NoLeaves" in name:
        t.line([(15, 34), (15, 12)], bark, 3)
        for dx, dy in ((-8, 8), (8, 10), (-5, 3), (6, 4)):
            t.line([(15, 20), (15 + dx, dy + 6)], bark)
    else:
        for _ in range(17):
            x, y = t.random.randint(6, 25), t.random.randint(7, 27)
            t.ball(x, y, t.random.randint(4, 7), t.random.randint(3, 6), shade(color, t.random.uniform(.78, 1.18)), .78)


def plant(t, name):
    base = re.sub(r"(PlantWithFruit|WithFruit|Plant|Young)$", "", name)
    color = next((c for key, c in PLANTS.items() if base.startswith(key)), own(base, .8, .6))
    grows = name != base
    if base.startswith("Flower"):
        color, grows = own(base, .92, .62), True
    if not grows:
        for dx, dy in ((-3, 1), (3, 1), (0, -2)):
            t.ball(15.5 + dx, 28 + dy, 2.6, 2.4, color)
        return
    tall = base in ("Wheat", "Barley", "Oat", "Millet", "Corn", "Rice", "Flax", "Sugarcane")
    for dx in (-7, -3, 1, 5, 8):
        h = (13 if tall else 7) + t.random.randint(-1, 2)
        lean = t.random.randint(-1, 1)
        t.line([(15 + dx, 31 - abs(dx) // 3), (15 + dx + lean, 31 - h)], shade(LEAF, t.random.uniform(.85, 1.25)), 1 if tall else 2)
        if "WithFruit" in name or base.startswith("Flower") and "Young" not in name:
            t.ball(15 + dx + lean, 31 - h, 1.5, 2.4 if tall else 1.6, color)


def flame(t, name, x=15.5, y=17, size=1.0):
    step = int(name[-1]) if name[-1].isdigit() else int(re.search(r"(\d)(?:FR|BL|BR|FL)$", name).group(1)) if re.search(r"(\d)(?:FR|BL|BR|FL)$", name) else 1
    lean = (-1, 0, 1, 0)[step % 4]
    t.poly([(x - 3 * size, y), (x + lean, y - (7 + step % 2) * size), (x + 3 * size, y), (x, y + 3 * size)], FIRE, .8)
    t.ball(x, y, 1.4 * size, 2 * size, (255, 236, 150), None)


def weapon(t, name):
    held = name.startswith("Gnome")
    x, y = ((20 if "Left" in name else 10), 24) if held else (15.5, 27)
    handle, head = DARKWOOD, METAL
    only_base, whole = "Base" in name, held or "Head" not in name and "Blade" not in name
    if only_base or whole:
        t.line([(x, y + 4), (x, y - 8)], handle, 2)
    if only_base:
        return
    if "Sword" in name or "Claymore" in name:
        t.line([(x, y), (x, y - 13 if "Claymore" in name else y - 10)], head, 2)
        t.line([(x - 2, y), (x + 3, y)], GOLD)
    elif "Axe" in name and "Pick" not in name:
        t.poly([(x, y - 9), (x - 5, y - 11), (x - 5, y - 3), (x, y - 5)], head, .5)
    elif "Pick" in name:
        t.draw.arc((x - 6, y - 10, x + 6, y), 190, 350, fill=shade(head, 1), width=2)
    elif "ammer" in name:
        t.box(x - 4, y - 11, x + 4, y - 7, head)
    elif "Shield" in name:
        t.ball(x, y, 4, 5, WOOD)
        t.ball(x, y, 1, 1, METAL)
    elif "row" in name or "Pistol" in name or "blunderbuss" in name.lower() or "Bow" in name:
        t.line([(x - 5, y - 4), (x + 5, y - 4)], head, 1)
    elif "Torch" in name:
        flame(t, name, x, y - 10, .7)


def furniture(t, name):
    if name == "Crib":
        t.poly([(4, 27), (15.5, 21), (28, 27), (16, 33)], (232, 226, 210))
        t.ball(11, 26, 3, 2, (250, 250, 250))
        for x0, y0, x1, y1 in ((4, 21, 16, 27), (28, 21, 16, 27), (4, 21, 15, 15), (28, 21, 15, 15)):
            t.line([(x0, y0), (x1, y1)], DARKWOOD, 2)
            for i in range(5):
                x, y = x0 + (x1 - x0) * i / 4, y0 + (y1 - y0) * i / 4
                t.line([(x, y), (x, y + 6)], WOOD)
        return
    STONE, GOLD = (168, 166, 160), (224, 184, 84)
    def block(x0, y0, w, h, color):  # a stone slab, seen like the tiles
        t.poly([(x0, y0), (x0 + w, y0 - w / 2), (x0 + 2 * w, y0), (x0 + w, y0 + w / 2)], color)
        t.poly([(x0, y0), (x0 + w, y0 + w / 2), (x0 + w, y0 + w / 2 + h), (x0, y0 + h)], shade(color, .78))
        t.poly([(x0 + w, y0 + w / 2), (x0 + 2 * w, y0), (x0 + 2 * w, y0 + h), (x0 + w, y0 + w / 2 + h)], shade(color, .6))
    if name == "Tomb":           # a low coffin with a headstone
        t.poly([(4, 8), (9, 4), (14, 6), (14, 22), (4, 27)], shade(STONE, .9))
        t.line([(9, 9), (9, 17)], shade(STONE, .5))
        t.line([(6, 13), (12, 11)], shade(STONE, .5))
        t.poly([(8, 25), (17, 20), (29, 26), (20, 31)], STONE)
        t.poly([(8, 25), (20, 31), (20, 35), (8, 29)], shade(STONE, .75))
        t.poly([(20, 31), (29, 26), (29, 30), (20, 35)], shade(STONE, .58))
        return
    if name == "Monument":       # a wall full of writing
        t.poly([(3, 10), (20, 2), (29, 6), (12, 14)], STONE)
        t.poly([(3, 10), (12, 14), (12, 33), (3, 28)], shade(STONE, .62))
        t.poly([(12, 14), (29, 6), (29, 25), (12, 33)], shade(STONE, .85))
        for i in range(5):
            t.line([(14, 17 + 3 * i), (27 - 3 * (i % 2), 11 + 3 * i + 1.4 * (i % 2))], shade(STONE, .45))
        return
    if name == "VictoryStatue":  # a hero with a raised sword
        block(6, 27, 10, 3, STONE)
        for x in (13, 18):
            t.box(x, 18, x + 2, 26, GOLD)
        t.box(12, 11, 20, 19, GOLD)
        t.ball(16, 7, 3.4, 3.4, GOLD)
        t.poly([(13, 5), (16, -1), (19, 5)], shade(GOLD, .8))
        t.line([(20, 12), (25, 8)], shade(GOLD, .8), 2)
        t.line([(25, 9), (27, 0)], (226, 230, 236), 2)
        t.line([(12, 12), (8, 17)], shade(GOLD, .8), 2)
        return
    if name == "WeaponAltar":    # a weapon across a block
        block(5, 23, 11, 5, STONE)
        t.poly([(9, 23), (16, 19.5), (23, 23), (16, 26.5)], HUES["Red"])
        t.line([(7, 20), (23, 24)], DARKWOOD, 2)
        t.poly([(21, 17), (27, 19), (26, 28), (21, 26)], (214, 220, 228))
        return
    if name == "TrophyMount":    # antlers on a shield
        t.poly([(7, 32), (16, 27), (25, 32), (16, 35)], shade(STONE, .8))
        t.box(15, 20, 17, 31, DARKWOOD)
        t.poly([(8, 9), (24, 9), (23, 19), (16, 25), (9, 19)], DARKWOOD)
        t.ball(16, 15, 3.6, 5, (150, 112, 74))
        t.ball(14.6, 13, .8, .8, (20, 20, 20), None)
        t.ball(17.4, 13, .8, .8, (20, 20, 20), None)
        for side in (-1, 1):
            t.line([(16 + 2 * side, 10), (16 + 7 * side, 3), (16 + 11 * side, 1)], (240, 228, 200), 2)
            t.line([(16 + 7 * side, 3), (16 + 6 * side, -1)], (240, 228, 200))
        return
    t.poly([(3, 20), (18, 12), (29, 18), (14, 26)], WOOD)
    t.poly([(3, 20), (14, 26), (14, 34), (3, 28)], shade(WOOD, .78))
    t.poly([(14, 26), (29, 18), (29, 26), (14, 34)], shade(WOOD, .58))
    if name == "CareDesk":      # a feeding bottle and folded cloth
        t.box(18, 11, 21, 17, (244, 244, 240))
        t.ball(19.5, 10, 1.4, 1.4, HUES["Pink"])
        t.poly([(8, 20), (13, 17), (17, 19), (12, 22)], HUES["Cyan"])
    elif name == "TeachDesk":   # an open book and a globe
        t.poly([(8, 19), (14, 16), (19, 19), (13, 22)], (244, 240, 226))
        t.line([(11, 17), (16, 20)], DARKWOOD)
        t.ball(22, 14, 3, 3, HUES["Blue"])
        t.ball(21, 13, 1, 1, HUES["Green"], None)
    else:                       # a board with names
        t.poly([(16, 5), (27, 10), (27, 18), (16, 13)], DARKWOOD)
        for row in (7, 9, 11):
            t.line([(18, row), (25, row + 3)], (240, 232, 206))


def paint(name, sheet):
    t = Tile(name)
    color = month(name)
    if re.match(r"^(Empty|empty|PlantDummy|PlaceHolder)", name):
        return t.image
    if sheet == "seasonalgrass.png":
        m = int(name.split("_")[2]) if name.count("_") == 2 and name.split("_")[2].isdigit() else 4
        t.floor(MONTH[m % 12], edge=.94)
        t.grain(9)
        for _ in range(4):
            x = t.random.randint(8, 23)
            y = 28 + t.random.randint(-3, 3)
            t.line([(x, y), (x, y - 2)], shade(MONTH[m % 12], 1.18))
    elif sheet == "mushroom_biome_grass.png" and name.startswith("MushroomGrass") and "Detail" not in name:
        t.floor((116, 92, 138))
        t.grain(10)
    elif "Ramp" in name:
        color = color or ((116, 92, 138) if "Mushroom" in name else material(name))
        way = direction(name)
        if "Top" in name:
            # What is seen of a ramp from the level above: the rim of the slope.
            t.poly(diamond(FLOOR, 2), shade(color, .62), .7)
        else:
            t.ramp(color, way)
        t.grain(8)
    elif "Stairs" in name or "Stair" in name:
        color = material(name) if "Block" in name or "Plank" in name else STONE
        if "Top" in name:
            t.poly(diamond(FLOOR, 2), shade(color, .6), .6)
        else:
            for step in range(5):
                a, b, c, d = diamond(FLOOR - 4 * step - 2, 0)
                f = step / 5
                mix = lambda p, q: (p[0] + (q[0] - p[0]) * f, p[1] + (q[1] - p[1]) * f)
                face = [a, b, mix(c, b), mix(d, a)]
                t.poly(face, shade(color, .75 + .07 * step), .6)
    elif name.startswith(("WaterFloor", "LavaFloor")):
        t.floor((58, 104, 176) if "Water" in name else (232, 96, 30), edge=.95)
    elif name.startswith("Water") and "Wall" in name:
        side = [(15.5, 15), (31, 7.5), (31, 27.5), (15.5, 35)] if "Right" in name else [(0, 7.5), (15.5, 15), (15.5, 35), (0, 27.5)]
        t.poly(side, (48, 88, 156), .95)
    elif "Selection" in name or name == "MiningJobWall":
        if "Floor" in name:
            t.draw.polygon(diamond(FLOOR), fill=(255, 255, 255, 150 if "Solid" in name else 70), outline=(255, 255, 255, 255))
        else:
            t.block((236, 236, 236))
            # A cage around the marked tile, so that what is marked stays visible.
            pixels = t.image.load()
            top = diamond(FLOOR - 20)
            cage = Image.new("1", t.image.size)
            pen = ImageDraw.Draw(cage)
            pen.line([*top, top[0]], fill=1)
            for corner in top[1:]:
                pen.line([corner, (corner[0], corner[1] + 20)], fill=1)
            pen.line([(0, FLOOR + 7.5), (15.5, FLOOR + 15), (31, FLOOR + 7.5)], fill=1)
            for y in range(36):
                for x in range(32):
                    if pixels[x, y][3] and not cage.getpixel((x, y)) and (x + 2 * y) % 4:
                        pixels[x, y] = (0, 0, 0, 0)
    elif sheet == "terrain.png" and "Floor" in name or name in ("TilledSoil", "PlantedSoil"):
        part = re.search(r"Floor(25|50|75)$", name)
        color = (shade(SOIL, .86) if "Soil" in name and "Rough" not in name else (214, 214, 212) if re.search("PlankFloor|RoughStone|BlockFloor", name) else material(name))
        t.floor(color, edge=.78)
        t.grain(7)
        if "Plank" in name or "Wood" in name or "Log" in name or "ille" in name or "Planted" in name:
            for k in (3, 6, 9, 12):
                t.line([(1 + k, 27.5 - k / 2), (16.5 + k, 35 - k / 2)], shade(color, .76))
        elif "Block" in name or "Engraved" in name or "Carved" in name:
            t.line([(7.5, 31), (23, 24)], shade(color, .76))
            t.line([(7.5, 24), (23, 31)], shade(color, .76))
        if part:
            t.image.putalpha(t.image.getchannel("A").point(lambda a: a * int(part.group(1)) // 100))
    elif sheet == "terrain.png" and "Wall" in name:
        part = re.search(r"Wall(25|50|75)$", name)
        high = 20 * int(part.group(1)) // 100 if part else 6 if "Short" in name else 20
        color = (218, 218, 216) if re.search("PlankWall|RoughStoneWall$|BlockWall100|Fancy", name) else material(name)
        t.block(color, high)
        t.grain(7)
        if "Plank" in name or "Wood" in name or "Log" in name:
            for row in range(4, high, 5):
                t.line([(0, FLOOR - high + 7.5 + row), (15.5, FLOOR - high + 15 + row), (31, FLOOR - high + 7.5 + row)], shade(color, .5))
        elif "Block" in name or "Engraved" in name or "Ceramic" in name:
            t.bricks(high)
    elif name in ("EmbeddedOre", "EmbeddedGem"):
        for _ in range(8):
            x = t.random.randint(3, 28)
            y = t.random.randint(14, 24)
            t.ball(x, y, 1.6, 1.6, (240, 240, 240) if "Gem" in name else (210, 210, 210))
    elif "Flame" in name:
        flame(t, name, y=(24 if "Brazier" in name or "Ground" in name else 14))
    elif "Torch" in name or name.startswith("Brazier"):
        t.line([(15, 32), (15, 17 if "Big" in name or "Wall" in name else 25)], DARKWOOD, 2) if not name.startswith("Gnome") else weapon(t, name)
        if name.startswith("Brazier"):
            t.ball(15.5, 25, 5, 2.5, METAL)
    elif sheet == "multitrees.png" or name in ("Oak",):
        tree(t, name)
    elif sheet == "plants.png":
        if name.startswith("BeeHive"):
            t.block((214, 176, 92), 12, 10)
        elif name.startswith("PlantGrow"):
            for dx in (-6, 0, 6):
                t.line([(15 + dx, 30), (15 + dx, 30 - 2 * int(name[-1]))], LEAF)
        elif "Mushroom" in name:
            t.line([(15, 32), (15, 26)], CLOTH, 2)
            t.ball(15.5, 25, 5, 3, own(name, .8, .5))
        else:
            plant(t, name)
    elif sheet == "seasonaldetails.png":
        word = re.match(r"(Red|Blue|Yellow|Purple|Orange|White)?(Flower|Mushroom|Stone)", name)
        color = HUES.get(word.group(1) or "", STONE) if word else STONE
        for _ in range(3):
            x = t.random.randint(8, 23)
            y = t.random.randint(25, 31)
            if word and word.group(2) == "Stone":
                t.ball(x, y, 2.4, 1.6, color)
            else:
                t.line([(x, y + 2), (x, y)], LEAF if word and word.group(2) == "Flower" else CLOTH)
                t.ball(x, y - 1, 1.5, 1.2, (236, 240, 244) if "Snow" in name else color, .8)
    elif sheet == "mushrooms.png" or name.startswith(("Crystal", "MushroomGrassDetail")):
        big = sheet == "mushrooms.png" and not name.startswith("Mushroom1")
        color = own(name.split("_")[0], .74, .5)
        if big:
            t.ball(15.5, 18, 14, 11, color)
            for _ in range(5):
                t.ball(t.random.randint(7, 24), t.random.randint(11, 24), 1.6, 1.3, CLOTH, None)
        else:
            t.line([(15, 32), (15, 24)], CLOTH, 2)
            t.ball(15.5, 23, 6, 4, color)
    elif sheet == "gnomes.png" and not re.search(r"(Sword|Wheelbarrow|Cart|Bag|Bucket|FishingRod)", name):
        person(t, name, SKIN, (176, 176, 176) if "Shirt" in name else (116, 128, 150))
    elif sheet == "goblin.png":
        person(t, name, GOBLIN, (128, 86, 58) if "Cloth" in name else GOBLIN)
    elif sheet == "mobs.png" or re.match(r"^(Ogre|BlueOgre|Mant|Beetle(Torso|Head)|Zombie|Skeleton|Golem|Goblin(Cloth)?)", name) and "Tunnel" not in name and "Core" not in name:
        legend = re.match(r"Legend([A-Za-z]+?)(\d)", name)
        skin = (BONE if "Skeleton" in name else (128, 150, 108) if "Zombie" in name else (96, 74, 120) if "Mant" in name
                else (110, 132, 190) if "Blue" in name else GOBLIN if "Goblin" in name else (172, 140, 96) if "Ogre" in name
                else {"ClayGolem": CLAY, "IronGolem": METAL, "GoldGolem": GOLD}.get(legend.group(1), own(legend.group(1), .6, .4)) if legend else STONE)
        if legend:
            part = ("Torso", "Head", "RightArm", "LeftArm", "RightFoot", "LeftFoot")[int(legend.group(2)) % 6]
            person(t, part + ("Back" if name.endswith("Back") else ""), skin, shade(skin, .85))
            big = t.image.resize((44, 50), Image.NEAREST)
            t.image = big.crop((6, 13, 38, 49))
        else:
            person(t, name, skin, shade(skin, .82))
    elif sheet == "automatons.png" and "Core" not in name:
        person(t, name.replace("FR", "").replace("BR", "Back"), (226, 226, 228), (206, 206, 210))
    elif sheet == "animals.png" and not name.startswith("Shed"):
        animal(t, name, next((HUES[w] for w in HUES if name.startswith(("Sheep" + w, "Pig" + w, w + "Fish"))), None)
               or next((c for key, c in ANIMALS.items() if name.startswith(key)), HUES["Pink"] if name.startswith("Pig") else own(name.replace("Back", ""))))
    elif sheet == "multicreatures.png":
        animal(t, name, next(c for key, c in ANIMALS.items() if name.startswith(key)))
    elif sheet == "knomira.png":  # furniture of this game alone
        furniture(t, name)
    elif sheet == "mushroom_biome_zygs.png":
        t.ball(15.5, 24, 6, 7, HUES["Blue" if "Blue" in name else "Red"])
        t.ball(13, 22, 1, 1.4, (250, 250, 250), None)
    elif sheet in ("weapons_armour.png", "weapons-armour-UI-large.png"):
        plain = name.replace("UI", "")
        if re.search("Armor|Slot", plain):
            part = re.sub(r".*(Head|Chest|Arms|Hands|Legs|Feet|Shield|Neck|Potion|Ring|Weapon|Back)$", r"\1", plain)
            color = (78, 90, 98) if "Slot" in plain else BONE if "Bone" in plain else (122, 84, 52) if "Leather" in plain else METAL
            shape = {"Head": [(10, 30), (10, 23), (15.5, 19), (21, 23), (21, 30)], "Chest": [(9, 20), (22, 20), (20, 32), (11, 32)],
                     "Legs": [(10, 20), (21, 20), (21, 33), (17, 33), (15.5, 24), (14, 33), (10, 33)]}.get(part, [(10, 24), (21, 24), (21, 31), (10, 31)])
            t.poly(shape, color, .5)
        elif not re.match(r"^\d*$", plain):
            weapon(t, plain)
    elif re.search(r"(Sword|Axe|Hammer|hammer|Pickaxe|Shield|Claymore|Crossbow|Blunderbuss|Pistol|Helmet|Breastplate)", name) and "Table" not in name and "Trap" not in name:
        weapon(t, name)
    elif name.startswith("Status") or name == "ThoughtBubble":
        if name == "ThoughtBubble":
            t.ball(16, 10, 11, 8, (246, 246, 246))
            t.ball(9, 21, 2, 2, (246, 246, 246))
        else:
            t.ball(16, 10, 5, 5, {"Tired": HUES["Blue"], "Sleeping": (70, 74, 140), "Thirsty": (84, 156, 226), "Hungry": (196, 128, 60), "Combat": HUES["Red"]}[name[6:]])
    elif "Blood" in name:
        for _ in range(5 if "Little" in name else 11):
            t.ball(t.random.randint(8, 23), t.random.randint(25, 31), 1.6, 1, (150, 26, 24), None)
    elif "Sail" in name:
        t.poly([(2, 30), (28, 4), (31, 8), (6, 34)], CLOTH if "Cloth" in name else WOOD, .6)
    elif re.search(r"(Barrel|Keg|Bucket|Vat|Tub|Pot|Jar|Bottle|Tea|Milk|Wine|Beer|Cider|Vinegar|Preserve|Well)", name) and "Table" not in name:
        small = sheet != "workshops.png" and not re.search(r"(Tub|Well|Barrel)", name)
        color = own(name, .78, .55) if sheet == "food_drink_ingredients.png" or "Glass" in name else material(name) if "Well" in name else WOOD
        w, h = (3.5, 7) if small else (8, 9)
        t.box(15.5 - w, 31 - h, 15.5 + w, 31, color)
        t.ball(15.5, 31 - h, w, w / 2.6, shade(color, 1.15))
    elif re.search(r"(Table|Bench|Stand|Counter|Desk)", name) and "Top" not in name or "Market" in name and "Top" not in name:
        t.block(material(name), 11, 3)
    elif re.search(r"(Furnace|Kiln|Forge|Stove|Hearth|Boiler|Cabinet|Dresser|Bookshelf|Chest|Crate|Statue|Pillar|Anvil|GiantStone|Mill|Press|Shed|Stall|Rack|Loom|WindmillBase)", name) and "Top" not in name:
        t.block(material(name), 18 if re.search(r"(Furnace|Kiln|Cabinet|Bookshelf|Statue|Pillar|Windmill|Shed)", name) else 11, 4)
    elif re.search(r"(Bed|Mattress)", name):
        sheets = "Sheets" in name or "Mattress" in name
        t.block((230, 230, 232) if sheets else material(name) if "Bone" in name else WOOD, 7 if sheets else 4, 6 if sheets else 3)
        if sheets:
            t.ball(10, 20, 4, 2, (246, 246, 246), .8)
    elif "Chair" in name or "Stool" in name:
        t.block(material(name), 6, 16)
        t.box(*((8, 15, 12, 26) if name.endswith("FR") else (19, 15, 23, 26)), material(name))
    elif "Door" in name or "Hatch" in name:
        if "Hatch" in name:
            t.poly(diamond(FLOOR, 6), DARKWOOD if "Open" in name else WOOD, .5)
        else:
            left = "Left" in name.replace("OpenLeft", "")
            t.poly([(4, 11), (16, 5), (16, 27), (4, 33)] if left else [(16, 5), (28, 11), (28, 33), (16, 27)], material(name), .5)
    elif "Fence" in name:
        for x in (4, 12, 20, 27):
            t.box(x, 18 + abs(x - 15) // 3, x + 2, 31 - abs(x - 15) // 4, material(name))
    elif name.startswith("Painting"):
        t.box(8, 10, 23, 22, GOLD)
        t.box(10, 12, 21, 20, own(name))
    elif re.search(r"(Bread|Meat|Sausage|Sandwich|Cheese|Egg|Pie|Biscuit|Fruit|Omelette|Fish|Bird|Sugar|Candy|Vegetable)", name):
        t.ball(15.5, 28, 5, 3.4, (150, 58, 48) if "Meat" in name or "Sausage" in name else (240, 236, 220) if "Egg" in name or "Sugar" in name else (238, 206, 92) if "Cheese" in name else (206, 152, 84))
        t.line([(12, 27), (18, 26)], CLOTH)
    elif re.search(r"(Plank|RawWood|WoodPile|CrateLog)", name):
        for k in range(3):
            t.poly([(5, 28 - 3 * k), (20, 22 - 3 * k), (26, 25 - 3 * k), (11, 31 - 3 * k)], WOOD, .55)
    elif re.search(r"(Raw|Pile|Rubble|Coal|Ore|Stones|Block|Silica|Rock)", name):
        color = (52, 50, 54) if "Coal" in name else SOIL if "Soil" in name else (190, 184, 176) if "Hide" not in name else (162, 118, 76)
        for dx, dy, r in ((-5, 1, 4), (4, 2, 4), (0, -2, 5)):
            t.ball(15.5 + dx, 28 + dy, r, r * .75, color)
    elif re.search(r"(Bar|Ingot|Coin|Gem|Bolt|Gear|Spring|Core|Chisel|Wrench|Blade|Trap|Lever|Handcrank)", name):
        color = (214, 214, 220) if "Bar" == name else GOLD if "Coin" in name or "Jewel" in name else METAL
        if "Gear" in name or "Blade" in name:
            t.ball(15.5, 27, 7, 4, color)
            t.ball(15.5, 27, 2, 1.2, shade(color, .5))
        elif "Lever" in name or "Handcrank" in name:
            t.block(STONE, 4, 14)
            t.line([(15, 26), (21 if "Off" in name else 10, 14)], DARKWOOD, 2)
        else:
            t.poly([(8, 28), (19, 23), (24, 26), (13, 31)], color, .5)
    elif re.search(r"(Cloth|Hide|Leather|Sack|Bag|Fiber|Thread|Bandage|Hay|Straw|Mat|Dye|Pigment|Sheet|Paper|Blueprint)", name):
        t.ball(15.5, 27, 6, 5, own(name, .76, .34) if re.search("Dye|Pigment|Cloth", name) else (186, 156, 108))
        t.line([(13, 23), (18, 23)], DARKWOOD)
    elif "Pipe" in name or "Axle" in name or "Piston" in name:
        t.line([(2, 26), (29, 26)] if re.search(r"(EW|West|East|FR)", name) else [(15, 18), (15, 33)], METAL, 3)
    elif "Pentagram" in name or "Sparkle" in name:
        t.draw.ellipse((6, 21, 25, 33), outline=(200, 120, 240, 255))
    elif "TableTop" in name or "Top" in name:
        t.ball(15.5, 17, 5, 3, own(name))
        t.box(11, 13, 14, 17, METAL)
    else:
        t.block(material(name), 7, 14)
    return t.image


def main():
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    data = sqlite3.connect(":memory:")
    data.executescript(source.read_text(encoding="utf-8"))
    sheets = collections.defaultdict(list)
    for name, where, sheet in data.execute("select ID, SourceRectangle, Tilesheet from BaseSprites order by rowid"):
        sheets[sheet].append((name, *map(int, where.split())))
    target.mkdir(parents=True, exist_ok=True)
    for sheet, rows in sorted(sheets.items()):
        picture = Image.new("RGBA", (max(x + w for _, x, _, w, _ in rows), max(y + h for _, _, y, _, h in rows)), (0, 0, 0, 0))
        blank = {(x, y) for name, x, y, _, _ in rows if name == "empty"}  # shared with a last frame that shows nothing
        for name, x, y, w, h in rows:
            if (x, y) in blank:
                continue
            tile = paint(name, sheet).convert("RGBA")
            if (w, h) != tile.size:
                tile = tile.crop((0, 0, w, h)) if w == 32 and h < 36 else tile.resize((w, h), Image.NEAREST)
            picture.paste(tile, (x, y))
        picture.save(target / sheet, optimize=True)
    print(len(sheets), "sheets,", sum(map(len, sheets.values())), "pictures in", target)


if __name__ == "__main__":
    main()
