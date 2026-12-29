#include <pongocad/ui/BlockLooksDialog.hpp>
#include <pongocad/ui/Theme.hpp>

#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace model = core::model;

namespace {

constexpr int kBit = Qt::UserRole; ///< of a look there already; 0: a new one

QListWidgetItem* makeItem(const QString& name, std::uint32_t bit) {
    auto* item = new QListWidgetItem{name};
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    item->setData(kBit, bit);
    return item;
}

} // namespace

BlockLooksDialog::BlockLooksDialog(model::BlockLooks looks, const QString& shown, QWidget* parent)
    : QDialog{parent}, looks_{std::move(looks)} {
    setWindowTitle(tl("Looks of the Block"));
    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{
        tl("An insert shows one look at a time, chosen from a list on its grip. New inserts show the first one. Double-click a name to change it."),
        this
    };
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel{tl("Name of the list:"), this});
    name_ = new QLineEdit{looks_.empty() ? tl("Appearance") : QString::fromStdString(looks_.name), this};
    name_->setObjectName(QStringLiteral("looksName"));
    top->addWidget(name_, 1);
    layout->addLayout(top);

    auto* middle = new QHBoxLayout;
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("looks"));
    for (const auto& look : looks_.all) {
        list_->addItem(makeItem(QString::fromStdString(look.name), look.bit));
    }
    middle->addWidget(list_, 1);
    auto* buttons = new QVBoxLayout;
    const auto button = [&](const QString& text, const char* name, auto action) {
        auto* made = new QPushButton{text, this};
        made->setObjectName(QLatin1String{name});
        made->setAutoDefault(false);
        connect(made, &QPushButton::clicked, this, action);
        buttons->addWidget(made);
    };
    button(tl("Add Look"), "addLook", [this] { addLook(); });
    button(tl("Delete"), "removeLook", [this] { delete list_->takeItem(list_->currentRow()); });
    button(tl("Move Up"), "lookUp", [this] { moveLook(-1); });
    button(tl("Move Down"), "lookDown", [this] { moveLook(1); });
    buttons->addStretch(1);
    middle->addLayout(buttons);
    layout->addLayout(middle, 1);

    auto* start = new QLabel{
        shown.isEmpty() ? tl("A new look begins with all the objects.") : tl("A new look begins as “%1”, which is shown now.").arg(shown), this
    };
    start->setWordWrap(true);
    layout->addWidget(start);
    error_ = new QLabel{this};
    error_->setObjectName(QStringLiteral("looksError"));
    error_->setStyleSheet(Theme::css(QStringLiteral("color: #ff6b68;")));
    error_->setWordWrap(true);
    error_->hide();
    layout->addWidget(error_);

    auto* box = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    box->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(box, &QDialogButtonBox::accepted, this, &BlockLooksDialog::accept);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(box);

    if (looks_.empty()) {
        addLook();
    }
    list_->setCurrentRow(0);
    resize(460, 340);
}

void BlockLooksDialog::addLook() {
    QString name;
    int number = list_->count();
    do {
        name = tl("Look %1").arg(++number);
    } while (!list_->findItems(name, Qt::MatchFixedString).isEmpty());
    list_->addItem(makeItem(name, 0));
    list_->setCurrentRow(list_->count() - 1);
}

void BlockLooksDialog::moveLook(int by) {
    const int from = list_->currentRow();
    const int to = from + by;
    if (from >= 0 && to >= 0 && to < list_->count()) {
        list_->insertItem(to, list_->takeItem(from));
        list_->setCurrentRow(to);
    }
}

void BlockLooksDialog::accept() {
    const auto wrong = [&](const QString& text) {
        error_->setText(text);
        error_->show();
    };
    model::BlockLooks made{name_->text().trimmed().toStdString(), looks_.position};
    if (made.name.empty() && list_->count() > 0) {
        wrong(tl("The list needs a name of its own."));
        name_->setFocus();
        return;
    }
    // Neither a look that stays nor one just deleted gives its bit to a new one.
    auto taken = looks_;
    for (int row = 0; row < list_->count(); ++row) {
        const auto name = list_->item(row)->text().trimmed().toStdString();
        list_->setCurrentRow(row);
        if (name.empty() || std::ranges::contains(made.all, name, &model::BlockLooks::Look::name)) {
            wrong(tl("Every look needs a name of its own."));
            return;
        }
        auto bit = list_->item(row)->data(kBit).toUInt();
        if (bit == 0) {
            bit = taken.freeBit();
            taken.all.push_back({name, bit});
        }
        if (bit == 0) {
            wrong(tl("A block can have at most %1 looks.").arg(model::BlockLooks::kMost));
            return;
        }
        made.all.push_back({name, bit});
    }
    looks_ = made.empty() ? model::BlockLooks{} : std::move(made);
    QDialog::accept();
}

} // namespace pongocad::ui
