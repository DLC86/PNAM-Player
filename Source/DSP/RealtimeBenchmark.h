#pragma once
#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>
#include <cmath>

namespace namparametric::diagnostics {
// One audio writer, one message-thread controller. Storage allocated only at
// construction; no locks, allocation, sorting or UI access in the callback.
class RealtimeBenchmark {
public:
  using Clock=std::chrono::steady_clock;
  enum State { Idle, Requested, Recording, StopRequested, Finished };
  struct Sample { uint64_t callback=0,model=0,engine=0,deadline=0; int frames=0; };
  static constexpr size_t capacity=262144;
  static_assert(std::atomic<unsigned>::is_always_lock_free);
  static_assert(std::atomic<State>::is_always_lock_free);
  RealtimeBenchmark():samples(capacity){}
  bool Start() noexcept {
    auto s=state.load();
    if(s!=Idle&&s!=Finished)return false;
    count.store(0,std::memory_order_relaxed);
    return state.compare_exchange_strong(s,Requested);
  }
  void Stop() noexcept {
    auto s=state.load();
    while(s==Recording||s==Requested) {
      if(state.compare_exchange_weak(s,s==Requested?Finished:StopRequested))return;
    }
  }
  void FinishOnAudio() noexcept {
    auto s=state.load();
    while(s==Recording||s==StopRequested||s==Requested) {
      if(state.compare_exchange_weak(s,Finished))return;
    }
  }
  bool Begin() noexcept {
    auto s=state.load(std::memory_order_acquire);
    if(s==Requested) {
      count.store(0,std::memory_order_relaxed);
      if(!state.compare_exchange_strong(s,Recording))return false;
      return true;
    }
    if(s==StopRequested){FinishOnAudio();return false;}
    return s==Recording;
  }
  void Add(Sample v) noexcept {
    if(state.load()!=Recording){FinishOnAudio();return;}
    const auto i=count.load(std::memory_order_relaxed);
    samples[i]=v;
    count.store(i+1,std::memory_order_release);
    if(i+1==capacity)FinishOnAudio();
  }
  State GetState() const noexcept {return state.load();}
  unsigned Count() const noexcept {return count.load(std::memory_order_acquire);}
  // UI only, after Finished. Start must not be concurrent with Snapshot.
  std::vector<Sample> Snapshot() const {
    if(GetState()!=Finished)return {};
    return {samples.begin(),samples.begin()+Count()};
  }
  static uint64_t Ns(Clock::time_point a,Clock::time_point b) noexcept {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(b-a).count());
  }
  struct Scope {
    RealtimeBenchmark& owner;
    bool enabled;
    Clock::time_point start{};
    Sample sample{};
    Scope(RealtimeBenchmark& o,int frames,double rate):owner(o),enabled(o.Begin()){
      if(enabled){start=Clock::now();sample.frames=frames;
        sample.deadline=rate>0?static_cast<uint64_t>(1e9*frames/rate):0;}
    }
    ~Scope(){if(enabled){sample.callback=Ns(start,Clock::now());owner.Add(sample);}}
  };
  struct Stats {double mean=0,p99=0,p999=0,p9999=0,max=0;};
  static Stats Summarize(std::vector<uint64_t> v){
    if(v.empty())return {};
    long double sum=0;for(auto n:v)sum+=n;
    std::sort(v.begin(),v.end());
    auto q=[&](double p){return v[static_cast<size_t>(std::ceil(p*v.size()))-1]/1000.;};
    return {double(sum/v.size())/1000.,q(.99),q(.999),q(.9999),v.back()/1000.};
  }
private:
  std::vector<Sample> samples;
  std::atomic<State> state{Idle};
  std::atomic<unsigned> count{0};
};
}
