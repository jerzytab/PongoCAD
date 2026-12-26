#include <pongocad/ui/MarketplaceDialog.hpp>

#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MarketClient.hpp>

#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace pongocad::ui {

namespace package = io::package;
using package::MarketState;

namespace {

constexpr int kRowRole = Qt::UserRole; ///< index into the rows

struct CategoryInfo {
    const char* name;
    CadIconId icon;
    const char* about;
};
/// In the order of MarketplaceDialog::Category.
constexpr std::array kCategories{
    CategoryInfo{"All", CadIconId::PackageAll,
        "Packages from the Marketplace and those you already have. A package contains ready symbols or "
        "scripts.\n\nSelect a package in the list to see its description. Once it is installed, its symbols "
        "are in the Library panel."},
    CategoryInfo{"Installed", CadIconId::PackageInstalled,
        "Packages you have in the program. Select a package to see its description or to uninstall "
        "it.\n\nSymbols inserted in drawings stay there after the package is uninstalled."},
    CategoryInfo{"Not Installed", CadIconId::Package, "Packages from the Marketplace that you do not have yet."},
    CategoryInfo{"Updates", CadIconId::PackageUpdate,
        "Installed packages with a newer version in the Marketplace. PongoCAD checks this only when you open this window."},
    CategoryInfo{"Add from File", CadIconId::PackageFile, ""},
};

QString text(const std::string& value) {
    return QString::fromStdString(value);
}

QString orNone(const std::string& value) {
    return value.empty() ? tl("not given") : text(value);
}

std::vector<std::string> symbolNames(const package::Package& of) {
    std::vector<std::string> out;
    for (const auto* symbol : package::symbolsOf(of)) {
        out.push_back(std::get<core::model::Insert>(symbol->geometry).blockName());
    }
    return out;
}

std::vector<std::string> scriptNames(const package::Package& of) {
    std::vector<std::string> out;
    for (const auto& script : of.scripts) {
        out.push_back(script.name);
    }
    return out;
}

QString joined(const std::vector<std::string>& names) {
    QStringList out;
    for (const auto& name : names) {
        out.append(text(name));
    }
    return out.join(QStringLiteral(", "));
}

QStringList packagesIn(const QMimeData& data) {
    QStringList out;
    for (const auto& url : data.urls()) {
        if (const QString path = url.toLocalFile(); path.endsWith(QStringLiteral(".pongopack"), Qt::CaseInsensitive)) {
            out.append(path);
        }
    }
    return out;
}

QPushButton* button(const QString& label, const char* name, QWidget* parent) {
    auto* out = new QPushButton{label, parent};
    out->setObjectName(QString::fromLatin1(name));
    out->setAutoDefault(false); // Enter is for the search
    return out;
}

} // namespace

MarketState MarketplaceDialog::Row::state() const {
    return offered != nullptr ? package::marketStateOf(*offered, own.get()) : MarketState::Installed;
}

MarketplaceDialog::MarketplaceDialog(const QUrl& address, MarketLibrary library, QString startFolder, QWidget* parent)
    : QDialog{parent}, library_{std::move(library)}, folder_{std::move(startFolder)}, client_{new MarketClient{address, this}} {
    resize(1000, 640);
    setAcceptDrops(true);
    auto* layout = new QHBoxLayout{this};
    categories_ = new QListWidget{this};
    categories_->setObjectName(QStringLiteral("marketCategories"));
    categories_->setIconSize(QSize{24, 24});
    categories_->setFixedWidth(190);
    for (const auto& info : kCategories) {
        auto* item = new QListWidgetItem{CadIcons::icon(info.icon, 24), tl(info.name), categories_};
        item->setSizeHint(QSize{0, 40});
    }
    layout->addWidget(categories_);

    auto* right = new QVBoxLayout;
    layout->addLayout(right, 1);
    pages_ = new QStackedWidget{this};
    pages_->addWidget(packagesPage());
    pages_->addWidget(filePage());
    right->addWidget(pages_, 1);

    status_ = new QLabel{this};
    status_->setObjectName(QStringLiteral("marketStatus"));
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    right->addWidget(status_);
    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(tl("Close"));
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false);
    reload_ = button(tl("Reload"), "marketReload", this);
    reload_->setToolTip(tl("Download the list of packages again"));
    buttons->addButton(reload_, QDialogButtonBox::ResetRole);
    right->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(reload_, &QPushButton::clicked, this, &MarketplaceDialog::load);
    categories_->setCurrentRow(0);
    connect(categories_, &QListWidget::currentRowChanged, this, [this] {
        const bool file = category() == Category::File;
        pages_->setCurrentIndex(file ? 1 : 0);
        list_->setCurrentRow(-1); // first what the category is
        search();
    });
    fill();
    load();
}

QWidget* MarketplaceDialog::packagesPage() {
    auto* page = new QWidget{this};
    auto* layout = new QVBoxLayout{page};
    layout->setContentsMargins(0, 0, 0, 0);
    search_ = new QLineEdit{page};
    search_->setObjectName(QStringLiteral("marketSearch"));
    search_->setPlaceholderText(tl("Search for a package or a symbol, for example hydrant"));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);

    auto* split = new QSplitter{page};
    split->setChildrenCollapsible(false);
    layout->addWidget(split, 1);
    list_ = new QListWidget{split};
    list_->setObjectName(QStringLiteral("marketPackages"));
    list_->setIconSize(QSize{16, 16});
    list_->setTextElideMode(Qt::ElideRight);
    list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* about = new QWidget{split};
    auto* text = new QVBoxLayout{about};
    text->setContentsMargins(6, 0, 0, 0);
    title_ = new QLabel{about};
    title_->setObjectName(QStringLiteral("marketTitle"));
    title_->setTextFormat(Qt::PlainText);
    title_->setWordWrap(true);
    auto font = title_->font();
    font.setBold(true);
    font.setPixelSize(17); // the font of the program is set in pixels too
    title_->setFont(font);
    text->addWidget(title_);
    details_ = new QPlainTextEdit{about}; // plain: the text comes from strangers
    details_->setObjectName(QStringLiteral("marketDetails"));
    details_->setReadOnly(true);
    text->addWidget(details_, 1);
    split->setSizes({300, 480});
    split->setStretchFactor(1, 1);

    auto* row = new QHBoxLayout;
    layout->addLayout(row);
    updateAll_ = button(tl("Update All"), "marketUpdateAll", page);
    row->addWidget(updateAll_);
    row->addStretch(1);
    remove_ = button(tl("Uninstall..."), "marketRemove", page);
    row->addWidget(remove_);
    get_ = button({}, "marketGet", page);
    row->addWidget(get_);

    connect(search_, &QLineEdit::textChanged, this, &MarketplaceDialog::search);
    connect(list_, &QListWidget::currentRowChanged, this, &MarketplaceDialog::refresh);
    connect(remove_, &QPushButton::clicked, this, &MarketplaceDialog::removeChosen);
    connect(get_, &QPushButton::clicked, this, [this] {
        if (const auto* row = chosen(); row != nullptr && row->offered != nullptr) {
            download({*row->offered});
        }
    });
    connect(updateAll_, &QPushButton::clicked, this, [this] {
        std::vector<package::MarketEntry> all;
        for (const auto* entry : outdated()) {
            all.push_back(*entry);
        }
        download(std::move(all));
    });
    return page;
}

QWidget* MarketplaceDialog::filePage() {
    auto* page = new QWidget{this};
    auto* layout = new QVBoxLayout{page};
    layout->setContentsMargins(12, 6, 6, 6);
    layout->setSpacing(12);
    auto* title = new QLabel{tl("Add Package from File"), page};
    title->setFont(title_->font());
    layout->addWidget(title);
    auto* about = new QLabel{
        tl(
            "Choose a .pongopack file, for example your own package made with PACKAGE or one you got from someone. "
            "You can also drag the file onto this window.\n\nA package with the same identifier will be "
            "replaced. PongoCAD asks for consent before running scripts from a package."),
        page
    };
    about->setWordWrap(true);
    layout->addWidget(about);
    auto* choose = button(tl("Choose File..."), "marketAddFile", page);
    layout->addWidget(choose, 0, Qt::AlignLeft);
    layout->addStretch(1);
    connect(choose, &QPushButton::clicked, this, [this] {
        addFiles(QFileDialog::getOpenFileNames(
            this, tl("Add Package"), folder_, tl("PongoCAD packages (*.pongopack)")
        ));
    });
    return page;
}

void MarketplaceDialog::showCategory(Category category) {
    categories_->setCurrentRow(static_cast<int>(category));
}

MarketplaceDialog::Category MarketplaceDialog::category() const {
    return static_cast<Category>(std::max(0, categories_->currentRow()));
}

const MarketplaceDialog::Row* MarketplaceDialog::chosen() const {
    const auto* item = list_->currentItem();
    return item != nullptr && !item->isHidden() ? &rows_[item->data(kRowRole).toUInt()] : nullptr;
}

std::vector<const package::MarketEntry*> MarketplaceDialog::outdated() const {
    std::vector<const package::MarketEntry*> out;
    for (const auto& row : rows_) {
        if (row.state() == MarketState::Outdated) {
            out.push_back(row.offered);
        }
    }
    return out;
}

void MarketplaceDialog::load() {
    busy_ = true;
    status_->setText(tl("Downloading the list of packages..."));
    refresh();
    client_->get(QStringLiteral("index.json"), package::kLargestIndex, [this](const auto& file) {
        busy_ = false;
        QString trouble;
        if (!file) {
            trouble = file.error();
        } else if (auto read = package::readMarketIndex({file->constData(), static_cast<std::size_t>(file->size())}); !read) {
            trouble = text(read.error().message);
        } else {
            const auto* row = chosen(); // its entry goes with the old index
            const auto id = row != nullptr ? row->id() : std::string{};
            rows_.clear();
            list_->clear();
            index_ = std::move(*read);
            fill(id);
        }
        if (!trouble.isEmpty()) {
            status_->setText(tl("The list of packages could not be loaded. %1").arg(trouble));
        } else if (index_.packages.empty()) {
            status_->setText(tl("There are no packages in the Marketplace yet."));
        } else {
            status_->setText(
                tl("Packages in the Marketplace: %1.").arg(index_.packages.size())
                + (index_.skipped > 0 ? tl(" Damaged entries left out: %1.").arg(index_.skipped) : QString{})
            );
        }
        refresh();
    });
}

void MarketplaceDialog::fill(std::string chosenId) {
    if (const auto* before = chosen(); chosenId.empty() && before != nullptr) {
        chosenId = before->id();
    }
    list_->clear();
    rows_.clear();
    auto own = library_.packages();
    for (const auto& entry : index_.packages) {
        const auto same = std::ranges::find(own, entry.id, [](const auto& p) { return p->id; });
        rows_.push_back({&entry, same != own.end() ? *same : nullptr});
        if (same != own.end()) {
            own.erase(same);
        }
    }
    for (auto& rest : own) {
        rows_.push_back({nullptr, std::move(rest)});
    }
    std::ranges::stable_sort(rows_, [](const Row& a, const Row& b) {
        return QString::localeAwareCompare(text(a.name()), text(b.name())) < 0;
    });
    int current = -1;
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        const auto& row = rows_[static_cast<std::size_t>(i)];
        const auto state = row.state();
        const bool ours = row.own != nullptr;
        auto* item = new QListWidgetItem{
            CadIcons::icon(state == MarketState::Outdated ? CadIconId::PackageUpdate : ours ? CadIconId::PackageInstalled : CadIconId::Package, 16),
            text(row.name()), list_
        };
        item->setData(kRowRole, i);
        item->setToolTip(QStringLiteral("<p>%1</p>").arg(text(row.name()).toHtmlEscaped()));
        if (row.id() == chosenId) {
            current = i;
        }
    }
    const auto updates = outdated().size();
    categories_->item(static_cast<int>(Category::Outdated))->setText(
        updates > 0 ? tl("Updates (%1)").arg(updates) : tl("Updates")
    );
    list_->setCurrentRow(current);
    search();
}

void MarketplaceDialog::search() {
    const auto words = search_->text().split(u' ', Qt::SkipEmptyParts);
    const auto shownIn = category();
    int first = -1;
    int count = 0;
    for (int i = 0; i < list_->count(); ++i) {
        auto* item = list_->item(i);
        const auto& row = rows_[item->data(kRowRole).toUInt()];
        const auto* offer = row.offered;
        const bool belongs = shownIn == Category::Installed ? row.own != nullptr
            : shownIn == Category::Available                ? row.own == nullptr
            : shownIn == Category::Outdated                 ? row.state() == MarketState::Outdated
                                                            : true;
        const QString all = (offer != nullptr
            ? QStringList{text(offer->name), text(offer->author), text(offer->description), joined(offer->symbols), joined(offer->scripts)}
            : QStringList{text(row.own->name), text(row.own->author), text(row.own->description), joined(symbolNames(*row.own)),
                          joined(scriptNames(*row.own))}).join(u'\n');
        const bool matches =
            belongs && std::ranges::all_of(words, [&](const QString& word) { return all.contains(word, Qt::CaseInsensitive); });
        item->setHidden(!matches);
        count += matches ? 1 : 0;
        if (matches && first < 0) {
            first = i;
        }
    }
    if (chosen() == nullptr) {
        list_->setCurrentRow(words.isEmpty() ? -1 : first);
    }
    const QString name = tl(kCategories[static_cast<std::size_t>(shownIn)].name);
    setWindowTitle(
        shownIn == Category::File ? QStringLiteral("Marketplace | %1").arg(name) : QStringLiteral("Marketplace | %1 (%2)").arg(name).arg(count)
    );
    refresh();
}

void MarketplaceDialog::refresh() {
    const auto* row = chosen();
    const auto state = row != nullptr ? row->state() : MarketState::NotInstalled;
    QStringList lines;
    if (row != nullptr) {
        const auto* offer = row->offered;
        const auto* own = row->own.get();
        title_->setText(text(row->name()));
        if (offer != nullptr) {
            lines.append(tl("Version in the Marketplace: %1, author: %2").arg(text(offer->version), orNone(offer->author)));
        }
        if (own != nullptr) {
            lines.append(tl("Installed version: %1, author: %2").arg(text(own->version), orNone(own->author)));
        }
        if (state == MarketState::OtherAuthor) {
            lines.append(tl(
                "These are two different packages with the same identifier. Installing the one from the Marketplace "
                "replaces yours."));
        } else if (offer == nullptr) {
            lines.append(tl("This package is not in the Marketplace list."));
        }
        lines.append(tl("License: %1").arg(orNone(offer != nullptr ? offer->licence : own->licence)));
        if (offer != nullptr) {
            lines.append(tl("File size: %1").arg(programLocale().formattedDataSize(offer->size, 1)));
        }
        if (const auto& about = offer != nullptr ? offer->description : own->description; !about.empty()) {
            lines.append({QString{}, text(about)});
        }
        if (const auto symbols = offer != nullptr ? offer->symbols : symbolNames(*own); !symbols.empty()) {
            lines.append({QString{}, tl("Symbols (%1): %2").arg(symbols.size()).arg(joined(symbols))});
        }
        if (const auto scripts = offer != nullptr ? offer->scripts : scriptNames(*own); !scripts.empty()) {
            lines.append({QString{}, tl("Scripts (%1): %2").arg(scripts.size()).arg(joined(scripts))});
            lines.append(tl("PongoCAD asks for consent before running a script."));
        }
    } else {
        const auto& info = kCategories[static_cast<std::size_t>(category())];
        title_->setText(tl(info.name));
        if (!search_->text().trimmed().isEmpty()) {
            lines.append(tl("Nothing matches the search text."));
        } else {
            lines.append(tl(info.about));
        }
    }
    details_->setPlainText(lines.join(u'\n'));

    get_->setEnabled(!busy_ && row != nullptr && state != MarketState::Installed);
    get_->setText(
        row == nullptr || state == MarketState::NotInstalled ? tl("Install")
        : state == MarketState::Installed                    ? tl("Already installed")
        : state == MarketState::Outdated                     ? tl("Update to Version %1").arg(text(row->offered->version))
                                                             : tl("Replace the Installed One")
    );
    remove_->setEnabled(!busy_ && row != nullptr && row->own != nullptr);
    updateAll_->setEnabled(!busy_ && !outdated().empty());
    reload_->setEnabled(!busy_);
}

void MarketplaceDialog::removeChosen() {
    const auto* row = chosen();
    if (busy_ || row == nullptr || !row->own) {
        return;
    }
    const auto own = row->own; // the row goes with the package
    QMessageBox box{
        QMessageBox::Question, QStringLiteral("Marketplace"), tl("Uninstall package “%1”?").arg(text(own->name)),
        QMessageBox::NoButton, this
    };
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(tl(
        "Symbols inserted in drawings stay. Installed scripts of the package also stay in the scripts folder."
    ));
    const auto* remove = box.addButton(tl("Uninstall"), QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(tl("Cancel"), QMessageBox::RejectRole));
    box.exec();
    if (box.clickedButton() != remove) {
        return;
    }
    const auto done = library_.remove(own->id);
    status_->setText(done ? tl("Package “%1” uninstalled.").arg(text(own->name)) : text(done.error().message));
    fill();
}

void MarketplaceDialog::addFiles(const QStringList& paths) {
    if (busy_ || paths.isEmpty()) {
        return;
    }
    QStringList results;
    std::string last;
    for (const QString& path : paths) {
        auto loaded = package::loadFile(toPath(path));
        MarketLibrary::Done done;
        QString name = QFileInfo{path}.fileName();
        if (loaded) {
            const auto id = loaded->id;
            const QString version = text(loaded->version);
            name = text(loaded->name);
            done = library_.install(std::move(*loaded));
            if (done) {
                last = id;
                results.append(tl("Package “%1” %2 installed.").arg(name, version));
                continue;
            }
        } else {
            done = std::unexpected{loaded.error()};
        }
        results.append(QStringLiteral("%1: %2").arg(name, text(done.error().message)));
    }
    if (!last.empty()) {
        search_->clear();
        showCategory(Category::Installed);
        fill(last);
        list_->scrollToItem(list_->currentItem());
    }
    status_->setText(results.join(u'\n'));
}

void MarketplaceDialog::dragEnterEvent(QDragEnterEvent* event) {
    if (!packagesIn(*event->mimeData()).isEmpty()) {
        event->setDropAction(Qt::CopyAction);
        event->accept();
    }
}

void MarketplaceDialog::dropEvent(QDropEvent* event) {
    const QStringList paths = packagesIn(*event->mimeData());
    event->setDropAction(Qt::CopyAction);
    event->accept();
    // After the drop is over: the program it came from waits for its end.
    QMetaObject::invokeMethod(this, [this, paths] { addFiles(paths); }, Qt::QueuedConnection);
}

void MarketplaceDialog::download(std::vector<package::MarketEntry> packages) {
    if (busy_ || packages.empty()) {
        return;
    }
    waiting_.assign(std::make_move_iterator(packages.begin()), std::make_move_iterator(packages.end()));
    results_.clear();
    busy_ = true;
    downloadNext();
}

void MarketplaceDialog::downloadNext() {
    if (waiting_.empty()) {
        busy_ = false;
        status_->setText(results_.join(u'\n'));
        fill();
        return;
    }
    const auto entry = std::move(waiting_.front());
    waiting_.pop_front();
    const auto tell = [this, entry](qint64 received) {
        status_->setText(tl("Downloading “%1”: %2%").arg(text(entry.name)).arg(100 * received / entry.size));
    };
    tell(0);
    refresh();
    client_->get(
        text(package::marketPathOf(entry)), entry.size, [this, entry](const auto& file) { finish(entry, file); }, tell
    );
}

void MarketplaceDialog::finish(const package::MarketEntry& entry, const std::expected<QByteArray, QString>& file) {
    MarketLibrary::Done done;
    if (!file) {
        done = std::unexpected{package::PackageError{file.error().toStdString()}};
    } else if (auto read = package::readMarketPackage(entry, {file->constData(), static_cast<std::size_t>(file->size())}); !read) {
        done = std::unexpected{read.error()};
    } else {
        done = library_.install(std::move(*read));
    }
    results_.append(
        done ? tl("Package “%1” %2 installed.").arg(text(entry.name), text(entry.version))
             : QStringLiteral("%1: %2").arg(text(entry.name), text(done.error().message))
    );
    downloadNext();
}

} // namespace pongocad::ui
