// Runtime libraries (NDI, OMT) opened without being linked.
#pragma once

#include <pxs/av/video.h>

#include <string>
#include <vector>

namespace pxs::av::detail {

std::string environment(const char *name);
std::string joinPath(const std::string &folder, const std::string &file);
std::string folderOf(const std::string &path);
bool fileExists(const std::string &path);
bool isAbsolute(const std::string &path);
// The program's folder, then the folder of the binary that holds pxs-av (a plugin, a Flutter bundle), and on macOS the
// bundle's Frameworks and Resources.
std::vector<std::string> applicationFolders();

// Never closed. Symbols are made global (libomt looks for libvmx among them).
void *openLibrary(const std::string &pathOrName, std::string *error);
void *findSymbol(void *library, const char *name);

// The first candidate that loads. `error`: the system's reason for the first file that exists and would not load, else
// left empty (nothing was found).
void *openFirst(const std::vector<std::string> &candidates, std::string *path, std::string *error);

template <typename F>
bool resolve(void *library, const char *name, F &function)
{
    function = reinterpret_cast<F>(findSymbol(library, name));
    return function != nullptr;
}

}  // namespace pxs::av::detail
