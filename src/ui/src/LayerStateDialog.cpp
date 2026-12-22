#include <microcad/ui/LayerStateDialog.hpp>

#include <microcad/core/model/LayerHistory.hpp>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

namespace microcad::ui {

namespace {

namespace model = core::model;

enum Column { kName, kDescription, kSame, kColumns };

} // namespace

LayerStateDialog::LayerStateDialog(const model::Document& document, QWidget* parent)
    : QDialog{parent}, document_{document}, states_{document.layerStates()} {
    setWindowTitle(QStringLiteral("Menedżer stanów warstw"));
    resize(620, 460);
    auto* layout = new QVBoxLayout{this};

    table_ = new QTableWidget{0, kColumns, this};
    table_->setObjectName(QStringLiteral("layerStates"));
    table_->setHorizontalHeaderLabels(
        {QStringLiteral("Nazwa"), QStringLiteral("Opis"), QStringLiteral("Zgodny z rysunkiem")}
    );
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(
        QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::SelectedClicked
    );
    table_->verticalHeader()->hide();
    table_->setColumnWidth(kName, 170);
    table_->horizontalHeader()->setSectionResizeMode(kDescription, QHeaderView::Stretch);
    table_->setColumnWidth(kSame, 160);

    auto* side = new QVBoxLayout;
    const auto button = [&](const char* name, const QString& text, const QString& tip, auto action) {
        auto* b = new QPushButton{text, this};
        b->setObjectName(QLatin1String{name});
        b->setToolTip(tip);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, action);
        side->addWidget(b);
        return b;
    };
    button("stateNew", QStringLiteral("Nowy"), QStringLiteral("Zapisuje obecne ustawienia warstw jako nowy stan"),
           &LayerStateDialog::addState);
    update_ = button("stateUpdate", QStringLiteral("Zapisz ponownie"),
                     QStringLiteral("Zastępuje zaznaczony stan obecnymi ustawieniami warstw"), &LayerStateDialog::updateState);
    remove_ = button("stateRemove", QStringLiteral("Usuń"), QStringLiteral("Usuwa zaznaczony stan; warstwy zostają"),
                     &LayerStateDialog::removeState);
    side->addStretch();
    auto* top = new QHBoxLayout;
    top->addWidget(table_, 1);
    top->addLayout(side);
    layout->addLayout(top, 1);

    message_ = new QLabel{this};
    message_->setObjectName(QStringLiteral("stateMessage"));
    layout->addWidget(message_);

    auto* box = new QGroupBox{QStringLiteral("Przywracane ustawienia"), this};
    auto* grid = new QGridLayout{box};
    const auto check = [&](const char* name, const QString& text, int line, int column) {
        auto* c = new QCheckBox{text, box};
        c->setObjectName(QLatin1String{name});
        c->setChecked(true);
        grid->addWidget(c, line, column);
        return c;
    };
    visible_ = check("partVisible", QStringLiteral("Włączenie"), 0, 0);
    frozen_ = check("partFrozen", QStringLiteral("Zamrożenie"), 0, 1);
    locked_ = check("partLocked", QStringLiteral("Blokada"), 0, 2);
    color_ = check("partColor", QStringLiteral("Kolor"), 1, 0);
    linetype_ = check("partLinetype", QStringLiteral("Rodzaj linii"), 1, 1);
    lineweight_ = check("partLineweight", QStringLiteral("Szerokość linii"), 1, 2);
    printed_ = check("partPrinted", QStringLiteral("Drukowanie"), 2, 0);
    othersOff_ = new QCheckBox{QStringLiteral("Wyłącz warstwy, których nie ma w stanie"), box};
    othersOff_->setObjectName(QStringLiteral("othersOff"));
    grid->addWidget(othersOff_, 3, 0, 1, 3);
    layout->addWidget(box);

    auto* buttons = new QDialogButtonBox{this};
    restore_ = buttons->addButton(QStringLiteral("Przywróć"), QDialogButtonBox::ActionRole);
    restore_->setObjectName(QStringLiteral("stateRestore"));
    restore_->setDefault(true);
    connect(restore_, &QPushButton::clicked, this, &LayerStateDialog::restoreState);
    auto* close = buttons->addButton(QStringLiteral("Zamknij"), QDialogButtonBox::RejectRole);
    close->setAutoDefault(false);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(table_, &QTableWidget::itemSelectionChanged, this, &LayerStateDialog::onSelectionChanged);
    connect(table_, &QTableWidget::cellChanged, this, &LayerStateDialog::onEdited);
    fill(0);
}

model::LayerStateParts LayerStateDialog::parts() const {
    return {
        visible_->isChecked(), frozen_->isChecked(), locked_->isChecked(), color_->isChecked(),
        linetype_->isChecked(), lineweight_->isChecked(), printed_->isChecked(), othersOff_->isChecked()
    };
}

int LayerStateDialog::row() const {
    const auto rows = table_->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.front().row();
}

void LayerStateDialog::fill(int selectedRow) {
    filling_ = true;
    table_->setRowCount(static_cast<int>(states_.size()));
    for (int i = 0; i < table_->rowCount(); ++i) {
        const auto& state = states_[static_cast<std::size_t>(i)];
        const auto restored = model::layersOfState(document_, state);
        const bool same = restored.active == document_.activeLayerId() && restored.layers == document_.layers();
        table_->setItem(i, kName, new QTableWidgetItem{QString::fromStdString(state.name)});
        table_->setItem(i, kDescription, new QTableWidgetItem{QString::fromStdString(state.description)});
        auto* mark = new QTableWidgetItem{same ? QStringLiteral("Tak") : QStringLiteral("Nie")};
        mark->setFlags(mark->flags() & ~Qt::ItemIsEditable);
        mark->setTextAlignment(Qt::AlignCenter);
        table_->setItem(i, kSame, mark);
    }
    filling_ = false;
    if (table_->rowCount() > 0) {
        table_->selectRow(std::clamp(selectedRow, 0, table_->rowCount() - 1));
    }
    onSelectionChanged();
}

void LayerStateDialog::onSelectionChanged() {
    const bool any = row() >= 0;
    update_->setEnabled(any);
    remove_->setEnabled(any);
    restore_->setEnabled(any);
    message_->setText(
        states_.empty() ? QStringLiteral("Rysunek nie ma zapisanych stanów. „Nowy” zapisze obecne ustawienia warstw.")
                        : QStringLiteral("Nazwę i opis zmienisz dwukrotnym kliknięciem.")
    );
}

void LayerStateDialog::onEdited(int row, int column) {
    if (filling_ || row < 0 || static_cast<std::size_t>(row) >= states_.size() || column == kSame) {
        return;
    }
    auto& state = states_[static_cast<std::size_t>(row)];
    const auto text = table_->item(row, column)->text().trimmed();
    if (column == kDescription) {
        state.description = text.toStdString();
        return;
    }
    const auto taken = std::ranges::any_of(states_, [&](const auto& other) {
        return &other != &state && QString::fromStdString(other.name).compare(text, Qt::CaseInsensitive) == 0;
    });
    const bool wrong = std::ranges::any_of(text, [](QChar c) { return QStringLiteral("<>/\\\":;?*|=`").contains(c); });
    if (text.isEmpty() || taken || wrong) {
        filling_ = true;
        table_->item(row, column)->setText(QString::fromStdString(state.name));
        filling_ = false;
        message_->setText(
            text.isEmpty() ? QStringLiteral("Stan musi mieć nazwę.")
            : taken        ? QStringLiteral("Stan „%1” już istnieje.").arg(text)
                           : QStringLiteral("Nazwa nie może zawierać znaków < > / \\ \" : ; ? * | = `")
        );
        return;
    }
    state.name = text.toStdString();
}

void LayerStateDialog::addState() {
    QString name;
    for (int number = 1;; ++number) {
        name = QStringLiteral("Stan %1").arg(number);
        if (std::ranges::none_of(states_, [&](const auto& s) {
                return QString::fromStdString(s.name).compare(name, Qt::CaseInsensitive) == 0;
            })) {
            break;
        }
    }
    states_.push_back(model::captureLayerState(document_, name.toStdString()));
    const int added = static_cast<int>(states_.size()) - 1;
    fill(added);
    table_->setFocus();
    table_->editItem(table_->item(added, kName)); // to be named at once
}

void LayerStateDialog::updateState() {
    if (const int at = row(); at >= 0) {
        auto& state = states_[static_cast<std::size_t>(at)];
        state = model::captureLayerState(document_, state.name, state.description);
        fill(at);
    }
}

void LayerStateDialog::removeState() {
    if (const int at = row(); at >= 0) {
        states_.erase(states_.begin() + at);
        fill(at);
    }
}

void LayerStateDialog::restoreState() {
    if (const int at = row(); at >= 0) {
        toRestore_ = states_[static_cast<std::size_t>(at)];
        accept();
    }
}

} // namespace microcad::ui
