// The Insert menu, layouts from other drawings and hyperlinks.

#include <pongocad/ui/MainWindow.hpp>

#include "MainWindowShared.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/HyperlinkDialog.hpp>
#include <pongocad/ui/HyperlinkTarget.hpp>

#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace pongocad::ui {

namespace {

namespace model = core::model;

/// Empty when the user gives up.
std::vector<model::SpaceId> chosenLayouts(const std::vector<model::Layout>& layouts, QWidget* parent) {
    if (layouts.size() == 1) {
        return {layouts.front().id};
    }
    QDialog dialog{parent};
    dialog.setWindowTitle(tl("Layouts from a Drawing"));
    auto* box = new QVBoxLayout{&dialog};
    box->addWidget(new QLabel{tl("Select the layouts to add:"), &dialog});
    auto* list = new QListWidget{&dialog};
    list->setObjectName(QStringLiteral("templateLayouts"));
    list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    for (const auto& layout : layouts) {
        list->addItem(QString::fromStdString(layout.name));
    }
    list->setCurrentRow(0);
    box->addWidget(list);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog};
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    box->addWidget(buttons);
    std::vector<model::SpaceId> chosen;
    if (dialog.exec() == QDialog::Accepted) {
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->isSelected()) {
                chosen.push_back(layouts[static_cast<std::size_t>(i)].id);
            }
        }
    }
    return chosen;
}

} // namespace

void MainWindow::registerInsertCommands() {
    commandHandlers_.insert_or_assign("LAYOUTTEMPLATE", [this] { askForLayoutTemplate(); });
    commandHandlers_.insert_or_assign("HYPERLINK", [this] { askForHyperlink(); });
}

void MainWindow::askForLayoutTemplate() {
    if (blockEdit_) {
        appendHistory(tl("LAYOUT Close the block editor first."));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tl("Layouts from a Drawing"), startFolder(), openFilter());
    if (!path.isEmpty()) {
        addLayoutsOf(path);
    }
}

bool MainWindow::addLayoutsOf(const QString& path) {
    canvasWidget_->finishTextEditing();
    canvasWidget_->cancelActiveTool();
    canvasWidget_->leaveSheetView();
    // Refuses a file that would bring this drawing into itself.
    auto loaded = readPatiently(toPath(path), true);
    if (!loaded && loaded.error().isNull()) {
        return false;
    }
    if (!loaded) {
        QMessageBox::warning(
            this, tl("Layouts from a Drawing"), QStringLiteral("%1\n\n%2").arg(QDir::toNativeSeparators(path), loaded.error())
        );
        return false;
    }
    rememberFolder(path);
    const auto source = std::make_shared<const model::Document>(std::move(loaded->document));
    if (source->layouts().empty()) {
        appendHistory(tl("There are no layouts in this file."));
        return false;
    }
    const auto chosen = chosenLayouts(source->layouts(), this);
    if (chosen.empty()) {
        return false;
    }
    const auto first = document_.layouts().size() + 1;
    auto change = std::make_unique<core::commands::CompositeCommand>("LAYOUTTEMPLATE");
    for (const auto id : chosen) {
        change->add(core::commands::PasteCommand::ofLayout(source, id));
    }
    undoStack_.executeAndPush(std::move(change), document_);
    switchToLayoutTab(static_cast<int>(first));
    canvasWidget_->zoomExtents();
    appendHistory(tl("Layouts added: %1").arg(chosen.size()));
    showMissingReferences(loaded->missingReferences);
    return true;
}

void MainWindow::askForHyperlink() {
    const auto selected = canvasWidget_->selectedEntityIds();
    if (!selected.empty()) {
        editHyperlink({selected.begin(), selected.end()});
        return;
    }
    canvasWidget_->requestObject(tl("Click the object to give a hyperlink"), [this](std::optional<model::EntityId> id) {
        if (id) {
            editHyperlink({*id});
        }
    });
}

void MainWindow::editHyperlink(const std::vector<model::EntityId>& ids) {
    std::optional<model::Hyperlink> shown;
    for (const auto id : ids) {
        const auto* entity = document_.findEntity(id);
        const auto own = entity != nullptr && entity->hyperlink ? *entity->hyperlink : model::Hyperlink{};
        if (shown && *shown != own) {
            shown = model::Hyperlink{};
            break;
        }
        shown = own;
    }
    QStringList places;
    for (const auto& view : document_.namedViews()) {
        places << QString::fromStdString(view.name);
    }
    for (const auto& layout : document_.layouts()) {
        places << QString::fromStdString(layout.name);
    }
    HyperlinkDialog dialog{shown.value_or(model::Hyperlink{}), places, drawingFolder(), this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const auto link = dialog.hyperlink();
    auto change = core::commands::setHyperlink(
        document_, ids, link.isSet() ? std::make_shared<const model::Hyperlink>(link) : nullptr
    );
    if (change) {
        undoStack_.executeAndPush(std::move(change), document_);
        appendHistory(link.isSet() ? tl("The hyperlink is set. Ctrl+click on the object opens it.") : tl("The hyperlink has been removed."));
    }
}

QString MainWindow::drawingFolder() const {
    return filePath_ ? QFileInfo{toQString(*filePath_)}.absolutePath() : QString{};
}

void MainWindow::openHyperlink(const model::Hyperlink& link) {
    const auto place = QString::fromStdString(link.place);
    if (link.address.empty()) {
        showPlace(place);
        return;
    }
    const auto address = QString::fromStdString(link.address);
    const auto target = hyperlinkTarget(address, drawingFolder());
    if (!target) {
        appendHistory(tl("This link cannot be opened: %1").arg(address));
        return;
    }
    using Kind = HyperlinkTarget::Kind;
    if (target->kind == Kind::Page) {
        QDesktopServices::openUrl(target->page);
        return;
    }
    const auto shown = QDir::toNativeSeparators(target->file);
    if (!target->isTrusted()) {
        const auto question = target->kind == Kind::Other
            ? tl("Links do not open files of this kind, as they may be programs. Show the folder of the file?\n\n%1").arg(shown)
            : tl("Open this file?\n\n%1").arg(shown);
        if (QMessageBox::question(this, tl("Hyperlink"), question) != QMessageBox::Yes) {
            return;
        }
    }
    const QFileInfo file{target->file};
    if (!file.exists()) {
        appendHistory(tl("There is no such file: %1").arg(shown));
    } else if (target->kind == Kind::Drawing) {
        if (openDrawingFile(target->file) && !place.isEmpty()) {
            showPlace(place);
        }
    } else if (target->kind == Kind::Document && file.isFile()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(target->file));
    } else {
        QDesktopServices::openUrl(QUrl::fromLocalFile(file.isDir() ? target->file : file.absolutePath()));
    }
}

void MainWindow::showPlace(const QString& name) {
    const auto isNamed = [&](const auto& item) { return QString::fromStdString(item.name).compare(name, Qt::CaseInsensitive) == 0; };
    const auto& layouts = document_.layouts();
    if (const auto view = std::ranges::find_if(document_.namedViews(), isNamed); view != document_.namedViews().end()) {
        showNamedView(model::NamedView{*view});
    } else if (const auto layout = std::ranges::find_if(layouts, isNamed); layout != layouts.end()) {
        canvasWidget_->leaveSheetView();
        switchToLayoutTab(static_cast<int>(layout - layouts.begin()) + 1);
    } else {
        appendHistory(tl("There is no view or layout of this name: %1").arg(name));
    }
}

QMenu* MainWindow::addInsertMenu(QMenuBar* bar) {
    auto* menu = bar->addMenu(tl("&Insert"));
    addMenuItem(menu, tl("&Block..."), QStringLiteral("INSERT"), CadIconId::DrawInsertBlock);
    addMenuItem(menu, tl("From L&ibrary"), QStringLiteral("LIBRARY"), CadIconId::Library);
    addMenuItem(menu, tl("&Marketplace..."), QStringLiteral("MARKETPLACE"), CadIconId::Marketplace);
    menu->addSeparator();
    addMenuItem(menu, tl("Raster &Image Reference..."), QStringLiteral("IMAGEATTACH"), CadIconId::RasterImage);
    addMenuItem(menu, tl("P&DF Underlay..."), QStringLiteral("PDFATTACH"), CadIconId::PdfUnderlay);
    addMenuItem(menu, tl("&Fit Image with Two Points"), QStringLiteral("FITIMAGE"), CadIconId::RasterImage);
    menu->addSeparator();
    addMenuItem(menu, tl("A&ttach Reference..."), QStringLiteral("XATTACH"), CadIconId::ExternalRefs);
    addMenuItem(menu, tl("&Clip Reference"), QStringLiteral("XCLIP"), CadIconId::ExternalRefs);
    addMenuItem(menu, tl("External Refere&nces..."), QStringLiteral("EXTERNALREFERENCES"), CadIconId::ExternalRefs);
    menu->addSeparator();
    addMenuItem(menu, tl("&New Layout"), QStringLiteral("LAYOUT"), CadIconId::NewLayout);
    addMenuItem(menu, tl("Layout from &Template..."), QStringLiteral("LAYOUTTEMPLATE"), CadIconId::LayoutFromTemplate);
    menu->addSeparator();
    addMenuItem(menu, tl("Fiel&d..."), QStringLiteral("FIELD"), CadIconId::FieldText);
    addMenuItem(menu, tl("&Hyperlink..."), QStringLiteral("HYPERLINK"), CadIconId::Hyperlink);
    menu->addSeparator();
    addMenuItem(menu, tl("N&ote about Objects..."), QStringLiteral("NOTE"), CadIconId::Note);
    addMenuItem(menu, tl("All Note&s..."), QStringLiteral("NOTES"), CadIconId::Note);
    return menu;
}

} // namespace pongocad::ui
