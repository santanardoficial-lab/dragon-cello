#include <juce_audio_utils/juce_audio_utils.h>
#include "BinaryData.h"

// Order: dyn, vib, attack, release, bright, bow, body, vibrate, reverb, volume, position
static const int N = 11;
static const char* IDS[N]   = {"dyn","vib","att","rel","bri","bow","body","rate","rev","vol","pos"};
static const char* NAMES[N] = {"Dinámica","Vibrato","Ataque","Liberación","Brillo","Arco","Cuerpo","Vel. Vibrato","Reverb","Volumen","Posición"};
struct Preset { const char* name; float v[N]; };
static const Preset PRESETS[] = {
 {"Solo Expresivo",   {.7f,.45f,.20f,.35f,.55f,.30f,.60f,.50f,.25f,.75f,.50f}},
 {"Legato Cine",      {.6f,.35f,.45f,.55f,.45f,.20f,.70f,.45f,.45f,.75f,.45f}},
 {"Sul Tasto Suave",  {.4f,.30f,.55f,.60f,.30f,.15f,.60f,.40f,.40f,.80f,.10f}},
 {"Sul Ponticello",   {.7f,.20f,.15f,.25f,.80f,.55f,.45f,.50f,.25f,.65f,.95f}},
 {"Marcato",          {.9f,.25f,.02f,.15f,.65f,.50f,.65f,.55f,.25f,.70f,.60f}},
 {"Staccato",         {.85f,.05f,.00f,.03f,.60f,.45f,.60f,.50f,.30f,.75f,.55f}},
 {"Épico Dragón",     {1.f,.50f,.25f,.60f,.70f,.35f,.85f,.55f,.60f,.70f,.60f}},
 {"Lamento",          {.5f,.70f,.50f,.70f,.40f,.25f,.70f,.35f,.55f,.75f,.35f}}};

using Params = std::array<std::atomic<float>*, N>;
struct Shared { float dyn = .7f, expr = 1.f; };

struct Sound : juce::SynthesiserSound {
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

// Bowed string: band-limited saw + bow noise -> wooden body resonances -> tone filter
struct Voice : juce::SynthesiserVoice {
    Params& p; Shared& s;
    juce::ADSR env; juce::Random rnd;
    juce::IIRFilter body[3], tone, noiseBP;
    double phase = 0, lfo = 0; float vel = 0, bend = 0, dyn = 0, age = 0, note = 48;
    Voice (Params& pr, Shared& sh) : p (pr), s (sh) {}
    bool canPlaySound (juce::SynthesiserSound*) override { return true; }
    float v (int i) const { return p[(size_t) i]->load(); }

    void startNote (int n, float velocity, juce::SynthesiserSound*, int wheel) override {
        note = (float) n; vel = velocity; age = 0; phase = 0; dyn = s.dyn;
        pitchWheelMoved (wheel);
        for (auto& f : body) f.reset();
        tone.reset(); noiseBP.reset();
        env.setSampleRate (getSampleRate());
        env.setParameters ({0.01f + v(2) * 1.2f, 0.1f, 0.95f, 0.05f + v(3) * 2.0f});
        env.noteOn();
    }
    void stopNote (float, bool tail) override {
        if (tail) env.noteOff(); else { env.reset(); clearCurrentNote(); }
    }
    void pitchWheelMoved (int w) override { bend = (w - 8192) / 8192.0f * 2.0f; }
    void controllerMoved (int, int) override {}

    static float blep (double t, double dt) {
        if (t < dt)     { t /= dt;           return (float) (t + t - t * t - 1.0); }
        if (t > 1 - dt) { t = (t - 1) / dt;  return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }

    using juce::SynthesiserVoice::renderNextBlock;
    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override {
        if (! isVoiceActive()) return;
        const double sr = getSampleRate();
        const float pos = v(10), g = 1.0f + v(6) * 2.5f;
        const float freqs[3] = {110.f, 230.f, 480.f};
        for (int i = 0; i < 3; ++i)
            body[i].setCoefficients (juce::IIRCoefficients::makePeakFilter (sr, freqs[i], 2.5, g));
        const float cut = 500.f + v(4) * 3500.f + dyn * vel * 2500.f + pos * 3000.f;
        tone.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, juce::jmin ((double) cut, sr * .45)));
        noiseBP.setCoefficients (juce::IIRCoefficients::makeBandPass (sr, 1800.0 + pos * 2000.0, 0.8));

        for (int k = start; k < start + num; ++k) {
            age += (float) (1.0 / sr);
            dyn += (s.dyn - dyn) * 0.001f;
            lfo += (3.5 + v(7) * 4.0) / sr; lfo -= std::floor (lfo);
            const float depth = v(1) * 0.45f * juce::jlimit (0.f, 1.f, (age - .2f) * 2.f);
            const float semis = note + bend + depth * (float) std::sin (lfo * juce::MathConstants<double>::twoPi);
            const double dt = 440.0 * std::pow (2.0, (semis - 69.0) / 12.0) / sr;
            phase += dt; if (phase >= 1) phase -= 1;
            float x = (float) (2 * phase - 1) - blep (phase, dt);
            x += noiseBP.processSingleSampleRaw (rnd.nextFloat() * 2 - 1) * v(5) * 0.8f;
            for (auto& f : body) x = f.processSingleSampleRaw (x);
            x = tone.processSingleSampleRaw (x);
            x *= env.getNextSample() * (0.15f + 0.85f * dyn) * (0.3f + 0.7f * vel) * s.expr * 0.12f;
            for (int c = 0; c < out.getNumChannels(); ++c) out.addSample (c, k, x);
            if (! env.isActive()) { clearCurrentNote(); break; }
        }
    }
};

static juce::AudioProcessorValueTreeState::ParameterLayout layout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (int i = 0; i < N; ++i)
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID {IDS[i], 1},
               juce::String::fromUTF8 (NAMES[i]), 0.0f, 1.0f, PRESETS[0].v[i]));
    return l;
}

struct Processor : juce::AudioProcessor {
    juce::AudioProcessorValueTreeState state {*this, nullptr, "DC", layout()};
    Params p; Shared shared; juce::Synthesiser synth; juce::Reverb reverb;
    int program = 0; float lastDyn = -1;

    Processor() : AudioProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {
        for (int i = 0; i < N; ++i) p[(size_t) i] = state.getRawParameterValue (IDS[i]);
        synth.addSound (new Sound());
        for (int i = 0; i < 12; ++i) synth.addVoice (new Voice (p, shared));
    }
    void prepareToPlay (double sr, int) override { synth.setCurrentPlaybackSampleRate (sr); reverb.setSampleRate (sr); reverb.reset(); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& b) const override { return b.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi) override {
        juce::ScopedNoDenormals nd;
        buf.clear();
        const float d = p[0]->load();
        if (d != lastDyn) { shared.dyn = lastDyn = d; }
        for (const auto meta : midi) {
            const auto m = meta.getMessage();
            if (m.isControllerOfType (1))  shared.dyn  = m.getControllerValue() / 127.f;
            if (m.isControllerOfType (11)) shared.expr = m.getControllerValue() / 127.f;
        }
        synth.renderNextBlock (buf, midi, 0, buf.getNumSamples());
        juce::Reverb::Parameters r;
        r.roomSize = 0.82f; r.damping = 0.4f; r.width = 1.0f;
        r.wetLevel = p[8]->load() * 0.45f; r.dryLevel = 0.8f;
        reverb.setParameters (r);
        reverb.processStereo (buf.getWritePointer (0), buf.getWritePointer (1), buf.getNumSamples());
        buf.applyGain (p[9]->load() * 1.3f);
    }

    int getNumPrograms() override { return (int) std::size (PRESETS); }
    int getCurrentProgram() override { return program; }
    const juce::String getProgramName (int i) override { return juce::String::fromUTF8 (PRESETS[i].name); }
    void changeProgramName (int, const juce::String&) override {}
    void setCurrentProgram (int i) override {
        program = juce::jlimit (0, getNumPrograms() - 1, i);
        for (int k = 0; k < N; ++k) state.getParameter (IDS[k])->setValueNotifyingHost (PRESETS[program].v[k]);
    }
    void getStateInformation (juce::MemoryBlock& mb) override {
        auto t = state.copyState(); t.setProperty ("program", program, nullptr);
        if (auto xml = t.createXml()) copyXmlToBinary (*xml, mb);
    }
    void setStateInformation (const void* data, int size) override {
        if (auto xml = getXmlFromBinary (data, size)) {
            auto t = juce::ValueTree::fromXml (*xml);
            program = t.getProperty ("program", 0);
            state.replaceState (t);
        }
    }
    const juce::String getName() const override { return "Dragon Cello PRO"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
};

// Knobs drawn exactly over the ones in the artwork (image coordinates 1376 x 1143)
struct Look : juce::LookAndFeel_V4 {
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float t, float a0, float a1, juce::Slider&) override {
        auto r = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5);
        const auto c = r.getCentre(); const float rad = r.getWidth() / 2, a = a0 + t * (a1 - a0);
        g.setColour (juce::Colour (0xffeef1f6)); g.fillEllipse (r.expanded (4));
        juce::Path arc; arc.addCentredArc (c.x, c.y, rad, rad, 0, a0, a, true);
        g.setColour (juce::Colour (0xff1478ff)); g.strokePath (arc, juce::PathStrokeType (5));
        g.setGradientFill ({juce::Colours::white, c.x, r.getY(), juce::Colour (0xff8d95a3), c.x, r.getBottom(), false});
        g.fillEllipse (r.reduced (8));
        g.setColour (juce::Colour (0xff152238));
        g.drawLine ({c.getPointOnCircumference (rad * .3f, a), c.getPointOnCircumference (rad - 9, a)}, 3);
    }
};

struct Content : juce::Component {
    Look look; juce::Image bg = juce::ImageCache::getFromMemory (BinaryData::ui_png, BinaryData::ui_pngSize);
    juce::Slider knob[N]; juce::ComboBox presets;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att[N];

    Content (Processor& proc) {
        const int cx[4] = {380, 586, 790, 995};
        for (int i = 0; i < N; ++i) {
            auto& k = knob[i];
            k.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            k.setPopupDisplayEnabled (true, false, this);
            if (i == 10) {
                k.setSliderStyle (juce::Slider::LinearVertical);
                k.setColour (juce::Slider::trackColourId, juce::Colour (0xff1478ff));
                k.setColour (juce::Slider::backgroundColourId, juce::Colour (0xff16337a));
                k.setBounds (1215, 825, 64, 205);
            } else {
                k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                k.setLookAndFeel (&look);
                if (i < 2) k.setBounds (juce::Rectangle<int> (94, 94).withCentre ({140, i == 0 ? 866 : 992}));
                else       k.setBounds (juce::Rectangle<int> (80, 80).withCentre ({cx[(i - 2) % 4], i < 6 ? 868 : 994}));
            }
            addAndMakeVisible (k);
            att[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.state, IDS[i], k);
        }
        for (int i = 0; i < proc.getNumPrograms(); ++i) presets.addItem (proc.getProgramName (i), i + 1);
        presets.setSelectedId (proc.program + 1, juce::dontSendNotification);
        presets.onChange = [this, &proc] { proc.setCurrentProgram (presets.getSelectedId() - 1); };
        presets.setBounds (300, 728, 280, 36);
        addAndMakeVisible (presets);
        setSize (1376, 1143);
    }
    ~Content() override { for (auto& k : knob) k.setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override {
        g.drawImageAt (bg, 0, 0);
        g.setFont (juce::Font (juce::FontOptions (26.0f, juce::Font::bold)));
        g.setColour (juce::Colour (0xff0b2a6b));
        g.drawText ("PRO  —  BY DRAGON", 250, 530, 360, 30, juce::Justification::centred);
        g.setFont (juce::Font (juce::FontOptions (22.0f)));
        for (int i = 2; i < 10; ++i) {   // cover the "None" labels
            auto r = juce::Rectangle<int> (150, 28).withCentre ({knob[i].getBounds().getCentreX(), i < 6 ? 922 : 1051});
            g.setColour (juce::Colour (0xffeef1f6)); g.fillRect (r);
            g.setColour (juce::Colour (0xff111111));
            g.drawText (juce::String::fromUTF8 (NAMES[i]), r, juce::Justification::centred);
        }
    }
};

struct Editor : juce::AudioProcessorEditor {
    Content content;
    Editor (Processor& p) : AudioProcessorEditor (p), content (p) {
        addAndMakeVisible (content);
        setResizable (true, true);
        setResizeLimits (688, 572, 1376, 1143);
        getConstrainer()->setFixedAspectRatio (1376.0 / 1143.0);
        setSize (860, 714);
    }
    void resized() override { content.setTransform (juce::AffineTransform::scale (getWidth() / 1376.0f)); }
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
