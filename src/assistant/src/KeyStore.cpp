#include <pongocad/assistant/KeyStore.hpp>

#include <QCoreApplication>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <wincred.h>
#endif

#include <string>

namespace pongocad::assistant {

bool MemoryKeyStore::write(const QString& provider, const QString& key) {
    keys_.insert(provider, key);
    return true;
}

bool MemoryKeyStore::remove(const QString& provider) {
    keys_.remove(provider);
    return true;
}

#ifdef Q_OS_WIN

namespace {

class CredentialManager final : public KeyStore {
public:
    [[nodiscard]] QString read(const QString& provider) const override {
        PCREDENTIALW found = nullptr;
        if (CredReadW(target(provider).c_str(), CRED_TYPE_GENERIC, 0, &found) == FALSE) {
            return {};
        }
        const std::unique_ptr<CREDENTIALW, decltype(&CredFree)> credential{found, &CredFree};
        const auto key = QString::fromUtf8(
            reinterpret_cast<const char*>(credential->CredentialBlob), static_cast<qsizetype>(credential->CredentialBlobSize)
        );
        SecureZeroMemory(credential->CredentialBlob, credential->CredentialBlobSize);
        return key;
    }

    bool write(const QString& provider, const QString& key) override {
        auto name = target(provider);
        auto user = provider.toStdWString();
        auto secret = key.toUtf8();
        CREDENTIALW credential{};
        credential.Type = CRED_TYPE_GENERIC;
        credential.TargetName = name.data();
        credential.UserName = user.data();
        credential.CredentialBlob = reinterpret_cast<LPBYTE>(secret.data());
        credential.CredentialBlobSize = static_cast<DWORD>(secret.size());
        credential.Persist = CRED_PERSIST_LOCAL_MACHINE; // of this user, not copied to other computers
        const bool written = CredWriteW(&credential, 0) != FALSE;
        SecureZeroMemory(secret.data(), static_cast<SIZE_T>(secret.size()));
        return written;
    }

    bool remove(const QString& provider) override {
        return CredDeleteW(target(provider).c_str(), CRED_TYPE_GENERIC, 0) != FALSE || GetLastError() == ERROR_NOT_FOUND;
    }

    [[nodiscard]] bool isLasting() const override { return true; }

private:
    [[nodiscard]] static std::wstring target(const QString& provider) {
        return QStringLiteral("%1/%2/%3")
            .arg(QCoreApplication::organizationName(), QCoreApplication::applicationName(), provider)
            .toStdWString();
    }
};

} // namespace

std::shared_ptr<KeyStore> systemKeyStore() { return std::make_shared<CredentialManager>(); }

#else

std::shared_ptr<KeyStore> systemKeyStore() { return std::make_shared<MemoryKeyStore>(); }

#endif

} // namespace pongocad::assistant
