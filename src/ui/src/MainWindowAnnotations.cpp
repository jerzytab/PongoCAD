// The annotation scale and annotative objects.

#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ObjectScaleDialog.hpp>

#include "AskScale.hpp"
#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <QSignalBlocker>
#include <QToolButton>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace model = core::model;

void MainWindow::registerAnnotationCommands() {
    const auto on = [this](std::string_view name, std::function<void()> handler) {
        commandHandlers_.insert_or_assign(std::string{name}, std::move(handler));
    };
    on("CANNOSCALE", [this] {
        if (annotationWorksHere()) {
            if (const auto scale = askScale(this)) {
                setAnnotationScale(*scale);
            }
        }
    });
    on("ANNOALLVISIBLE", [this] {
        if (annotationWorksHere()) {
            auto next = document_.annotation();
            next.allVisible = !next.allVisible;
            applyAnnotation(next);
            appendHistory(
                next.allVisible ? tl("ANNOALLVISIBLE The model shows annotative objects of all scales.")
                                : tl("ANNOALLVISIBLE The model shows only annotative objects of the current scale.")
            );
        }
    });
    on("ANNOAUTOSCALE", [this] {
        if (annotationWorksHere()) {
            auto next = document_.annotation();
            next.addScales = !next.addScales;
            applyAnnotation(next);
            appendHistory(
                next.addScales ? tl("ANNOAUTOSCALE Annotative objects get every new annotation scale.")
                               : tl("ANNOAUTOSCALE Annotative objects keep their own scales.")
            );
        }
    });
    on("OBJECTSCALE", [this] { withSelected([this] { openObjectScales(); }); });
    on("AIOBJECTSCALEADD", [this] { withSelected([this] { changeCurrentScale(true); }); });
    on("AIOBJECTSCALEREMOVE", [this] { withSelected([this] { changeCurrentScale(false); }); });
}

bool MainWindow::annotationWorksHere() {
    if (blockEdit_) {
        appendHistory(tl("The annotation scale belongs to the whole drawing. Close the block editor first."));
        return false;
    }
    return true;
}

void MainWindow::applyAnnotation(const model::AnnotationSettings& next) {
    if (next != document_.annotation()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetAnnotationCommand>(next), document_);
    }
    refreshAnnotation(); // the buttons too, when nothing changed
}

void MainWindow::setAnnotationScale(double scale) {
    auto next = document_.annotation();
    next.scale = scale;
    applyAnnotation(next);
    appendHistory(tl("CANNOSCALE Annotation scale: %1").arg(QString::fromStdString(model::scaleText(scale))));
}

void MainWindow::refreshAnnotation() {
    if (statusAnnoScaleBtn_ == nullptr) {
        return;
    }
    const auto& now = document_.annotation();
    statusAnnoScaleBtn_->setText(QStringLiteral(" %1 ▾").arg(QString::fromStdString(model::scaleText(now.scale))));
    for (const auto& [button, on] : {std::pair{annoVisButton_, now.allVisible}, std::pair{autoScaleButton_, now.addScales}}) {
        if (button != nullptr) {
            const QSignalBlocker block{button};
            button->setChecked(on);
        }
    }
    // A sheet is always 1:1, and so is a block.
    const bool used = document_.currentSpace().isModel() && !blockEdit_;
    statusAnnoVisGroup_->setVisible(used && sbShowAnnoVis_);
    statusAutoScaleGroup_->setVisible(used && sbShowAutoScale_);
    statusAnnoScaleGroup_->setVisible(used && sbShowAnnoScale_);
}

std::vector<model::Entity> MainWindow::selectedAnnotative() const {
    std::vector<model::Entity> before;
    if (canvasWidget_ != nullptr) {
        for (const auto id : canvasWidget_->selectedEntityIds()) {
            const auto* entity = document_.findEntity(id);
            if (entity == nullptr || model::annotationOf(entity->geometry) == nullptr) {
                continue;
            }
            // Whether an insert is annotative, its block says.
            if (!std::holds_alternative<model::Insert>(entity->geometry) || model::hasAnnotativeStyle(entity->geometry)) {
                before.push_back(*entity);
            }
        }
    }
    return before;
}

void MainWindow::changeCurrentScale(bool add) {
    const double current = model::currentScale(document_);
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (const auto& entity : selectedAnnotative()) {
        auto scales = model::annotationOf(entity.geometry)->scales;
        const auto same = [&](double scale) { return core::geometry::isSameScale(scale, current); };
        if (std::ranges::any_of(scales, same) == add) {
            continue;
        }
        if (add) {
            scales.push_back(current);
        } else {
            std::erase_if(scales, same);
        }
        // The last one stays: without it the object would no longer be annotative.
        if (auto changed = entity; !scales.empty() && model::setScales(changed.geometry, scales, current)) {
            before.push_back(entity);
            after.push_back(std::move(changed));
        }
    }
    const auto count = after.size();
    if (count > 0) {
        undoStack_.executeAndPush(
            std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::move(before), std::move(after), add ? "AIOBJECTSCALEADD" : "AIOBJECTSCALEREMOVE"
            ),
            document_
        );
    }
    const auto scale = QString::fromStdString(model::scaleText(current));
    appendHistory(add ? tl("AIOBJECTSCALEADD Scale %1 added to objects: %2").arg(scale).arg(count)
                      : tl("AIOBJECTSCALEREMOVE Scale %1 taken from objects: %2").arg(scale).arg(count));
}

void MainWindow::openObjectScales() {
    auto before = selectedAnnotative();
    if (before.empty()) {
        appendHistory(tl("OBJECTSCALE Select texts, dimensions or blocks first."));
        return;
    }
    std::vector<double> scales;
    for (const auto& entity : before) {
        for (const double scale : model::annotationOf(entity.geometry)->scales) {
            if (std::ranges::none_of(scales, [&](double s) { return core::geometry::isSameScale(s, scale); })) {
                scales.push_back(scale);
            }
        }
    }
    const double current = model::currentScale(document_);
    if (scales.empty()) {
        scales.push_back(current);
    }
    ObjectScaleDialog dialog{document_.scales(), scales, current, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    auto after = before;
    for (auto& entity : after) {
        model::setScales(entity.geometry, dialog.scales(), current);
    }
    const auto count = before.size();
    undoStack_.executeAndPush(
        std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "OBJECTSCALE"), document_
    );
    appendHistory(tl("OBJECTSCALE Objects changed: %1").arg(count));
}

} // namespace pongocad::ui
