#include "ChatToolSpecs.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace microcad::ui {

namespace {

// Only the part of JSON Schema that all the providers take: no "null", "oneOf" or "$ref".
constexpr const char* kTools = R"json([
{
  "name": "read_drawing",
  "description": "Lists objects of the drawing with their ids and geometry, together with your changes that wait for the user. Without filters it lists everything; big drawings are cut, so filter them.",
  "parameters": {"type": "object", "properties": {
    "selected": {"type": "boolean", "description": "Only the objects the user has selected"},
    "layer": {"type": "string"},
    "type": {"type": "string", "description": "line, circle, arc, polyline, point, ellipse, text, dimension, insert, table, hatch..."},
    "area": {"type": "array", "items": {"type": "number"}, "description": "[x1, y1, x2, y2]: only what reaches into it"},
    "ids": {"type": "array", "items": {"type": "integer"}, "description": "Ids of the objects"},
    "limit": {"type": "integer", "description": "At most so many objects; usually 150"}
  }}
},
{
  "name": "look_at_drawing",
  "description": "Gives a picture of the drawing with your changes in it. Look at what you have drawn before you say it is done, and correct what is wrong.",
  "parameters": {"type": "object", "properties": {
    "area": {"type": "array", "items": {"type": "number"}, "description": "[x1, y1, x2, y2]; without it your new objects or, when there are none, the whole drawing"}
  }}
},
{
  "name": "add_objects",
  "description": "Draws new objects and gives their ids, in the same order. Angles are in degrees, counterclockwise from the X axis. A point is [x, y]. Fields by type:\n- line: start, end\n- circle: center, radius\n- arc: center, radius, start_angle, end_angle (always goes counterclockwise)\n- polyline: points, closed, bulges (one for each segment: tan of a quarter of the arc's angle, positive counterclockwise, 0 for a straight one)\n- ellipse: center, major_axis (vector from the center to an end), ratio (minor / major)\n- point: position\n- text: text, position (left end of the baseline), height, rotation\n- dimension: kind and, when the measured value is not to be shown, text. linear: first, second, line_point (the dimension line goes through it), rotation (0 measures horizontally, 90 vertically). aligned: first, second, line_point. radius: first = the center, second = a point on the circle, line_point = where the text goes. diameter: first and second = opposite points on the circle, line_point = where the text goes. angular: vertex, first, second, line_point\n- insert: block (one of the drawing), position, scale_x, scale_y, rotation, attributes\n- hatch: around (ids of objects that enclose the area) or point (inside a closed area), pattern (SOLID, ANSI31...), pattern_scale, rotation\n- table: cells (rows of texts), position (upper left corner), title, header (whether the first row is one), text_scale",
  "parameters": {"type": "object", "properties": {
    "objects": {"type": "array", "items": {"type": "object", "properties": {
      "type": {"type": "string", "enum": ["line", "circle", "arc", "polyline", "ellipse", "point", "text", "dimension", "insert", "hatch", "table"]},
      "layer": {"type": "string", "description": "An existing layer; without it the current one"},
      "color": {"type": "string", "description": "#rrggbb; without it the color of the layer"},
      "linetype": {"type": "string", "description": "A loaded one; without it that of the layer"},
      "linetype_scale": {"type": "number"},
      "start": {"type": "array", "items": {"type": "number"}},
      "end": {"type": "array", "items": {"type": "number"}},
      "center": {"type": "array", "items": {"type": "number"}},
      "radius": {"type": "number"},
      "start_angle": {"type": "number"},
      "end_angle": {"type": "number"},
      "points": {"type": "array", "items": {"type": "array", "items": {"type": "number"}}},
      "bulges": {"type": "array", "items": {"type": "number"}},
      "closed": {"type": "boolean"},
      "major_axis": {"type": "array", "items": {"type": "number"}},
      "ratio": {"type": "number"},
      "position": {"type": "array", "items": {"type": "number"}},
      "text": {"type": "string"},
      "height": {"type": "number"},
      "rotation": {"type": "number"},
      "kind": {"type": "string", "enum": ["linear", "aligned", "radius", "diameter", "angular"]},
      "first": {"type": "array", "items": {"type": "number"}},
      "second": {"type": "array", "items": {"type": "number"}},
      "vertex": {"type": "array", "items": {"type": "number"}},
      "line_point": {"type": "array", "items": {"type": "number"}},
      "block": {"type": "string"},
      "scale_x": {"type": "number"},
      "scale_y": {"type": "number"},
      "around": {"type": "array", "items": {"type": "integer"}},
      "point": {"type": "array", "items": {"type": "number"}},
      "pattern": {"type": "string"},
      "pattern_scale": {"type": "number"},
      "cells": {"type": "array", "items": {"type": "array", "items": {"type": "string"}}},
      "title": {"type": "boolean"},
      "header": {"type": "boolean"},
      "text_scale": {"type": "number"}
    }, "required": ["type"]}}
  }, "required": ["objects"]}
},
{
  "name": "change_objects",
  "description": "Changes fields of existing objects, all of them the same way. The fields are those of add_objects and read_drawing; give only the ones to change.",
  "parameters": {"type": "object", "properties": {
    "ids": {"type": "array", "items": {"type": "integer"}, "description": "Ids of the objects"},
    "set": {"type": "object", "properties": {
      "layer": {"type": "string"},
      "color": {"type": "string", "description": "#rrggbb or bylayer"},
      "linetype": {"type": "string", "description": "A loaded one or bylayer"},
      "linetype_scale": {"type": "number"},
      "start": {"type": "array", "items": {"type": "number"}},
      "end": {"type": "array", "items": {"type": "number"}},
      "center": {"type": "array", "items": {"type": "number"}},
      "radius": {"type": "number"},
      "start_angle": {"type": "number"},
      "end_angle": {"type": "number"},
      "points": {"type": "array", "items": {"type": "array", "items": {"type": "number"}}},
      "bulges": {"type": "array", "items": {"type": "number"}},
      "closed": {"type": "boolean"},
      "major_axis": {"type": "array", "items": {"type": "number"}},
      "ratio": {"type": "number"},
      "position": {"type": "array", "items": {"type": "number"}},
      "text": {"type": "string"},
      "height": {"type": "number"},
      "rotation": {"type": "number"},
      "first": {"type": "array", "items": {"type": "number"}},
      "second": {"type": "array", "items": {"type": "number"}},
      "vertex": {"type": "array", "items": {"type": "number"}},
      "line_point": {"type": "array", "items": {"type": "number"}},
      "scale_x": {"type": "number"},
      "scale_y": {"type": "number"},
      "pattern": {"type": "string"},
      "pattern_scale": {"type": "number"}
    }}
  }, "required": ["ids", "set"]}
},
{
  "name": "transform_objects",
  "description": "Moves (by), rotates (about, angle), scales (about, factor) or mirrors (in the line from a to b) objects, or copies of them.",
  "parameters": {"type": "object", "properties": {
    "ids": {"type": "array", "items": {"type": "integer"}, "description": "Ids of the objects"},
    "kind": {"type": "string", "enum": ["move", "rotate", "scale", "mirror"]},
    "by": {"type": "array", "items": {"type": "number"}, "description": "[dx, dy]"},
    "about": {"type": "array", "items": {"type": "number"}},
    "angle": {"type": "number"},
    "factor": {"type": "number"},
    "a": {"type": "array", "items": {"type": "number"}},
    "b": {"type": "array", "items": {"type": "number"}},
    "copy": {"type": "boolean", "description": "Leaves the originals and gives the ids of the copies"}
  }, "required": ["ids", "kind"]}
},
{
  "name": "remove_objects",
  "description": "Removes objects.",
  "parameters": {"type": "object", "properties": {"ids": {"type": "array", "items": {"type": "integer"}, "description": "Ids of the objects"}}, "required": ["ids"]}
},
{
  "name": "set_layer",
  "description": "Makes a layer or changes an existing one.",
  "parameters": {"type": "object", "properties": {
    "name": {"type": "string"},
    "color": {"type": "string", "description": "#rrggbb"},
    "linetype": {"type": "string", "description": "A loaded one"},
    "lineweight": {"type": "number", "description": "In millimetres, e.g. 0.13, 0.25, 0.5"},
    "current": {"type": "boolean", "description": "New objects go to it from now on"}
  }, "required": ["name"]}
},
{
  "name": "calculate",
  "description": "Counts expressions exactly: + - * / ^, brackets, pi, sqrt, sin, cos, tan, asin, acos, atan and so on; angles in degrees. Use it for anything you cannot count in your head for sure.",
  "parameters": {"type": "object", "properties": {
    "expressions": {"type": "array", "items": {"type": "string"}}
  }, "required": ["expressions"]}
}
])json";

} // namespace

std::vector<assistant::ToolSpec> chatToolSpecs() {
    std::vector<assistant::ToolSpec> out;
    for (const auto& tool : QJsonDocument::fromJson(kTools).array()) {
        out.push_back({
            tool[QStringLiteral("name")].toString(), tool[QStringLiteral("description")].toString(),
            tool[QStringLiteral("parameters")].toObject()
        });
    }
    return out;
}

} // namespace microcad::ui
