#include <microcad/ui/CalculatorPanel.hpp>

#include "Translated.hpp"

#include <microcad/ui/CadIcons.hpp>

#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace microcad::ui {

namespace model = core::model;

namespace {

constexpr int kExpressionRole = Qt::UserRole;

QString calcString(const model::CalcValue& value) {
    return QString::fromStdString(model::calcText(value));
}

/// What a new sign goes on with the last result; anything else begins anew.
bool goesOn(const QString& text) {
    return !text.isEmpty() && QStringLiteral("+-*/^").contains(text.at(0));
}

} // namespace

CalculatorPanel::CalculatorPanel(QWidget* parent) : QDockWidget{tl("Calculator"), parent} {
    setObjectName(QStringLiteral("CalculatorPanel"));
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    auto* body = new QWidget{this};
    auto* layout = new QVBoxLayout{body};
    layout->setContentsMargins(8, 6, 8, 8);
    layout->setSpacing(6);
    layout->addWidget(createTools());

    history_ = new QListWidget{body};
    history_->setObjectName(QStringLiteral("calcHistory"));
    history_->setFocusPolicy(Qt::NoFocus);
    history_->setMinimumHeight(48);
    history_->setTextElideMode(Qt::ElideMiddle);
    history_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    history_->setToolTip(tl("Double-click a line to count it again"));
    connect(history_, &QListWidget::itemDoubleClicked, this, [this](const QListWidgetItem* item) {
        input_->setText(item->data(kExpressionRole).toString());
        focusInput();
    });
    layout->addWidget(history_, 1);

    input_ = new QLineEdit{body};
    input_->setObjectName(QStringLiteral("calcInput"));
    input_->setPlaceholderText(tl("e.g. 2*(3+4) or sin(30)"));
    input_->setStyleSheet(QStringLiteral("QLineEdit { font-size: 15px; padding: 4px 6px; }"));
    input_->setAlignment(Qt::AlignRight);
    input_->installEventFilter(this);
    connect(input_, &QLineEdit::textChanged, this, [this] {
        resultShown_ = false;
        showPreview();
    });
    layout->addWidget(input_);
    message_ = new QLabel{body};
    message_->setObjectName(QStringLiteral("calcMessage"));
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    message_->setAlignment(Qt::AlignRight | Qt::AlignTop);
    message_->setMinimumHeight(message_->fontMetrics().height() * 2);
    layout->addWidget(message_);

    // Scrolled, as a panel taller than the free space could not be docked at all.
    scrolled_ = new QWidget{body};
    auto* parts = new QVBoxLayout{scrolled_};
    parts->setContentsMargins(0, 0, 0, 0);
    parts->addWidget(createKeys());
    parts->addWidget(createConversion());
    parts->addStretch();
    auto* scroll = new QScrollArea{body};
    scroll->setObjectName(QStringLiteral("calcScroll"));
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidget(scrolled_);
    scroll->setMinimumHeight(60);
    layout->addWidget(scroll, 4);
    setWidget(body);
    setMinimumWidth(300);
    showPreview();
}

QWidget* CalculatorPanel::createTools() {
    auto* tools = new QWidget{this};
    auto* row = new QHBoxLayout{tools};
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    const auto add = [&](const char* name, CadIconId icon, const QString& toolTip, auto action) {
        auto* button = new QToolButton{tools};
        button->setObjectName(QString::fromLatin1(name));
        button->setIcon(CadIcons::icon(icon, 20));
        button->setIconSize({20, 20});
        button->setToolTip(toolTip);
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QToolButton::clicked, this, action);
        row->addWidget(button);
    };
    const auto ask = [this](FromDrawing what) { return [this, what] { emit fromDrawingRequested(what); }; };
    add("calcPoint", CadIconId::DrawPoint, tl("Coordinates of a point from the drawing"), ask(FromDrawing::Point));
    add("calcDistance", CadIconId::DimAligned, tl("Distance between two points of the drawing"), ask(FromDrawing::Distance));
    add("calcAngle", CadIconId::DimAngular, tl("Angle of a line through two points, from the X axis"), ask(FromDrawing::Angle));
    add("calcIntersection", CadIconId::OsnapIntersection, tl("Intersection of two lines given by four points"), ask(FromDrawing::Intersection));
    row->addStretch();
    memoryLabel_ = new QLabel{tools};
    memoryLabel_->setObjectName(QStringLiteral("calcMemory"));
    memoryLabel_->setStyleSheet(QStringLiteral("color: #9da0a8;"));
    row->addWidget(memoryLabel_);
    add("calcClear", CadIconId::ModErase, tl("Clears the expression and the history"), [this] {
        input_->clear();
        history_->clear();
        focusInput();
    });
    add("calcPaste", CadIconId::CommandLineIcon, tl("Puts the result in the command line, also of a running command"), [this] {
        if (const auto value = evaluate()) {
            auto text = calcString(*value);
            emit pasteRequested(value->isPoint ? text.sliced(1).chopped(1) : text); // points are typed without brackets
        }
    });
    row->addWidget(createPlaceButton(tools));
    return tools;
}

QToolButton* CalculatorPanel::createPlaceButton(QWidget* parent) {
    auto* button = new QToolButton{parent};
    button->setObjectName(QStringLiteral("calcPlace"));
    button->setIcon(CadIcons::icon(CadIconId::ToolPalettes, 20));
    button->setIconSize({20, 20});
    button->setToolTip(tl("Where the calculator is. You can also drag its title bar to a side of the window."));
    button->setFocusPolicy(Qt::NoFocus);
    button->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu{button};
    connect(menu->addAction(tl("Dock on the Left")), &QAction::triggered, this, [this] { dockAt(Qt::LeftDockWidgetArea); });
    connect(menu->addAction(tl("Dock on the Right")), &QAction::triggered, this, [this] { dockAt(Qt::RightDockWidgetArea); });
    connect(menu->addAction(tl("Undock")), &QAction::triggered, this, &CalculatorPanel::undock);
    button->setMenu(menu);
    return button;
}

void CalculatorPanel::dockAt(Qt::DockWidgetArea area) {
    auto* window = qobject_cast<QMainWindow*>(parentWidget());
    if (window == nullptr) {
        return;
    }
    const bool wasHidden = isHidden();
    QDockWidget* beside = nullptr;
    for (auto* other : window->findChildren<QDockWidget*>(Qt::FindDirectChildrenOnly)) {
        // A hidden one may be shown later; one that is shown goes first.
        if (other != this && !other->isFloating() && window->dockWidgetArea(other) == area && (beside == nullptr || !other->isHidden())) {
            beside = other;
        }
    }
    setFloating(false);
    if (beside != nullptr) {
        window->tabifyDockWidget(beside, this); // half of the height each would be too little
    } else {
        window->addDockWidget(area, this);
    }
    if (!wasHidden) {
        show();
        raise();
    }
}

void CalculatorPanel::undock() {
    if (isFloating()) {
        return;
    }
    setFloating(true);
    // The history takes a part of the height that is added, so once is not enough.
    for (int i = 0; i < 5; ++i) {
        const int hidden = scrolled_->sizeHint().height() - scrolled_->parentWidget()->height();
        if (hidden <= 0) {
            break;
        }
        resize(width(), height() + hidden);
        layout()->activate();
        widget()->layout()->activate();
    }
}

QToolButton* CalculatorPanel::addKey(QGridLayout& grid, int row, int column, const QString& label, const QString& toolTip) {
    auto* key = new QToolButton{grid.parentWidget()};
    key->setText(label);
    key->setToolTip(toolTip);
    key->setFocusPolicy(Qt::NoFocus);
    key->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    key->setMinimumHeight(28);
    grid.addWidget(key, row, column);
    return key;
}

QWidget* CalculatorPanel::createKeys() {
    auto* keys = new QWidget{this};
    keys->setObjectName(QStringLiteral("calcKeys"));
    keys->setStyleSheet(QStringLiteral(
        "#calcKeys QToolButton { background: #393b40; color: #dfe1e5; border: 1px solid #43454a; border-radius: 4px; font-size: 12px; }"
        "#calcKeys QToolButton:hover { background: #43454a; }"
        "#calcKeys QToolButton:pressed { background: #2e436e; }"
        "#calcKeys QToolButton[digit=\"true\"] { background: #4e5157; font-size: 14px; }"
        "#calcKeys QToolButton[equals=\"true\"] { background: #3574f0; color: white; font-weight: bold; font-size: 14px; }"
    ));
    auto* grid = new QGridLayout{keys};
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(3);

    struct Key {
        const char* label;
        const char* text; ///< typed into the expression
        const char* toolTip;
    };
    constexpr int kColumns = 7;
    constexpr std::array<Key, 35> kKeys{{
        {"(", "(", ""}, {")", ")", ""}, {"x²", "^2", "Square"}, {"xʸ", "^", "Power"}, {"√", "sqrt(", "Square root"},
        {"π", "pi", ""}, {"÷", "/", ""},
        {"sin", "sin(", "Sine of an angle in degrees"}, {"asin", "asin(", "Angle in degrees with this sine"},
        {"ln", "ln(", "Natural logarithm"}, {"7", "7", ""}, {"8", "8", ""}, {"9", "9", ""}, {"×", "*", ""},
        {"cos", "cos(", "Cosine of an angle in degrees"}, {"acos", "acos(", "Angle in degrees with this cosine"},
        {"log", "log(", "Decimal logarithm"}, {"4", "4", ""}, {"5", "5", ""}, {"6", "6", ""}, {"−", "-", ""},
        {"tan", "tan(", "Tangent of an angle in degrees"}, {"atan", "atan(", "Angle in degrees with this tangent"},
        {"eˣ", "exp(", "Power of e"}, {"1", "1", ""}, {"2", "2", ""}, {"3", "3", ""}, {"+", "+", ""},
        {"dist", "dist(", "Distance between two points: dist([x, y], [x, y])"}, {"[ , ]", "[", "A point: [x, y]"},
        {";", ";", "Separates coordinates and arguments"}, {"0", "0", ""}, {".", ".", ""}, {"⌫", "", "Deletes the last sign"},
        {"=", "", ""},
    }};
    for (std::size_t i = 0; i < kKeys.size(); ++i) {
        const auto& its = kKeys[i];
        const QString label = QString::fromUtf8(its.label);
        const QString text = QString::fromUtf8(its.text);
        const bool named = its.toolTip[0] != '\0';
        auto* key = addKey(*grid, static_cast<int>(i) / kColumns, static_cast<int>(i) % kColumns, label, named ? tl(its.toolTip) : QString{});
        key->setProperty("digit", label.size() == 1 && (label.at(0).isDigit() || label == QStringLiteral(".")));
        if (label == QStringLiteral("=")) {
            key->setProperty("equals", true);
            connect(key, &QToolButton::clicked, this, [this] { evaluate(); });
        } else if (text.isEmpty()) {
            key->setAutoRepeat(true);
            connect(key, &QToolButton::clicked, this, [this] {
                input_->deselect();
                input_->backspace();
                focusInput();
            });
        } else {
            connect(key, &QToolButton::clicked, this, [this, text] { type(text); });
        }
    }

    const int memoryRow = static_cast<int>(kKeys.size()) / kColumns;
    const auto store = [this](double sign, bool keep) {
        return [this, sign, keep] {
            const auto value = evaluate();
            if (!value) {
                return;
            }
            const auto base = keep ? memory_.stored : model::CalcValue{0.0, 0.0, value->isPoint};
            if (keep && base.isPoint != value->isPoint) {
                showMessage(tl("A point and a number cannot be added."), true);
                return;
            }
            memory_.stored = {base.x + sign * value->x, base.y + sign * value->y, value->isPoint};
            memoryLabel_->setText(QStringLiteral("M = ") + calcString(memory_.stored));
        };
    };
    connect(addKey(*grid, memoryRow, 0, QStringLiteral("MS"), tl("Stores the result in the memory")), &QToolButton::clicked, this, store(1.0, false));
    connect(addKey(*grid, memoryRow, 1, QStringLiteral("M+"), tl("Adds the result to the memory")), &QToolButton::clicked, this, store(1.0, true));
    connect(addKey(*grid, memoryRow, 2, QStringLiteral("M−"), tl("Subtracts the result from the memory")), &QToolButton::clicked, this, store(-1.0, true));
    connect(addKey(*grid, memoryRow, 3, QStringLiteral("MR"), tl("Puts the memory in the expression")), &QToolButton::clicked, this, [this] {
        type(QStringLiteral("mem"));
    });
    connect(addKey(*grid, memoryRow, 4, QStringLiteral("MC"), tl("Clears the memory")), &QToolButton::clicked, this, [this] {
        memory_.stored = {};
        memoryLabel_->clear();
    });
    connect(addKey(*grid, memoryRow, 5, QStringLiteral("ans"), tl("The last result")), &QToolButton::clicked, this, [this] {
        type(QStringLiteral("ans"));
    });
    connect(addKey(*grid, memoryRow, 6, QStringLiteral("C"), tl("Clears the expression")), &QToolButton::clicked, this, [this] {
        input_->clear();
        focusInput();
    });
    return keys;
}

QWidget* CalculatorPanel::createConversion() {
    auto* box = new QWidget{this};
    auto* form = new QFormLayout{box};
    form->setContentsMargins(0, 6, 0, 0);
    form->setVerticalSpacing(4);
    const auto combo = [&](const char* name) {
        auto* made = new QComboBox{box};
        made->setObjectName(QString::fromLatin1(name));
        made->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        return made;
    };
    kind_ = combo("calcKind");
    kind_->addItems({tl("Length"), tl("Area"), tl("Volume"), tl("Angle")}); // as in ConversionKind
    from_ = combo("calcFrom");
    to_ = combo("calcTo");
    amount_ = new QLineEdit{QStringLiteral("1"), box};
    amount_->setObjectName(QStringLiteral("calcAmount"));
    amount_->setToolTip(tl("A number or an expression"));
    converted_ = new QLineEdit{box};
    converted_->setObjectName(QStringLiteral("calcConverted"));
    converted_->setReadOnly(true);
    auto* use = new QToolButton{box};
    use->setObjectName(QStringLiteral("calcUse"));
    use->setText(QStringLiteral("↑"));
    use->setToolTip(tl("Puts the converted value in the expression"));
    use->setFocusPolicy(Qt::NoFocus);
    auto* result = new QHBoxLayout;
    result->setSpacing(4);
    result->addWidget(converted_, 1);
    result->addWidget(use);
    form->addRow(tl("Convert:"), kind_);
    form->addRow(tl("From:"), from_);
    form->addRow(tl("To:"), to_);
    form->addRow(tl("Amount:"), amount_);
    form->addRow(tl("Converted:"), result);

    connect(kind_, &QComboBox::currentIndexChanged, this, &CalculatorPanel::fillUnits);
    connect(from_, &QComboBox::currentIndexChanged, this, &CalculatorPanel::convert);
    connect(to_, &QComboBox::currentIndexChanged, this, &CalculatorPanel::convert);
    connect(amount_, &QLineEdit::textChanged, this, &CalculatorPanel::convert);
    connect(use, &QToolButton::clicked, this, [this] {
        if (!converted_->text().isEmpty()) {
            type(converted_->text());
        }
    });
    fillUnits();
    return box;
}

void CalculatorPanel::fillUnits() {
    struct Usual {
        std::string_view from;
        std::string_view to;
    };
    constexpr std::array<Usual, 4> kUsual{{
        {"Millimeters", "Meters"}, {"Square Meters", "Hectares"}, {"Liters", "Cubic Meters"}, {"Degrees", "Radians"},
    }};
    const auto& usual = kUsual[static_cast<std::size_t>(kind_->currentIndex())];
    {
        const QSignalBlocker quietFrom{from_};
        const QSignalBlocker quietTo{to_};
        from_->clear();
        to_->clear();
        for (const auto& unit : model::conversionUnits(static_cast<model::ConversionKind>(kind_->currentIndex()))) {
            from_->addItem(tl(unit.name), unit.size);
            to_->addItem(tl(unit.name), unit.size);
        }
        from_->setCurrentText(tl(usual.from));
        to_->setCurrentText(tl(usual.to));
    }
    convert();
}

void CalculatorPanel::convert() {
    const auto value = model::calculate(amount_->text().toStdString(), memory_);
    if (!value || value->isPoint) {
        converted_->clear();
        return;
    }
    converted_->setText(calcString({value->x * (from_->currentData().toDouble() / to_->currentData().toDouble()), 0.0, false}));
    converted_->setCursorPosition(0);
}

void CalculatorPanel::insertValue(const model::CalcValue& value) {
    type(calcString(value));
}

void CalculatorPanel::showMessage(const QString& text, bool error) {
    message_->setStyleSheet(error ? QStringLiteral("color: #f2777a;") : QStringLiteral("color: #9da0a8;"));
    message_->setText(text);
}

void CalculatorPanel::focusInput() {
    input_->activateWindow();
    input_->setFocus();
}

void CalculatorPanel::type(const QString& text) {
    if (resultShown_) {
        if (goesOn(text)) {
            input_->end(false);
        } else {
            input_->clear();
        }
    }
    input_->insert(text);
    focusInput();
}

std::optional<model::CalcValue> CalculatorPanel::evaluate() {
    const QString expression = input_->text().trimmed();
    if (resultShown_) {
        return memory_.last;
    }
    const auto value = model::calculate(expression.toStdString(), memory_);
    if (!value) {
        showMessage(QString::fromStdString(value.error()), true);
        focusInput();
        return std::nullopt;
    }
    const QString result = calcString(*value);
    auto* line = new QListWidgetItem{expression == result ? result : expression + QStringLiteral(" = ") + result};
    line->setData(kExpressionRole, expression);
    line->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    line->setToolTip(line->text());
    history_->addItem(line);
    history_->scrollToBottom();
    memory_.last = *value;
    input_->setText(result);
    showMessage({});
    resultShown_ = true;
    focusInput();
    input_->selectAll();
    return *value;
}

void CalculatorPanel::showPreview() {
    if (input_->text().trimmed().isEmpty()) {
        showMessage(tl("Angles are in degrees."));
        return;
    }
    const auto value = model::calculate(input_->text().toStdString(), memory_);
    showMessage(value ? QStringLiteral("= ") + calcString(*value) : QString{});
}

bool CalculatorPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == input_ && event->type() == QEvent::KeyPress) {
        const auto& key = static_cast<const QKeyEvent&>(*event);
        if (key.key() == Qt::Key_Return || key.key() == Qt::Key_Enter || key.text() == QStringLiteral("=")) {
            evaluate();
            return true;
        }
        if (key.key() == Qt::Key_Escape) {
            if (input_->text().isEmpty()) {
                emit leftWithEscape();
            } else {
                input_->clear();
            }
            return true;
        }
        if (resultShown_ && goesOn(key.text())) {
            input_->end(false); // goes on with the result instead of writing over it
        }
    }
    return QDockWidget::eventFilter(watched, event);
}

} // namespace microcad::ui
