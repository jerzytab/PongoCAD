#include "DifferenceList.hpp"

#include "Translated.hpp"

#include <pongocad/core/model/Units.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QHeaderView>
#include <QTreeWidget>

#include <algorithm>
#include <utility>
#include <variant>

namespace pongocad::ui {

namespace {

using core::commands::Change;
using core::commands::Difference;
namespace geo = core::geometry;
namespace model = core::model;

constexpr int kMostRows = 500; ///< of one kind

QString firstLetters(const std::string& text) {
    constexpr qsizetype kMost = 24;
    const QString line = QString::fromStdString(text).simplified();
    return line.size() > kMost ? line.left(kMost) + QStringLiteral("\u2026") : line;
}

QString kindName(const model::EntityGeometry& geometry) {
    struct {
        QString operator()(const geo::LineSegment&) const { return tl("Line"); }
        QString operator()(const geo::Circle&) const { return tl("Circle"); }
        QString operator()(const geo::Arc&) const { return tl("Arc"); }
        QString operator()(const geo::Polyline&) const { return tl("Polyline"); }
        QString operator()(const geo::Point&) const { return tl("Point"); }
        QString operator()(const geo::Ellipse&) const { return tl("Ellipse"); }
        QString operator()(const geo::Text& text) const { return QStringLiteral("%1: %2").arg(tl("Text"), firstLetters(text.content)); }
        QString operator()(const geo::Dimension&) const { return tl("Dimension"); }
        QString operator()(const geo::Leader&) const { return tl("Leader"); }
        QString operator()(const geo::Table&) const { return tl("Table"); }
        QString operator()(const geo::Hatch&) const { return tl("Hatch"); }
        QString operator()(const geo::Spline&) const { return tl("Spline"); }
        QString operator()(const geo::Region&) const { return QStringLiteral("Region"); }
        QString operator()(const geo::ConstructionLine& line) const { return line.ray ? tl("Ray") : tl("Construction line"); }
        QString operator()(const model::Insert& insert) const {
            return QStringLiteral("%1: %2").arg(tl("Block"), QString::fromStdString(insert.blockName()));
        }
        QString operator()(const model::SheetView&) const { return tl("Viewport"); }
        QString operator()(const model::RasterImage&) const { return tl("Image"); }
        QString operator()(const model::Multiline&) const { return tl("Multiline"); }
    } const names;
    return std::visit(names, geometry);
}

QString layerName(const model::Document& document, model::LayerId id) {
    const auto* layer = document.findLayer(id);
    return layer != nullptr ? QString::fromStdString(layer->name) : QString{};
}

QString listed(const std::vector<std::string>& names) {
    constexpr std::size_t kMost = 5;
    QStringList out;
    for (const auto& name : names) {
        if (out.size() == kMost) {
            out << QStringLiteral("\u2026");
            break;
        }
        out << QString::fromStdString(name);
    }
    return out.join(QStringLiteral(", "));
}

QString titleOf(const Differences& of, Difference kind) {
    if (kind == Difference::Changed) {
        return tl("Changed");
    }
    return (kind == Difference::Added) == of.otherIsNewer ? tl("Added") : tl("Removed");
}

QString nameOf(const Differences& of, const Change& change) {
    const bool fromThere = change.kind == Difference::Added || (change.kind == Difference::Changed && of.otherIsNewer); // as it is in the newer one
    const auto* entity = fromThere ? of.comparison.other->findEntity(change.there) : of.here.findEntity(change.here);
    return entity != nullptr ? kindName(entity->geometry) : QString{};
}

QString whatOf(const Differences& of, const Change& change) {
    if (change.kind != Difference::Changed) {
        return {};
    }
    const auto* before = of.here.findEntity(change.here);
    const auto* after = of.comparison.other->findEntity(change.there);
    if (before == nullptr || after == nullptr) {
        return {};
    }
    if (!of.otherIsNewer) {
        std::swap(before, after);
    }
    QStringList parts;
    if (change.moved) {
        parts << tl("Moved by %1").arg(of.length(*change.moved));
    } else if (change.shape) {
        const auto* text = std::get_if<geo::Text>(&after->geometry);
        const auto* old = std::get_if<geo::Text>(&before->geometry);
        const bool words = text != nullptr && old != nullptr && text->content != old->content;
        parts << (words ? tl("Was: %1").arg(firstLetters(old->content)) : tl("Shape"));
    }
    if (change.layer) { // the other drawing has the layers of this one too
        parts << QStringLiteral("%1 \u2192 %2").arg(layerName(*of.comparison.other, before->layerId), layerName(*of.comparison.other, after->layerId));
    }
    if (change.look) {
        parts << tl("Appearance");
    }
    return parts.join(QStringLiteral(", "));
}

void addKind(QTreeWidget& list, const Differences& of, Difference kind) {
    const auto ofKind = std::ranges::equal_range(of.comparison.changes, kind, {}, &Change::kind);
    if (ofKind.empty()) {
        return;
    }
    const auto colors = ComparedLook::colors(of.otherIsNewer);
    const auto swatch = CadIcons::colorSwatchIcon(kind == Difference::Changed ? colors.changed : kind == Difference::Added ? colors.there : colors.here);
    auto* heading = new QTreeWidgetItem{&list, {QStringLiteral("%1 (%2)").arg(titleOf(of, kind)).arg(ofKind.size())}};
    heading->setData(0, kDifferenceRole, static_cast<int>(kind));
    heading->setIcon(0, swatch);
    heading->setFirstColumnSpanned(true);
    const auto& document = of.here;
    QList<QTreeWidgetItem*> rows;
    for (const auto& change : ofKind) {
        if (rows.size() == kMostRows) {
            break;
        }
        const auto* entity = change.here.value != 0 ? document.findEntity(change.here) : of.comparison.other->findEntity(change.there);
        const QString layer = entity == nullptr ? QString{} : layerName(change.here.value != 0 ? document : *of.comparison.other, entity->layerId);
        auto* row = new QTreeWidgetItem{{nameOf(of, change), whatOf(of, change), layer, of.nameOfSpace(change.space)}};
        row->setData(0, kChangeRole, static_cast<int>(&change - of.comparison.changes.data()));
        if (change.locked && of.canTakeOver) {
            row->setToolTip(0, tl("On a locked layer, so it is left alone."));
            row->setForeground(0, list.palette().brush(QPalette::Disabled, QPalette::Text));
        }
        rows << row;
    }
    heading->addChildren(rows);
    constexpr qsizetype kFew = 20;
    heading->setExpanded(rows.size() <= kFew);
}

} // namespace

void setUpDifferences(QTreeWidget& list) {
    list.setHeaderLabels({tl("Object"), tl("Difference"), tl("Layer"), tl("Space")});
    list.setUniformRowHeights(true);
    list.header()->setStretchLastSection(false);
    list.header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (const int column : {1, 2, 3}) {
        list.header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
}

void fillDifferences(QTreeWidget& list, const Differences& differences) {
    list.clear();
    for (const auto kind : {Difference::Added, Difference::Changed, Difference::Removed}) {
        addKind(list, differences, kind);
    }
}

void fillPastDifferences(QTreeWidget& list, const model::Document& before, const core::commands::Comparison& comparison) {
    fillDifferences(list, {
        .here = before,
        .comparison = comparison,
        .otherIsNewer = true,
        .canTakeOver = false,
        .length = [&](double value) { return QString::fromStdString(formatLength(before.units(), value, model::Zeros::Trim)); },
        .nameOfSpace = [&](model::SpaceId space) {
            const auto* layout = before.findLayout(space);
            return layout != nullptr ? QString::fromStdString(layout->name) : QStringLiteral("Model");
        },
    });
}

QString layoutOf(const model::Document& before, const Change& change) {
    const auto* layout = before.findLayout(change.space);
    return layout != nullptr ? QString::fromStdString(layout->name) : QString{};
}

QStringList otherDifferences(const core::commands::Comparison& comparison) {
    QStringList lines;
    const auto add = [&](const QString& text, const std::vector<std::string>& names) {
        if (!names.empty()) {
            lines << text.arg(listed(names));
        }
    };
    add(tl("Layers with other properties: %1"), comparison.layers);
    add(tl("Blocks with other contents: %1"), comparison.blocks);
    add(tl("Layouts only in one of the drawings: %1"), comparison.sheets);
    return lines;
}

} // namespace pongocad::ui
