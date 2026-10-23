#include <opencad2d/core/model/Document.hpp>

#include <utility>

namespace opencad2d::core::model {

Document::Document() = default;

const std::string& Document::name() const noexcept {
    return name_;
}

void Document::setName(std::string newName) {
    name_ = std::move(newName);
}

std::size_t Document::entityCount() const noexcept {
    return 0;
}

} // namespace opencad2d::core::model
