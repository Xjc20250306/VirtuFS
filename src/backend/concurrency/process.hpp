#ifndef PROCESS_HPP
#define PROCESS_HPP

#include "../../common/common.hpp"
#include <unordered_map>
#include <atomic>
#include <queue>
#include <mutex>
#include <string>
#include <condition_variable>
#include <chrono>
#include "json.hpp"
using namespace nlohmann;

// 前置声明
class FileInterface;
class MessageQueue;

// 进程执行阶段枚举
enum class ProcessStage
{
  STAGE_INIT,    // 初始化（解析参数）
  STAGE_EXECUTE, // 执行核心操作（简化：合并所有阶段）
  STAGE_FINISH   // 执行完成
};

// 进程执行上下文（简化）
struct ProcessContext
{
  ProcessStage current_stage; // 当前执行阶段
  std::string temp_data;      // 临时数据（路径、内容等）
  int time_slice_used;        // 已使用时间片数
  int total_time_slices;      // 总需时间片数
  bool is_completed;          // 进程是否完成
};

// 进程管理器类
class ProcessManager
{
public:
  ProcessManager(FileInterface &file_if, MessageQueue &msg_queue);
  ~ProcessManager();

  void start_scheduler();
  void run_scheduler();
  void stop_scheduling();
  void stop_all_processes();

  pid_t create_process(CommandType cmd_type, const std::string &args_json);

  void set_time_slice(int ms);

  std::unordered_map<pid_t, std::atomic<bool>> &get_process_running();
  std::unordered_map<pid_t, std::atomic<bool>> &get_process_completed();
  std::vector<pid_t> get_ready_queue();

private:
  FileInterface &file_interface;
  MessageQueue &msg_queue;
  std::condition_variable cv;

  bool scheduler_running;
  int time_slice_ms;

  std::unordered_map<pid_t, std::atomic<bool>> process_running;
  std::unordered_map<pid_t, std::atomic<bool>> process_completed;
  std::unordered_map<pid_t, std::pair<CommandType, std::string>> process_args;
  std::queue<pid_t> ready_queue;
  std::unordered_map<pid_t, ProcessContext> process_context;

  void execute_process_slice(pid_t pid);
  void send_process_result(pid_t pid, const std::string &result);
  int calculate_time_slices(CommandType cmd_type, const nlohmann::json &args);
  // void simulate_delay_print(const std::string &msg, int count); // 新增：循环打印模拟延时
};

extern std::mutex g_mtx;

#endif // PROCESS_HPP