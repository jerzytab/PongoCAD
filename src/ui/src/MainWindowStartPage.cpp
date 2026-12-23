// MainWindow: the start page ("Początek"): open, new and recent drawings.
// Everything here works; features that do not exist yet are not shown.

#include <microcad/ui/MainWindow.hpp>

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/DocumentFile.hpp>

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

namespace microcad::ui {

namespace {

const QString kSidebarButtonStyle = QStringLiteral(
    "QPushButton {"
    "  background-color: #2b2d30; color: #e4e8f0; border: 1px solid #5a5d63;"
    "  text-align: left; padding-left: 12px; font-size: 12px;"
    "}"
    "QPushButton:hover { background-color: #393b40; color: #ffffff; }"
);

const QString kRowStyle = QStringLiteral(
    "QToolButton {"
    "  background: transparent; color: #dfe1e5; border: none; border-radius: 4px;"
    "  text-align: left; padding: 6px 10px; font-size: 12px;"
    "}"
    "QToolButton:hover { background-color: #43454a; color: #ffffff; }"
);

QString formatLabel(const QString& path) {
    switch (formatForPath(toPath(path)).value_or(FileFormat::Native)) {
        case FileFormat::Dxf: return QStringLiteral("DXF");
        case FileFormat::Native: return QStringLiteral("MicroCAD");
    }
    return {};
}

} // namespace

QWidget* MainWindow::createStartPageWidget(QWidget* parent) {
    auto* page = new QWidget{parent};
    page->setStyleSheet(QStringLiteral("background-color: #393b40;"));

    auto* mainLayout = new QHBoxLayout{page};
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // Left: product name and the two things you do first.
    auto* sidebar = new QWidget{page};
    sidebar->setFixedWidth(260);
    sidebar->setStyleSheet(QStringLiteral("background-color: #2b2d30;"));
    auto* sideLayout = new QVBoxLayout{sidebar};
    sideLayout->setContentsMargins(24, 28, 24, 24);
    sideLayout->setSpacing(10);

    auto* title = new QLabel{QStringLiteral("MicroCAD"), sidebar};
    title->setStyleSheet(QStringLiteral("color: #f2f4f8; font-size: 20px; font-weight: 600;"));
    sideLayout->addWidget(title);
    auto* version = new QLabel{QStringLiteral("wersja %1").arg(QApplication::applicationVersion()), sidebar};
    version->setStyleSheet(QStringLiteral("color: #868a91; font-size: 11px;"));
    version->setVisible(!QApplication::applicationVersion().isEmpty());
    sideLayout->addWidget(version);
    sideLayout->addSpacing(16);

    auto addSideButton = [&](const QString& text, CadIconId icon, const QString& command, const QString& shortcut) {
        auto* button = new QPushButton{CadIcons::icon(icon, 16), QStringLiteral("  %1").arg(text), sidebar};
        button->setFixedHeight(32);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(kSidebarButtonStyle);
        button->setToolTip(formatRichToolTip(text, shortcut, {}, command));
        bindCommand(button, command);
        sideLayout->addWidget(button);
    };
    addSideButton(QStringLiteral("Otwórz..."), CadIconId::OpenFile, QStringLiteral("OTWÓRZ"), QStringLiteral("Ctrl+O · pliki .mcad i .dxf"));
    addSideButton(QStringLiteral("Nowy rysunek"), CadIconId::NewFile, QStringLiteral("NOWY"), QStringLiteral("Ctrl+N"));
    addSideButton(QStringLiteral("Marketplace..."), CadIconId::Marketplace, QStringLiteral("MARKETPLACE"), QStringLiteral("paczki symboli i skryptów"));
    addSideButton(QStringLiteral("Ustawienia"), CadIconId::OptionsCheck, QStringLiteral("OPCJE"), QStringLiteral("wygląd, kursor, precyzja, pliki"));
    sideLayout->addStretch();

    auto* hint = new QLabel{
        QStringLiteral("Rysunki z AutoCAD-a otwieraj jako DXF.\nPliki DWG zapisz najpierw jako DXF."),
        sidebar,
    };
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #868a91; font-size: 11px;"));
    sideLayout->addWidget(hint);
    mainLayout->addWidget(sidebar);

    // Right: recent drawings.
    auto* content = new QWidget{page};
    auto* contentLayout = new QVBoxLayout{content};
    contentLayout->setContentsMargins(36, 28, 36, 24);
    contentLayout->setSpacing(12);

    auto* headerRow = new QHBoxLayout{};
    auto* header = new QLabel{QStringLiteral("Ostatnie rysunki"), content};
    header->setStyleSheet(QStringLiteral("color: #f2f4f8; font-size: 18px; font-weight: 600;"));
    headerRow->addWidget(header);
    headerRow->addStretch();
    startSearchEdit_ = new QLineEdit{content};
    startSearchEdit_->setPlaceholderText(QStringLiteral("Szukaj w ostatnich"));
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
    startEmptyLabel_->setStyleSheet(QStringLiteral("color: #868a91; font-size: 13px;"));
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
    const QLocale locale{QLocale::Polish};
    int shown = 0;
    for (const QString& path : recentFiles_.paths()) {
        const QFileInfo info{path};
        if (!filter.isEmpty() && !info.fileName().contains(filter, Qt::CaseInsensitive)) {
            continue;
        }
        const bool exists = info.exists();
        auto* row = new QToolButton{startRecentList_};
        row->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        row->setIcon(CadIcons::icon(CadIconId::OpenFile, 20));
        row->setIconSize(QSize{20, 20});
        row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        row->setStyleSheet(kRowStyle);
        row->setCursor(Qt::PointingHandCursor);
        const QString details = exists
            ? QStringLiteral("%1 · %2 · %3")
                  .arg(formatLabel(path), QDir::toNativeSeparators(info.absolutePath()),
                       locale.toString(info.lastModified(), QLocale::ShortFormat))
            : QStringLiteral("plik nie istnieje: %1").arg(QDir::toNativeSeparators(path));
        row->setText(QStringLiteral("%1\n%2").arg(info.fileName(), details));
        row->setToolTip(QDir::toNativeSeparators(path));
        row->setEnabled(exists);
        connect(row, &QToolButton::clicked, this, [this, path] { openDrawingFile(path); });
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
            ? QStringLiteral("Nie ma jeszcze ostatnich rysunków.\nOtwórz plik .mcad lub .dxf albo zacznij nowy rysunek.")
            : QStringLiteral("Brak rysunków pasujących do „%1”.").arg(filter)
    );
}

void MainWindow::showRecentFileContextMenu(const QString& path, const QPoint& globalPos) {
    QMenu menu{this};
    menu.setStyleSheet(darkPopupMenuStyleSheet());
    connect(menu.addAction(QStringLiteral("Otwórz")), &QAction::triggered, this, [this, path] {
        openDrawingFile(path);
    });
    menu.addSeparator();
    connect(menu.addAction(QStringLiteral("Kopiuj ścieżkę")), &QAction::triggered, this, [path] {
        QApplication::clipboard()->setText(QDir::toNativeSeparators(path));
    });
    connect(menu.addAction(QStringLiteral("Otwórz folder")), &QAction::triggered, this, [path] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo{path}.absolutePath()));
    });
    menu.addSeparator();
    connect(menu.addAction(QStringLiteral("Usuń z listy")), &QAction::triggered, this, [this, path] {
        forgetRecentFile(path);
    });
    menu.exec(globalPos);
}

} // namespace microcad::ui
