#include <microcad/ui/TableDialog.hpp>

#include <microcad/ui/FieldDialog.hpp>
#include <microcad/ui/GlyphPainter.hpp>

#include "Translated.hpp"

#include <microcad/core/geometry/TableFormula.hpp>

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
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>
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
    : QDialog{parent}, document_{document}, table_{std::move(table)} {
    const bool placing = purpose == Purpose::Place;
    setWindowTitle(placing ? tl("Insert Table") : tl("Edit Table"));
    auto* layout = new QVBoxLayout{this};

    auto* changes = new QHBoxLayout;
    const auto addButton = [&](const char* name, const QString& label, auto action) {
        auto* button = new QPushButton{label, this};
        button->setObjectName(QString::fromLatin1(name));
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, action);
        changes->addWidget(button);
        return button;
    };
    addButton("tableAddRow", tl("Add Row"), [this] {
        reshape([this](std::size_t row, std::size_t) {
            if (table_.rows.size() < kMostRows) {
                table_.insertRow(row + 1);
            }
        }, 1, 0);
    });
    addButton("tableRemoveRow", tl("Delete Row"), [this] {
        reshape([this](std::size_t row, std::size_t) { table_.removeRow(row); }, 0, 0);
    });
    addButton("tableAddColumn", tl("Add Column"), [this] {
        reshape([this](std::size_t, std::size_t column) {
            if (table_.columns.size() < kMostColumns) {
                table_.insertColumn(column + 1);
            }
        }, 0, 1);
    });
    addButton("tableRemoveColumn", tl("Delete Column"), [this] {
        reshape([this](std::size_t, std::size_t column) { table_.removeColumn(column); }, 0, 0);
    });
    addButton("tableMerge", tl("Merge Cells"), [this] {
        const auto chosen = grid_->selectedRanges();
        if (chosen.isEmpty()) {
            return;
        }
        int top = chosen.front().topRow();
        int left = chosen.front().leftColumn();
        int bottom = top;
        int right = left;
        for (const auto& range : chosen) {
            top = std::min(top, range.topRow());
            left = std::min(left, range.leftColumn());
            bottom = std::max(bottom, range.bottomRow());
            right = std::max(right, range.rightColumn());
        }
        const auto size = [](int first, int last) { return static_cast<std::size_t>(last - first + 1); };
        table_.merge({static_cast<std::size_t>(top), static_cast<std::size_t>(left), size(top, bottom), size(left, right)});
        fillGrid(top, left);
    });
    addButton("tableSplit", tl("Split Cells"), [this] {
        reshape([this](std::size_t row, std::size_t column) { table_.split(row, column); }, 0, 0);
    });
    fieldButton_ = addButton("tableField", tl("Field..."), [this] {
        const auto row = static_cast<std::size_t>(std::max(grid_->currentRow(), 0));
        const auto column = static_cast<std::size_t>(std::max(grid_->currentColumn(), 0));
        const auto* known = table_.fieldAt(row, column);
        chooseField({row, column, known != nullptr ? *known : core::geometry::TextField{core::geometry::TextFieldKind::Object}});
    });
    fieldButton_->setToolTip(tl("The cell shows for example the area of an object and follows its changes"));
    fieldButton_->hide();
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
    result_ = new QLabel{this};
    result_->setObjectName(QStringLiteral("tableResult"));
    layout->addWidget(result_);
    layout->addWidget(new QLabel{
        tl(
            "The characters \\P in a cell start a new line. A formula starts with \"=\", e.g. =B2*C2 or "
            "=SUM(B2:B5).\nFunctions: SUM, AVERAGE, COUNT, MIN, MAX. To merge cells, select them by dragging."),
        this
    });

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
    rowHeight_->setToolTip(tl("A row is higher when its text does not fit"));
    auto* textHeight = makeSize("tableTextHeight", table_.textHeight());
    auto* everywhere = new QPushButton{tl("Set for All"), this};
    everywhere->setObjectName(QStringLiteral("tableSameSizes"));
    everywhere->setAutoDefault(false);
    everywhere->setToolTip(tl("This width for every column and this height for every row"));
    form->addRow(tl("Width of the current column:"), columnWidth_);
    form->addRow(tl("Height of the current row:"), rowHeight_);
    form->addRow(QString{}, everywhere);

    auto* style = new QComboBox{this};
    style->setObjectName(QStringLiteral("tableStyle"));
    for (const auto& known : document.tableStyles().styles) {
        style->addItem(QString::fromStdString(known.name));
    }
    style->setCurrentText(QString::fromStdString(table_.style.name));
    form->addRow(tl("Table style:"), style);
    form->addRow(tl("Data text height:"), textHeight);
    auto* align = new QComboBox{this};
    align->setObjectName(QStringLiteral("tableAlign"));
    align->addItems({tl("By style"), tl("Left"), tl("Align center"), tl("Right")});
    align->setCurrentIndex(table_.align ? 1 + static_cast<int>(*table_.align) : 0);
    form->addRow(tl("Alignment:"), align);
    auto* title = new QCheckBox{tl("The first row is a title"), this};
    title->setObjectName(QStringLiteral("tableTitle"));
    title->setChecked(table_.title);
    form->addRow(QString{}, title);
    auto* header = new QCheckBox{tl("The next row is a header"), this};
    header->setObjectName(QStringLiteral("tableHeader"));
    header->setChecked(table_.header);
    form->addRow(QString{}, header);
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Ok)->setText(placing ? tl("Insert") : QStringLiteral("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tl("Cancel"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(grid_, &QTableWidget::itemChanged, this, [this](const QTableWidgetItem* item) {
        if (!filling_) {
            auto typed = item->text();
            typed.replace(kNewLine, QStringLiteral("\n"));
            const auto row = static_cast<std::size_t>(item->row());
            const auto column = static_cast<std::size_t>(item->column());
            table_.cell(row, column) = typed.toStdString();
            if (table_.fieldAt(row, column) != nullptr) {
                table_.setField(row, column, std::nullopt); // letters of the user now
                // Not while the grid is still taking them.
                QTimer::singleShot(0, this, [this] { fillGrid(grid_->currentRow(), grid_->currentColumn()); });
            }
            showSizes();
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
    connect(textHeight, &QDoubleSpinBox::valueChanged, this, [this](double value) { table_.scale = value / table_.style.dataHeight; });
    connect(align, &QComboBox::currentIndexChanged, this, [this](int index) {
        table_.align = index > 0 ? std::optional{static_cast<core::geometry::TextAlignH>(index - 1)} : std::nullopt;
    });
    connect(style, &QComboBox::currentTextChanged, this, [this, textHeight, styles = document.tableStyles().styles](const QString& name) {
        const auto chosen = std::ranges::find(styles, name.toStdString(), &core::geometry::TableStyle::name);
        if (chosen != styles.end()) {
            table_.style = *chosen;
            table_.scale = textHeight->value() / table_.style.dataHeight; // the box keeps its value
            showSizes();
        }
    });
    connect(title, &QCheckBox::toggled, this, [this](bool on) {
        table_.setTitle(on);
        fillGrid(grid_->currentRow(), grid_->currentColumn());
    });
    connect(header, &QCheckBox::toggled, this, [this](bool on) { table_.header = on; });
    fillGrid(0, 0);
}

void TableDialog::fillGrid(int row, int column) {
    filling_ = true;
    grid_->clearSpans();
    grid_->setRowCount(static_cast<int>(table_.rows.size()));
    grid_->setColumnCount(static_cast<int>(table_.columns.size()));
    QStringList names;
    for (std::size_t c = 0; c < table_.columns.size(); ++c) {
        names.append(QString::fromStdString(core::geometry::columnName(c)));
    }
    grid_->setHorizontalHeaderLabels(names);
    for (int r = 0; r < grid_->rowCount(); ++r) {
        for (int c = 0; c < grid_->columnCount(); ++c) {
            auto text = QString::fromStdString(table_.cell(static_cast<std::size_t>(r), static_cast<std::size_t>(c)));
            auto* item = new QTableWidgetItem{text.replace(QLatin1Char{'\n'}, kNewLine)};
            if (table_.fieldAt(static_cast<std::size_t>(r), static_cast<std::size_t>(c)) != nullptr) {
                item->setBackground(kFieldGround);
                item->setToolTip(tl("A field: it updates itself"));
            }
            grid_->setItem(r, c, item);
        }
    }
    if (table_.title && grid_->columnCount() > 1) {
        grid_->setSpan(0, 0, 1, grid_->columnCount());
    }
    for (const auto& block : table_.merged) {
        grid_->setSpan(
            static_cast<int>(block.row), static_cast<int>(block.column), static_cast<int>(block.rows),
            static_cast<int>(block.columns)
        );
    }
    grid_->setCurrentCell(
        std::clamp(row, 0, grid_->rowCount() - 1), std::clamp(column, 0, grid_->columnCount() - 1)
    );
    filling_ = false;
    showSizes();
}

void TableDialog::offerFields(core::model::FieldFacts facts, const std::optional<core::geometry::CellField>& draft) {
    facts_ = std::move(facts);
    fieldButton_->show();
    if (draft) {
        QTimer::singleShot(0, this, [this, draft = *draft] { chooseField(draft); }); // over this window
    }
}

void TableDialog::chooseField(const core::geometry::CellField& draft) {
    FieldDialog dialog{document_, facts_, draft.field, this};
    const int result = dialog.exec();
    if (result == FieldDialog::kPickObject) {
        fieldDraft_ = {draft.row, draft.column, dialog.field()};
        done(kPickObject);
    } else if (result == QDialog::Accepted) {
        table_.setField(draft.row, draft.column, dialog.field());
        table_.cell(draft.row, draft.column) =
            core::model::cellFieldValue(document_, document_.currentSpace(), table_, dialog.field(), &facts_).value_or(dialog.letters());
    }
    if (result != FieldDialog::kPickObject) {
        fillGrid(static_cast<int>(draft.row), static_cast<int>(draft.column));
    }
}

void TableDialog::showSizes() {
    const QSignalBlocker width{columnWidth_};
    const QSignalBlocker height{rowHeight_};
    columnWidth_->setValue(table_.columns[static_cast<std::size_t>(std::max(grid_->currentColumn(), 0))]);
    rowHeight_->setValue(table_.rows[static_cast<std::size_t>(std::max(grid_->currentRow(), 0))]);
    // The grid shows what was typed; the result is what gets drawn.
    const auto row = static_cast<std::size_t>(std::max(grid_->currentRow(), 0));
    const auto column = static_cast<std::size_t>(std::max(grid_->currentColumn(), 0));
    const auto& typed = table_.cell(row, column);
    result_->setText(
        core::geometry::isFormula(typed)
            ? tl("Result in cell %1%2: %3")
                  .arg(QString::fromStdString(core::geometry::columnName(column)))
                  .arg(row + 1)
                  .arg(QString::fromStdString(table_.shownCells()[row * table_.columns.size() + column]))
            : QString{}
    );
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
