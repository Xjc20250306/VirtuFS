# 操作系统课程设计 - 文件系统模拟器

## 项目简介

这是一个基于 C++ 后端 + Python PyQt6 前端的多进程文件系统模拟器，实现了操作系统中文件系统的核心机制。

## 核心功能

### 1. 存储管理
- **模拟磁盘**：支持块读写操作（1024个块，每块128字节）
- **FAT 文件分配表**：管理磁盘块的链式分配和空闲块

### 2. 缓冲管理
- **LRU 缓冲池**：实现最近最少使用页面置换算法
- **脏页写回**：自动管理缓冲区与磁盘的同步

### 3. 文件系统核心
- **多级目录**：支持绝对/相对路径的目录树管理
- **文件控制块（FCB）**：存储文件元数据
- **统一接口**：FileInterface 提供文件/目录操作的统一入口

### 4. 并发控制
- **进程管理**：支持多进程并发访问
- **进程间通信（IPC）**：消息传递机制
- **同步原语**：信号量、互斥锁

### 5. 图形界面
- **PyQt6 前端**：可视化文件浏览、进程管理
- **实时监控**：目录树展示、缓冲池状态

## 项目结构

```
.
├── src/
│   ├── backend/
│   │   ├── buffer/          # 缓冲池管理
│   │   ├── concurrency/     # 并发控制（进程、IPC、同步）
│   │   ├── fs_core/         # 文件系统核心（目录、文件接口）
│   │   └── storage/         # 存储层（磁盘、FAT表）
│   ├── common/              # 公共头文件和工具
│   └── frontend/            # Python GUI 前端
├── test/                    # 测试文件
└── README.md
```

## 编译与运行

### 后端编译（C++）

**Windows (MSVC):**
```bash
cl /EHsc /std:c++17 /I. test/test1.cpp src/**/*.cpp /Fe:test1.exe
```

**Windows (MinGW):**
```bash
g++ -std=c++17 -I. test/test1.cpp src/**/*.cpp -o test1.exe
```

**Linux/macOS:**
```bash
g++ -std=c++17 -I. test/test1.cpp src/**/*.cpp -o test1 -lpthread
```

### 前端运行（Python）

```bash
# 安装依赖
pip install PyQt6

# 运行前端（需要先编译后端）
python src/frontend/gui.py
```

## 使用说明

### 命令行模式

运行编译后的可执行文件：
```bash
./test1.exe  # Windows
./test1      # Linux/macOS
```

支持的命令：
- `ls [path]` - 列出目录内容
- `pwd` - 显示当前工作目录
- `cd <path>` - 切换目录
- `mkdir <path>` - 创建目录
- `touch <file>` - 创建文件
- `write <file> <content>` - 写入文件
- `read <file>` - 读取文件
- `rm <file>` - 删除文件
- `tree` - 显示目录树

### GUI 模式

1. 启动后端程序
2. 运行 `python src/frontend/gui.py`
3. 在图形界面中进行文件操作

## 技术特点

- **教学导向**：代码结构清晰，注释详细
- **模块化设计**：各模块职责明确，易于扩展
- **并发支持**：支持多进程并发访问文件系统
- **可视化**：提供图形界面直观展示系统状态

## 注意事项

1. 本项目为教学演示项目，不适用于生产环境
2. Windows 平台需要处理 UTF-8/GBK 编码转换
3. 延时模拟功能用于演示 I/O 操作，可在配置中调整

## 许可证

本项目仅供学习交流使用。
