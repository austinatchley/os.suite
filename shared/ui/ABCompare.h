#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// A/B compare: two complete parameter snapshots (input gain included, so a level change can be
// compared too). Switching stores the live state into the active slot and recalls the other.
class ABCompare {
public:
    explicit ABCompare(juce::AudioProcessorValueTreeState& s) : st(s) {}
    int active() const { return act; }
    void select(int slot) {
        slot &= 1;
        if (slot == act)
            return;
        slots[act] = st.copyState();
        if (!slots[slot].isValid())
            slots[slot] = slots[act].createCopy();  // first visit: start as a copy
        recall(slots[slot]);
        act = slot;
    }
    void toggle() { select(1 - act); }
    void copyToOther() { slots[1 - act] = st.copyState(); }  // "A -> B" when A is active

    // `live` is the current parameter state (it belongs to the active slot)
    juce::ValueTree toTree(const juce::ValueTree& live) const {
        juce::ValueTree t("AB");
        t.setProperty("active", act, nullptr);
        for (int i = 0; i < 2; ++i)
            if (auto src = i == act ? live : slots[i]; src.isValid()) {
                auto c = src.createCopy();
                c.setProperty("slot", i, nullptr);
                t.appendChild(c, nullptr);
            }
        return t;
    }
    void fromTree(const juce::ValueTree& t) {
        slots[0] = slots[1] = {};
        act = juce::jlimit(0, 1, (int)t.getProperty("active", 0));
        for (auto c : t)
            if (c.hasType(st.state.getType())) {
                auto copy = c.createCopy();
                copy.removeProperty("slot", nullptr);
                slots[(int)c.getProperty("slot", 0) & 1] = copy;
            }
    }

private:
    void recall(const juce::ValueTree& v) {
        // set each parameter through the host-notifying path so automation/UI follow
        for (auto* p : st.processor.getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p)) {
                if (rp->paramID == "dither")
                    continue;  // an export setting: the same for A and B
                auto child = v.getChildWithProperty("id", rp->paramID);
                // a slot saved before a parameter existed recalls that parameter's default
                const float def = rp->convertFrom0to1(rp->getDefaultValue());
                float plain = child.isValid() ? (float)child.getProperty("value", def) : def;
                rp->beginChangeGesture();
                rp->setValueNotifyingHost(rp->convertTo0to1(plain));
                rp->endChangeGesture();
            }
    }
    juce::AudioProcessorValueTreeState& st;
    juce::ValueTree slots[2];
    int act = 0;
};
