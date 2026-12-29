// SEARCH: what can be found, and what a choice does.

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "SearchText.hpp"
#include "SearchWindow.hpp"
#include "Translated.hpp"

#include <pongocad/core/model/References.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/SettingsPage.hpp>

#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

void MainWindow::openSearch() {
    auto items = searchableCommands();
    const auto isRecent = [this](const SearchItem& item) { return recentCommands_.contains(item.names.value(0)); };
    const auto others = std::ranges::stable_partition(items, isRecent);
    const auto recent = static_cast<std::size_t>(others.begin() - items.begin());
    std::ranges::sort(items.begin(), others.begin(), {}, [this](const SearchItem& item) {
        return recentCommands_.indexOf(item.names.value(0));
    });
    addSearchableLayers(items);
    addSearchableSettings(items);
    addSearchableDrawings(items);

    auto* search = new SearchWindow{std::move(items), recent, this};
    search->move(mapToGlobal(QPoint{(width() - search->width()) / 2, std::max(0, (height() - search->height()) / 3)}));
    search->show();
}

std::vector<SearchItem> MainWindow::searchableCommands() {
    std::vector<SearchItem> out;
    for (const auto& row : keyActionRows()) {
        if (!canRunNow(row.action) || row.action == QStringLiteral("SEARCH") || row.action == QStringLiteral("tool.cancel")) {
            continue;
        }
        SearchItem item{
            .icon = CadIconId::StatusCustomize, .title = row.title, .about = {}, .names = {row.action},
            .keys = program_.shortcuts.text(row.action), .run = [this, action = row.action] { runShortcut(action); }
        };
        if (const auto* info = tools::findCommand(tools::standardCommands(), row.action.toStdString())) {
            item.icon = commandIcon(info->name);
            item.title = QString::fromStdString(tools::shownTitle(*info));
            item.about = plainAbout(info->name);
            item.names += namesOf(*info);
            item.names += row.title; // where it is in the menus
        }
        out.push_back(std::move(item));
    }
    return out;
}

void MainWindow::addSearchableLayers(std::vector<SearchItem>& items) {
    if (!isDrawingShown()) {
        return;
    }
    // As with the list on the toolbar.
    const bool movesObjects = !canvasWidget_->isInSheetView() && !canvasWidget_->selectedEntityIds().empty();
    const QString about = movesObjects ? tl("Layer: makes it current and moves the selected objects to it") : tl("Layer: makes it current");
    for (const auto& layer : document_.layers()) {
        if (layer.frozen || core::model::isReferenceLayer(document_, layer.id)) {
            continue; // cannot be current
        }
        items.push_back({
            .color = QColor{layer.color.r, layer.color.g, layer.color.b}, .title = QString::fromStdString(layer.name), .about = about,
            .run = [this, id = layer.id] { applyCurrentLayer(id); }
        });
    }
}

void MainWindow::addSearchableSettings(std::vector<SearchItem>& items) {
    for (const auto& place : settingsPage().places()) {
        items.push_back({
            .icon = CadIconId::StatusCustomize, .title = place.title,
            .about = place.page.isEmpty() ? tl("Settings") : tl("Settings") + QStringLiteral(" › ") + place.page,
            .run = [this, control = place.control] {
                openSettings();
                settingsPage().showPlace(*control);
            }
        });
    }
}

void MainWindow::addSearchableDrawings(std::vector<SearchItem>& items) {
    for (const auto& path : recentFiles_.paths()) {
        const QFileInfo file{path};
        items.push_back({
            .icon = CadIconId::OpenFile, .title = file.fileName(), .about = QDir::toNativeSeparators(file.path()),
            .run = [this, path] { openDrawingFile(path); }
        });
    }
}

} // namespace pongocad::ui
