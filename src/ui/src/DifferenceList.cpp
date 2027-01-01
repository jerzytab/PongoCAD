#include "DifferenceList.hpp"

#include "Translated.hpp"

#include <pongocad/core/model/Units.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QGuiApplication>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <algorithm>
#include <iterator>
#include <tuple>
#include <utility>
#include <variant>
#include <set>
#include <string>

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

/// The first field that is told otherwise, and how many more there are.
QString dataChange(const core::model::ObjectDataPtr& before, const core::model::ObjectDataPtr& after) {
    const core::model::ObjectData none;
    const auto& was = before ? *before : none;
    const auto& now = after ? *after : none;
    std::set<std::pair<std::string, std::string>> changed;
    const auto collect = [&](const auto& from, const auto& other) {
        for (const auto& [set, values] : from.sets) {
            for (const auto& [field, value] : values) {
                if (other.value(set, field) != value) {
                    changed.emplace(set, field);
                }
            }
        }
    };
    collect(was, now);
    collect(now, was);
    if (changed.empty()) {
        return tl("Data");
    }
    const auto& [set, field] = *changed.begin();
    const auto shown = [&](const core::model::ObjectData& data) {
        const auto value = data.value(set, field);
        return value.empty() ? QStringLiteral("\u2013") : firstLetters(std::string{value});
    };
    const auto first = QStringLiteral("%1: %2 \u2192 %3").arg(QString::fromStdString(field), shown(was), shown(now));
    return changed.size() == 1 ? first : QStringLiteral("%1 (+%2)").arg(first).arg(changed.size() - 1);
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
    if (change.data) {
        parts << dataChange(before->data, after->data);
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

QString nameOfObject(const model::Entity& entity) { return kindName(entity.geometry); }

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

ComparedLook lookOf(
    const model::Document& here, const core::commands::Comparison& comparison, std::span<const Change> changes, bool otherIsNewer
) {
    ComparedLook look{.other = comparison.other, .otherIsNewer = otherIsNewer};
    for (const auto& change : changes) {
        const bool changed = change.kind == Difference::Changed;
        const auto* mine = changed && change.shape ? here.findEntity(change.here) : nullptr;
        if (mine != nullptr && std::holds_alternative<geo::Text>(mine->geometry)) { // two texts in one place could not be read
            if (otherIsNewer) {
                look.changedThere.push_back(change.there);
            } else {
                look.changedHere.push_back(change.here);
            }
            continue;
        }
        if (change.here.value != 0) {
            (changed ? look.changedHere : look.onlyHere).push_back(change.here);
        }
        if (change.there.value != 0) {
            (changed ? look.changedThere : look.onlyThere).push_back(change.there);
        }
    }
    return look;
}

PastDifferences::PastDifferences(QTreeWidget& list, Actions actions) : QObject{&list}, list_{list}, actions_{std::move(actions)} {
    setUpDifferences(list_);
    list_.setSelectionMode(QAbstractItemView::ExtendedSelection);
    connect(&list_, &QTreeWidget::itemSelectionChanged, this, [this] { choiceChanged(); });
    connect(&list_, &QTreeWidget::itemClicked, this, [this] { // also one that is chosen already, to come back to it
        if (!std::exchange(pressed_, false)) {
            show();
        }
    });
}

void PastDifferences::fill(std::shared_ptr<const model::Document> before, core::commands::Comparison comparison) {
    const auto keyOf = [](const Change& change) { return std::tuple{change.kind, change.here, change.there}; };
    const auto wanted = chosen();
    const QSignalBlocker quiet{list_};
    before_ = std::move(before);
    comparison_ = std::move(comparison);
    fillDifferences(list_, {
        .here = *before_,
        .comparison = comparison_,
        .otherIsNewer = true,
        .canTakeOver = false,
        .length = [this](double value) { return QString::fromStdString(formatLength(before_->units(), value, model::Zeros::Trim)); },
        .nameOfSpace = [this](model::SpaceId space) {
            const auto* layout = before_->findLayout(space);
            return layout != nullptr ? QString::fromStdString(layout->name) : QStringLiteral("Model");
        },
    });
    bool found = false;
    for (QTreeWidgetItemIterator at{&list_}; *at != nullptr && !wanted.empty(); ++at) {
        const auto index = (*at)->data(0, kChangeRole);
        if (index.isValid() && std::ranges::contains(wanted, keyOf(comparison_.changes[static_cast<std::size_t>(index.toInt())]), keyOf)) {
            (*at)->setSelected(true);
            found = true;
        }
    }
    if (!found) {
        hide();
    }
}

void PastDifferences::clear() {
    const QSignalBlocker quiet{list_};
    list_.clear();
    before_.reset();
    comparison_ = {};
    hide();
}

void PastDifferences::forget() {
    const QSignalBlocker quiet{list_};
    list_.clearSelection();
    shown_ = false;
}

void PastDifferences::drop() {
    hide();
    forget();
}

std::vector<Change> PastDifferences::chosen() const {
    std::vector<Change> out;
    for (const auto* row : list_.selectedItems()) {
        if (const auto at = row->data(0, kChangeRole); at.isValid()) {
            out.push_back(comparison_.changes[static_cast<std::size_t>(at.toInt())]);
        } else { // a heading: all of the kind
            const auto kind = static_cast<Difference>(row->data(0, kDifferenceRole).toInt());
            std::ranges::copy_if(comparison_.changes, std::back_inserter(out), [&](const Change& change) { return change.kind == kind; });
        }
    }
    return out;
}

void PastDifferences::choiceChanged() {
    pressed_ = QGuiApplication::mouseButtons() != Qt::NoButton;
    if (list_.selectedItems().isEmpty()) {
        hide();
    } else {
        show();
    }
}

void PastDifferences::show() {
    auto changes = chosen();
    if (changes.empty()) {
        return;
    }
    const auto space = changes.front().space;
    std::erase_if(changes, [&](const Change& change) { return change.space != space; }); // one sheet is seen at a time
    PastChange out{.look = lookOf(*before_, comparison_, changes, true), .area = changes.front().area};
    for (const auto& change : changes) {
        out.area.expandToInclude(change.area);
    }
    out.look.here = before_;
    out.look.spaceOfBoth = space;
    if (const auto* layout = before_->findLayout(space)) {
        out.layout = QString::fromStdString(layout->name);
    }
    shown_ = true;
    actions_.show(std::move(out));
}

void PastDifferences::hide() {
    if (std::exchange(shown_, false)) {
        actions_.hide();
    }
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
