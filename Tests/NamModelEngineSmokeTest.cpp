#include <algorithm>
#include <cmath>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "DSP/NamModelEngine.h"

namespace {
constexpr double kHostSampleRate = 44100.0;
constexpr int kBlockSize = 257;
constexpr int kRenderLength = 4096;

std::vector<float> Render(namparametric::dsp::NamModelEngine& engine) {
  std::vector<float> input(kRenderLength);
  std::vector<float> output(kRenderLength);
  for (int i = 0; i < kRenderLength; ++i) {
    const auto time = static_cast<double>(i) / kHostSampleRate;
    input[static_cast<size_t>(i)] =
        static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 220.0 * time) +
                           0.03 * std::sin(2.0 * std::numbers::pi * 997.0 * time));
  }

  for (int offset = 0; offset < kRenderLength; offset += kBlockSize) {
    const int count = std::min(kBlockSize, kRenderLength - offset);
    engine.Process(input.data() + offset, output.data() + offset, count);
  }
  return output;
}

double RootMeanSquare(const std::span<const float> values) {
  double sum = 0.0;
  for (const float value : values) {
    if (!std::isfinite(value)) {
      throw std::runtime_error("Rendered output contains a non-finite sample.");
    }
    sum += static_cast<double>(value) * value;
  }
  return std::sqrt(sum / static_cast<double>(values.size()));
}

double DifferenceRootMeanSquare(const std::span<const float> lhs,
                                const std::span<const float> rhs) {
  if (lhs.size() != rhs.size()) {
    throw std::runtime_error("Render lengths differ.");
  }
  double sum = 0.0;
  for (size_t i = 0; i < lhs.size(); ++i) {
    const double difference = static_cast<double>(lhs[i]) - rhs[i];
    sum += difference * difference;
  }
  return std::sqrt(sum / static_cast<double>(lhs.size()));
}

void TestModel(const std::string& label, const std::string& path, const size_t expectedParams) {
  namparametric::dsp::NamModelEngine engine;
  std::string error;
  if (!engine.LoadModel(path, error)) {
    throw std::runtime_error(label + " failed to load: " + error);
  }
  if (engine.GetParameterInfos().size() != expectedParams ||
      engine.GetParameterValues().size() != expectedParams) {
    throw std::runtime_error(label + " exposed an unexpected parameter count.");
  }

  engine.Reset(kHostSampleRate, kBlockSize);
  const auto nominalOutput = Render(engine);

  auto alternateValues = engine.GetParameterValues();
  const auto& infos = engine.GetParameterInfos();
  for (size_t i = 0; i < alternateValues.size(); ++i) {
    if (infos[i].IsSwitch()) {
      const int choices = static_cast<int>(infos[i].enumNames.size());
      alternateValues[i] =
          static_cast<float>((static_cast<int>(std::round(alternateValues[i])) + 1) % choices);
    } else {
      const float midpoint = 0.5f * (infos[i].minValue + infos[i].maxValue);
      alternateValues[i] = alternateValues[i] <= midpoint ? infos[i].maxValue : infos[i].minValue;
    }
  }

  if (!engine.SetParameterValues(alternateValues)) {
    throw std::runtime_error(label + " rejected a valid full parameter vector.");
  }
  engine.Reset(kHostSampleRate, kBlockSize);
  const auto alternateOutput = Render(engine);

  const double nominalRms = RootMeanSquare(nominalOutput);
  const double alternateRms = RootMeanSquare(alternateOutput);
  const double differenceRms = DifferenceRootMeanSquare(nominalOutput, alternateOutput);
  if (nominalRms <= 1.0e-8 || alternateRms <= 1.0e-8) {
    throw std::runtime_error(label + " produced effectively silent output.");
  }
  if (differenceRms <= 1.0e-7) {
    throw std::runtime_error(label + " output did not respond to parameter changes.");
  }

  std::cout << label << ": params=" << expectedParams << ", nominal_rms=" << nominalRms
            << ", alternate_rms=" << alternateRms << ", difference_rms=" << differenceRms << '\n';
}
void TestFaveroPNAM() {
  using namespace namparametric::dsp;
  const auto path = std::filesystem::temp_directory_path() /
      ("favero-pnam-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".pnam");
  struct Cleanup {
    std::filesystem::path path;
    ~Cleanup() { std::error_code ec; std::filesystem::remove(path, ec); }
  } cleanup{path};
  {
    std::ofstream file(path);
    file << R"PNAM({"format":"pnam","version":1,"amplifier":"Synthetic FiLM","controls":[{"id":"gain","label":"Gain","min":0,"max":10,"default":5,"model_min":0,"model_max":1,"capture_step":0.2}],"base_nam":{"version":"0.7.0","architecture":"WaveNet","sample_rate":48000,"metadata":{},"config":{"layers":[{"input_size":1,"condition_size":1,"head":{"out_channels":1,"kernel_size":1,"bias":true},"channels":1,"kernel_sizes":[1],"dilations":[1],"activation":[{"type":"Tanh"}],"bottleneck":1,"head1x1":{"active":false,"out_channels":1,"groups":1},"layer1x1":{"active":true,"groups":1},"groups_input":1,"groups_input_mixin":1,"conv_pre_film":{"active":false,"shift":true,"groups":1},"conv_post_film":{"active":false,"shift":true,"groups":1},"input_mixin_pre_film":{"active":false,"shift":true,"groups":1},"input_mixin_post_film":{"active":false,"shift":true,"groups":1},"activation_pre_film":{"active":false,"shift":true,"groups":1},"activation_post_film":{"active":false,"shift":true,"groups":1},"layer1x1_post_film":{"active":false,"shift":true,"groups":1},"head1x1_post_film":{"active":false,"shift":true,"groups":1},"gating_mode":["none"],"secondary_activation":[null],"slimmable":null}],"head":null,"head_scale":1},"weights":[1,1,0,0,1,0,1,0,1]},"film_linear":[{"scale":[[0.5]],"shift":[[0.25]],"bias":[0.1]}],"output_trim_db":6})PNAM";
    if (!file) throw std::runtime_error("Cannot write synthetic Favero PNAM fixture");
  }
  NamModelEngine engine;
  std::string error;
  if (!engine.LoadModel(path.string(), error)) throw std::runtime_error("Favero load: " + error);
  const auto& specs = engine.GetParameterInfos();
  if (specs.size() != 1 || specs[0].name != "Gain" || specs[0].minValue != 0 ||
      specs[0].maxValue != 10 || engine.GetParameterValues()[0] != 5 ||
      engine.SupportsSizeSelection())
    throw std::runtime_error("Favero PNAM control metadata mismatch");
  if (std::abs(engine.GetOutputCalibrationGainDb(12, OutputMode::Auto) - 6) > 1e-6 ||
      engine.GetOutputCalibrationGainDb(12, OutputMode::Raw) != 0)
    throw std::runtime_error("Favero PNAM trim mismatch");
  engine.Reset(48000, 64);
  for (const float dial : {5.f, 0.f, 10.f, 2.5f}) {
    const std::vector<float> values{dial};
    if (!engine.SetParameterValues(values)) throw std::runtime_error("Favero control rejected");
    std::vector<float> in(64, .2f), out(64);
    engine.Process(in.data(), out.data(), 64);
    const float g = dial / 10;
    const float expected = std::tanh((1 + .5f*g)*.2f + .25f*g + .1f);
    for (const auto actual : out)
      if (!std::isfinite(actual) || std::abs(actual - expected) > 2e-4f)
        throw std::runtime_error("Favero PNAM preactivation FiLM parity mismatch");
  }
  // All supported factors use the same filter and phase machinery, including
  // parametric v1 models. At 48 kHz minimum phase reports zero latency.
  for (int factor : {2, 4, 8, 16, 32}) {
    engine.SetOversampling({factor, OversamplingFilter::MinimumPhase, false});
    engine.Reset(48000, 257);
    std::vector<float> in(257, .1f), out(257);
    for (int block = 0; block < 4; ++block) {
      if (!engine.SetParameterValues(std::vector<float>{float(block + 1)}))
        throw std::runtime_error("Oversampled Favero control rejected");
      engine.Process(in.data(), out.data(), 257);
      if (!std::all_of(out.begin(), out.end(), [](float v) { return std::isfinite(v); }))
        throw std::runtime_error("Nonfinite oversampled Favero output");
    }
    if (engine.GetLatency() != 0) throw std::runtime_error("Minimum phase latency mismatch");
  }
  const std::vector<float> invalid{11};
  if (engine.SetParameterValues(invalid)) throw std::runtime_error("Favero invalid control accepted");
  std::cout << "Favero PNAM: native FiLM and knob mapping parity passed\n";
}
}  // namespace

int main(const int argc, const char* const* argv) {
  if (argc == 2 && std::string(argv[1]) == "--favero-only") {
    try { TestFaveroPNAM(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    return 0;
  }
  if (argc != 3) {
    std::cerr << "Usage: nam_model_smoke_test <ConcatWaveNet.nam> <HyperWaveNet.nam>\n";
    return 2;
  }

  try {
    TestFaveroPNAM();
    TestModel("ConcatWaveNet", argv[1], 5);
    TestModel("HyperWaveNet", argv[2], 2);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
