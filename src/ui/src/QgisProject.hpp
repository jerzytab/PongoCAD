#pragma once

#include <pongocad/core/geometry/Rgb.hpp>

#include <QString>
#include <QStringList>

#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::ui {

/// A layer of a QGIS project that is a file of a map the program reads.
struct QgisLayer {
    QString name{};
    QString file{};
    std::string table{};  ///< of a GeoPackage; empty: the first one
    std::string system{}; ///< told in the project, as in FeatureSet
    std::optional<core::geometry::Rgb> color{};
    bool visible{true};
};

struct QgisProject {
    std::vector<QgisLayer> layers{}; ///< the first one is on top
    std::string system{};            ///< of the project
    QStringList leftOut{};           ///< names of layers that cannot be read: images, services, databases
};

/// Whether it is a project of QGIS, by its name.
[[nodiscard]] bool isQgisProject(const QString& file);
[[nodiscard]] std::expected<QgisProject, QString> readQgisProject(const QString& file);

} // namespace pongocad::ui
