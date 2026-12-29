#pragma once

#include <pongocad/tools/Tool.hpp>

#include <QJsonObject>
#include <QJsonValue>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::automation {

/// Stands for a running script on the canvas: puts its questions to the user
/// and shows what it has added so far. Whatever ends the tool ends the script.
class ScriptTool final : public tools::Tool {
public:
    struct Callbacks {
        std::function<void(const QJsonValue&)> answer;
        std::function<void()> ended; ///< also after done()
        std::function<std::vector<const core::model::Entity*>()> added;
    };

    explicit ScriptTool(Callbacks callbacks);
    ~ScriptTool() override;
    ScriptTool(const ScriptTool&) = delete;
    ScriptTool& operator=(const ScriptTool&) = delete;

    /// The parameters of the "ask" call.
    void ask(tools::ToolHost& host, const QJsonObject& question);
    /// The script has come to its end.
    void done();

    [[nodiscard]] tools::ToolKind kind() const noexcept override { return tools::ToolKind::Script; }
    [[nodiscard]] bool wantsMoreObjects() const noexcept override { return asked_ == Asked::Objects; }
    [[nodiscard]] bool wantsText() const noexcept override { return asked_ == Asked::Text; }
    [[nodiscard]] bool showsTypedText() const noexcept override { return false; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return asked_ == Asked::Point; }
    [[nodiscard]] std::optional<core::geometry::Vec2> trackingBase() const noexcept override { return base_; }

    void start(tools::ToolHost& host) override;
    void onPoint(tools::ToolHost& host, const core::geometry::Vec2& point) override;
    bool onNumber(tools::ToolHost& host, double value, const core::geometry::Vec2& cursor) override;
    bool onKeyword(tools::ToolHost& host, std::string_view keyword) override;
    void onText(tools::ToolHost& host, std::string_view line) override;
    void finish(tools::ToolHost& host) override;
    [[nodiscard]] tools::ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const core::geometry::Vec2& target
    ) const override;

private:
    enum class Asked { Nothing, Point, Number, Text, Choice, Objects };

    void reply(const QJsonValue& value);

    Callbacks callbacks_;
    Asked asked_{Asked::Nothing};
    std::optional<QJsonValue> default_{};
    std::optional<core::geometry::Vec2> base_{};
    std::vector<QString> keys_{};
    std::vector<QString> labels_{};
    bool askedForObjects_{false};
};

} // namespace pongocad::automation
