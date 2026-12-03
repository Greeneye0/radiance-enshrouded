#pragma once
// The settings file with its comments is built into the DLL (src/default_ini.rc) and the zip does not ship it.
// The mod writes this copy only when the file is missing, so an update (a mod manager's or an unzip over the old
// version) never puts the player's settings back to the defaults.
#include <windows.h>

#include <string>

namespace default_ini {

// True if the file was missing and has been written.
inline bool WriteIfMissing(const std::wstring& path)
{
    if (path.empty() || GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&WriteIfMissing), &self))
        return false;
    HRSRC found = FindResourceW(self, MAKEINTRESOURCEW(1), RT_RCDATA);
    HGLOBAL loaded = found ? LoadResource(self, found) : nullptr;
    const void* data = loaded ? LockResource(loaded) : nullptr;
    const DWORD size = found ? SizeofResource(self, found) : 0;
    if (!data || !size) return false;
    // CREATE_NEW: never replaces a file that appeared in the meantime
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD wrote = 0;
    const bool ok = WriteFile(file, data, size, &wrote, nullptr) && wrote == size;
    CloseHandle(file);
    if (!ok) DeleteFileW(path.c_str());
    return ok;
}

} // namespace default_ini
