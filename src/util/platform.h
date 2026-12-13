// What differs between the operating systems dox-validate runs on (Linux, Windows, macOS), in one place.
//
// File names are UTF-8 strings everywhere in the program (the report writes them as they are). On Linux and macOS
// they go to the system as they are. On Windows they are converted to UTF-16 at the system call, so that a name
// outside the ANSI code page opens as well; qpdf does the same for the names it opens itself (QUtil::safe_fopen).
#pragma once

#include <cstdio>
#include <filesystem>
#include <string>

namespace eqx {

#if defined(_WIN32)

std::wstring utf8_to_wide(const std::string& s);
std::string wide_to_utf8(const std::wstring& s);

// A path object for std::ifstream and std::filesystem: built from UTF-16, not from the ANSI code page.
inline std::filesystem::path native_path(const std::string& utf8) { return std::filesystem::path(utf8_to_wide(utf8)); }

#else

// POSIX: the bytes of the name are the name.
inline const std::string& native_path(const std::string& path) { return path; }

#endif

// std::fopen with a UTF-8 file name.
std::FILE* fopen_utf8(const std::string& path, const char* mode);

// Gives freed heap memory back to the operating system, where the allocator keeps it otherwise (glibc's malloc_trim,
// the macOS zones' pressure relief, the Windows CRT heap's _heapmin). Changes nothing the program computes.
void release_free_heap();

}  // namespace eqx
