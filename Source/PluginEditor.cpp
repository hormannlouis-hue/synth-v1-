#include "PluginEditor.h"

// MVP: JUCE's generic editor gives every parameter a slider with proper
// begin/endChangeGesture, which is what FL Studio needs for automation recording.
WTSynthEditor::WTSynthEditor (WTSynthProcessor& p)
    : AudioProcessorEditor (p), generic (p)
{
    addAndMakeVisible (generic);
    setSize (520, 420);
}
void WTSynthEditor::resized() { generic.setBounds (getLocalBounds()); }
