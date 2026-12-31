#include "MapServiceDialog.hpp"

#include "Translated.hpp"

#include <pongocad/geodesy/CoordinateSystems.hpp>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <iterator>
#include <ranges>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kLayerRole = Qt::UserRole;

/// Official addresses, checked with the pages of Geoportal and OpenStreetMap.
void addKnown(QComboBox& box) {
    const auto add = [&](const QString& name, const char* address) { box.addItem(name, QString::fromLatin1(address)); };
    add(tl("Geoportal: aerial photos of Poland"), "https://mapy.geoportal.gov.pl/wss/service/PZGIK/ORTO/WMTS/StandardResolution");
    add(tl("Geoportal: plots and buildings of Poland"), "https://integracja.gugik.gov.pl/cgi-bin/KrajowaIntegracjaEwidencjiGruntow");
    add(tl("Geoportal: plots and buildings of Poland with data (WFS)"), "https://mapy.geoportal.gov.pl/wss/service/PZGiK/EGIB/WFS/UslugaZbiorcza");
    add(tl("Geoportal: base map of Poland"), "https://mapy.geoportal.gov.pl/wss/service/WMTS/guest/wmts/G2_MOBILE_500");
    add(QStringLiteral("OpenStreetMap"), "https://tile.openstreetmap.org/{z}/{x}/{y}.png");
}

} // namespace

MapServiceDialog::MapServiceDialog(QWidget* parent) : QDialog{parent} {
    setWindowTitle(tl("Add a Map from the Internet"));
    auto* layout = new QVBoxLayout{this};
    auto* label = new QLabel{tl("Address of a WMS, WMTS or WFS service, or a map from the list:"), this};
    layout->addWidget(label);
    auto* row = new QHBoxLayout;
    address_ = new QComboBox{this};
    address_->setObjectName(QStringLiteral("serviceAddress"));
    address_->setEditable(true);
    address_->setInsertPolicy(QComboBox::NoInsert);
    addKnown(*address_);
    address_->setCurrentIndex(-1);
    address_->clearEditText();
    address_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    label->setBuddy(address_);
    row->addWidget(address_, 1);
    connect_ = new QPushButton{tl("Connect"), this};
    connect_->setObjectName(QStringLiteral("serviceConnect"));
    row->addWidget(connect_);
    layout->addLayout(row);

    about_ = new QLabel{this};
    about_->setObjectName(QStringLiteral("serviceAbout"));
    about_->setTextFormat(Qt::PlainText);
    about_->setWordWrap(true);
    about_->setText(tl("The server will see your IP address and the places on the map that you look at. The drawing is not sent."));
    layout->addWidget(about_);

    search_ = new QLineEdit{this};
    search_->setObjectName(QStringLiteral("serviceSearch"));
    search_->setPlaceholderText(tl("Search"));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);
    layers_ = new QTreeWidget{this};
    layers_->setObjectName(QStringLiteral("serviceLayers"));
    layers_->setHeaderHidden(true);
    layout->addWidget(layers_, 1);

    auto* styleRow = new QHBoxLayout;
    styleLabel_ = new QLabel{tl("Style:"), this};
    style_ = new QComboBox{this};
    style_->setObjectName(QStringLiteral("serviceStyle"));
    styleLabel_->setBuddy(style_);
    styleRow->addWidget(styleLabel_);
    styleRow->addWidget(style_, 1);
    layout->addLayout(styleRow);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    layout->addWidget(buttons);

    connect(address_, &QComboBox::editTextChanged, this, &MapServiceDialog::updateButtons);
    connect(connect_, &QPushButton::clicked, this, &MapServiceDialog::connectToService);
    connect(search_, &QLineEdit::textChanged, this, &MapServiceDialog::filter);
    connect(layers_, &QTreeWidget::itemChanged, this, &MapServiceDialog::updateButtons);
    connect(layers_, &QTreeWidget::currentItemChanged, this, &MapServiceDialog::showStyles);
    connect(style_, &QComboBox::activated, this, [this](int index) {
        if (const auto* item = layers_->currentItem()) {
            styles_.insert_or_assign(item->data(0, kLayerRole).toULongLong(), style_->itemData(index).toString().toStdString());
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    showStyles();
    updateButtons();
    resize(560, 520);
}

QString MapServiceDialog::address() const {
    const auto typed = address_->currentText().trimmed();
    const int known = address_->findText(typed, Qt::MatchExactly);
    return known >= 0 ? address_->itemData(known).toString() : typed;
}

void MapServiceDialog::connectToService() {
    const auto typed = address();
    if (const auto trouble = MapServiceStore::troubleOf(typed); !trouble.isEmpty()) {
        about_->setText(trouble);
        return;
    }
    layers_->clear();
    service_.reset();
    connected_ = QString::fromStdString(io::geo::bareAddress(typed.toStdString()));
    about_->setText(tl("Connecting to %1...").arg(MapServiceStore::serverOf(typed)));
    updateButtons();
    MapServiceStore::instance().describe(typed, this, [this, number = ++asked_](std::expected<MapServiceStore::ServicePtr, QString> service) {
        if (number != asked_) {
            return;
        }
        if (service) {
            showService(*service);
        } else {
            about_->setText(service.error());
        }
    });
}

void MapServiceDialog::showService(const MapServiceStore::ServicePtr& service) {
    service_ = service;
    styles_.clear();
    QStringList about{QString::fromStdString(service->title)};
    constexpr qsizetype kLongest = 500; // some put whole regulations there
    if (const auto terms = QString::fromStdString(service->terms); !terms.isEmpty()) {
        about << tl("Terms of use: %1").arg(terms.size() > kLongest ? terms.first(kLongest) + QStringLiteral("…") : terms);
    }
    about_->setText(about.join(QLatin1Char{'\n'}));

    const QSignalBlocker quiet{layers_};
    std::vector<QTreeWidgetItem*> above;
    int named = 0;
    for (std::size_t i = 0; i < service->layers.size(); ++i) {
        const auto& layer = service->layers[i];
        above.resize(std::min(above.size(), static_cast<std::size_t>(layer.depth)));
        auto* item = above.empty() ? new QTreeWidgetItem{layers_} : new QTreeWidgetItem{above.back()};
        above.push_back(item);
        item->setText(0, QString::fromStdString(layer.title));
        item->setToolTip(0, QString::fromStdString(layer.name));
        item->setData(0, kLayerRole, static_cast<qulonglong>(i));
        if (!layer.name.empty()) {
            item->setCheckState(0, Qt::Unchecked);
            ++named;
        }
    }
    layers_->expandToDepth(1);
    if (named == 1) {
        for (QTreeWidgetItemIterator it{layers_}; *it != nullptr; ++it) {
            if ((*it)->data(0, Qt::CheckStateRole).isValid()) {
                (*it)->setCheckState(0, Qt::Checked);
                layers_->setCurrentItem(*it);
            }
        }
    }
    filter(search_->text());
    showStyles();
    updateButtons();
}

void MapServiceDialog::showStyles() {
    const auto* item = layers_->currentItem();
    const auto at = item != nullptr ? static_cast<std::size_t>(item->data(0, kLayerRole).toULongLong()) : 0;
    const auto* layer = item != nullptr && service_ ? &service_->layers[at] : nullptr;
    style_->clear();
    const bool many = layer != nullptr && !layer->name.empty() && layer->styles.size() > 1;
    if (many) {
        for (const auto& style : layer->styles) {
            style_->addItem(QString::fromStdString(style.title.empty() ? style.name : style.title), QString::fromStdString(style.name));
        }
        if (const auto known = styles_.find(at); known != styles_.end()) {
            style_->setCurrentIndex(style_->findData(QString::fromStdString(known->second)));
        }
    }
    style_->setVisible(many);
    styleLabel_->setVisible(many);
}

void MapServiceDialog::filter(const QString& text) {
    const auto words = text.split(QLatin1Char{' '}, Qt::SkipEmptyParts);
    for (QTreeWidgetItemIterator it{layers_}; *it != nullptr; ++it) {
        (*it)->setHidden(!words.isEmpty());
    }
    for (QTreeWidgetItemIterator it{layers_}; *it != nullptr && !words.isEmpty(); ++it) {
        const auto name = (*it)->text(0) + QLatin1Char{' '} + (*it)->toolTip(0);
        if (std::ranges::all_of(words, [&](const QString& word) { return name.contains(word, Qt::CaseInsensitive); })) {
            for (auto* item = *it; item != nullptr; item = item->parent()) {
                item->setHidden(false);
                item->setExpanded(true);
            }
        }
    }
}

void MapServiceDialog::updateButtons() {
    connect_->setEnabled(!address_->currentText().trimmed().isEmpty());
    ok_->setEnabled(!chosen().empty());
    (ok_->isEnabled() ? ok_ : connect_)->setDefault(true);
}

std::vector<MapServiceDialog::Chosen> MapServiceDialog::chosen() const {
    std::vector<Chosen> out;
    for (QTreeWidgetItemIterator it{layers_, QTreeWidgetItemIterator::Checked}; *it != nullptr && service_; ++it) {
        const auto at = static_cast<std::size_t>((*it)->data(0, kLayerRole).toULongLong());
        const auto& layer = service_->layers[at];
        Chosen one{.opaque = layer.opaque};
        one.layer.name = layer.title;
        one.layer.file = connected_.toStdString();
        one.layer.table = layer.name;
        one.layer.source = service_->source;
        if (const auto style = styles_.find(at); style != styles_.end()) {
            one.layer.style = style->second;
        }
        out.push_back(std::move(one));
    }
    return out;
}

std::string MapServiceDialog::proposedSystem() const {
    std::vector<std::string> systems;
    for (const auto& one : chosen()) {
        const auto* layer = service_->find(one.layer.table);
        systems.insert(systems.end(), layer->systems.begin(), layer->systems.end());
    }
    std::ranges::transform(service_ ? service_->sets : std::vector<io::geo::TileSet>{}, std::back_inserter(systems), &io::geo::TileSet::system);
    for (const char* const best : {"EPSG:2180", "EPSG:3857"}) {
        if (std::ranges::contains(systems, best)) {
            return best;
        }
    }
    const auto plane = std::ranges::find_if(systems | std::views::take(50), [](const std::string& one) { return geodesy::findSystem(one).has_value(); });
    return plane != std::ranges::end(systems | std::views::take(50)) ? *plane : std::string{};
}

} // namespace pongocad::ui
