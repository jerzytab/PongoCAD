#include <pongocad/ui/Shortcuts.hpp>

#include "Translated.hpp"

#include <QSettings>
#include <QStringList>

#include <algorithm>
#include <array>

namespace pongocad::ui {

namespace {

constexpr std::array kKeyActions{
    KeyAction{"mode.osnap", "2D Object Snap"},
    KeyAction{"mode.grid", "Grid Display"},
    KeyAction{"mode.ortho", "Ortho Mode"},
    KeyAction{"mode.snap", "Snap Mode"},
    KeyAction{"mode.polar", "Polar Tracking"},
    KeyAction{"mode.tracking", "Object Snap Tracking"},
    KeyAction{"mode.lineweight", "Lineweight"},
    KeyAction{"mode.quickProperties", "Quick Properties"},
    KeyAction{"show.console", "Enlarge the Console"},
    KeyAction{"show.coordinates", "Coordinates on the Status Bar"},
    KeyAction{"show.palettes", "Hide or Show Palettes"},
    KeyAction{"go.nextDrawing", "Next Drawing"},
    KeyAction{"go.previousDrawing", "Previous Drawing"},
    KeyAction{"go.nextLayout", "Next Layout"},
    KeyAction{"go.previousLayout", "Previous Layout"},
    KeyAction{"tool.cancel", "Cancel the Command"},
};

struct Default {
    const char* action;
    const char* keys; ///< "; " between combinations
};

/// As in AutoCAD, for what PongoCAD has.
constexpr std::array kDefaults{
    Default{"HELP", "F1"},
    Default{"mode.osnap", "F3; Ctrl+F"},
    Default{"mode.grid", "F7; Ctrl+G"},
    Default{"mode.ortho", "F8"},
    Default{"mode.snap", "F9"},
    Default{"mode.polar", "F10"},
    Default{"mode.tracking", "F11"},
    Default{"mode.quickProperties", "Ctrl+Shift+P"},
    Default{"show.console", "F2"},
    Default{"show.coordinates", "Ctrl+I"},
    Default{"show.palettes", "Ctrl+Shift+H"},
    Default{"go.nextDrawing", "Ctrl+Tab"},
    Default{"go.previousDrawing", "Ctrl+Shift+Tab"},
    Default{"go.nextLayout", "Ctrl+PgDown"},
    Default{"go.previousLayout", "Ctrl+PgUp"},
    Default{"tool.cancel", "Ctrl+[; Ctrl+\\"},
    Default{"NEW", "Ctrl+N"},
    Default{"OPEN", "Ctrl+O"},
    Default{"QSAVE", "Ctrl+S"},
    Default{"SAVEAS", "Ctrl+Shift+S"},
    Default{"PRINT", "Ctrl+P"},
    Default{"CLOSE", "Ctrl+F4"},
    Default{"QUIT", "Ctrl+Q"},
    Default{"UNDO", "Ctrl+Z"},
    Default{"REDO", "Ctrl+Y"},
    Default{"CUTCLIP", "Ctrl+X"},
    Default{"COPYCLIP", "Ctrl+C"},
    Default{"COPYBASE", "Ctrl+Shift+C"},
    Default{"PASTECLIP", "Ctrl+V"},
    Default{"PASTEBLOCK", "Ctrl+Shift+V"},
    Default{"ERASE", "Del"},
    Default{"SELECTALL", "Ctrl+A"},
    Default{"PICKSTYLE", "Ctrl+Shift+A"},
    Default{"FIND", "Ctrl+Shift+F"}, // AutoCAD gives Ctrl+F to snapping
    Default{"HYPERLINK", "Ctrl+K"},
    Default{"SEARCH", "Ctrl+Shift+K"},
    Default{"CLEANSCREENON", "Ctrl+0"},
    Default{"PROPERTIES", "Ctrl+1"},
    Default{"LIBRARY", "Ctrl+2"}, // in place of DesignCenter
    Default{"QUICKCALC", "Ctrl+8"},
    Default{"COMMANDLINE", "Ctrl+9"},
};

const QString kGroup = QStringLiteral("shortcuts");

/// Without what cannot be a shortcut, e.g. in an entry changed by hand.
Shortcuts::Keys fromText(const QString& text) {
    auto keys = QKeySequence::listFromString(text, QKeySequence::PortableText);
    keys.removeIf([](const QKeySequence& one) { return one.isEmpty() || !Shortcuts::refusal(one).isEmpty(); });
    return keys;
}

const std::map<QString, Shortcuts::Keys>& defaults() {
    static const auto all = [] {
        std::map<QString, Shortcuts::Keys> out;
        for (const auto& row : kDefaults) {
            out.emplace(QString::fromLatin1(row.action), fromText(QString::fromLatin1(row.keys)));
        }
        return out;
    }();
    return all;
}

} // namespace

std::span<const KeyAction> keyActions() noexcept {
    return kKeyActions;
}

Shortcuts::Keys Shortcuts::of(const QString& action) const {
    if (const auto changed = changes_.find(action); changed != changes_.end()) {
        return changed->second;
    }
    const auto usual = defaults().find(action);
    return usual != defaults().end() ? usual->second : Keys{};
}

QString Shortcuts::text(const QString& action) const {
    QStringList out;
    for (const auto& keys : of(action)) {
        out.append(keys.toString(QKeySequence::NativeText));
    }
    return out.join(QStringLiteral(", "));
}

std::map<QString, Shortcuts::Keys> Shortcuts::all() const {
    auto out = changes_;
    out.insert(defaults().begin(), defaults().end()); // keeps those that are there
    std::erase_if(out, [](const auto& entry) { return entry.second.isEmpty(); });
    return out;
}

QString Shortcuts::actionWith(const QKeySequence& keys) const {
    for (const auto& [action, has] : all()) {
        if (has.contains(keys)) {
            return action;
        }
    }
    return {};
}

void Shortcuts::set(const QString& action, const Keys& keys) {
    const auto put = [this](const QString& name, const Keys& now) {
        const auto usual = defaults().find(name);
        if (now == (usual != defaults().end() ? usual->second : Keys{})) {
            changes_.erase(name);
        } else {
            changes_.insert_or_assign(name, now);
        }
    };
    for (auto [other, has] : all()) {
        if (other != action && has.removeIf([&](const QKeySequence& one) { return keys.contains(one); }) > 0) {
            put(other, has);
        }
    }
    put(action, keys);
}

void Shortcuts::restore(const QString& action) {
    const auto usual = defaults().find(action);
    set(action, usual != defaults().end() ? usual->second : Keys{});
}

QString Shortcuts::refusal(const QKeySequence& keys) {
    if (keys.count() != 1) {
        return tl("A shortcut is one combination of keys.");
    }
    const int key = keys[0].key();
    const auto modifiers = keys[0].keyboardModifiers();
    const bool function = key >= Qt::Key_F1 && key <= Qt::Key_F35;
    if (modifiers.testFlag(Qt::MetaModifier) || (function && key == Qt::Key_F4 && modifiers == Qt::AltModifier)) {
        return tl("This combination belongs to the system.");
    }
    if (function) {
        return {};
    }
    if (modifiers.testFlag(Qt::AltModifier)) {
        return tl("Combinations with Alt open menus and type national letters. Use Ctrl or a key from F1 to F12.");
    }
    if (modifiers.testFlag(Qt::ControlModifier)) {
        return {};
    }
    if (key == Qt::Key_Delete || key == Qt::Key_Insert || key == Qt::Key_Home || key == Qt::Key_End
        || key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
        return {};
    }
    return tl("This key is needed for typing and drawing. Add Ctrl or use a key from F1 to F12.");
}

Shortcuts Shortcuts::load() {
    Shortcuts out;
    QSettings settings;
    settings.beginGroup(kGroup);
    for (const QString& action : settings.childKeys()) {
        out.set(action, fromText(settings.value(action).toString()));
    }
    return out;
}

void Shortcuts::save() const {
    QSettings settings;
    settings.beginGroup(kGroup);
    settings.remove(QString{});
    for (const auto& [action, keys] : changes_) {
        settings.setValue(action, QKeySequence::listToString(keys, QKeySequence::PortableText));
    }
}

QString withKeys(const QString& title, const QString& keys) {
    return keys.isEmpty() ? title : QStringLiteral("%1 (%2)").arg(title, keys);
}

} // namespace pongocad::ui
