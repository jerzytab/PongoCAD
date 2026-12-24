// QUICKCALC: the calculator beside the drawing and the running command.

#include <microcad/ui/MainWindow.hpp>

#include "Translated.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/ui/CalculatorPanel.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>

#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QStackedWidget>

#include <cmath>
#include <utility>

namespace microcad::ui {

namespace geo = core::geometry;

namespace {

const QString kAreaKey = QStringLiteral("calculator/area");
const QString kFloatingKey = QStringLiteral("calculator/floating");
const QString kPlaceKey = QStringLiteral("calculator/place"); ///< when it floats

} // namespace

void MainWindow::setupCalculator() {
    calculatorPanel_ = new CalculatorPanel{this};
    const QSettings settings;
    const bool left = settings.value(kAreaKey).toInt() == Qt::LeftDockWidgetArea;
    addDockWidget(left ? Qt::LeftDockWidgetArea : Qt::RightDockWidgetArea, calculatorPanel_);
    calculatorPanel_->hide();
    connect(calculatorPanel_, &QDockWidget::dockLocationChanged, this, [](Qt::DockWidgetArea area) {
        if (area != Qt::NoDockWidgetArea) {
            QSettings{}.setValue(kAreaKey, static_cast<int>(area));
        }
    });
    connect(calculatorPanel_, &CalculatorPanel::fromDrawingRequested, this, [this](CalculatorPanel::FromDrawing what) {
        getForCalculator(static_cast<int>(what));
    });
    connect(calculatorPanel_, &CalculatorPanel::pasteRequested, this, [this](const QString& text) {
        if (centralStack_->currentWidget() != drawingPageWidget_) {
            return;
        }
        canvasWidget_->typeText(text);
        activateWindow();
        giveKeyboardToDrawing();
    });
    connect(calculatorPanel_, &CalculatorPanel::leftWithEscape, this, [this] {
        activateWindow();
        giveKeyboardToDrawing();
    });
}

void MainWindow::saveCalculatorPlace() const {
    if (!calculatorWasShown_) {
        return; // as it was saved before
    }
    QSettings settings;
    settings.setValue(kFloatingKey, calculatorPanel_->isFloating());
    if (calculatorPanel_->isFloating()) {
        settings.setValue(kPlaceKey, calculatorPanel_->geometry());
    }
}

bool MainWindow::isBehindTab(QDockWidget* panel) const {
    return isVisible() && !panel->isHidden() && !tabifiedDockWidgets(panel).isEmpty() && panel->visibleRegion().isEmpty();
}

void MainWindow::toggleCalculator() {
    if (!calculatorPanel_->isHidden() && !isBehindTab(calculatorPanel_)) {
        canvasWidget_->cancelPointRequest();
        saveCalculatorPlace();
        calculatorPanel_->hide();
        giveKeyboardToDrawing();
        return;
    }
    const bool first = !std::exchange(calculatorWasShown_, true);
    if (first) {
        calculatorPanel_->dockAt(dockWidgetArea(calculatorPanel_)); // now it is known what else is there
    }
    calculatorPanel_->show();
    if (first) {
        const QSettings settings;
        const auto place = settings.value(kPlaceKey).toRect();
        if (settings.value(kFloatingKey).toBool()) {
            calculatorPanel_->undock();
            if (place.isValid() && QGuiApplication::screenAt(place.center()) != nullptr) {
                calculatorPanel_->setGeometry(place);
            }
        } else {
            resizeDocks({calculatorPanel_}, {320}, Qt::Horizontal);
        }
    }
    calculatorPanel_->raise();
    calculatorPanel_->focusInput();
}

bool MainWindow::runBesideTool(const QString& name) {
    const auto commands = tools::standardCommands();
    const auto typed = name.trimmed().toUpper();
    const auto plain = (typed.startsWith(QLatin1Char{'\''}) ? typed.sliced(1) : typed).toStdString(); // 'QC, as in AutoCAD
    const auto* command = tools::findTypedCommand(commands, plain);
    const auto is = [&](std::string_view wanted) { return plain == wanted || (command != nullptr && command->name == wanted); };
    if (is("HELP")) { // also without a tool: it is not a command to repeat with Enter
        toggleHelp();
        return true;
    }
    if (canvasWidget_ == nullptr || canvasWidget_->activeDrawTool() == ActiveDrawTool::None) {
        return false;
    }
    if (command != nullptr && runViewBesideTool(command->name)) {
        return true;
    }
    if (is("QUICKCALC")) {
        toggleCalculator();
        return true;
    }
    if (is("AICHAT")) {
        toggleChat();
        return true;
    }
    return false;
}

void MainWindow::getForCalculator(int what) {
    using enum CalculatorPanel::FromDrawing;
    const auto kind = static_cast<CalculatorPanel::FromDrawing>(what);
    if (centralStack_->currentWidget() != drawingPageWidget_) {
        calculatorPanel_->showMessage(tl("Open a drawing first."), true);
        return;
    }
    QStringList prompts;
    if (kind == Point) {
        prompts = {tl("Calculator: click the point")};
    } else if (kind == Intersection) {
        prompts = {tl("Calculator: first point of the first line"), tl("Calculator: second point of the first line"),
                   tl("Calculator: first point of the second line"), tl("Calculator: second point of the second line")};
    } else {
        prompts = {tl("Calculator: click the first point"), tl("Calculator: click the second point")};
    }
    calculatorPanel_->showMessage(tl("Click in the drawing. Esc gives up."));
    canvasWidget_->requestPoints(prompts, [this, kind](const std::vector<geo::Vec2>& points) {
        if (points.empty()) {
            calculatorPanel_->showMessage({});
            return;
        }
        calculatorPanel_->showMessage({});
        const auto& first = points.front();
        const auto& last = points.back();
        if (kind == Point) {
            calculatorPanel_->insertValue({first.x, first.y, true});
        } else if (kind == Distance) {
            calculatorPanel_->insertValue({(last - first).length(), 0.0, false});
        } else if (kind == Angle) {
            const auto turn = (last - first).angle().normalizedTwoPi().degrees();
            calculatorPanel_->insertValue({turn, 0.0, false});
        } else {
            const auto one = points[1] - points[0];
            const auto two = points[3] - points[2];
            const double across = one.cross(two);
            if (std::abs(across) <= geo::kDefaultEps * one.length() * two.length()) {
                calculatorPanel_->showMessage(tl("The lines are parallel."), true);
                return;
            }
            const auto at = points[0] + one * ((points[2] - points[0]).cross(two) / across);
            calculatorPanel_->insertValue({at.x, at.y, true});
        }
    });
    activateWindow();
    giveKeyboardToDrawing();
}

} // namespace microcad::ui
