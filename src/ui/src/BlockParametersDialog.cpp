#include <microcad/ui/BlockParametersDialog.hpp>
#include <microcad/ui/Theme.hpp>

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/BlockFormulas.hpp>
#include <microcad/core/model/Calculator.hpp>

#include "LooksButton.hpp"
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
#include <map>
#include <numbers>
#include <optional>
#include <utility>

namespace microcad::ui {

namespace {

using core::model::BlockParameterKind;

QString shown(double value) {
    return QLocale::c().toString(value, 'g', 12);
}

/// Angles are seen in degrees.
double unitOf(const core::model::BlockParameter& p) {
    return p.kind == BlockParameterKind::Turn ? std::numbers::pi / 180.0 : 1.0;
}

QString nameOf(const core::model::BlockParameter& p) {
    using core::model::MeasureKind;
    if (p.measure) {
        switch (p.measure->kind) {
            case MeasureKind::Distance: return tl("Dimension");
            case MeasureKind::Horizontal: return tl("Horizontal dimension");
            case MeasureKind::Vertical: return tl("Vertical dimension");
            case MeasureKind::Radius: return tl("Radius");
            case MeasureKind::Diameter: return tl("Diameter");
            case MeasureKind::Angle: return tl("Angle");
        }
    }
    switch (p.kind) {
        case BlockParameterKind::Length: return tl("Length");
        case BlockParameterKind::Turn: return tl("Rotation");
        case BlockParameterKind::Flip: return tl("Mirror image");
        case BlockParameterKind::Place: return tl("Displacement");
    }
    return {};
}

std::optional<double> typed(QString text) {
    text = text.trimmed().replace(QLatin1Char{','}, QLatin1Char{'.'});
    bool ok = false;
    const double value = QLocale::c().toDouble(text, &ok);
    return ok && std::isfinite(value) ? std::optional{value} : std::nullopt;
}

QTableWidgetItem* cell(const QString& text, bool editable) {
    auto* item = new QTableWidgetItem{text};
    if (!editable) {
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    }
    return item;
}

QString textIn(const QTableWidget& table, int row, int column) {
    return table.item(row, column)->text().trimmed();
}

} // namespace

BlockParametersDialog::BlockParametersDialog(core::model::BlockBehavior behavior, QWidget* parent, Of of)
    : QDialog{parent}, original_{behavior}, behavior_{std::move(behavior)} {
    const bool ofBlock = of == Of::Block;
    setWindowTitle(ofBlock ? tl("Parameters of the Block") : tl("Parameters of the Drawing"));
    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{
        !ofBlock ? tl("Dimensions that set the shape: another value or formula changes the objects. Angles are in degrees.")
                 : tl("Every insert of the block can have these values of its own. An empty field sets no limit; sizes are separated by semicolons, angles are in degrees."),
        this
    };
    hint->setWordWrap(true);
    layout->addWidget(hint);

    table_ = new QTableWidget{0, ColumnCount, this};
    table_->setObjectName(QStringLiteral("blockParameters"));
    table_->setHorizontalHeaderLabels(
        {tl("Name"), tl("Kind"), ofBlock ? tl("Drawn") : tl("Value"), tl("Formula"), tl("Least"), tl("Most"), tl("Step"), tl("Sizes"), tl("Both Ways"), tl("Looks"), tl("Actions")}
    );
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(Sizes, QHeaderView::Stretch);
    table_->setColumnHidden(Looks, behavior_.looks.empty());
    if (!ofBlock) {
        for (const int column : {Least, Most, Step, Sizes, BothWays, Actions}) {
            table_->setColumnHidden(column, true);
        }
        table_->horizontalHeader()->setSectionResizeMode(Name, QHeaderView::Stretch);
        table_->horizontalHeader()->setSectionResizeMode(Formula, QHeaderView::Stretch);
    }
    layout->addWidget(table_, 3);
    const bool counts = !ofBlock || !behavior_.variables.empty() || std::ranges::any_of(behavior_.parameters, [](const auto& p) { return p.measure.has_value(); });
    table_->setColumnHidden(Formula, !counts);
    connect(table_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (item->column() == Name) {
            rename(*item);
        }
        count();
    });
    if (counts) {
        auto* top = new QHBoxLayout;
        auto* title = new QLabel{tl("Variables used by formulas, e.g. gap = 5, and then W / 2 - gap:"), this};
        title->setToolTip(tl("+ - * / ^, brackets and functions such as sqrt, sin, min, max and round; angles are in degrees"));
        top->addWidget(title, 1);
        auto* add = new QPushButton{tl("Add Variable"), this};
        add->setObjectName(QStringLiteral("addVariable"));
        connect(add, &QPushButton::clicked, this, &BlockParametersDialog::addVariable);
        top->addWidget(add);
        auto* removeOne = new QPushButton{tl("Remove Variable"), this};
        removeOne->setObjectName(QStringLiteral("removeVariable"));
        connect(removeOne, &QPushButton::clicked, this, &BlockParametersDialog::removeVariable);
        top->addWidget(removeOne);
        layout->addLayout(top);
        variables_ = new QTableWidget{0, 3, this};
        variables_->setObjectName(QStringLiteral("blockVariables"));
        variables_->setHorizontalHeaderLabels({tl("Name"), tl("Formula"), tl("Value")});
        variables_->verticalHeader()->hide();
        variables_->setSelectionBehavior(QAbstractItemView::SelectRows);
        variables_->setSelectionMode(QAbstractItemView::SingleSelection);
        variables_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        connect(variables_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
            if (item->column() == VariableName) {
                rename(*item);
            }
            count();
        });
        layout->addWidget(variables_, 2);
    }

    if (behavior_.alignment) {
        auto* line = new QHBoxLayout;
        aligns_ = new QCheckBox{tl("Inserts turn to the line they are put on"), this};
        aligns_->setObjectName(QStringLiteral("aligns"));
        aligns_->setToolTip(tl("Uncheck it to remove the alignment"));
        aligns_->setChecked(true);
        line->addWidget(aligns_);
        if (!behavior_.looks.empty()) {
            alignsIn_ = new LooksButton{behavior_.looks, behavior_.alignment->offIn, this};
            line->addWidget(alignsIn_);
            connect(aligns_, &QCheckBox::toggled, alignsIn_, &QWidget::setEnabled);
        }
        line->addStretch(1);
        layout->addLayout(line);
    }

    error_ = new QLabel{this};
    error_->setObjectName(QStringLiteral("blockParametersError"));
    error_->setStyleSheet(Theme::css(QStringLiteral("color: #ff6b68;")));
    error_->setWordWrap(true);
    error_->hide();
    layout->addWidget(error_);

    auto* row = new QHBoxLayout;
    remove_ = new QPushButton{tl("Remove Parameter"), this};
    remove_->setObjectName(QStringLiteral("removeParameter"));
    clear_ = new QPushButton{tl("Remove Its Actions"), this};
    clear_->setObjectName(QStringLiteral("removeActions"));
    connect(remove_, &QPushButton::clicked, this, &BlockParametersDialog::removeParameter);
    connect(clear_, &QPushButton::clicked, this, &BlockParametersDialog::removeActions);
    row->addWidget(remove_);
    row->addWidget(clear_);
    clear_->setVisible(ofBlock);
    row->addStretch(1);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    if (!ofBlock) {
        auto* apply = buttons->addButton(tl("Apply"), QDialogButtonBox::ApplyRole);
        apply->setObjectName(QStringLiteral("applyParameters"));
        connect(apply, &QPushButton::clicked, this, [this] {
            if (read()) {
                emit applyRequested();
            }
        });
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &BlockParametersDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    row->addWidget(buttons);
    layout->addLayout(row);

    fill();
    if (!behavior_.parameters.empty()) {
        table_->selectRow(0);
    }
    if (ofBlock) {
        resize((behavior_.looks.empty() ? 900 : 1020) + (counts ? 100 : 0), counts ? 480 : 340);
    } else {
        resize(640, 480);
    }
}

void BlockParametersDialog::reload(core::model::BlockBehavior behavior) {
    original_ = behavior;
    behavior_ = std::move(behavior);
    values_.clear();
    const int row = table_->currentRow();
    fill();
    table_->selectRow(row);
}

void BlockParametersDialog::showError(const QString& text) {
    error_->setText(text);
    error_->show();
}

void BlockParametersDialog::fill() {
    const QSignalBlocker quiet{table_};
    const auto& all = behavior_.parameters;
    table_->setRowCount(static_cast<int>(all.size()));
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto& p = all[static_cast<std::size_t>(row)];
        const bool turn = p.kind == BlockParameterKind::Turn;
        const bool length = p.kind == BlockParameterKind::Length;
        const double unit = unitOf(p);
        const auto put = [&](int column, const QString& text, bool editable) { table_->setItem(row, column, cell(text, editable)); };
        const auto value = [&](int column, double number, bool is) { put(column, is ? shown(number / unit) : QString{}, turn || length); };
        const bool limited = turn && p.most > p.least;
        put(Name, QString::fromStdString(p.name), true);
        put(Kind, nameOf(p), false);
        const auto now = static_cast<std::size_t>(row) < values_.size() ? values_[static_cast<std::size_t>(row)] : p.drawnValue();
        put(Drawn, length || p.measure ? shown(now.x / unit) : QString{}, p.measure.has_value());
        put(Formula, QString::fromStdString(p.formula), p.measure.has_value());
        if (p.measure) {
            table_->item(row, Drawn)->setToolTip(tl("Another value changes the objects of the block"));
            table_->item(row, Formula)->setToolTip(tl("Counts the value from other ones, e.g. W / 10 or 2 * (H - 5)"));
        }
        value(Least, p.least, limited || p.least > 0.0);
        value(Most, p.most, limited || p.most > 0.0);
        value(Step, p.step, p.step > 0.0);
        QStringList sizes;
        for (const double size : p.sizes) {
            sizes << shown(size / unit);
        }
        put(Sizes, sizes.join(QStringLiteral("; ")), turn || length);
        put(Actions, QString::number(p.actions.size()), false);
        put(BothWays, {}, false);
        put(Looks, {}, false);
        table_->setCellWidget(row, Looks, new LooksButton{behavior_.looks, p.offIn, table_});
        table_->removeCellWidget(row, BothWays);
        if (length && !p.measure && !behavior_.turnOf(static_cast<std::size_t>(row))) {
            auto* both = new QCheckBox{table_};
            both->setChecked(p.bothWays);
            both->setToolTip(tl("Grows from its middle, with a grip at each end"));
            auto* holder = new QWidget{table_};
            auto* centred = new QHBoxLayout{holder};
            centred->setContentsMargins(0, 0, 0, 0);
            centred->setAlignment(Qt::AlignCenter);
            centred->addWidget(both);
            table_->setCellWidget(row, BothWays, holder);
        }
    }
    remove_->setEnabled(!all.empty());
    clear_->setEnabled(!all.empty());
    fillVariables();
}

void BlockParametersDialog::fillVariables() {
    if (variables_ != nullptr) {
        const QSignalBlocker quiet{variables_};
        variables_->setRowCount(static_cast<int>(behavior_.variables.size()));
        for (int row = 0; row < variables_->rowCount(); ++row) {
            const auto& v = behavior_.variables[static_cast<std::size_t>(row)];
            variables_->setItem(row, VariableName, cell(QString::fromStdString(v.name), true));
            variables_->setItem(row, VariableFormula, cell(QString::fromStdString(v.formula), true));
            variables_->setItem(row, VariableValue, cell({}, false));
        }
    }
    count();
}

void BlockParametersDialog::rename(const QTableWidgetItem& cell) {
    const bool isVariable = cell.tableWidget() == variables_;
    const auto at = static_cast<std::size_t>(cell.row());
    auto& known = isVariable ? behavior_.variables[at].name : behavior_.parameters[at].name;
    const auto name = cell.text().trimmed().toStdString();
    if (!core::model::canBeInFormula(name) || behavior_.has(name)) {
        return; // it is refused in the end, or no formula can use it
    }
    const auto follow = [&](QTableWidget& table, int column) {
        const QSignalBlocker quiet{&table};
        for (int row = 0; row < table.rowCount(); ++row) {
            auto* formula = table.item(row, column);
            formula->setText(QString::fromStdString(core::model::renamedInFormula(formula->text().toStdString(), behavior_, known, name)));
        }
    };
    follow(*table_, Formula);
    if (variables_ != nullptr) {
        follow(*variables_, VariableFormula);
    }
    for (auto& choice : behavior_.choices) {
        std::ranges::replace(choice.parameters, known, name);
    }
    known = name;
}

void BlockParametersDialog::count() {
    if (variables_ == nullptr) {
        return;
    }
    const QSignalBlocker quiet{table_};
    const QSignalBlocker quietToo{variables_};
    auto now = behavior_;
    std::vector<core::model::BlockValue> values;
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto& p = now.parameters[static_cast<std::size_t>(row)];
        p.formula = textIn(*table_, row, Formula).toStdString();
        const auto own = p.measure ? typed(textIn(*table_, row, Drawn)) : std::nullopt;
        values.push_back(own && p.formula.empty() ? core::model::BlockValue{*own * unitOf(p), 0.0} : p.drawnValue());
        for (const int column : {static_cast<int>(Drawn), static_cast<int>(Least), static_cast<int>(Most), static_cast<int>(Step), static_cast<int>(Sizes)}) {
            if (auto* item = table_->item(row, column); p.measure) {
                item->setFlags(item->flags().setFlag(Qt::ItemIsEditable, p.formula.empty()));
                if (!p.formula.empty() && column != Drawn) {
                    item->setText({}); // a counted value has no limits
                }
            }
        }
    }
    for (int row = 0; row < variables_->rowCount(); ++row) {
        now.variables[static_cast<std::size_t>(row)].formula = textIn(*variables_, row, VariableFormula).toStdString();
    }
    const auto counted = core::model::withFormulas(now, std::move(values));
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto at = static_cast<std::size_t>(row);
        if (!now.parameters[at].formula.empty()) {
            table_->item(row, Drawn)->setText(counted ? shown(counted->values[at].x / unitOf(now.parameters[at])) : QStringLiteral("?"));
        }
    }
    for (int row = 0; row < variables_->rowCount(); ++row) {
        variables_->item(row, VariableValue)->setText(counted ? shown(counted->variables[static_cast<std::size_t>(row)]) : QStringLiteral("?"));
    }
}

bool BlockParametersDialog::read() {
    const auto wrong = [&](int row, int column, const QString& text) {
        table_->setCurrentCell(row, column);
        showError(text);
        return false;
    };
    auto read = behavior_;
    std::vector<core::model::BlockValue> values;
    bool anyValue = false;
    std::map<std::string, std::string> renamed;
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto& p = read.parameters[static_cast<std::size_t>(row)];
        const auto text = [&](int column) { return textIn(*table_, row, column); };
        const auto name = text(Name).toStdString();
        const auto taken = [&](const auto& other) { return other.name == name; };
        const auto before = read.parameters.begin() + row;
        if (name.empty() || std::find_if(read.parameters.begin(), before, taken) != before || std::ranges::any_of(read.choices, taken)
            || std::ranges::any_of(read.choices, [&](const auto& choice) { return std::ranges::contains(choice.texts, name); })) {
            return wrong(row, Name, tl("Every parameter needs a name of its own."));
        }
        p.offIn = static_cast<const LooksButton*>(table_->cellWidget(row, Looks))->offIn();
        renamed[p.name] = name;
        p.name = name;
        const bool turn = p.kind == BlockParameterKind::Turn;
        values.push_back(p.drawnValue());
        p.formula = text(Formula).toStdString();
        if (!p.formula.empty()) {
            const auto sets = [&](const auto& choice) { return std::ranges::contains(choice.parameters, behavior_.parameters[static_cast<std::size_t>(row)].name); };
            if (const auto it = std::ranges::find_if(read.choices, sets); it != read.choices.end()) {
                return wrong(row, Formula, tl("The table “%1” sets this value: a formula cannot count it too.").arg(QString::fromStdString(it->name)));
            }
        } else if (p.measure && text(Drawn) != shown(p.drawnValue().x / unitOf(p))) {
            const auto wanted = typed(text(Drawn));
            if (!wanted || *wanted <= core::geometry::kDefaultEps || (turn && *wanted >= 180.0)) {
                return wrong(row, Drawn, turn ? tl("Type an angle between 0 and 180 degrees.") : tl("Type a number greater than zero."));
            }
            values.back().x = *wanted * unitOf(p);
            anyValue = true;
        }
        if (!turn && p.kind != BlockParameterKind::Length) {
            continue;
        }
        const double unit = unitOf(p);
        for (const auto& [column, value] : {std::pair{Least, &p.least}, std::pair{Most, &p.most}, std::pair{Step, &p.step}}) {
            const auto number = text(column).isEmpty() ? std::optional{0.0} : typed(text(column));
            if (!number || (*number < 0.0 && (!turn || column == Step))) {
                return wrong(row, column, tl("Type a number greater than zero or leave the field empty."));
            }
            *value = *number * unit;
        }
        if (turn && (!text(Least).isEmpty() || !text(Most).isEmpty())
            && (text(Least).isEmpty() || text(Most).isEmpty() || p.most <= p.least)) {
            return wrong(row, Most, tl("Give both limits of an angle, the least below the most, or none."));
        }
        if (!turn && p.most > 0.0 && p.most < p.least) {
            return wrong(row, Most, tl("The most cannot be less than the least."));
        }
        p.sizes.clear();
        for (const auto& part : text(Sizes).split(QRegularExpression{QStringLiteral("[;\\s]+")}, Qt::SkipEmptyParts)) {
            const auto size = typed(part);
            if (!size || (!turn && *size <= core::geometry::kDefaultEps)) {
                return wrong(row, Sizes, tl("Type the sizes as numbers separated by semicolons."));
            }
            p.sizes.push_back(*size * unit);
        }
        std::ranges::sort(p.sizes);
        if (!turn && table_->cellWidget(row, BothWays) != nullptr) {
            p.bothWays = table_->cellWidget(row, BothWays)->findChild<QCheckBox*>()->isChecked();
        }
    }
    for (std::size_t i = 0; i < read.variables.size(); ++i) {
        const int row = static_cast<int>(i);
        auto& v = read.variables[i];
        v = {textIn(*variables_, row, VariableName).toStdString(), textIn(*variables_, row, VariableFormula).toStdString()};
        auto others = read;
        others.variables.resize(i);
        const bool plain = std::ranges::all_of(textIn(*variables_, row, VariableName), [](QChar c) { return c.isLetterOrNumber() || c == QLatin1Char{'_'}; });
        if (!plain || !core::model::canBeInFormula(v.name) || others.has(v.name)) {
            variables_->setCurrentCell(row, VariableName);
            showError(tl("Every variable needs a name of its own: letters and digits, starting with a letter."));
            return false;
        }
    }
    if (auto counted = core::model::withFormulas(read, values)) {
        values = std::move(counted->values);
    } else {
        const auto& name = counted.error().name;
        const auto text = QString::fromStdString(core::model::failureText(counted.error()));
        const auto at = std::ranges::find(read.parameters, name, &core::model::BlockParameter::name) - read.parameters.begin();
        if (at < std::ssize(read.parameters)) {
            return wrong(static_cast<int>(at), Formula, text);
        }
        const auto which = std::ranges::find(read.variables, name, &core::model::BlockVariable::name) - read.variables.begin();
        variables_->setCurrentCell(static_cast<int>(which), VariableFormula);
        showError(text);
        return false;
    }
    anyValue = anyValue || read.variables != original_.variables
        || !std::ranges::equal(read.parameters, original_.parameters, {}, &core::model::BlockParameter::formula, &core::model::BlockParameter::formula);
    // Two values with one grip have these in common: the one that was changed counts.
    for (std::size_t i = 0; i < read.parameters.size(); ++i) {
        if (const auto partner = behavior_.partnerOf(i)) {
            auto& one = read.parameters[i];
            auto& other = read.parameters[*partner];
            const auto& before = behavior_.parameters[i];
            one.offIn = other.offIn = one.offIn != before.offIn ? one.offIn : other.offIn;
            if (other.kind == BlockParameterKind::Length) {
                one.bothWays = other.bothWays = one.bothWays != before.bothWays ? one.bothWays : other.bothWays;
            }
        }
    }
    for (auto& p : read.parameters) {
        p.settle();
    }
    for (auto& choice : read.choices) {
        for (auto& name : choice.parameters) {
            if (const auto it = renamed.find(name); it != renamed.end()) {
                name = it->second;
            }
        }
    }
    behavior_ = std::move(read);
    values_ = anyValue ? std::move(values) : std::vector<core::model::BlockValue>{};
    error_->hide();
    return true;
}

void BlockParametersDialog::accept() {
    if (read()) {
        if (aligns_ != nullptr && !aligns_->isChecked()) {
            behavior_.alignment.reset();
        } else if (alignsIn_ != nullptr) {
            behavior_.alignment->offIn = alignsIn_->offIn();
        }
        QDialog::accept();
    }
}

void BlockParametersDialog::removeParameter() {
    const int row = table_->currentRow();
    if (row < 0 || !read()) {
        return;
    }
    const auto name = behavior_.parameters[static_cast<std::size_t>(row)].name;
    core::model::removeParameters(behavior_, [&](const auto& p) { return p.name == name; });
    if (!values_.empty()) {
        values_.erase(values_.begin() + row);
    }
    fill();
    table_->selectRow(std::min(row, table_->rowCount() - 1));
}

void BlockParametersDialog::removeActions() {
    const int row = table_->currentRow();
    if (row < 0 || !read()) {
        return;
    }
    behavior_.parameters[static_cast<std::size_t>(row)].actions.clear();
    fill();
    table_->selectRow(row);
}

void BlockParametersDialog::addVariable() {
    std::string name;
    for (int i = 1; name.empty() || behavior_.has(name); ++i) {
        name = "v" + std::to_string(i);
    }
    // What has been typed so far stays, even when it is not finished yet.
    behavior_.variables.push_back({name, "1"});
    const QSignalBlocker quiet{variables_};
    const int row = variables_->rowCount();
    variables_->insertRow(row);
    variables_->setItem(row, VariableName, cell(QString::fromStdString(name), true));
    variables_->setItem(row, VariableFormula, cell(QStringLiteral("1"), true));
    variables_->setItem(row, VariableValue, cell({}, false));
    count();
    variables_->setCurrentCell(row, VariableName);
    variables_->setFocus();
}

void BlockParametersDialog::removeVariable() {
    const int row = variables_->currentRow();
    if (row < 0 || !read()) {
        return;
    }
    core::model::removeVariable(behavior_, behavior_.variables[static_cast<std::size_t>(row)].name);
    fill();
    variables_->selectRow(std::min(row, variables_->rowCount() - 1));
}

} // namespace microcad::ui
