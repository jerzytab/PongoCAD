#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <QObject>
#include <QString>

#include <vector>

namespace microcad::ui {

/// What the model of the chat may do with the drawing. It works on a copy;
/// the drawing changes only when the user takes the draft over.
class ChatTools : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    [[nodiscard]] virtual std::vector<assistant::ToolSpec> specs() const = 0;
    /// What it does, for the user.
    [[nodiscard]] virtual QString title(const QString& tool) const = 0;
    /// What came of a call, in a few words for the user; often nothing.
    [[nodiscard]] virtual QString detail(const assistant::ToolCall& call, const assistant::ToolResult& result) const = 0;

    /// The state of the drawing, sent with a question that is being asked now.
    [[nodiscard]] virtual QString beginTurn() = 0;
    /// `pictures`: the model can see them.
    [[nodiscard]] virtual assistant::ToolResult run(const assistant::ToolCall& call, bool pictures) = 0;
    /// Adds a picture of what these calls have drawn, for a model that can see it:
    /// to ask for one would send the whole chat once more.
    virtual void showDrawn(const std::vector<assistant::ToolCall>& calls, std::vector<assistant::ToolResult>& results) = 0;
    /// The model has said all it had to.
    virtual void endTurn() = 0;

    /// What waits for the user's decision; empty: nothing.
    [[nodiscard]] virtual QString waiting() const = 0;
    [[nodiscard]] virtual bool canApply() const = 0;
    virtual void apply() = 0;
    virtual void discard() = 0;
    /// Moves the view to it.
    virtual void show() = 0;

signals:
    /// Something else waits now.
    void changed();
};

} // namespace microcad::ui
