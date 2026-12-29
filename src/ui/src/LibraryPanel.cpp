#include <pongocad/ui/LibraryPanel.hpp>

#include "DockTitle.hpp"
#include "Translated.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>

#include <QComboBox>
#include <QFormLayout>
#include <QIcon>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace pongocad::ui {

namespace {

constexpr QSize kPicture{72, 56};
constexpr int kPackageRole = Qt::UserRole;     ///< index into packages_
constexpr int kSymbolRole = Qt::UserRole + 1;  ///< entity id

} // namespace

LibraryPanel::LibraryPanel(QWidget* parent) : QDockWidget{tl("Library"), parent} {
    setObjectName(QStringLiteral("LibraryPanel"));
    setTitleBarWidget(new DockTitle{*this});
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
    search_->setPlaceholderText(tl("Search symbols"));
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
    map->addRow(tl("Map scale 1:"), mapScale_);
    unit_ = new QComboBox{mapRow_};
    unit_->setObjectName(QStringLiteral("libraryUnit"));
    unit_->addItem(tl("meter"), 1000.0);
    unit_->addItem(tl("centimeter"), 10.0);
    unit_->addItem(tl("millimeter"), 1.0);
    map->addRow(tl("A drawing unit is a"), unit_);
    layout->addWidget(mapRow_);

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
        package_->addItem(tl("All packages"));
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
            item->setToolTip(tl("<p>%1</p><p>Layer: %2<br>Package: %3</p>").arg(
                name.toHtmlEscaped(),
                layer != nullptr && symbol->layerId != core::model::LayerId{1} ? QString::fromStdString(layer->name).toHtmlEscaped()
                                                                              : tl("current"),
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
    mapRow_->setVisible(std::ranges::any_of(packages_, [&](const auto& package) {
        return package->mapSigns && (!chosen || package == chosen);
    }));
    if (packages_.empty()) {
        details_->setText(tl(
            "There are no packages yet. Add one in the Marketplace window in the Insert menu or by dragging a "
            ".pongopack file onto the window."));
    } else if (!words.isEmpty() && shown == 0) {
        details_->setText(tl("Nothing matches the search text."));
    } else if (chosen) {
        QStringList lines{tl("Version %1").arg(QString::fromStdString(chosen->version))};
        if (!chosen->author.empty()) {
            lines.front() += tl(", author: %1").arg(QString::fromStdString(chosen->author));
        }
        if (!chosen->licence.empty()) {
            lines.append(tl("License: %1").arg(QString::fromStdString(chosen->licence)));
        }
        if (!chosen->description.empty()) {
            lines.append(QString::fromStdString(chosen->description));
        }
        details_->setText(lines.join(u'\n'));
    } else {
        details_->setText(tl(
            "Click a symbol, then pick a place in the drawing. Draw a line or area sign point by point and "
            "finish with Enter."));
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

} // namespace pongocad::ui
