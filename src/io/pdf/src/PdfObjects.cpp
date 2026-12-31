#include "PdfObjects.hpp"

#include <pongocad/io/pdf/Inflate.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace pongocad::io::pdf {

namespace {

constexpr std::size_t kMostUnpacked = 512'000'000;
constexpr int kDeepest = 64;
constexpr double kLargest = 1e9;
constexpr auto kNone = std::string_view::npos;

const Value kEmpty{};

bool isSpace(char c) noexcept {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0';
}

bool isDigit(char c) noexcept {
    return c >= '0' && c <= '9';
}

bool isDelimiter(char c) noexcept {
    return std::string_view{"()<>[]{}/%"}.contains(c);
}

int hexDigit(char c) noexcept {
    return isDigit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

std::optional<double> toNumber(std::string_view word) {
    if (word.starts_with('+')) {
        word.remove_prefix(1);
    }
    const auto digits = word.substr(word.starts_with('-') ? 1 : 0);
    if (digits.empty() || !(isDigit(digits[0]) || digits[0] == '.')) { // "inf" is a word
        return std::nullopt;
    }
    double out = 0.0;
    const auto read = std::from_chars(word.data(), word.data() + word.size(), out, std::chars_format::fixed);
    if (read.ec != std::errc{}) {
        return digits == "." ? std::optional{0.0} : std::nullopt;
    }
    return std::clamp(out, -kLargest, kLargest);
}

std::string fromAscii85(std::string_view data) {
    std::string out;
    std::uint32_t word = 0;
    int have = 0;
    const auto flush = [&](int bytes) {
        for (int i = 0; i < bytes; ++i) {
            out += static_cast<char>((word >> (24 - 8 * i)) & 0xFFU);
        }
        word = 0;
        have = 0;
    };
    for (const char c : data) {
        if (c == '~') {
            break;
        }
        if (c == 'z' && have == 0) {
            flush(4);
        } else if (c >= '!' && c <= 'u') {
            word = word * 85U + static_cast<std::uint32_t>(c - '!');
            if (++have == 5) {
                flush(4);
            }
        }
    }
    if (have > 1) {
        const int bytes = have - 1;
        for (; have < 5; ++have) {
            word = word * 85U + 84U;
        }
        flush(bytes);
    }
    return out;
}

std::string fromHex(std::string_view data) {
    std::string out;
    int high = -1;
    for (const char c : data) {
        const int digit = hexDigit(c);
        if (c == '>') {
            break;
        }
        if (digit < 0) {
            continue;
        }
        if (high < 0) {
            high = digit;
        } else {
            out += static_cast<char>(high * 16 + digit);
            high = -1;
        }
    }
    if (high >= 0) {
        out += static_cast<char>(high * 16);
    }
    return out;
}

int paeth(int left, int up, int corner) noexcept {
    const int guess = left + up - corner;
    const int toLeft = std::abs(guess - left);
    const int toUp = std::abs(guess - up);
    const int toCorner = std::abs(guess - corner);
    return toLeft <= toUp && toLeft <= toCorner ? left : toUp <= toCorner ? up : corner;
}

/// Rows stored as differences, as in PNG files. Tables of objects are.
std::string withoutPredictor(std::string data, const Value& how) {
    constexpr int kFirstOfPng = 10;
    if (how.at("Predictor").integer(1) < kFirstOfPng) {
        return data;
    }
    const auto bounded = [&](std::string_view key, int otherwise, int most) {
        return static_cast<std::size_t>(std::clamp(how.at(key).integer(otherwise), 1, most));
    };
    const std::size_t bits = bounded("Colors", 1, 32) * bounded("BitsPerComponent", 8, 16);
    const std::size_t step = std::max<std::size_t>(1, bits / 8);
    const std::size_t row = (bits * bounded("Columns", 1, 1'000'000) + 7) / 8;
    std::string out;
    out.reserve(data.size());
    for (std::size_t from = 0; from + 1 < data.size(); from += row + 1) {
        const char kind = data[from];
        const auto length = std::min(row, data.size() - from - 1);
        const auto start = out.size();
        const auto byte = [&](bool has, std::size_t back) { return has ? static_cast<int>(static_cast<unsigned char>(out[out.size() - back])) : 0; };
        for (std::size_t i = 0; i < length; ++i) {
            const int left = byte(i >= step, step);
            const int up = byte(start >= row, row);
            const int corner = byte(i >= step && start >= row, row + step);
            const int added = kind == 1 ? left : kind == 2 ? up : kind == 3 ? (left + up) / 2 : kind == 4 ? paeth(left, up, corner) : 0;
            out += static_cast<char>(static_cast<unsigned char>(data[from + 1 + i]) + added);
        }
    }
    return out;
}

} // namespace

double Value::number(double otherwise) const noexcept {
    const auto* value = as<double>();
    return value != nullptr ? *value : otherwise;
}

int Value::integer(int otherwise) const noexcept {
    return static_cast<int>(number(otherwise)); // numbers are at most kLargest
}

bool Value::isName(std::string_view name) const noexcept {
    const auto* own = as<Name>();
    return own != nullptr && own->text == name;
}

const Value& Value::at(std::string_view key) const noexcept {
    if (const auto* entries = as<Dictionary>()) {
        const auto found = std::ranges::find(*entries, key, &Entry::key);
        if (found != entries->end()) {
            return found->value;
        }
    }
    return kEmpty;
}

void Lexer::skipSpace() {
    while (at_ < text_.size()) {
        if (text_[at_] == '%') {
            at_ = std::min(text_.find_first_of("\r\n", at_), text_.size());
        } else if (isSpace(text_[at_])) {
            ++at_;
        } else {
            return;
        }
    }
}

std::optional<Value> Lexer::read(int depth) {
    skipSpace();
    if (at_ >= text_.size()) {
        return std::nullopt;
    }
    const char first = text_[at_];
    const bool twice = at_ + 1 < text_.size() && text_[at_ + 1] == first;
    if (first == '/') {
        ++at_;
        return Value{Name{readName()}};
    }
    if (first == '(') {
        ++at_;
        return Value{Text{readText()}};
    }
    if (first == '<' && !twice) {
        ++at_;
        return Value{Text{readHex()}};
    }
    if (depth < kDeepest && first == '[') {
        ++at_;
        return Value{readUntil("]", depth + 1)};
    }
    if (depth < kDeepest && first == '<') {
        at_ += 2;
        auto items = readUntil(">>", depth + 1);
        Value::Dictionary out;
        for (std::size_t i = 0; i + 1 < items.size(); i += 2) {
            if (const auto* key = items[i].as<Name>()) {
                out.push_back({key->text, std::move(items[i + 1])});
            }
        }
        return Value{std::move(out)};
    }
    if (isDelimiter(first)) {
        const std::size_t length = twice && (first == '>' || first == '<') ? 2 : 1;
        at_ += length;
        return Value{Keyword{std::string{text_.substr(at_ - length, length)}}};
    }
    const auto start = at_;
    while (at_ < text_.size() && !isSpace(text_[at_]) && !isDelimiter(text_[at_])) {
        ++at_;
    }
    const auto word = text_.substr(start, at_ - start);
    if (const auto number = toNumber(word)) {
        return Value{*number};
    }
    if (word == "true" || word == "false") {
        return Value{word == "true"};
    }
    return word == "null" ? Value{} : Value{Keyword{std::string{word}}};
}

Value::List Lexer::readUntil(std::string_view end, int depth) {
    Value::List out;
    while (auto value = read(depth)) {
        if (const auto* word = value->as<Keyword>()) {
            if (word->text == end) {
                break;
            }
            if (word->text == "endobj" || word->text == "stream") { // the bracket is missing
                break;
            }
            if (word->text == "R" && out.size() >= 2) {
                const int number = out[out.size() - 2].integer();
                out.resize(out.size() - 2);
                out.push_back(Value{Ref{number}});
            }
            continue;
        }
        out.push_back(std::move(*value));
    }
    return out;
}

std::string Lexer::readName() {
    std::string out;
    while (at_ < text_.size() && !isSpace(text_[at_]) && !isDelimiter(text_[at_])) {
        if (text_[at_] == '#' && at_ + 2 < text_.size() && hexDigit(text_[at_ + 1]) >= 0 && hexDigit(text_[at_ + 2]) >= 0) {
            out += static_cast<char>(hexDigit(text_[at_ + 1]) * 16 + hexDigit(text_[at_ + 2]));
            at_ += 3;
        } else {
            out += text_[at_++];
        }
    }
    return out;
}

/// Only where it ends matters: no text of a page is used.
std::string Lexer::readText() {
    std::string out;
    for (int open = 1; at_ < text_.size(); ++at_) {
        const char c = text_[at_];
        if (c == '\\') {
            ++at_;
            continue;
        }
        open += c == '(' ? 1 : c == ')' ? -1 : 0;
        if (open == 0) {
            ++at_;
            break;
        }
        out += c;
    }
    at_ = std::min(at_, text_.size());
    return out;
}

std::string Lexer::readHex() {
    const auto end = std::min(text_.find('>', at_), text_.size());
    auto out = fromHex(text_.substr(at_, end - at_));
    at_ = std::min(end + 1, text_.size());
    return out;
}

PdfFile::PdfFile(std::string_view content) : content_{content}, left_{kMostUnpacked} {
    // Some programs write a few bytes of their own first.
    constexpr std::size_t kBefore = 1024;
    if (content_.substr(0, kBefore).contains("%PDF-")) {
        findObjects();
        findCatalog();
    }
}

void PdfFile::findObjects() {
    for (std::size_t at = 0; (at = content_.find("obj", at)) != kNone;) {
        // Backwards over "12 0 ".
        std::size_t from = at;
        const auto back = [&](auto is) {
            const auto end = from;
            while (from > 0 && is(content_[from - 1])) {
                --from;
            }
            return end - from;
        };
        back(isSpace);
        const bool hasBoth = back(isDigit) > 0 && back(isSpace) > 0;
        const auto end = from;
        const auto digits = hasBoth ? back(isDigit) : 0;
        int number = 0;
        at += 3;
        if (digits > 0 && std::from_chars(content_.data() + from, content_.data() + end, number).ec == std::errc{}) {
            at = readObject(number, at);
        }
    }
}

/// Gives where to look for the next one.
std::size_t PdfFile::readObject(int number, std::size_t from) {
    Lexer lexer{content_, from};
    auto value = lexer.next();
    if (!value) {
        return content_.size();
    }
    if (const auto* word = value->as<Keyword>()) {
        return word->text == "endobj" ? lexer.position() : from;
    }
    PdfObject read{std::move(*value), {}};
    auto end = lexer.position();
    const auto after = read.value.as<Value::Dictionary>() != nullptr ? lexer.next() : std::nullopt;
    if (const auto* word = after ? after->as<Keyword>() : nullptr; word != nullptr && word->text == "stream") {
        auto start = lexer.position();
        start += content_.substr(start).starts_with("\r\n") ? 2U : 1U;
        start = std::min(start, content_.size());
        // The length may be told by an object further on, or be wrong.
        const auto told = static_cast<std::size_t>(std::max(0, read.value.at("Length").integer()));
        const bool right = told > 0 && start + told < content_.size() && content_.substr(start + told, 12).contains("endst");
        end = right ? start + told : std::min(content_.find("endstream", start), content_.size());
        read.packed = content_.substr(start, end - start);
        if (read.value.at("Type").isName("ObjStm")) {
            readPackedObjects(read);
        } else if (read.value.at("Type").isName("XRef") && read.value.at("Root").as<Ref>() != nullptr) {
            lastTable_ = read.value;
        }
    }
    objects_.insert_or_assign(number, std::move(read)); // later ones replace those before
    return end;
}

void PdfFile::readPackedObjects(const PdfObject& stream) {
    const auto content = unpacked(stream);
    const auto first = static_cast<std::size_t>(std::max(0, stream.value.at("First").integer()));
    Lexer table{std::string_view{content}.substr(0, first)};
    while (true) {
        const auto number = table.next();
        const auto offset = table.next();
        if (!number || !offset || number->as<double>() == nullptr || offset->number(-1.0) < 0.0) {
            return;
        }
        Lexer lexer{content, first + static_cast<std::size_t>(offset->integer())};
        if (auto value = lexer.next(); value && value->as<Keyword>() == nullptr) {
            objects_.insert_or_assign(number->integer(), PdfObject{std::move(*value), {}});
        }
    }
}

void PdfFile::findCatalog() {
    auto table = lastTable_;
    if (const auto trailer = content_.rfind("trailer"); trailer != kNone) {
        if (auto value = Lexer{content_, trailer + 7}.next(); value && value->at("Root").as<Ref>() != nullptr) {
            table = std::move(*value);
        }
    }
    if (table.at("Encrypt").as<std::monostate>() == nullptr) {
        return;
    }
    catalog_ = get(table, "Root");
    if (get(catalog_, "Pages").as<Value::Dictionary>() != nullptr) {
        return;
    }
    catalog_ = {};
    for (const auto& [number, object] : objects_) {
        if (object.value.at("Type").isName("Catalog")) {
            catalog_ = object.value;
        }
    }
}

const PdfObject* PdfFile::object(const Value& ref) const noexcept {
    const auto* number = ref.as<Ref>();
    const auto found = number != nullptr ? objects_.find(number->number) : objects_.end();
    return found != objects_.end() ? &found->second : nullptr;
}

const Value& PdfFile::follow(const Value& value) const noexcept {
    constexpr int kMostSteps = 8;
    const Value* out = &value;
    for (int i = 0; i < kMostSteps && out->as<Ref>() != nullptr; ++i) {
        const auto* found = object(*out);
        out = found != nullptr ? &found->value : &kEmpty;
    }
    return out->as<Ref>() == nullptr ? *out : kEmpty;
}

std::string PdfFile::unpackedBy(const Value& filter, const Value& how, std::string_view data) const {
    if (filter.isName("FlateDecode") || filter.isName("Fl")) {
        return withoutPredictor(inflated(data, left_), how);
    }
    if (filter.isName("ASCII85Decode") || filter.isName("A85")) {
        return fromAscii85(data);
    }
    if (filter.isName("ASCIIHexDecode") || filter.isName("AHx")) {
        return fromHex(data);
    }
    return {}; // those of pictures, and old ones nobody writes any more
}

std::string PdfFile::unpacked(const PdfObject& stream) {
    const auto& filter = get(stream.value, "Filter");
    const auto& how = get(stream.value, "DecodeParms");
    std::string out;
    if (const auto* filters = filter.as<Value::List>()) {
        constexpr std::size_t kMostFilters = 4;
        const auto* ways = how.as<Value::List>();
        out = stream.packed.substr(0, left_);
        for (std::size_t i = 0; i < std::min(filters->size(), kMostFilters); ++i) {
            out = unpackedBy(follow((*filters)[i]), ways != nullptr && i < ways->size() ? follow((*ways)[i]) : kEmpty, out);
        }
    } else if (filter.as<Name>() != nullptr) {
        out = unpackedBy(filter, how, stream.packed);
    } else {
        out = stream.packed.substr(0, left_);
    }
    left_ -= std::min(left_, out.size());
    return out;
}

} // namespace pongocad::io::pdf
