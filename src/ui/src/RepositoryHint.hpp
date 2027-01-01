#pragma once

#include <QString>
#include <QWidget>

#include <functional>
#include <initializer_list>
#include <map>

class QLabel;
class QVBoxLayout;

namespace pongocad::ui {

/// What stands in an empty panel of git: why it is empty, and links to what can be done about it.
class RepositoryHint final : public QWidget {
public:
    enum class Look { Centred, List };
    /// What the links do.
    struct Actions {
        std::function<void()> save;        ///< the file, which has none yet
        std::function<void()> saveVersion; ///< without git
        std::function<void()> create;
        std::function<void()> share; ///< makes a repository and gives it a server
        std::function<void()> help;
        std::function<void()> clone{}; ///< a whole repository from a server
    };
    enum class Link { Save, SaveVersion, Create, Share, Clone, Download, Help };

    /// The links are named `name` and what they do, as "commitCreate".
    RepositoryHint(const QString& name, Look look, const Actions& actions, QWidget* parent = nullptr);
    void ask(const QString& about, std::initializer_list<Link> links);

private:
    void add(Link link, const QString& name, const QString& text, std::function<void()> pressed);

    Look look_;
    QLabel* about_{nullptr};
    QVBoxLayout* column_{nullptr};
    std::map<Link, QWidget*> links_{};
};

} // namespace pongocad::ui
