"""Rysuje wszystkie znaki punktowe mapy zasadniczej i robi z nich bloki.

Tak powstała paczka bdot500-znaki-punktowe.pongopack. Żeby zrobić ją od nowa: otwórz
nowy rysunek, przeciągnij ten plik na okno PongoCAD-a, a potem wpisz PACZKA i zaznacz
„To znaki mapy 1:500, rysowane w milimetrach”.

Wymiary, kolory i grubości linii są z załącznika nr 4 do rozporządzenia o BDOT500
i mapie zasadniczej (Dz.U. 2021 poz. 1385). 1 jednostka to 1 mm na mapie w skali 1:500.
Czarne znaki mają warstwę białą: na ciemnym tle są widoczne, a drukują się na czarno.
Tam, gdzie znak ma opis (na przykład numer punktu osnowy), blok ma atrybut.
"""

import math

import pongocad as pc

BLACK = "#ffffff"
WATER = "#0000ff"
SEWER = "#803300"
POWER = "#ff0000"
CHARGER = "#ff4040"
GAS = "#bfbf00"
HEAT = "#d200d2"
TELECOM = "#ff9100"
GREEN = "#008000"
TEXT = 1.5
DIAGONAL = math.sqrt(0.5)


def circle(diameter, center=(0, 0)):
    return pc.add_circle(center, diameter / 2, layer="0")


def line(start, end):
    return pc.add_line(start, end, layer="0")


def polygon(points):
    return pc.add_polyline(points, closed=True, layer="0")


def path(points):
    return pc.add_polyline(points, layer="0")


def arc(center, radius, start, end):
    return pc.add_arc(center, radius, start, end, layer="0")


def filled(*outlines):
    """Wypełnia obszar w pierwszym obrysie; następne obrysy są w nim dziurami."""
    fill = pc.add_hatch(outlines, "SOLID", layer="0")
    pc.delete(outlines)
    return fill


def dot(diameter, center=(0, 0)):
    return filled(circle(diameter, center))


def letter(text, position):
    return pc.add_text(text, position, TEXT, layer="0")


def label(tag, prompt, position, default=""):
    return pc.add_attribute(tag, position, TEXT, prompt=prompt, default=default, layer="0")


def box(width, height):
    return pc.add_rectangle((-width / 2, -height / 2), width, height, layer="0")


def triangle(side, up=True):
    """Równoboczny, ze środkiem ciężkości w punkcie wstawienia."""
    radius, first = side / math.sqrt(3), 90 if up else -90
    corners = [math.radians(first + 120 * i) for i in range(3)]
    return polygon([(radius * math.cos(a), radius * math.sin(a)) for a in corners])


def cross(size):
    half = size / 2
    return [line((-half, 0), (half, 0)), line((0, -half), (0, half))]


# --- Osnowa -----------------------------------------------------------------

def control(position, *parts):
    """Opisem znaku osnowy jest numer punktu."""
    return [*parts, label("NUMER", "Numer punktu osnowy", position)]


def magnetic():
    outline = polygon([(0, 2), (1.2, 0), (0, -2), (-1.2, 0)])
    return [
        outline, filled(polygon([(0, 0), (0, 2), (1.2, 0)])), filled(polygon([(0, 0), (0, -2), (-1.2, 0)])),
    ]


def ospf():
    return control((2.3, 1.7), circle(4), triangle(3.5), dot(0.18))


def ospb():
    return control((1.3, 1.5), triangle(4), dot(0.5))


def oshf():
    return control((2.3, 1.7), circle(4), filled(triangle(3.5, up=False), circle(0.5)))


def oshb():
    return control((2.4, 1.2), filled(triangle(4, up=False), circle(0.5)))


def osgf():
    return control((2.3, 1.7), circle(4), filled(box(2.8, 2.8), circle(0.5)))


def osgb():
    return control((2.5, 1.7), filled(box(4, 4), circle(0.5)))


def osmf():
    return control((2.3, 1.7), circle(4), *magnetic())


def osmb():
    return control((1.3, 1.7), *magnetic())


def ossp():
    return control((1.6, 1.3), box(2.5, 2.5), *cross(1.2))


def ossh():
    return control((1.6, 0.6), triangle(2.5, up=False), *cross(1))


# --- Granice i ewidencja ----------------------------------------------------

def border_point():
    return [circle(3), box(3, 3), label("NUMER", "Numer punktu granicy państwa", (1.8, 0.9))]


def border_midpoint():
    return [circle(2), label("NUMER", "Numer punktu pośredniego granicy państwa", (1.3, 0.6))]


def ring():
    return [circle(1)]


def tiny_dot():
    return [dot(0.18)]


# --- Uzbrojenie terenu ------------------------------------------------------

def device(text):
    return lambda: [dot(0.8), letter(text, (0.55, 0.4))]


def valve(text, position=(0.7, -0.6)):
    return lambda: [dot(0.8), letter(text, position)]


def cabinet(text):
    return lambda: [box(2, 1), letter(text, (1.4, 0.65))]


def hydrant():
    tip = (0, 2)
    return [
        circle(2), line((0, 1), tip),
        line(tip, (-DIAGONAL, 2 - DIAGONAL)), line(tip, (DIAGONAL, 2 - DIAGONAL)),
    ]


def street_tap():
    tip = (0, 2)
    return [circle(2), line((0, 1), tip), line(tip, (-1, 2)), line(tip, (DIAGONAL, 2 - DIAGONAL))]


def well():
    return [circle(3), circle(1)]


def deep_well():
    return [*well(), line((0, 1.5), (0, 2.5)), arc((-0.5, 2.5), 0.5, 0, 180), arc((0.5, 2.5), 0.5, 0, 180)]


def manhole():
    return [circle(1), letter("k", (0.9, 0.55))]


def drain():
    dividers = [line((x, -0.5), (x, 0.5)) for x in (-0.35, 0.35)]
    return [box(2.1, 1), *dividers]


def septic_tank():
    return [circle(2), letter("kl", (1.15, 0.7))]


def outlet():
    return [circle(2), *cross(2)]


def transformer():
    return [dot(0.5), letter("Tr", (0.1, 0.5))]


def rays():
    out = []
    for x, y in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        inner, outer = 1.5 * DIAGONAL, 2.5 * DIAGONAL  # odstęp i kreska po 1 mm
        out.append(line((x * inner, y * inner), (x * outer, y * outer)))
    return out


def lamp():
    return [circle(1), *rays()]


def light_mast():
    return [dot(1), *rays()]


def wind_turbine():
    # Łopata to trójkąt prostokątny: 1,8 jest przeciwprostokątną, bo dopiero wtedy
    # cały znak ma szerokość 3 z tabeli.
    long = math.sqrt(1.8 ** 2 - 0.5 ** 2)
    hub = pc.Point(0, 5 - long * math.sin(math.radians(120)) - 0.25)
    parts = [filled(polygon([hub, (-0.25, 0), (0.25, 0)]))]
    for turn in (0, 120, 240):
        end = hub.polar(long, turn)
        parts.append(filled(polygon([hub, end, end.polar(0.5, turn - 90)])))
    return parts


def charger():
    return [circle(2.5), letter("E", (-0.5, -0.75))]


def telecom_tower():
    # Mniejsze łuki mają wysokość 1,3, tak jak na rysunku w załączniku (w tabeli jest 0,8).
    top = pc.Point(0, 3.7)
    parts = [dot(0.7, top), *(line(top, (x, 0)) for x in (-1.5, 0, 1.5))]
    for height, near, far in ((1.3, 0.67, 1.0), (2.6, 1.08, 1.64)):  # x końców i środka łuku
        rise, half = far - near, height / 2
        radius = (half ** 2 + rise ** 2) / (2 * rise)
        spread = math.degrees(math.asin(half / radius))
        parts.append(arc(top + (far - radius, 0), radius, -spread, spread))
        parts.append(arc(top - (far - radius, 0), radius, 180 - spread, 180 + spread))
    return parts


def telecom_post():
    return [dot(1), letter("ts", (0.65, 0.3))]


def hatchway(outline, position):
    return lambda: [outline(), label("SIEC", "Rodzaj sieci (np. k, w)", position, "k")]


def traction_pole():
    tip = (-1.4, 7.5)
    return [
        circle(1), path([(0, 0.5), (0, 4.3), (-1.4, 3.7), tip]),
        line(tip, (-1.4 - DIAGONAL, 7.5 - DIAGONAL)), line(tip, (-1.4 + DIAGONAL, 7.5 - DIAGONAL)),
    ]


# --- Obiekty topograficzne --------------------------------------------------

def wayside_cross():
    return [path([(0, 3), (0, 0), (1, 0)]), line((-1, 2), (1, 2))]


def fountain():
    end = math.degrees(math.acos(0.75))  # rozstaw 3,5 przy promieniu 1
    return [circle(2), line((0, 1), (0, 3)), arc((1, 3), 1, end, 180), arc((-1, 3), 1, 0, 180 - end)]


def monument():
    return [
        line((-1.5, 0), (1.5, 0)), line((-0.75, 0), (-0.75, 2.25)), line((0.75, 0), (0.75, 2.25)),
        arc((0, 2.25), 0.75, 0, 180),
    ]


def other_structure():
    return [dot(0.8), letter("ib", (-0.7, 0.9))]


def other_site():
    return [dot(0.8), letter("it", (0.5, 0.45))]


def other_water():
    return [dot(0.8), label("OPIS", "Opis obiektu", (0.6, 0.45))]


def leafy_tree():
    # Środki łuków leżą na promieniu 0,8, znak ma promień 1,5, więc łuk ma 0,7,
    # tak jak na rysunku w załączniku (w tabeli jest 0,8). Przy 60 stopniach
    # końce łuków wypadają na promieniu 1,3.
    petals = []
    for angle in range(0, 360, 72):
        petals.append(arc(pc.Point(0, 0).polar(0.8, angle), 0.7, angle - 60, angle + 60))
    return [*petals, dot(0.2)]


def conifer():
    outer = 3.2 / (1 + math.cos(math.radians(36)))
    inner = outer * math.cos(math.radians(72)) / math.cos(math.radians(36))
    points = [pc.Point(0, 0).polar((outer, inner)[i % 2], -90 + 36 * i) for i in range(10)]
    return [polygon(points), dot(0.2)]


def height_point():
    return [dot(0.18), label("WYSOKOSC", "Wysokość", (0.5, 0.6))]


SIGNS = [
    ("OSPF", "podstawowa osnowa pozioma fundamentalna", BLACK, ospf),
    ("OSPB", "podstawowa osnowa pozioma bazowa", BLACK, ospb),
    ("OSHF", "podstawowa osnowa wysokościowa fundamentalna", BLACK, oshf),
    ("OSHB", "podstawowa osnowa wysokościowa bazowa", BLACK, oshb),
    ("OSGF", "osnowa grawimetryczna fundamentalna", BLACK, osgf),
    ("OSGB", "osnowa grawimetryczna bazowa", BLACK, osgb),
    ("OSMF", "osnowa magnetyczna fundamentalna", BLACK, osmf),
    ("OSMB", "osnowa magnetyczna bazowa", BLACK, osmb),
    ("OSSP", "szczegółowa osnowa geodezyjna pozioma", BLACK, ossp),
    ("OSSH", "szczegółowa osnowa geodezyjna wysokościowa", BLACK, ossh),
    ("GRZG", "punkt granicy państwa", BLACK, border_point),
    ("GRZP", "punkt pośredni granicy państwa", BLACK, border_midpoint),
    ("EGPG", "punkt graniczny stabilizowany", BLACK, ring),
    ("EGPG", "punkt graniczny niestabilizowany", BLACK, tiny_dot),
    ("EGBO", "podpora budynku", BLACK, ring),
    ("SUWU", "wodociągowe urządzenie techniczne", WATER, device("w")),
    ("SUWW", "zasuwa lub zawór wodociągowy", WATER, valve("w")),
    ("SUWH", "hydrant", WATER, hydrant),
    ("SUWD", "zdrój uliczny", BLACK, street_tap),
    ("SUWS", "studnia zwykła", WATER, well),
    ("SUWG", "studnia głębinowa", BLACK, deep_well),
    ("SUKU", "kanalizacyjne urządzenie techniczne", SEWER, device("k")),
    ("SUKW", "zasuwa lub zawór kanalizacyjny", SEWER, valve("k")),
    ("SUKS", "studnia kanalizacyjna", SEWER, manhole),
    ("SUKK", "kratka ściekowa", SEWER, drain),
    ("SUKM", "osadnik lub szambo", SEWER, septic_tank),
    ("SUKE", "wylot kanału", SEWER, outlet),
    ("SUEU", "elektroenergetyczne urządzenie techniczne", POWER, device("e")),
    ("SUES", "szafa elektroenergetyczna lub kontener", POWER, cabinet("e")),
    ("SUET", "stacja transformatorowa", POWER, transformer),
    ("SUEO", "latarnia", BLACK, lamp),
    ("SUEM", "maszt oświetleniowy", BLACK, light_mast),
    ("SUEA", "turbina wiatrowa", BLACK, wind_turbine),
    ("SUEL", "stacja ładowania pojazdów elektrycznych", CHARGER, charger),
    ("SUGU", "gazowe urządzenie techniczne", GAS, device("g")),
    ("SUGW", "zasuwa lub zawór gazowy", GAS, valve("g", (0.6, 0.4))),
    ("SUGS", "szafa gazowa lub kontener", GAS, cabinet("g")),
    ("SUCU", "ciepłownicze urządzenie techniczne", HEAT, device("c")),
    ("SUCW", "zasuwa lub zawór ciepłowniczy", HEAT, valve("c", (1.2, -0.95))),
    ("SUTU", "telekomunikacyjne urządzenie techniczne", TELECOM, device("t")),
    ("SUTS", "szafa telekomunikacyjna lub kontener", TELECOM, cabinet("t")),
    ("SUTW", "wieża telekomunikacyjna", BLACK, telecom_tower),
    ("SUTK", "słupek telekomunikacyjny", TELECOM, telecom_post),
    ("SUSU", "urządzenie techniczne sieci specjalnej", BLACK, device("s")),
    ("SUNU", "urządzenie techniczne sieci niezidentyfikowanej", BLACK, device("x")),
    ("SUPK", "komora podziemna", BLACK, ring),
    ("SUPW", "właz okrągły", BLACK, hatchway(lambda: circle(1), (0.9, 0.55))),
    ("SUPW", "właz kwadratowy", BLACK, hatchway(lambda: box(1, 1), (1.0, 0.55))),
    ("SUPW", "właz prostokątny", BLACK, hatchway(lambda: box(1.5, 1), (1.3, 0.55))),
    ("SUPP", "słup przewodów napowietrznych", BLACK, ring),
    ("SUPY", "słup trakcyjny", BLACK, traction_pole),
    ("SUPN", "podpora przewodów", BLACK, ring),
    ("OTBO", "podpora związana z budynkiem", BLACK, ring),
    ("OTDF", "figura lub krzyż", BLACK, wayside_cross),
    ("OTDT", "fontanna", BLACK, fountain),
    ("OTDP", "pomnik", BLACK, monument),
    ("OTDD", "podpora", BLACK, ring),
    ("OTDI", "inna budowla", BLACK, other_structure),
    ("OTZL", "drzewo liściaste", GREEN, leafy_tree),
    ("OTZG", "drzewo iglaste", GREEN, conifer),
    ("OTZI", "inny obiekt zagospodarowania terenu", BLACK, other_site),
    ("OTWI", "inny obiekt związany z wodą", BLACK, other_water),
    ("OTRS", "pikieta sztuczna", BLACK, height_point),
    ("OTRN", "pikieta naturalna", BLACK, height_point),
]
# Reszta znaków ma linię 0,18 mm.
WIDER = {"GRZG": 0.25, "GRZP": 0.25}
COLUMNS = 8

for index, (code, name, color, draw) in enumerate(SIGNS):
    row, column = divmod(index, COLUMNS)
    place = pc.Point(column * 14, -row * 14)
    layer = pc.layers.ensure(code, color=color)
    layer.lineweight = WIDER.get(code, 0.18)
    block = f"{code} {name}"
    pc.define_block(block, draw())
    pc.insert_block(block, place, layer=layer)
    pc.add_text(code, place - (1.6, 4.5), 1.2, layer="0")
print(f"Gotowe znaki: {len(SIGNS)}")
