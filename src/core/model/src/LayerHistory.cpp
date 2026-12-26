#include <pongocad/core/model/LayerHistory.hpp>

#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <utility>

namespace pongocad::core::model {

namespace {


bool sameTable(const LayerTable& a, const LayerTable& b) {
    return a.active == b.active && a.layers == b.layers;
}

} // namespace

void LayerHistory::note(const Document& document) {
    LayerTable now{document.layers(), document.activeLayerId()};
    if (current_ && sameTable(*current_, now)) {
        return;
    }
    if (!earlier_.empty() && sameTable(earlier_.back(), now)) {
        earlier_.pop_back();
    } else if (current_) {
        constexpr std::size_t kMost = 100;
        earlier_.push_back(std::move(*current_));
        if (earlier_.size() > kMost) {
            earlier_.pop_front();
        }
    }
    current_ = std::move(now);
}

std::optional<LayerTable> LayerHistory::takePrevious(const Document& document) {
    const LayerTable now{document.layers(), document.activeLayerId()};
    while (!earlier_.empty()) {
        const auto before = std::move(earlier_.back());
        earlier_.pop_back();
        auto result = now;
        for (auto& layer : result.layers) {
            const auto old = std::ranges::find(before.layers, layer.id, &Layer::id);
            if (old != before.layers.end()) {
                auto name = std::move(layer.name);
                layer = *old;
                layer.name = std::move(name);
                if (document.findLinetype(layer.linetype) == nullptr) {
                    layer.linetype = LinetypeId::continuous();
                }
            }
        }
        if (std::ranges::contains(result.layers, before.active, &Layer::id)) {
            result.active = before.active;
        }
        if (!sameTable(result, now)) { // not only a name or a new layer
            current_ = result;
            return result;
        }
    }
    return std::nullopt;
}

void LayerHistory::clear() noexcept {
    current_.reset();
    earlier_.clear();
}

} // namespace pongocad::core::model
