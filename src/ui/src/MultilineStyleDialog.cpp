#include <microcad/ui/MultilineStyleDialog.hpp>

#include "ColorCombo.hpp"
#include "LineStyleWidgets.hpp"
#include "MultilinePicture.hpp"
#include "StyleBar.hpp"
#include "Translated.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <optional>
#include <span>
#include <utility>

namespace microcad::ui {

using core::model::ColorRgb;
using core::model::MultilineCap;
using core::model::MultilineElement;
using core::model::MultilineStyle;

namespace {

enum Column { kOffset, kColor, kLinetype, kColumns };

std::optional<core::geometry::Rgb> rgbOf(const ColorRgb& color) {
    return color.byLayer ? std::nullopt : std::optional{core::geometry::Rgb{color.r, color.g, color.b}};
}

ColorRgb colorOf(const std::optional<core::geometry::Rgb>& rgb) {
    return rgb ? ColorRgb{rgb->r, rgb->g, rgb->b} : ColorRgb::fromByLayer();
}

/// A bent piece, so that the ends and the joints are seen.
class Preview final : public QWidget {
public:
    Preview(std::function<const MultilineStyle&()> style, QWidget* parent) : QWidget{parent}, style_{std::move(style)} {
        setObjectName(QStringLiteral("multilineStylePreview"));
        setMinimumSize(360, 110);
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().base());
        core::model::Multiline line;
        line.style = style_();
        const double width = std::max(line.width(), 1e-6);
        line.points = {{0.0, 0.0}, {5.0 * width, 0.0}, {8.0 * width, 1.5 * width}, {12.0 * width, 1.5 * width}};
        drawMultilines(
            painter, std::span{&line, 1}, line.boundingBox(), QRectF{rect()}.adjusted(16.0, 12.0, -16.0, -12.0),
            palette().color(QPalette::Text)
        );
    }

private:
    std::function<const MultilineStyle&()> style_;
};

} // namespace

template <typename Change>
void MultilineStyleDialog::edited(Change change) {
    if (!filling_) {
        change(shown());
        preview_->update();
    }
}

MultilineStyleDialog::MultilineStyleDialog(const core::model::Document& document, QWidget* parent, StyleNames names)
    : QDialog{parent}
    , document_{document}
    , edit_{
          document.multilineStyles(), [&](const std::string& name) { return document.isMultilineStyleUsed(name); }, names,
          QStringLiteral("Standard")
      } {
    setWindowTitle(tl("Multiline Styles"));
    auto* layout = new QVBoxLayout{this};
    bar_ = new StyleBar{
        QStringLiteral("multilineStyle"), tl("multiline"),
        {.show =
             [this](int index) {
                 edit_.show(static_cast<std::size_t>(index));
                 showStyle();
             },
         .add = [this](const QString& name) { return addStyle(name); },
         .rename = [this](const QString& name) { return renameStyle(name); },
         .remove = [this] { return removeStyle(); }},
        this
    };
    layout->addWidget(bar_);

    auto* top = new QFormLayout;
    description_ = new QLineEdit{this};
    description_->setObjectName(QStringLiteral("multilineDescription"));
    description_->setMaxLength(255);
    connect(description_, &QLineEdit::textEdited, this, [this](const QString& text) {
        edited([&](MultilineStyle& style) { style.description = text.toStdString(); });
    });
    top->addRow(tl("Description:"), description_);
    layout->addLayout(top);
    layout->addWidget(makeElements(), 1);
    layout->addWidget(makeCaps());

    auto* rest = new QFormLayout;
    fill_ = new ColorCombo{QStringLiteral("multilineFill"), tl("None"), this};
    fill_->changed = [this] {
        edited([&](MultilineStyle& style) {
            const auto rgb = fill_->color();
            style.fill = rgb ? std::optional{colorOf(rgb)} : std::nullopt;
        });
    };
    rest->addRow(tl("Fill:"), fill_);
    joints_ = new QCheckBox{tl("Show lines at the vertices"), this};
    joints_->setObjectName(QStringLiteral("multilineJoints"));
    connect(joints_, &QCheckBox::toggled, this, [this](bool on) { edited([on](MultilineStyle& style) { style.joints = on; }); });
    rest->addRow(QString{}, joints_);
    layout->addLayout(rest);

    preview_ = new Preview{[this]() -> const MultilineStyle& { return shown(); }, this};
    layout->addWidget(preview_);
    layout->addWidget(new QLabel{tl("The change affects all multilines of this style.\nThe selected style becomes current."), this});

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    refreshed(true);
}

QWidget* MultilineStyleDialog::makeElements() {
    auto* group = new QGroupBox{tl("Lines"), this};
    auto* layout = new QVBoxLayout{group};
    elements_ = new QTableWidget{0, kColumns, group};
    elements_->setObjectName(QStringLiteral("multilineElements"));
    elements_->setHorizontalHeaderLabels({tl("Line offset"), tl("Color"), tl("Linetype")});
    elements_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    elements_->verticalHeader()->hide();
    elements_->setSelectionBehavior(QAbstractItemView::SelectRows);
    elements_->setSelectionMode(QAbstractItemView::SingleSelection);
    elements_->setMinimumSize(520, 150); // the name of a linetype fits beside its picture
    layout->addWidget(elements_);
    auto* row = new QHBoxLayout;
    add_ = new QPushButton{tl("Add Line"), group};
    add_->setObjectName(QStringLiteral("multilineAddElement"));
    connect(add_, &QPushButton::clicked, this, &MultilineStyleDialog::addElement);
    remove_ = new QPushButton{tl("Remove Line"), group};
    remove_->setObjectName(QStringLiteral("multilineRemoveElement"));
    connect(remove_, &QPushButton::clicked, this, &MultilineStyleDialog::removeElement);
    row->addWidget(add_);
    row->addWidget(remove_);
    row->addStretch(1);
    layout->addLayout(row);
    return group;
}

QWidget* MultilineStyleDialog::makeCaps() {
    auto* group = new QGroupBox{tl("Ends"), this};
    auto* grid = new QGridLayout{group};
    int column = 0;
    for (const auto& name : {tl("Line"), tl("Outer arc"), tl("Inner arcs"), tl("Angle")}) {
        grid->addWidget(new QLabel{name, group}, 0, ++column);
    }
    const auto addEnd = [&](int row, const QString& title, const QString& objectName, CapBoxes& boxes, MultilineCap MultilineStyle::*cap) {
        grid->addWidget(new QLabel{title, group}, row, 0);
        int at = 0;
        const auto addBox = [&](const char* name, bool MultilineCap::*flag) {
            auto* box = new QCheckBox{group};
            box->setObjectName(objectName + QLatin1String{name});
            connect(box, &QCheckBox::toggled, this, [this, cap, flag](bool on) {
                edited([&](MultilineStyle& style) { style.*cap.*flag = on; });
            });
            grid->addWidget(box, row, ++at);
            return box;
        };
        boxes.line = addBox("Line", &MultilineCap::line);
        boxes.outerArc = addBox("OuterArc", &MultilineCap::outerArc);
        boxes.innerArcs = addBox("InnerArcs", &MultilineCap::innerArcs);
        boxes.angle = new QDoubleSpinBox{group};
        boxes.angle->setObjectName(objectName + QLatin1String{"Angle"});
        boxes.angle->setRange(MultilineCap::kLeastAngle, MultilineCap::kMostAngle);
        boxes.angle->setSuffix(QStringLiteral("°"));
        connect(boxes.angle, &QDoubleSpinBox::valueChanged, this, [this, cap](double value) {
            edited([&](MultilineStyle& style) { (style.*cap).angle = value; });
        });
        grid->addWidget(boxes.angle, row, ++at);
    };
    addEnd(1, tl("Start:"), QStringLiteral("multilineStart"), start_, &MultilineStyle::start);
    addEnd(2, tl("End:"), QStringLiteral("multilineEnd"), end_, &MultilineStyle::end);
    return group;
}

void MultilineStyleDialog::showElements() {
    const bool before = std::exchange(filling_, true);
    const auto& style = shown();
    elements_->setRowCount(0);
    elements_->setRowCount(static_cast<int>(style.elements.size()));
    for (std::size_t i = 0; i < style.elements.size(); ++i) {
        const int row = static_cast<int>(i);
        const auto& element = style.elements[i];
        auto* offset = new QDoubleSpinBox{elements_};
        offset->setObjectName(QStringLiteral("multilineOffset%1").arg(row));
        offset->setDecimals(4);
        offset->setRange(-1'000'000.0, 1'000'000.0);
        offset->setSingleStep(0.1);
        offset->setValue(element.offset);
        connect(offset, &QDoubleSpinBox::valueChanged, this, [this, i](double value) {
            edited([&](MultilineStyle& changed) { changed.elements[i].offset = value; });
        });
        elements_->setCellWidget(row, kOffset, offset);

        auto* color = new ColorCombo{QStringLiteral("multilineColor%1").arg(row), tl("ByLayer"), elements_};
        color->choose(rgbOf(element.color));
        color->changed = [this, i, color] {
            edited([&](MultilineStyle& changed) { changed.elements[i].color = colorOf(color->color()); });
        };
        elements_->setCellWidget(row, kColor, color);

        auto* linetype = new QComboBox{elements_};
        linetype->setObjectName(QStringLiteral("multilineLinetype%1").arg(row));
        fillLinetypeCombo(linetype, document_);
        selectLinetype(linetype, element.linetype);
        connect(linetype, &QComboBox::activated, this, [this, i, linetype](int index) {
            if (linetype->itemData(index).isValid()) {
                edited([&](MultilineStyle& changed) { changed.elements[i].linetype = linetypeOfItem(linetype, index); });
            }
        });
        elements_->setCellWidget(row, kLinetype, linetype);
    }
    elements_->resizeRowsToContents();
    add_->setEnabled(style.elements.size() < MultilineStyle::kMostElements);
    remove_->setEnabled(style.elements.size() > 1);
    filling_ = before;
}

void MultilineStyleDialog::addElement() {
    auto& elements = shown().elements;
    if (elements.size() < MultilineStyle::kMostElements) {
        elements.push_back(MultilineElement{});
        showElements();
        elements_->selectRow(elements_->rowCount() - 1);
        preview_->update();
    }
}

void MultilineStyleDialog::removeElement() {
    auto& elements = shown().elements;
    if (elements.size() <= 1) {
        return;
    }
    const int row = elements_->currentRow() >= 0 ? elements_->currentRow() : elements_->rowCount() - 1;
    elements.erase(elements.begin() + row);
    showElements();
    preview_->update();
}

bool MultilineStyleDialog::refreshed(bool done) {
    if (done) {
        bar_->setStyles(edit_.names(), static_cast<int>(edit_.table().current));
        showStyle();
    }
    return done;
}

void MultilineStyleDialog::showStyle() {
    bar_->setObstacles(edit_.whyNotRename(), edit_.whyNotRemove());
    // Boxes round what they show; only what the user edits is stored back.
    filling_ = true;
    const auto& style = shown();
    description_->setText(QString::fromStdString(style.description));
    showElements();
    for (const auto& [boxes, cap] : {std::pair{&start_, &style.start}, std::pair{&end_, &style.end}}) {
        boxes->line->setChecked(cap->line);
        boxes->outerArc->setChecked(cap->outerArc);
        boxes->innerArcs->setChecked(cap->innerArcs);
        boxes->angle->setValue(cap->angle);
    }
    fill_->choose(style.fill ? std::optional{core::geometry::Rgb{style.fill->r, style.fill->g, style.fill->b}} : std::nullopt);
    joints_->setChecked(style.joints);
    filling_ = false;
    preview_->update();
}

bool MultilineStyleDialog::addStyle(const QString& name) {
    return refreshed(edit_.add(name));
}

bool MultilineStyleDialog::renameStyle(const QString& name) {
    return refreshed(edit_.rename(name));
}

bool MultilineStyleDialog::removeStyle() {
    return refreshed(edit_.remove());
}

} // namespace microcad::ui
