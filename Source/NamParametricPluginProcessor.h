#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "DSP/IrEngine.h"
#include "DSP/NamModelEngine.h"
#include "DSP/RealtimeBenchmark.h"

class NamParametricPluginAudioProcessor final : public juce::AudioProcessor, private juce::Timer {
 public:
  struct ParamIDs {
    static constexpr const char* inputGainDb = "inputGainDb";
    static constexpr const char* outputGainDb = "outputGainDb";
    static constexpr const char* irEnabled = "irEnabled";
    static constexpr const char* calibrateInput = "calibrateInput";
    static constexpr const char* inputCalibration = "inputCalibration";
    static constexpr const char* outputMode = "outputMode";
    static constexpr const char* stereo = "stereo";
    static constexpr const char* dcBlocker = "dcBlocker";
  };

  struct RuntimeParameterInfo {
    juce::String name;
    double defaultValue = 0.0;
    double minValue = 0.0;
    double maxValue = 0.0;
    std::vector<juce::String> enumNames;
    std::vector<int> enumValues;
    size_t displayIndex = 0;

    [[nodiscard]] bool IsSwitch() const { return !enumNames.empty(); }
  };

  struct StaticExportSnapshot {
    std::shared_ptr<const nlohmann::json> source;
    std::vector<float> values;
    juce::File sourceFile;
    juce::String suggestedFileName;
  };

  NamParametricPluginAudioProcessor();
  ~NamParametricPluginAudioProcessor() override;

  void prepareToPlay(double sampleRate, int samplesPerBlock) override;
  void releaseResources() override;

  bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
  void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }

  const juce::String getName() const override { return "NAM Parametric Plugin"; }
  bool acceptsMidi() const override { return false; }
  bool producesMidi() const override { return false; }
  bool isMidiEffect() const override { return false; }
  double getTailLengthSeconds() const override { return 0.0; }

  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}

  void getStateInformation(juce::MemoryBlock& destData) override;
  void setStateInformation(const void* data, int sizeInBytes) override;

  void LoadModelAsync(const juce::File& modelFile);
  void ClearModel();
  juce::String GetStatusText() const;
  juce::String GetOutputSafetyStatus() const;
  juce::String GetModelPath() const;
  bool HasModelLoaded() const;
  bool SupportsModelSizeSelection() const;
  namparametric::dsp::ModelSize GetModelSize() const;
  void SetModelSize(namparametric::dsp::ModelSize size);
  std::vector<RuntimeParameterInfo> GetRuntimeParameters() const;
  void SetRuntimeParameterValue(size_t index, double value);
  std::optional<double> GetRuntimeParameterValue(size_t index) const;
  bool CanExportStaticModel() const;
  std::optional<StaticExportSnapshot> CreateStaticExportSnapshot() const;
  // Safe to run on a worker: uses only the immutable snapshot, never the live DSP.
  static juce::Result ExportStaticModel(const StaticExportSnapshot& snapshot,
                                        const juce::File& destination);

  void LoadIrAsync(const juce::File& irFile);
  void ClearIr();
  juce::String GetIrStatusText() const;
  juce::String GetIrPath() const;
  bool HasIrLoaded() const;

  using Benchmark=namparametric::diagnostics::RealtimeBenchmark;
  Benchmark& GetBenchmark() noexcept { return mBenchmark; }
  bool StartBenchmark();
  void SetBenchmarkBackend(bool planar);
  bool GetBenchmarkBackend() const noexcept { return mRequestedPlanar.load(); }
  juce::String BenchmarkReport() const;
  juce::AudioProcessorValueTreeState mValueTree;

 private:
  // Non-audio writers serialize complete snapshots with an odd/even generation. Each value is
  // atomic, so a reader retry is data-race-free; the audio thread only performs bounded atomic
  // loads into preallocated storage before one full-vector SetParams() call.
  class RuntimeParameterMailbox {
   public:
    explicit RuntimeParameterMailbox(std::span<const float> initialValues);

    [[nodiscard]] size_t Size() const { return mSize; }
    void Publish(size_t index, float value);
    void PublishAll(std::span<const float> values);
    [[nodiscard]] std::optional<float> Read(size_t index) const;
    bool TryReadStable(std::span<float> destination, uint64_t& version) const;

   private:
    const size_t mSize;
    std::unique_ptr<std::atomic<float>[]> mValues;
    mutable std::mutex mWriterMutex;
    std::atomic<uint64_t> mVersion{0};
  };

  struct ProcessingState {
    std::unique_ptr<namparametric::dsp::NamModelEngine> model;
    std::unique_ptr<namparametric::dsp::NamModelEngine> rightModel;
    std::shared_ptr<RuntimeParameterMailbox> mailbox;
    std::vector<float> pendingValues;
    uint64_t consumedVersion = 0;
    double outputCalibrationGainDb = 0.0;
    double outputReferenceLevel = 12.0;
    bool outputReferenceInitialized = false;
    int lastOutputMode = -1;
    bool planar = true;
  };

  struct RestoredRuntimeParameterValue {
    int index = -1;
    std::string name;
    float value = 0.0f;
  };

  struct AsyncLoadResult {
    bool success = false;
    bool preserveRuntimeParameters = false;
    uint64_t requestId = 0;
    std::unique_ptr<ProcessingState> processingState;
    juce::String message;
    juce::String loadedPath;
    std::vector<RuntimeParameterInfo> runtimeParameters;
    std::vector<RestoredRuntimeParameterValue> restoredValues;
  };

  struct LoadRequest {
    juce::File modelFile;
    std::vector<RestoredRuntimeParameterValue> restoredValues;
    uint64_t requestId = 0;
    namparametric::dsp::ModelSize size = namparametric::dsp::ModelSize::Full;
    bool preserveRuntimeParameters = false;
    bool planar = true;
  };

  struct IrLoadRequest {
    juce::File irFile;
    uint64_t requestId = 0;
  };

  struct StereoIr {
    namparametric::dsp::IrEngine left, right;
    void Reset(double rate, int block) {
      left.Reset(rate, block);
      right.Reset(rate, block);
    }
  };

  struct IrAsyncLoadResult {
    bool success = false;
    uint64_t requestId = 0;
    std::unique_ptr<StereoIr> irEngine;
    juce::String message;
    juce::String loadedPath;
  };

  struct HostProcessingConfig {
    std::atomic<uint64_t> generation{0};
    std::atomic<double> sampleRate{48000.0};
    std::atomic<int> blockSize{512};
  };

  juce::AudioProcessorValueTreeState::ParameterLayout CreateParameterLayout();
  void StartModelLoad(const juce::File& modelFile,
                      std::vector<RestoredRuntimeParameterValue> restoredValues = {},
                      bool preserveRuntimeParameters = false);
  void BeginModelLoadLocked(LoadRequest request);
  void CollectCompletedModelLoad();
  void ApplyRestoredValues(AsyncLoadResult& result);
  void StageModelClear();
  void TryPromoteStagedModel();
  void ApplyPendingRuntimeParameterChanges();
  void StartIrLoad(const juce::File& irFile);
  void BeginIrLoadLocked(IrLoadRequest request);
  void CollectCompletedIrLoad();
  void StageIrClear();
  void TryPromoteStagedIr();
  void timerCallback() override;

  Benchmark mBenchmark;
  std::atomic<bool> mRequestedPlanar{true};
  bool mBenchmarkPlanar=true; // message thread only
  juce::String mBenchmarkDescription;
  mutable std::mutex mLoadMutex;
  std::optional<std::future<AsyncLoadResult>> mLoadFuture;
  std::optional<LoadRequest> mQueuedLoadRequest;
  uint64_t mLatestLoadRequestId = 0;
  bool mClearModelStaged = false;
  // The audio thread only moves these owners. The message thread collects the future and destroys
  // retired models, keeping construction, prewarming, allocation, and destruction out of
  // processBlock().
  std::unique_ptr<ProcessingState> mActiveProcessingState;
  std::unique_ptr<ProcessingState> mStagedProcessingState;
  std::unique_ptr<ProcessingState> mRetiredProcessingState;

  juce::String mStatusText = "No model loaded";
  juce::String mModelPath;
  juce::String mRequestedModelPath;
  std::vector<RestoredRuntimeParameterValue> mRequestedRestoredValues;
  namparametric::dsp::ModelSize mModelSize = namparametric::dsp::ModelSize::Full;
  bool mSupportsModelSizeSelection = false;
  std::vector<RuntimeParameterInfo> mRuntimeParameters;
  std::shared_ptr<RuntimeParameterMailbox> mRuntimeParameterMailbox;
  std::shared_ptr<const nlohmann::json> mExportSource;

  enum class SafetyFault : int { None, Input, NeuralOutput, IrOutput, FinalOutput };
  // Latched for the lifetime of the instance. Never reset/allocate a DSP in processBlock().
  std::atomic<SafetyFault> mSafetyFault{SafetyFault::None};
  std::vector<float> mInputScratch;
  std::vector<float> mOutputScratch;
  std::vector<float> mIrOutputScratch;

  struct DcHistory {
    double input = 0.0;
    double output = 0.0;
  };
  DcHistory mDcLeft, mDcRight;
  double mDcPole = 0.0;

  mutable std::mutex mIrLoadMutex;
  std::optional<std::future<IrAsyncLoadResult>> mIrLoadFuture;
  std::optional<IrLoadRequest> mQueuedIrLoadRequest;
  uint64_t mLatestIrLoadRequestId = 0;
  bool mIrClearStaged = false;
  std::unique_ptr<StereoIr> mActiveIr;
  std::unique_ptr<StereoIr> mStagedIr;
  std::unique_ptr<StereoIr> mRetiredIr;
  juce::String mIrStatusText = "No IR loaded";
  juce::String mIrPath;

  std::shared_ptr<HostProcessingConfig> mHostProcessingConfig =
      std::make_shared<HostProcessingConfig>();
  std::atomic<float>* mInputGainParam = nullptr;
  std::atomic<float>* mOutputGainParam = nullptr;
  std::atomic<float>* mIrEnabledParam = nullptr;
  std::atomic<float>* mCalibrateInputParam = nullptr;
  std::atomic<float>* mInputCalibrationParam = nullptr;
  std::atomic<float>* mOutputModeParam = nullptr;
  std::atomic<float>* mStereoParam = nullptr;
  std::atomic<float>* mDcBlockerParam = nullptr;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NamParametricPluginAudioProcessor)
};
