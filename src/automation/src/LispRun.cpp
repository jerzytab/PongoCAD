#include <pongocad/automation/LispRun.hpp>

#include <pongocad/automation/ScriptLibrary.hpp>

#include "Said.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSemaphore>
#include <QStringDecoder>
#include <QThread>

#include <algorithm>
#include <utility>

namespace pongocad::automation {

namespace {

/// Old files are not in UTF-8.
std::string readable(const QByteArray& bytes) {
    QStringDecoder utf8{QStringDecoder::Utf8};
    QString text = utf8.decode(bytes);
    if (utf8.hasError()) {
        QStringDecoder local{QStringDecoder::System};
        text = local.decode(bytes);
        if (local.hasError()) {
            text = QString::fromLatin1(bytes);
        }
    }
    return text.toStdString();
}

QString shown(const std::string& text) { return QString::fromStdString(text); }

} // namespace

bool isLispFile(const QString& path) { return path.endsWith(QStringLiteral(".lsp"), Qt::CaseInsensitive); }

QString lispFailureText(const lisp::Failure& failure) {
    using Kind = lisp::Failure::Kind;
    const QString subject = shown(failure.subject);
    QString out;
    switch (failure.kind) {
        case Kind::Quit: return {};
        case Kind::Stopped: return said("The program was stopped.");
        case Kind::Refused: out = shown(failure.message); break;
        case Kind::NoFunction:
            out = subject.startsWith(QStringLiteral("VLA")) || subject.startsWith(QStringLiteral("VLR"))
                      ? said("PongoCAD does not have the function %1. It belongs to Visual LISP, which works only in AutoCAD.").arg(subject)
                      : said("PongoCAD does not have the function %1, or the program did not load a file that defines it.").arg(subject);
            break;
        case Kind::Syntax: out = said("The file is not correct AutoLISP: %1").arg(shown(failure.message)); break;
        case Kind::Wrong: out = said("AutoLISP error: %1").arg(shown(failure.message)); break;
    }
    return failure.line > 0 ? out + said(" (line %1)").arg(failure.line) : out;
}

ScriptFile inspectLisp(ScriptSource source) {
    ScriptFile out{std::move(source)};
    const auto found = lisp::commandsIn(readable(out.source.text));
    if (!found) {
        out.error = lispFailureText(found.error());
        out.errorLine = found.error().line;
        return out;
    }
    std::ranges::transform(*found, std::back_inserter(out.commands), [](const auto& command) {
        return ScriptCommand{shown(command.name), shown(command.title)};
    });
    return out;
}

/// Called on the thread of the interpreter; has everything done by the window and waits for it.
class LispRun::Host final : public lisp::Host {
public:
    Host(LispRun& run, Desk desk, QString folder) : run_{run}, desk_{std::move(desk)}, folder_{std::move(folder)} {}

    void print(std::string_view text) override {
        const auto line = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
        atOnce([&] { emit run_.printed(line); });
    }
    lisp::Answer ask(const lisp::Question& question) override {
        return wait<lisp::Answer>([&] { emit run_.asked(question); });
    }
    void command(const std::vector<lisp::CommandInput>& inputs) override {
        (void)wait<lisp::Answer>([&] { emit run_.commandGiven(inputs); });
    }
    lisp::Variable variable(const std::string& name) override {
        lisp::Variable out;
        atOnce([&] { out = desk_.variable(name); });
        return out;
    }
    bool setVariable(const std::string& name, const lisp::Variable& value) override {
        bool out = false;
        atOnce([&] { out = desk_.setVariable(name, value); });
        return out;
    }
    std::optional<lisp::ObjectName> lastObject() override {
        std::optional<lisp::ObjectName> out;
        atOnce([&] { out = desk_.lastObject(); });
        return out;
    }
    void withDrawing(const std::function<void(lisp::Drawing&)>& work) override {
        if (left_) {
            throw lisp::Stopped{}; // the drawing is another one now
        }
        atOnce([&] {
            if (desk_.drawing != nullptr && !left_) {
                work(*desk_.drawing);
            }
        });
    }
    std::optional<std::string> chooseFile(const lisp::FileQuestion& question) override {
        std::optional<QString> out;
        atOnce([&] { out = desk_.chooseFile ? desk_.chooseFile(question) : std::nullopt; });
        return out ? std::optional{QDir::toNativeSeparators(*out).toStdString()} : std::nullopt;
    }
    std::optional<std::string> environment(const std::string& name) override {
        const auto value = qEnvironmentVariable(name.c_str());
        return value.isEmpty() ? std::nullopt : std::optional{value.toStdString()};
    }
    void alert(std::string_view text) override {
        const auto line = QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
        atOnce([&] { desk_.alert(line); });
    }

    std::optional<std::string> findFile(const std::string& name) override {
        const QString wanted = QDir::fromNativeSeparators(shown(name));
        for (const QString& folder : {QString{}, beside_, folder_}) {
            const QFileInfo file{folder.isEmpty() ? wanted : QDir{folder}.filePath(wanted)};
            if (!wanted.isEmpty() && (!folder.isEmpty() || file.isAbsolute()) && file.isFile()) {
                return QDir::toNativeSeparators(file.absoluteFilePath()).toStdString();
            }
        }
        return std::nullopt;
    }
    std::optional<std::string> sourceOf(const std::string& name) override {
        const auto path = QFileInfo{shown(name)}.suffix().isEmpty() ? findFile(name + ".lsp") : findFile(name);
        const auto source = path ? ScriptLibrary::readSource(shown(*path)) : std::nullopt;
        return source ? std::optional{readable(source->text)} : std::nullopt;
    }

    // From here on for the thread of the window.

    void lookBeside(const QString& file) { beside_ = file.isEmpty() ? QString{} : QFileInfo{file}.absolutePath(); }
    void begin() {
        left_ = false;
        const QMutexLocker locked{&lock_};
        reply_.reset();
    }
    void reply(std::variant<lisp::Answer, lisp::Stopped, lisp::Refused> with) {
        const QMutexLocker locked{&lock_};
        if (waiting_) {
            waiting_ = false;
            reply_ = std::move(with);
            ready_.release();
        }
    }
    void leaveDrawing() { left_ = true; }
    void close() {
        closed_ = true;
        reply(lisp::Stopped{});
        done_.release(); // what was to be done at once may never be
    }

private:
    /// Has something done that needs no thinking of the user (except to read a message).
    template <typename Work>
    void atOnce(Work work) {
        if (closed_) {
            throw lisp::Stopped{};
        }
        // Held by both, as the window may go away in between.
        auto alive = std::make_shared<std::atomic<bool>>(true);
        QMetaObject::invokeMethod(&run_, [this, alive, &work] {
            if (*alive && !closed_) {
                work();
                done_.release();
            }
        }, Qt::QueuedConnection);
        done_.acquire();
        *alive = false;
        if (closed_) {
            throw lisp::Stopped{};
        }
    }

    template <typename Out, typename Work>
    Out wait(Work work) {
        if (left_) {
            throw lisp::Stopped{};
        }
        {
            const QMutexLocker locked{&lock_};
            waiting_ = true;
        }
        atOnce([&] {
            if (left_) { // meanwhile
                reply(lisp::Stopped{});
            } else {
                work();
            }
        });
        ready_.acquire();
        const QMutexLocker locked{&lock_};
        auto reply = std::exchange(reply_, std::nullopt).value();
        if (std::holds_alternative<lisp::Stopped>(reply)) {
            throw lisp::Stopped{};
        }
        if (auto* refused = std::get_if<lisp::Refused>(&reply)) {
            throw std::move(*refused);
        }
        return std::get<Out>(std::move(reply));
    }

    LispRun& run_;
    Desk desk_;
    QString folder_;
    QString beside_{};
    QMutex lock_{};
    QSemaphore ready_{}; ///< there is a reply
    QSemaphore done_{};
    bool waiting_{false};
    std::optional<std::variant<lisp::Answer, lisp::Stopped, lisp::Refused>> reply_{};
    std::atomic<bool> left_{false};
    std::atomic<bool> closed_{false};
};

class LispRun::Worker final : public QThread {
public:
    explicit Worker(std::function<Outcome()> work) : work_{std::move(work)} {
        constexpr unsigned kStack = 256U * 1024U * 1024U; // only what is used is taken
        setStackSize(kStack);
    }
    [[nodiscard]] const Outcome& outcome() const noexcept { return outcome_; }

private:
    void run() override { outcome_ = work_(); }

    std::function<Outcome()> work_;
    Outcome outcome_{};
};

LispRun::LispRun(Desk desk, QString folder, QObject* parent)
    : QObject{parent}
    , host_{std::make_unique<Host>(*this, std::move(desk), std::move(folder))}
    , interpreter_{std::make_unique<lisp::Interpreter>(*host_, lisp::Limits{.depth = 20'000})} {}

LispRun::~LispRun() {
    if (worker_) {
        host_->close();
        interpreter_->stop();
        worker_->wait();
    }
}

void LispRun::begin(std::function<Outcome()> work, const QString& file) {
    if (worker_) {
        return;
    }
    interpreter_->ready();
    host_->begin();
    host_->lookBeside(file);
    worker_ = std::make_unique<Worker>(std::move(work));
    connect(worker_.get(), &QThread::finished, this, &LispRun::finish, Qt::QueuedConnection);
    worker_->start();
}

void LispRun::finish() {
    if (!worker_) {
        return;
    }
    worker_->wait();
    const auto outcome = worker_->outcome();
    worker_.reset(); // whoever hears of the end may begin again
    emit ended(outcome ? shown(*outcome) : QString{}, outcome ? nullptr : &outcome.error());
}

void LispRun::start(const ScriptSource& source, const QString& command) {
    if (worker_) {
        return;
    }
    const auto before = loaded_.constFind(source.path);
    const bool known = !command.isEmpty() && before != loaded_.constEnd() && *before == source.text && defines(command);
    if (!known) {
        loaded_.insert(source.path, source.text);
    }
    begin([this, known, text = readable(source.text), name = command.toStdString()]() -> Outcome {
        if (!known) {
            if (auto read = interpreter_->run(text); !read || name.empty()) {
                return read;
            }
        }
        return interpreter_->runCommand(name);
    }, source.path);
}

void LispRun::evaluate(const QString& expression) {
    begin([this, text = expression.toStdString()] { return interpreter_->run(text); }, {});
}

void LispRun::call(const QString& command) {
    begin([this, name = command.toStdString()] { return interpreter_->runCommand(name); }, {});
}

bool LispRun::defines(const QString& command) const { return worker_ == nullptr && interpreter_->hasCommand(command.toStdString()); }

void LispRun::forget(const QString& command) {
    if (defines(command)) {
        interpreter_->ready(); // the last program may have been stopped
        (void)interpreter_->run("(setq c:" + command.toStdString() + " nil)");
    }
}

void LispRun::answer(const lisp::Answer& answer) { host_->reply(answer); }
void LispRun::commandDone() { host_->reply(lisp::Answer{}); }
void LispRun::refuse(const QString& why) { host_->reply(lisp::Refused{why.toStdString()}); }

void LispRun::stop(Stop why) {
    if (!worker_) {
        return;
    }
    if (why == Stop::DrawingLeft) {
        host_->leaveDrawing();
    }
    interpreter_->stop();
    host_->reply(lisp::Stopped{});
}

} // namespace pongocad::automation
