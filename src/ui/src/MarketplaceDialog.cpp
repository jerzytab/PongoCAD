#include <microcad/ui/MarketplaceDialog.hpp>

#include <microcad/ui/MarketClient.hpp>

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace package = io::package;
using package::MarketState;

namespace {

constexpr int kIndexRole = Qt::UserRole; ///< index into the packages of the index

QString text(const std::string& value) {
    return QString::fromStdString(value);
}

QString joined(const std::vector<std::string>& names) {
    QStringList out;
    for (const auto& name : names) {
        out.append(text(name));
    }
    return out.join(QStringLiteral(", "));
}

} // namespace

MarketplaceDialog::MarketplaceDialog(const QUrl& address, Installed installed, Install install, QWidget* parent)
    : QDialog{parent}, installed_{std::move(installed)}, install_{std::move(install)}, client_{new MarketClient{address, this}} {
    setWindowTitle(QStringLiteral("Marketplace"));
    resize(820, 520);
    auto* layout = new QVBoxLayout{this};
    search_ = new QLineEdit{this};
    search_->setObjectName(QStringLiteral("marketSearch"));
    search_->setPlaceholderText(QStringLiteral("Szukaj paczki albo symbolu, na przykład hydrant"));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);

    auto* row = new QHBoxLayout;
    layout->addLayout(row, 1);
    list_ = new QListWidget{this};
    list_->setObjectName(QStringLiteral("marketPackages"));
    list_->setWordWrap(true);
    list_->setSpacing(2);
    row->addWidget(list_, 2);
    auto* right = new QVBoxLayout;
    row->addLayout(right, 3);
    details_ = new QPlainTextEdit{this}; // plain: the text comes from strangers
    details_->setObjectName(QStringLiteral("marketDetails"));
    details_->setReadOnly(true);
    right->addWidget(details_, 1);
    get_ = new QPushButton{this};
    get_->setObjectName(QStringLiteral("marketGet"));
    get_->setAutoDefault(false);
    right->addWidget(get_);

    status_ = new QLabel{this};
    status_->setObjectName(QStringLiteral("marketStatus"));
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    layout->addWidget(status_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Close, this};
    buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("Zamknij"));
    buttons->button(QDialogButtonBox::Close)->setAutoDefault(false); // Enter is for the search
    reload_ = buttons->addButton(QStringLiteral("Odśwież"), QDialogButtonBox::ResetRole);
    reload_->setObjectName(QStringLiteral("marketReload"));
    reload_->setAutoDefault(false);
    updateAll_ = buttons->addButton(QStringLiteral("Aktualizuj wszystkie"), QDialogButtonBox::ActionRole);
    updateAll_->setObjectName(QStringLiteral("marketUpdateAll"));
    updateAll_->setAutoDefault(false);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(search_, &QLineEdit::textChanged, this, &MarketplaceDialog::search);
    connect(list_, &QListWidget::currentRowChanged, this, &MarketplaceDialog::refresh);
    connect(reload_, &QPushButton::clicked, this, &MarketplaceDialog::load);
    connect(get_, &QPushButton::clicked, this, [this] {
        if (const auto* entry = chosen()) {
            download({*entry});
        }
    });
    connect(updateAll_, &QPushButton::clicked, this, [this] {
        std::vector<package::MarketEntry> all;
        for (const auto* entry : outdated()) {
            all.push_back(*entry);
        }
        download(std::move(all));
    });
    load();
}

const package::MarketEntry* MarketplaceDialog::chosen() const {
    const auto* item = list_->currentItem();
    return item != nullptr && !item->isHidden() ? &index_.packages[item->data(kIndexRole).toUInt()] : nullptr;
}

MarketState MarketplaceDialog::stateOf(const package::MarketEntry& entry) const {
    return package::marketStateOf(entry, installed_(entry.id).get());
}

std::vector<const package::MarketEntry*> MarketplaceDialog::outdated() const {
    std::vector<const package::MarketEntry*> out;
    for (const auto& entry : index_.packages) {
        if (stateOf(entry) == MarketState::Outdated) {
            out.push_back(&entry);
        }
    }
    return out;
}

void MarketplaceDialog::load() {
    busy_ = true;
    status_->setText(QStringLiteral("Pobieranie spisu paczek..."));
    refresh();
    client_->get(QStringLiteral("index.json"), package::kLargestIndex, [this](const auto& file) {
        busy_ = false;
        QString trouble;
        if (!file) {
            trouble = file.error();
        } else if (auto read = package::readMarketIndex({file->constData(), static_cast<std::size_t>(file->size())}); !read) {
            trouble = text(read.error().message);
        } else {
            index_ = std::move(*read);
            fill();
        }
        if (!trouble.isEmpty()) {
            status_->setText(QStringLiteral("Nie udało się wczytać spisu paczek. %1").arg(trouble));
        } else if (index_.packages.empty()) {
            status_->setText(QStringLiteral("W Marketplace nie ma jeszcze żadnej paczki."));
        } else {
            const auto updates = outdated().size();
            status_->setText(
                QStringLiteral("Paczki: %1. Aktualizacje: %2.").arg(index_.packages.size()).arg(updates)
                + (index_.skipped > 0 ? QStringLiteral(" Pominięte uszkodzone wpisy: %1.").arg(index_.skipped) : QString{})
            );
        }
        refresh();
    });
}

void MarketplaceDialog::fill() {
    const auto* before = chosen();
    const auto id = before != nullptr ? before->id : std::string{};
    list_->clear();
    int row = 0;
    for (int i = 0; i < static_cast<int>(index_.packages.size()); ++i) {
        const auto& entry = index_.packages[static_cast<std::size_t>(i)];
        (new QListWidgetItem{list_})->setData(kIndexRole, i);
        if (entry.id == id) {
            row = i;
        }
    }
    list_->setCurrentRow(list_->count() > 0 ? row : -1);
    search();
}

void MarketplaceDialog::search() {
    const auto words = search_->text().split(u' ', Qt::SkipEmptyParts);
    int first = -1;
    for (int row = 0; row < list_->count(); ++row) {
        auto* item = list_->item(row);
        const auto& entry = index_.packages[item->data(kIndexRole).toUInt()];
        const QString all = QStringList{
            text(entry.name), text(entry.author), text(entry.description), joined(entry.symbols), joined(entry.scripts)
        }.join(u'\n');
        const bool matches =
            std::ranges::all_of(words, [&](const QString& word) { return all.contains(word, Qt::CaseInsensitive); });
        item->setHidden(!matches);
        if (matches && first < 0) {
            first = row;
        }
    }
    if (chosen() == nullptr && first >= 0) {
        list_->setCurrentRow(first);
    }
    refresh();
}

void MarketplaceDialog::refresh() {
    for (int row = 0; row < list_->count(); ++row) {
        const auto& entry = index_.packages[list_->item(row)->data(kIndexRole).toUInt()];
        QString state;
        switch (stateOf(entry)) {
            case MarketState::NotInstalled: state = QStringLiteral("Wersja %1").arg(text(entry.version)); break;
            case MarketState::Installed: state = QStringLiteral("W bibliotece"); break;
            case MarketState::Outdated: state = QStringLiteral("Jest nowsza wersja: %1").arg(text(entry.version)); break;
            case MarketState::OtherAuthor: state = QStringLiteral("W bibliotece jest inna paczka o tej nazwie"); break;
        }
        list_->item(row)->setText(text(entry.name) + u'\n' + state);
    }

    const auto* entry = chosen();
    const auto state = entry != nullptr ? stateOf(*entry) : MarketState::NotInstalled;
    QStringList lines;
    if (entry != nullptr) {
        lines.append(text(entry->name));
        lines.append(QStringLiteral("Wersja %1, autor: %2").arg(text(entry->version), entry->author.empty() ? QStringLiteral("nie podano") : text(entry->author)));
        lines.append(QStringLiteral("Licencja: %1").arg(entry->licence.empty() ? QStringLiteral("nie podano") : text(entry->licence)));
        lines.append(QStringLiteral("Wielkość pliku: %1").arg(QLocale{QLocale::Polish}.formattedDataSize(entry->size, 1)));
        if (const auto installed = installed_(entry->id)) {
            lines.append(QStringLiteral("W bibliotece masz wersję %1, autor: %2").arg(
                text(installed->version), installed->author.empty() ? QStringLiteral("nie podano") : text(installed->author)
            ));
        }
        if (!entry->description.empty()) {
            lines.append({QString{}, text(entry->description)});
        }
        if (!entry->symbols.empty()) {
            lines.append({QString{}, QStringLiteral("Symbole (%1): %2").arg(entry->symbols.size()).arg(joined(entry->symbols))});
        }
        if (!entry->scripts.empty()) {
            lines.append({QString{}, QStringLiteral("Skrypty (%1): %2").arg(entry->scripts.size()).arg(joined(entry->scripts))});
            lines.append(QStringLiteral("Przed uruchomieniem skryptu MicroCAD zapyta o zgodę."));
        }
    } else if (list_->count() > 0) {
        lines.append(QStringLiteral("Nic nie pasuje do szukanego tekstu."));
    }
    details_->setPlainText(lines.join(u'\n'));

    get_->setEnabled(!busy_ && entry != nullptr && state != MarketState::Installed);
    get_->setText(
        entry == nullptr || state == MarketState::NotInstalled ? QStringLiteral("Dodaj do biblioteki")
        : state == MarketState::Installed                      ? QStringLiteral("Już w bibliotece")
        : state == MarketState::Outdated                       ? QStringLiteral("Aktualizuj do wersji %1").arg(text(entry->version))
                                                               : QStringLiteral("Zastąp paczkę w bibliotece")
    );
    updateAll_->setEnabled(!busy_ && !outdated().empty());
    reload_->setEnabled(!busy_);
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
        refresh();
        return;
    }
    const auto entry = std::move(waiting_.front());
    waiting_.pop_front();
    const auto tell = [this, entry](qint64 received) {
        status_->setText(QStringLiteral("Pobieranie „%1”: %2%").arg(text(entry.name)).arg(100 * received / entry.size));
    };
    tell(0);
    refresh();
    client_->get(
        text(package::marketPathOf(entry)), entry.size, [this, entry](const auto& file) { finish(entry, file); }, tell
    );
}

void MarketplaceDialog::finish(const package::MarketEntry& entry, const std::expected<QByteArray, QString>& file) {
    std::expected<void, package::PackageError> done;
    if (!file) {
        done = std::unexpected{package::PackageError{file.error().toStdString()}};
    } else if (auto read = package::readMarketPackage(entry, {file->constData(), static_cast<std::size_t>(file->size())}); !read) {
        done = std::unexpected{read.error()};
    } else {
        done = install_(std::move(*read));
    }
    results_.append(
        done ? QStringLiteral("Paczka „%1” %2 jest w bibliotece.").arg(text(entry.name), text(entry.version))
             : QStringLiteral("%1: %2").arg(text(entry.name), text(done.error().message))
    );
    downloadNext();
}

} // namespace microcad::ui
