cmake_minimum_required(VERSION 3.21)
project(pxs-av VERSION 0.1.0 LANGUAGES CXX
        DESCRIPTION "Live audio and video for Pixel Stereo applications: NDI, OMT, Syphon, Spout, DeckLink, sound cards (no Qt)")

# A parent that already pulled pxs-av in must not define the targets twice.
if(TARGET pxs-av::core)
    return()
endif()

option(PXS_AV_NDI "NDI transport (the runtime is loaded when used, building needs nothing)" ON)
option(PXS_AV_OMT "OMT transport (libomt is loaded when used, building needs nothing)" ON)
option(PXS_AV_AUDIO "Sound cards, through third_party/miniaudio" ON)
option(PXS_AV_SYPHON "Syphon (macOS), built from third_party/syphon" ON)
option(PXS_AV_SPOUT "Spout (Windows), built from third_party/spout2: never run yet" OFF)
option(PXS_AV_DECKLINK "DeckLink and UltraStudio (the driver is loaded when used), SDK in third_party/decklink" ON)
option(PXS_AV_BUILD_SHARED_C "Also build libpxs_av, the C interface as a shared library (for dart:ffi)" OFF)
option(PXS_AV_BUILD_TESTS "Build the pxs-av tests" ${PROJECT_IS_TOP_LEVEL})
option(PXS_AV_WARNINGS_AS_ERRORS "Treat warnings of pxs-av's own sources as errors (CI)" OFF)
option(PXS_AV_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer (GCC, Clang)" OFF)

find_package(Threads REQUIRED)

# A dependency in third_party that is not there turns its target off, with a warning (git submodule update --init).
function(pxs_av_dependency option file)
    if(${option} AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/${file}")
        message(WARNING "pxs-av: third_party/${file} is missing (git submodule update --init): ${option} turned off")
        set(${option} OFF PARENT_SCOPE)
    endif()
endfunction()
pxs_av_dependency(PXS_AV_AUDIO miniaudio/miniaudio.h)
if(APPLE AND NOT IOS)
    pxs_av_dependency(PXS_AV_SYPHON syphon/SyphonServerBase.h)
else()
    set(PXS_AV_SYPHON OFF)
endif()
if(WIN32)
    pxs_av_dependency(PXS_AV_SPOUT spout2/SPOUTSDK/SpoutGL/SpoutCopy.cpp)
else()
    set(PXS_AV_SPOUT OFF)
endif()

# Warnings and sanitizers apply to pxs-av's own targets only, never to a consumer (they are PRIVATE).
function(pxs_av_harden target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 $<$<BOOL:${PXS_AV_WARNINGS_AS_ERRORS}>:/WX>)
        # The standard C functions Microsoft marks deprecated (_wgetenv) are used on purpose
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow $<$<BOOL:${PXS_AV_WARNINGS_AS_ERRORS}>:-Werror>)
        if(PXS_AV_SANITIZE)
            target_compile_options(${target} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=undefined
                                   -fno-omit-frame-pointer)
            target_link_options(${target} PUBLIC -fsanitize=address,undefined)
        endif()
    endif()
endfunction()

# One static library per module.
function(pxs_av_module name)
    add_library(pxs_av_${name} STATIC ${ARGN})
    add_library(pxs-av::${name} ALIAS pxs_av_${name})
    set_target_properties(pxs_av_${name} PROPERTIES EXPORT_NAME ${name} POSITION_INDEPENDENT_CODE ON CXX_EXTENSIONS OFF
                          CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    target_compile_features(pxs_av_${name} PUBLIC cxx_std_17)
    target_include_directories(pxs_av_${name} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
    pxs_av_harden(pxs_av_${name})
endfunction()

# Frames, conversions and the runtime loader: no dependency.
pxs_av_module(core src/video.cpp src/convert.cpp src/library.cpp)
target_link_libraries(pxs_av_core PUBLIC ${CMAKE_DL_LIBS} Threads::Threads)
set(PXS_AV_MODULES core)

foreach(transport ndi omt)
    string(TOUPPER ${transport} upper)
    if(PXS_AV_${upper})
        pxs_av_module(${transport} src/${transport}.cpp)
        target_link_libraries(pxs_av_${transport} PUBLIC pxs-av::core)
        list(APPEND PXS_AV_MODULES ${transport})
    endif()
endforeach()

if(PXS_AV_AUDIO)
    pxs_av_module(audio src/audio.cpp)
    target_include_directories(pxs_av_audio SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio)
    target_link_libraries(pxs_av_audio PUBLIC pxs-av::core)
    if(MSVC)
        target_compile_options(pxs_av_audio PRIVATE /wd4505) # miniaudio's static functions, most not called
    endif()
    if(NOT MSVC)
        # Every function of miniaudio is static (src/audio.cpp): most are not called
        target_compile_options(pxs_av_audio PRIVATE -Wno-unused-function)
        if(UNIX AND NOT APPLE)
            target_link_libraries(pxs_av_audio PUBLIC m)
        endif()
    endif()
    list(APPEND PXS_AV_MODULES audio)
endif()

if(PXS_AV_SYPHON)
    enable_language(C OBJC OBJCXX)
    set(syphon_dir ${CMAKE_CURRENT_SOURCE_DIR}/third_party/syphon)
    # The sources import <Syphon/...>: expose the headers under this prefix.
    file(GLOB syphon_headers "${syphon_dir}/*.h")
    file(COPY ${syphon_headers} DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/syphon-include/Syphon")
    file(GLOB syphon_sources "${syphon_dir}/*.m" "${syphon_dir}/*.c")
    # Metal only: the OpenGL servers and clients are not built
    list(FILTER syphon_sources EXCLUDE REGEX
         "SyphonMetalServer|OpenGL|GLShader|GLVertices|RendererGL|RendererCoreGL|RendererLegacyGL|IOSurfaceImageCore|IOSurfaceImageLegacy|SyphonServer\\.m|SyphonClient\\.m|SyphonImage\\.m|SyphonCGL")
    add_library(pxs_av_syphon_sdk STATIC ${syphon_sources})
    set_target_properties(pxs_av_syphon_sdk PROPERTIES POSITION_INDEPENDENT_CODE ON EXPORT_NAME syphon_sdk)
    target_include_directories(pxs_av_syphon_sdk PRIVATE ${syphon_dir} "${CMAKE_CURRENT_BINARY_DIR}/syphon-include")
    target_compile_options(pxs_av_syphon_sdk PRIVATE -w "SHELL:-include ${syphon_dir}/Syphon_Prefix.pch"
                           "$<$<COMPILE_LANGUAGE:OBJC>:-fobjc-arc>")
    target_compile_definitions(pxs_av_syphon_sdk PRIVATE SYPHON_CORE_SHARE)

    pxs_av_module(syphon src/syphon.mm)
    target_include_directories(pxs_av_syphon SYSTEM PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/syphon-include")
    target_compile_options(pxs_av_syphon PRIVATE -fobjc-arc)
    target_link_libraries(pxs_av_syphon PUBLIC pxs-av::core PRIVATE pxs_av_syphon_sdk
                          "-framework Foundation" "-framework Cocoa" "-framework Metal" "-framework IOSurface"
                          "-framework CoreVideo")
    list(APPEND PXS_AV_MODULES syphon)
endif()

if(PXS_AV_SPOUT)
    set(spout_dir ${CMAKE_CURRENT_SOURCE_DIR}/third_party/spout2/SPOUTSDK)
    # SpoutDX only (Direct3D 11): the SDK's OpenGL interop is not built
    add_library(pxs_av_spout_sdk STATIC
        ${spout_dir}/SpoutGL/SpoutCopy.cpp ${spout_dir}/SpoutGL/SpoutDirectX.cpp ${spout_dir}/SpoutGL/SpoutFrameCount.cpp
        ${spout_dir}/SpoutGL/SpoutSenderNames.cpp ${spout_dir}/SpoutGL/SpoutSharedMemory.cpp
        ${spout_dir}/SpoutGL/SpoutUtils.cpp ${spout_dir}/SpoutDirectX/SpoutDX/SpoutDX.cpp)
    set_target_properties(pxs_av_spout_sdk PROPERTIES EXPORT_NAME spout_sdk)
    target_include_directories(pxs_av_spout_sdk SYSTEM PUBLIC
        $<BUILD_INTERFACE:${spout_dir}/SpoutGL> $<BUILD_INTERFACE:${spout_dir}/SpoutDirectX/SpoutDX>)
    target_link_libraries(pxs_av_spout_sdk PUBLIC d3d11 dxgi)

    pxs_av_module(spout src/spout.cpp)
    target_link_libraries(pxs_av_spout PUBLIC pxs-av::core PRIVATE pxs_av_spout_sdk)
    list(APPEND PXS_AV_MODULES spout)
endif()

# DeckLink: the SDK's headers are in third_party/decklink (Boost licence), the driver (Desktop Video) is loaded when used.
# Windows: its interfaces come from the SDK's IDL, compiled by MIDL (a Visual Studio developer prompt).
if(PXS_AV_DECKLINK AND WIN32)
    find_program(PXS_AV_MIDL midl)
    if(NOT PXS_AV_MIDL)
        message(WARNING "pxs-av: MIDL not found (run from a Visual Studio developer prompt): PXS_AV_DECKLINK turned off")
        set(PXS_AV_DECKLINK OFF)
    endif()
endif()
if(PXS_AV_DECKLINK AND NOT IOS AND NOT ANDROID)
    set(decklink_dir ${CMAKE_CURRENT_SOURCE_DIR}/third_party/decklink)
    pxs_av_module(decklink src/decklink.cpp src/decklink_frames.cpp)
    target_link_libraries(pxs_av_decklink PUBLIC pxs-av::core)
    if(WIN32)
        set(decklink_gen ${CMAKE_CURRENT_BINARY_DIR}/decklink)
        file(MAKE_DIRECTORY ${decklink_gen})
        file(GLOB decklink_idl ${decklink_dir}/win/*.idl)
        if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64")
            set(decklink_arch arm64)
        else()
            set(decklink_arch x64)
        endif()
        add_custom_command(
            OUTPUT ${decklink_gen}/DeckLinkAPI_h.h ${decklink_gen}/DeckLinkAPI_i.c
            COMMAND ${PXS_AV_MIDL} /nologo /env ${decklink_arch} /I ${decklink_dir}/win /out ${decklink_gen}
                    /h DeckLinkAPI_h.h /iid DeckLinkAPI_i.c /tlb DeckLinkAPI.tlb /proxy DeckLinkAPI_p.c
                    /dlldata dlldata.c ${decklink_dir}/win/DeckLinkAPI.idl
            DEPENDS ${decklink_idl}
            COMMENT "DeckLink SDK interfaces (MIDL)"
            VERBATIM)
        target_sources(pxs_av_decklink PRIVATE ${decklink_gen}/DeckLinkAPI_h.h)
        target_include_directories(pxs_av_decklink SYSTEM PRIVATE ${decklink_gen})
        target_link_libraries(pxs_av_decklink PUBLIC ole32 oleaut32)
    else()
        if(APPLE)
            set(decklink_sdk ${decklink_dir}/mac)
            target_link_libraries(pxs_av_decklink PUBLIC "-framework CoreFoundation")
        else()
            set(decklink_sdk ${decklink_dir}/linux)
        endif()
        target_include_directories(pxs_av_decklink SYSTEM PRIVATE ${decklink_sdk})
        target_sources(pxs_av_decklink PRIVATE ${decklink_sdk}/DeckLinkAPIDispatch.cpp)
        set_source_files_properties(${decklink_sdk}/DeckLinkAPIDispatch.cpp PROPERTIES COMPILE_OPTIONS "-w")
    endif()
    list(APPEND PXS_AV_MODULES decklink)
endif()

# The C interface (include/pxs/c/pxs_av.h) over the modules above: a static library always, libpxs_av on request.
function(pxs_av_c_target target)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    target_compile_features(${target} PUBLIC cxx_std_17)
    target_include_directories(${target} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
    target_link_libraries(${target} PRIVATE pxs-av::core)
    foreach(module ndi omt audio)
        if(TARGET pxs-av::${module})
            string(TOUPPER ${module} upper)
            target_link_libraries(${target} PRIVATE pxs-av::${module})
            target_compile_definitions(${target} PRIVATE PXS_AV_HAS_${upper})
        endif()
    endforeach()
    pxs_av_harden(${target})
endfunction()

add_library(pxs_av_c STATIC src/c_api.cpp)
add_library(pxs-av::c ALIAS pxs_av_c)
set_target_properties(pxs_av_c PROPERTIES EXPORT_NAME c POSITION_INDEPENDENT_CODE ON)
pxs_av_c_target(pxs_av_c)

if(PXS_AV_BUILD_SHARED_C)
    add_library(pxs_av SHARED src/c_api.cpp)
    target_compile_definitions(pxs_av PUBLIC PXS_AV_SHARED PRIVATE PXS_AV_BUILDING)
    pxs_av_c_target(pxs_av)
    # Only the pxs_av_* functions are exported
    if(APPLE)
        target_link_options(pxs_av PRIVATE "-Wl,-exported_symbol,_pxs_av_*")
    elseif(UNIX)
        target_link_options(pxs_av PRIVATE "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/src/pxs_av.map")
    endif()
endif()

if(PXS_AV_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()
