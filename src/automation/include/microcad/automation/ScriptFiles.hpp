#pragma once

#include <microcad/core/model/Document.hpp>

#include <QString>

#include <expected>
#include <functional>
#include <optional>
#include <span>

namespace microcad::automation {

/// What a script needs of the program around it to work on files. Errors are
/// messages for the author of the script.
struct ScriptFiles {
    struct Opened {
        core::model::Document document;
        int skipped{0}; ///< objects of the file MicroCAD cannot keep
    };
    struct Page {
        core::model::Layout sheet{}; ///< its objects are printed, unless `model`
        bool model{false};           ///< the whole model on that sheet
        std::optional<double> scale{}; ///< of the model; as large as fits without it
    };

    std::function<std::expected<Opened, QString>(const QString& path)> open{};
    std::function<std::expected<void, QString>(const core::model::Document&, const QString& path)> save{};
    std::function<std::expected<void, QString>(const core::model::Document&, const QString& path, std::span<const Page>)> pdf{};
};

} // namespace microcad::automation
