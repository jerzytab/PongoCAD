#include <pongocad/ui/ScriptEditorPanel.hpp>

#include "CodeEdit.hpp"
#include "DockTitle.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStringDecoder>
#include <QStringEncoder>
#include <QTabBar>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

const QString kFilesKey = QStringLiteral("scriptEditor/files");

struct Decoded {
    QString text{};
    bool utf8{true};
};
/// Files of AutoCAD are often in the old encoding of Windows.
Decoded decoded(const QByteArray& bytes) {
    QStringDecoder utf8{QStringDecoder::Utf8};
    QString text = utf8.decode(bytes);
    if (!utf8.hasError()) {
        return {std::move(text), true};
    }
    QStringDecoder local{QStringDecoder::System};
    text = local.decode(bytes);
    return local.hasError() ? Decoded{QString::fromLatin1(bytes), true} : Decoded{std::move(text), false};
}
QByteArray encoded(QString text, bool& utf8, bool crlf) {
    if (crlf) {
        text.replace(QLatin1Char{'\n'}, QStringLiteral("\r\n"));
    }
    if (!utf8) {
        QStringEncoder local{QStringEncoder::System};
        const QByteArray out = local.encode(text);
        if (decoded(out).text == text || QStringDecoder{QStringDecoder::System}.decode(out) == text) {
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

ScriptEditorPanel::ScriptEditorPanel(Actions actions, QString folder, QWidget* parent)
    : QDockWidget{tl("Script Editor"), parent}, actions_{std::move(actions)}, folder_{std::move(folder)} {
    setObjectName(QStringLiteral("ScriptEditorPanel"));
    setTitleBarWidget(new DockTitle{*this});
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
    setMinimumWidth(260);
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

    auto* inside = new QWidget{this};
    auto* layout = new QVBoxLayout{inside};
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(2);
    layout->addWidget(createTop());
    edits_ = new QStackedWidget{inside};
    layout->addWidget(edits_, 1);
    layout->addWidget(createFind());
    state_ = new QLabel{inside};
    state_->setObjectName(QStringLiteral("scriptState"));
    state_->setContentsMargins(8, 2, 8, 4);
    state_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    state_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    layout->addWidget(state_);
    setWidget(inside);

    connect(this, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (visible && !std::exchange(restored_, true)) {
            restoreFiles();
        }
    });
}

ScriptEditorPanel::~ScriptEditorPanel() = default;

QWidget* ScriptEditorPanel::createTop() {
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
    button(CadIconId::SaveFile, tl("Save the script (Ctrl+S)"), "scriptSave", [this] { (void)save(tabs_->currentIndex(), false); });
    button(CadIconId::ScriptStart, tl("Run on the open drawing (F5)"), "scriptStart", [this] { run(); });
    button(CadIconId::ChatStop, tl("Stop the running script"), "scriptStop", [this] { actions_.stop(); });
    button(CadIconId::SearchMagnifier, tl("Find in the script (Ctrl+F)"), "scriptFind", [this] { showFind(); });
    button(CadIconId::PackageInstalled, tl("Keep the commands of the script after PongoCAD is closed"), "scriptInstall", [this] { install(); });

    tabs_ = new QTabBar{top};
    tabs_->setObjectName(QStringLiteral("scriptTabs"));
    tabs_->setMovable(true);
    tabs_->setExpanding(false);
    tabs_->setDrawBase(false);
    tabs_->setFocusPolicy(Qt::NoFocus);
    connect(tabs_, &QTabBar::currentChanged, this, &ScriptEditorPanel::showPage);
    connect(tabs_, &QTabBar::tabMoved, this, [this](int from, int to) {
        auto page = std::move(pages_[static_cast<std::size_t>(from)]);
        pages_.erase(pages_.begin() + from);
        pages_.insert(pages_.begin() + to, std::move(page));
        showPage();
    });
    layout->addSpacing(6);
    layout->addWidget(tabs_, 1);
    return top;
}

QWidget* ScriptEditorPanel::createFind() {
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

ScriptEditorPanel::Page* ScriptEditorPanel::current() {
    const auto index = tabs_->currentIndex();
    return index >= 0 && index < static_cast<int>(pages_.size()) ? &pages_[static_cast<std::size_t>(index)] : nullptr;
}

void ScriptEditorPanel::addPage(Page page, const QString& text) {
    page.edit = new CodeEdit{codeLanguageOf(page.path), edits_};
    page.edit->setPlainText(text);
    page.edit->document()->setModified(false);
    edits_->addWidget(page.edit);
    auto* edit = page.edit;
    connect(edit->document(), &QTextDocument::modificationChanged, this, [this, edit] {
        nameTab(static_cast<int>(std::ranges::find(pages_, edit, &Page::edit) - pages_.begin()));
    });
    connect(edit, &CodeEdit::cursorPositionChanged, this, [this, edit] {
        if (edit->errorLine() == 0) {
            const auto cursor = edit->textCursor();
            state_->setStyleSheet({});
            state_->setText(tl("Line %1, column %2").arg(cursor.blockNumber() + 1).arg(cursor.positionInBlock() + 1));
        }
    });
    connect(edit, &CodeEdit::wished, this, [this](CodeEdit::Wish wish) {
        using Wish = CodeEdit::Wish;
        switch (wish) {
            case Wish::New: newFile(current() != nullptr && current()->edit->language() == CodeLanguage::Python); break;
            case Wish::Open: openChosen(); break;
            case Wish::Save: (void)save(tabs_->currentIndex(), false); break;
            case Wish::SaveAs: (void)save(tabs_->currentIndex(), true); break;
            case Wish::Close: closePage(tabs_->currentIndex()); break;
            case Wish::Run: run(); break;
            case Wish::Find: showFind(); break;
            case Wish::FindNext: find(false); break;
            case Wish::FindPrevious: find(true); break;
            case Wish::Leave: actions_.leave(); break;
        }
    }, Qt::QueuedConnection); // closing deletes the one that asks for it
    pages_.push_back(std::move(page));
    int index = 0;
    {
        const QSignalBlocker quiet{tabs_};
        index = tabs_->addTab({});
    }
    auto* close = new QToolButton{tabs_};
    close->setObjectName(QStringLiteral("scriptClose"));
    close->setIcon(CadIcons::icon(CadIconId::PanelClose, 16));
    close->setIconSize({12, 12});
    close->setAutoRaise(true);
    close->setFocusPolicy(Qt::NoFocus);
    close->setToolTip(tl("Close"));
    connect(close, &QToolButton::clicked, this, [this, edit] {
        closePage(static_cast<int>(std::ranges::find(pages_, edit, &Page::edit) - pages_.begin()));
    }, Qt::QueuedConnection); // it goes away with its tab
    tabs_->setTabButton(index, QTabBar::RightSide, close);
    nameTab(index);
    tabs_->setCurrentIndex(index);
    showPage();
}

void ScriptEditorPanel::nameTab(int index) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) {
        return;
    }
    const auto& page = pages_[static_cast<std::size_t>(index)];
    const auto name = QFileInfo{page.path}.fileName();
    tabs_->setTabText(index, page.edit->document()->isModified() ? name + QStringLiteral(" •") : name);
    tabs_->setTabToolTip(index, page.saved ? QDir::toNativeSeparators(page.path) : tl("Not saved yet"));
}

void ScriptEditorPanel::showPage() {
    const auto* page = current();
    if (page == nullptr) {
        state_->clear();
        return;
    }
    edits_->setCurrentWidget(page->edit);
    emit page->edit->cursorPositionChanged(); // for the line below
}

void ScriptEditorPanel::giveKeyboard() {
    if (!std::exchange(restored_, true)) {
        restoreFiles();
    }
    if (const auto* page = current()) {
        page->edit->setFocus();
    }
}

void ScriptEditorPanel::newFile(bool python) {
    restored_ = true;
    QString path;
    for (int number = 1; path.isEmpty() || std::ranges::any_of(pages_, [&](const auto& page) { return samePath(page.path, path); }) || QFileInfo::exists(path); ++number) {
        path = QDir{folder_}.filePath(QStringLiteral("%1%2.%3").arg(tl("script")).arg(number).arg(python ? QStringLiteral("py") : QStringLiteral("lsp")));
    }
    const auto text = python ? QStringLiteral(
        "import pongocad as pc\n\n\n@pc.command(\"MYCOMMAND\", title=\"%1\")\ndef my_command():\n    center = pc.ask_point(\"%2\")\n    pc.add_circle(center, 10)\n"
    ) : QStringLiteral(
        "(defun c:MYCOMMAND ( / center)\n  (setq center (getpoint \"\\n%2: \"))\n  (command \"_.CIRCLE\" center 10)\n  (princ)\n)\n"
    );
    addPage({.path = path, .isOwn = true}, python ? text.arg(tl("My command"), tl("Center point")) : QString{text}.replace(QStringLiteral("%2"), tl("Center point")));
    giveKeyboard();
}

void ScriptEditorPanel::openChosen() {
    for (const auto& path : questions_.open()) {
        openFile(path);
    }
    giveKeyboard();
}

void ScriptEditorPanel::openFile(const QString& path) {
    const auto open = std::ranges::find_if(pages_, [&](const auto& page) { return page.saved && samePath(page.path, path); });
    if (open != pages_.end()) {
        tabs_->setCurrentIndex(static_cast<int>(open - pages_.begin()));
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
    const auto [text, utf8] = decoded(bytes);
    addPage({.path = QFileInfo{path}.absoluteFilePath(), .saved = true, .onDisk = bytes, .utf8 = utf8, .crlf = bytes.contains("\r\n")}, text);
}

bool ScriptEditorPanel::save(int index, bool elsewhere) {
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
    nameTab(index);
    rememberFiles();
    return true;
}

void ScriptEditorPanel::closePage(int index) {
    if (index < 0 || index >= static_cast<int>(pages_.size())) {
        return;
    }
    const auto& page = pages_[static_cast<std::size_t>(index)];
    if (page.edit->document()->isModified()) {
        const auto answer = questions_.unsaved(QFileInfo{page.path}.fileName());
        if (answer == Unsaved::Cancel || (answer == Unsaved::Save && !save(index, false))) {
            return;
        }
    }
    auto* edit = page.edit;
    pages_.erase(pages_.begin() + index);
    {
        const QSignalBlocker quiet{tabs_};
        tabs_->removeTab(index);
    }
    edits_->removeWidget(edit);
    edit->deleteLater();
    showPage();
    rememberFiles();
}

bool ScriptEditorPanel::mayClose() {
    for (int i = 0; i < static_cast<int>(pages_.size()); ++i) {
        const auto& page = pages_[static_cast<std::size_t>(i)];
        if (!page.edit->document()->isModified()) {
            continue;
        }
        show();
        raise();
        tabs_->setCurrentIndex(i); // to see what the question is about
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

void ScriptEditorPanel::rememberFiles() const {
    QStringList paths;
    for (const auto& page : pages_) {
        if (page.saved) {
            paths << page.path;
        }
    }
    QSettings{}.setValue(kFilesKey, paths);
}

void ScriptEditorPanel::restoreFiles() {
    for (const auto& path : QSettings{}.value(kFilesKey).toStringList()) {
        if (QFileInfo::exists(path)) {
            openFile(path);
        }
    }
    if (pages_.empty()) {
        newFile(false);
    }
}

void ScriptEditorPanel::run() {
    auto* page = current();
    if (page == nullptr) {
        return;
    }
    page->edit->markError(0);
    showMessage(tl("Running..."));
    actions_.run({page->path, page->edit->toPlainText().toUtf8()}, page->isOwn);
}

void ScriptEditorPanel::install() {
    const int index = tabs_->currentIndex();
    auto* page = current();
    if (page != nullptr && ((page->saved && !page->edit->document()->isModified()) || save(index, false))) {
        actions_.install(pages_[static_cast<std::size_t>(index)].path);
    }
}

void ScriptEditorPanel::showMessage(const QString& text) {
    state_->setStyleSheet({});
    state_->setText(text);
}

void ScriptEditorPanel::showEnd(const QString& path, const QString& problem, int line) {
    const auto at = std::ranges::find_if(pages_, [&](const auto& page) { return samePath(page.path, path); });
    if (at == pages_.end()) {
        return;
    }
    if (problem.isEmpty()) {
        if (current() == &*at) {
            showMessage(tl("The script has ended."));
        }
        return;
    }
    tabs_->setCurrentIndex(static_cast<int>(at - pages_.begin()));
    at->edit->markError(line);
    state_->setStyleSheet(Theme::css(QStringLiteral("color: #db5c5c;")));
    state_->setText(problem.section(QLatin1Char{'\n'}, 0, 0));
    state_->setToolTip(problem);
}

void ScriptEditorPanel::showFind() {
    if (const auto* page = current()) {
        if (const auto chosen = page->edit->textCursor().selectedText(); !chosen.isEmpty() && !chosen.contains(QChar::ParagraphSeparator)) {
            wanted_->setText(chosen);
        }
    }
    find_->show();
    wanted_->setFocus();
    wanted_->selectAll();
}

void ScriptEditorPanel::find(bool backwards) {
    auto* page = current();
    if (page == nullptr || wanted_->text().isEmpty()) {
        return;
    }
    const auto flags = backwards ? QTextDocument::FindFlags{QTextDocument::FindBackward} : QTextDocument::FindFlags{};
    if (page->edit->find(wanted_->text(), flags)) {
        return;
    }
    const auto before = page->edit->textCursor();
    page->edit->moveCursor(backwards ? QTextCursor::End : QTextCursor::Start); // and round again
    if (!page->edit->find(wanted_->text(), flags)) {
        page->edit->setTextCursor(before);
        showMessage(tl("“%1” is not there.").arg(wanted_->text()));
    }
}

} // namespace pongocad::ui
