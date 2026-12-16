#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

class CalibrationSettingsComponent final : public juce::Component {
 public:
  explicit CalibrationSettingsComponent(juce::AudioProcessorValueTreeState& state);
  void paint(juce::Graphics&) override;
  void resized() override;

 private:
  void DisplayInputCalibration(float value);
  juce::Label mTitle, mInputLabel, mOutputLabel, mHelp;
  juce::ToggleButton mEnabled{"Calibrate input"};
  juce::ToggleButton mDcBlocker{"Remove DC offset (5 Hz)"};
  juce::Label mInput;
  juce::ComboBox mOutput, mOversamplingFilter;
  juce::Label mFilterLabel;
  juce::ToggleButton mMulticore{"Oversampling multicore"};
  std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> mEnabledAttachment, mDcBlockerAttachment, mMulticoreAttachment;
  std::unique_ptr<juce::ParameterAttachment> mInputAttachment;
  std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> mOutputAttachment, mFilterAttachment;
};
