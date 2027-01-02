#include <pongocad/ui/Transmit.hpp>

#include <pongocad/core/commands/Hyperlinks.hpp>
#include <pongocad/core/commands/Images.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/io/dxf/ReferencePath.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/HyperlinkTarget.hpp>
#include <pongocad/ui/MapStore.hpp>
#include <pongocad/ui/Plot.hpp>

#include "FontFiles.hpp"
#include "Translated.hpp"
#include "ZipFile.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <algorithm>
#include <iterator>
#include <tuple>
#include <utility>
#include <variant>

namespace pongocad::ui {

namespace {

namespace model = core::model;

/// Of an attached drawing: the one that is read in place of a .dwg.
QString readFrom(const std::string& file) {
    return toQString(io::dxf::readableDrawing(toPath(QString::fromStdString(file))));
}

bool isSameFile(const QString& one, const QString& other) {
    return QFileInfo{one}.absoluteFilePath().compare(QFileInfo{other}.absoluteFilePath(), Qt::CaseInsensitive) == 0;
}

QString folderOf(const QString& path) {
    return path.isEmpty() ? QString{} : QFileInfo{path}.absolutePath();
}

/// As written: pages are not files, and the places relative to `folder` are.
std::optional<HyperlinkTarget> linkedFile(const std::string& address, const QString& folder) {
    auto target = hyperlinkTarget(QString::fromStdString(address), folder);
    return target && target->kind != HyperlinkTarget::Kind::Page ? std::move(target) : std::nullopt;
}

/// The computer in "//computer/folder", empty for this one.
QString computerOf(const QString& path) {
    return path.startsWith(QLatin1String{"//"}) ? path.section(QLatin1Char{'/'}, 2, 2) : QString{};
}

class Collector {
public:
    explicit Collector(const TransmitDrawing& drawing)
        : own_{drawing.path},
          taken_{drawing.name + QStringLiteral(".pongo"), drawing.name + QStringLiteral(".dxf"), drawing.name + QStringLiteral(".pdf")} {
        add(drawing.document, std::nullopt);
        noteLinks(drawing.document, folderOf(drawing.path));
        // After all that is attached, which goes in anyway. Links of linked
        // drawings are not followed: they could lead through the whole disk.
        for (std::size_t i = 0; i < links_.size(); ++i) {
            addLinked(links_[i]);
        }
    }

    [[nodiscard]] std::vector<TransmitFile> take() { return std::move(files_); }

private:
    using Owner = std::optional<std::size_t>; ///< the linked drawing that brings it
    struct Link {
        HyperlinkTarget target;
        QString folder; ///< of the drawing with the link
    };

    void add(const model::Document& document, Owner owner) {
        for (const auto& block : document.blocks()) {
            if (model::isReference(*block)) {
                addDrawing(readFrom(block->traits.file), owner);
            }
        }
        for (const auto& image : core::commands::imageFiles(document)) {
            addFile(QString::fromStdString(image.file), TransmitFile::Kind::Image, owner);
        }
        for (const auto& note : document.notes()) {
            if (!note.picture.empty()) {
                addFile(QString::fromStdString(note.picture), TransmitFile::Kind::Image, owner);
            }
        }
        for (const auto& layer : document.mapContents().layers) {
            if (layer.isFile()) {
                addMap(QString::fromStdString(layer.file), owner);
            }
        }
    }

    /// The parts of a shapefile find one another by the name.
    void addMap(const QString& file, Owner owner) {
        for (const auto& part : mapFileParts(file)) {
            const auto place = addFile(part, TransmitFile::Kind::Map, owner);
            if (const auto main = placeOf(file); place && main && *place != *main) {
                files_[*place].name = QStringLiteral("%1.%2").arg(QFileInfo{files_[*main].name}.completeBaseName(), QFileInfo{part}.suffix());
            }
        }
    }

    void noteLinks(const model::Document& document, const QString& folder) {
        // Only asked: nothing is changed.
        (void)core::commands::changeAddresses(document, [&](const std::string& address) -> std::optional<std::string> {
            if (auto target = linkedFile(address, folder)) {
                links_.push_back({std::move(*target), folder});
            }
            return std::nullopt;
        });
    }

    std::optional<std::size_t> placeOf(const QString& path) const {
        const auto file = std::ranges::find_if(files_, [&](const TransmitFile& one) { return isSameFile(one.source, path); });
        return file == files_.end() ? std::nullopt : std::optional{static_cast<std::size_t>(file - files_.begin())};
    }

    /// Its place when it is new, also to the owner.
    std::optional<std::size_t> addFile(const QString& path, TransmitFile::Kind kind, Owner owner) {
        if (const auto known = placeOf(path)) {
            auto& file = files_[*known];
            const bool goesAnyway = file.kind != TransmitFile::Kind::Linked && file.onlyWith.empty();
            if (goesAnyway || !owner || *owner == *known || std::ranges::contains(file.onlyWith, *owner)) {
                return std::nullopt;
            }
            file.onlyWith.push_back(*owner);
            return known;
        }
        const QFileInfo info{path};
        TransmitFile file{.source = path, .name = info.fileName(), .kind = kind, .size = info.size(), .missing = !info.isFile()};
        if (owner) {
            file.onlyWith.push_back(*owner);
        }
        name(file);
        files_.push_back(std::move(file));
        return files_.size() - 1;
    }

    void name(TransmitFile& file) {
        const QFileInfo info{file.source};
        for (int next = 2; taken_.contains(file.name, Qt::CaseInsensitive); ++next) {
            file.name = QStringLiteral("%1 (%2).%3").arg(info.completeBaseName()).arg(next).arg(info.suffix());
        }
        taken_ << file.name;
    }

    void addDrawing(const QString& path, Owner owner) {
        const auto place = addFile(path, TransmitFile::Kind::Drawing, owner);
        if (!place) {
            return;
        }
        if (const auto document = open(*place)) {
            add(*document, owner);
            if (!owner) {
                noteLinks(*document, folderOf(path));
            }
        }
    }

    /// nullopt for what goes as it is, unread.
    std::optional<model::Document> open(std::size_t place) {
        if (files_[place].missing) {
            return std::nullopt;
        }
        const auto path = toPath(files_[place].source);
        auto loaded = loadDrawing(path);
        if (!loaded) {
            return std::nullopt;
        }
        if (formatForPath(path) == FileFormat::Native) {
            files_[place].drawing = loaded->document;
        }
        return std::move(loaded->document);
    }

    void addLinked(const Link& link) {
        const auto& path = link.target.file;
        if (!own_.isEmpty() && isSameFile(own_, path)) {
            return;
        }
        const bool inFolder = !link.folder.isEmpty() && path.startsWith(link.folder + QLatin1Char{'/'}, Qt::CaseInsensitive);
        const bool chosen = inFolder && link.target.kind != HyperlinkTarget::Kind::Other;
        auto place = placeOf(path);
        if (place) {
            auto& file = files_[*place];
            if (file.kind == TransmitFile::Kind::Linked || file.onlyWith.empty()) {
                file.chosen = file.chosen || chosen;
                return;
            }
            file.kind = TransmitFile::Kind::Linked;
            file.chosen = chosen;
        } else {
            TransmitFile file{.source = path, .kind = TransmitFile::Kind::Linked, .chosen = chosen};
            // Only the computer the drawing is on may learn who asks.
            file.network = link.target.network && computerOf(path).compare(computerOf(link.folder), Qt::CaseInsensitive) != 0;
            if (!file.network) {
                const QFileInfo info{path};
                if (info.isDir()) {
                    return;
                }
                file.size = info.size();
                file.missing = !info.isFile();
            }
            file.name = QFileInfo{path}.fileName();
            name(file);
            files_.push_back(std::move(file));
            place = files_.size() - 1;
        }
        if (link.target.kind == HyperlinkTarget::Kind::Drawing && !files_[*place].network) {
            if (const auto document = open(*place)) {
                add(*document, place);
            }
        }
    }

    QString own_;
    QStringList taken_;
    std::vector<TransmitFile> files_{};
    std::vector<Link> links_{};
};

/// Links lead to the files in the package. No others tell where they were on
/// the disk of the sender; those to other computers may still work.
void pointLinksAtPackage(model::Document& document, const QString& folder, const TransmitDrawing& own, const std::vector<TransmitFile>& files) {
    const auto change = core::commands::changeAddresses(document, [&](const std::string& address) -> std::optional<std::string> {
        const auto target = linkedFile(address, folder);
        if (!target) {
            return std::nullopt;
        }
        if (!own.path.isEmpty() && isSameFile(own.path, target->file)) {
            return (own.name + QStringLiteral(".pongo")).toStdString();
        }
        const auto file = std::ranges::find_if(files, [&](const TransmitFile& one) { return isSameFile(one.source, target->file); });
        if (file != files.end() && (file->missing || goesIntoPackage(files, *file))) {
            return file->name.toStdString();
        }
        const auto written = QDir::fromNativeSeparators(QString::fromStdString(address).trimmed());
        const auto bare = QFileInfo{target->file}.fileName();
        const bool tells = QDir::isAbsolutePath(written) || written.contains(QLatin1String{"://"});
        return target->network || !tells || bare.isEmpty() ? std::nullopt : std::optional{bare.toStdString()};
    });
    if (change) {
        change->execute(document);
    }
}

/// The drawing pointing at the files in the package by their bare names.
/// The missing ones too, so that no paths of the sender go out.
model::Document pointedAtPackage(
    model::Document document, const QString& folder, const TransmitDrawing& own, const std::vector<TransmitFile>& files
) {
    pointLinksAtPackage(document, folder, own, files);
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
    auto notes = document.notes();
    for (auto& note : notes) {
        note.picture = nameOf(QString::fromStdString(note.picture)).value_or(note.picture);
    }
    document.setNotes(std::move(notes));
    auto maps = document.mapContents();
    for (auto& layer : maps.layers) {
        layer.file = nameOf(QString::fromStdString(layer.file)).value_or(layer.file);
    }
    document.setMapContents(std::move(maps));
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
    void addFonts(const model::Document& document) {
        const auto first = std::ssize(entries_);
        for (const auto& font : fontsToTransmit(document)) {
            const auto file = fontFile(font.family, font.bold, font.italic);
            const bool same = std::any_of(entries_.begin() + first, entries_.end(), [&](const ZipEntry& one) { return one.contents == file.contents; });
            if (file.contents.isEmpty() || same) { // the bold one may be in the same file
                continue;
            }
            const QString style = (font.bold ? QStringLiteral(" Bold") : QString{}) + (font.italic ? QStringLiteral(" Italic") : QString{});
            entries_.push_back({QStringLiteral("Fonts/%1%2.%3").arg(font.family, style, file.suffix), file.contents});
        }
    }
    [[nodiscard]] const std::vector<ZipEntry>& entries() const noexcept { return entries_; }

private:
    QTemporaryDir folder_{};
    std::vector<ZipEntry> entries_{};
};

} // namespace

std::vector<TransmitFile> filesToTransmit(const TransmitDrawing& drawing) {
    return Collector{drawing}.take();
}

bool goesIntoPackage(const std::vector<TransmitFile>& files, const TransmitFile& file) {
    const bool itself = file.kind == TransmitFile::Kind::Linked ? file.chosen : file.onlyWith.empty();
    return !file.missing && (itself || std::ranges::any_of(file.onlyWith, [&](std::size_t owner) { return files[owner].chosen; }));
}

std::vector<TransmitFont> fontsToTransmit(const model::Document& document) {
    std::vector<TransmitFont> out;
    const auto add = [&](const std::string& family, bool bold, bool italic) {
        const TransmitFont font{QString::fromStdString(family), bold, italic};
        if (!std::ranges::contains(out, font)) {
            out.push_back(font);
        }
    };
    const auto addOf = [&](const model::Entity& entity) {
        if (const auto* text = std::get_if<core::geometry::Text>(&entity.geometry)) {
            for (const auto& line : text->layout()) {
                for (const auto& piece : line.pieces) {
                    add(piece.font, piece.format.bold, piece.format.italic);
                }
            }
        } else if (const auto* dimension = std::get_if<core::geometry::Dimension>(&entity.geometry)) {
            add(dimension->style.textStyle.font, false, false);
        } else if (const auto* leader = std::get_if<core::geometry::Leader>(&entity.geometry)) {
            add(leader->style.textStyle.font, false, false);
        } else if (const auto* table = std::get_if<core::geometry::Table>(&entity.geometry)) {
            add(table->style.textStyle.font, false, false);
        }
    };
    std::ranges::for_each(document.entities(), addOf);
    for (const auto& block : document.blocks()) { // attached drawings are blocks too
        std::ranges::for_each(block->entities, addOf);
    }
    std::ranges::sort(out, {}, [](const TransmitFont& font) { return std::tuple{font.family.toLower(), font.bold, font.italic}; });
    return out;
}

std::expected<void, QString> writeTransmitPackage(
    const QString& path, const TransmitDrawing& own, const std::vector<TransmitFile>& files, const TransmitExtras& extras
) {
    const auto& [document, drawingName, drawingPath] = own;
    const auto folder = folderOf(drawingPath);
    Package package;
    const auto save = [](const model::Document& drawing) {
        return [&drawing](const QString& file) { return saveDrawing(drawing, toPath(file)); };
    };
    const auto moved = pointedAtPackage(document, folder, own, files);
    auto done = package.add(drawingName + QStringLiteral(".pongo"), save(moved));
    for (const auto& file : files) {
        if (!done || !goesIntoPackage(files, file)) {
            continue;
        }
        if (file.drawing) {
            const auto its = pointedAtPackage(*file.drawing, folderOf(file.source), own, files);
            done = package.add(file.name, save(its));
        } else {
            done = package.copy(file.source, file.name);
        }
    }
    if (done && extras.dxf) {
        // It has the attached drawings inside, with their images.
        const auto whole = pointedAtPackage(model::withOwnReferences(document).value_or(document), folder, own, files);
        done = package.add(drawingName + QStringLiteral(".dxf"), save(whole));
    }
    if (done && extras.pdf) {
        std::vector<PlotPage> pages;
        for (const auto& layout : document.layouts()) {
            pages.push_back({layout, std::nullopt});
        }
        done = package.add(drawingName + QStringLiteral(".pdf"), [&](const QString& file) { return writePdf(file, document, pages); });
    }
    if (extras.fonts) {
        package.addFonts(document);
    }
    return done ? writeZip(path, package.entries()) : done;
}

} // namespace pongocad::ui
