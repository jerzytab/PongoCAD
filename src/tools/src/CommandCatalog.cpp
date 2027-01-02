#include <pongocad/core/text/Language.hpp>
#include <pongocad/tools/CommandCatalog.hpp>

#include <algorithm>
#include <utility>

namespace pongocad::tools {

namespace {

constexpr std::array kStandardCommands = std::to_array<CommandInfo>({
    {"LINE", "L", "LINIA", "L"},
    {"PLINE", "PL", "PLINIA", "PL", {"_POLYLINE"}},
    {"XLINE", "XL", "PROSTA", "PRT"},
    {"RAY", "", "PÓŁPROSTA", "", {"PROMIEŃ"}},
    {"POLYGON", "POL", "WIELOBOK", "WBO"},
    {"RECTANG", "REC", "PROSTOKĄT", "PRO"},
    {"ARC", "A", "ŁUK", "U"},
    {"CIRCLE", "C", "OKRĄG", "O"},
    {"REVCLOUD", "", "CHMURKA", ""},
    {"DONUT", "DO", "PIERŚCIEŃ", "PIE"},
    {"SOLID", "SO", "CZWOROKĄT", "CZW", {"_TRACE"}},
    {"MLINE", "ML", "MLINIA", "MLI", {"MULTILINIA"}},
    {"WIPEOUT", "WI", "PRZYKRYCIE", "PRZY"},
    {"SPLINE", "SPL", "SPLAJN", "SPL"},
    {"ELLIPSE", "EL", "ELIPSA", "E"},
    {"ELC", "", "ELIPSAŚRODEK", "ELS"},
    {"ELA", "", "ŁUKELIPT", "ELU"},
    {"BLOCK", "B", "BLOK", "B"},
    {"INSERT", "I", "WSTAW", "W"},
    {"ATTDEF", "ATT", "DEFATR", "ATR"},
    {"EATTEDIT", "", "EDATRYB", "EDA"},
    {"ATTEDIT", "ATE", "ZMIEŃATRYBUTY", ""},
    {"BATTMAN", "", "MENATRYB", ""},
    {"BLOCKDESC", "", "OPISBLOKU", ""},
    {"BLOCKS", "BL", "BLOKI", "BL"},
    {"WBLOCK", "W", "PISZBLOK", "PB"},
    {"EXTERNALREFERENCES", "XR", "ODNOŚNIKI", "ODN", {"_XREF", "ODNOŚNIK"}},
    {"XATTACH", "XA", "DOŁĄCZODNOŚNIK", "XD"},
    {"XBIND", "XB", "USTALODNOŚNIK", ""},
    {"XCLIP", "XC", "PRZYTNIJODNOŚNIK", "PODN"},
    {"XCLIPFRAME", "", "RAMKAODNOŚNIKA", ""},
    {"IMAGEATTACH", "IAT", "DOŁĄCZOBRAZ", "DOŁO", {"OBRAZ", "_IMAGE"}},
    {"PDFATTACH", "", "DOŁĄCZPDF", ""},
    {"FITIMAGE", "", "DOPASUJOBRAZ", "DOP", {"KALIBRUJOBRAZ"}},
    {"IMAGEADJUST", "IAD", "REGULUJOBRAZ", "", {"_PDFADJUST"}},
    {"IMAGECLIP", "ICL", "PRZYTNIJOBRAZ", "PRZO", {"_PDFCLIP"}},
    {"IMAGEFRAME", "", "RAMKAOBRAZU", ""},
    {"IMAGEQUALITY", "", "JAKOŚĆOBRAZU", ""},
    {"TRANSPARENCY", "", "PRZEZROCZYSTOŚĆOBRAZU", ""},
    {"LIBRARY", "LIB", "BIBLIOTEKA", "BIB"},
    {"PACKAGE", "PCK", "PACZKA", "PCK"},
    {"MARKETPLACE", "MKT", "MARKETPLACE", "MKT"},
    {"BEDIT", "BE", "EDYTORBLOKU", "BE", {"EDYTUJODN"}},
    {"BSAVE", "BS", "ZAPISZBLOK", "BZP"},
    {"BCLOSE", "BC", "ZAMKNIJBLOK", "BZM"},
    {"BPARAMETER", "PARAM", "PARAMETRBLOKU", "PAB", {"BPARAMETR", "DŁUGOŚĆBLOKU"}},
    {"BACTION", "AC", "DZIAŁANIEBLOKU", "DZB", {"BDZIAŁANIE", "ROZCIĄGANIEBLOKU"}},
    {"GEOMCONSTRAINT", "GCON", "WIĄZANIEGEOM", "WIG", {"WIĄZANIE", "WIĄZGEOM"}},
    {"DIMCONSTRAINT", "DCON", "WIĄZANIEWYM", "WIW", {"WIĄZWYM"}},
    {"AUTOCONSTRAIN", "", "WIĄZANIAAUTO", "WIA", {"AUTOWIĄZANIE"}},
    {"PARAMETERS", "PAR", "PARAMETRY", "PAR"},
    {"CONSTRAINTBAR", "CBAR", "PASEKWIĄZAŃ", "PWI"},
    {"DELCONSTRAINT", "DELCON", "USUŃWIĄZANIA", "WIU", {"USUŃWIĄZANIE"}},
    {"BLOCKPARAMETERS", "", "PARAMETRYBLOKU", "", {"DŁUGOŚCIBLOKU"}},
    {"BLOOKUPTABLE", "BTABLE", "LISTAROZMIARÓW", "BTABELA"},
    {"BVSTATE", "BVS", "WYGLĄDYBLOKU", "WYB", {"BWSTAN"}},
    {"BVSHOW", "", "POKAŻWWYGLĄDZIE", "", {"BWPOKAŻ"}},
    {"BVHIDE", "", "UKRYJWWYGLĄDZIE", "", {"BWUKRYJ"}},
    {"BLISTGRIP", "", "UCHWYTLISTY", ""},
    {"BVMODE", "", "INNEWYGLĄDY", ""},
    {"MVIEW", "MV", "RZUTNIA", "RZ"},
    {"MSPACE", "MS", "OBSZARM", "OM"},
    {"PSPACE", "PS", "OBSZARP", ""},
    {"VPORTS", "", "RZUTNIE", ""},
    {"NAMEDVPORTS", "", "NAZWANERZUTNIE", ""},
    {"VPORTS1", "", "RZUTNIE1", "", {}, false},
    {"VPORTS2", "", "RZUTNIE2", "", {}, false},
    {"VPORTS3", "", "RZUTNIE3", "", {}, false},
    {"VPORTS4", "", "RZUTNIE4", "", {}, false},
    {"LAYOUT", "", "NOWYUKŁAD", "", {"UKŁAD"}},
    {"LAYOUTTEMPLATE", "", "UKŁADZSZABLONU", ""},
    {"HYPERLINK", "", "HIPERŁĄCZE", ""},
    {"NOTE", "", "UWAGA", ""},
    {"NOTES", "", "UWAGI", ""},
    {"CANNOSCALE", "", "SKALAOPISU", ""},
    {"ANNOALLVISIBLE", "", "OPISYWIDOCZNE", ""},
    {"ANNOAUTOSCALE", "", "OPISYAUTOSKALA", ""},
    {"OBJECTSCALE", "", "SKALAOBIEKTU", ""},
    {"VPCLIP", "", "PRZYTNIJRZUTNIĘ", ""},
    {"AIOBJECTSCALEADD", "", "DODAJSKALĘ", ""},
    {"AIOBJECTSCALEREMOVE", "", "USUŃSKALĘ", ""},
    {"PAGESETUP", "", "USTAWIENIASTRONY", "", {"STRONA"}},
    {"PRINT", "", "DRUKUJ", "KR", {"_PLOT"}},
    {"PREVIEW", "", "PODGLĄD", ""},
    {"EXPORT", "EXP", "EKSPORTUJ", "EKS"},
    {"EXPORTPDF", "PDF", "EKSPORTPDF", "PDF"},
    {"EXPORTDXF", "", "EKSPORTDXF", "", {"_DXFOUT"}},
    {"EXPORTDWG", "", "EKSPORTDWG", ""},
    {"IMPORT", "", "IMPORTUJ", "", {"_DXFIN"}},
    {"PURGE", "PU", "CZYŚĆ", "CZ", {"OCZYŚĆ", "WYCZYŚĆ"}},
    {"FIND", "", "ZNAJDŹ", "ZN", {"ZAMIEŃ"}},
    {"AUDIT", "", "SPRAWDŹ", "", {"TESTUJ"}},
    {"REPEATS", "", "POWTÓRZENIA", ""},
    {"COMPARE", "", "PORÓWNAJ", ""},
    {"ETRANSMIT", "", "SPAKUJ", ""},
    {"PUBLISH", "", "OPUBLIKUJ", "", {"PUBLIKUJ"}},
    {"SELECTLAYOUTS", "", "ZAZNACZUKŁADY", ""},
    {"POINT", "PO", "PUNKT", "PU"},
    {"MULTIPLE", "", "PUNKTYWIELE", "PUW"},
    {"HATCH", "H", "KRESKOWANIE", "KRE", {"KRESKUJ"}},
    {"GRADIENT", "GD", "GRADIENT", "GD"},
    {"SLOPE", "", "SKARPA", "SKP", {"WAŁ", "GROBLA"}},
    {"DIVIDE", "DIV", "PODZIEL", "POD"},
    {"MEASURE", "ME", "ZMIERZ", "ZMI"},
    {"MEASUREGEOM", "MEA", "ZMIERZGEOM", "ZMG"},
    {"DIST", "DI", "ODLEG", "ODL", {"ODLEGŁOŚĆ"}},
    {"AREA", "AA", "POLE", "POL", {"POLEPOW"}},
    {"MEASURERADIUS", "MRA", "ZMIERZPROMIEŃ", "ZMP", {"ZAPYTANIEPROMIEŃ"}},
    {"MEASUREANGLE", "MAN", "ZMIERZKĄT", "ZMK", {"ZAPYTANIEKĄT"}},
    {"ID", "", "ID", ""},
    {"LIST", "LI", "LISTA", "LI", {"LS", "_LS"}},
    {"BOUNDARY", "BO", "OBWIEDNIA", "OBW"},
    {"DRAWORDER", "DR", "PORZĄDEKRYS", "PW"},
    {"BRINGTOFRONT", "", "NAWIERZCH", ""},
    {"SENDTOBACK", "", "NASPÓD", ""},
    {"BRINGABOVE", "", "NADOBIEKT", ""},
    {"SENDUNDER", "", "PODOBIEKT", ""},
    {"REGION", "REG", "REGION", "REG"},
    {"UNION", "UNI", "SUMA", "SUM"},
    {"SUBTRACT", "SU", "RÓŻNICA", "ROZ"},
    {"INTERSECT", "IN", "ILOCZYN", "IL"},
    {"TABLE", "TB", "TABELA", "TB"},
    {"TABLEDIT", "", "TABEDYCJA", "", {"_TABEDIT"}},
    {"MTEXT", "T", "WTEKST", "WT", {"T"}},
    {"FIELD", "", "WSTAWPOLE", ""},
    {"UPDATEFIELD", "", "AKTUALIZUJPOLE", ""},
    {"TEXTEDIT", "TED", "TEKSTEDYCJA", "EDT", {"ODREDAGUJ", "_DDEDIT"}},
    {"TEXT", "DT", "TEKST", "DT"},
    {"ERASE", "E", "WYMAŻ", "WY", {"USUŃ"}},
    {"COPY", "CO", "KOPIUJ", "K"},
    {"MIRROR", "MI", "LUSTRO", "LUS"},
    {"OFFSET", "O", "ODSUNIĘCIE", "OD", {"ODSUŃ"}},
    {"ARRAY", "AR", "SZYK", "SZ"},
    {"ARRAYCLASSIC", "", "SZYKKLAS", ""},
    {"MOVE", "M", "PRZESUŃ", "PRS"},
    {"ROTATE", "RO", "OBRÓĆ", "OB"},
    {"SCALE", "SC", "SKALA", "S"},
    {"ALIGN", "AL", "DOPASUJPOŁOŻENIE", "DPO"},
    {"GROUP", "G", "GRUPA", "G", {"GRUPUJ"}},
    {"UNGROUP", "UNG", "ROZGRUPUJ", "RG"},
    {"CLASSICGROUP", "", "GRUPY", "", {"GROUPS"}},
    {"PICKSTYLE", "", "WYBÓRGRUP", ""},
    {"STRETCH", "S", "ROZCIĄGNIJ", "ROZC"},
    {"CUTCLIP", "", "WYTNIJ", ""},
    {"COPYCLIP", "", "KOPIUJSCHOWEK", ""},
    {"COPYBASE", "", "KOPIUJBAZ", ""},
    {"PASTECLIP", "", "WKLEJ", ""},
    {"PASTEBLOCK", "", "WKLEJBLOK", ""},
    {"PASTEORIG", "", "WKLEJORYG", ""},
    {"TRIM", "TR", "PRZETNIJ", "UT", {"UTNIJ"}},
    {"EXTEND", "EX", "WYDŁUŻ", "WYD"},
    {"LENGTHEN", "LEN", "PRZEDŁUŻ", "PRZE"},
    {"BREAK", "BR", "PRZERWIJ", "PRZ"},
    {"BREAKATPOINT", "BRP", "PRZERWIJPUNKT", "PRP"},
    {"JOIN", "J", "POŁĄCZ", "PO", {"DO", "DOŁĄCZ"}},
    {"PEDIT", "PE", "EDPLIN", "EP"},
    {"MLEDIT", "", "EDMLINIA", "EMLI"},
    {"SPLINEDIT", "SPE", "EDSPLAJN", "ESP"},
    {"HATCHEDIT", "HE", "EDKRESK", "EKR"},
    {"SETBYLAYER", "", "JAKWARSTWA", "JWA"},
    {"CHSPACE", "", "ZMIEŃOBSZAR", "ZOB"},
    {"SCALETEXT", "", "SKALUJTEKST", ""},
    {"JUSTIFYTEXT", "", "WYRÓWNAJTEKST", ""},
    {"TEXTALIGN", "", "TEKSTYWLINII", "TWL"},
    {"CHAMFER", "CHA", "FAZUJ", "FA"},
    {"FILLET", "F", "ZAOKRĄGL", "ZA", {"ZAOKRĄGLIJ"}},
    {"BLEND", "BLE", "ZESPÓLKRZYWE", "ZK", {"POŁĄCZKRZYWE"}},
    {"EXPLODE", "X", "ROZBIJ", "R"},
    {"DIM", "", "WYMIAR", "WYM"},
    {"DIMLINEAR", "DLI", "WYMLINIOWY", "WL", {"WYMLIN", "WYMZESP"}},
    {"DIMALIGNED", "DAL", "WYMNORMALNY", "WN", {"WYMNORM"}},
    {"DIMRADIUS", "DRA", "WYMPROMIEŃ", "WR", {"WYMPROM"}},
    {"DIMDIAMETER", "DDI", "WYMŚREDNICA", "WD", {"WYMŚRED"}},
    {"DIMANGULAR", "DAN", "WYMKĄT", "WK"},
    {"DIMBASELINE", "DBA", "WYMBAZA", "WB"},
    {"DIMCONTINUE", "DCO", "WYMSZEREG", "WS", {"WYMKONT"}},
    {"DIMARC", "DAR", "WYMŁUK", "WŁU"},
    {"DIMORDINATE", "DOR", "WYMWSPÓŁ", "WWS", {"WYMWSP"}},
    {"DIMJOGGED", "DJO", "WYMZAŁAMANY", "WZA", {"WYMUCIĘTY"}},
    {"QDIM", "", "SWYMIAR", "SWY", {"SZYBKIWYMIAR"}},
    {"DIMCENTER", "DCE", "WYMCENTRUM", "WCE", {"WYMŚRODEK"}},
    {"DIMSPACE", "", "WYMODSTĘP", "WOD", {"WYMODSTĘPY"}},
    {"DIMBREAK", "", "WYMPRZERWIJ", "WPR"},
    {"DIMOBLIQUE", "", "WYMPOCHYL", "WPO"},
    {"DIMTEXTHOME", "", "WYMTEKSTDOMYŚLNY", ""},
    {"DIMTEXTANGLE", "", "WYMTEKSTKĄT", ""},
    {"DIMTEXTLEFT", "", "WYMTEKSTLEWO", ""},
    {"DIMTEXTCENTER", "", "WYMTEKSTŚRODEK", ""},
    {"DIMTEXTRIGHT", "", "WYMTEKSTPRAWO", ""},
    {"DIMUPDATE", "", "WYMAKTUALIZUJ", "WAK"},
    {"DIMREASSOCIATE", "DRE", "WYMSKOJARZ", "WSK"},
    {"DIMDISASSOCIATE", "DDA", "WYMODŁĄCZ", "WOŁ"},
    {"MLEADER", "MLD", "WLODN", "WODN", {"_LEADER", "_LE"}},
    {"STYLE", "ST", "STYL", "ST"},
    {"HELP", "?", "POMOC", "?"},
    {"SEARCH", "", "SZUKAJ", ""},
    {"ABOUT", "", "O_PROGRAMIE", "", {"INFORMACJE"}},
    {"DIMSTYLE", "D", "STYLWYM", "WST", {"_DDIM"}},
    {"TABLESTYLE", "TS", "STYLTABELI", "STT"},
    {"MLEADERALIGN", "MLA", "WYRÓWNAJWLODN", ""},
    {"AIMLEADEREDITADD", "MLE", "DODAJLINIĘWLODN", "", {"_MLEADEREDIT"}},
    {"AIMLEADEREDITREMOVE", "", "USUŃLINIĘWLODN", ""},
    {"MLEADERCOLLECT", "MLC", "ZBIERZWLODN", ""},
    {"MLEADERSTYLE", "MLS", "STYLWLODN", "STW"},
    {"MLSTYLE", "", "STYLMLINII", "STM"},
    {"COLOR", "COL", "KOLOR", "KOL"},
    {"PTYPE", "", "STYLPUNKTU", "", {"_DDPTYPE", "_PDMODE", "_PDSIZE"}},
    {"SCALELISTEDIT", "", "LISTASKAL", ""},
    {"DATASETS", "", "ZESTAWYDANYCH", ""},
    {"MAPSYSTEM", "", "UKŁADMAPY", ""},
    {"MAPCONVERT", "", "PRZELICZMAPĘ", ""},
    {"MAP", "", "MAPA", ""},
    {"MAPADD", "", "DODAJMAPĘ", ""},
    {"MAPSERVICE", "", "MAPAZSIECI", ""},
    {"MAPPLOT", "", "ZNAJDŹDZIAŁKĘ", ""},
    {"MAPAREA", "", "OBSZARPROJEKTU", ""},
    {"MAPZOOM", "", "POKAŻMAPĘ", ""},
    {"MAPIDENTIFY", "", "IDENTYFIKUJMAPĘ", ""},
    {"MAPTAKE", "", "PRZEJMIJMAPĘ", ""},
    {"MAPFIELDS", "", "POLAMAPY", ""},
    {"MAPEXPORT", "", "EKSPORTUJMAPĘ", ""},
    {"RENAME", "REN", "ZMIEŃNAZWĘ", "ZNA"},
    {"LAYER", "LA", "WARSTWA", "WA"},
    {"LAYMCUR", "", "WARSTWABIEŻ", ""},
    {"SCRIPT", "SCR", "SKRYPT", "SKR"},
    {"LAYERP", "", "WARSTWAPOPRZ", ""},
    {"LAYOFF", "", "WYŁĄCZWARSTWĘ", ""},
    {"LAYON", "", "WŁĄCZWSZYSTKIE", ""},
    {"LAYFRZ", "", "ZAMROŹWARSTWĘ", ""},
    {"LAYTHW", "", "ROZMROŹWSZYSTKIE", ""},
    {"LAYLCK", "", "ZABLOKUJWARSTWĘ", ""},
    {"LAYULK", "", "ODBLOKUJWARSTWĘ", ""},
    {"LAYISO", "", "IZOLUJWARSTWĘ", "", {"WARIZO"}},
    {"LAYUNISO", "", "ODIZOLUJWARSTWĘ", ""},
    {"LAYCUR", "", "ZMIEŃNAWARSTWĘBIEŻ", ""},
    {"LAYMCH", "", "DOPASUJWARSTWĘ", ""},
    {"LAYMRG", "", "SCALWARSTWY", ""},
    {"LAYDEL", "", "USUŃWARSTWĘ", ""},
    {"COPYTOLAYER", "", "KOPIUJNAWARSTWĘ", ""},
    {"LAYVPI", "", "IZOLUJWRZUTNI", ""},
    {"LAYWALK", "", "SPACERWARSTW", ""},
    {"LAYERSTATE", "", "STANWARSTW", "WAST"},
    {"LAYLOCKFADECTL", "", "PRZYGASZANIE", ""},
    {"UNITS", "UN", "JEDN", "JED", {"JEDNOSTKI"}},
    {"UCS", "", "LUW", ""},
    {"UCSORIGIN", "", "LUWPOCZĄTEK", "", {}, false},
    {"UCSOBJECT", "", "LUWOBIEKT", "", {}, false},
    {"UCSROTATE", "", "LUWOBRÓT", "", {}, false},
    {"UCSAXISX", "", "LUWOŚX", "", {}, false},
    {"UCSAXISY", "", "LUWOŚY", "", {}, false},
    {"UCSVIEW", "", "LUWWIDOK", "", {}, false},
    {"UCSSAVE", "", "LUWZAPISZ", "", {}, false},
    {"PLAN", "", "PLAN", "", {"LUWBIEŻĄCY"}},
    {"PLANWORLD", "", "PLANGLOBALNY", "", {}, false},
    {"UCSMAN", "", "MENLUW", "", {"LUWNAZWANE"}},
    {"UCSPREVIOUS", "", "LUWPOPRZEDNI", "", {}, false},
    {"UCSWORLD", "", "LUWGLOBALNY", "", {}, false},
    {"DWGPROPS", "", "WŁAŚCIWOŚCIRYS", "", {"WŁAŚCIWOŚCIPROJEKTU", "TŁO"}},
    {"LINETYPE", "LT", "RODZAJLINII", "RL", {"RODZLIN"}},
    {"LTSCALE", "LTS", "SKALARL", "RLS"},
    {"LWEIGHT", "LW", "SZERLINII", "SL", {"_LWDISPLAY"}},
    {"PROPERTIES", "PR", "WŁAŚCIWOŚCI", "CE", {"WŁ"}},
    {"DATAEXTRACTION", "DX", "WYODRDANE", "WDA", {"ZESTAWIENIE"}},
    {"QSELECT", "", "SZYBKIWYBÓR", "", {"SZYBWYB"}},
    {"FILTER", "FI", "FILTR", "FI"},
    {"FS", "", "ZAZNACZSTYCZNE", "ZS", {"ZAZNACZSTYKAJĄCE", "_FSMODE"}},
    {"HIDEOBJECTS", "", "UKRYJOBIEKTY", "UO"},
    {"ISOLATEOBJECTS", "", "IZOLUJOBIEKTY", "IO", {"_ISOLATE"}},
    {"UNISOLATEOBJECTS", "", "POKAŻOBIEKTY", "", {"_UNISOLATE", "_UNHIDE"}},
    {"MATCHPROP", "MA", "DOPASUJ", "UZG", {"UZGODNIJ"}},
    {"ZOOM", "Z", "ZOOM", "Z"},
    {"ZOOMEXTENTS", "ZE", "ZOOMZAKRES", "ZE"},
    {"ZOOMWINDOW", "ZW", "ZOOMOKNO", "ZO"},
    {"ZOOMPREVIOUS", "ZP", "ZOOMPOPRZEDNI", "ZP"},
    {"ZOOMOBJECT", "", "ZOOMOBIEKT", ""},
    {"REDRAW", "", "PRZERYSUJ", "", {"REGEN", "REGENERUJ", "PRZERYSUJW", "REGENW", "_REGEN", "_REDRAWALL", "_REGENALL"}},
    {"VIEW", "V", "WIDOK", "WID"},
    {"VIEWGO", "", "IDŹDOWIDOKU", ""},
    {"UCSICON", "", "IKONALUW", ""},
    {"NAVVCUBE", "", "KOSTKAWIDOKU", ""},
    {"PAN", "P", "PAN", "P"},
    {"GRID", "", "SIATKA", ""},
    {"SNAP", "SN", "SKOK", "SK"},
    {"OSNAP", "OS", "OBIEKT", "OS", {"OSNAP", "_DSETTINGS"}},
    {"-OSNAP", "-OS", "-OBIEKT", "-OS", {"-OSNAP"}},
    {"ORTHO", "", "ORTO", ""},
    {"QUICKPROPERTIES", "QP", "SZYBKIEWŁAŚCIWOŚCI", "SZW"},
    {"QUICKCALC", "QC", "KALKULATOR", "KALK", {"SZYBKIKALK"}},
    {"AICHAT", "AI", "CZATAI", "AI", {"CZAT"}},
    {"OPTIONS", "OP", "OPCJE", "OP", {"USTAWIENIA", "_SETTINGS"}},
    {"NEW", "", "NOWY", ""},
    {"OPEN", "", "OTWÓRZ", ""},
    {"QSAVE", "", "ZAPISZ", "", {"_SAVE"}},
    {"SAVEAS", "", "ZAPISZJAKO", ""},
    {"SAVEVERSION", "", "ZAPISZWERSJĘ", ""},
    {"HISTORY", "", "HISTORIA", ""},
    {"MACRO", "", "MAKRO", "", {"MAKRA", "_MACROS"}},
    {"SCRIPTEDITOR", "", "EDYTORSKRYPTÓW", "", {"_VLISP", "_VLIDE"}},
    {"COMMIT", "", "COMMIT", ""},
    {"CLOSE", "", "ZAMKNIJ", ""},
    {"DRAWINGRECOVERY", "DRM", "ODZYSKAJRYSUNKI", ""},
    {"QUIT", "", "KONIEC", "", {"_EXIT"}},
    {"COMMANDLINE", "", "LINIAPOLECEŃ", ""},
    {"CLEANSCREENON", "", "CZYSTYEKRAN", ""},
    {"CLOSEALL", "", "ZAMKNIJWSZYSTKO", ""},
    {"TILEVERTICAL", "", "OBOKSIEBIE", ""},
    {"TILEHORIZONTAL", "", "JEDENPODDRUGIM", ""},
    {"SHORTCUTS", "", "SKRÓTY", ""},
    {"REPORTBUG", "", "ZGŁOŚBŁĄD", ""},
    // Typed but not offered as suggestions.
    {"UNDO", "U", "COFNIJ", "COF", {}, false},
    {"REDO", "", "PONÓW", "", {}, false},
    {"SELECTALL", "", "WYBIERZWSZYSTKO", "", {}, false},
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
        && (text == (inEnglish ? info.name : info.polishName) || text == (inEnglish ? info.shortName : info.polishShort)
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
    return isEnglishProgram() ? command.name : command.polishName;
}

std::string shownTitle(const CommandInfo& command, std::string_view keys) {
    const auto shortName = isEnglishProgram() ? command.shortName : command.polishShort;
    const auto inBrackets = keys.empty() ? shortName : keys;
    std::string out{shownName(command)};
    if (!inBrackets.empty()) {
        out += " (" + std::string{inBrackets} + ")";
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
    const auto* english = findNamed(commands, upperText, true);
    return english != nullptr ? english : findNamed(commands, upperText, false);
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

    std::vector<const CommandInfo*> wholeMatches; // so that Enter after K starts KOPIUJ in Polish
    std::vector<const CommandInfo*> prefixMatches;
    std::vector<const CommandInfo*> substringMatches;
    for (const auto& info : commands) {
        const auto name = inEnglish ? info.name : info.polishName;
        const auto shortName = inEnglish ? info.shortName : info.polishShort;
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

} // namespace pongocad::tools
