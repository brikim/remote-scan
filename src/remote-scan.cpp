#include "remote-scan.h"

#include <warp/log/log-utils.h>
#include <warp/log/log.h>

#include "config-reader/config-reader.h"
#include "types.h"

#include <condition_variable>
#include <mutex>

namespace remote_scan
{
   RemoteScan::RemoteScan(std::shared_ptr<ConfigReader> configReader)
      : monitor_(configReader)
      , scanConfig_(configReader->GetRemoteScanConfig())
   {
      if (scanConfig_.dryRun)
      {
         warp::log::Info("[DRY RUN MODE] Remote Scan will not notify media servers of changes");
      }
   }

   void RemoteScan::SetupScans()
   {
      for (const auto& scan : scanConfig_.scans)
      {
         scans_.emplace_back(std::make_unique<Scan>(scan, [this](const FileMonitorData& data) { monitor_.Process(data); }));
      }
   }

   void RemoteScan::AddTasksToScheduler()
   {
      std::vector<warp::Task> apiTasks;
      monitor_.GetTasks(apiTasks);
      for (const auto& task : apiTasks)
      {
         cronScheduler_.Add(task);
      }
   }

   void RemoteScan::CleanupShutdown()
   {
      cronScheduler_.Shutdown();

      warp::log::Info("Removing directory watches");
      for (auto& scan : scans_)
      {
         scan->Shutdown();
      }

      monitor_.Shutdown();
   }

   void RemoteScan::Run()
   {
      try
      {
         AddTasksToScheduler();

         if (!cronScheduler_.Start())
         {
            warp::log::Critical("No enabled services");
            MarkFailed();
            return;
         }

         SetupScans();
         monitor_.Run();
         MarkReady();

         std::mutex m;
         std::unique_lock lk(m);
         std::condition_variable_any shutdownCv;
         shutdownCv.wait(lk, stopSource_.get_token(), [] { return false; });

         CleanupShutdown();

         warp::log::Info("Run has completed");
         MarkCompleted();
      }
      catch (const std::exception& ex)
      {
         warp::log::Critical("Remote Scan failed: {}", ex.what());
         try
         {
            CleanupShutdown();
         }
         catch (const std::exception& cleanupEx)
         {
            warp::log::Critical("Remote Scan cleanup failed: {}", cleanupEx.what());
         }
         MarkFailed();
      }
      catch (...)
      {
         warp::log::Critical("Remote Scan failed with an unknown exception");
         try
         {
            CleanupShutdown();
         }
         catch (...)
         {
            warp::log::Critical("Remote Scan cleanup failed with an unknown exception");
         }
         MarkFailed();
      }
   }

   void RemoteScan::RequestShutdown()
   {
      warp::log::Info("Shutdown request received");
      stopSource_.request_stop();
   }

   LifecycleState RemoteScan::WaitForStartup()
   {
      std::unique_lock lock(lifecycleMutex_);
      lifecycleCv_.wait(lock, [this] {
         return lifecycleState_ != LifecycleState::Starting;
      });
      return lifecycleState_;
   }

   LifecycleState RemoteScan::GetLifecycleState() const
   {
      std::lock_guard lock(lifecycleMutex_);
      return lifecycleState_;
   }

   void RemoteScan::MarkReady()
   {
      {
         std::lock_guard lock(lifecycleMutex_);
         lifecycleState_ = LifecycleState::Ready;
      }
      lifecycleCv_.notify_all();
   }

   void RemoteScan::MarkFailed()
   {
      {
         std::lock_guard lock(lifecycleMutex_);
         lifecycleState_ = LifecycleState::Failed;
      }
      lifecycleCv_.notify_all();
   }

   void RemoteScan::MarkCompleted()
   {
      {
         std::lock_guard lock(lifecycleMutex_);
         lifecycleState_ = LifecycleState::Completed;
      }
      lifecycleCv_.notify_all();
   }
} // namespace remote_scan
