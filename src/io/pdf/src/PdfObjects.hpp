#pragma once

// What a PDF file is built of: numbers, names, lists, dictionaries and
// streams. The table of places in the file is not used: all objects are looked
// for from the beginning, which reads files with a damaged table as well.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace pongocad::io::pdf {

struct Name {
    std::string text;
};
struct Text {
    std::string bytes;
};
/// A word that is no value: an operator, or a bracket without its pair.
struct Keyword {
    std::string text;
};
/// Another object of the file.
struct Ref {
    int number{0};
};

struct Entry;

struct Value {
    using List = std::vector<Value>;
    using Dictionary = std::vector<Entry>;

    std::variant<std::monostate, bool, double, Name, Text, Keyword, Ref, List, Dictionary> data;

    template <typename T>
    [[nodiscard]] const T* as() const noexcept { return std::get_if<T>(&data); }
    [[nodiscard]] double number(double otherwise = 0.0) const noexcept;
    [[nodiscard]] int integer(int otherwise = 0) const noexcept;
    [[nodiscard]] bool isName(std::string_view name) const noexcept;
    /// Of a dictionary, as it is written; empty when there is none.
    [[nodiscard]] const Value& at(std::string_view key) const noexcept;
};

struct Entry {
    std::string key;
    Value value;
};

/// Reads values one after another.
class Lexer {
public:
    explicit Lexer(std::string_view text, std::size_t from = 0) noexcept : text_{text}, at_{from} {}

    /// Nothing at the end.
    [[nodiscard]] std::optional<Value> next() { return read(0); }
    [[nodiscard]] std::size_t position() const noexcept { return at_; }
    void moveTo(std::size_t position) noexcept { at_ = position; }

private:
    std::optional<Value> read(int depth);
    void skipSpace();
    Value::List readUntil(std::string_view end, int depth);
    std::string readName();
    std::string readText();
    std::string readHex();

    std::string_view text_;
    std::size_t at_;
};

struct PdfObject {
    Value value;
    std::string_view packed; ///< of a stream
};

class PdfFile {
public:
    /// `content` has to outlive the file.
    explicit PdfFile(std::string_view content);

    /// The dictionary that everything is found from; empty when this is no PDF or it is encrypted.
    [[nodiscard]] const Value& catalog() const noexcept { return catalog_; }
    /// What the value stands for, when it is another object.
    [[nodiscard]] const Value& follow(const Value& value) const noexcept;
    [[nodiscard]] const Value& get(const Value& dictionary, std::string_view key) const noexcept { return follow(dictionary.at(key)); }
    [[nodiscard]] const PdfObject* object(const Value& ref) const noexcept;
    /// The content of a stream. All of them together may only take so much memory.
    [[nodiscard]] std::string unpacked(const PdfObject& stream);

private:
    void findObjects();
    std::size_t readObject(int number, std::size_t from);
    void readPackedObjects(const PdfObject& stream);
    void findCatalog();
    std::string unpackedBy(const Value& filter, const Value& how, std::string_view data) const;

    std::string_view content_;
    std::unordered_map<int, PdfObject> objects_;
    Value lastTable_; ///< of newer files, instead of a "trailer"
    Value catalog_;
    std::size_t left_;
};

} // namespace pongocad::io::pdf
