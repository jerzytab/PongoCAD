#pragma once

#include <pongocad/lisp/Host.hpp>

#include <QString>

#include <functional>
#include <map>
#include <string>

namespace pongocad::core::commands {
class UndoStack;
}
namespace pongocad::core::model {
class Document;
}

namespace pongocad::ui {

class CanvasWidget;

/// The system variables of AutoCAD that programs ask for, as far as something here answers to them. Those that only
/// steer AutoCAD itself are remembered, so that a program can put them back.
class LispVariables {
public:
    LispVariables(CanvasWidget& canvas, core::model::Document& document, core::commands::UndoStack& undo) noexcept
        : canvas_{canvas}, document_{document}, undo_{undo} {}

    [[nodiscard]] lisp::Variable get(const std::string& name) const;
    /// False when there is no such variable, or the value cannot be used.
    bool set(const std::string& name, const lisp::Variable& value);

    void setFile(const QString& path, const QString& name) { path_ = path; name_ = name; }
    /// By the last AREA.
    void setMeasured(double area, double perimeter) { remembered_["AREA"] = area; remembered_["PERIMETER"] = perimeter; }
    void setLastPoint(const lisp::Point& point) noexcept { lastPoint_ = point; }
    [[nodiscard]] lisp::Point lastPoint() const noexcept { return lastPoint_; }

private:
    [[nodiscard]] int snapModes() const;
    void setSnapModes(int bits);

    CanvasWidget& canvas_;
    core::model::Document& document_;
    core::commands::UndoStack& undo_;
    QString path_{};
    QString name_{};
    lisp::Point lastPoint_{};
    std::map<std::string, lisp::Variable, std::less<>> remembered_{
        {"CMDECHO", 1},  {"BLIPMODE", 0}, {"FILEDIA", 1},    {"CMDDIA", 1},     {"ATTDIA", 0},  {"ATTREQ", 1},   {"EXPERT", 0},
        {"REGENMODE", 1}, {"HIGHLIGHT", 1}, {"MENUECHO", 0}, {"NOMUTT", 0},    {"PICKFIRST", 1}, {"PICKADD", 2}, {"PICKAUTO", 1},
        {"PLINETYPE", 2}, {"DIMZIN", 8},  {"ELEVATION", 0.0}, {"THICKNESS", 0.0}, {"UCSFOLLOW", 0}, {"DRAGMODE", 2},
        {"USERI1", 0},   {"USERI2", 0},   {"USERI3", 0},     {"USERI4", 0},     {"USERI5", 0},  {"USERR1", 0.0}, {"USERR2", 0.0},
        {"USERR3", 0.0}, {"USERR4", 0.0}, {"USERR5", 0.0},   {"USERS1", std::string{}}, {"USERS2", std::string{}},
        {"USERS3", std::string{}}, {"USERS4", std::string{}}, {"USERS5", std::string{}}, {"PLINEGEN", 0}, {"MIRRTEXT", 0},
        {"SORTENTS", 127}, {"UCSDETECT", 0}, {"PEDITACCEPT", 0}, {"QAFLAGS", 0}, {"AREA", 0.0}, {"PERIMETER", 0.0},
        {"SNAPANG", 0.0}, {"ACADPREFIX", std::string{}}, {"MODEMACRO", std::string{}}, {"PROXYNOTICE", 0},
    };
};

} // namespace pongocad::ui
