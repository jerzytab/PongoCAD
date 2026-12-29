#include <pongocad/ui/NamedUcsDialog.hpp>

#include "Translated.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

namespace model = core::model;

enum Column { kName, kOrigin, kAngle, kColumns };

bool isTaken(const model::UcsState& state, const QString& name, int except = -1) {
    for (int i = 0; std::cmp_less(i, state.named.size()); ++i) {
        const auto& saved = state.named[static_cast<std::size_t>(i)];
        if (i != except && QString::fromStdString(saved.name).compare(name, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace

QString freeUcsName(const model::UcsState& state) {
    for (int number = 1;; ++number) {
        if (const auto name = tl("UCS %1").arg(number); !isTaken(state, name)) {
            return name;
        }
    }
}

NamedUcsDialog::NamedUcsDialog(model::UcsState state, const model::DrawingUnits& units, QWidget* parent)
    : QDialog{parent}, state_{std::move(state)}, units_{units} {
    setWindowTitle(tl("Named UCS"));
    resize(560, 320);
    auto* layout = new QVBoxLayout{this};

    table_ = new QTableWidget{0, kColumns, this};
    table_->setObjectName(QStringLiteral("namedUcs"));
    table_->setHorizontalHeaderLabels({tl("Name"), tl("Origin"), tl("X axis")});
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    table_->verticalHeader()->hide();
    table_->horizontalHeader()->setSectionResizeMode(kName, QHeaderView::Stretch);
    table_->setColumnWidth(kOrigin, 170);
    table_->setColumnWidth(kAngle, 80);

    auto* side = new QVBoxLayout;
    const auto button = [&](const char* name, const QString& text, const QString& tip, auto action) {
        auto* b = new QPushButton{text, this};
        b->setObjectName(QLatin1String{name});
        b->setToolTip(tip);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, action);
        side->addWidget(b);
        return b;
    };
    button("ucsNew", tl("New"), tl("Saves the current coordinate system as a new one"), &NamedUcsDialog::add);
    remove_ = button("ucsRemove", tl("Delete"), tl("Deletes the selected system; the drawing does not change"), &NamedUcsDialog::remove);
    side->addStretch();
    auto* top = new QHBoxLayout;
    top->addWidget(table_, 1);
    top->addLayout(side);
    layout->addLayout(top, 1);

    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("ucsMessage"));
    layout->addWidget(message_);

    auto* buttons = new QDialogButtonBox{this};
    use_ = buttons->addButton(tl("Use This UCS"), QDialogButtonBox::ActionRole);
    use_->setObjectName(QStringLiteral("ucsUse"));
    use_->setDefault(true);
    connect(use_, &QPushButton::clicked, this, &NamedUcsDialog::use);
    auto* close = buttons->addButton(tl("Close"), QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(table_, &QTableWidget::itemSelectionChanged, this, &NamedUcsDialog::onSelectionChanged);
    connect(table_, &QTableWidget::cellChanged, this, &NamedUcsDialog::onEdited);
    fill(0);
}

int NamedUcsDialog::row() const {
    const auto rows = table_->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.front().row();
}

void NamedUcsDialog::fill(int selectedRow) {
    filling_ = true;
    table_->setRowCount(static_cast<int>(state_.named.size()));
    for (int i = 0; i < table_->rowCount(); ++i) {
        const auto& [name, ucs] = state_.named[static_cast<std::size_t>(i)];
        const auto length = [&](double value) { return QString::fromStdString(model::formatLength(units_, value, model::Zeros::Trim)); };
        table_->setItem(i, kName, new QTableWidgetItem{QString::fromStdString(name)});
        const auto put = [&](int column, const QString& text) {
            auto* item = new QTableWidgetItem{text};
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            table_->setItem(i, column, item);
        };
        put(kOrigin, length(ucs.origin.x) + QStringLiteral(", ") + length(ucs.origin.y));
        put(kAngle, QString::fromStdString(model::formatDirection(units_, ucs.angle.radians(), model::Zeros::Trim)));
    }
    filling_ = false;
    if (table_->rowCount() > 0) {
        table_->selectRow(std::clamp(selectedRow, 0, table_->rowCount() - 1));
    }
    onSelectionChanged();
}

void NamedUcsDialog::onSelectionChanged() {
    const bool any = row() >= 0;
    remove_->setEnabled(any);
    use_->setEnabled(any);
    message_->setText(
        state_.named.empty() ? tl("The drawing has no saved systems. “New” saves the current one.")
                             : tl("Double-click a name to change it.")
    );
}

void NamedUcsDialog::onEdited(int row, int column) {
    if (filling_ || column != kName || row < 0 || std::cmp_greater_equal(row, state_.named.size())) {
        return;
    }
    auto& saved = state_.named[static_cast<std::size_t>(row)];
    const auto text = table_->item(row, column)->text().trimmed();
    if (text.isEmpty() || isTaken(state_, text, row)) {
        filling_ = true;
        table_->item(row, column)->setText(QString::fromStdString(saved.name));
        filling_ = false;
        message_->setText(text.isEmpty() ? tl("A system needs a name.") : tl("System “%1” already exists.").arg(text));
        return;
    }
    saved.name = text.toStdString();
}

void NamedUcsDialog::add() {
    state_ = state_.savedAs(freeUcsName(state_).toStdString());
    const int added = static_cast<int>(state_.named.size()) - 1;
    fill(added);
    table_->setFocus();
    table_->editItem(table_->item(added, kName)); // to be named at once
}

void NamedUcsDialog::remove() {
    if (const int at = row(); at >= 0) {
        state_.named.erase(state_.named.begin() + at);
        fill(at);
    }
}

void NamedUcsDialog::use() {
    if (const int at = row(); at >= 0) {
        if (const auto ucs = state_.named[static_cast<std::size_t>(at)].ucs; !(ucs == state_.current)) {
            state_ = state_.changedTo(ucs);
        }
        accept();
    }
}

} // namespace pongocad::ui
