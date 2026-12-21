#include <JuceHeader.h>
#include <QS300PanelBinaryData.h>

#include "qs300/firmware_rom_set.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{
constexpr double kPanelAspect = 510.0 / 180.0;
constexpr float kViewX = 40.0f;
constexpr float kViewY = 16.0f;
constexpr float kViewW = 510.0f;
constexpr float kViewH = 180.0f;

juce::AudioProcessorValueTreeState::ParameterLayout makeParameterLayout()
{
    using Param = juce::RangedAudioParameter;
    std::vector<std::unique_ptr<Param>> params;
    auto addInt = [&params](const juce::String& id, const juce::String& name,
                            int minimum, int maximum, int initial) {
        params.push_back(std::make_unique<juce::AudioParameterInt>(
            juce::ParameterID{id, 1}, name, minimum, maximum, initial));
    };

    addInt("bank_msb", "Bank MSB", 0, 127, 0);
    addInt("bank_lsb", "Bank LSB", 0, 127, 0);
    addInt("program", "Program", 0, 127, 0);
    addInt("cutoff", "Cutoff", 0, 127, 64);
    addInt("resonance", "Resonance", 0, 127, 0);
    addInt("attack", "Attack", 0, 127, 64);
    addInt("release", "Release", 0, 127, 64);
    addInt("assign1", "Assign 1", 0, 127, 64);
    addInt("assign2", "Assign 2", 0, 127, 64);
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& parameter : params)
        layout.add(std::move(parameter));
    return layout;
}

class QS300Processor final : public juce::AudioProcessor
{
public:
    QS300Processor()
        : AudioProcessor(BusesProperties().withOutput(
              "Output", juce::AudioChannelSet::stereo(), true)),
          parameters(*this, nullptr, "QS300_STATE", makeParameterLayout())
    {
    }

    const juce::String getName() const override { return "Yamaha QS300"; }

    void prepareToPlay(double, int) override {}
    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals noDenormals;

        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();
            if (message.isNoteOn())
            {
                m_lastMidiNote.store(message.getNoteNumber(), std::memory_order_relaxed);
                m_lastVelocity.store(message.getVelocity(), std::memory_order_relaxed);
                m_midiEvents.fetch_add(1, std::memory_order_relaxed);
            }
            else if (message.isNoteOff())
            {
                m_lastMidiNote.store(-1, std::memory_order_relaxed);
                m_midiEvents.fetch_add(1, std::memory_order_relaxed);
            }
            else if (message.isController())
            {
                if (message.getControllerNumber() == 0)
                    setIntegerParameter("bank_msb", message.getControllerValue());
                else if (message.getControllerNumber() == 32)
                    setIntegerParameter("bank_lsb", message.getControllerValue());
            }
            else if (message.isProgramChange())
            {
                setIntegerParameter("program", message.getProgramChangeNumber());
            }
        }

        // The verified ROM set is retained in the processor and its 4-MiB
        // Wave ROM is ready for the QS300 voice translator. The full H8
        // command/Voice->SWP00 register path is not yet implemented, so we
        // deliberately do not synthesize a substitute tone here.
        buffer.clear();
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 128; }
    int getCurrentProgram() override { return integerParameter("program"); }
    void setCurrentProgram(int index) override { setIntegerParameter("program", juce::jlimit(0, 127, index)); }
    const juce::String getProgramName(int index) override
    {
        return "Program " + juce::String(juce::jlimit(0, 127, index) + 1).paddedLeft('0', 3);
    }
    void changeProgramName(int, const juce::String&) override {}

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    void getStateInformation(juce::MemoryBlock& destination) override
    {
        auto tree = parameters.copyState();
        if (m_romPath.isNotEmpty())
            tree.setProperty("qs300RomFolder", m_romPath, nullptr);
        if (auto xml = tree.createXml())
            copyXmlToBinary(*xml, destination);
    }

    void setStateInformation(const void* data, int sizeInBytes) override
    {
        if (auto xml = getXmlFromBinary(data, sizeInBytes))
        {
            auto tree = juce::ValueTree::fromXml(*xml);
            if (tree.isValid() && tree.hasType(parameters.state.getType()))
            {
                m_romPath = tree.getProperty("qs300RomFolder").toString();
                tree.removeProperty("qs300RomFolder", nullptr);
                parameters.replaceState(tree);
            }
        }
    }

    juce::AudioProcessorValueTreeState parameters;

    void setIntegerParameter(const juce::String& id, int value)
    {
        if (auto* parameter = parameters.getParameter(id))
        {
            const auto range = parameter->getNormalisableRange();
            const auto constrained = juce::jlimit(
                static_cast<int>(std::ceil(range.start)),
                static_cast<int>(std::floor(range.end)), value);
            parameter->setValueNotifyingHost(
                parameter->convertTo0to1(static_cast<float>(constrained)));
        }
    }

    int integerParameter(const juce::String& id) const
    {
        if (const auto* raw = parameters.getRawParameterValue(id))
            return juce::roundToInt(raw->load(std::memory_order_relaxed));
        return 0;
    }

    float floatParameter(const juce::String& id) const
    {
        if (const auto* raw = parameters.getRawParameterValue(id))
            return raw->load(std::memory_order_relaxed);
        return 0.0f;
    }

    bool loadFirmwareDirectory(const juce::File& directory)
    {
        std::string error;
        const bool ok = m_roms.load_directory(
            std::filesystem::path(directory.getFullPathName().toStdString()), error);
        m_romState.store(ok ? 1 : -1, std::memory_order_release);
        m_romMessage = ok ? juce::String(m_roms.status().message)
                          : juce::String(error);
        if (ok)
            m_romPath = directory.getFullPathName();
        return ok;
    }

    int romState() const noexcept { return m_romState.load(std::memory_order_acquire); }
    juce::String romMessage() const { return m_romMessage; }
    juce::String romFolder() const { return m_romPath; }
    int lastMidiNote() const noexcept { return m_lastMidiNote.load(std::memory_order_relaxed); }
    int lastVelocity() const noexcept { return m_lastVelocity.load(std::memory_order_relaxed); }
    std::uint32_t midiEventCount() const noexcept { return m_midiEvents.load(std::memory_order_relaxed); }

private:
    qs300::FirmwareRomSet m_roms;
    std::atomic<int> m_romState{0}; // 0 = not loaded, 1 = verified, -1 = validation error
    std::atomic<int> m_lastMidiNote{-1};
    std::atomic<int> m_lastVelocity{0};
    std::atomic<std::uint32_t> m_midiEvents{0};
    juce::String m_romMessage{"ROM SET NOT LOADED"};
    juce::String m_romPath;
};

class QS300Editor final : public juce::AudioProcessorEditor
{
public:
    explicit QS300Editor(QS300Processor& owner)
        : AudioProcessorEditor(owner), processor(owner)
    {
        setSize(1440, 508);
        setResizable(true, true);
        setResizeLimits(1020, 360, 2040, 720);
        getConstrainer()->setFixedAspectRatio(kPanelAspect);

        const auto svgData = juce::String::fromUTF8(
            BinaryData::qs300_front_panel_3d_svg,
            BinaryData::qs300_front_panel_3d_svgSize);
        if (auto xml = juce::XmlDocument::parse(svgData))
            panel.reset(juce::Drawable::createFromSVG(*xml));

        setWantsKeyboardFocus(true);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff10161b));
        if (panel != nullptr)
        {
            panel->drawWithin(g, getLocalBounds().toFloat(),
                              juce::RectanglePlacement::stretchToFit, 1.0f);
            drawLcdOverlay(g);
        }
        else
        {
            g.setColour(juce::Colours::white);
            g.drawFittedText("QS300 SVG panel could not be loaded",
                             getLocalBounds(), juce::Justification::centred, 1);
        }
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            showPanelMenu();
            return;
        }

        const auto p = toSvg(event.position);
        // The eight function keys select the corresponding editor control;
        // F1-F6 map to the six on-panel sound controls.
        if (p.y >= 79.5f && p.y <= 85.8f && p.x >= 256.0f && p.x <= 342.0f)
        {
            const auto slot = juce::jlimit(0, 7,
                static_cast<int>((p.x - 256.0f) / (86.0f / 8.0f)));
            selectedControl = slot < 6 ? slot : selectedControl;
        }

        // The large encoder is the value control for the selected F-key.
        if (distance(p, {413.4f, 72.3f}) < 11.0f)
        {
            draggingEncoder = true;
            lastDragY = event.position.y;
        }
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (!draggingEncoder)
            return;

        const auto delta = lastDragY - event.position.y;
        lastDragY = event.position.y;
        if (std::abs(delta) < 0.1f)
            return;

        if (selectedControl < 6)
        {
            const auto step = juce::jlimit(-12, 12, juce::roundToInt(delta * 0.55f));
            const int current = processor.integerParameter(controlIds[static_cast<std::size_t>(selectedControl)]);
            processor.setIntegerParameter(controlIds[static_cast<std::size_t>(selectedControl)],
                                           juce::jlimit(0, 127, current + step));
        }
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        draggingEncoder = false;
    }

    void mouseWheelMove(const juce::MouseEvent& event,
                        const juce::MouseWheelDetails& wheel) override
    {
        const auto p = toSvg(event.position);
        if (distance(p, {413.4f, 72.3f}) < 12.0f)
        {
            const int delta = wheel.deltaY > 0.0f ? 1 : -1;
            processor.setIntegerParameter(
                "program", juce::jlimit(0, 127, processor.integerParameter("program") + delta));
        }
        else if (selectedControl < 6)
        {
            const int delta = wheel.deltaY > 0.0f ? 1 : -1;
            const auto id = controlIds[static_cast<std::size_t>(selectedControl)];
            processor.setIntegerParameter(id,
                juce::jlimit(0, 127, processor.integerParameter(id) + delta));
        }
        repaint();
    }

private:
    QS300Processor& processor;
    std::unique_ptr<juce::Drawable> panel;
    std::unique_ptr<juce::FileChooser> chooser;
    int selectedControl{};
    bool draggingEncoder{};
    float lastDragY{};

    static constexpr std::array<const char*, 6> controlIds{
        "cutoff", "resonance", "attack", "release", "assign1", "assign2"
    };

    juce::Point<float> toSvg(juce::Point<float> point) const
    {
        const auto sx = static_cast<float>(getWidth()) / kViewW;
        const auto sy = static_cast<float>(getHeight()) / kViewH;
        return {kViewX + point.x / sx, kViewY + point.y / sy};
    }

    static float distance(juce::Point<float> a, juce::Point<float> b)
    {
        return a.getDistanceFrom(b);
    }

    void drawLcdOverlay(juce::Graphics& g)
    {
        const auto sx = static_cast<float>(getWidth()) / kViewW;
        const auto sy = static_cast<float>(getHeight()) / kViewH;
        auto mapRect = [sx, sy](float x, float y, float w, float h) {
            return juce::Rectangle<float>((x - kViewX) * sx,
                                          (y - kViewY) * sy,
                                          w * sx, h * sy);
        };

        g.setColour(juce::Colour(0xff20351d));
        g.setFont(juce::Font(juce::FontOptions(3.2f * sy, juce::Font::bold)));
        g.drawText("QS300   VOICE", mapRect(270.0f, 52.2f, 57.5f, 5.5f),
                   juce::Justification::left, false);

        juce::String line;
        if (processor.romState() == 1)
            line = "ROM VERIFIED - VOICE MAP PENDING";
        else if (processor.romState() < 0)
            line = "ROM ERROR - CHECK FOLDER";
        else
            line = "LOAD ORIGINAL QS300 ROM SET";

        if (processor.lastMidiNote() >= 0)
            line = "MIDI NOTE " + juce::String(processor.lastMidiNote())
                + "  PROG " + juce::String(processor.integerParameter("program") + 1).paddedLeft('0', 3);

        g.setFont(juce::Font(juce::FontOptions(2.25f * sy)));
        g.drawFittedText(line, mapRect(270.0f, 59.0f, 57.5f, 6.0f),
                         juce::Justification::left, 1, 0.86f);
    }

    void showPanelMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(1, "Load QS300 firmware ROM folder...");
        menu.addItem(2, "Show ROM validation status");
        menu.addSeparator();
        menu.addItem(3, "Reset program to 001");

        juce::Component::SafePointer<QS300Editor> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
            [safeThis](int result) {
                if (safeThis == nullptr)
                    return;
                if (result == 1)
                    safeThis->chooseFirmwareFolder();
                else if (result == 2)
                    safeThis->showRomStatus();
                else if (result == 3)
                    safeThis->processor.setIntegerParameter("program", 0);
                safeThis->repaint();
            });
    }

    void chooseFirmwareFolder()
    {
        chooser = std::make_unique<juce::FileChooser>(
            "Select the extracted QS300 ROM folder",
            processor.romFolder().isNotEmpty() ? juce::File(processor.romFolder())
                                               : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*");
        juce::Component::SafePointer<QS300Editor> safeThis(this);
        chooser->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& fileChooser) {
                if (safeThis == nullptr)
                    return;
                const auto folder = fileChooser.getResult();
                if (folder.isDirectory() && !safeThis->processor.loadFirmwareDirectory(folder))
                    safeThis->showRomStatus();
                safeThis->repaint();
            });
    }

    void showRomStatus()
    {
        const auto message = processor.romMessage();
        juce::AlertWindow::showMessageBoxAsync(
            processor.romState() == 1 ? juce::MessageBoxIconType::InfoIcon
                                      : juce::MessageBoxIconType::WarningIcon,
            "QS300 firmware status", message);
    }
};

juce::AudioProcessorEditor* QS300Processor::createEditor()
{
    return new QS300Editor(*this);
}

} // namespace

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new QS300Processor();
}
