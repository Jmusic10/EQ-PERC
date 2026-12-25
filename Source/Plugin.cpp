#include "Plugin.h"
#include "Editor.h"

static juce::AudioProcessorValueTreeState::ParameterLayout layout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto num = [&] (const String& id, float lo, float hi, float def, float centre = 0)
    {
        NormalisableRange<float> r (lo, hi);
        if (centre > 0) r.setSkewForCentre (centre);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, id, r, def,
               AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2); })));
    };
    auto flag = [&] (const String& id, bool def) { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, id, def)); };
    auto list = [&] (const String& id, StringArray items, int def) { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, id, items, def)); };
    for (int b = 0; b < kBands; ++b)
    {
        flag (pid (b, Use), b < 4);
        flag (pid (b, On), true);
        list (pid (b, TypeF), { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch", "Band Pass", "Tilt Shelf", "Flat Tilt", "All Pass" }, b == 0 ? LowCut : Bell);
        const float f[] = { 35, 180, 700, 4000 };
        num (pid (b, Freq), 20, 20000, b < 4 ? f[b] : 1000, 632);
        num (pid (b, Gain), -24, 24, 0);
        num (pid (b, Q), 0.1f, 18, 1, 1);
        list (pid (b, Slope), { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" }, 1);
        num (pid (b, Dyn), -18, 18, 0);
        num (pid (b, Thr), -60, 0, -24);
        num (pid (b, Ratio), 1, 20, 4, 4);
        num (pid (b, Att), 0.1f, 200, 5, 10);
        num (pid (b, Rel), 5, 1000, 100, 100);
    }
    num ("in", -24, 24, 0);
    num ("out", -24, 24, 0);
    num ("mix", 0, 100, 100);
    flag ("inv", false);
    flag ("power", true);
    list ("an", { "Analizador off", "Pre-EQ", "Post-EQ", "Pre + Post" }, 3);
    return l;
}

EQPerc::EQPerc()
    : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo())),
      apvts (*this, &undo, "EQPERC", layout())
{
    for (int b = 0; b < kBands; ++b)
        for (int f = 0; f < NumFields; ++f)
            raw[(size_t) b][(size_t) f] = apvts.getRawParameterValue (pid (b, f));
}

void EQPerc::prepareToPlay (double sampleRate, int)
{
    fs = sampleRate;
    bands = {};
}

bool EQPerc::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == l.getMainInputChannelSet() && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void EQPerc::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int channels = std::min (2, buf.getNumChannels()), total = buf.getNumSamples();
    auto p = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    const double inT = juce::Decibels::decibelsToGain (p ("in"));
    const double outT = juce::Decibels::decibelsToGain (p ("out")) * (p ("inv") > 0.5 ? -1.0 : 1.0);
    const double wetT = p ("power") > 0.5 ? p ("mix") / 100.0 : 0.0;
    const bool power = p ("power") > 0.5;
    const double smooth = 1 - std::exp (-1.0 / (0.01 * fs));
    float pl = 0, pr = 0;

    for (int start = 0; start < total; start += 32)
    {
        const int len = std::min (32, total - start);
        const double block = 1 - std::exp (-len / (0.02 * fs));

        for (int b = 0; b < kBands; ++b)
        {
            auto& d = bands[(size_t) b];
            const bool active = value (b, Use) > 0.5f && value (b, On) > 0.5f;
            if (! active && d.mix < 1.0e-4) { d.mix = 0; d.type = -1; continue; }
            const int type = (int) value (b, TypeF), slope = (int) value (b, Slope);
            if (type != d.type || slope != d.slope)
            {
                std::fill_n (&d.state[0][0][0], 32, 0.0);
                if (d.type < 0) { d.f = value (b, Freq); d.g = value (b, Gain); d.q = value (b, Q); }
                d.type = type;
                d.slope = slope;
                d.mix = 0;
            }
            d.f *= std::pow (value (b, Freq) / d.f, block);
            d.g += (value (b, Gain) - d.g) * block;
            d.q += (value (b, Q) - d.q) * block;

            double extra = 0;
            const double range = value (b, Dyn);
            if (range != 0)
            {
                const double over = juce::Decibels::gainToDecibels (d.env, -100.0) - value (b, Thr);
                extra = std::clamp (over * (1 - 1 / (double) value (b, Ratio)), 0.0, std::abs (range)) * (range > 0 ? 1 : -1);
            }
            d.n = design (d.sec, type, slope, d.f, d.g + extra, d.q, fs);
        }

        for (int i = start; i < start + len; ++i)
        {
            inGain += (inT - inGain) * smooth;
            outGain += (outT - outGain) * smooth;
            wet += (wetT - wet) * smooth;
            double dry[2] {}, x[2] {};
            for (int c = 0; c < channels; ++c)
                x[c] = dry[c] = buf.getSample (c, i) * (power ? inGain : 1.0);
            const double mono = channels > 1 ? 0.5 * (x[0] + x[1]) : x[0];
            pre.push ((float) mono);

            for (int b = 0; b < kBands; ++b)
            {
                auto& d = bands[(size_t) b];
                if (d.type < 0) continue;
                const bool active = value (b, Use) > 0.5f && value (b, On) > 0.5f;
                d.mix += ((active ? 1.0 : 0.0) - d.mix) * smooth;

                if (value (b, Dyn) != 0.0f) // detector: paso banda en la frecuencia de la banda
                {
                    const double g = std::tan (kPi * std::min (d.f, fs * 0.49) / fs), k = 1 / d.q;
                    const Section bp { g, k, 0, k, 0 };
                    const double level = std::abs (bp.run (mono, d.det));
                    const double ms = value (b, level > d.env ? Att : Rel);
                    d.env += (level - d.env) * (1 - std::exp (-1000.0 / (ms * fs)));
                }
                for (int c = 0; c < channels; ++c)
                {
                    double y = x[c];
                    for (int s = 0; s < d.n; ++s)
                        y = d.sec[(size_t) s].run (y, d.state[c][s]);
                    x[c] += d.mix * (y - x[c]);
                }
            }

            double sum = 0;
            for (int c = 0; c < channels; ++c)
            {
                const double mixed = dry[c] + wet * (x[c] - dry[c]);
                const float y = (float) (power ? mixed * outGain : dry[c]);
                buf.setSample (c, i, y);
                sum += y;
                (c == 0 ? pl : pr) = std::max (c == 0 ? pl : pr, std::abs (y));
            }
            post.push ((float) (sum / channels));
        }
    }
    peakL = std::max (peakL.load(), pl);
    peakR = std::max (peakR.load(), channels > 1 ? pr : pl);
}

void EQPerc::loadPreset (int index)
{
    struct B { int type; float f, g, q; };
    static const std::vector<std::vector<B>> presets {
        { { LowCut, 35, 0, 1 }, { Bell, 180, 0, 1 }, { Bell, 700, 0, 1 }, { Bell, 4000, 0, 1 } },
        { { LowCut, 28, 0, 1 }, { Bell, 60, 4, 1.2f }, { Bell, 350, -4, 1.4f }, { Bell, 3500, 3, 1 } },
        { { LowCut, 80, 0, 1 }, { Bell, 200, 3, 1.2f }, { Bell, 800, -2, 2 }, { HighShelf, 7000, 3, 0.7f } },
        { { LowCut, 50, 0, 1 }, { Bell, 100, 3, 1 }, { Bell, 450, -3, 1.5f }, { Bell, 5000, 3, 1 } },
        { { LowCut, 350, 0, 1 }, { Bell, 3500, -3, 2 }, { HighShelf, 10000, 2, 0.7f } },
        { { LowCut, 100, 0, 1 }, { Bell, 220, 2, 1.2f }, { Bell, 500, -2, 1.5f }, { Bell, 5000, 3, 1 } } };
    if (index < 0 || index >= (int) presets.size()) return;
    undo.beginNewTransaction();
    const auto& list = presets[(size_t) index];
    for (int b = 0; b < kBands; ++b)
    {
        const bool used = b < (int) list.size();
        set (pid (b, Use), used ? 1.0f : 0.0f);
        set (pid (b, On), 1);
        set (pid (b, Dyn), 0);
        set (pid (b, Slope), 1);
        if (! used) continue;
        set (pid (b, TypeF), (float) list[(size_t) b].type);
        set (pid (b, Freq), list[(size_t) b].f);
        set (pid (b, Gain), list[(size_t) b].g);
        set (pid (b, Q), list[(size_t) b].q);
    }
}

void EQPerc::getStateInformation (juce::MemoryBlock& data)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void EQPerc::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* EQPerc::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EQPerc(); }
