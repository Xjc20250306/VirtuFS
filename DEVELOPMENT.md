# 开发者文档

## 代码规范

### 命名约定

- **类名**: PascalCase (例如: `BufferPool`, `FileInterface`)
- **函数名**: snake_case (例如: `get_buffer_page`, `write_file`)
- **变量名**: snake_case (例如: `block_num`, `file_path`)
- **常量**: UPPER_SNAKE_CASE (例如: `BLOCK_SIZE`, `TOTAL_BLOCKS`)
- **枚举**: PascalCase (例如: `FilePermission`, `BufferPageStatus`)

### 文件组织

```
src/
├── common/           # 公共头文件和工具
│   ├── common.hpp    # 基础类型和工具函数
│   ├── config.hpp    # 配置参数
│   └── error_handler.hpp  # 错误处理
├── backend/
│   ├── storage/      # 存储层
│   ├── buffer/       # 缓冲管理
│   ├── fs_core/      # 文件系统核心
│   └── concurrency/  # 并发控制
└── frontend/         # Python GUI
```

### 注释规范

使用 Doxygen 风格的注释：

```cpp
/**
 * @brief 简短描述
 * @details 详细描述
 * @param param_name 参数说明
 * @return 返回值说明
 * @note 注意事项
 * @example 使用示例
 */
```

## 构建系统

### 使用 CMake（推荐）

```bash
# 创建构建目录
mkdir build && cd build

# 配置
cmake ..

# 编译
cmake --build .

# 运行
./bin/filesystem
```

### 使用脚本

**Windows:**
```bash
build.bat
```

**Linux/macOS:**
```bash
chmod +x build.sh
./build.sh
```

## 模块说明

### 1. 存储层 (Storage)

**Disk 类**
- 模拟磁盘的块设备
- 提供块级读写接口
- 管理磁盘文件的持久化

**FATTable 类**
- 文件分配表管理
- 空闲块分配和回收
- 支持链式文件存储

### 2. 缓冲管理 (Buffer)

**BufferPool 类**
- LRU 页面置换算法
- 脏页自动写回
- 支持 pin/unpin 机制

### 3. 文件系统核心 (FS Core)

**Directory 类**
- 多级目录树管理
- 路径解析（绝对/相对）
- 目录元数据持久化

**FileInterface 类**
- 统一的文件/目录操作接口
- 权限检查
- 文件锁定机制

### 4. 并发控制 (Concurrency)

**Process 类**
- 进程管理和调度
- 进程状态转换

**IPC 类**
- 消息队列
- 进程间通信

**Sync 类**
- 信号量实现
- 互斥锁封装

## 测试

### 单元测试

```bash
# 编译测试
g++ -std=c++17 test/test_file.cpp src/**/*.cpp -o test_file

# 运行测试
./test_file
```

### 集成测试

```bash
# 运行完整测试
./build/filesystem
```

## 调试技巧

### 1. 启用详细日志

在 `config.json` 中设置：
```json
{
  "debug": {
    "verbose": true,
    "log_level": "DEBUG"
  }
}
```

### 2. 使用 GDB 调试

```bash
gdb ./build/filesystem
(gdb) break main
(gdb) run
```

### 3. 内存泄漏检测

**Linux (Valgrind):**
```bash
valgrind --leak-check=full ./build/filesystem
```

**Windows (Dr. Memory):**
```bash
drmemory -- filesystem.exe
```

## 常见问题

### Q1: 编译错误 "undefined reference to g_mtx"

**解决方案**: 确保 `process.cpp` 被正确编译和链接。

### Q2: 前端无法连接后端

**解决方案**: 
1. 检查后端可执行文件路径
2. 确保后端程序正在运行
3. 检查防火墙设置

### Q3: 中文乱码

**解决方案**:
- Windows: 使用 `chcp 65001` 设置 UTF-8 编码
- Linux: 确保 locale 设置为 UTF-8

## 贡献指南

1. Fork 项目
2. 创建特性分支 (`git checkout -b feature/AmazingFeature`)
3. 提交更改 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 开启 Pull Request

## 性能优化建议

1. **减少磁盘 I/O**: 增加缓冲池大小
2. **优化 FAT 表**: 使用更高效的数据结构
3. **并发优化**: 减少锁的粒度
4. **内存管理**: 使用对象池减少分配开销

## 扩展方向

- [ ] 支持更多文件系统特性（符号链接、硬链接）
- [ ] 实现日志文件系统（Journaling）
- [ ] 添加文件压缩支持
- [ ] 实现文件加密
- [ ] 支持网络文件系统
