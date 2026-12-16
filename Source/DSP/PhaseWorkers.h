#pragma once
// Adapted from NAM On Steroids' fixed phase-lane barrier. All workers are
// constructed off the audio thread; only one block is in flight per pool.
#include <algorithm>
#include <atomic>
#include <exception>
#include <thread>
#include <type_traits>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <avrt.h>
#pragma comment(lib, "Avrt.lib")
#elif defined(__APPLE__)
#include <pthread.h>
#include <sys/sysctl.h>
#if __has_include(<pthread/qos.h>)
#include <pthread/qos.h>
#endif
#endif

namespace namparametric::dsp {
class PhaseWorkers {
 public:
  static int AutoCount(int phases) {
    int cores = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
#if defined(__APPLE__)
    int physical = 0;
    size_t size = sizeof(physical);
    if (sysctlbyname("hw.perflevel0.physicalcpu", &physical, &size, nullptr, 0) == 0 && physical > 0)
      cores = physical;
    else if (sysctlbyname("hw.physicalcpu", &physical, &size, nullptr, 0) == 0 && physical > 0)
      cores = physical;
#endif
    return std::clamp(cores > 4 ? cores - 4 : cores, 1, std::min(phases, 32));
  }
  explicit PhaseWorkers(int lanes) : mErrors(static_cast<size_t>(lanes)) {
    mThreads.reserve(static_cast<size_t>(lanes - 1));
    try {
      for (int i = 1; i < lanes; ++i)
        mThreads.emplace_back([this, i] { Worker(i); });
    } catch (...) { Stop(); throw; }
  }
  ~PhaseWorkers() { Stop(); }
  PhaseWorkers(const PhaseWorkers&) = delete;
  PhaseWorkers& operator=(const PhaseWorkers&) = delete;
  int Lanes() const noexcept { return static_cast<int>(mThreads.size()) + 1; }

  template<class Fn> void Run(Fn&& job) {
    // All workers observe the new generation before reading the stack job.
    // Atomic wait avoids the lost-wakeup race of an unlocked CV notification.
    for (auto& error : mErrors) error = nullptr;
    mContext = &job;
    mInvoke = [](void* context, int lane) { (*static_cast<std::remove_reference_t<Fn>*>(context))(lane); };
    mDone.store(0, std::memory_order_relaxed);
    mGeneration.fetch_add(1, std::memory_order_release);
    mGeneration.notify_all();
    Invoke(0);
    const int count = Lanes() - 1;
    for (int n = mDone.load(std::memory_order_acquire); n < count;
         n = mDone.load(std::memory_order_acquire))
      mDone.wait(n, std::memory_order_acquire);
    for (auto& error : mErrors)
      if (error) std::rethrow_exception(error);
  }
 private:
  void Invoke(int lane) noexcept {
    try { mInvoke(mContext, lane); }
    catch (...) { mErrors[static_cast<size_t>(lane)] = std::current_exception(); }
  }
  void Worker(int lane) noexcept {
#if defined(_WIN32)
    DWORD index = 0;
    HANDLE mmcss = AvSetMmThreadCharacteristicsA("Pro Audio", &index);
    if (mmcss) AvSetMmThreadPriority(mmcss, AVRT_PRIORITY_HIGH);
#elif defined(__APPLE__) && __has_include(<pthread/qos.h>)
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    unsigned seen = 0;
    while (!mStop.load(std::memory_order_acquire)) {
      mGeneration.wait(seen, std::memory_order_acquire);
      seen = mGeneration.load(std::memory_order_acquire);
      if (mStop.load(std::memory_order_acquire)) break;
      Invoke(lane);
      mDone.fetch_add(1, std::memory_order_acq_rel);
      mDone.notify_one();
    }
#if defined(_WIN32)
    if (mmcss) AvRevertMmThreadCharacteristics(mmcss);
#endif
  }
  void Stop() noexcept {
    mStop.store(true, std::memory_order_release);
    mGeneration.fetch_add(1, std::memory_order_release);
    mGeneration.notify_all();
    for (auto& worker : mThreads) if (worker.joinable()) worker.join();
  }
  std::vector<std::thread> mThreads;
  std::vector<std::exception_ptr> mErrors;
  std::atomic<bool> mStop{false};
  std::atomic<unsigned> mGeneration{0};
  std::atomic<int> mDone{0};
  void* mContext = nullptr;
  void (*mInvoke)(void*, int) = nullptr;
};
} // namespace namparametric::dsp
