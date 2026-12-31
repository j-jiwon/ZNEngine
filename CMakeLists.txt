# Builds on Windows and on a Mac, with the same scenes. The Mac draws them in Metal.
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
optimize_always(${JOLT_FILES})
target_include_directories(Jolt PUBLIC ZN/ZNFramework/ThirdParty)
target_compile_definitions(Jolt PUBLIC JPH_CROSS_PLATFORM_DETERMINISTIC $<$<CONFIG:Debug>:JPH_DEBUG>)

# ---- ZNSim: the world, the part of the engine that knows neither windows nor graphics. A library of its own,
# so that it stays that way and the tests need nothing else. ZN brings it along: the app only asks for ZN.
file(GLOB_RECURSE SIM_FILES CONFIGURE_DEPENDS ZN/ZNFramework/Simulation/*.cpp ZN/ZNFramework/Simulation/*.h)
file(GLOB MATH_FILES CONFIGURE_DEPENDS ZN/ZNFramework/Math/*.cpp ZN/ZNFramework/Math/*.h)
file(GLOB GLOBE_FILES CONFIGURE_DEPENDS ZN/ZNFramework/Globe/*.cpp ZN/ZNFramework/Globe/*.h)
add_library(ZNSim STATIC ${SIM_FILES} ${MATH_FILES} ${GLOBE_FILES})
target_include_directories(ZNSim PUBLIC ZN ZN/ZNFramework/ThirdParty)
target_link_libraries(ZNSim PRIVATE Jolt)
optimize_always(${SIM_FILES} ZN/ZNFramework/Globe/Climate.cpp ZN/ZNFramework/Globe/Earth.cpp ZN/ZNFramework/Globe/GlobePatches.cpp ZN/ZNFramework/Globe/Heights.cpp ZN/ZNFramework/Globe/Weather.cpp ZN/ZNFramework/Globe/WindLines.cpp ZN/ZNFramework/Math/ZNMeshCut.cpp ZN/ZNFramework/Math/ZNQuaternion.cpp ZN/ZNFramework/Math/ZNVector3.cpp)

# ---- Tests: checks the world without a window.
add_executable(Tests Tests/main.cpp)
target_link_libraries(Tests PRIVATE ZNSim)
enable_testing()
foreach(group basics house clinic walk waves volumes pinball globe)
	add_test(NAME ${group} COMMAND Tests "${CMAKE_SOURCE_DIR}/Resources" ${group})
endforeach()

set_target_properties(Jolt ZNSim Tests PROPERTIES FOLDER World)

# On the Mac the shaders, which are HLSL everywhere, are turned into Metal's language while building.
if(APPLE)
	find_program(GLSLANG NAMES glslang glslangValidator)
	find_program(SPIRV_CROSS spirv-cross)
	find_package(assimp QUIET)   # reads the models
	if(NOT GLSLANG OR NOT SPIRV_CROSS OR NOT assimp_FOUND)
		message(WARNING "Only the world and its tests are built. For TestApp: brew install glslang spirv-cross assimp")
		return()
	endif()
	enable_language(OBJCXX)
	set(CMAKE_OBJCXX_STANDARD 20)
	set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)

	set(SHADERS "${CMAKE_SOURCE_DIR}/Resources/Shaders")
	file(GLOB SHADER_FILES CONFIGURE_DEPENDS "${SHADERS}/*.hlsli")
	set(METAL_FILES)
	foreach(name shadow_depth_instanced gbuffer_instanced occlusion occlusion_small occlusion_wide occlusion_blur deferred_lighting water volume
			skybox_resolve skybox_background ibl_irradiance ibl_prefilter ibl_brdf_lut
			bloom_threshold bloom_downsample bloom_upsample tonemap drawing drawing_echo drawing_words drawing_cloud drawing_cloud_solid drawing_drops drawing_bolt antialias globe globe_sky globe_sea season planet orbit weather_air weather_step wind_lines mirror snowfall snow_haze snow_haze_blur snow_open snow_settle snow_press snow_dust snow_ground
			forward_pbr_instanced forward_lit forward_unlit screen_unlit grid)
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
elseif(NOT WIN32)
	return()
endif()

# ---- ZN: the engine. Files of one platform are in folders with its name.
file(GLOB_RECURSE ENGINE_FILES CONFIGURE_DEPENDS ZN/ZNFramework/*.cpp ZN/ZNFramework/*.h ZN/ZNFramework/*.mm)
list(FILTER ENGINE_FILES EXCLUDE REGEX "/ZNFramework/(Math|Simulation|Globe)/|/ThirdParty/Jolt/")
if(APPLE)
	list(FILTER ENGINE_FILES EXCLUDE REGEX "/Platform/(Direct3D12|Win32|Win32_DX12)/|/ThirdParty/DirectX/|imgui_impl_(dx12|win32)")
else()
	list(FILTER ENGINE_FILES EXCLUDE REGEX "/Platform/(Mac|Metal)/|imgui_impl_metal")
endif()
add_library(ZN STATIC ${ENGINE_FILES})
target_include_directories(ZN PUBLIC ZN/ZNFramework ZN/ZNFramework/ThirdParty/imgui)
target_link_libraries(ZN PUBLIC ZNSim)
if(APPLE)
	target_compile_options(ZN PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
	target_link_libraries(ZN PUBLIC assimp::assimp "-framework Cocoa" "-framework Metal" "-framework MetalKit" "-framework QuartzCore"
		"-framework CoreGraphics" "-framework ImageIO" "-framework AudioToolbox")
else()
	target_include_directories(ZN PUBLIC Library/Include)
	target_compile_definitions(ZN PUBLIC UNICODE _UNICODE PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
	target_compile_options(ZN PRIVATE /EHa)
	target_link_directories(ZN PUBLIC "Library/Lib/$<IF:$<CONFIG:Debug>,Debug,Release>")
	target_link_libraries(ZN PUBLIC d3d12 dxgi xaudio2 winhttp d3dcompiler DirectXTex assimp-vc143-mt)
endif()
optimize_always(
	ZN/ZNFramework/Graphics/Panorama.cpp
	ZN/ZNFramework/Graphics/ZNMeshFactory.cpp
	ZN/ZNFramework/Scene/WaterMesh.cpp
	ZN/ZNFramework/Scene/BasinMesh.cpp
	ZN/ZNFramework/Scene/ZNDrawList.cpp
	ZN/ZNFramework/Scene/ZNGameObject.cpp
	ZN/ZNFramework/Scene/ZNScene.cpp
	ZN/ZNFramework/Scene/ZNSceneDrawer.cpp
	ZN/ZNFramework/Scene/ZNWorldView.cpp
	TestApp/Scenes/BuildingScene.cpp
	TestApp/Scenes/Hero.cpp
	TestApp/Scenes/ParkedCar.cpp
	TestApp/Scenes/WeatherSounds.cpp)

# ---- TestApp: the scenes.
file(GLOB_RECURSE APP_FILES CONFIGURE_DEPENDS TestApp/*.cpp TestApp/*.h)
add_executable(TestApp ${APP_FILES})
target_include_directories(TestApp PRIVATE .)
target_link_libraries(TestApp PRIVATE ZN)
if(APPLE)
	add_dependencies(TestApp MetalShaders)
	add_custom_command(TARGET TestApp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
		"${CMAKE_BINARY_DIR}/Metal" "$<TARGET_FILE_DIR:TestApp>/Shaders")
else()
	add_custom_command(TARGET TestApp POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_SOURCE_DIR}/Library/Bin/x64/assimp-vc143-mt.dll" "$<TARGET_FILE_DIR:TestApp>")
endif()
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT TestApp)
