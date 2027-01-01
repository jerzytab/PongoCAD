// MainWindow: the start page ("Start"): open, new and recent drawings.
// Everything here works; features that do not exist yet are not shown.

#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Theme.hpp>

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include "MainWindowShared.hpp"
#include "RecentList.hpp"
#include "Translated.hpp"

namespace pongocad::ui {

namespace {

const QString kSidebarButtonStyle = QStringLiteral(
    "QPushButton {"
    "  background-color: #2b2d30; color: #e4e8f0; border: 1px solid #5a5d63;"
    "  text-align: left; padding-left: 12px; font-size: 12px;"
    "}"
    "QPushButton:hover { background-color: #393b40; color: #ffffff; }"
);

QString formatLabel(const QString& path) {
    switch (formatForPath(toPath(path)).value_or(FileFormat::Native)) {
        case FileFormat::Dxf: return QStringLiteral("DXF");
        case FileFormat::Dwg: return QStringLiteral("DWG");
        case FileFormat::Native: return QStringLiteral("PongoCAD");
    }
    return {};
}

} // namespace

QWidget* MainWindow::createStartPageWidget(QWidget* parent) {
    auto* page = new QWidget{parent};
    page->setStyleSheet(Theme::css(QStringLiteral("background-color: #393b40;")));

    auto* mainLayout = new QHBoxLayout{page};
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Left: product name and the two things you do first.
    auto* sidebar = new QWidget{page};
    sidebar->setFixedWidth(260);
    sidebar->setStyleSheet(Theme::css(QStringLiteral("background-color: #2b2d30;")));
    auto* sideLayout = new QVBoxLayout{sidebar};
    sideLayout->setContentsMargins(24, 28, 24, 24);
    sideLayout->setSpacing(10);

    auto* title = new QLabel{QStringLiteral("PongoCAD"), sidebar};
    title->setStyleSheet(Theme::css(QStringLiteral("color: #f2f4f8; font-size: 20px; font-weight: 600;")));
    sideLayout->addWidget(title);
    sideLayout->addSpacing(16);

    auto addSideButton = [&](const QString& text, CadIconId icon, const QString& command, const QString& shortcut) {
        auto* button = new QPushButton{CadIcons::icon(icon, 16), QStringLiteral("  %1").arg(text), sidebar};
        button->setFixedHeight(32);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(Theme::css(kSidebarButtonStyle));
        button->setToolTip(formatRichToolTip(text, shortcut, {}, command));
        if (!command.isEmpty()) {
            bindCommand(button, command);
        }
        sideLayout->addWidget(button);
        return button;
    };
    addSideButton(tl("Open..."), CadIconId::OpenFile, QStringLiteral("OPEN"), tl("Ctrl+O · .pongo, .dxf and .dwg files"));
    addSideButton(tl("New Drawing"), CadIconId::NewFile, QStringLiteral("NEW"), QStringLiteral("Ctrl+N"));
    auto* clone = addSideButton(tl("Project from a Server..."), CadIconId::Fetch, {}, tl("a repository from GitHub, GitLab and others"));
    clone->setObjectName(QStringLiteral("startClone"));
    connect(clone, &QPushButton::clicked, this, &MainWindow::cloneRepositoryHere);
    addSideButton(QStringLiteral("Marketplace..."), CadIconId::Marketplace, QStringLiteral("MARKETPLACE"), tl(
        "packages of symbols and scripts"));
    addSideButton(tl("Settings"), CadIconId::OptionsCheck, QStringLiteral("OPTIONS"), tl("appearance, cursor, precision, files"));
    sideLayout->addStretch();

    auto* version = new QLabel{tl("version %1").arg(QApplication::applicationVersion()), sidebar};
    version->setObjectName(QStringLiteral("startVersion"));
    version->setStyleSheet(Theme::css(QStringLiteral("color: #868a91; font-size: 11px;")));
    version->setVisible(!QApplication::applicationVersion().isEmpty());
    sideLayout->addWidget(version);
    mainLayout->addWidget(sidebar);

    // Right: recent drawings.
    auto* content = new QWidget{page};
    auto* contentLayout = new QVBoxLayout{content};
    contentLayout->setContentsMargins(36, 28, 36, 24);
    contentLayout->setSpacing(12);

    auto* headerRow = new QHBoxLayout{};
    auto* header = new QLabel{tl("Recent Drawings"), content};
    header->setStyleSheet(Theme::css(QStringLiteral("color: #f2f4f8; font-size: 18px; font-weight: 600;")));
    headerRow->addWidget(header);
    headerRow->addStretch();
    startSearchEdit_ = new QLineEdit{content};
    startSearchEdit_->setPlaceholderText(tl("Search recent"));
    startSearchEdit_->setClearButtonEnabled(true);
    startSearchEdit_->setFixedWidth(240);
    connect(startSearchEdit_, &QLineEdit::textChanged, this, &MainWindow::refreshStartPage);
    headerRow->addWidget(startSearchEdit_);
    contentLayout->addLayout(headerRow);

    auto* scroll = new QScrollArea{content};
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    startRecentList_ = new QWidget{scroll};
    auto* listLayout = new QVBoxLayout{startRecentList_};
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(2);
    listLayout->addStretch();
    scroll->setWidget(startRecentList_);
    contentLayout->addWidget(scroll, 1);

    startEmptyLabel_ = new QLabel{content};
    startEmptyLabel_->setAlignment(Qt::AlignCenter);
    startEmptyLabel_->setStyleSheet(Theme::css(QStringLiteral("color: #868a91; font-size: 13px;")));
    contentLayout->addWidget(startEmptyLabel_);

    mainLayout->addWidget(content, 1);
    refreshStartPage();
    return page;
}

void MainWindow::refreshStartPage() {
    if (startRecentList_ == nullptr) {
        return;
    }
    auto* listLayout = qobject_cast<QVBoxLayout*>(startRecentList_->layout());
    // Remove every row, keep the trailing stretch.
    while (listLayout->count() > 1) {
        auto* item = listLayout->takeAt(0);
        item->widget()->hide();
        item->widget()->deleteLater(); // may be the one clicked
        delete item;
    }

    const QString filter = startSearchEdit_ ? startSearchEdit_->text().trimmed() : QString{};
    const QLocale locale = programLocale();
    auto source = recentDrawings();
    source.fillMenu = [this](QMenu& menu, const QString& path) { fillRecentFileMenu(menu, path); };
    int shown = 0;
    for (const QString& path : recentFiles_.paths()) {
        const QFileInfo info{path};
        if (!filter.isEmpty() && !info.fileName().contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        const QString details = info.exists()
            ? QStringLiteral("%1 · %2 · %3")
                  .arg(formatLabel(path), QDir::toNativeSeparators(info.absolutePath()),
                       locale.toString(info.lastModified(), QLocale::ShortFormat))
            : tl("the file does not exist: %1").arg(QDir::toNativeSeparators(path));
        auto* row = new RecentRow{{path, recentFiles_.isPinned(path)}, details, source, startRecentList_};
        row->setCursor(Qt::PointingHandCursor);
        row->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(row, &QWidget::customContextMenuRequested, this, [this, row, path](const QPoint& pos) {
            showRecentFileContextMenu(path, row->mapToGlobal(pos));
        });
        listLayout->insertWidget(listLayout->count() - 1, row);
        ++shown;
    }

    startEmptyLabel_->setVisible(shown == 0);
    startEmptyLabel_->setText(
        recentFiles_.paths().isEmpty()
            ? tl("There are no recent drawings yet.\nOpen a .pongo, .dxf or .dwg file or start a new drawing.")
            : tl("No drawings match “%1”.").arg(filter)
    );
}

void MainWindow::showRecentFileContextMenu(const QString& path, const QPoint& globalPos) {
    QMenu menu{this};
    fillRecentFileMenu(menu, path);
    menu.exec(globalPos);
}

void MainWindow::fillRecentFileMenu(QMenu& menu, const QString& path) {
    auto* open = menu.addAction(tl("Open"));
    open->setEnabled(QFileInfo::exists(path));
    connect(open, &QAction::triggered, this, [this, path] { openDrawingFile(path); });
    menu.addSeparator();
    connect(menu.addAction(tl("Copy Path")), &QAction::triggered, this, [path] {
        QApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    });
    connect(menu.addAction(tl("Open Folder")), &QAction::triggered, this, [path] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo{path}.absolutePath()));
    });
    menu.addSeparator();
    recentDrawings().fillMenu(menu, path); // with the style
}

} // namespace pongocad::ui
