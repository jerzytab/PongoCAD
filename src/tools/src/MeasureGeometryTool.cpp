// ZMIERZGEOM: the measuring commands under one name, one after another until
// told to stop. Starts with the sizes around the cursor (QuickMeasureTool).

#include "BuiltinTools.hpp"


#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// Passes everything on but the prompt of a command that ended.
class InnerHost final : public ToolHost {
public:
    explicit InnerHost(ToolHost& outer) : outer_{outer} {}

    [[nodiscard]] const model::Document& document() const override { return outer_.document(); }
    [[nodiscard]] std::span<const model::EntityId> selection() const override { return outer_.selection(); }
    void execute(std::unique_ptr<core::commands::Command> command) override { outer_.execute(std::move(command)); }
    void prompt(const Message& message) override {
        if (message.english() != "Command:") {
            outer_.prompt(message);
        }
    }
    [[nodiscard]] std::optional<model::EntityId> pickEntity(const geo::Vec2& world) const override {
        return outer_.pickEntity(world);
    }
    void clearSelection() override { outer_.clearSelection(); }
    void undoLast() override { outer_.undoLast(); }
    void editText(const geo::Text& /*text*/) override {}
    [[nodiscard]] ToolSettings& settings() override { return outer_.settings(); }
    bool copyToClipboard(const model::Document& objects, const geo::Vec2& base) override {
        return outer_.copyToClipboard(objects, base);
    }

protected:
    void show(std::string_view /*line*/) override {}

private:
    ToolHost& outer_;
};

class MeasureGeometryTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MeasureGeometry; }

    /// As in AutoCAD, sizes follow the cursor at once.
    void start(ToolHost& host) override { open(host, &kOptions[4]); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!inner_) {
            open(host, option_); // a click is an answer to the offered option
        }
        InnerHost quiet{host};
        inner_->onPoint(quiet, point);
        settle(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        InnerHost quiet{host};
        const bool taken = inner_ && inner_->onNumber(quiet, value, cursor);
        settle(host);
        return taken;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        InnerHost quiet{host};
        if (inner_ && inner_->onKeyword(quiet, keyword)) {
            settle(host);
            return true;
        }
        if (keyword == "I" || keyword == "KONIEC" || keyword == "X") {
            Tool::finish(host);
            return true;
        }
        for (const auto& option : kOptions) {
            if (keyword == option.key || keyword == option.name) {
                open(host, &option);
                return true;
            }
        }
        return false;
    }

    void finish(ToolHost& host) override {
        if (inner_ && option_->kind == ToolKind::MeasureGeometry) {
            Tool::finish(host);
            return;
        }
        if (!inner_) {
            open(host, option_);
            return;
        }
        InnerHost quiet{host};
        inner_->finish(quiet);
        settle(host);
    }

    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return inner_ ? inner_->acquiresPoints() : option_->takesPoints;
    }
    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return inner_ ? inner_->numberKind() : NumberKind::Length;
    }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return inner_ ? inner_->trackingBase() : std::nullopt;
    }
    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> selection, const geo::Vec2& target
    ) const override {
        return inner_ ? inner_->preview(document, selection, target) : ToolPreview{};
    }

private:
    struct Option {
        std::string_view key;
        std::string_view name;
        const char* shown;
        const char* choice;
        ToolKind kind; ///< MeasureGeometry: the quick one
        bool takesPoints;
    };
    /// Letters as in AutoCAD.
    static constexpr Option kOptions[] = {
        {"O", "ODLEGŁOŚĆ", "Distance", "Distance (D)/", ToolKind::Distance, true},
        {"P", "PROMIEŃ", "Radius", "Radius (R)/", ToolKind::MeasureRadius, false},
        {"K", "KĄT", "Angle", "Angle (A)/", ToolKind::MeasureAngle, false},
        {"E", "POLE", "Area", "Area (E)/", ToolKind::Area, true},
        {"S", "SZYBKI", "Quick", "Quick (Q)/", ToolKind::MeasureGeometry, false},
    };

    void open(ToolHost& host, const Option* option) {
        option_ = option;
        inner_ = option->kind == ToolKind::MeasureGeometry ? makeQuickMeasureTool()
                                                           : makeInquiryTool(option->kind);
        points_.clear();
        InnerHost quiet{host};
        inner_->start(quiet);
    }

    /// After the inner tool did something.
    void settle(ToolHost& host) {
        points_.clear();
        if (!inner_) {
            return;
        }
        if (inner_->isFinished()) {
            inner_.reset();
            ask(host);
        } else if (const auto last = inner_->lastPoint()) {
            points_.push_back(*last); // for typed "@x,y"
        }
    }

    void ask(ToolHost& host) const {
        Message options;
        for (const auto& option : kOptions) {
            options = options + option.choice;
        }
        host.prompt(msg("MEASUREGEOM Enter an option [{}Exit (X)] <{}>:", options, option_->shown));
    }

    std::unique_ptr<Tool> inner_; ///< null while an option is asked for
    const Option* option_{&kOptions[0]};
};

} // namespace

std::unique_ptr<Tool> makeMeasureGeometryTool() {
    return std::make_unique<MeasureGeometryTool>();
}

} // namespace microcad::tools::detail
