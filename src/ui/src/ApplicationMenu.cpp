#include "ApplicationMenu.hpp"

#include "Translated.hpp"

#include <pongocad/ui/Theme.hpp>

#include <QAbstractButton>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kIconSide = 28;

void paintBack(QPainter& painter, const QWidget& widget, bool chosen) {
    if (chosen || widget.hasFocus()) {
        painter.fillRect(widget.rect(), QColor{CadPalette::kSelection});
    } else if (widget.isEnabled() && widget.underMouse()) {
        painter.fillRect(widget.rect(), QColor{CadPalette::kGray4});
    }
}

/// A row on the left; stays marked while its options are shown.
class RowButton final : public QAbstractButton {
public:
    RowButton(const ApplicationMenu::Row& row, QWidget* parent) : QAbstractButton{parent}, hasPage_{!row.page.options.empty()} {
        setText(row.title);
        setIcon(CadIcons::icon(row.icon, kIconSide));
        setFixedHeight(46);
        setCheckable(false);
        setAttribute(Qt::WA_Hover);
        usable_ = row.run || std::ranges::any_of(row.page.options, [](const auto& option) { return bool{option.run}; });
    }
    void setChosen(bool chosen) {
        chosen_ = chosen;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing);
        paintBack(painter, *this, chosen_);
        const QRect place{10, (height() - kIconSide) / 2, kIconSide, kIconSide};
        icon().paint(&painter, place, Qt::AlignCenter, usable_ ? QIcon::Normal : QIcon::Disabled);
        painter.setPen(usable_ ? CadPalette::kTextPrimary : CadPalette::kGray7);
        painter.drawText(rect().adjusted(50, 0, -24, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text());
        if (hasPage_) {
            const QPointF tip{width() - 10.0, height() / 2.0};
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor{usable_ ? CadPalette::kGray11 : CadPalette::kGray7});
            painter.drawPolygon(std::array{tip, tip + QPointF{-5, -4.5}, tip + QPointF{-5, 4.5}}.data(), 3);
        }
    }

private:
    bool hasPage_;
    bool usable_{false};
    bool chosen_{false};
};

/// An icon with a title and a description below it.
class OptionButton final : public QAbstractButton {
public:
    OptionButton(const ApplicationMenu::Option& option, QWidget* parent) : QAbstractButton{parent} {
        setText(option.title);
        setEnabled(bool{option.run});
        setAttribute(Qt::WA_Hover);
        auto* across = new QHBoxLayout{this};
        across->setContentsMargins(8, 8, 8, 8);
        across->setSpacing(12);
        auto* picture = new QLabel{this};
        picture->setPixmap(CadIcons::icon(option.icon, kIconSide).pixmap(QSize{kIconSide, kIconSide}, isEnabled() ? QIcon::Normal : QIcon::Disabled));
        across->addWidget(picture, 0, Qt::AlignTop);
        auto* texts = new QVBoxLayout{};
        texts->setSpacing(1);
        const auto add = [&](const QString& text, Shade color, bool bold) {
            auto* label = new QLabel{text, this};
            label->setTextFormat(Qt::PlainText); // names of files
            label->setWordWrap(true);
            label->setStyleSheet(Theme::css(QStringLiteral("color: %1;%2").arg((isEnabled() ? color : CadPalette::kGray7).name(), bold ? QStringLiteral(" font-weight: bold;") : QString{})));
            texts->addWidget(label);
        };
        add(option.title, CadPalette::kTextPrimary, true);
        if (!option.about.isEmpty()) {
            add(option.about, CadPalette::kGray11, false);
        }
        across->addLayout(texts, 1);
        for (auto* label : findChildren<QLabel*>()) {
            label->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter{this};
        paintBack(painter, *this, false);
    }
};

QFrame* lineAcross(QWidget* parent) {
    auto* line = new QFrame{parent};
    line->setFixedHeight(1);
    line->setStyleSheet(Theme::css(QStringLiteral("background-color: %1;").arg(CadPalette::kGray5.name())));
    return line;
}

} // namespace

ApplicationMenu::ApplicationMenu(Contents contents, QWidget* parent)
    : QDialog{parent, Qt::Popup | Qt::FramelessWindowHint}, contents_{std::move(contents)} {
    setObjectName(QStringLiteral("applicationMenu"));
    setAttribute(Qt::WA_DeleteOnClose);
    setFixedSize(600, 560);
    setStyleSheet(Theme::css(QStringLiteral(
        "#applicationMenu { background-color: #2b2d30; border: 1px solid #5a5d63; }"
        "#applicationMenuPage, #applicationMenuPage > QWidget > QWidget { background-color: #393b40; border: none; }"
        "QPushButton { background-color: #43454a; color: #dfe1e5; border: 1px solid #6f737a; padding: 4px 12px; }"
        "QPushButton:hover { background-color: #4e5157; border: 1px solid #9da0a8; }"
    )));

    wait_ = new QTimer{this};
    wait_->setSingleShot(true);
    wait_->setInterval(120); // the way to the options may lead over other rows
    connect(wait_, &QTimer::timeout, this, [this] { showRow(pointedAt_); });

    leave_ = new QTimer{this};
    leave_->setSingleShot(true);
    leave_->setInterval(250); // the way from a row to its options may lead outside
    connect(leave_, &QTimer::timeout, this, [this] {
        pointedAt_ = -1;
        wait_->stop();
        if (search_->text().trimmed().isEmpty()) {
            showRecent();
        }
    });

    auto* all = new QVBoxLayout{this};
    all->setContentsMargins(6, 6, 6, 6);
    all->setSpacing(6);

    search_ = new QLineEdit{this};
    search_->setPlaceholderText(tl("Search commands..."));
    search_->setFixedHeight(26);
    search_->setClearButtonEnabled(true);
    connect(search_, &QLineEdit::textChanged, this, &ApplicationMenu::showSearch);
    connect(search_, &QLineEdit::returnPressed, this, [this] {
        const auto found = contents_.search(search_->text()).options;
        if (!search_->text().trimmed().isEmpty() && !found.empty()) {
            run(found.front().run);
        }
    });

    page_ = new QScrollArea{this};
    page_->setObjectName(QStringLiteral("applicationMenuPage"));
    page_->setWidgetResizable(true);
    page_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    page_->setFocusPolicy(Qt::NoFocus);
    page_->installEventFilter(this);

    auto* right = new QVBoxLayout{};
    right->setSpacing(6);
    right->addWidget(search_);
    right->addWidget(page_, 1);
    auto* columns = new QHBoxLayout{};
    columns->setSpacing(6);
    columns->addWidget(rowColumn());
    columns->addLayout(right, 1);
    all->addLayout(columns, 1);

    auto* below = new QHBoxLayout{};
    below->addStretch();
    for (const auto& option : contents_.below) {
        auto* button = new QPushButton{option.title, this};
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, [this, what = option.run] { run(what); });
        below->addWidget(button);
    }
    all->addLayout(below);

    showRecent();
    search_->setFocus();
}

QWidget* ApplicationMenu::rowColumn() {
    auto* column = new QWidget{this};
    column->setFixedWidth(186);
    auto* down = new QVBoxLayout{column};
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(1);
    for (int i = 0; i < static_cast<int>(contents_.rows.size()); ++i) {
        const auto& row = contents_.rows[static_cast<std::size_t>(i)];
        if (row.startsGroup) {
            down->addSpacing(3);
            down->addWidget(lineAcross(column));
            down->addSpacing(3);
        }
        auto* button = new RowButton{row, column};
        button->installEventFilter(this);
        connect(button, &QAbstractButton::clicked, this, [this, i, what = row.run] {
            if (what) {
                run(what);
            } else {
                showRow(i);
            }
        });
        rows_.push_back(button);
        down->addWidget(button);
    }
    down->addStretch();
    return column;
}

void ApplicationMenu::showRow(int row) {
    wait_->stop();
    pointedAt_ = row;
    const auto& page = contents_.rows.at(static_cast<std::size_t>(row)).page;
    if (page.options.empty()) {
        showRecent();
    } else {
        showPage(page);
    }
    markRow(row);
}

void ApplicationMenu::markRow(int row) {
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
        static_cast<RowButton*>(rows_[static_cast<std::size_t>(i)])->setChosen(i == row);
    }
}

void ApplicationMenu::showRecent() {
    markRow(-1);
    if (page_->widget() != nullptr && qobject_cast<RecentList*>(page_->widget()) != nullptr) {
        return;
    }
    auto source = contents_.recent;
    source.open = [this, open = contents_.recent.open](const QString& path) { run([open, path] { open(path); }); };
    auto* list = new RecentList{std::move(source)};
    list->setAttribute(Qt::WA_StyledBackground);
    showContent(list);
}

void ApplicationMenu::showSearch(const QString& typed) {
    wait_->stop();
    if (typed.trimmed().isEmpty()) {
        showRecent();
        return;
    }
    markRow(-1);
    showPage(contents_.search(typed));
}

void ApplicationMenu::showPage(const Page& page) {
    auto* content = new QWidget{};
    auto* down = new QVBoxLayout{content};
    down->setContentsMargins(8, 10, 8, 8);
    down->setSpacing(4);
    auto* heading = new QLabel{page.heading, content};
    heading->setStyleSheet(Theme::css(QStringLiteral("color: %1; font-weight: bold; padding-left: 8px;").arg(CadPalette::kTextPrimary.name())));
    down->addWidget(heading);
    down->addWidget(lineAcross(content));
    if (page.options.empty()) {
        auto* nothing = new QLabel{page.whenEmpty, content};
        nothing->setWordWrap(true);
        nothing->setStyleSheet(Theme::css(QStringLiteral("color: %1; padding: 8px;").arg(CadPalette::kTextMuted.name())));
        down->addWidget(nothing);
    }
    for (const auto& option : page.options) {
        auto* button = new OptionButton{option, content};
        connect(button, &QAbstractButton::clicked, this, [this, what = option.run] { run(what); });
        down->addWidget(button);
    }
    down->addStretch();
    showContent(content);
}

void ApplicationMenu::showContent(QWidget* content) {
    for (auto* button : content->findChildren<QAbstractButton*>()) {
        button->installEventFilter(this); // for the arrow keys
    }
    page_->setWidget(content); // deletes the one before
}

void ApplicationMenu::run(const std::function<void()>& what) {
    if (!what) {
        return;
    }
    const auto copy = what; // the menu may be gone before it ends
    close();
    copy();
}

bool ApplicationMenu::eventFilter(QObject* watched, QEvent* event) {
    const auto row = std::ranges::find(rows_, watched);
    if (event->type() == QEvent::Enter) {
        if (row == rows_.end()) {
            wait_->stop();
        } else {
            leave_->stop();
            pointedAt_ = static_cast<int>(row - rows_.begin());
            wait_->start();
        }
        if (watched == page_) {
            leave_->stop();
        }
    } else if (event->type() == QEvent::Leave && (row != rows_.end() || watched == page_)) {
        leave_->start();
    } else if (event->type() == QEvent::FocusIn && row != rows_.end()) {
        if (static_cast<QFocusEvent*>(event)->reason() != Qt::MouseFocusReason) {
            showRow(static_cast<int>(row - rows_.begin()));
        }
    } else if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Right && row != rows_.end()) {
            for (auto* option : page_->widget()->findChildren<QAbstractButton*>()) {
                if (option->isEnabled()) {
                    option->setFocus();
                    break;
                }
            }
            return true;
        }
        if (key == Qt::Key_Left && row == rows_.end() && pointedAt_ >= 0) {
            rows_[static_cast<std::size_t>(pointedAt_)]->setFocus();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

} // namespace pongocad::ui
