// Ways of looking at the drawing: ZOOM, PAN, VIEW and what is shown over it.

#include <pongocad/ui/MainWindow.hpp>

#include "Translated.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/tools/Message.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommandLineDock.hpp>
#include <pongocad/ui/NamedViewsDialog.hpp>

#include <QMenu>
#include <QInputDialog>
#include <QMenuBar>

#include <algorithm>
#include <array>

namespace pongocad::ui {

namespace {

namespace model = core::model;

/// They leave the running command as it is.
constexpr std::array<std::string_view, 9> kBesideTools{
    "ZOOM", "ZOOMWINDOW", "ZOOMPREVIOUS", "ZOOMOBJECT", "ZOOMEXTENTS", "PAN", "REDRAW", "UCSICON", "NAVVCUBE",
};

} // namespace

void MainWindow::registerViewCommands() {
    const auto on = [this](const char* name, std::function<void()> action) { commandHandlers_.insert_or_assign(name, std::move(action)); };
    on("ZOOM", [this] { zoomByPrompt(); });
    on("ZOOMWINDOW", [this] { zoomToWindow(false); });
    on("ZOOMPREVIOUS", [this] {
        if (!canvasWidget_->zoomPrevious()) {
            tellBeside(tl("ZOOM There is no previous view."));
        }
    });
    on("ZOOMOBJECT", [this] { zoomToObjects(); });
    on("ZOOMEXTENTS", [this] {
        canvasWidget_->rememberView();
        canvasWidget_->zoomExtents();
        tellBeside(tl("Zoomed to extents."));
    });
    on("PAN", [this] {
        canvasWidget_->startPanning();
        tellBeside(tl("PAN Drag to move the view; Esc or Enter ends. The pressed mouse wheel does the same at any time."));
    });
    on("REDRAW", [this] { canvasWidget_->redraw(); });
    on("UCSICON", [this] {
        auto preferences = canvasWidget_->preferences();
        preferences.axes = !preferences.axes;
        canvasWidget_->setPreferences(preferences);
    });
    on("NAVVCUBE", [this] {
        auto preferences = canvasWidget_->preferences();
        preferences.viewCube = !preferences.viewCube;
        canvasWidget_->setPreferences(preferences);
    });
    on("VIEW", [this] { openNamedViews(); });
    on("VIEWGO", [this] { askForNamedView(); });
    on("NAMEDVPORTS", [this] { openNamedScreenParts(); });
}

bool MainWindow::runViewBesideTool(std::string_view command) {
    if (!std::ranges::contains(kBesideTools, command)) {
        return false;
    }
    commandHandlers_.at(std::string{command})();
    return true;
}

void MainWindow::tellBeside(const QString& text) {
    if (canvasWidget_->activeDrawTool() == ActiveDrawTool::None) { // else the console shows what that one asks for
        appendHistory(text);
    }
}

void MainWindow::zoomByPrompt() {
    zoomToWindow(true);
}

void MainWindow::zoomToWindow(bool withChoices) {
    const auto first = withChoices
        ? tools::msg("ZOOM Specify the first corner of the area or [Extents (E)/Previous (P)/Object (O)] <Extents>:")
        : tools::msg("ZOOM Specify the first corner of the area:");
    const auto shown = QString::fromStdString(core::text::language() == core::text::Language::English ? first.english() : first.polish());
    tellBeside(shown);
    const auto endPrompt = [this] {
        if (commandDock_ && canvasWidget_->activeDrawTool() == ActiveDrawTool::None) {
            commandDock_->clearPrompt();
            canvasWidget_->setPromptOptions({});
        }
    };
    canvasWidget_->requestWindow(
        {shown.mid(shown.indexOf(QLatin1Char{' '}) + 1), tl("Specify the opposite corner:")}, tools::PromptChoices{first},
        [this, endPrompt](const std::optional<model::ViewArea>& area) {
            endPrompt();
            if (area) {
                canvasWidget_->rememberView();
                canvasWidget_->showArea(*area);
            }
        },
        [this, endPrompt, withChoices](const std::string& key) {
            endPrompt();
            if (withChoices) {
                commandHandlers_.at(key == "P" ? "ZOOMPREVIOUS" : key == "O" ? "ZOOMOBJECT" : "ZOOMEXTENTS")();
            }
        }
    );
}

void MainWindow::zoomToObjects() {
    const auto show = [this](std::span<const model::EntityId> ids) {
        core::geometry::BoundingBox box;
        const auto space = canvasWidget_->isInSheetView() ? model::SpaceId::model() : document_.currentSpace();
        for (const auto id : ids) {
            if (const auto* entity = document_.findEntity(id); entity != nullptr && entity->space == space) {
                const auto bounds = model::searchBounds(entity->geometry);
                box.expandToInclude(bounds.min);
                box.expandToInclude(bounds.max);
            }
        }
        if (!box.isValid()) { // seen through a view that is not open
            tellBeside(tl("ZOOM The object is in the model. Double-click in the viewport first."));
            return;
        }
        canvasWidget_->rememberView();
        canvasWidget_->showBox(box);
    };
    if (const auto selected = canvasWidget_->selectedEntityIds(); !selected.empty() && !canvasWidget_->isInSheetView()) {
        show(selected);
        return;
    }
    canvasWidget_->requestObject(tl("Click the object to zoom to"), [show](std::optional<model::EntityId> id) {
        if (id) {
            show(std::span{&*id, 1});
        }
    });
}

QString MainWindow::nameOfSpace(model::SpaceId space) const {
    if (space.isModel()) {
        return QStringLiteral("Model");
    }
    const auto* layout = document_.findLayout(space);
    return layout != nullptr ? QString::fromStdString(layout->name) : QString{};
}

void MainWindow::showNamedView(const model::NamedView& view) {
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    const auto& layouts = document_.layouts();
    const auto layout = std::ranges::find(layouts, view.space, &model::Layout::id);
    if (!view.space.isModel() && layout == layouts.end()) {
        return;
    }
    switchToLayoutTab(view.space.isModel() ? 0 : static_cast<int>(layout - layouts.begin()) + 1);
    canvasWidget_->rememberView();
    canvasWidget_->showArea(view.area);
}

void MainWindow::openNamedViews() {
    if (blockEdit_) {
        appendHistory(tl("Views are saved in the drawing, not in a block. Close the block editor first."));
        return;
    }
    canvasWidget_->leaveSheetView();
    NamedViewsDialog dialog{
        document_.namedViews(), {{}, document_.currentSpace(), canvasWidget_->shownArea()},
        [this](model::SpaceId space) { return nameOfSpace(space); }, this
    };
    dialog.exec();
    if (dialog.views() != document_.namedViews()) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetViewsCommand>(dialog.views()), document_);
    }
    if (dialog.chosen()) {
        showNamedView(*dialog.chosen());
    }
}

void MainWindow::askForNamedView() {
    std::vector<model::NamedView> views;
    QStringList names;
    for (const auto& view : blockEdit_ ? std::vector<model::NamedView>{} : document_.namedViews()) {
        if (const auto space = nameOfSpace(view.space); !space.isEmpty()) {
            const auto name = QString::fromStdString(view.name);
            names << (view.space.isModel() ? name : QStringLiteral("%1 (%2)").arg(name, space));
            views.push_back(view);
        }
    }
    if (views.empty()) {
        appendHistory(tl("VIEWGO There are no saved views. VIEW saves them."));
        return;
    }
    bool accepted = false;
    const auto chosen = QInputDialog::getItem(this, tl("Go to View"), tl("View:"), names, 0, false, &accepted);
    if (accepted) {
        showNamedView(views[static_cast<std::size_t>(names.indexOf(chosen))]);
    }
}

void MainWindow::fillNamedViewsMenu(QMenu* menu) {
    menu->clear();
    if (!blockEdit_) {
        for (const auto& view : document_.namedViews()) {
            if (const auto space = nameOfSpace(view.space); !space.isEmpty()) {
                auto text = QString::fromStdString(view.name);
                text.replace(QLatin1Char{'&'}, QStringLiteral("&&"));
                menu->addAction(view.space.isModel() ? text : QStringLiteral("%1 (%2)").arg(text, space), this, [this, view] {
                    showNamedView(view);
                });
            }
        }
    }
    if (!menu->isEmpty()) {
        menu->addSeparator();
    }
    addMenuItem(menu, tl("&Save and Change..."), QStringLiteral("VIEW"), CadIconId::NamedViews);
}

QMenu* MainWindow::addViewMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&View"));
    addMenuItem(menu, tl("&Redraw"), QStringLiteral("REDRAW"), CadIconId::Redraw);
    menu->addSeparator();
    auto* zoom = menu->addMenu(tl("&Zoom"));
    addMenuItem(zoom, tl("&Extents"), QStringLiteral("ZOOMEXTENTS"), CadIconId::ZoomExtents);
    addMenuItem(zoom, tl("&Window"), QStringLiteral("ZOOMWINDOW"), CadIconId::ZoomWindow);
    addMenuItem(zoom, tl("O&bject"), QStringLiteral("ZOOMOBJECT"), CadIconId::ZoomObject);
    addMenuItem(zoom, tl("&Previous"), QStringLiteral("ZOOMPREVIOUS"), CadIconId::ZoomPrevious);
    addMenuItem(menu, tl("&Pan"), QStringLiteral("PAN"), CadIconId::Pan);
    menu->addSeparator();

    auto* views = menu->addMenu(tl("&Named Views"));
    connect(views, &QMenu::aboutToShow, this, [this, views] { fillNamedViewsMenu(views); });
    fillNamedViewsMenu(views);
    auto* plan = menu->addMenu(tl("P&lan View"));
    addMenuItem(plan, tl("&Current UCS"), QStringLiteral("PLAN"), CadIconId::UcsPlan);
    addMenuItem(plan, tl("&World UCS"), QStringLiteral("PLANWORLD"), CadIconId::UcsWorld);
    auto* viewports = menu->addMenu(tl("&Viewports"));
    connect(viewports, &QMenu::aboutToShow, this, [this, viewports] { fillScreenPartsMenu(viewports); });
    fillScreenPartsMenu(viewports);
    menu->addSeparator();

    using IsOn = std::function<bool()>;
    const auto toggle = [&](const QString& text, const char* command, IsOn isOn) {
        auto* action = addMenuItem(menu, text, QLatin1String{command});
        action->setCheckable(true);
        connect(menu, &QMenu::aboutToShow, action, [action, isOn = std::move(isOn)] { action->setChecked(isOn()); });
    };
    toggle(tl("&UCS Icon"), "UCSICON", [this] { return canvasWidget_->preferences().axes; });
    toggle(tl("V&iew Cube"), "NAVVCUBE", [this] { return canvasWidget_->preferences().viewCube; });
    toggle(tl("&Annotative Objects of All Scales"), "ANNOALLVISIBLE", [this] { return document_.annotation().allVisible; });
    menu->addSeparator();
    populateAutoCadToolbarsSubmenu(menu->addMenu(tl("T&oolbars")));
    toggle(tl("&Clean Screen"), "CLEANSCREENON", [this] { return cleanScreen_; });
    return menu;
}

} // namespace pongocad::ui
