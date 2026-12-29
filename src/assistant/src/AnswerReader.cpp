#include <pongocad/assistant/AnswerReader.hpp>

#include <utility>

namespace pongocad::assistant {

QList<QByteArray> LineCutter::add(const QByteArray& bytes) {
    QList<QByteArray> out;
    rest_ += bytes;
    qsizetype from = 0;
    for (qsizetype end = rest_.indexOf('\n'); end >= 0; end = rest_.indexOf('\n', from)) {
        QByteArray line = rest_.sliced(from, end - from);
        from = end + 1;
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        out.append(std::move(line));
    }
    rest_.remove(0, from);
    return out;
}

QList<QByteArray> EventCutter::add(const QByteArray& bytes) {
    QList<QByteArray> out;
    for (const auto& line : lines_.add(bytes)) {
        if (line.startsWith("data:")) {
            data_ += line.sliced(5);
        } else if (line.isEmpty() && !data_.isEmpty()) {
            out.append(std::exchange(data_, {}));
        }
    }
    return out;
}

} // namespace pongocad::assistant
