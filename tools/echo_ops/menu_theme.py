#!/usr/bin/env python3
"""Draws Echo Ops' look for the menus: the pictures that every screen in
port/assets/menus/ce shares (panels, rows, buttons, titles), the main menu's
rows and the picture behind them all. Run it again after changing it:

    python3 tools/echo_ops/menu_theme.py

It needs Pillow and NumPy, and the fonts in port/assets/fonts. Everything is
its own drawing; the pictures it does not name are recolored from OpenCE's."""
import json
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[2]
MENUS = ROOT / "port/assets/menus"
CE = MENUS / "ce"
SHELL = CE / "shell/bitmaps"
PORT = CE / "port"
FONT = ROOT / "port/assets/fonts/Overpass-900.ttf"
ICE, STEEL, AMBER = (226, 234, 242), (150, 166, 182), (255, 176, 58)
PANEL, INNER = (9, 13, 19), (20, 27, 36)

TITLES = {
    "header_load_game": "LOAD GAME", "header_choose_difficulty": "DIFFICULTY", "header_select_gametype": "GAME TYPE",
    "header_direct_ip": "DIRECT LINK", "header_multiplayer": "CUSTOM GAMES", "header_filters": "FILTERS",
    "header_internet": "INTERNET", "header_lan": "LOCAL NETWORK", "header_select_map": "SELECT MAP",
    "header_server_settings": "GAME SETUP", "header_select_profile": "PROFILES", "header_indicator_options": "INDICATORS",
    "header_item_options": "ITEMS", "header_gametype_name": "GAME TYPE NAME", "header_player_options": "PLAYERS",
    "header_rules": "RULES", "header_edit_multiplayer_gametype": "EDIT GAME TYPE", "header_set_options": "OPTIONS",
    "header_select_gametype_to_edit": "GAME TYPES", "header_teamplay_options": "TEAMS", "header_vehicle_options": "VEHICLES",
    "header_profile_audio_settings": "AUDIO", "header_profile_color": "COLOR",
    "header_profile_controller_setting": "CONTROLLER", "header_profile_controls_settings": "KEYBOARD",
    "header_edit_profile_settings": "SETTINGS", "header_profile_mouse_settings": "MOUSE", "header_profile_name": "NAME",
    "header_profile_network_settings": "NETWORK", "header_profile_video_settings": "VIDEO", "header_load_level": "MISSIONS",
    "header_enter_name": "ENTER NAME", "header_mods": "MODS", "header_player_2": "PLAYER 2",
    "header_direct_link": "DIRECT LINK", "header_password": "PASSWORD", "header_server_browser": "GAMES",
    "header_add_player": "ADD PLAYER", "header_lobby": "LOBBY", "header_coop_options": "CO-OP OPTIONS",
    "header_map_share_options": "MAP SHARING", "header_voice_options": "VOICE", "header_spartan": "SPARTAN",
}
ROWS = {"menu_load_campaign": "CAMPAIGN", "menu_multiplayer": "CUSTOM GAMES", "menu_spartan": "SPARTAN",
        "menu_settings": "SETTINGS", "menu_quit": "QUIT", "menu_playtest": "PLAYTEST", "menu_mods": "MODS",
        "menu_profile": "PROFILES", "item_back": "BACK", "item_continue": "RESUME", "item_load_game": "LOAD GAME",
        "item_new_campaign": "MISSIONS", "item_coop": "CO-OP"}


def text_picture(size, text, height, at, color, tracking=0.06):
    """text whose capitals are `height` tall, its baseline's left end at `at`"""
    font = ImageFont.truetype(str(FONT), 200)
    capital = -font.getbbox("H", anchor="ls")[1]
    font = ImageFont.truetype(str(FONT), int(200 * height / capital))
    out = Image.new("RGBA", size)
    draw = ImageDraw.Draw(out)
    x, y = at
    for letter in text:
        draw.text((x, y), letter, font=font, fill=color, anchor="ls")
        x += font.getlength(letter) + height * tracking
    return out, x


def shadowed(picture, blur, strength=0.8):
    alpha = picture.getchannel("A").filter(ImageFilter.GaussianBlur(blur)).point(lambda a: int(min(255, a * strength * 1.6)))
    back = Image.new("RGBA", picture.size, (0, 0, 0, 0))
    back.putalpha(alpha)
    return Image.alpha_composite(back, picture)


def panel(size, box, fill=205, edge=STEEL, cut=0, line=3, accent=None):
    """a flat dark plate with a thin edge, one corner cut, and short bright
    marks at two of its corners"""
    scale = 2
    big = Image.new("RGBA", (size[0] * scale, size[1] * scale))
    draw = ImageDraw.Draw(big)
    x0, y0, x1, y1 = [v * scale for v in box]
    c, w = cut * scale, line * scale
    shape = [(x0, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1), (x0 + c, y1), (x0, y1 - c)]
    draw.polygon(shape, fill=PANEL + (fill,))
    draw.line(shape + [shape[0]], fill=edge + (120,), width=w, joint="curve")
    if accent:
        mark = min(x1 - x0, y1 - y0) // 7
        draw.line([(x0, y0 + mark), (x0, y0), (x0 + mark, y0)], fill=accent + (255,), width=w * 2)
        draw.line([(x1, y1 - mark), (x1, y1), (x1 - mark, y1)], fill=accent + (255,), width=w * 2)
    return big.resize(size, Image.LANCZOS)


def row(size, box, focus=True, tick=True):
    """the row that has the focus: an amber edge, fading to the right"""
    x0, y0, x1, y1 = box
    a = np.zeros((size[1], size[0], 4), np.uint8)
    if focus:
        fade = np.linspace(1, .12, x1 - x0) ** 1.2
        a[y0:y1, x0:x1, :3] = (60, 50, 34)
        a[y0:y1, x0:x1, 3] = (fade * 225).astype(np.uint8)
        for y in (y0, y1 - 3):
            a[y:y + 3, x0:x1, :3] = AMBER
            a[y:y + 3, x0:x1, 3] = (fade * 200).astype(np.uint8)
        if tick:
            a[y0:y1, x0:x0 + 14] = AMBER + (255,)
    else:
        a[y0:y1, x0:x1] = INNER + (150,)
    return Image.fromarray(a)


def recolor(picture):
    """OpenCE's blues to steel and ice, whatever else is in it kept"""
    a = np.asarray(picture.convert("RGBA")).astype(np.float32)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    blue = np.clip((b - np.maximum(r, g * .72)) / np.maximum(b, 1), 0, 1)[..., None]
    value = (b / 255.)[..., None]
    steel = np.array(ICE, np.float32) * value ** 1.15
    weight = np.clip(blue * 2.2, 0, 1)
    a[..., :3] = a[..., :3] * (1 - weight) + steel * weight
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))


def background_strip(path):
    """the shade over the picture behind a screen: a bar for the title, the
    page, and one for the buttons, with their lines"""
    picture = Image.open(path).convert("RGBA")
    old = np.asarray(picture)[:, 0, 3]
    rows = np.where(old > 100)[0]
    top, bottom, height = rows[0], rows[-1], picture.height
    scale = height / 512
    a = np.zeros((height, picture.width, 4), np.uint8)
    y = np.arange(height)
    a[..., :3] = (6, 9, 13)
    alpha = np.where(y < top, 60, np.where(y <= bottom, 150, 70))
    footer = int(bottom - 28 * scale)
    alpha = np.where((y > footer) & (y <= bottom), 190, alpha)
    a[..., 3] = alpha[:, None]
    for at in (top, footer):
        a[at:at + int(1.5 * scale)] = AMBER + (170,)
    return Image.fromarray(a)


def noise(shape, cell, generator):
    small = generator.random((shape[0] // cell + 2, shape[1] // cell + 2)).astype(np.float32)
    big = Image.fromarray((small * 255).astype(np.uint8)).resize((shape[1] + cell, shape[0] + cell), Image.BICUBIC)
    return np.asarray(big)[:shape[0], :shape[1]] / 255.


def backdrop(width=2048, height=1152):
    """a canyon before dawn, and a signal going up from it"""
    g = np.random.default_rng(11)
    yy, xx = np.mgrid[0:height, 0:width].astype(np.float32)
    u, v = xx / width, yy / height
    zenith, middle, low = (np.array(c, np.float32) for c in ((5, 8, 16), (14, 34, 52), (212, 132, 62)))
    horizon = .70
    t = np.clip(v / horizon, 0, 1)[..., None]
    sky = zenith * (1 - t) ** 1.3 + middle * (1 - (1 - t) ** 1.3)
    glow = np.exp(-((v - horizon) / .16) ** 2 - ((u - .78) / .42) ** 2)[..., None]
    sky = sky * (1 - glow * .75) + low * glow * .75
    cloud = sum(noise((height, width), c, g) * w for c, w in ((420, .5), (190, .28), (80, .15), (34, .07)))
    band = np.clip((cloud - .46) * 3, 0, 1) * np.clip(1.15 - np.abs(v - .30 - (u - .5) * .25) * 3.4, 0, 1)
    sky += band[..., None] * np.array((26, 52, 70), np.float32)
    def streaks(wide, tall):
        small = g.random((height // tall + 3, width // wide + 3)).astype(np.float32)
        big = Image.fromarray((small * 255).astype(np.uint8)).resize((width + wide, height + tall), Image.BICUBIC)
        return np.asarray(big)[:height, :width] / 255.
    wisps = np.clip((streaks(520, 26) * .5 + streaks(210, 11) * .3 + streaks(70, 6) * .2 - .47) * 4, 0, 1)
    sky += (wisps * np.exp(-((v - .585) / .075) ** 2))[..., None] * np.array((92, 58, 34), np.float32)
    stars = Image.new("L", (width, height))
    draw = ImageDraw.Draw(stars)
    for _ in range(1700):
        x, y, s = g.random() * width, g.random() ** 1.6 * height * .62, g.random() ** 22
        r = .55 + s * 1.7
        draw.ellipse([x - r, y - r, x + r, y + r], fill=int(40 + 60 * g.random() + 155 * s))
    stars = np.asarray(ImageChops.add(stars, stars.filter(ImageFilter.GaussianBlur(3)))).astype(np.float32)
    sky += stars[..., None] * np.clip(1 - v[..., None] * 1.5, 0, 1)
    # a moon, lit from the horizon
    mx, my, mr = width * .30, height * .27, height * .155
    dx, dy = (xx - mx) / mr, (yy - my) / mr
    d = np.sqrt(dx * dx + dy * dy)
    nz = np.sqrt(np.clip(1 - d * d, 0, 1))
    lit = np.clip(dx * .72 + dy * .52 + nz * .22, 0, 1) ** .8
    crust = .80 + .42 * (noise((height, width), 70, g) - .5) + .30 * (noise((height, width), 23, g) - .5) + .26 * (noise((height, width), 7, g) - .5)
    disc = np.clip((1 - d) * mr / 1.5, 0, 1)[..., None]
    moon = (lit * crust)[..., None] * np.array((206, 196, 186), np.float32) + np.array((8, 13, 20), np.float32)
    sky = sky * (1 - disc) + moon * disc
    out = sky
    # the signal: a beam, and the rings that spread from it
    bx, by = .815, .585
    beam = np.exp(-((u - bx) / .0016) ** 2) + .30 * np.exp(-((u - bx) / .012) ** 2)
    beam *= np.clip((by - v) / .02, 0, 1) * np.clip(1 - (by - v) / .62, 0, 1) ** .7
    out += beam[..., None] * np.array((255, 206, 128), np.float32) * .85
    aspect = width / height
    r = np.sqrt(((u - bx) * aspect) ** 2 + ((v - .22) * 3.4) ** 2)
    for k, radius in enumerate((.10, .19, .30, .43)):
        ring = np.exp(-((r - radius) / (.0022 + k * .0006)) ** 2) * (.62 - k * .13)
        out += ring[..., None] * np.array((255, 190, 104), np.float32)
    # the mast that sends it, behind the second ridge
    mast = Image.new("L", (width, height))
    draw = ImageDraw.Draw(mast)
    x, y = bx * width, by * height
    draw.polygon([(x - 4, y), (x + 4, y), (x + 15, y + 470), (x - 15, y + 470)], fill=255)
    for side in (-1, 1):
        draw.polygon([(x + side * 13, y + 26), (x + side * 23, y + 52), (x + side * 30, y + 470), (x + side * 19, y + 470)], fill=255)
    mast = np.asarray(mast.filter(ImageFilter.GaussianBlur(.7))).astype(np.float32)[..., None] / 255
    # ridges, each nearer one darker
    for k, (base, rise, color, haze) in enumerate((  # (from the farthest)
            (.665, .085, (58, 58, 66), .55), (.725, .105, (33, 37, 46), .34), (.80, .13, (16, 20, 27), .16),
            (.93, .11, (6, 8, 12), .03))):
        if k == 1:
            out = out * (1 - mast) + np.array((13, 15, 20), np.float32) * mast
        line = np.zeros(width, np.float32)
        for step, weight in ((520, .52), (210, .25), (90, .13), (34, .07), (13, .03)):
            n = width // step + 3
            points = g.random(n).astype(np.float32)
            line += np.interp(np.arange(width) / step, np.arange(n), points) * weight
        # mesas: the tops held flat
        line = np.where(line > .52, .52 + (line - .52) * .18, line)
        top = base - (line - .35) * rise * 2
        mask = np.clip((v - top[None, :]) * height / 1.4, 0, 1)[..., None]
        near = np.exp(-((u - bx) / .22) ** 2)[..., None]
        rock = np.array(color, np.float32) * (1 + .35 * (noise((height, width), 26, g) - .5))[..., None]
        depth = np.clip((v - top[None, :]) / .16, 0, 1)[..., None]
        mist = np.array((150, 104, 66), np.float32) * haze * (.25 + near) * (1 - depth * .55)
        out = out * (1 - mask) + (rock * (1 - depth * .45) + mist) * mask
    out += np.exp(-(((u - bx) * aspect) ** 2 + (v - by) ** 2) / .0007)[..., None] * np.array((255, 214, 150), np.float32)
    shade = 1 - .42 * np.clip(np.abs(u - .5) * 2, 0, 1) ** 3 - .25 * np.clip(.35 - u, 0, 1)
    out = out * shade[..., None] + g.normal(0, 1.4, (height, width, 1))
    return Image.fromarray(np.clip(out, 0, 255).astype(np.uint8))


def main():
    done = set()

    def save(path, picture):
        path.parent.mkdir(parents=True, exist_ok=True)
        picture.save(path)
        done.add(path)

    for name, box in (("list_field__0", (4, 4, 1258, 1286)), ("sel_list_desc_bkd__0", (3, 3, 877, 1337))):
        size = Image.open(SHELL / f"{name}.png").size
        save(SHELL / f"{name}.png", panel(size, box, cut=44, accent=AMBER))
    alert = SHELL / "alert_bkd__0.png"
    save(alert, panel(Image.open(alert).size, (4, 4, 953, 633), fill=240, cut=40, accent=AMBER))
    join = SHELL / "join_game_border__0.png"
    save(join, panel(Image.open(join).size, (18, 108, 1261, 885), fill=170))
    for name in ("list_item_bkd", "list_item_bkd_top"):
        save(SHELL / f"{name}__1.png", row((1024, 128), (0, 6, 931, 122)))
    for name in ("sel_list_item_bkd", "sel_list_item_bkd_top"):
        save(SHELL / f"{name}__1.png", row((2048, 128), (0, 4, 1547, 108)))
        save(SHELL / f"{name}__2.png", row((2048, 128), (0, 4, 1280, 108)))
    for name in ("option_bkds", "option_bkds_sm", "option_bkds_sm2", "server_item_bkds"):
        for frame in (0, 1):
            path = SHELL / f"{name}__{frame}.png"
            picture = Image.open(path).convert("RGBA")
            box = picture.getchannel("A").point(lambda a: 255 * (a > 20)).getbbox()
            save(path, row(picture.size, box, frame == 1))
    for frame in (0, 1):
        path = SHELL / f"text_button_background__{frame}.png"
        picture = Image.new("RGBA", Image.open(path).size)
        draw = ImageDraw.Draw(picture)
        shape = [(8, 8), (488, 8), (504, 24), (504, 80), (24, 80), (8, 64)]
        draw.polygon(shape, fill=(AMBER + (70,)) if frame else (INNER + (225,)))
        draw.line(shape + [shape[0]], fill=(AMBER if frame else STEEL) + (255 if frame else 150,), width=4, joint="curve")
        save(path, picture)
    for name in ("gradient__0", "gradient_big__0"):
        save(SHELL / f"{name}.png", background_strip(SHELL / f"{name}.png"))
    save(SHELL / "blue__0.png", Image.new("RGBA", Image.open(SHELL / "blue__0.png").size, STEEL + (120,)))

    for path in sorted(CE.rglob("*.png")):
        key = re.sub(r"__\d.*$", "", path.stem)
        frame = path.stem[-1] if "__" in path.stem else "0"
        size = Image.open(path).size
        if key in TITLES:
            picture, _ = text_picture(size, TITLES[key], 92, (112, 222), ICE + (255,))
            save(path, shadowed(picture, 10))
        elif key in ROWS and path.name.count("_3x") == 0:
            save_row(save, path, size, ROWS[key], frame == "1")
    for frame in "01":
        path = PORT / f"main_menu/item_coop__{frame}.png"
        save_row(save, path, (1024, 256), ROWS["item_coop"], frame == "1")
    logo = CE / "shell/main_menu"
    for name in ("halo_logo__0", "halo_logo__0_3x"):
        path = logo / f"{name}.png"
        size = Image.open(path).size
        s = size[0] / 640
        echo, end = text_picture(size, "ECHO", 37 * s, (46 * s, 92 * s), ICE + (255,), .10)
        ops, end = text_picture(size, "OPS", 37 * s, (end + 10 * s, 92 * s), AMBER + (255,), .10)
        picture = Image.alpha_composite(echo, ops)
        draw = ImageDraw.Draw(picture)
        draw.rectangle([46 * s, 103 * s, end, 104.6 * s], fill=AMBER + (255,))
        draw.rectangle([46 * s, 108 * s, 46 * s + (end - 46 * s) * .55, 108.8 * s], fill=STEEL + (200,))
        save(path, shadowed(picture, 5 * s, .6))
    # over a picture of the player's own: dark behind the rows and at the edges
    y, x = np.mgrid[0:128, 0:256].astype(np.float32) / np.array((128, 256))[:, None, None]
    dark = np.clip(1 - x / .55, 0, 1) ** 1.3 * .66
    edge = np.clip(np.hypot((x - .5) * 1.1, (y - .46) * 1.2) - .42, 0, 1) ** 1.2 * 1.1
    shade = np.zeros((128, 256, 4), np.uint8)
    shade[..., :3] = (5, 10, 16)
    shade[..., 3] = np.clip((1 - (1 - dark) * (1 - np.clip(edge, 0, .8))) * 255, 0, 235).astype(np.uint8)
    save(PORT / "echo/menu_shade__0.png", Image.fromarray(shade))
    save(PORT / "backdrop__0.png", backdrop().convert("RGBA"))

    for path in sorted(CE.rglob("*.png")):
        if path not in done and not re.search("controller_border|glyph|button_(?!background)|xbox", path.name):
            save(path, recolor(Image.open(path)))
    listed = json.loads((MENUS / "menus.json").read_text())
    print(len(done), "pictures;", type(listed).__name__)


def save_row(save, path, size, text, focused):
    s = size[0] / 256
    picture, end = text_picture(size, text, 14.5 * s, (22 * s, 25 * s), (ICE if focused else STEEL) + (255 if focused else 235,), .08)
    picture = shadowed(picture, 2.4 * s)
    if focused:
        back = row(size, (int(8 * s), int(1 * s), int(250 * s), int(34 * s)))
        picture = Image.alpha_composite(back, picture)
    save(path, picture)


if __name__ == "__main__":
    main()
