# Builds the LMMS Android app (APK/AAB) with Qt for Android.
#
# Layout of the result:
#   liblmms_<abi>.so   - the Qt entry point (core/main.cpp)
#   liblmmscore.so     - the LMMS engine + GUI, shared by the app and all plugins
#   lib<plugin>.so     - every plugin that was built, placed next to the other
#                        native libraries so PluginFactory finds it
#   assets/lmms-data   - samples, presets, projects, themes ... (copied to the
#                        app's private storage on first start by LmmsActivity)

if(NOT LMMS_BUILD_ANDROID)
	message(FATAL_ERROR "android/ is only meant to be built for Android")
endif()
if(NOT QT_VERSION_MAJOR EQUAL 6)
	message(FATAL_ERROR "The Android port requires Qt 6")
endif()

qt_add_executable(lmms
	"${CMAKE_SOURCE_DIR}/src/core/main.cpp"
)

target_include_directories(lmms PRIVATE
	"${CMAKE_BINARY_DIR}"
	"${CMAKE_BINARY_DIR}/src"
	"${CMAKE_BINARY_DIR}/include"
	"${CMAKE_SOURCE_DIR}"
	"${CMAKE_SOURCE_DIR}/include"
)
target_link_libraries(lmms PRIVATE
	lmmscore
	Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Xml Qt6::Svg
)
target_compile_features(lmms PRIVATE cxx_std_20)

# ---- Java glue, manifest and bundled data ---------------------------------
set(LMMS_ANDROID_PKG "${CMAKE_BINARY_DIR}/android-package")
file(REMOVE_RECURSE "${LMMS_ANDROID_PKG}")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/AndroidManifest.xml"
          "${CMAKE_CURRENT_SOURCE_DIR}/src"
          "${CMAKE_CURRENT_SOURCE_DIR}/res"
     DESTINATION "${LMMS_ANDROID_PKG}")
foreach(_dir samples presets projects themes wavetables backgrounds)
	file(COPY "${CMAKE_SOURCE_DIR}/data/${_dir}"
	     DESTINATION "${LMMS_ANDROID_PKG}/assets/lmms-data"
	     PATTERN "CMakeLists.txt" EXCLUDE)
endforeach()

# ---- Native libraries that must travel inside the APK ---------------------
# Qt's deployment-settings generator cannot evaluate generator expressions in
# QT_ANDROID_EXTRA_LIBS, so every bundled library is built into one fixed
# directory and listed by its literal path (lib<target>.so on Android).
get_property(_lmms_plugins GLOBAL PROPERTY PLUGINS_BUILT)
set(LMMS_ANDROID_LIBS "${CMAKE_BINARY_DIR}/android-libs")
set(_bundle_targets lmmscore)
foreach(_plugin ${_lmms_plugins})
	if(TARGET ${_plugin})
		list(APPEND _bundle_targets ${_plugin})
	endif()
endforeach()
set(_extra_libs "")
foreach(_t ${_bundle_targets})
	set_target_properties(${_t} PROPERTIES
		LIBRARY_OUTPUT_DIRECTORY "${LMMS_ANDROID_LIBS}"
		RUNTIME_OUTPUT_DIRECTORY "${LMMS_ANDROID_LIBS}")
	list(APPEND _extra_libs "${LMMS_ANDROID_LIBS}/lib${_t}.so")
endforeach()
add_dependencies(lmms ${_bundle_targets})
message(STATUS "Android: bundling: ${_bundle_targets}")

if(NOT DEFINED LMMS_ANDROID_VERSION_CODE)
	set(LMMS_ANDROID_VERSION_CODE 1)
endif()

set_target_properties(lmms PROPERTIES
	QT_ANDROID_PACKAGE_SOURCE_DIR "${LMMS_ANDROID_PKG}"
	QT_ANDROID_EXTRA_LIBS "${_extra_libs}"
	QT_ANDROID_MIN_SDK_VERSION 26
	QT_ANDROID_TARGET_SDK_VERSION 33
	QT_ANDROID_SDK_BUILD_TOOLS_REVISION "33.0.0"
	QT_ANDROID_VERSION_NAME "${VERSION}"
	QT_ANDROID_VERSION_CODE "${LMMS_ANDROID_VERSION_CODE}"
)
