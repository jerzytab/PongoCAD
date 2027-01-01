// MainWindow: linetypes and hatch patterns from the files of AutoCAD.

#include <pongocad/ui/DifferencePage.hpp>
#include "MergePage.hpp"
#include <pongocad/ui/Theme.hpp>

#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/io/patterns/PatternFile.hpp>
#include <pongocad/ui/HatchDialog.hpp>

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStringDecoder>

#include <algorithm>
#include <map>
#include <memory>
#include <utility>

#include "LineStyleWidgets.hpp"
#include "MainWindowShared.hpp"
#include "PatternChooser.hpp"
#include "Translated.hpp"

namespace pongocad::ui {

namespace {

namespace patterns = io::patterns;

constexpr double kMillimetersInInch = 25.4;
constexpr qint64 kLargestFile = 16 * 1024 * 1024;
constexpr Shade kSwatchColor{0xffced0d6};
const QString kFolderKey = QStringLiteral("files/patternFolder");

std::optional<QByteArray> bytesOf(const QString& path) {
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly) || file.size() > kLargestFile) {
        return std::nullopt;
    }
    return file.readAll();
}

/// AutoCAD writes these files in the code page of Windows, others in UTF-8.
std::string textOf(const QByteArray& bytes) {
    QStringDecoder utf8{QStringDecoder::Utf8};
    const QString text = utf8(bytes);
    if (!utf8.hasError()) {
        return text.toStdString();
    }
    QStringDecoder local{QStringDecoder::System};
    return QString{local(bytes)}.toStdString();
}

/// The folders where AutoCAD keeps its linetypes, patterns and shapes: of the
/// user, then of the program.
QStringList autoCadFolders() {
    QStringList out;
    const auto addFrom = [&](const QString& root, const QStringList& below) {
        QStringList level{QDir::fromNativeSeparators(root)};
        for (const QString& name : below) {
            QStringList next;
            for (const QString& folder : level) {
                const QDir dir{folder};
                for (const QString& found : dir.entryList({name}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
                    next.append(dir.filePath(found));
                }
            }
            level = std::move(next);
        }
        out.append(level);
    };
    const QString any = QStringLiteral("*");
    const QString product = QStringLiteral("AutoCAD*");
    const QString support = QStringLiteral("Support");
    if (const QString user = qEnvironmentVariable("APPDATA"); !user.isEmpty()) {
        addFrom(user + QStringLiteral("/Autodesk"), {product, QStringLiteral("R*"), any, support});
    }
    if (const QString programs = qEnvironmentVariable("ProgramFiles"); !programs.isEmpty()) {
        addFrom(programs + QStringLiteral("/Autodesk"), {product, QStringLiteral("UserDataCache"), any, support});
        addFrom(programs + QStringLiteral("/Autodesk"), {product, QStringLiteral("UserDataCache"), support});
        addFrom(programs + QStringLiteral("/Autodesk"), {product, QStringLiteral("Fonts")});
    }
    return out;
}

QString patternFolder(const QString& extension) {
    const QString last = QSettings{}.value(kFolderKey).toString();
    if (!last.isEmpty() && QDir{last}.exists()) {
        return last;
    }
    for (const QString& folder : autoCadFolders()) {
        if (!QDir{folder}.entryList({QStringLiteral("*.") + extension}, QDir::Files).isEmpty()) {
            return folder;
        }
    }
    return startFolder();
}

QString askForFile(QWidget* parent, const QString& title, const QString& filter, const QString& extension) {
    const QString path = QFileDialog::getOpenFileName(parent, title, patternFolder(extension), filter);
    if (!path.isEmpty()) {
        QSettings{}.setValue(kFolderKey, QFileInfo{path}.absolutePath());
    }
    return path;
}

/// The shapes of .shx files, looked for next to the .lin file and in AutoCAD.
class ShapeFiles {
public:
    explicit ShapeFiles(QString folder) : folder_{std::move(folder)} {}

    const patterns::Shape* operator()(const std::string& file, const std::string& name) {
        const auto [known, isNew] = files_.try_emplace(file);
        if (isNew) {
            known->second = read(QString::fromStdString(file));
        }
        const auto shape = known->second.find(name);
        return shape != known->second.end() ? &shape->second : nullptr;
    }

private:
    [[nodiscard]] std::map<std::string, patterns::Shape> read(QString file) const {
        // Only its name: a drawing pattern has no business elsewhere on the disk.
        file.replace(QLatin1Char{'\\'}, QLatin1Char{'/'}); // also on Linux: drawings come from Windows
        file = QFileInfo{file}.fileName();
        if (QFileInfo{file}.suffix().compare(QStringLiteral("shx"), Qt::CaseInsensitive) != 0) {
            file = QFileInfo{file}.completeBaseName() + QStringLiteral(".shx"); // the source, .shp, is not read
        }
        for (const QString& folder : QStringList{folder_} + autoCadFolders()) {
            if (const auto bytes = bytesOf(QDir{folder}.filePath(file))) {
                if (auto shapes = patterns::readShapes({bytes->constData(), static_cast<std::size_t>(bytes->size())})) {
                    return std::move(*shapes);
                }
            }
        }
        return {};
    }

    QString folder_;
    std::map<std::string, std::map<std::string, patterns::Shape>> files_{};
};

/// acad.lin and acad.pat are in inches; other files may say so.
bool isInInches(const QString& path, const std::string& text) {
    const QString name = QFileInfo{path}.completeBaseName();
    return name.compare(QStringLiteral("acad"), Qt::CaseInsensitive) == 0
        || QString::fromStdString(text).contains(QStringLiteral(";%UNITS=INCH"), Qt::CaseInsensitive);
}

QString joined(const std::vector<std::string>& names) {
    constexpr std::size_t kMost = 12;
    QStringList out;
    for (std::size_t i = 0; i < std::min(names.size(), kMost); ++i) {
        out.append(QString::fromStdString(names[i]));
    }
    return out.join(QStringLiteral(", ")) + (names.size() > kMost ? QStringLiteral("...") : QString{});
}

QString ownPatternsFile() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/patterns.pat");
}

/// Keeps the patterns for the next start and offers them now.
bool keepOwnPatterns(std::vector<core::geometry::HatchPattern> own) {
    const QString path = ownPatternsFile();
    QDir{}.mkpath(QFileInfo{path}.absolutePath());
    QSaveFile file{path};
    const auto text = patterns::writeHatchPatterns(own);
    core::geometry::setOwnHatchPatterns(std::move(own));
    return file.open(QIODevice::WriteOnly) && file.write(text.data(), static_cast<qint64>(text.size())) == static_cast<qint64>(text.size())
        && file.commit();
}

bool isSame(const std::string& a, const std::string& b) {
    return QString::fromStdString(a).compare(QString::fromStdString(b), Qt::CaseInsensitive) == 0;
}

} // namespace

std::string MainWindow::loadLinetypes(QWidget* parent) {
    const QString title = tl("Load Linetypes");
    const QString path = askForFile(parent, title, tl("Linetypes (*.lin)"), QStringLiteral("lin"));
    if (path.isEmpty()) {
        return {};
    }
    const QString name = QFileInfo{path}.fileName();
    const auto bytes = bytesOf(path);
    if (!bytes) {
        QMessageBox::warning(parent, title, tl("The file “%1” cannot be read.").arg(name));
        return {};
    }
    const auto text = textOf(*bytes);
    ShapeFiles shapes{QFileInfo{path}.absolutePath()};
    auto file = patterns::readLinetypes(text, [&](const auto& from, const auto& shape) { return shapes(from, shape); });
    std::erase_if(file.linetypes, [](const auto& e) { return isSame(e.linetype.name, "Continuous") || isSame(e.linetype.name, "ByLayer") || isSame(e.linetype.name, "ByBlock"); });
    if (file.linetypes.empty()) {
        QMessageBox::warning(parent, title, tl("There are no linetypes in the file “%1”.").arg(name));
        return {};
    }
    std::vector<PatternChooser::Item> items;
    for (const auto& [linetype, missing] : file.linetypes) {
        QString about;
        if (!missing.empty()) {
            about = tl("The symbols will be missing: the file %1 was not found.").arg(QString::fromStdString(missing));
        } else if (document_.findLinetypeByName(linetype.name) != nullptr) {
            about = tl("The drawing already has it. Loading replaces it.");
        }
        items.push_back({linetypeIcon(linetype), QString::fromStdString(linetype.name), QString::fromStdString(linetype.description), about});
    }
    PatternChooser chooser{title, items, QSize{44, 14}, isInInches(path, text), parent};
    if (chooser.exec() != QDialog::Accepted) {
        return {};
    }
    auto change = std::make_unique<core::commands::CompositeCommand>("Linetypes from a file");
    std::vector<std::string> loaded;
    for (const auto index : chooser.chosen()) {
        auto linetype = std::move(file.linetypes[index].linetype);
        if (chooser.inInches()) {
            patterns::scale(linetype.pattern, kMillimetersInInch);
        }
        loaded.push_back(linetype.name);
        change->add(std::make_unique<core::commands::DefineLinetypeCommand>(std::move(linetype)));
    }
    if (loaded.empty()) {
        return {};
    }
    undoStack_.executeAndPush(std::move(change), document_);
    appendHistory(tl("LINETYPE Loaded linetypes: %1").arg(joined(loaded)));
    if (!file.broken.empty()) {
        appendHistory(tl("Left out as incorrect: %1").arg(joined(file.broken)));
    }
    return loaded.front();
}

std::string MainWindow::loadHatchPatterns(QWidget* parent) {
    const QString title = tl("Load Hatch Patterns");
    const QString path = askForFile(parent, title, tl("Hatch patterns (*.pat)"), QStringLiteral("pat"));
    if (path.isEmpty()) {
        return {};
    }
    const QString name = QFileInfo{path}.fileName();
    const auto bytes = bytesOf(path);
    if (!bytes) {
        QMessageBox::warning(parent, title, tl("The file “%1” cannot be read.").arg(name));
        return {};
    }
    const auto text = textOf(*bytes);
    auto file = patterns::readHatchPatterns(text);
    if (file.patterns.empty()) {
        QMessageBox::warning(parent, title, tl("There are no hatch patterns in the file “%1”.").arg(name));
        return {};
    }
    constexpr QSize kSwatch{84, 44};
    std::vector<PatternChooser::Item> items;
    for (const auto& pattern : file.patterns) {
        items.push_back({
            QIcon{hatchSwatch(pattern, kSwatch, devicePixelRatioF(), kSwatchColor)}, QString::fromStdString(pattern.name),
            QString::fromStdString(pattern.description),
            core::geometry::findHatchPattern(pattern.name) != nullptr ? tl("It is already on the list. Loading replaces it.") : QString{}
        });
    }
    PatternChooser chooser{title, items, kSwatch, isInInches(path, text), parent};
    if (chooser.exec() != QDialog::Accepted) {
        return {};
    }
    auto own = core::geometry::ownHatchPatterns();
    std::vector<std::string> loaded;
    for (const auto index : chooser.chosen()) {
        auto pattern = std::move(file.patterns[index]);
        if (chooser.inInches()) {
            patterns::scale(pattern, kMillimetersInInch);
        }
        loaded.push_back(pattern.name);
        std::erase_if(own, [&](const auto& other) { return isSame(other.name, pattern.name); });
        own.push_back(std::move(pattern));
    }
    if (loaded.empty()) {
        return {};
    }
    historyPanel_->waitUntilRead(); // they use the patterns
    commitPanel_->waitUntilRead();
    if (differencePage_ != nullptr) {
        differencePage_->waitUntilRead();
    }
    if (mergePage_ != nullptr) {
        mergePage_->waitUntilRead();
    }
    if (!keepOwnPatterns(std::move(own))) {
        QMessageBox::warning(parent, title, tl("The list of patterns cannot be saved in “%1”.").arg(QDir::toNativeSeparators(ownPatternsFile())));
    }
    refreshPropertiesPanel(); // it lists the patterns
    appendHistory(tl("HATCH Loaded patterns: %1").arg(joined(loaded)));
    if (!file.broken.empty()) {
        appendHistory(tl("Left out as incorrect: %1").arg(joined(file.broken)));
    }
    return loaded.front();
}

void MainWindow::removeHatchPattern(const QString& name, QWidget* parent) {
    auto own = core::geometry::ownHatchPatterns();
    std::erase_if(own, [&](const auto& pattern) { return isSame(pattern.name, name.toStdString()); });
    historyPanel_->waitUntilRead(); // they use the patterns
    commitPanel_->waitUntilRead();
    if (differencePage_ != nullptr) {
        differencePage_->waitUntilRead();
    }
    if (mergePage_ != nullptr) {
        mergePage_->waitUntilRead();
    }
    if (!keepOwnPatterns(std::move(own))) {
        QMessageBox::warning(
            parent, tl("Remove Pattern"), tl("The list of patterns cannot be saved in “%1”.").arg(QDir::toNativeSeparators(ownPatternsFile()))
        );
    }
    refreshPropertiesPanel();
}

void MainWindow::readOwnHatchPatterns() {
    const auto bytes = bytesOf(ownPatternsFile());
    core::geometry::setOwnHatchPatterns(bytes ? patterns::readHatchPatterns(textOf(*bytes)).patterns : std::vector<core::geometry::HatchPattern>{});
}

} // namespace pongocad::ui
