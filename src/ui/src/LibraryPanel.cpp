#include <microcad/ui/LibraryPanel.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace microcad::ui {

namespace {

constexpr QSize kPicture{72, 56};
constexpr int kPackageRole = Qt::UserRole;     ///< index into packages_
constexpr int kSymbolRole = Qt::UserRole + 1;  ///< entity id

} // namespace

LibraryPanel::LibraryPanel(QWidget* parent) : QDockWidget{QStringLiteral("Biblioteka"), parent} {
    setObjectName(QStringLiteral("LibraryPanel"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);

    package_ = new QComboBox{body};
    package_->setObjectName(QStringLiteral("libraryPackage"));
    package_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon); // long names must not widen the panel
    layout->addWidget(package_);
    search_ = new QLineEdit{body};
    search_->setObjectName(QStringLiteral("librarySearch"));
    search_->setPlaceholderText(QStringLiteral("Szukaj symbolu"));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);

    symbols_ = new QListWidget{body};
    symbols_->setObjectName(QStringLiteral("librarySymbols"));
    symbols_->setViewMode(QListView::IconMode);
    symbols_->setMovement(QListView::Static);
    symbols_->setResizeMode(QListView::Adjust);
    symbols_->setWordWrap(true);
    symbols_->setUniformItemSizes(true);
    symbols_->setIconSize(kPicture);
    symbols_->setGridSize(kPicture + QSize{24, 48});
    layout->addWidget(symbols_, 1);

    details_ = new QLabel{body};
    details_->setObjectName(QStringLiteral("libraryDetails"));
    details_->setTextFormat(Qt::PlainText); // from the package
    details_->setWordWrap(true);
    layout->addWidget(details_);

    mapRow_ = new QWidget{body};
    auto* map = new QFormLayout{mapRow_};
    map->setContentsMargins(0, 0, 0, 0);
    mapScale_ = new QComboBox{mapRow_};
    mapScale_->setObjectName(QStringLiteral("libraryMapScale"));
    mapScale_->setEditable(true);
    mapScale_->setInsertPolicy(QComboBox::NoInsert);
    mapScale_->setValidator(new QIntValidator{1, 10'000'000, mapScale_});
    mapScale_->addItems({QStringLiteral("500"), QStringLiteral("1000"), QStringLiteral("2000"), QStringLiteral("5000")});
    map->addRow(QStringLiteral("Skala mapy 1:"), mapScale_);
    unit_ = new QComboBox{mapRow_};
    unit_->setObjectName(QStringLiteral("libraryUnit"));
    unit_->addItem(QStringLiteral("1 metr"), 1000.0);
    unit_->addItem(QStringLiteral("1 centymetr"), 10.0);
    unit_->addItem(QStringLiteral("1 milimetr"), 1.0);
    map->addRow(QStringLiteral("Jednostka rysunku to"), unit_);
    layout->addWidget(mapRow_);

    auto* market = new QPushButton{QStringLiteral("Marketplace..."), body};
    market->setObjectName(QStringLiteral("libraryMarket"));
    market->setToolTip(QStringLiteral("Pobierz gotowe paczki z internetu"));
    layout->addWidget(market);
    connect(market, &QPushButton::clicked, this, &LibraryPanel::marketClicked);
    auto* buttons = new QHBoxLayout;
    auto* add = new QPushButton{QStringLiteral("Dodaj paczkę..."), body};
    add->setObjectName(QStringLiteral("libraryAdd"));
    remove_ = new QPushButton{QStringLiteral("Usuń paczkę..."), body};
    remove_->setObjectName(QStringLiteral("libraryRemove"));
    remove_->setToolTip(QStringLiteral("Wybierz najpierw paczkę z listy u góry"));
    buttons->addWidget(add);
    buttons->addWidget(remove_);
    layout->addLayout(buttons);

    connect(search_, &QLineEdit::textChanged, this, &LibraryPanel::refresh);
    connect(package_, &QComboBox::currentIndexChanged, this, &LibraryPanel::refresh);
    connect(symbols_, &QListWidget::itemClicked, this, &LibraryPanel::choose);
    connect(search_, &QLineEdit::returnPressed, this, [this] {
        for (int row = 0; row < symbols_->count(); ++row) {
            if (!symbols_->item(row)->isHidden()) {
                symbols_->setCurrentRow(row);
                choose(symbols_->item(row));
                return;
            }
        }
    });
    connect(mapScale_, &QComboBox::currentTextChanged, this, &LibraryPanel::placementChanged);
    connect(unit_, &QComboBox::currentIndexChanged, this, &LibraryPanel::placementChanged);
    connect(add, &QPushButton::clicked, this, &LibraryPanel::addClicked);
    connect(remove_, &QPushButton::clicked, this, [this] {
        if (const auto package = chosenPackage()) {
            emit removeClicked(package);
        }
    });

    setWidget(body);
    setMinimumWidth(260);
    refresh();
}

void LibraryPanel::showPackages(std::span<const PackagePtr> packages, const Preview& preview) {
    const auto before = chosenPackage();
    packages_.assign(packages.begin(), packages.end());
    {
        const QSignalBlocker quiet{package_};
        package_->clear();
        package_->addItem(QStringLiteral("Wszystkie paczki"));
        for (const auto& package : packages_) {
            package_->addItem(QString::fromStdString(package->name), QString::fromStdString(package->id));
        }
    }
    symbols_->clear();
    for (int i = 0; i < static_cast<int>(packages_.size()); ++i) {
        const auto& package = *packages_[static_cast<std::size_t>(i)];
        for (const auto* symbol : io::package::symbolsOf(package)) {
            const auto name = QString::fromStdString(std::get<core::model::Insert>(symbol->geometry).blockName());
            auto* item = new QListWidgetItem{QIcon{preview(package.drawing, *symbol, kPicture)}, name, symbols_};
            item->setData(kPackageRole, i);
            item->setData(kSymbolRole, QVariant::fromValue(static_cast<qulonglong>(symbol->id.value)));
            const auto* layer = package.drawing.findLayer(symbol->layerId);
            item->setToolTip(QStringLiteral("<p>%1</p><p>Warstwa: %2<br>Paczka: %3</p>").arg(
                name.toHtmlEscaped(),
                layer != nullptr && symbol->layerId != core::model::LayerId{1} ? QString::fromStdString(layer->name).toHtmlEscaped()
                                                                              : QStringLiteral("bieżąca"),
                QString::fromStdString(package.name).toHtmlEscaped()
            ));
        }
    }
    choosePackage(before ? before->id : std::string{});
}

void LibraryPanel::choosePackage(const std::string& id) {
    package_->setCurrentIndex(id.empty() ? 0 : std::max(0, package_->findData(QString::fromStdString(id))));
    refresh();
}

LibraryPanel::PackagePtr LibraryPanel::chosenPackage() const {
    const int index = package_->currentIndex() - 1;
    return index >= 0 && index < static_cast<int>(packages_.size()) ? packages_[static_cast<std::size_t>(index)] : nullptr;
}

void LibraryPanel::choose(const QListWidgetItem* item) {
    emit symbolChosen(packages_[item->data(kPackageRole).toUInt()], item->data(kSymbolRole).toULongLong());
}

void LibraryPanel::refresh() {
    const auto chosen = chosenPackage();
    const auto words = search_->text().split(u' ', Qt::SkipEmptyParts);
    int shown = 0;
    for (int row = 0; row < symbols_->count(); ++row) {
        auto* item = symbols_->item(row);
        const bool matches = (!chosen || packages_[item->data(kPackageRole).toUInt()] == chosen)
            && std::ranges::all_of(words, [&](const QString& word) { return item->text().contains(word, Qt::CaseInsensitive); });
        item->setHidden(!matches);
        shown += matches ? 1 : 0;
    }
    remove_->setEnabled(chosen != nullptr);
    mapRow_->setVisible(std::ranges::any_of(packages_, [&](const auto& package) {
        return package->mapSigns && (!chosen || package == chosen);
    }));
    if (packages_.empty()) {
        details_->setText(QStringLiteral("Nie ma jeszcze żadnej paczki. Pobierz ją z Marketplace albo przeciągnij plik .mcpack na okno."));
    } else if (!words.isEmpty() && shown == 0) {
        details_->setText(QStringLiteral("Nic nie pasuje do szukanego tekstu."));
    } else if (chosen) {
        QStringList lines{QStringLiteral("Wersja %1").arg(QString::fromStdString(chosen->version))};
        if (!chosen->author.empty()) {
            lines.front() += QStringLiteral(", autor: %1").arg(QString::fromStdString(chosen->author));
        }
        if (!chosen->licence.empty()) {
            lines.append(QStringLiteral("Licencja: %1").arg(QString::fromStdString(chosen->licence)));
        }
        if (!chosen->description.empty()) {
            lines.append(QString::fromStdString(chosen->description));
        }
        details_->setText(lines.join(u'\n'));
    } else {
        details_->setText(QStringLiteral("Kliknij symbol, a potem wskaż miejsce na rysunku. Znak liniowy lub powierzchniowy narysuj punkt po punkcie i zakończ klawiszem Enter."));
    }
}

int LibraryPanel::mapScale() const {
    return std::max(1, mapScale_->currentText().toInt());
}

void LibraryPanel::setMapScale(int scale) {
    mapScale_->setCurrentText(QString::number(std::max(1, scale)));
}

double LibraryPanel::unitMillimetres() const {
    return unit_->currentData().toDouble();
}

void LibraryPanel::setUnitMillimetres(double length) {
    for (int i = 0; i < unit_->count(); ++i) {
        if (core::geometry::isClose(unit_->itemData(i).toDouble(), length)) {
            unit_->setCurrentIndex(i);
        }
    }
}

} // namespace microcad::ui
