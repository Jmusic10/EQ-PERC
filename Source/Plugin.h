#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "Dsp.h"

constexpr int kBands = 24;
inline const char* const kFields[] = { "use", "on", "type", "f", "g", "q", "slope", "dyn", "thr", "ratio", "att", "rel" };
enum Field { Use, On, TypeF, Freq, Gain, Q, Slope, Dyn, Thr, Ratio, Att, Rel, NumFields };
inline juce::String pid (int band, int field) { return "b" + juce::String (band) + "_" + kFields[field]; }

struct Tap // audio -> analizador, sin bloqueos ni memoria dinamica
{
    std::array<float, 2048> fifo {}, block {};
    int n = 0;
    std::atomic<bool> ready { false };
    void push (float x)
    {
        fifo[(size_t) n] = x;
        if (++n == 2048) { n = 0; if (! ready) { block = fifo; ready = true; } }
    }
};

class EQPerc : public juce::AudioProcessor
{
public:
    EQPerc();
    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "EQ Perc"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    float value (int b, int f) const { return raw[(size_t) b][(size_t) f]->load(); }
    void set (const juce::String& id, float v)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    }
    void loadPreset (int);

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    Tap pre, post;
    std::atomic<float> peakL { 0 }, peakR { 0 };
    double fs = 48000;

private:
    struct Band
    {
        Sections sec;
        double state[2][8][2] {}, det[2] {};
        double f = 1000, g = 0, q = 1, mix = 0, env = 0;
        int n = 0, type = -1, slope = -1;
    };
    std::array<Band, kBands> bands;
    std::array<std::array<std::atomic<float>*, NumFields>, kBands> raw {};
    double inGain = 1, outGain = 1, wet = 1;
};
