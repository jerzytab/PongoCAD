#include <pongocad/ui/CompareDialog.hpp>

#include <pongocad/ui/CadIcons.hpp>

#include "Translated.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <set>
#include <utility>
#include <variant>

namespace pongocad::ui {

namespace {

using core::commands::Difference;
namespace geo = core::geometry;
namespace model = core::model;

constexpr int kMostRows = 500; ///< of one kind
constexpr int kChange = Qt::UserRole;
constexpr int kKind = Qt::UserRole + 1;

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

} // namespace

CompareDialog::CompareDialog(Drawing drawing, QWidget* parent) : QDialog{parent, Qt::Tool}, drawing_{std::move(drawing)} {
    setObjectName(QStringLiteral("compareDialog"));
    setWindowTitle(tl("Compare Drawings"));
    resize(560, 480);
    auto* layout = new QVBoxLayout{this};

    auto* form = new QFormLayout;
    auto* file = new QHBoxLayout;
    name_ = new QLabel{this};
    name_->setObjectName(QStringLiteral("comparedName"));
    name_->setTextFormat(Qt::PlainText);
    file->addWidget(name_, 1);
    auto* choose = new QPushButton{tl("Choose File..."), this};
    choose->setObjectName(QStringLiteral("chooseCompared"));
    choose->setAutoDefault(false);
    file->addWidget(choose);
    form->addRow(tl("Compared with:"), file);
    age_ = new QComboBox{this};
    age_->setObjectName(QStringLiteral("comparedAge"));
    age_->addItems({tl("newer than this drawing"), tl("older than this drawing")});
    age_->setToolTip(tl("Decides what counts as added and what as removed."));
    form->addRow(tl("That file is:"), age_);
    layout->addLayout(form);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("differences"));
    list_->setHeaderLabels({tl("Object"), tl("Difference"), tl("Layer"), tl("Space")});
    list_->setUniformRowHeights(true);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->header()->setStretchLastSection(false);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (const int column : {1, 2, 3}) {
        list_->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
    layout->addWidget(list_, 1);

    summary_ = new QLabel{this};
    summary_->setObjectName(QStringLiteral("compareSummary"));
    summary_->setWordWrap(true);
    layout->addWidget(summary_);

    auto* buttons = new QHBoxLayout;
    const auto addButton = [&](const QString& text, const char* name) {
        auto* button = new QPushButton{text, this};
        button->setObjectName(QLatin1String{name});
        button->setAutoDefault(false);
        buttons->addWidget(button);
        return button;
    };
    take_ = addButton({}, "takeSelected");
    takeAll_ = addButton({}, "takeAll");
    buttons->addStretch(1);
    auto* close = addButton(tl("Close"), "closeCompare");
    layout->addLayout(buttons);

    wait_ = new QTimer{this}; // comparing takes a while in large drawings
    wait_->setSingleShot(true);
    wait_->setInterval(std::chrono::milliseconds{300});

    connect(wait_, &QTimer::timeout, this, &CompareDialog::refresh);
    connect(choose, &QPushButton::clicked, this, [this] { drawing_.chooseOther(); });
    connect(age_, &QComboBox::currentIndexChanged, this, [this] {
        fill();
        showLook();
    });
    connect(take_, &QPushButton::clicked, this, &CompareDialog::takeSelected);
    connect(takeAll_, &QPushButton::clicked, this, &CompareDialog::takeAll);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, &CompareDialog::updateButtons);
    connect(list_, &QTreeWidget::currentItemChanged, this, [this](const QTreeWidgetItem* row) {
        const auto at = row != nullptr && !filling_ ? row->data(0, kChange) : QVariant{};
        if (at.isValid()) {
            drawing_.show(comparison_.changes[static_cast<std::size_t>(at.toInt())]);
        }
    });
}

void CompareDialog::compareWith(Other other) {
    other_ = std::move(other);
    number_ = drawing_.number();
    name_->setText(other_->name);
    {
        const QSignalBlocker quiet{age_};
        age_->setCurrentIndex(other_->newer ? 0 : 1);
    }
    refresh();
}

void CompareDialog::drawingChanged() {
    if (!isVisible() || !other_) {
        return;
    }
    if (drawing_.number() != number_) {
        close();
        return;
    }
    wait_->start();
}

void CompareDialog::hideEvent(QHideEvent* event) {
    QDialog::hideEvent(event);
    if (!event->spontaneous()) { // closed, not only minimized
        wait_->stop();
        drawing_.look(std::nullopt);
        other_.reset();
        comparison_ = {};
    }
}

void CompareDialog::refresh() {
    wait_->stop();
    if (!other_) {
        return;
    }
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    comparison_ = core::commands::compareDrawings(drawing_.document(), other_->document);
    QGuiApplication::restoreOverrideCursor();
    fill();
    showLook();
}

bool CompareDialog::isNewer() const { return age_->currentIndex() == 0; }

QString CompareDialog::titleOf(Difference kind) const {
    if (kind == Difference::Changed) {
        return tl("Changed");
    }
    return (kind == Difference::Added) == isNewer() ? tl("Added") : tl("Removed");
}

void CompareDialog::fill() {
    filling_ = true;
    list_->clear();
    for (const auto kind : {Difference::Added, Difference::Changed, Difference::Removed}) {
        addKind(kind);
    }
    filling_ = false;
    summary_->setText(summary());
    take_->setText(isNewer() ? tl("Take Over Selected") : tl("Restore Selected"));
    takeAll_->setText(isNewer() ? tl("Take Over All") : tl("Restore All"));
    const QString about = isNewer() ? tl("Makes the changes of that file in this drawing.") : tl("Brings back what is in that file.");
    take_->setToolTip(about);
    takeAll_->setToolTip(about);
    updateButtons();
}

QString CompareDialog::summary() const {
    QStringList lines;
    lines << (comparison_.changes.empty() ? tl("The objects of both drawings are the same.")
                                          : tl("Differences: %1. Click one to see it in the drawing.").arg(comparison_.changes.size()));
    const auto add = [&](const QString& text, const std::vector<std::string>& names) {
        if (!names.empty()) {
            lines << text.arg(listed(names));
        }
    };
    add(tl("Layers with other properties: %1"), comparison_.layers);
    add(tl("Blocks with other contents: %1"), comparison_.blocks);
    add(tl("Layouts only in one of the drawings: %1"), comparison_.sheets);
    return lines.join(QLatin1Char{'\n'});
}

void CompareDialog::addKind(Difference kind) {
    const auto ofKind = std::ranges::equal_range(comparison_.changes, kind, {}, &Change::kind);
    if (ofKind.empty()) {
        return;
    }
    const auto colors = ComparedLook::colors(isNewer());
    const auto swatch = CadIcons::colorSwatchIcon(kind == Difference::Changed ? colors.changed : kind == Difference::Added ? colors.there : colors.here);
    auto* heading = new QTreeWidgetItem{list_, {QStringLiteral("%1 (%2)").arg(titleOf(kind)).arg(ofKind.size())}};
    heading->setData(0, kKind, static_cast<int>(kind));
    heading->setIcon(0, swatch);
    heading->setFirstColumnSpanned(true);
    const auto& document = drawing_.document();
    QList<QTreeWidgetItem*> rows;
    for (const auto& change : ofKind) {
        if (rows.size() == kMostRows) {
            break;
        }
        const auto* entity = change.here.value != 0 ? document.findEntity(change.here) : comparison_.other->findEntity(change.there);
        const QString layer = entity == nullptr ? QString{} : layerName(change.here.value != 0 ? document : *comparison_.other, entity->layerId);
        auto* row = new QTreeWidgetItem{{nameOf(change), whatOf(change), layer, drawing_.nameOfSpace(change.space)}};
        row->setData(0, kChange, static_cast<int>(&change - comparison_.changes.data()));
        if (change.locked) {
            row->setToolTip(0, tl("On a locked layer, so it is left alone."));
            row->setForeground(0, palette().brush(QPalette::Disabled, QPalette::Text));
        }
        rows << row;
    }
    heading->addChildren(rows);
    constexpr qsizetype kFew = 20;
    heading->setExpanded(rows.size() <= kFew);
}

QString CompareDialog::nameOf(const Change& change) const {
    const bool fromThere = change.kind == Difference::Added || (change.kind == Difference::Changed && isNewer()); // as it is in the newer one
    const auto* entity = fromThere ? comparison_.other->findEntity(change.there) : drawing_.document().findEntity(change.here);
    return entity != nullptr ? kindName(entity->geometry) : QString{};
}

QString CompareDialog::whatOf(const Change& change) const {
    if (change.kind != Difference::Changed) {
        return {};
    }
    const auto* before = drawing_.document().findEntity(change.here);
    const auto* after = comparison_.other->findEntity(change.there);
    if (before == nullptr || after == nullptr) {
        return {};
    }
    if (!isNewer()) {
        std::swap(before, after);
    }
    QStringList parts;
    if (change.moved) {
        parts << tl("Moved by %1").arg(drawing_.length(*change.moved));
    } else if (change.shape) {
        const auto* text = std::get_if<geo::Text>(&after->geometry);
        const auto* old = std::get_if<geo::Text>(&before->geometry);
        const bool words = text != nullptr && old != nullptr && text->content != old->content;
        parts << (words ? tl("Was: %1").arg(firstLetters(old->content)) : tl("Shape"));
    }
    if (change.layer) { // the other drawing has the layers of this one too
        parts << QStringLiteral("%1 \u2192 %2").arg(layerName(*comparison_.other, before->layerId), layerName(*comparison_.other, after->layerId));
    }
    if (change.look) {
        parts << tl("Appearance");
    }
    return parts.join(QStringLiteral(", "));
}

void CompareDialog::showLook() {
    ComparedLook look{.other = comparison_.other, .otherIsNewer = isNewer()};
    for (const auto& change : comparison_.changes) {
        const bool changed = change.kind == Difference::Changed;
        const auto* mine = changed && change.shape ? drawing_.document().findEntity(change.here) : nullptr;
        if (mine != nullptr && std::holds_alternative<geo::Text>(mine->geometry)) { // two texts in one place could not be read
            if (isNewer()) {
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
    drawing_.look(std::move(look));
}

void CompareDialog::takeSelected() {
    std::set<std::size_t> chosen;
    for (const auto* row : list_->selectedItems()) {
        if (const auto at = row->data(0, kChange); at.isValid()) {
            chosen.insert(static_cast<std::size_t>(at.toInt()));
            continue;
        }
        const auto kind = static_cast<Difference>(row->data(0, kKind).toInt());
        for (std::size_t i = 0; i < comparison_.changes.size(); ++i) {
            if (comparison_.changes[i].kind == kind) {
                chosen.insert(i);
            }
        }
    }
    std::vector<Change> changes;
    std::ranges::transform(chosen, std::back_inserter(changes), [&](std::size_t at) { return comparison_.changes[at]; });
    take(changes);
}

void CompareDialog::takeAll() { take(std::vector{comparison_.changes}); }

void CompareDialog::take(std::span<const Change> chosen) {
    if (wait_->isActive()) {
        refresh(); // what was chosen may not be there any more
        return;
    }
    drawing_.takeOver(comparison_, chosen);
    refresh();
}

void CompareDialog::updateButtons() {
    const bool any = std::ranges::any_of(comparison_.changes, [](const Change& change) { return !change.locked; });
    take_->setEnabled(any && !list_->selectedItems().isEmpty());
    takeAll_->setEnabled(any);
}

} // namespace pongocad::ui
