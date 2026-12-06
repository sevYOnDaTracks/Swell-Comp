// Swell Comp — factory preset bank (56 presets, 6 categories).
// Every entry stores plain (displayed) parameter values; anything not listed is reset to its
// default when the preset loads, so a preset always recalls the full state (AU and VST3 alike).
#pragma once

#include <juce_core/juce_core.h>
#include <vector>
#include <utility>

namespace swell::presets
{
struct FactoryPreset
{
    juce::String name;          // short English name shown in hosts
    juce::String category;      // Vocals, Bass & 808, Guitar, Melody & Keys, Drums & Percussion, Buses & Mix
    juce::String keywords;      // searched with the name, category and description
    juce::String description;   // when to use it + the control to touch first
    juce::String level;         // how it stays usable at other input levels (fixed threshold + target, or Auto)
    bool needsSidechain = false;   // external sidechain required (e.g. kick ducking)
    std::vector<std::pair<juce::String, float>> values;   // parameter ID -> plain value
};

const std::vector<FactoryPreset>& bank();
const juce::StringArray& categories();
bool matches (const FactoryPreset&, const juce::String& query);
std::vector<int> search (const juce::String& query, const juce::String& category = {});
}
