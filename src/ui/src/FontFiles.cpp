#include "FontFiles.hpp"

#include <QFontDatabase>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <memory>
#include <string>
#include <type_traits>
#endif

namespace pongocad::ui {

#ifdef Q_OS_WIN

namespace {

struct Deleter {
    void operator()(HDC context) const noexcept { DeleteDC(context); }
    void operator()(HFONT font) const noexcept { DeleteObject(font); }
};
using Context = std::unique_ptr<std::remove_pointer_t<HDC>, Deleter>;
using Font = std::unique_ptr<std::remove_pointer_t<HFONT>, Deleter>;

constexpr DWORD tableNamed(char a, char b, char c, char d) {
    return static_cast<DWORD>(a) | static_cast<DWORD>(b) << 8U | static_cast<DWORD>(c) << 16U | static_cast<DWORD>(d) << 24U;
}

/// 0 is the whole file, but for collections.
QByteArray tableOf(HDC context, DWORD table) {
    const DWORD size = GetFontData(context, table, 0, nullptr, 0);
    if (size == GDI_ERROR || size == 0) {
        return {};
    }
    QByteArray bytes{static_cast<qsizetype>(size), Qt::Uninitialized};
    return GetFontData(context, table, 0, bytes.data(), size) == size ? bytes : QByteArray{};
}

/// Restricted fonts say so in the "OS/2" table.
bool mayBePassedOn(HDC context) {
    constexpr qsizetype kLicence = 9; // the lower byte of fsType
    constexpr unsigned kRestricted = 0x0002;
    const auto table = tableOf(context, tableNamed('O', 'S', '/', '2'));
    return table.size() > kLicence && (static_cast<unsigned char>(table[kLicence]) & 0x000FU) != kRestricted;
}

} // namespace

FontFile fontFile(const QString& family, bool bold, bool italic) {
    LOGFONTW wanted{};
    const auto name = family.toStdWString();
    if (name.empty() || name.size() >= LF_FACESIZE) {
        return {};
    }
    std::ranges::copy(name, wanted.lfFaceName);
    wanted.lfHeight = -100;
    wanted.lfWeight = bold ? FW_BOLD : FW_NORMAL;
    wanted.lfItalic = italic ? TRUE : FALSE;
    wanted.lfCharSet = DEFAULT_CHARSET;
    wanted.lfOutPrecision = OUT_TT_ONLY_PRECIS;
    const Context context{CreateCompatibleDC(nullptr)};
    const Font font{CreateFontIndirectW(&wanted)};
    if (!context || !font) {
        return {};
    }
    const auto before = SelectObject(context.get(), font.get());
    FontFile out;
    // Windows takes another font when there is no such one.
    std::wstring taken(LF_FACESIZE, L'\0');
    const int length = GetTextFaceW(context.get(), LF_FACESIZE, taken.data());
    out.installed = length > 1 && QString::fromWCharArray(taken.data()).compare(family, Qt::CaseInsensitive) == 0;
    if (out.installed && mayBePassedOn(context.get())) {
        out.contents = tableOf(context.get(), tableNamed('t', 't', 'c', 'f'));
        out.suffix = QStringLiteral("ttc");
        if (out.contents.isEmpty()) {
            out.contents = tableOf(context.get(), 0);
            out.suffix = out.contents.startsWith("OTTO") ? QStringLiteral("otf") : QStringLiteral("ttf");
        }
    }
    SelectObject(context.get(), before);
    return out;
}

#else

FontFile fontFile(const QString& family, bool /*bold*/, bool /*italic*/) {
    return {.installed = QFontDatabase::hasFamily(family)};
}

#endif

} // namespace pongocad::ui
