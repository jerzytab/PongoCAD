#pragma once

#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/ProgramSettings.hpp>

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;

namespace microcad::ui {

/// The settings of the AI chat. The key goes straight to the key store and is
/// never shown again.
class ChatPage final : public QWidget {
    Q_OBJECT

public:
    explicit ChatPage(ChatServices services, QWidget* parent = nullptr);

    void setValue(const ProgramSettings& program);

signals:
    void edited(bool on, const microcad::assistant::ChatChoice& choice);
    void keyChanged();
    void forgetChatsRequested();

private:
    void addKeyPart(QVBoxLayout& layout);
    void addModelPart(QVBoxLayout& layout);
    void addHistoryPart(QVBoxLayout& layout);
    void saveKey();
    void removeKey();
    void showKeyState();
    void emitEdited();

    ChatServices services_;
    bool filling_{false}; ///< the controls change, not the user
    int check_{0};        ///< the last one; answers to earlier ones are late
    QCheckBox* on_{nullptr};
    QLineEdit* key_{nullptr};
    QPushButton* save_{nullptr};
    QPushButton* remove_{nullptr};
    QLabel* keyState_{nullptr};
    QComboBox* model_{nullptr};
    QComboBox* effort_{nullptr};
};

} // namespace microcad::ui
