#pragma once

#include <microcad/ui/ChatPanel.hpp>
#include <microcad/ui/ProgramSettings.hpp>

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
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
    void edited(bool on, const microcad::assistant::ChatChoice& choice, const QString& instructions);
    void keyChanged();
    void forgetChatsRequested();

private:
    void addProviderPart(QVBoxLayout& layout);
    void addKeyPart(QVBoxLayout& layout);
    void addModelPart(QVBoxLayout& layout);
    void addInstructionsPart(QVBoxLayout& layout);
    void addHistoryPart(QVBoxLayout& layout);
    [[nodiscard]] assistant::ChatProvider& provider() const;
    /// The key and the models of the provider in the list.
    void showProvider();
    void fillModels();
    void fillEfforts();
    void saveKey();
    void removeKey();
    void showKeyState();
    void emitEdited();

    ChatServices services_;
    assistant::ChatChoice chosen_{}; ///< also what is not in the lists, as models that are not known yet
    bool filling_{false}; ///< the controls change, not the user
    int check_{0};        ///< the last one; answers to earlier ones are late
    QCheckBox* on_{nullptr};
    QComboBox* provider_{nullptr};
    QLabel* about_{nullptr};
    QPushButton* page_{nullptr};
    QWidget* keyPart_{nullptr};
    QLineEdit* key_{nullptr};
    QPushButton* save_{nullptr};
    QPushButton* remove_{nullptr};
    QLabel* keyState_{nullptr};
    QComboBox* model_{nullptr};
    QLabel* noModels_{nullptr};
    QLabel* effortTitle_{nullptr};
    QComboBox* effort_{nullptr};
    QPlainTextEdit* instructions_{nullptr};
};

} // namespace microcad::ui
