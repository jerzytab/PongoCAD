#pragma once

#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/BlockParameters.hpp>
#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::core::commands {

namespace geo = geometry;

/// Less than anyone draws, more than files round off.
inline constexpr double kSame = 1e-6;

/// What a shape is made of. The first two numbers are a point of it.
class Facts {
public:
    explicit Facts(model::EntityGeometry geometry) {
        if (const auto* annotation = model::annotationOf(geometry); annotation != nullptr && annotation->isOn()) {
            model::showAtScale(geometry, std::vector{annotation->scales}.front()); // the scale shown now is no difference
        }
        kind_ = geometry.index();
        std::visit([this](const auto& its) { tell(its); }, geometry);
    }

    [[nodiscard]] geo::Vec2 place() const { return numbers_.size() < 2 ? geo::Vec2{} : geo::Vec2{numbers_[0], numbers_[1]}; }

    [[nodiscard]] bool isSame(const Facts& other, double tolerance = kSame) const {
        return kind_ == other.kind_ && words_ == other.words_
            && std::ranges::equal(numbers_, other.numbers_, [&](double a, double b) { return a == b || std::abs(a - b) <= tolerance; });
    }

private:
    void put(double number) { numbers_.push_back(number); }
    void put(const geo::Vec2& point) {
        put(point.x);
        put(point.y);
    }
    void put(geo::Angle angle) { put(geo::Vec2{std::cos(angle.radians()), std::sin(angle.radians())}); }
    void put(std::string_view word) {
        words_ += word;
        words_ += '\0'; // or "ab" and "c" would be "a" and "bc"
    }
    template <typename Whole>
        requires(std::is_integral_v<Whole>)
    void put(Whole whole) {
        put(static_cast<double>(whole));
    }
    template <typename Choice>
        requires(std::is_enum_v<Choice>)
    void put(Choice choice) {
        put(std::to_underlying(choice));
    }
    template <typename Item>
    void put(const std::vector<Item>& items) {
        put(items.size());
        for (const auto& item : items) {
            put(item);
        }
    }
    void put(const geo::Polyline& line) { tell(line); }
    void put(const geo::HatchLine& line) {
        put(line.angle);
        put(line.offset);
        put(line.dashes);
    }
    void put(const model::AttributeValue& attribute) {
        put(attribute.tag);
        put(attribute.value);
    }
    void put(const geo::TextRun& run) {
        put(run.from);
        put(run.to);
        const auto& format = run.format;
        for (const bool on : {format.bold, format.italic, format.underline, format.overline, format.strikethrough}) {
            put(on);
        }
        put(format.script);
        put(format.font.value_or(std::string{}));
        put(format.heightFactor);
        put(format.widthFactor.value_or(0.0));
        put(format.oblique.value_or(geo::Angle{}));
        put(format.tracking);
        if (format.color) {
            put(*format.color);
        }
    }
    void put(const geo::Rgb& color) {
        put(color.r);
        put(color.g);
        put(color.b);
    }
    void put(const model::InsertClip& clip) {
        if (clip.isSet()) {
            put(clip.on);
            put(clip.outline);
        }
    }

    void tell(const geo::LineSegment& line) {
        const bool turned = std::pair{line.end.x, line.end.y} < std::pair{line.start.x, line.start.y};
        put(turned ? line.end : line.start); // drawn the other way it looks the same
        put(turned ? line.start : line.end);
    }
    void tell(const geo::Circle& circle) {
        put(circle.center);
        put(circle.radius);
    }
    void tell(const geo::Arc& arc) {
        put(arc.center);
        put(arc.radius);
        put(arc.startPoint());
        put(arc.endPoint());
    }
    void tell(const geo::Polyline& line) {
        for (const auto& vertex : line.vertices) {
            put(vertex.position);
            put(vertex.bulge);
            put(vertex.startWidth);
            put(vertex.endWidth);
        }
        put(line.closed);
    }
    void tell(const geo::Point& point) { put(point.position); }
    void tell(const geo::Ellipse& ellipse) {
        put(ellipse.center);
        put(ellipse.majorAxis);
        put(ellipse.ratio);
        put(ellipse.isFull());
        if (!ellipse.isFull()) {
            put(ellipse.startPoint());
            put(ellipse.endPoint());
        }
    }
    void tell(const geo::Text& text) {
        put(text.position);
        put(text.height);
        put(text.rotation);
        put(ownLetters(text));
        put(text.alignH);
        put(text.alignV);
        put(text.style.name);
        put(text.shownWidthFactor());
        put(text.shownOblique());
        put(text.columnWidth);
        put(text.spacingFactor);
        if (!hasOwnFields(text)) { // their places depend on the letters of the fields
            put(text.runs);
        }
        if (text.attribute) { // its tag is the content
            put(text.attribute->prompt);
            put(text.attribute->defaultValue);
            put(text.attribute->hidden);
        }
    }
    static bool hasOwnFields(const geo::Text& text) {
        return std::ranges::any_of(text.runs, [](const auto& run) { return run.format.field.has_value(); });
    }
    /// Without those of fields: the name of the file, for one, is another in every version.
    static std::string ownLetters(const geo::Text& text) {
        std::string out;
        std::size_t from = 0;
        for (const auto& run : text.runs) {
            if (run.format.field && run.from >= from && run.to <= text.content.size()) {
                out += text.content.substr(from, run.from - from) + '\x01';
                from = run.to;
            }
        }
        return out + text.content.substr(from);
    }
    void tell(const geo::Dimension& dimension) {
        put(dimension.first);
        put(dimension.second);
        put(dimension.vertex);
        put(dimension.kind);
        for (const auto& end : dimension.lineEnds()) {
            put(end);
        }
        put(dimension.parts().text.position);
        put(dimension.text);
        put(dimension.style.name);
    }
    void tell(const geo::Leader& leader) {
        put(leader.points);
        std::rotate(numbers_.begin(), numbers_.begin() + 1, numbers_.end()); // how many there are goes last
        put(leader.branches);
        put(leader.text);
        put(leader.rotation);
        put(leader.style.name);
    }
    void tell(const geo::Table& table) {
        put(table.position);
        put(table.rotation);
        put(table.columns);
        put(table.rows);
        for (const auto& cell : table.cells) {
            put(cell);
        }
        for (const auto& block : table.merged) {
            put(block.row);
            put(block.column);
            put(block.rows);
            put(block.columns);
        }
        put(table.title);
        put(table.header);
        put(table.scale);
        put(table.style.name);
    }
    void tell(const geo::Hatch& hatch) {
        if (!hatch.loops.empty() && !hatch.loops.front().vertices.empty()) {
            put(hatch.loops.front().vertices.front().position);
        }
        put(hatch.loops);
        put(hatch.pattern.name);
        put(hatch.pattern.lines);
        put(hatch.scale);
        put(hatch.rotation);
        put(hatch.cover);
        if (hatch.gradient) {
            put(hatch.gradient->shape);
            put(hatch.gradient->centered);
            put(hatch.gradient->first);
            put(hatch.gradient->second);
        }
    }
    void tell(const geo::Spline& spline) {
        for (const auto& control : spline.controls) {
            put(control);
        }
        put(spline.degree);
        put(spline.closed);
        put(spline.weights);
    }
    void tell(const geo::Region& region) {
        if (!region.loops.empty() && !region.loops.front().vertices.empty()) {
            put(region.loops.front().vertices.front().position);
        }
        put(region.loops);
    }
    void tell(const geo::ConstructionLine& line) {
        put(line.base);
        put(line.direction);
        put(line.ray);
    }
    void tell(const model::Insert& insert) {
        put(insert.position);
        put(insert.blockName());
        put(insert.scaleX);
        put(insert.scaleY);
        put(insert.rotation);
        put(insert.attributes);
        put(insert.clip);
        if (insert.block && model::definitionOf(insert.block) != insert.block) { // with sizes of its own
            const auto box = insert.boundingBox();
            put(box.min);
            put(box.max);
        }
    }
    void tell(const model::SheetView& view) {
        put(view.center);
        put(view.width);
        put(view.height);
        put(view.viewCenter);
        put(view.scale);
    }
    void tell(const model::RasterImage& image) {
        put(image.position);
        put(image.u);
        put(image.v);
        put(std::string_view{image.file}.substr(image.file.find_last_of('/') + 1)); // the folder may be another one
        put(image.page);
        put(image.brightness);
        put(image.contrast);
        put(image.fade);
        put(image.clip);
    }
    void tell(const model::Multiline& line) {
        for (const auto& point : line.points) {
            put(point);
        }
        put(line.closed);
        put(line.scale);
        put(line.align);
        put(line.style.name);
        put(line.cuts.size());
    }

    std::size_t kind_{0};
    std::vector<double> numbers_{};
    std::string words_{};
};

} // namespace pongocad::core::commands
