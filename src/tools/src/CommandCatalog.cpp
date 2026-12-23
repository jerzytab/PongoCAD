#include <microcad/core/text/Language.hpp>
#include <microcad/tools/CommandCatalog.hpp>

#include <algorithm>
#include <utility>

namespace microcad::tools {

namespace {

constexpr std::array kStandardCommands = std::to_array<CommandInfo>({
    {"LINIA", "L", "LINE", "L", "LINIA (L)"},
    {"PLINIA", "PL", "PLINE", "PL", "PLINIA (PL)", {"_POLYLINE"}},
    {"PROSTA", "PRT", "XLINE", "XL", "PROSTA (PRT)"},
    {"PÓŁPROSTA", "", "RAY", "", "PÓŁPROSTA", {"PROMIEŃ"}},
    {"WIELOBOK", "WBO", "POLYGON", "POL", "WIELOBOK (WBO)"},
    {"PROSTOKĄT", "PRO", "RECTANG", "REC", "PROSTOKĄT (PRO)"},
    {"ŁUK", "U", "ARC", "A", "ŁUK (U)"},
    {"OKRĄG", "O", "CIRCLE", "C", "OKRĄG (O)"},
    {"CHMURKA", "", "REVCLOUD", "", "CHMURKA"},
    {"SPLAJN", "SPL", "SPLINE", "SPL", "SPLAJN (SPL)"},
    {"ELIPSA", "E", "ELLIPSE", "EL", "ELIPSA (E)"},
    {"ELIPSAŚRODEK", "ELS", "ELC", "", "ELIPSAŚRODEK (ELS)"},
    {"ŁUKELIPT", "ELU", "ELA", "", "ŁUKELIPT (ELU)"},
    {"BLOK", "B", "BLOCK", "B", "BLOK (B)"},
    {"WSTAW", "W", "INSERT", "I", "WSTAW (W)"},
    {"DEFATR", "ATR", "ATTDEF", "ATT", "DEFATR (ATR)"},
    {"BLOKI", "BL", "BLOCKS", "BL", "BLOKI (BL)"},
    {"ODNOŚNIKI", "ODN", "EXTERNALREFERENCES", "XR", "ODNOŚNIKI (ODN)", {"_XREF", "ODNOŚNIK"}},
    {"DOŁĄCZODNOŚNIK", "XD", "XATTACH", "XA", "DOŁĄCZODNOŚNIK (XD)"},
    {"PRZYTNIJODNOŚNIK", "PODN", "XCLIP", "XC", "PRZYTNIJODNOŚNIK (PODN)"},
    {"DOŁĄCZOBRAZ", "DOŁO", "IMAGEATTACH", "IAT", "DOŁĄCZOBRAZ (DOŁO)", {"OBRAZ", "_IMAGE"}},
    {"DOPASUJOBRAZ", "DOP", "FITIMAGE", "", "DOPASUJOBRAZ (DOP)", {"KALIBRUJOBRAZ"}},
    {"PRZYTNIJOBRAZ", "PRZO", "IMAGECLIP", "ICL", "PRZYTNIJOBRAZ (PRZO)"},
    {"BIBLIOTEKA", "BIB", "LIBRARY", "LIB", "BIBLIOTEKA (BIB)"},
    {"PACZKA", "PCK", "PACKAGE", "PCK", "PACZKA (PCK)"},
    {"MARKETPLACE", "MKT", "MARKETPLACE", "MKT", "MARKETPLACE (MKT)"},
    {"EDYTORBLOKU", "BE", "BEDIT", "BE", "EDYTORBLOKU (BE)", {"EDYTUJODN"}},
    {"ZAPISZBLOK", "BZP", "BSAVE", "BS", "ZAPISZBLOK (BZP)"},
    {"ZAMKNIJBLOK", "BZM", "BCLOSE", "BC", "ZAMKNIJBLOK (BZM)"},
    {"RZUTNIA", "RZ", "MVIEW", "MV", "RZUTNIA (RZ)", {"RZUTNIE1"}},
    {"NOWYUKŁAD", "", "LAYOUT", "", "NOWYUKŁAD", {"UKŁAD"}},
    {"USTAWIENIASTRONY", "", "PAGESETUP", "", "USTAWIENIASTRONY", {"STRONA"}},
    {"DRUKUJ", "KR", "PRINT", "", "DRUKUJ (Ctrl+P)", {"_PLOT"}},
    {"PODGLĄD", "", "PREVIEW", "", "PODGLĄD"},
    {"EKSPORTPDF", "PDF", "EXPORTPDF", "PDF", "EKSPORTPDF (PDF)", {"EKSPORTUJ"}},
    {"PUNKT", "PU", "POINT", "PO", "PUNKT (PU)"},
    {"PUNKTYWIELE", "PUW", "MULTIPLE", "", "PUNKTYWIELE (PUW)"},
    {"KRESKOWANIE", "KRE", "HATCH", "H", "KRESKOWANIE (KRE)", {"KRESKUJ"}},
    {"GRADIENT", "GD", "GRADIENT", "GD", "GRADIENT (GD)"},
    {"SKARPA", "SKP", "SLOPE", "", "SKARPA (SKP)", {"WAŁ", "GROBLA"}},
    {"PODZIEL", "POD", "DIVIDE", "DIV", "PODZIEL (POD)"},
    {"ZMIERZ", "ZMI", "MEASURE", "ME", "ZMIERZ (ZMI)"},
    {"ZMIERZGEOM", "ZMG", "MEASUREGEOM", "MEA", "ZMIERZGEOM (ZMG)"},
    {"ODLEG", "ODL", "DIST", "DI", "ODLEG (ODL)", {"ODLEGŁOŚĆ"}},
    {"POLE", "POL", "AREA", "AA", "POLE (POL)", {"POLEPOW"}},
    {"ZMIERZPROMIEŃ", "ZMP", "MEASURERADIUS", "MRA", "ZMIERZPROMIEŃ (ZMP)", {"ZAPYTANIEPROMIEŃ"}},
    {"ZMIERZKĄT", "ZMK", "MEASUREANGLE", "MAN", "ZMIERZKĄT (ZMK)", {"ZAPYTANIEKĄT"}},
    {"ID", "", "ID", "", "ID"},
    {"LISTA", "LI", "LIST", "LI", "LISTA (LI)", {"LS", "_LS"}},
    {"OBWIEDNIA", "OBW", "BOUNDARY", "BO", "OBWIEDNIA (OBW)"},
    {"PORZĄDEKRYS", "PW", "DRAWORDER", "DR", "PORZĄDEKRYS (PW)"},
    {"NAWIERZCH", "", "BRINGTOFRONT", "", "NAWIERZCH"},
    {"NASPÓD", "", "SENDTOBACK", "", "NASPÓD"},
    {"NADOBIEKT", "", "BRINGABOVE", "", "NADOBIEKT"},
    {"PODOBIEKT", "", "SENDUNDER", "", "PODOBIEKT"},
    {"REGION", "REG", "REGION", "REG", "REGION (REG)"},
    {"SUMA", "SUM", "UNION", "UNI", "SUMA (SUM)"},
    {"RÓŻNICA", "ROZ", "SUBTRACT", "SU", "RÓŻNICA (ROZ)"},
    {"ILOCZYN", "IL", "INTERSECT", "IN", "ILOCZYN (IL)"},
    {"TABELA", "TB", "TABLE", "TB", "TABELA (TB)"},
    {"TABEDYCJA", "", "TABLEDIT", "", "TABEDYCJA", {"_TABEDIT"}},
    {"WTEKST", "WT", "MTEXT", "T", "WTEKST (WT)", {"T"}},
    {"TEKSTEDYCJA", "EDT", "TEXTEDIT", "TED", "TEKSTEDYCJA (EDT)", {"ODREDAGUJ", "_DDEDIT"}},
    {"TEKST", "DT", "TEXT", "DT", "TEKST (DT)"},
    {"WYMAŻ", "WY", "ERASE", "E", "WYMAŻ (WY)", {"USUŃ"}},
    {"KOPIUJ", "K", "COPY", "CO", "KOPIUJ (K)"},
    {"LUSTRO", "LUS", "MIRROR", "MI", "LUSTRO (LUS)"},
    {"ODSUNIĘCIE", "OD", "OFFSET", "O", "ODSUNIĘCIE (OD)", {"ODSUŃ"}},
    {"SZYK", "SZ", "ARRAY", "AR", "SZYK (SZ)"},
    {"PRZESUŃ", "PRS", "MOVE", "M", "PRZESUŃ (PRS)"},
    {"OBRÓĆ", "OB", "ROTATE", "RO", "OBRÓĆ (OB)"},
    {"SKALA", "S", "SCALE", "SC", "SKALA (S)"},
    {"ROZCIĄGNIJ", "ROZC", "STRETCH", "S", "ROZCIĄGNIJ (ROZC)"},
    {"WYTNIJ", "", "CUTCLIP", "", "WYTNIJ (Ctrl+X)"},
    {"KOPIUJSCHOWEK", "", "COPYCLIP", "", "KOPIUJSCHOWEK (Ctrl+C)"},
    {"KOPIUJBAZ", "", "COPYBASE", "", "KOPIUJBAZ (Ctrl+Shift+C)"},
    {"WKLEJ", "", "PASTECLIP", "", "WKLEJ (Ctrl+V)"},
    {"WKLEJBLOK", "", "PASTEBLOCK", "", "WKLEJBLOK (Ctrl+Shift+V)"},
    {"WKLEJORYG", "", "PASTEORIG", "", "WKLEJORYG"},
    {"PRZETNIJ", "UT", "TRIM", "TR", "PRZETNIJ (UT)", {"UTNIJ"}},
    {"WYDŁUŻ", "WYD", "EXTEND", "EX", "WYDŁUŻ (WYD)", {"PRZEDŁUŻ", "PRZE"}},
    {"PRZERWIJ", "PRZ", "BREAK", "BR", "PRZERWIJ (PRZ)"},
    {"PRZERWIJPUNKT", "PRP", "BREAKATPOINT", "BRP", "PRZERWIJPUNKT (PRP)"},
    {"POŁĄCZ", "PO", "JOIN", "J", "POŁĄCZ (PO)", {"DO", "DOŁĄCZ"}},
    {"FAZUJ", "FA", "CHAMFER", "CHA", "FAZUJ (FA)"},
    {"ZAOKRĄGL", "ZA", "FILLET", "F", "ZAOKRĄGL (ZA)", {"ZAOKRĄGLIJ"}},
    {"ROZBIJ", "R", "EXPLODE", "X", "ROZBIJ (R)"},
    {"WYMIAR", "WYM", "DIM", "", "WYMIAR (WYM)"},
    {"WYMLINIOWY", "WL", "DIMLINEAR", "DLI", "WYMLINIOWY (WL)", {"WYMLIN", "WYMZESP"}},
    {"WYMNORMALNY", "WN", "DIMALIGNED", "DAL", "WYMNORMALNY (WN)", {"WYMNORM"}},
    {"WYMPROMIEŃ", "WR", "DIMRADIUS", "DRA", "WYMPROMIEŃ (WR)", {"WYMPROM"}},
    {"WYMŚREDNICA", "WD", "DIMDIAMETER", "DDI", "WYMŚREDNICA (WD)", {"WYMŚRED"}},
    {"WYMKĄT", "WK", "DIMANGULAR", "DAN", "WYMKĄT (WK)"},
    {"WYMBAZA", "WB", "DIMBASELINE", "DBA", "WYMBAZA (WB)"},
    {"WYMSZEREG", "WS", "DIMCONTINUE", "DCO", "WYMSZEREG (WS)", {"WYMKONT"}},
    {"WLODN", "WODN", "MLEADER", "MLD", "WLODN (WODN)", {"_LEADER", "_LE"}},
    {"STYL", "ST", "STYLE", "ST", "STYL (ST)"},
    {"O_PROGRAMIE", "", "ABOUT", "", "O_PROGRAMIE", {"INFORMACJE"}},
    {"STYLWYM", "WST", "DIMSTYLE", "D", "STYLWYM (WST)", {"_DDIM"}},
    {"STYLTABELI", "STT", "TABLESTYLE", "TS", "STYLTABELI (STT)"},
    {"WARSTWA", "WA", "LAYER", "LA", "WARSTWA (WA)"},
    {"WARSTWABIEŻ", "", "LAYMCUR", "", "WARSTWABIEŻ"},
    {"SKRYPT", "SKR", "SCRIPT", "SCR", "SKRYPT (SKR)"},
    {"WARSTWAPOPRZ", "", "LAYERP", "", "WARSTWAPOPRZ"},
    {"WYŁĄCZWARSTWĘ", "", "LAYOFF", "", "WYŁĄCZWARSTWĘ"},
    {"WŁĄCZWSZYSTKIE", "", "LAYON", "", "WŁĄCZWSZYSTKIE"},
    {"ZAMROŹWARSTWĘ", "", "LAYFRZ", "", "ZAMROŹWARSTWĘ"},
    {"ROZMROŹWSZYSTKIE", "", "LAYTHW", "", "ROZMROŹWSZYSTKIE"},
    {"ZABLOKUJWARSTWĘ", "", "LAYLCK", "", "ZABLOKUJWARSTWĘ"},
    {"ODBLOKUJWARSTWĘ", "", "LAYULK", "", "ODBLOKUJWARSTWĘ"},
    {"IZOLUJWARSTWĘ", "", "LAYISO", "", "IZOLUJWARSTWĘ", {"WARIZO"}},
    {"ODIZOLUJWARSTWĘ", "", "LAYUNISO", "", "ODIZOLUJWARSTWĘ"},
    {"ZMIEŃNAWARSTWĘBIEŻ", "", "LAYCUR", "", "ZMIEŃNAWARSTWĘBIEŻ"},
    {"DOPASUJWARSTWĘ", "", "LAYMCH", "", "DOPASUJWARSTWĘ"},
    {"SCALWARSTWY", "", "LAYMRG", "", "SCALWARSTWY"},
    {"USUŃWARSTWĘ", "", "LAYDEL", "", "USUŃWARSTWĘ"},
    {"KOPIUJNAWARSTWĘ", "", "COPYTOLAYER", "", "KOPIUJNAWARSTWĘ"},
    {"IZOLUJWRZUTNI", "", "LAYVPI", "", "IZOLUJWRZUTNI"},
    {"SPACERWARSTW", "", "LAYWALK", "", "SPACERWARSTW"},
    {"STANWARSTW", "WAST", "LAYERSTATE", "", "STANWARSTW (WAST)"},
    {"PRZYGASZANIE", "", "LAYLOCKFADECTL", "", "PRZYGASZANIE"},
    {"JEDN", "JED", "UNITS", "UN", "JEDN (JED)", {"JEDNOSTKI"}},
    {"WŁAŚCIWOŚCIRYS", "", "DWGPROPS", "", "WŁAŚCIWOŚCIRYS", {"WŁAŚCIWOŚCIPROJEKTU", "TŁO"}},
    {"RODZAJLINII", "RL", "LINETYPE", "LT", "RODZAJLINII (RL)", {"RODZLIN"}},
    {"SKALARL", "RLS", "LTSCALE", "LTS", "SKALARL (RLS)"},
    {"SZERLINII", "SL", "LWEIGHT", "LW", "SZERLINII (SL)", {"_LWDISPLAY"}},
    {"WŁAŚCIWOŚCI", "CE", "PROPERTIES", "PR", "WŁAŚCIWOŚCI (CE)", {"WŁ"}},
    {"SZYBKIWYBÓR", "", "QSELECT", "", "SZYBKIWYBÓR", {"SZYBWYB"}},
    {"DOPASUJ", "UZG", "MATCHPROP", "MA", "DOPASUJ (UZG)", {"UZGODNIJ"}},
    {"ZOOM", "Z", "ZOOM", "Z", "ZOOM (Z)", {"ZE", "_ZE", "ZOOMZAKRES"}},
    {"PAN", "P", "PAN", "P", "PAN (P)"},
    {"SIATKA", "", "GRID", "", "SIATKA"},
    {"OSNAP", "OS", "OSNAP", "OS", "OSNAP (OS)"},
    {"ORTO", "", "ORTHO", "", "ORTO (F8)"},
    {"KALKULATOR", "QC", "QUICKCALC", "QC", "KALKULATOR (QC)"},
    {"OPCJE", "OP", "OPTIONS", "OP", "OPCJE (OP)", {"USTAWIENIA", "_SETTINGS"}},
    {"NOWY", "", "NEW", "", "NOWY (Ctrl+N)"},
    {"OTWÓRZ", "", "OPEN", "", "OTWÓRZ (Ctrl+O)"},
    {"ZAPISZ", "", "QSAVE", "", "ZAPISZ (Ctrl+S)", {"_SAVE"}},
    {"ZAPISZJAKO", "", "SAVEAS", "", "ZAPISZJAKO (Ctrl+Shift+S)"},
    {"ZAMKNIJ", "", "CLOSE", "", "ZAMKNIJ (Ctrl+F4)"},
    {"ZAMKNIJWSZYSTKO", "", "CLOSEALL", "", "ZAMKNIJWSZYSTKO"},
    // Typed but not offered as suggestions.
    {"COFNIJ", "COF", "UNDO", "U", "COFNIJ (COF)", {}, false},
    {"PONÓW", "", "REDO", "", "PONÓW", {}, false},
    {"WYBIERZWSZYSTKO", "", "SELECTALL", "", "WYBIERZWSZYSTKO", {}, false},
});

/// `text` is without the "_" of a typed name; English names of the table have it.
bool isOtherName(const CommandInfo& info, std::string_view text, bool inEnglish) noexcept {
    return std::ranges::any_of(info.extraAliases, [&](std::string_view alias) {
        const bool isEnglish = alias.starts_with('_');
        return isEnglish == inEnglish && alias.substr(isEnglish ? 1 : 0) == text;
    });
}

bool hasName(const CommandInfo& info, std::string_view text, bool inEnglish) noexcept {
    return !text.empty()
        && (text == (inEnglish ? info.englishName : info.name) || text == (inEnglish ? info.englishShort : info.shortAlias)
            || isOtherName(info, text, inEnglish));
}

bool isEnglishProgram() noexcept {
    return core::text::language() == core::text::Language::English;
}

const CommandInfo* findNamed(std::span<const CommandInfo> commands, std::string_view text, bool inEnglish) noexcept {
    const auto found = std::ranges::find_if(commands, [&](const auto& info) { return hasName(info, text, inEnglish); });
    return found != commands.end() ? &*found : nullptr;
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
    if (!command.englishShort.empty()) {
        out += " (" + std::string{command.englishShort} + ")";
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

    std::vector<const CommandInfo*> wholeMatches; // so that Enter after K starts KOPIUJ
    std::vector<const CommandInfo*> prefixMatches;
    std::vector<const CommandInfo*> substringMatches;
    for (const auto& info : commands) {
        const auto name = inEnglish ? info.englishName : info.name;
        const auto shortName = inEnglish ? info.englishShort : info.shortAlias;
        if (!info.suggested) {
            continue;
        }
        if (hasName(info, upperQuery, inEnglish)) {
            wholeMatches.push_back(&info);
        } else if (name.starts_with(upperQuery) || shortName.starts_with(upperQuery)) {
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
