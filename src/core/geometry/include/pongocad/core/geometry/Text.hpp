#pragma once

#include <pongocad/core/geometry/Angle.hpp>
#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/core/geometry/BoundingBox.hpp>
#include <pongocad/core/geometry/Rgb.hpp>
#include <pongocad/core/geometry/Vec2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::geometry {

enum class TextAlignH { Left, Center, Right };
enum class TextAlignV { Baseline, Bottom, Middle, Top };

/// How texts look. Texts of a style share its font; the width factor and the
/// slant are the style's unless a text has its own.
struct TextStyle {
    std::string name{"Standard"};
    std::string font{"Arial"};
    /// Given to new texts without asking, and to dimensions; 0: none. On paper
    /// for annotative objects.
    double fixedHeight{0.0};
    double widthFactor{1.0};
    Angle oblique{}; ///< positive leans right
    bool annotative{false}; ///< new texts are

    [[nodiscard]] bool operator==(const TextStyle& other) const noexcept;
};

/// A slant is kept within this many degrees of upright, as in AutoCAD.
inline constexpr double kMaxObliqueDegrees = 85.0;

/// What makes a text the place of a block attribute. The text itself reads the
/// tag; in an insert of the block it reads the value (see model::Insert).
struct AttributeDefinition {
    std::string prompt{};       ///< asked when the block is inserted; empty: the tag
    std::string defaultValue{};
    bool hidden{false};         ///< inserts keep the value but do not show it

    [[nodiscard]] bool operator==(const AttributeDefinition& other) const = default;
};

/// Stack: a fraction written "1/2" (with a bar), "1#2" (with a slash) or
/// "0^1" (one over the other, without a line).
enum class TextScript { None, Super, Sub, Stack };

enum class TextFieldKind {
    Date,     ///< when the drawing was last opened, saved, printed or refreshed
    SaveDate,
    FileName,
    FilePath,
    Title,    ///< this and the next two: from the properties of the drawing
    Author,
    Notes,
    SheetName,
    SheetNumber,
    SheetCount,
    Object    ///< a value of an object
};

enum class TextObjectValue { Area, Length, Radius, Diameter, X, Y, Layer, Data };

/// What a part of a text tells about. The letters are written by the model
/// (see model/Fields.hpp); the text only keeps them together.
struct TextField {
    TextFieldKind kind{TextFieldKind::Date};
    std::string format{};     ///< of a date, also of one in Data, e.g. "dd.MM.yyyy"
    bool extension{true};     ///< of the name of a file
    std::uint64_t object{0};  ///< its id in the drawing
    TextObjectValue value{TextObjectValue::Area};
    std::optional<int> decimals{}; ///< none: as in the units of the drawing
    double factor{1.0};            ///< e.g. from square millimetres to metres
    std::string dataSet{};         ///< this and the next one: of a value of Data
    std::string dataField{};

    [[nodiscard]] bool operator==(const TextField&) const = default;
};

/// How a part of a text differs from the rest of it.
struct TextFormat {
    bool bold{false};
    bool italic{false};
    bool underline{false};
    bool overline{false};
    bool strikethrough{false};
    TextScript script{TextScript::None};
    std::optional<std::string> font{};   ///< instead of the style's
    double heightFactor{1.0};            ///< times the height of the text
    std::optional<Rgb> color{};          ///< instead of the object's
    std::optional<double> widthFactor{}; ///< instead of the text's
    std::optional<Angle> oblique{};      ///< instead of the text's
    double tracking{1.0};                ///< times the usual distance between letters
    std::optional<TextField> field{};    ///< the run is one field

    [[nodiscard]] bool isPlain() const noexcept { return *this == TextFormat{}; }
    [[nodiscard]] bool operator==(const TextFormat& other) const noexcept;
};

/// Bytes [from, to) of the content set in a format of their own.
struct TextRun {
    std::size_t from{0};
    std::size_t to{0};
    TextFormat format{};

    [[nodiscard]] bool operator==(const TextRun& other) const = default;
};

enum class TextSide { Left, Center, Right, Justify };

enum class TextList { None, Bullet, Number, Lower, Upper };

/// A paragraph: the content between two '\n'.
struct ParagraphFormat {
    std::optional<TextSide> side{}; ///< in the column; none: the side the text hangs on
    TextList list{TextList::None};
    double indent{0.0}; ///< of the words of a list, times the height of the text

    [[nodiscard]] bool operator==(const ParagraphFormat& other) const noexcept;
};

inline constexpr double kListIndent = 2.5;

/// "3.", "c." or "•": what stands before the paragraph `number` (from 1) of a list.
[[nodiscard]] std::string listMarker(TextList list, int number);

/// Letters of one line in one format, ready to be drawn.
struct TextPiece {
    std::string text{};
    TextFormat format{};
    std::string font{};
    Vec2 origin{}; ///< left end of its baseline
    double height{0.0};
    double width{0.0};
    double widthFactor{1.0};
    Angle oblique{};
    bool rule{false}; ///< no letters: the bar of a fraction, along the baseline
};

struct TextLine {
    std::string_view text{};
    Vec2 origin{}; ///< left end of the baseline
    double width{0.0};
    double height{0.0}; ///< of its highest capital letters
    double ascent{0.0}; ///< the same with fractions and raised letters
    std::vector<TextPiece> pieces{};
};

/// Single- or multi-line text (lines separated by '\n', UTF-8). `height` is
/// the height of a capital letter, as in CAD. The width of a line comes from a
/// width table of its font (see measuredFonts), so picking, extents and export do not depend on
/// the fonts installed; whoever draws the text fits the glyphs to that width.
struct Text {
    Vec2 position{};
    double height{2.5};
    Angle rotation{};
    std::string content{};
    TextAlignH alignH{TextAlignH::Left};
    TextAlignV alignV{TextAlignV::Baseline};
    TextStyle style{};
    std::optional<double> widthFactor{}; ///< instead of the style's
    std::optional<Angle> oblique{};      ///< instead of the style's
    std::optional<AttributeDefinition> attribute{};
    /// Parts with a format of their own: in order, apart, never plain. Only
    /// setRuns() and setContent() keep them so.
    std::vector<TextRun> runs{};
    std::vector<ParagraphFormat> paragraphs{}; ///< in order; the missing last ones are plain
    double columnWidth{0.0};   ///< lines are broken between words to fit it; 0: only at '\n'
    double spacingFactor{1.0}; ///< times the usual distance between lines
    Annotation annotation{};

    [[nodiscard]] double shownWidthFactor() const noexcept;
    [[nodiscard]] Angle shownOblique() const noexcept;
    /// Set the text's own value, or none when the style already has it.
    void setWidthFactor(double factor) noexcept;
    void setOblique(Angle angle) noexcept;

    /// Puts the runs in order, joins equal neighbours (but not fields) and drops what is plain
    /// or outside the content.
    void setRuns(std::vector<TextRun> newRuns);
    [[nodiscard]] ParagraphFormat paragraph(std::size_t index) const;
    /// Drops the plain ones at the end and those without a paragraph.
    void setParagraphs(std::vector<ParagraphFormat> formats);
    /// A height of all letters goes to the text itself, like the width factor and
    /// the slant most of them have when every letter has its own.
    void adoptCommonFormat();
    /// Other words; the formats stay with the letters that stay. A field whose
    /// letters change is a field no more.
    void setContent(std::string newContent);
    /// Writes in every field the letters given for it, unless none are given.
    /// True when any was changed.
    bool writeFields(const std::function<std::optional<std::string>(const TextField&)>& lettersOf);

    /// The lines as shown, wrapped to the column width.
    [[nodiscard]] std::vector<std::string_view> lines() const;
    /// The same with places and formats.
    [[nodiscard]] std::vector<TextLine> layout() const;
    /// Distance between baselines of lines in the height of the text.
    [[nodiscard]] double lineSpacing() const noexcept;
    /// Width of a line without formats of its own.
    [[nodiscard]] double lineWidth(std::string_view line) const noexcept;
    /// Left end of the baseline of line `index` (one of lines()).
    [[nodiscard]] Vec2 lineOrigin(std::size_t index) const;

    /// Text frame, counter-clockwise from the lower left corner.
    [[nodiscard]] std::array<Vec2, 4> corners() const;
    [[nodiscard]] Vec2 frameCenter() const;

    [[nodiscard]] BoundingBox boundingBox() const;
    /// `point` itself when it is inside the frame: text is picked by its area.
    [[nodiscard]] Vec2 closestPoint(const Vec2& point) const;
    [[nodiscard]] double distanceToPoint(const Vec2& point) const;
};

/// The fonts whose widths are built in, "Arial" first. Any other font is set in
/// the widths of Arial.
[[nodiscard]] std::span<const std::string_view> measuredFonts() noexcept;

/// Width of a UTF-8 line set in `font` with capital letters 1.0 high.
[[nodiscard]] double textAdvance(std::string_view line, std::string_view font = "Arial", bool bold = false) noexcept;

/// The direction of a line of text along `angle` that is read from below or
/// from the left: `angle` or its opposite, in (-90°, 90°].
[[nodiscard]] Angle readableAngle(Angle angle) noexcept;

/// Breaks lines between words so none is wider than `width` (a single longer
/// word stays whole). `width` <= 0 changes nothing.
[[nodiscard]] std::string wrapText(
    std::string_view content, double height, double width, std::string_view font = "Arial"
);

} // namespace pongocad::core::geometry
