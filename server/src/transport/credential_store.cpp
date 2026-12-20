#include "credential_store.h"

#include <windows.h>
#include <aclapi.h>

#include <fstream>
#include <stdexcept>
#include <vector>

namespace extdisplay {
namespace {
void restrictToCurrentUser(const std::filesystem::path& path) {
    // Remove inherited access and grant the current user only.
    PACL previous = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(path.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
            nullptr, nullptr, &previous, nullptr, &descriptor) != ERROR_SUCCESS) {
        throw std::runtime_error("Could not read the credential file permissions");
    }
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        LocalFree(descriptor);
        throw std::runtime_error("Could not open the process token");
    }
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    if (!GetTokenInformation(token, TokenUser, buffer.data(), size, &size)) {
        CloseHandle(token);
        LocalFree(descriptor);
        throw std::runtime_error("Could not read the process token user");
    }
    CloseHandle(token);
    const auto* tokenUser = reinterpret_cast<TOKEN_USER*>(buffer.data());
    EXPLICIT_ACCESS_W access{};
    access.grfAccessPermissions = GENERIC_ALL;
    access.grfAccessMode = SET_ACCESS;
    access.grfInheritance = NO_INHERITANCE;
    access.Trustee.TrusteeForm = TRUSTEE_IS_SID;
    access.Trustee.ptstrName = static_cast<LPWSTR>(tokenUser->User.Sid);
    PACL acl = nullptr;
    const auto result = SetEntriesInAclW(1, &access, previous, &acl);
    if (result != ERROR_SUCCESS) {
        LocalFree(descriptor);
        throw std::runtime_error("Could not build the credential file ACL");
    }
    const auto applied = SetNamedSecurityInfoW(const_cast<LPWSTR>(path.c_str()), SE_FILE_OBJECT,
        DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, acl, nullptr);
    LocalFree(acl);
    LocalFree(descriptor);
    if (applied != ERROR_SUCCESS) throw std::runtime_error("Could not restrict the credential file");
}
} // namespace

CredentialStore::CredentialStore(std::filesystem::path path) : path_(std::move(path)) {}

const std::filesystem::path& CredentialStore::path() const { return path_; }

std::optional<Credential> CredentialStore::load() const {
    std::ifstream file(path_, std::ios::binary);
    if (!file) return std::nullopt;
    Credential credential{};
    file.read(reinterpret_cast<char*>(credential.data()), static_cast<std::streamsize>(credential.size()));
    if (file.gcount() != static_cast<std::streamsize>(credential.size())) return std::nullopt;
    return credential;
}

void CredentialStore::save(const Credential& credential) const {
    if (path_.has_parent_path() && !path_.parent_path().empty()) {
        std::filesystem::create_directories(path_.parent_path());
    }
    const auto temporary = path_.string() + ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) throw std::runtime_error("Could not write the credential file");
        file.write(reinterpret_cast<const char*>(credential.data()), static_cast<std::streamsize>(credential.size()));
        file.close();
        if (!file) throw std::runtime_error("Could not finalize the credential file");
    }
    restrictToCurrentUser(temporary);
    std::filesystem::rename(temporary, path_);
}

void CredentialStore::clear() const {
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
}
} // namespace extdisplay
