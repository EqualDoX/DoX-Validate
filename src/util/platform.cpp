#include "util/platform.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <malloc.h>   // _heapmin
#elif defined(__APPLE__)
#include <malloc/malloc.h>   // malloc_zone_pressure_relief
#elif defined(__GLIBC__)
#include <malloc.h>   // malloc_trim
#endif

namespace eqx {

#if defined(_WIN32)

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    // MB_ERR_INVALID_CHARS is not given: a name that is not UTF-8 is converted with U+FFFD, it then cannot be found,
    // as a name that does not exist.
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::FILE* fopen_utf8(const std::string& path, const char* mode) {
    return _wfopen(utf8_to_wide(path).c_str(), utf8_to_wide(mode).c_str());
}

void release_free_heap() { _heapmin(); }

#else

std::FILE* fopen_utf8(const std::string& path, const char* mode) { return std::fopen(path.c_str(), mode); }

void release_free_heap() {
#if defined(__APPLE__)
    malloc_zone_pressure_relief(nullptr, 0);
#elif defined(__GLIBC__)
    malloc_trim(0);
#endif
}

#endif

}  // namespace eqx
