#include <microcad/ui/MakeBlockDialog.hpp>

#include <microcad/core/model/References.hpp>

#include <microcad/tools/QuickSelect.hpp>
#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/QuickSelectDialog.hpp>

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace {

namespace model = core::model;
using Objects = core::commands::BlockRequest::Objects;

constexpr QSize kPictureSize{72, 72};
/// More objects than this are not worth the wait for so small a picture.
constexpr std::size_t kMostPictured = 20'000;

QCheckBox* makeCheck(const QString& text, const char* name, bool checked) {
    auto* check = new QCheckBox{text};
    check->setObjectName(QString::fromLatin1(name));
    check->setChecked(checked);
    return check;
}

QPushButton* makeButton(const QString& text, const char* name, CadIconId icon) {
    auto* button = new QPushButton{CadIcons::icon(icon), text};
    button->setObjectName(QString::fromLatin1(name));
    button->setAutoDefault(false);
    return button;
}

} // namespace

MakeBlockDialog::MakeBlockDialog(
    const model::Document& document, BlockForm form, Preview preview, bool inBlockEditor, QWidget* parent
)
    : QDialog{parent}, document_{document}, form_{std::move(form)}, preview_{std::move(preview)} {
    setWindowTitle(QStringLiteral("Definicja bloku"));
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    auto* naming = new QVBoxLayout;
    auto* label = new QLabel{QStringLiteral("&Nazwa:"), this};
    name_ = new QComboBox{this};
    name_->setObjectName(QStringLiteral("blockName"));
    name_->setEditable(true);
    name_->setInsertPolicy(QComboBox::NoInsert);
    name_->setMinimumWidth(320);
    for (const auto& block : document_.blocks()) {
        if (!block->name.starts_with('*') && !core::model::isReference(*block)) {
            name_->addItem(QString::fromStdString(block->name));
        }
    }
    name_->model()->sort(0);
    name_->setCurrentIndex(-1);
    name_->setEditText(QString::fromStdString(form_.request.name));
    label->setBuddy(name_);
    naming->addWidget(label);
    naming->addWidget(name_);
    naming->addStretch(1);
    top->addLayout(naming, 1);
    picture_ = new QLabel{this};
    picture_->setObjectName(QStringLiteral("blockPicture"));
    picture_->setFixedSize(kPictureSize);
    top->addWidget(picture_);
    layout->addLayout(top);

    auto* grid = new QGridLayout;
    grid->addWidget(basePart(), 0, 0);
    grid->addWidget(objectsPart(), 0, 1);
    grid->addWidget(behaviourPart(), 0, 2);
    grid->addWidget(settingsPart(), 1, 0);
    grid->addWidget(descriptionPart(), 1, 1, 1, 2);
    layout->addLayout(grid);
    showTraits(form_.request.traits);

    openEditor_ = makeCheck(QStringLiteral("Otwórz w &edytorze bloku"), "blockOpenEditor", form_.openEditor && !inBlockEditor);
    openEditor_->setEnabled(!inBlockEditor);
    layout->addWidget(openEditor_);

    auto* bottom = new QHBoxLayout;
    problem_ = new QLabel{this};
    problem_->setObjectName(QStringLiteral("blockProblem"));
    problem_->setWordWrap(true);
    bottom->addWidget(problem_, 1);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &MakeBlockDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    bottom->addWidget(buttons);
    layout->addLayout(bottom);

    connect(name_, &QComboBox::editTextChanged, this, [this] {
        refresh();
        if (form_.request.objects.empty()) {
            refreshPreview(); // of the block with that name
        }
    });
    // One chosen from the list is to be changed, so it starts from what it is now.
    connect(name_, &QComboBox::textActivated, this, [this](const QString& name) {
        if (const auto block = document_.findBlock(name.toStdString())) {
            showTraits(block->traits);
        }
    });
    objectsChanged();
    name_->setFocus();
}

QWidget* MakeBlockDialog::basePart() {
    auto* group = new QGroupBox{QStringLiteral("Punkt bazowy"), this};
    auto* column = new QVBoxLayout{group};
    pickBase_ = makeCheck(QStringLiteral("Określ na ekranie"), "blockPickBase", form_.pickBase);
    pickBase_->setToolTip(QStringLiteral("Po naciśnięciu OK program zapyta o punkt na rysunku"));
    column->addWidget(pickBase_);
    pickPoint_ = makeButton(QStringLiteral("&Wskaż punkt"), "blockPickPoint", CadIconId::PointStyle);
    column->addWidget(pickPoint_);
    auto* fields = new QGridLayout;
    const auto addField = [&](int row, const QString& text, const char* name, double& value) {
        auto* box = new QDoubleSpinBox{group};
        box->setObjectName(QString::fromLatin1(name));
        box->setDecimals(4);
        box->setRange(-1e12, 1e12);
        box->setMinimumWidth(130);
        box->setValue(value);
        // A picked point keeps the digits that the field does not show.
        connect(box, &QDoubleSpinBox::valueChanged, this, [&value](double v) { value = v; });
        fields->addWidget(new QLabel{text, group}, row, 0);
        fields->addWidget(box, row, 1);
        return box;
    };
    x_ = addField(0, QStringLiteral("X:"), "blockBaseX", form_.request.base.x);
    y_ = addField(1, QStringLiteral("Y:"), "blockBaseY", form_.request.base.y);
    column->addLayout(fields);
    column->addStretch(1);
    connect(pickBase_, &QCheckBox::toggled, this, &MakeBlockDialog::refresh);
    connect(pickPoint_, &QPushButton::clicked, this, [this] { done(kPickPoint); });
    return group;
}

QWidget* MakeBlockDialog::objectsPart() {
    auto* group = new QGroupBox{QStringLiteral("Obiekty"), this};
    auto* column = new QVBoxLayout{group};
    pickObjects_ = makeCheck(QStringLiteral("Określ na ekranie"), "blockPickObjects", form_.pickObjects);
    pickObjects_->setToolTip(QStringLiteral("Po naciśnięciu OK program poprosi o wybranie obiektów"));
    column->addWidget(pickObjects_);
    auto* row = new QHBoxLayout;
    chooseObjects_ = makeButton(QStringLiteral("Wy&bierz obiekty"), "blockChooseObjects", CadIconId::SelectAll);
    quickSelect_ = makeButton({}, "blockQuickSelect", CadIconId::QuickSelect);
    quickSelect_->setToolTip(QStringLiteral("Szybki wybór"));
    row->addWidget(chooseObjects_, 1);
    row->addWidget(quickSelect_);
    column->addLayout(row);
    afterwards_ = new QButtonGroup{this};
    for (const auto& [text, name, value, tip] : {
             std::tuple{"&Zapamiętaj", "blockKeep", Objects::Keep, "Obiekty zostają na rysunku takie, jakie są"},
             std::tuple{"&Przekształć na blok", "blockConvert", Objects::Convert, "W miejscu obiektów pojawi się wstawienie bloku"},
             std::tuple{"&Usuń", "blockDelete", Objects::Delete, "Obiekty znikają z rysunku, zostaje sama definicja bloku"},
         }) {
        auto* radio = new QRadioButton{QString::fromUtf8(text), group};
        radio->setObjectName(QString::fromLatin1(name));
        radio->setToolTip(QString::fromUtf8(tip));
        radio->setChecked(form_.request.afterwards == value);
        afterwards_->addButton(radio, static_cast<int>(value));
        column->addWidget(radio);
    }
    count_ = new QLabel{group};
    count_->setObjectName(QStringLiteral("blockObjectCount"));
    column->addWidget(count_);
    column->addStretch(1);
    connect(pickObjects_, &QCheckBox::toggled, this, &MakeBlockDialog::refresh);
    connect(chooseObjects_, &QPushButton::clicked, this, [this] { done(kPickObjects); });
    connect(quickSelect_, &QPushButton::clicked, this, &MakeBlockDialog::quickSelect);
    return group;
}

QWidget* MakeBlockDialog::behaviourPart() {
    auto* group = new QGroupBox{QStringLiteral("Zachowanie"), this};
    auto* column = new QVBoxLayout{group};
    uniform_ = makeCheck(QStringLiteral("&Skaluj proporcjonalnie"), "blockUniform", false);
    uniform_->setToolTip(QStringLiteral("Wstawienia mają zawsze tę samą skalę X i Y"));
    explodable_ = makeCheck(QStringLiteral("Pozwól &rozbić"), "blockExplodable", true);
    explodable_->setToolTip(QStringLiteral("Bez tego ROZBIJ zostawia wstawienia w całości"));
    column->addWidget(uniform_);
    column->addWidget(explodable_);
    column->addStretch(1);
    return group;
}

QWidget* MakeBlockDialog::settingsPart() {
    auto* group = new QGroupBox{QStringLiteral("Ustawienia"), this};
    auto* column = new QVBoxLayout{group};
    auto* label = new QLabel{QStringLiteral("&Jednostki bloku:"), group};
    unit_ = new QComboBox{group};
    unit_->setObjectName(QStringLiteral("blockUnit"));
    unit_->setToolTip(QStringLiteral("WSTAW przelicza rozmiar bloku na jednostki rysunku (JEDN)"));
    int index = 0;
    for (const auto& unit : model::insertUnits()) {
        unit_->addItem(QString::fromUtf8(unit.name), index++);
    }
    label->setBuddy(unit_);
    column->addWidget(label);
    column->addWidget(unit_);
    column->addStretch(1);
    return group;
}

QWidget* MakeBlockDialog::descriptionPart() {
    auto* group = new QGroupBox{QStringLiteral("Opis"), this};
    auto* column = new QVBoxLayout{group};
    description_ = new QPlainTextEdit{group};
    description_->setObjectName(QStringLiteral("blockDescription"));
    description_->setTabChangesFocus(true);
    description_->setFixedHeight(80);
    column->addWidget(description_);
    return group;
}

void MakeBlockDialog::showTraits(const model::BlockTraits& traits) {
    uniform_->setChecked(traits.uniformScale);
    explodable_->setChecked(traits.explodable);
    unit_->setCurrentIndex(std::max(0, unit_->findData(traits.insertUnit)));
    description_->setPlainText(QString::fromStdString(traits.description));
}

BlockForm MakeBlockDialog::form() const {
    auto out = form_;
    out.pickBase = pickBase_->isChecked();
    out.pickObjects = pickObjects_->isChecked();
    out.openEditor = openEditor_->isChecked();
    out.request.name = name_->currentText().trimmed().toStdString();
    out.request.afterwards = static_cast<Objects>(afterwards_->checkedId());
    out.request.traits = {
        .description = description_->toPlainText().trimmed().toStdString(),
        .insertUnit = unit_->currentData().toInt(),
        .uniformScale = uniform_->isChecked(),
        .explodable = explodable_->isChecked(),
    };
    return out;
}

void MakeBlockDialog::accept() {
    const auto wanted = form();
    if (!wanted.pickObjects) {
        if (const auto change = core::commands::makeBlockCommand(document_, wanted.request); !change) {
            problem_->setText(QString::fromStdString(change.error()));
            return;
        }
    }
    if (const auto existing = document_.findBlock(wanted.request.name)) {
        const auto answer = QMessageBox::question(
            this, windowTitle(),
            QStringLiteral("Blok „%1” już istnieje. Zmienić go we wszystkich miejscach, w których jest wstawiony?")
                .arg(QString::fromStdString(existing->name)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No
        );
        if (answer != QMessageBox::Yes) {
            return;
        }
    }
    QDialog::accept();
}

void MakeBlockDialog::quickSelect() {
    QuickSelectDialog dialog{document_, !form_.request.objects.empty(), this};
    if (dialog.exec() == QDialog::Accepted) {
        form_.request.objects = tools::quickSelect(document_, dialog.query(), form_.request.objects);
        objectsChanged();
    }
}

void MakeBlockDialog::objectsChanged() {
    const auto given = form_.request.objects.size();
    form_.request.objects = core::commands::blockableObjects(document_, form_.request.objects);
    const auto count = form_.request.objects.size();
    auto text = count == 0 ? QStringLiteral("Nie wybrano obiektów") : QStringLiteral("Wybrano obiektów: %1").arg(count);
    if (count < given) {
        text += QStringLiteral("\n(bez rzutni)");
    }
    count_->setText(text);
    refresh();
    refreshPreview();
}

void MakeBlockDialog::refresh() {
    const bool pointLater = pickBase_->isChecked();
    pickPoint_->setEnabled(!pointLater);
    x_->setEnabled(!pointLater);
    y_->setEnabled(!pointLater);
    const bool objectsLater = pickObjects_->isChecked();
    chooseObjects_->setEnabled(!objectsLater);
    quickSelect_->setEnabled(!objectsLater);

    const auto name = name_->currentText().trimmed().toStdString();
    QString problem;
    if (name.empty()) {
        problem = QStringLiteral("Podaj nazwę bloku.");
    } else if (!model::isValidBlockName(name)) {
        problem = QStringLiteral("Nazwa nie może zawierać znaków < > / \\ \" : ; ? * | , = `");
    } else if (!objectsLater && form_.request.objects.empty()) {
        problem = QStringLiteral("Wybierz obiekty, z których ma powstać blok.");
    }
    problem_->setText(problem);
    ok_->setEnabled(problem.isEmpty());
}

void MakeBlockDialog::refreshPreview() {
    model::BlockPtr block;
    const auto& objects = form_.request.objects;
    if (objects.empty()) {
        block = document_.findBlock(name_->currentText().trimmed().toStdString());
    } else if (objects.size() <= kMostPictured) {
        std::vector<model::Entity> entities;
        for (const auto id : objects) {
            entities.push_back(*document_.findEntity(id));
        }
        block = model::makeBlock({}, {}, std::move(entities));
    }
    picture_->setPixmap(preview_(block, kPictureSize));
}

} // namespace microcad::ui
