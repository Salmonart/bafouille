#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace look
{
const juce::Colour bg       { 0xff15131a };
const juce::Colour panel    { 0xff1f1c27 };
const juce::Colour outline  { 0xff343042 };
const juce::Colour text     { 0xffeeeaf2 };
const juce::Colour dim      { 0xff9a93a8 };
const juce::Colour accentA  { 0xffffb35c };   // ambre
const juce::Colour accentB  { 0xffff6b9a };   // rose
const juce::Colour warn     { 0xffff7a6b };
}

class BafouilleLook : public juce::LookAndFeel_V4
{
public:
    BafouilleLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::Font (13.5f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (13.5f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
};

//==============================================================================
// Deux usages : la source (choix du mot) et le résultat (à glisser dans le DAW).
class WaveView : public juce::Component
{
public:
    enum Kind { sourceView, resultView };
    WaveView (BafouilleProcessor& p, Kind k) : proc (p), kind (k) {}

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override { rebuildPeaks(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isDraggingOut() const { return draggingOut; }

private:
    void rebuildPeaks();
    int xToSample (int x) const;
    float sampleToX (int s) const;

    BafouilleProcessor& proc;
    Kind kind;
    juce::AudioBuffer<float> data;
    std::vector<float> peaks;
    std::vector<std::pair<int, int>> words;
    int selA = 0, selB = 0, stutterLen = 0, step = 0;
    double rate = 48000.0;
    bool draggingOut = false, rubber = false;
    int dragFromX = 0, dragToX = 0;
};

//==============================================================================
class BafouilleEditor : public juce::AudioProcessorEditor,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    explicit BafouilleEditor (BafouilleProcessor&);
    ~BafouilleEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return ! result.isDraggingOut(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void timerCallback() override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };

    void addKnob (const char* id, const juce::String& name, int kind);
    void refreshPresets();
    void savePreset();
    void setMessage (const juce::String&, bool isError);

    BafouilleProcessor& proc;
    BafouilleLook lookAndFeel;
    WaveView source, result;

    juce::TextButton captureButton, loadButton, previewButton, abButton, beatButton, savePresetButton, folderButton;
    juce::ComboBox presetBox, repeatsBox, rateBox, fadeBox;
    juce::Label statusLabel, repeatsLabel, rateLabel, fadeLabel;
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::TextButton> fxButtons;
    juce::OwnedArray<APVTS::ButtonAttachment> buttonAttachments;
    std::unique_ptr<APVTS::ComboBoxAttachment> repeatsAttachment, rateAttachment, fadeAttachment;
    std::unique_ptr<juce::FileChooser> chooser;

    int lastRenderCount = -1, lastSourceVersion = -1;
    juce::String message;
    bool messageIsError = false;
    int messageTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BafouilleEditor)
};
