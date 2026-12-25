#include <microcad/ui/Theme.hpp>
#include "LooksButton.hpp"

#include "Translated.hpp"

#include <QCheckBox>
#include <QMenu>
#include <QWidgetAction>

#include <algorithm>

namespace microcad::ui {

LooksButton::LooksButton(const core::model::BlockLooks& looks, std::uint32_t offIn, QWidget* parent) : QToolButton{parent} {
    setPopupMode(QToolButton::InstantPopup);
    setToolButtonStyle(Qt::ToolButtonTextOnly);
    setStyleSheet(Theme::css(QStringLiteral("QToolButton { padding-right: 18px; }"))); // clear of the arrow
    auto* menu = new QMenu{this};
    for (const auto& look : looks.all) {
        // A box of its own, so that the list stays open.
        auto* box = new QCheckBox{QString::fromStdString(look.name), menu};
        box->setChecked((offIn & look.bit) == 0);
        box->setContentsMargins(8, 4, 8, 4);
        connect(box, &QCheckBox::toggled, this, [this] { showNames(); });
        auto* item = new QWidgetAction{menu};
        item->setDefaultWidget(box);
        menu->addAction(item);
        boxes_.push_back(box);
        bits_.push_back(look.bit);
    }
    setMenu(menu);
    showNames();
}

std::uint32_t LooksButton::offIn() const {
    std::uint32_t off = 0;
    for (std::size_t i = 0; i < boxes_.size(); ++i) {
        off |= boxes_[i]->isChecked() ? 0U : bits_[i];
    }
    return off;
}

void LooksButton::showNames() {
    QStringList names;
    for (const auto* box : boxes_) {
        if (box->isChecked()) {
            names << box->text();
        }
    }
    const auto all = static_cast<qsizetype>(boxes_.size());
    setToolTip(names.join(QStringLiteral(", ")));
    setText(names.size() == all ? tl("All") : names.isEmpty() ? tl("None") : names.size() == 1 ? names.front()
                                                                         : tl("%1 of %2").arg(names.size()).arg(all));
}

} // namespace microcad::ui
