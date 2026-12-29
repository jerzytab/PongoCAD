#include <pongocad/ui/FieldDialog.hpp>

#include "Translated.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/tools/EntityProperties.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>

namespace pongocad::ui {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Kind = geo::TextFieldKind;
using Value = geo::TextObjectValue;

enum Page { ObjectPage, DatePage, FilePage, EmptyPage };

struct NamedKind {
    const char* name;
    Kind kind;
    Page page;
};
constexpr std::array kKinds = std::to_array<NamedKind>({
    {"Value of an object", Kind::Object, ObjectPage},
    {"Today's date", Kind::Date, DatePage},
    {"Date of the last save", Kind::SaveDate, DatePage},
    {"File name", Kind::FileName, FilePage},
    {"File name with the folder", Kind::FilePath, FilePage},
    {"Drawing title", Kind::Title, EmptyPage},
    {"Drawing author", Kind::Author, EmptyPage},
    {"Drawing notes", Kind::Notes, EmptyPage},
    {"Sheet name", Kind::SheetName, EmptyPage},
    {"Sheet number", Kind::SheetNumber, EmptyPage},
    {"Number of sheets", Kind::SheetCount, EmptyPage},
});

struct NamedValue {
    const char* name;
    Value value;
};
constexpr std::array kValues = std::to_array<NamedValue>({
    {"Area", Value::Area},
    {"Length or perimeter", Value::Length},
    {"Radius", Value::Radius},
    {"Diameter", Value::Diameter},
    {"X coordinate", Value::X},
    {"Y coordinate", Value::Y},
    {"Layer", Value::Layer},
});

struct Conversion {
    const char* name;
    double factor;
};
constexpr std::array kAreas = std::to_array<Conversion>({
    {"mm² → cm²", 0.01}, {"mm² → m²", 1e-6}, {"cm² → m²", 1e-4}, {"m² → a", 0.01}, {"m² → ha", 1e-4},
});
constexpr std::array kLengths = std::to_array<Conversion>({
    {"mm → cm", 0.1}, {"mm → m", 0.001}, {"cm → m", 0.01}, {"m → km", 0.001}, {"m → mm", 1000.0},
});

bool isSame(double a, double b) {
    return geo::isClose(a / b, 1.0);
}

} // namespace

FieldDialog::FieldDialog(
    const model::Document& document, model::FieldFacts facts, const geo::TextField& field, QWidget* parent
)
    : QDialog{parent}, document_{document}, facts_{std::move(facts)}, object_{field.object} {
    facts_.saving = true; // the date of saving shows what it will be
    setWindowTitle(tl("Insert Field"));
    auto* layout = new QVBoxLayout{this};
    auto* columns = new QHBoxLayout;
    layout->addLayout(columns, 1);

    kinds_ = new QListWidget{this};
    kinds_->setObjectName(QStringLiteral("fieldKinds"));
    kinds_->setMinimumSize(200, 240);
    columns->addWidget(kinds_);
    pages_ = new QStackedWidget{this};
    pages_->setMinimumWidth(300);
    columns->addWidget(pages_, 1);
    pages_->addWidget(makeObjectPage(field));
    pages_->addWidget(makeDatePage(field));
    pages_->addWidget(makeFilePage(field));
    pages_->addWidget(new QWidget{this});
    for (const auto& kind : kKinds) {
        kinds_->addItem(tl(kind.name));
    }

    sample_ = new QLabel{this};
    sample_->setObjectName(QStringLiteral("fieldSample"));
    sample_->setTextFormat(Qt::PlainText);
    layout->addWidget(sample_);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(kinds_, &QListWidget::currentRowChanged, this, [this](int row) {
        pages_->setCurrentIndex(kKinds[static_cast<std::size_t>(std::max(row, 0))].page);
        refresh();
    });
    const auto kind = std::ranges::find(kKinds, field.kind, &NamedKind::kind);
    kinds_->setCurrentRow(static_cast<int>(kind - kKinds.begin()));
}

QWidget* FieldDialog::makeDatePage(const geo::TextField& field) {
    auto* page = new QWidget{this};
    auto* form = new QFormLayout{page};
    format_ = new QComboBox{page};
    format_->setObjectName(QStringLiteral("fieldFormat"));
    format_->setEditable(true);
    format_->addItems({
        QStringLiteral("dd.MM.yyyy"), QStringLiteral("yyyy-MM-dd"), QStringLiteral("dd/MM/yyyy"), QStringLiteral("MM.yyyy"),
        QStringLiteral("yyyy"), QStringLiteral("dd.MM.yyyy HH:mm")
    });
    if (!field.format.empty()) {
        format_->setCurrentText(QString::fromStdString(field.format));
    }
    connect(format_, &QComboBox::currentTextChanged, this, &FieldDialog::refresh);
    form->addRow(tl("Date format:"), format_);
    auto* help = new QLabel{tl("d – day, M – month, y – year, H – hour, m – minute"), page};
    help->setWordWrap(true);
    form->addRow(help);
    return page;
}

QWidget* FieldDialog::makeFilePage(const geo::TextField& field) {
    auto* page = new QWidget{this};
    auto* column = new QVBoxLayout{page};
    extension_ = new QCheckBox{tl("With the extension (.pongo)"), page};
    extension_->setObjectName(QStringLiteral("fieldExtension"));
    extension_->setChecked(field.extension);
    connect(extension_, &QCheckBox::toggled, this, &FieldDialog::refresh);
    column->addWidget(extension_);
    column->addStretch(1);
    return page;
}

QWidget* FieldDialog::makeObjectPage(const geo::TextField& field) {
    auto* page = new QWidget{this};
    auto* form = new QFormLayout{page};
    const auto* entity = document_.findEntity(object_);
    auto* name = new QLabel{
        entity != nullptr ? tl(tools::entityTypeName(entity->geometry)) : tl("not chosen yet"), page
    };
    name->setObjectName(QStringLiteral("fieldObject"));
    auto* pick = new QPushButton{tl("Select in the Drawing"), page};
    pick->setObjectName(QStringLiteral("fieldPick"));
    pick->setAutoDefault(false);
    connect(pick, &QPushButton::clicked, this, [this] { done(kPickObject); });
    form->addRow(tl("Object:"), name);
    form->addRow(QString{}, pick);

    const auto addCombo = [&](const QString& label, const char* objectName) {
        auto* combo = new QComboBox{page};
        combo->setObjectName(QLatin1String{objectName});
        combo->setEnabled(entity != nullptr);
        form->addRow(label, combo);
        return combo;
    };
    value_ = addCombo(tl("Value:"), "fieldValue");
    for (const auto& [valueName, value] : kValues) {
        if (entity == nullptr || model::hasFieldValue(entity->geometry, value)) {
            value_->addItem(tl(valueName), static_cast<int>(value));
        }
    }
    value_->setCurrentIndex(std::max(value_->findData(static_cast<int>(field.value)), 0));
    decimals_ = addCombo(tl("Precision:"), "fieldDecimals");
    decimals_->addItem(tl("As in the drawing units"));
    for (int places = 0; places <= model::DrawingUnits::kMostPrecision; ++places) {
        auto units = document_.units();
        units.lengthPrecision = places;
        decimals_->addItem(QString::fromStdString(model::formatLength(units, 0.0)), places);
    }
    decimals_->setCurrentIndex(field.decimals ? std::max(decimals_->findData(*field.decimals), 0) : 0);
    factor_ = addCombo(tl("Convert:"), "fieldFactor");
    fillFactors(field.factor);
    connect(value_, &QComboBox::currentIndexChanged, this, [this] {
        fillFactors(1.0);
        refresh();
    });
    connect(decimals_, &QComboBox::currentIndexChanged, this, &FieldDialog::refresh);
    connect(factor_, &QComboBox::currentIndexChanged, this, &FieldDialog::refresh);
    return page;
}

Value FieldDialog::objectValue() const {
    return static_cast<Value>(value_->currentData().toInt());
}

void FieldDialog::fillFactors(double chosen) {
    const QSignalBlocker quiet{factor_};
    factor_->clear();
    factor_->addItem(tl("No"), 1.0);
    const auto value = objectValue();
    const std::span<const Conversion> known = value == Value::Area ? std::span<const Conversion>{kAreas}
        : value == Value::Layer                                     ? std::span<const Conversion>{}
                                                                    : std::span<const Conversion>{kLengths};
    for (const auto& [name, factor] : known) {
        factor_->addItem(QString::fromUtf8(name), factor);
    }
    for (int i = 0; i < factor_->count(); ++i) {
        if (isSame(factor_->itemData(i).toDouble(), chosen)) {
            factor_->setCurrentIndex(i);
            break;
        }
    }
    const bool number = value != Value::Layer && document_.findEntity(object_) != nullptr;
    factor_->setEnabled(number);
    decimals_->setEnabled(number);
}

geo::TextField FieldDialog::field() const {
    geo::TextField out;
    out.kind = kKinds[static_cast<std::size_t>(std::max(kinds_->currentRow(), 0))].kind;
    switch (pages_->currentIndex()) {
        case ObjectPage:
            out.object = object_.value;
            out.value = objectValue();
            out.factor = factor_->currentData().toDouble();
            if (decimals_->currentIndex() > 0) {
                out.decimals = decimals_->currentData().toInt();
            }
            break;
        case DatePage: out.format = format_->currentText().toStdString(); break;
        case FilePage: out.extension = extension_->isChecked(); break;
        default: break;
    }
    return out;
}

std::string FieldDialog::letters() const {
    return model::fieldValue(document_, document_.currentSpace(), field(), &facts_).value_or(std::string{model::kEmptyField});
}

void FieldDialog::refresh() {
    if (ok_ == nullptr) {
        return; // still being made
    }
    const bool ready = pages_->currentIndex() != ObjectPage || document_.findEntity(object_) != nullptr;
    ok_->setEnabled(ready);
    sample_->setText(ready ? tl("It shows: %1").arg(QString::fromStdString(letters())) : tl("Select an object to tell about."));
}

} // namespace pongocad::ui
