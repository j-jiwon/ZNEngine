# Builds on Windows and on a Mac. On the Mac the world, its tests, and MacTest: the pinball
# board in Metal, with simple light. The rest of the renderer still needs D3D12.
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
file(GLOB_RECURSE JOLT_FILES CONFIGURE_DEPENDS ZN/ZNFramework/ThirdParty/Jolt/*.cpp ZN/ZNFramework/ThirdParty/Jolt/*.h ZN/ZNFramework/ThirdParty/Jolt/*.inl)
list(FILTER JOLT_FILES EXCLUDE REGEX "/Jolt/(Compute/(DX12|VK|MTL)|Shaders)/")
add_library(Jolt STATIC ${JOLT_FILES})
target_include_directories(Jolt PUBLIC ZN/ZNFramework/ThirdParty)
target_compile_definitions(Jolt PUBLIC JPH_CROSS_PLATFORM_DETERMINISTIC $<$<CONFIG:Debug>:JPH_DEBUG>)

# ---- ZNSim: the world, the part of the engine that knows neither windows nor graphics. A library of its own,
# so that it stays that way and the tests need nothing else. ZN brings it along: the app only asks for ZN.
file(GLOB_RECURSE SIM_FILES CONFIGURE_DEPENDS ZN/ZNFramework/Simulation/*.cpp ZN/ZNFramework/Simulation/*.h)
file(GLOB MATH_FILES CONFIGURE_DEPENDS ZN/ZNFramework/Math/*.cpp ZN/ZNFramework/Math/*.h)
add_library(ZNSim STATIC ${SIM_FILES} ${MATH_FILES})
target_include_directories(ZNSim PUBLIC ZN ZN/ZNFramework/ThirdParty)
target_link_libraries(ZNSim PRIVATE Jolt)
optimize_always(${SIM_FILES} ZN/ZNFramework/Math/ZNQuaternion.cpp ZN/ZNFramework/Math/ZNVector3.cpp)

# ---- Tests: checks the world without a window.
add_executable(Tests Tests/main.cpp)
target_link_libraries(Tests PRIVATE ZNSim)
enable_testing()
foreach(group basics house walk waves volumes pinball)
	add_test(NAME ${group} COMMAND Tests "${CMAKE_SOURCE_DIR}/Resources" ${group})
endforeach()

set_target_properties(Jolt ZNSim Tests PROPERTIES FOLDER World)

# ---- MacTest: a window on the Mac. Shaders are HLSL everywhere, and turned into Metal's language here.
if(APPLE)
	find_program(GLSLANG NAMES glslang glslangValidator)
	find_program(SPIRV_CROSS spirv-cross)
	if(NOT GLSLANG OR NOT SPIRV_CROSS)
		message(WARNING "MacTest is left out, as it needs two programs: brew install glslang spirv-cross")
	else()
		enable_language(OBJCXX)
		set(CMAKE_OBJCXX_STANDARD 20)
		set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

		set(SHADERS "${CMAKE_SOURCE_DIR}/Resources/Shaders")
		file(GLOB SHADER_FILES CONFIGURE_DEPENDS "${SHADERS}/*.hlsli")
		set(METAL_FILES)
		foreach(name simple_scene bloom_threshold bloom_downsample bloom_upsample tonemap antialias)
			foreach(stage vert:VS_Main frag:PS_Main)
				string(REGEX REPLACE ":.*" "" kind ${stage})
				string(REGEX REPLACE ".*:" "" entry ${stage})
				set(spirv "${CMAKE_BINARY_DIR}/Spirv/${name}.${kind}.spv")
				set(metal "${CMAKE_BINARY_DIR}/Metal/${name}.${kind}.metal")
				# decoration-binding: t0, b0 and s0 become texture 0, buffer 0 and sampler 0.
				add_custom_command(OUTPUT "${metal}"
					COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/Spirv" "${CMAKE_BINARY_DIR}/Metal"
					COMMAND ${GLSLANG} -D -V -S ${kind} -e ${entry} --hlsl-offsets -o "${spirv}" "${SHADERS}/${name}.hlsli"
					COMMAND ${SPIRV_CROSS} "${spirv}" --msl --msl-version 20300 --msl-decoration-binding --output "${metal}"
					DEPENDS ${SHADER_FILES}
					COMMENT "Metal shader ${name}.${kind}"
					VERBATIM)
				list(APPEND METAL_FILES "${metal}")
			endforeach()
		endforeach()
		add_custom_target(MetalShaders DEPENDS ${METAL_FILES})

		file(GLOB MAC_FILES CONFIGURE_DEPENDS
			MacTest/*.mm
			ZN/ZNFramework/Core/*.cpp ZN/ZNFramework/Core/*.h
			ZN/ZNFramework/Audio/Platform/Mac/*.cpp
			ZN/ZNFramework/Graphics/ZNM*.cpp ZN/ZNFramework/Graphics/Lights/*.cpp
			ZN/ZNFramework/Graphics/Effects/*.cpp ZN/ZNFramework/Graphics/Effects/*.h
			ZN/ZNFramework/Graphics/Platform/Metal/*.mm ZN/ZNFramework/Graphics/Platform/Metal/*.cpp ZN/ZNFramework/Graphics/Platform/Metal/*.h
			ZN/ZNFramework/Scene/*.cpp ZN/ZNFramework/Scene/*.h
			ZN/ZNFramework/ThirdParty/imgui/imgui.cpp ZN/ZNFramework/ThirdParty/imgui/imgui_draw.cpp
			ZN/ZNFramework/ThirdParty/imgui/imgui_tables.cpp ZN/ZNFramework/ThirdParty/imgui/imgui_widgets.cpp
			ZN/ZNFramework/Window/Platform/Mac/*.mm ZN/ZNFramework/Window/Platform/Mac/*.h)
		set(MAC_SCENES Scenes/WorldScene Scenes/PinballScene Scenes/Sounds UI/SceneDebugUI UI/UILayout)
		list(TRANSFORM MAC_SCENES PREPEND TestApp/)
		list(TRANSFORM MAC_SCENES APPEND .cpp)
		add_executable(MacTest ${MAC_FILES} ${MAC_SCENES})
		target_include_directories(MacTest PRIVATE . ZN/ZNFramework ZN/ZNFramework/ThirdParty/imgui)
		target_compile_options(MacTest PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
		target_link_libraries(MacTest PRIVATE ZNSim "-framework Cocoa" "-framework Metal" "-framework MetalKit" "-framework QuartzCore")
		add_dependencies(MacTest MetalShaders)
		add_custom_command(TARGET MacTest POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
			"${CMAKE_BINARY_DIR}/Metal" "$<TARGET_FILE_DIR:MacTest>/Shaders")
	endif()
endif()

option(ZN_ENGINE "Build the engine and TestApp too, not only the world" ${WIN32})
if(NOT ZN_ENGINE)
	return()
endif()

# ---- ZN: the engine. Direct3D 12 and Windows only for now.
file(GLOB_RECURSE ENGINE_FILES CONFIGURE_DEPENDS ZN/ZNFramework/*.cpp ZN/ZNFramework/*.h)
list(FILTER ENGINE_FILES EXCLUDE REGEX "/ZNFramework/(Math|Simulation)/|/ThirdParty/Jolt/|/Platform/(Mac|Metal)/")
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
target_include_directories(TestApp PRIVATE .)
target_link_libraries(TestApp PRIVATE ZN)
add_custom_command(TARGET TestApp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
	"${CMAKE_SOURCE_DIR}/Library/Bin/x64/assimp-vc143-mt.dll" "$<TARGET_FILE_DIR:TestApp>")
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT TestApp)
