#include <microcad/ui/ProjectDialog.hpp>

#include "ColorCombo.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

namespace microcad::ui {

namespace {

constexpr QSize kSample{420, 150};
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
    background_ = new ColorCombo{QStringLiteral("projectBackground"), QStringLiteral("Domyślny programu")};
    background_->addBackgrounds();
    grid_ = new ColorCombo{QStringLiteral("projectGrid"), QStringLiteral("Dobrany do tła")};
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

    background_->choose(project.background);
    grid_->choose(project.grid);
    for (auto* combo : {background_, grid_}) {
        combo->ask = [this](const QColor& now) { return askColor(now); };
        combo->changed = [this] { refresh(); };
        combo->suggested = [this, combo] {
            const auto shown = CanvasColors::of({.background = background_->color()}, defaults_);
            return combo == grid_ ? shown.gridMajor : shown.background;
        };
    }
    refresh();
}

void ProjectDialog::refresh() {
    sample_->setPixmap(canvasSample(CanvasColors::of(project(), defaults_), kSample, devicePixelRatioF()));
    remember_->setEnabled(background_->color().has_value());
}

core::model::ProjectSettings ProjectDialog::project() const {
    return {
        title_->text().trimmed().toStdString(), author_->text().trimmed().toStdString(),
        notes_->toPlainText().trimmed().toStdString(), background_->color(), grid_->color()
    };
}

std::optional<DefaultCanvasColors> ProjectDialog::newDefaults() const {
    if (!remember_->isEnabled() || !remember_->isChecked()) {
        return std::nullopt;
    }
    return DefaultCanvasColors{background_->color(), grid_->color()};
}

} // namespace microcad::ui
