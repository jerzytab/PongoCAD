#include <microcad/ui/ProjectDialog.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/Theme.hpp>

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

namespace microcad::ui {

namespace {

namespace geo = core::geometry;

constexpr QSize kSample{420, 150};
const QString kOther = QStringLiteral("other"); ///< data of "Inny kolor…"

std::optional<geo::Rgb> colorOf(const QComboBox* combo) {
    const auto color = combo->currentData().value<QColor>();
    return color.isValid() ? std::optional{toRgb(color)} : std::nullopt;
}

void addColor(QComboBox* combo, int index, const QString& name, const QColor& color) {
    combo->insertItem(index, CadIcons::colorSwatchIcon(color), name, color);
}

/// Adds the colour if the list does not have it.
void choose(QComboBox* combo, const QColor& color) {
    int index = combo->findData(color);
    if (index < 0) {
        index = combo->count() - 1; // before "Inny kolor…"
        addColor(combo, index, QStringLiteral("%1, %2, %3").arg(color.red()).arg(color.green()).arg(color.blue()), color);
    }
    combo->setCurrentIndex(index);
}

} // namespace

ProjectDialog::ProjectDialog(
    const core::model::ProjectSettings& project, const DefaultCanvasColors& defaults, const Facts& facts, QWidget* parent
)
    : QDialog{parent}, defaults_{defaults} {
    setWindowTitle(QStringLiteral("Właściwości projektu"));
    askColor = [this](const QColor& now) { return QColorDialog::getColor(now, this, QStringLiteral("Wybierz kolor")); };
    auto* layout = new QVBoxLayout{this};
    auto* tabs = new QTabWidget{this};
    layout->addWidget(tabs);

    auto* look = new QWidget;
    auto* lookLayout = new QVBoxLayout{look};
    auto* colors = new QFormLayout;
    background_ = new QComboBox;
    background_->setObjectName(QStringLiteral("projectBackground"));
    background_->addItem(QStringLiteral("Domyślny programu"));
    for (const auto& [name, color] : {
             std::pair{"Ciemny MicroCAD", CadPalette::kCanvasBg}, std::pair{"Czarny", QColor{0, 0, 0}},
             std::pair{"Granatowoszary", QColor{0x21, 0x28, 0x30}}, std::pair{"Szary", QColor{0x5a, 0x5d, 0x63}},
             std::pair{"Jasnoszary", QColor{0xe4, 0xe6, 0xea}}, std::pair{"Kremowy", QColor{0xfb, 0xf6, 0xe6}},
             std::pair{"Biały", QColor{0xff, 0xff, 0xff}},
         }) {
        addColor(background_, background_->count(), QString::fromUtf8(name), color);
    }
    grid_ = new QComboBox;
    grid_->setObjectName(QStringLiteral("projectGrid"));
    grid_->addItem(QStringLiteral("Dobrany do tła"));
    colors->addRow(QStringLiteral("Kolor &tła:"), background_);
    colors->addRow(QStringLiteral("Kolor &siatki:"), grid_);
    lookLayout->addLayout(colors);
    sample_ = new QLabel;
    sample_->setObjectName(QStringLiteral("projectSample"));
    sample_->setFixedSize(kSample);
    lookLayout->addWidget(sample_, 0, Qt::AlignHCenter);
    remember_ = new QCheckBox{QStringLiteral("Użyj tych kolorów też w rysunkach bez własnych kolorów")};
    remember_->setObjectName(QStringLiteral("projectRemember"));
    remember_->setToolTip(QStringLiteral("Zmienia kolory domyślne programu, także dla nowych rysunków"));
    lookLayout->addWidget(remember_);
    auto* hint = new QLabel{QStringLiteral("Na jasnym tle białe linie są pokazywane na czarno. Arkusz i wydruk się nie zmieniają.")};
    hint->setWordWrap(true);
    lookLayout->addWidget(hint);
    lookLayout->addStretch(1);
    tabs->addTab(look, QStringLiteral("Wygląd"));

    auto* about = new QWidget;
    auto* form = new QFormLayout{about};
    title_ = new QLineEdit{QString::fromStdString(project.title)};
    title_->setObjectName(QStringLiteral("projectTitle"));
    author_ = new QLineEdit{QString::fromStdString(project.author)};
    author_->setObjectName(QStringLiteral("projectAuthor"));
    notes_ = new QPlainTextEdit{QString::fromStdString(project.notes)};
    notes_->setObjectName(QStringLiteral("projectNotes"));
    notes_->setTabChangesFocus(true);
    notes_->setFixedHeight(76);
    form->addRow(QStringLiteral("&Nazwa projektu:"), title_);
    form->addRow(QStringLiteral("&Autor:"), author_);
    form->addRow(QStringLiteral("&Uwagi:"), notes_);
    for (const auto& [name, value] : facts) {
        auto* text = new QLabel{value};
        text->setTextFormat(Qt::PlainText);
        text->setWordWrap(true);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(name, text);
    }
    tabs->addTab(about, QStringLiteral("Informacje"));

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    setUpColors(background_, project.background);
    setUpColors(grid_, project.grid);
    refresh();
}

void ProjectDialog::setUpColors(QComboBox* combo, const std::optional<geo::Rgb>& now) {
    combo->addItem(QStringLiteral("Inny kolor..."), kOther);
    if (now) {
        choose(combo, toQColor(*now));
    }
    connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, last = combo->currentIndex()](int index) mutable {
        if (combo->itemData(index) == kOther) {
            const auto shown = CanvasColors::of({.background = colorOf(background_)}, defaults_);
            const QColor before = combo->itemData(last).value<QColor>();
            const QColor chosen = askColor(before.isValid() ? before : combo == grid_ ? shown.gridMajor : shown.background);
            {
                const QSignalBlocker quiet{combo};
                combo->setCurrentIndex(last);
            }
            if (chosen.isValid()) {
                choose(combo, chosen); // comes here again
            }
            return;
        }
        last = index;
        refresh();
    });
}

void ProjectDialog::refresh() {
    sample_->setPixmap(canvasSample(CanvasColors::of(project(), defaults_), kSample, devicePixelRatioF()));
    remember_->setEnabled(colorOf(background_).has_value());
}

core::model::ProjectSettings ProjectDialog::project() const {
    return {
        title_->text().trimmed().toStdString(), author_->text().trimmed().toStdString(),
        notes_->toPlainText().trimmed().toStdString(), colorOf(background_), colorOf(grid_)
    };
}

std::optional<DefaultCanvasColors> ProjectDialog::newDefaults() const {
    if (!remember_->isEnabled() || !remember_->isChecked()) {
        return std::nullopt;
    }
    return DefaultCanvasColors{colorOf(background_), colorOf(grid_)};
}

} // namespace microcad::ui
