#include "MergeSides.hpp"

#include "DrawingView.hpp"
#include "LinesView.hpp"

#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QHBoxLayout>
#include <QScrollBar>

#include <algorithm>
#include <set>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
using Conflict = io::native::MergeConflict;

namespace {

enum Column : std::size_t { Mine, Result, Theirs };

bool isAbout(const Conflict& conflict, const model::Document& document, const model::Entity& entity) {
    switch (conflict.kind) {
        case Conflict::Kind::Object: return entity.id == conflict.object;
        case Conflict::Kind::Layer: {
            const auto* layer = document.findLayer(entity.layerId);
            return layer != nullptr && layer->name == conflict.name;
        }
        case Conflict::Kind::Block: {
            const auto* insert = std::get_if<model::Insert>(&entity.geometry);
            return insert != nullptr && insert->blockName() == conflict.name;
        }
        case Conflict::Kind::Linetype:
        case Conflict::Kind::Style:
        case Conflict::Kind::Layout:
        case Conflict::Kind::Setting:
        case Conflict::Kind::Other: break;
    }
    return false;
}

std::vector<const model::Entity*> aboutWhat(const Conflict& conflict, const model::Document& document) {
    std::vector<const model::Entity*> out;
    for (const auto& entity : document.entities()) {
        if (isAbout(conflict, document, entity)) {
            out.push_back(&entity);
        }
    }
    return out;
}

/// The other version of the object, when both have stayed: it has a number that neither side knows.
const model::Entity* secondOf(const Conflict& conflict, const ShownVersions& versions, const model::Document& result) {
    const auto* theirs = versions.theirs.findEntity(conflict.object);
    if (conflict.kind != Conflict::Kind::Object || theirs == nullptr) {
        return nullptr;
    }
    const auto box = theirs->boundingBox();
    for (const auto& entity : result.entities()) {
        const auto its = entity.boundingBox();
        constexpr double kSame = 1e-6;
        if (versions.mine.findEntity(entity.id) == nullptr && versions.theirs.findEntity(entity.id) == nullptr && entity.geometry.index() == theirs->geometry.index()
            && geo::areClose(box.min, its.min, kSame) && geo::areClose(box.max, its.max, kSame)) {
            return &entity;
        }
    }
    return nullptr;
}

} // namespace

MergeDrawings::MergeDrawings(QWidget* parent) : QWidget{parent} {
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    constexpr std::array kNames{"mergeDrawingMine", "mergeDrawingResult", "mergeDrawingTheirs"};
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        views_[i] = new DrawingView{
            kNames[i],
            {
                .moved = [this, i] {
                    whole_ = false;
                    follow(*views_[i]);
                },
                .resized = [this] {
                    if (whole_) {
                        showWhole();
                    }
                },
                .wantsAll = [this] { showWhole(); },
            },
            this
        };
        layout->addWidget(views_[i], 1);
    }
}

void MergeDrawings::clear() {
    for (auto* view : views_) {
        view->see({}); // nothing of the old ones may be painted any more
    }
    versions_.reset();
    result_.reset();
}

void MergeDrawings::fill(std::shared_ptr<const ShownVersions> versions) {
    clear();
    versions_ = std::move(versions);
    space_ = {};
    showWhole();
}

void MergeDrawings::setResult(std::shared_ptr<const model::Document> result) {
    views_[Result]->see({});
    result_ = std::move(result);
}

void MergeDrawings::showConflict(const Conflict& conflict, bool go) {
    if (versions_ == nullptr) {
        return;
    }
    const std::array<const model::Document*, 3> documents{&versions_->mine, result_.get(), &versions_->theirs};
    const std::array<QColor, 3> colors{QColor{CadPalette::kBlueLight}, ComparedLook::colors(true).changed, QColor{CadPalette::kGreen}};
    std::array<std::vector<const model::Entity*>, 3> shown;
    geo::BoundingBox area;
    for (std::size_t i = 0; i < documents.size(); ++i) {
        if (documents[i] != nullptr) {
            shown[i] = aboutWhat(conflict, *documents[i]);
        }
    }
    if (result_) {
        if (const auto* second = secondOf(conflict, *versions_, *result_)) {
            shown[Result].push_back(second);
        }
    }
    const auto first = std::ranges::find_if(shown, [](const auto& entities) { return !entities.empty(); });
    if (go) {
        space_ = first != shown.end() ? first->front()->space : model::SpaceId::model();
    }
    for (std::size_t i = 0; i < documents.size(); ++i) {
        DrawingView::Seen seen{.document = documents[i], .space = space_};
        for (const auto* entity : shown[i]) {
            seen.marked.emplace_back(entity->id, colors[i]);
            if (entity->space == space_) {
                area.expandToInclude(entity->boundingBox());
            }
        }
        views_[i]->see(std::move(seen));
    }
    if (!go) {
        return;
    }
    if (!area.isValid()) {
        showWhole();
        return;
    }
    whole_ = false;
    constexpr double kAround = 0.25;
    const double around = kAround * std::max({area.width(), area.height(), 1.0}); // to see where it is
    area.expandToInclude(area.min - geo::Vec2{around, around});
    area.expandToInclude(area.max + geo::Vec2{around, around});
    views_[Mine]->view().zoomToBox(area);
    views_[Mine]->drawAnew();
    follow(*views_[Mine]);
}

void MergeDrawings::showWhole() {
    if (versions_ == nullptr) {
        return;
    }
    whole_ = true;
    auto whole = versions_->mine.computeExtents(space_);
    whole.expandToInclude(versions_->theirs.computeExtents(space_));
    if (whole.isValid()) {
        views_[Mine]->view().zoomToBox(whole);
        views_[Mine]->drawAnew();
        follow(*views_[Mine]);
    }
}

void MergeDrawings::follow(const DrawingView& moved) {
    for (auto* view : views_) {
        if (view != &moved) {
            view->follow(moved);
        }
    }
}

MergeLines::MergeLines(QWidget* parent) : QWidget{parent} {
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    views_ = {
        new LinesView{"mergeLinesMine", CadPalette::kBlueLight, this}, new LinesView{"mergeLinesResult", ComparedLook::colors(true).changed, this},
        new LinesView{"mergeLinesTheirs", CadPalette::kGreen, this}
    };
    for (auto* from : views_) {
        layout->addWidget(from, 1);
        for (auto* to : views_) {
            if (from != to) {
                connect(from->verticalScrollBar(), &QScrollBar::valueChanged, to->verticalScrollBar(), &QScrollBar::setValue);
                connect(from->horizontalScrollBar(), &QScrollBar::valueChanged, to->horizontalScrollBar(), &QScrollBar::setValue);
            }
        }
    }
}

void MergeLines::fill(const std::vector<TextPiece>& pieces, std::span<const Keep> answers, std::optional<CodeLanguage> language) {
    std::array<std::vector<LinesRow>, 3> rows;
    starts_.clear();
    int number = 0;
    for (const auto& piece : pieces) {
        if (!piece.clash) {
            for (const auto& line : piece.mine) {
                ++number;
                rows[Mine].push_back({line, LinesRow::kNoNumber});
                rows[Result].push_back({line, number});
                rows[Theirs].push_back({line, LinesRow::kNoNumber});
            }
            continue;
        }
        const auto keep = starts_.size() < answers.size() ? answers[starts_.size()] : Keep::Mine;
        starts_.push_back(static_cast<int>(rows[Result].size()));
        const auto kept = keep == Keep::Mine ? piece.mine : keep == Keep::Theirs ? piece.theirs : piece.mine + piece.theirs;
        const auto count = std::max({piece.mine.size(), kept.size(), piece.theirs.size()});
        for (qsizetype i = 0; i < count; ++i) {
            const auto add = [&](Column column, const QStringList& lines, int its) {
                rows[column].push_back(i < lines.size() ? LinesRow{lines[i], its, true} : LinesRow{{}, 0, true});
            };
            add(Mine, piece.mine, LinesRow::kNoNumber);
            add(Result, kept, number + static_cast<int>(i) + 1);
            add(Theirs, piece.theirs, LinesRow::kNoNumber);
        }
        number += static_cast<int>(kept.size());
    }
    for (std::size_t i = 0; i < views_.size(); ++i) {
        views_[i]->fill(rows[i], language);
    }
}

void MergeLines::showClash(std::size_t index) {
    for (auto* view : views_) {
        view->showRow(starts_[index]);
    }
}

} // namespace pongocad::ui
