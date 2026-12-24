#include <microcad/ui/Transmit.hpp>

#include <microcad/core/commands/Images.hpp>
#include <microcad/core/model/References.hpp>
#include <microcad/io/dxf/ReferencePath.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/Plot.hpp>

#include "Translated.hpp"
#include "ZipFile.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <algorithm>
#include <utility>

namespace microcad::ui {

namespace {

namespace model = core::model;

/// Of an attached drawing: the one that is read in place of a .dwg.
QString readFrom(const std::string& file) {
    return toQString(io::dxf::readableDrawing(toPath(QString::fromStdString(file))));
}

bool isSameFile(const QString& one, const QString& other) {
    return QFileInfo{one}.absoluteFilePath().compare(QFileInfo{other}.absoluteFilePath(), Qt::CaseInsensitive) == 0;
}

class Collector {
public:
    explicit Collector(const QString& drawingName)
        : taken_{drawingName + QStringLiteral(".mcad"), drawingName + QStringLiteral(".dxf"), drawingName + QStringLiteral(".pdf")} {}

    void add(const model::Document& document) {
        for (const auto& block : document.blocks()) {
            if (model::isReference(*block)) {
                addDrawing(readFrom(block->traits.file));
            }
        }
        for (const auto& image : core::commands::imageFiles(document)) {
            addFile(QString::fromStdString(image.file), TransmitFile::Kind::Image);
        }
    }

    [[nodiscard]] std::vector<TransmitFile> take() { return std::move(files_); }

private:
    /// False when the file is already there.
    bool addFile(const QString& path, TransmitFile::Kind kind) {
        if (std::ranges::any_of(files_, [&](const TransmitFile& file) { return isSameFile(file.source, path); })) {
            return false;
        }
        const QFileInfo info{path};
        TransmitFile file{.source = path, .name = info.fileName(), .kind = kind, .size = info.size(), .missing = !info.isFile()};
        for (int next = 2; taken_.contains(file.name, Qt::CaseInsensitive); ++next) {
            file.name = QStringLiteral("%1 (%2).%3").arg(info.completeBaseName()).arg(next).arg(info.suffix());
        }
        taken_ << file.name;
        files_.push_back(std::move(file));
        return true;
    }

    void addDrawing(const QString& path) {
        if (!addFile(path, TransmitFile::Kind::Drawing) || files_.back().missing) {
            return;
        }
        const auto index = files_.size() - 1;
        auto loaded = loadDrawing(toPath(path));
        if (!loaded) {
            return; // it goes as it is
        }
        add(loaded->document);
        if (formatForPath(toPath(path)) == FileFormat::Native) {
            files_[index].drawing = std::move(loaded->document);
        }
    }

    QStringList taken_;
    std::vector<TransmitFile> files_{};
};

/// The drawing pointing at the files in the package by their bare names.
/// The missing ones too, so that no paths of the sender go out.
model::Document pointedAtPackage(model::Document document, const std::vector<TransmitFile>& files) {
    const auto nameOf = [&](const QString& path) -> std::optional<std::string> {
        const auto file = std::ranges::find_if(files, [&](const TransmitFile& one) { return isSameFile(one.source, path); });
        return file == files.end() ? std::nullopt : std::optional{file->name.toStdString()};
    };
    const auto blocks = document.blocks(); // it changes below
    for (const auto& block : blocks) {
        if (!model::isReference(*block)) {
            continue;
        }
        if (const auto name = nameOf(readFrom(block->traits.file))) {
            model::putMissingReference(document, block->name, *name); // files keep only the path
        }
    }
    for (const auto& image : core::commands::imageFiles(document)) {
        if (const auto name = nameOf(QString::fromStdString(image.file))) {
            if (const auto change = core::commands::renameImageFile(document, image.file, *name)) {
                change->execute(document);
            }
        }
    }
    return document;
}

class Package {
public:
    /// Through a file, as that is what the writers make.
    template <typename Write>
    std::expected<void, QString> add(const QString& name, Write write) {
        const QString path = folder_.filePath(name);
        if (auto written = write(path); !written) {
            return written;
        }
        return copy(path, name);
    }
    std::expected<void, QString> copy(const QString& path, const QString& name) {
        QFile file{path};
        if (!file.open(QIODevice::ReadOnly)) {
            return std::unexpected{tl("The file %1 cannot be read.").arg(QDir::toNativeSeparators(path))};
        }
        entries_.push_back({name, file.readAll()});
        return {};
    }
    [[nodiscard]] const std::vector<ZipEntry>& entries() const noexcept { return entries_; }

private:
    QTemporaryDir folder_{};
    std::vector<ZipEntry> entries_{};
};

} // namespace

std::vector<TransmitFile> filesToTransmit(const model::Document& document, const QString& drawingName) {
    Collector collector{drawingName};
    collector.add(document);
    return collector.take();
}

std::expected<void, QString> writeTransmitPackage(
    const QString& path, const model::Document& document, const QString& drawingName, const std::vector<TransmitFile>& files,
    const TransmitExtras& extras
) {
    Package package;
    const auto save = [](const model::Document& drawing) {
        return [&drawing](const QString& file) { return saveDrawing(drawing, toPath(file)); };
    };
    const auto moved = pointedAtPackage(document, files);
    auto done = package.add(drawingName + QStringLiteral(".mcad"), save(moved));
    for (const auto& file : files) {
        if (!done || file.missing) {
            continue;
        }
        if (file.drawing) {
            const auto its = pointedAtPackage(*file.drawing, files);
            done = package.add(file.name, save(its));
        } else {
            done = package.copy(file.source, file.name);
        }
    }
    if (done && extras.dxf) {
        // It has the attached drawings inside, with their images.
        const auto whole = pointedAtPackage(model::withOwnReferences(document).value_or(document), files);
        done = package.add(drawingName + QStringLiteral(".dxf"), save(whole));
    }
    if (done && extras.pdf) {
        std::vector<PlotPage> pages;
        for (const auto& layout : document.layouts()) {
            pages.push_back({layout, std::nullopt});
        }
        done = package.add(drawingName + QStringLiteral(".pdf"), [&](const QString& file) { return writePdf(file, document, pages); });
    }
    return done ? writeZip(path, package.entries()) : done;
}

} // namespace microcad::ui
