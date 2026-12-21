cmake_minimum_required(VERSION 3.20)
project(VaCuusPreview LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Preview REQUIRED IMPORTED_TARGET sdl2 SDL2_image freetype2 libpng json-c)
pkg_check_modules(Shaping IMPORTED_TARGET harfbuzz icu-uc)
find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)
get_filename_component(plugin "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(vendor "${plugin}/Source/ThirdParty")
set(rml "${vendor}/RmlUi")
set(module "${plugin}/Source/VaCuusRml/Private")
set(js "${vendor}/quickjs-ng")
set(svg "${vendor}/lunasvg")
set(lottie "${vendor}/rlottie")

# Build the same translation units as the plugin, including its vector resource adapter.
file(GLOB sources CONFIGURE_DEPENDS "${module}/Gen/*.cpp" "${module}/VectorGen/*.cpp" "${module}/VectorGen/*.c")
add_library(preview_core STATIC ${sources} "${module}/VaCuusVectorResources.cpp" "${module}/VaCuusScriptDocument.cpp"
    "${rml}/Backends/RmlUi_Renderer_GL3.cpp" "${js}/quickjs.c" "${js}/dtoa.c" "${js}/libregexp.c" "${js}/libunicode.c")
# VaCuusReplayRenderer.cpp defaults vacuus.ViewSampleCount to one. The GL
# backend otherwise enables multisampling on edges that Unreal samples once.
set_source_files_properties("${rml}/Backends/RmlUi_Renderer_GL3.cpp" PROPERTIES
    COMPILE_DEFINITIONS RMLUI_NUM_MSAA_SAMPLES=0)
target_include_directories(preview_core PUBLIC "${module}/../Public" "${rml}/Include" "${rml}/Backends" "${js}"
    PRIVATE "${module}" "${rml}/Source/Core" "${rml}/Source/Core/Elements" "${rml}/Source/Core/Layout"
    "${rml}/Source/Core/FontEngineDefault" "${svg}/include" "${svg}/source" "${svg}/plutovg/include" "${svg}/plutovg/source"
    "${lottie}" "${lottie}/inc" "${lottie}/src/vector" "${lottie}/src/vector/freetype" "${lottie}/src/vector/pixman"
    "${lottie}/src/lottie" "${lottie}/src/lottie/zip")
target_compile_definitions(preview_core PUBLIC VACUUS_STANDALONE RMLUI_STATIC_LIB ITLIB_FLAT_MAP_NO_THROW=1
    PRIVATE _GNU_SOURCE RMLUI_VERSION="6.3" RMLUI_FONT_ENGINE_FREETYPE RMLUI_SVG_PLUGIN RMLUI_LOTTIE_PLUGIN
    LUNASVG_BUILD_STATIC PLUTOVG_BUILD_STATIC RLOTTIE_BUILD_STATIC LUNASVG_DISABLE_LOAD_SYSTEM_FONTS
    PLUTOVG_DISABLE_FONT_FACE_CACHE_LOAD RLOTTIE_NO_NEON_ASM)
target_link_libraries(preview_core PUBLIC PkgConfig::Preview Threads::Threads ${CMAKE_DL_LIBS})
if(Shaping_FOUND)
    target_compile_definitions(preview_core PUBLIC VACUUS_TEXT_SHAPING=1)
    target_link_libraries(preview_core PUBLIC PkgConfig::Shaping)
endif()
if(WIN32)
    target_link_libraries(preview_core PUBLIC shlwapi)
endif()
add_executable(vacuus-preview preview.cpp script.cpp materials.cpp
    "${plugin}/Source/VaCuus/Private/VaCuusMaterialBoxDecorator.cpp")
target_include_directories(vacuus-preview PRIVATE "${plugin}/Source/VaCuus/Internal")
target_link_libraries(vacuus-preview PRIVATE preview_core ZLIB::ZLIB)
if(APPLE)
    target_link_options(vacuus-preview PRIVATE "-Wl,-headerpad_max_install_names")
elseif(MINGW)
    target_sources(vacuus-preview PRIVATE windows.rc)
    target_include_directories(vacuus-preview PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_options(vacuus-preview PRIVATE -Wl,--stack,8388608 -Wl,--subsystem,console)
endif()
option(VACUUS_PREVIEW_PORTABLE "Use runtime asset paths only" OFF)
if(VACUUS_PREVIEW_PORTABLE)
    target_compile_definitions(vacuus-preview PRIVATE VACUUS_DEVUI=".")
else()
    target_compile_definitions(vacuus-preview PRIVATE VACUUS_DEVUI="${plugin}/Content/DevUI")
endif()
if(NOT MSVC)
    target_compile_options(preview_core PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:-include;cstdint>")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS facade.js)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/facade.js" FACADE)
configure_file(facade.h.in facade.h @ONLY)
target_include_directories(vacuus-preview PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
find_program(CARGO cargo REQUIRED)
add_custom_target(preview_cli ALL
    COMMAND "${CARGO}" build --locked --release --target-dir "${CMAKE_CURRENT_SOURCE_DIR}/target"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/target/release/vacuus${CMAKE_EXECUTABLE_SUFFIX}" "$<TARGET_FILE_DIR:vacuus-preview>"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    VERBATIM)

include(CTest)
if(BUILD_TESTING)
    add_test(NAME preview_cli
        COMMAND "${CMAKE_COMMAND}" -E env
            "VACUUS_DEVUI=${plugin}/Content/DevUI"
            "VACUUS_PREVIEW_CLI=$<TARGET_FILE_DIR:vacuus-preview>/vacuus${CMAKE_EXECUTABLE_SUFFIX}"
            "${CARGO}" test --locked --release --target-dir "${CMAKE_CURRENT_SOURCE_DIR}/target"
            -- --test-threads=1
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    # CTest times the entire serial Cargo suite, including compilation and
    # OpenGL shader startup. A cold Apple Silicon runner hit 120s at test 68.
    if(APPLE)
        set_tests_properties(preview_cli PROPERTIES TIMEOUT 300)
    else()
        set_tests_properties(preview_cli PROPERTIES TIMEOUT 120)
    endif()
endif()
