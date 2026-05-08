cmake_minimum_required(VERSION 3.15)
project(FileSystemSimulator VERSION 1.0.0 LANGUAGES CXX)

# 设置 C++ 标准
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 设置输出目录
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# 包含目录
include_directories(${CMAKE_SOURCE_DIR})

# 源文件
set(COMMON_SOURCES
    src/common/common.cpp
)

set(STORAGE_SOURCES
    src/backend/storage/disk.cpp
    src/backend/storage/fat_table.cpp
)

set(BUFFER_SOURCES
    src/backend/buffer/buffer_pool.cpp
)

set(FS_CORE_SOURCES
    src/backend/fs_core/directory.cpp
    src/backend/fs_core/file_interface.cpp
)

set(CONCURRENCY_SOURCES
    src/backend/concurrency/sync.cpp
    src/backend/concurrency/ipc.cpp
    src/backend/concurrency/process.cpp
)

# 所有后端源文件
set(BACKEND_SOURCES
    ${COMMON_SOURCES}
    ${STORAGE_SOURCES}
    ${BUFFER_SOURCES}
    ${FS_CORE_SOURCES}
    ${CONCURRENCY_SOURCES}
)

# 主程序
add_executable(filesystem
    test/test1.cpp
    ${BACKEND_SOURCES}
)

# Windows 特定设置
if(WIN32)
    target_compile_definitions(filesystem PRIVATE _WIN32)
    # 如果需要隐藏控制台窗口，取消下面的注释
    # set_target_properties(filesystem PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

# Linux/Unix 需要链接 pthread
if(UNIX)
    target_link_libraries(filesystem pthread)
endif()

# 编译选项
if(MSVC)
    target_compile_options(filesystem PRIVATE /W4 /EHsc)
else()
    target_compile_options(filesystem PRIVATE -Wall -Wextra -pedantic)
endif()

# 安装规则
install(TARGETS filesystem DESTINATION bin)

# 打印配置信息
message(STATUS "========================================")
message(STATUS "FileSystem Simulator Configuration")
message(STATUS "========================================")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "Output directory: ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
message(STATUS "========================================")
