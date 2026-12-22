#pragma once

// A text of one's own in a linetype, such as "w100" on a water pipe.
//
// The pattern belongs to the linetype, so another text means another linetype:
// "BDOT w" gives "BDOT w100". It is made when first needed.

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/Document.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::commands {

/// The text of a linetype; nullopt when it has none.
[[nodiscard]] std::optional<std::string> lineTextOf(const model::Linetype& linetype);

/// Neither empty nor too long for a file, and in one line.
[[nodiscard]] bool isValidLineText(std::string_view text) noexcept;

/// The linetype with `text` in place of its own, and a gap to fit: one that
/// `document` already has, or a new one without an id.
[[nodiscard]] model::Linetype withLineText(const model::Document& document, const model::Linetype& linetype, const std::string& text);

/// Gives objects linetypes with another text; the ones without a text stay.
class SetLineTextCommand final : public Command {
public:
    SetLineTextCommand(std::vector<model::EntityId> objects, std::string text);

    [[nodiscard]] std::string_view description() const noexcept override;
    void execute(model::Document& document) override;
    void undo(model::Document& document) override;

private:
    std::vector<model::EntityId> objects_;
    std::string text_;
    std::vector<model::Entity> before_{};
};

/// The text a sign puts in its line or in the middle of its outline (see
/// signAlong()); nullopt when it has none.
[[nodiscard]] std::optional<std::string> signTextOf(const model::Document& sign);
/// The same sign with another text.
[[nodiscard]] model::Document signWithText(const model::Document& sign, const std::string& text);

} // namespace microcad::core::commands
