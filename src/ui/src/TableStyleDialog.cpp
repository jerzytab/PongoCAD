#include <microcad/ui/TableStyleDialog.hpp>

#include <microcad/ui/GlyphPainter.hpp>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <utility>

namespace microcad::ui {

using core::geometry::TableStyle;

namespace {

class Preview final : public QWidget {
public:
    Preview(std::function<const TableStyle&()> style, QWidget* parent) : QWidget{parent}, style_{std::move(style)} {
        setObjectName(QStringLiteral("tableStylePreview"));
        setMinimumSize(320, 230);
    }

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), palette().base());
        painter.setPen(palette().color(QPalette::Text));

        const auto& style = style_();
        const double unit = std::max({style.dataHeight, style.headerHeight, style.titleHeight});
        auto table = core::geometry::Table::make(3, 5, 9.0 * unit, 1.2 * unit + 2.0 * style.margin);
        table.title = table.header = true;
        table.style = style;
        table.cells = {"Tytuł", "", "", "Nazwa", "Szt.", "Cena", "Śruba", "8", "2,125", "Nakrętka", "16", "0,5",
                       "Razem", "", "=B3*C3+B4*C4"};
        table.merge({4, 0, 1, 2});
        const auto box = table.boundingBox();
        const double fit = std::min(0.92 * width() / box.width(), 0.92 * height() / box.height());
        const auto middle = box.center();
        const QPointF centre = QRectF{rect()}.center();
        const auto toScreen = [&](const core::geometry::Vec2& p) {
            return centre + QPointF{(p.x - middle.x) * fit, (middle.y - p.y) * fit};
        };
        const auto parts = table.parts();
        for (const auto& line : parts.lines) {
            painter.drawLine(toScreen(line.start), toScreen(line.end));
        }
        for (const auto& text : parts.texts) {
            glyphs_.draw(painter, text, fit, toScreen);
        }
    }

private:
    std::function<const TableStyle&()> style_;
    GlyphPainter glyphs_;
};

} // namespace

TableStyleDialog::TableStyleDialog(const core::model::Document& document, QWidget* parent)
    : QDialog{parent}, styles_{document.tableStyles()} {
    setWindowTitle(QStringLiteral("Style tabel"));
    auto* layout = new QVBoxLayout{this};

    auto* top = new QHBoxLayout;
    style_ = new QComboBox{this};
    style_->setObjectName(QStringLiteral("tableStyleName"));
    auto* add = new QPushButton{QStringLiteral("Nowy..."), this};
    add->setAutoDefault(false);
    top->addWidget(new QLabel{QStringLiteral("Styl:"), this});
    top->addWidget(style_, 1);
    top->addWidget(add);
    layout->addLayout(top);

    auto* form = new QFormLayout;
    const auto addNumber = [&](const char* name, const QString& label, double minimum, double TableStyle::*member) {
        auto* box = new QDoubleSpinBox{this};
        box->setObjectName(QLatin1String{name});
        box->setDecimals(4);
        box->setRange(minimum, 1'000'000.0);
        box->setSingleStep(0.5);
        connect(box, &QDoubleSpinBox::valueChanged, this, [this, member](double value) {
            if (!filling_) {
                shown().*member = value;
                preview_->update();
            }
        });
        form->addRow(label, box);
        return box;
    };
    const auto addChoice = [&](const char* name, const QString& label, const QStringList& items,
                               std::function<void(TableStyle&, int)> store) {
        auto* box = new QComboBox{this};
        box->setObjectName(QLatin1String{name});
        box->addItems(items);
        connect(box, &QComboBox::currentIndexChanged, this, [this, store = std::move(store)](int index) {
            if (!filling_ && index >= 0) {
                store(shown(), index);
                preview_->update();
            }
        });
        form->addRow(label, box);
        return box;
    };

    QStringList textStyles;
    for (const auto& known : document.textStyles().styles) {
        textStyles.append(QString::fromStdString(known.name));
    }
    textStyle_ = addChoice("tableTextStyle", QStringLiteral("Styl tekstu:"), textStyles,
                           [known = document.textStyles().styles](TableStyle& s, int i) {
                               s.textStyle = known[static_cast<std::size_t>(i)];
                           });
    titleHeight_ = addNumber("titleHeight", QStringLiteral("Wysokość tekstu tytułu:"), 0.0001, &TableStyle::titleHeight);
    headerHeight_ = addNumber("headerHeight", QStringLiteral("Wysokość tekstu nagłówka:"), 0.0001, &TableStyle::headerHeight);
    dataHeight_ = addNumber("dataHeight", QStringLiteral("Wysokość tekstu danych:"), 0.0001, &TableStyle::dataHeight);
    margin_ = addNumber("cellMargin", QStringLiteral("Odstęp od linii:"), 0.0, &TableStyle::margin);
    align_ = addChoice("dataAlign", QStringLiteral("Wyrównanie danych:"),
                       {QStringLiteral("Do lewej"), QStringLiteral("Do środka"), QStringLiteral("Do prawej")},
                       [](TableStyle& s, int i) { s.align = static_cast<core::geometry::TextAlignH>(i); });
    borders_ = addChoice("borders", QStringLiteral("Linie:"),
                         {QStringLiteral("Wszystkie"), QStringLiteral("Ramka, tytuł i nagłówek"), QStringLiteral("Brak")},
                         [](TableStyle& s, int i) { s.borders = static_cast<core::geometry::TableBorders>(i); });
    decimals_ = new QSpinBox{this};
    decimals_->setObjectName(QStringLiteral("formulaDecimals"));
    decimals_->setRange(0, 8);
    connect(decimals_, &QSpinBox::valueChanged, this, [this](int value) {
        if (!filling_) {
            shown().decimals = value;
            preview_->update();
        }
    });
    form->addRow(QStringLiteral("Miejsca dziesiętne wyników:"), decimals_);
    separator_ = addChoice("formulaSeparator", QStringLiteral("Separator dziesiętny:"),
                           {QStringLiteral("Przecinek"), QStringLiteral("Kropka")},
                           [](TableStyle& s, int i) { s.decimalSeparator = i == 1 ? '.' : ','; });
    layout->addLayout(form);

    preview_ = new Preview{[this]() -> const TableStyle& { return shown(); }, this};
    layout->addWidget(preview_, 1);
    layout->addWidget(new QLabel{
        QStringLiteral("Zmiana obejmie wszystkie tabele tego stylu.\nWybrany styl stanie się bieżący."), this
    });

    auto* buttons = new QDialogButtonBox{QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this};
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Anuluj"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    for (const auto& style : styles_.styles) {
        style_->addItem(QString::fromStdString(style.name));
    }
    connect(style_, &QComboBox::currentIndexChanged, this, &TableStyleDialog::showStyle);
    connect(add, &QPushButton::clicked, this, &TableStyleDialog::askForNewStyle);
    style_->setCurrentIndex(static_cast<int>(styles_.current));
    showStyle(style_->currentIndex());
}

void TableStyleDialog::showStyle(int index) {
    if (index < 0) {
        return;
    }
    styles_.current = static_cast<std::size_t>(index);
    // Boxes round what they show; only what the user edits is stored back.
    filling_ = true;
    const auto& style = shown();
    textStyle_->setCurrentText(QString::fromStdString(style.textStyle.name));
    titleHeight_->setValue(style.titleHeight);
    headerHeight_->setValue(style.headerHeight);
    dataHeight_->setValue(style.dataHeight);
    margin_->setValue(style.margin);
    align_->setCurrentIndex(static_cast<int>(style.align));
    borders_->setCurrentIndex(static_cast<int>(style.borders));
    decimals_->setValue(style.decimals);
    separator_->setCurrentIndex(style.decimalSeparator == '.' ? 1 : 0);
    filling_ = false;
    preview_->update();
}

bool TableStyleDialog::addStyle(const QString& name) {
    const QString trimmed = name.trimmed();
    const bool taken = std::ranges::any_of(styles_.styles, [&](const TableStyle& s) {
        return QString::fromStdString(s.name).compare(trimmed, Qt::CaseInsensitive) == 0;
    });
    if (trimmed.isEmpty() || taken) {
        return false;
    }
    auto copy = shown();
    copy.name = trimmed.toStdString();
    styles_.styles.push_back(std::move(copy));
    style_->addItem(trimmed);
    style_->setCurrentIndex(style_->count() - 1);
    return true;
}

void TableStyleDialog::askForNewStyle() {
    bool accepted = false;
    const QString name = QInputDialog::getText(
        this, QStringLiteral("Nowy styl tabeli"), QStringLiteral("Nazwa (kopia stylu „%1”):").arg(style_->currentText()),
        QLineEdit::Normal, {}, &accepted
    );
    if (accepted && !addStyle(name)) {
        QMessageBox::warning(
            this, windowTitle(), QStringLiteral("Nazwa stylu nie może być pusta ani powtarzać istniejącej.")
        );
    }
}

} // namespace microcad::ui
