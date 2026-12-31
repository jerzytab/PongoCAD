#include "PlotSearchDialog.hpp"

#include "Translated.hpp"

#include <pongocad/io/geo/PlotSearch.hpp>
#include <pongocad/ui/MapServiceStore.hpp>

#include <QByteArray>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <string_view>
#include <utility>

namespace pongocad::ui {

QString PlotSearchDialog::service() {
    return QStringLiteral("https://uldk.gugik.gov.pl/");
}

PlotSearchDialog::PlotSearchDialog(QWidget* parent, const QString& service) : QDialog{parent}, service_{service} {
    setWindowTitle(tl("Find a Plot"));
    auto* layout = new QVBoxLayout{this};
    auto* label = new QLabel{tl("District and number of the plot, e.g. Krzewina 134, or its identifier:"), this};
    layout->addWidget(label);
    auto* row = new QHBoxLayout;
    words_ = new QLineEdit{this};
    words_->setObjectName(QStringLiteral("plotWords"));
    words_->setClearButtonEnabled(true);
    label->setBuddy(words_);
    row->addWidget(words_, 1);
    find_ = new QPushButton{tl("Find"), this};
    find_->setObjectName(QStringLiteral("plotFind"));
    row->addWidget(find_);
    layout->addLayout(row);

    about_ = new QLabel{this};
    about_->setObjectName(QStringLiteral("plotAbout"));
    about_->setTextFormat(Qt::PlainText);
    about_->setWordWrap(true);
    about_->setText(tl("Plots in Poland are found by the server %1, which will see your IP address and what you look for.").arg(MapServiceStore::serverOf(service_)));
    layout->addWidget(about_);

    plots_ = new QTreeWidget{this};
    plots_->setObjectName(QStringLiteral("plotList"));
    plots_->setRootIsDecorated(false);
    plots_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    plots_->setHeaderLabels({tl("Identifier"), tl("Plot number"), tl("District"), tl("Commune"), tl("County"), tl("Voivodeship")});
    layout->addWidget(plots_, 1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    draw_ = buttons->addButton(tl("Add to the Drawing"), QDialogButtonBox::AcceptRole);
    draw_->setObjectName(QStringLiteral("plotDraw"));
    show_ = buttons->addButton(tl("Only Show the Place"), QDialogButtonBox::ActionRole);
    show_->setObjectName(QStringLiteral("plotShow"));
    layout->addWidget(buttons);

    connect(words_, &QLineEdit::textChanged, this, &PlotSearchDialog::updateButtons);
    connect(find_, &QPushButton::clicked, this, &PlotSearchDialog::find);
    connect(words_, &QLineEdit::textEdited, this, [this] { find_->setDefault(true); }); // Enter looks for the new one
    connect(plots_, &QTreeWidget::itemSelectionChanged, this, &PlotSearchDialog::updateButtons);
    connect(draw_, &QPushButton::clicked, this, [this] { draws_ = true; });
    connect(show_, &QPushButton::clicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    find_->setDefault(true);
    updateButtons();
    resize(720, 380);
}

void PlotSearchDialog::find() {
    plots_->clear();
    found_ = {};
    about_->setText(tl("Connecting to %1...").arg(MapServiceStore::serverOf(service_)));
    updateButtons();
    const auto address = io::geo::addressOfPlots(service_.toStdString(), words_->text().toStdString());
    constexpr qint64 kMost = 20'000'000;
    MapServiceStore::instance().fetch(QString::fromStdString(address), kMost, this, [this, number = ++asked_](const std::expected<QByteArray, QString>& body) {
        if (number == asked_) {
            showAnswer(body);
        }
    });
}

void PlotSearchDialog::showAnswer(const std::expected<QByteArray, QString>& body) {
    if (!body) {
        about_->setText(body.error());
        return;
    }
    const auto word = [](const QString& text) { return text.toStdString(); };
    const io::geo::PlotNames names{word(tl("Identifier")), word(tl("Plot number")), word(tl("District")), word(tl("Commune")), word(tl("County")), word(tl("Voivodeship"))};
    auto read = io::geo::readPlots({body->constData(), static_cast<std::size_t>(body->size())}, names);
    if (!read) {
        about_->setText(tl(read.error().c_str()));
        return;
    }
    found_ = std::move(*read);
    for (const auto& plot : found_.features) {
        QStringList texts;
        for (const auto& value : plot.values) {
            texts << QString::fromStdString(value);
        }
        new QTreeWidgetItem{plots_, texts};
    }
    plots_->header()->resizeSections(QHeaderView::ResizeToContents);
    about_->setText(found_.features.empty() ? tl("There is no such plot. Check the name of the district and the number.") : tl("Plots found: %1").arg(found_.features.size()));
    if (found_.features.size() == 1) {
        plots_->topLevelItem(0)->setSelected(true);
        draw_->setDefault(true);
    }
    updateButtons();
}

void PlotSearchDialog::updateButtons() {
    find_->setEnabled(!words_->text().trimmed().isEmpty());
    const bool any = !plots_->selectedItems().isEmpty();
    draw_->setEnabled(any);
    show_->setEnabled(any);
}

io::geo::FeatureSet PlotSearchDialog::chosen() const {
    auto out = found_;
    out.features.clear();
    for (auto* item : plots_->selectedItems()) {
        out.features.push_back(found_.features[static_cast<std::size_t>(plots_->indexOfTopLevelItem(item))]);
    }
    return out;
}

} // namespace pongocad::ui
