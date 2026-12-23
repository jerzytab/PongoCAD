#include <microcad/core/text/Language.hpp>
#include <microcad/tools/CommandCatalog.hpp>

#include <algorithm>
#include <utility>

namespace microcad::tools {

namespace {

constexpr std::array kStandardCommands = std::to_array<CommandInfo>({
    {"LINIA", "L", "LINE", "LINIA (L)"},
    {"PLINIA", "PL", "PLINE", "PLINIA (PL)", {"_POLYLINE"}},
    {"PROSTA", "XL", "XLINE", "PROSTA (XL)"},
    {"PÓŁPROSTA", "", "RAY", "PÓŁPROSTA", {"PROMIEŃ"}},
    {"WIELOBOK", "POL", "POLYGON", "WIELOBOK (POL)"},
    {"PROSTOKĄT", "REC", "RECTANG", "PROSTOKĄT (REC)"},
    {"ŁUK", "A", "ARC", "ŁUK (A)"},
    {"OKRĄG", "C", "CIRCLE", "OKRĄG (C)"},
    {"CHMURKA", "", "REVCLOUD", "CHMURKA"},
    {"SPLAJN", "SPL", "SPLINE", "SPLAJN (SPL)"},
    {"ELIPSA", "EL", "ELLIPSE", "ELIPSA (EL)"},
    {"ELIPSAŚRODEK", "ELC", "ELC", "ELIPSAŚRODEK (ELC)"},
    {"ŁUKELIPT", "ELA", "ELA", "ŁUKELIPT (ELA)"},
    {"BLOK", "B", "BLOCK", "BLOK (B)"},
    {"WSTAW", "I", "INSERT", "WSTAW (I)"},
    {"DEFATR", "ATT", "ATTDEF", "DEFATR (ATT)"},
    {"BLOKI", "BL", "BLOCKS", "BLOKI (BL)"},
    {"ODNOŚNIKI", "XR", "EXTERNALREFERENCES", "ODNOŚNIKI (XR)", {"_XREF", "ODNOŚNIK"}},
    {"DOŁĄCZODNOŚNIK", "XA", "XATTACH", "DOŁĄCZODNOŚNIK (XA)"},
    {"PRZYTNIJODNOŚNIK", "XC", "XCLIP", "PRZYTNIJODNOŚNIK (XC)"},
    {"DOŁĄCZOBRAZ", "IAT", "IMAGEATTACH", "DOŁĄCZOBRAZ (IAT)", {"OBRAZ", "_IMAGE"}},
    {"DOPASUJOBRAZ", "DOP", "FITIMAGE", "DOPASUJOBRAZ (DOP)", {"KALIBRUJOBRAZ"}},
    {"PRZYTNIJOBRAZ", "ICL", "IMAGECLIP", "PRZYTNIJOBRAZ (ICL)"},
    {"BIBLIOTEKA", "BIB", "LIBRARY", "BIBLIOTEKA (BIB)"},
    {"PACZKA", "PCK", "PACKAGE", "PACZKA (PCK)"},
    {"MARKETPLACE", "MKT", "MARKETPLACE", "MARKETPLACE (MKT)"},
    {"EDYTORBLOKU", "BE", "BEDIT", "EDYTORBLOKU (BE)", {"EDYTUJODN"}},
    {"ZAPISZBLOK", "BS", "BSAVE", "ZAPISZBLOK (BS)"},
    {"ZAMKNIJBLOK", "BC", "BCLOSE", "ZAMKNIJBLOK (BC)"},
    {"RZUTNIA", "RZ", "MVIEW", "RZUTNIA (RZ)", {"MV", "RZUTNIE1"}},
    {"NOWYUKŁAD", "", "LAYOUT", "NOWYUKŁAD", {"UKŁAD"}},
    {"USTAWIENIASTRONY", "", "PAGESETUP", "USTAWIENIASTRONY", {"STRONA"}},
    {"DRUKUJ", "", "PRINT", "DRUKUJ (Ctrl+P)", {"_PLOT"}},
    {"PODGLĄD", "", "PREVIEW", "PODGLĄD"},
    {"EKSPORTPDF", "PDF", "EXPORTPDF", "EKSPORTPDF (PDF)", {"EKSPORTUJ"}},
    {"PUNKT", "PO", "POINT", "PUNKT (PO)"},
    {"PUNKTYWIELE", "POM", "MULTIPLE", "PUNKTYWIELE (POM)"},
    {"KRESKOWANIE", "H", "HATCH", "KRESKOWANIE (H)", {"KRESKUJ"}},
    {"GRADIENT", "GD", "GRADIENT", "GRADIENT (GD)"},
    {"SKARPA", "SKP", "SLOPE", "SKARPA (SKP)", {"WAŁ", "GROBLA"}},
    {"PODZIEL", "DIV", "DIVIDE", "PODZIEL (DIV)"},
    {"ZMIERZ", "ME", "MEASURE", "ZMIERZ (ME)"},
    {"ZMIERZGEOM", "ZMG", "MEASUREGEOM", "ZMIERZGEOM (ZMG)", {"MEA"}},
    {"ODLEG", "DI", "DIST", "ODLEG (DI)", {"ODLEGŁOŚĆ"}},
    {"POLE", "AA", "AREA", "POLE (AA)", {"POLEPOW"}},
    {"ZMIERZPROMIEŃ", "MRA", "MEASURERADIUS", "ZMIERZPROMIEŃ (MRA)", {"ZAPYTANIEPROMIEŃ"}},
    {"ZMIERZKĄT", "MAN", "MEASUREANGLE", "ZMIERZKĄT (MAN)", {"ZAPYTANIEKĄT"}},
    {"ID", "ID", "ID", "ID"},
    {"LISTA", "LI", "LIST", "LISTA (LI)", {"LS"}},
    {"OBWIEDNIA", "BO", "BOUNDARY", "OBWIEDNIA (BO)"},
    {"PORZĄDEKRYS", "DR", "DRAWORDER", "PORZĄDEKRYS (DR)"},
    {"NAWIERZCH", "", "BRINGTOFRONT", "NAWIERZCH"},
    {"NASPÓD", "", "SENDTOBACK", "NASPÓD"},
    {"NADOBIEKT", "", "BRINGABOVE", "NADOBIEKT"},
    {"PODOBIEKT", "", "SENDUNDER", "PODOBIEKT"},
    {"REGION", "REG", "REGION", "REGION (REG)"},
    {"SUMA", "UNI", "UNION", "SUMA (UNI)"},
    {"RÓŻNICA", "SU", "SUBTRACT", "RÓŻNICA (SU)"},
    {"ILOCZYN", "IN", "INTERSECT", "ILOCZYN (IN)"},
    {"TABELA", "TB", "TABLE", "TABELA (TB)"},
    {"TABEDYCJA", "", "TABLEDIT", "TABEDYCJA", {"_TABEDIT"}},
    {"WTEKST", "T", "MTEXT", "WTEKST (T)"},
    {"TEKSTEDYCJA", "TED", "TEXTEDIT", "TEKSTEDYCJA (TED)", {"ODREDAGUJ", "_DDEDIT"}},
    {"TEKST", "DT", "TEXT", "TEKST (DT)"},
    {"WYMAŻ", "E", "ERASE", "WYMAŻ (E)", {"USUŃ"}},
    {"KOPIUJ", "CO", "COPY", "KOPIUJ (CO)"},
    {"LUSTRO", "MI", "MIRROR", "LUSTRO (MI)"},
    {"ODSUNIĘCIE", "O", "OFFSET", "ODSUNIĘCIE (O)", {"ODSUŃ"}},
    {"SZYK", "AR", "ARRAY", "SZYK (AR)"},
    {"PRZESUŃ", "M", "MOVE", "PRZESUŃ (M)"},
    {"OBRÓĆ", "RO", "ROTATE", "OBRÓĆ (RO)"},
    {"SKALA", "SC", "SCALE", "SKALA (SC)"},
    {"ROZCIĄGNIJ", "S", "STRETCH", "ROZCIĄGNIJ (S)"},
    {"WYTNIJ", "", "CUTCLIP", "WYTNIJ (Ctrl+X)"},
    {"KOPIUJSCHOWEK", "", "COPYCLIP", "KOPIUJSCHOWEK (Ctrl+C)"},
    {"KOPIUJBAZ", "", "COPYBASE", "KOPIUJBAZ (Ctrl+Shift+C)"},
    {"WKLEJ", "", "PASTECLIP", "WKLEJ (Ctrl+V)"},
    {"WKLEJBLOK", "", "PASTEBLOCK", "WKLEJBLOK (Ctrl+Shift+V)"},
    {"WKLEJORYG", "", "PASTEORIG", "WKLEJORYG"},
    {"PRZETNIJ", "TR", "TRIM", "PRZETNIJ (TR)", {"UTNIJ"}},
    {"WYDŁUŻ", "EX", "EXTEND", "WYDŁUŻ (EX)", {"PRZEDŁUŻ"}},
    {"PRZERWIJ", "BR", "BREAK", "PRZERWIJ (BR)"},
    {"PRZERWIJPUNKT", "BRP", "BREAKATPOINT", "PRZERWIJPUNKT (BRP)"},
    {"POŁĄCZ", "J", "JOIN", "POŁĄCZ (J)"},
    {"FAZUJ", "CHA", "CHAMFER", "FAZUJ (CHA)"},
    {"ZAOKRĄGL", "F", "FILLET", "ZAOKRĄGL (F)", {"ZAOKRĄGLIJ"}},
    {"ROZBIJ", "X", "EXPLODE", "ROZBIJ (X)"},
    {"WYMIAR", "", "DIM", "WYMIAR"},
    {"WYMLINIOWY", "DLI", "DIMLINEAR", "WYMLINIOWY (DLI)", {"WYMLIN", "WYMZESP"}},
    {"WYMNORMALNY", "DAL", "DIMALIGNED", "WYMNORMALNY (DAL)", {"WYMNORM"}},
    {"WYMPROMIEŃ", "DRA", "DIMRADIUS", "WYMPROMIEŃ (DRA)", {"WYMPROM"}},
    {"WYMŚREDNICA", "DDI", "DIMDIAMETER", "WYMŚREDNICA (DDI)", {"WYMŚRED"}},
    {"WYMKĄT", "DAN", "DIMANGULAR", "WYMKĄT (DAN)"},
    {"WYMBAZA", "DBA", "DIMBASELINE", "WYMBAZA (DBA)"},
    {"WYMSZEREG", "DCO", "DIMCONTINUE", "WYMSZEREG (DCO)", {"WYMKONT"}},
    {"WLODN", "MLD", "MLEADER", "WLODN (MLD)", {"_LEADER", "LE"}},
    {"STYL", "ST", "STYLE", "STYL (ST)"},
    {"O_PROGRAMIE", "", "ABOUT", "O_PROGRAMIE", {"INFORMACJE"}},
    {"STYLWYM", "D", "DIMSTYLE", "STYLWYM (D)", {"_DDIM"}},
    {"STYLTABELI", "TS", "TABLESTYLE", "STYLTABELI (TS)"},
    {"WARSTWA", "LA", "LAYER", "WARSTWA (LA)"},
    {"WARSTWABIEŻ", "", "LAYMCUR", "WARSTWABIEŻ"},
    {"SKRYPT", "SCR", "SCRIPT", "SKRYPT (SCR)"},
    {"WARSTWAPOPRZ", "", "LAYERP", "WARSTWAPOPRZ"},
    {"WYŁĄCZWARSTWĘ", "", "LAYOFF", "WYŁĄCZWARSTWĘ"},
    {"WŁĄCZWSZYSTKIE", "", "LAYON", "WŁĄCZWSZYSTKIE"},
    {"ZAMROŹWARSTWĘ", "", "LAYFRZ", "ZAMROŹWARSTWĘ"},
    {"ROZMROŹWSZYSTKIE", "", "LAYTHW", "ROZMROŹWSZYSTKIE"},
    {"ZABLOKUJWARSTWĘ", "", "LAYLCK", "ZABLOKUJWARSTWĘ"},
    {"ODBLOKUJWARSTWĘ", "", "LAYULK", "ODBLOKUJWARSTWĘ"},
    {"IZOLUJWARSTWĘ", "", "LAYISO", "IZOLUJWARSTWĘ", {"WARIZO"}},
    {"ODIZOLUJWARSTWĘ", "", "LAYUNISO", "ODIZOLUJWARSTWĘ"},
    {"ZMIEŃNAWARSTWĘBIEŻ", "", "LAYCUR", "ZMIEŃNAWARSTWĘBIEŻ"},
    {"DOPASUJWARSTWĘ", "", "LAYMCH", "DOPASUJWARSTWĘ"},
    {"SCALWARSTWY", "", "LAYMRG", "SCALWARSTWY"},
    {"USUŃWARSTWĘ", "", "LAYDEL", "USUŃWARSTWĘ"},
    {"KOPIUJNAWARSTWĘ", "", "COPYTOLAYER", "KOPIUJNAWARSTWĘ"},
    {"IZOLUJWRZUTNI", "", "LAYVPI", "IZOLUJWRZUTNI"},
    {"SPACERWARSTW", "", "LAYWALK", "SPACERWARSTW"},
    {"STANWARSTW", "", "LAYERSTATE", "STANWARSTW"},
    {"PRZYGASZANIE", "", "LAYLOCKFADECTL", "PRZYGASZANIE"},
    {"JEDN", "JED", "UNITS", "JEDN (JED)", {"JEDNOSTKI", "UN"}},
    {"WŁAŚCIWOŚCIRYS", "", "DWGPROPS", "WŁAŚCIWOŚCIRYS", {"WŁAŚCIWOŚCIPROJEKTU", "TŁO"}},
    {"RODZAJLINII", "LT", "LINETYPE", "RODZAJLINII (LT)", {"RODZLIN"}},
    {"SKALARL", "LTS", "LTSCALE", "SKALARL (LTS)"},
    {"SZERLINII", "LW", "LWEIGHT", "SZERLINII (LW)", {"_LWDISPLAY"}},
    {"WŁAŚCIWOŚCI", "PR", "PROPERTIES", "WŁAŚCIWOŚCI (PR)", {"WŁ"}},
    {"SZYBKIWYBÓR", "", "QSELECT", "SZYBKIWYBÓR", {"SZYBWYB"}},
    {"DOPASUJ", "MA", "MATCHPROP", "DOPASUJ (MA)", {"UZGODNIJ"}},
    {"ZOOM", "Z", "ZOOM", "ZOOM (Z)", {"ZE", "ZOOMZAKRES"}},
    {"PAN", "P", "PAN", "PAN (P)"},
    {"SIATKA", "", "GRID", "SIATKA"},
    {"OSNAP", "OS", "OSNAP", "OSNAP (OS)"},
    {"ORTO", "", "ORTHO", "ORTO (F8)"},
    {"KALKULATOR", "QC", "QUICKCALC", "KALKULATOR (QC)"},
    {"OPCJE", "OP", "OPTIONS", "OPCJE (OP)", {"USTAWIENIA", "_SETTINGS"}},
    {"NOWY", "", "NEW", "NOWY (Ctrl+N)"},
    {"OTWÓRZ", "", "OPEN", "OTWÓRZ (Ctrl+O)"},
    {"ZAPISZ", "", "QSAVE", "ZAPISZ (Ctrl+S)", {"_SAVE"}},
    {"ZAPISZJAKO", "", "SAVEAS", "ZAPISZJAKO (Ctrl+Shift+S)"},
    {"ZAMKNIJ", "", "CLOSE", "ZAMKNIJ (Ctrl+F4)"},
    {"ZAMKNIJWSZYSTKO", "", "CLOSEALL", "ZAMKNIJWSZYSTKO"},
    // Typed but not offered as suggestions.
    {"COFNIJ", "U", "UNDO", "COFNIJ (U)", {}, false},
    {"PONÓW", "", "REDO", "PONÓW", {}, false},
    {"WYBIERZWSZYSTKO", "", "SELECTALL", "WYBIERZWSZYSTKO", {}, false},
});

/// `text` without the "_" of a typed name; other names have it when they are English.
bool isOtherName(const CommandInfo& info, std::string_view text, bool inEnglish) noexcept {
    return std::ranges::any_of(info.extraAliases, [&](std::string_view alias) {
        constexpr std::size_t kLongestShort = 3; // such as MV, the same in both languages
        const bool isEnglish = alias.starts_with('_');
        return !alias.empty() && alias.substr(isEnglish ? 1 : 0) == text && (isEnglish == inEnglish || alias.size() <= kLongestShort);
    });
}

bool hasName(const CommandInfo& info, std::string_view text, bool inEnglish) noexcept {
    return !text.empty()
        && (text == (inEnglish ? info.englishName : info.name) || text == info.shortAlias || isOtherName(info, text, inEnglish));
}

bool isEnglishProgram() noexcept {
    return core::text::language() == core::text::Language::English;
}

const CommandInfo* findNamed(std::span<const CommandInfo> commands, std::string_view text, bool inEnglish) noexcept {
    const auto found = std::ranges::find_if(commands, [&](const auto& info) { return hasName(info, text, inEnglish); });
    return found != commands.end() ? &*found : nullptr;
}

/// Short names made of the Polish one, e.g. RZ of RZUTNIA, are not.
bool isShortOfEnglish(const CommandInfo& info) noexcept {
    if (info.shortAlias.empty() || info.shortAlias == info.englishName) {
        return false;
    }
    std::size_t at = 0;
    for (const char c : info.englishName) {
        at += at < info.shortAlias.size() && info.shortAlias[at] == c ? 1U : 0U;
    }
    return at == info.shortAlias.size();
}

} // namespace

std::string_view shownName(const CommandInfo& command) noexcept {
    return isEnglishProgram() ? command.englishName : command.name;
}

std::string shownTitle(const CommandInfo& command) {
    if (!isEnglishProgram()) {
        return std::string{command.displayTitle};
    }
    std::string out{command.englishName};
    if (isShortOfEnglish(command)) {
        out += " (" + std::string{command.shortAlias} + ")";
    } else if (const auto keys = command.displayTitle.find("(Ctrl+"); keys != std::string_view::npos) {
        out += ' ';
        out += command.displayTitle.substr(keys);
    }
    return out;
}

std::span<const CommandInfo> standardCommands() noexcept {
    return kStandardCommands;
}

const CommandInfo* findCommand(std::span<const CommandInfo> commands, std::string_view upperText) noexcept {
    if (upperText.starts_with('_')) {
        return findNamed(commands, upperText.substr(1), true);
    }
    const auto* polish = findNamed(commands, upperText, false);
    return polish != nullptr ? polish : findNamed(commands, upperText, true);
}

const CommandInfo* findTypedCommand(std::span<const CommandInfo> commands, std::string_view upperText) noexcept {
    const bool underscore = upperText.starts_with('_');
    return findNamed(commands, upperText.substr(underscore ? 1 : 0), underscore || isEnglishProgram());
}

std::vector<const CommandInfo*> suggestCommands(
    std::span<const CommandInfo> commands,
    std::string_view upperQuery,
    std::size_t maxResults
) {
    const bool underscore = upperQuery.starts_with('_');
    const bool inEnglish = underscore || isEnglishProgram();
    if (underscore) {
        upperQuery.remove_prefix(1);
    }
    if (upperQuery.empty()) {
        return {};
    }

    std::vector<const CommandInfo*> wholeMatches; // so that Enter after M starts MOVE
    std::vector<const CommandInfo*> prefixMatches;
    std::vector<const CommandInfo*> substringMatches;
    for (const auto& info : commands) {
        const auto name = inEnglish ? info.englishName : info.name;
        if (!info.suggested) {
            continue;
        }
        if (hasName(info, upperQuery, inEnglish)) {
            wholeMatches.push_back(&info);
        } else if (name.starts_with(upperQuery) || info.shortAlias.starts_with(upperQuery)) {
            prefixMatches.push_back(&info);
        } else if (name.contains(upperQuery)) {
            substringMatches.push_back(&info);
        }
    }

    auto out = std::move(wholeMatches);
    out.insert(out.end(), prefixMatches.begin(), prefixMatches.end());
    out.insert(out.end(), substringMatches.begin(), substringMatches.end());
    out.resize(std::min(out.size(), maxResults));
    return out;
}

} // namespace microcad::tools
