#include "file_interface.hpp"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <vector>
#include <windows.h>
#include <ctime>
#include <cmath>
#include <thread>
#include <chrono>
#include <mutex>
#include "../../common/common.hpp"
// 全局互斥锁：保证多线程下打印和关键操作的原子性
extern std::mutex g_mtx;

// UTF-8转GBK函数，解决Windows控制台UTF-8中文乱码问题，将UTF-8编码字符串转换为GBK编码
std::string utf8_to_gbk(const std::string &utf8_str)
{
  int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8_str.c_str(), -1, NULL, 0);
  if (wlen == 0)
    return "";
  
  std::vector<wchar_t> wstr(wlen);
  MultiByteToWideChar(CP_UTF8, 0, utf8_str.c_str(), -1, wstr.data(), wlen);

  int glen = WideCharToMultiByte(CP_ACP, 0, wstr.data(), -1, NULL, 0, NULL, NULL);
  if (glen == 0)
  {
    return "";
  }
  
  std::vector<char> gbk_str(glen);
  WideCharToMultiByte(CP_ACP, 0, wstr.data(), -1, gbk_str.data(), glen, NULL, NULL);

  return std::string(gbk_str.data());
}

#define PRINT_GBK(utf8_str) std::cout << utf8_to_gbk(utf8_str)

// 权限检查辅助函数
bool FileInterface::check_permission(FilePermission fcb_perm, FilePermission required_perm)
{
  return (fcb_perm & required_perm) == required_perm;
}

// 构造函数
FileInterface::FileInterface(Disk &d, FATTable &ft, Directory &dir, BufferPool &bp)
    : disk(d), fat_table(ft), directory(dir), buffer_pool(bp) {}

// 1. 创建文件
bool FileInterface::create_file(const std::string &file_path, FilePermission perm, const std::string &content)
{
  // 步骤1：检查文件是否已存在
  FCB exist_fcb;
  if (directory.query_file(file_path, exist_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 创建文件失败：" << file_path << " 已存在\n";
    return false;
  }

  // 步骤2：分配首个空闲磁盘块
  int first_block = fat_table.allocate_free_block();
  if (first_block == -1)
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 创建文件失败：磁盘无空闲块\n";
    return false;
  }

  // 步骤3：初始化文件控制块（FCB）
  FCB new_fcb;
  std::vector<std::string> path_parts = split_path(file_path);
  new_fcb.filename = path_parts.empty() ? "" : path_parts.back(); // 提取文件名
  new_fcb.permission = perm;
  new_fcb.create_time = get_current_time();
  new_fcb.start_block = first_block; // 关联分配的磁盘块
  new_fcb.total_blocks = 1;
  new_fcb.is_in_use = false;
  new_fcb.holder_pid = 0;

  // 步骤4：注册FCB到目录，失败则回滚磁盘块分配
  if (!directory.add_file(file_path, new_fcb))
  {
    fat_table.release_file_blocks(first_block);
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 创建文件失败：目录添加FCB失败\n";
    return false;
  }

  // 步骤5：准备写入初始内容（截断至块大小）
  char write_buf[BLOCK_SIZE] = {0}; // 写入数据缓冲区
  int content_size = static_cast<int>(content.size());
  int block_size_int = static_cast<int>(BLOCK_SIZE);
  int write_len = (content_size < block_size_int) ? content_size : block_size_int;
  memcpy(write_buf, content.c_str(), write_len);

  // 步骤6：写入数据（缓冲区优先，失败则直接写磁盘）
  pid_t current_pid = GetCurrentProcessId();
  BufferPage *page = buffer_pool.get_buffer_page(first_block, file_path, current_pid);
  if (page != nullptr)
  {
    memcpy(page->data, write_buf, BLOCK_SIZE);
    page->status = BufferPageStatus::DIRTY; // 标记脏页
    buffer_pool.release_buffer_page(first_block, true);
  }
  else
  {
    if (!disk.write_block(first_block, write_buf))
    {
      directory.remove_file(file_path);
      fat_table.release_file_blocks(first_block);
      std::lock_guard<std::mutex> lock(g_mtx);
      std::cerr << "[ERROR] 创建文件失败：磁盘写入失败\n";
      return false;
    }
  }

  // 步骤7：更新FAT表（标记文件末尾）+ 目录持久化
  fat_table.update_fat_entry(first_block, (int)FATEntryType::END);
  directory.write_dir_to_disk();

  std::lock_guard<std::mutex> lock(g_mtx);
  std::cout << "[INFO] 创建文件成功：" << file_path << "\n";
  return true;
}

// 2. 查看文件指定逻辑块内容
std::string FileInterface::view_file_block(const std::string &file_path, int block_num)
{
  // 步骤1：校验文件存在性和读权限
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 查看文件块失败：" << file_path << " 不存在\n";
    return "";
  }

  if (!check_permission(target_fcb.permission, FilePermission::File_READ))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 查看文件块失败：无读权限\n";
    return "";
  }

  // 步骤2：逻辑块转换为物理块（遍历FAT表）
  int physical_block = target_fcb.start_block; // 逻辑块对应的物理块号
  for (int i = 0; i < block_num; ++i)
  {
    physical_block = fat_table.get_next_block(physical_block);
    if (physical_block == (int)FATEntryType::END || physical_block == (int)FATEntryType::FREE)
    {
      std::lock_guard<std::mutex> lock(g_mtx);
      std::cerr << "[ERROR] 查看文件块失败：块号" << block_num << "超出范围\n";
      return "";
    }
  }
  // 步骤3：读取数据（缓冲区优先）
  pid_t current_pid = GetCurrentProcessId();
  BufferPage *page = buffer_pool.get_buffer_page(physical_block, file_path, current_pid);
  char read_buf[BLOCK_SIZE] = {0}; // 读取数据缓冲区

  if (page != nullptr)
  {
    memcpy(read_buf, page->data, BLOCK_SIZE);
    page->last_access_time = time(nullptr); // 更新访问时间
    buffer_pool.release_buffer_page(physical_block, false);
  }
  else
  {
    if (!disk.read_block(physical_block, read_buf))
    {
      std::lock_guard<std::mutex> lock(g_mtx);
      std::cerr << "[ERROR] 查看文件块失败：磁盘读取失败\n";
      return "";
    }
  }

  // 步骤4：处理内容（移除末尾空字符，提取有效内容）
  std::string content(read_buf);
  content.erase(content.find_last_not_of('\0') + 1);
  return content;
}

// 3. 修改文件指定逻辑块内容
bool FileInterface::modify_file_block(const std::string &file_path, int block_num, const std::string &new_content)
{
  // 步骤1：校验文件存在性和写权限
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 修改文件块失败：文件不存在\n";
    return false;
  }

  if (!check_permission(target_fcb.permission, FilePermission::File_WRITE))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 修改文件块失败：无写权限\n";
    return false;
  }

  // 步骤2：锁定文件（保证互斥修改）
  pid_t current_pid = GetCurrentProcessId();
  if (!directory.lock_file(file_path, current_pid))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 修改文件块失败：文件被其他进程锁定\n";
    return false;
  }

  // 步骤3：逻辑块转换为物理块
  int physical_block = target_fcb.start_block;
  for (int i = 0; i < block_num; ++i)
  {
    physical_block = fat_table.get_next_block(physical_block);
    if (physical_block == (int)FATEntryType::END || physical_block == (int)FATEntryType::FREE)
    {
      directory.unlock_file(file_path); // 失败解锁，避免死锁
      std::lock_guard<std::mutex> lock(g_mtx);
      std::cerr << "[ERROR] 修改文件块失败：块号" << block_num << "超出范围\n";
      return false;
    }
  }

  // 步骤4：准备修改内容（截断至块大小）
  char modify_buf[BLOCK_SIZE] = {0}; // 修改内容缓冲区
  int new_content_size = static_cast<int>(new_content.size());
  int block_size_int = static_cast<int>(BLOCK_SIZE);
  int modify_len = (new_content_size < block_size_int) ? new_content_size : block_size_int;
  memcpy(modify_buf, new_content.c_str(), modify_len);

  // 步骤5：写入修改（缓冲区优先）
  BufferPage *page = buffer_pool.get_buffer_page(physical_block, file_path, current_pid);
  bool write_success = false; // 写入操作结果标记
  if (page != nullptr)
  {
    memcpy(page->data, modify_buf, BLOCK_SIZE);
    page->status = BufferPageStatus::DIRTY;
    page->last_access_time = time(nullptr);
    write_success = buffer_pool.release_buffer_page(physical_block, true);
  }
  else
  {
    write_success = disk.write_block(physical_block, modify_buf);
  }

  // 步骤6：写入失败处理（解锁文件）
  if (!write_success)
  {
    directory.unlock_file(file_path);
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 修改文件块失败：写入失败\n";
    return false;
  }

  directory.unlock_file(file_path);
  int compare_value = block_num + 1;
  target_fcb.total_blocks = (target_fcb.total_blocks > compare_value) ? target_fcb.total_blocks : compare_value;
  directory.add_file(file_path, target_fcb);
  directory.write_dir_to_disk();

  std::lock_guard<std::mutex> lock(g_mtx);
  std::cout << "[INFO] 修改文件块成功：" << file_path << " 块" << block_num << "\n";
  return true;
}

// 4. 写入文件
bool FileInterface::write_file(const std::string &file_path, const std::string &content, ExecMode mode)
{
  // 步骤1：校验文件存在性、写权限，锁定文件
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 写入文件失败：" << file_path << " 不存在\n";
    return false;
  }

  if (!check_permission(target_fcb.permission, FilePermission::File_WRITE))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 写入文件失败：无写权限\n";
    return false;
  }

  pid_t current_pid = GetCurrentProcessId();
  if (!directory.lock_file(file_path, current_pid))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 写入文件失败：文件被锁定\n";
    return false;
  }

  // 步骤2：计算所需资源（内容长度 + 所需磁盘块数（向上取整））
  size_t content_len = content.size();
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cout << "[INFO] 待写入文件 " << file_path << " 大小：" << content_len << " 字节\n";
  }

  int BLOCK_SIZE_INT = static_cast<int>(BLOCK_SIZE);
  int required_blocks = content_len == 0 ? 1 : (static_cast<int>(content_len) + BLOCK_SIZE_INT - 1) / BLOCK_SIZE_INT;

  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cout << "[INFO] 需分配块数：" << required_blocks << " 块（每块" << BLOCK_SIZE_INT << "字节）\n";
  }

  // 步骤3：获取文件当前物理块列表，判断是否需要扩容
  std::vector<int> existing_blocks = get_file_all_blocks(file_path); // 文件当前占用的物理块列表
  int existing_block_count = static_cast<int>(existing_blocks.size());

  if (required_blocks > existing_block_count)
  {
    int need_more = required_blocks - existing_block_count; // 需新增的磁盘块数
    int last_block = existing_block_count > 0 ? existing_blocks.back() : -1;

    // 循环分配新块，更新FAT表块链
    for (int i = 0; i < need_more; ++i)
    {
      int new_block = fat_table.allocate_free_block();
      if (new_block == -1)
      {
        directory.unlock_file(file_path);
        std::lock_guard<std::mutex> lock(g_mtx);
        std::cerr << "[ERROR] 写入文件失败：磁盘无空闲块\n";
        return false;
      }

      if (last_block != -1)
      {
        fat_table.update_fat_entry(last_block, new_block); // 关联块链
      }
      else
      {
        target_fcb.start_block = new_block; // 文件无块时，更新起始块
      }
      existing_blocks.push_back(new_block);
      last_block = new_block;
    }

    // 标记文件末尾
    if (!existing_blocks.empty())
    {
      fat_table.update_fat_entry(existing_blocks.back(), static_cast<int>(FATEntryType::END));
    }

    {
      std::lock_guard<std::mutex> lock(g_mtx);
      std::cout << "[INFO] 文件 " << file_path << " 最终分配块数：" << existing_blocks.size() << " 块\n";
    }
  }

  // 步骤4：按块写入内容（缓冲区优先）
  size_t block_size_size_t = static_cast<size_t>(BLOCK_SIZE_INT);
  for (int i = 0; i < required_blocks; ++i)
  {
    char write_buf[BLOCK_SIZE] = {0};
    size_t start = static_cast<size_t>(i) * block_size_size_t; // 当前块内容起始位置
    size_t end = (start + block_size_size_t < content_len) ? (start + block_size_size_t) : content_len;
    size_t block_content_len = end - start;

    if (block_content_len > 0)
    {
      memcpy(write_buf, content.c_str() + start, block_content_len);
    }

    int physical_block = existing_blocks[i];
    BufferPage *page = buffer_pool.get_buffer_page(physical_block, file_path, current_pid);
    if (page != nullptr)
    {
      memcpy(page->data, write_buf, BLOCK_SIZE);
      page->status = BufferPageStatus::DIRTY;
      buffer_pool.release_buffer_page(physical_block, true);
    }
    else
    {
      disk.write_block(physical_block, write_buf);
    }

    // 模拟IO延迟（DIRECT_MODE下）
    if (mode == ExecMode::DIRECT_MODE)
    {
      std::this_thread::sleep_for(std::chrono::milliseconds(BLOCK_WRITE_DELAY_MS));
    }
  }

  // 步骤5：缩容处理（释放多余的磁盘块）
  if (existing_block_count > required_blocks)
  {
    for (int i = required_blocks; i < existing_block_count; ++i)
    {
      fat_table.release_file_blocks(existing_blocks[i]);
    }
    fat_table.update_fat_entry(existing_blocks[required_blocks - 1], static_cast<int>(FATEntryType::END));
  }

  // 步骤6：更新FCB + 解锁文件 + 刷入脏页
  target_fcb.total_blocks = required_blocks;
  target_fcb.file_size = static_cast<int>(content_len);
  directory.update_file_fcb(file_path, target_fcb);

  directory.unlock_file(file_path);
  buffer_pool.write_back_all_dirty_pages();

  std::lock_guard<std::mutex> lock(g_mtx);
  std::cout << "[INFO] 写入文件成功：" << file_path << "\n";
  return true;
}

// 5. 读取文件
std::string FileInterface::read_file(const std::string &file_path)
{
  // 步骤1：校验文件存在性和读权限
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 读取文件失败：" << file_path << " 不存在\n";
    return "";
  }

  if (!check_permission(target_fcb.permission, FilePermission::File_READ))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 读取文件失败：无读权限\n";
    return "";
  }

  // 步骤2：获取文件所有物理块
  std::vector<int> physical_blocks = get_file_all_blocks(file_path);

  if (physical_blocks.empty())
  {
    return "";
  }

  // 步骤3：拼接文件内容（按块读取，仅读取有效长度）
  std::string full_content;                                           // 拼接的完整文件内容
  size_t total_valid_len = static_cast<size_t>(target_fcb.file_size); // 文件实际有效长度
  size_t read_len = 0;                                                // 已读取的有效长度

  for (size_t i = 0; i < physical_blocks.size() && read_len < total_valid_len; ++i)
  {
    char block_buf[BLOCK_SIZE] = {0};
    int physical_block = physical_blocks[i];

    // 缓冲区优先读取
    BufferPage *page = buffer_pool.get_buffer_page(physical_block, file_path, GetCurrentProcessId());
    if (page != nullptr)
    {
      memcpy(block_buf, page->data, BLOCK_SIZE);
      buffer_pool.release_buffer_page(physical_block, false);
    }
    else
    {
      disk.read_block(physical_block, block_buf);
    }

    // 计算当前块有效读取长度，避免超出文件总大小
    size_t block_size_st = static_cast<size_t>(BLOCK_SIZE);
    size_t block_valid_len = (block_size_st < (total_valid_len - read_len)) ? block_size_st : (total_valid_len - read_len);
    if (block_valid_len > 0)
    {
      full_content.append(block_buf, block_valid_len);
      read_len += block_valid_len;
    }
  }

  // 步骤4：处理UTF-8多字节字符完整性（避免中文截断）
  size_t len = full_content.size();
  while (len > 0)
  {
    unsigned char c = static_cast<unsigned char>(full_content[len - 1]);
    if (c < 0x80) // 1字节ASCII字符
      break;
    else if ((c & 0xE0) == 0xC0) // 2字节字符
    {
      if (len >= 2)
        break;
      else
        len--;
    }
    else if ((c & 0xF0) == 0xE0) // 3字节字符（如中文）
    {
      if (len >= 3)
        break;
      else
        len--;
    }
    else // 其他不完整字符
    {
      len--;
    }
  }
  full_content.resize(len);

  return full_content;
}

// 6. 删除文件
bool FileInterface::delete_file(const std::string &file_path, pid_t pid)
{
  // 步骤1：校验文件存在性
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 删除文件失败：" << file_path << " 不存在\n";
    return false;
  }

  // 步骤2：检查文件锁定状态（被其他进程锁定则拒绝删除）
  if (target_fcb.is_in_use && target_fcb.holder_pid != pid)
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 删除文件失败：文件被进程" << target_fcb.holder_pid << "锁定\n";
    return false;
  }

  // 当前进程锁定则解锁
  if (target_fcb.is_in_use && target_fcb.holder_pid == pid)
  {
    directory.unlock_file(file_path);
  }

  // 步骤3：从目录移除FCB
  if (!directory.remove_file(file_path))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 删除文件失败：目录移除FCB失败\n";
    return false;
  }

  // 步骤4：释放磁盘块（失败则恢复FCB）
  if (!fat_table.release_file_blocks(target_fcb.start_block))
  {
    directory.add_file(file_path, target_fcb);
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 删除文件失败：FAT表释放块失败\n";
    return false;
  }

  // 步骤5：目录持久化
  directory.write_dir_to_disk();

  std::lock_guard<std::mutex> lock(g_mtx);
  std::cout << "[INFO] 删除文件成功：" << file_path << "\n";
  return true;
}

// 7. 获取文件所有物理块
std::vector<int> FileInterface::get_file_all_blocks(const std::string &file_path)
{
  std::vector<int> block_list; // 存储文件所有物理块的列表

  // 步骤1：校验文件存在性
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 获取文件块失败：" << file_path << " 不存在\n";
    return block_list;
  }

  // 步骤2：检查起始块有效性
  int start_block = target_fcb.start_block;

  if (start_block == -1 || start_block == (int)FATEntryType::FREE)
  {
    return block_list;
  }

  // 步骤3：遍历FAT表，获取所有物理块（块链）
  int current_block = start_block;
  while (true)
  {
    block_list.push_back(current_block);
    int next_block = fat_table.get_next_block(current_block);
    if (next_block == (int)FATEntryType::END || next_block == (int)FATEntryType::FREE)
    {
      break;
    }
    current_block = next_block;
  }

  return block_list;
}

// 8. 截断文件
bool FileInterface::truncate_file(const std::string &file_path, int max_logical_block)
{
  // 步骤1：校验文件存在性
  FCB target_fcb;
  if (!directory.query_file(file_path, target_fcb))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 截断文件失败：" << file_path << " 不存在\n";
    return false;
  }

  // 步骤2：校验逻辑块号范围
  std::vector<int> all_blocks = get_file_all_blocks(file_path);
  if (max_logical_block >= all_blocks.size())
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 截断文件失败：逻辑块号" << max_logical_block << "超出范围\n";
    return false;
  }

  // 步骤3：锁定文件
  pid_t current_pid = GetCurrentProcessId();
  if (!directory.lock_file(file_path, current_pid))
  {
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 截断文件失败：文件被锁定\n";
    return false;
  }

  // 步骤4：释放多余的磁盘块
  bool release_success = true;
  for (int i = max_logical_block + 1; i < all_blocks.size(); ++i)
  {
    if (!fat_table.release_file_blocks(all_blocks[i]))
    {
      release_success = false;
      break;
    }
  }

  if (!release_success)
  {
    directory.unlock_file(file_path);
    std::lock_guard<std::mutex> lock(g_mtx);
    std::cerr << "[ERROR] 截断文件失败：释放后续块失败\n";
    return false;
  }

  // 步骤5：更新FAT表（标记新的文件末尾）+ 更新FCB + 目录持久化
  int last_block = all_blocks[max_logical_block];
  fat_table.update_fat_entry(last_block, (int)FATEntryType::END);

  target_fcb.total_blocks = max_logical_block + 1;
  directory.add_file(file_path, target_fcb);
  directory.unlock_file(file_path);
  directory.write_dir_to_disk();

  std::lock_guard<std::mutex> lock(g_mtx);
  std::cout << "[INFO] 截断文件成功：" << file_path << " 保留至块" << max_logical_block << "\n";
  return true;
}

// 目录操作相关，获取目录模块引用
Directory &FileInterface::get_directory()
{
  return directory;
}

// 功能：创建目录，封装directory模块的创建逻辑
bool FileInterface::create_directory(const std::string &dir_path)
{
  bool res = directory.create_directory(dir_path);
  std::lock_guard<std::mutex> lock(g_mtx);
  if (res)
    std::cout << "[INFO] 创建目录成功：" << dir_path << "\n";
  else
    std::cerr << "[ERROR] 创建目录失败：路径已存在\n";
  return res;
}

// 功能：删除目录，封装directory模块的删除逻辑（支持强制删除非空目录）
bool FileInterface::delete_directory(const std::string &dir_path, bool force)
{
  bool res = directory.delete_directory(dir_path, force);
  std::lock_guard<std::mutex> lock(g_mtx);
  if (res)
    std::cout << "[INFO] 删除目录成功：" << dir_path << "\n";
  else
    std::cerr << "[ERROR] 删除目录失败：非空/不存在\n";
  return res;
}

// 功能：切换工作目录，封装directory模块的切换逻辑
bool FileInterface::change_directory(const std::string &dir_path)
{
  bool res = directory.change_directory(dir_path);
  std::lock_guard<std::mutex> lock(g_mtx);
  if (res)
    std::cout << "[INFO] 切换目录成功：" << directory.get_current_work_dir_path() << "\n"; // 精简提示
  else
    std::cerr << "[ERROR] 切换目录失败：路径不存在\n";
  return res;
}

// 功能：切换到上级目录（封装change_directory逻辑）
bool FileInterface::cd_back()
{
  return change_directory("..");
}

std::string FileInterface::query_directory(const std::string &dir_path)
{
  std::string content = directory.query_directory(dir_path);
  return content;
}

std::string FileInterface::get_current_work_dir()
{
  return directory.get_current_work_dir_path();
}

std::string FileInterface::get_parent_dir_path()
{
  return directory.get_parent_dir_path();
}

bool FileInterface::is_in_root_dir()
{
  return directory.is_current_dir_root();
}

bool FileInterface::is_dir_exist(const std::string &dir_path)
{
  return directory.is_directory_exist(dir_path);
}

bool FileInterface::is_file_exist(const std::string &file_path)
{
  FCB temp_fcb;
  return directory.query_file(file_path, temp_fcb);
}

std::string FileInterface::get_parent_dir(const std::string &path)
{
  if (path.empty() || path == "/")
  {
    return "/";
  }

  std::string processed_path = path;
  while (!processed_path.empty() && (processed_path.back() == '/' || processed_path.back() == '\\'))
  {
    processed_path.pop_back();
  }

  size_t last_sep_pos = processed_path.find_last_of("/\\");
  if (last_sep_pos == std::string::npos)
  {
    return ".";
  }
  else if (last_sep_pos == 0)
  {
    return "/";
  }

  return processed_path.substr(0, last_sep_pos);
}