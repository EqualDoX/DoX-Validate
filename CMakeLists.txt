cmake_minimum_required(VERSION 3.20)
project(dox_validate VERSION 0.2.0 DESCRIPTION "EqualDoX PDF Validator" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

include(GNUInstallDirs)

# Platforms: Linux (GCC or Clang), Windows with MinGW-w64 GCC (MSYS2 UCRT64; MSVC lacks the GNU extensions the sources use,
# such as __int128 and __builtin_add_overflow), macOS with Apple Clang (arm64 and x86_64). On Windows and macOS the
# default is a self-contained executable: every library but the system's is built from pinned sources and linked
# statically (DOX_STATIC_DEPS, DOX_BUNDLED_CODECS). Linux keeps its defaults: distribution libraries, nothing downloaded.
if(WIN32 AND NOT MINGW)
  message(FATAL_ERROR "dox-validate builds on Windows with MinGW-w64 GCC (MSYS2 UCRT64), see README.md")
endif()
if(WIN32 OR APPLE)
  set(DOX_SELF_CONTAINED_DEFAULT ON)
else()
  set(DOX_SELF_CONTAINED_DEFAULT OFF)
endif()

find_package(PkgConfig REQUIRED)   # also used by qpdf's own build to look its dependencies up
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(Threads REQUIRED)

# Default: qpdf and pugixml are the shared libraries of the distribution (pkg-config). Nothing is downloaded.
#
# DOX_STATIC_DEPS=ON builds qpdf and pugixml from their pinned upstream release archives and links them, libstdc++ and
# libgcc statically. The process then loads 4 shared objects (libc, libm, libz, libjpeg) instead of 25: a distribution
# libqpdf.so pulls in GnuTLS, OpenSSL and their dependencies, whose relocation takes about 2 ms in every process, more
# than validating a small document. qpdf is built with its native crypto provider only (RC4, AES, MD5 and SHA-2 are
# deterministic: every provider computes the same bytes). The archives are downloaded at configure time into
# DOX_DEPS_DIR and verified against the SHA-256 pinned here before they are unpacked; an archive that is already there
# with the right hash is not downloaded again, so an offline build can provide them.
option(DOX_STATIC_DEPS "Build qpdf and pugixml from pinned upstream sources and link them statically (downloads at configure time)"
       ${DOX_SELF_CONTAINED_DEFAULT})
# DOX_BUNDLED_CODECS=ON builds qpdf's two dependencies as well, zlib and libjpeg-turbo, from pinned upstream sources and links
# them statically: the executable then needs only the system's libraries. libjpeg-turbo decodes the DCT images the contrast
# checks look at, so every platform uses the same version as the reference Linux build (Arch Linux: zlib 1.4,
# libjpeg-turbo 3.2.1, built with the libjpeg 8 API) and the same decoder; its SIMD code is required (x86_64: NASM).
option(DOX_BUNDLED_CODECS "Also build zlib and libjpeg-turbo from pinned upstream sources and link them statically"
       ${DOX_SELF_CONTAINED_DEFAULT})
if(DOX_BUNDLED_CODECS AND NOT DOX_STATIC_DEPS)
  message(FATAL_ERROR "DOX_BUNDLED_CODECS needs DOX_STATIC_DEPS=ON")
endif()

# The bundled C libraries allocate through the heap counter on macOS (src/util/heap_limit.h): it keeps --max-memory-mb
# there, where the system does not enforce RLIMIT_AS. Its own library, so that they can link it without the core.
add_library(dox_heap STATIC ${CMAKE_CURRENT_SOURCE_DIR}/src/util/heap_limit.cpp)
target_include_directories(dox_heap PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(dox_heap PRIVATE -Wall -Wextra -ffunction-sections -fdata-sections)

if(DOX_STATIC_DEPS)
  set(DOX_QPDF_VERSION 12.4.2)
  set(DOX_QPDF_SHA256 8a58af5b6141319287c1883bec8bd1bd545b7567b7fc5e6ce5d25a1c85f36397)
  set(DOX_PUGIXML_VERSION 1.16)
  set(DOX_PUGIXML_SHA256 4cee1ca4aad395170f4c7a07824f3bdd41f28316c6e1e1090a1425b278ec0b4b)
  set(DOX_DEPS_DIR ${CMAKE_CURRENT_BINARY_DIR}/deps CACHE PATH "Where the pinned source archives are kept and unpacked")

  function(dox_fetch name url sha256)   # download (unless present), verify, unpack into ${DOX_DEPS_DIR}/src/${name}
    set(archive ${DOX_DEPS_DIR}/${name}.tar.gz)
    set(stamp ${DOX_DEPS_DIR}/src/${name}.${sha256}.unpacked)
    if(NOT EXISTS ${stamp})
      set(have "")
      if(EXISTS ${archive})
        file(SHA256 ${archive} have)
      endif()
      if(NOT have STREQUAL sha256)   # not there yet, or not the pinned archive
        message(STATUS "Fetching ${url}")
        file(DOWNLOAD ${url} ${archive} EXPECTED_HASH SHA256=${sha256} TLS_VERIFY ON STATUS status)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
          file(REMOVE ${archive})
          message(FATAL_ERROR "DOX_STATIC_DEPS: cannot fetch ${url}: ${status}\n"
                              "For an offline build, put the archive at ${archive} (SHA-256 ${sha256}).")
        endif()
      endif()
      file(REMOVE_RECURSE ${DOX_DEPS_DIR}/src/${name})
      file(ARCHIVE_EXTRACT INPUT ${archive} DESTINATION ${DOX_DEPS_DIR}/src)
      file(TOUCH ${stamp})
    endif()
  endfunction()
  dox_fetch(qpdf-${DOX_QPDF_VERSION}
            https://github.com/qpdf/qpdf/releases/download/v${DOX_QPDF_VERSION}/qpdf-${DOX_QPDF_VERSION}.tar.gz
            ${DOX_QPDF_SHA256})
  dox_fetch(pugixml-${DOX_PUGIXML_VERSION}
            https://github.com/zeux/pugixml/releases/download/v${DOX_PUGIXML_VERSION}/pugixml-${DOX_PUGIXML_VERSION}.tar.gz
            ${DOX_PUGIXML_SHA256})

  enable_language(C)   # qpdf has C sources; its build uses the same compilers as this one
  include(ExternalProject)
  # What a dependency's own CMake build needs to produce objects for the same target as this build (compilers,
  # architecture, minimum macOS version).
  set(DOX_EP_ARGS -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER} -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
  foreach(var CMAKE_OSX_ARCHITECTURES CMAKE_OSX_DEPLOYMENT_TARGET CMAKE_OSX_SYSROOT CMAKE_ASM_NASM_COMPILER CMAKE_MAKE_PROGRAM
              CMAKE_EXE_LINKER_FLAGS)
    if(${var})
      list(APPEND DOX_EP_ARGS "-D${var}=${${var}}")
    endif()
  endforeach()
  set(DOX_QPDF_DEP_ARGS "")
  set(DOX_QPDF_DEPENDS "")
  if(DOX_BUNDLED_CODECS)
    set(DOX_ZLIB_VERSION 1.4)
    set(DOX_ZLIB_SHA256 02dd159783677a749c04adbdd02b55b8a2bcc7e054f51b76b549199a916ad584)
    set(DOX_JPEG_VERSION 3.2.1)
    set(DOX_JPEG_SHA256 c27ad72a68da151177929aa969ae773a2da5ac2af9ce946079314fdac8cece7f)
    dox_fetch(zlib-${DOX_ZLIB_VERSION}
              https://github.com/madler/zlib/releases/download/v${DOX_ZLIB_VERSION}/zlib-${DOX_ZLIB_VERSION}.tar.gz
              ${DOX_ZLIB_SHA256})
    dox_fetch(libjpeg-turbo-${DOX_JPEG_VERSION}
              https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/${DOX_JPEG_VERSION}/libjpeg-turbo-${DOX_JPEG_VERSION}.tar.gz
              ${DOX_JPEG_SHA256})
    # macOS: their malloc, calloc, realloc and free are the heap counter's (see dox_heap above).
    set(DOX_CODEC_ALLOC_DEFS "")
    if(APPLE)
      set(DOX_CODEC_ALLOC_DEFS malloc=dox_heap_malloc calloc=dox_heap_calloc realloc=dox_heap_realloc free=dox_heap_free)
    endif()

    # zlib: the deflate/inflate sources (no gz* file functions: qpdf does not use them), compiled here.
    set(DOX_ZLIB_SOURCE ${DOX_DEPS_DIR}/src/zlib-${DOX_ZLIB_VERSION})
    set(DOX_ZLIB_FILES adler32.c compress.c crc32.c deflate.c infback.c inffast.c inflate.c inftrees.c trees.c uncompr.c zutil.c)
    list(TRANSFORM DOX_ZLIB_FILES PREPEND ${DOX_ZLIB_SOURCE}/)
    add_library(dox_zlib STATIC ${DOX_ZLIB_FILES})
    target_include_directories(dox_zlib PUBLIC ${DOX_ZLIB_SOURCE})
    target_compile_definitions(dox_zlib PRIVATE ${DOX_CODEC_ALLOC_DEFS})
    target_compile_options(dox_zlib PRIVATE -ffunction-sections -fdata-sections)
    if(APPLE)
      target_link_libraries(dox_zlib PUBLIC dox_heap)
    endif()

    # libjpeg-turbo: its own build (SIMD, generated headers), static library only, installed into a private prefix.
    set(DOX_JPEG_PREFIX ${DOX_DEPS_DIR}/install/libjpeg-turbo-${DOX_JPEG_VERSION})
    set(DOX_JPEG_LIB ${DOX_JPEG_PREFIX}/lib/${CMAKE_STATIC_LIBRARY_PREFIX}jpeg${CMAKE_STATIC_LIBRARY_SUFFIX})
    set(DOX_JPEG_C_FLAGS "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections")
    foreach(def ${DOX_CODEC_ALLOC_DEFS})
      string(APPEND DOX_JPEG_C_FLAGS " -D${def}")
    endforeach()
    ExternalProject_Add(dox_jpeg_build
      SOURCE_DIR ${DOX_DEPS_DIR}/src/libjpeg-turbo-${DOX_JPEG_VERSION}
      BINARY_DIR ${DOX_DEPS_DIR}/build/libjpeg-turbo-${DOX_JPEG_VERSION}
      PREFIX ${DOX_DEPS_DIR}/ep
      DOWNLOAD_COMMAND ""
      UPDATE_COMMAND ""
      CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release
                 -DCMAKE_INSTALL_PREFIX=${DOX_JPEG_PREFIX}
                 -DCMAKE_INSTALL_LIBDIR=lib
                 ${DOX_EP_ARGS}
                 "-DCMAKE_C_FLAGS=${DOX_JPEG_C_FLAGS}"
                 -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF
                 -DWITH_JPEG8=ON -DREQUIRE_SIMD=ON
      # Only the library: its helper programs (simd/simdcoverage) would link it without dox_heap on macOS.
      BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target jpeg-static
      INSTALL_COMMAND ${CMAKE_COMMAND} --install <BINARY_DIR>
      BUILD_BYPRODUCTS ${DOX_JPEG_LIB})
    add_library(dox_jpeg STATIC IMPORTED)
    file(MAKE_DIRECTORY ${DOX_JPEG_PREFIX}/include)
    set_target_properties(dox_jpeg PROPERTIES
      IMPORTED_LOCATION ${DOX_JPEG_LIB}
      INTERFACE_INCLUDE_DIRECTORIES ${DOX_JPEG_PREFIX}/include)
    if(APPLE)
      set_property(TARGET dox_jpeg PROPERTY INTERFACE_LINK_LIBRARIES dox_heap)
    endif()
    add_dependencies(dox_jpeg dox_jpeg_build)
    set(DOX_ZLIB_TARGET dox_zlib)
    set(DOX_JPEG_TARGET dox_jpeg)
    # qpdf's build finds exactly these: the paths are given, and pkg-config looks into an empty directory.
    file(MAKE_DIRECTORY ${DOX_DEPS_DIR}/no-pkgconfig)
    set(DOX_QPDF_DEP_ARGS -DZLIB_H_PATH=${DOX_ZLIB_SOURCE} -DZLIB_LIB_PATH=$<TARGET_FILE:dox_zlib>
                          -DLIBJPEG_H_PATH=${DOX_JPEG_PREFIX}/include -DLIBJPEG_LIB_PATH=${DOX_JPEG_LIB})
    set(DOX_QPDF_CMAKE ${CMAKE_COMMAND} -E env PKG_CONFIG_LIBDIR=${DOX_DEPS_DIR}/no-pkgconfig PKG_CONFIG_PATH= ${CMAKE_COMMAND})
    set(DOX_QPDF_DEPENDS dox_jpeg_build dox_zlib)
  else()
    # qpdf's other dependencies stay the system's zlib and libjpeg.
    pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)
    pkg_check_modules(JPEG REQUIRED IMPORTED_TARGET libjpeg)
    set(DOX_ZLIB_TARGET PkgConfig::ZLIB)
    set(DOX_JPEG_TARGET PkgConfig::JPEG)
    set(DOX_QPDF_CMAKE ${CMAKE_COMMAND})
  endif()

  # qpdf: its own build, static library only, native crypto only. Sections are kept separate so that the link drops what
  # dox-validate does not use (writer, job, JSON).
  set(DOX_QPDF_SOURCE ${DOX_DEPS_DIR}/src/qpdf-${DOX_QPDF_VERSION})
  set(DOX_QPDF_BUILD ${DOX_DEPS_DIR}/build/qpdf-${DOX_QPDF_VERSION})
  set(DOX_QPDF_LIB ${DOX_QPDF_BUILD}/libqpdf/libqpdf.a)
  ExternalProject_Add(dox_qpdf_build
    SOURCE_DIR ${DOX_QPDF_SOURCE}
    BINARY_DIR ${DOX_QPDF_BUILD}
    PREFIX ${DOX_DEPS_DIR}/ep
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    DEPENDS ${DOX_QPDF_DEPENDS}
    CMAKE_COMMAND ${DOX_QPDF_CMAKE}
    CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release
               -DCMAKE_INSTALL_PREFIX=${DOX_DEPS_DIR}/install   # never installed; only the static library is built
               ${DOX_EP_ARGS}
               "-DCMAKE_C_FLAGS=${CMAKE_C_FLAGS}"
               "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
               "-DCMAKE_C_FLAGS_RELEASE=-O2 -DNDEBUG -ffunction-sections -fdata-sections"
               "-DCMAKE_CXX_FLAGS_RELEASE=-O2 -DNDEBUG -ffunction-sections -fdata-sections"
               -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON
               -DREQUIRE_CRYPTO_NATIVE=ON -DUSE_IMPLICIT_CRYPTO=OFF
               -DBUILD_DOC=OFF -DINSTALL_EXAMPLES=OFF
               ${DOX_QPDF_DEP_ARGS}
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target libqpdf
    BUILD_BYPRODUCTS ${DOX_QPDF_LIB}
    INSTALL_COMMAND "")
  add_library(dox_qpdf STATIC IMPORTED)
  set_target_properties(dox_qpdf PROPERTIES
    IMPORTED_LOCATION ${DOX_QPDF_LIB}
    INTERFACE_INCLUDE_DIRECTORIES ${DOX_QPDF_SOURCE}/include
    # DOX_QPDF_PINNED: this exact qpdf is linked statically, so core/cos.cpp may call the dictionary lookup that
    # qpdf's shared library does not export (one search per key instead of two).
    INTERFACE_COMPILE_DEFINITIONS DOX_QPDF_PINNED
    INTERFACE_LINK_LIBRARIES "${DOX_JPEG_TARGET};${DOX_ZLIB_TARGET}")
  if(WIN32)   # qpdf's random numbers (CryptGenRandom) and its other Windows calls
    set_property(TARGET dox_qpdf APPEND PROPERTY INTERFACE_LINK_LIBRARIES advapi32)
  endif()
  add_dependencies(dox_qpdf dox_qpdf_build)

  add_library(dox_pugixml STATIC ${DOX_DEPS_DIR}/src/pugixml-${DOX_PUGIXML_VERSION}/src/pugixml.cpp)
  target_include_directories(dox_pugixml PUBLIC ${DOX_DEPS_DIR}/src/pugixml-${DOX_PUGIXML_VERSION}/src)
  target_compile_options(dox_pugixml PRIVATE -ffunction-sections -fdata-sections)

  set(DOX_QPDF_TARGET dox_qpdf)
  set(DOX_PUGIXML_TARGET dox_pugixml)
else()
  pkg_check_modules(QPDF REQUIRED IMPORTED_TARGET libqpdf>=12)
  pkg_check_modules(PUGIXML REQUIRED IMPORTED_TARGET pugixml)
  pkg_check_modules(ZLIB REQUIRED IMPORTED_TARGET zlib)
  set(DOX_ZLIB_TARGET PkgConfig::ZLIB)
  set(DOX_QPDF_TARGET PkgConfig::QPDF)
  set(DOX_PUGIXML_TARGET PkgConfig::PUGIXML)
endif()

# The rule catalogue (catalog/*.json) is embedded at build time; it is the single source of truth for rule ids,
# titles, severities, standards references and the requirements that need human evaluation.
set(DOX_CATALOG_DIR ${CMAKE_CURRENT_SOURCE_DIR}/catalog CACHE PATH "Directory with rules.json, wcag2.json and matrix.json")
set(EQX_GEN ${CMAKE_CURRENT_BINARY_DIR}/gen/catalog_data.cpp)
# Rule ids and families as constant expressions (included by rules/catalog.h as "catalog_index.h"): rule lookups by
# name and the ownership table are resolved at compile time.
set(EQX_GEN_INDEX ${CMAKE_CURRENT_BINARY_DIR}/gen/catalog_index.h)
add_custom_command(
  OUTPUT ${EQX_GEN} ${EQX_GEN_INDEX}
  COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_catalog.py
          ${DOX_CATALOG_DIR}/rules.json ${DOX_CATALOG_DIR}/wcag2.json ${DOX_CATALOG_DIR}/matrix.json ${EQX_GEN}
          ${EQX_GEN_INDEX}
  DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_catalog.py
          ${DOX_CATALOG_DIR}/rules.json
          ${DOX_CATALOG_DIR}/wcag2.json
          ${DOX_CATALOG_DIR}/matrix.json
  COMMENT "Generating the embedded rule catalogue")

file(GLOB_RECURSE EQX_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
list(REMOVE_ITEM EQX_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/util/heap_limit.cpp)

add_library(eqx_core STATIC ${EQX_SOURCES} ${EQX_GEN} ${EQX_GEN_INDEX})
target_include_directories(eqx_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_BINARY_DIR}/gen)
target_compile_definitions(eqx_core PUBLIC DOX_VALIDATE_VERSION="${PROJECT_VERSION}")
# Threads: std::call_once (engine/validate.cpp) needs libpthread where glibc has it apart (before 2.34); empty otherwise.
target_link_libraries(eqx_core PUBLIC ${DOX_QPDF_TARGET} ${DOX_PUGIXML_TARGET} ${DOX_ZLIB_TARGET} Threads::Threads)
target_link_libraries(dox_heap PRIVATE ${DOX_PUGIXML_TARGET})   # pugixml's allocation functions (macOS)
target_compile_options(eqx_core PRIVATE -Wall -Wextra -Wno-unused-parameter)
# The rule tables are compiled by consteval functions (containment, catalogue index). GCC evaluates up to 2^33 operations by
# default; Clang stops after about a million steps, too few for them.
target_compile_options(eqx_core PRIVATE $<$<CXX_COMPILER_ID:Clang,AppleClang>:-fconstexpr-steps=1000000000>)
# Floating point is evaluated as written on every platform: no fused multiply-add contracted from a * b + c (GCC and Clang
# contract by default where the instruction set has one, as arm64 has; x86_64 without -march has none). The contrast and
# geometry checks then compute the same values, and report the same findings, on x86_64 and arm64.
target_compile_options(eqx_core PUBLIC -ffp-contract=off)

# Start-up: the dynamic loader's work is a visible part of a small document's run time.
#   --gc-sections           unused functions and tables are not linked in (fewer pages to map and relocate)
#   -z pack-relative-relocs the relative relocations of the position-independent executable in the compact RELR
#                           format. Needs binutils >= 2.38 to link and glibc >= 2.36 to run, so it is used only
#                           when a test program linked with it also runs here (never when cross-compiling).
include(CheckCXXSourceRuns)
target_compile_options(eqx_core PRIVATE -ffunction-sections -fdata-sections)
if(APPLE)
  set(DOX_LINK_OPTIONS -Wl,-dead_strip)   # ld64's --gc-sections
elseif(WIN32)
  # -static: libstdc++, libgcc and winpthreads are linked in; the executable needs only Windows' own DLLs.
  set(DOX_LINK_OPTIONS -Wl,--gc-sections -static)
else()
  set(DOX_LINK_OPTIONS -Wl,--gc-sections)
  if(NOT CMAKE_CROSSCOMPILING)
    set(CMAKE_REQUIRED_LINK_OPTIONS -Wl,-z,pack-relative-relocs)
    check_cxx_source_runs("int main() { return 0; }" DOX_HAVE_RELR)
    unset(CMAKE_REQUIRED_LINK_OPTIONS)
    if(DOX_HAVE_RELR)
      list(APPEND DOX_LINK_OPTIONS -Wl,-z,pack-relative-relocs)
    endif()
  endif()
endif()
if(DOX_STATIC_DEPS AND NOT APPLE AND NOT WIN32)
  # Without libstdc++.so and libgcc_s.so the loader has about 3000 fewer symbols to bind. Needs the static libstdc++
  # (part of GCC on Arch and Debian, the package libstdc++-static on Fedora).
  set(CMAKE_REQUIRED_LINK_OPTIONS -static-libstdc++ -static-libgcc)
  include(CheckCXXSourceCompiles)
  check_cxx_source_compiles("#include <string>\nint main(int c, char** v) { return static_cast<int>(std::string(v[0]).size()) - c; }"
                            DOX_HAVE_STATIC_LIBSTDCXX)
  unset(CMAKE_REQUIRED_LINK_OPTIONS)
  if(DOX_HAVE_STATIC_LIBSTDCXX)
    list(APPEND DOX_LINK_OPTIONS -static-libstdc++ -static-libgcc)
  else()
    message(WARNING "DOX_STATIC_DEPS: no static libstdc++ found; libstdc++ stays a shared library")
  endif()
endif()

add_executable(dox-validate ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp)
target_link_libraries(dox-validate PRIVATE eqx_core dox_heap)
target_link_options(dox-validate PRIVATE ${DOX_LINK_OPTIONS})
if(WIN32)
  # The validation stack (kStackBytes in src/main.cpp) is the main thread's: 256 MiB reserved and committed, so that it
  # counts against --max-memory-mb from the start as it does on Linux and never fails to grow.
  # -Xlinker passes the argument as it is (LINKER: would become -Wl, which splits at the comma).
  target_link_options(dox-validate PRIVATE "SHELL:-Xlinker --stack=268435456,268435456")
endif()
install(TARGETS dox-validate RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# License and third-party notices travel with every installed binary (MPL-2.0, BSD-3-Clause, Apache-2.0 notices).
install(FILES LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY LICENSES DESTINATION ${CMAKE_INSTALL_DOCDIR})
# The licence files of the libraries a self-contained build embeds, as their projects publish them.
if(DOX_STATIC_DEPS)
  set(DOX_TP ${CMAKE_INSTALL_DOCDIR}/third-party)
  install(FILES ${DOX_QPDF_SOURCE}/LICENSE.txt ${DOX_QPDF_SOURCE}/NOTICE.md DESTINATION ${DOX_TP}/qpdf)
  install(FILES ${DOX_DEPS_DIR}/src/pugixml-${DOX_PUGIXML_VERSION}/LICENSE.md DESTINATION ${DOX_TP}/pugixml)
  if(DOX_BUNDLED_CODECS)
    install(FILES ${DOX_ZLIB_SOURCE}/LICENSE DESTINATION ${DOX_TP}/zlib)
    install(FILES ${DOX_DEPS_DIR}/src/libjpeg-turbo-${DOX_JPEG_VERSION}/LICENSE.md
                  ${DOX_DEPS_DIR}/src/libjpeg-turbo-${DOX_JPEG_VERSION}/README.ijg DESTINATION ${DOX_TP}/libjpeg-turbo)
  endif()
  if(MINGW)
    # -static links the MinGW-w64 runtime, winpthreads, libstdc++ and libgcc in: their notices, from the toolchain
    # (MSYS2 installs them under share/licenses).
    get_filename_component(DOX_MINGW_PREFIX ${CMAKE_CXX_COMPILER} DIRECTORY)
    get_filename_component(DOX_MINGW_PREFIX ${DOX_MINGW_PREFIX} DIRECTORY)
    file(GLOB DOX_MINGW_LICENSES LIST_DIRECTORIES true ${DOX_MINGW_PREFIX}/share/licenses/crt
         ${DOX_MINGW_PREFIX}/share/licenses/winpthreads ${DOX_MINGW_PREFIX}/share/licenses/gcc-libs
         ${DOX_MINGW_PREFIX}/share/licenses/libwinpthread ${DOX_MINGW_PREFIX}/share/licenses/headers)
    if(NOT DOX_MINGW_LICENSES)
      message(FATAL_ERROR "The MinGW-w64 runtime licences were not found under ${DOX_MINGW_PREFIX}/share/licenses")
    endif()
    foreach(dir ${DOX_MINGW_LICENSES})
      get_filename_component(name ${dir} NAME)
      install(DIRECTORY ${dir}/ DESTINATION ${DOX_TP}/mingw-w64-${name})
    endforeach()
  endif()
endif()

# Legacy name used by existing EqualDoX tooling: a link to dox-validate in the build tree (not installed).
# `ninja eqx-validate` builds it (and dox-validate). Windows: a copy, eqx-validate.exe (a symbolic link needs a privilege
# there); the program recognises the name either way.
if(WIN32)
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/eqx-validate.exe
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:dox-validate> ${CMAKE_CURRENT_BINARY_DIR}/eqx-validate.exe
    DEPENDS dox-validate
    COMMENT "Copying dox-validate.exe to eqx-validate.exe")
  add_custom_target(legacy-name-link ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/eqx-validate.exe)
else()
  add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/eqx-validate
    COMMAND ${CMAKE_COMMAND} -E create_symlink dox-validate ${CMAKE_CURRENT_BINARY_DIR}/eqx-validate
    DEPENDS dox-validate
    COMMENT "Linking eqx-validate -> dox-validate")
  add_custom_target(legacy-name-link ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/eqx-validate)
endif()

# Unit tests (fast, no external tools): tests/unit/*.cpp, run with `ctest` or ./eqx-unit-tests.
# EQX_FIXTURES_DIR: optional directory of additional fixture PDFs; tests that need it are skipped without it.
set(EQX_FIXTURES_DIR "" CACHE PATH "Optional directory with additional fixture PDFs for unit tests")

option(DOX_BUILD_TESTS "Build the unit tests" ON)
file(GLOB EQX_UNIT_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/*.cpp)
if(DOX_BUILD_TESTS AND EQX_UNIT_TESTS)
  add_executable(eqx-unit-tests ${EQX_UNIT_TESTS})
  target_link_libraries(eqx-unit-tests PRIVATE eqx_core)
  target_link_options(eqx-unit-tests PRIVATE ${DOX_LINK_OPTIONS})
  if(WIN32)   # the tests run on the main thread: the 8 MiB a Linux main thread has would do, 1 MiB does not
    target_link_options(eqx-unit-tests PRIVATE "SHELL:-Xlinker --stack=268435456")
  endif()
  if(EQX_FIXTURES_DIR)
    target_compile_definitions(eqx-unit-tests PRIVATE EQX_FIXTURES_DIR="${EQX_FIXTURES_DIR}")
  endif()
  enable_testing()
  add_test(NAME unit COMMAND eqx-unit-tests)
endif()
