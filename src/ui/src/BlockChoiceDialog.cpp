#include <microcad/ui/BlockChoiceDialog.hpp>
#include <microcad/ui/Theme.hpp>

#include <microcad/core/geometry/Angle.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include "LooksButton.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QShortcut>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace microcad::ui {

namespace model = core::model;
using Kind = model::BlockParameterKind;

namespace {

/// Formulas count the others.
bool isSettable(const model::BlockParameter& p) noexcept {
    return p.kind != Kind::Place && p.formula.empty();
}

QString shown(double value) {
    return QLocale::c().toString(value, 'g', 12);
}

} // namespace

bool BlockChoiceDialog::canSet(const model::BlockBehavior& behavior) noexcept {
    return !behavior.looks.empty() || std::ranges::any_of(behavior.parameters, isSettable);
}

BlockChoiceDialog::BlockChoiceDialog(model::BlockBehavior behavior, QWidget* parent) : QDialog{parent}, behavior_{std::move(behavior)} {
    setWindowTitle(tl("Table of Properties"));
    std::ranges::copy_if(behavior_.parameters, std::back_inserter(values_), isSettable);
    const auto* list = !behavior_.choices.empty() ? &behavior_.choices.front() : nullptr;

    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{
        tl("Every insert of the block gets a grip that opens this table; the chosen row sets all its values at once. A row without a name is named by its values. Rows copied in a spreadsheet can be pasted with Ctrl+V."),
        this
    };
    hint->setWordWrap(true);
    layout->addWidget(hint);

    auto* top = new QHBoxLayout;
    top->addWidget(new QLabel{tl("Name of the table:"), this});
    name_ = new QLineEdit{list != nullptr ? QString::fromStdString(list->name) : tl("Size"), this};
    name_->setObjectName(QStringLiteral("choiceName"));
    top->addWidget(name_, 1);
    if (!behavior_.looks.empty()) {
        top->addSpacing(12);
        top->addWidget(new QLabel{tl("Works in looks:"), this});
        looks_ = new LooksButton{behavior_.looks, list != nullptr ? list->offIn : 0U, this};
        looks_->setObjectName(QStringLiteral("choiceLooks"));
        top->addWidget(looks_);
    }
    layout->addLayout(top);

    auto* sets = new QHBoxLayout;
    sets->addWidget(new QLabel{tl("It sets:"), this});
    const bool anyLength = std::ranges::contains(values_, Kind::Length, &model::BlockParameter::kind);
    const auto addBox = [&](const QString& name, bool used) {
        auto* box = new QCheckBox{name, this};
        box->setChecked(used);
        connect(box, &QCheckBox::toggled, this, &BlockChoiceDialog::showColumns);
        sets->addWidget(box);
        used_.push_back(box);
    };
    for (const auto& value : values_) {
        const bool used = list != nullptr ? std::ranges::contains(list->parameters, value.name) : value.kind == Kind::Length || !anyLength;
        addBox(QString::fromStdString(value.name) + (value.kind == Kind::Turn ? QStringLiteral(" (°)") : QString{}), used);
    }
    if (!behavior_.looks.empty()) {
        addBox(QString::fromStdString(behavior_.looks.name), list != nullptr ? list->setsLook() : values_.empty());
    }
    sets->addStretch(1);
    layout->addLayout(sets);

    auto* more = new QHBoxLayout;
    more->addWidget(new QLabel{tl("Descriptions:"), this});
    texts_ = new QLineEdit{this};
    texts_->setObjectName(QStringLiteral("choiceTexts"));
    texts_->setPlaceholderText(tl("names of more columns, separated by commas, e.g. Part number, Weight"));
    connect(texts_, &QLineEdit::editingFinished, this, &BlockChoiceDialog::changeTexts);
    more->addWidget(texts_, 1);
    layout->addLayout(more);

    table_ = new QTableWidget{0, firstText(), this};
    table_->setObjectName(QStringLiteral("choiceRows"));
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    connect(new QShortcut{QKeySequence::Paste, table_, nullptr, nullptr, Qt::WidgetShortcut}, &QShortcut::activated, this, &BlockChoiceDialog::paste);
    layout->addWidget(table_);

    error_ = new QLabel{this};
    error_->setObjectName(QStringLiteral("choiceError"));
    error_->setStyleSheet(Theme::css(QStringLiteral("color: #ff6b68;")));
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

    if (list != nullptr) {
        QStringList names;
        std::ranges::transform(list->texts, std::back_inserter(names), &QString::fromStdString);
        texts_->setText(names.join(QStringLiteral(", ")));
    }
    changeTexts();
    if (list == nullptr) {
        addRow();
    } else {
        for (const auto& line : list->rows) {
            addRow();
            const int at = table_->rowCount() - 1;
            setCell(at, 0, QString::fromStdString(line.name));
            for (std::size_t i = 0; i < line.values.size() && i < list->parameters.size(); ++i) {
                const auto it = std::ranges::find(values_, list->parameters[i], &model::BlockParameter::name);
                if (it != values_.end()) {
                    const auto which = static_cast<std::size_t>(it - values_.begin());
                    setCell(at, static_cast<int>(which) + 1, shownValue(which, line.values[i]));
                }
            }
            if (const auto look = std::ranges::find(behavior_.looks.all, line.look, &model::BlockLooks::Look::bit); look != behavior_.looks.all.end()) {
                setCell(at, firstText() - 1, QString::fromStdString(look->name));
            }
            for (std::size_t i = 0; i < line.texts.size(); ++i) {
                setCell(at, firstText() + static_cast<int>(i), QString::fromStdString(line.texts[i]));
            }
        }
    }
    showColumns();
    resize(720, 400);
}

QString BlockChoiceDialog::shownValue(std::size_t column, double value) const {
    switch (values_[column].kind) {
        case Kind::Turn: return shown(core::geometry::Angle::fromRadians(value).degrees());
        case Kind::Flip: return value != 0.0 ? tl("Yes") : tl("No");
        default: return shown(value);
    }
}

QString BlockChoiceDialog::cell(int row, int column) const {
    if (const auto* box = qobject_cast<const QComboBox*>(table_->cellWidget(row, column))) {
        return box->currentText();
    }
    const auto* item = table_->item(row, column);
    return item != nullptr ? item->text().trimmed() : QString{};
}

void BlockChoiceDialog::setCell(int row, int column, const QString& text) {
    if (auto* box = qobject_cast<QComboBox*>(table_->cellWidget(row, column))) {
        if (const int at = box->findText(text, Qt::MatchFixedString); at >= 0) {
            box->setCurrentIndex(at);
        }
    } else if (auto* item = table_->item(row, column)) {
        item->setText(text);
    } else {
        table_->setItem(row, column, new QTableWidgetItem{text});
    }
}

void BlockChoiceDialog::addRow() {
    const int at = table_->rowCount();
    table_->insertRow(at);
    const auto addList = [&](int column, const QStringList& options) {
        auto* box = new QComboBox{table_};
        box->addItems(options);
        table_->setCellWidget(at, column, box);
    };
    for (std::size_t i = 0; i < values_.size(); ++i) {
        if (values_[i].kind == Kind::Flip) {
            addList(static_cast<int>(i) + 1, {tl("No"), tl("Yes")});
        }
        setCell(at, static_cast<int>(i) + 1, shownValue(i, values_[i].drawnValue().x));
    }
    if (!behavior_.looks.empty()) {
        QStringList names{tl("any")};
        std::ranges::transform(behavior_.looks.all, std::back_inserter(names), [](const auto& look) { return QString::fromStdString(look.name); });
        addList(firstText() - 1, names);
    }
    for (int column = 0; column < table_->columnCount(); column += column == 0 ? firstText() : 1) {
        setCell(at, column, {});
    }
    table_->setCurrentCell(at, 0);
}

void BlockChoiceDialog::showColumns() {
    for (std::size_t i = 0; i < used_.size(); ++i) {
        table_->setColumnHidden(static_cast<int>(i) + 1, !used_[i]->isChecked());
    }
}

QStringList BlockChoiceDialog::textNames() const {
    QStringList out;
    for (const auto& name : texts_->text().split(QLatin1Char{','}, Qt::SkipEmptyParts)) {
        if (const auto own = name.trimmed(); !own.isEmpty()) {
            out << own;
        }
    }
    return out;
}

void BlockChoiceDialog::changeTexts() {
    const auto names = textNames();
    if (names.size() != textsShown_.size()) { // else some have a new name only
        for (qsizetype i = textsShown_.size(); i-- > 0;) {
            if (!names.contains(textsShown_[i])) {
                table_->removeColumn(firstText() + static_cast<int>(i));
                textsShown_.removeAt(i);
            }
        }
        for (qsizetype i = 0; i < names.size(); ++i) {
            if (i >= textsShown_.size() || textsShown_[i] != names[i]) {
                table_->insertColumn(firstText() + static_cast<int>(i));
                textsShown_.insert(i, names[i]);
            }
        }
        while (textsShown_.size() > names.size()) { // some were put in another order too
            table_->removeColumn(table_->columnCount() - 1);
            textsShown_.removeLast();
        }
    }
    textsShown_ = names;
    QStringList headers{tl("Name")};
    std::ranges::transform(used_, std::back_inserter(headers), [](const auto* box) { return box->text(); });
    table_->setHorizontalHeaderLabels(headers + names);
}

void BlockChoiceDialog::paste() {
    auto lines = QGuiApplication::clipboard()->text().split(QLatin1Char{'\n'});
    while (!lines.isEmpty() && lines.back().trimmed().isEmpty()) {
        lines.removeLast();
    }
    int row = std::max(table_->currentRow(), 0);
    const int from = std::max(table_->currentColumn(), 0);
    for (const auto& line : lines) {
        if (row >= table_->rowCount()) {
            addRow();
        }
        int column = from;
        for (const auto& text : line.split(QLatin1Char{'\t'})) {
            while (column < table_->columnCount() && table_->isColumnHidden(column)) {
                ++column;
            }
            if (column >= table_->columnCount()) {
                break;
            }
            setCell(row, column++, text.trimmed());
        }
        ++row;
    }
}

void BlockChoiceDialog::accept() {
    changeTexts();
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
        wrong(tl("The table needs a name of its own."));
        name_->setFocus();
        return;
    }
    for (const auto& text : textsShown_) {
        const auto name = text.toStdString();
        if (name == list.name || behavior.has(name) || std::ranges::contains(list.texts, name)) {
            wrong(tl("The name “%1” is taken.").arg(text));
            texts_->setFocus();
            return;
        }
        list.texts.push_back(name);
    }
    std::vector<std::size_t> columns;
    for (std::size_t i = 0; i < values_.size(); ++i) {
        if (used_[i]->isChecked()) {
            columns.push_back(i);
            list.parameters.push_back(values_[i].name);
        }
    }
    const bool withLook = !behavior_.looks.empty() && used_.back()->isChecked();
    if (columns.empty() && !withLook) {
        wrong(tl("Choose at least one value that the table sets."));
        return;
    }
    for (int row = 0; row < table_->rowCount(); ++row) {
        model::BlockChoice::Row line;
        QStringList named;
        for (const auto i : columns) {
            const int column = static_cast<int>(i) + 1;
            const auto typed = cell(row, column);
            const auto& p = values_[i];
            if (p.kind == Kind::Flip) {
                line.values.push_back(typed == tl("Yes") ? 1.0 : 0.0);
                if (line.values.back() != 0.0) {
                    named << QString::fromStdString(p.name);
                }
                continue;
            }
            bool ok = false;
            double value = QLocale::c().toDouble(QString{typed}.replace(QLatin1Char{','}, QLatin1Char{'.'}), &ok);
            const bool turn = p.kind == Kind::Turn;
            if (!ok || !std::isfinite(value) || (!turn && value <= core::geometry::kDefaultEps)) {
                table_->setCurrentCell(row, column);
                wrong(turn ? tl("Type a number.") : tl("Type a number greater than zero."));
                return;
            }
            named << (turn ? shown(value) + QStringLiteral("°") : shown(value));
            value = turn ? core::geometry::Angle::fromDegrees(value).radians() : value;
            const double off = p.allowed(value) - value; // whole turns do not count
            if (!core::geometry::isZero(turn ? std::remainder(off, 2.0 * std::numbers::pi) : off)) {
                table_->setCurrentCell(row, column);
                wrong(tl("The limits of “%1” do not allow %2.").arg(QString::fromStdString(p.name), named.back()));
                return;
            }
            line.values.push_back(value);
        }
        if (withLook) {
            const auto chosen = static_cast<const QComboBox*>(table_->cellWidget(row, firstText() - 1))->currentIndex();
            if (chosen > 0) { // the first one leaves the look as it is
                line.look = behavior_.looks.all[static_cast<std::size_t>(chosen) - 1].bit;
                named << cell(row, firstText() - 1);
            }
        }
        for (int i = 0; i < static_cast<int>(list.texts.size()); ++i) {
            line.texts.push_back(cell(row, firstText() + i).toStdString());
        }
        const auto typed = cell(row, 0);
        line.name = (!typed.isEmpty() ? typed : !named.isEmpty() ? named.join(QStringLiteral(" × ")) : tl("As drawn")).toStdString();
        if (std::ranges::contains(list.rows, line.name, &model::BlockChoice::Row::name)) {
            table_->setCurrentCell(row, 0);
            wrong(tl("Every row needs a name of its own."));
            return;
        }
        list.rows.push_back(std::move(line));
    }
    if (columns.empty() && !list.rows.empty() && !list.setsLook()) {
        wrong(tl("Choose at least one value that the table sets."));
        return;
    }
    if (!list.rows.empty()) {
        if (behavior_.choices.empty()) {
            list.position = columns.empty() ? behavior_.looks.position
                                            : core::geometry::midpoint(values_[columns.front()].start, values_[columns.front()].end);
        }
        behavior.choices.insert(behavior.choices.begin(), std::move(list));
    }
    behavior_ = std::move(behavior);
    QDialog::accept();
}

} // namespace microcad::ui
