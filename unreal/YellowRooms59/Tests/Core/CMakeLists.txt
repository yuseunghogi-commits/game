# Standalone build of the engine-independent modules and their tests (no Unreal needed).
#   cmake -S Tests/Core -B build/core && cmake --build build/core -j
#   ./build/core/yr_core_tests   # spatial core (the validated 24 tests, unchanged)
#   ./build/core/yr_mesh_tests   # mesh and collision construction
#   ./build/core/yr_level_tests  # Level 0: walls, lights and holes, and the light pool's view of them
#   ./build/core/yr_level05_tests # Level 0.5: the blocks, moving in every direction, the pictures in pieces, the light
#   ./build/core/yr_level05_mesh_tests # Level 0.5: what is drawn, and the corridor that leads there
#   ./build/core/yr_level1_tests # Level 1: the layout, at the start and while it changes
#   ./build/core/yr_level1_mesh_tests # Level 1: meshes and collision, at the start and while it changes
#   ./build/core/yr_level2_tests # later levels' maps, and Level 2's layout, circuits and way out
#   ./build/core/yr_level2_mesh_tests # Level 2: meshes and collision
#   ./build/core/yr_level3_tests # Level 3: the inn's layout, the rule of tidying and the way out
#   ./build/core/yr_level3_mesh_tests # Level 3: meshes and collision
#   ./build/core/yr_level4_tests # Level 4: the school's layout, the sun, the clock and the way out
#   ./build/core/yr_level4_mesh_tests # Level 4: meshes and collision
#   ./build/core/yr_level5_tests # Level 5: the mall's layout, its ages, the handles and the way out
#   ./build/core/yr_level5_mesh_tests # Level 5: meshes and collision in every age
#   ./build/core/yr_level6_tests # Level 6: the estate's layout, its signs, the two houses that are one and the way out
#   ./build/core/yr_level6_mesh_tests # Level 6: meshes and collision, flags and front doors
#   ./build/core/yr_level7_tests # Level 7: the baths' layout, its floors at two heights, where the ripples lead and the way out
#   ./build/core/yr_level7_mesh_tests # Level 7: meshes, collision under the water, the water itself
#   ./build/core/yr_level8_tests # Level 8: the staircase, walking, light and shapes, the can that breaks the ring
#   ./build/core/yr_level9_tests # Level 9: the sea's bed, the tide, the way back over one's own trail
#   ./build/core/yr_level10_tests # Level 10: the ring of cars, the brake, the station on two storeys
#   ./build/core/yr_level11_tests # Level 11: the airport, its gates that are other gates, the belts and the tag
#   ./build/core/yr_level12_tests # Level 12: the museum, its pictures that are doors, and the canvas
#   ./build/core/yr_level13_tests # Level 13: the courts' layout, their windows and the way out
#   ./build/core/yr_level13_mesh_tests # Level 13: meshes and collision
#   ./build/core/yr_shape_tests # the shapes the levels share, and the walls over openings
#   ./build/core/yr_beast_tests # the creatures: finding their way, what they notice, and what one can do about them
#   ./build/core/yr_beast_mesh_tests # the creatures' bodies
#   ./build/core/yr_beast_motion_tests # how the creatures move: feet, joints, clothes
#   ./build/core/yr_asset_tests # the pictures and sounds
#   ./build/core/yr_relief_tests # the surfaces in full: relief and shine, and what the meshes bring for them
cmake_minimum_required(VERSION 3.16)
project(YRCoreTests CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
set(CORE ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/YellowRooms/Spatial)
set(MESH ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/YellowRooms/Meshing)
file(GLOB CORE_SRC ${CORE}/Private/Core/*.cpp)
file(GLOB MESH_SRC ${MESH}/Private/Mesh/*.cpp)

add_library(yr_core STATIC ${CORE_SRC})
target_include_directories(yr_core PUBLIC ${CORE}/Public)
add_library(yr_mesh STATIC ${MESH_SRC})
target_include_directories(yr_mesh PUBLIC ${MESH}/Public)
target_link_libraries(yr_mesh PUBLIC yr_core)

add_executable(yr_core_tests ${CMAKE_CURRENT_SOURCE_DIR}/CoreTests.cpp)
target_link_libraries(yr_core_tests PRIVATE yr_core)
add_executable(yr_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/MeshTests.cpp)
target_link_libraries(yr_mesh_tests PRIVATE yr_mesh)
add_executable(yr_shape_tests ${CMAKE_CURRENT_SOURCE_DIR}/ShapeTests.cpp)
target_link_libraries(yr_shape_tests PRIVATE yr_mesh)
add_executable(yr_level_tests ${CMAKE_CURRENT_SOURCE_DIR}/LevelTests.cpp)
target_link_libraries(yr_level_tests PRIVATE yr_mesh)
add_executable(yr_level05_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level05Tests.cpp)
target_link_libraries(yr_level05_tests PRIVATE yr_core)
add_executable(yr_level05_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level05MeshTests.cpp)
target_link_libraries(yr_level05_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level1_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level1Tests.cpp)
target_link_libraries(yr_level1_tests PRIVATE yr_core)
add_executable(yr_level1_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level1MeshTests.cpp)
target_link_libraries(yr_level1_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level2_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level2Tests.cpp)
target_link_libraries(yr_level2_tests PRIVATE yr_core)
add_executable(yr_level2_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level2MeshTests.cpp)
target_link_libraries(yr_level2_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level3_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level3Tests.cpp)
target_link_libraries(yr_level3_tests PRIVATE yr_core)
add_executable(yr_level4_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level4Tests.cpp)
target_link_libraries(yr_level4_tests PRIVATE yr_core)
add_executable(yr_level5_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level5Tests.cpp)
target_link_libraries(yr_level5_tests PRIVATE yr_core)
add_executable(yr_level6_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level6Tests.cpp)
target_link_libraries(yr_level6_tests PRIVATE yr_core)
add_executable(yr_level7_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level7Tests.cpp)
target_link_libraries(yr_level7_tests PRIVATE yr_core)
add_executable(yr_level13_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level13Tests.cpp)
target_link_libraries(yr_level13_tests PRIVATE yr_core)
add_executable(yr_level3_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level3MeshTests.cpp)
target_link_libraries(yr_level3_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level4_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level4MeshTests.cpp)
target_link_libraries(yr_level4_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level5_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level5MeshTests.cpp)
target_link_libraries(yr_level5_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level6_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level6MeshTests.cpp)
target_link_libraries(yr_level6_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level7_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level7MeshTests.cpp)
target_link_libraries(yr_level7_mesh_tests PRIVATE yr_mesh)
add_executable(yr_level13_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level13MeshTests.cpp)
target_link_libraries(yr_level13_mesh_tests PRIVATE yr_mesh)
# the levels that run by themselves: layout, light, shapes and the whole of playing them in one
foreach(n 8 9 10 11 12)
  add_executable(yr_level${n}_tests ${CMAKE_CURRENT_SOURCE_DIR}/Level${n}Tests.cpp)
  target_link_libraries(yr_level${n}_tests PRIVATE yr_mesh)
endforeach()

foreach(t yr_core yr_mesh yr_core_tests yr_mesh_tests yr_shape_tests yr_level_tests yr_level05_tests yr_level05_mesh_tests yr_level1_tests yr_level1_mesh_tests yr_level2_tests yr_level2_mesh_tests
        yr_level3_tests yr_level3_mesh_tests yr_level4_tests yr_level4_mesh_tests
        yr_level5_tests yr_level5_mesh_tests yr_level6_tests yr_level6_mesh_tests
        yr_level7_tests yr_level7_mesh_tests yr_level8_tests yr_level9_tests yr_level10_tests yr_level11_tests yr_level12_tests yr_level13_tests yr_level13_mesh_tests)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /WX /EHs-c-)
  else()
    # mimic Unreal's strictness: warnings are errors, shadowing included; no exceptions or RTTI
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wshadow -Werror -fno-exceptions -fno-rtti)
  endif()
endforeach()

# source-art generator (textures and sounds) and its tests
set(ART ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/YellowRooms/Art)
file(GLOB ART_SRC ${ART}/*.cpp)
add_library(yr_art STATIC ${ART_SRC})
target_include_directories(yr_art PUBLIC ${ART})
add_executable(yr_assetgen ${CMAKE_CURRENT_SOURCE_DIR}/../../Tools/AssetGen/Main.cpp)
target_link_libraries(yr_assetgen PRIVATE yr_art)
add_executable(yr_asset_tests ${CMAKE_CURRENT_SOURCE_DIR}/AssetTests.cpp)
target_link_libraries(yr_asset_tests PRIVATE yr_art yr_mesh)
add_executable(yr_relief_tests ${CMAKE_CURRENT_SOURCE_DIR}/ReliefTests.cpp)
target_link_libraries(yr_relief_tests PRIVATE yr_art yr_mesh)
target_compile_definitions(yr_asset_tests PRIVATE YR_PROJECT="${CMAKE_CURRENT_SOURCE_DIR}/../..")
target_compile_definitions(yr_relief_tests PRIVATE YR_PROJECT="${CMAKE_CURRENT_SOURCE_DIR}/../..")
foreach(t yr_art yr_assetgen yr_asset_tests yr_relief_tests)
  if(NOT MSVC)
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wshadow -Werror -fno-exceptions -fno-rtti)
  endif()
endforeach()

# geometry dump for the browser preview (Docs/preview/viewer.html): yr_mesh_export <dir> [seed]
add_executable(yr_mesh_export ${CMAKE_CURRENT_SOURCE_DIR}/MeshExport.cpp)
target_link_libraries(yr_mesh_export PRIVATE yr_mesh)

# the creatures
add_executable(yr_beast_tests ${CMAKE_CURRENT_SOURCE_DIR}/BeastTests.cpp)
find_package(Threads REQUIRED)
target_link_libraries(yr_beast_tests PRIVATE yr_core Threads::Threads)
add_executable(yr_beast_mesh_tests ${CMAKE_CURRENT_SOURCE_DIR}/BeastMeshTests.cpp)
target_link_libraries(yr_beast_mesh_tests PRIVATE yr_mesh)
add_executable(yr_beast_motion_tests ${CMAKE_CURRENT_SOURCE_DIR}/BeastMotionTests.cpp)
target_link_libraries(yr_beast_motion_tests PRIVATE yr_mesh)
foreach(t yr_beast_tests yr_beast_mesh_tests yr_beast_motion_tests)
  if(NOT MSVC)
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wshadow -Werror -fno-exceptions -fno-rtti)
  endif()
endforeach()
