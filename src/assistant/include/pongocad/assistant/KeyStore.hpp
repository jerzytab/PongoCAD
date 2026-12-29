#pragma once

#include <QHash>
#include <QString>

#include <memory>

namespace pongocad::assistant {

/// The API keys of the user, by the id of the provider. Never in the settings
/// or in drawings, where others could read them.
class KeyStore {
public:
    KeyStore() = default;
    KeyStore(const KeyStore&) = delete;
    KeyStore& operator=(const KeyStore&) = delete;
    KeyStore(KeyStore&&) = delete;
    KeyStore& operator=(KeyStore&&) = delete;
    virtual ~KeyStore() = default;

    /// Empty when there is none.
    [[nodiscard]] virtual QString read(const QString& provider) const = 0;
    /// False when it could not be saved.
    virtual bool write(const QString& provider, const QString& key) = 0;
    virtual bool remove(const QString& provider) = 0;
    /// Whether the keys stay after the program is closed.
    [[nodiscard]] virtual bool isLasting() const = 0;
};

/// Keys kept only while the program runs.
class MemoryKeyStore final : public KeyStore {
public:
    [[nodiscard]] QString read(const QString& provider) const override { return keys_.value(provider); }
    bool write(const QString& provider, const QString& key) override;
    bool remove(const QString& provider) override;
    [[nodiscard]] bool isLasting() const override { return false; }

private:
    QHash<QString, QString> keys_{};
};

/// The Credential Manager of Windows, under the names of the organization and
/// the application; on other systems keys are kept in memory.
[[nodiscard]] std::shared_ptr<KeyStore> systemKeyStore();

} // namespace pongocad::assistant
