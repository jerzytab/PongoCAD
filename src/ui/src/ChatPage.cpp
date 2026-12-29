#include <pongocad/ui/Theme.hpp>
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
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kInstructionsHeight = 90;
constexpr int kLongestKey = 1000; ///< far more than any; the store has a limit too

QLabel* note(const QString& text) {
    auto* label = new QLabel{text};
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(Theme::css(QStringLiteral("color: #868a91;")));
    return label;
}

QLabel* heading(const QString& text) {
    auto* label = new QLabel{text};
    label->setStyleSheet(Theme::css(QStringLiteral("font-weight: 600;")));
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
        "The questions and the whole chat are sent over the internet to the provider you choose, "
        "which may charge your account for the answers. With each question goes a short description of the open drawing, with the names of its layers and blocks, and while the model draws it also reads objects and gets pictures of the drawing. Pictures you add are sent as well, without the data on where and when they were taken. It cannot read other files. Do not use the chat with a drawing that must stay secret."
    )));
    addProviderPart(*layout);
    addKeyPart(*layout);
    addModelPart(*layout);
    addInstructionsPart(*layout);
    addHistoryPart(*layout);
}

void ChatPage::addProviderPart(QVBoxLayout& layout) {
    layout.addWidget(heading(tl("Provider")));
    auto* row = new QHBoxLayout;
    provider_ = new QComboBox;
    provider_->setObjectName(QStringLiteral("chatProvider"));
    for (const auto& each : services_.providers) {
        provider_->addItem(each->info().name, each->info().id);
        connect(each.get(), &assistant::ChatProvider::modelsChanged, this, [this, changed = each.get()] {
            if (changed == &provider()) {
                showProvider();
            }
        });
    }
    page_ = new QPushButton;
    connect(page_, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(provider().info().page); });
    row->addWidget(provider_);
    row->addWidget(page_);
    row->addStretch(1);
    layout.addLayout(row);
    layout.addWidget(about_ = note({}));
    connect(provider_, &QComboBox::currentIndexChanged, this, [this] {
        if (filling_) {
            return;
        }
        ++check_; // the key of the other one
        key_->clear();
        chosen_ = provider().valid({{}, {}, chosen_.effort});
        showProvider();
        showKeyState();
        provider().refreshModels();
        emitEdited();
    });
}

assistant::ChatProvider& ChatPage::provider() const { return services_.provider(provider_->currentData().toString()); }

void ChatPage::addKeyPart(QVBoxLayout& page) {
    keyPart_ = new QWidget;
    page.addWidget(keyPart_);
    auto& layout = *new QVBoxLayout{keyPart_};
    layout.setContentsMargins(0, 0, 0, 0);
    layout.setSpacing(10);
    layout.addWidget(heading(tl("API Key")));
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
}

void ChatPage::addModelPart(QVBoxLayout& layout) {
    layout.addWidget(heading(tl("Language Model")));
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    model_ = new QComboBox;
    model_->setObjectName(QStringLiteral("chatModelDefault"));
    effort_ = new QComboBox;
    effort_->setObjectName(QStringLiteral("chatEffortDefault"));
    form->addRow(tl("Model:"), model_);
    effortTitle_ = new QLabel{tl("Thinking:")};
    form->addRow(effortTitle_, effort_);
    layout.addLayout(form);
    layout.addWidget(noModels_ = note(tl("No model was found. Start Ollama and download a model in it.")));
    connect(model_, &QComboBox::currentIndexChanged, this, [this] {
        if (!filling_) {
            chosen_.model = model_->currentData().toString();
            chosen_ = provider().valid(chosen_);
            fillEfforts();
            emitEdited();
        }
    });
    connect(effort_, &QComboBox::currentIndexChanged, this, [this] {
        if (!filling_) {
            chosen_.effort = effort_->currentData().toString();
            emitEdited();
        }
    });
    layout.addWidget(note(tl("More thinking takes longer and costs more. The model can also be changed under the question in the chat.")));
}

void ChatPage::addInstructionsPart(QVBoxLayout& layout) {
    layout.addWidget(heading(tl("Your Instructions")));
    instructions_ = new QPlainTextEdit;
    instructions_->setObjectName(QStringLiteral("chatInstructions"));
    instructions_->setPlaceholderText(tl("For example: I draw in metres. Always put dimensions on the layer Dimensions."));
    instructions_->setTabChangesFocus(true);
    instructions_->setFixedHeight(kInstructionsHeight);
    connect(instructions_, &QPlainTextEdit::textChanged, this, &ChatPage::emitEdited);
    layout.addWidget(instructions_);
    layout.addWidget(note(tl("The model gets them at the beginning of every new chat. Chats that have already begun keep the earlier ones.")));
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
    chosen_ = services_.valid(program.chatChoice);
    on_->setChecked(program.chat);
    if (instructions_->toPlainText() != program.chatInstructions) { // otherwise the cursor would jump while typing
        instructions_->setPlainText(program.chatInstructions);
    }
    const bool same = provider_->currentData().toString() == chosen_.provider && !about_->text().isEmpty();
    provider_->setCurrentIndex(provider_->findData(chosen_.provider));
    showProvider();
    filling_ = wasFilling;
    if (!same) {
        showKeyState();
        provider().refreshModels();
    }
}

void ChatPage::showProvider() {
    chosen_ = provider().valid(chosen_);
    const auto& info = provider().info();
    about_->setText(tl(info.note));
    page_->setText(tl("Open %1").arg(info.pageName));
    page_->setToolTip(info.page.toString());
    keyPart_->setVisible(info.needsKey);
    fillModels();
}

void ChatPage::fillModels() {
    const bool wasFilling = std::exchange(filling_, true);
    model_->clear();
    for (const auto& model : provider().models()) {
        model_->addItem(QStringLiteral("%1 \u2013 %2").arg(model.name, tl(model.about)), model.id);
    }
    model_->setCurrentIndex(model_->findData(chosen_.model));
    model_->setEnabled(model_->count() > 0);
    noModels_->setVisible(model_->count() == 0);
    filling_ = wasFilling;
    fillEfforts();
}

void ChatPage::fillEfforts() {
    const bool wasFilling = std::exchange(filling_, true);
    effort_->clear();
    for (const auto& effort : provider().efforts(chosen_.model)) {
        effort_->addItem(tl(effort.title), effort.id);
    }
    effort_->setCurrentIndex(effort_->findData(chosen_.effort));
    effort_->setVisible(effort_->count() > 0);
    effortTitle_->setVisible(effort_->count() > 0);
    filling_ = wasFilling;
}

void ChatPage::emitEdited() {
    if (!filling_) {
        emit edited(on_->isChecked(), chosen_, instructions_->toPlainText());
    }
}

void ChatPage::showKeyState() {
    const bool saved = !services_.keys->read(provider().info().id).isEmpty();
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
    if (!services_.keys->write(provider().info().id, key)) {
        keyState_->setText(tl("The key could not be saved."));
        return;
    }
    key_->clear();
    showKeyState();
    emit keyChanged();
    const auto saved = keyState_->text();
    keyState_->setText(saved + QLatin1Char{' '} + tl("Checking it..."));
    provider().checkKey(key, [self = QPointer{this}, saved, check = ++check_](const QString& problem) {
        if (self != nullptr && self->check_ == check) {
            self->keyState_->setText(saved + QLatin1Char{' '} + (problem.isEmpty() ? tl("It works.") : problem));
        }
    });
}

void ChatPage::removeKey() {
    ++check_; // an answer about the removed key means nothing now
    services_.keys->remove(provider().info().id);
    showKeyState();
    emit keyChanged();
}

} // namespace pongocad::ui
