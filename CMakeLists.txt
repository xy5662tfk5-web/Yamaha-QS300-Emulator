cmake_minimum_required(VERSION 3.20)
project(YamahaQS300Emulator VERSION 0.2.0 LANGUAGES C CXX)

option(QS300_BUILD_TESTS "Build QS300 core tests" ON)
option(QS300_BUILD_JUCE_PLUGIN "Build AU/VST3/Standalone front panel (requires network for JUCE)" OFF)

add_library(qs300_core STATIC
    src/bundle.cpp
    src/crc32.cpp
    src/firmware_rom_set.cpp
    src/factory_voice_bank.cpp
    src/factory_voice_playback_resolver.cpp
    src/q3v_bank_image.cpp
    src/swp00_wave_directory.cpp
    src/swp00_note_record_map.cpp
    src/swp00_map_page_selector.cpp
    src/swp00_part_state_slot_map.cpp
    src/swp00_h8_part_note_page_resolver.cpp
    src/swp00_h8_note_effect_pipeline.cpp
    src/swp00_h8_aeg_release.cpp
    src/swp00_h8_note_on_router.cpp
    src/swp00_h8_midi_packet_parser.cpp
    src/swp00_h8_runtime_ram_snapshot.cpp
    src/reference_voice_bank.cpp
    src/swp00_sample_stream.cpp
    src/swp00_h8_pitch.cpp
    src/swp00_h8_effect_send.cpp
    src/swp00_h8_part_effect_state.cpp
    src/swp00_h8_part_effect_command_dispatcher.cpp
    src/swp00_h8_part_effect_state_bank.cpp
    src/swp00_h8_part_state_power_on_initializer.cpp
    src/swp00_h8_effect_runtime.cpp
    src/swp00_h8_voice_common_meg.cpp
    src/swp00_h8_meg_parameter_transforms.cpp
    src/swp00_h8_meg_register_writer.cpp
    src/swp00_h8_meg_factory_voice_applier.cpp
    src/swp00_h8_meg_family_b_selector1_applier.cpp
    src/swp00_h8_part_meg_effect_refresh.cpp
    src/swp00_h8_note_record_resolver.cpp
    src/swp00_h8_per_key_effect_record_resolver.cpp
    src/swp00_h8_per_key_effect_record_writer.cpp
    src/swp00_voice_blocks.cpp
    src/swp00_voice_runtime.cpp
    src/swp00_device_core.cpp
    src/swp00_meg_register_file.cpp
    src/swp00_h8_meg_selector_resolver.cpp
    src/swp00_meg_firmware_loader.cpp
    src/swp00_meg_processor.cpp
)
target_include_directories(qs300_core PUBLIC include)
target_compile_features(qs300_core PUBLIC cxx_std_17)
set_target_properties(qs300_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(qs300_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(qs300_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion)
endif()

add_executable(qs300_inspect tools/qs300_inspect.cpp)
target_link_libraries(qs300_inspect PRIVATE qs300_core)

add_executable(qs300_sample_probe tools/qs300_sample_probe.cpp)
target_link_libraries(qs300_sample_probe PRIVATE qs300_core)

add_executable(qs300_voice_probe tools/qs300_voice_probe.cpp)
target_link_libraries(qs300_voice_probe PRIVATE qs300_core)

add_executable(qs300_render_probe tools/qs300_render_probe.cpp)
target_link_libraries(qs300_render_probe PRIVATE qs300_core)

add_executable(qs300_q3v_inspect tools/qs300_q3v_inspect.cpp)
target_link_libraries(qs300_q3v_inspect PRIVATE qs300_core)

add_executable(qs300_factory_voice_probe tools/qs300_factory_voice_probe.cpp)
target_link_libraries(qs300_factory_voice_probe PRIVATE qs300_core)

add_executable(qs300_note_record_probe tools/qs300_note_record_probe.cpp)
target_link_libraries(qs300_note_record_probe PRIVATE qs300_core)

add_executable(qs300_h8_note_event_probe tools/qs300_h8_note_event_probe.cpp)
target_link_libraries(qs300_h8_note_event_probe PRIVATE qs300_core)

if(QS300_BUILD_TESTS)
    enable_testing()
    add_executable(qs300_core_test tests/qs300_core_test.cpp)
    target_link_libraries(qs300_core_test PRIVATE qs300_core)
    add_test(NAME qs300_core_test COMMAND qs300_core_test)

    add_executable(qs300_firmware_rom_test tests/qs300_firmware_rom_test.cpp)
    target_link_libraries(qs300_firmware_rom_test PRIVATE qs300_core)
    add_test(NAME qs300_firmware_rom_test COMMAND qs300_firmware_rom_test)

    add_executable(qs300_factory_voice_test tests/qs300_factory_voice_test.cpp)
    target_link_libraries(qs300_factory_voice_test PRIVATE qs300_core)
    add_test(NAME qs300_factory_voice_test COMMAND qs300_factory_voice_test)

    add_executable(qs300_factory_pitch_scaling_test tests/qs300_factory_pitch_scaling_test.cpp)
    target_link_libraries(qs300_factory_pitch_scaling_test PRIVATE qs300_core)
    add_test(NAME qs300_factory_pitch_scaling_test COMMAND qs300_factory_pitch_scaling_test)

    add_executable(qs300_h8_pitch_key_scale_test tests/qs300_h8_pitch_key_scale_test.cpp)
    target_link_libraries(qs300_h8_pitch_key_scale_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_pitch_key_scale_test COMMAND qs300_h8_pitch_key_scale_test)

    add_executable(qs300_q3v_bank_image_test tests/qs300_q3v_bank_image_test.cpp)
    target_link_libraries(qs300_q3v_bank_image_test PRIVATE qs300_core)
    add_test(NAME qs300_q3v_bank_image_test COMMAND qs300_q3v_bank_image_test)

    add_executable(qs300_swp00_wave_directory_test tests/qs300_swp00_wave_directory_test.cpp)
    target_link_libraries(qs300_swp00_wave_directory_test PRIVATE qs300_core)
    add_test(NAME qs300_swp00_wave_directory_test COMMAND qs300_swp00_wave_directory_test)

    add_executable(qs300_swp00_note_record_map_test tests/qs300_swp00_note_record_map_test.cpp)
    target_link_libraries(qs300_swp00_note_record_map_test PRIVATE qs300_core)
    add_test(NAME qs300_swp00_note_record_map_test COMMAND qs300_swp00_note_record_map_test)

    add_executable(qs300_swp00_map_page_selector_test tests/qs300_swp00_map_page_selector_test.cpp)
    target_link_libraries(qs300_swp00_map_page_selector_test PRIVATE qs300_core)
    add_test(NAME qs300_swp00_map_page_selector_test COMMAND qs300_swp00_map_page_selector_test)
    add_executable(qs300_swp00_part_state_slot_map_test tests/qs300_swp00_part_state_slot_map_test.cpp)
    target_link_libraries(qs300_swp00_part_state_slot_map_test PRIVATE qs300_core)
    add_test(NAME qs300_swp00_part_state_slot_map_test COMMAND qs300_swp00_part_state_slot_map_test)

    add_executable(qs300_h8_part_note_page_resolver_test tests/qs300_h8_part_note_page_resolver_test.cpp)
    target_link_libraries(qs300_h8_part_note_page_resolver_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_part_note_page_resolver_test COMMAND qs300_h8_part_note_page_resolver_test)

    add_executable(qs300_h8_aeg_release_test tests/qs300_h8_aeg_release_test.cpp)
    target_link_libraries(qs300_h8_aeg_release_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_aeg_release_test COMMAND qs300_h8_aeg_release_test)

    add_executable(qs300_h8_note_effect_pipeline_test tests/qs300_h8_note_effect_pipeline_test.cpp)
    target_link_libraries(qs300_h8_note_effect_pipeline_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_note_effect_pipeline_test COMMAND qs300_h8_note_effect_pipeline_test)

    add_executable(qs300_h8_per_key_effect_record_resolver_test tests/qs300_h8_per_key_effect_record_resolver_test.cpp)
    target_link_libraries(qs300_h8_per_key_effect_record_resolver_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_per_key_effect_record_resolver_test COMMAND qs300_h8_per_key_effect_record_resolver_test)

    add_executable(qs300_h8_note_send_awm2_test tests/qs300_h8_note_send_awm2_test.cpp)
    target_link_libraries(qs300_h8_note_send_awm2_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_note_send_awm2_test COMMAND qs300_h8_note_send_awm2_test)

    add_executable(qs300_h8_note_on_router_test tests/qs300_h8_note_on_router_test.cpp)
    target_link_libraries(qs300_h8_note_on_router_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_note_on_router_test COMMAND qs300_h8_note_on_router_test)

    add_executable(qs300_h8_midi_packet_parser_test tests/qs300_h8_midi_packet_parser_test.cpp)
    target_link_libraries(qs300_h8_midi_packet_parser_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_midi_packet_parser_test COMMAND qs300_h8_midi_packet_parser_test)

    add_executable(qs300_h8_runtime_ram_snapshot_test tests/qs300_h8_runtime_ram_snapshot_test.cpp)
    target_link_libraries(qs300_h8_runtime_ram_snapshot_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_runtime_ram_snapshot_test COMMAND qs300_h8_runtime_ram_snapshot_test)

    add_executable(qs300_h8_per_key_effect_record_writer_test tests/qs300_h8_per_key_effect_record_writer_test.cpp)
    target_link_libraries(qs300_h8_per_key_effect_record_writer_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_per_key_effect_record_writer_test COMMAND qs300_h8_per_key_effect_record_writer_test)

    add_executable(qs300_meg_firmware_loader_test tests/qs300_meg_firmware_loader_test.cpp)
    target_link_libraries(qs300_meg_firmware_loader_test PRIVATE qs300_core)
    add_test(NAME qs300_meg_firmware_loader_test COMMAND qs300_meg_firmware_loader_test)

    add_executable(qs300_h8_meg_selector_resolver_test tests/qs300_h8_meg_selector_resolver_test.cpp)
    target_link_libraries(qs300_h8_meg_selector_resolver_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_meg_selector_resolver_test COMMAND qs300_h8_meg_selector_resolver_test)

    add_executable(qs300_h8_effect_send_test tests/qs300_h8_effect_send_test.cpp)
    target_link_libraries(qs300_h8_effect_send_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_effect_send_test COMMAND qs300_h8_effect_send_test)

    add_executable(qs300_h8_effect_send_branch_test tests/qs300_h8_effect_send_branch_test.cpp)
    target_link_libraries(qs300_h8_effect_send_branch_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_effect_send_branch_test COMMAND qs300_h8_effect_send_branch_test)

    add_executable(qs300_h8_part_effect_state_test tests/qs300_h8_part_effect_state_test.cpp)
    target_link_libraries(qs300_h8_part_effect_state_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_part_effect_state_test COMMAND qs300_h8_part_effect_state_test)

    add_executable(qs300_h8_part_effect_command_dispatcher_test tests/qs300_h8_part_effect_command_dispatcher_test.cpp)
    target_link_libraries(qs300_h8_part_effect_command_dispatcher_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_part_effect_command_dispatcher_test COMMAND qs300_h8_part_effect_command_dispatcher_test)

    add_executable(qs300_h8_part_effect_state_bank_test tests/qs300_h8_part_effect_state_bank_test.cpp)
    target_link_libraries(qs300_h8_part_effect_state_bank_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_part_effect_state_bank_test COMMAND qs300_h8_part_effect_state_bank_test)

    add_executable(qs300_h8_part_state_power_on_initializer_test tests/qs300_h8_part_state_power_on_initializer_test.cpp)
    target_link_libraries(qs300_h8_part_state_power_on_initializer_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_part_state_power_on_initializer_test COMMAND qs300_h8_part_state_power_on_initializer_test)

    add_executable(qs300_h8_voice_common_meg_test tests/qs300_h8_voice_common_meg_test.cpp)
    target_link_libraries(qs300_h8_voice_common_meg_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_voice_common_meg_test COMMAND qs300_h8_voice_common_meg_test)

    add_executable(qs300_h8_meg_parameter_transforms_test tests/qs300_h8_meg_parameter_transforms_test.cpp)
    target_link_libraries(qs300_h8_meg_parameter_transforms_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_meg_parameter_transforms_test COMMAND qs300_h8_meg_parameter_transforms_test)

    add_executable(qs300_h8_meg_register_writer_test tests/qs300_h8_meg_register_writer_test.cpp)
    target_link_libraries(qs300_h8_meg_register_writer_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_meg_register_writer_test COMMAND qs300_h8_meg_register_writer_test)

    add_executable(qs300_h8_meg_factory_voice_applier_test tests/qs300_h8_meg_factory_voice_applier_test.cpp)
    target_link_libraries(qs300_h8_meg_factory_voice_applier_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_meg_factory_voice_applier_test COMMAND qs300_h8_meg_factory_voice_applier_test)

    add_executable(qs300_h8_meg_family_b_selector1_applier_test tests/qs300_h8_meg_family_b_selector1_applier_test.cpp)
    target_link_libraries(qs300_h8_meg_family_b_selector1_applier_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_meg_family_b_selector1_applier_test COMMAND qs300_h8_meg_family_b_selector1_applier_test)

    add_executable(qs300_h8_part_meg_effect_refresh_test tests/qs300_h8_part_meg_effect_refresh_test.cpp)
    target_link_libraries(qs300_h8_part_meg_effect_refresh_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_part_meg_effect_refresh_test COMMAND qs300_h8_part_meg_effect_refresh_test)

    add_executable(qs300_h8_note_record_resolver_test tests/qs300_h8_note_record_resolver_test.cpp)
    target_link_libraries(qs300_h8_note_record_resolver_test PRIVATE qs300_core)
    add_test(NAME qs300_h8_note_record_resolver_test COMMAND qs300_h8_note_record_resolver_test)
endif()

if(QS300_BUILD_JUCE_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    set(QS300_PANEL_ASSET_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets/qs300_panel_svg")
    set(QS300_PANEL_SOURCE "${QS300_PANEL_ASSET_DIR}/qs300_front_panel_3d.svg")
    if(NOT EXISTS "${QS300_PANEL_SOURCE}")
        message(FATAL_ERROR "Missing full QS300 3D SVG panel asset: ${QS300_PANEL_SOURCE}")
    endif()
    juce_add_binary_data(QS300PanelData
        HEADER_NAME QS300PanelBinaryData.h
        SOURCES "${QS300_PANEL_SOURCE}"
    )

    juce_add_plugin(QS300Plugin
        COMPANY_NAME "QS300 Project"
        BUNDLE_ID "org.qs300project.emulator"
        PLUGIN_MANUFACTURER_CODE QsPr
        PLUGIN_CODE Qs30
        PRODUCT_NAME "Yamaha QS300"
        DESCRIPTION "Yamaha QS300 front-panel emulator"
        FORMATS AU VST3 Standalone
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE
    )
    juce_generate_juce_header(QS300Plugin)
    target_sources(QS300Plugin PRIVATE ui/qs300_plugin.cpp)
    target_compile_features(QS300Plugin PRIVATE cxx_std_17)
    target_link_libraries(QS300Plugin PRIVATE
        qs300_core
        QS300PanelData
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    )
    target_compile_definitions(QS300Plugin PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
    )
endif()
