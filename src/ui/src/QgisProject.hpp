#pragma once

#include <pongocad/core/model/MapContents.hpp>

#include <QString>
#include <QStringList>

#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace pongocad::ui {

/// A layer of a QGIS project that is a file of a map the program reads, or a service.
struct QgisLayer {
    QString name{};
    QString file{};
    std::string table{};  ///< of a GeoPackage; empty: the first one
    std::string system{}; ///< told in the project, as in FeatureSet
    std::optional<core::geometry::Rgb> color{};
    bool visible{true};
    core::model::MapLayer::Source source{core::model::MapLayer::Source::File}; ///< of others `file` is the address
    std::string style{};
};

struct QgisProject {
    std::vector<QgisLayer> layers{}; ///< the first one is on top
    std::string system{};            ///< of the project
    QStringList leftOut{};           ///< names of layers that cannot be read: images, other services, databases
};

/// Whether it is a project of QGIS, by its name.
[[nodiscard]] bool isQgisProject(const QString& file);
[[nodiscard]] std::expected<QgisProject, QString> readQgisProject(const QString& file);

} // namespace pongocad::ui
