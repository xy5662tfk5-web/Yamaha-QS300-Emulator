#include <JuceHeader.h>
#include <array>

namespace
{
constexpr auto panel = juce::Colour(0xff303943);
constexpr auto panelDark = juce::Colour(0xff202830);
constexpr auto ink = juce::Colour(0xffd9e0e5);
constexpr auto accent = juce::Colour(0xffe5b84b);
constexpr auto lcd = juce::Colour(0xffa9bd9a);

class QS300Editor final : public juce::AudioProcessorEditor
{
public:
    explicit QS300Editor(juce::AudioProcessor& p) : AudioProcessorEditor(p)
    {
        setSize(1000, 610);
        setResizable(true, true);
        setResizeLimits(820, 500, 1400, 850);
    }

    void paint(juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.fillAll(juce::Colour(0xff11171d));
        auto body = b.reduced(12.0f);
        g.setColour(panel);
        g.fillRoundedRectangle(body, 12.0f);
        g.setColour(juce::Colour(0xff65717b));
        g.drawRoundedRectangle(body, 12.0f, 2.0f);

        g.setColour(ink);
        g.setFont(juce::Font(juce::FontOptions(24.0f, juce::Font::bold)));
        g.drawText("YAMAHA", 34, 24, 150, 30, juce::Justification::left);
        g.setFont(juce::Font(juce::FontOptions(31.0f, juce::Font::bold)));
        g.drawText("QS300", 175, 18, 180, 40, juce::Justification::left);
        g.setColour(accent);
        g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
        g.drawText("MUSIC SYNTHESIZER", 178, 49, 180, 16, juce::Justification::left);
        g.setColour(ink.withAlpha(0.65f));
        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        g.drawText("QS300 EMULATOR  •  FRONT PANEL", getWidth() - 300, 28, 260, 20, juce::Justification::right);

        drawDisplay(g);
        drawControlBank(g);
        drawKnobs(g);
        drawKeyboard(g);
        g.setColour(juce::Colour(0xff9aa5ad));
        g.setFont(juce::Font(juce::FontOptions(10.0f)));
        g.drawText("UI PREVIEW — sound engine connection is not enabled in this build",
                   24, getHeight() - 20, getWidth() - 48, 12, juce::Justification::centred);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto x = e.x;
        const auto y = e.y;
        if (y >= 145 && y <= 190)
        {
            const std::array<juce::String, 4> pages { "VOICE", "PERFORMANCE", "MULTI", "EFFECT" };
            const int slot = juce::jlimit(0, 3, (x - 340) / 145);
            if (x >= 340 && x < 920)
                currentPage = pages[static_cast<size_t>(slot)];
            repaint();
        }
    }

private:
    juce::String currentPage { "VOICE" };

    void drawDisplay(juce::Graphics& g)
    {
        auto screen = juce::Rectangle<int>(340, 78, 590, 112);
        g.setColour(juce::Colour(0xff111b20));
        g.fillRoundedRectangle(screen.toFloat(), 5.0f);
        g.setColour(juce::Colour(0xff74816f));
        g.drawRoundedRectangle(screen.toFloat(), 5.0f, 2.0f);
        auto inner = screen.reduced(12);
        g.setColour(lcd);
        g.fillRoundedRectangle(inner.toFloat(), 2.0f);
        g.setColour(juce::Colour(0xff1b2b22));
        g.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
        g.drawText("YAMAHA  QS300", inner.removeFromTop(20), juce::Justification::left);
        g.drawText(currentPage, inner.removeFromTop(22), juce::Justification::left);
        g.setFont(juce::Font(juce::FontOptions(12.0f)));
        g.drawText("PRESET DATA  /  ENGINE NOT CONNECTED", inner.removeFromTop(20), juce::Justification::left);
        g.drawText("Select a page below to preview the panel layout.", inner, juce::Justification::left);
    }

    void drawControlBank(juce::Graphics& g)
    {
        const std::array<juce::String, 4> labels { "VOICE", "PERFORMANCE", "MULTI", "EFFECT" };
        for (int i = 0; i < 4; ++i)
        {
            auto r = juce::Rectangle<int>(340 + i * 145, 205, 132, 34);
            const bool selected = currentPage == labels[static_cast<size_t>(i)];
            g.setColour(selected ? accent : panelDark);
            g.fillRoundedRectangle(r.toFloat(), 4.0f);
            g.setColour(selected ? panelDark : ink);
            g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
            g.drawText(labels[static_cast<size_t>(i)], r, juce::Justification::centred);
        }

        g.setColour(ink.withAlpha(0.8f));
        g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
        g.drawText("MODE / EDIT", 42, 95, 240, 18, juce::Justification::left);
        const std::array<juce::String, 6> buttons { "UTILITY", "EDIT", "COMPARE", "STORE", "EXIT", "ENTER" };
        for (int i = 0; i < 6; ++i)
        {
            auto r = juce::Rectangle<int>(42 + (i % 3) * 88, 124 + (i / 3) * 48, 76, 32);
            g.setColour(panelDark);
            g.fillRoundedRectangle(r.toFloat(), 4.0f);
            g.setColour(ink);
            g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
            g.drawText(buttons[static_cast<size_t>(i)], r, juce::Justification::centred);
        }
    }

    void drawKnobs(juce::Graphics& g)
    {
        const std::array<juce::String, 6> names { "CUTOFF", "RESONANCE", "ATTACK", "RELEASE", "ASSIGN 1", "ASSIGN 2" };
        for (int i = 0; i < 6; ++i)
        {
            const float cx = 92.0f + static_cast<float>(i) * 145.0f;
            const float cy = 335.0f;
            g.setColour(panelDark);
            g.fillEllipse(cx - 31.0f, cy - 31.0f, 62.0f, 62.0f);
            g.setColour(juce::Colour(0xff080d11));
            g.fillEllipse(cx - 24.0f, cy - 24.0f, 48.0f, 48.0f);
            g.setColour(accent);
            g.drawLine(cx, cy - 22.0f, cx + 10.0f, cy - 7.0f, 3.0f);
            g.setColour(ink);
            g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
            g.drawText(names[static_cast<size_t>(i)], static_cast<int>(cx - 58.0f), 380, 116, 18, juce::Justification::centred);
        }
    }

    void drawKeyboard(juce::Graphics& g)
    {
        auto area = juce::Rectangle<int>(28, 430, getWidth() - 56, 132);
        g.setColour(panelDark);
        g.fillRoundedRectangle(area.toFloat(), 5.0f);
        const int count = 52;
        const float keyW = static_cast<float>(area.getWidth()) / static_cast<float>(count);
        for (int i = 0; i < count; ++i)
        {
            auto key = juce::Rectangle<float>(static_cast<float>(area.getX()) + static_cast<float>(i) * keyW,
                                               static_cast<float>(area.getY()) + 5.0f,
                                               keyW - 1.0f, 112.0f);
            g.setColour(juce::Colour(0xffe8e8e2));
            g.fillRoundedRectangle(key, 2.0f);
            g.setColour(juce::Colour(0xff30343a));
            g.drawRoundedRectangle(key, 2.0f, 1.0f);
            const int note = i % 12;
            if (note == 1 || note == 3 || note == 6 || note == 8 || note == 10)
            {
                auto black = juce::Rectangle<float>(key.getX() + keyW * 0.62f, key.getY(),
                                                      keyW * 0.58f, 67.0f);
                g.setColour(juce::Colour(0xff10151a));
                g.fillRoundedRectangle(black, 2.0f);
            }
        }
    }
};

class QS300Processor final : public juce::AudioProcessor
{
public:
    QS300Processor()
        : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true))
    {}

    const juce::String getName() const override { return "Yamaha QS300"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        // Deliberately silent until the verified QS300 renderer is connected.
        buffer.clear();
    }
    juce::AudioProcessorEditor* createEditor() override { return new QS300Editor(*this); }
    bool hasEditor() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "QS300"; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
};

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new QS300Processor();
}
