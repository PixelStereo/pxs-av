#include "library.h"

#include <cstdlib>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dlfcn.h>
#include <sys/stat.h>
#if defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif
#endif

namespace pxs::av::detail {

#if defined(_WIN32)
static std::wstring widen(const std::string &s)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? size_t(n) : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    w.resize(w.size() - 1);
    return w;
}
static std::string narrow(const std::wstring &w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? size_t(n) : 1, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    s.resize(s.size() - 1);
    return s;
}
static std::string modulePath(HMODULE module)
{
    wchar_t buffer[4096];
    const DWORD n = GetModuleFileNameW(module, buffer, 4096);
    return n > 0 && n < 4096 ? narrow(std::wstring(buffer, n)) : std::string();
}
#endif

std::string environment(const char *name)
{
#if defined(_WIN32)
    const wchar_t *v = _wgetenv(widen(name).c_str());
    return v ? narrow(v) : std::string();
#else
    const char *v = std::getenv(name);
    return v ? v : "";
#endif
}

std::string joinPath(const std::string &folder, const std::string &file)
{
    if (folder.empty()) return file;
    const char last = folder.back();
    return last == '/' || last == '\\' ? folder + file : folder + '/' + file;
}

std::string folderOf(const std::string &path)
{
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

bool fileExists(const std::string &path)
{
#if defined(_WIN32)
    return GetFileAttributesW(widen(path).c_str()) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat s;
    return ::stat(path.c_str(), &s) == 0;
#endif
}

bool isAbsolute(const std::string &path)
{
#if defined(_WIN32)
    return (path.size() > 2 && path[1] == ':') || path.rfind("\\\\", 0) == 0;
#else
    return !path.empty() && path[0] == '/';
#endif
}

std::vector<std::string> applicationFolders()
{
    std::vector<std::string> folders;
    std::string program, own;
#if defined(_WIN32)
    program = folderOf(modulePath(nullptr));
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&applicationFolders), &module))
        own = folderOf(modulePath(module));
#else
#if defined(__APPLE__)
    char buffer[4096];
    uint32_t size = sizeof buffer;
    if (_NSGetExecutablePath(buffer, &size) == 0) program = folderOf(buffer);
#else
    char buffer[4096];
    const ssize_t n = ::readlink("/proc/self/exe", buffer, sizeof buffer);
    if (n > 0) program = folderOf(std::string(buffer, size_t(n)));
#endif
    Dl_info info;
    if (dladdr(reinterpret_cast<const void *>(&applicationFolders), &info) && info.dli_fname) own = folderOf(info.dli_fname);
#endif
    for (const std::string &f : {program, own}) {
        if (f.empty() || (!folders.empty() && folders.front() == f)) continue;
        folders.push_back(f);
    }
#if defined(__APPLE__)
    if (!program.empty()) {
        folders.push_back(program + "/../Frameworks");
        folders.push_back(program + "/../Resources");
    }
#endif
    return folders;
}

void *openLibrary(const std::string &pathOrName, std::string *error)
{
#if defined(_WIN32)
    // A full path also finds the library's own dependencies beside it
    std::wstring path = widen(pathOrName);
    for (wchar_t &c : path)
        if (c == L'/') c = L'\\';
    HMODULE h = LoadLibraryExW(path.c_str(), nullptr, isAbsolute(pathOrName) ? LOAD_WITH_ALTERED_SEARCH_PATH : 0);
    if (!h && error) *error = "Windows error " + std::to_string(GetLastError());
    return reinterpret_cast<void *>(h);
#else
    void *h = dlopen(pathOrName.c_str(), RTLD_NOW | RTLD_GLOBAL);
    if (!h && error) {
        const char *e = dlerror();
        *error = e ? e : "unknown error";
    }
    return h;
#endif
}

void *findSymbol(void *library, const char *name)
{
#if defined(_WIN32)
    return reinterpret_cast<void *>(GetProcAddress(reinterpret_cast<HMODULE>(library), name));
#else
    return dlsym(library, name);
#endif
}

void *openFirst(const std::vector<std::string> &candidates, std::string *path, std::string *error)
{
    std::string failed;
    for (const std::string &c : candidates) {
        const bool file = isAbsolute(c);
        if (c.empty() || (file && !fileExists(c))) continue;
        std::string why;
        if (void *h = openLibrary(c, &why)) {
            if (path) *path = c;
            return h;
        }
        if (file && failed.empty()) failed = c + ": " + why;
    }
    if (error) *error = failed;
    return nullptr;
}

}  // namespace pxs::av::detail
