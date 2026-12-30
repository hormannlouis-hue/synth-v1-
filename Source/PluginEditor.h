#pragma once
#include "PluginProcessor.h"

// Own GUI in the hand-drawn "pencil sea" style (assets in docs/ui-assets, embedded as binary data).
// Logical size 960x600 (8:5); the window scales with a fixed aspect ratio.
class WTSynthEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit WTSynthEditor (WTSynthProcessor&);
    ~WTSynthEditor() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kLogicalW = 960, kLogicalH = 600;
    void updateNow() { timerCallback(); }      // same as one timer tick (used by the offscreen tests)
    bool openImportForTest (const juce::File&);      // the way a recording takes from the table page into the import window (offscreen tests)
    juce::StringArray controlledParameterIds() const;   // ids of all parameters that have a control on some page (used by the tests)

private:
    void timerCallback() override;
    float displayScale() const noexcept;
    void rebuildBgCache();

    struct Content;
    std::unique_ptr<Content> content;
    juce::ComponentBoundsConstrainer constrainer;
    juce::Image grainTile, bgCache;
    float bgScale = 0.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WTSynthEditor)
};
