cmake_minimum_required(VERSION 3.24)
project(RenderingDependencies LANGUAGES C CXX)
set(DILIGENT_NO_OPENGL ON CACHE BOOL "")
set(DILIGENT_NO_ARCHIVER ON CACHE BOOL "")
add_subdirectory("../../editor-stack/deps/DiligentCore" core EXCLUDE_FROM_ALL)
add_custom_target(RenderingEngines ALL DEPENDS
    Diligent-GraphicsEngineD3D11-shared
    Diligent-GraphicsEngineD3D12-shared
    Diligent-GraphicsEngineVk-shared)
