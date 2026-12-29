// ARRAYCLASSIC: the window of arrays and what it lets the user show in the drawing.

#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/ui/ArrayDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include "Translated.hpp"

#include <algorithm>
#include <utility>

namespace pongocad::ui {

using tools::ArrayPick;

namespace {

tools::Message promptFor(ArrayPick pick, bool second) {
    switch (pick) {
        case ArrayPick::Spacings:
            return second ? "ARRAYCLASSIC Specify the opposite corner of the cell:" : "ARRAYCLASSIC Specify a corner of one cell of the array:";
        case ArrayPick::Centre:
            return "ARRAYCLASSIC Specify the center of the array:";
        case ArrayPick::Base:
            return "ARRAYCLASSIC Specify the base point of the objects:";
        case ArrayPick::Fill:
        case ArrayPick::Step:
            return second ? "ARRAYCLASSIC Specify where the angle around the center ends:"
                          : "ARRAYCLASSIC Specify where the angle around the center starts:";
        case ArrayPick::Angle:
            return second ? "ARRAYCLASSIC Specify the second point of the direction of the rows:"
                          : "ARRAYCLASSIC Specify the first point of the direction of the rows:";
        default:
            return second ? "ARRAYCLASSIC Specify the second point of the distance:" : "ARRAYCLASSIC Specify the first point of the distance:";
    }
}

} // namespace

void MainWindow::openArrayDialog() {
    if (!canvasWidget_) {
        return;
    }
    canvasWidget_->finishTextEditing();
    if (canvasWidget_->activeDrawTool() != ActiveDrawTool::None) { // otherwise it would drop the selection
        canvasWidget_->cancelActiveTool();
    }
    auto& form = canvasWidget_->toolSettings().arrayForm;
    form.base.reset(); // it was of other objects
    const auto selected = canvasWidget_->selectedEntityIds();
    showArrayDialog({form, {selected.begin(), selected.end()}, {}, {}});
}

void MainWindow::showArrayDialog(ArrayDraft draft) {
    std::erase_if(draft.objects, [this](core::model::EntityId id) { return document_.findEntity(id) == nullptr; });
    canvasWidget_->setSelection(draft.objects);
    ArrayDialog dialog{
        document_.units(), document_.ucs(), draft.form, draft.objects.size(), tools::middleOf(document_, draft.objects), this
    };
    connect(&dialog, &ArrayDialog::helpRequested, this, [this, &dialog] { toggleHelpOver(dialog, QStringLiteral("ARRAYCLASSIC")); });
    const int result = dialog.exec();
    draft.form = dialog.form();
    if (result == ArrayDialog::kPick) {
        draft.pick = dialog.pick();
        draft.points.clear();
        pickForArray(std::move(draft));
        return;
    }
    if (result != QDialog::Accepted) {
        return;
    }
    canvasWidget_->toolSettings().arrayForm = draft.form;
    const auto placements = draft.form.placements(document_.ucs(), tools::middleOf(document_, draft.objects));
    if (auto command = tools::arrayCommand(document_, draft.objects, placements)) {
        undoStack_.executeAndPush(std::move(command), document_);
        arrayMade(placements.size() * draft.objects.size());
    }
}

void MainWindow::arrayMade(std::size_t objects) {
    canvasWidget_->clearSelection();
    appendHistory(tl("ARRAYCLASSIC Objects added: %1").arg(objects));
}

void MainWindow::pickForArray(ArrayDraft draft) {
    auto& settings = canvasWidget_->toolSettings();
    const auto pick = draft.pick;
    if (pick == ArrayPick::Objects) {
        settings.objectsPicked = false;
        canvasWidget_->clearSelection();
    } else if (pick == ArrayPick::Preview) {
        settings.arrayForm = draft.form;
    } else {
        settings.pickPrompt = promptFor(pick, !draft.points.empty());
        settings.pickFrom.reset();
        if (!draft.points.empty()) {
            settings.pickFrom = draft.points.back();
        } else if (pick == ArrayPick::Fill || pick == ArrayPick::Step) {
            settings.pickFrom = draft.form.centre;
        }
    }
    arrayDraft_ = std::move(draft);
    using enum tools::ToolKind;
    canvasWidget_->startDrawTool(pick == ArrayPick::Objects ? PickObjects : pick == ArrayPick::Preview ? ArrayPreview : PickPoint);
}

void MainWindow::arrayPickEnded(tools::ToolKind kind) {
    using enum tools::ToolKind;
    if (kind != PickObjects && kind != ArrayPreview && kind != PickPoint) {
        arrayDraft_.reset(); // another command took over
    }
    if (!arrayDraft_) {
        return;
    }
    auto draft = *std::exchange(arrayDraft_, std::nullopt);
    if (!startingCommand_.isEmpty()) {
        return; // the same, before its tool
    }
    const auto& settings = canvasWidget_->toolSettings();
    bool more = false;
    if (kind == PickObjects && settings.objectsPicked) {
        const auto selected = canvasWidget_->selectedEntityIds();
        draft.objects.assign(selected.begin(), selected.end());
    } else if (kind == ArrayPreview && settings.arrayMade) {
        arrayMade(draft.form.placements({}, {}).size() * draft.objects.size());
        return;
    } else if (kind == PickPoint && settings.pickedPoint) {
        draft.points.push_back(*settings.pickedPoint);
        more = draft.points.size() < tools::pointsFor(draft.pick);
        if (!more) {
            tools::takePoints(draft.form, draft.pick, draft.points, document_.ucs());
        }
    }
    // Not from within the click that ended the tool.
    QMetaObject::invokeMethod(this, [this, draft = std::move(draft), more]() mutable {
        if (more) {
            pickForArray(std::move(draft));
        } else {
            showArrayDialog(std::move(draft));
        }
    }, Qt::QueuedConnection);
}

} // namespace pongocad::ui
