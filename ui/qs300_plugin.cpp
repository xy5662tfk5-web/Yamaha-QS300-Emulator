#include <JuceHeader.h>
#include <QS300PanelBinaryData.h>

#include "qs300/firmware_rom_set.hpp"
#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_output_scale.hpp"
#include "qs300/swp00_h8_effect_runtime.hpp"
#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"
#include "qs300/swp00_h8_part_meg_effect_refresh.hpp"
#include "qs300/swp00_h8_part_meg_selector_resolver.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace
{
struct QS300H8RuntimeSession final {
    qs300::Swp00H8RuntimeRamSnapshot ram;
    qs300::Swp00H8EffectRuntime runtime;
    qs300::Swp00H8PartMegSelectorResolver selector_resolver;
    qs300::Swp00H8PartMegEffectRefresh refresh;
    std::string last_error;
    std::uint64_t refresh_count{};
    std::uint8_t last_refreshed_slot{0xFFU};
};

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

    addInt("bank_msb", "Bank MSB", 0, 127, 127);
    addInt("bank_lsb", "Bank LSB", 0, 127, 0);
    addInt("program", "Program", 0, 127, 0);
    // Neutral values preserve the RuntimeBundle's provisional 0x27FF
    // filter word, 0xFF attack speed and 0x03 decay/release speed.
    addInt("cutoff", "Cutoff", 0, 127, 127);
    addInt("resonance", "Resonance", 0, 127, 111);
    addInt("attack", "Attack", 0, 127, 0);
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
        for (auto& channel : m_activeKeys)
            for (auto& key : channel)
                key.store(0U, std::memory_order_relaxed);
        m_keyboardMidiCollector.reset(44100.0);
        m_rpn_msb.fill(0x7FU);
        m_rpn_lsb.fill(0x7FU);
    }

    const juce::String getName() const override { return "Yamaha QS300"; }

    void prepareToPlay(double sampleRate, int) override
    {
        m_sampleRate.store(sampleRate, std::memory_order_relaxed);
        m_keyboardMidiCollector.reset(sampleRate);
    }
    void releaseResources() override
    {
        if (auto* renderer = m_activeRenderer.load(std::memory_order_acquire))
            renderer->all_notes_off();
    }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals noDenormals;
        buffer.clear();

        juce::MidiBuffer panelMidi;
        m_keyboardMidiCollector.removeNextBlockOfMessages(panelMidi, buffer.getNumSamples());
        midi.addEvents(panelMidi, 0, buffer.getNumSamples(), 0);

        const int hostBankMsb = integerParameter("bank_msb");
        const int hostBankLsb = integerParameter("bank_lsb");
        const int hostProgram = integerParameter("program");
        if (hostBankMsb != m_lastHostBankMsb.exchange(hostBankMsb, std::memory_order_relaxed))
        {
            // The private RuntimeBundle selector always uses MSB 127.
            // Values 0..8 on the legacy "Bank MSB" parameter are accepted as
            // a convenient bank-index alias, not as native Yamaha MSB values.
            if (hostBankMsb == 127)
                m_selectedBankMsb.store(127, std::memory_order_relaxed);
            else if (hostBankMsb >= 0 && hostBankMsb <= 8)
            {
                m_selectedBankMsb.store(127, std::memory_order_relaxed);
                m_selectedBankLsb.store(hostBankMsb, std::memory_order_relaxed);
            }
        }
        if (hostBankLsb != m_lastHostBankLsb.exchange(hostBankLsb, std::memory_order_relaxed))
            m_selectedBankLsb.store(juce::jlimit(0, 8, hostBankLsb), std::memory_order_relaxed);
        if (hostProgram != m_lastHostProgram.exchange(hostProgram, std::memory_order_relaxed))
            m_selectedProgram.store(hostProgram + 1, std::memory_order_relaxed);

        auto* renderer = m_activeRenderer.load(std::memory_order_acquire);
        if (renderer != nullptr)
        {
            updateRendererProgram(*renderer);

            const int sampleCount = buffer.getNumSamples();
            const auto channels = buffer.getNumChannels();
            auto* left = channels > 0 ? buffer.getWritePointer(0) : nullptr;
            auto* right = channels > 1 ? buffer.getWritePointer(1) : nullptr;
            int rendered = 0;

            const auto renderUntil = [&](int endSample) {
                if (left == nullptr)
                {
                    rendered = endSample;
                    return;
                }
                const auto safeEnd = juce::jlimit(rendered, sampleCount, endSample);
                for (; rendered < safeEnd; ++rendered)
                {
                    const auto frame = renderer->render_sample();
                    const auto l = qs300::swp00_to_float(frame.dry_left);
                    const auto r = qs300::swp00_to_float(frame.dry_right);
                    left[rendered] = l;
                    if (right != nullptr)
                        right[rendered] = r;
                }
            };

            auto iterator = midi.begin();
            const auto iteratorEnd = midi.end();
            while (iterator != iteratorEnd)
            {
                const auto metadata = *iterator;
                const auto position = juce::jlimit(rendered, sampleCount,
                                                   metadata.samplePosition);
                renderUntil(position);
                handleMidiMessage(metadata.getMessage(), *renderer);
                ++iterator;
            }
            renderUntil(sampleCount);
        }
        else
        {
            for (const auto metadata : midi)
                trackMidiWithoutRenderer(metadata.getMessage());
        }

        midi.clear();
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    double getTailLengthSeconds() const override { return 0.25; }
    int getNumPrograms() override { return 128; }
    int getCurrentProgram() override { return m_selectedProgram.load(std::memory_order_relaxed) - 1; }
    void setCurrentProgram(int index) override
    {
        const auto value = juce::jlimit(0, 127, index);
        setIntegerParameter("program", value);
        m_lastHostProgram.store(value, std::memory_order_relaxed);
        m_selectedProgram.store(value + 1, std::memory_order_relaxed);
    }
    const juce::String getProgramName(int index) override
    {
        return "Program " + juce::String(juce::jlimit(0, 127, index) + 1).paddedLeft('0', 3);
    }
    void changeProgramName(int, const juce::String&) override {}

    void setRuntimeBank(int bank)
    {
        const auto value = juce::jlimit(0, 8, bank);
        m_selectedBankMsb.store(127, std::memory_order_relaxed);
        m_selectedBankLsb.store(value, std::memory_order_relaxed);
        setIntegerParameter("bank_msb", 127);
        setIntegerParameter("bank_lsb", value);
        m_lastHostBankMsb.store(127, std::memory_order_relaxed);
        m_lastHostBankLsb.store(value, std::memory_order_relaxed);
    }

    int selectedBank() const noexcept
    {
        return m_selectedBankLsb.load(std::memory_order_relaxed);
    }

    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    void getStateInformation(juce::MemoryBlock& destination) override
    {
        auto tree = parameters.copyState();
        if (m_romPath.isNotEmpty())
            tree.setProperty("qs300RomFolder", m_romPath, nullptr);
        if (m_runtimeBundlePath.isNotEmpty())
            tree.setProperty("qs300RuntimeBundleFolder", m_runtimeBundlePath, nullptr);
        if (m_h8RamSnapshotPath.isNotEmpty())
            tree.setProperty("qs300H8RamSnapshot", m_h8RamSnapshotPath, nullptr);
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
                m_runtimeBundlePath = tree.getProperty("qs300RuntimeBundleFolder").toString();
                m_h8RamSnapshotPath = tree.getProperty("qs300H8RamSnapshot").toString();
                tree.removeProperty("qs300RomFolder", nullptr);
                tree.removeProperty("qs300RuntimeBundleFolder", nullptr);
                tree.removeProperty("qs300H8RamSnapshot", nullptr);
                parameters.replaceState(tree);
                if (m_romPath.isNotEmpty()) {
                    const juce::File romFolder(m_romPath);
                    if (romFolder.isDirectory())
                        (void)loadFirmwareDirectory(romFolder);
                }
                // Restored projects must not silently replace the verified
                // factory bank with a previously auditioned community bundle.
                // RuntimeBundle loading is an explicit user action from the panel menu.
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

    void queueKeyboardNoteOn(int note, int velocity = 100)
    {
        if (note < 24 || note > 84)
            return;
        m_keyboardMidiCollector.addMessageToQueue(
            juce::MidiMessage::noteOn(1, note, static_cast<juce::uint8>(juce::jlimit(1, 127, velocity))));
    }

    void queueKeyboardNoteOff(int note)
    {
        if (note < 24 || note > 84)
            return;
        m_keyboardMidiCollector.addMessageToQueue(juce::MidiMessage::noteOff(1, note));
    }

    bool midiNoteActive(int note) const noexcept
    {
        if (note < 0 || note > 127)
            return false;
        for (const auto& channel : m_activeKeys)
            if (channel[static_cast<std::size_t>(note)].load(std::memory_order_relaxed) != 0U)
                return true;
        return false;
    }

    bool factoryVoiceMode() const noexcept
    {
        auto* renderer = m_activeRenderer.load(std::memory_order_acquire);
        return renderer != nullptr && renderer->factory_voice_mode();
    }

    std::string selectedVoiceName() const
    {
        auto* renderer = m_activeRenderer.load(std::memory_order_acquire);
        if (renderer == nullptr)
            return {};
        return renderer->program_name(
            static_cast<std::uint8_t>(m_selectedBankMsb.load(std::memory_order_relaxed)),
            static_cast<std::uint8_t>(m_selectedBankLsb.load(std::memory_order_relaxed)),
            static_cast<std::uint8_t>(m_selectedProgram.load(std::memory_order_relaxed)));
    }

    bool loadFirmwareDirectory(const juce::File& directory)
    {
        std::string error;
        const bool ok = m_roms.load_directory(
            std::filesystem::path(directory.getFullPathName().toStdString()), error);
        m_romState.store(ok ? 1 : -1, std::memory_order_release);
        m_romMessage = ok ? juce::String(m_roms.status().message)
                          : juce::String(error);
        if (ok) {
            m_romPath = directory.getFullPathName();
            m_activeH8Runtime.store(nullptr, std::memory_order_release);
            m_h8RuntimeState.store(0, std::memory_order_release);
            if (!loadFactoryVoiceMode())
                m_romMessage += "; factory Voice bank could not be activated";
            if (m_h8RamSnapshotPath.isNotEmpty() &&
                !loadH8RamSnapshotFile(juce::File(m_h8RamSnapshotPath)))
                m_romMessage += "; H8 RAM snapshot could not be activated";
        }
        return ok;
    }

    bool loadFactoryVoiceMode()
    {
        if (!m_roms.ready()) {
            m_bundleMessage = "Load and verify the QS300 firmware ROM folder first.";
            m_bundleState.store(-1, std::memory_order_release);
            return false;
        }

        auto candidate = std::make_unique<qs300::ReferenceVoiceRenderer>();
        std::string error;
        if (!candidate->load_factory_firmware(m_roms, error)) {
            m_bundleMessage = juce::String(error);
            m_bundleState.store(-1, std::memory_order_release);
            return false;
        }
        if (!candidate->load_firmware_pitch_curve(m_roms.sub_cpu_rom(), error)) {
            m_bundleMessage = "Factory bank loaded but pitch curve validation failed: " +
                              juce::String(error);
            m_bundleState.store(-1, std::memory_order_release);
            return false;
        }

        updateRendererProgram(*candidate);
        auto* raw = candidate.get();
        m_rendererHistory.push_back(std::move(candidate));
        m_activeRenderer.store(raw, std::memory_order_release);
        m_bundleMessage = "QS300 factory Normal Voices 001-128 active. Original Wave ROM/Element/key splits are connected to SWP00; PEG/FEG scaling, Address Offset and MEG effects remain incomplete.";
        m_bundleState.store(1, std::memory_order_release);
        return true;
    }

    bool loadH8RamSnapshotFile(const juce::File& file)
    {
        if (!m_roms.ready()) {
            m_h8RuntimeMessage = "Load and verify the QS300 firmware ROM folder first.";
            m_h8RuntimeState.store(-1, std::memory_order_release);
            return false;
        }
        juce::MemoryBlock memory;
        if (!file.existsAsFile() || !file.loadFileAsData(memory) ||
            (memory.getSize() != qs300::Swp00H8RuntimeRamSnapshot::kRamBytes &&
             memory.getSize() != qs300::Swp00H8RuntimeRamSnapshot::kFullRamImageBytes)) {
            m_h8RuntimeMessage =
                "H8 RAM snapshot must be either a raw 0x12000-byte capture of 0x600000..0x611FFF or a full 0x612000-byte image from address zero.";
            m_h8RuntimeState.store(-1, std::memory_order_release);
            return false;
        }

        auto candidate = std::make_unique<QS300H8RuntimeSession>();
        std::string error;
        if (!candidate->runtime.load(m_roms, error)) {
            m_h8RuntimeMessage = juce::String(error);
            m_h8RuntimeState.store(-1, std::memory_order_release);
            return false;
        }

        const auto* bytes = static_cast<const std::uint8_t*>(memory.getData());
        std::vector<std::uint8_t> raw(bytes, bytes + memory.getSize());
        if (!candidate->ram.load(raw, error)) {
            m_h8RuntimeMessage = juce::String(error);
            m_h8RuntimeState.store(-1, std::memory_order_release);
            return false;
        }

        qs300::Swp00H8PartStateSnapshot snapshot{};
        if (!candidate->ram.copy_part_state_snapshot(snapshot, error) ||
            !candidate->runtime.load_part_state_snapshot(snapshot, error) ||
            !candidate->refresh.load(m_roms, error)) {
            m_h8RuntimeMessage = juce::String(error);
            m_h8RuntimeState.store(-1, std::memory_order_release);
            return false;
        }

        const auto tag = candidate->ram.routing_tag();
        auto* rawSession = candidate.get();
        m_h8RuntimeHistory.push_back(std::move(candidate));
        m_activeH8Runtime.store(rawSession, std::memory_order_release);
        m_h8RamSnapshotPath = file.getFullPathName();
        m_h8RuntimeMessage = "H8 RAM snapshot loaded (" +
            (memory.getSize() == qs300::Swp00H8RuntimeRamSnapshot::kFullRamImageBytes
                ? juce::String("full image 0x000000-0x611FFF")
                : juce::String("window 0x600000-0x611FFF")) + "). " +
            juce::String("Routing tag 0x") + juce::String::toHexString(tag) +
            "; 32 PartState records imported. Dynamic MEG refresh is armed before Note On.";
        m_h8RuntimeState.store(1, std::memory_order_release);
        return true;
    }

    int h8RuntimeState() const noexcept {
        return m_h8RuntimeState.load(std::memory_order_acquire);
    }
    juce::String h8RuntimeMessage() const { return m_h8RuntimeMessage; }
    juce::String h8RamSnapshotPath() const { return m_h8RamSnapshotPath; }

    bool loadReferenceBundle(const juce::File& directory)
    {
        auto candidate = std::make_unique<qs300::ReferenceVoiceRenderer>();
        std::string error;
        const bool ok = candidate->load_bundle(
            std::filesystem::path(directory.getFullPathName().toStdString()), error);
        if (!ok)
        {
            const auto* existing = m_activeRenderer.load(std::memory_order_acquire);
            m_bundleMessage = juce::String(error);
            if (existing != nullptr) {
                m_bundleMessage = "New RuntimeBundle rejected; previous bank remains active. " +
                                  juce::String(error);
                m_bundleState.store(1, std::memory_order_release);
            } else {
                m_bundleState.store(-1, std::memory_order_release);
            }
            return false;
        }

        bool pitchCurveReady = false;
        if (m_roms.ready()) {
            std::string pitchError;
            pitchCurveReady = candidate->load_firmware_pitch_curve(
                m_roms.sub_cpu_rom(), pitchError);
            if (!pitchCurveReady)
                m_romMessage += "; pitch curve rejected: " + juce::String(pitchError);
        }
        auto* raw = candidate.get();
        m_rendererHistory.push_back(std::move(candidate));
        m_activeRenderer.store(raw, std::memory_order_release);
        m_runtimeBundlePath = directory.getFullPathName();
        m_bundleMessage = pitchCurveReady
            ? "Community/reference voices loaded with verified QS300 firmware pitch curve. AWM2 voice controls remain provisional."
            : "QS300 community/reference voices loaded. Dry AWM2 only; controls are provisional.";
        m_bundleState.store(1, std::memory_order_release);
        return true;
    }

    void updateRendererProgram(qs300::ReferenceVoiceRenderer& renderer) noexcept
    {
        renderer.set_program(
            static_cast<std::uint8_t>(m_selectedBankMsb.load(std::memory_order_relaxed)),
            static_cast<std::uint8_t>(m_selectedBankLsb.load(std::memory_order_relaxed)),
            static_cast<std::uint8_t>(m_selectedProgram.load(std::memory_order_relaxed)));
        renderer.set_controls(
            static_cast<std::uint8_t>(integerParameter("cutoff")),
            static_cast<std::uint8_t>(integerParameter("resonance")),
            static_cast<std::uint8_t>(integerParameter("attack")),
            static_cast<std::uint8_t>(integerParameter("release")));
    }

    void markKeyOn(int channel, int note) noexcept
    {
        if (channel < 0 || channel >= 16 || note < 0 || note > 127)
            return;
        m_activeKeys[static_cast<std::size_t>(channel)][static_cast<std::size_t>(note)]
            .fetch_add(1U, std::memory_order_relaxed);
    }

    void markKeyOff(int channel, int note) noexcept
    {
        if (channel < 0 || channel >= 16 || note < 0 || note > 127)
            return;
        auto& count = m_activeKeys[static_cast<std::size_t>(channel)][static_cast<std::size_t>(note)];
        auto current = count.load(std::memory_order_relaxed);
        while (current != 0U &&
               !count.compare_exchange_weak(current, current - 1U,
                                            std::memory_order_relaxed,
                                            std::memory_order_relaxed))
        {
        }
    }

    void clearChannelKeys(int channel) noexcept
    {
        if (channel < 0 || channel >= 16)
            return;
        for (auto& key : m_activeKeys[static_cast<std::size_t>(channel)])
            key.store(0U, std::memory_order_relaxed);
    }

    void selectRuntimeBankFromMidi(int bank) noexcept
    {
        if (bank < 0 || bank > 8)
            return;
        m_selectedBankMsb.store(127, std::memory_order_relaxed);
        m_selectedBankLsb.store(bank, std::memory_order_relaxed);
    }

    void handleMidiMessage(const juce::MidiMessage& message,
                           qs300::ReferenceVoiceRenderer& renderer)
    {
        if (message.isPitchWheel())
        {
            renderer.set_pitch_bend(
                static_cast<std::uint8_t>(message.getChannel() - 1),
                static_cast<std::uint16_t>(message.getPitchWheelValue()));
            m_midiEvents.fetch_add(1, std::memory_order_relaxed);
        }
        else if (message.isNoteOn())
        {
            // Standard JUCE MIDI carries no H8 packet trailer. The explicit
            // route tag is imported from RAM 0x611F03; never infer it from
            // the MIDI channel. Refresh the currently selected PartState
            // immediately before the note enters the AWM2/MEG audio path.
            if (renderer.factory_voice_mode())
            {
              if (auto* h8 = m_activeH8Runtime.load(std::memory_order_acquire))
              {
                const auto rawStatus = static_cast<std::uint8_t>(message.getRawData()[0]);
                qs300::Swp00PartStateSlotSelection selection{};
                qs300::Swp00H8PartMegSelectorInputs selectorInputs{};
                if (h8->ram.make_part_meg_selector_inputs(
                        h8->runtime.part_state_slot_map(), rawStatus,
                        selection, selectorInputs, h8->last_error))
                {
                    qs300::Swp00H8PartMegSelectorResult selectorResult{};
                    qs300::Swp00H8PartMegEffectShadow shadow{};
                    qs300::Swp00H8PartMegEffectRegisterWriteResult writeResult{};
                    bool refreshApplied = false;
                    if (renderer.apply_h8_part_meg_refresh_for_midi_part(
                            h8->runtime, rawStatus, h8->ram.routing_tag(),
                            selectorInputs, h8->selector_resolver, h8->refresh,
                            selection, selectorResult, shadow, writeResult,
                            refreshApplied, h8->last_error))
                    {
                        if (refreshApplied)
                        {
                            h8->last_refreshed_slot = selection.slot_index;
                            ++h8->refresh_count;
                        }
                    }
                }
              }
            }
            bool noteStartedWithH8Sends = false;
            bool noteSuppressedByH8NoRecord = false;
            if (renderer.factory_voice_mode())
            {
              if (auto* h8 = m_activeH8Runtime.load(std::memory_order_acquire))
              {
                const auto rawStatus = static_cast<std::uint8_t>(message.getRawData()[0]);
                qs300::Swp00H8PartStateSnapshot activeSnapshot{};
                qs300::Swp00H8NoteEffectPipelineInput noteInput{};
                qs300::Swp00H8PerKeyEffectRecordMemorySnapshot perKeyMemory{};
                qs300::Swp00PartStateSlotSelection noteSelection{};
                if (h8->runtime.copy_part_state_snapshot(activeSnapshot, h8->last_error) &&
                    h8->ram.make_note_effect_pipeline_input(
                        h8->runtime.part_state_slot_map(), activeSnapshot, rawStatus,
                        static_cast<std::uint8_t>(message.getNoteNumber()),
                        static_cast<std::uint8_t>(message.getVelocity()),
                        noteInput, perKeyMemory, noteSelection, h8->last_error))
                {
                    qs300::Swp00H8NoteEffectPipelineResult noteEffects{};
                    if (h8->runtime.process_note(noteInput, noteEffects, h8->last_error))
                    {
                        if (!noteEffects.note_record_found)
                        {
                            // H8's 0xFFFF map sentinel is a true no-record
                            // return; do not start a sample via the fallback
                            // factory-zone resolver.
                            noteSuppressedByH8NoRecord = true;
                        }
                        else if (noteEffects.attenuation_values_valid)
                        {
                            (void)renderer.note_on_with_effect_sends(
                                static_cast<std::uint8_t>(message.getChannel() - 1),
                                static_cast<std::uint8_t>(message.getNoteNumber()),
                                static_cast<std::uint8_t>(message.getVelocity()),
                                m_sampleRate.load(std::memory_order_relaxed),
                                noteEffects.attenuation);
                            noteStartedWithH8Sends = true;
                        }
                    }
              }
            }
            }

            markKeyOn(message.getChannel() - 1, message.getNoteNumber());
            m_lastMidiNote.store(message.getNoteNumber(), std::memory_order_relaxed);
            m_lastVelocity.store(message.getVelocity(), std::memory_order_relaxed);
            if (!noteStartedWithH8Sends && !noteSuppressedByH8NoRecord)
            {
                (void)renderer.note_on(
                    static_cast<std::uint8_t>(message.getChannel() - 1),
                    static_cast<std::uint8_t>(message.getNoteNumber()),
                    static_cast<std::uint8_t>(message.getVelocity()),
                    m_sampleRate.load(std::memory_order_relaxed));
            }
            m_midiEvents.fetch_add(1, std::memory_order_relaxed);
        }
        else if (message.isNoteOff())
        {
            markKeyOff(message.getChannel() - 1, message.getNoteNumber());
            renderer.note_off(static_cast<std::uint8_t>(message.getChannel() - 1),
                              static_cast<std::uint8_t>(message.getNoteNumber()));
            m_lastMidiNote.store(-1, std::memory_order_relaxed);
            m_midiEvents.fetch_add(1, std::memory_order_relaxed);
        }
        else if (message.isAllSoundOff())
        {
            clearChannelKeys(message.getChannel() - 1);
            renderer.all_sound_off(static_cast<int>(message.getChannel() - 1));
        }
        else if (message.isAllNotesOff())
        {
            clearChannelKeys(message.getChannel() - 1);
            renderer.all_notes_off(static_cast<int>(message.getChannel() - 1));
        }
        else if (message.isController())
        {
            const auto channel = static_cast<std::uint8_t>(message.getChannel() - 1);
            const auto number = message.getControllerNumber();
            const auto value = static_cast<std::uint8_t>(message.getControllerValue());
            if (number == 0)
                selectRuntimeBankFromMidi(value);
            else if (number == 101)
                m_rpn_msb[channel] = value;
            else if (number == 100)
                m_rpn_lsb[channel] = value;
            else if (number == 6 && m_rpn_msb[channel] == 0U &&
                     m_rpn_lsb[channel] == 0U)
                renderer.set_pitch_bend_sensitivity(channel, value);
            else if (number == 64)
                renderer.set_sustain(channel, value >= 64U);
            else if (number == 121)
            {
                m_rpn_msb[channel] = 0x7FU;
                m_rpn_lsb[channel] = 0x7FU;
                renderer.set_pitch_bend(channel, 0x2000U);
                renderer.set_sustain(channel, false);
            }
            updateRendererProgram(renderer);
        }
        else if (message.isProgramChange())
        {
            const auto program = juce::jlimit(1, 128,
                message.getProgramChangeNumber() + 1);
            m_selectedProgram.store(program, std::memory_order_relaxed);
            updateRendererProgram(renderer);
        }
    }

    void trackMidiWithoutRenderer(const juce::MidiMessage& message) noexcept
    {
        if (message.isNoteOn())
        {
            markKeyOn(message.getChannel() - 1, message.getNoteNumber());
            m_lastMidiNote.store(message.getNoteNumber(), std::memory_order_relaxed);
            m_lastVelocity.store(message.getVelocity(), std::memory_order_relaxed);
            m_midiEvents.fetch_add(1, std::memory_order_relaxed);
        }
        else if (message.isNoteOff())
        {
            markKeyOff(message.getChannel() - 1, message.getNoteNumber());
            m_lastMidiNote.store(-1, std::memory_order_relaxed);
            m_midiEvents.fetch_add(1, std::memory_order_relaxed);
        }
        else if (message.isAllSoundOff() || message.isAllNotesOff())
        {
            clearChannelKeys(message.getChannel() - 1);
        }
        else if (message.isController())
        {
            if (message.getControllerNumber() == 0)
                selectRuntimeBankFromMidi(message.getControllerValue());
        }
        else if (message.isProgramChange())
        {
            m_selectedProgram.store(message.getProgramChangeNumber() + 1,
                                    std::memory_order_relaxed);
        }
    }

    int bundleState() const noexcept { return m_bundleState.load(std::memory_order_acquire); }
    juce::String bundleMessage() const { return m_bundleMessage; }
    juce::String runtimeBundleFolder() const { return m_runtimeBundlePath; }
    int selectedProgram() const noexcept { return m_selectedProgram.load(std::memory_order_relaxed); }

    int romState() const noexcept { return m_romState.load(std::memory_order_acquire); }
    juce::String romMessage() const { return m_romMessage; }
    juce::String romFolder() const { return m_romPath; }
    int lastMidiNote() const noexcept { return m_lastMidiNote.load(std::memory_order_relaxed); }
    int lastVelocity() const noexcept { return m_lastVelocity.load(std::memory_order_relaxed); }
    std::uint32_t midiEventCount() const noexcept { return m_midiEvents.load(std::memory_order_relaxed); }

private:
    qs300::FirmwareRomSet m_roms;
    juce::MidiMessageCollector m_keyboardMidiCollector;
    std::array<std::array<std::atomic<unsigned int>, 128>, 16> m_activeKeys{};
    std::array<std::uint8_t, 16> m_rpn_msb{};
    std::array<std::uint8_t, 16> m_rpn_lsb{};
    std::vector<std::unique_ptr<qs300::ReferenceVoiceRenderer>> m_rendererHistory;
    std::atomic<qs300::ReferenceVoiceRenderer*> m_activeRenderer{nullptr};
    std::vector<std::unique_ptr<QS300H8RuntimeSession>> m_h8RuntimeHistory;
    std::atomic<QS300H8RuntimeSession*> m_activeH8Runtime{nullptr};
    std::atomic<int> m_h8RuntimeState{0};
    juce::String m_h8RuntimeMessage{"H8 RAM SNAPSHOT NOT LOADED"};
    juce::String m_h8RamSnapshotPath;
    std::atomic<double> m_sampleRate{44100.0};
    std::atomic<int> m_bundleState{0};
    std::atomic<int> m_selectedBankMsb{127};
    std::atomic<int> m_selectedBankLsb{0};
    std::atomic<int> m_selectedProgram{1};
    std::atomic<int> m_lastHostBankMsb{127};
    std::atomic<int> m_lastHostBankLsb{0};
    std::atomic<int> m_lastHostProgram{0};
    std::atomic<int> m_romState{0};
    std::atomic<int> m_lastMidiNote{-1};
    std::atomic<int> m_lastVelocity{0};
    std::atomic<std::uint32_t> m_midiEvents{0};
    juce::String m_romMessage{"ROM SET NOT LOADED"};
    juce::String m_bundleMessage{"REFERENCE VOICE BUNDLE NOT LOADED"};
    juce::String m_romPath;
    juce::String m_runtimeBundlePath;
};

class QS300Editor final : public juce::AudioProcessorEditor, private juce::Timer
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
            panel = juce::Drawable::createFromSVG(*xml);

        setWantsKeyboardFocus(true);
        startTimerHz(30);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff10161b));
        if (panel != nullptr)
        {
            panel->drawWithin(g, getLocalBounds().toFloat(),
                              juce::RectanglePlacement::stretchToFit, 1.0f);
            drawLcdOverlay(g);
            drawKeyboardOverlay(g);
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

        if (isKeyboardPoint(p))
        {
            setMouseKeyboardNote(noteAtKeyboardPoint(p));
            return;
        }

        if (handleProgramKeypad(p))
        {
            repaint();
            return;
        }

        // F1-F6 select the six sound controls. F7/F8 step through
        // the nine RuntimeBundle banks.
        if (p.y >= 79.5f && p.y <= 85.8f && p.x >= 256.0f && p.x <= 342.0f)
        {
            const auto slot = juce::jlimit(0, 7,
                static_cast<int>((p.x - 256.0f) / (86.0f / 8.0f)));
            if (slot < 6)
                selectedControl = slot;
            else
                changeBank(slot == 6 ? -1 : 1);
        }

        // The large encoder steps through programs.
        if (distance(p, {413.4f, 72.3f}) < 11.0f)
        {
            draggingEncoder = true;
            lastDragY = event.position.y;
        }
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& event) override
    {
        if (mouseKeyboardNote >= 0)
        {
            setMouseKeyboardNote(noteAtKeyboardPoint(toSvg(event.position)));
            return;
        }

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
        if (mouseKeyboardNote >= 0)
            setMouseKeyboardNote(-1);
        draggingEncoder = false;
        repaint();
    }

    void mouseWheelMove(const juce::MouseEvent& event,
                        const juce::MouseWheelDetails& wheel) override
    {
        const auto p = toSvg(event.position);
        if (distance(p, {413.4f, 72.3f}) < 12.0f)
        {
            const int delta = wheel.deltaY > 0.0f ? 1 : -1;
            processor.setCurrentProgram(
                juce::jlimit(0, 127, processor.selectedProgram() - 1 + delta));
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
    int mouseKeyboardNote{-1};
    juce::String programEntry;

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

    static constexpr std::array<float, 12> keyboardSemitoneOffsets{
        0.0f, 4.04f, 10.81f, 17.53f, 21.57f, 32.39f,
        36.43f, 43.22f, 48.71f, 54.11f, 60.82f, 64.86f
    };

    static bool isBlackKey(int note)
    {
        const auto pitchClass = note % 12;
        return pitchClass == 1 || pitchClass == 3 || pitchClass == 6 ||
               pitchClass == 8 || pitchClass == 10;
    }

    static float keyboardKeyCenter(int note)
    {
        const int relative = note - 24; // C1 = MIDI 24
        const int octave = relative / 12;
        const int semitone = relative % 12;
        return 140.86f + static_cast<float>(octave) * 75.66f +
               keyboardSemitoneOffsets[static_cast<std::size_t>(semitone)];
    }

    static bool isKeyboardPoint(juce::Point<float> p)
    {
        return p.x >= 135.5f && p.x <= 523.8f &&
               p.y >= 123.5f && p.y <= 189.4f;
    }

    static int noteAtKeyboardPoint(juce::Point<float> p)
    {
        if (!isKeyboardPoint(p))
            return -1;

        // Black keys sit above the white keys and must win hit-testing.
        if (p.y <= 166.2f)
        {
            for (int note = 24; note <= 84; ++note)
                if (isBlackKey(note) &&
                    std::abs(p.x - keyboardKeyCenter(note)) <= 2.65f)
                    return note;
        }

        for (int note = 24; note <= 84; ++note)
            if (!isBlackKey(note) &&
                std::abs(p.x - keyboardKeyCenter(note)) <= 5.0f)
                return note;
        return -1;
    }

    void setMouseKeyboardNote(int note)
    {
        if (note == mouseKeyboardNote)
            return;
        if (mouseKeyboardNote >= 0)
            processor.queueKeyboardNoteOff(mouseKeyboardNote);
        mouseKeyboardNote = note;
        if (mouseKeyboardNote >= 0)
            processor.queueKeyboardNoteOn(mouseKeyboardNote, 100);
        repaint();
    }

    void changeProgram(int delta)
    {
        processor.setCurrentProgram(
            juce::jlimit(0, 127, processor.selectedProgram() - 1 + delta));
        programEntry.clear();
    }

    void changeBank(int delta)
    {
        processor.setRuntimeBank(
            juce::jlimit(0, 8, processor.selectedBank() + delta));
        programEntry.clear();
    }

    void appendProgramDigit(int digit)
    {
        if (programEntry.length() >= 3)
            programEntry.clear();
        programEntry += juce::String(digit);
    }

    void commitProgramEntry()
    {
        if (programEntry.isEmpty())
            return;
        const auto parsed = programEntry.getIntValue();
        if (parsed >= 1 && parsed <= 128)
            processor.setCurrentProgram(parsed - 1);
        programEntry.clear();
    }

    bool handleProgramKeypad(juce::Point<float> p)
    {
        if (p.x >= 359.0f && p.x <= 396.0f && p.y >= 54.0f && p.y <= 92.5f)
        {
            const int column = juce::jlimit(0, 2,
                static_cast<int>((p.x - 359.0f) / (37.0f / 3.0f)));
            const int row = juce::jlimit(0, 3,
                static_cast<int>((p.y - 54.0f) / (38.5f / 4.0f)));
            if (row < 3)
                appendProgramDigit(7 - row * 3 + column);
            else if (column == 0)
                appendProgramDigit(0);
            else if (column == 2)
                commitProgramEntry();
            else
                programEntry.clear();
            return true;
        }

        if (p.x >= 359.0f && p.x <= 396.0f && p.y >= 92.5f && p.y <= 106.0f)
        {
            const int column = p.x < 378.0f ? 0 : 2;
            if (p.y < 98.5f)
            {
                if (column == 0)
                    programEntry.clear(); // NO
                else
                    commitProgramEntry(); // YES
            }
            else
            {
                changeProgram(column == 0 ? -1 : 1); // DEC / INC
            }
            return true;
        }
        return false;
    }

    void timerCallback() override
    {
        repaint();
    }

    void drawKeyboardOverlay(juce::Graphics& g)
    {
        const auto sx = static_cast<float>(getWidth()) / kViewW;
        const auto sy = static_cast<float>(getHeight()) / kViewH;
        auto mapRect = [sx, sy](float x, float y, float w, float h) {
            return juce::Rectangle<float>((x - kViewX) * sx,
                                          (y - kViewY) * sy,
                                          w * sx, h * sy);
        };
        // The SVG keyboard is shown with an amber press highlight.
        for (int note = 24; note <= 84; ++note)
        {
            if (!processor.midiNoteActive(note) || isBlackKey(note))
                continue;
            const auto center = keyboardKeyCenter(note);
            const auto area = mapRect(center - 4.8f, 124.5f, 9.6f, 63.8f);
            g.setColour(juce::Colour(0xffffc85c).withAlpha(0.50f));
            g.fillRoundedRectangle(area, 1.1f * sy);
            g.setColour(juce::Colour(0xffffe2a0).withAlpha(0.92f));
            g.drawRoundedRectangle(area, 1.1f * sy, 0.65f * sy);
        }

        for (int note = 24; note <= 84; ++note)
        {
            if (!processor.midiNoteActive(note) || !isBlackKey(note))
                continue;
            const auto center = keyboardKeyCenter(note);
            const auto area = mapRect(center - 2.5f, 124.5f, 5.0f, 41.4f);
            g.setColour(juce::Colour(0xffffb83d).withAlpha(0.78f));
            g.fillRoundedRectangle(area, 0.8f * sy);
            g.setColour(juce::Colour(0xffffe4ad).withAlpha(0.96f));
            g.drawRoundedRectangle(area, 0.8f * sy, 0.55f * sy);
        }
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
        g.setFont(juce::Font(juce::FontOptions(2.8f * sy, juce::Font::bold)));
        g.drawText("QS300   VOICE", mapRect(270.0f, 52.2f, 57.5f, 5.5f),
                   juce::Justification::left, false);

        juce::String line;
        if (processor.bundleState() == 1)
        {
            if (processor.factoryVoiceMode())
                line = "FACTORY P" +
                       juce::String(processor.selectedProgram()).paddedLeft('0', 3);
            else
                line = "B" + juce::String(processor.selectedBank() + 1).paddedLeft('0', 2)
                     + " P" + juce::String(processor.selectedProgram()).paddedLeft('0', 3);
            auto voiceName = juce::String(processor.selectedVoiceName());
            if (voiceName.isEmpty())
                voiceName = "UNMAPPED";
            if (!programEntry.isEmpty())
                line += "  ENTRY " + programEntry;
            else
                line += "  " + voiceName;
            if (processor.lastMidiNote() >= 0)
                line += "  N" + juce::String(processor.lastMidiNote());
        }
        else if (processor.bundleState() < 0)
            line = "BUNDLE ERROR - CHECK FOLDER";
        else if (processor.romState() == 1)
            line = "QS300 ROM CHIPS HASH VERIFIED";
        else if (processor.romState() < 0)
            line = "ROM ERROR - CHECK FOLDER";
        else
            line = "LOAD QS300 RUNTIME BUNDLE";

        g.setFont(juce::Font(juce::FontOptions(2.05f * sy)));
        g.drawFittedText(line, mapRect(270.0f, 59.0f, 57.5f, 6.0f).toNearestInt(),
                         juce::Justification::left, 1, 0.82f);
    }

    void showPanelMenu()
    {
        juce::PopupMenu menu;
        menu.addItem(1, "Load experimental QS300 RuntimeBundle...");
        menu.addItem(2, "Show RuntimeBundle status");
        menu.addSeparator();
        menu.addItem(3, "Load QS300 firmware ROM folder...");
        menu.addItem(4, "Show ROM validation status");
        menu.addSeparator();
        menu.addItem(5, "Reset program to 001");
        menu.addItem(6, "Switch to QS300 factory Voices 001-128");
        menu.addSeparator();
        menu.addItem(7, "Load H8 RAM snapshot (32 PartState slots)...");
        menu.addItem(8, "Show H8 Part-MEG runtime status");

        juce::Component::SafePointer<QS300Editor> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this),
            [safeThis](int result) {
                if (safeThis == nullptr)
                    return;
                if (result == 1)
                    safeThis->chooseRuntimeBundleFolder();
                else if (result == 2)
                    safeThis->showBundleStatus();
                else if (result == 3)
                    safeThis->chooseFirmwareFolder();
                else if (result == 4)
                    safeThis->showRomStatus();
                else if (result == 5)
                    safeThis->processor.setCurrentProgram(0);
                else if (result == 6 && !safeThis->processor.loadFactoryVoiceMode())
                    safeThis->showBundleStatus();
                else if (result == 7)
                    safeThis->chooseH8RamSnapshot();
                else if (result == 8)
                    safeThis->showH8RuntimeStatus();
                safeThis->repaint();
            });
    }

    void chooseRuntimeBundleFolder()
    {
        chooser = std::make_unique<juce::FileChooser>(
            "Select the extracted QS300 RuntimeBundle folder (runtime.ini, wave1.bin, samples.psv, voices.psv)",
            processor.runtimeBundleFolder().isNotEmpty()
                ? juce::File(processor.runtimeBundleFolder())
                : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*");
        juce::Component::SafePointer<QS300Editor> safeThis(this);
        chooser->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& fileChooser) {
                if (safeThis == nullptr)
                    return;
                const auto folder = fileChooser.getResult();
                if (folder.isDirectory() && !safeThis->processor.loadReferenceBundle(folder))
                    safeThis->showBundleStatus();
                safeThis->repaint();
            });
    }

    void showBundleStatus()
    {
        juce::AlertWindow::showMessageBoxAsync(
            processor.bundleState() == 1 ? juce::MessageBoxIconType::InfoIcon
                                         : juce::MessageBoxIconType::WarningIcon,
            "QS300 RuntimeBundle status", processor.bundleMessage());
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

    void chooseH8RamSnapshot()
    {
        chooser = std::make_unique<juce::FileChooser>(
            "Select a raw 0x12000-byte QS300 H8 RAM capture (0x600000..0x611FFF)",
            processor.h8RamSnapshotPath().isNotEmpty()
                ? juce::File(processor.h8RamSnapshotPath())
                : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*.bin;*.ram");
        juce::Component::SafePointer<QS300Editor> safeThis(this);
        chooser->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& fileChooser) {
                if (safeThis == nullptr)
                    return;
                const auto file = fileChooser.getResult();
                if (file.existsAsFile() && !safeThis->processor.loadH8RamSnapshotFile(file))
                    safeThis->showH8RuntimeStatus();
                safeThis->repaint();
            });
    }

    void showH8RuntimeStatus()
    {
        juce::AlertWindow::showMessageBoxAsync(
            processor.h8RuntimeState() == 1 ? juce::MessageBoxIconType::InfoIcon
                                            : juce::MessageBoxIconType::WarningIcon,
            "QS300 H8 Part-MEG runtime", processor.h8RuntimeMessage());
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
