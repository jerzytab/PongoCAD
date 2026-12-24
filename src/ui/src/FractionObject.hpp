#pragma once

#include <microcad/core/geometry/Text.hpp>
#include <microcad/ui/GlyphPainter.hpp>

#include <QObject>
#include <QPainter>
#include <QPen>
#include <QTextFormat>
#include <QTextObjectInterface>

#include <functional>

namespace microcad::ui {

/// A fraction or a field in the text editor: one letter for the cursor, drawn as on the drawing.
class FractionObject final : public QObject, public QTextObjectInterface {
    Q_OBJECT
    Q_INTERFACES(QTextObjectInterface)

public:
    static constexpr int kType = QTextFormat::UserObject + 1;
    static constexpr int kFieldType = kType + 1;
    /// The fraction alone, level, its height in pixels.
    using TextOf = std::function<core::geometry::Text(const QTextFormat&)>;

    FractionObject(TextOf textOf, QObject* parent) : QObject{parent}, textOf_{std::move(textOf)} {}

    QSizeF intrinsicSize(QTextDocument*, int, const QTextFormat& format) override {
        const auto line = textOf_(format).layout().front();
        return {line.width, line.height}; // the rest sticks out; lines have a height of their own
    }

    void drawObject(QPainter* painter, const QRectF& rect, QTextDocument*, int, const QTextFormat& format) override {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        if (format.objectType() == kFieldType) {
            painter->fillRect(rect.adjusted(0.0, -0.3 * rect.height(), 0.0, 0.3 * rect.height()), kFieldGround);
        }
        const auto color = format.foreground().color();
        painter->setPen(QPen{color, 1.2});
        auto text = textOf_(format);
        text.alignV = core::geometry::TextAlignV::Baseline;
        glyphs_.draw(*painter, text, 1.0, [&](const core::geometry::Vec2& p) {
            return QPointF{rect.left() + p.x, rect.bottom() - p.y};
        });
        painter->restore();
    }

private:
    TextOf textOf_;
    GlyphPainter glyphs_{};
};

} // namespace microcad::ui
