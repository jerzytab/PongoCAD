#include "ColorCombo.hpp"

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasColors.hpp>
#include <microcad/ui/Theme.hpp>

#include <QColorDialog>
#include <QSignalBlocker>

namespace microcad::ui {

namespace {

const QString kOther = QStringLiteral("other"); ///< data of "Inny kolor..."

} // namespace

ColorCombo::ColorCombo(const QString& objectName, const QString& defaultName, QWidget* parent) : QComboBox{parent} {
    setObjectName(objectName);
    ask = [this](const QColor& now) { return QColorDialog::getColor(now, this, QStringLiteral("Wybierz kolor")); };
    addItem(defaultName);
    addItem(QStringLiteral("Inny kolor..."), kOther);
    connect(this, &QComboBox::currentIndexChanged, this, [this](int index) { onIndex(index); });
}

void ColorCombo::addColor(const QString& name, const QColor& color) {
    insertItem(count() - 1, CadIcons::colorSwatchIcon(color), name, color);
}

void ColorCombo::addBackgrounds() {
    for (const auto& [name, color] : {
             std::pair{"Ciemny MicroCAD", CadPalette::kCanvasBg}, std::pair{"Czarny", QColor{0, 0, 0}},
             std::pair{"Granatowoszary", QColor{0x21, 0x28, 0x30}}, std::pair{"Szary", QColor{0x5a, 0x5d, 0x63}},
             std::pair{"Jasnoszary", QColor{0xe4, 0xe6, 0xea}}, std::pair{"Kremowy", QColor{0xfb, 0xf6, 0xe6}},
             std::pair{"Biały", QColor{0xff, 0xff, 0xff}},
         }) {
        addColor(QString::fromUtf8(name), color);
    }
}

void ColorCombo::choose(const std::optional<core::geometry::Rgb>& color) {
    const QSignalBlocker quiet{this};
    int index = 0;
    if (color) {
        const QColor wanted = toQColor(*color);
        index = findData(wanted);
        if (index < 0) {
            index = count() - 1;
            addColor(QStringLiteral("%1, %2, %3").arg(wanted.red()).arg(wanted.green()).arg(wanted.blue()), wanted);
        }
    }
    setCurrentIndex(index);
    last_ = index;
}

std::optional<core::geometry::Rgb> ColorCombo::color() const {
    const auto color = currentData().value<QColor>();
    return color.isValid() ? std::optional{toRgb(color)} : std::nullopt;
}

void ColorCombo::onIndex(int index) {
    if (itemData(index) == kOther) {
        const QColor before = itemData(last_).value<QColor>();
        {
            const QSignalBlocker quiet{this};
            setCurrentIndex(last_);
        }
        const QColor chosen = ask(before.isValid() || !suggested ? before : suggested());
        if (!chosen.isValid()) {
            return;
        }
        choose(toRgb(chosen));
    }
    last_ = currentIndex();
    if (changed) {
        changed();
    }
}

} // namespace microcad::ui
