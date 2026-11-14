# The port side of tools/u8fuzz.py: a shared library (u8fuzzhost.dll / libu8fuzzhost.so) built
# from the port's own sources for the routines under test, plus thin glue (glue_*.cpp) that
# gives each routine a C entry point taking plain buffers, and names the port's globals.
#
# Configure and build (u8fuzz.py does this itself when the library is missing or stale):
#   cmake -S tools/fuzz/host -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build <build>
#
# Port sources are compiled with the same options as the game's u8_game library
# (ultima8-portable/CMakeLists.txt), so the code under test is the code the game runs.
cmake_minimum_required(VERSION 3.20)
project(u8fuzzhost LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_EXTENSIONS ON)

get_filename_component(U8_PORT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../ultima8-portable" ABSOLUTE)
set(U8_GAME_DIR "${U8_PORT_DIR}/game")

# Port sources linked as they are (one object each). A glue file that needs a module's
# file-scope statics includes that module's .cpp instead (see glue_randint.cpp), and the module
# is then not listed here.
set(FUZZ_PORT_SOURCES
    "${U8_GAME_DIR}/u8/vdputpix.cpp"
)

# ---- draw family (scale.cpp is included by glue_scale.cpp instead)
list(APPEND FUZZ_PORT_SOURCES
    "${U8_GAME_DIR}/u8/clrvpt.cpp"
    "${U8_GAME_DIR}/u8/vdbox.cpp"
    "${U8_GAME_DIR}/u8/vdrect.cpp"
    "${U8_GAME_DIR}/u8/vdline.cpp"
    "${U8_GAME_DIR}/u8/cpyvpt.cpp"
    "${U8_GAME_DIR}/u8/tmsvrect.cpp"
    "${U8_GAME_DIR}/u8/tmrsrect.cpp"
    "${U8_GAME_DIR}/u8/cpyvd.cpp"
    "${U8_GAME_DIR}/u8/skipdraw.cpp"
    "${U8_GAME_DIR}/u8/flipskip.cpp"
    "${U8_GAME_DIR}/u8/sdxf.cpp"
    "${U8_GAME_DIR}/u8/sdfxf.cpp"
    "${U8_GAME_DIR}/u8/sddxf.cpp"
    "${U8_GAME_DIR}/u8/sdfdxf.cpp"
)

file(GLOB FUZZ_GLUE CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/glue_*.cpp")

add_library(u8fuzzhost SHARED ${FUZZ_PORT_SOURCES} ${FUZZ_GLUE} "${CMAKE_CURRENT_SOURCE_DIR}/fuzzhost.cpp")
set_target_properties(u8fuzzhost PROPERTIES PREFIX "" OUTPUT_NAME u8fuzzhost)

# ---- mouse and misc family: port sources linked as they are (glue_ms.cpp, ...). Modules whose
# statics a glue file needs are included there instead (glue_dac.cpp: dac.cpp, sbdac.cpp).
target_sources(u8fuzzhost PRIVATE
    "${U8_GAME_DIR}/u8/msup.cpp"
    "${U8_GAME_DIR}/u8/msdown.cpp"
    "${U8_GAME_DIR}/u8/msleft.cpp"
    "${U8_GAME_DIR}/u8/msright.cpp"
    "${U8_GAME_DIR}/u8/msul.cpp"
    "${U8_GAME_DIR}/u8/msur.cpp"
    "${U8_GAME_DIR}/u8/msdl.cpp"
    "${U8_GAME_DIR}/u8/msdr.cpp"
    "${U8_GAME_DIR}/sound/dcmp8.cpp"
    "${U8_GAME_DIR}/u8/getrgb.cpp"
    "${U8_GAME_DIR}/u8/setrgb.cpp"
)
# ---- end of the mouse and misc block

# The game's include path: every folder under game/, and platform/.
file(GLOB_RECURSE U8_GAME_DIRS LIST_DIRECTORIES true "${U8_GAME_DIR}/*")
set(U8_INCLUDE_DIRS "${U8_GAME_DIR}")
foreach(dir IN LISTS U8_GAME_DIRS)
    if(IS_DIRECTORY "${dir}")
        list(APPEND U8_INCLUDE_DIRS "${dir}")
    endif()
endforeach()
target_include_directories(u8fuzzhost PRIVATE ${U8_INCLUDE_DIRS} "${U8_PORT_DIR}/platform"
    "${CMAKE_CURRENT_SOURCE_DIR}")

# The u8_game options, per compiler (keep in step with ultima8-portable/CMakeLists.txt), less
# the warning list (all warnings off) and, for GCC, -fkeep-inline-functions: that only emits
# inline functions nobody calls, and here those would reference classes this host does not
# link (VideoRestore's vtable from cvport.h). It changes no code that runs.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(u8fuzzhost PRIVATE -fno-delete-null-pointer-checks /clang:-fcheck-new
        /clang:-fwrapv /clang:-fno-strict-aliasing -w)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(u8fuzzhost PRIVATE -fsigned-char -fno-delete-null-pointer-checks -fcheck-new
        -fwrapv -fno-strict-aliasing "SHELL:-Xclang -mno-constructor-aliases" -w)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(u8fuzzhost PRIVATE -fsigned-char -fno-delete-null-pointer-checks -fcheck-new
        -fwrapv -fno-strict-aliasing -fpermissive -w)
endif()

if(MINGW)
    # One file for Python's ctypes to load: the C and C++ runtimes go in. (The game's MinGW
    # link needs --allow-multiple-definition for GCC's per-file copies of U8_INLINE functions,
    # which -fkeep-inline-functions emits; this host does not use that flag and links without.
    # Add it back if a module added here brings such copies in.)
    target_link_options(u8fuzzhost PRIVATE -static -static-libgcc -static-libstdc++)
endif()
