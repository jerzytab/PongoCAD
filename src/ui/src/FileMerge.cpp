#include "FileMerge.hpp"

#include "DifferenceList.hpp"
#include "FileGroups.hpp"
#include "TextDifference.hpp"
#include "Translated.hpp"

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

using Conflict = io::native::MergeConflict;
using Kind = FileMerge::Kind;

bool isText(const QString& name) {
    static const QStringList kPlain{QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("csv"), QStringLiteral("gitignore"), QStringLiteral("gitattributes")};
    return isScript({name, {}}) || kPlain.contains(QFileInfo{name}.suffix().toLower()); // merged lines of others, DXF for one, could be nonsense
}

void mergeDrawings(FileMerge& file, const QString& path) {
    const auto suffix = QFileInfo{path}.suffix();
    const auto load = [&](const FileOfSide& side) { return loadCopy(side.contents, suffix, path); };
    const auto base = file.base.exists() ? std::optional{load(file.base)} : std::nullopt;
    const auto mine = load(file.mine);
    const auto theirs = load(file.theirs);
    for (const auto* one : {base ? &*base : nullptr, &mine, &theirs}) {
        if (one != nullptr && !*one) {
            file.trouble = one->error();
            return;
        }
    }
    auto merged = io::native::DrawingMerge::of(base ? &(*base)->document : nullptr, mine->document, theirs->document, toPath(path).parent_path());
    if (!merged) {
        file.trouble = QString::fromStdString(merged.error().message);
        return;
    }
    file.drawing = std::move(*merged);
    file.kind = Kind::Drawing;
}

QString nameOf(const Conflict& conflict) {
    const auto name = QString::fromStdString(conflict.name);
    switch (conflict.kind) {
        case Conflict::Kind::Layer: return tl("Layer: %1").arg(name);
        case Conflict::Kind::Linetype: return tl("Linetype: %1").arg(name);
        case Conflict::Kind::Style: return tl("Style: %1").arg(name);
        case Conflict::Kind::Block: return tl("Block: %1").arg(name);
        case Conflict::Kind::Layout: return tl("Layout: %1").arg(name);
        case Conflict::Kind::Object:
        case Conflict::Kind::Setting: // its name is one of the file
        case Conflict::Kind::Other: break;
    }
    return conflict.kind == Conflict::Kind::Other && !name.isEmpty() ? name : tl("Settings of the drawing");
}

QString whatChanged(const Conflict& conflict) {
    if (conflict.kind != Conflict::Kind::Object) {
        return tl("changed in both versions");
    }
    if (conflict.removedInMine) {
        return tl("deleted in yours, changed in the other one");
    }
    if (conflict.removedInTheirs) {
        return tl("changed in yours, deleted in the other one");
    }
    QStringList parts;
    for (const auto& [is, part] : {std::pair{conflict.shape, tl("shape or place")}, std::pair{conflict.content, tl("text or contents")}, std::pair{conflict.look, tl("look")}, std::pair{conflict.data, tl("data")}}) {
        if (is) {
            parts << part;
        }
    }
    return tl("changed in both versions (%1)").arg(parts.join(QStringLiteral(", ")));
}

std::vector<KeepLines> forLines(std::span<const Keep> answers) {
    std::vector<KeepLines> out;
    for (const auto keep : answers) {
        out.push_back(keep == Keep::Mine ? KeepLines::Mine : keep == Keep::Theirs ? KeepLines::Theirs : KeepLines::Both);
    }
    return out;
}

} // namespace

std::size_t FileMerge::questions() const {
    switch (kind) {
        case Kind::Drawing: return drawing->conflicts().size();
        case Kind::Lines: return static_cast<std::size_t>(std::ranges::count(lines, true, &TextPiece::clash));
        case Kind::Whole: break;
    }
    return 1;
}

bool FileMerge::canKeepBoth(std::size_t question) const {
    return kind == Kind::Lines || (kind == Kind::Drawing && drawing->conflicts()[question].canKeepBoth());
}

void mergeContents(FileMerge& file, const QString& path) {
    if (!file.mine.exists() || !file.theirs.exists()) {
        return;
    }
    if (formatForPath(toPath(path)) == FileFormat::Native) {
        mergeDrawings(file, path);
        return;
    }
    if (!isText(file.name)) {
        return;
    }
    const auto base = shownLines(file.base.contents);
    const auto mine = shownLines(file.mine.contents);
    const auto theirs = shownLines(file.theirs.contents);
    if (base && mine && theirs) {
        file.lines = mergedLines(*base, *mine, *theirs);
        file.kind = Kind::Lines;
    }
}

QStringList mergedLines(const FileMerge& file, std::span<const Keep> answers) { return linesOf(file.lines, forLines(answers)); }

std::expected<std::optional<QByteArray>, QString> mergedFile(const FileMerge& file, const QString& path, std::span<const Keep> answers) {
    switch (file.kind) {
        case Kind::Drawing: {
            const auto merged = file.drawing->result(answers);
            if (!merged) {
                return std::unexpected{QString::fromStdString(merged.error().message)};
            }
            return QByteArray::fromStdString(io::native::serialize(*merged, toPath(path).parent_path()));
        }
        case Kind::Lines: return writtenLike(mergedLines(file, answers), file.mine.contents);
        case Kind::Whole: break;
    }
    const auto& kept = !answers.empty() && answers.front() == Keep::Theirs ? file.theirs : file.mine;
    return kept.exists() ? std::optional{kept.contents} : std::nullopt;
}

QString questionOf(const FileMerge& file, std::size_t question) {
    switch (file.kind) {
        case Kind::Drawing: {
            const auto& conflict = file.drawing->conflicts()[question];
            QString name;
            if (conflict.kind == Conflict::Kind::Object) {
                const auto* entity = (conflict.removedInMine ? file.drawing->theirs() : file.drawing->mine()).findEntity(conflict.object);
                name = entity != nullptr ? nameOfObject(*entity) : QString{};
            } else {
                name = nameOf(conflict);
            }
            return QStringLiteral("%1 \u2013 %2").arg(name, whatChanged(conflict));
        }
        case Kind::Lines: {
            int line = 1;
            std::size_t at = 0;
            for (const auto& piece : file.lines) {
                if (piece.clash && at++ == question) {
                    break;
                }
                line += static_cast<int>(piece.mine.size());
            }
            return tl("Lines from %1 – changed in both versions").arg(line);
        }
        case Kind::Whole: break;
    }
    if (!file.mine.exists()) {
        return tl("The file was deleted in your version and changed in the other one.");
    }
    if (!file.theirs.exists()) {
        return tl("The file was changed in your version and deleted in the other one.");
    }
    return file.trouble.isEmpty() ? tl("Both versions of this file were changed, and such files cannot be joined. Choose one of them.")
                                  : tl("The drawings cannot be joined, so choose one of them. %1").arg(file.trouble);
}

} // namespace pongocad::ui
