#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

static AudioProcessorValueTreeState::ParameterLayout layout()
{
    AudioProcessorValueTreeState::ParameterLayout l;
    auto add = [&l](const char* id, const char* name, float lo, float hi, float def) {
        l.add(std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, name,
                                                    NormalisableRange<float>(lo, hi), def));
    };
    add("drive", "Drive %", 0, 100, 40);
    add("decay", "Decay s", 0.2f, 6, 3.0f);
    add("punch", "Pitch Punch st", 0, 36, 14);
    add("time", "Punch Time ms", 5, 150, 45);
    add("click", "Click %", 0, 100, 15);
    add("tone", "Tone Hz", 150, 8000, 3000);
    add("asym", "Grit %", 0, 100, 83);
    add("sustain", "Sustain %", 0, 100, 60);
    add("release", "Release ms", 5, 1000, 60);
    add("glide", "Glide ms", 0, 400, 60);
    add("sub", "Clean Sub %", 0, 100, 0);
    add("tune", "Tune st", -12, 12, 0);
    add("loud", "Loudness dB", 0, 18, 3);
    add("vol", "Volume %", 0, 100, 80);
    l.add(std::make_unique<AudioParameterChoice>(ParameterID{"mode", 1}, "Distortion",
          StringArray{"Saturate", "Hard Clip", "Foldback"}, 0));
    return l;
}

struct Preset { const char* name; float v[14]; int mode; };
static const char* ids[14] = {"drive","decay","punch","time","click","tone","vol","asym","sustain","release","glide","sub","tune","loud"};
static const Preset presets[] = {
    {"Track Match", {40,3,14,45,15,3000,80,83,60,60,60,0,0,3}, 0},
    {"Clean Sub",   {0,2,12,40,0,8000,85,0,30,60,0,0,0,0}, 0},
    {"Hard Knock",  {65,1.2f,22,35,45,5000,80,40,0,40,0,20,0,8}, 1},
    {"Long Slide",  {45,5,8,60,10,2500,80,60,80,150,180,25,0,4}, 0},
    {"Blown Out",   {95,2.5f,24,30,60,6500,70,70,50,60,40,30,0,12}, 1},
    {"Growl",       {60,3,10,60,20,2500,75,20,70,80,90,35,0,3}, 2}};

class Editor : public AudioProcessorEditor
{
public:
    Editor(AudioProcessor& p, AudioProcessorValueTreeState& s) : AudioProcessorEditor(p), state(s)
    {
        for (auto* id : ids)
        {
            auto* param = state.getParameter(id);
            if (param == nullptr) continue;
            auto* k = knobs.add(new Slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow));
            auto* n = names.add(new Label({}, param->getName(32)));
            n->setJustificationType(Justification::centred);
            addAndMakeVisible(k); addAndMakeVisible(n);
            attach.push_back(std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(state, id, *k));
        }
        mode.addItemList({"Saturate", "Hard Clip", "Foldback"}, 1);
        modeAttach = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment>(state, "mode", mode);
        for (int i = 0; i < numElementsInArray(presets); ++i) preset.addItem(presets[i].name, i + 1);
        preset.setTextWhenNothingSelected("Choose a preset");
        preset.onChange = [this] {
            const int i = preset.getSelectedId() - 1;
            if (i < 0) return;
            for (int j = 0; j < 14; ++j) set(ids[j], presets[i].v[j]);
            set("mode", (float) presets[i].mode);
        };
        addAndMakeVisible(preset); addAndMakeVisible(mode);
        setSize(600, 390);
    }
    void paint(Graphics& g) override { g.fillAll(Colour(0xff26282b)); }
    void resized() override
    {
        preset.setBounds(10, 10, 285, 30);
        mode.setBounds(305, 10, 285, 30);
        for (int i = 0; i < knobs.size(); ++i)
        {
            const int x = 10 + (i % 5) * 116, ky = 50 + (i / 5) * 112;
            names[i]->setBounds(x, ky, 116, 18);
            knobs[i]->setBounds(x, ky + 18, 116, 90);
        }
    }
private:
    void set(const char* id, float value)
    {
        if (auto* p = state.getParameter(id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost(p->convertTo0to1(value));
            p->endChangeGesture();
        }
    }
    AudioProcessorValueTreeState& state;
    OwnedArray<Slider> knobs;
    OwnedArray<Label> names;
    std::vector<std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment>> attach;
    ComboBox preset, mode;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> modeAttach;
};

class Drive808 : public AudioProcessor
{
public:
    Drive808() : AudioProcessor(BusesProperties().withOutput("Output", AudioChannelSet::stereo(), true)),
                 params(*this, nullptr, "P", layout()) {}

    void prepareToPlay(double rate, int) override { sr = rate; amp = y = z = 0; pitch = 60; env = 0; note = -1; t = 1e9; }
    void releaseResources() override {}

    void processBlock(AudioBuffer<float>& buf, MidiBuffer& midi) override
    {
        ScopedNoDenormals noDenormals;
        buf.clear();
        int pos = 0;
        for (const auto m : midi)
        {
            render(buf, pos, m.samplePosition);
            pos = m.samplePosition;
            const auto msg = m.getMessage();
            if (msg.isNoteOn())
            {
                const bool slide = held && get("glide") > 0;
                note = msg.getNoteNumber();
                if (! slide)
                {
                    pitch = note;
                    if (amp < 0.001) phase = 0;
                    level = msg.getFloatVelocity();
                    env = level;
                    t = 0;
                }
                held = true;
            }
            else if (msg.isNoteOff() && msg.getNoteNumber() == note) held = false;
            else if (msg.isAllNotesOff() || msg.isAllSoundOff()) held = false;
        }
        render(buf, pos, buf.getNumSamples());
    }

    AudioProcessorEditor* createEditor() override { return new Editor(*this, params); }
    bool hasEditor() const override { return true; }
    const String getName() const override { return "808 Drive"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    void getStateInformation(MemoryBlock& d) override
    {
        if (auto xml = params.copyState().createXml()) copyXmlToBinary(*xml, d);
    }
    void setStateInformation(const void* d, int size) override
    {
        if (auto xml = getXmlFromBinary(d, size)) params.replaceState(ValueTree::fromXml(*xml));
    }

private:
    float get(const char* id) const { return params.getRawParameterValue(id)->load(); }

    void render(AudioBuffer<float>& buf, int from, int to)
    {
        if (note < 0) return;
        const double drive = get("drive") / 100.0, decay = get("decay"), punch = get("punch");
        const double time = get("time") / 1000.0, click = get("click") / 200.0;
        const double vol = 0.89 * get("vol") / 100.0;
        const double g = 1.0 + drive * drive * 30.0;
        const double a = 1.0 - std::exp(-MathConstants<double>::twoPi * get("tone") / sr);
        const double asym = 0.36 * get("asym") / 100.0, sustain = get("sustain") / 100.0;
        const double release = get("release") / 1000.0, sub = get("sub") / 100.0;
        const double glide = 1.0 - std::exp(-1.0 / (jmax(1.0f, get("glide")) / 3000.0 * sr));
        const double loud = Decibels::decibelsToGain((double) get("loud"));
        const double tune = get("tune");
        const int mode = (int) get("mode");

        for (int i = from; i < to; ++i)
        {
            const double floor_ = held ? sustain * level : 0.0;
            env = floor_ + (env - floor_) * std::exp(-(held ? 4.5 / decay : 4.5 / release) / sr);
            pitch += (note - pitch) * glide;
            const double freq = 440.0 * std::pow(2.0, (pitch + tune - 69.0) / 12.0);
            amp += (env - amp) * (1.0 - std::exp(-1.0 / (0.001 * sr)));
            phase += MathConstants<double>::twoPi * freq * std::pow(2.0, punch / 12.0 * std::exp(-t / time)) / sr;
            phase = std::fmod(phase, MathConstants<double>::twoPi);
            double x = std::sin(phase) * amp
                     + (random.nextDouble() * 2.0 - 1.0) * click * env * std::exp(-t / 0.003);
            if (drive > 0)
            {
                const double v = x * g + asym * amp;
                x = mode == 0 ? (std::tanh(v) - std::tanh(asym * amp)) / std::tanh(g)
                  : mode == 1 ? jlimit(-1.0, 1.0, v) - jlimit(-1.0, 1.0, asym * amp)
                              : std::sin(jmin(g, 6.0) * x * 1.4 + asym * amp) - std::sin(asym * amp);
            }
            y += a * (x - y);
            z += a * (y - z);
            t += 1.0 / sr;
            for (int ch = 0; ch < buf.getNumChannels(); ++ch)
                buf.setSample(ch, i, (float) (jlimit(-1.0, 1.0, (z + sub * std::sin(phase) * amp) * loud) * vol));
        }
    }

    AudioProcessorValueTreeState params;
    Random random;
    double sr = 44100, phase = 0, env = 0, amp = 0, y = 0, z = 0, t = 1e9;
    int note = -1;
    double pitch = 60, level = 1;
    bool held = false;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Drive808(); }
