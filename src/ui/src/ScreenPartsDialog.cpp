#include "ScreenPartsDialog.hpp"

#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace model = core::model;

/// How the parts lie; the one worked in is blue.
class ScreenPartsDialog::Picture final : public QWidget {
public:
    explicit Picture(QWidget* parent) : QWidget{parent} { setFixedSize(168, 105); }

    void show(std::vector<model::ScreenPart> parts) {
        parts_ = std::move(parts);
        update();
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        const QRectF whole = QRectF{rect()}.adjusted(1.0, 1.0, -1.0, -1.0);
        for (std::size_t i = 0; i < parts_.size(); ++i) {
            const auto& frame = parts_[i].frame;
            const QRectF place{
                whole.left() + frame.min.x * whole.width(), whole.top() + (1.0 - frame.max.y) * whole.height(),
                frame.width() * whole.width(), frame.height() * whole.height()
            };
            painter.setPen(QPen{i == 0 ? QColor{0x35, 0x74, 0xf0} : QColor{Shade{0xff6f737a}}, 1.0});
            painter.setBrush(i == 0 ? QColor{Shade{0xff2e436e}} : QColor{Shade{0xff1e1f22}});
            painter.drawRect(place.adjusted(1.5, 1.5, -1.5, -1.5));
        }
    }

private:
    std::vector<model::ScreenPart> parts_{};
};

ScreenPartsDialog::ScreenPartsDialog(std::vector<model::NamedScreenParts> named, std::vector<model::ScreenPart> now, QWidget* parent)
    : QDialog{parent}, named_{std::move(named)}, now_{std::move(now)} {
    setWindowTitle(tl("Named Viewports"));
    resize(500, 320);
    auto* layout = new QVBoxLayout{this};

    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("screenParts"));
    list_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);

    auto* side = new QVBoxLayout;
    picture_ = new Picture{this};
    side->addWidget(picture_);
    const auto button = [&](const char* name, const QString& text, const QString& tip, auto action) {
        auto* b = new QPushButton{text, this};
        b->setObjectName(QLatin1String{name});
        b->setToolTip(tip);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, action);
        side->addWidget(b);
        return b;
    };
    button("partsNew", tl("New"), tl("Saves the viewports on the screen, with what they show"), &ScreenPartsDialog::add)
        ->setEnabled(model::areScreenParts(now_));
    update_ = button(
        "partsUpdate", tl("Update"), tl("Puts the viewports on the screen in place of the selected ones"), &ScreenPartsDialog::replaceSelected
    );
    remove_ = button("partsRemove", tl("Delete"), tl("Deletes the selected arrangement; the screen does not change"), &ScreenPartsDialog::remove);
    side->addStretch();
    auto* top = new QHBoxLayout;
    top->addWidget(list_, 1);
    top->addLayout(side);
    layout->addLayout(top, 1);

    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("partsMessage"));
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{this};
    show_ = buttons->addButton(tl("Show Viewports"), QDialogButtonBox::ActionRole);
    show_->setObjectName(QStringLiteral("partsShow"));
    show_->setDefault(true);
    connect(show_, &QPushButton::clicked, this, &ScreenPartsDialog::choose);
    auto* close = buttons->addButton(tl("Close"), QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(list_, &QListWidget::itemSelectionChanged, this, &ScreenPartsDialog::onSelectionChanged);
    connect(list_, &QListWidget::itemChanged, this, &ScreenPartsDialog::onEdited);
    fill(0);
}

std::optional<std::size_t> ScreenPartsDialog::selected() const {
    const int row = list_->currentRow();
    return row < 0 || std::cmp_greater_equal(row, named_.size()) ? std::nullopt : std::optional{static_cast<std::size_t>(row)};
}

bool ScreenPartsDialog::isTaken(const QString& name, std::optional<std::size_t> except) const {
    for (std::size_t i = 0; i < named_.size(); ++i) {
        if (i != except && QString::fromStdString(named_[i].name).compare(name, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

void ScreenPartsDialog::fill(std::size_t selected) {
    filling_ = true;
    list_->clear();
    for (const auto& saved : named_) {
        auto* item = new QListWidgetItem{QString::fromStdString(saved.name), list_};
        item->setFlags(item->flags() | Qt::ItemIsEditable);
    }
    filling_ = false;
    if (!named_.empty()) {
        list_->setCurrentRow(static_cast<int>(std::min(selected, named_.size() - 1)));
    }
    onSelectionChanged();
}

void ScreenPartsDialog::onSelectionChanged() {
    if (filling_) {
        return;
    }
    const auto at = selected();
    update_->setEnabled(at && model::areScreenParts(now_));
    remove_->setEnabled(at.has_value());
    show_->setEnabled(at.has_value());
    picture_->show(at ? named_[*at].parts : now_);
    message_->setText(
        named_.empty() ? tl("The drawing has no saved viewports. “New” saves those on the screen.") : tl("Double-click a name to change it.")
    );
}

void ScreenPartsDialog::onEdited(QListWidgetItem* item) {
    const int row = list_->row(item);
    if (filling_ || row < 0 || std::cmp_greater_equal(row, named_.size())) {
        return;
    }
    const auto at = static_cast<std::size_t>(row);
    const auto text = item->text().trimmed();
    // DXF has other uses for a star at the beginning.
    const bool good = !text.isEmpty() && !text.startsWith(QLatin1Char{'*'});
    if (!good || isTaken(text, at)) {
        filling_ = true;
        item->setText(QString::fromStdString(named_[at].name));
        filling_ = false;
        message_->setText(good ? tl("The name “%1” is already used.").arg(text) : tl("A name is needed, and it cannot begin with *."));
        return;
    }
    changed_ = changed_ || named_[at].name != text.toStdString();
    named_[at].name = text.toStdString();
}

void ScreenPartsDialog::add() {
    int number = 1;
    while (isTaken(tl("Viewports %1").arg(number), std::nullopt)) {
        ++number;
    }
    named_.push_back({tl("Viewports %1").arg(number).toStdString(), now_});
    changed_ = true;
    fill(named_.size() - 1);
    list_->setFocus();
    list_->editItem(list_->currentItem()); // to be named at once
}

void ScreenPartsDialog::replaceSelected() {
    if (const auto at = selected()) {
        named_[*at].parts = now_;
        changed_ = true;
        onSelectionChanged();
        message_->setText(tl("“%1” has the viewports on the screen now.").arg(QString::fromStdString(named_[*at].name)));
    }
}

void ScreenPartsDialog::remove() {
    if (const auto at = selected()) {
        named_.erase(named_.begin() + static_cast<std::ptrdiff_t>(*at));
        changed_ = true;
        fill(*at);
    }
}

void ScreenPartsDialog::choose() {
    if (const auto at = selected()) {
        chosen_ = named_[*at].parts;
        accept();
    }
}

} // namespace pongocad::ui
