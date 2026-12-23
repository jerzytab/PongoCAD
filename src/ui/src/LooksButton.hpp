#pragma once

#include <microcad/core/model/BlockParameters.hpp>

#include <QToolButton>

#include <cstdint>
#include <vector>

class QCheckBox;

namespace microcad::ui {

/// Tells the looks something of a block works in, and opens a list to choose them.
class LooksButton final : public QToolButton {
public:
    LooksButton(const core::model::BlockLooks& looks, std::uint32_t offIn, QWidget* parent);

    /// Bits of the looks left out.
    [[nodiscard]] std::uint32_t offIn() const;

private:
    void showNames();

    std::vector<QCheckBox*> boxes_;
    std::vector<std::uint32_t> bits_;
};

} // namespace microcad::ui
