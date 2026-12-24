#include "ZipFile.hpp"

#include "Translated.hpp"

#include <QDateTime>
#include <QSaveFile>

#include <array>
#include <cstdint>
#include <limits>

namespace microcad::ui {

namespace {

constexpr quint16 kVersion = 20;
constexpr quint16 kNamesInUtf8 = 0x0800;
constexpr quint16 kDeflated = 8;

constexpr std::array<quint32, 256> kCrcTable = [] {
    std::array<quint32, 256> table{};
    for (quint32 i = 0; i < 256; ++i) {
        quint32 value = i;
        for (int bit = 0; bit < 8; ++bit) {
            value = (value & 1U) != 0 ? 0xEDB88320U ^ (value >> 1U) : value >> 1U;
        }
        table[i] = value;
    }
    return table;
}();

quint32 crcOf(const QByteArray& bytes) {
    quint32 crc = 0xFFFFFFFFU;
    for (const char byte : bytes) {
        crc = kCrcTable[(crc ^ static_cast<unsigned char>(byte)) & 0xFFU] ^ (crc >> 8U);
    }
    return ~crc;
}

/// The bare "deflate" stream: Qt puts the size and a zlib header before it and a checksum after it.
QByteArray deflated(const QByteArray& bytes) {
    constexpr qsizetype kBefore = 4 + 2;
    constexpr qsizetype kAfter = 4;
    const auto packed = qCompress(bytes);
    return packed.mid(kBefore, packed.size() - kBefore - kAfter);
}

void put16(QByteArray& out, quint16 value) {
    out.append(static_cast<char>(value & 0xFFU));
    out.append(static_cast<char>(value >> 8U));
}
void put32(QByteArray& out, quint32 value) {
    put16(out, static_cast<quint16>(value & 0xFFFFU));
    put16(out, static_cast<quint16>(value >> 16U));
}

/// The part that stands both before the contents and in the list at the end.
QByteArray describe(const QByteArray& name, quint32 crc, qsizetype packed, qsizetype whole) {
    const auto now = QDateTime::currentDateTime();
    const auto date = now.date();
    const auto time = now.time();
    QByteArray out;
    put16(out, kVersion);
    put16(out, kNamesInUtf8);
    put16(out, kDeflated);
    put16(out, static_cast<quint16>(time.hour() * 2048 + time.minute() * 32 + time.second() / 2));
    put16(out, static_cast<quint16>((date.year() - 1980) * 512 + date.month() * 32 + date.day()));
    put32(out, crc);
    put32(out, static_cast<quint32>(packed));
    put32(out, static_cast<quint32>(whole));
    put16(out, static_cast<quint16>(name.size()));
    put16(out, 0); // no extra field
    return out;
}

} // namespace

std::expected<void, QString> writeZip(const QString& path, const std::vector<ZipEntry>& entries) {
    QByteArray file;
    QByteArray list;
    constexpr qsizetype kMost = std::numeric_limits<quint32>::max();
    for (const auto& entry : entries) {
        const auto packed = deflated(entry.contents);
        if (entry.contents.size() > kMost || file.size() + packed.size() > kMost - list.size()) {
            return std::unexpected{tl("The files are too large for one package.")};
        }
        const auto name = entry.name.toUtf8();
        const auto about = describe(name, crcOf(entry.contents), packed.size(), entry.contents.size());
        put32(list, 0x02014B50U);
        put16(list, kVersion);
        list += about;
        put16(list, 0); // comment
        put16(list, 0); // disk
        put16(list, 0); // attributes
        put32(list, 0);
        put32(list, static_cast<quint32>(file.size()));
        list += name;
        put32(file, 0x04034B50U);
        file += about + name + packed;
    }
    const auto listAt = static_cast<quint32>(file.size());
    file += list;
    put32(file, 0x06054B50U);
    put16(file, 0);
    put16(file, 0);
    put16(file, static_cast<quint16>(entries.size()));
    put16(file, static_cast<quint16>(entries.size()));
    put32(file, static_cast<quint32>(list.size()));
    put32(file, listAt);
    put16(file, 0);

    QSaveFile out{path};
    if (!out.open(QIODevice::WriteOnly) || out.write(file) != file.size() || !out.commit()) {
        return std::unexpected{tl("The file cannot be saved: %1").arg(out.errorString())};
    }
    return {};
}

} // namespace microcad::ui
