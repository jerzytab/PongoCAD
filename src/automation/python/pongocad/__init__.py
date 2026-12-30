"""Scripts for PongoCAD.

    import pongocad as pc

    @pc.command("HOLES", title="Row of holes")
    def holes(count: int = 5, spacing: float = 20.0, diameter: float = 8.0):
        start = pc.ask_point("First hole")
        for i in range(count):
            pc.add_circle(start + (i * spacing, 0), diameter / 2)

Lengths are in the units of the drawing, angles in degrees counterclockwise,
Y goes up. Everything a script changes is one step to undo; when it ends with
an error or is stopped with Esc, the drawing stays as it was.
"""

from __future__ import annotations

import math
import os
import pathlib
import re
import typing
from collections.abc import Callable, Iterable, Iterator, Sequence

from ._engine import Command as _Command
from ._engine import Error, commands as _commands, host as _host, say as _say

__all__ = [
    "Block", "Drawing", "Entity", "Error", "HatchLine", "HatchPattern", "Layer", "Layout", "LineMark", "Point", "add_aligned_dimension", "add_angular_dimension", "add_arc",
    "add_attribute", "add_circle", "add_diameter_dimension", "add_ellipse", "add_hatch", "add_layout", "add_line",
    "add_linear_dimension", "add_point", "add_polyline", "add_radius_dimension", "add_rectangle", "add_table",
    "add_text", "add_view", "ask_choice", "ask_files", "ask_folder", "ask_integer", "ask_number", "ask_point", "ask_save_file",
    "ask_selection", "ask_text", "ask_yes_no",
    "blocks", "command", "define_block", "define_linetype", "delete", "drawing",
    "entities", "insert_block", "layers", "layouts", "linetypes", "model", "new_drawing", "open_drawing", "selection", "update",
]

_COLORS = {
    "red": "#ff0000", "yellow": "#ffff00", "green": "#00ff00", "cyan": "#00ffff", "blue": "#0000ff",
    "magenta": "#ff00ff", "white": "#ffffff", "black": "#000000", "gray": "#808080", "orange": "#ff7f00",
}

Color = typing.Union[str, "tuple[int, int, int]", None]


class Point(typing.NamedTuple("Point", [("x", float), ("y", float)])):
    """A point or a vector; anywhere one is wanted, a pair (x, y) will do."""

    __slots__ = ()

    def __add__(self, other: Sequence[float]) -> Point:  # type: ignore[override]
        return Point(self.x + other[0], self.y + other[1])

    __radd__ = __add__

    def __sub__(self, other: Sequence[float]) -> Point:
        return Point(self.x - other[0], self.y - other[1])

    def __rsub__(self, other: Sequence[float]) -> Point:
        return Point(other[0] - self.x, other[1] - self.y)

    def __mul__(self, factor: float) -> Point:  # type: ignore[override]
        return Point(self.x * factor, self.y * factor)

    __rmul__ = __mul__

    def __truediv__(self, divisor: float) -> Point:
        return Point(self.x / divisor, self.y / divisor)

    def __neg__(self) -> Point:
        return Point(-self.x, -self.y)

    @property
    def length(self) -> float:
        return math.hypot(self.x, self.y)

    @property
    def angle(self) -> float:
        """The direction in degrees, from the X axis."""
        return math.degrees(math.atan2(self.y, self.x))

    def distance_to(self, other: Sequence[float]) -> float:
        return math.hypot(other[0] - self.x, other[1] - self.y)

    def polar(self, distance: float, angle: float) -> Point:
        """The point at this distance and direction from here."""
        return self + (distance * math.cos(math.radians(angle)), distance * math.sin(math.radians(angle)))


def _point(value: Sequence[float]) -> list[float]:
    x, y = value
    return [float(x), float(y)]


def _read_point(pair: Sequence[float]) -> Point:
    return Point(float(pair[0]), float(pair[1]))


def _read(name: str, value: typing.Any) -> typing.Any:
    if name == "points":
        return [_read_point(pair) for pair in value]
    if name in _POINTS:
        return _read_point(value)
    # A whole number comes without its fraction.
    return float(value) if type(value) is int else value


def _color(value: Color) -> str | None:
    if value is None:
        return None
    if isinstance(value, str):
        return _COLORS.get(value.lower(), value)
    red, green, blue = value
    if not all(isinstance(part, int) and 0 <= part <= 255 for part in value):
        raise Error(_say("Unknown color: %1", value))
    return f"#{red:02x}{green:02x}{blue:02x}"


_HEX = re.compile("#[0-9a-fA-F]{6}")
_POINTS = ("start", "end", "center", "position", "major_axis", "first", "second", "vertex", "line_point", "view_center")
_WRITE: dict[str, Callable[[typing.Any], object]] = {
    "points": lambda points: [_point(p) for p in points],
    **{name: _point for name in _POINTS},
    "color": _color,
    "layer": lambda layer: _layer_name(layer),
    "cells": lambda rows: _cells(rows),
    "pattern": lambda pattern: _pattern(pattern),
    "attributes": lambda values: {tag: "" if value is None else str(value) for tag, value in values.items()},
}


def _written(values: dict[str, typing.Any]) -> dict[str, object]:
    return {name: _WRITE.get(name, lambda value: value)(value) for name, value in values.items()}


# --- Objects ----------------------------------------------------------------

class Entity:
    """An object of the drawing.

    Its properties depend on `type`: a line has `start` and `end`, a circle
    `center` and `radius`, a polyline `points`, `bulges` and `closed`, a text
    `text`, `position`, `height` and `rotation`, a dimension `kind`, `value`,
    `first`, `second`, `line_point` and `text`, an insert `block`, `position`,
    `scale_x`, `scale_y`, `rotation`, `attributes` and, when its block has any,
    `parameters` (a dict by names: a length is a number, a turn an angle, a
    mirror image True or False, a move a pair, a list of sizes the name of its
    row; the nearest the block allows is taken), a table `cells`, a hatch `pattern`, `pattern_scale` and `rotation`,
    a sheet view `center`, `width`, `height`, `view_center` and `view_scale`.
    Every one has `layer`, `color` and `linetype` (None: by the layer) and
    `linetype_scale`; one whose linetype has a text, `line_text`. Setting one
    changes the drawing.
    """

    __slots__ = ("_id", "_values", "_seen", "_home")

    def __init__(self, id: int | None, values: dict[str, typing.Any] | None = None) -> None:
        object.__setattr__(self, "_id", id)
        object.__setattr__(self, "_home", _host.drawing)
        self._remember(values)

    @property
    def id(self) -> int:
        # The same number is another object in another drawing.
        if self._home != _host.drawing:
            raise Error(_say("This object is from another drawing than the one the script is working on"))
        return self._key()[1]

    def _key(self) -> tuple[int, int]:
        if self._id is None:
            _host.send_added() # gives every new object its id
        return self._home, self._id

    def _read(self) -> dict[str, typing.Any]:
        # A dimension or a hatch may have followed another object.
        old = self._seen != _host.changes and self._values is not None and self._values["type"] in ("dimension", "hatch")
        if self._values is None or old:
            found = _host.call("entities", ids=[self.id])
            if not found:
                raise Error(_say("This object is no longer in the drawing (id %1)", self.id))
            self._remember(found[0])
        return self._values

    def _remember(self, values: dict[str, typing.Any] | None) -> None:
        object.__setattr__(self, "_values", values)
        object.__setattr__(self, "_seen", _host.changes)

    def _forget(self) -> None:
        object.__setattr__(self, "_values", None)

    def __getattr__(self, name: str) -> typing.Any:
        if name.startswith("_"):
            raise AttributeError(name)
        values = self._read()
        if name not in values:
            raise AttributeError(_say("Object “%1” has no property “%2”", values['type'], name))
        return _read(name, values[name])

    def __setattr__(self, name: str, value: object) -> None:
        self.update(**{name: value})

    def __eq__(self, other: object) -> bool:
        return isinstance(other, Entity) and other._key() == self._key()

    def __hash__(self) -> int:
        return hash(self._key())

    def __repr__(self) -> str:
        return f"<{self.type} {self._key()[1]}>"

    def update(self, **values: object) -> None:
        """Sets several properties at once."""
        update([self], **values)

    def delete(self) -> None:
        delete([self])

    @property
    def length(self) -> float:
        return self._measured("length")

    @property
    def area(self) -> float:
        return self._measured("area")

    @property
    def bounds(self) -> tuple[Point, Point]:
        """The lower left and the upper right corner."""
        low, high = self._measured("bounds")
        return _read_point(low), _read_point(high)

    def _measured(self, name: str) -> typing.Any:
        values = _host.call("measure", id=self.id)
        if name not in values:
            raise Error(_say("Object “%1” has no “%2”", self.type, name))
        return _read(name, values[name])

    def _transformed(self, kind: str, copy: bool, **values: object) -> Entity:
        made = _host.call("transform", ids=[self.id], kind=kind, copy=copy, **values)
        if copy:
            return Entity(made[0])
        self._forget()
        return self

    def move(self, by: Sequence[float]) -> Entity:
        return self._transformed("move", False, by=_point(by))

    def copy(self, by: Sequence[float] = (0, 0)) -> Entity:
        """A copy moved by a vector."""
        return self._transformed("move", True, by=_point(by))

    def rotate(self, about: Sequence[float], angle: float, copy: bool = False) -> Entity:
        return self._transformed("rotate", copy, about=_point(about), angle=angle)

    def scale(self, about: Sequence[float], factor: float, copy: bool = False) -> Entity:
        return self._transformed("scale", copy, about=_point(about), factor=factor)

    def mirror(self, a: Sequence[float], b: Sequence[float], copy: bool = False) -> Entity:
        """Reflected in the line through a and b."""
        return self._transformed("mirror", copy, a=_point(a), b=_point(b))


def entities(type: str | None = None, layer: str | Layer | None = None) -> list[Entity]:
    """The objects of the model or of the sheet worked on, all or some of them."""
    found = _host.call("entities", type=type, layer=None if layer is None else _layer_name(layer))
    return [Entity(values["id"], values) for values in found]


def selection() -> list[Entity]:
    """The objects selected when the script was started."""
    _only_shown()
    return [Entity(values["id"], values) for values in _host.call("entities", ids=_host.selection)]


def update(objects: Iterable[Entity], **values: object) -> None:
    """Sets the same properties of many objects at once."""
    objects = list(objects)
    _host.call("update", ids=[entity.id for entity in objects], set=_written(values))
    for entity in objects:
        entity._forget()


def delete(objects: Iterable[Entity]) -> None:
    objects = list(objects)
    _host.call("remove", ids=[entity.id for entity in objects])
    for entity in objects:
        entity._forget()


def _style(made: dict[str, typing.Any], layer: str | Layer | None, color: Color) -> dict[str, typing.Any]:
    if layer is not None:
        made["layer"] = _known_layer(layer)
    if color is not None:
        made["color"] = _known_color(color)
    return made


def _add(type: str, layer: str | Layer | None, color: Color, **values: object) -> Entity:
    """At once, for what only PongoCAD can check."""
    return Entity(_host.call("add", objects=[_style({"type": type, **_written(values)}, layer, color)])[0])


def _add_soon(made: dict[str, typing.Any], layer: str | Layer | None, color: Color) -> Entity:
    """Together with others. The values have to be checked already: a mistake
    is to be told in the line where it is."""
    entity = Entity(None)
    _host.add(entity, _style(made, layer, color))
    return entity


_EPS = 1e-9
_layers_seen: set[tuple[int, str]] = set()


def _known_layer(layer: str | Layer) -> str:
    name = _layer_name(layer)
    if (_host.drawing, name) not in _layers_seen: # a script cannot delete layers
        if name not in layers:
            raise Error(_say("There is no layer “%1”", name))
        _layers_seen.add((_host.drawing, name))
    return name


def _known_color(color: Color) -> str | None:
    value = _color(color)
    if value is not None and not _HEX.fullmatch(value):
        raise Error(_say("Unknown color: %1", value))
    return value


def _number(name: str, value: float) -> float:
    try:
        read = float(value)
    except (TypeError, ValueError):
        read = math.nan
    if not math.isfinite(read):
        raise Error(_say("“%1” has to be a number", name))
    return read


def _positive(name: str, value: float) -> float:
    read = _number(name, value)
    if read <= _EPS:
        raise Error(_say("“%1” has to be greater than zero", name))
    return read


def _place(name: str, value: Sequence[float]) -> list[float]:
    try:
        x, y = value
    except (TypeError, ValueError):
        raise Error(_say("“%1” has to be a point (x, y)", name)) from None
    return [_number(name, x), _number(name, y)]


# Without a layer and a colour, the current ones of the drawing.

def add_line(start: Sequence[float], end: Sequence[float], *, layer: str | Layer | None = None, color: Color = None) -> Entity:
    a, b = _place("start", start), _place("end", end)
    if abs(a[0] - b[0]) <= _EPS and abs(a[1] - b[1]) <= _EPS:
        raise Error(_say("The line has no length"))
    return _add_soon({"type": "line", "start": a, "end": b}, layer, color)


def add_circle(center: Sequence[float], radius: float, *, layer: str | Layer | None = None, color: Color = None) -> Entity:
    return _add_soon({"type": "circle", "center": _place("center", center), "radius": _positive("radius", radius)}, layer, color)


def add_arc(
    center: Sequence[float], radius: float, start_angle: float, end_angle: float,
    *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """Counterclockwise from start_angle to end_angle."""
    return _add_soon({
        "type": "arc", "center": _place("center", center), "radius": _positive("radius", radius),
        "start_angle": _number("start_angle", start_angle), "end_angle": _number("end_angle", end_angle),
    }, layer, color)


def add_polyline(
    points: Iterable[Sequence[float]], *, closed: bool = False, bulges: Iterable[float] = (),
    layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """A bulge makes the segment after its point an arc: tan(angle / 4)."""
    places = [_place("points", point) for point in points]
    bends = [_number("bulges", bulge) for bulge in bulges]
    if len(places) < 2:
        raise Error(_say("A polyline needs at least two points"))
    if len(bends) > len(places):
        raise Error(_say("“bulges” has more values than there are points"))
    return _add_soon({"type": "polyline", "points": places, "bulges": bends, "closed": bool(closed)}, layer, color)


def add_rectangle(
    corner: Sequence[float], width: float, height: float, *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    x, y = _place("corner", corner)
    width, height = _number("width", width), _number("height", height)
    return add_polyline(
        [(x, y), (x + width, y), (x + width, y + height), (x, y + height)], closed=True, layer=layer, color=color
    )


def add_point(position: Sequence[float], *, layer: str | Layer | None = None, color: Color = None) -> Entity:
    return _add_soon({"type": "point", "position": _place("position", position)}, layer, color)


def add_ellipse(
    center: Sequence[float], major_axis: Sequence[float], ratio: float,
    *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """major_axis goes from the centre to an end; ratio is minor / major."""
    axis = _place("major_axis", major_axis)
    if math.hypot(*axis) <= _EPS:
        raise Error(_say("The ellipse has an axis of no length"))
    return _add_soon({
        "type": "ellipse", "center": _place("center", center), "major_axis": axis, "ratio": _positive("ratio", ratio),
    }, layer, color)


def add_text(
    text: object, position: Sequence[float], height: float = 2.5, rotation: float = 0.0,
    *, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    if not str(text):
        raise Error(_say("The text is empty"))
    return _add_soon({
        "type": "text", "text": str(text), "position": _place("position", position),
        "height": _positive("height", height), "rotation": _number("rotation", rotation),
    }, layer, color)


# --- Dimensions -------------------------------------------------------------
# In the current dimension style. They follow the objects their points are on.
# `text` replaces the measured value; "<>" in it stands for the value.

def add_linear_dimension(
    first: Sequence[float], second: Sequence[float], line_point: Sequence[float], *, rotation: float | None = None,
    text: str = "", layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """The distance along a direction, the dimension line going through
    line_point. Without `rotation` horizontal or vertical, by the side
    line_point is on, as with WYMLINIOWY. Between points on one level it is
    always horizontal, between points one above the other always vertical."""
    a, b, at = _place("first", first), _place("second", second), _place("line_point", line_point)
    if rotation is None:
        wide, tall = abs(b[0] - a[0]), abs(b[1] - a[1])
        aside, above = (max(min(a[i], b[i]) - at[i], at[i] - max(a[i], b[i]), 0.0) for i in (0, 1))
        if min(wide, tall) <= _EPS or max(aside, above) <= _EPS: # never a dimension of 0
            upright = tall > wide
        else:
            upright = aside > above
        rotation = 90.0 if upright else 0.0
    return _add(
        "dimension", layer, color, kind="linear", first=a, second=b, line_point=at, rotation=rotation, text=text
    )


def add_aligned_dimension(
    first: Sequence[float], second: Sequence[float], line_point: Sequence[float], *,
    text: str = "", layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """The distance between two points."""
    return _add("dimension", layer, color, kind="aligned", first=first, second=second, line_point=line_point, text=text)


def _round_dimension(kind: str, circle: Entity, text_point: Sequence[float], text: str, layer: typing.Any, color: Color) -> Entity:
    if circle.type not in ("circle", "arc"):
        raise Error(_say("Only a circle or an arc has a radius and a diameter"))
    center, at = circle.center, Point(*_place("text_point", text_point))
    away = at - center
    arm = (away / away.length if away.length > _EPS else Point(1.0, 0.0)) * circle.radius
    first = center if kind == "radius" else center - arm
    return _add("dimension", layer, color, kind=kind, first=first, second=center + arm, line_point=at, text=text)


def add_radius_dimension(
    circle: Entity, text_point: Sequence[float], *, text: str = "", layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """Of a circle or an arc; the text goes to text_point."""
    return _round_dimension("radius", circle, text_point, text, layer, color)


def add_diameter_dimension(
    circle: Entity, text_point: Sequence[float], *, text: str = "", layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    return _round_dimension("diameter", circle, text_point, text, layer, color)


def add_angular_dimension(
    vertex: Sequence[float], first: Sequence[float], second: Sequence[float], line_point: Sequence[float], *,
    text: str = "", layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """The angle at `vertex` between the directions to two points, on the side
    where line_point is."""
    return _add(
        "dimension", layer, color, kind="angular", vertex=vertex, first=first, second=second, line_point=line_point, text=text
    )


# --- Linetypes --------------------------------------------------------------

class LineMark(typing.NamedTuple):
    """What a linetype draws in every repetition besides its dashes, `at` a
    distance from its beginning: a text, whose middle lies there, or strokes,
    lists of points with X along the line and Y to its left. `offset` moves
    it to the left of the line, a negative one to the right."""

    at: float
    text: str = ""
    height: float = 0.0
    strokes: Sequence[Sequence[Sequence[float]]] = ()
    filled: bool = False #: the strokes are outlines of filled areas
    offset: float = 0.0


def linetypes() -> list[str]:
    return _host.call("linetypes")


def define_linetype(
    name: str, pattern: Iterable[float], marks: Iterable[LineMark] = (), *, description: str = "", from_ends: bool = False,
    replace: bool = False,
) -> str:
    """A pattern has dashes above zero, gaps below it and dots equal to it, in
    units of the drawing. A line with marks alone is one dash. With `from_ends`
    the marks are counted from both ends of every segment to its middle and
    look away from them. Gives back the name, for `linetype` of layers and
    objects."""
    _host.call(
        "define_linetype", name=name, description=description, pattern=[_number("pattern", dash) for dash in pattern],
        marks=[
            {**mark._asdict(), "strokes": [[_place("strokes", point) for point in stroke] for stroke in mark.strokes]}
            for mark in marks
        ],
        from_ends=from_ends, replace=replace,
    )
    return name


# --- Hatches and tables -----------------------------------------------------

class HatchLine(typing.NamedTuple):
    """A family of parallel lines through `base`, as in .pat files. The next
    line is `offset` away: X along the line, Y across it."""

    angle: float
    base: Sequence[float]
    offset: Sequence[float]
    dashes: Sequence[float] = () #: as in define_linetype(); none: whole lines


class HatchPattern(typing.NamedTuple):
    """A pattern of one's own, for add_hatch()."""

    name: str
    lines: Sequence[HatchLine]
    description: str = ""


def _pattern(pattern: object) -> object:
    if not isinstance(pattern, HatchPattern):
        return pattern
    return {"name": pattern.name, "description": pattern.description, "lines": [
        {"angle": line.angle, "base": _point(line.base), "offset": _point(line.offset), "dashes": list(line.dashes)}
        for line in pattern.lines
    ]}


def add_hatch(
    area: Entity | Iterable[Entity] | Sequence[float], pattern: str | HatchPattern = "ANSI31", *, scale: float = 1.0, rotation: float = 0.0,
    layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """Fills what the given objects enclose, one within another being a hole,
    or the closed area around a point. "SOLID" is a plain fill."""
    where: dict[str, object]
    if isinstance(area, Entity):
        where = {"around": [area.id]}
    else:
        parts = list(area)
        if len(parts) == 2 and not any(isinstance(part, Entity) for part in parts):
            where = {"point": _place("area", typing.cast("Sequence[float]", parts))}
        else:
            where = {"around": [part.id for part in typing.cast("list[Entity]", parts)]}
    return _add("hatch", layer, color, pattern=pattern, pattern_scale=scale, rotation=rotation, **where)


def _cells(rows: Iterable[Iterable[object]]) -> list[list[object]]:
    def cell(value: object) -> object:
        if isinstance(value, (int, float)) and not isinstance(value, bool):
            return _number("rows", value)
        return "" if value is None else str(value)

    return [[cell(value) for value in row] for row in rows]


def add_table(
    rows: Iterable[Iterable[object]], position: Sequence[float], *, title: str = "", header: bool = True,
    column_widths: Sequence[float] | None = None, scale: float = 1.0, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """A table hanging down from `position`, its upper left corner. With
    `header` the first of the rows names the columns. A text like "=SUMA(B2:B9)"
    is a formula. Without widths the columns fit their texts. `scale` is that
    of the texts."""
    cells = _cells(rows)
    if title:
        cells.insert(0, [title])
    return _add(
        "table", layer, color, cells=cells, position=position, title=bool(title), header=header,
        column_widths=None if column_widths is None else list(column_widths), text_scale=scale,
    )


# --- Blocks -----------------------------------------------------------------

class Block(typing.NamedTuple):
    name: str
    attributes: tuple[str, ...] #: the tags


def blocks() -> list[Block]:
    return [Block(values["name"], tuple(values["attributes"])) for values in _host.call("blocks")]


def insert_block(
    name: str, position: Sequence[float], *, scale: float | Sequence[float] = 1.0, rotation: float = 0.0,
    attributes: dict[str, object] | None = None, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """Attributes not given have their default values."""
    x, y = (scale, scale) if isinstance(scale, (int, float)) else scale
    return _add(
        "insert", layer, color, block=name, position=position, scale_x=x, scale_y=y, rotation=rotation,
        attributes=attributes or {},
    )


def add_attribute(
    tag: str, position: Sequence[float], height: float = 2.5, rotation: float = 0.0, *, default: object = "",
    prompt: str = "", layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """The place of an attribute, to be put into a block with define_block()."""
    return _add(
        "attribute", layer, color, tag=tag, position=position, height=height, rotation=rotation,
        default=str(default), prompt=prompt,
    )


def define_block(
    name: str, objects: Iterable[Entity], base: Sequence[float] = (0, 0), *, replace: bool = False, sign: str = "symbol",
) -> None:
    """Moves objects from the drawing into a block; insert_block() places it.

    `sign` tells what the Library does with it. A "symbol" is inserted. With
    "line" the user draws a line, and every polyline of the block, a sample
    along X, follows it as far to its left as it is above `base`. With "area"
    the user draws an outline that looks like the first polyline. Smaller
    outlines run inside it, hatches fill it, and the rest goes to its middle.
    "area_along" also turns the hatches like the first side of the outline. With "slope" the user shows
    a top and a foot, which look like the first and the second polyline, and
    strokes like the first line are drawn between them. "opening" is a gate:
    the first polyline is stretched between two posts, and the rest keeps its
    size at a post or in the middle. "area_corners" is an outline like "area"
    with what stands at its first corner repeated in every corner."""
    objects = list(objects)
    _host.call("define_block", name=name, ids=[entity.id for entity in objects], base=_point(base), replace=replace, sign=sign)
    for entity in objects:
        entity._forget()


# --- Layers -----------------------------------------------------------------

class Layer:
    """Has `name`, `color`, `visible`, `frozen`, `locked`, `printed`, `current`,
    `linetype` and `lineweight` in millimetres, None being the default one."""

    __slots__ = ("name",)
    name: str

    def __init__(self, name: str) -> None:
        object.__setattr__(self, "name", name)

    def __getattr__(self, name: str) -> typing.Any:
        if name.startswith("_"):
            raise AttributeError(name)
        for values in _host.call("layers"):
            if values["name"].casefold() == self.name.casefold():
                if name in values:
                    return values[name]
                raise AttributeError(_say("A layer has no property “%1”", name))
        raise Error(_say("There is no layer “%1”", self.name))

    def __setattr__(self, name: str, value: object) -> None:
        if name not in ("color", "visible", "frozen", "locked", "printed", "current", "lineweight", "linetype"):
            raise AttributeError(_say("A layer has no property “%1” that can be set", name))
        _host.call("set_layer", name=self.name, set={name: _color(value) if name == "color" else value})  # type: ignore[arg-type]

    def __repr__(self) -> str:
        return f"<layer {self.name}>"

    def make_current(self) -> None:
        self.current = True


class Layers:
    def __iter__(self) -> Iterator[Layer]:
        return iter([Layer(values["name"]) for values in _host.call("layers")])

    def __len__(self) -> int:
        return len(_host.call("layers"))

    def __contains__(self, name: str) -> bool:
        return any(values["name"].casefold() == name.casefold() for values in _host.call("layers"))

    def __getitem__(self, name: str) -> Layer:
        if name not in self:
            raise Error(_say("There is no layer “%1”", name))
        return Layer(name)

    @property
    def current(self) -> Layer:
        return next(Layer(values["name"]) for values in _host.call("layers") if values["current"])

    def ensure(self, name: str, color: Color = None) -> Layer:
        """The layer of this name, made when there is none. One that is there
        keeps its colour."""
        if name not in self:
            _host.call("set_layer", name=name, create=True, set={} if color is None else {"color": _color(color)})
        return Layer(name)


layers = Layers()


def _layer_name(layer: str | Layer) -> str:
    return layer.name if isinstance(layer, Layer) else layer


# --- Sheets -----------------------------------------------------------------

class _Space:
    """`with space:` makes everything inside work on it: new objects go there
    and entities() are those of it."""

    def __init__(self, id: int) -> None:
        self._id = id
        self._home = _host.drawing
        self._before: list[tuple[int, int]] = []

    def __enter__(self) -> typing.Self:
        self._before.append((_host.drawing, _host.call("use_space", id=self._here())))
        return self

    def __exit__(self, *_: object) -> None:
        home, before = self._before.pop()
        if home == _host.drawing: # an error may leave another one open
            _host.call("use_space", id=before)

    def _here(self) -> int:
        return self._id


class Model(_Space):
    """The space where the drawing itself is."""


model = Model(0)


class Layout(_Space):
    """A sheet ready to print, in millimetres from its lower left corner."""

    def _here(self) -> int:
        if self._home != _host.drawing:
            raise Error(_say("This layout is from another drawing than the one the script is working on"))
        return self._id

    def _read(self) -> dict[str, typing.Any]:
        id = self._here()
        for values in _host.call("layouts"):
            if values["id"] == id:
                return values
        raise Error(_say("This layout is no longer in the drawing"))

    @property
    def name(self) -> str:
        return self._read()["name"]

    @property
    def width(self) -> float:
        return float(self._read()["width"])

    @property
    def height(self) -> float:
        return float(self._read()["height"])

    @property
    def margin(self) -> float:
        return float(self._read()["margin"])

    @property
    def monochrome(self) -> bool:
        """Is everything printed in black?"""
        return self._read()["monochrome"]

    @property
    def printable(self) -> tuple[Point, Point]:
        """The corners of the sheet without its margins."""
        low, high = self._read()["printable"]
        return _read_point(low), _read_point(high)

    def update(
        self, *, name: str | None = None, paper: Paper | None = None, landscape: bool = True,
        margin: float | None = None, monochrome: bool | None = None,
    ) -> None:
        values = {"name": name, **_sheet(paper, landscape), "margin": margin, "monochrome": monochrome}
        _host.call("set_layout", id=self._here(), set={key: value for key, value in values.items() if value is not None})

    def delete(self) -> None:
        """With all that is on it."""
        _host.call("remove_layout", id=self._here())

    def __repr__(self) -> str:
        return f"<Layout {self.name}>"


#: "A4", "A3", "A2", "A1", "A0" or the width and height in millimetres
Paper = typing.Union[str, "tuple[float, float]"]


def _sheet(paper: Paper | None, landscape: bool) -> dict[str, object]:
    if paper is None:
        return {}
    if isinstance(paper, str):
        return {"paper": paper, "landscape": landscape}
    width, height = _place("paper", paper)
    return {"width": width, "height": height}


def layouts() -> list[Layout]:
    """In the order of their tabs."""
    return [Layout(values["id"]) for values in _host.call("layouts")]


def add_layout(
    name: str = "", paper: Paper = "A4", *, landscape: bool = True, margin: float = 10.0, monochrome: bool = False,
    view: bool = True,
) -> Layout:
    """A new sheet. With `view` it shows the whole model already."""
    return Layout(_host.call(
        "add_layout", name=name, **_sheet(paper, landscape), margin=margin, monochrome=monochrome, view=view
    ))


def add_view(
    corner: Sequence[float], width: float, height: float, *, scale: float | str | None = None,
    view_center: Sequence[float] | None = None, layer: str | Layer | None = None, color: Color = None,
) -> Entity:
    """A window onto the model, on the sheet worked on; `corner` is its lower
    left one. The scale is a text like "1:50" or paper millimetres per unit;
    without it and view_center the whole model is shown."""
    x, y = _place("corner", corner)
    width, height = _positive("width", width), _positive("height", height)
    values: dict[str, object] = {"center": (x + width / 2, y + height / 2), "width": width, "height": height}
    if scale is not None:
        values["view_scale"] = scale
    if view_center is not None:
        values["view_center"] = view_center
    return _add("sheet_view", layer, color, **values)


# --- Drawings and files -----------------------------------------------------

Path = typing.Union[str, "os.PathLike[str]"]


class Drawing:
    """A drawing worked on. `path` is None when it has no file yet; `skipped`
    tells how many objects of a DXF file PongoCAD could not read."""

    def __init__(self, name: str, path: pathlib.Path | None, skipped: int = 0) -> None:
        self.name = name
        self.path = path
        self.skipped = skipped
        self._number = 0

    def __enter__(self) -> Drawing:
        return self

    def __exit__(self, *_: object) -> None:
        while self in _drawings: # with those opened after it and left open
            _drawings[-1].close()

    def _check(self) -> None:
        if _drawings[-1] is not self:
            raise Error(_say("The script is working on another drawing now"))

    def close(self) -> None:
        """Changes that were not saved are lost. The drawing opened before is
        worked on again."""
        self._check()
        if len(_drawings) == 1:
            raise Error(_say("A script cannot close the drawing open in PongoCAD"))
        _host.call("close_drawing")
        _drawings.pop()
        _host.drawing = _drawings[-1]._number

    def save(self, path: Path | None = None) -> None:
        """Without a path to the file it was opened from. The extension, .pongo
        or .dxf, tells the format."""
        self._check()
        if path is None and self.path is None:
            raise Error(_say("This drawing has no file yet: give a path"))
        _host.call("save_drawing", path=str(self.path if path is None else _full(path)))

    def export_pdf(
        self, path: Path, spaces: Layout | Model | Iterable[Layout | Model] | None = None, *, paper: Paper = "A4",
        landscape: bool = True, scale: float | str | None = None, monochrome: bool | None = None,
    ) -> None:
        """One file, a page for each sheet: all of them, or those given, `model`
        too. A drawing without sheets gives a page with the model. `paper`,
        `landscape` and `scale` are for the model; without a scale it is as
        large as fits."""
        self._check()
        chosen = [spaces] if isinstance(spaces, _Space) else spaces
        _host.call(
            "export_pdf", path=str(_full(path)), spaces=None if chosen is None else [space._here() for space in chosen],
            **_sheet(paper, landscape), scale=scale, monochrome=monochrome,
        )

    def __repr__(self) -> str:
        return f"<Drawing {self.name}>"


_drawings: list[Drawing] = [] # the last one is worked on
_numbers = 0


def _start(job: dict[str, str]) -> None:
    _drawings[:] = [Drawing(job["name"], pathlib.Path(job["path"]) if job["path"] else None)]


def _only_shown() -> None:
    if len(_drawings) > 1:
        raise Error(_say("Objects can be selected only in the drawing open in PongoCAD"))


def _full(path: Path) -> pathlib.Path:
    """Relative paths start at the folder of the drawing shown."""
    full = pathlib.Path(path).expanduser()
    if full.is_absolute():
        return full
    shown = _drawings[0].path
    if shown is None:
        raise Error(_say("Give a full path instead of “%1”: the open drawing is not saved yet", path))
    return shown.parent / full


def drawing() -> Drawing:
    """The one worked on: that shown, or the last one the script opened."""
    return _drawings[-1]


def _opened(made: Drawing) -> Drawing:
    global _numbers
    _numbers += 1
    made._number = _host.drawing = _numbers
    _drawings.append(made)
    return made


def open_drawing(path: Path) -> Drawing:
    """Opens a .pongo or .dxf file without showing it. Until it is closed all
    functions work on it:

        with pc.open_drawing(path) as drawing:
            for text in pc.entities("text"):
                text.height = 3.5
            drawing.save()
    """
    full = _full(path)
    return _opened(Drawing(full.stem, full, _host.call("open_drawing", path=str(full))))


def new_drawing() -> Drawing:
    """An empty one, used like that of open_drawing()."""
    _host.call("new_drawing")
    return _opened(Drawing("", None))


# --- Questions --------------------------------------------------------------
# Enter takes the default; without one it ends the command, as Esc does.

def _ask(kind: str, prompt: str, default: object = None, shown: str = "", **values: object) -> typing.Any:
    prompt = prompt.strip().removesuffix(":")
    if shown:
        prompt += f" <{shown}>"
    return _host.call("ask", kind=kind, prompt=prompt + ":", default=default, **values)


def _shown(value: float | None) -> str:
    return "" if value is None else f"{value:.10g}"


def ask_point(prompt: str = "", *, base: Sequence[float] | None = None) -> Point:
    """A point clicked or typed; with `base` a line is drawn from there."""
    return _read_point(_ask("point", prompt or _say("Pick a point"), base=None if base is None else _point(base)))


def ask_number(prompt: str = "", *, default: float | None = None) -> float:
    return float(_ask("number", prompt or _say("Enter a number"), default, _shown(default)))


def ask_integer(prompt: str = "", *, default: int | None = None) -> int:
    while True:
        value = ask_number(prompt or _say("Enter a whole number"), default=default)
        if value.is_integer():
            return int(value)
        print(_say("It has to be a whole number."))


def ask_text(prompt: str = "", *, default: str | None = None) -> str:
    return _ask("text", prompt or _say("Enter a text"), default, default or "")


_Choice = typing.TypeVar("_Choice")


def ask_choice(prompt: str, options: Sequence[_Choice], *, default: _Choice | None = None) -> _Choice:
    labels = [str(option) for option in options]
    initials = [label[:1].upper() for label in labels]
    own = len(set(initials)) == len(labels) and all(initial.isalpha() for initial in initials)
    keys = initials if own else [chr(ord("A") + i) for i in range(len(labels))]
    shown = "/".join(f"{label} ({key})" for key, label in zip(keys, labels))
    chosen = _ask(
        "choice", f"{prompt.strip().removesuffix(':')} [{shown}]", None if default is None else options.index(default),
        "" if default is None else str(default), keys=keys, labels=labels,
    )
    return options[chosen]


def ask_yes_no(prompt: str, *, default: bool | None = None) -> bool:
    yes, no = _say("Yes"), _say("No")
    return ask_choice(prompt, (yes, no), default=None if default is None else yes if default else no) == yes


def ask_selection(prompt: str = "") -> list[Entity]:
    """Objects the user selects. The first question takes those selected before."""
    _only_shown()
    ids = _ask("objects", prompt or _say("Select objects"))
    return [Entity(values["id"], values) for values in _host.call("entities", ids=ids)]


def ask_folder(prompt: str = "") -> pathlib.Path:
    """Giving up the window ends the command, as Esc does."""
    return pathlib.Path(_ask("folder", prompt or _say("Choose a folder"))[0])


def ask_files(prompt: str = "", *, filter: str = "") -> list[pathlib.Path]:
    return [pathlib.Path(path) for path in _ask("files", prompt or _say("Choose drawings"), filter=filter or _say("Drawings (*.pongo *.mcad *.dxf *.dwg)"))]


def ask_save_file(prompt: str = "", *, name: str = "", filter: str = "") -> pathlib.Path:
    """The window asks before a file is replaced."""
    return pathlib.Path(_ask("save", prompt or _say("Save As"), name=name, filter=filter)[0])


# --- Commands ---------------------------------------------------------------

_Function = typing.TypeVar("_Function", bound=Callable[..., object])


def command(name: str, *, title: str = "", labels: dict[str, str] | None = None) -> Callable[[_Function], _Function]:
    """Makes a function a command of PongoCAD. It is asked for its parameters
    first, by their types and with their defaults; `labels` are the questions.
    `name` and `title` have to be plain texts: PongoCAD reads them without
    running the file."""

    def register(function: _Function) -> _Function:
        _commands[name.strip().upper()] = _Command(function, labels or {})
        return function

    return register
