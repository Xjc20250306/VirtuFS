# 快速开始指南

## 5 分钟上手文件系统模拟器

### 前置要求

- **C++ 编译器**: GCC 7+, Clang 5+, 或 MSVC 2017+
- **Python 3.8+** (仅用于 GUI)
- **CMake 3.15+** (可选，推荐)

### 步骤 1: 获取代码

```bash
# 如果从 Git 仓库克隆
git clone <repository-url>
cd <project-directory>

# 或者直接解压源码包
unzip filesystem-simulator.zip
cd filesystem-simulator
```

### 步骤 2: 构建项目

选择以下任一方式：

#### 方式 A: 使用构建脚本（最简单）

**Windows:**
```bash
build.bat
```

**Linux/macOS:**
```bash
chmod +x build.sh
./build.sh
```

#### 方式 B: 使用 CMake（推荐）

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

#### 方式 C: 手动编译

**Windows (MSVC):**
```bash
cl /EHsc /std:c++17 /I. test/test1.cpp src/**/*.cpp /Fe:filesystem.exe
```

**Linux/macOS:**
```bash
g++ -std=c++17 -I. test/test1.cpp src/**/*.cpp -o filesystem -lpthread
```

### 步骤 3: 运行程序

#### 命令行模式

```bash
# Windows
build\filesystem.exe

# Linux/macOS
./build/filesystem
```

#### GUI 模式

```bash
# 安装 Python 依赖
pip install PyQt6

# 运行 GUI（确保后端已编译）
python src/frontend/gui.py
```

### 步骤 4: 基本操作

#### 命令行操作示例

```bash
# 查看当前目录
pwd

# 列出文件
ls

# 创建目录
mkdir /test

# 切换目录
cd /test

# 创建文件
touch hello.txt

# 写入文件
write hello.txt "Hello, FileSystem!"

# 读取文件
read hello.txt

# 查看目录树
tree

# 退出
exit
```

#### GUI 操作

1. 启动 GUI 后，点击 "tree" 按钮查看目录结构
2. 在左侧目录树中点击目录，右侧显示内容
3. 使用快捷按钮进行文件操作
4. 在终端输入框输入命令并发送

### 常见问题

#### Q: 编译失败，提示找不到头文件

**A**: 确保在项目根目录下编译，并使用 `-I.` 参数包含当前目录。

#### Q: Windows 下中文乱码

**A**: 在命令行执行：
```bash
chcp 65001
```

#### Q: GUI 无法启动后端

**A**: 检查以下几点：
1. 后端是否已编译
2. 可执行文件是否在 `build/` 目录
3. 查看 GUI 终端输出的错误信息

#### Q: 程序崩溃或异常退出

**A**: 
1. 删除 `mock_disk.bin` 文件重新初始化
2. 检查是否有足够的磁盘空间
3. 查看错误日志

### 验证安装

运行验证脚本确认所有修复已正确应用：

```bash
# Linux/macOS
./verify_fixes.sh

# Windows
verify_fixes.bat
```

### 下一步

- 阅读 [README.md](README.md) 了解项目详情
- 查看 [DEVELOPMENT.md](DEVELOPMENT.md) 学习开发指南
- 参考 [FIXES.md](FIXES.md) 了解代码改进

### 获取帮助

- 查看文档目录中的详细说明
- 在命令行模式输入 `help` 查看所有命令
- 检查 `config.json` 调整配置参数

---

**祝你使用愉快！** 🎉
