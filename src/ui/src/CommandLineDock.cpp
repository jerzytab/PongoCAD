#include <microcad/ui/CommandLineDock.hpp>

#include <QCursor>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSizeGrip>
#include <QSizePolicy>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>

#include "Translated.hpp"

namespace microcad::ui {

namespace {

class ResizableCommandContainer final : public QWidget {
public:
    explicit ResizableCommandContainer(QWidget* parent = nullptr)
        : QWidget{parent} {
        setMinimumSize(260, 48);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    }

    [[nodiscard]] QSize sizeHint() const override {
        return QSize{900, preferredHeight_};
    }

    void setPreferredHeight(int h) {
        preferredHeight_ = std::clamp(h, 48, 500);
        setMinimumHeight(preferredHeight_);
        updateGeometry();
    }

private:
    int preferredHeight_{84};
};

class TopResizeGrip final : public QWidget {
public:
    explicit TopResizeGrip(ResizableCommandContainer* target, QDockWidget* dock)
        : QWidget{target}
        , target_{target}
        , dock_{dock} {
        setFixedHeight(4);
        setCursor(Qt::SizeVerCursor);
        setToolTip(QStringLiteral("Przeciągnij w górę lub w dół, aby zmienić wysokość konsoli"));
        setStyleSheet(QStringLiteral(
            "QWidget { background-color: #43454a; }"
            "QWidget:hover { background-color: #3574f0; }"
        ));
    }

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            dragging_ = true;
            startGlobalY_ = event->globalPosition().toPoint().y();
            startHeight_ = dock_->isFloating() ? dock_->height() : target_->height();
            event->accept();
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        if (!dragging_) {
            return;
        }
        const int currentGlobalY = event->globalPosition().toPoint().y();
        const int deltaY = startGlobalY_ - currentGlobalY;
        const int newHeight = std::clamp(startHeight_ + deltaY, 50, 500);

        if (dock_->isFloating()) {
            const QRect geom = dock_->geometry();
            dock_->setGeometry(geom.x(), geom.bottom() - newHeight + 1, geom.width(), newHeight);
        } else {
            target_->setPreferredHeight(newHeight);
        }
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton) {
            dragging_ = false;
            target_->setMinimumHeight(48);
            event->accept();
        }
    }

private:
    ResizableCommandContainer* target_{nullptr};
    QDockWidget* dock_{nullptr};
    bool dragging_{false};
    int startGlobalY_{0};
    int startHeight_{84};
};

} // namespace

CommandLineDock::CommandLineDock(QWidget* parent)
    : QDockWidget{QStringLiteral("Linia poleceń"), parent} {
    setObjectName(QStringLiteral("CommandLineDock"));
    setAllowedAreas(Qt::AllDockWidgetAreas);
    setFeatures(
        QDockWidget::DockWidgetMovable |
        QDockWidget::DockWidgetFloatable |
        QDockWidget::DockWidgetClosable |
        QDockWidget::DockWidgetVerticalTitleBar
    );

    // Custom vertical titlebar on the left (⋮⋮ grip + × close + ❐ float + 🔧 wrench)
    auto* leftStrip = new QWidget{this};
    leftStrip->setFixedWidth(22);
    leftStrip->setCursor(Qt::SizeAllCursor);
    leftStrip->setToolTip(QStringLiteral(
        "<b>Okno linii poleceń</b><br/>"
        "Przeciągnij za ten pasek, aby przesunąć lub odpiąć konsolę.<br/>"
        "Przeciągnij górną krawędź konsoli lub prawy dolny róg, aby zmienić jej rozmiar."
    ));
    leftStrip->setStyleSheet(QStringLiteral(
        "background-color: #2b2d30; border-right: 1px solid #1e1f22;"
    ));

    auto* stripLayout = new QVBoxLayout{leftStrip};
    stripLayout->setContentsMargins(2, 3, 2, 3);
    stripLayout->setSpacing(2);

    auto* gripLabel = new QLabel{QStringLiteral("⋮⋮"), leftStrip};
    gripLabel->setAlignment(Qt::AlignCenter);
    gripLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    gripLabel->setStyleSheet(QStringLiteral("color: #9da0a8; font-size: 11px; font-weight: bold;"));

    auto* closeBtn = new QToolButton{leftStrip};
    closeBtn->setText(QStringLiteral("×"));
    closeBtn->setCursor(Qt::ArrowCursor);
    closeBtn->setToolTip(QStringLiteral("Zamknij okno linii poleceń"));
    closeBtn->setFixedSize(16, 16);
    closeBtn->setStyleSheet(QStringLiteral("color: #ced0d6; font-weight: bold; border: none;"));
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::close);

    auto* floatBtn = new QToolButton{leftStrip};
    floatBtn->setText(QStringLiteral("❐"));
    floatBtn->setCursor(Qt::ArrowCursor);
    floatBtn->setToolTip(QStringLiteral("Odepnij / zadokuj konsolę (okno pływające)"));
    floatBtn->setFixedSize(16, 16);
    floatBtn->setStyleSheet(QStringLiteral("color: #ced0d6; font-size: 10px; border: none;"));
    connect(floatBtn, &QToolButton::clicked, this, [this]() {
        setFloating(!isFloating());
    });

    auto* wrenchBtn = new QToolButton{leftStrip};
    wrenchBtn->setText(QStringLiteral("🔧"));
    wrenchBtn->setCursor(Qt::ArrowCursor);
    wrenchBtn->setToolTip(QStringLiteral("Opcje linii poleceń"));
    wrenchBtn->setFixedSize(16, 16);
    wrenchBtn->setStyleSheet(QStringLiteral("color: #ced0d6; font-size: 9px; border: none;"));

    stripLayout->addWidget(gripLabel);
    stripLayout->addWidget(closeBtn, 0, Qt::AlignHCenter);
    stripLayout->addWidget(floatBtn, 0, Qt::AlignHCenter);
    stripLayout->addStretch();
    stripLayout->addWidget(wrenchBtn, 0, Qt::AlignHCenter);

    setTitleBarWidget(leftStrip);

    // Resizable content area: TopResizeGrip + History log + White input bar + SizeGrip
    auto* container = new ResizableCommandContainer{this};
    auto* rightLayout = new QVBoxLayout{container};
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    auto* topResizeGrip = new TopResizeGrip{container, this};

    historyEdit_ = new QPlainTextEdit{container};
    historyEdit_->setReadOnly(true);
    historyEdit_->setFrameShape(QFrame::NoFrame);
    historyEdit_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    historyEdit_->setStyleSheet(QStringLiteral(
        "QPlainTextEdit {"
        "  background-color: #1e1f22;"
        "  color: #ced0d6; border: none;"
        "  font-family: 'Consolas', 'Segoe UI', monospace;"
        "  font-size: 12px;"
        "  padding: 2px 4px;"
        "}"
    ));

    // Bottom white input row
    auto* inputRow = new QWidget{container};
    inputRow->setFixedHeight(24);
    inputRow->setStyleSheet(QStringLiteral(
        "background-color: #2b2d30; border-top: 1px solid #393b40;"
    ));
    auto* inputLayout = new QHBoxLayout{inputRow};
    inputLayout->setContentsMargins(4, 0, 2, 0);
    inputLayout->setSpacing(4);

    auto* promptIcon = new QLabel{QStringLiteral(">_"), inputRow};
    promptIcon->setFixedSize(18, 16);
    promptIcon->setAlignment(Qt::AlignCenter);
    promptIcon->setStyleSheet(QStringLiteral(
        "background-color: #393b40; color: #ced0d6; border: none; border-radius: 3px;"
        "font-family: 'Consolas', monospace; font-size: 9px; font-weight: bold;"
    ));

    promptLabel_ = new QLabel{inputRow};
    promptLabel_->setObjectName(QStringLiteral("commandPrompt"));
    promptLabel_->setTextFormat(Qt::RichText);
    promptLabel_->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    promptLabel_->setFocusPolicy(Qt::NoFocus); // typing goes on where it was
    promptLabel_->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Preferred);
    promptLabel_->setMinimumWidth(1); // a long question is cut, the window stays as narrow
    promptLabel_->setStyleSheet(QStringLiteral(
        "background: transparent; color: #dfe1e5; border: none; font-family: 'Segoe UI', sans-serif; font-size: 12px;"
    ));
    promptLabel_->hide();
    connect(promptLabel_, &QLabel::linkActivated, this, [this](const QString& link) {
        const auto index = static_cast<std::size_t>(link.toInt());
        if (index < prompt_.parts.size()) {
            emit optionChosen(prompt_.parts[index].key);
        }
    });

    inputEdit_ = new QLineEdit{inputRow};
    inputEdit_->setFocusPolicy(Qt::ClickFocus); // the keyboard belongs to the drawing
    inputEdit_->setMinimumWidth(80);
    inputEdit_->setAcceptDrops(false); // files go to the window
    inputEdit_->setPlaceholderText(tl("Wpisz polecenie"));
    inputEdit_->setFrame(false);
    inputEdit_->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background-color: #2b2d30;"
        "  color: #dfe1e5; border: none; padding: 0px;"
        "  font-family: 'Segoe UI', sans-serif;"
        "  font-size: 12px;"
        "}"
    ));
    inputEdit_->installEventFilter(this);

    auto* sizeGrip = new QSizeGrip{inputRow};
    sizeGrip->setToolTip(QStringLiteral("Zmień rozmiar okna linii poleceń"));

    inputLayout->addWidget(promptIcon);
    inputLayout->addWidget(promptLabel_);
    inputLayout->addWidget(inputEdit_, 1);
    inputLayout->addWidget(sizeGrip, 0, Qt::AlignBottom | Qt::AlignRight);

    rightLayout->addWidget(topResizeGrip);
    rightLayout->addWidget(historyEdit_, 1);
    rightLayout->addWidget(inputRow);

    setWidget(container);
}

void CommandLineDock::showMessage(const QString& message) {
    if (message.startsWith(tl("Polecenie:"))) {
        clearPrompt();
        if (message.trimmed() != tl("Polecenie:")) {
            appendHistory(message);
        }
        return;
    }
    moveToHistory();
    if (!message.trimmed().endsWith(QLatin1Char{':'})) {
        appendHistory(message); // the question asked before it stands
        return;
    }
    prompt_ = CommandPrompt::parse(message);
    inHistory_ = false;
    if (prompt_.command.isEmpty()) {
        prompt_.command = command_;
    }
    showPrompt();
}

void CommandLineDock::endQuestion() {
    moveToHistory();
    prompt_ = {};
    showPrompt();
}

void CommandLineDock::clearPrompt() {
    command_.clear();
    endQuestion();
}

void CommandLineDock::setTyped(const QString& text) {
    inputEdit_->setText(text);
}

void CommandLineDock::moveToHistory() {
    if (!prompt_.parts.empty() && !inHistory_) {
        appendHistory(answer_.isEmpty() ? prompt_.text() : prompt_.text() + QLatin1Char{' '} + answer_);
        inHistory_ = true;
    }
    answer_.clear();
}

void CommandLineDock::showPrompt() {
    QString html;
    if (!prompt_.command.isEmpty() && !prompt_.parts.empty()) {
        html = QStringLiteral("<b>%1</b>&nbsp; ").arg(prompt_.command.toHtmlEscaped());
    }
    for (std::size_t i = 0; i < prompt_.parts.size(); ++i) {
        const auto& part = prompt_.parts[i];
        if (!part.option) {
            html += part.text.toHtmlEscaped();
            continue;
        }
        const auto at = part.keyAt < 0 ? part.text.size() : part.keyAt;
        const auto size = part.keyAt < 0 ? 0 : part.key.size();
        html += QStringLiteral(
            "<a href=\"%1\" style=\"color:#dfe1e5; background-color:#4e5157; text-decoration:none;\">%2"
            "<span style=\"color:#7ba7ff; background-color:#4e5157; font-weight:bold; text-decoration:none;\">%3</span>%4</a>"
        ).arg(i).arg(
            part.text.left(at).toHtmlEscaped(), part.text.mid(at, size).toHtmlEscaped(), part.text.mid(at + size).toHtmlEscaped()
        );
    }
    promptLabel_->setText(html);
    promptLabel_->setVisible(!html.isEmpty());
    inputEdit_->setPlaceholderText(html.isEmpty() ? tl("Wpisz polecenie") : QString{});
}

void CommandLineDock::appendHistory(const QString& line) {
    historyEdit_->appendPlainText(line);
    if (auto* bar = historyEdit_->verticalScrollBar()) {
        bar->setValue(bar->maximum());
    }
}

void CommandLineDock::triggerCommand(const QString& commandName) {
    clearPrompt();
    const auto* info = tools::findCommand(tools::standardCommands(), commandName.toStdString());
    appendHistory(tl("Polecenie: %1").arg(info != nullptr ? shownCommand(*info) : commandName));
}

QString CommandLineDock::history() const {
    return historyEdit_->toPlainText();
}

bool CommandLineDock::eventFilter(QObject* watched, QEvent* event) {
    if (watched == inputEdit_ && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            // A field passes Enter on: it would end the command it has just started.
            submit();
            return true;
        }
    }
    if (watched == inputEdit_ && event->type() == QEvent::FocusIn) {
        emit inputEntered();
    }
    return QDockWidget::eventFilter(watched, event);
}

void CommandLineDock::submit() {
    const QString text = inputEdit_->text().trimmed();
    inputEdit_->clear();
    emit commandSubmitted(text);
}

} // namespace microcad::ui
