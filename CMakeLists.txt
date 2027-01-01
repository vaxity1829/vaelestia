cmake_minimum_required(VERSION 3.22)
project(caelestia-windows VERSION 1.4.6.1 LANGUAGES CXX)

# Windows wants exactly four numbers; the fourth is a hotfix's.
set(VERSION_FOUR "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}.${PROJECT_VERSION_PATCH}.0")
if(PROJECT_VERSION_TWEAK)
    set(VERSION_FOUR "${PROJECT_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "caelestia-windows requires Windows")
endif()

find_package(Qt6 6.9 REQUIRED COMPONENTS
    Core Gui Qml Quick QuickControls2 QuickPrivate ShaderTools
    Concurrent Sql Network Multimedia
)
qt_standard_project_setup(REQUIRES 6.9)

set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# /utf-8 is required: config headers embed non-ASCII glyphs (bar workspace labels).
# _USE_MATH_DEFINES provides M_PI for wavyline.cpp (upstream relies on glibc defining it).
# QT_NO_KEYWORDS must stay off: upstream sources use the emit/signals keywords.
add_compile_definitions(
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
    NTDDI_VERSION=0x0A00000B
    WINRT_NO_SOURCE_LOCATION # or C++/WinRT writes this PC's folders into the programs
    _USE_MATH_DEFINES
    CAELESTIA_VERSION="${PROJECT_VERSION}"
)

if(MSVC)
    add_compile_options(/W3 /permissive- /Zc:__cplusplus /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Node macros expand to Q_OBJECT, automoc can't see it otherwise
list(APPEND CMAKE_AUTOMOC_MACRO_NAMES
    SETTINGS_NODE SETTINGS_NODE_NO_CTOR SETTINGS_LIST_TYPE SETTINGS_SINGLETON_DECL
    CONFIG_NODE CONFIG_NODE_NO_CTOR CONFIG_LIST_TYPE
    STATE_NODE_NO_CTOR
)

set_property(GLOBAL PROPERTY CAELESTIA_MODULES "")

# Declares a QML module backed by its own static library target and appends it
# to the global module list consumed by the executable.
#
# Qt allows exactly one qt_add_qml_module per target: every call claims the
# target's qmltypes output, so a second call on the same target fails with
# "Target <name> already has a qmltypes file set". One target per module keeps
# the full type registration of every module.
function(caelestia_module target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "URI"
        "SOURCES;QML_FILES;QML_SINGLETONS;RESOURCES;DEPENDENCIES;IMPORTS;LIBRARIES")

    # qt_add_qml_module has no QML_SINGLETONS option; singletons are marked via
    # the QT_QML_SINGLETON_TYPE source property (as upstream qml-module.cmake does).
    set(qml_all ${arg_QML_FILES})
    if(arg_QML_SINGLETONS)
        set_source_files_properties(${arg_QML_SINGLETONS} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
        list(APPEND qml_all ${arg_QML_SINGLETONS})
    endif()

    # Never forward a keyword with an empty value: qt_add_qml_module would
    # swallow the bare keyword token as a file name.
    set(qml_args)
    if(qml_all)
        list(APPEND qml_args QML_FILES ${qml_all})
    endif()
    if(arg_RESOURCES)
        list(APPEND qml_args RESOURCES ${arg_RESOURCES})
    endif()
    if(arg_DEPENDENCIES)
        list(APPEND qml_args DEPENDENCIES ${arg_DEPENDENCIES})
    endif()
    if(arg_IMPORTS)
        list(APPEND qml_args IMPORTS ${arg_IMPORTS})
    endif()

    qt_add_qml_module(${target}
        URI ${arg_URI}
        VERSION 1.0
        STATIC
        ${qml_args}
        SOURCES ${arg_SOURCES}
    )
    # Bytecode only: QML compiled to C++ bakes in the shim's property and return
    # types, the build does not redo it when a header changes, and the stale code
    # then crashes. Upstream Quickshell runs this QML uncompiled anyway.
    set_target_properties(${target} PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty"
    )
    # The generated *_qmltyperegistrations.cpp includes the module's headers by
    # bare name (`__has_include(<foo.hpp>)`), so each source directory must be
    # on the include path.
    set(source_dirs)
    foreach(file IN LISTS arg_SOURCES)
        get_filename_component(dir "${file}" DIRECTORY)
        list(APPEND source_dirs "${dir}")
    endforeach()
    list(REMOVE_DUPLICATES source_dirs)
    if(source_dirs)
        target_include_directories(${target} PRIVATE ${source_dirs})
    endif()
    if(arg_LIBRARIES)
        target_link_libraries(${target} PRIVATE ${arg_LIBRARIES})
    endif()

    set_property(GLOBAL APPEND PROPERTY CAELESTIA_MODULES ${target} ${target}plugin)
endfunction()

# Same as caelestia_module, but collects every .qml/.js file directly inside a
# directory. Files starting with `pragma Singleton` become QML singletons.
# CONFIGURE_DEPENDS makes Ninja re-glob when files are added or removed.
function(caelestia_qml_dir target uri dir overlay)
    file(GLOB qml_files LIST_DIRECTORIES false CONFIGURE_DEPENDS "${dir}/*.qml")
    file(GLOB js_files LIST_DIRECTORIES false CONFIGURE_DEPENDS "${dir}/*.js" "${dir}/scripts/*.js")
    set(overlay_files)
    if(overlay)
        file(GLOB overlay_files LIST_DIRECTORIES false CONFIGURE_DEPENDS "${overlay}/*.qml")
    endif()
    if(NOT qml_files AND NOT js_files AND NOT overlay_files)
        return()
    endif()

    # A file in the overlay replaces the upstream file of the same name.
    foreach(file IN LISTS overlay_files)
        get_filename_component(name "${file}" NAME)
        list(REMOVE_ITEM qml_files "${dir}/${name}")
        set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
    endforeach()

    # file(GLOB) yields absolute paths; set QT_RESOURCE_ALIAS to the path below
    # `dir` so Qt places each file at qrc:/qt/qml/<uri_path>/<file>.
    foreach(file IN LISTS qml_files js_files)
        file(RELATIVE_PATH alias_name "${dir}" "${file}")
        set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${alias_name}")
    endforeach()

    list(APPEND qml_files ${overlay_files})

    set(singletons)
    foreach(file IN LISTS qml_files)
        # The whole file: a header comment of any length may come first, and a
        # singleton missed here answers nothing to anyone who asks it.
        file(STRINGS "${file}" pragma REGEX "^pragma Singleton")
        if(pragma)
            list(APPEND singletons "${file}")
        endif()
    endforeach()
    list(REMOVE_ITEM qml_files ${singletons})

    caelestia_module(${target}
        URI ${uri}
        QML_FILES ${qml_files}
        QML_SINGLETONS ${singletons}
        RESOURCES ${js_files}
    )
endfunction()

# Registers one QML module for `dir` and every directory below it that holds
# QML, mirroring the layout into URIs: qml/modules/bar -> qs.modules.bar.
# This is what lets the upstream QML tree be imported without touching a single
# `import qs....` line.
# An optional third argument names an overlay tree of shim QML.
function(caelestia_qml_tree root_dir root_uri)
    get_filename_component(root_dir "${root_dir}" ABSOLUTE)
    set(roots "${root_dir}")
    set(overlay_root)
    if(ARGC GREATER 2)
        get_filename_component(overlay_root "${ARGV2}" ABSOLUTE)
        list(APPEND roots "${overlay_root}")
    endif()

    # "." stands for a root itself; CMake lists drop empty items.
    set(suffixes)
    foreach(root IN LISTS roots)
        file(GLOB_RECURSE qml_files LIST_DIRECTORIES false CONFIGURE_DEPENDS "${root}/*.qml")
        foreach(file IN LISTS qml_files)
            get_filename_component(dir "${file}" DIRECTORY)
            file(RELATIVE_PATH suffix "${root}" "${dir}")
            if(suffix STREQUAL "")
                set(suffix ".")
            endif()
            list(APPEND suffixes "${suffix}")
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES suffixes)
    list(SORT suffixes)

    foreach(suffix IN LISTS suffixes)
        set(overlay)
        if(suffix STREQUAL ".")
            set(dir "${root_dir}")
            set(overlay "${overlay_root}")
            set(uri "${root_uri}")
        else()
            set(dir "${root_dir}/${suffix}")
            if(overlay_root)
                set(overlay "${overlay_root}/${suffix}")
            endif()
            string(REPLACE "/" "." dotted "${suffix}")
            set(uri "${root_uri}.${dotted}")
        endif()
        string(TOLOWER "${uri}" target)
        string(REPLACE "." "-" target "${target}")
        caelestia_qml_dir(${target} ${uri} "${dir}" "${overlay}")
    endforeach()
endfunction()

# ── Third party ──────────────────────────────────────────────────────────────
add_library(rgbcx STATIC 3rdparty/rgbcx/rgbcx.cpp)
target_include_directories(rgbcx SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/rgbcx")
if(MSVC)
    target_compile_options(rgbcx PRIVATE /w)
endif()

# M3Shapes — vendored from github.com/soramanew/m3shapes @ 32ad9ce (Apache-2.0).
# Plain Qt6, builds as-is; only the shader compilation flags differ (HLSL).
set(M3SHAPES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/m3shapes")
add_library(m3shapes-geometry STATIC
    "${M3SHAPES_DIR}/src/core/Cubic.cpp"
    "${M3SHAPES_DIR}/src/core/Feature.cpp"
    "${M3SHAPES_DIR}/src/core/RoundedPolygon.cpp"
    "${M3SHAPES_DIR}/src/morph/FeatureMapping.cpp"
    "${M3SHAPES_DIR}/src/morph/FloatMapping.cpp"
    "${M3SHAPES_DIR}/src/morph/Morph.cpp"
    "${M3SHAPES_DIR}/src/morph/PolygonMeasure.cpp"
    "${M3SHAPES_DIR}/src/shapes/MaterialShapes.cpp"
    "${M3SHAPES_DIR}/src/shapes/Shapes.cpp"
)
target_include_directories(m3shapes-geometry PUBLIC "${M3SHAPES_DIR}/src")
target_link_libraries(m3shapes-geometry PUBLIC Qt6::Core)
if(MSVC)
    target_compile_options(m3shapes-geometry PRIVATE /w)
endif()

caelestia_module(m3shapes
    URI M3Shapes
    SOURCES
        "${M3SHAPES_DIR}/src/qml/MaterialShapeItem.hpp"
        "${M3SHAPES_DIR}/src/qml/MaterialShapeItem.cpp"
        "${M3SHAPES_DIR}/src/qml/SmoothShapeMaterial.hpp"
        "${M3SHAPES_DIR}/src/qml/SmoothShapeMaterial.cpp"
    LIBRARIES Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick m3shapes-geometry
)
qt_add_shaders(m3shapes "m3shapes_shaders"
    BATCHABLE NOMSL
    GLSL "300es,330"
    HLSL "50"
    PREFIX "/m3shapes"
    BASE "${M3SHAPES_DIR}/src"
    FILES
        "${M3SHAPES_DIR}/src/shaders/smoothshape.vert"
        "${M3SHAPES_DIR}/src/shaders/smoothshape.frag"
)

# ── Quickshell compatibility shim ────────────────────────────────────────────
# Hyprland-style workspaces and window actions, shared by the shell and its
# Quickshell.Hyprland stand-in.
add_library(caelestia-wm STATIC src/wm/wm.cpp src/wm/transition.cpp src/wm/focusguard.cpp src/wm/cloak.cpp
    src/wm/handover.cpp src/wm/scheme.cpp src/wm/tiling.cpp src/wm/animator.cpp)
target_include_directories(caelestia-wm PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(caelestia-wm PUBLIC Qt6::Core user32 gdi32 dwmapi advapi32 ole32 shcore)
target_compile_definitions(caelestia-wm PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

caelestia_module(quickshell
    URI Quickshell
    # Upstream gets PanelWindow and friends from "import Quickshell".
    IMPORTS Quickshell.Wayland
    SOURCES
        src/quickshell/quickshell.hpp
        src/quickshell/quickshell.cpp
        src/quickshell/shelltypes.hpp
        src/quickshell/shelltypes.cpp
        src/quickshell/objectmodel.hpp
        src/quickshell/objectmodel.cpp
        src/quickshell/region.hpp
        src/quickshell/region.cpp
        src/quickshell/systemclock.hpp
        src/quickshell/systemclock.cpp
        src/quickshell/fontloader.hpp
        src/quickshell/fontloader.cpp
        src/quickshell/desktopentries.hpp
        src/quickshell/desktopentries.cpp
        src/quickshell/qswindow.hpp
        src/quickshell/qswindow.cpp
        src/quickshell/qsmenu.hpp
        src/quickshell/shellscreen.hpp
        src/quickshell/transformwatcher.hpp
        src/quickshell/io/elapsedtimer.hpp
    LIBRARIES Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate caelestia-wm shell32 ole32 gdi32 uuid
)
caelestia_module(quickshell-io
    URI Quickshell.Io
    SOURCES
        src/quickshell/io/fileview.hpp
        src/quickshell/io/fileview.cpp
        src/quickshell/io/process.hpp
        src/quickshell/io/process.cpp
        src/quickshell/io/ipchandler.hpp
        src/quickshell/io/ipchandler.cpp
    LIBRARIES Qt6::Core Qt6::Qml caelestia-wm
)
caelestia_module(quickshell-wayland
    URI Quickshell.Wayland
    DEPENDENCIES Quickshell
    SOURCES
        src/quickshell/wayland/panelwindow.hpp
        src/quickshell/wayland/panelwindow.cpp
        src/quickshell/wayland/waylandstubs.hpp
        src/quickshell/wayland/waylandstubs.cpp
    LIBRARIES Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate quickshell caelestia-wm user32 shell32 gdi32 dwmapi
)
caelestia_module(quickshell-hyprland
    URI Quickshell.Hyprland
    DEPENDENCIES Quickshell
    SOURCES
        src/quickshell/hyprland/hyprland.hpp
        src/quickshell/hyprland/hyprland.cpp
        src/quickshell/hyprland/globalshortcut.hpp
        src/quickshell/hyprland/globalshortcut.cpp
    LIBRARIES Qt6::Core Qt6::Gui Qt6::Qml caelestia-wm user32 gdi32 dwmapi ole32 shell32 advapi32 version
)

# Quickshell.Services.* and Quickshell.Bluetooth: one module per upstream import.
function(caelestia_quickshell_service target uri source)
    caelestia_module(${target}
        URI ${uri}
        DEPENDENCIES Quickshell
        SOURCES
            src/quickshell/services/${source}.hpp
            src/quickshell/services/${source}.cpp
        LIBRARIES Qt6::Core Qt6::Gui Qt6::Qml quickshell ${ARGN}
    )
endfunction()

caelestia_quickshell_service(quickshell-bluetooth Quickshell.Bluetooth bluetooth windowsapp shell32)
target_sources(quickshell-bluetooth PRIVATE src/quickshell/services/bluetooth_winrt.hpp src/quickshell/services/bluetooth_winrt.cpp)
caelestia_quickshell_service(quickshell-services-mpris Quickshell.Services.Mpris mpris windowsapp)
target_sources(quickshell-services-mpris PRIVATE src/quickshell/services/gsmtc.hpp src/quickshell/services/gsmtc.cpp)
caelestia_quickshell_service(quickshell-services-notifications Quickshell.Services.Notifications notifications windowsapp shell32 ole32)
caelestia_quickshell_service(quickshell-services-pipewire Quickshell.Services.Pipewire pipewire ole32)
caelestia_quickshell_service(quickshell-services-systemtray Quickshell.Services.SystemTray systemtray Qt6::Quick user32 ole32)
caelestia_quickshell_service(quickshell-services-upower Quickshell.Services.UPower upower powrprof)

# ── Ported upstream plugin modules (import URIs unchanged) ──────────────────
caelestia_module(caelestia-core
    URI Caelestia
    SOURCES
        src/core/cutils.hpp
        src/core/cutils.cpp
        src/core/circularbuffer.hpp
        src/core/circularbuffer.cpp
        src/core/requests.hpp
        src/core/requests.cpp
        src/core/toaster.hpp
        src/core/toaster.cpp
        src/core/qalculator.hpp
        src/core/qalculator.cpp
    LIBRARIES Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Concurrent Qt6::Network
)
caelestia_module(caelestia-settings
    URI Caelestia.Settings
    SOURCES
        src/settings/common.hpp
        src/settings/common.cpp
        src/settings/schema.hpp
        src/settings/schema.cpp
        src/settings/codecs.hpp
        src/settings/codecs.cpp
        src/settings/quarantine.hpp
        src/settings/quarantine.cpp
        src/settings/node.hpp
        src/settings/node.cpp
        src/settings/objectnode.hpp
        src/settings/objectnode.cpp
        src/settings/listnode.hpp
        src/settings/listnode.cpp
        src/settings/rootnode.hpp
        src/settings/rootnode.cpp
        src/settings/settingsfile.hpp
        src/settings/settingsfile.cpp
        src/settings/changebatcher.hpp
        src/settings/changebatcher.cpp
        src/settings/layerregistry.hpp
    LIBRARIES Qt6::Core Qt6::Qml
)
caelestia_module(caelestia-config
    URI Caelestia.Config
    DEPENDENCIES Caelestia.Settings
    SOURCES
        src/config/common.hpp
        src/config/common.cpp
        src/config/rootnodes.hpp
        src/config/rootnodes.cpp
        src/config/configattached.hpp
        src/config/configattached.cpp
        src/config/appearanceconfig.hpp
        src/config/appearanceconfig.cpp
        src/config/borderconfig.hpp
        src/config/borderconfig.cpp
        src/config/font.hpp
        src/config/font.cpp
        src/config/fontbuilder.hpp
        src/config/fontbuilder.cpp
        src/config/tokensattached.hpp
        src/config/tokensattached.cpp
        src/config/anim.hpp
        src/config/anim.cpp
        src/config/enums.hpp
        src/config/backgroundconfig.hpp
        src/config/barconfig.hpp
        src/config/dashboardconfig.hpp
        src/config/generalconfig.hpp
        src/config/launcherconfig.hpp
        src/config/lockconfig.hpp
        src/config/nexusconfig.hpp
        src/config/notifsconfig.hpp
        src/config/osdconfig.hpp
        src/config/serviceconfig.hpp
        src/config/sessionconfig.hpp
        src/config/sidebarconfig.hpp
        src/config/userpaths.hpp
        src/config/utilitiesconfig.hpp
        src/config/tokens.hpp
    LIBRARIES Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2
)
target_link_libraries(caelestia-config PUBLIC Qt6::Gui caelestia-settings caelestia-core)

caelestia_module(caelestia-state
    URI Caelestia.State
    DEPENDENCIES Caelestia.Settings
    SOURCES
        src/state/common.hpp
        src/state/common.cpp
        src/state/rootnodes.hpp
        src/state/rootnodes.cpp
    LIBRARIES Qt6::Core Qt6::Qml
)
target_link_libraries(caelestia-state PUBLIC caelestia-settings)

# OPTIMIZED is left off on purpose: spirv-opt is not installed here and the
# Phase 3A audit showed it changes nothing in the baked shaders.
caelestia_module(caelestia-blobs
    URI Caelestia.Blobs
    SOURCES
        src/blobs/blobgroup.hpp
        src/blobs/blobgroup.cpp
        src/blobs/bloboutline.cpp
        src/blobs/blobshape.hpp
        src/blobs/blobshape.cpp
        src/blobs/blobrect.hpp
        src/blobs/blobrect.cpp
        src/blobs/blobinvertedrect.hpp
        src/blobs/blobinvertedrect.cpp
        src/blobs/blobmaterial.hpp
        src/blobs/blobmaterial.cpp
    LIBRARIES Qt6::Gui Qt6::Quick
)
qt_add_shaders(caelestia-blobs "blob_shaders"
    BATCHABLE NOMSL
    GLSL "300es,330"
    HLSL "50"
    PREFIX "/"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/blobs"
    FILES
        src/blobs/shaders/blob.frag
        src/blobs/shaders/blob.vert
)

caelestia_module(caelestia-components
    URI Caelestia.Components
    DEPENDENCIES Caelestia
    SOURCES
        src/components/animatedrepeater.hpp
        src/components/animatedrepeater.cpp
        src/components/lazylistview.hpp
        src/components/lazylistview.cpp
        src/components/wavyline.hpp
        src/components/wavyline.cpp
        src/components/buttonrow.hpp
        src/components/buttonrow.cpp
        src/components/circularindicatormanager.hpp
        src/components/circularindicatormanager.cpp
        src/components/linearindicatormanager.hpp
        src/components/linearindicatormanager.cpp
        src/components/sparklineitem.hpp
        src/components/sparklineitem.cpp
        src/components/visualiserbars.hpp
        src/components/visualiserbars.cpp
        src/components/roundedmask.hpp
        src/components/roundedmask.cpp
    LIBRARIES Qt6::Gui Qt6::Qml Qt6::Quick
)
target_link_libraries(caelestia-components PUBLIC caelestia-core)
qt_add_shaders(caelestia-components "components_shaders"
    BATCHABLE NOMSL
    GLSL "300es,330"
    HLSL "50"
    PREFIX "/"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/components"
    FILES
        src/components/shaders/roundedmask.frag
        src/components/shaders/roundedmask.vert
)

caelestia_module(caelestia-models
    URI Caelestia.Models
    SOURCES
        src/models/filesystemmodel.hpp
        src/models/filesystemmodel.cpp
        src/models/appdb.hpp
        src/models/appdb.cpp
    LIBRARIES Qt6::Gui Qt6::Qml Qt6::Multimedia Qt6::Concurrent Qt6::Sql
)
caelestia_module(caelestia-images
    URI Caelestia.Images
    SOURCES
        src/images/imageanalyser.hpp
        src/images/imageanalyser.cpp
    LIBRARIES Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Concurrent
)
caelestia_module(caelestia-shaders
    URI Caelestia.Shaders
    DEPENDENCIES Caelestia.Config
    SOURCES
        src/shaders/shaders.hpp
    LIBRARIES Qt6::Gui Qt6::Qml
)
qt_add_shaders(caelestia-shaders "transition_shaders"
    BATCHABLE NOMSL
    GLSL "300es,330"
    HLSL "50"
    PREFIX "/shaders"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src/shaders"
    FILES
        src/shaders/passthrough.vert
        src/shaders/crossfade.frag
        src/shaders/chromatic-bloom.frag
        src/shaders/colour-distance.frag
        src/shaders/crosshatch.frag
        src/shaders/crosswarp.frag
        src/shaders/directional.frag
        src/shaders/directional-wipe.frag
        src/shaders/fade-colour.frag
        src/shaders/glitch.frag
        src/shaders/glitch-displace.frag
        src/shaders/heat-melt.frag
        src/shaders/ink-splash.frag
        src/shaders/inkwell-drop.frag
        src/shaders/iris.frag
        src/shaders/morph.frag
        src/shaders/parametric-glitch.frag
        src/shaders/perlin.frag
        src/shaders/pixelate.frag
        src/shaders/pixelfade-wave.frag
        src/shaders/plasma-flow.frag
        src/shaders/polka-dots-curtain.frag
        src/shaders/puzzle-right.frag
        src/shaders/random-squares.frag
        src/shaders/smoke.frag
        src/shaders/soft-warp-fade.frag
        src/shaders/voronoi-shatter.frag
        src/shaders/zoom-blur-pull.frag
)
caelestia_module(caelestia-i18n
    URI Caelestia.I18n
    DEPENDENCIES Caelestia Caelestia.Config
    SOURCES
        src/i18n/translator.hpp
        src/i18n/translator.cpp
        src/i18n/pluralrules.hpp
        src/i18n/pluralrules.cpp
    QML_SINGLETONS
        src/i18n/Tr.qml
        src/i18n/Units.qml
    LIBRARIES Qt6::Qml
)
target_link_libraries(caelestia-i18n PUBLIC caelestia-config)
caelestia_module(caelestia-multimedia
    URI Caelestia.Multimedia
    DEPENDENCIES Caelestia
    SOURCES
        src/multimedia/visualsource.hpp
        src/multimedia/visualsource.cpp
        src/multimedia/imagecache.hpp
        src/multimedia/imagecache.cpp
        src/multimedia/imagecacheworker.hpp
        src/multimedia/imagecacheworker.cpp
        src/multimedia/ktxencoder.hpp
        src/multimedia/ktxencoder.cpp
    QML_FILES
        src/multimedia/Visual.qml
    LIBRARIES Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Multimedia Qt6::Concurrent Qt6::Sql rgbcx
)

# Caelestia.Services: portable files are upstream's, OS access is rewritten for
# Windows (see the header comments of each file).
caelestia_module(caelestia-services
    URI Caelestia.Services
    DEPENDENCIES Caelestia Caelestia.Config
    SOURCES
        src/services/service.hpp
        src/services/service.cpp
        src/services/serviceref.hpp
        src/services/serviceref.cpp
        src/services/tickingservice.hpp
        src/services/tickingservice.cpp
        src/services/audioproviders.hpp
        src/services/audioproviders.cpp
        src/services/cpu.hpp
        src/services/cpu.cpp
        src/services/gpu.hpp
        src/services/gpu.cpp
        src/services/memory.hpp
        src/services/memory.cpp
        src/services/diskinfo.hpp
        src/services/diskinfo.cpp
        src/services/storage.hpp
        src/services/storage.cpp
        src/services/networkusage.hpp
        src/services/networkusage.cpp
        src/services/lyriccandidate.hpp
        src/services/lyriccandidate.cpp
        src/services/lyrics.hpp
        src/services/lyrics.cpp
        src/services/sessionmanager.hpp
        src/services/sessionmanager.cpp
        src/services/hyprdevices.hpp
        src/services/hyprdevices.cpp
        src/services/hyprextras.hpp
    LIBRARIES Qt6::Core Qt6::Gui Qt6::Qml Qt6::Network Qt6::Concurrent
        pdh dxgi iphlpapi powrprof user32 advapi32 ole32
)
target_link_libraries(caelestia-services PUBLIC caelestia-core caelestia-config)

# ── Caelestia.Windows native providers ───────────────────────────────────────
caelestia_module(caelestia-windows
    URI Caelestia.Windows
    SOURCES
        src/windows/winaudio.hpp
        src/windows/winaudio.cpp
        src/windows/winpower.hpp
        src/windows/winpower.cpp
        src/windows/winbrightness.hpp
        src/windows/winbrightness.cpp
        src/windows/winsysinfo.hpp
        src/windows/winsysinfo.cpp
        src/windows/winnetwork.hpp
        src/windows/winnetwork.cpp
        src/windows/windowbridge.hpp
        src/windows/windowbridge.cpp
        src/windows/winshell.hpp
        src/windows/winshell.cpp
    LIBRARIES
        Qt6::Core Qt6::Gui Qt6::Qml
        windowsapp ole32 oleaut32 wbemuuid pdh dxgi dxva2
        wlanapi iphlpapi rasapi32 powrprof user32 advapi32 shell32
)

# ── Shell QML modules ────────────────────────────────────────────────────────
# qml/ holds the upstream QML tree, imported verbatim by
# tools\import-upstream-qml.ps1 (see qml\PROVENANCE.md). URIs mirror upstream so
# upstream QML stays portable; shims\qml holds the QML-level Quickshell types.
# shims\qs holds stand-ins for the upstream modules that are not imported, and
# for what Qt 6.9 lacks (see shims\README.md).
caelestia_qml_tree(qml qs shims/qs)
caelestia_qml_tree(shims/qml Quickshell)

# ── Executable ───────────────────────────────────────────────────────────────
qt_add_executable(caelestia-shell
    src/main.cpp
    src/app/vaelestia.rc
    src/app/tray.hpp
    src/app/tray.cpp
    src/app/taskbar.hpp
    src/app/taskbar.cpp
    src/app/winkey.hpp
    src/app/winkey.cpp
    src/app/minimize.hpp
    src/app/minimize.cpp
    src/app/media.hpp
    src/app/media.cpp
    src/app/windowsstate.hpp
    src/app/windowsstate.cpp
    src/app/desktopui.hpp
    src/app/desktopui.cpp
    src/app/desktop.hpp
    src/app/desktop.cpp
    src/app/backdropblur.hpp
    src/app/backdropblur.cpp
    src/app/windowsquiet.hpp
    src/app/windowsquiet.cpp
    src/app/thumbnails.hpp
    src/app/thumbnails.cpp
    src/app/corners.hpp
    src/app/corners.cpp
    src/app/setup.hpp
    src/app/setup.cpp
    src/app/updates.hpp
    src/app/updates.cpp
)
# The blur behind the shell's see-through parts (src/app/backdropblur.cpp).
target_link_libraries(caelestia-shell PRIVATE windowsapp dwmapi d2d1 CoreMessaging)
set_target_properties(caelestia-shell PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME vaelestia-shell)
target_link_options(caelestia-shell PRIVATE /ENTRY:mainCRTStartup)
target_include_directories(caelestia-shell PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

get_property(caelestia_modules GLOBAL PROPERTY CAELESTIA_MODULES)
target_link_libraries(caelestia-shell PRIVATE
    ${caelestia_modules}
    caelestia-wm dwmapi wbemuuid ole32 oleaut32 shlwapi powrprof
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network
)

# Quickshell.shellDir is the program's folder: scripts and C++ image loaders need
# the assets as files there.
add_custom_command(TARGET caelestia-shell POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:caelestia-shell>/assets"
    VERBATIM
)

# Stand-ins for the Linux command line tools the shell runs. Windows looks for a
# program in the caller's own folder first, so no PATH change is needed.
foreach(tool nmcli caelestia ddcutil host focus)
    add_executable(caelestia-tool-${tool} WIN32 src/tools/${tool}.cpp)
    set_target_properties(caelestia-tool-${tool} PROPERTIES
        OUTPUT_NAME ${tool}
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        AUTOMOC OFF
    )
    target_compile_definitions(caelestia-tool-${tool} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_options(caelestia-tool-${tool} PRIVATE /ENTRY:wmainCRTStartup)
    add_dependencies(caelestia-shell caelestia-tool-${tool})
endforeach()
target_link_libraries(caelestia-tool-nmcli PRIVATE wlanapi iphlpapi ws2_32 shell32)
target_link_libraries(caelestia-tool-ddcutil PRIVATE dxva2 user32)
target_link_libraries(caelestia-tool-caelestia PRIVATE ole32 windowscodecs user32)
target_link_libraries(caelestia-tool-host PRIVATE shell32 ole32 advapi32 user32)
target_sources(caelestia-tool-host PRIVATE src/wm/cloak.cpp) # to bring cloaked windows back
target_link_libraries(caelestia-tool-focus PRIVATE user32)
set_target_properties(caelestia-tool-host PROPERTIES OUTPUT_NAME vaelestia-host)

# Rust Edition (rust/): built where Rust is installed; without it the shell is
# the same and the switch in Settings > Experiments finds nothing to start.
find_program(CARGO cargo HINTS "$ENV{USERPROFILE}/.cargo/bin")
if(CARGO)
    # cargo knows what is out of date; it reads rust/.cargo from its own folder.
    add_custom_target(vaelestia-visualiser
        COMMAND "${CARGO}" build --release --locked --target-dir "${CMAKE_BINARY_DIR}/rust"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_BINARY_DIR}/rust/release/vaelestia-visualiser.exe" "${CMAKE_BINARY_DIR}/vaelestia-visualiser.exe"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/rust"
        VERBATIM
    )
    add_dependencies(caelestia-shell vaelestia-visualiser)
else()
    message(STATUS "Cargo not found: building without Rust Edition")
endif()

# Window corners as round as the shell's (src/corners/): the library that goes
# into dwm.exe, and the program that puts it there as an administrator. Both
# run from Program Files, so they carry the C++ runtime themselves.
add_library(vaelestia-corners-hook SHARED src/corners/hook.cpp)
add_executable(vaelestia-corners WIN32 src/corners/helper.cpp)
foreach(part vaelestia-corners vaelestia-corners-hook)
    set_target_properties(${part} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        AUTOMOC OFF
        AUTORCC OFF
        MSVC_RUNTIME_LIBRARY MultiThreaded
    )
    target_compile_definitions(${part} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_options(${part} PRIVATE /DEPENDENTLOADFLAG:0x800) # DLLs from System32 alone
    add_dependencies(caelestia-shell ${part})
endforeach()
target_link_libraries(vaelestia-corners PRIVATE advapi32 shell32 ole32 uuid dbghelp winhttp wevtapi)
target_link_libraries(vaelestia-corners-hook PRIVATE user32 advapi32)

# The single-file installer's outer program (tools\installer.ps1 packs onto it).
# It runs before anything is installed, so it carries the C++ runtime itself.
add_executable(vaelestia-setup-stub WIN32 src/setup/stub.cpp src/setup/stub.rc)
# Nothing notices on its own that the icon a resource script names has changed,
# and the programs would keep the old one.
set_source_files_properties(src/app/vaelestia.rc src/setup/stub.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/vaelestia.ico")
set_target_properties(vaelestia-setup-stub PROPERTIES
    OUTPUT_NAME setup-stub
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    AUTOMOC OFF
    AUTORCC OFF
    MSVC_RUNTIME_LIBRARY MultiThreaded
)
target_compile_definitions(vaelestia-setup-stub PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(vaelestia-setup-stub PRIVATE cabinet dwmapi gdiplus gdi32 shell32 advapi32 user32 ole32 uuid)
# It is run from the Downloads folder: take DLLs from System32, never from
# whatever else was downloaded beside it.
target_link_options(vaelestia-setup-stub PRIVATE /DEPENDENTLOADFLAG:0x800 /guard:cf /CETCOMPAT)
target_compile_options(vaelestia-setup-stub PRIVATE /guard:cf)
configure_file(src/setup/stub.manifest.in "${CMAKE_CURRENT_BINARY_DIR}/stub.manifest" @ONLY)
target_sources(vaelestia-setup-stub PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/stub.manifest")

# The same source again for the two other jobs (see the head of stub.cpp): the
# uninstall helper that is installed, and the packer that only builds use.
foreach(job cleanup packer)
    add_executable(vaelestia-${job} WIN32 src/setup/stub.cpp)
    set_target_properties(vaelestia-${job} PROPERTIES
        OUTPUT_NAME ${job}
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/setup-tools"
        AUTOMOC OFF
        AUTORCC OFF
        MSVC_RUNTIME_LIBRARY MultiThreaded
    )
    target_compile_definitions(vaelestia-${job} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(vaelestia-${job} PRIVATE cabinet dwmapi gdiplus gdi32 shell32 advapi32 user32 ole32 uuid)
    target_link_options(vaelestia-${job} PRIVATE /DEPENDENTLOADFLAG:0x800 /guard:cf /CETCOMPAT)
    target_compile_options(vaelestia-${job} PRIVATE /guard:cf)
    add_dependencies(caelestia-shell vaelestia-${job})
endforeach()
target_compile_definitions(vaelestia-cleanup PRIVATE VAELESTIA_REMOVER)
target_compile_definitions(vaelestia-packer PRIVATE VAELESTIA_PACKER)

# Says what each program of ours is and whose, as Windows shows it.
function(vaelestia_version target description)
    get_target_property(VERSION_NAME ${target} OUTPUT_NAME)
    if(NOT VERSION_NAME)
        set(VERSION_NAME ${target})
    endif()
    get_target_property(kind ${target} TYPE)
    if(kind STREQUAL "EXECUTABLE")
        set(VERSION_TYPE VFT_APP)
        set(VERSION_FILE ${VERSION_NAME}.exe)
    else()
        set(VERSION_TYPE VFT_DLL)
        set(VERSION_FILE ${VERSION_NAME}.dll)
    endif()
    set(VERSION_DESCRIPTION "${description}")
    if(target STREQUAL "vaelestia-setup-stub") # the name people download
        set(VERSION_NAME Vaelestia-Setup)
        set(VERSION_FILE Vaelestia-Setup.exe)
    endif()
    string(REPLACE "." "," VERSION_COMMAS "${VERSION_FOUR}")
    configure_file(cmake/version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/version/${target}.rc" @ONLY)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/version/${target}.rc")
endfunction()
vaelestia_version(caelestia-shell "Vaelestia Shell")
vaelestia_version(caelestia-tool-host "Vaelestia Host")
vaelestia_version(caelestia-tool-focus "Vaelestia focus helper")
vaelestia_version(caelestia-tool-nmcli "Vaelestia network helper")
vaelestia_version(caelestia-tool-ddcutil "Vaelestia brightness helper")
vaelestia_version(caelestia-tool-caelestia "Vaelestia colour and wallpaper helper")
vaelestia_version(vaelestia-corners "Vaelestia window corners")
vaelestia_version(vaelestia-corners-hook "Vaelestia window corners library")
vaelestia_version(vaelestia-setup-stub "Vaelestia Setup")
vaelestia_version(vaelestia-cleanup "Vaelestia uninstall helper")

# Bundled assets. root:/ URLs are redirected here by the interceptor in main.cpp.
qt_add_resources(caelestia-shell "shell_assets"
    PREFIX "/assets"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    FILES
        assets/google-sans-flex/GoogleSansFlex-VariableFont_GRAD,ROND,opsz,slnt,wdth,wght.ttf
        assets/fonts/MaterialSymbolsRounded-FILL,GRAD,opsz,wght.ttf
        assets/fonts/Rubik-VariableFont_wght.ttf
        assets/logo.svg
        assets/wallpaper.webp
        assets/dino.png
        assets/bongocat.gif
        assets/kurukuru.gif
)
