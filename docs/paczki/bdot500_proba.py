"""Rysuje próbne znaki mapy zasadniczej i robi z nich bloki.

Tak powstała paczka bdot500-proba.mcpack. Żeby zrobić ją od nowa: otwórz nowy
rysunek, przeciągnij ten plik na okno MicroCAD-a, a potem wpisz PACZKA i zaznacz
„To znaki mapy 1:500, rysowane w milimetrach”.

Wymiary i kolory są z załącznika do rozporządzenia o BDOT500 i mapie zasadniczej.
1 jednostka to 1 mm na mapie w skali 1:500. Czarne znaki mają warstwę białą:
na ciemnym tle są widoczne, a drukują się na czarno.
"""

import math

import microcad as mc

BLACK = "#ffffff"
BLUE = "#0000ff"  # wodociąg
BROWN = "#803300"  # kanalizacja
GREEN = "#008000"
TEXT = 1.5
DIAGONAL = math.sqrt(0.5)


def circle(diameter):
    return mc.add_circle((0, 0), diameter / 2, layer="0")


def line(start, end):
    return mc.add_line(start, end, layer="0")


def dot(diameter):
    outline = circle(diameter)
    fill = mc.add_hatch(outline, "SOLID", layer="0")
    mc.delete([outline])
    return fill


def letter(text, position):
    return mc.add_text(text, position, TEXT, layer="0")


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


def water_valve():
    return [dot(0.8), letter("w", (0.7, -0.6))]


def manhole():
    return [circle(1), letter("k", (0.9, 0.55))]


def drain():
    left, bottom, cell = -1.05, -0.5, 0.7
    dividers = [line((left + i * cell, bottom), (left + i * cell, bottom + 1)) for i in (1, 2)]
    return [mc.add_rectangle((left, bottom), 3 * cell, 1, layer="0"), *dividers]


def outlet():
    return [circle(2), line((-1, 0), (1, 0)), line((0, -1), (0, 1))]


def lamp():
    rays = []
    for x, y in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        inner, outer = 1.5 * DIAGONAL, 2.5 * DIAGONAL  # odstęp i kreska po 1 mm
        rays.append(line((x * inner, y * inner), (x * outer, y * outer)))
    return [circle(1), *rays]


def leafy_tree():
    # Środki łuków leżą na promieniu 0,8, znak ma promień 1,5, więc łuk ma 0,7,
    # tak jak na rysunku w załączniku (w tabeli jest 0,8). Przy 60 stopniach
    # końce łuków wypadają na promieniu 1,3.
    petals = []
    for i in range(5):
        angle = 72 * i
        center = (0.8 * math.cos(math.radians(angle)), 0.8 * math.sin(math.radians(angle)))
        petals.append(mc.add_arc(center, 0.7, angle - 60, angle + 60, layer="0"))
    return [*petals, dot(0.2)]


def conifer():
    outer = 3.2 / (1 + math.cos(math.radians(36)))
    inner = outer * math.cos(math.radians(72)) / math.cos(math.radians(36))
    points = []
    for i in range(10):
        radius, angle = (outer, inner)[i % 2], math.radians(-90 + 36 * i)
        points.append((radius * math.cos(angle), radius * math.sin(angle)))
    return [mc.add_polyline(points, closed=True, layer="0"), dot(0.2)]


SIGNS = [
    ("SUWH", "hydrant", BLUE, hydrant),
    ("SUWD", "zdrój uliczny", BLACK, street_tap),
    ("SUWS", "studnia zwykła", BLUE, well),
    ("SUWW", "zasuwa lub zawór", BLUE, water_valve),
    ("SUKS", "studnia kanalizacyjna", BROWN, manhole),
    ("SUKK", "kratka ściekowa", BROWN, drain),
    ("SUKE", "wylot kanału", BROWN, outlet),
    ("SUEO", "latarnia", BLACK, lamp),
    ("OTZL", "drzewo liściaste", GREEN, leafy_tree),
    ("OTZG", "drzewo iglaste", GREEN, conifer),
]

for index, (code, name, color, draw) in enumerate(SIGNS):
    row, column = divmod(index, 5)
    place = (column * 10, -row * 10)
    layer = mc.layers.ensure(code, color=color)
    layer.lineweight = 0.18
    block = f"{code} {name}"
    mc.define_block(block, draw())
    mc.insert_block(block, place, layer=layer)
    mc.add_text(code, (place[0] - 1.6, place[1] - 4.5), 1.2, layer="0")
print(f"Gotowe znaki: {len(SIGNS)}")
