#include "qs300/swp00_h8_note_effect_pipeline.hpp"

namespace qs300 {

bool Swp00H8NoteEffectPipeline::resolve(
    const Swp00PartStateSlotMap& slot_map,
    const Swp00MapPageSelectorTables& page_tables,
    const Swp00H8PartStateSnapshot& part_state_snapshot,
    const Swp00NoteRecordMap& note_map,
    const Swp00H8EffectSendCalculator& send_calculator,
    const Swp00H8NoteEffectPipelineInput& input,
    Swp00H8NoteEffectPipelineResult& result,
    std::string& error) const {
    result = {};
    error.clear();

    Swp00H8PartNotePageResolver page_resolver;
    if (!page_resolver.resolve(slot_map, page_tables,
                               input.midi_status, input.routing_tag,
                               input.global_mode, part_state_snapshot,
                               result.part, error))
        return false;

    Swp00H8NoteRecordInput note_input{};
    result.part.populate_note_record_input(
        input.normalized_midi_key, input.velocity, input.alternate_key,
        input.global_mode, note_input);

    Swp00H8NoteRecordResolver note_resolver;
    if (!note_resolver.resolve(note_map, note_input, result.note_record)) {
        error = result.note_record.error.empty()
            ? "QS300 H8 note-record resolver rejected the PartState input"
            : result.note_record.error;
        return false;
    }

    result.note_record_found = result.note_record.primary_record_found;
    if (!result.note_record_found) {
        // The H8 0xFFFF map sentinel takes the no-record return path. There is
        // no sample to sound and no per-note effect attenuation to write.
        return true;
    }

    Swp00H8EffectSendBranchContext branch_context{};
    branch_context.part_state = result.part.effect_scales;
    branch_context.global_send_mode = input.global_send_mode;
    branch_context.global_mode_selector = input.global_mode_selector;
    branch_context.global_mode = input.global_mode;
    branch_context.part_flag_7 = result.part.part_flag_7;
    branch_context.variation_correction_index =
        input.derive_effect_object_state_from_note_record
            ? (result.note_record.selected_record_has_extended_metadata
                ? result.note_record.selected_record_metadata_index : 0U)
            : input.variation_correction_index;
    branch_context.expanded_object_active =
        input.derive_effect_object_state_from_note_record
            ? result.note_record.selected_record_has_extended_metadata
            : input.expanded_object_active;
    branch_context.state_600372_is_zero = input.state_600372_is_zero;
    branch_context.state_600373_is_zero = input.state_600373_is_zero;
    branch_context.secondary_effect_record_available =
        input.secondary_effect_record_available;
    branch_context.secondary_effect_record_prefix =
        input.secondary_effect_record_prefix;

    // H8 0x06536..0x06560 selects a 16-byte record from the pointer at
    // PartState+0xC2 using (normalized key - 13)*16. Only the first eight
    // bytes are needed by the effect-send path; +5/+6/+7 are the three sends.
    if(result.note_record.secondary_pointer_kind==
           Swp00H8RecordPointerKind::PerKeyRecordTable &&
       input.per_key_effect_record_memory!=nullptr) {
        Swp00H8PerKeyEffectRecordResolver per_key_resolver;
        Swp00H8PerKeyEffectRecordSelection selected{};
        if(!per_key_resolver.resolve(
                note_input,result.note_record,
                *input.per_key_effect_record_memory,selected,error))
            return false;
        branch_context.secondary_effect_record_available=selected.resolved;
        branch_context.secondary_effect_record_prefix=selected.prefix;
    }

    Swp00H8EffectSendBranchResolver branch_resolver;
    if (!branch_resolver.resolve(branch_context, &result.note_record,
                                 result.branches, error))
        return false;

    if (!result.branches.should_calculate_effect_sends)
        return true;

    if (!send_calculator.calculate(result.branches.calculator_input,
                                   result.attenuation, error))
        return false;

    result.attenuation_values_valid = true;
    return true;
}

} // namespace qs300
