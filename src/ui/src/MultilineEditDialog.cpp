#include <pongocad/ui/MultilineEditDialog.hpp>

#include "MultilinePicture.hpp"
#include "Translated.hpp"

#include <pongocad/core/model/MultilineEdit.hpp>

#include <QDialogButtonBox>
#include <QGridLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <array>
#include <optional>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
using model::MultilineJoint;
using tools::MultilineEdit;

namespace {

constexpr double kSide = 40.0; ///< of the pictures, in drawing units
constexpr QColor kMark{0xe8, 0xa3, 0x3d};

struct Picture {
    std::vector<model::Multiline> lines;
    std::vector<geo::Vec2> marks{}; ///< vertices and ends of gaps
};

model::Multiline through(std::vector<geo::Vec2> points) {
    model::Multiline out;
    out.points = std::move(points);
    out.scale = 12.0;
    out.align = model::MultilineAlign::Zero;
    out.style.elements = {{0.5}, {0.0}, {-0.5}};
    return out;
}

/// Made by the same functions as the real thing.
Picture joinedPicture(MultilineJoint joint) {
    const bool corner = joint == MultilineJoint::Corner;
    const auto level = through({{2.0, corner ? 28.0 : 20.0}, {kSide - 2.0, corner ? 28.0 : 20.0}});
    const auto upright = through({{corner ? 28.0 : 20.0, 2.0}, {corner ? 28.0 : 20.0, kSide - 2.0}});
    const bool cross = model::isCross(joint);
    const auto& first = cross || corner ? level : upright;
    const auto& second = cross || corner ? upright : level;
    const auto both = model::joined(first, first.points.front(), second, second.points.front(), joint);
    return both ? Picture{{both->first, both->second}} : Picture{{first, second}};
}

Picture pictureOf(MultilineEdit edit) {
    const auto straight = through({{2.0, 20.0}, {kSide - 2.0, 20.0}});
    const geo::Vec2 from{13.0, 26.0};
    const geo::Vec2 to{27.0, 26.0};
    switch (edit) {
        case MultilineEdit::ClosedCross: return joinedPicture(MultilineJoint::ClosedCross);
        case MultilineEdit::OpenCross: return joinedPicture(MultilineJoint::OpenCross);
        case MultilineEdit::MergedCross: return joinedPicture(MultilineJoint::MergedCross);
        case MultilineEdit::ClosedTee: return joinedPicture(MultilineJoint::ClosedTee);
        case MultilineEdit::OpenTee: return joinedPicture(MultilineJoint::OpenTee);
        case MultilineEdit::MergedTee: return joinedPicture(MultilineJoint::MergedTee);
        case MultilineEdit::Corner: return joinedPicture(MultilineJoint::Corner);
        case MultilineEdit::CutOne: return {{model::cutBetween(straight, from, to, false)}};
        case MultilineEdit::CutAll: return {{model::cutBetween(straight, from, to, true)}};
        case MultilineEdit::Weld: return {{straight}, {{13.0, 20.0}, {27.0, 20.0}}};
        case MultilineEdit::AddVertex: return {{through({{2.0, 12.0}, {20.0, 28.0}, {kSide - 2.0, 12.0}})}, {{20.0, 28.0}}};
        case MultilineEdit::DeleteVertex: break;
    }
    return {{straight}, {{20.0, 20.0}}};
}

QIcon iconOf(MultilineEdit edit, const QSize& size, qreal ratio, const QColor& color) {
    QPixmap image{size * ratio};
    image.setDevicePixelRatio(ratio);
    image.fill(Qt::transparent);
    QPainter painter{&image};
    painter.setRenderHint(QPainter::Antialiasing);
    const auto picture = pictureOf(edit);
    const QRectF area{QPointF{}, QSizeF{size}};
    drawMultilines(painter, picture.lines, {{0.0, 0.0}, {kSide, kSide}}, area, color);
    painter.setPen(QPen{kMark, 1.6});
    const double unit = area.width() / kSide;
    for (const auto& mark : picture.marks) {
        const QPointF at{mark.x * unit, (kSide - mark.y) * unit};
        if (edit == MultilineEdit::DeleteVertex) {
            painter.drawLine(at + QPointF{-5.0, -5.0}, at + QPointF{5.0, 5.0});
            painter.drawLine(at + QPointF{-5.0, 5.0}, at + QPointF{5.0, -5.0});
        } else if (edit == MultilineEdit::Weld) {
            painter.drawLine(at + QPointF{0.0, -14.0}, at + QPointF{0.0, 14.0});
        } else {
            painter.drawEllipse(at, 4.0, 4.0);
        }
    }
    return QIcon{image};
}

} // namespace

MultilineEditDialog::MultilineEditDialog(QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Multiline Edit Tools"));
    auto* layout = new QVBoxLayout{this};
    layout->addWidget(new QLabel{tl("Choose what to do, then click the multilines:"), this});
    // In the order of MultilineEdit.
    const std::array names{tl("Closed Cross"), tl("Closed Tee"), tl("Corner Joint"), tl("Cut One Line"),
                           tl("Open Cross"),   tl("Open Tee"),   tl("Add Vertex"),   tl("Cut All Lines"),
                           tl("Merged Cross"), tl("Merged Tee"), tl("Delete Vertex"), tl("Join Cut Lines")};
    auto* grid = new QGridLayout;
    constexpr QSize kIcon{72, 72};
    constexpr int kColumns = 4;
    for (int i = 0; i < static_cast<int>(names.size()); ++i) {
        const auto edit = static_cast<MultilineEdit>(i);
        auto* button = new QToolButton{this};
        button->setObjectName(QStringLiteral("multilineEdit%1").arg(i));
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setIconSize(kIcon);
        button->setIcon(iconOf(edit, kIcon, devicePixelRatioF(), palette().color(QPalette::Text)));
        button->setText(names[static_cast<std::size_t>(i)]);
        button->setMinimumWidth(120);
        connect(button, &QToolButton::clicked, this, [this, edit] {
            edit_ = edit;
            accept();
        });
        grid->addWidget(button, i / kColumns, i % kColumns);
    }
    layout->addLayout(grid);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

} // namespace pongocad::ui
