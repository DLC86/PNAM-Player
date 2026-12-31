#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#include "DSP/NamModelEngine.h"
#include "json.hpp"

namespace {
using namparametric::dsp::ModelSize;
using namparametric::dsp::NamModelEngine;

void Check(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

nlohmann::json Read(const std::filesystem::path& path) {
  std::ifstream file(path);
  return nlohmann::json::parse(file);
}

std::vector<float> Render(NamModelEngine& engine, const std::vector<float>& input,
                          double sampleRate = 48000.0) {
  constexpr int blockSize = 257;
  engine.Reset(sampleRate, blockSize);
  auto copy = input;
  std::vector<float> output(input.size());
  for (size_t offset = 0; offset < input.size(); offset += blockSize) {
    engine.Process(copy.data() + offset, output.data() + offset,
                   static_cast<int>(std::min<size_t>(blockSize, input.size() - offset)));
  }
  Check(std::all_of(output.begin(), output.end(), [](float value) { return std::isfinite(value); }),
        "Non-finite HyperA2 audio");
  return output;
}

void Compare(const std::vector<float>& actual, const std::vector<float>& expected) {
  Check(actual.size() == expected.size(), "Unexpected output length");
  double maximum = 0;
  for (size_t i = 0; i < actual.size(); ++i) {
    maximum = std::max(maximum, std::abs(static_cast<double>(actual[i]) - expected[i]));
  }
  Check(maximum < 2e-5, "HyperA2 disagrees with PyTorch; max error=" + std::to_string(maximum));
  std::cout << "PyTorch parity max_error=" << maximum << '\n';
}

void TestHiddenActivations(const std::filesystem::path& directory, const nlohmann::json& original,
                           const std::vector<float>& input) {
  const auto packedPath = directory / "activation-packed.pnam";
  const auto singlePath = directory / "activation-single.pnam";
  const auto bakedPath = directory / "activation-baked.nam";
  for (const char* acoustic : {"LeakyReLU", "Fasttanh"})
    for (const char* activation : {"ReLU", "LeakyReLU", "SiLU", "Softplus", "GELU", "Tanh",
                                   "Fasttanh", "Mish", "ELU", "Sine", "LearnablePReLU", "ParametricSwish",
                                   "ParametricSoftplus", "AdaptiveTanh", "Rational", "Spline"}) {
      auto packed = original;
      packed["architecture"] = "ParametricSlimmableContainer";
      packed["config"]["hypernet"]["activation"] = activation;
      const std::string name=activation;
      const std::vector<float> coeff = name=="LearnablePReLU" ? std::vector<float>{.35f}
        : name=="ParametricSwish" || name=="ParametricSoftplus" ? std::vector<float>{.6f}
        : name=="AdaptiveTanh" ? std::vector<float>{.9f,.6f}
        : name=="Rational" ? std::vector<float>{.9f,.1f,.3f}
        : name=="Spline" ? std::vector<float>{.1f,-.2f,.3f,.1f,-.1f} : std::vector<float>{};
      packed["weights"]=nlohmann::json::array();
      for (auto& branch : packed["config"]["submodels"]) {
        const auto offset=branch["weight_offset"].get<size_t>();
        const auto count=branch["weight_count"].get<size_t>();
        auto weights=original["weights"].get<std::vector<float>>();
        std::vector<float> values(weights.begin()+offset,weights.begin()+offset+count);
        size_t cursor=branch["base_weight_count"].get<size_t>();
        int in=3; // fixture: one continuous and a two-position switch
        for(int hidden : branch["config"]["hypernet"]["hidden_sizes"].get<std::vector<int>>()) {
          cursor+=hidden*(in+1);
          values.insert(values.begin()+cursor,coeff.begin(),coeff.end());
          cursor+=coeff.size(); in=hidden;
        }
        branch["weight_offset"]=packed["weights"].size();
        branch["weight_count"]=values.size();
        for(float v:values) packed["weights"].push_back(v);
        auto& config = branch["config"];
        config["hypernet"]["activation"] = activation;
        if (std::string(acoustic) == "Fasttanh")
          for (auto& act : config["layers"][0]["activation"]) act = {{"type", "Fasttanh"}};
      }
      { std::ofstream file(packedPath); file << packed; }
      for (const auto size : {ModelSize::Lite, ModelSize::Full}) {
        const auto& branch = packed["config"]["submodels"][size == ModelSize::Lite ? 0 : 1];
        auto single = packed;
        single["architecture"] = branch["architecture"];
        single["config"] = branch["config"];
        single["weights"] = nlohmann::json::array();
        const auto offset = branch["weight_offset"].get<size_t>();
        for (size_t i=0; i<branch["weight_count"].get<size_t>(); ++i)
          single["weights"].push_back(packed["weights"][offset+i]);
        { std::ofstream file(singlePath); file << single; }
        NamModelEngine a, b, baked;
        std::string error;
        Check(a.LoadModel(packedPath.string(),error,size),error);
        Check(b.LoadModel(singlePath.string(),error,size),error);
        const std::vector<float> settings{2,1};
        Check(a.SetParameterValues(settings) && b.SetParameterValues(settings), "Control update failed");
        const auto expected = Render(a,input);
        Compare(Render(b,input),expected);
        { std::ofstream file(bakedPath); file << NamModelEngine::BakeStaticModel(single,settings,"activation.pnam"); }
        Check(baked.LoadModel(bakedPath.string(),error,size),error);
        Compare(Render(baked,input),expected);
      }
    }
  for (const auto& path : {packedPath,singlePath,bakedPath}) std::filesystem::remove(path);
}

void TestOutputVolume(const std::filesystem::path& directory, const nlohmann::json& base,
                      const std::vector<float>& input) {
  const nlohmann::json curve = {{"schema_version",1},{"name","Volume"},{"index",1},
    {"min",0.1},{"max",10.1},{"default",5.1},{"interpolation","pchip"},
    {"points",{{0.1,0.0},{10.1,1.0}}},
    {"segments",{{{"left",0.1},{"right",10.1},{"coefficients",{0.,0.,0.1,0.}}}}}};
  auto wrapped = base;
  wrapped["architecture"] = "ParametricOutputGain";
  wrapped["config"] = {{"base_architecture",base["architecture"]},
                         {"base_config",base["config"]},{"output_gain",curve}};
  auto extended = base;
  extended["architecture"] = "ParametricSlimmableContainer";
  extended["extensions"]["linear_volume"] = curve;
  const auto path=directory/"output_volume_test.pnam";
  for (const auto& source : {wrapped, extended}) {
    { std::ofstream file(path); file << source; }
    NamModelEngine engine, reference;
  std::string error;
  Check(engine.LoadModel(path.string(),error),error);
  Check(engine.GetParameterInfos().size()==3 && engine.GetParameterInfos()[1].name=="Volume",
        "Output volume was not inserted at its physical control index");
  Check(reference.LoadModel((directory/"hyper_a2_low_rank.nam").string(),error),error);
  for (auto size : {ModelSize::Full,ModelSize::Lite}) {
    Check(engine.LoadModel(path.string(),error,size),error);
    Check(reference.LoadModel((directory/"hyper_a2_low_rank.nam").string(),error,size),error);
    Check(engine.SetParameterValues(std::vector<float>{2,5.1f,0}),"Volume control rejected");
    Check(reference.SetParameterValues(std::vector<float>{2,0}),"Neural controls rejected");
    auto expected=Render(reference,input);
    for (auto& value:expected) value*=.5f;
    Compare(Render(engine,input),expected);
    Check(!engine.SetParameterValues(std::vector<float>{2,11,0}),"Invalid volume accepted");
    Check(engine.SetParameterValues(std::vector<float>{2,.1f,0}),"Mute rejected");
    auto silent=Render(engine,input);
    Check(std::all_of(silent.begin(),silent.end(),[](float x){return std::abs(x)<1e-8;}),"Volume minimum did not mute");
  }
  const auto baked=NamModelEngine::BakeStaticModel(source,std::vector<float>{2,5.1f,0},"volume.pnam");
  Check(baked.at("architecture")=="SlimmableContainer","Output-volume static export lost Full/Lite");
  auto malformed=curve;
  malformed["segments"][0]["coefficients"][2]=-1;
  bool rejected=false;
  try { pnam::OutputGainCurve bad; bad.Load(malformed,2); } catch (...) {rejected=true;}
  Check(rejected,"Nonmonotone volume polynomial accepted");
  }

  // Reordered GUI positions must not change runtime control indices or audio.
  auto indexed=extended;
  indexed["config"]["params"][0]["index"]=2;
  indexed["config"]["params"][1]["index"]=0;
  for (auto& child:indexed["config"]["submodels"])
    child["config"]["params"]=indexed["config"]["params"];
  { std::ofstream file(path); file << indexed; }
  for (auto size:{ModelSize::Full,ModelSize::Lite}) {
    NamModelEngine mapped, reference;
    std::string error;
    Check(mapped.LoadModel(path.string(),error,size),error);
    Check(reference.LoadModel((directory/"hyper_a2_low_rank.nam").string(),error,size),error);
    const auto& specs=mapped.GetParameterInfos();
    Check(specs.size()==3 && specs[0].displayIndex==2 &&
          specs[1].displayIndex==1 && specs[2].displayIndex==0,
          "Plugin did not preserve neural runtime indices with ordered GUI");
    Check(mapped.SetParameterValues(std::vector<float>{2,5.1f,0}),
          "Mapped controls rejected");
    Check(reference.SetParameterValues(std::vector<float>{2,0}),
          "Reference controls rejected");
    auto expected=Render(reference,input);
    for (auto& sample:expected) sample*=.5f;
    Compare(Render(mapped,input),expected);
  }
  auto duplicate=indexed;
  duplicate["config"]["params"][0]["index"]=0;
  { std::ofstream file(path); file << duplicate; }
  NamModelEngine invalidEngine;
  std::string invalidMessage;
  Check(!invalidEngine.LoadModel(path.string(),invalidMessage),
        "Duplicated visual index was accepted");
  // Also confirm that the new container works without a volume extension.
  { std::ofstream file(path); file << extended; }
  std::filesystem::remove(path);
  const auto renamedPath=directory/"renamed_container.pnam";
  auto bare=base;
  bare["architecture"]="ParametricSlimmableContainer";
  { std::ofstream file(renamedPath); file << bare; }
  for (auto size : {ModelSize::Full, ModelSize::Lite}) {
    NamModelEngine renamed, original;
    std::string error;
    Check(renamed.LoadModel(renamedPath.string(),error,size),error);
    Check(original.LoadModel((directory/"hyper_a2_low_rank.nam").string(),error,size),error);
    Compare(Render(renamed,input),Render(original,input));
  }
  std::filesystem::remove(renamedPath);
  std::filesystem::remove(path);
}

void TestOversampling(const std::filesystem::path& directory,
                      const nlohmann::json& source, const std::vector<float>& input) {
  using namespace namparametric::dsp;
  const auto path = directory / "hyper_a2_low_rank.nam";
  const auto bakedPath = directory / "oversampling-baked.nam";
  const std::vector<float> settings{2, 1};
  { std::ofstream file(bakedPath); file << NamModelEngine::BakeStaticModel(source, settings, "oversampling.pnam"); }
  for (auto size : {ModelSize::Lite, ModelSize::Full}) {
    NamModelEngine parametric, fixed;
    std::string error;
    Check(parametric.LoadModel(path.string(), error, size), error);
    Check(fixed.LoadModel(bakedPath.string(), error, size), error);
    Check(parametric.SetParameterValues(settings), "Oversampling controls rejected");
    for (auto filter : {OversamplingFilter::MinimumPhase, OversamplingFilter::LinearShort,
                        OversamplingFilter::LinearLong}) {
      parametric.SetOversampling({2, filter, false});
      fixed.SetOversampling({2, filter, false});
      const auto serial = Render(parametric, input);
      Compare(serial, Render(fixed, input));
      Check(parametric.GetLatency() == fixed.GetLatency(), "Phase latency depends on model type");
      Check(filter == OversamplingFilter::MinimumPhase ? parametric.GetLatency() == 0
                                                        : parametric.GetLatency() > 0,
            "Incorrect integer-ratio filter latency");
      parametric.SetOversampling({2, filter, true});
      Compare(Render(parametric, input), serial);
    }
    // A noninteger host/native ratio generates variable inner block lengths.
    // The global phase cursor must remain continuous, with identical serial
    // and multicore behavior while moving continuous and switch controls.
    auto moving = [&](bool multicore) {
      parametric.SetOversampling({4, OversamplingFilter::MinimumPhase, multicore});
      Check(parametric.SetParameterValues(settings), "Control initialization failed");
      parametric.Reset(44100, 257);
      std::vector<float> x(8192), y(x.size());
      for (size_t i = 0; i < x.size(); ++i) x[i] = input[i % input.size()];
      for (size_t offset = 0; offset < x.size();) {
        const int n = static_cast<int>(std::min<size_t>(1 + (offset % 257), x.size() - offset));
        if (offset > 512)
          Check(parametric.SetParameterValues(std::vector<float>{4, 0}), "Moving control rejected");
        parametric.Process(x.data() + offset, y.data() + offset, n);
        offset += static_cast<size_t>(n);
      }
      Check(std::all_of(y.begin(), y.end(), [](float v) { return std::isfinite(v); }),
            "Nonfinite oversampled parametric output");
      return y;
    };
    const auto serial = moving(false);
    Compare(moving(true), serial);
    parametric.SetOversampling({});
    parametric.Reset(48000, 257);
    Check(parametric.GetLatency() == 0, "Disabling oversampling retained filter latency");
  }
  std::filesystem::remove(bakedPath);
}

void TestFilm(const std::filesystem::path& directory, const nlohmann::json& original,
              const std::vector<float>& input) {
  const auto path = directory / "film.pnam";
  const auto bakedPath = directory / "film-baked.nam";
  for (const bool neural : {false, true}) {
    auto film = original;
    film["architecture"] = "ParametricSlimmableContainer";
    const std::string mode = neural ? "neural" : "linear";
    auto& config = film["config"];
    config.erase("hypernet");
    config["conditioning"] = mode;
    const auto& params = config.at("params");
    const auto encoded = 1 + params.at(1).at("enum_names").size();
    auto& weights = film["weights"] = nlohmann::json::array();
    for (auto& branch : config["submodels"]) {
      const auto offset = branch.at("weight_offset").get<size_t>();
      const auto baseCount = branch.at("base_weight_count").get<size_t>();
      branch["architecture"] = "FiLMA2";
      branch["weight_offset"] = weights.size();
      auto& child = branch["config"];
      child.erase("hypernet");
      child["film"] = {{"conditioning", mode}};
      const auto& layer = child.at("layers").at(0);
      const auto channels = layer.at("channels").get<size_t>();
      const auto width = 2 * channels * layer.at("kernel_sizes").size();
      const auto inputs = neural ? 16 : encoded;
      for (size_t i = 0; i < baseCount; ++i)
        weights.push_back(original["weights"][offset + i]);
      if (neural) {
        for (size_t i = 0; i < 16 * encoded; ++i)
          weights.push_back(0.06f);
        for (size_t i = 0; i < 16; ++i)
          weights.push_back(0.2f);
      }
      for (size_t i = 0; i < width * inputs; ++i)
        weights.push_back(i % 2 ? 0.02f : -0.02f);
      for (size_t i = 0; i < width; ++i)
        weights.push_back(i % 2 ? 0.01f : 0.4f);
      for (size_t i = 0; i < width; ++i)
        weights.push_back(0.0f);
      branch["weight_count"] = weights.size() - branch["weight_offset"].get<size_t>();
    }
    const auto settings = std::vector<float>{2, 1};
    { std::ofstream file(path); file << film; }
    const auto baked = NamModelEngine::BakeStaticModel(film, settings, "film.pnam");
    { std::ofstream file(bakedPath); file << baked; }
    for (auto size : {ModelSize::Lite, ModelSize::Full}) {
      NamModelEngine live, fixed;
      std::string error;
      Check(live.LoadModel(path.string(), error, size), error);
      Check(fixed.LoadModel(bakedPath.string(), error, size), error);
      Check(live.SetParameterValues(settings), "FiLMA2 controls rejected");
      Compare(Render(live, input), Render(fixed, input));
      live.SetOversampling({2, namparametric::dsp::OversamplingFilter::MinimumPhase, true});
      fixed.SetOversampling({2, namparametric::dsp::OversamplingFilter::MinimumPhase, false});
      Compare(Render(live, input), Render(fixed, input));
    }
  }
  std::filesystem::remove(path);
  std::filesystem::remove(bakedPath);
}

void TestMalformedFiles(const std::filesystem::path& directory, const nlohmann::json& original) {
  for (int fault = 0; fault < 6; ++fault) {
    auto invalid = original;
    auto& branch = invalid["config"]["submodels"][0];
    switch (fault) {
      case 0:
        branch["weight_offset"] = -1;
        break;
      case 1:
        branch["weight_count"] = original["weights"].size() + 1;
        break;
      case 2:
        branch["config"]["params"][0]["name"] = "Wrong";
        break;
      case 3:
        branch["config"]["layers"][0]["channels"] = 4;
        break;
      case 4:
        invalid["weights"].push_back(0.0);
        break;
      case 5:
        invalid["version"] = "2.0.0";
        break;
    }
    const auto path = directory / ("invalid_" + std::to_string(fault) + ".nam");
    {
      std::ofstream file(path);
      file << invalid;
    }
    NamModelEngine engine;
    std::string error;
    Check(engine.LoadModel((directory / "hyper_a2_low_rank.nam").string(), error), error);
    Check(!engine.LoadModel(path.string(), error), "Malformed HyperA2 was accepted");
    Check(!error.empty() && engine.IsLoaded() && engine.SupportsSizeSelection(),
          "Failed load replaced the previous working model");
  }
}

void TestCalibration(const std::filesystem::path& directory) {
  using namparametric::dsp::OutputMode;
  auto model = Read(directory / "hyper_a2_low_rank.nam");
  model["metadata"]["input_level_dbu"] = 18.0;
  model["metadata"]["output_level_dbu"] = 6.0;
  model["metadata"]["loudness"] = -24.0;
  const auto path = directory / "calibration.nam";
  for (const auto gear : {"amp", "studio", ""}) {
    model["metadata"]["gear_type"] = gear;
    {
      std::ofstream file(path);
      file << model;
    }
    for (const auto size : {ModelSize::Full, ModelSize::Lite}) {
      NamModelEngine engine;
      std::string error;
      Check(engine.LoadModel(path.string(), error, size), error);
      Check(engine.GetInputCalibrationGainDb(12, true) == -6, "Incorrect input calibration sign");
      Check(engine.GetInputCalibrationGainDb(12, false) == 0, "Input bypass failed");
      Check(engine.GetInputCalibrationGainDb(18, true) == 0,
            "Matched input levels should be unity");
      Check(engine.GetOutputCalibrationGainDb(12, OutputMode::Raw) == 0, "Raw output is not unity");
      Check(engine.GetOutputCalibrationGainDb(12, OutputMode::Normalized) == 6,
            "Wrong normalized output");
      Check(engine.GetOutputCalibrationGainDb(12, OutputMode::Calibrated) == -6,
            "Wrong calibrated output sign");
      Check(engine.GetOutputCalibrationGainDb(12, OutputMode::Auto) ==
                (std::string(gear) == "amp" ? 6 : -6),
            "Auto mode does not match standard NAM gear behavior");
    }
  }
  model["metadata"] = nlohmann::json::object();
  {
    std::ofstream file(path);
    file << model;
  }
  NamModelEngine engine;
  std::string error;
  Check(engine.LoadModel(path.string(), error), error);
  Check(engine.GetInputCalibrationGainDb(12, true) == 0 &&
            engine.GetOutputCalibrationGainDb(12, OutputMode::Calibrated) == 0 &&
            engine.GetOutputCalibrationGainDb(12, OutputMode::Normalized) == 0,
        "Missing metadata must not invent a calibration");
}
}  // namespace

int main(int argc, const char* const* argv) {
  try {
    Check(argc == 2, "Usage: hyper_a2_engine_test <fixture-directory>");
    const std::filesystem::path directory(argv[1]);
    const auto manifest = Read(directory / "manifest.json");
    const auto input = manifest.at("input").get<std::vector<float>>();
    for (const auto& testCase : manifest.at("cases")) {
      const auto path = directory / testCase.at("model").get<std::string>();
      NamModelEngine engine;
      std::string error;
      Check(engine.LoadModel(path.string(), error), error);
      Check(engine.SupportsSizeSelection() && engine.GetModelSize() == ModelSize::Full,
            "HyperA2 must default to Full, even when the trainer export prefers Lite");
      Check(engine.GetParameterInfos().size() == 2 && engine.GetParameterInfos()[1].IsSwitch(),
            "Missing continuous/switch controls");
      for (const auto size : {ModelSize::Full, ModelSize::Lite}) {
        Check(engine.LoadModel(path.string(), error, size), error);
        const auto name = size == ModelSize::Full ? "full" : "lite";
        for (size_t index = 0; index < 2; ++index) {
          const auto params = manifest.at("params")[index].get<std::vector<float>>();
          Check(engine.SetParameterValues(params), "Control update was rejected");
          Compare(Render(engine, input),
                  testCase.at("expected").at(name)[index].get<std::vector<float>>());
          Render(engine, input, 44100.0);  // Resampling and odd buffer sizes in both variants.
        }
      }
    }
    TestHiddenActivations(directory, Read(directory / "hyper_a2_low_rank.nam"), input);
    TestMalformedFiles(directory, Read(directory / "hyper_a2_low_rank.nam"));
    TestOutputVolume(directory, Read(directory / "hyper_a2_low_rank.nam"), input);
    TestFilm(directory, Read(directory / "hyper_a2_low_rank.nam"), input);
    TestOversampling(directory, Read(directory / "hyper_a2_low_rank.nam"), input);
    TestCalibration(directory);
    std::cout << "HyperA2 Full/Lite engine tests passed\n";
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
