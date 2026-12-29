#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/ChatTools.hpp>

#include <QJsonObject>
#include <QJsonValue>

#include <expected>
#include <functional>
#include <memory>
#include <optional>

namespace pongocad::ui {

class CanvasWidget;
struct DraftState;

/// What the model has drawn so far, shown over the drawing until the user
/// takes it or throws it away. It follows changes made to the drawing meanwhile.
class DrawingDraft final : public ChatTools {
    Q_OBJECT

public:
    /// They must outlive it.
    struct Drawing {
        core::model::Document& document;
        core::commands::UndoStack& undo;
        CanvasWidget& canvas;
        std::function<bool()> isOpen;
    };
    explicit DrawingDraft(Drawing drawing, QObject* parent = nullptr);
    ~DrawingDraft() override;

    [[nodiscard]] std::vector<assistant::ToolSpec> specs() const override;
    [[nodiscard]] QString title(const QString& tool) const override;
    [[nodiscard]] QString detail(const assistant::ToolCall& call, const assistant::ToolResult& result) const override;
    [[nodiscard]] QString beginTurn() override;
    [[nodiscard]] assistant::ToolResult run(const assistant::ToolCall& call, bool pictures) override;
    void showDrawn(const std::vector<assistant::ToolCall>& calls, std::vector<assistant::ToolResult>& results) override;
    void endTurn() override;
    [[nodiscard]] QString waiting() const override { return waiting_; }
    [[nodiscard]] bool canApply() const override;
    void apply() override;
    void discard() override;
    void show() override;

    /// The user has changed the drawing.
    void drawingChanged();
    /// Another drawing takes the place of this one; its draft is kept with it.
    [[nodiscard]] std::shared_ptr<DraftState> take();
    void restore(std::shared_ptr<DraftState> state);

private:
    using Answer = std::expected<QJsonValue, QString>;

    void begin();
    void replay();
    [[nodiscard]] Answer perform(const assistant::ToolCall& call);
    [[nodiscard]] Answer change(const QString& method, const QJsonObject& params);
    [[nodiscard]] Answer read(const QJsonObject& params);
    [[nodiscard]] assistant::ToolResult look(const assistant::ToolCall& call, bool pictures);
    /// Counts what waits and shows it on the drawing.
    void refresh();

    Drawing drawing_;
    std::shared_ptr<DraftState> state_{};
    QString waiting_{};
    QString decision_{}; ///< of the user about the last draft, for the model
    core::geometry::BoundingBox where_{core::geometry::BoundingBox::empty()}; ///< the draft is
    bool elsewhere_{false}; ///< another drawing has been opened since the question
};

} // namespace pongocad::ui
