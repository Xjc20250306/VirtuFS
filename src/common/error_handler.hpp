#ifndef ERROR_HANDLER_HPP
#define ERROR_HANDLER_HPP
#pragma once

#include <string>
#include <iostream>
#include <mutex>

/**
 * @file error_handler.hpp
 * @brief 统一的错误处理工具
 * @details 提供线程安全的错误日志记录和处理
 */

namespace ErrorHandler {
    // 错误级别
    enum class Level {
        INFO,
        WARNING,
        ERROR,
        FATAL
    };
    
    // 外部声明全局互斥锁
    extern std::mutex g_mtx;
    
    /**
     * @brief 线程安全的日志输出
     * @param level 日志级别
     * @param module 模块名称
     * @param message 日志消息
     */
    inline void log(Level level, const std::string& module, const std::string& message) {
        std::lock_guard<std::mutex> lock(g_mtx);
        
        std::string level_str;
        switch (level) {
            case Level::INFO:    level_str = "[INFO]"; break;
            case Level::WARNING: level_str = "[WARNING]"; break;
            case Level::ERROR:   level_str = "[ERROR]"; break;
            case Level::FATAL:   level_str = "[FATAL]"; break;
        }
        
        std::cout << level_str << " [" << module << "] " << message << std::endl;
    }
    
    /**
     * @brief 检查条件，失败时记录错误
     * @param condition 要检查的条件
     * @param module 模块名称
     * @param error_msg 错误消息
     * @return 条件是否为真
     */
    inline bool check(bool condition, const std::string& module, const std::string& error_msg) {
        if (!condition) {
            log(Level::ERROR, module, error_msg);
        }
        return condition;
    }
    
    /**
     * @brief 简化的信息日志
     */
    inline void info(const std::string& module, const std::string& message) {
        log(Level::INFO, module, message);
    }
    
    /**
     * @brief 简化的警告日志
     */
    inline void warning(const std::string& module, const std::string& message) {
        log(Level::WARNING, module, message);
    }
    
    /**
     * @brief 简化的错误日志
     */
    inline void error(const std::string& module, const std::string& message) {
        log(Level::ERROR, module, message);
    }
}

#endif // ERROR_HANDLER_HPP
