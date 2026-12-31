#include <pongocad/ui/CoordinateSystemDialog.hpp>

#include "Translated.hpp"

#include <pongocad/core/model/Units.hpp>
#include <pongocad/geodesy/CoordinateSystems.hpp>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <string_view>

namespace pongocad::ui {

namespace {

namespace model = core::model;

constexpr int kNameRole = Qt::UserRole;       ///< in the list of EPSG
constexpr int kSearchedRole = Qt::UserRole + 1;

struct Old {
    std::string_view code;
    const char* zone;
};
constexpr std::array k1965{Old{"EPSG:3120", "I"}, Old{"EPSG:2172", "II"}, Old{"EPSG:2173", "III"}, Old{"EPSG:2174", "IV"}, Old{"EPSG:2175", "V"}};

double metresIn(int unit) {
    return model::insertUnits()[static_cast<std::size_t>(unit)].millimetres / 1000.0;
}

} // namespace

QString coordinateSystemName(const model::CoordinateSystem& system) {
    if (system.code == "EPSG:2180") {
        return QStringLiteral("PL-1992");
    }
    for (int zone = 5; zone <= 8; ++zone) {
        if (system.code == "EPSG:" + std::to_string(2171 + zone)) {
            return tl("PL-2000, zone %1 (%2°E)").arg(zone).arg(zone * 3);
        }
    }
    if (const auto old = std::ranges::find(k1965, system.code, &Old::code); old != k1965.end()) {
        return tl("PL-1965, zone %1").arg(QLatin1String{old->zone});
    }
    return QString::fromStdString(system.name.empty() ? system.code : system.name);
}

CoordinateSystemDialog::CoordinateSystemDialog(
    Purpose purpose, const model::CoordinateSystem& current, int unit, std::optional<core::geometry::Vec2> middle, QWidget* parent
)
    : QDialog{parent}, purpose_{purpose}, current_{current}, middle_{middle} {
    const bool tells = purpose == Purpose::Tell;
    setWindowTitle(purpose == Purpose::File ? tl("Coordinate System of the File") : tells ? tl("Coordinate System of the Map") : tl("Convert to Another Coordinate System"));
    auto* layout = new QVBoxLayout{this};
    auto* now = new QLabel{tl("Now: %1").arg(current.isSet() ? coordinateSystemName(current) : tl("none")), this};
    now->setObjectName(QStringLiteral("currentSystem"));
    now->setVisible(purpose != Purpose::File);
    layout->addWidget(now);

    search_ = new QLineEdit{this};
    search_->setObjectName(QStringLiteral("systemSearch"));
    search_->setPlaceholderText(tl("Search: name, EPSG number or country, e.g. 2000, 2180, Germany"));
    search_->setClearButtonEnabled(true);
    layout->addWidget(search_);

    list_ = new QTreeWidget{this};
    list_->setObjectName(QStringLiteral("systems"));
    list_->setRootIsDecorated(false);
    list_->setUniformRowHeights(true); // there are thousands of them
    list_->setHeaderLabels({tl("Name"), QStringLiteral("EPSG"), tl("Where it is used")});
    fill();
    list_->setColumnWidth(0, 330);
    list_->setColumnWidth(1, 70);
    layout->addWidget(list_, 1);

    if (tells) {
        auto* row = new QHBoxLayout;
        auto* label = new QLabel{tl("One &unit of the drawing is:"), this};
        unit_ = new QComboBox{this};
        unit_->setObjectName(QStringLiteral("mapUnit"));
        const auto units = model::insertUnits();
        for (std::size_t i = 0; i < units.size(); ++i) {
            if (units[i].millimetres > 0.0) {
                unit_->addItem(tl(units[i].name), static_cast<int>(i));
            }
        }
        constexpr int kMetres = 6;
        const int shown = unit_->findData(unit);
        unit_->setCurrentIndex(shown >= 0 ? shown : unit_->findData(kMetres));
        label->setBuddy(unit_);
        row->addWidget(label);
        row->addWidget(unit_);
        row->addStretch();
        layout->addLayout(row);
        connect(unit_, &QComboBox::currentIndexChanged, this, &CoordinateSystemDialog::refresh);
    }

    note_ = new QLabel{this};
    note_->setObjectName(QStringLiteral("systemNote"));
    note_->setWordWrap(true);
    layout->addWidget(note_);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    ok_ = buttons->button(QDialogButtonBox::Ok);
    if (purpose == Purpose::Convert) {
        ok_->setText(tl("Convert"));
    }
    layout->addWidget(buttons);

    connect(search_, &QLineEdit::textChanged, this, &CoordinateSystemDialog::search);
    connect(list_, &QTreeWidget::currentItemChanged, this, &CoordinateSystemDialog::refresh);
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (ok_->isEnabled()) {
            accept();
        }
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    resize(760, 520);
    search_->setFocus();
    refresh();
}

void CoordinateSystemDialog::fill() {
    QList<QTreeWidgetItem*> rows;
    if (purpose_ == Purpose::Tell) {
        rows << new QTreeWidgetItem{QStringList{tl("(the drawing lies on no map)")}};
    }
    if (purpose_ == Purpose::File) {
        auto* degrees = new QTreeWidgetItem{QStringList{tl("Longitude and latitude in degrees (WGS 84)"), QStringLiteral("4326")}};
        degrees->setData(0, kNameRole, QStringLiteral("WGS 84"));
        degrees->setData(0, kSearchedRole, degrees->text(0) + QStringLiteral(" 4326"));
        rows << degrees;
    }
    for (const auto& system : geodesy::projectedSystems()) {
        const auto name = QString::fromStdString(system.name);
        const auto shown = coordinateSystemName({system.code, system.name});
        const auto number = QString::fromStdString(system.code).section(QLatin1Char{':'}, 1);
        const auto area = QString::fromStdString(system.area);
        auto* row = new QTreeWidgetItem{QStringList{shown, number, area}};
        row->setData(0, kNameRole, name);
        row->setData(0, kSearchedRole, QStringList{shown, name, number, area}.join(QLatin1Char{' '}));
        row->setToolTip(0, name);
        row->setToolTip(2, area);
        rows << row;
    }
    list_->addTopLevelItems(rows);
    choose(current_.code);
}

void CoordinateSystemDialog::choose(const std::string& code) {
    const auto number = QString::fromStdString(code).section(QLatin1Char{':'}, 1);
    const auto found = number.isEmpty() ? QList<QTreeWidgetItem*>{} : list_->findItems(number, Qt::MatchExactly, 1);
    if (!found.isEmpty()) {
        list_->setCurrentItem(found.front());
        list_->scrollToItem(found.front());
    }
}

void CoordinateSystemDialog::search(const QString& text) {
    QList<QRegularExpression> words;
    for (const auto& word : text.split(QLatin1Char{' '}, Qt::SkipEmptyParts)) {
        // "2000 7" means zone 7, not a number with a 7 somewhere in it.
        const auto before = word.front().isDigit() ? QStringLiteral("(?<!\\d)") : QString{};
        words << QRegularExpression{before + QRegularExpression::escape(word), QRegularExpression::CaseInsensitiveOption};
    }
    QTreeWidgetItem* first = nullptr;
    for (int i = 0; i < list_->topLevelItemCount(); ++i) {
        auto* row = list_->topLevelItem(i);
        const auto searched = row->data(0, kSearchedRole).toString();
        const bool found = std::ranges::all_of(words, [&](const QRegularExpression& word) { return searched.contains(word); });
        row->setHidden(!found);
        first = found && first == nullptr ? row : first;
    }
    if (!words.isEmpty()) {
        list_->setCurrentItem(first);
    }
    refresh();
}

model::CoordinateSystem CoordinateSystemDialog::system() const {
    const auto* row = list_->currentItem();
    if (row == nullptr || row->text(1).isEmpty()) {
        return {};
    }
    return {"EPSG:" + row->text(1).toStdString(), row->data(0, kNameRole).toString().toStdString()};
}

int CoordinateSystemDialog::unit() const {
    return unit_ != nullptr ? unit_->currentData().toInt() : 0;
}

QString CoordinateSystemDialog::warning() const {
    const auto chosen = system();
    if (purpose_ != Purpose::Tell || !chosen.isSet() || !middle_ || geodesy::isUsedAt(chosen.code, metresIn(unit()), *middle_)) {
        return {};
    }
    return tl("The objects of the drawing lie outside the area where this system is used. Check the system and the unit.");
}

void CoordinateSystemDialog::refresh() {
    const auto chosen = system();
    const bool other = chosen.code != current_.code;
    ok_->setEnabled(list_->currentItem() != nullptr && (purpose_ == Purpose::Tell || (chosen.isSet() && (other || purpose_ == Purpose::File))));
    const auto wrong = warning();
    note_->setText(
        !wrong.isEmpty()              ? wrong
        : purpose_ == Purpose::File   ? tl("The file does not say in what coordinate system it is. Ask the one who made it, or try the system of the area.")
        : purpose_ == Purpose::Convert ? tl("All objects of the model move to their places on the other map. Undo brings them back.")
                                       : tl("The objects stay where they are. To move them to another map, use conversion.")
    );
}

} // namespace pongocad::ui
