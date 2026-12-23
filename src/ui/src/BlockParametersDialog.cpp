#include <microcad/ui/BlockParametersDialog.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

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

} // namespace

BlockParametersDialog::BlockParametersDialog(core::model::BlockBehavior behavior, QWidget* parent)
    : QDialog{parent}, behavior_{std::move(behavior)} {
    setWindowTitle(tl("Parameters of the Block"));
    auto* layout = new QVBoxLayout{this};
    auto* hint = new QLabel{
        tl("Every insert of the block can have these values of its own. An empty field sets no limit; sizes are separated by semicolons, angles are in degrees."),
        this
    };
    hint->setWordWrap(true);
    layout->addWidget(hint);

    table_ = new QTableWidget{0, ColumnCount, this};
    table_->setObjectName(QStringLiteral("blockParameters"));
    table_->setHorizontalHeaderLabels(
        {tl("Name"), tl("Kind"), tl("Drawn"), tl("Least"), tl("Most"), tl("Step"), tl("Sizes"), tl("Both Ways"), tl("Looks"), tl("Actions")}
    );
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(Sizes, QHeaderView::Stretch);
    table_->setColumnHidden(Looks, behavior_.looks.empty());
    layout->addWidget(table_);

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
    error_->setStyleSheet(QStringLiteral("color: #ff6b68;"));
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
    row->addStretch(1);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &BlockParametersDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    row->addWidget(buttons);
    layout->addLayout(row);

    fill();
    if (!behavior_.parameters.empty()) {
        table_->selectRow(0);
    }
    resize(behavior_.looks.empty() ? 900 : 1020, 340);
}

void BlockParametersDialog::fill() {
    const auto& all = behavior_.parameters;
    table_->setRowCount(static_cast<int>(all.size()));
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto& p = all[static_cast<std::size_t>(row)];
        const bool turn = p.kind == BlockParameterKind::Turn;
        const bool length = p.kind == BlockParameterKind::Length;
        const double unit = unitOf(p);
        const auto put = [&](int column, const QString& text, bool editable) {
            auto* item = new QTableWidgetItem{text};
            if (!editable) {
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            }
            table_->setItem(row, column, item);
        };
        const auto value = [&](int column, double number, bool is) { put(column, is ? shown(number / unit) : QString{}, turn || length); };
        const bool limited = turn && p.most > p.least;
        put(Name, QString::fromStdString(p.name), true);
        put(Kind, nameOf(p), false);
        put(Drawn, length || p.measure ? shown(p.drawnValue().x / unit) : QString{}, p.measure.has_value());
        if (p.measure) {
            table_->item(row, Drawn)->setToolTip(tl("Another value changes the objects of the block"));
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
}

bool BlockParametersDialog::read() {
    const auto wrong = [&](int row, int column, const QString& text) {
        table_->setCurrentCell(row, column);
        error_->setText(text);
        error_->show();
        return false;
    };
    auto read = behavior_;
    std::vector<core::model::BlockValue> values;
    bool anyValue = false;
    std::map<std::string, std::string> renamed;
    for (int row = 0; row < table_->rowCount(); ++row) {
        auto& p = read.parameters[static_cast<std::size_t>(row)];
        const auto text = [&](int column) { return table_->item(row, column)->text().trimmed(); };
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
        if (p.measure && text(Drawn) != shown(p.drawnValue().x / unitOf(p))) {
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
    behavior_.parameters.erase(behavior_.parameters.begin() + row);
    behavior_.tidy();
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

} // namespace microcad::ui
