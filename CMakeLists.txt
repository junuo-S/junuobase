cmake_minimum_required(VERSION 3.22)

# Single artifact: junuobase.dll. Core (Win32) and Qt helpers live in the same
# DLL so consumers link one import library.
junuo_package(junuobase SHARED)
set_target_properties(junuobase PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

junuo_sources(
	src/core/process.cpp
	src/core/security.cpp
	src/core/text.cpp
	src/qt/codec.cpp
	src/qt/crypto.cpp
	src/qt/fs.cpp
	src/qt/image.cpp
	src/qt/text.cpp
)

junuo_include_directories(./include ./src)
target_include_directories(junuobase PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
junuo_compile_definitions(JUNUOBASE_BUILD)
junuo_use_packages(Qt6Core Qt6Gui OpenSSL zstd lz4)
junuo_link_packages(psapi version advapi32)