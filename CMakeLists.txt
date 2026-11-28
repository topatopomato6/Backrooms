cmake_minimum_required(VERSION 3.16)
project(Backrooms LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

# Do not build GLFW's examples/tests/docs; we only need the static library.
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

add_subdirectory(third_party/glfw-3.4)

# GLAD loader (generated for OpenGL 3.3 Core)
add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

# GLM is header only
add_library(glm INTERFACE)
target_include_directories(glm INTERFACE third_party/glm)

add_executable(Backrooms
    src/main.cpp
    src/Level.cpp
    src/ProceduralTextures.cpp
    src/Minimap.cpp
    src/Atmosphere.cpp
    src/HudText.cpp
    src/Screenshot.cpp
)
target_include_directories(Backrooms PRIVATE src)

target_link_libraries(Backrooms PRIVATE glad glfw glm opengl32)

if(MSVC)
    target_compile_options(Backrooms PRIVATE /W3 /utf-8)
    target_compile_definitions(Backrooms PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Put the executable in bin/ and copy the shaders next to it.
set_target_properties(Backrooms PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
foreach(CONFIG DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    string(TOUPPER ${CONFIG} CFG)
    set_target_properties(Backrooms PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${CFG} ${CMAKE_BINARY_DIR}/bin)
endforeach()
add_custom_command(TARGET Backrooms POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:Backrooms>/shaders
    COMMENT "Copying shaders to output directory")
