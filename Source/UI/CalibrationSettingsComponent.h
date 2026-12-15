#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class NamParametricPluginAudioProcessor;
class CalibrationSettingsComponent final : public juce::Component, private juce::Timer {
 public:
  explicit CalibrationSettingsComponent(NamParametricPluginAudioProcessor& processor);
  void paint(juce::Graphics&) override;
  void resized() override;

 private:
  void DisplayInputCalibration(float value);
  void timerCallback() override;
  NamParametricPluginAudioProcessor& mProcessor;
  juce::ComboBox mBackend;
  juce::TextButton mRecord{"Start"},mStop{"Stop"},mCopy{"Copy report"};
  juce::Label mBenchmarkStatus;
  juce::TextEditor mBenchmarkText;
  bool mReportShown=false;
  juce::Label mTitle, mInputLabel, mOutputLabel, mHelp;
  juce::ToggleButton mEnabled{"Calibrate input"};
  juce::ToggleButton mDcBlocker{"Remove DC offset (5 Hz)"};
  juce::Label mInput;
  juce::ComboBox mOutput;
  std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> mEnabledAttachment, mDcBlockerAttachment;
  std::unique_ptr<juce::ParameterAttachment> mInputAttachment;
  std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> mOutputAttachment;
};
