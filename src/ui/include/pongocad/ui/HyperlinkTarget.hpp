#pragma once

#include <QString>
#include <QUrl>

#include <optional>

namespace pongocad::ui {

/// What the address of a hyperlink leads to. A drawing may come from anybody,
/// so only pages and PongoCAD's own drawings are opened without asking.
struct HyperlinkTarget {
    enum class Kind {
        Page,     ///< http, https or mailto
        Drawing,  ///< opened by PongoCAD
        Document, ///< pictures, texts and the like, opened by their own program
        Other     ///< may be a program: only its folder is shown
    };

    Kind kind{Kind::Other};
    QUrl page{};
    QString file{};       ///< absolute, of all but pages
    bool network{false};  ///< on another computer, which learns who asks for it

    [[nodiscard]] bool isTrusted() const noexcept { return kind == Kind::Page || (kind == Kind::Drawing && !network); }
};

/// `folder` is that of the drawing, empty when it has not been saved. nullopt
/// for addresses that are not opened: of other kinds, or relative to no folder.
[[nodiscard]] std::optional<HyperlinkTarget> hyperlinkTarget(const QString& address, const QString& folder);

} // namespace pongocad::ui
