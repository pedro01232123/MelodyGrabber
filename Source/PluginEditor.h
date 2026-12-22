#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class HudRoot;

// Janela do plugin: HUD em pixel art (sprites do usuário), redimensionável com proporção fixa.
class MelodyGrabberEditor : public juce::AudioProcessorEditor
{
public:
    explicit MelodyGrabberEditor (MelodyGrabberProcessor&);
    ~MelodyGrabberEditor() override;
    void resized() override;

private:
    std::unique_ptr<HudRoot> root;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MelodyGrabberEditor)
};
