#include <pongocad/ui/PlotDialog.hpp>
#include <pongocad/ui/MapObjectStore.hpp>
#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/Theme.hpp>

#include "Translated.hpp"

#include <pongocad/ui/PageSetupDialog.hpp>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPrinterInfo>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace pongocad::ui {

PlotDialog::PlotDialog(
    const core::model::Document& document, const core::model::Layout& sheet, bool ofModel, bool toPdf, QWidget* parent
)
    : QDialog{parent}, document_{document}, layout_{sheet} {
    setWindowTitle(tl("Plot — %1").arg(ofModel ? QStringLiteral("Model") : QString::fromStdString(sheet.name)));
    auto* row = new QHBoxLayout{this};
    preview_ = new QLabel{this};
    preview_->setObjectName(QStringLiteral("plotPreview"));
    preview_->setFixedSize(560, 460);
    preview_->setAlignment(Qt::AlignCenter);
    preview_->setStyleSheet(Theme::css(QStringLiteral("QLabel { background: #868a91; }")));
    row->addWidget(preview_);

    auto* column = new QVBoxLayout;
    row->addLayout(column);
    auto* form = new QFormLayout;
    column->addLayout(form);
    target_ = new QComboBox{this};
    target_->setObjectName(QStringLiteral("plotTarget"));
    target_->addItem(tl("PDF file"), QString{});
    for (const auto& name : QPrinterInfo::availablePrinterNames()) {
        target_->addItem(name, name);
    }
    if (!toPdf) {
        target_->setCurrentIndex(std::max(0, target_->findData(QPrinterInfo::defaultPrinterName())));
    }
    form->addRow(tl("Printer:"), target_);
    copies_ = new QSpinBox{this};
    copies_->setObjectName(QStringLiteral("plotCopies"));
    copies_->setRange(1, 99);
    form->addRow(tl("Copies:"), copies_);
    if (ofModel) {
        sheet_ = new SheetEditor{sheet, this};
        column->addWidget(sheet_);
        scale_ = new QComboBox{this};
        scale_->setObjectName(QStringLiteral("plotScale"));
        scale_->addItem(tl("Fit to sheet"));
        for (const double scale : document_.scales()) {
            scale_->addItem(QString::fromStdString(core::model::scaleText(scale)), scale);
        }
        auto* scaleForm = new QFormLayout;
        scaleForm->addRow(tl("Scale:"), scale_);
        column->addLayout(scaleForm);
        connect(sheet_, &SheetEditor::changed, this, &PlotDialog::refresh);
        connect(scale_, &QComboBox::currentIndexChanged, this, &PlotDialog::refresh);
    }
    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("plotSummary"));
    summary_->setWordWrap(true);
    column->addWidget(summary_);
    column->addStretch(1);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    accept_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(target_, &QComboBox::currentIndexChanged, this, &PlotDialog::refresh);
    connect(&MapServiceStore::instance(), &MapServiceStore::loaded, this, &PlotDialog::refresh);
    connect(&MapObjectStore::instance(), &MapObjectStore::loaded, this, &PlotDialog::refresh);
    column->addWidget(buttons);
    refresh();
}

PlotPage PlotDialog::page() const {
    if (sheet_ == nullptr) {
        return {layout_, std::nullopt};
    }
    const auto scale = scale_->currentData();
    return modelPage(document_, sheet_->layout(), scale.isValid() ? std::optional{scale.toDouble()} : std::nullopt);
}

QString PlotDialog::printerName() const {
    return target_->currentData().toString();
}

int PlotDialog::copies() const {
    return copies_->value();
}

void PlotDialog::refresh() {
    const bool toFile = printerName().isEmpty();
    copies_->setEnabled(!toFile);
    accept_->setText(toFile ? tl("Save PDF...") : tl("Plot"));
    accept_->setEnabled(sheet_ == nullptr || sheet_->isValid());
    if (!accept_->isEnabled()) {
        summary_->setText(tl("The margins take up the whole sheet."));
        preview_->clear();
        return;
    }

    const auto plot = page();
    QString text = tl("Sheet %1 × %2 mm").arg(plot.layout.width).arg(plot.layout.height);
    if (plot.model) {
        text += tl(", scale %1").arg(QString::fromStdString(core::model::scaleText(plot.model->scale)));
        const auto shown = plot.model->modelBox();
        const auto all = document_.computeExtents(core::model::SpaceId::model());
        const double slack = 1e-6 * std::max(shown.width(), shown.height());
        if (all.isValid() && (all.width() > shown.width() + slack || all.height() > shown.height() + slack)) {
            text += tl(". At this scale the drawing does not fit on the sheet.");
        }
    }
    summary_->setText(text);

    constexpr double kRoom = 24.0;
    const double pixelsPerMm = std::min(
        (preview_->width() - kRoom) / plot.layout.width, (preview_->height() - kRoom) / plot.layout.height
    );
    const qreal ratio = devicePixelRatioF();
    QPixmap picture{QSize{
        std::max(1, static_cast<int>(plot.layout.width * pixelsPerMm * ratio)),
        std::max(1, static_cast<int>(plot.layout.height * pixelsPerMm * ratio))
    }};
    picture.fill(Qt::white);
    {
        QPainter painter{&picture};
        paintPage(painter, document_, plot, pixelsPerMm * ratio, true);
    }
    picture.setDevicePixelRatio(ratio);
    preview_->setPixmap(picture);
}

} // namespace pongocad::ui
