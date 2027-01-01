#include "LispDesk.hpp"

#include "Translated.hpp"

#include <pongocad/automation/LispTool.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/tools/ToolInput.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QScopedValueRollback>

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <span>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
using lisp::CommandInput;

namespace {

QString numberText(double value) { return QString::number(value, 'g', 17); }

std::vector<std::uint64_t> valuesOf(std::span<const model::EntityId> ids) {
    std::vector<std::uint64_t> out;
    std::ranges::transform(ids, std::back_inserter(out), &model::EntityId::value);
    return out;
}

QString shownInput(const CommandInput& input) {
    if (const auto* text = std::get_if<std::string>(&input)) {
        return QString::fromStdString(*text);
    }
    if (const auto* number = std::get_if<double>(&input)) {
        return QString::number(*number, 'g', 8);
    }
    const auto* point = std::get_if<lisp::Point>(&input);
    return point != nullptr ? QStringLiteral("%1,%2").arg((*point)[0]).arg((*point)[1]) : QString{};
}

} // namespace

LispDesk::LispDesk(Window window, const QString& folder, QObject* parent)
    : QObject{parent}
    , window_{std::move(window)}
    , variables_{window_.canvas, window_.document, window_.undo}
    , spoken_{SpokenCommands::Desk{window_.canvas, window_.document, window_.undo, variables_}}
    , drawing_{window_.canvas, window_.document, window_.undo, spoken_}
    , run_{
          automation::LispRun::Desk{
              .variable = [this](const std::string& name) { return variables_.get(name); },
              .setVariable = [this](const std::string& name, const lisp::Variable& value) { return variables_.set(name, value); },
              .lastObject = [this]() -> std::optional<lisp::ObjectName> {
                  const auto last = spoken_.selected("L");
                  return last && !last->empty() ? std::optional{lisp::ObjectName{last->front()}} : std::nullopt;
              },
              .alert = [this](const QString& text) {
                  flush();
                  window_.alert(text);
              },
              .chooseFile = [this](const lisp::FileQuestion& question) { return window_.chooseFile(question); },
              .drawing = &drawing_,
          },
          folder
      } {
    connect(&run_, &automation::LispRun::printed, this, &LispDesk::print);
    connect(&run_, &automation::LispRun::asked, this, &LispDesk::ask);
    connect(&run_, &automation::LispRun::commandGiven, this, &LispDesk::take);
    connect(&run_, &automation::LispRun::ended, this, &LispDesk::end);
    connect(&window_.canvas, &CanvasWidget::givenUp, this, [this] {
        if (isRunning() && !giving_) {
            waiting_ = false;
            run_.stop();
        }
    });
    // Not from within what the user has just done.
    connect(&window_.canvas, &CanvasWidget::toolStepped, this, &LispDesk::goOn);
    connect(&window_.canvas, &CanvasWidget::selectionChanged, this, [this] {
        if (!window_.canvas.isSelectingForTool()) {
            return;
        }
        goOn();
        if (oneObject_ && !window_.canvas.selectedEntityIds().empty()) {
            oneObject_ = false;
            // Not at once: the canvas may be painting now.
            QMetaObject::invokeMethod(&window_.canvas, [&canvas = window_.canvas] {
                if (canvas.isSelectingForTool() && canvas.activeDrawTool() == ActiveDrawTool::LispQuestion) {
                    canvas.finishActiveTool();
                }
            }, Qt::QueuedConnection);
        }
    });
}

void LispDesk::run(const automation::ScriptSource& source, const QString& command) {
    if (begin(command.isEmpty() ? QStringLiteral("LISP") : command)) {
        path_ = source.path;
        run_.start(source, command);
    }
}

void LispDesk::evaluate(const QString& expression) {
    if (begin(QStringLiteral("LISP"))) {
        showsValue_ = true;
        run_.evaluate(expression);
    }
}

void LispDesk::call(const QString& command) {
    if (begin(command)) {
        run_.call(command);
    }
}

bool LispDesk::begin(const QString& what) {
    if (isRunning()) {
        window_.say(tl("Another AutoLISP program is still running. Esc stops it."));
        return false;
    }
    what_ = what;
    showsValue_ = false;
    left_.clear();
    speaking_.reset();
    corner_.reset();
    crossing_.reset();
    waiting_ = false;
    asking_ = false;
    window_.undo.openGroup();
    return true;
}

void LispDesk::leave(bool drawing) {
    if (drawing) {
        drawing_.forget();
    }
    if (!isRunning()) {
        return;
    }
    waiting_ = false;
    left_.clear();
    run_.stop(automation::LispRun::Stop::DrawingLeft);
    window_.undo.closeGroup(what_.toStdString());
}

void LispDesk::end(const QString& value, const lisp::Failure* failure) {
    flush();
    window_.undo.closeGroup(what_.toStdString());
    drawing_.dropUnfinished();
    if (trimAsked_) {
        window_.canvas.toolSettings().trimAsksForEdges = *std::exchange(trimAsked_, std::nullopt);
    }
    if (failure != nullptr) {
        // A program that says itself how it ended needs no second word about Esc.
        const bool quiet = failure->told && failure->kind == lisp::Failure::Kind::Stopped;
        if (const auto text = automation::lispFailureText(*failure); !text.isEmpty() && !quiet) {
            window_.say(QStringLiteral("%1: %2").arg(what_, text));
        }
    } else if (showsValue_ && !value.isEmpty()) {
        window_.say(value);
    }
    const auto path = std::exchange(path_, {});
    if (path.isEmpty()) {
        // not from a file
    } else if (failure == nullptr || failure->kind == lisp::Failure::Kind::Quit) {
        window_.ended(path, {}, 0);
    } else if (failure->kind == lisp::Failure::Kind::Stopped) {
        window_.stopped(path);
    } else {
        window_.ended(path, automation::lispFailureText(*failure), failure->line);
    }
    window_.canvas.update();
}

void LispDesk::print(const QString& text) {
    line_ += text;
    for (auto at = line_.indexOf(QLatin1Char{'\n'}); at >= 0; at = line_.indexOf(QLatin1Char{'\n'})) {
        if (at > 0) {
            window_.say(line_.left(at));
        }
        line_.remove(0, at + 1);
    }
}

void LispDesk::flush() {
    if (!line_.trimmed().isEmpty()) {
        window_.say(line_);
    }
    line_.clear();
}

void LispDesk::ask(const lisp::Question& question) {
    flush();
    oneObject_ = question.oneObject;
    const QScopedValueRollback giving{giving_, true};
    window_.canvas.askAside(std::make_unique<automation::LispTool>(
        question,
        [this](const lisp::Answer& answer) {
            if (const auto* point = std::get_if<lisp::Point>(&answer)) {
                variables_.setLastPoint(*point);
            }
            run_.answer(answer);
        },
        [this] { run_.stop(); }
    ));
}

void LispDesk::take(const std::vector<CommandInput>& inputs) {
    flush();
    if (inputs.empty()) { // Esc
        speaking_.reset();
        const QScopedValueRollback giving{giving_, true};
        if (window_.canvas.activeDrawTool() != ActiveDrawTool::None) {
            window_.canvas.cancelActiveTool();
        }
        run_.commandDone();
        return;
    }
    left_.assign(inputs.begin(), inputs.end());
    isFirst_ = true;
    giveOn();
}

void LispDesk::goOn() {
    if (!waiting_ || giving_ || !isRunning()) {
        return;
    }
    waiting_ = false;
    QMetaObject::invokeMethod(this, [this] {
        if (isRunning()) {
            giveOn();
        }
    }, Qt::QueuedConnection);
}

void LispDesk::wait() { waiting_ = true; }

void LispDesk::giveOn() {
    try {
        const QScopedValueRollback giving{giving_, true};
        while (!left_.empty() && !waiting_ && !asking_) {
            const auto input = std::move(left_.front());
            left_.pop_front();
            give(input);
            isFirst_ = false;
        }
    } catch (const lisp::Refused& refused) {
        left_.clear();
        speaking_.reset();
        const QScopedValueRollback giving{giving_, true};
        window_.canvas.cancelActiveTool();
        run_.refuse(QString::fromStdString(refused.message));
        return;
    }
    if (!waiting_ && !asking_) {
        run_.commandDone();
    }
}

void LispDesk::give(const CommandInput& input) {
    auto& canvas = window_.canvas;
    if (speaking_) {
        speaking_->given.push_back(input);
        speak();
        return;
    }
    if (canvas.activeDrawTool() != ActiveDrawTool::None) {
        if (std::holds_alternative<lisp::Pause>(input)) {
            wait();
        } else if (canvas.isSelectingForTool()) {
            giveToSelection(input);
        } else {
            giveToTool(input);
        }
        return;
    }
    const auto* text = std::get_if<std::string>(&input);
    if (text != nullptr && !text->empty()) {
        startCommand(*text);
    } else if (text == nullptr && !std::holds_alternative<lisp::Pause>(input)) {
        throw lisp::Refused{tl("No command takes “%1”: the last one is over.").arg(shownInput(input)).toStdString()};
    }
}

bool LispDesk::isAnswerToLast(const std::string& word) {
    const bool yes = word == "Y" || word == "YES";
    const auto last = std::exchange(last_, {});
    if ((!yes && word != "N" && word != "NO") || (last != "STYLE" && last != "MIRROR")) {
        return false; // for a style: whether the letters go down, asked for with fonts of AutoCAD only
    }
    if (last == "MIRROR" && yes && !mirrored_.empty()) { // erase the source objects?
        window_.undo.executeAndPush(std::make_unique<core::commands::RemoveEntitiesCommand>(mirrored_), window_.document);
    }
    return true;
}

void LispDesk::startCommand(const std::string& typed) {
    auto name = plainWord(typed);
    const bool plain = name.starts_with('-');
    if (plain) {
        name.erase(0, 1);
    }
    if (isAnswerToLast(name)) {
        return;
    }
    auto& canvas = window_.canvas;
    if (const auto selected = canvas.selectedEntityIds(); !selected.empty()) {
        spoken_.remember(valuesOf(selected));
        canvas.clearSelection();
    }
    if (SpokenCommands::knows(name)) {
        speaking_ = Spoken{name};
        speak();
        return;
    }
    const auto commands = tools::standardCommands();
    const auto* info = plain ? tools::findTypedCommand(commands, "_-" + name) : nullptr;
    if (info == nullptr) {
        info = tools::findTypedCommand(commands, "_" + name);
    }
    if (info == nullptr) {
        info = tools::findTypedCommand(commands, name);
    }
    const auto english = info != nullptr ? QString::fromUtf8(info->name.data(), static_cast<qsizetype>(info->name.size())) : QString{};
    if (english == QStringLiteral("TRIM") || english == QStringLiteral("EXTEND")) {
        auto& asks = canvas.toolSettings().trimAsksForEdges; // as programs have always known it
        trimAsked_ = trimAsked_.value_or(asks);
        asks = true;
    }
    last_ = english.toStdString();
    taken_ = 0;
    if (info == nullptr || !window_.startCommand(english)) {
        throw lisp::Refused{tl("there is no command “%1”.").arg(QString::fromStdString(typed)).toStdString()};
    }
}

void LispDesk::speak() {
    const auto outcome = spoken_.run(speaking_->name, speaking_->given);
    if (outcome.done) {
        last_ = speaking_->name == "ST" ? "STYLE" : speaking_->name;
        speaking_.reset();
        return;
    }
    if (!outcome.ask) {
        return;
    }
    // A pause within such a command: the answer goes in its place.
    asking_ = true;
    window_.canvas.askAside(std::make_unique<automation::LispTool>(
        lisp::Question{.kind = *outcome.ask},
        [this](const lisp::Answer& answer) {
            CommandInput& place = speaking_->given.back();
            if (const auto* point = std::get_if<lisp::Point>(&answer)) {
                place = *point;
            } else if (const auto* number = std::get_if<double>(&answer)) {
                place = *number;
            } else {
                const auto* text = std::get_if<std::string>(&answer);
                place = text != nullptr ? *text : std::string{};
            }
            asking_ = false;
            QMetaObject::invokeMethod(this, [this] {
                if (isRunning() && speaking_) {
                    left_.push_front(std::move(speaking_->given.back()));
                    speaking_->given.pop_back();
                    giveOn();
                }
            }, Qt::QueuedConnection);
        },
        [this] { run_.stop(); }
    ));
}

void LispDesk::giveToSelection(const CommandInput& input) {
    auto& canvas = window_.canvas;
    const auto select = [&](const std::vector<std::uint64_t>& values) {
        std::vector<model::EntityId> ids;
        std::ranges::transform(values, std::back_inserter(ids), [](auto value) { return model::EntityId{value}; });
        canvas.selectAlso(ids);
    };
    if (const auto* object = std::get_if<lisp::Pointed>(&input)) {
        select({object->object.id});
        return;
    }
    if (const auto* objects = std::get_if<std::vector<lisp::ObjectName>>(&input)) {
        std::vector<std::uint64_t> values;
        std::ranges::transform(*objects, std::back_inserter(values), &lisp::ObjectName::id);
        select(values);
        return;
    }
    auto point = std::optional<geo::Vec2>{};
    if (const auto* given = std::get_if<lisp::Point>(&input)) {
        point = window_.document.ucs().toWorld({(*given)[0], (*given)[1]});
    }
    if (const auto* text = std::get_if<std::string>(&input)) {
        const auto word = plainWord(*text);
        if (word.empty()) {
            corner_.reset();
            crossing_.reset();
            spoken_.remember(valuesOf(canvas.selectedEntityIds()));
            const auto selected = canvas.selectedEntityIds();
            mirrored_.assign(selected.begin(), selected.end());
            canvas.finishActiveTool();
            return;
        }
        if (word == "W" || word == "WINDOW" || word == "C" || word == "CROSSING") {
            crossing_ = word.front() == 'C';
            return;
        }
        if (const auto found = spoken_.selected(word)) {
            select(*found);
            return;
        }
        const auto parsed = tools::parseToolInput(word, window_.document.units());
        if (const auto* typed = std::get_if<tools::AbsolutePointInput>(&parsed)) {
            point = typed->world ? typed->point : window_.document.ucs().toWorld(typed->point);
        } else if (canvas.submitToolInput(QStringLiteral("_") + QString::fromStdString(word))) {
            return;
        }
    }
    if (!point) {
        throw lisp::Refused{tl("“%1” does not select anything.").arg(shownInput(input)).toStdString()};
    }
    if (corner_) {
        const auto from = *std::exchange(corner_, std::nullopt);
        const bool crossing = std::exchange(crossing_, std::nullopt).value_or(point->x < from.x);
        const auto found = canvas.objectsIn(geo::BoundingBox::fromTwoPoints(from, *point), crossing);
        canvas.selectAlso(found);
    } else if (const auto found = crossing_ ? std::nullopt : canvas.objectAt(*point)) {
        canvas.selectAlso(std::array{*found});
    } else {
        corner_ = point;
    }
}

void LispDesk::giveToTool(const CommandInput& input) {
    auto& canvas = window_.canvas;
    const auto toWorld = [&](const lisp::Point& point) { return window_.document.ucs().toWorld({point[0], point[1]}); };
    if (const auto* point = std::get_if<lisp::Point>(&input)) {
        ++taken_;
        variables_.setLastPoint(*point);
        canvas.givePoint(toWorld(*point));
        return;
    }
    if (const auto* object = std::get_if<lisp::Pointed>(&input)) {
        canvas.givePicked(model::EntityId{object->object.id}, object->at ? std::optional{toWorld(*object->at)} : std::nullopt);
        return;
    }
    if (std::holds_alternative<std::vector<lisp::ObjectName>>(input)) {
        throw lisp::Refused{tl("the command does not take “%1” now.").arg(QStringLiteral("<Selection set>")).toStdString()};
    }
    const auto* text = std::get_if<std::string>(&input);
    if (last_ == "STRETCH" && text != nullptr) {
        // Here the window is asked for at once, and there is no selecting to end.
        const auto option = plainWord(*text);
        if ((taken_ == 0 && (option == "C" || option == "CROSSING" || option == "W")) || (taken_ == 2 && option.empty())) {
            return;
        }
    }
    ++taken_;
    const auto typed = text != nullptr ? QString::fromStdString(*text) : numberText(std::get<double>(input));
    if (typed.isEmpty()) {
        canvas.finishActiveTool();
        return;
    }
    if (canvas.takesText()) {
        (void)canvas.submitToolInput(typed);
        return;
    }
    const auto word = QString::fromStdString(plainWord(typed.toStdString()));
    const auto parsed = tools::parseToolInput(word.toStdString(), window_.document.units());
    if (const auto* point = std::get_if<tools::AbsolutePointInput>(&parsed)) {
        // Not as the offset that typed numbers may mean.
        const auto place = point->world ? point->point : window_.document.ucs().toWorld(point->point);
        canvas.givePoint(place);
        return;
    }
    // The words of commands are English in programs, with the mark for it or without.
    if (!canvas.submitToolInput(std::holds_alternative<tools::KeywordInput>(parsed) ? QStringLiteral("_") + word : typed) && !canvas.submitToolInput(typed)) {
        if (const auto last = word == QStringLiteral("L") || word == QStringLiteral("LAST") ? spoken_.selected("L") : std::nullopt; last && !last->empty()) {
            canvas.givePicked(model::EntityId{last->front()}, std::nullopt);
            return;
        }
        if (last_ == "PEDIT" && taken_ == 2 && word.startsWith(QLatin1Char{'Y'})) {
            return; // a line becomes a polyline without a question
        }
        // Old programs leave FILLET after its radius, as it once ended there.
        const auto commands = tools::standardCommands();
        if (isFirst_ && text != nullptr && (SpokenCommands::knows(word.toStdString()) || tools::findTypedCommand(commands, "_" + word.toStdString()) != nullptr)) {
            canvas.cancelActiveTool();
            startCommand(*text);
            return;
        }
        throw lisp::Refused{tl("the command does not take “%1” now.").arg(typed).toStdString()};
    }
}

} // namespace pongocad::ui
