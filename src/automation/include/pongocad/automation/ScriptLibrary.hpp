#pragma once

#include <pongocad/automation/ScriptRun.hpp>

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <optional>
#include <vector>

class QFileSystemWatcher;

namespace pongocad::automation {

struct ScriptCommand {
    QString name; ///< upper case
    QString title;
};

/// A file looked into, without running anything in it.
struct ScriptFile {
    ScriptSource source;
    std::vector<ScriptCommand> commands{}; ///< none: a script that runs once, as a whole
    QString error{};                       ///< why it cannot be used
    int errorLine{0};                      ///< 0 when it is not known
};

/// The commands brought by scripts: those of the user's folder, there after
/// every start, and those of files added only until the program closes.
class ScriptLibrary final : public QObject {
    Q_OBJECT

public:
    using Taken = std::function<bool(const QString& name)>;

    /// `builtIn` tells the names a script cannot have.
    ScriptLibrary(QString folder, Taken builtIn, QObject* parent = nullptr);
    ~ScriptLibrary() override;

    [[nodiscard]] const QString& folder() const noexcept { return folder_; }
    [[nodiscard]] bool isInstalled(const QString& path) const;

    /// Reads the user's folder; again whenever its files change.
    void loadFolder();
    /// nullopt when the file cannot be read.
    [[nodiscard]] static std::optional<ScriptSource> readSource(const QString& path);
    /// Looks into the files and calls back with them in the same order.
    void inspect(std::vector<ScriptSource> sources, std::function<void(std::vector<ScriptFile>)> then);

    /// Makes the commands of a file work until the program closes, in place of
    /// those it had. Names already taken are left out and reported.
    void add(const ScriptFile& file);
    /// Why a command of the file cannot work; empty when it can. The same command
    /// of a file with the same name does not matter: that is an older version.
    [[nodiscard]] QString trouble(const ScriptFile& file, const QString& name) const;
    /// Copies the file to the user's folder and adds it from there.
    [[nodiscard]] bool install(const ScriptFile& file);

    /// Its commands do not work any more; the file is left alone.
    void drop(const QString& path);

    struct Found {
        ScriptCommand command;
        ScriptSource source; ///< as agreed to; the file may have changed since
    };
    [[nodiscard]] std::optional<Found> find(const QString& name) const;
    [[nodiscard]] std::vector<ScriptCommand> commands() const;

signals:
    void commandsChanged();
    void message(const QString& text);

private:
    void put(const ScriptFile& file, bool quiet);

    QString folder_;
    Taken builtIn_;
    std::vector<ScriptFile> files_{};
    QFileSystemWatcher* watcher_{nullptr};
    QTimer reload_{};
    int loading_{0}; ///< the newest reading of the folder
};

} // namespace pongocad::automation
