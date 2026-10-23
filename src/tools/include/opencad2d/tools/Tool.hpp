#pragma once

#include <string_view>

namespace opencad2d::tools {

class Tool {
public:
    virtual ~Tool() = default;

    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    virtual void cancel() noexcept = 0;
};

} // namespace opencad2d::tools
