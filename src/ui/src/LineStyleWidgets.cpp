#include "LineStyleWidgets.hpp"

#include <microcad/core/geometry/Dashes.hpp>
#include <microcad/ui/Theme.hpp>

#include <QAction>
#include <QComboBox>
#include <QFont>
#include <QLineF>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QSize>

#include <algorithm>
#include <array>

namespace microcad::ui {

namespace {

namespace model = core::model;

constexpr int kSampleWidth = 44;
constexpr int kSampleHeight = 14;
constexpr QColor kSampleColor{0xce, 0xd0, 0xd6};

QPixmap samplePixmap() {
    constexpr qreal kSharpness = 2.0; // stays crisp on scaled displays
    QPixmap pixmap{QSize{kSampleWidth, kSampleHeight} * kSharpness};
    pixmap.setDevicePixelRatio(kSharpness);
    pixmap.fill(Qt::transparent);
    return pixmap;
}

/// The surroundings of the first mark, so large that it can be recognised.
void drawMarkedSample(QPainter& painter, const core::geometry::LinePattern& pattern) {
    namespace geo = core::geometry;
    const auto& first = pattern.marks.front();
    double low = std::min(first.offset, 0.0);
    double high = std::max(first.offset, 0.0) + first.height;
    for (const auto& stroke : first.strokes) {
        for (const auto& p : stroke) {
            low = std::min(low, first.offset + p.y);
            high = std::max(high, first.offset + p.y);
        }
    }
    const double period = std::max(geo::patternLength(pattern.dashes), 1e-6);
    const double toPixels = std::clamp((kSampleHeight - 5.0) / std::max(high - low, 1e-6), 0.5 * kSampleWidth / period, 8.0 * kSampleWidth / period);
    const std::array path{geo::Vec2{0.0, 0.0}, geo::Vec2{5.0 * period, 0.0}};
    const auto marks = geo::marksAlong(path, pattern, 1.0);
    if (marks.empty()) {
        return;
    }
    const double middle = marks[marks.size() / 3].origin.x;
    const auto place = [&](const geo::Vec2& p) {
        const double axis = first.text.empty() ? (low + high) / 2.0 : first.offset / 2.0;
        return QPointF{kSampleWidth / 2.0 + (p.x - middle) * toPixels, kSampleHeight / 2.0 - (p.y - axis) * toPixels};
    };
    const QPen pen = painter.pen();
    for (const auto& span : geo::dashSpans(path[1].x, pattern, 1.0, false, 0.0, path[1].x)) {
        const QPointF from = place({span.from, 0.0});
        painter.drawLine(QLineF{from, QPointF{std::max(place({span.to, 0.0}).x(), from.x() + 1.0), from.y()}});
    }
    for (const auto& mark : marks) {
        if (const auto text = mark.text()) {
            QFont font = painter.font();
            font.setPixelSize(std::clamp(qRound(text->height * toPixels * 1.35), 6, 13)); // capitals are 0.7 of it
            painter.setFont(font);
            const QPointF at = place(text->position);
            painter.drawText(QRectF{at.x() - 30.0, at.y() - 10.0, 60.0, 20.0}, Qt::AlignCenter, QString::fromStdString(text->content));
        }
        for (const auto& stroke : mark.strokes()) {
            QPolygonF line;
            for (const auto& p : stroke) {
                line.append(place(p));
            }
            painter.setBrush(mark.mark->filled ? QBrush{pen.color()} : QBrush{});
            mark.mark->filled ? painter.drawPolygon(line) : painter.drawPolyline(line);
        }
    }
}

} // namespace

QIcon linetypeIcon(const model::Linetype& linetype) {
    QPixmap pixmap = samplePixmap();
    QPainter painter{&pixmap};
    painter.setPen(QPen{kSampleColor, 1.0, Qt::SolidLine, Qt::FlatCap});
    if (!linetype.pattern.marks.empty()) {
        drawMarkedSample(painter, linetype.pattern);
        return QIcon{pixmap};
    }
    // Two repetitions, whatever the size of the pattern.
    const double period = core::geometry::patternLength(linetype.pattern.dashes);
    const double length = period > 0.0 ? 2.0 * period : 1.0;
    const double toPixels = kSampleWidth / length;
    constexpr double kY = kSampleHeight / 2.0;
    for (const auto& span : core::geometry::dashSpans(length, linetype.pattern.dashes, false, 0.0, length)) {
        const double from = span.from * toPixels;
        painter.drawLine(QLineF{from, kY, std::max(span.to * toPixels, from + 1.0), kY});
    }
    return QIcon{pixmap};
}

QIcon lineweightIcon(model::Lineweight weight) {
    const int hundredths = weight.hundredths >= 0 ? weight.hundredths : model::Lineweight::kDefaultHundredths;
    QPixmap pixmap = samplePixmap();
    QPainter painter{&pixmap};
    const double width = std::max(hundredths * 0.04, 1.0);
    painter.fillRect(QRectF{0.0, (kSampleHeight - width) / 2.0, kSampleWidth, width}, kSampleColor);
    return QIcon{pixmap};
}

QString lineweightName(model::Lineweight weight) {
    if (weight.isByLayer()) {
        return QStringLiteral("JakWarstwa");
    }
    if (weight.hundredths < 0) {
        return QStringLiteral("Domyślna");
    }
    return QStringLiteral("%1 mm").arg(weight.hundredths / 100.0, 0, 'f', 2);
}

QString linetypeName(const model::Document& document, model::LinetypeId id) {
    const auto* linetype = document.findLinetype(id);
    return linetype != nullptr ? QString::fromStdString(linetype->name) : QStringLiteral("JakWarstwa");
}

void fillLinetypeCombo(QComboBox* combo, const model::Document& document) {
    combo->clear();
    combo->setIconSize(QSize{kSampleWidth, kSampleHeight});
    combo->addItem(linetypeIcon({}), QStringLiteral("JakWarstwa"), model::LinetypeId::byLayer().value);
    for (const auto& linetype : document.linetypes()) {
        combo->addItem(linetypeIcon(linetype), QString::fromStdString(linetype.name), linetype.id.value);
        combo->setItemData(combo->count() - 1, QString::fromStdString(linetype.description), Qt::ToolTipRole);
    }
}

void fillLineweightCombo(QComboBox* combo) {
    combo->clear();
    combo->setIconSize(QSize{kSampleWidth, kSampleHeight});
    const auto add = [combo](model::Lineweight weight) {
        combo->addItem(lineweightIcon(weight), lineweightName(weight), weight.hundredths);
    };
    add(model::Lineweight::byLayer());
    add(model::Lineweight::standard());
    for (const int hundredths : model::kLineweights) {
        add(model::Lineweight{hundredths});
    }
}

model::LinetypeId linetypeOfItem(const QComboBox* combo, int index) {
    return model::LinetypeId{combo->itemData(index).toUInt()};
}

model::Lineweight lineweightOfItem(const QComboBox* combo, int index) {
    return model::Lineweight{combo->itemData(index).toInt()};
}

void selectLinetype(QComboBox* combo, model::LinetypeId id) {
    combo->setCurrentIndex(combo->findData(id.value));
}

void selectLineweight(QComboBox* combo, model::Lineweight weight) {
    combo->setCurrentIndex(combo->findData(weight.hundredths));
}

void addLinetypeActions(
    QMenu& menu,
    const model::Document& document,
    const std::function<void(model::LinetypeId)>& chosen
) {
    for (const auto& linetype : document.linetypes()) {
        auto* action = menu.addAction(
            linetypeIcon(linetype),
            QStringLiteral("%1  %2").arg(
                QString::fromStdString(linetype.name), QString::fromStdString(linetype.description)
            )
        );
        QObject::connect(action, &QAction::triggered, &menu, [chosen, id = linetype.id] { chosen(id); });
    }
}

void addLineweightActions(QMenu& menu, const std::function<void(model::Lineweight)>& chosen) {
    const auto add = [&](model::Lineweight weight) {
        auto* action = menu.addAction(lineweightIcon(weight), lineweightName(weight));
        QObject::connect(action, &QAction::triggered, &menu, [chosen, weight] { chosen(weight); });
    };
    add(model::Lineweight::standard());
    for (const int hundredths : model::kLineweights) {
        add(model::Lineweight{hundredths});
    }
}

} // namespace microcad::ui
