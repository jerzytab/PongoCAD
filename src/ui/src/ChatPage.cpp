#include "ChatPage.hpp"

#include "Translated.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include <utility>

namespace microcad::ui {

namespace {

const QUrl kConsole{QStringLiteral("https://platform.claude.com/keys/api-keys")};
constexpr int kLongestKey = 1000; ///< far more than any; the store has a limit too

QLabel* note(const QString& text) {
    auto* label = new QLabel{text};
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(QStringLiteral("color: #868a91;"));
    return label;
}

QLabel* heading(const QString& text) {
    auto* label = new QLabel{text};
    label->setStyleSheet(QStringLiteral("font-weight: 600;"));
    label->setContentsMargins(0, 10, 0, 0);
    return label;
}

} // namespace

ChatPage::ChatPage(ChatServices services, QWidget* parent) : QWidget{parent}, services_{std::move(services)} {
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    on_ = new QCheckBox{tl("Turn on AI Chat")};
    on_->setObjectName(QStringLiteral("chatOn"));
    connect(on_, &QCheckBox::toggled, this, &ChatPage::emitEdited);
    layout->addWidget(on_);
    layout->addWidget(note(tl(
        "The questions and the whole chat are sent over the internet to Anthropic, the maker of Claude, "
        "and Anthropic charges your account for the answers. The chat does not see your drawings or files. Do not write in it what must stay secret."
    )));
    addKeyPart(*layout);
    addModelPart(*layout);
    addHistoryPart(*layout);
}

void ChatPage::addKeyPart(QVBoxLayout& layout) {
    layout.addWidget(heading(tl("Claude API Key")));
    auto* row = new QHBoxLayout;
    key_ = new QLineEdit;
    key_->setObjectName(QStringLiteral("chatKey"));
    key_->setEchoMode(QLineEdit::Password);
    key_->setMaxLength(kLongestKey);
    key_->setPlaceholderText(tl("Paste your key here"));
    save_ = new QPushButton{tl("Save Key")};
    save_->setObjectName(QStringLiteral("chatKeySave"));
    save_->setEnabled(false);
    remove_ = new QPushButton{tl("Remove Key")};
    remove_->setObjectName(QStringLiteral("chatKeyRemove"));
    connect(key_, &QLineEdit::textChanged, this, [this](const QString& text) { save_->setEnabled(!text.trimmed().isEmpty()); });
    connect(key_, &QLineEdit::returnPressed, this, &ChatPage::saveKey);
    connect(save_, &QPushButton::clicked, this, &ChatPage::saveKey);
    connect(remove_, &QPushButton::clicked, this, &ChatPage::removeKey);
    row->addWidget(key_, 1);
    row->addWidget(save_);
    row->addWidget(remove_);
    layout.addLayout(row);
    keyState_ = new QLabel;
    keyState_->setObjectName(QStringLiteral("chatKeyState"));
    keyState_->setTextFormat(Qt::PlainText);
    keyState_->setWordWrap(true);
    layout.addWidget(keyState_);
    layout.addWidget(note(tl(
        "You create the key in Claude Console, with the scope of one workspace. "
        "It is an account separate from claude.ai and needs its own credit."
    )));
    auto* console = new QPushButton{tl("Open Claude Console")};
    console->setToolTip(kConsole.toString());
    connect(console, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(kConsole); });
    layout.addWidget(console, 0, Qt::AlignLeft);
}

void ChatPage::addModelPart(QVBoxLayout& layout) {
    layout.addWidget(heading(tl("Language Model")));
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    model_ = new QComboBox;
    model_->setObjectName(QStringLiteral("chatModelDefault"));
    for (const auto& model : services_.provider->models()) {
        model_->addItem(QStringLiteral("%1 \u2013 %2").arg(model.name, tl(model.about)), model.id);
    }
    effort_ = new QComboBox;
    effort_->setObjectName(QStringLiteral("chatEffortDefault"));
    for (const auto& effort : services_.provider->efforts()) {
        effort_->addItem(tl(effort.title), effort.id);
    }
    form->addRow(tl("Model:"), model_);
    form->addRow(tl("Thinking:"), effort_);
    layout.addLayout(form);
    connect(model_, &QComboBox::currentIndexChanged, this, &ChatPage::emitEdited);
    connect(effort_, &QComboBox::currentIndexChanged, this, &ChatPage::emitEdited);
    layout.addWidget(note(tl(
        "More thinking takes longer and costs more. A question that the chosen model declines for safety reasons "
        "may be passed to another Claude model; the name under the answer says which one answered."
    )));
}

void ChatPage::addHistoryPart(QVBoxLayout& layout) {
    layout.addWidget(heading(tl("Chat History")));
    layout.addWidget(note(tl("Chats are saved only on this computer, never in drawings.")));
    auto* forget = new QPushButton{tl("Delete All Chats...")};
    forget->setObjectName(QStringLiteral("chatForget"));
    connect(forget, &QPushButton::clicked, this, [this] {
        QMessageBox box{
            QMessageBox::Question, tl("Delete All Chats"), tl("Delete all chats from this computer? This cannot be undone."),
            QMessageBox::Yes | QMessageBox::No, this
        };
        box.button(QMessageBox::Yes)->setText(tl("Delete"));
        box.button(QMessageBox::No)->setText(tl("Cancel"));
        box.setDefaultButton(QMessageBox::No);
        if (box.exec() == QMessageBox::Yes) {
            emit forgetChatsRequested();
        }
    });
    layout.addWidget(forget, 0, Qt::AlignLeft);
}

void ChatPage::setValue(const ProgramSettings& program) {
    const bool wasFilling = std::exchange(filling_, true);
    const auto choice = services_.provider->valid(program.chatChoice);
    on_->setChecked(program.chat);
    model_->setCurrentIndex(model_->findData(choice.model));
    effort_->setCurrentIndex(effort_->findData(choice.effort));
    filling_ = wasFilling;
    if (check_ == 0) {
        showKeyState();
    }
}

void ChatPage::emitEdited() {
    if (!filling_) {
        emit edited(on_->isChecked(), {model_->currentData().toString(), effort_->currentData().toString()});
    }
}

void ChatPage::showKeyState() {
    const bool saved = !services_.keys->read(services_.provider->id()).isEmpty();
    remove_->setEnabled(saved);
    if (!saved) {
        keyState_->setText(tl("No key is saved."));
    } else if (services_.keys->isLasting()) {
        keyState_->setText(tl("The key is saved in Windows Credential Manager."));
    } else {
        keyState_->setText(tl("The key is kept until the program is closed."));
    }
}

void ChatPage::saveKey() {
    const auto key = key_->text().trimmed();
    if (key.isEmpty()) {
        return;
    }
    if (!services_.keys->write(services_.provider->id(), key)) {
        keyState_->setText(tl("The key could not be saved."));
        return;
    }
    key_->clear();
    showKeyState();
    emit keyChanged();
    const auto saved = keyState_->text();
    keyState_->setText(saved + QLatin1Char{' '} + tl("Checking it..."));
    services_.provider->checkKey(key, [self = QPointer{this}, saved, check = ++check_](const QString& problem) {
        if (self != nullptr && self->check_ == check) {
            self->keyState_->setText(saved + QLatin1Char{' '} + (problem.isEmpty() ? tl("It works.") : problem));
        }
    });
}

void ChatPage::removeKey() {
    ++check_; // an answer about the removed key means nothing now
    services_.keys->remove(services_.provider->id());
    showKeyState();
    emit keyChanged();
}

} // namespace microcad::ui
