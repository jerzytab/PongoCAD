#include <microcad/ui/BlockChoiceDialog.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include "LooksButton.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

namespace microcad::ui {

namespace model = core::model;

namespace {

QString shown(double value) {
    return QLocale::c().toString(value, 'g', 12);
}

} // namespace

BlockChoiceDialog::BlockChoiceDialog(model::BlockBehavior behavior, QWidget* parent) : QDialog{parent}, behavior_{std::move(behavior)} {
    setWindowTitle(tl("List of Sizes"));
    for (const auto& p : behavior_.parameters) {
        if (p.kind == model::BlockParameterKind::Length) {
            lengths_.push_back(p);
        }
    }
    const auto* list = !behavior_.choices.empty() ? &behavior_.choices.front() : nullptr;

    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{
        tl("Every insert of the block gets a grip that opens this list; the chosen row sets all its lengths at once. A row without a name is named by its lengths."),
        this
    };
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel{tl("Name of the list:"), this});
    name_ = new QLineEdit{list != nullptr ? QString::fromStdString(list->name) : tl("Size"), this};
    name_->setObjectName(QStringLiteral("choiceName"));
    top->addWidget(name_, 1);
    top->addSpacing(12);
    top->addWidget(new QLabel{tl("It sets:"), this});
    QStringList headers{tl("Name")};
    for (const auto& length : lengths_) {
        const auto name = QString::fromStdString(length.name);
        auto* box = new QCheckBox{name, this};
        box->setChecked(list == nullptr || std::ranges::contains(list->parameters, length.name));
        connect(box, &QCheckBox::toggled, this, &BlockChoiceDialog::showColumns);
        top->addWidget(box);
        used_.push_back(box);
        headers << name;
    }
    if (!behavior_.looks.empty()) {
        top->addSpacing(12);
        top->addWidget(new QLabel{tl("Works in looks:"), this});
        looks_ = new LooksButton{behavior_.looks, list != nullptr ? list->offIn : 0U, this};
        looks_->setObjectName(QStringLiteral("choiceLooks"));
        top->addWidget(looks_);
    }
    layout->addLayout(top);

    table_ = new QTableWidget{0, static_cast<int>(headers.size()), this};
    table_->setObjectName(QStringLiteral("choiceRows"));
    table_->setHorizontalHeaderLabels(headers);
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(table_);

    error_ = new QLabel{this};
    error_->setObjectName(QStringLiteral("choiceError"));
    error_->setStyleSheet(QStringLiteral("color: #ff6b68;"));
    error_->setWordWrap(true);
    error_->hide();
    layout->addWidget(error_);

    auto* row = new QHBoxLayout;
    auto* add = new QPushButton{tl("Add Row"), this};
    add->setObjectName(QStringLiteral("addChoiceRow"));
    connect(add, &QPushButton::clicked, this, &BlockChoiceDialog::addRow);
    auto* remove = new QPushButton{tl("Delete Row"), this};
    remove->setObjectName(QStringLiteral("removeChoiceRow"));
    connect(remove, &QPushButton::clicked, this, [this] {
        if (const int at = table_->currentRow(); at >= 0) {
            table_->removeRow(at);
        }
    });
    row->addWidget(add);
    row->addWidget(remove);
    row->addStretch(1);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &BlockChoiceDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    row->addWidget(buttons);
    layout->addLayout(row);

    if (list == nullptr) {
        addRow();
    } else {
        for (const auto& line : list->rows) {
            addRow();
            const int at = table_->rowCount() - 1;
            table_->item(at, 0)->setText(QString::fromStdString(line.name));
            for (std::size_t i = 0; i < line.values.size() && i < list->parameters.size(); ++i) {
                const auto it = std::ranges::find(lengths_, list->parameters[i], &model::BlockParameter::name);
                if (it != lengths_.end()) {
                    table_->item(at, static_cast<int>(it - lengths_.begin()) + 1)->setText(shown(line.values[i]));
                }
            }
        }
    }
    showColumns();
    resize(620, 340);
}

void BlockChoiceDialog::addRow() {
    const int at = table_->rowCount();
    table_->insertRow(at);
    table_->setItem(at, 0, new QTableWidgetItem);
    for (std::size_t i = 0; i < lengths_.size(); ++i) {
        table_->setItem(at, static_cast<int>(i) + 1, new QTableWidgetItem{shown(lengths_[i].drawn())});
    }
    table_->setCurrentCell(at, 0);
}

void BlockChoiceDialog::showColumns() {
    for (std::size_t i = 0; i < used_.size(); ++i) {
        table_->setColumnHidden(static_cast<int>(i) + 1, !used_[i]->isChecked());
    }
}

void BlockChoiceDialog::accept() {
    const auto wrong = [&](const QString& text) {
        error_->setText(text);
        error_->show();
    };
    auto behavior = behavior_;
    model::BlockChoice list{name_->text().trimmed().toStdString()};
    if (!behavior.choices.empty()) {
        list.position = behavior.choices.front().position;
        behavior.choices.erase(behavior.choices.begin());
    }
    list.offIn = looks_ != nullptr ? looks_->offIn() : 0U;
    if (list.name.empty() || behavior.has(list.name)) {
        wrong(tl("The list needs a name of its own."));
        name_->setFocus();
        return;
    }
    std::vector<std::size_t> columns;
    for (std::size_t i = 0; i < used_.size(); ++i) {
        if (used_[i]->isChecked()) {
            columns.push_back(i);
            list.parameters.push_back(lengths_[i].name);
        }
    }
    if (columns.empty()) {
        wrong(tl("Choose at least one length that the list sets."));
        return;
    }
    for (int row = 0; row < table_->rowCount(); ++row) {
        model::BlockChoice::Row line;
        QStringList named;
        for (const auto i : columns) {
            const int column = static_cast<int>(i) + 1;
            bool ok = false;
            const double value =
                QLocale::c().toDouble(table_->item(row, column)->text().trimmed().replace(QLatin1Char{','}, QLatin1Char{'.'}), &ok);
            if (!ok || !std::isfinite(value) || value <= core::geometry::kDefaultEps) {
                table_->setCurrentCell(row, column);
                wrong(tl("Type a number greater than zero."));
                return;
            }
            if (!core::geometry::isZero(lengths_[i].allowed(value) - value)) {
                table_->setCurrentCell(row, column);
                wrong(tl("The limits of “%1” do not allow %2.").arg(QString::fromStdString(lengths_[i].name), shown(value)));
                return;
            }
            line.values.push_back(value);
            named << shown(value);
        }
        const auto typed = table_->item(row, 0)->text().trimmed();
        line.name = (typed.isEmpty() ? named.join(QStringLiteral(" × ")) : typed).toStdString();
        if (std::ranges::contains(list.rows, line.name, &model::BlockChoice::Row::name)) {
            table_->setCurrentCell(row, 0);
            wrong(tl("Every row needs a name of its own."));
            return;
        }
        list.rows.push_back(std::move(line));
    }
    if (!list.rows.empty()) {
        if (behavior_.choices.empty()) {
            const auto& first = lengths_[columns.front()];
            list.position = core::geometry::midpoint(first.start, first.end);
        }
        behavior.choices.insert(behavior.choices.begin(), std::move(list));
    }
    behavior_ = std::move(behavior);
    QDialog::accept();
}

} // namespace microcad::ui
