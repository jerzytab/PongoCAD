#include <microcad/ui/TableDialog.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace {

const QString kNewLine = QStringLiteral("\\P");

constexpr std::size_t kMostColumns = 100;
constexpr std::size_t kMostRows = 1000;

} // namespace

TableDialog::TableDialog(
    const core::model::Document& document, core::geometry::Table table, Purpose purpose, QWidget* parent
)
    : QDialog{parent}, table_{std::move(table)} {
    const bool placing = purpose == Purpose::Place;
    setWindowTitle(placing ? QStringLiteral("Wstaw tabelę") : QStringLiteral("Edytuj tabelę"));
    auto* layout = new QVBoxLayout{this};

    auto* changes = new QHBoxLayout;
    const auto addButton = [&](const char* name, const QString& label, auto action) {
        auto* button = new QPushButton{label, this};
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, action);
        changes->addWidget(button);
    };
    addButton("tableAddRow", QStringLiteral("Dodaj wiersz"), [this] {
        reshape([this](std::size_t row, std::size_t) {
            if (table_.rows.size() < kMostRows) {
                table_.insertRow(row + 1);
            }
        }, 1, 0);
    });
    addButton("tableRemoveRow", QStringLiteral("Usuń wiersz"), [this] {
        reshape([this](std::size_t row, std::size_t) { table_.removeRow(row); }, 0, 0);
    });
    addButton("tableAddColumn", QStringLiteral("Dodaj kolumnę"), [this] {
        reshape([this](std::size_t, std::size_t column) {
            if (table_.columns.size() < kMostColumns) {
                table_.insertColumn(column + 1);
            }
        }, 0, 1);
    });
    addButton("tableRemoveColumn", QStringLiteral("Usuń kolumnę"), [this] {
        reshape([this](std::size_t, std::size_t column) { table_.removeColumn(column); }, 0, 0);
    });
    changes->addStretch(1);
    layout->addLayout(changes);

    grid_ = new QTableWidget{this};
    grid_->setObjectName(QStringLiteral("tableCells"));
    grid_->setMinimumSize(560, 260);
    grid_->horizontalHeader()->setDefaultSectionSize(130);
    grid_->setEditTriggers(
        QAbstractItemView::DoubleClicked | QAbstractItemView::AnyKeyPressed | QAbstractItemView::EditKeyPressed
    );
    layout->addWidget(grid_, 1);
    layout->addWidget(new QLabel{QStringLiteral("Znaki \\P w komórce zaczynają nową linię."), this});

    auto* form = new QFormLayout;
    const auto makeSize = [&](const char* name, double value) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QString::fromLatin1(name));
        box->setDecimals(4);
        box->setRange(0.0001, 1'000'000.0);
        box->setValue(value);
        return box;
    };
    columnWidth_ = makeSize("tableColumnWidth", table_.columns.front());
    rowHeight_ = makeSize("tableRowHeight", table_.rows.front());
    rowHeight_->setToolTip(QStringLiteral("Wiersz jest wyższy, gdy tekst się w nim nie mieści"));
    auto* textHeight = makeSize("tableTextHeight", table_.textHeight);
    auto* everywhere = new QPushButton{QStringLiteral("Ustaw we wszystkich"), this};
    everywhere->setObjectName(QStringLiteral("tableSameSizes"));
    everywhere->setAutoDefault(false);
    everywhere->setToolTip(QStringLiteral("Ta szerokość dla każdej kolumny i ta wysokość dla każdego wiersza"));
    form->addRow(QStringLiteral("Szerokość bieżącej kolumny:"), columnWidth_);
    form->addRow(QStringLiteral("Wysokość bieżącego wiersza:"), rowHeight_);
    form->addRow(QString{}, everywhere);

    auto* style = new QComboBox{this};
    style->setObjectName(QStringLiteral("tableStyle"));
    for (const auto& known : document.textStyles().styles) {
        style->addItem(QString::fromStdString(known.name));
    }
    style->setCurrentText(QString::fromStdString(table_.style.name));
    form->addRow(QStringLiteral("Styl tekstu:"), style);
    form->addRow(QStringLiteral("Wysokość tekstu:"), textHeight);
    auto* align = new QComboBox{this};
    align->setObjectName(QStringLiteral("tableAlign"));
    align->addItems({QStringLiteral("Do lewej"), QStringLiteral("Do środka"), QStringLiteral("Do prawej")});
    align->setCurrentIndex(static_cast<int>(table_.align));
    form->addRow(QStringLiteral("Wyrównanie:"), align);
    auto* title = new QCheckBox{QStringLiteral("Pierwszy wiersz to tytuł"), this};
    title->setObjectName(QStringLiteral("tableTitle"));
    title->setChecked(table_.title);
    form->addRow(QString{}, title);
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(placing ? QStringLiteral("Wstaw") : QStringLiteral("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(grid_, &QTableWidget::itemChanged, this, [this](const QTableWidgetItem* item) {
        if (!filling_) {
            auto typed = item->text();
            typed.replace(kNewLine, QStringLiteral("\n"));
            table_.cell(static_cast<std::size_t>(item->row()), static_cast<std::size_t>(item->column())) = typed.toStdString();
        }
    });
    connect(grid_, &QTableWidget::currentCellChanged, this, [this] {
        if (!filling_) {
            showSizes();
        }
    });
    connect(columnWidth_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        table_.columns[static_cast<std::size_t>(std::max(grid_->currentColumn(), 0))] = value;
    });
    connect(rowHeight_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        table_.rows[static_cast<std::size_t>(std::max(grid_->currentRow(), 0))] = value;
    });
    connect(everywhere, &QPushButton::clicked, this, [this] {
        std::ranges::fill(table_.columns, columnWidth_->value());
        std::ranges::fill(table_.rows, rowHeight_->value());
    });
    connect(textHeight, &QDoubleSpinBox::valueChanged, this, [this](double value) { table_.textHeight = value; });
    connect(align, &QComboBox::currentIndexChanged, this, [this](int index) {
        table_.align = static_cast<core::geometry::TextAlignH>(index);
    });
    connect(style, &QComboBox::currentTextChanged, this, [this, styles = document.textStyles().styles](const QString& name) {
        const auto chosen = std::ranges::find(styles, name.toStdString(), &core::geometry::TextStyle::name);
        if (chosen != styles.end()) {
            table_.style = *chosen;
        }
    });
    connect(title, &QCheckBox::toggled, this, [this](bool on) {
        table_.title = on;
        fillGrid(grid_->currentRow(), grid_->currentColumn());
    });
    fillGrid(0, 0);
}

void TableDialog::fillGrid(int row, int column) {
    filling_ = true;
    grid_->clearSpans();
    grid_->setRowCount(static_cast<int>(table_.rows.size()));
    grid_->setColumnCount(static_cast<int>(table_.columns.size()));
    for (int r = 0; r < grid_->rowCount(); ++r) {
        for (int c = 0; c < grid_->columnCount(); ++c) {
            auto text = QString::fromStdString(table_.cell(static_cast<std::size_t>(r), static_cast<std::size_t>(c)));
            grid_->setItem(r, c, new QTableWidgetItem{text.replace(QLatin1Char{'\n'}, kNewLine)});
        }
    }
    if (table_.title && grid_->columnCount() > 1) {
        grid_->setSpan(0, 0, 1, grid_->columnCount());
    }
    grid_->setCurrentCell(
        std::clamp(row, 0, grid_->rowCount() - 1), std::clamp(column, 0, grid_->columnCount() - 1)
    );
    filling_ = false;
    showSizes();
}

void TableDialog::showSizes() {
    const QSignalBlocker width{columnWidth_};
    const QSignalBlocker height{rowHeight_};
    columnWidth_->setValue(table_.columns[static_cast<std::size_t>(std::max(grid_->currentColumn(), 0))]);
    rowHeight_->setValue(table_.rows[static_cast<std::size_t>(std::max(grid_->currentRow(), 0))]);
}

void TableDialog::reshape(
    const std::function<void(std::size_t row, std::size_t column)>& change, int rowStep, int columnStep
) {
    const int row = std::max(grid_->currentRow(), 0);
    const int column = std::max(grid_->currentColumn(), 0);
    change(static_cast<std::size_t>(row), static_cast<std::size_t>(column));
    fillGrid(row + rowStep, column + columnStep);
}

} // namespace microcad::ui
