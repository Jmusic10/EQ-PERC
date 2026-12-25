#pragma once
#include "Plugin.h"

const juce::Colour kRed (0xffe3111b), kPanel (0xff121214);
inline juce::Colour bandColour (int b) { return juce::Colour::fromHSV (std::fmod (b * 0.137f, 1.0f), 0.85f, 1.0f, 1.0f); }

class Graph : public juce::Component
{
public:
    explicit Graph (EQPerc& proc) : p (proc) { spec[0].fill (-100); spec[1].fill (-100); }
    int selected = 0;
    std::function<void()> onSelect;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff070708));
        g.setFont (juce::FontOptions (11.0f));
        for (double f : { 20, 30, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
        {
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawVerticalLine ((int) x (f), 0, (float) getHeight());
            g.setColour (juce::Colours::grey);
            g.drawText (f < 1000 ? juce::String ((int) f) : juce::String ((int) f / 1000) + "k", (int) x (f) + 2, getHeight() - 14, 34, 12, juce::Justification::left);
        }
        for (int db = -12; db <= 12; db += 3)
        {
            g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.4f : 0.1f));
            g.drawHorizontalLine ((int) y (db), 0, (float) getWidth());
            g.setColour (juce::Colours::grey);
            g.drawText (juce::String (db) + " dB", 3, (int) y (db) - 12, 40, 12, juce::Justification::left);
        }
        const int mode = (int) p.apvts.getRawParameterValue ("an")->load();
        for (int t = 0; t < 2; ++t)
            if ((mode & (t + 1)) != 0)
            {
                juce::Path path;
                for (int i = 0; i < 256; ++i)
                {
                    const float px = i * getWidth() / 255.0f;
                    const float py = juce::jmap (spec[t][(size_t) i], -90.0f, 0.0f, (float) getHeight(), 0.0f);
                    i == 0 ? path.startNewSubPath (px, py) : path.lineTo (px, py);
                }
                g.setColour (t == 0 ? juce::Colours::grey.withAlpha (0.6f) : kRed.withAlpha (0.7f));
                g.strokePath (path, juce::PathStrokeType (1.0f));
            }

        std::vector<double> sum ((size_t) getWidth(), 0.0);
        Sections s;
        for (int b = 0; b < kBands; ++b)
        {
            if (p.value (b, Use) < 0.5f) continue;
            const bool on = p.value (b, On) > 0.5f;
            const int n = design (s, (int) p.value (b, TypeF), (int) p.value (b, Slope), p.value (b, Freq), p.value (b, Gain), p.value (b, Q), p.fs);
            juce::Path path;
            for (int px = 0; px < getWidth(); ++px)
            {
                const double f = freq ((float) px);
                std::complex<double> h (1, 0);
                for (int i = 0; i < n; ++i) h *= s[(size_t) i].response (f, p.fs);
                const double db = 20 * std::log10 (std::abs (h) + 1.0e-6);
                if (on) sum[(size_t) px] += db;
                px == 0 ? path.startNewSubPath (0, y (db)) : path.lineTo ((float) px, y (db));
            }
            g.setColour (bandColour (b).withAlpha (on ? 0.7f : 0.2f));
            g.strokePath (path, juce::PathStrokeType (1.2f));
        }
        juce::Path total;
        for (int px = 0; px < getWidth(); ++px)
            px == 0 ? total.startNewSubPath (0, y (sum[0])) : total.lineTo ((float) px, y (sum[(size_t) px]));
        g.setColour (juce::Colours::white);
        g.strokePath (total, juce::PathStrokeType (2.2f));

        for (int b = 0; b < kBands; ++b)
            if (p.value (b, Use) > 0.5f)
            {
                const auto c = node (b);
                g.setColour (bandColour (b).withAlpha (p.value (b, On) > 0.5f ? 1.0f : 0.35f));
                g.fillEllipse (c.x - 7, c.y - 7, 14, 14);
                if (p.value (b, Dyn) != 0.0f) g.drawEllipse (c.x - 11, c.y - 11, 22, 22, 1.5f);
                if (b == selected)
                {
                    g.setColour (juce::Colours::white);
                    g.drawEllipse (c.x - 8, c.y - 8, 16, 16, 2);
                    g.drawText (juce::String (p.value (b, Freq), 0) + " Hz  " + juce::String (p.value (b, Gain), 1) + " dB  Q " + juce::String (p.value (b, Q), 2),
                                getWidth() - 240, 6, 232, 14, juce::Justification::right);
                }
            }
    }

    void update() // llamado por el temporizador del editor
    {
        Tap* taps[] = { &p.pre, &p.post };
        for (int t = 0; t < 2; ++t)
        {
            if (! taps[t]->ready) continue;
            std::array<float, 4096> data {};
            std::copy (taps[t]->block.begin(), taps[t]->block.end(), data.begin());
            taps[t]->ready = false;
            window.multiplyWithWindowingTable (data.data(), 2048);
            fft.performFrequencyOnlyForwardTransform (data.data());
            for (int i = 0; i < 256; ++i)
            {
                const int bin = juce::jlimit (0, 1023, (int) (20.0 * std::pow (1000.0, i / 255.0) * 2048 / p.fs));
                const float db = juce::Decibels::gainToDecibels (data[(size_t) bin] / 512.0f, -100.0f);
                auto& v = spec[t][(size_t) i];
                v = std::max (db, v - 2.5f);
            }
        }
        repaint();
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int hit = find (e.position);
        if (hit < 0) return;
        select (hit);
        if (e.mods.isPopupMenu()) { menu(); return; }
        p.undo.beginNewTransaction();
        dragging = true;
        gesture (true);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        p.set (pid (selected, Freq), (float) freq (e.position.x));
        const int t = (int) p.value (selected, TypeF);
        if (t <= HighShelf || t == Tilt || t == FlatTilt)
            p.set (pid (selected, Gain), (getHeight() * 0.5f - e.position.y) / (getHeight() * 0.45f) * 12.0f);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging) gesture (false);
        dragging = false;
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (find (e.position) >= 0) return;
        const int b = freeBand();
        if (b < 0) return;
        p.undo.beginNewTransaction();
        reset (b);
        p.set (pid (b, Freq), (float) freq (e.position.x));
        p.set (pid (b, Gain), (getHeight() * 0.5f - e.position.y) / (getHeight() * 0.45f) * 12.0f);
        select (b);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (p.value (selected, Use) > 0.5f)
            p.set (pid (selected, Q), p.value (selected, Q) * std::pow (2.0f, w.deltaY));
    }

private:
    float x (double f) const { return (float) (std::log (f / 20.0) / std::log (1000.0) * getWidth()); }
    double freq (float px) const { return 20.0 * std::pow (1000.0, px / (double) getWidth()); }
    float y (double db) const { return (float) (getHeight() * (0.5 - db / 12.0 * 0.45)); }
    juce::Point<float> node (int b) const
    {
        const int t = (int) p.value (b, TypeF);
        return { x (p.value (b, Freq)), y (t <= HighShelf ? p.value (b, Gain) : 0.0f) };
    }
    int find (juce::Point<float> pos) const
    {
        for (int b = 0; b < kBands; ++b)
            if (p.value (b, Use) > 0.5f && node (b).getDistanceFrom (pos) < 12) return b;
        return -1;
    }
    int freeBand() const
    {
        for (int b = 0; b < kBands; ++b)
            if (p.value (b, Use) < 0.5f) return b;
        return -1;
    }
    void reset (int b)
    {
        for (int f = 0; f < NumFields; ++f)
            if (auto* param = p.apvts.getParameter (pid (b, f)))
                param->setValueNotifyingHost (param->getDefaultValue());
        p.set (pid (b, Use), 1);
        p.set (pid (b, TypeF), Bell);
    }
    void select (int b) { selected = b; if (onSelect) onSelect(); }
    void gesture (bool begin)
    {
        for (int f : { Freq, Gain })
            if (auto* param = p.apvts.getParameter (pid (selected, f)))
                begin ? param->beginChangeGesture() : param->endChangeGesture();
    }
    void menu()
    {
        juce::PopupMenu m;
        const int b = selected;
        m.addItem (p.value (b, On) > 0.5f ? "Bypass de banda" : "Activar banda", [this, b] { p.set (pid (b, On), p.value (b, On) > 0.5f ? 0.0f : 1.0f); });
        m.addItem ("Duplicar", [this, b]
        {
            const int to = freeBand();
            if (to < 0) return;
            for (int f = 0; f < NumFields; ++f) p.set (pid (to, f), p.value (b, f));
            select (to);
        });
        m.addItem ("Eliminar", [this, b] { p.set (pid (b, Use), 0); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    EQPerc& p;
    bool dragging = false;
    std::array<float, 256> spec[2];
    juce::dsp::FFT fft { 11 };
    juce::dsp::WindowingFunction<float> window { 2048, juce::dsp::WindowingFunction<float>::hann };
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer
{
    using APVTS = juce::AudioProcessorValueTreeState;
public:
    explicit Editor (EQPerc& proc) : AudioProcessorEditor (proc), p (proc), graph (proc)
    {
        addAndMakeVisible (root);
        root.setSize (1100, 640);
        look.setColour (juce::Slider::rotarySliderFillColourId, kRed);
        look.setColour (juce::Slider::thumbColourId, juce::Colours::white);
        look.setColour (juce::TextButton::buttonOnColourId, kRed);
        look.setColour (juce::ComboBox::outlineColourId, kRed.withAlpha (0.6f));
        setLookAndFeel (&look);

        place (graph, 12, 90, 1020, 360);
        const char* names[] = { "Frecuencia", "Gain", "Q", "Dynamic", "Threshold", "Ratio", "Attack", "Release", "Input", "Output", "Mix" };
        for (int i = 0; i < 11; ++i)
        {
            auto& k = knobs[(size_t) i];
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
            place (k, 12 + i * 93 + (i > 7 ? 25 : 0), 515, 90, 90);
            labels[(size_t) i].setText (names[i], juce::dontSendNotification);
            labels[(size_t) i].setJustificationType (juce::Justification::centred);
            place (labels[(size_t) i], 12 + i * 93 + (i > 7 ? 25 : 0), 497, 90, 18);
        }
        const char* global[] = { "in", "out", "mix" };
        for (int i = 0; i < 3; ++i)
            fixed[(size_t) i] = std::make_unique<APVTS::SliderAttachment> (p.apvts, global[i], knobs[(size_t) (8 + i)]);

        fill (type, pid (0, TypeF));
        fill (slope, pid (0, Slope));
        fill (analyzer, "an");
        place (type, 12, 460, 160, 26);
        place (slope, 182, 460, 120, 26);
        place (analyzer, 312, 460, 160, 26);
        anAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, "an", analyzer);

        presets.addItemList ({ "Drums Default", "Kick Punch", "Snare Crack", "Tom Attack", "Hi-Hat Clarity", "Congas" }, 1);
        presets.setTextWhenNothingSelected ("Presets");
        presets.onChange = [this] { p.loadPreset (presets.getSelectedItemIndex()); };
        place (presets, 430, 28, 210, 30);

        button (save, "Guardar", 660, [this] { file (true); });
        button (load, "Cargar", 740, [this] { file (false); });
        button (undoB, "Undo", 820, [this] { p.undo.undo(); });
        button (redoB, "Redo", 900, [this] { p.undo.redo(); });
        toggle (phase, "Fase", 482, 460);
        toggle (power, "ON", 1010, 28);
        phaseAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "inv", phase);
        powerAtt = std::make_unique<APVTS::ButtonAttachment> (p.apvts, "power", power);
        button (peaks, "Reset pico", 0, [this] { hold = 0; });
        peaks.setBounds (1038, 424, 56, 26);

        graph.onSelect = [this] { attach(); };
        attach();
        setResizable (true, true);
        setResizeLimits (825, 480, 1650, 960);
        getConstrainer()->setFixedAspectRatio (1100.0 / 640.0);
        setSize (1100, 640);
        startTimerHz (30);
    }
    ~Editor() override { setLookAndFeel (nullptr); }

    void resized() override { root.setTransform (juce::AffineTransform::scale (getWidth() / 1100.0f)); }

private:
    struct Root : juce::Component
    {
        float l = 0, r = 0, hold = 0;
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff050506));
            g.setGradientFill ({ kRed.darker (1.2f), 0, 0, kPanel, 620, 80, false });
            g.fillRect (0, 0, 1100, 80);
            g.setFont (juce::FontOptions (44.0f, juce::Font::bold | juce::Font::italic));
            g.setColour (juce::Colours::silver);
            g.drawText ("EQ", 20, 6, 70, 48, juce::Justification::left);
            g.setColour (kRed.brighter (0.2f));
            g.drawText ("Perc", 90, 6, 130, 48, juce::Justification::left);
            g.setColour (juce::Colours::white);
            g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            g.drawText ("DIGITAL EQUALIZER FOR DRUMS & PERCUSSION", 20, 56, 360, 16, juce::Justification::left);
            g.drawText ("PERFECT EQ FOR DRUMS & PERCUSSION", 20, 616, 400, 18, juce::Justification::left);
            g.setFont (juce::FontOptions (18.0f, juce::Font::italic));
            g.drawText ("By: Jezoar Martinez", 830, 614, 250, 22, juce::Justification::right);
            for (int c = 0; c < 2; ++c)
            {
                const float db = juce::Decibels::gainToDecibels (c == 0 ? l : r, -60.0f);
                const int h = (int) juce::jlimit (0.0f, 300.0f, (db + 60.0f) * 5.0f);
                g.setColour (db >= 0 ? kRed : juce::Colours::limegreen);
                g.fillRect (1046 + c * 22, 390 - h, 16, h);
            }
            g.setColour (hold >= 1.0f ? kRed : juce::Colours::white);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (juce::String (juce::Decibels::gainToDecibels (hold), 1) + " dB", 1036, 396, 60, 18, juce::Justification::centred);
        }
    };

    void place (juce::Component& c, int x, int y, int w, int h) { root.addAndMakeVisible (c); c.setBounds (x, y, w, h); }
    void button (juce::TextButton& b, const char* text, int x, std::function<void()> fn)
    {
        b.setButtonText (text);
        b.onClick = std::move (fn);
        place (b, x, 28, 74, 30);
    }
    void toggle (juce::TextButton& b, const char* text, int x, int y)
    {
        b.setButtonText (text);
        b.setClickingTogglesState (true);
        place (b, x, y, 70, 28);
    }
    void fill (juce::ComboBox& box, const juce::String& id)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter (id)))
            box.addItemList (c->choices, 1);
    }
    void attach()
    {
        const int fields[] = { Freq, Gain, Q, Dyn, Thr, Ratio, Att, Rel };
        for (int i = 0; i < 8; ++i)
        {
            dynamicAtt[(size_t) i].reset();
            dynamicAtt[(size_t) i] = std::make_unique<APVTS::SliderAttachment> (p.apvts, pid (graph.selected, fields[i]), knobs[(size_t) i]);
        }
        typeAtt.reset();
        slopeAtt.reset();
        typeAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, pid (graph.selected, TypeF), type);
        slopeAtt = std::make_unique<APVTS::ComboBoxAttachment> (p.apvts, pid (graph.selected, Slope), slope);
    }
    void file (bool saving)
    {
        chooser = std::make_unique<juce::FileChooser> ("Preset EQ Perc",
            juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.eqperc");
        const int flags = saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                                 : juce::FileBrowserComponent::openMode;
        chooser->launchAsync (flags | juce::FileBrowserComponent::canSelectFiles, [this, saving] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (f == juce::File()) return;
            if (saving)
            {
                juce::MemoryBlock data;
                p.getStateInformation (data);
                f.withFileExtension ("eqperc").replaceWithData (data.getData(), data.getSize());
            }
            else
            {
                juce::MemoryBlock data;
                if (f.loadFileAsData (data)) p.setStateInformation (data.getData(), (int) data.getSize());
            }
        });
    }
    void timerCallback() override
    {
        root.l = p.peakL.exchange (0);
        root.r = p.peakR.exchange (0);
        hold = std::max ({ hold, root.l, root.r });
        root.hold = hold;
        slope.setEnabled (p.value (graph.selected, TypeF) == LowCut || p.value (graph.selected, TypeF) == HighCut);
        graph.update();
        root.repaint();
    }

    EQPerc& p;
    juce::LookAndFeel_V4 look;
    Root root;
    Graph graph;
    float hold = 0;
    std::array<juce::Slider, 11> knobs;
    std::array<juce::Label, 11> labels;
    juce::ComboBox type, slope, analyzer, presets;
    juce::TextButton save, load, undoB, redoB, phase, power, peaks;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, 8> dynamicAtt;
    std::array<std::unique_ptr<APVTS::SliderAttachment>, 3> fixed;
    std::unique_ptr<APVTS::ComboBoxAttachment> typeAtt, slopeAtt, anAtt;
    std::unique_ptr<APVTS::ButtonAttachment> phaseAtt, powerAtt;
    std::unique_ptr<juce::FileChooser> chooser;
};
