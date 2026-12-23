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
  "description": "Lists objects with their ids and geometry, your waiting changes included. Filter big drawings.",
  "parameters": {"type": "object", "properties": {
    "selected": {"type": "boolean", "description": "Only what the user has selected"},
    "layer": {"type": "string"},
    "type": {"type": "string"},
    "area": {"type": "array", "items": {"type": "number"}, "description": "[x1, y1, x2, y2]"},
    "ids": {"type": "array", "items": {"type": "integer"}},
    "limit": {"type": "integer", "description": "Usually 150"}
  }}
},
{
  "name": "look_at_drawing",
  "description": "Gives a picture of the drawing or of an area of it. After you draw you get one anyway.",
  "parameters": {"type": "object", "properties": {
    "area": {"type": "array", "items": {"type": "number"}, "description": "[x1, y1, x2, y2]"}
  }}
},
{
  "name": "add_objects",
  "description": "Draws objects; gives their ids in the same order and a picture. A number may be a sum the program counts exactly: \"80/2\", \"5*sin(30)\". A point is \"x, y\": \"80-2*5, 0\". Angles are in degrees, counterclockwise from X. Fields by type:\n- line: start, end\n- circle: center, radius\n- arc: center, radius, start_angle, end_angle (counterclockwise)\n- polyline: points, closed, bulges (one for each segment: tan(angle of the arc / 4), positive counterclockwise, 0 straight)\n- ellipse: center, major_axis (vector from the center to an end), ratio (minor / major)\n- point: position\n- text: text, position (left end of the baseline), height, rotation\n- dimension: kind; text only to replace the measured value. linear: first, second, line_point (on the dimension line), rotation (0 measures horizontally, 90 vertically). aligned: first, second, line_point. radius: first = center, second = on the circle, line_point = the text. diameter: first, second = opposite points on the circle, line_point = the text. angular: vertex, first, second, line_point\n- insert: block, position, scale_x, scale_y, rotation\n- hatch: around (ids of the objects that enclose it) or point (inside a closed area), pattern (SOLID, ANSI31...), pattern_scale, rotation\n- table: cells (rows of texts), position (upper left corner), title, header (whether the first row is one), text_scale",
  "parameters": {"type": "object", "properties": {
    "objects": {"type": "array", "items": {"type": "object", "properties": {
      "type": {"type": "string", "enum": ["line", "circle", "arc", "polyline", "ellipse", "point", "text", "dimension", "insert", "hatch", "table"]},
      "layer": {"type": "string", "description": "An existing one; without it the current one"},
      "color": {"type": "string", "description": "#rrggbb; without it that of the layer"},
      "linetype": {"type": "string", "description": "A loaded one"},
      "linetype_scale": {"type": "string"},
      "start": {"type": "string"}, "end": {"type": "string"}, "center": {"type": "string"}, "radius": {"type": "string"}, "start_angle": {"type": "string"}, "end_angle": {"type": "string"},
      "points": {"type": "array", "items": {"type": "string"}},
      "bulges": {"type": "array", "items": {"type": "string"}},
      "closed": {"type": "boolean"},
      "major_axis": {"type": "string"}, "ratio": {"type": "string"}, "position": {"type": "string"}, "text": {"type": "string"}, "height": {"type": "string"}, "rotation": {"type": "string"},
      "kind": {"type": "string", "enum": ["linear", "aligned", "radius", "diameter", "angular"]},
      "first": {"type": "string"}, "second": {"type": "string"}, "vertex": {"type": "string"}, "line_point": {"type": "string"},
      "block": {"type": "string"}, "scale_x": {"type": "string"}, "scale_y": {"type": "string"},
      "around": {"type": "array", "items": {"type": "integer"}},
      "point": {"type": "string"}, "pattern": {"type": "string"}, "pattern_scale": {"type": "string"},
      "cells": {"type": "array", "items": {"type": "array", "items": {"type": "string"}}},
      "title": {"type": "boolean"},
      "header": {"type": "boolean"},
      "text_scale": {"type": "string"}
    }, "required": ["type"]}},
    "more": {"type": "boolean", "description": "You will draw more before you need the picture"}
  }, "required": ["objects"]}
},
{
  "name": "change_objects",
  "description": "Changes fields of objects, of all of them the same way: those of add_objects, only the ones to change.",
  "parameters": {"type": "object", "properties": {
    "ids": {"type": "array", "items": {"type": "integer"}},
    "set": {"type": "object", "properties": {
      "layer": {"type": "string"},
      "color": {"type": "string", "description": "#rrggbb or bylayer"},
      "linetype": {"type": "string", "description": "A loaded one or bylayer"},
      "linetype_scale": {"type": "string"},
      "start": {"type": "string"}, "end": {"type": "string"}, "center": {"type": "string"}, "radius": {"type": "string"}, "start_angle": {"type": "string"}, "end_angle": {"type": "string"},
      "points": {"type": "array", "items": {"type": "string"}},
      "bulges": {"type": "array", "items": {"type": "string"}},
      "closed": {"type": "boolean"},
      "major_axis": {"type": "string"}, "ratio": {"type": "string"}, "position": {"type": "string"}, "text": {"type": "string"}, "height": {"type": "string"}, "rotation": {"type": "string"},
      "first": {"type": "string"}, "second": {"type": "string"}, "vertex": {"type": "string"}, "line_point": {"type": "string"},
      "scale_x": {"type": "string"}, "scale_y": {"type": "string"}, "pattern": {"type": "string"}, "pattern_scale": {"type": "string"}
    }},
    "more": {"type": "boolean"}
  }, "required": ["ids", "set"]}
},
{
  "name": "transform_objects",
  "description": "Moves (by), rotates (about, angle), scales (about, factor) or mirrors (in the line from a to b) objects or copies of them.",
  "parameters": {"type": "object", "properties": {
    "ids": {"type": "array", "items": {"type": "integer"}},
    "kind": {"type": "string", "enum": ["move", "rotate", "scale", "mirror"]},
    "by": {"type": "string"}, "about": {"type": "string"}, "angle": {"type": "string"}, "factor": {"type": "string"}, "a": {"type": "string"}, "b": {"type": "string"},
    "copy": {"type": "boolean", "description": "Leaves the originals and gives the ids of the copies"},
    "more": {"type": "boolean"}
  }, "required": ["ids", "kind"]}
},
{
  "name": "remove_objects",
  "description": "Removes objects.",
  "parameters": {"type": "object", "properties": {
    "ids": {"type": "array", "items": {"type": "integer"}},
    "more": {"type": "boolean"}
  }, "required": ["ids"]}
},
{
  "name": "set_layer",
  "description": "Makes a layer or changes one.",
  "parameters": {"type": "object", "properties": {
    "name": {"type": "string"},
    "color": {"type": "string", "description": "#rrggbb"},
    "linetype": {"type": "string", "description": "A loaded one"},
    "lineweight": {"type": "number", "description": "Millimetres: 0.13, 0.25, 0.5..."},
    "current": {"type": "boolean", "description": "New objects go to it"}
  }, "required": ["name"]}
},
{
  "name": "calculate",
  "description": "Counts expressions: + - * / ^, brackets, pi, sqrt, sin, cos, tan, asin, acos, atan; angles in degrees. Only when you must know a value before you draw; the other tools count for themselves.",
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
