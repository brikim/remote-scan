#pragma once

#include <warp/scheduler/cron-scheduler.h>

#include "config-reader/config-reader-types.h"
#include "monitor.h"
#include "scan.h"

#include <condition_variable>
#include <memory>
#include <mutex>
#include <vector>

namespace remote_scan
{
   class ConfigReader;

   enum class LifecycleState
   {
      Starting,
      Ready,
      Failed,
      Completed
   };

   class RemoteScan
   {
   public:
      explicit RemoteScan(std::shared_ptr<ConfigReader> configReader);
      virtual ~RemoteScan() = default;

      // Rule of Five: Manage thread/mutex resources safely
      RemoteScan(const RemoteScan&) = delete;
      RemoteScan& operator=(const RemoteScan&) = delete;

      void Run();
      void RequestShutdown();
      LifecycleState WaitForStartup();
      LifecycleState GetLifecycleState() const;

   private:
      void AddTasksToScheduler();
      void SetupScans();
      void CleanupShutdown();
      void MarkReady();
      void MarkFailed();
      void MarkCompleted();

      warp::CronScheduler cronScheduler_;
      Monitor monitor_;
      RemoteScanConfig scanConfig_;

      std::vector<std::unique_ptr<Scan>> scans_;

      std::stop_source stopSource_;
      mutable std::mutex lifecycleMutex_;
      std::condition_variable lifecycleCv_;
      LifecycleState lifecycleState_{LifecycleState::Starting};
   };
} // namespace remote_scan
