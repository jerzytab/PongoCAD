// FS: selects everything that touches an object.

#include "BuiltinTools.hpp"

#include <pongocad/core/model/TouchingObjects.hpp>

#include <span>

namespace pongocad::tools::detail {

namespace {

namespace model = core::model;

class SelectTouchingTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::SelectTouching; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        if (host.selection().empty()) {
            ask(host);
        } else {
            select(host, host.selection());
        }
    }

    void onPoint(ToolHost& host, const core::geometry::Vec2& point) override {
        if (const auto id = host.pickEntity(point)) {
            select(host, std::span{&*id, 1});
        } else {
            ask(host);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword != "C") {
            return false;
        }
        host.settings().touchingChain = !host.settings().touchingChain;
        ask(host);
        return true;
    }

private:
    void select(ToolHost& host, std::span<const model::EntityId> from) {
        const auto found = model::withTouching(host.document(), from, host.settings().touchingChain);
        host.select(found);
        host.prompt(msg("FS Selected objects: {}", host.selection().size()));
        markFinished();
    }

    static void ask(ToolHost& host) {
        host.prompt(
            host.settings().touchingChain ? "FS Select an object; the whole chain will be selected [Chain off (C)]:"
                                          : "FS Select an object; those that touch it will be selected [Chain on (C)]:"
        );
    }
};

} // namespace

std::unique_ptr<Tool> makeSelectTouchingTool() {
    return std::make_unique<SelectTouchingTool>();
}

} // namespace pongocad::tools::detail
