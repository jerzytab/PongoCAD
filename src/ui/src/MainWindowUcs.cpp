// The toolbar, the menu and the saved systems of the UCS.

#include <microcad/ui/MainWindow.hpp>

#include "Translated.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/NamedUcsDialog.hpp>

#include <QComboBox>
#include <QGuiApplication>
#include <QInputDialog>
#include <QMenu>
#include <QScreen>
#include <QSignalBlocker>
#include <QToolBar>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace microcad::ui {

namespace model = core::model;

namespace {

/// What an item of the list does; those of saved systems carry their name.
enum class UcsItem { World, Saved, Unnamed, Save, Manage };
constexpr int kWidthOfOneRow = 1850; ///< of the standard bars and this one side by side
constexpr int kNameRole = Qt::UserRole + 1;

} // namespace

void MainWindow::setupUcsToolbar() {
    if (const auto* screen = QGuiApplication::primaryScreen(); screen != nullptr && screen->availableGeometry().width() < kWidthOfOneRow) {
        addToolBarBreak(Qt::TopToolBarArea); // else most buttons would be hidden
    }
    ucsToolbar_ = addToolBar(tl("UCS"));
    ucsToolbar_->setObjectName(QStringLiteral("UcsToolbar"));
    ucsToolbar_->setMovable(true);
    ucsToolbar_->setFloatable(true);
    ucsToolbar_->setAllowedAreas(Qt::AllToolBarAreas);
    ucsToolbar_->setIconSize(QSize{18, 18});
    configureToolbarContextMenu(ucsToolbar_);

    const auto button = [this](CadIconId icon, const QString& title, const QString& summary, const QString& details, const char* command) {
        registerToolAction(ucsToolbar_, static_cast<int>(icon), title, summary, details, QLatin1String{command});
    };
    button(CadIconId::UcsNew, tl("Origin and X axis"), tl("Sets the origin and the direction of the X axis"),
           tl("Specify the new origin and then a point on the X axis, for example two corners of a wall."), "UCS");
    ucsToolbar_->addSeparator();
    button(CadIconId::UcsWorld, tl("World UCS"), tl("Goes back to the world coordinate system"),
           tl("Coordinates are again counted from the point 0,0 of the drawing."), "UCSWORLD");
    button(CadIconId::UcsPrevious, tl("Previous UCS"), tl("Brings back the coordinate system used before"),
           tl("The program remembers the last ten systems."), "UCSPREVIOUS");
    ucsToolbar_->addSeparator();
    button(CadIconId::UcsPlan, tl("Current UCS"), tl("Turns the view so that the current coordinate system lies level"),
           tl("The drawing does not change, only the way it is seen. A click on the cube brings back the world directions."), "PLAN");
    ucsToolbar_->addSeparator();
    button(CadIconId::UcsObject, tl("Object UCS"), tl("Lays the coordinate system on an object"),
           tl("Select a line, a side of a polyline, a text, a block or an image."), "UCSOBJECT");
    button(CadIconId::UcsView, tl("View UCS"), tl("Makes the X axis level on the screen"),
           tl("Useful after the view has been turned with the arrows beside the cube. The origin stays."), "UCSVIEW");
    ucsToolbar_->addSeparator();
    button(CadIconId::UcsOrigin, tl("Origin"), tl("Moves the origin without turning the axes"),
           tl("Specify the point that is to have the coordinates 0,0."), "UCSORIGIN");
    button(CadIconId::UcsAxisX, tl("Direction of the X axis"), tl("Turns the system so that the X axis goes through a point"),
           tl("The origin stays, only the axes turn."), "UCSAXISX");
    button(CadIconId::UcsAxisY, tl("Direction of the Y axis"), tl("Turns the system so that the Y axis goes through a point"),
           tl("The origin stays, only the axes turn."), "UCSAXISY");
    button(CadIconId::UcsAngle, tl("Rotation by an angle"), tl("Turns the axes by a typed angle"),
           tl("The origin stays, only the axes turn."), "UCSROTATE");
    ucsToolbar_->addSeparator();

    ucsCombo_ = new QComboBox{ucsToolbar_};
    ucsCombo_->setObjectName(QStringLiteral("currentUcs"));
    ucsCombo_->setFixedWidth(130);
    ucsCombo_->setToolTip(formatRichToolTip(
        tl("List of coordinate systems"),
        tl("Shows and changes the current coordinate system"),
        tl("Choose the world system or one saved under a name. Commands to save and manage systems are at the end of the list.")
    ));
    connect(ucsCombo_, &QComboBox::activated, this, [this](int index) {
        const auto name = ucsCombo_->itemData(index, kNameRole).toString().toStdString();
        switch (static_cast<UcsItem>(ucsCombo_->itemData(index).toInt())) {
            case UcsItem::World:
                useUcs({});
                break;
            case UcsItem::Saved:
                for (const auto& saved : std::vector{document_.ucsState().named}) {
                    if (saved.name == name) {
                        useUcs(saved.ucs);
                    }
                }
                break;
            case UcsItem::Unnamed:
                break;
            case UcsItem::Save:
                saveUcs();
                break;
            case UcsItem::Manage:
                openNamedUcs();
                break;
        }
        refreshUcsControls(); // the list shows a system again, not a command
        giveKeyboardToDrawing();
    });
    ucsToolbar_->addWidget(ucsCombo_);
    button(CadIconId::UcsSave, tl("Save the UCS"), tl("Saves the current coordinate system under a name"),
           tl("A saved system can be chosen from the list beside."), "UCSSAVE");
    refreshUcsControls();
}

void MainWindow::refreshUcsControls() {
    if (ucsCombo_ == nullptr) {
        return;
    }
    const QSignalBlocker blocker{ucsCombo_};
    const auto& state = document_.ucsState();
    ucsCombo_->clear();
    const auto add = [this](const QString& text, UcsItem item) { ucsCombo_->addItem(text, static_cast<int>(item)); };
    add(tl("World"), UcsItem::World);
    int current = state.current.isWorld() ? 0 : -1;
    for (const auto& saved : state.named) {
        add(QString::fromStdString(saved.name), UcsItem::Saved);
        ucsCombo_->setItemData(ucsCombo_->count() - 1, QString::fromStdString(saved.name), kNameRole);
        if (current < 0 && saved.ucs == state.current) {
            current = ucsCombo_->count() - 1;
        }
    }
    if (current < 0) {
        add(tl("Unnamed"), UcsItem::Unnamed);
        current = ucsCombo_->count() - 1;
    }
    ucsCombo_->insertSeparator(ucsCombo_->count());
    add(tl("Save As..."), UcsItem::Save);
    add(tl("Named UCS..."), UcsItem::Manage);
    ucsCombo_->setCurrentIndex(current);
}

void MainWindow::fillUcsMenu(QMenu* menu, bool all) {
    const auto command = [&](const QString& text, const char* name, CadIconId icon) {
        auto* action = menu->addAction(CadIcons::icon(icon, 16), text);
        action->setIconVisibleInMenu(true);
        bindCommand(action, QLatin1String{name});
    };
    if (all) {
        const auto& state = document_.ucsState();
        const auto choice = [&](const QString& text, const model::Ucs& ucs, bool isCurrent) {
            auto* action = menu->addAction(text, this, [this, ucs] { useUcs(ucs); });
            action->setCheckable(true);
            action->setChecked(isCurrent);
        };
        choice(tl("World"), {}, state.current.isWorld());
        const auto current = state.nameOfCurrent();
        for (const auto& [name, ucs] : state.named) {
            auto shown = QString::fromStdString(name);
            choice(shown.replace(QLatin1Char('&'), QStringLiteral("&&")), ucs, !state.current.isWorld() && name == current);
        }
        menu->addSeparator();
        command(tl("&Current UCS (turn the view)"), "PLAN", CadIconId::UcsPlan);
        menu->addSeparator();
    } else {
        command(tl("&World"), "UCSWORLD", CadIconId::UcsWorld);
    }
    command(tl("&Previous UCS"), "UCSPREVIOUS", CadIconId::UcsPrevious);
    menu->addSeparator();
    command(tl("Origin and &X Axis"), "UCS", CadIconId::UcsNew);
    command(tl("&Origin"), "UCSORIGIN", CadIconId::UcsOrigin);
    command(tl("O&bject"), "UCSOBJECT", CadIconId::UcsObject);
    command(tl("&View"), "UCSVIEW", CadIconId::UcsView);
    command(tl("Direction of the X A&xis"), "UCSAXISX", CadIconId::UcsAxisX);
    command(tl("Direction of the &Y Axis"), "UCSAXISY", CadIconId::UcsAxisY);
    command(tl("Rotate by an &Angle"), "UCSROTATE", CadIconId::UcsAngle);
    menu->addSeparator();
    command(tl("&Save Current UCS..."), "UCSSAVE", CadIconId::UcsSave);
    if (all) {
        command(tl("N&amed UCS..."), "UCSMAN", CadIconId::NamedUcs);
    }
}

bool MainWindow::canChangeUcs() {
    if (document_.currentSpace().isModel()) {
        return true;
    }
    appendHistory(tl("The coordinate system can be changed only in the model."));
    return false;
}

void MainWindow::useUcs(const model::Ucs& ucs) {
    const auto& state = document_.ucsState();
    if (!canChangeUcs() || state.current == ucs) {
        return;
    }
    undoStack_.executeAndPush(std::make_unique<core::commands::SetUcsCommand>(state.changedTo(ucs)), document_);
    const auto name = document_.ucsState().nameOfCurrent();
    appendHistory(
        ucs.isWorld() ? tl("The world coordinate system is current.")
                      : tl("UCS “%1” is current.").arg(QString::fromStdString(name))
    );
}

void MainWindow::showPlan(core::geometry::Angle level) {
    if (canvasWidget_ == nullptr || !document_.currentSpace().isModel()) {
        appendHistory(tl("The view can be turned only in the model."));
        return;
    }
    canvasWidget_->turnView(level);
    appendHistory(level.radians() == 0.0 ? tl("The view lies along the world axes.") : tl("The view lies along the current UCS."));
}

void MainWindow::saveUcs() {
    if (!canChangeUcs()) {
        return;
    }
    const auto& state = document_.ucsState();
    const auto known = QString::fromStdString(state.nameOfCurrent());
    bool accepted = false;
    const auto name = QInputDialog::getText(
        this, tl("Save the UCS"), tl("Name of the coordinate system:"), QLineEdit::Normal,
        known.isEmpty() ? freeUcsName(state) : known, &accepted
    ).trimmed();
    if (!accepted || name.isEmpty()) {
        return;
    }
    undoStack_.executeAndPush(std::make_unique<core::commands::SetUcsCommand>(state.savedAs(name.toStdString())), document_);
    appendHistory(tl("UCS “%1” saved.").arg(name));
}

void MainWindow::openNamedUcs() {
    if (!canChangeUcs()) {
        return;
    }
    NamedUcsDialog dialog{document_.ucsState(), document_.units(), this};
    dialog.exec();
    const auto& now = document_.ucsState();
    if (dialog.state().named != now.named || !(dialog.state().current == now.current)) {
        undoStack_.executeAndPush(std::make_unique<core::commands::SetUcsCommand>(dialog.state()), document_);
    }
}

} // namespace microcad::ui
