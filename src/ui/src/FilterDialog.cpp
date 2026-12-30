#include <pongocad/core/model/ObjectData.hpp>
#include <pongocad/ui/FilterDialog.hpp>

#include <pongocad/core/model/Ucs.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace pongocad::ui {

namespace {

using tools::FilterComparison;
using tools::FilterCondition;
using tools::FilterValue;
using tools::ObjectFilter;
using tools::PropertyKind;

/// In the order of FilterComparison; also in the saved text.
constexpr std::array<const char16_t*, 6> kSigns{u"=", u"≠", u">", u"≥", u"<", u"≤"};

const QString kSavedKey = QStringLiteral("filters/saved");

QString signOf(FilterComparison comparison) {
    return QString::fromUtf16(kSigns[static_cast<std::size_t>(comparison)]);
}

bool isNumber(PropertyKind kind) {
    switch (kind) {
        case PropertyKind::Number:
        case PropertyKind::Factor:
        case PropertyKind::Count:
        case PropertyKind::Angle:
        case PropertyKind::Turn:
        case PropertyKind::Span: return true;
        default: return false;
    }
}

/// Values that are chosen, not typed.
bool isFixed(const tools::PropertyRow& row) {
    return row.key == tools::kObjectTypeKey || row.kind == PropertyKind::Flag || row.kind == PropertyKind::Color
        || row.kind == PropertyKind::CustomColor || row.kind == PropertyKind::Lineweight || row.kind == PropertyKind::GradientShape;
}

QString colorText(const std::string& value) {
    const auto parts = QString::fromStdString(value).split(QLatin1Char{','});
    if (parts.size() != 3) {
        return tl(value);
    }
    const auto part = [&](int i) { return static_cast<std::uint8_t>(parts[i].toUInt()); };
    const core::model::ColorRgb color{part(0), part(1), part(2)};
    const auto index = colorComboIndexFor(color);
    return index >= 0 && index < kColorItems ? colorItems()[static_cast<std::size_t>(index)].first : nameOfOtherColor(color);
}

/// Labels of the geometry tell enough by themselves; others may repeat.
QString labelOf(const tools::PropertyRow& row) {
    if (row.key.starts_with("attribute:")) { // a tag, which the user has named
        return QString::fromStdString(row.label);
    }
    if (tools::isDataRow(row)) {
        return QStringLiteral("%1: %2").arg(QString::fromStdString(row.group), QString::fromStdString(row.label));
    }
    const bool isClear = row.group == "General" || row.group == "Geometry" || row.group == row.label;
    return isClear ? tl(row.label) : QStringLiteral("%1: %2").arg(tl(row.group), tl(row.label));
}

QJsonObject toJson(const FilterCondition& condition) {
    QJsonObject out{
        {QStringLiteral("key"), QString::fromStdString(condition.key)},
        {QStringLiteral("label"), QString::fromStdString(condition.label)},
        {QStringLiteral("is"), signOf(condition.comparison)},
    };
    if (const auto* number = std::get_if<double>(&condition.value)) {
        out[QStringLiteral("value")] = *number;
    } else {
        out[QStringLiteral("value")] = QString::fromStdString(std::get<std::string>(condition.value));
    }
    return out;
}

std::optional<FilterCondition> conditionFrom(const QJsonObject& json) {
    const auto sign = json[QStringLiteral("is")].toString();
    const auto place = std::ranges::find_if(kSigns, [&](const char16_t* s) { return sign == QString::fromUtf16(s); });
    const auto value = json[QStringLiteral("value")];
    const auto key = json[QStringLiteral("key")].toString();
    if (place == kSigns.end() || key.isEmpty() || (!value.isDouble() && !value.isString())) {
        return std::nullopt;
    }
    return FilterCondition{
        .key = key.toStdString(),
        .label = json[QStringLiteral("label")].toString().toStdString(),
        .comparison = static_cast<FilterComparison>(place - kSigns.begin()),
        .value = value.isDouble() ? FilterValue{value.toDouble()} : FilterValue{value.toString().toStdString()},
    };
}

} // namespace

QByteArray filtersToJson(std::span<const ObjectFilter> filters) {
    QJsonArray out;
    for (const auto& filter : filters) {
        QJsonArray conditions;
        for (const auto& condition : filter.conditions) {
            conditions.append(toJson(condition));
        }
        out.append(QJsonObject{
            {QStringLiteral("name"), QString::fromStdString(filter.name)},
            {QStringLiteral("oneIsEnough"), filter.anyIsEnough},
            {QStringLiteral("conditions"), conditions},
        });
    }
    return QJsonDocument{out}.toJson(QJsonDocument::Compact);
}

std::vector<ObjectFilter> filtersFromJson(const QByteArray& json) {
    std::vector<ObjectFilter> out;
    for (const auto& item : QJsonDocument::fromJson(json).array()) {
        const auto object = item.toObject();
        ObjectFilter filter{
            .name = object[QStringLiteral("name")].toString().toStdString(), .anyIsEnough = object[QStringLiteral("oneIsEnough")].toBool()
        };
        const auto conditions = object[QStringLiteral("conditions")].toArray();
        for (const auto& condition : conditions) {
            if (auto read = conditionFrom(condition.toObject())) {
                filter.conditions.push_back(*std::move(read));
            }
        }
        // Without one of its conditions a filter would choose other objects.
        if (!filter.name.empty() && !filter.conditions.empty() && std::ssize(filter.conditions) == conditions.size()) {
            out.push_back(std::move(filter));
        }
    }
    return out;
}

FilterDialog::FilterDialog(const core::model::Document& document, std::vector<core::model::EntityId> selected, QWidget* parent)
    : QDialog{parent}, document_{document}, selected_{std::move(selected)}, properties_{tools::filterProperties(document)},
      saved_{filtersFromJson(QSettings{}.value(kSavedKey).toByteArray())} {
    std::ranges::sort(selected_);
    setObjectName(QStringLiteral("filterDialog"));
    setWindowTitle(tl("Filter Objects"));
    resize(560, 460);
    auto* layout = new QVBoxLayout{this};
    layout->setSpacing(10);
    buildSavedRow();
    buildEditor();
    buildConditions();
    buildScope();
    showSaved({});
    showValues();
    showConditions(-1);
}

void FilterDialog::buildSavedRow() {
    auto* row = new QHBoxLayout;
    savedBox_ = new QComboBox{this};
    savedBox_->setObjectName(QStringLiteral("filterSaved"));
    save_ = new QPushButton{tl("Save As..."), this};
    save_->setObjectName(QStringLiteral("filterSave"));
    delete_ = new QPushButton{tl("Delete"), this};
    delete_->setObjectName(QStringLiteral("filterDelete"));
    row->addWidget(new QLabel{tl("Saved filter:"), this});
    row->addWidget(savedBox_, 1);
    row->addWidget(save_);
    row->addWidget(delete_);
    static_cast<QVBoxLayout*>(layout())->addLayout(row);
    connect(savedBox_, &QComboBox::activated, this, &FilterDialog::openSaved);
    connect(save_, &QPushButton::clicked, this, &FilterDialog::saveFilter);
    connect(delete_, &QPushButton::clicked, this, &FilterDialog::deleteSaved);
}

void FilterDialog::buildEditor() {
    auto* row = new QHBoxLayout;
    property_ = new QComboBox{this};
    property_->setObjectName(QStringLiteral("filterProperty"));
    property_->setMaxVisibleItems(20);
    for (const auto& property : properties_) {
        property_->addItem(labelOf(property.row));
    }
    comparison_ = new QComboBox{this};
    comparison_->setObjectName(QStringLiteral("filterComparison"));
    comparison_->setFixedWidth(60);
    value_ = new QComboBox{this};
    value_->setObjectName(QStringLiteral("filterValue"));
    value_->setInsertPolicy(QComboBox::NoInsert);
    value_->setMaxVisibleItems(20);
    row->addWidget(property_, 3);
    row->addWidget(comparison_);
    row->addWidget(value_, 3);
    static_cast<QVBoxLayout*>(layout())->addLayout(row);

    auto* buttons = new QHBoxLayout;
    const auto add = [&](const QString& text, const char* name, auto action) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, action);
        buttons->addWidget(button);
        return button;
    };
    add(tl("Add Condition"), "filterAdd", [this] { putCondition(true); });
    change_ = add(tl("Change"), "filterChange", [this] { putCondition(false); });
    remove_ = add(tl("Remove"), "filterRemove", [this] { removeCondition(); });
    buttons->addStretch(1);
    auto* like = add(tl("Like the Selected Objects"), "filterLike", [this] { addFromSelection(); });
    like->setEnabled(!selected_.empty());
    like->setToolTip(tl("Adds the type, layer and color that the selected objects have in common."));
    static_cast<QVBoxLayout*>(layout())->addLayout(buttons);
    connect(property_, &QComboBox::currentIndexChanged, this, &FilterDialog::showValues);
}

void FilterDialog::buildConditions() {
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("filterConditions"));
    static_cast<QVBoxLayout*>(layout())->addWidget(list_, 1);
    connect(list_, &QListWidget::currentRowChanged, this, &FilterDialog::editCondition);

    auto* row = new QHBoxLayout;
    all_ = new QRadioButton{tl("All conditions are met"), this};
    all_->setChecked(true);
    any_ = new QRadioButton{tl("One condition is enough"), this};
    any_->setObjectName(QStringLiteral("filterAny"));
    row->addWidget(all_);
    row->addWidget(any_);
    row->addStretch(1);
    static_cast<QVBoxLayout*>(layout())->addLayout(row);
    connect(any_, &QRadioButton::toggled, this, [this](bool on) {
        filter_.anyIsEnough = on;
        showResult();
    });
}

void FilterDialog::buildScope() {
    auto* row = new QHBoxLayout;
    scope_ = new QComboBox{this};
    scope_->setObjectName(QStringLiteral("filterScope"));
    scope_->addItem(tl("Search the whole drawing"), static_cast<int>(Scope::Drawing));
    if (!selected_.empty()) {
        scope_->addItem(tl("Search only in the current selection"), static_cast<int>(Scope::Selection));
        scope_->addItem(tl("Add to the current selection"), static_cast<int>(Scope::AddToSelection));
    }
    result_ = new QLabel{this};
    result_->setObjectName(QStringLiteral("filterResult"));
    row->addWidget(scope_);
    row->addStretch(1);
    row->addWidget(result_);
    static_cast<QVBoxLayout*>(layout())->addLayout(row);
    connect(scope_, &QComboBox::currentIndexChanged, this, &FilterDialog::showResult);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    select_ = buttons->button(QDialogButtonBox::Ok);
    select_->setText(tl("Select"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout()->addWidget(buttons);
}

// --- saved filters ----------------------------------------------------------

void FilterDialog::showSaved(const QString& chosen) {
    savedBox_->clear();
    savedBox_->addItem(tl("(none)"));
    for (const auto& filter : saved_) {
        savedBox_->addItem(QString::fromStdString(filter.name));
    }
    int current = 0;
    for (int i = 1; i < savedBox_->count(); ++i) {
        current = savedBox_->itemText(i) == chosen ? i : current;
    }
    savedBox_->setCurrentIndex(current);
    delete_->setEnabled(current > 0);
}

void FilterDialog::openSaved(int index) {
    delete_->setEnabled(index > 0);
    filter_ = index > 0 ? saved_[static_cast<std::size_t>(index - 1)] : ObjectFilter{};
    (filter_.anyIsEnough ? any_ : all_)->setChecked(true);
    showConditions(-1);
}

void FilterDialog::saveFilter() {
    bool accepted = false;
    const auto current = savedBox_->currentIndex() > 0 ? savedBox_->currentText() : QString{};
    const auto name =
        QInputDialog::getText(this, tl("Save Filter"), tl("Name:"), QLineEdit::Normal, current, &accepted).trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    const auto same = std::ranges::find_if(saved_, [&](const ObjectFilter& filter) {
        return QString::fromStdString(filter.name).compare(name, Qt::CaseInsensitive) == 0;
    });
    if (same != saved_.end()
        && QMessageBox::question(this, tl("Save Filter"), tl("There is a filter \"%1\". Replace it?").arg(name)) != QMessageBox::Yes) {
        return;
    }
    filter_.name = name.toStdString();
    if (same != saved_.end()) {
        *same = filter_;
    } else {
        saved_.push_back(filter_);
    }
    QSettings{}.setValue(kSavedKey, filtersToJson(saved_));
    showSaved(name);
}

void FilterDialog::deleteSaved() {
    const auto index = savedBox_->currentIndex();
    if (index <= 0
        || QMessageBox::question(this, tl("Delete Filter"), tl("Delete the filter \"%1\"?").arg(savedBox_->currentText()))
               != QMessageBox::Yes) {
        return;
    }
    saved_.erase(saved_.begin() + index - 1); // the conditions stay in the window
    QSettings{}.setValue(kSavedKey, filtersToJson(saved_));
    showSaved({});
}

// --- conditions -------------------------------------------------------------

const tools::FilterProperty* FilterDialog::property(const std::string& key) const {
    const auto at = std::ranges::find(properties_, key, [](const auto& p) { return p.row.key; });
    return at != properties_.end() ? &*at : nullptr;
}

const tools::FilterProperty& FilterDialog::chosenProperty() const {
    return properties_[static_cast<std::size_t>(std::max(property_->currentIndex(), 0))];
}

QString FilterDialog::textOf(const tools::FilterProperty* property, const FilterValue& value) const {
    if (const auto* number = std::get_if<double>(&value)) {
        if (property == nullptr) {
            return programLocale().toString(*number);
        }
        auto row = property->row;
        row.value = *number;
        return QString::fromStdString(tools::valueText(document_, row));
    }
    const auto& text = std::get<std::string>(value);
    if (text.empty() && property != nullptr && tools::isDataRow(property->row)) {
        return tl("(not filled in)");
    }
    if (property == nullptr) {
        return QString::fromStdString(text);
    }
    if (property->row.kind == PropertyKind::Color || property->row.kind == PropertyKind::CustomColor) {
        return colorText(text);
    }
    const bool isOfProgram = isFixed(property->row) || (property->row.kind == PropertyKind::Linetype && text == "ByLayer");
    return isOfProgram ? tl(text) : QString::fromStdString(text);
}

void FilterDialog::showConditions(int current) {
    {
        const QSignalBlocker quiet{list_};
        list_->clear();
        for (const auto& condition : filter_.conditions) {
            const auto* known = property(condition.key);
            list_->addItem(QStringLiteral("%1  %2  %3").arg(
                known != nullptr ? labelOf(known->row) : tl(condition.label), signOf(condition.comparison),
                textOf(known, condition.value)
            ));
        }
        list_->setCurrentRow(current);
    }
    change_->setEnabled(current >= 0);
    remove_->setEnabled(current >= 0);
    save_->setEnabled(!filter_.conditions.empty());
    showResult();
}

void FilterDialog::showResult() {
    const auto count = found().size();
    result_->setText(filter_.conditions.empty() ? tl("Add at least one condition.") : tl("Objects to select: %1").arg(count));
    select_->setEnabled(!filter_.conditions.empty() && count > 0);
}

void FilterDialog::showValues() {
    const auto& chosen = chosenProperty();
    const auto kept = comparison_->currentIndex();
    comparison_->clear();
    const bool hasOrder = isNumber(chosen.row.kind) || chosen.row.kind == PropertyKind::Date;
    const std::size_t signs = hasOrder ? kSigns.size() : 2;
    for (std::size_t i = 0; i < signs; ++i) {
        comparison_->addItem(signOf(static_cast<FilterComparison>(i)));
    }
    comparison_->setCurrentIndex(kept >= 0 && kept < comparison_->count() ? kept : 0);

    value_->clear();
    value_->setEditable(!isFixed(chosen.row));
    for (const auto& value : chosen.values) {
        value_->addItem(textOf(&chosen, value));
    }
    if (value_->isEditable() && !isNumber(chosen.row.kind)) {
        value_->lineEdit()->setPlaceholderText(tl("* any characters, ? one character"));
    }
}

void FilterDialog::editCondition(int index) {
    change_->setEnabled(index >= 0);
    remove_->setEnabled(index >= 0);
    if (index < 0) {
        return;
    }
    const auto& condition = filter_.conditions[static_cast<std::size_t>(index)];
    const auto* known = property(condition.key);
    if (known == nullptr) {
        change_->setEnabled(false); // no object here has it
        return;
    }
    property_->setCurrentIndex(static_cast<int>(known - properties_.data()));
    comparison_->setCurrentIndex(static_cast<int>(condition.comparison));
    const auto text = textOf(known, condition.value);
    if (const auto at = value_->findText(text); at >= 0) {
        value_->setCurrentIndex(at);
    } else if (value_->isEditable()) {
        value_->setCurrentText(text);
    } else {
        change_->setEnabled(false); // of another drawing
    }
}

std::optional<FilterValue> FilterDialog::typedValue() const {
    const auto& chosen = chosenProperty();
    const auto text = value_->currentText().trimmed();
    if (const auto at = value_->findText(text, Qt::MatchExactly | Qt::MatchCaseSensitive); at >= 0) {
        return chosen.values[static_cast<std::size_t>(at)];
    }
    if (tools::isDataRow(chosen.row) && (text.isEmpty() || text == tl("(not filled in)"))) {
        return FilterValue{std::string{}};
    }
    if (chosen.row.kind == PropertyKind::Date) {
        if (auto date = core::model::dataValueFrom({{}, core::model::DataKind::Date, {}}, text.toStdString())) {
            return FilterValue{*std::move(date)};
        }
        return comparison_->currentIndex() < 2 ? std::optional{FilterValue{text.toStdString()}} : std::nullopt; // 2026-*
    }
    if (!isNumber(chosen.row.kind)) {
        return FilterValue{text.toStdString()};
    }
    return tools::parseNumber(document_.units(), document_.ucs().angle.degrees(), chosen.row.kind, text.toStdString())
        .transform([](double number) { return FilterValue{number}; });
}

void FilterDialog::putCondition(bool asNew) {
    const auto value = typedValue();
    if (!value) {
        const bool isDate = chosenProperty().row.kind == PropertyKind::Date;
        QMessageBox::information(this, windowTitle(), isDate ? tl("Type a date, such as 2026-12-30.") : tl("Type a number."));
        return;
    }
    const auto& row = chosenProperty().row;
    FilterCondition condition{
        .key = row.key, .label = row.label, .comparison = static_cast<FilterComparison>(comparison_->currentIndex()), .value = *value
    };
    const auto current = list_->currentRow();
    if (!asNew && current >= 0) {
        filter_.conditions[static_cast<std::size_t>(current)] = std::move(condition);
        showConditions(current);
    } else if (!std::ranges::contains(filter_.conditions, condition)) {
        filter_.conditions.push_back(std::move(condition));
        showConditions(-1);
    }
}

void FilterDialog::removeCondition() {
    if (const auto current = list_->currentRow(); current >= 0) {
        filter_.conditions.erase(filter_.conditions.begin() + current);
        showConditions(std::min(current, static_cast<int>(filter_.conditions.size()) - 1));
    }
}

void FilterDialog::addFromSelection() {
    for (auto& condition : tools::conditionsLike(document_, selected_)) {
        if (!std::ranges::contains(filter_.conditions, condition)) {
            filter_.conditions.push_back(std::move(condition));
        }
    }
    showConditions(-1);
}

std::vector<core::model::EntityId> FilterDialog::found() const {
    auto out = tools::filterObjects(document_, filter_);
    const auto isSelected = [this](core::model::EntityId id) { return std::ranges::binary_search(selected_, id); };
    switch (static_cast<Scope>(scope_->currentData().toInt())) {
        case Scope::Drawing: break;
        case Scope::Selection: std::erase_if(out, [&](auto id) { return !isSelected(id); }); break;
        case Scope::AddToSelection:
            std::erase_if(out, isSelected);
            out.insert(out.begin(), selected_.begin(), selected_.end());
            break;
    }
    return out;
}

} // namespace pongocad::ui
