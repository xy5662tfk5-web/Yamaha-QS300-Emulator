#include <JuceHeader.h>
#include <QS300PanelBinaryData.h>

#include "qs300/firmware_rom_set.hpp"
#include "qs300/reference_voice_bank.hpp"
#include "qs300/swp00_output_scale.hpp"
#include "qs300/swp00_h8_note_on_router.hpp"
#include "qs300/swp00_h8_pitch.hpp"
#include "qs300/swp00_h8_runtime_ram_snapshot.hpp"

#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <memory>
#include <sstream>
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
    struct H8NoteEventContext
    {
        qs300::Swp00H8NoteEffectPipelineInput input{};
        qs300::Swp00H8PerKeyEffectRecordMemorySnapshot perKeyMemory{};
        std::uint8_t midiChannel{};
        std::uint8_t midiKey{};
        std::uint8_t midiVelocity{};
        std::uint8_t h8AdjustedVelocity{};
        std::uint32_t firmwareGeneration{};
        qs300::Swp00H8EffectSendOutput attenuation{};
        std::int16_t h8PitchCorrectionCents{};
        qs300::Swp00H8NoteOnFallbackReason fallbackReason{
            qs300::Swp00H8NoteOnFallbackReason::RuntimeUnavailable};
        bool pipelineAttempted{};
        bool noteRecordFound{};
        bool attenuationValuesValid{};
        bool h8AdjustedVelocityValid{};
        bool h8PitchCorrectionValid{};
    };
    static constexpr std::size_t kH8NoteContextQueueCapacity = 16U;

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
                tree.removeProperty("qs300RomFolder", nullptr);
                tree.removeProperty("qs300RuntimeBundleFolder", nullptr);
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

    // Import an externally captured, complete H8 PartState image. It is not
    // derived from a Factory Voice or guessed from the ordinary MIDI channel.
    bool importH8PartStateSnapshot(
        const qs300::Swp00H8PartStateSnapshot& snapshot,
        std::string& error)
    {
        if (!m_roms.ready()) {
            error = "QS300 firmware ROMs must be loaded before importing H8 PartState RAM";
            return false;
        }
        if (m_h8Runtime == nullptr) {
            auto candidate = std::make_unique<qs300::Swp00H8EffectRuntime>();
            if (!candidate->load(m_roms, error))
                return false;
            m_h8Runtime = std::move(candidate);
        }
        // This runtime is producer-side only; updating its PartState snapshot
        // cannot race with processBlock, which sees only precomputed send bytes.
        return m_h8Runtime->load_part_state_snapshot(snapshot, error);
    }

    // Single-producer / audio-consumer queue. The producer resolves H8 effect
    // attenuation and Part Detune cents. The audio callback receives only
    // these completed values; it never copies PartState or resolves ROM data.
    bool queueH8NoteEffectContext(
        const qs300::Swp00H8NoteEffectPipelineInput& input,
        std::uint8_t midiChannel,
        std::uint8_t midiKey,
        std::uint8_t midiVelocity,
        const qs300::Swp00H8PerKeyEffectRecordMemorySnapshot* perKeyMemory = nullptr,
        std::int16_t h8PitchCorrectionCents = 0,
        bool h8PitchCorrectionValid = false)
    {
        const auto writeIndex = m_h8NoteContextWrite.load(std::memory_order_relaxed);
        const auto nextWriteIndex = (writeIndex + 1U) % kH8NoteContextQueueCapacity;
        if (nextWriteIndex == m_h8NoteContextRead.load(std::memory_order_acquire))
            return false;

        H8NoteEventContext pending{};
        pending.input = input;
        pending.midiChannel = midiChannel;
        pending.midiKey = midiKey;
        pending.midiVelocity = midiVelocity;
        pending.h8PitchCorrectionCents = h8PitchCorrectionCents;
        pending.h8PitchCorrectionValid = h8PitchCorrectionValid;
        pending.firmwareGeneration =
            m_h8ContextGeneration.load(std::memory_order_acquire);
        if (perKeyMemory != nullptr) {
            pending.perKeyMemory = *perKeyMemory;
            pending.input.per_key_effect_record_memory = &pending.perKeyMemory;
        } else {
            pending.perKeyMemory = {};
            pending.input.per_key_effect_record_memory = nullptr;
        }

        if (m_h8Runtime == nullptr || !m_h8Runtime->has_part_state_snapshot()) {
            pending.fallbackReason = qs300::Swp00H8NoteOnFallbackReason::RuntimeUnavailable;
        } else {
            qs300::Swp00H8NoteEffectPipelineResult pipeline{};
            std::string pipelineError;
            pending.pipelineAttempted = true;
            if (!m_h8Runtime->process_note(pending.input,pipeline,pipelineError)) {
                pending.fallbackReason = qs300::Swp00H8NoteOnFallbackReason::PipelineRejected;
            } else {
                pending.noteRecordFound = pipeline.note_record_found;
                pending.attenuationValuesValid = pipeline.attenuation_values_valid;
                if (pipeline.note_record_found &&
                    pending.input.velocity_is_pre_normalization) {
                    pending.h8AdjustedVelocity = pipeline.note_record.adjusted_velocity;
                    pending.h8AdjustedVelocityValid = true;
                }
                if (!pipeline.note_record_found) {
                    pending.fallbackReason = qs300::Swp00H8NoteOnFallbackReason::NoNoteRecord;
                } else if (!pipeline.attenuation_values_valid) {
                    pending.fallbackReason = qs300::Swp00H8NoteOnFallbackReason::AttenuationUnavailable;
                } else {
                    pending.attenuation = pipeline.attenuation;
                    pending.fallbackReason = qs300::Swp00H8NoteOnFallbackReason::None;
                }
            }
        }

        // This pointer was used only by the producer-side pipeline call.
        pending.input.per_key_effect_record_memory = nullptr;
        m_h8NoteContexts[writeIndex] = pending;
        m_h8NoteContextWrite.store(nextWriteIndex, std::memory_order_release);
        return true;
    }

    // Decode a verified H8 mailbox frame against a raw, explicitly addressed
    // RAM image and queue its matching Note On only after all required fields
    // have been captured and the PartState snapshot has loaded successfully.
    bool queueH8MailboxNotePacket(
        const std::uint8_t* packetBytes,
        std::size_t packetSize,
        const qs300::Swp00H8RuntimeRamSnapshot& ramSnapshot,
        std::uint32_t er3BaseAddress,
        bool velocityIsPreNormalization,
        std::string& error)
    {
        error.clear();
        if (!m_roms.ready()) {
            error = "Load and verify QS300 firmware ROMs before decoding H8 mailbox packets.";
            return false;
        }
        if (!m_h8PacketParser.ready() &&
            !m_h8PacketParser.load(m_roms,error))
            return false;

        qs300::Swp00H8MidiPacket packet{};
        if (!m_h8PacketParser.parse(packetBytes,packetSize,packet,error))
            return false;
        if (!packet.is_note_on()) {
            error = "H8 mailbox frame is not a positive-velocity Note On.";
            return false;
        }

        qs300::Swp00H8NoteEventContext eventContext{};
        if (!ramSnapshot.build_note_event_context(
                packet,er3BaseAddress,eventContext,error))
            return false;
        eventContext.pipeline_input.velocity_is_pre_normalization =
            velocityIsPreNormalization;
        if (!importH8PartStateSnapshot(eventContext.part_state,error))
            return false;

        // The verified 0x0BA0A H8 path reads Multipart PartState +0x09/+0x0A,
        // uses the normalized key at 0x611564 and converts the table result
        // through the same cents accumulator later consumed by 0x09B14.
        const auto partSlot = packet.part_state_slot.slot_index;
        if (partSlot >= eventContext.part_state.records.size()) {
            error = "H8 Note On selected an invalid PartState slot for Detune.";
            return false;
        }
        const auto& partRecord = eventContext.part_state.records[partSlot];
        qs300::Swp00H8PitchKeyScale pitchKeyScale;
        if (!pitchKeyScale.load(m_roms,error))
            return false;
        const auto detuneInput =
            qs300::Swp00H8PitchKeyScale::part_detune_input_word(
                partRecord[0x09U],partRecord[0x0AU]);
        std::int16_t h8PitchCorrectionCents = 0;
        if (!pitchKeyScale.apply(
                detuneInput,eventContext.pipeline_input.normalized_midi_key,
                eventContext.pipeline_input.global_mode,
                h8PitchCorrectionCents)) {
            error = "QS300 H8 Part Detune pitch correction could not be resolved.";
            return false;
        }

        const auto* perKeyMemory = eventContext.per_key_effect_memory_available
            ? &eventContext.per_key_effect_memory : nullptr;
        if (!queueH8NoteEffectContext(
                eventContext.pipeline_input,packet.channel(),packet.data1,
                packet.data2,perKeyMemory,h8PitchCorrectionCents,true)) {
            error = "QS300 H8 Note On context queue is full; the matching MIDI event will use ordinary note playback.";
            return false;
        }
        return true;
    }

    // Load a self-contained H8 capture package:
    //   h8_capture.txt: ram_base, er3_base, optional velocity_stage
    //   packet.bin: one raw internal MIDI+trailer frame
    //   ram.bin: raw address-space bytes
    // The prepared context is queued for one matching host MIDI Note On.
    bool loadH8CapturePackage(const juce::File& folder,std::string& error)
    {
        error.clear();
        if (!folder.isDirectory()) {
            error = "H8 capture package path is not a folder.";
            return false;
        }

        const auto manifestText = folder.getChildFile("h8_capture.txt").loadFileAsString();
        if (manifestText.isEmpty()) {
            error = "H8 capture package is missing h8_capture.txt.";
            return false;
        }

        std::uint32_t ramBase = 0U;
        std::uint32_t er3Base = 0U;
        bool haveRamBase = false;
        bool haveEr3Base = false;
        bool velocityIsPreNormalization = false;
        std::istringstream manifest(manifestText.toStdString());
        std::string line;
        while (std::getline(manifest,line)) {
            const auto equals = line.find('=');
            if (equals == std::string::npos)
                continue;
            auto key = line.substr(0U,equals);
            auto value = line.substr(equals+1U);
            key.erase(std::remove_if(key.begin(),key.end(),
                [](unsigned char ch) { return std::isspace(ch) != 0; }),key.end());
            value.erase(std::remove_if(value.begin(),value.end(),
                [](unsigned char ch) { return std::isspace(ch) != 0; }),value.end());
            if (key.empty() || value.empty() || key[0]=='#')
                continue;
            if (key=="velocity_stage") {
                if (value=="pre_normalization") {
                    velocityIsPreNormalization = true;
                } else if (value=="post_normalization" || value=="unknown") {
                    velocityIsPreNormalization = false;
                } else {
                    error = "velocity_stage must be pre_normalization, post_normalization, or unknown.";
                    return false;
                }
                continue;
            }
            if (key!="ram_base" && key!="er3_base")
                continue;
            try {
                std::size_t consumed = 0U;
                const auto parsed = std::stoul(value,&consumed,0);
                if (consumed != value.size() || parsed > 0x00FFFFFFUL) {
                    error = "Invalid 24-bit address in h8_capture.txt: " + key;
                    return false;
                }
                if (key=="ram_base") {
                    ramBase=static_cast<std::uint32_t>(parsed);
                    haveRamBase=true;
                } else if (key=="er3_base") {
                    er3Base=static_cast<std::uint32_t>(parsed);
                    haveEr3Base=true;
                }
            } catch (...) {
                error = "Cannot parse address in h8_capture.txt: " + key;
                return false;
            }
        }
        if (!haveRamBase || !haveEr3Base) {
            error = "h8_capture.txt must define ram_base and er3_base.";
            return false;
        }

        juce::MemoryBlock packetBytes;
        juce::MemoryBlock ramBytes;
        if (!folder.getChildFile("packet.bin").loadFileAsData(packetBytes) ||
            !folder.getChildFile("ram.bin").loadFileAsData(ramBytes)) {
            error = "H8 capture package must contain readable packet.bin and ram.bin files.";
            return false;
        }
        if (packetBytes.getSize()==0U || ramBytes.getSize()==0U) {
            error = "H8 capture package packet.bin or ram.bin is empty.";
            return false;
        }

        qs300::Swp00H8RuntimeRamSnapshot snapshot;
        if (!snapshot.capture(
                static_cast<const std::uint8_t*>(ramBytes.getData()),
                ramBytes.getSize(),ramBase,error))
            return false;
        if (!queueH8MailboxNotePacket(
                static_cast<const std::uint8_t*>(packetBytes.getData()),
                packetBytes.getSize(),snapshot,er3Base,
                velocityIsPreNormalization,error))
            return false;

        m_h8CaptureMessage = velocityIsPreNormalization
            ? "H8 capture queued (pre-normalization velocity). Play the matching MIDI Note On once."
            : "H8 capture queued. Velocity is treated as already normalized/unknown; no second PartState scaling will be applied.";
        return true;
    }

    juce::String h8CaptureMessage() const
    {
        return m_h8CaptureMessage;
    }

    bool hasPendingH8NoteContext() const noexcept
    {
        return m_h8NoteContextRead.load(std::memory_order_acquire) !=
               m_h8NoteContextWrite.load(std::memory_order_acquire);
    }

    int lastH8NoteRouteReason() const noexcept
    {
        return m_lastH8NoteRouteReason.load(std::memory_order_relaxed);
    }

    juce::String lastH8NoteRouteDescription() const
    {
        switch (static_cast<qs300::Swp00H8NoteOnFallbackReason>(
                    lastH8NoteRouteReason())) {
        case qs300::Swp00H8NoteOnFallbackReason::None:
            return "H8 attenuation applied to this note";
        case qs300::Swp00H8NoteOnFallbackReason::NoEventContext:
            return "No matching H8 capture; ordinary MIDI note path";
        case qs300::Swp00H8NoteOnFallbackReason::RuntimeUnavailable:
            return "H8 runtime / PartState snapshot unavailable";
        case qs300::Swp00H8NoteOnFallbackReason::PipelineRejected:
            return "H8 note-effect pipeline rejected capture";
        case qs300::Swp00H8NoteOnFallbackReason::NoNoteRecord:
            return "H8 note map returned no sample record";
        case qs300::Swp00H8NoteOnFallbackReason::AttenuationUnavailable:
            return "H8 attenuation not available on selected branch";
        case qs300::Swp00H8NoteOnFallbackReason::RendererRejected:
            return "Renderer rejected H8-start; ordinary note path used";
        }
        return "Unknown H8 note route state";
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
        // Invalidate all H8 state derived from the previous firmware image.
        m_h8ContextGeneration.fetch_add(1U,std::memory_order_acq_rel);
        m_h8PacketParser.clear();
        m_h8Runtime.reset();
        if (ok) {
            m_romPath = directory.getFullPathName();
            if (!loadFactoryVoiceMode()) {
                const auto detail = m_bundleMessage.trim();
                m_romMessage += "; factory Voice bank could not be activated";
                if (detail.isNotEmpty())
                    m_romMessage += ": " + detail;
            }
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
                           qs300::ReferenceVoiceRenderer& renderer) noexcept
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
            markKeyOn(message.getChannel() - 1, message.getNoteNumber());
            m_lastMidiNote.store(message.getNoteNumber(), std::memory_order_relaxed);
            m_lastVelocity.store(message.getVelocity(), std::memory_order_relaxed);
            const auto midiChannel = static_cast<std::uint8_t>(message.getChannel() - 1);
            const auto midiKey = static_cast<std::uint8_t>(message.getNoteNumber());
            const auto midiVelocity = static_cast<std::uint8_t>(message.getVelocity());
            const auto contextReadIndex =
                m_h8NoteContextRead.load(std::memory_order_relaxed);
            const bool hasQueuedContext = contextReadIndex !=
                m_h8NoteContextWrite.load(std::memory_order_acquire);
            auto* context = hasQueuedContext
                ? &m_h8NoteContexts[contextReadIndex] : nullptr;
            const bool contextMatches = context != nullptr &&
                context->firmwareGeneration ==
                    m_h8ContextGeneration.load(std::memory_order_acquire) &&
                context->midiChannel == midiChannel &&
                context->midiKey == midiKey &&
                context->midiVelocity == midiVelocity;
            qs300::Swp00H8NoteOnRouteResult routeResult{};
            (void)m_h8NoteOnRouter.note_on_precalculated(
                renderer,
                contextMatches && context->pipelineAttempted,
                contextMatches && context->noteRecordFound,
                contextMatches && context->attenuationValuesValid,
                contextMatches && context->attenuationValuesValid
                    ? &context->attenuation : nullptr,
                contextMatches ? context->fallbackReason
                               : qs300::Swp00H8NoteOnFallbackReason::NoEventContext,
                midiChannel,midiKey,midiVelocity,
                m_sampleRate.load(std::memory_order_relaxed),
                routeResult,
                contextMatches ? context->h8PitchCorrectionCents : 0,
                contextMatches && context->h8PitchCorrectionValid,
                contextMatches ? context->h8AdjustedVelocity : 0U,
                contextMatches && context->h8AdjustedVelocityValid);
            if (context != nullptr) {
                m_h8NoteContextRead.store(
                    (contextReadIndex + 1U) % kH8NoteContextQueueCapacity,
                    std::memory_order_release);
            }
            m_lastH8NoteRouteReason.store(
                static_cast<int>(routeResult.fallback_reason),
                std::memory_order_relaxed);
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
            // Keep producer/audio queue alignment even when no renderer is
            // active: this Note On consumes the next prepared context slot.
            const auto queued = m_h8NoteContextRead.load(std::memory_order_relaxed);
            if (queued != m_h8NoteContextWrite.load(std::memory_order_acquire)) {
                m_h8NoteContextRead.store(
                    (queued + 1U) % kH8NoteContextQueueCapacity,
                    std::memory_order_release);
            }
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
    qs300::Swp00H8NoteOnRouter m_h8NoteOnRouter;
    qs300::Swp00H8MidiPacketParser m_h8PacketParser;
    std::unique_ptr<qs300::Swp00H8EffectRuntime> m_h8Runtime;
    std::atomic<std::uint32_t> m_h8ContextGeneration{0U};
    std::array<H8NoteEventContext,kH8NoteContextQueueCapacity> m_h8NoteContexts{};
    std::atomic<std::size_t> m_h8NoteContextWrite{0U};
    std::atomic<std::size_t> m_h8NoteContextRead{0U};
    std::atomic<int> m_lastH8NoteRouteReason{
        static_cast<int>(qs300::Swp00H8NoteOnFallbackReason::NoEventContext)};
    juce::String m_h8CaptureMessage{"NO H8 CAPTURE PACKAGE LOADED"};
    juce::MidiMessageCollector m_keyboardMidiCollector;
    std::array<std::array<std::atomic<unsigned int>, 128>, 16> m_activeKeys{};
    std::array<std::uint8_t, 16> m_rpn_msb{};
    std::array<std::uint8_t, 16> m_rpn_lsb{};
    std::vector<std::unique_ptr<qs300::ReferenceVoiceRenderer>> m_rendererHistory;
    std::atomic<qs300::ReferenceVoiceRenderer*> m_activeRenderer{nullptr};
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
        menu.addItem(7, "Queue one captured H8 Note On package...");
        menu.addItem(8, "Show H8 capture / last-route status");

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
                    safeThis->chooseH8CaptureFolder();
                else if (result == 8)
                    safeThis->showH8CaptureStatus();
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

    void chooseH8CaptureFolder()
    {
        chooser = std::make_unique<juce::FileChooser>(
            "Select an H8 capture package folder (h8_capture.txt, packet.bin, ram.bin)",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
            "*");
        juce::Component::SafePointer<QS300Editor> safeThis(this);
        chooser->launchAsync(
            juce::FileBrowserComponent::openMode |
                juce::FileBrowserComponent::canSelectDirectories,
            [safeThis](const juce::FileChooser& fileChooser) {
                if (safeThis == nullptr)
                    return;
                const auto folder = fileChooser.getResult();
                if (folder.isDirectory()) {
                    std::string error;
                    if (!safeThis->processor.loadH8CapturePackage(folder,error))
                        juce::AlertWindow::showMessageBoxAsync(
                            juce::MessageBoxIconType::WarningIcon,
                            "QS300 H8 capture rejected",juce::String(error));
                }
                safeThis->repaint();
            });
    }

    void showH8CaptureStatus()
    {
        const auto routeReason = processor.lastH8NoteRouteReason();
        const auto pending = processor.hasPendingH8NoteContext();
        const auto message = processor.h8CaptureMessage() +
            "\nPrepared H8 context pending: " + (pending ? "yes" : "no") +
            "\nLast Note On route: " + processor.lastH8NoteRouteDescription() +
            "\nInternal route code: " + juce::String(routeReason);
        const bool success = routeReason==
            static_cast<int>(qs300::Swp00H8NoteOnFallbackReason::None);
        juce::AlertWindow::showMessageBoxAsync(
            pending || success ? juce::MessageBoxIconType::InfoIcon
                               : juce::MessageBoxIconType::WarningIcon,
            "QS300 H8 capture status",message);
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
