#pragma once

#include <opencad2d/core/model/Ids.hpp>

#include <cstddef>
#include <string>

namespace opencad2d::core::model {

class Document {
public:
    Document();

    [[nodiscard]] const std::string& name() const noexcept;
    void setName(std::string newName);

    [[nodiscard]] std::size_t entityCount() const noexcept;

private:
    std::string name_{"Rysunek1"};
};

} // namespace opencad2d::core::model
