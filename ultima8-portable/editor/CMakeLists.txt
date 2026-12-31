# u8edit: an editor for Ultima VIII's world and game data.
#
# It reads and writes the game's files itself and shares no code with the game build, so it is a
# project of its own:
#
#   cmake -S editor -B build/editor -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/editor
#
# It needs Qt 6 (Widgets and Network), 6.2 or newer. -DU8EDIT_TESTS=ON also builds u8edit-tests (needs Qt
# Test), which edits a copy of the game data given in U8_DATA.
cmake_minimum_required(VERSION 3.19)
project(u8edit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(U8EDIT_TESTS "Build u8edit-tests" OFF)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Network)

add_library(u8edit_core STATIC
	src/data/changes.cpp
	src/data/changes.h
	src/data/check.cpp
	src/data/check.h
	src/data/clip.cpp
	src/data/clip.h
	src/data/disasm.cpp
	src/data/disasm.h
	src/data/film.cpp
	src/data/globfit.cpp
	src/data/globfit.h
	src/data/film.h
	src/data/flex.cpp
	src/data/flex.h
	src/data/gamefiles.cpp
	src/data/gamefiles.h
	src/data/gamenames.cpp
	src/data/gamenames.h
	src/data/gametables.cpp
	src/data/gametables.h
	src/data/itemcache.cpp
	src/data/language.cpp
	src/data/language.h
	src/data/importmap.cpp
	src/data/importmap.h
	src/data/itemcache.h
	src/data/itemnames.cpp
	src/data/itemnames.h
	src/data/livematch.cpp
	src/data/livematch.h
	src/data/modfile.cpp
	src/data/modfile.h
	src/data/recovery.cpp
	src/data/recovery.h
	src/data/scene.cpp
	src/data/scene.h
	src/data/sceneplay.cpp
	src/data/sceneplay.h
	src/data/shapes.cpp
	src/data/sprites.cpp
	src/data/sprites.h
	src/data/shapes.h
	src/data/ucasm.cpp
	src/data/ucasm.h
	src/data/ucast.cpp
	src/data/ucast.h
	src/data/ucdecomp.cpp
	src/data/ucdecomp.h
	src/data/uccomp.cpp
	src/data/uccomp.h
	src/data/ucgen.cpp
	src/data/uclink.cpp
	src/data/ucstack.cpp
	src/data/uclink.h
	src/data/ucpatch.cpp
	src/data/ucpatch.h
	src/data/ucgen.h
	src/data/ucnotes.cpp
	src/data/ucnotes.h
	src/data/debugpoint.cpp
	src/data/debugpoint.h
	src/data/stoppedscript.cpp
	src/data/stoppedscript.h
	src/data/ucparse.cpp
	src/data/ucplaces.cpp
	src/data/ucplaces.h
	src/data/ucparse.h
	src/data/ucode.cpp
	src/data/ucode.h
	src/data/ucvm.cpp
	src/data/ucvm.h
	src/data/intrinsics.inc
	src/data/usecode.cpp
	src/data/usecode.h
	src/data/voices.cpp
	src/data/voices.h
	src/data/world.cpp
	src/data/world.h
	src/ui/changesview.cpp
	src/ui/changesview.h
	src/ui/checkview.cpp
	src/ui/checkview.h
	src/ui/edits.cpp
	src/ui/edits.h
	src/ui/flagsview.cpp
	src/ui/flagsview.h
	src/ui/gamedata.cpp
	src/ui/gamedata.h
	src/ui/flowlayout.cpp
	src/ui/flowlayout.h
	src/ui/globeditor.cpp
	src/ui/globeditor.h
	src/ui/globpicker.cpp
	src/ui/globpicker.h
	src/ui/graphview.cpp
	src/ui/graphview.h
	src/ui/importdialog.cpp
	src/ui/importdialog.h
	src/ui/itempanel.cpp
	src/ui/itempanel.h
	src/ui/liveedits.cpp
	src/ui/liveedits.h
	src/ui/livelink.cpp
	src/ui/livelink.h
	src/ui/mainwindow.cpp
	src/ui/modlist.cpp
	src/ui/modlist.h
	src/ui/mainwindow.h
	src/ui/manualview.cpp
	src/ui/manualview.h
	src/ui/maprender.cpp
	src/ui/maprender.h
	src/ui/mapview.cpp
	src/ui/mapview.h
	src/ui/minimap.cpp
	src/ui/names.cpp
	src/ui/player.cpp
	src/ui/player.h
	src/ui/names.h
	src/ui/itemlist.cpp
	src/ui/itemlist.h
	src/ui/itemquery.cpp
	src/ui/itemquery.h
	src/ui/scenepreview.cpp
	src/ui/scenepreview.h
	src/ui/scenesview.cpp
	src/ui/scenesview.h
	src/ui/searchpanel.cpp
	src/ui/searchpanel.h
	src/ui/minimap.h
	src/ui/shapebrowser.cpp
	src/ui/shapetype.cpp
	src/ui/shapetype.h
	src/ui/spriteeditor.cpp
	src/ui/spriteeditor.h
	src/ui/shapebrowser.h
	src/ui/translatedialog.cpp
	src/ui/translatedialog.h
	src/ui/filmview.cpp
	src/ui/filmview.h
	src/ui/voicesview.cpp
	src/ui/voicesview.h
	src/ui/workspaces.cpp
	src/ui/workspaces.h
	src/ui/staymenu.h
	src/data/workcopy.cpp
	src/data/adventure.cpp
	src/data/anims.cpp
	src/data/anims.h
	src/data/rolls.cpp
	src/data/rolls.h
	src/data/texts.cpp
	src/data/texts.h
	src/data/talk.cpp
	src/data/talk.h
	src/data/tunes.cpp
	src/data/tunes.h
	src/data/effects.cpp
	src/data/effects.h
	src/ui/soundsview.cpp
	src/ui/soundsview.h
	src/ui/fileview.h
	src/ui/animview.cpp
	src/ui/animview.h
	src/ui/artview.cpp
	src/ui/artview.h
	src/ui/textsview.cpp
	src/ui/textsview.h
	src/ui/talkdialog.cpp
	src/ui/talkdialog.h
	src/data/adventure.h
	src/data/workcopy.h
	src/ui/codetext.cpp
	src/ui/codetext.h
	src/ui/breakdialog.cpp
	src/ui/breakdialog.h
	src/ui/scriptsview.cpp
	src/ui/scriptsview.h
	src/ui/usecodegraph.cpp
	src/ui/usecodegraph.h
	src/ui/usecodesource.cpp
	src/ui/usecodesource.h
	src/ui/usecodeview.cpp
	src/ui/usecodeview.h
)
target_include_directories(u8edit_core PUBLIC src)
# The manual (Help > Manual), built into the program.
qt_add_resources(u8edit_core manual PREFIX /manual BASE manual FILES manual/manual.html)
target_link_libraries(u8edit_core PUBLIC Qt6::Widgets Qt6::Network)
if(WIN32)
	target_link_libraries(u8edit_core PUBLIC winmm)	# PlaySound (ui/player.cpp)
endif()

add_executable(u8edit WIN32 MACOSX_BUNDLE src/main.cpp)
target_link_libraries(u8edit PRIVATE u8edit_core)

# The translations the editor comes with (File > Apply a Translation): the tables and their
# font patches from tools/lang, copied to languages/ beside the program.
set(U8EDIT_LANGUAGES tools/lang/pt_BR.json tools/lang/u8fonts-pt.json)
foreach(f ${U8EDIT_LANGUAGES})
	get_filename_component(name ${f} NAME)
	add_custom_command(TARGET u8edit POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:u8edit>/languages
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/${f}
			$<TARGET_FILE_DIR:u8edit>/languages/${name})
endforeach()

foreach(target u8edit_core u8edit)
	if(MSVC)
		target_compile_options(${target} PRIVATE /W4 /permissive-)
	else()
		target_compile_options(${target} PRIVATE -Wall -Wextra)
	endif()
endforeach()

if(U8EDIT_TESTS)
	find_package(Qt6 REQUIRED COMPONENTS Test)
	add_executable(u8edit-tests tests/tests.cpp)
	target_link_libraries(u8edit-tests PRIVATE u8edit_core Qt6::Test)
	target_compile_definitions(u8edit-tests PRIVATE U8EDIT_LANG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tools/lang"
		TESTS_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
	add_dependencies(u8edit-tests u8edit)
	# What the game cannot take, with the port's own drawers for the pictures.
	add_executable(u8edit-rules tests/rules.cpp tests/drawers/drawers.cpp tests/drawers/drawers.h
		../../port/asm/skipdraw.cpp ../../port/asm/flipskip.cpp ../../port/asm/sdxf.cpp ../../port/asm/sdfxf.cpp
		../../port/asm/sddxf.cpp ../../port/asm/sdfdxf.cpp)
	target_include_directories(u8edit-rules PRIVATE tests/drawers)
	target_link_libraries(u8edit-rules PRIVATE u8edit_core Qt6::Test)
endif()
