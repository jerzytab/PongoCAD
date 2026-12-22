#pragma once

#include <microcad/io/package/Package.hpp>

#include <memory>

namespace microcad::io::package {

/// The installed packages: files in one folder, named after their ids.
class PackageLibrary {
public:
    explicit PackageLibrary(std::filesystem::path folder);

    /// Reads the folder again. Returns what could not be read and why.
    std::vector<std::string> load();

    /// By name.
    [[nodiscard]] const std::vector<std::shared_ptr<const Package>>& packages() const noexcept { return packages_; }
    [[nodiscard]] std::shared_ptr<const Package> find(std::string_view id) const noexcept;

    /// Replaces the package with that id, whatever its version.
    [[nodiscard]] std::expected<void, PackageError> install(Package package);
    [[nodiscard]] std::expected<void, PackageError> remove(std::string_view id);

    /// The scripts of an installed package as files, for the script library.
    [[nodiscard]] std::vector<std::filesystem::path> scriptFiles(std::string_view id) const;

private:
    [[nodiscard]] std::filesystem::path fileOf(std::string_view id) const;
    [[nodiscard]] std::filesystem::path scriptFolderOf(std::string_view id) const;
    void put(Package package);

    std::filesystem::path folder_;
    std::vector<std::shared_ptr<const Package>> packages_{};
};

} // namespace microcad::io::package
