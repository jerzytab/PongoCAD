#pragma once

#include <pongocad/lisp/Host.hpp>
#include <pongocad/tools/Tool.hpp>

#include <functional>
#include <optional>
#include <string>

namespace pongocad::automation {

/// Puts one question of a program in AutoLISP to the user. Points and directions are answered in the user's coordinate system.
class LispTool final : public tools::Tool {
public:
    /// `left` comes when the question goes away without an answer.
    LispTool(lisp::Question question, std::function<void(const lisp::Answer&)> answer, std::function<void()> left);
    ~LispTool() override;
    LispTool(const LispTool&) = delete;
    LispTool& operator=(const LispTool&) = delete;

    [[nodiscard]] tools::ToolKind kind() const noexcept override { return tools::ToolKind::LispQuestion; }
    [[nodiscard]] bool wantsText() const noexcept override { return question_.kind == lisp::Question::Kind::Text; }
    [[nodiscard]] bool showsTypedText() const noexcept override { return false; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return question_.kind == lisp::Question::Kind::Objects; }
    [[nodiscard]] bool acceptsNoObjects() const noexcept override { return true; }
    [[nodiscard]] bool acquiresPoints() const noexcept override;
    [[nodiscard]] tools::NumberKind numberKind() const noexcept override;
    [[nodiscard]] std::optional<core::geometry::Vec2> trackingBase() const noexcept override;

    void start(tools::ToolHost& host) override;
    void onPoint(tools::ToolHost& host, const core::geometry::Vec2& point) override;
    bool onNumber(tools::ToolHost& host, double value, const core::geometry::Vec2& cursor) override;
    bool onKeyword(tools::ToolHost& host, std::string_view keyword) override;
    void onText(tools::ToolHost& host, std::string_view line) override;
    void finish(tools::ToolHost& host) override;
    [[nodiscard]] tools::ToolPreview preview(
        const core::model::Document& document, std::span<const core::model::EntityId> selection, const core::geometry::Vec2& target
    ) const override;

private:
    void reply(const lisp::Answer& answer);
    [[nodiscard]] bool takeNumber(double value);
    [[nodiscard]] std::string prompt() const;

    lisp::Question question_;
    std::function<void(const lisp::Answer&)> answer_;
    std::function<void()> left_;
    bool answered_{false};
};

} // namespace pongocad::automation
