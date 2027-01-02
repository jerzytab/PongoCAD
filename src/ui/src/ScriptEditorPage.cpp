#include <pongocad/ui/ScriptEditorPage.hpp>

#include "CodeEdit.hpp"
#include "ScriptErrors.hpp"
#include "TerminalPanel.hpp"
#include "TextDifference.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/GitVersions.hpp>

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

const QString kBottomKey = QStringLiteral("scriptEditor/bottom"); ///< of ScriptEditorPage::Bottom
const QString kPartsKey = QStringLiteral("scriptEditor/parts");
const QString kFilesKey = QStringLiteral("scriptEditor/files");

QByteArray encoded(QString text, bool& utf8, bool crlf) {
    if (crlf) {
        text.replace(QLatin1Char{'\n'}, QStringLiteral("\r\n"));
    }
    if (!utf8) {
        QStringEncoder local{QStringEncoder::System};
        const QByteArray out = local.encode(text);
        if (decodedText(out).text == text || QStringDecoder{QStringDecoder::System}.decode(out) == text) {
            return out;
        }
        utf8 = true; // has letters that the old encoding does not know
    }
    return text.toUtf8();
}

bool samePath(const QString& a, const QString& b) {
    return QDir::cleanPath(a).compare(QDir::cleanPath(b), Qt::CaseInsensitive) == 0;
}

} // namespace

ScriptEditorPage::ScriptEditorPage(Actions actions, QString folder, QWidget* parent)
    : QWidget{parent}, actions_{std::move(actions)}, folder_{std::move(folder)} {
    setObjectName(QStringLiteral("ScriptEditorPage"));
    questions_ = {
        .open = [this] { return QFileDialog::getOpenFileNames(this, tl("Open Script"), folder_, tl("Scripts (*.py *.lsp)")); },
        .save = [this](const QString& proposed) { return QFileDialog::getSaveFileName(this, tl("Save Script"), proposed, tl("Scripts (*.py *.lsp)")); },
        .unsaved = [this](const QString& name) {
            QMessageBox box{QMessageBox::Warning, tl("Script Editor"), tl("Save changes to %1?").arg(name), QMessageBox::NoButton, this};
            const auto* save = box.addButton(tl("Save"), QMessageBox::AcceptRole);
            const auto* discard = box.addButton(tl("Don't Save"), QMessageBox::DestructiveRole);
            box.addButton(tl("Cancel"), QMessageBox::RejectRole);
            box.exec();
            return box.clickedButton() == save ? Unsaved::Save : box.clickedButton() == discard ? Unsaved::Discard : Unsaved::Cancel;
        },
        .overwrite = [this](const QString& name) {
            QMessageBox box{QMessageBox::Warning, tl("Script Editor"), tl("Another program has changed %1. Replace it with the text from here?").arg(name),
                            QMessageBox::NoButton, this};
            const auto* replace = box.addButton(tl("Replace"), QMessageBox::DestructiveRole);
            box.setDefaultButton(box.addButton(tl("Cancel"), QMessageBox::RejectRole));
            box.exec();
            return box.clickedButton() == replace;
        },
        .tell = [this](const QString& text) { QMessageBox::warning(this, tl("Script Editor"), text); },
    };

    pool_.setMaxThreadCount(1); // in the order of asking
    constexpr int kCopiedAfterMs = 3000;
    copying_ = new QTimer{this};
    copying_->setObjectName(QStringLiteral("scriptCopies"));
    copying_->setSingleShot(true);
    copying_->setInterval(kCopiedAfterMs);
    connect(copying_, &QTimer::timeout, this, &ScriptEditorPage::keepCopies);
    constexpr int kCheckedAfterMs = 800; // while the user types, half a word would be an error
    checking_ = new QTimer{this};
    checking_->setSingleShot(true);
    checking_->setInterval(kCheckedAfterMs);
    connect(checking_, &QTimer::timeout, this, &ScriptEditorPage::checkScripts);
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);
    tools_ = createTools();
    parts_ = new QSplitter{Qt::Vertical, this};
    parts_->setChildrenCollapsible(false);
    auto* writing = new QWidget{parts_};
    auto* writingLayout = new QVBoxLayout{writing};
    writingLayout->setContentsMargins(0, 0, 0, 0);
    writingLayout->setSpacing(2);
    edits_ = new QStackedWidget{writing};
    writingLayout->addWidget(edits_, 1);
    writingLayout->addWidget(createFind());
    under_ = new QStackedWidget{parts_};
    terminal_ = new TerminalPanel{{
        .folder = [this] { return page() != nullptr && page()->saved ? QFileInfo{page()->path}.absolutePath() : folder_; },
        .close = [this] { showBottom(Bottom::None); },
    }, under_};
    errors_ = new ScriptErrors{{
        .go = [this](const ScriptError& error) {
            if (error.script >= count()) {
                return;
            }
            setCurrent(error.script);
            auto& edit = *page()->edit;
            edit.setTextCursor(QTextCursor{edit.document()->findBlockByNumber(std::clamp(error.line, 1, edit.blockCount()) - 1)});
            edit.setFocus();
        },
        .close = [this] { showBottom(Bottom::None); },
    }, under_};
    under_->addWidget(terminal_);
    under_->addWidget(errors_);
    parts_->addWidget(writing);
    parts_->addWidget(under_);
    parts_->setStretchFactor(0, 2);
    parts_->setStretchFactor(1, 1);
    parts_->restoreState(QSettings{}.value(kPartsKey).toByteArray());
    connect(parts_, &QSplitter::splitterMoved, this, [this] { QSettings{}.setValue(kPartsKey, parts_->saveState()); });
    const int before = QSettings{}.value(kBottomKey).toInt();
    putBottom(before == static_cast<int>(Bottom::Terminal) ? Bottom::Terminal : before == static_cast<int>(Bottom::Errors) ? Bottom::Errors : Bottom::None);
    layout->addWidget(parts_, 1);
    auto* toTerminal = new QShortcut{QKeySequence{Qt::ALT | Qt::Key_F12}, this};
    toTerminal->setContext(Qt::WidgetWithChildrenShortcut);
    connect(toTerminal, &QShortcut::activated, this, [this] { toggleBottom(Bottom::Terminal); });
    state_ = new QLabel{this};
    state_->setObjectName(QStringLiteral("scriptState"));
    state_->setContentsMargins(8, 2, 8, 4);
    state_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    state_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

ScriptEditorPage::~ScriptEditorPage() { pool_.waitForDone(); }

QWidget* ScriptEditorPage::createTools() {
    auto* top = new QWidget{this};
    auto* layout = new QHBoxLayout{top};
    layout->setContentsMargins(6, 0, 6, 0);
    layout->setSpacing(2);
    const auto button = [&](CadIconId icon, const QString& tip, const char* name, auto&& pressed) {
        auto* out = new QToolButton{top};
        out->setObjectName(QLatin1String{name});
        out->setIcon(CadIcons::icon(icon, 16));
        out->setIconSize({16, 16});
        out->setAutoRaise(true);
        out->setToolTip(tip);
        out->setFocusPolicy(Qt::NoFocus);
        connect(out, &QToolButton::clicked, this, std::forward<decltype(pressed)>(pressed));
        layout->addWidget(out);
        return out;
    };
    auto* fresh = button(CadIconId::NewFile, tl("New script"), "scriptNew", [] {});
    auto* kinds = new QMenu{fresh};
    connect(kinds->addAction(tl("Program in &AutoLISP")), &QAction::triggered, this, [this] { newFile(false); });
    connect(kinds->addAction(tl("Script in &Python")), &QAction::triggered, this, [this] { newFile(true); });
    fresh->setMenu(kinds);
    fresh->setPopupMode(QToolButton::InstantPopup);
    button(CadIconId::OpenFile, tl("Open a script (Ctrl+O)"), "scriptOpen", [this] { openChosen(); });
    button(CadIconId::SaveFile, tl("Save the script (Ctrl+S)"), "scriptSave", [this] { (void)save(current_, false); });
    button(CadIconId::SearchMagnifier, tl("Find in the script (Ctrl+F)"), "scriptFind", [this] { showFind(); });
    button(CadIconId::PackageInstalled, tl("Keep the commands of the script after PongoCAD is closed"), "scriptInstall", [this] { install(); });
    layout->addStretch();
    button(CadIconId::ScriptStart, tl("Run on the open drawing (F5)"), "scriptStart", [this] { run(); });
    button(CadIconId::ChatStop, tl("Stop the running script"), "scriptStop", [this] { actions_.stop(); });
    return top;
}

QWidget* ScriptEditorPage::createFind() {
    find_ = new QWidget{this};
    auto* layout = new QHBoxLayout{find_};
    layout->setContentsMargins(8, 2, 8, 2);
    wanted_ = new QLineEdit{find_};
    wanted_->setObjectName(QStringLiteral("scriptWanted"));
    wanted_->setPlaceholderText(tl("Find in the script"));
    wanted_->setClearButtonEnabled(true);
    layout->addWidget(wanted_);
    connect(wanted_, &QLineEdit::returnPressed, this, [this] { find(false); });
    const auto key = [this](QKeySequence keys, auto&& pressed) {
        auto* shortcut = new QShortcut{keys, wanted_};
        shortcut->setContext(Qt::WidgetShortcut);
        connect(shortcut, &QShortcut::activated, this, std::forward<decltype(pressed)>(pressed));
    };
    key(QKeySequence{Qt::Key_Escape}, [this] {
        find_->hide();
        giveKeyboard();
    });
    key(QKeySequence{Qt::SHIFT | Qt::Key_Return}, [this] { find(true); });
    find_->hide();
    return find_;
}

ScriptEditorPage::Page* ScriptEditorPage::page() {
    return current_ >= 0 && current_ < count() ? &pages_[static_cast<std::size_t>(current_)] : nullptr;
}

QString ScriptEditorPage::name(int index) const { return QFileInfo{pages_[static_cast<std::size_t>(index)].path}.fileName(); }
bool ScriptEditorPage::isModified(int index) const { return pages_[static_cast<std::size_t>(index)].edit->document()->isModified(); }
QString ScriptEditorPage::tip(int index) const {
    const auto& page = pages_[static_cast<std::size_t>(index)];
    return page.saved ? QDir::toNativeSeparators(page.path) : tl("Not saved yet");
}

void ScriptEditorPage::setCurrent(int index) {
    if (index < 0 || index >= count()) {
        return;
    }
    current_ = index;
    showPage();
    actions_.changed();
}

void ScriptEditorPage::addPage(Page page, const QString& text) {
    page.edit = new CodeEdit{codeLanguageOf(page.path), edits_};
    page.edit->setPlainText(text);
    page.edit->document()->setModified(false);
    edits_->addWidget(page.edit);
    auto* edit = page.edit;
    connect(edit->document(), &QTextDocument::modificationChanged, this, [this] { actions_.changed(); });
    connect(edit->document(), &QTextDocument::contentsChanged, this, [this] {
        if (!copying_->isActive()) { // not begun anew, or long writing would never be copied
            copying_->start();
        }
        checking_->start();
    });
    connect(edit, &CodeEdit::changesFound, this, [this] { actions_.changed(); });
    connect(edit, &CodeEdit::cursorPositionChanged, this, [this, edit] {
        if (edit->errorLine() == 0) {
            const auto cursor = edit->textCursor();
            state_->setText(tl("Line %1, column %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1));
        }
    });
    connect(edit, &CodeEdit::wished, this, [this](CodeEdit::Wish wish) {
        using Wish = CodeEdit::Wish;
        switch (wish) {
            case Wish::New: newFile(this->page() != nullptr && this->page()->edit->language() == CodeLanguage::Python); break;
            case Wish::Open: openChosen(); break;
            case Wish::Save: (void)save(current_, false); break;
            case Wish::SaveAs: (void)save(current_, true); break;
            case Wish::Close: closeFile(current_); break;
            case Wish::Run: run(); break;
            case Wish::Find: showFind(); break;
            case Wish::FindNext: find(false); break;
            case Wish::FindPrevious: find(true); break;
            case Wish::Leave: actions_.leave(); break;
        }
    }, Qt::QueuedConnection); // closing deletes the one that asks for it
    pages_.push_back(std::move(page));
    readCommitted(pages_.back());
    setCurrent(count() - 1);
    checking_->start();
}

void ScriptEditorPage::showPage() {
    const auto* shown = page();
    if (shown == nullptr) {
        state_->clear();
        return;
    }
    edits_->setCurrentWidget(shown->edit);
    emit shown->edit->cursorPositionChanged(); // for the line below
}

void ScriptEditorPage::giveKeyboard() {
    if (const auto* shown = page()) {
        shown->edit->setFocus();
    }
}

void ScriptEditorPage::prepare() {
    if (!std::exchange(restored_, true)) {
        restoreFiles();
    }
    if (pages_.empty()) {
        newFile(false);
    }
}

void ScriptEditorPage::newFile(bool python) {
    restored_ = true;
    QString path;
    for (int number = 1; path.isEmpty() || std::ranges::any_of(pages_, [&](const auto& one) { return samePath(one.path, path); }) || QFileInfo::exists(path); ++number) {
        path = QDir{folder_}.filePath(QStringLiteral("%1%2.%3").arg(tl("script")).arg(number).arg(python ? QStringLiteral("py") : QStringLiteral("lsp")));
    }
    const auto text = python ? QStringLiteral(
        "import pongocad as pc\n\n\n@pc.command(\"MYCOMMAND\", title=\"%1\")\ndef my_command():\n    center = pc.ask_point(\"%2\")\n    pc.add_circle(center, 10)\n"
    ) : QStringLiteral(
        "(defun c:MYCOMMAND ( / center)\n  (setq center (getpoint \"\\n%2: \"))\n  (command \"_.CIRCLE\" center 10)\n  (princ)\n)\n"
    );
    addPage({.path = path, .isOwn = true}, python ? text.arg(tl("My command"), tl("Center point")) : QString{text}.replace(QStringLiteral("%2"), tl("Center point")));
    actions_.show();
}

void ScriptEditorPage::openChosen() {
    for (const auto& path : questions_.open()) {
        openFile(path);
    }
    actions_.show();
}

void ScriptEditorPage::openFile(const QString& path) {
    if (const int open = find(path); open >= 0) {
        setCurrent(open);
        return;
    }
    constexpr qint64 kLargest = 5'000'000;
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly)) {
        questions_.tell(tl("The file %1 cannot be read.").arg(QDir::toNativeSeparators(path)));
        return;
    }
    if (file.size() > kLargest) {
        questions_.tell(tl("The file %1 is too large for the editor.").arg(QDir::toNativeSeparators(path)));
        return;
    }
    const auto bytes = file.readAll();
    const auto [text, utf8] = decodedText(bytes);
    addPage({.path = QFileInfo{path}.absoluteFilePath(), .saved = true, .onDisk = bytes, .utf8 = utf8, .crlf = bytes.contains("\r\n")}, text);
}

void ScriptEditorPage::openCopy(const QString& path, const QByteArray& bytes) {
    const auto [text, utf8] = decodedText(bytes);
    addPage({.path = path, .utf8 = utf8, .crlf = bytes.contains("\r\n")}, text);
    actions_.show();
}

bool ScriptEditorPage::save(int index, bool elsewhere) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) {
        return false;
    }
    auto& page = pages_[static_cast<std::size_t>(index)];
    auto path = page.path;
    if (elsewhere || !page.saved) {
        (void)QDir{}.mkpath(QFileInfo{path}.absolutePath());
        path = questions_.save(path);
        if (path.isEmpty()) {
            return false;
        }
        if (!path.endsWith(QStringLiteral(".lsp"), Qt::CaseInsensitive) && !path.endsWith(QStringLiteral(".py"), Qt::CaseInsensitive)) {
            path += page.edit->language() == CodeLanguage::Lisp ? QStringLiteral(".lsp") : QStringLiteral(".py");
        }
    } else if (QFile now{path}; now.open(QIODevice::ReadOnly) && now.readAll() != page.onDisk && !questions_.overwrite(QFileInfo{path}.fileName())) {
        return false;
    }
    const auto bytes = encoded(page.edit->toPlainText(), page.utf8, page.crlf);
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        questions_.tell(tl("The file could not be saved: %1").arg(file.errorString()));
        return false;
    }
    page.path = QFileInfo{path}.absoluteFilePath();
    page.saved = true;
    page.onDisk = bytes;
    page.edit->setLanguage(codeLanguageOf(path));
    page.edit->document()->setModified(false);
    dropCopy(page);
    readCommitted(page);
    actions_.changed();
    rememberFiles();
    return true;
}

void ScriptEditorPage::reload(int index) {
    auto& page = pages_[static_cast<std::size_t>(index)];
    QFile file{page.path};
    if (!file.open(QIODevice::ReadOnly)) {
        questions_.tell(tl("The file %1 cannot be read.").arg(QDir::toNativeSeparators(page.path)));
        return;
    }
    page.onDisk = file.readAll();
    const auto [text, utf8] = decodedText(page.onDisk);
    page.utf8 = utf8;
    page.crlf = page.onDisk.contains("\r\n");
    const int line = page.edit->textCursor().blockNumber();
    QTextCursor all{page.edit->document()};
    all.select(QTextCursor::Document);
    all.insertText(text);
    page.edit->setTextCursor(QTextCursor{page.edit->document()->findBlockByNumber(std::min(line, page.edit->blockCount() - 1))});
    page.edit->document()->setModified(false);
    dropCopy(page);
    readCommitted(page);
    actions_.changed();
}

void ScriptEditorPage::closeFile(int index) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) {
        return;
    }
    auto& page = pages_[static_cast<std::size_t>(index)];
    if (page.edit->document()->isModified()) {
        setCurrent(index);
        actions_.show(); // to see what the question is about
        const auto answer = questions_.unsaved(name(index));
        if (answer == Unsaved::Cancel || (answer == Unsaved::Save && !save(index, false))) {
            return;
        }
    }
    dropCopy(page);
    auto* edit = page.edit;
    pages_.erase(pages_.begin() + index);
    edits_->removeWidget(edit);
    edit->deleteLater();
    current_ = std::min(current_ > index ? current_ - 1 : current_, count() - 1);
    actions_.closed(index);
    showPage();
    listErrors();
    rememberFiles();
    actions_.changed();
}

QString ScriptEditorPage::path(int index) const {
    const auto& page = pages_[static_cast<std::size_t>(index)];
    return page.saved ? page.path : QString{};
}

int ScriptEditorPage::find(const QString& path) const {
    const auto at = std::ranges::find_if(pages_, [&](const auto& page) { return page.saved && samePath(page.path, path); });
    return at != pages_.end() ? static_cast<int>(at - pages_.begin()) : -1;
}

QString ScriptEditorPage::text(int index) const { return pages_[static_cast<std::size_t>(index)].edit->toPlainText(); }

void ScriptEditorPage::readCommitted() {
    for (const auto& page : pages_) {
        readCommitted(page);
    }
}

void ScriptEditorPage::readCommitted(const Page& page) {
    if (!page.saved) {
        return;
    }
    pool_.start([this, path = page.path, edit = QPointer<CodeEdit>{page.edit}] {
        // A file that git does not follow yet is all new, and marking each line would tell nothing.
        const auto bytes = canHaveVersions(path) ? committedFile(path) : std::unexpected{QString{}};
        auto lines = bytes ? std::optional{linesOf(decodedText(*bytes).text)} : std::nullopt;
        QMetaObject::invokeMethod(this, [edit, lines = std::move(lines)] {
            if (edit) {
                edit->compareWith(lines);
            }
        }, Qt::QueuedConnection);
    });
}

void ScriptEditorPage::moveFile(int from, int to) {
    const auto* shown = page() != nullptr ? page()->edit : nullptr;
    auto moved = std::move(pages_[static_cast<std::size_t>(from)]);
    pages_.erase(pages_.begin() + from);
    pages_.insert(pages_.begin() + to, std::move(moved));
    listErrors();
    current_ = static_cast<int>(std::ranges::find(pages_, shown, [](const Page& one) -> const CodeEdit* { return one.edit; }) - pages_.begin());
    rememberFiles();
}

void ScriptEditorPage::undo() {
    if (const auto* shown = page()) {
        shown->edit->undo();
    }
}

void ScriptEditorPage::redo() {
    if (const auto* shown = page()) {
        shown->edit->redo();
    }
}

bool ScriptEditorPage::mayClose() {
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        const auto& page = pages_[static_cast<std::size_t>(i)];
        if (!page.edit->document()->isModified()) {
            continue;
        }
        setCurrent(i);
        actions_.show(); // to see what the question is about
        const auto answer = questions_.unsaved(QFileInfo{page.path}.fileName());
        if (answer == Unsaved::Cancel || (answer == Unsaved::Save && !save(i, false))) {
            return false;
        }
    }
    if (restored_) { // else what was open the last time was not even looked at
        rememberFiles();
    }
    return true;
}

void ScriptEditorPage::rememberFiles() const {
    QStringList paths;
    for (const auto& page : pages_) {
        if (page.saved) {
            paths << page.path;
        }
    }
    QSettings{}.setValue(kFilesKey, paths);
}

// Unlike those of drawings, which can be large, these copies are made a moment after each change.
void ScriptEditorPage::keepCopies() {
    for (auto& page : pages_) {
        const auto* text = page.edit->document();
        if (!text->isModified()) {
            dropCopy(page);
            continue;
        }
        if (page.copied == text->revision()) {
            continue;
        }
        if (page.copy.isEmpty()) {
            page.copy = actions_.newCopy ? actions_.newCopy() : QString{};
        }
        if (page.copy.isEmpty()) {
            continue;
        }
        const QJsonObject kept{
            {QStringLiteral("path"), page.path},
            {QStringLiteral("saved"), page.saved},
            {QStringLiteral("utf8"), page.utf8},
            {QStringLiteral("crlf"), page.crlf},
            {QStringLiteral("onDisk"), QString::fromLatin1(page.onDisk.toBase64())},
            {QStringLiteral("written"), page.edit->toPlainText()},
        };
        const auto bytes = QJsonDocument{kept}.toJson(QJsonDocument::Compact);
        QSaveFile file{page.copy};
        if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) {
            page.copied = text->revision();
        }
    }
}

void ScriptEditorPage::dropCopy(Page& page) {
    if (!page.copy.isEmpty()) {
        QFile::remove(page.copy);
        page.copy.clear();
    }
    page.copied = -1;
}

void ScriptEditorPage::dropCopies() {
    copying_->stop();
    std::ranges::for_each(pages_, dropCopy);
}

bool ScriptEditorPage::restoreCopy(const QString& file) {
    QFile copy{file};
    const auto kept = copy.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(copy.readAll()).object() : QJsonObject{};
    copy.close();
    const auto path = kept.value(QStringLiteral("path")).toString();
    if (path.isEmpty()) {
        questions_.tell(tl("The automatic copy of a script cannot be read: %1").arg(QDir::toNativeSeparators(file)));
        return false;
    }
    if (!std::exchange(restored_, true)) {
        restoreFiles();
    }
    const auto text = kept.value(QStringLiteral("written")).toString();
    const bool saved = kept.value(QStringLiteral("saved")).toBool();
    if (const int open = saved ? find(path) : -1; open >= 0) {
        setCurrent(open);
        QTextCursor all{page()->edit->document()}; // so the text of the file can be got back with undo
        all.select(QTextCursor::Document);
        all.insertText(text);
    } else {
        addPage({.path = path, .saved = saved}, text);
    }
    auto& shown = *page();
    // As it was then: saving asks when another program has changed the file since.
    shown.onDisk = QByteArray::fromBase64(kept.value(QStringLiteral("onDisk")).toString().toLatin1());
    shown.utf8 = kept.value(QStringLiteral("utf8")).toBool(true);
    shown.crlf = kept.value(QStringLiteral("crlf")).toBool();
    shown.edit->document()->setModified(true);
    keepCopies();
    if (shown.copied >= 0) {
        QFile::remove(file);
    } else {
        shown.copy = file; // goes away when the script is saved
    }
    return true;
}

void ScriptEditorPage::restoreFiles() {
    const auto paths = QSettings{}.value(kFilesKey).toStringList();
    for (const auto& path : paths) {
        if (QFileInfo::exists(path)) {
            openFile(path);
        }
    }
}

void ScriptEditorPage::run() {
    const auto* shown = page();
    if (shown == nullptr) {
        return;
    }
    shown->edit->markError(0);
    showMessage(tl("Running..."));
    actions_.run({shown->path, shown->edit->toPlainText().toUtf8()}, shown->isOwn);
}

void ScriptEditorPage::install() {
    const int index = current_;
    const auto* shown = page();
    if (shown != nullptr && ((shown->saved && !shown->edit->document()->isModified()) || save(index, false))) {
        actions_.install(pages_[static_cast<std::size_t>(index)].path);
    }
}

void ScriptEditorPage::showMessage(const QString& text) {
    state_->setText(text);
}

void ScriptEditorPage::showEnd(const QString& path, End end, const QString& problem, int line) {
    const auto at = std::ranges::find_if(pages_, [&](const auto& one) { return samePath(one.path, path); });
    if (at == pages_.end()) {
        return;
    }
    const auto index = static_cast<int>(at - pages_.begin());
    if (end != End::Stopped) { // knows more than looking into the text
        at->checked = at->ran = at->edit->document()->revision();
        at->error = problem;
        at->errorLine = line;
        listErrors();
    }
    if (end != End::Failed) {
        if (index == current_) {
            showMessage(end == End::Done ? tl("The script has ended.") : tl("The program was stopped."));
        }
        return;
    }
    setCurrent(index);
    at->edit->markError(line);
    showMessage({});
    showBottom(Bottom::Errors);
    giveKeyboard(); // to mend it at once
}

void ScriptEditorPage::showFind() {
    if (const auto* shown = page()) {
        if (const auto chosen = shown->edit->textCursor().selectedText(); !chosen.isEmpty() && !chosen.contains(QChar::ParagraphSeparator)) {
            wanted_->setText(chosen);
        }
    }
    find_->show();
    wanted_->setFocus();
    wanted_->selectAll();
}

void ScriptEditorPage::putBottom(Bottom wanted) {
    bottom_ = wanted;
    if (wanted != Bottom::None) {
        under_->setCurrentWidget(wanted == Bottom::Terminal ? static_cast<QWidget*>(terminal_) : errors_);
    }
    under_->setVisible(wanted != Bottom::None);
}

void ScriptEditorPage::showBottom(Bottom wanted) {
    if (wanted == bottom_) {
        return;
    }
    const int taken = wanted != Bottom::None ? actions_.takeBottom() : 0;
    putBottom(wanted);
    QSettings{}.setValue(kBottomKey, static_cast<int>(wanted));
    if (wanted == Bottom::None) {
        giveKeyboard();
    } else {
        if (taken > 0) {
            parts_->setSizes({std::max(1, parts_->height() - taken), taken});
        } else if (!QSettings{}.contains(kPartsKey)) { // the first time: a third
            parts_->setSizes({parts_->height() * 2 / 3, parts_->height() / 3});
        }
        QSettings{}.setValue(kPartsKey, parts_->saveState());
        under_->currentWidget()->setFocus();
    }
    actions_.bottomChanged();
}

void ScriptEditorPage::toggleBottom(Bottom wanted) { showBottom(wanted == bottom_ ? Bottom::None : wanted); }
int ScriptEditorPage::bottomHeight() const { return under_->height(); }
QWidget* ScriptEditorPage::state() const noexcept { return state_; }
bool ScriptEditorPage::hasErrors() const { return errors_->count() > 0; }

void ScriptEditorPage::checkScripts() {
    for (auto& page : pages_) {
        const int revision = page.edit->document()->revision();
        if (page.checked == revision) {
            continue;
        }
        page.checked = revision;
        const QPointer<ScriptEditorPage> self{this}; // Python answers later
        actions_.check({page.path, page.edit->toPlainText().toUtf8()}, [self, edit = QPointer<CodeEdit>{page.edit}, revision](const QString& error, int line) {
            if (!self || !edit) {
                return;
            }
            const auto at = std::ranges::find(self->pages_, edit.data(), &Page::edit);
            if (at == self->pages_.end() || edit->document()->revision() != revision || at->ran == revision) {
                return;
            }
            at->error = error;
            at->errorLine = line;
            self->listErrors();
        });
    }
}

void ScriptEditorPage::listErrors() {
    std::vector<ScriptError> all;
    for (int i = 0; i < count(); ++i) {
        const auto& page = pages_[static_cast<std::size_t>(i)];
        if (!page.error.isEmpty()) {
            all.push_back({.script = i, .name = name(i), .path = page.path, .line = page.errorLine, .text = page.error});
        }
    }
    if (errors_->setErrors(std::move(all))) {
        actions_.bottomChanged();
    }
}

void ScriptEditorPage::find(bool backwards) {
    const auto* shown = page();
    if (shown == nullptr || wanted_->text().isEmpty()) {
        return;
    }
    const auto flags = backwards ? QTextDocument::FindFlags{QTextDocument::FindBackward} : QTextDocument::FindFlags{};
    if (shown->edit->find(wanted_->text(), flags)) {
        return;
    }
    const auto before = shown->edit->textCursor();
    shown->edit->moveCursor(backwards ? QTextCursor::End : QTextCursor::Start); // and round again
    if (!shown->edit->find(wanted_->text(), flags)) {
        shown->edit->setTextCursor(before);
        showMessage(tl("“%1” is not there.").arg(wanted_->text()));
    }
}

} // namespace pongocad::ui
