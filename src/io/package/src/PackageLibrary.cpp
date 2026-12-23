#include <microcad/io/package/PackageLibrary.hpp>

#include "Said.hpp"

#include <QFile>
#include <QString>

#include <algorithm>
#include <system_error>
#include <utility>

namespace microcad::io::package {

namespace fs = std::filesystem;

namespace {

QString shown(const fs::path& path) {
    return QString::fromStdU16String(path.u16string());
}

std::unexpected<PackageError> fail(const QString& message) {
    return std::unexpected{PackageError{message.toStdString()}};
}

fs::path utf8Path(std::string_view name) {
    return fs::path{QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size())).toStdU16String()};
}

} // namespace

PackageLibrary::PackageLibrary(fs::path folder) : folder_{std::move(folder)} {}

fs::path PackageLibrary::fileOf(std::string_view id) const {
    return folder_ / (std::string{id} + std::string{kFileExtension});
}

fs::path PackageLibrary::scriptFolderOf(std::string_view id) const {
    return folder_ / (std::string{id} + ".scripts");
}

std::vector<std::string> PackageLibrary::load() {
    packages_.clear();
    std::vector<std::string> troubles;
    std::error_code error;
    for (const auto& file : fs::directory_iterator{folder_, error}) {
        if (file.path().extension() != kFileExtension) {
            continue;
        }
        auto package = loadFile(file.path());
        const auto name = shown(file.path().filename()).toStdString();
        if (!package) {
            troubles.push_back(name + ": " + package.error().message);
        } else if (fileOf(package->id).filename() != file.path().filename()) {
            troubles.push_back(core::text::shown("%1: the file name does not match the identifier of the package.", name));
        } else {
            put(std::move(*package));
        }
    }
    return troubles;
}

std::shared_ptr<const Package> PackageLibrary::find(std::string_view id) const noexcept {
    const auto found = std::ranges::find(packages_, id, [](const auto& package) -> const std::string& { return package->id; });
    return found != packages_.end() ? *found : nullptr;
}

void PackageLibrary::put(Package package) {
    std::erase_if(packages_, [&](const auto& other) { return other->id == package.id; });
    packages_.push_back(std::make_shared<const Package>(std::move(package)));
    std::ranges::sort(packages_, [](const auto& a, const auto& b) {
        return QString::localeAwareCompare(QString::fromStdString(a->name), QString::fromStdString(b->name)) < 0;
    });
}

std::expected<void, PackageError> PackageLibrary::install(Package package) {
    if (!isValidId(package.id)) {
        return fail(said("The package has a wrong identifier."));
    }
    std::error_code error;
    fs::create_directories(folder_, error);
    if (auto saved = saveFile(package, fileOf(package.id)); !saved) {
        return saved;
    }
    const auto scripts = scriptFolderOf(package.id);
    fs::remove_all(scripts, error); // those of the version before
    put(package);
    if (package.scripts.empty()) {
        return {};
    }
    fs::create_directories(scripts, error);
    for (const auto& script : package.scripts) {
        QFile file{shown(scripts / utf8Path(script.name))};
        if (!file.open(QIODevice::WriteOnly) || file.write(script.text.data(), static_cast<qint64>(script.text.size())) < 0) {
            return fail(said("A script of the package cannot be saved: %1").arg(file.errorString()));
        }
    }
    return {};
}

std::expected<void, PackageError> PackageLibrary::remove(std::string_view id) {
    const auto package = find(id);
    if (!package) {
        return fail(said("There is no such package."));
    }
    std::error_code error;
    fs::remove(fileOf(package->id), error);
    if (error) {
        return fail(said("The package file cannot be deleted."));
    }
    fs::remove_all(scriptFolderOf(package->id), error);
    std::erase(packages_, package);
    return {};
}

std::vector<fs::path> PackageLibrary::scriptFiles(std::string_view id) const {
    std::vector<fs::path> out;
    if (const auto package = find(id)) {
        for (const auto& script : package->scripts) {
            out.push_back(scriptFolderOf(package->id) / utf8Path(script.name));
        }
    }
    return out;
}

} // namespace microcad::io::package
