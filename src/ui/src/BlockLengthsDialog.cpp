#include <microcad/ui/BlockLengthsDialog.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include "Translated.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace microcad::ui {

namespace {

QString shown(double value) {
    return value > 0.0 ? QLocale::c().toString(value, 'g', 12) : QString{};
}

/// 0 for an empty field.
std::optional<double> typed(QString text) {
    text = text.trimmed().replace(QLatin1Char{','}, QLatin1Char{'.'});
    if (text.isEmpty()) {
        return 0.0;
    }
    bool ok = false;
    const double value = QLocale::c().toDouble(text, &ok);
    return ok && std::isfinite(value) && value >= 0.0 ? std::optional{value} : std::nullopt;
}

} // namespace

BlockLengthsDialog::BlockLengthsDialog(core::model::BlockLengths lengths, QWidget* parent)
    : QDialog{parent}, lengths_{std::move(lengths)} {
    setWindowTitle(tl("Lengths of the Block"));
    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{
        tl("Every insert of the block can have these lengths of its own. An empty field sets no limit; sizes are separated by semicolons."),
        this
    };
    hint->setWordWrap(true);
    layout->addWidget(hint);

    table_ = new QTableWidget{0, ColumnCount, this};
    table_->setObjectName(QStringLiteral("blockLengths"));
    table_->setHorizontalHeaderLabels(
        {tl("Name"), tl("Drawn"), tl("Least"), tl("Most"), tl("Step"), tl("Sizes"), tl("Both Ways"), tl("Stretches")}
    );
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(Sizes, QHeaderView::Stretch);
    layout->addWidget(table_);

    error_ = new QLabel{this};
    error_->setObjectName(QStringLiteral("blockLengthsError"));
    error_->setStyleSheet(QStringLiteral("color: #ff6b68;"));
    error_->setWordWrap(true);
    error_->hide();
    layout->addWidget(error_);

    auto* row = new QHBoxLayout;
    remove_ = new QPushButton{tl("Remove Length"), this};
    remove_->setObjectName(QStringLiteral("removeLength"));
    clear_ = new QPushButton{tl("Remove Its Stretches"), this};
    clear_->setObjectName(QStringLiteral("removeStretches"));
    connect(remove_, &QPushButton::clicked, this, &BlockLengthsDialog::removeLength);
    connect(clear_, &QPushButton::clicked, this, &BlockLengthsDialog::removeStretches);
    row->addWidget(remove_);
    row->addWidget(clear_);
    row->addStretch(1);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &BlockLengthsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    row->addWidget(buttons);
    layout->addLayout(row);

    fill();
    if (!lengths_.empty()) {
        table_->selectRow(0);
    }
    resize(820, 320);
}

void BlockLengthsDialog::fill() {
    table_->setRowCount(static_cast<int>(lengths_.size()));
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto& length = lengths_[static_cast<std::size_t>(row)];
        const auto put = [&](int column, const QString& text, bool editable = true) {
            auto* item = new QTableWidgetItem{text};
            if (!editable) {
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            }
            table_->setItem(row, column, item);
        };
        put(Name, QString::fromStdString(length.name));
        put(Drawn, shown(length.drawn()), false);
        put(Least, shown(length.least));
        put(Most, shown(length.most));
        put(Step, shown(length.step));
        QStringList sizes;
        for (const double size : length.sizes) {
            sizes << shown(size);
        }
        put(Sizes, sizes.join(QStringLiteral("; ")));
        put(Stretches, QString::number(length.stretches.size()), false);
        put(BothWays, {}, false);
        auto* both = new QCheckBox{table_};
        both->setChecked(length.bothWays);
        both->setToolTip(tl("Grows from its middle, with a grip at each end"));
        auto* holder = new QWidget{table_};
        auto* centred = new QHBoxLayout{holder};
        centred->setContentsMargins(0, 0, 0, 0);
        centred->setAlignment(Qt::AlignCenter);
        centred->addWidget(both);
        table_->setCellWidget(row, BothWays, holder);
    }
    remove_->setEnabled(!lengths_.empty());
    clear_->setEnabled(!lengths_.empty());
}

bool BlockLengthsDialog::read() {
    const auto wrong = [&](int row, int column, const QString& text) {
        table_->setCurrentCell(row, column);
        error_->setText(text);
        error_->show();
        return false;
    };
    auto read = lengths_;
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto& length = read[static_cast<std::size_t>(row)];
        const auto text = [&](int column) { return table_->item(row, column)->text(); };
        length.name = text(Name).trimmed().toStdString();
        const auto before = read.begin() + row;
        if (length.name.empty() || std::find_if(read.begin(), before, [&](const auto& l) { return l.name == length.name; }) != before) {
            return wrong(row, Name, tl("Every length needs a name of its own."));
        }
        for (const auto& [column, value] : {std::pair{Least, &length.least}, std::pair{Most, &length.most}, std::pair{Step, &length.step}}) {
            const auto number = typed(text(column));
            if (!number) {
                return wrong(row, column, tl("Type a number greater than zero or leave the field empty."));
            }
            *value = *number;
        }
        if (length.most > 0.0 && length.most < length.least) {
            return wrong(row, Most, tl("The most cannot be less than the least."));
        }
        length.sizes.clear();
        for (const auto& part : text(Sizes).split(QRegularExpression{QStringLiteral("[;\\s]+")}, Qt::SkipEmptyParts)) {
            const auto size = typed(part);
            if (!size || *size <= core::geometry::kDefaultEps) {
                return wrong(row, Sizes, tl("Type the sizes as numbers separated by semicolons."));
            }
            length.sizes.push_back(*size);
        }
        std::ranges::sort(length.sizes);
        length.bothWays = table_->cellWidget(row, BothWays)->findChild<QCheckBox*>()->isChecked();
        length.settle();
    }
    lengths_ = std::move(read);
    error_->hide();
    return true;
}

void BlockLengthsDialog::accept() {
    if (read()) {
        QDialog::accept();
    }
}

void BlockLengthsDialog::removeLength() {
    const int row = table_->currentRow();
    if (row < 0 || !read()) {
        return;
    }
    lengths_.erase(lengths_.begin() + row);
    fill();
    table_->selectRow(std::min(row, table_->rowCount() - 1));
}

void BlockLengthsDialog::removeStretches() {
    const int row = table_->currentRow();
    if (row < 0 || !read()) {
        return;
    }
    lengths_[static_cast<std::size_t>(row)].stretches.clear();
    fill();
    table_->selectRow(row);
}

} // namespace microcad::ui
