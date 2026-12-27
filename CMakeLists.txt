# Builds on Windows and on a Mac. On the Mac only the world and its tests so far, as the renderer needs D3D12.
#   cmake -S . -B Build/CMake                        (Mac: add -DCMAKE_BUILD_TYPE=Release)
#   cmake --build Build/CMake --config Release -j 8
#   ctest --test-dir Build/CMake -C Release -j 6 --output-on-failure
cmake_minimum_required(VERSION 3.20)

project(ZNEngine CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# One folder per configuration, for the programs and everything they need beside them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")

if(MSVC)
	# Without the /Od and the runtime checks of the defaults: neither goes with optimize_always below.
	set(CMAKE_CXX_FLAGS_DEBUG "/Zi")
	add_compile_options(/utf-8 /W3 /permissive- /fp:precise /MP)
else()
	# The compiler must not merge a multiplication with an addition: results would differ from other computers.
	add_compile_options(-Wall -Wno-unknown-pragmas -ffp-contract=off)
endif()

# In Debug these files are optimized as well: they run every step or for every point, and are far too slow otherwise.
function(optimize_always)
	if(MSVC)
		set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:/O2>")
	else()
		set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:-O2>")
	endif()
endfunction()

# ---- Jolt: the physics, unchanged. The settings are shared with everything that includes its headers.
file(GLOB_RECURSE JOLT_FILES CONFIGURE_DEPENDS ZNSim/ThirdParty/Jolt/*.cpp ZNSim/ThirdParty/Jolt/*.h ZNSim/ThirdParty/Jolt/*.inl)
list(FILTER JOLT_FILES EXCLUDE REGEX "/Jolt/(Compute/(DX12|VK|MTL)|Shaders)/")
add_library(Jolt STATIC ${JOLT_FILES})
target_include_directories(Jolt PUBLIC ZNSim/ThirdParty)
target_compile_definitions(Jolt PUBLIC JPH_CROSS_PLATFORM_DETERMINISTIC $<$<CONFIG:Debug>:JPH_DEBUG>)

# ---- ZNSim: the world. Knows neither windows nor graphics.
file(GLOB SIM_FILES CONFIGURE_DEPENDS ZNSim/*.cpp ZNSim/*.h)
file(GLOB MATH_FILES CONFIGURE_DEPENDS ZN/ZNFramework/Math/*.cpp ZN/ZNFramework/Math/*.h)
add_library(ZNSim STATIC ${SIM_FILES} ${MATH_FILES})
target_include_directories(ZNSim PUBLIC . ZN ZN/ZNFramework/ThirdParty)
target_link_libraries(ZNSim PRIVATE Jolt)
optimize_always(${SIM_FILES} ZN/ZNFramework/Math/ZNQuaternion.cpp ZN/ZNFramework/Math/ZNVector3.cpp)

# ---- ZNSimTests: checks the world without a window.
add_executable(ZNSimTests ZNSimTests/main.cpp)
target_link_libraries(ZNSimTests PRIVATE ZNSim)
enable_testing()
foreach(group basics house walk waves volumes pinball)
	add_test(NAME ${group} COMMAND ZNSimTests "${CMAKE_SOURCE_DIR}/Resources" ${group})
endforeach()

set_target_properties(Jolt ZNSim ZNSimTests PROPERTIES FOLDER World)

option(ZN_ENGINE "Build the engine and TestApp too, not only the world" ${WIN32})
if(NOT ZN_ENGINE)
	return()
endif()

# ---- ZN: the engine. Direct3D 12 and Windows only for now.
file(GLOB_RECURSE ENGINE_FILES CONFIGURE_DEPENDS ZN/ZNFramework/*.cpp ZN/ZNFramework/*.h)
list(FILTER ENGINE_FILES EXCLUDE REGEX "/ZNFramework/Math/")
add_library(ZN STATIC ${ENGINE_FILES})
target_include_directories(ZN PUBLIC Library/Include ZN/ZNFramework ZN/ZNFramework/ThirdParty/imgui)
target_compile_definitions(ZN PUBLIC UNICODE _UNICODE PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
target_compile_options(ZN PRIVATE /EHa)
target_link_directories(ZN PUBLIC "Library/Lib/$<IF:$<CONFIG:Debug>,Debug,Release>")
target_link_libraries(ZN PUBLIC ZNSim d3d12 dxgi xaudio2 d3dcompiler DirectXTex assimp-vc143-mt)
optimize_always(
	ZN/ZNFramework/Graphics/Platform/Direct3D12/EquirectCubeTexture.cpp
	ZN/ZNFramework/Graphics/ZNMeshFactory.cpp
	ZN/ZNFramework/Scene/WaterMesh.cpp
	ZN/ZNFramework/Scene/BasinMesh.cpp)

# ---- TestApp: the scenes.
file(GLOB_RECURSE APP_FILES CONFIGURE_DEPENDS TestApp/*.cpp TestApp/*.h)
add_executable(TestApp ${APP_FILES})
target_link_libraries(TestApp PRIVATE ZN)
add_custom_command(TARGET TestApp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
	"${CMAKE_SOURCE_DIR}/Library/Bin/x64/assimp-vc143-mt.dll" "$<TARGET_FILE_DIR:TestApp>")
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT TestApp)
