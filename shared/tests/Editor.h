// For the plugins' tests: a window opened and closed the way a host does it.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace hosting {

// The processor's active editor. Closing it tells the processor first, as JUCE's plugin wrappers do: since JUCE 8.0.11
// the processor keeps a plain pointer to its editor, which would otherwise still point at the deleted window.
class OpenEditor {
public:
    explicit OpenEditor(juce::AudioProcessor& processor)
        : processor_(processor), editor_(processor.createEditorAndMakeActive()) {}
    ~OpenEditor() { processor_.editorBeingDeleted(editor_.get()); }
    OpenEditor(const OpenEditor&) = delete;
    OpenEditor& operator=(const OpenEditor&) = delete;

    juce::AudioProcessorEditor* operator->() const { return editor_.get(); }
    juce::AudioProcessorEditor& operator*() const { return *editor_; }

private:
    juce::AudioProcessor& processor_;
    std::unique_ptr<juce::AudioProcessorEditor> editor_;
};

}  // namespace hosting
