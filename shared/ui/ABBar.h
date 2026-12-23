// The keys for the A/B compare
#pragma once
#include "ABCompare.h"
#include "Theme.h"

namespace ui {

class ABBar : public juce::Component {
public:
    explicit ABBar(ABCompare& c) : ab(c) {
        for (int i = 0; i < 2; ++i) {
            keys[i].setButtonText(i ? "B" : "A");
            keys[i].setTooltip(
                "Compare two complete settings (Input gain included). Click the other letter to switch.");
            keys[i].onClick = [this, i] {
                ab.select(i);
                refresh();
            };
            addAndMakeVisible(keys[i]);
        }
        copy.setTooltip("Copy the active settings to the other slot.");
        copy.onClick = [this] {
            ab.copyToOther();
            flash = 12;
        };
        addAndMakeVisible(copy);
        refresh();
    }
    void refresh() {
        for (int i = 0; i < 2; ++i)
            keys[i].setToggleState(ab.active() == i, juce::dontSendNotification);
        copy.setButtonText(juce::String(juce::CharPointer_UTF8(ab.active() ? "B \xe2\x86\x92 A" : "A \xe2\x86\x92 B")));
        if (flash > 0) {
            copy.setToggleState(--flash > 0, juce::dontSendNotification);
        }
    }
    void resized() override {
        auto r = getLocalBounds();
        copy.setBounds(r.removeFromRight(62));
        r.removeFromRight(8);
        keys[1].setBounds(r.removeFromRight(34));
        r.removeFromRight(3);
        keys[0].setBounds(r.removeFromRight(34));
    }

private:
    ABCompare& ab;
    juce::TextButton keys[2], copy;
    int flash = 0;
};

}  // namespace ui
