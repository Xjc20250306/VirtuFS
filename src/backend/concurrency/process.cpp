#include "process.hpp"
#include "ipc.hpp"
#include "../fs_core/file_interface.hpp"
#include "../../common/common.hpp"
#include <iostream>
#include <thread>
#include <chrono>
#include <stdexcept>
#include <algorithm>
#include <sstream>
#include <mutex>
#include "../storage/fat_table.hpp"

using json = nlohmann::json;
using namespace std;

mutex g_mtx;

// 构造/析构
ProcessManager::ProcessManager(FileInterface &file_if, MessageQueue &msg_queue)
    : file_interface(file_if), msg_queue(msg_queue),
      scheduler_running(false), time_slice_ms(100) {}

ProcessManager::~ProcessManager()
{
  stop_all_processes();
}

// 设置时间片
void ProcessManager::set_time_slice(int ms)
{
  lock_guard<mutex> lock(g_mtx);
  if (ms > 0)
  {
    time_slice_ms = ms;
  }
}

// 计算操作所需时间片数（核心：按操作类型+块数计算）
int ProcessManager::calculate_time_slices(CommandType cmd_type, const nlohmann::json &args)
{
  switch (cmd_type)
  {
  case CommandType::DIR_MKDIR:
  case CommandType::DIR_RMDIR:
  case CommandType::FILE_RM:
    return 1; // 普通操作：1个时间片
  case CommandType::FILE_TOUCH:
    return 1; // 创建文件：1个时间片
  case CommandType::FILE_WRITE:
  {
    // 写入文件：按块数算时间片（1块=1个时间片）
    if (!args.contains("content"))
      return 1;
    string content = args["content"];
    int BLOCK_SIZE_INT = static_cast<int>(BLOCK_SIZE);
    int required_blocks = content.empty() ? 1 : (content.size() + BLOCK_SIZE_INT - 1) / BLOCK_SIZE_INT;
    return required_blocks; // 块数=时间片数
  }
  default:
    return 1;
  }
}

// 创建进程（修正时间片计算）
pid_t ProcessManager::create_process(CommandType cmd_type, const string &args_json)
{
  lock_guard<mutex> lock(g_mtx);

  static pid_t next_pid = 1;
  pid_t new_pid = next_pid++;

  // 解析参数计算时间片
  json args;
  int total_time_slices = 1;
  try
  {
    if (!args_json.empty() && args_json != "{}")
    {
      args = json::parse(args_json);
    }
    total_time_slices = calculate_time_slices(cmd_type, args);
  }
  catch (...)
  {
    total_time_slices = 1;
  }

  // 初始化进程状态
  process_running.emplace(new_pid, false);
  process_completed.emplace(new_pid, false);
  process_args[new_pid] = make_pair(cmd_type, args_json);

  // 初始化上下文
  process_context[new_pid] = {
      ProcessStage::STAGE_INIT,
      args.dump(),
      0,                 // 已用时间片：0
      total_time_slices, // 总时间片
      false              // 未完成
  };

  ready_queue.push(new_pid);

  cout << "✅ 进程创建成功，PID：" << new_pid
       << "（已加入就绪队列，总需" << total_time_slices << "个时间片）" << endl;

  return new_pid;
}

// 启动调度器
void ProcessManager::start_scheduler()
{
  lock_guard<mutex> lock(g_mtx);
  if (scheduler_running)
  {
    cout << "⚠️  调度器已在运行中！" << endl;
    return;
  }

  scheduler_running = true;
  cout << "🚀 时间片轮转调度器已初始化（时间片：" << time_slice_ms << "ms）" << endl;
  cout << "💡 提示：创建进程后执行 run_scheduler 开始调度执行" << endl;
}

// 运行调度器（简化）
void ProcessManager::run_scheduler()
{
  {
    lock_guard<mutex> lock(g_mtx);
    if (!scheduler_running)
    {
      cout << "❌ 调度器未初始化！请先执行 start_scheduler" << endl;
      return;
    }
    if (ready_queue.empty())
    {
      cout << "⚠️  初始就绪队列为空，等待进程加入..." << endl;
    }
  }

  cout << "▶️  启动时间片轮转调度执行（1时间片=100ms）...\n";

  thread scheduler_thread([this]()
                          {
    while (true)
    {
      pid_t current_pid = -1;
      unique_lock<mutex> lock(g_mtx);

      cv.wait(lock, [this]() {
        return !scheduler_running || !ready_queue.empty();
      });

      if (!scheduler_running && ready_queue.empty())
      {
        bool has_running = false;
        for (auto& [pid, running] : process_running) {
          if (running.load()) {
            has_running = true;
            break;
          }
        }
        if (!has_running) {
          lock.unlock();
          break;
        }
      }

      if (!scheduler_running) {
        lock.unlock();
        break;
      }

      if (ready_queue.empty()) {
        lock.unlock();
        continue;
      }

      current_pid = ready_queue.front();
      ready_queue.pop();
      process_running[current_pid].store(true);
      lock.unlock();

      // 执行1个时间片
      if (current_pid != -1)
      {
        try
        {
          execute_process_slice(current_pid);
        }
        catch (const exception& e)
        {
          nlohmann::json result_json;
          result_json["success"] = false;
          result_json["msg"] = "进程执行异常：" + string(e.what());
          send_process_result(current_pid, result_json.dump());
          
          lock_guard<mutex> lock_err(g_mtx);
          process_running[current_pid].store(false);
          process_completed[current_pid].store(true);
          process_context.erase(current_pid);
        }

        lock_guard<mutex> lock_fin(g_mtx);
        process_running[current_pid].store(false);
        cv.notify_one();
      }

      // 模拟上下文切换（无sleep，仅打印）
      cout << "[调度] 上下文切换完成，等待下一个进程..." << endl;
    }

    cout << "⏹️  调度执行完成\n"; });

  scheduler_thread.detach();
}

// 停止调度
void ProcessManager::stop_scheduling()
{
  lock_guard<mutex> lock(g_mtx);
  scheduler_running = false;
  cv.notify_one();
  cout << "🛑 调度执行已停止\n";
}

void ProcessManager::stop_all_processes()
{
  lock_guard<mutex> lock(g_mtx);
  scheduler_running = false;
  cv.notify_one();

  while (!ready_queue.empty())
    ready_queue.pop();
  process_running.clear();
  process_completed.clear();
  process_args.clear();
  process_context.clear();

  cout << "🔌 所有进程已终止，就绪队列已清空\n";
}

// 状态查询
unordered_map<pid_t, atomic<bool>> &ProcessManager::get_process_running()
{
  return process_running;
}

unordered_map<pid_t, atomic<bool>> &ProcessManager::get_process_completed()
{
  return process_completed;
}

vector<pid_t> ProcessManager::get_ready_queue()
{
  lock_guard<mutex> lock(g_mtx);
  vector<pid_t> res;
  queue<pid_t> temp = ready_queue;
  while (!temp.empty())
  {
    res.push_back(temp.front());
    temp.pop();
  }
  return res;
}

// 执行单个时间片（核心：修复操作执行逻辑）
void ProcessManager::execute_process_slice(pid_t pid)
{
  cout << "\n📌 开始执行进程 PID：" << pid << "（时间片：" << time_slice_ms << "ms）" << endl;
  nlohmann::json result_json;

  if (process_context.find(pid) == process_context.end())
  {
    throw runtime_error("进程" + to_string(pid) + "无执行上下文");
  }
  ProcessContext &ctx = process_context[pid];
  auto [cmd_type, args_json] = process_args[pid];
  json args;
  bool success = false;
  string result_msg;

  // 初始化阶段
  if (ctx.current_stage == ProcessStage::STAGE_INIT)
  {
    try
    {
      if (!args_json.empty() && args_json != "{}")
      {
        args = json::parse(args_json);
      }
    }
    catch (const json::parse_error &e)
    {
      result_msg = "参数解析失败：" + string(e.what());
      goto PROCESS_FAILED;
    }
    ctx.temp_data = args_json;
    ctx.current_stage = ProcessStage::STAGE_EXECUTE;
  }
  else
  {
    args = json::parse(ctx.temp_data);
  }

  // 执行核心操作（真正调用接口，写入磁盘）
  if (ctx.current_stage == ProcessStage::STAGE_EXECUTE)
  {
    ctx.time_slice_used += 1; // 消耗1个时间片
    cout << "[时间片] 进程" << pid << "已用：" << ctx.time_slice_used << "/" << ctx.total_time_slices << endl;

    // 按命令类型执行实际操作
    switch (cmd_type)
    {
    case CommandType::DIR_MKDIR:
    {
      string path = args["path"];
      success = file_interface.create_directory(path); // 真正创建目录
      // 持久化目录到磁盘
      file_interface.get_directory().write_dir_to_disk();
      result_msg = success ? "创建目录成功：" + path : "创建目录失败：" + path;
      // simulate_delay_print("创建目录" + path, 3); // 循环打印3次模拟延时
      break;
    }
    case CommandType::FILE_TOUCH:
    {
      string path = args["path"];
      success = file_interface.create_file(path, static_cast<FilePermission>(7), ""); // 真正创建文件
      file_interface.get_directory().write_dir_to_disk();
      result_msg = success ? "创建文件成功：" + path : "创建文件失败：" + path;
      // simulate_delay_print("创建文件" + path, 3);
      break;
    }
    case CommandType::FILE_WRITE:
    {
      string path = args["path"];
      string content = args["content"];
      // 按块打印（1块=1个时间片）
      int BLOCK_SIZE_INT = static_cast<int>(BLOCK_SIZE);
      int current_block = ctx.time_slice_used - 1; // 从0开始
      // simulate_delay_print("写入文件" + path + "（块" + to_string(current_block) + "）", 2);

      // 所有时间片用完后，真正写入文件
      if (ctx.time_slice_used >= ctx.total_time_slices)
      {
        success = file_interface.write_file(path, content, ExecMode::PROCESS_MODE);
        result_msg = success ? "写入文件成功：" + path : "写入文件失败：" + path;
      }
      break;
    }
    default:
      result_msg = "不支持的命令类型：" + to_string(static_cast<int>(cmd_type));
      success = false;
      break;
    }

    // 判断是否完成
    if (ctx.time_slice_used >= ctx.total_time_slices)
    {
      ctx.current_stage = ProcessStage::STAGE_FINISH;
    }
    else
    {
      // 未完成，放回就绪队列
      lock_guard<mutex> lock(g_mtx);
      ready_queue.push(pid);
      cout << "[调度] 进程" << pid << "未完成（剩余" << (ctx.total_time_slices - ctx.time_slice_used) << "个时间片），放回队列\n";
      return;
    }
  }

  // 执行完成
  if (ctx.current_stage == ProcessStage::STAGE_FINISH)
  {
    goto PROCESS_SUCCEEDED;
  }

// 成功逻辑
PROCESS_SUCCEEDED:
{
  lock_guard<mutex> lock(g_mtx);
  process_completed[pid].store(true);
  process_context.erase(pid);
}
  result_json["success"] = true;
  result_json["msg"] = result_msg + "（总耗时：" + to_string(ctx.total_time_slices * time_slice_ms) + "ms）";
  result_json["pid"] = pid;
  send_process_result(pid, result_json.dump());
  cout << "✅ 进程 PID：" << pid << " 执行完成\n";
  return;

  // 3. PROCESS_FAILED标签：同样直接使用已定义的result_json
PROCESS_FAILED:
{
  lock_guard<mutex> lock(g_mtx);
  process_completed[pid].store(true);
  process_context.erase(pid);
}
  result_json["success"] = false;
  result_json["msg"] = result_msg;
  result_json["pid"] = pid;
  send_process_result(pid, result_json.dump());
  cout << "❌ 进程 PID：" << pid << " 执行失败：" << result_msg << endl;
  return;
}

// 发送结果
void ProcessManager::send_process_result(pid_t pid, const string &result)
{
  Message msg;
  msg.sender_pid = pid;
  msg.receiver_pid = 0;
  msg.type = MessageType::RES_RESULT;
  msg.content = result;

  try
  {
    msg_queue.send_message(msg);
  }
  catch (const exception &e)
  {
    cerr << "❌ 进程 " << pid << " 结果发送失败：" << e.what() << endl;
  }
}