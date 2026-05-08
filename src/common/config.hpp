#ifndef CONFIG_HPP
#define CONFIG_HPP
#pragma once

/**
 * @file config.hpp
 * @brief 文件系统配置参数集中管理
 * @details 将所有魔法数字集中到配置文件，便于调整和维护
 */

namespace FSConfig {
    // ========== 磁盘配置 ==========
    constexpr int BLOCK_SIZE = 128;           // 单盘块大小（字节）
    constexpr int TOTAL_BLOCKS = 1024;        // 总盘块数
    constexpr int METADATA_BLOCKS = 64;       // 元数据区盘块数
    
    // ========== 缓冲池配置 ==========
    constexpr int BUFFER_PAGE_NUM = 8;        // 缓冲页数量
    
    // ========== 延时配置（用于演示） ==========
    constexpr int BLOCK_WRITE_DELAY_MS = 1000;   // 块写入延时（毫秒）
    constexpr int BUFFER_SWAP_DELAY_MS = 1000;   // 缓冲页换页延时（毫秒）
    
    // ========== 权限配置 ==========
    enum FilePermission {
        File_READ = 1,
        File_WRITE = 2,
        File_DEL = 4
    };
    
    enum DirPermission {
        Dir_READ = 1,
        Dir_WRITE = 2,
        Dir_DEL = 4
    };
    
    // ========== FAT 表配置 ==========
    enum class FATEntryType {
        FREE = 0,
        END = -1
    };
    
    // ========== 缓冲池状态 ==========
    enum class BufferPageStatus {
        CLEAN,
        DIRTY
    };
    
    // ========== 执行模式 ==========
    enum class ExecMode {
        PROCESS_MODE,  // 进程内调用（跳过延时）
        DIRECT_MODE    // 直接调用（保留延时）
    };
}

#endif // CONFIG_HPP
