#pragma once

#include "pairing.h"

#include <filesystem>
#include <optional>

namespace extdisplay {
// Stores the paired credential in the user's local application data, restricted to the current user.
class CredentialStore {
public:
    explicit CredentialStore(std::filesystem::path path);
    const std::filesystem::path& path() const;
    std::optional<Credential> load() const;
    void save(const Credential& credential) const;
    void clear() const;

private:
    std::filesystem::path path_;
};
} // namespace extdisplay
