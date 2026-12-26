#pragma once

#include <pongocad/core/model/Document.hpp>

#include <QString>
#include <QStringList>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::ui {

[[nodiscard]] QString tl(const char* polish); // src/Translated.hpp

/// Whether a style dialog may rename and remove the styles of the drawing. In
/// the block editor it may not: only a part of the drawing is there.
enum class StyleNames { Editable, Locked };

/// A copy of a style table being edited in a dialog. The current style is the
/// one shown. Remembers which name each style has in the drawing.
template <typename Table>
class StyleTableEdit {
public:
    using Style = typename decltype(Table::styles)::value_type;

    /// `fixedName`: a style every drawing has.
    StyleTableEdit(
        Table table, const std::function<bool(const std::string&)>& isUsed, StyleNames names, QString fixedName = {}
    )
        : table_{std::move(table)}
        , names_{names}
        , fixedName_{std::move(fixedName)} {
        for (const auto& style : table_.styles) {
            origins_.push_back({style.name, isUsed(style.name)});
        }
        firstShown_ = shown().name;
    }

    [[nodiscard]] const Table& table() const noexcept { return table_; }
    [[nodiscard]] Style& shown() { return table_.styles[table_.current]; }
    void show(std::size_t index) { table_.current = index; }

    [[nodiscard]] QStringList names() const {
        QStringList out;
        for (const auto& style : table_.styles) {
            out.append(QString::fromStdString(style.name));
        }
        return out;
    }

    /// A copy of the style shown, which becomes the one shown. False when the
    /// name is empty or taken.
    bool add(const QString& name) {
        const QString trimmed = name.trimmed();
        if (!isFree(trimmed, table_.styles.size())) {
            return false;
        }
        auto copy = shown();
        copy.name = trimmed.toStdString();
        table_.styles.push_back(std::move(copy));
        origins_.emplace_back();
        table_.current = table_.styles.size() - 1;
        return true;
    }

    bool rename(const QString& name) {
        const QString trimmed = name.trimmed();
        if (!whyNotRename().isEmpty() || !isFree(trimmed, table_.current)) {
            return false;
        }
        shown().name = trimmed.toStdString();
        return true;
    }

    /// Shows the style that was current in the drawing, if it is still there.
    bool remove() {
        if (!whyNotRemove().isEmpty()) {
            return false;
        }
        const auto at = static_cast<std::ptrdiff_t>(table_.current);
        table_.styles.erase(table_.styles.begin() + at);
        origins_.erase(origins_.begin() + at);
        const auto first = std::ranges::find(origins_, firstShown_, &Origin::name);
        table_.current = first != origins_.end() ? static_cast<std::size_t>(first - origins_.begin()) : 0;
        return true;
    }

    /// Empty when the style shown may be renamed.
    [[nodiscard]] QString whyNotRename() const {
        const auto& origin = origins_[table_.current];
        if (names_ == StyleNames::Locked && !origin.name.empty()) {
            return tl("Close the block editor first");
        }
        if (!fixedName_.isEmpty() && same(origin.name, fixedName_)) {
            return tl("Style “%1” is in every drawing").arg(fixedName_);
        }
        return {};
    }

    [[nodiscard]] QString whyNotRemove() const {
        if (auto reason = whyNotRename(); !reason.isEmpty()) {
            return reason;
        }
        if (table_.styles.size() == 1) {
            return tl("This is the only style in the drawing");
        }
        if (origins_[table_.current].used) {
            return tl("This style is used in the drawing, in a block or in another style");
        }
        return {};
    }

    /// Styles of the drawing that got another name.
    [[nodiscard]] core::model::StyleRenames renames() const {
        core::model::StyleRenames out;
        for (std::size_t i = 0; i < origins_.size(); ++i) {
            if (!origins_[i].name.empty() && origins_[i].name != table_.styles[i].name) {
                out.emplace_back(origins_[i].name, table_.styles[i].name);
            }
        }
        return out;
    }

private:
    struct Origin {
        std::string name{}; ///< in the drawing; empty for a new style
        bool used{false};
    };

    [[nodiscard]] static bool same(const std::string& a, const QString& b) {
        return QString::fromStdString(a).compare(b, Qt::CaseInsensitive) == 0;
    }
    [[nodiscard]] bool isFree(const QString& name, std::size_t except) const {
        for (std::size_t i = 0; i < table_.styles.size(); ++i) {
            if (i != except && same(table_.styles[i].name, name)) {
                return false;
            }
        }
        return !name.isEmpty();
    }

    Table table_;
    StyleNames names_;
    QString fixedName_;
    std::vector<Origin> origins_;
    std::string firstShown_;
};

} // namespace pongocad::ui
