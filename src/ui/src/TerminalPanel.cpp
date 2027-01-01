#include "TerminalPanel.hpp"

#include "TerminalProcess.hpp"
#include "TerminalView.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/Theme.hpp>

#include <QDir>
#include <QHBoxLayout>
#include <QLabel>
#include <QShowEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

TerminalPanel::TerminalPanel(Actions actions, QWidget* parent) : QWidget{parent}, actions_{std::move(actions)} {
    setObjectName(QStringLiteral("terminalPanel"));
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* top = new QHBoxLayout;
    top->setContentsMargins(8, 2, 6, 2);
    top->addWidget(new QLabel{tl("Terminal"), this});
    top->addStretch();
    const auto button = [&](const QString& tip, const char* name) {
        auto* out = new QToolButton{this};
        out->setObjectName(QLatin1String{name});
        out->setToolTip(tip);
        out->setAutoRaise(true);
        out->setFocusPolicy(Qt::NoFocus);
        top->addWidget(out);
        return out;
    };
    auto* again = button(tl("New terminal, in the folder of the script"), "terminalNew");
    again->setIcon(CadIcons::icon(CadIconId::NewFile, 16));
    connect(again, &QToolButton::clicked, this, &TerminalPanel::start);
    auto* close = button(tl("Hide the terminal; what runs in it goes on (Alt+F12)"), "terminalClose");
    close->setText(QStringLiteral("×"));
    connect(close, &QToolButton::clicked, this, [this] { actions_.close(); });
    layout->addLayout(top);
    view_ = new TerminalView{this};
    layout->addWidget(view_, 1);
    setFocusProxy(view_);
    connect(view_, &TerminalView::typed, this, [this](const QByteArray& bytes) {
        if (process_) {
            process_->write(bytes);
        } else if (bytes == "\r") {
            start();
        }
    });
    connect(view_, &TerminalView::resized, this, [this](int columns, int rows) {
        if (process_) {
            process_->resize(columns, rows);
        }
    });
}

TerminalPanel::~TerminalPanel() = default;

void TerminalPanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if (!process_) {
        QTimer::singleShot(0, this, [this] { // by then the size is known
            if (!process_ && isVisible()) {
                start();
            }
        });
    }
}

void TerminalPanel::start() {
    process_.reset();
    view_->clear();
    process_ = std::make_unique<TerminalProcess>();
    connect(process_.get(), &TerminalProcess::came, view_, &TerminalView::feed);
    const auto tell = [this](const QString& text) { view_->feed("\r\n" + text.toUtf8() + "\r\n"); };
    connect(process_.get(), &TerminalProcess::ended, this, [this, tell] {
        process_.release()->deleteLater(); // it is telling just now
        tell(tl("The shell has ended. Enter starts a new one."));
    });
    auto folder = actions_.folder();
    if (!QDir{folder}.exists()) {
        folder = QDir::homePath();
    }
    if (const auto started = process_->start(folder, view_->screen().columns(), view_->screen().rows()); !started) {
        process_.reset();
        tell(started.error());
    }
}

} // namespace pongocad::ui
