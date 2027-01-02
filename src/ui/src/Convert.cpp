#include <pongocad/io/dxf/IDxfWriter.hpp>
#include <pongocad/ui/Convert.hpp>

#include "DwgCopy.hpp"
#include "Translated.hpp"

#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/Plot.hpp>

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pongocad::ui {

namespace {

namespace model = core::model;

/// These are not translated: a script has to work in every language of the program.
constexpr std::array kFormats{"pdf", "dxf", "dwg", "pongo"};

struct Work {
    QStringList files{};
    QString format{};
    QString folder{}; ///< empty: beside each drawing
    QStringList layouts{};
    bool model{false};
    model::PaperSize paper{};
    std::optional<double> scale{};
    bool overwrite{false};
};

struct Options {
    QCommandLineOption convert{QStringLiteral("convert"), tl("Converts the files to: pdf, dxf, dwg or pongo."), QStringLiteral("format")};
    QCommandLineOption to{QStringLiteral("to"), tl("The folder for the new files. Without it they go beside the drawings."), QStringLiteral("folder")};
    QCommandLineOption layout{QStringLiteral("layout"), tl("PDF: prints only the layout of this name. Can be given many times."), QStringLiteral("name")};
    QCommandLineOption model{QStringLiteral("model"), tl("PDF: prints the model, not the layouts.")};
    QCommandLineOption paper{QStringLiteral("paper"), tl("PDF: the paper for the model, such as A3. Without it A4."), QStringLiteral("size"), QStringLiteral("A4")};
    QCommandLineOption scale{QStringLiteral("scale"), tl("PDF: the scale of the model, such as 1:50. Without it the drawing fills the sheet."), QStringLiteral("scale")};
    QCommandLineOption overwrite{QStringLiteral("overwrite"), tl("Replaces files that are already there.")};
    QCommandLineOption help{QStringList{QStringLiteral("help"), QStringLiteral("h")}, tl("Shows this help.")};
    QCommandLineOption version{QStringLiteral("version"), tl("Shows the version of the program.")};

    [[nodiscard]] QList<QCommandLineOption> all() const { return {convert, to, layout, model, paper, scale, overwrite, help, version}; }
};

/// PowerShell and cmd leave *.dxf to the program.
QStringList filesOf(const QStringList& given) {
    QStringList out;
    for (const auto& one : given) {
        const QString path = QDir::fromNativeSeparators(one);
        const QFileInfo info{path};
        if (!info.exists() && (info.fileName().contains(QLatin1Char{'*'}) || info.fileName().contains(QLatin1Char{'?'}))) {
            for (const auto& name : info.dir().entryList({info.fileName()}, QDir::Files, QDir::Name)) {
                out.append(QDir::cleanPath(info.dir().filePath(name)));
            }
        } else {
            out.append(path);
        }
    }
    return out;
}

std::expected<Work, QString> workOf(const QCommandLineParser& parser, const Options& options) {
    Work out;
    out.format = parser.value(options.convert).toLower();
    if (!std::ranges::contains(kFormats, out.format, [](const char* name) { return QLatin1String{name}; })) {
        return std::unexpected{tl("Unknown format: %1. Choose pdf, dxf, dwg or pongo.").arg(out.format)};
    }
    out.files = filesOf(parser.positionalArguments());
    if (out.files.isEmpty()) {
        return std::unexpected{tl("There is no file to convert.")};
    }
    out.folder = parser.value(options.to);
    out.layouts = parser.values(options.layout);
    out.model = parser.isSet(options.model);
    out.overwrite = parser.isSet(options.overwrite);
    if (out.model && !out.layouts.isEmpty()) {
        return std::unexpected{tl("Choose either --model or --layout.")};
    }
    const auto papers = model::paperSizes();
    const auto paper = std::ranges::find(papers, parser.value(options.paper).toUpper().toStdString(), &model::PaperSize::name);
    if (paper == papers.end()) {
        return std::unexpected{tl("Unknown paper size: %1").arg(parser.value(options.paper))};
    }
    out.paper = *paper;
    if (parser.isSet(options.scale)) {
        out.scale = model::parseScale(parser.value(options.scale).toStdString());
        if (!out.scale) {
            return std::unexpected{tl("This is not a scale: %1. Write it as 1:50.").arg(parser.value(options.scale))};
        }
    }
    return out;
}

/// The paper lies the way the drawing does.
PlotPage pageOfModel(const model::Document& document, const Work& work, const QString& name) {
    const auto extents = document.computeExtents(model::SpaceId::model());
    const bool upright = extents.isValid() && extents.height() > extents.width();
    model::Layout sheet;
    sheet.name = name.toStdString();
    sheet.width = upright ? work.paper.width : work.paper.height;
    sheet.height = upright ? work.paper.height : work.paper.width;
    return modelPage(document, sheet, work.scale);
}

std::expected<std::vector<PlotPage>, QString> pagesOf(const model::Document& document, const Work& work, const QString& name) {
    std::vector<PlotPage> out;
    if (work.model || (document.layouts().empty() && work.layouts.isEmpty())) {
        out.push_back(pageOfModel(document, work, name));
        return out;
    }
    for (const auto& wanted : work.layouts) {
        const auto* layout = document.findLayoutByName(wanted.toStdString());
        if (layout == nullptr) {
            return std::unexpected{tl("There is no layout “%1”.").arg(wanted)};
        }
        out.push_back({*layout, std::nullopt});
    }
    if (out.empty()) {
        std::ranges::transform(document.layouts(), std::back_inserter(out), [](const auto& layout) { return PlotPage{layout, std::nullopt}; });
    }
    return out;
}

/// What is not as it was, for the user.
std::expected<QStringList, QString> write(const model::Document& document, const QString& target, const Work& work) {
    if (work.format == QLatin1String{"pdf"}) {
        const auto pages = pagesOf(document, work, QFileInfo{target}.completeBaseName());
        if (!pages) {
            return std::unexpected{pages.error()};
        }
        if (const auto done = writePdf(target, document, *pages); !done) {
            return std::unexpected{done.error()};
        }
        return MapServiceStore::instance().takePrintTroubles();
    }
    if (work.format == QLatin1String{"dwg"}) {
        auto saved = saveDwg(document, toPath(target));
        if (!saved) {
            return std::unexpected{saved.error()};
        }
        if (!saved->original.isEmpty()) {
            saved->lacks.append(tl("The file that was there before is kept as: %1").arg(QDir::toNativeSeparators(saved->original)));
        }
        return saved->lacks;
    }
    if (const auto done = saveDrawing(document, toPath(target)); !done) {
        return std::unexpected{done.error()};
    }
    return QStringList{};
}

/// Gives what is not as it was.
std::expected<QStringList, QString> convert(const QString& file, const QString& target, const Work& work) {
    if (QFileInfo{file}.absoluteFilePath().compare(QFileInfo{target}.absoluteFilePath(), Qt::CaseInsensitive) == 0) {
        return std::unexpected{tl("The file is already in this format. Choose another folder with --to.")};
    }
    if (!work.overwrite && QFileInfo::exists(target)) {
        return std::unexpected{tl("%1 is already there. Add --overwrite to replace it.").arg(QDir::toNativeSeparators(target))};
    }
    auto loaded = loadDrawing(toPath(file));
    if (!loaded) {
        return std::unexpected{loaded.error()};
    }
    QStringList notes = loaded->missingReferences;
    if (loaded->importReport) {
        if (const auto skipped = describeSkipped(*loaded->importReport); !skipped.isEmpty()) {
            notes.append(skipped);
        }
    }
    fillFields(loaded->document, toPath(file));
    if (!loaded->document.notes().empty() && (work.format == QLatin1String{"dxf"} || work.format == QLatin1String{"dwg"})) {
        notes.append(tl("A %1 file does not keep the notes of objects. A .pongo file does.").arg(work.format.toUpper()));
    }
    if (work.format == QLatin1String{"dxf"} || work.format == QLatin1String{"dwg"}) {
        if (const auto count = io::dxf::objectsWithTooMuchData(loaded->document); count > 0) {
            notes.append(tl("A %1 file takes about 15 kB of data of one object. Objects that have more, so a part was left out: %2. A .pongo file keeps all.").arg(work.format.toUpper()).arg(count));
        }
    }
    const auto written = write(loaded->document, target, work);
    if (!written) {
        return std::unexpected{written.error()};
    }
    return notes + *written;
}

/// Qt writes the whole path of the program, and its own words in English.
QString helpOf(const QCommandLineParser& parser) {
    auto text = parser.helpText();
    text.replace(0, text.indexOf(QLatin1Char{'\n'}), tl("Usage: PongoCAD --convert format [options] files..."));
    text.replace(QStringLiteral("\nOptions:"), QLatin1Char{'\n'} + tl("Options:"));
    text.replace(QStringLiteral("\nArguments:"), QLatin1Char{'\n'} + tl("Arguments:"));
    return text;
}

int convertAll(const Work& work, QTextStream& out, QTextStream& errors) {
    if (!work.folder.isEmpty() && !QDir{}.mkpath(work.folder)) {
        errors << tl("The folder %1 cannot be made.").arg(QDir::toNativeSeparators(work.folder)) << Qt::endl;
        return 1;
    }
    bool allWell = true;
    QStringList written;
    for (const auto& file : work.files) {
        const QFileInfo info{file};
        const QDir folder = work.folder.isEmpty() ? info.dir() : QDir{work.folder};
        const QString target = QDir::cleanPath(folder.filePath(info.completeBaseName() + QLatin1Char{'.'} + work.format));
        // plan.dxf and plan.dwg would both become plan.pdf.
        const auto notes = written.contains(target, Qt::CaseInsensitive)
            ? std::unexpected{tl("%1 was just made from another file.").arg(QDir::toNativeSeparators(target))}
            : convert(file, target, work);
        if (!notes) {
            errors << QDir::toNativeSeparators(file) << QStringLiteral(": ") << notes.error() << Qt::endl;
            allWell = false;
            continue;
        }
        written.append(target);
        out << QDir::toNativeSeparators(file) << QStringLiteral(" -> ") << QDir::toNativeSeparators(target) << Qt::endl;
        for (const auto& note : *notes) {
            out << QStringLiteral("  ") << note << Qt::endl;
        }
    }
    return allWell ? 0 : 1;
}

} // namespace

bool isForTerminal(const QStringList& arguments) {
    return std::ranges::any_of(arguments.mid(1), [](const QString& one) {
        return one == QLatin1String{"--help"} || one == QLatin1String{"-h"} || one == QLatin1String{"--version"}
            || one == QLatin1String{"--convert"} || one.startsWith(QLatin1String{"--convert="});
    });
}

int runInTerminal(const QStringList& arguments, QTextStream& out, QTextStream& errors) {
    const Options options;
    QCommandLineParser parser;
    parser.setApplicationDescription(tl("Converts and prints drawings without opening a window."));
    parser.addOptions(options.all());
    parser.addPositionalArgument(QStringLiteral("files"), tl("Drawings: .pongo, .dxf or .dwg. Many of them can be given as *.dxf."), QStringLiteral("files..."));
    if (!parser.parse(arguments)) {
        errors << parser.errorText() << Qt::endl;
        return 2;
    }
    if (parser.isSet(options.version)) {
        out << QStringLiteral("PongoCAD ") << QCoreApplication::applicationVersion() << Qt::endl;
        return 0;
    }
    if (parser.isSet(options.help)) {
        out << helpOf(parser) << Qt::endl;
        return 0;
    }
    const auto work = workOf(parser, options);
    if (!work) {
        errors << work.error() << Qt::endl;
        return 2;
    }
    return convertAll(*work, out, errors);
}

} // namespace pongocad::ui
