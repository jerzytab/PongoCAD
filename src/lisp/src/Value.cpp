#include <pongocad/lisp/Value.hpp>

#include <utility>

namespace pongocad::lisp {

Cons::~Cons() {
    std::vector<ConsPtr> last; // lists that nobody else has
    const auto take = [&](Value& value) {
        if (auto* list = std::get_if<ConsPtr>(&value); list != nullptr && *list != nullptr && list->use_count() == 1) {
            last.push_back(std::move(*list));
        }
    };
    take(car);
    take(cdr);
    while (!last.empty()) {
        const auto one = std::move(last.back());
        last.pop_back();
        take(one->car);
        take(one->cdr);
    }
    if (live != nullptr) {
        --*live;
    }
}

} // namespace pongocad::lisp
