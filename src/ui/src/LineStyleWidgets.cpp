#include "LineStyleWidgets.hpp"

#include <opencad2d/core/geometry/Dashes.hpp>
#include <opencad2d/ui/Theme.hpp>

#include <QAction>
#include <QComboBox>
#include <QLineF>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSize>

#include <algorithm>

namespace opencad2d::ui {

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

} // namespace

QIcon linetypeIcon(const model::Linetype& linetype) {
    QPixmap pixmap = samplePixmap();
    QPainter painter{&pixmap};
    painter.setPen(QPen{kSampleColor, 1.0, Qt::SolidLine, Qt::FlatCap});
    // Two repetitions, whatever the size of the pattern.
    const double period = core::geometry::patternLength(linetype.pattern);
    const double length = period > 0.0 ? 2.0 * period : 1.0;
    const double toPixels = kSampleWidth / length;
    constexpr double kY = kSampleHeight / 2.0;
    for (const auto& span : core::geometry::dashSpans(length, linetype.pattern, false, 0.0, length)) {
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

} // namespace opencad2d::ui
