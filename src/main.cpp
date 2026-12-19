#include <warp/log/log.h>

#include "config-reader/config-reader.h"
#include "remote-scan.h"
#include "version.h"

#include <chrono>
#include <csignal>
#include <thread>

namespace
{
   volatile std::sig_atomic_t shutdownRequested = 0;
}

static void signal_handler(int signal_num)
{
   if (signal_num == SIGINT || signal_num == SIGTERM)
   {
      shutdownRequested = 1;
   }
}

static void init_logging(const std::shared_ptr<remote_scan::ConfigReader>& configReader)
{
   if (const auto* logPath = std::getenv("LOG_PATH");
       logPath)
   {
      warp::log::InitFileLogging(logPath, "remote-scan.log");
   }

   // Initialize Apprise logging if configured
   const auto& appriseConfig = configReader->GetAppriseLogging();
   if (appriseConfig.enabled)
   {
      warp::AppriseLoggingConfig warpAppriseConfig{
         .url = appriseConfig.url,
         .key = appriseConfig.key,
         .message_title = appriseConfig.title};
      warp::log::InitApprise(warpAppriseConfig);
   }

   const auto& gotifyConfig = configReader->GetGotifyLogging();
   if (gotifyConfig.enabled)
   {
      warp::GotifyLoggingConfig warpGotifyConfig{
         .url = gotifyConfig.url,
         .key = gotifyConfig.key,
         .message_title = gotifyConfig.title,
         .priority = gotifyConfig.priority};
      warp::log::InitGotify(warpGotifyConfig);
   }
}

int main()
{
   std::signal(SIGINT, signal_handler);
   std::signal(SIGTERM, signal_handler);

   auto configReader{std::make_shared<remote_scan::ConfigReader>()};
   if (configReader->IsConfigValid())
   {
      // Initialize the logging system
      init_logging(configReader);
   }
   else
   {
      // If not valid exit logging the error.
      // This file is required for this application to run
      warp::log::Critical("Config file not valid shutting down");
      return 1;
   }

   warp::log::Info("Remote Scan {} Starting", remote_scan::REMOTE_SCAN_VERSION);

   remote_scan::RemoteScan remoteScan(configReader);
   std::jthread runThread([&remoteScan] { remoteScan.Run(); });

   const auto startupState = remoteScan.WaitForStartup();
   if (startupState != remote_scan::LifecycleState::Ready)
   {
      if (runThread.joinable())
      {
         runThread.join();
      }
      return 1;
   }

   while (!shutdownRequested &&
          remoteScan.GetLifecycleState() == remote_scan::LifecycleState::Ready)
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
   }

   if (shutdownRequested &&
       remoteScan.GetLifecycleState() == remote_scan::LifecycleState::Ready)
   {
      remoteScan.RequestShutdown();
   }

   if (runThread.joinable())
   {
      runThread.join();
   }

   return remoteScan.GetLifecycleState() == remote_scan::LifecycleState::Completed ? 0 : 1;
}
