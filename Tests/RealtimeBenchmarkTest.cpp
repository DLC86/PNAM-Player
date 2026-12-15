#include "../Source/DSP/RealtimeBenchmark.h"
#include <iostream>
#include <stdexcept>
using B=namparametric::diagnostics::RealtimeBenchmark;
void require(bool b){if(!b)throw std::runtime_error("benchmark state/percentile regression");}
int main() try {
  B b;
  require(b.Start()); b.Stop();require(b.GetState()==B::Finished&&b.Count()==0);
  require(b.Start());require(b.Begin());require(b.GetState()==B::Recording);
  b.Add({5000,3000,4000,4000,64});b.Add({10000,5000,8000,4000,64});
  b.Stop();require(!b.Begin());require(b.GetState()==B::Finished);
  auto rows=b.Snapshot();require(rows.size()==2&&rows[1].callback==10000);
  auto s=B::Summarize({5000,10000});require(s.mean==7.5&&s.p99==10&&s.p9999==10);
  require(b.Start());require(b.Begin());for(size_t i=0;i<B::capacity;i++)b.Add({});
  require(b.GetState()==B::Finished&&b.Count()==B::capacity);
  require(b.Start());b.FinishOnAudio();require(b.GetState()==B::Finished&&b.Count()==0);
  std::cout<<"Realtime benchmark lifecycle, bounded storage and percentiles passed\n";
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
