"""Rysuje znaki liniowe i powierzchniowe mapy zasadniczej i robi z nich bloki.

Tak powstała paczka bdot500-znaki-liniowe-i-powierzchniowe.pongopack. Żeby zrobić ją od
nowa: otwórz nowy rysunek, przeciągnij ten plik na okno PongoCAD-a, a potem wpisz PACZKA
i zaznacz „To znaki mapy 1:500, rysowane w milimetrach”.

Wymiary, kolory i grubości linii są z załącznika nr 4 do rozporządzenia o BDOT500
i mapie zasadniczej (Dz.U. 2021 poz. 1385). 1 jednostka to 1 mm na mapie w skali 1:500.
Czarne znaki mają warstwę białą: na ciemnym tle są widoczne, a drukują się na czarno.
Każdy blok jest wzorem: po kliknięciu w Bibliotece rysuje się linię, obrys albo krawędzie
skarpy, które wyglądają tak jak on.
"""

import math

import pongocad as pc

BLACK = "#ffffff"
WATER = "#0000ff"
SEWER = "#803300"
POWER = "#ff0000"
GAS = "#bfbf00"
HEAT = "#d200d2"
TELECOM = "#ff9100"
LAND_USE = "#008000"
SOIL = "#24bc24"
OPEN_WATER = "#59d9ff"
TEXT = 1.5
LENGTH = 60  # wzoru linii
WIDTH, HEIGHT = 24, 16  # wzoru obrysu
MIDDLE = (WIDTH / 2, HEIGHT / 2)


# --- Rodzaje linii ----------------------------------------------------------

made = {}


def linetype(name, pattern, marks=(), from_ends=False):
    """Ten sam rodzaj linii może mieć kilka znaków."""
    if name not in made:
        made[name] = pc.define_linetype(name, pattern, marks, from_ends=from_ends)
    return name


def number(value):
    return f"{value:g}".replace(".", ",")


def dashed(dash, gap, dots=0):
    """Kropki leżą w odstępie, równo między kreskami."""
    pattern = [dash]
    for _ in range(dots):
        pattern += [-gap / (dots + 1), 0]
    return linetype(f"BDOT {number(dash)}-{number(gap)}{' kropka' * dots}", [*pattern, -gap / (dots + 1)])


def text_width(text, height=TEXT):
    sample = pc.add_text(text, (0, 0), height, layer="0")
    low, high = sample.bounds
    sample.delete()
    return high.x - low.x


def lettered(text):
    """Opis przesłania przewód."""
    gap = text_width(text) + 1
    return linetype(f"BDOT {text}", [50 - gap, -gap], [pc.LineMark(50 - gap / 2, text, TEXT)])


def designed(text):
    """Projektowany: kreski 3 mm co 1 mm i opis."""
    words = f"{text} proj."
    gap = text_width(words) + 1
    dashes = [3, -1] * 9 + [3, -gap]
    return linetype(f"BDOT {text} projektowany", dashes, [pc.LineMark(39 + gap / 2, words, TEXT)])


def captioned(text, pattern=(30,)):
    """Opis stoi nad linią."""
    period = sum(abs(dash) for dash in pattern)
    return linetype(f"BDOT opis {text}", pattern, [pc.LineMark(0 if len(pattern) == 1 else period / 2, text, TEXT, offset=1.4)])


def ring(diameter, sides=16):
    angles = [2 * math.pi * i / sides for i in range(sides)]
    points = [(diameter / 2 * math.cos(a), diameter / 2 * math.sin(a)) for a in angles]
    return [*points, points[0]]


def arrows(name, first, *strokes):
    """Groty co 2 * first od obu słupów do środka przęsła."""
    return linetype(f"BDOT {name}", [2 * first], [pc.LineMark(first, strokes=strokes)], from_ends=True)


def barb(tip):
    return [(tip - 3, 1), (tip, 0), (tip - 3, -1)]


def arrowhead(tip, height):
    return [(tip, 0), (tip - 4, height / 2), (tip - 2, 0), (tip - 4, -height / 2), (tip, 0)]


# --- Znaki liniowe ----------------------------------------------------------

def side(kind, y=0, length=LENGTH):
    line = pc.add_polyline([(0, y), (length, y)], layer="0")
    line.linetype = kind
    return line


def one(kind, length=LENGTH):
    return lambda: ("line", [side(kind() if kind else None, 0, length)])


def ditch(kind, name):
    """Dwie linie co 1 mm; opis stoi nad lewą."""
    def draw():
        period = 48
        pattern = [period] if kind is None else list(kind) * int(period / 2)
        upper = linetype(f"BDOT {name}", pattern, [pc.LineMark(period / 2, "w.", TEXT, offset=1.4)])
        return "line", [side(upper, 0.5), side(None if kind is None else dashed(1, 1), -0.5)]
    return draw


def strip(name, period, *strokes):
    """Dwie krawędzie co 1 mm i znaczki między nimi; ich Y liczy się od osi."""
    def draw():
        lowered = [[(x, y - 0.5) for x, y in stroke] for stroke in strokes]
        upper = linetype(f"BDOT {name}", [period], [pc.LineMark(period / 2, strokes=lowered)])
        length = max(20, 2 * period)
        return "line", [side(upper, 0.5, length), side(None, -0.5, length)]
    return draw


def fence():
    dot = pc.LineMark(7.5, strokes=[ring(0.7)], filled=True)
    return linetype("BDOT ogrodzenie", [15], [dot])


def barrier():
    return linetype("BDOT bariera", [6.3, -0.7], [pc.LineMark(6.65, strokes=[ring(0.7)])])


def cableway():
    square = [(-0.6, -0.6), (0.6, -0.6), (0.6, 0.6), (-0.6, 0.6), (-0.6, -0.6)]
    return linetype("BDOT kolej linowa", [24, -1.2], [pc.LineMark(24.6, strokes=[square])])


def ski_lift():
    """Kreski są po prawej stronie linii."""
    tick = [(0, 0), (-math.sqrt(0.8**2 - 0.6**2), -0.6)]
    return linetype("BDOT wyciąg", [10], [pc.LineMark(5, strokes=[tick])])


def culvert():
    """Rozwidlenia są tylko na końcach."""
    fork = [(-0.7, 0.8), (0, 0), (-0.7, -0.8), (0, 0), (1, 0)]
    return linetype("BDOT przepust", [1, -1] * 60, [pc.LineMark(0, strokes=[fork])], from_ends=True)


def overhead_telecom():
    across, high = 2 * math.cos(math.radians(26)), 2 * math.sin(math.radians(26))
    there = [[(2 - across, high), (2, 0)], [(-across, -high), (0, 0)]]
    back = [[(-x, y) for x, y in stroke] for stroke in there]
    return linetype("BDOT t napowietrzny", [30], [pc.LineMark(7.5, strokes=there), pc.LineMark(22.5, strokes=back)])


# --- Znaki powierzchniowe ---------------------------------------------------

def outline(kind=None, inside=0):
    line = pc.add_rectangle((inside, inside), WIDTH - 2 * inside, HEIGHT - 2 * inside, layer="0")
    line.linetype = kind
    return line


def middle_text(text, height=TEXT):
    words = pc.add_text(text, MIDDLE, height, layer="0")
    low, high = words.bounds
    words.move((MIDDLE[0] - (low.x + high.x) / 2, MIDDLE[1] - (low.y + high.y) / 2))
    return words


def area(kind=None, text="", height=TEXT, inner=None, gap=1):
    """`inner` jest rodzajem drugiej linii, równoległej do obrysu."""
    def draw():
        parts = [outline(kind and kind())]
        if inner is not None:
            parts.append(outline(inner(), gap))
        if text:
            parts.append(middle_text(text, height))
        return "area", parts
    return draw


def plain():
    return None


def under_construction():
    inner = outline(dashed(2, 1), 1)
    thin = pc.layers.ensure("OTBB linia wewnętrzna", BLACK)
    thin.lineweight = 0.18
    inner.layer = thin
    return "area", [outline(), inner]


def cooling_tower():
    inner = outline(None, 2)
    thin = pc.layers.ensure("OTDK linia wewnętrzna", BLACK)
    thin.lineweight = 0.18
    inner.layer = thin
    return "area", [outline(), inner]


def filled_area():
    edge = outline()
    return "area", [edge, pc.add_hatch(edge, "SOLID", layer="0")]


def tile(name, segments, a, b):
    """Wzór kreskowania z odcinków powtarzanych co a i co b. Każdy odcinek musi
    mieć kierunek jakiegoś wektora m * a + n * b."""
    lines = []
    for (x1, y1), (x2, y2) in segments:
        length = math.hypot(x2 - x1, y2 - y1)
        ux, uy = (x2 - x1) / length, (y2 - y1) / length
        steps = [
            (m, n) for m in range(-12, 13) for n in range(-12, 13)
            if math.gcd(m, n) == 1 and abs((m * a[0] + n * b[0]) * uy - (m * a[1] + n * b[1]) * ux) < 1e-6
            and (m * a[0] + n * b[0]) * ux + (m * a[1] + n * b[1]) * uy > 0
        ]
        m, n = steps[0]
        period = math.hypot(m * a[0] + n * b[0], m * a[1] + n * b[1])
        # Sąsiednia linia: wektor, który razem z tym kierunkiem daje całą siatkę.
        r, s = next((r, s) for r in range(-12, 13) for s in range(-12, 13) if m * s - n * r == 1)
        wx, wy = r * a[0] + s * b[0], r * a[1] + s * b[1]
        offset = (wx * ux + wy * uy, wy * ux - wx * uy)
        lines.append(pc.HatchLine(math.degrees(math.atan2(uy, ux)), (x1, y1), offset, (length, length - period)))
    return pc.HatchPattern(name, lines)


def round_sides(center, diameter, first=0.0, last=360.0):
    """Okrąg z szesnastu odcinków w kierunkach, które powtarzają się w siatce."""
    slopes = [math.degrees(math.atan(t)) for t in (0, 0.5, 1, 2)]
    normals = [quarter + slope for quarter in (0, 90, 180, 270) for slope in slopes]
    sides = []
    for i, normal in enumerate(normals):
        before = (normals[i - 1] - (360 if i == 0 else 0) + normal) / 2
        after = (normals[(i + 1) % 16] + (360 if i == 15 else 0) + normal) / 2
        middle = (normal - first) % 360
        if last - first < 360 and (middle > last - first or middle < 0):
            continue
        ends = []
        for angle in (before, after):
            radius = diameter / 2 / math.cos(math.radians(angle - normal))
            ends.append((center[0] + radius * math.cos(math.radians(angle)), center[1] + radius * math.sin(math.radians(angle))))
        sides.append(tuple(ends))
    return sides


def chequered(name, spacing, first, second):
    """Dwa znaczki na przemian, w rzędach i w kolumnach."""
    moved = [tuple((x + spacing, y) for x, y in segment) for segment in second]
    return tile(name, [*first, *moved], (spacing, spacing), (spacing, -spacing))


def covered(kind, pattern, sign="area"):
    def draw():
        edge = outline(kind and kind())
        return sign, [edge, pc.add_hatch(edge, pattern, layer="0")]
    return draw


def slope(kind=None, both_sides=False):
    """Zbocza po 8 mm. Pierwsza polilinia to góra, druga podnóże, pierwsza linia to kreska."""
    def draw():
        look = kind and kind()
        edges, strokes = [], []
        for top, foot in ((16, 24), (8, 0)) if both_sides else ((12, 4),):
            for y in (top, foot):
                edges.append(pc.add_polyline([(0, y), (WIDTH, y)], layer="0"))
                edges[-1].linetype = look
            for i in range(WIDTH // 4 + 1):
                strokes.append(pc.add_line((i * 4, top), (i * 4, (top + foot) / 2 if i % 2 else foot), layer="0"))
        return "slope", [*edges, *strokes]
    return draw


def filled_ring(diameter, center):
    circle = pc.add_circle(center, diameter / 2, layer="0")
    fill = pc.add_hatch(circle, "SOLID", layer="0")
    circle.delete()
    return fill


def opening(*arcs):
    """Pierwsza polilinia to linia między słupkami, reszta ma stałą wielkość."""
    def draw():
        parts = [side(None, 0, 16), filled_ring(0.7, (0, 0)), filled_ring(0.7, (16, 0))]
        for x, first in arcs:
            parts.append(pc.add_arc((x, 0), 3, first, first + 90, layer="0"))
        return "opening", parts
    return draw


def shelter():
    """Kwadraty w pozostałych narożnikach są tylko dla obrazka."""
    parts = [outline(dashed(2, 1))]
    for x, y in ((0, 0), (WIDTH - 1, 0), (WIDTH - 1, HEIGHT - 1), (0, HEIGHT - 1)):
        parts.append(pc.add_rectangle((x, y), 1, 1, layer="0"))
    return "area_corners", parts


CONIFER = [((2, 2), (3, 2 + 5 / 3)), ((4, 2), (3, 2 + 5 / 3))]
FOREST = chequered("BDOT LAS", 10, round_sides((3, 3), 2), CONIFER)
BUSHES = chequered("BDOT KRZEWY", 6, round_sides((3, 3), 2), round_sides((3, 3), 2, -41.4, 221.4))
CROSSES = tile("BDOT KRZYŻE", [((3, 2), (3, 5)), ((2, 4), (4, 4))], (5, 3), (5, -3))
GRASS = tile("BDOT TRAWA", [((3, 2), (3, 3.5)), ((4, 2), (4, 3.5))], (5, 5), (5, -5))
STEPS = pc.HatchPattern("BDOT STOPNIE", [pc.HatchLine(90, (0, 0), (0, 1))])
DOTS = pc.HatchPattern("BDOT KROPKI", [pc.HatchLine(0, (1, 1), (1, 1), (0, -2))])


def rings(upper, lower):
    """Okręgi 3 mm, w rzędzie co 3,8 mm, dolny rząd o 1,5 mm niżej."""
    def draw():
        parts = [outline(dashed(2, 1))]
        for count, y in ((upper, 0.75), (lower, -0.75)):
            for i in range(count):
                parts.append(pc.add_circle((MIDDLE[0] + 3.8 * (i - (count - 1) / 2), MIDDLE[1] + y), 1.5, layer="0"))
        return "area", parts
    return draw


def inside(code, *parts):
    """Obrys grubszą linią, a w środku znak linią 0,18 mm."""
    def draw():
        thin = pc.layers.ensure(f"{code} znak", BLACK)
        thin.lineweight = 0.18
        x, y = MIDDLE
        made_parts = [outline()]
        for kind, *numbers in parts:
            if kind == "line":
                x1, y1, x2, y2 = numbers
                made_parts.append(pc.add_line((x + x1, y + y1), (x + x2, y + y2), layer=thin))
            else:
                cx, cy, radius, start, end = numbers
                made_parts.append(pc.add_arc((x + cx, y + cy), radius, start, end, layer=thin))
        return "area", made_parts
    return draw


WING = math.degrees(math.acos(0.75))
FOUNTAIN = inside("OTDT", ("arc", 1, -0.5, 1, WING, 180), ("arc", -1, -0.5, 1, 0, 180 - WING))
MONUMENT = inside(
    "OTDP", ("line", -1.5, -1.5, 1.5, -1.5), ("line", -0.75, -1.5, -0.75, 0.75), ("line", 0.75, -1.5, 0.75, 0.75),
    ("arc", 0, 0.75, 0.75, 0, 180),
)


# --- Spis -------------------------------------------------------------------

def pipes(code, name, color, texts):
    signs = [(code, f"{name} {text}", color, one(lambda text=text: lettered(text))) for text in texts]
    return [*signs, (code, f"{name} projektowany", color, one(lambda: designed(texts[0][0])))]


def devices(code, name, color, letter):
    return [
        (code, f"{name} (linia)", color, one(lambda: captioned(letter))),
        (code, f"{name} (obszar)", color, area(text=letter)),
    ]


def buildings(prefix):
    """Budynki, ich bloki i części mają te same znaki w EGiB i w BDOT500."""
    return [(prefix + code, name, BLACK, draw) for code, name, draw in (
        ("BU", "budynek", area()),
        ("BU", "budynek podziemny", area(lambda: dashed(2, 1))),
        ("BN", "blok - kondygnacja nadziemna", area()),
        ("BP", "blok - kondygnacja podziemna", area(lambda: dashed(2, 1))),
        ("BL", "blok - łącznik", area(lambda: dashed(2, 1))),
        ("BA", "blok - nawis", area(lambda: dashed(4, 1))),
        ("BZ", "blok - przejazd przez budynek", area(lambda: dashed(2, 1))),
        ("BY", "inny rodzaj bloku", area()),
        ("BT", "taras", area(inner=plain)),
        ("BW", "weranda lub ganek", area(inner=lambda: dashed(1, 1))),
        ("BI", "wiatrołap", area(inner=lambda: linetype("BDOT kropki", [0, -1]))),
        ("BS", "schody", covered(None, STEPS, "area_along")),
        ("BR", "rampa", area(text="rmp")),
        ("BJ", "wjazd do podziemia", covered(None, DOTS)),
        ("BD", "podjazd dla osób niepełnosprawnych", area(text="n")),
    )]


SIGNS = [
    ("GRPL", "granica państwa", BLACK, one(lambda: dashed(4, 3, 1))),
    ("GRWW", "granica województwa", BLACK, one(lambda: dashed(4, 2, 1))),
    ("GRPP", "granica powiatu", BLACK, one(lambda: dashed(4, 3, 2))),
    ("GRGG", "granica gminy", BLACK, one(lambda: dashed(3, 2, 1))),
    ("EGJE", "jednostka ewidencyjna", BLACK, area(lambda: dashed(3, 2, 1))),
    ("EGOE", "obręb ewidencyjny", BLACK, area(lambda: dashed(3, 2))),
    ("EGDE", "działka ewidencyjna", BLACK, area()),
    ("EGUG", "kontur użytku gruntowego", LAND_USE, area(lambda: dashed(1, 1))),
    ("EGKK", "kontur klasyfikacyjny", SOIL, area(lambda: dashed(3, 1))),
    *buildings("EG"),
    *pipes("SUWP", "przewód wodociągowy", WATER, ["w"]),
    *devices("SUWU", "wodociągowe urządzenie techniczne", WATER, "w"),
    ("SUWR", "hydrofornia", WATER, area(text="H")),
    *pipes("SUKP", "przewód kanalizacyjny", SEWER, ["ks", "kd", "ko"]),
    *devices("SUKU", "kanalizacyjne urządzenie techniczne", SEWER, "k"),
    ("SUKS", "studnia kanalizacyjna", SEWER, area(text="k")),
    ("SUKK", "kratka ściekowa", SEWER, area(text="k")),
    ("SUKL", "odwodnienie liniowe", SEWER, strip("odwodnienie", 0.7, [(0, -0.5), (0, 0.5)])),
    ("SUKM", "osadnik lub szambo", SEWER, area(text="kl")),
    ("SUKD", "przydomowa oczyszczalnia ścieków", SEWER, area(text="sc")),
    ("SUKN", "przepompownia", SEWER, area(text="P")),
    *pipes("SUEP", "przewód elektroenergetyczny podziemny", POWER, ["eN", "eS", "eW"]),
    ("SUEP", "linia napowietrzna niskiego napięcia", POWER, one(lambda: arrows("eN napowietrzny", 10, barb(0)))),
    ("SUEP", "linia napowietrzna średniego napięcia", POWER, one(lambda: arrows("eS napowietrzny", 12, barb(0), barb(-2)))),
    ("SUEP", "linia napowietrzna wysokiego napięcia", POWER, one(lambda: arrows("eW napowietrzny", 15, arrowhead(0, 3)))),
    ("SUEP", "linia napowietrzna najwyższego napięcia", POWER,
        one(lambda: arrows("eNN napowietrzny", 20, arrowhead(0, 4), arrowhead(-6, 4)))),
    *devices("SUEU", "elektroenergetyczne urządzenie techniczne", POWER, "e"),
    ("SUES", "szafa elektroenergetyczna lub kontener", POWER, area(text="e")),
    ("SUEA", "turbina wiatrowa", BLACK, area(text="T")),
    *pipes("SUGP", "przewód gazowy", GAS, ["gn", "gs", "gw"]),
    *devices("SUGU", "gazowe urządzenie techniczne", GAS, "g"),
    ("SUGS", "szafa gazowa lub kontener", GAS, area(text="g")),
    ("SUGN", "stacja gazowa", GAS, area(text="G")),
    ("SUGV", "zbiornik gazu", GAS, area(text="zg")),
    *pipes("SUCP", "przewód ciepłowniczy", HEAT, ["cn", "cw"]),
    *devices("SUCU", "ciepłownicze urządzenie techniczne", HEAT, "c"),
    *pipes("SUTP", "przewód telekomunikacyjny", TELECOM, ["t", "tA"]),
    ("SUTP", "telekomunikacyjna linia napowietrzna", TELECOM, one(overhead_telecom)),
    *devices("SUTU", "telekomunikacyjne urządzenie techniczne", TELECOM, "t"),
    ("SUTS", "szafa telekomunikacyjna lub kontener", TELECOM, area(text="t")),
    ("SUTW", "wieża telekomunikacyjna", BLACK, area(text="WT", height=2.5)),
    *pipes("SUSP", "przewód specjalny", BLACK, ["s"]),
    *devices("SUSU", "urządzenie techniczne sieci specjalnej", BLACK, "s"),
    *pipes("SUNP", "przewód niezidentyfikowany", BLACK, ["x"])[:1],
    *devices("SUNU", "urządzenie techniczne sieci niezidentyfikowanej", BLACK, "x"),
    ("SULL", "kanał technologiczny", BLACK, one(lambda: lettered("KT"))),
    ("SULO", "obudowa ochronna przewodu", BLACK, one(None)),
    ("SUPB", "budowla podziemna", BLACK, area(lambda: dashed(2, 1), "BP", 2)),
    *buildings("OT"),
    ("OTBB", "budynek w budowie", BLACK, under_construction),
    ("OTDK", "chłodnia kominowa", BLACK, cooling_tower),
    ("OTDO", "komin przemysłowy", BLACK, filled_area),
    ("OTDC", "wieża ciśnień", BLACK, area(text="cis")),
    ("OTDZ", "wieża przeciwpożarowa", BLACK, area(text="poż")),
    ("OTDS", "wieża szybu kopalnianego", BLACK, area(text="sk")),
    ("OTDW", "wieża widokowa", BLACK, area(text="wid")),
    ("OTDB", "zbiornik lub silos", BLACK, area(text="zb")),
    ("OTDA", "wiata", BLACK, shelter),
    ("OTDM", "śmietnik", BLACK, area(text="sm")),
    ("OTDT", "fontanna", BLACK, FOUNTAIN),
    ("OTDP", "pomnik", BLACK, MONUMENT),
    ("OTDR", "ruina zabytkowa", BLACK, area(lambda: dashed(4, 2), "zab")),
    ("OTDN", "ściana oporowa", BLACK,
        strip("ściana oporowa", 10, [(-1, -0.5), (0, 0.5)], [(0, -0.5), (1, 0.5)])),
    ("OTDD", "podpora", BLACK, area()),
    ("OTDI", "inna budowla (linia)", BLACK, one(lambda: captioned("ib"))),
    ("OTDI", "inna budowla (obszar)", BLACK, area(text="ib")),
    ("OTOO", "ogrodzenie trwałe", BLACK, one(fence, 30)),
    ("OTOB", "brama", BLACK, opening((5, 0), (11, 90))),
    ("OTOF", "furtka", BLACK, opening((3, 90))),
    ("OTKJ", "jezdnia", BLACK, area(lambda: dashed(3, 1))),
    ("OTKK", "krawężnik", BLACK, one(None)),
    ("OTKC", "chodnik", BLACK, area(lambda: dashed(2, 1))),
    ("OTKG", "droga dla rowerów", BLACK, area(lambda: dashed(2, 1), "r")),
    ("OTKU", "obszar utwardzony", BLACK, area(lambda: dashed(3, 1))),
    ("OTKR", "rów przydrożny (linia)", BLACK, ditch(None, "rów przydrożny")),
    ("OTKR", "rów przydrożny (obszar)", BLACK, area(text="w.")),
    ("OTKS", "schody w ciągu komunikacyjnym", BLACK, covered(None, STEPS, "area_along")),
    ("OTKM", "most", BLACK, area()),
    ("OTKZ", "przepust (linia)", BLACK, one(culvert, 15)),
    ("OTKZ", "przepust (obszar)", BLACK, area(lambda: dashed(1, 1))),
    ("OTKW", "wiadukt", BLACK, area()),
    ("OTKE", "estakada", BLACK, area()),
    ("OTKB", "bariera ochronna", BLACK, one(barrier, 21)),
    ("OTKY", "ekran akustyczny", BLACK, strip("ekran akustyczny", 20, [(-1.5, -0.5), (0, 0.5), (1.5, -0.5)])),
    ("OTKT", "tor", BLACK, one(None)),
    ("OTKN", "peron", BLACK, area(text="per")),
    ("OTKA", "rampa", BLACK, area(text="rmp")),
    ("OTKL", "kolej linowa", BLACK, one(cableway)),
    ("OTKI", "inny obiekt komunikacyjny (linia)", BLACK, one(lambda: captioned("ok"))),
    ("OTKI", "inny obiekt komunikacyjny (obszar)", BLACK, area(text="ok")),
    ("OTZZ", "teren zalesiony", BLACK, covered(lambda: dashed(2, 1), FOREST)),
    ("OTZK", "zadrzewienie lub zakrzewienie", BLACK, covered(lambda: dashed(2, 1), BUSHES)),
    ("OTZC", "cmentarz", BLACK, covered(lambda: dashed(2, 1), CROSSES)),
    ("OTZT", "trawnik", BLACK, covered(lambda: dashed(2, 1), GRASS)),
    ("OTZI", "inny obiekt zagospodarowania terenu (linia)", BLACK, one(lambda: captioned("it", [2, -1] * 10))),
    ("OTZI", "inny obiekt zagospodarowania terenu (obszar)", BLACK, area(lambda: dashed(2, 1), "it")),
    ("OTSB", "basen odkryty", BLACK, area(text="bas.")),
    ("OTSP", "plac sportowy", BLACK, rings(3, 2)),
    ("OTSZ", "plac gier i zabaw", BLACK, rings(2, 1)),
    ("OTSW", "wyciąg narciarski", BLACK, one(ski_lift, 30)),
    ("OTSI", "inny obiekt sportowy", BLACK, area(lambda: dashed(2, 1))),
    ("OTWP", "woda płynąca", OPEN_WATER, area()),
    ("OTWS", "woda stojąca", OPEN_WATER, area(text="w.", height=2.5)),
    ("OTWW", "wał przeciwpowodziowy", BLACK, slope(lambda: dashed(2, 1), both_sides=True)),
    ("OTWG", "grobla", BLACK, slope(lambda: dashed(2, 1), both_sides=True)),
    ("OTWM", "rów melioracyjny (linia)", BLACK, ditch((1, -1), "rów melioracyjny")),
    ("OTWM", "rów melioracyjny (obszar)", BLACK, area(lambda: dashed(1, 1), "w.")),
    ("OTWJ", "jaz", BLACK, area(text="jaz")),
    ("OTWL", "śluza", BLACK, area(text="śl")),
    ("OTWZ", "zapora", BLACK, area()),
    ("OTWT", "ostroga", BLACK, area()),
    ("OTWO", "pomost lub molo", BLACK, area(text="molo")),
    ("OTWI", "inny obiekt związany z wodą (linia)", BLACK, one(None)),
    ("OTWI", "inny obiekt związany z wodą (obszar)", BLACK, area()),
    ("OTRU", "skarpa umocniona", BLACK, slope()),
    ("OTRK", "skarpa nieumocniona", BLACK, slope(lambda: dashed(2, 1))),
]
# Reszta znaków ma linię 0,18 mm.
WIDER = {
    "GRPL": 0.7, "GRWW": 0.5, "GRPP": 0.5, "GRGG": 0.35, "EGJE": 0.35, "EGOE": 0.35, "EGBU": 0.5, "EGBA": 0.5,
    "SUWR": 0.25, "SUKN": 0.25, "SULO": 0.35, "OTBU": 0.5, "OTBB": 0.5, "OTBA": 0.5, "OTDK": 0.35, "OTDC": 0.25,
    "OTDZ": 0.25, "OTDS": 0.25, "OTDW": 0.25, "OTDM": 0.25, "OTDT": 0.25, "OTDP": 0.25, "OTDR": 0.5, "OTOO": 0.35,
    "OTKK": 0.25, "OTKM": 0.35, "OTKZ": 0.35, "OTKW": 0.35, "OTKE": 0.35, "OTKT": 0.35, "OTWJ": 0.35, "OTWL": 0.35,
    "OTWZ": 0.35,
}
COLUMNS = 8

for index, (code, name, color, draw) in enumerate(SIGNS):
    row, column = divmod(index, COLUMNS)
    place = pc.Point(column * 75, -row * 28)
    layer = pc.layers.ensure(code, color=color)
    layer.lineweight = WIDER.get(code, 0.18)
    block = f"{code} {name}"
    kind, parts = draw()
    pc.define_block(block, parts, sign=kind)
    pc.insert_block(block, place, layer=layer)
    pc.add_text(code, place - (0, 5), 1.5, layer="0")
print(f"Gotowe znaki: {len(SIGNS)}")
