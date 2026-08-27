#include <unity.h>

#include <cstring>

#include "AnalogInputDiscovery.h"
#include "ChannelValueUtils.h"
#include "CrsfParameterPolicy.h"
#include "CrsfParameterTypes.h"
#include "CrsfPacketRateLabel.h"
#include "CrsfTransportHealth.h"
#include "DashboardConfigUtils.h"
#include "DashboardDataSourceRegistry.h"
#include "DashboardLayoutValidation.h"
#include "DashboardLayoutPresets.h"
#include "DashboardLegacyAdapter.h"
#include "DashboardNavigation.h"
#include "DashboardWidgetRegistry.h"
#include "DisplayOrientation.h"
#include "ModelDeleteTransaction.h"
#include "ModelCatalog.h"
#include "ModelValidation.h"
#include "RuntimeSafety.h"
#include "RxBatteryCalibration.h"
#include "StartupPreflight.h"
#include "TransportSafetyFrame.h"
#include "UiGlobalActions.h"

// Native tests omit RadioInputMap. This supplies the source-to-slot rule used
// by TransportSafetyFrame.
int8_t RadioInputMap_sourceToSlot(ChannelSource source) {
    const int value = (int)source;
    if (value >= (int)SRC_AUX_1 && value <= (int)SRC_AUX_8) {
        return (int8_t)(value - (int)SRC_AUX_1);
    }
    if (value >= (int)SRC_INPUT_9 && value <= (int)SRC_INPUT_16) {
        return (int8_t)(8 + value - (int)SRC_INPUT_9);
    }
    return -1;
}

namespace {

AnalogInputDiscoveryCandidate connectedAnalogCandidate(int8_t gpio) {
    AnalogInputDiscoveryCandidate candidate;
    candidate.gpio = gpio;
    candidate.baseline = 2048;
    candidate.pulledUp = 2170;
    candidate.pulledDown = 1910;
    candidate.restored = 2050;
    candidate.positions[0] = 120;
    candidate.positions[1] = 2045;
    candidate.positions[2] = 3980;
    return candidate;
}

ModelConfig validModelForSafetyTests() {
    ModelConfig model = {};
    for (ChannelConfig &channel : model.channels) {
        channel.source = SRC_NONE;
        channel.minOut = CRSF_CHANNEL_MIN;
        channel.midOut = CRSF_CHANNEL_MID;
        channel.maxOut = CRSF_CHANNEL_MAX;
    }
    return model;
}

void test_analog_discovery_rejects_floating_gpio() {
    AnalogInputDiscoveryCandidate candidates[2] = {
        connectedAnalogCandidate(5),
        connectedAnalogCandidate(17)
    };
    // Reject high-impedance inputs even when their motion trace looks valid.
    candidates[1].pulledUp = 4080;
    candidates[1].pulledDown = 15;
    candidates[1].restored = 1550;

    const AnalogInputDiscoveryOutcome result = AnalogInputDiscovery_select(
        candidates,
        2,
        4095
    );
    TEST_ASSERT_EQUAL_UINT8(ANALOG_INPUT_DISCOVERY_FOUND, result.code);
    TEST_ASSERT_EQUAL_INT8(5, result.gpio);
    TEST_ASSERT_EQUAL_INT(120, result.captures[0]);
    TEST_ASSERT_EQUAL_INT(2045, result.captures[1]);
    TEST_ASSERT_EQUAL_INT(3980, result.captures[2]);
}

void test_analog_discovery_requires_repeatable_full_sequence() {
    AnalogInputDiscoveryCandidate candidate = connectedAnalogCandidate(5);
    candidate.positions[1] = 2900;
    const AnalogInputDiscoveryOutcome result = AnalogInputDiscovery_select(
        &candidate,
        1,
        4095
    );
    TEST_ASSERT_EQUAL_UINT8(ANALOG_INPUT_DISCOVERY_NO_MATCH, result.code);
    TEST_ASSERT_EQUAL_INT8(-1, result.gpio);
}

void test_analog_discovery_rejects_two_coherent_moving_controls() {
    AnalogInputDiscoveryCandidate candidates[2] = {
        connectedAnalogCandidate(5),
        connectedAnalogCandidate(6)
    };
    candidates[1].positions[0] = 150;
    candidates[1].positions[1] = 2040;
    candidates[1].positions[2] = 3970;
    const AnalogInputDiscoveryOutcome result = AnalogInputDiscovery_select(
        candidates,
        2,
        4095
    );
    TEST_ASSERT_EQUAL_UINT8(ANALOG_INPUT_DISCOVERY_AMBIGUOUS, result.code);
    TEST_ASSERT_EQUAL_INT8(-1, result.gpio);
}

struct SimulatedDeleteStore {
    uint8_t count = 0;
    uint8_t active = 1;
    uint8_t models[MODEL_DELETE_MAX_MODELS] = {};
    uint8_t bindings[MODEL_DELETE_MAX_MODELS] = {};
    uint8_t gps[MODEL_DELETE_MAX_MODELS] = {};
    uint8_t touch[MODEL_DELETE_MAX_MODELS] = {};
    bool bindingsDone = false;
    bool gpsDone = false;
    bool touchDone = false;
};

SimulatedDeleteStore makeStore(uint8_t count, uint8_t active) {
    SimulatedDeleteStore store;
    store.count = count;
    store.active = active;
    for (uint8_t index = 0; index < count; index++) {
        store.models[index] = index + 1;
        store.bindings[index] = index + 1;
        store.gps[index] = index + 1;
        store.touch[index] = index + 1;
    }
    return store;
}

void compactOnce(uint8_t *values, uint8_t count, uint8_t deletedIndex) {
    for (uint8_t destination = deletedIndex; destination < count; destination++) {
        values[destination - 1] = values[destination];
    }
    values[count - 1] = 0;
}

void applySimulatedAction(
    SimulatedDeleteStore &store,
    const ModelDeleteJournal &journal,
    const ModelDeleteAction &action
) {
    switch (action.kind) {
        case MODEL_DELETE_ACTION_MOVE_MODEL:
            store.models[action.destinationIndex - 1] =
                store.models[action.sourceIndex - 1];
            break;
        case MODEL_DELETE_ACTION_SAVE_ACTIVE:
            store.active = journal.correctedActiveIndex;
            break;
        case MODEL_DELETE_ACTION_UPDATE_BINDINGS:
            if (!store.bindingsDone) {
                compactOnce(store.bindings, journal.previousCount,
                    journal.deletedIndex);
                store.bindingsDone = true;
            }
            break;
        case MODEL_DELETE_ACTION_UPDATE_GPS:
            if (!store.gpsDone) {
                compactOnce(store.gps, journal.previousCount,
                    journal.deletedIndex);
                store.gpsDone = true;
            }
            break;
        case MODEL_DELETE_ACTION_UPDATE_TOUCH:
            if (!store.touchDone) {
                compactOnce(store.touch, journal.previousCount,
                    journal.deletedIndex);
                store.touchDone = true;
            }
            break;
        case MODEL_DELETE_ACTION_SAVE_CATALOG:
            store.count = journal.previousCount - 1;
            break;
        case MODEL_DELETE_ACTION_REMOVE_TAIL:
            store.models[journal.previousCount - 1] = 0;
            break;
        default:
            break;
    }
}

ModelDeleteJournal makeJournal(
    uint8_t deleted,
    uint8_t count,
    uint8_t active
) {
    ModelDeleteJournal journal;
    journal.transactionId = 17;
    journal.deletedIndex = deleted;
    journal.previousCount = count;
    journal.nextModelDestination = deleted;
    journal.correctedActiveIndex = active;
    journal.phase = MODEL_DELETE_MOVE_MODELS;
    return journal;
}

void completeTransaction(ModelDeleteJournal &journal) {
    uint8_t guard = 0;
    while (guard++ < 64) {
        const ModelDeleteAction first = ModelDeleteTransaction_next(journal);
        const ModelDeleteAction replay = ModelDeleteTransaction_next(journal);
        TEST_ASSERT_EQUAL_UINT8(first.kind, replay.kind);
        TEST_ASSERT_EQUAL_UINT8(first.sourceIndex, replay.sourceIndex);
        TEST_ASSERT_EQUAL_UINT8(
            first.destinationIndex,
            replay.destinationIndex
        );
        if (first.kind == MODEL_DELETE_ACTION_COMPLETE) return;
        TEST_ASSERT_TRUE(ModelDeleteTransaction_complete(journal, first));
    }
    TEST_FAIL_MESSAGE("model deletion planner did not converge");
}

void test_delete_middle_is_resumable() {
    ModelDeleteJournal journal = makeJournal(2, 5, 2);
    TEST_ASSERT_TRUE(ModelDeleteTransaction_valid(journal));

    ModelDeleteAction action = ModelDeleteTransaction_next(journal);
    TEST_ASSERT_EQUAL_UINT8(MODEL_DELETE_ACTION_MOVE_MODEL, action.kind);
    TEST_ASSERT_EQUAL_UINT8(3, action.sourceIndex);
    TEST_ASSERT_EQUAL_UINT8(2, action.destinationIndex);

    completeTransaction(journal);
    TEST_ASSERT_EQUAL_UINT8(
        MODEL_DELETE_ACTION_COMPLETE,
        ModelDeleteTransaction_next(journal).kind
    );
}

void test_delete_last_skips_model_moves() {
    ModelDeleteJournal journal = makeJournal(5, 5, 4);
    TEST_ASSERT_TRUE(ModelDeleteTransaction_valid(journal));
    TEST_ASSERT_EQUAL_UINT8(
        MODEL_DELETE_ACTION_SAVE_ACTIVE,
        ModelDeleteTransaction_next(journal).kind
    );
    completeTransaction(journal);
}

void test_invalid_delete_journal_is_rejected() {
    ModelDeleteJournal journal = makeJournal(1, 1, 1);
    TEST_ASSERT_FALSE(ModelDeleteTransaction_valid(journal));
    TEST_ASSERT_EQUAL_UINT8(
        MODEL_DELETE_ACTION_INVALID,
        ModelDeleteTransaction_next(journal).kind
    );
}

void test_compact_model_catalog_tracks_identity_without_full_model_array() {
    ModelCatalog catalog;
    ModelCatalog_clear(catalog);

    ModelConfig first = {};
    strncpy(first.name, "BUGGY", sizeof(first.name) - 1);
    strncpy(
        first.vehicleDescription,
        "TRACK CAR",
        sizeof(first.vehicleDescription) - 1
    );
    first.imageId = MODEL_IMAGE_MODERN_BLUE_BUGGY;
    TEST_ASSERT_TRUE(ModelCatalog_setModel(catalog, 1, first));

    ModelConfig second = {};
    strncpy(second.name, "CRAWLER", sizeof(second.name) - 1);
    strncpy(
        second.vehicleDescription,
        "TRAIL TRUCK",
        sizeof(second.vehicleDescription) - 1
    );
    second.imageId = (ModelImageId)MODEL_IMAGE_COUNT;
    TEST_ASSERT_TRUE(ModelCatalog_setModel(catalog, 2, second));

    TEST_ASSERT_EQUAL_UINT8(2, catalog.count);
    TEST_ASSERT_EQUAL_STRING("BUGGY", catalog.entries[0].name);
    TEST_ASSERT_EQUAL_STRING("TRACK CAR", catalog.entries[0].vehicleDescription);
    TEST_ASSERT_EQUAL_UINT8(
        MODEL_IMAGE_MODERN_BLUE_BUGGY,
        catalog.entries[0].imageId
    );
    TEST_ASSERT_EQUAL_UINT8(MODEL_IMAGE_BUGGY, catalog.entries[1].imageId);
    TEST_ASSERT_TRUE(catalog.entries[0].enabled);
    TEST_ASSERT_FALSE(catalog.entries[0].bindingEnabled);

    catalog.entries[1].bindingEnabled = true;
    catalog.entries[1].modelMatchId = 17;
    TEST_ASSERT_TRUE(ModelCatalog_setModel(catalog, 2, second));
    TEST_ASSERT_TRUE(catalog.entries[1].bindingEnabled);
    TEST_ASSERT_EQUAL_UINT8(17, catalog.entries[1].modelMatchId);
    TEST_ASSERT_FALSE(ModelCatalog_setModel(catalog, 0, first));

    TEST_ASSERT_TRUE(ModelCatalog_remove(catalog, 1));
    TEST_ASSERT_EQUAL_UINT8(1, catalog.count);
    TEST_ASSERT_EQUAL_STRING("CRAWLER", catalog.entries[0].name);
    TEST_ASSERT_TRUE(catalog.entries[0].bindingEnabled);
    TEST_ASSERT_EQUAL_UINT8(17, catalog.entries[0].modelMatchId);
    TEST_ASSERT_FALSE(catalog.entries[1].enabled);
    TEST_ASSERT_FALSE(ModelCatalog_remove(catalog, 2));
}

void test_elrs_parameter_risk_classification() {
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_LINK_DISRUPTING,
        CrsfParameterPolicy_classify(
            CRSF_PARAMETER_TEXT_SELECTION,
            "Packet Rate"
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_OUTPUT_SAFETY,
        CrsfParameterPolicy_classify(
            CRSF_PARAMETER_UINT8,
            "Receiver ID / Model Match"
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_NORMAL,
        CrsfParameterPolicy_classify(
            CRSF_PARAMETER_TEXT_SELECTION,
            "Fan Threshold"
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_LINK_DISRUPTING,
        CrsfParameterPolicy_classify(
            CRSF_PARAMETER_COMMAND,
            "Enable WiFi"
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_NORMAL,
        CrsfParameterPolicy_classify(
            CRSF_PARAMETER_COMMAND,
            "Store Current Value"
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_OUTPUT_SAFETY,
        CrsfParameterPolicy_classify(CRSF_PARAMETER_UINT8, "ModelMatch")
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_LINK_DISRUPTING,
        CrsfParameterPolicy_classify(
            CRSF_PARAMETER_TEXT_SELECTION,
            "PacketRate"
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        CRSF_PARAMETER_RISK_LINK_DISRUPTING,
        CrsfParameterPolicy_classify(CRSF_PARAMETER_UINT8, "TxPower")
    );
}

void test_delete_recovers_at_every_power_loss_boundary() {
    for (uint8_t count = 2; count <= MODEL_DELETE_MAX_MODELS; count++) {
        for (uint8_t deleted = 1; deleted <= count; deleted++) {
            const uint8_t initialActive = deleted == count ? count : deleted;
            ModelDeleteJournal journal = makeJournal(
                deleted,
                count,
                deleted == count ? count - 1 : deleted
            );
            SimulatedDeleteStore store = makeStore(count, initialActive);
            uint8_t guard = 0;
            while (guard++ < 64) {
                const ModelDeleteAction beforeReset =
                    ModelDeleteTransaction_next(journal);
                const ModelDeleteAction afterReset =
                    ModelDeleteTransaction_next(journal);
                TEST_ASSERT_EQUAL_UINT8(beforeReset.kind, afterReset.kind);
                if (beforeReset.kind == MODEL_DELETE_ACTION_COMPLETE) break;

                // Inject a reset after the durable side effect but before the
                // journal advances. Reapplying every action must be harmless.
                applySimulatedAction(store, journal, beforeReset);
                applySimulatedAction(store, journal, afterReset);
                TEST_ASSERT_TRUE(
                    ModelDeleteTransaction_complete(journal, afterReset)
                );
            }
            TEST_ASSERT_LESS_THAN_UINT8(64, guard);
            TEST_ASSERT_EQUAL_UINT8(count - 1, store.count);
            TEST_ASSERT_EQUAL_UINT8(journal.correctedActiveIndex, store.active);
            for (uint8_t destination = 1; destination < count; destination++) {
                const uint8_t expected = destination < deleted
                    ? destination
                    : destination + 1;
                TEST_ASSERT_EQUAL_UINT8(expected, store.models[destination - 1]);
                TEST_ASSERT_EQUAL_UINT8(expected, store.bindings[destination - 1]);
                TEST_ASSERT_EQUAL_UINT8(expected, store.gps[destination - 1]);
                TEST_ASSERT_EQUAL_UINT8(expected, store.touch[destination - 1]);
            }
            TEST_ASSERT_EQUAL_UINT8(0, store.models[count - 1]);
            TEST_ASSERT_EQUAL_UINT8(0, store.bindings[count - 1]);
            TEST_ASSERT_EQUAL_UINT8(0, store.gps[count - 1]);
            TEST_ASSERT_EQUAL_UINT8(0, store.touch[count - 1]);
        }
    }
}

void test_transport_safety_frame_preserves_channel_semantics() {
    ModelConfig model = {};
    RadioControlSettings inputs = {};
    uint16_t channels[CRSF_CHANNEL_COUNT] = {};

    model.channels[0].source = SRC_AUX_1;
    inputs.inputs[0].function = RADIO_INPUT_STEERING;
    model.channels[0].minOut = 200;
    model.channels[0].midOut = 1000;
    model.channels[0].maxOut = 1800;
    model.channels[0].trim = 10;

    model.channels[1].source = SRC_AUX_2;
    inputs.inputs[1].function = RADIO_INPUT_ARM_SWITCH;
    model.channels[1].minOut = 250;
    model.channels[1].maxOut = 1700;

    model.channels[2].source = SRC_AUX_3;
    inputs.inputs[2].function = RADIO_INPUT_SWITCH_3POS_DIGITAL;
    model.channels[2].midOut = 1010;

    model.channels[3].source = SRC_AUX_4;
    inputs.inputs[3].function = RADIO_INPUT_SWITCH_2POS;
    model.channels[3].minOut = 260;
    model.channels[3].maxOut = 1690;
    model.channels[3].reversed = true;

    model.channels[4].source = SRC_AUX_5;
    inputs.inputs[4].function = RADIO_INPUT_THROTTLE;
    model.channels[4].minOut = 200;
    model.channels[4].midOut = 1040;
    model.channels[4].maxOut = 1800;
    model.channels[4].trim = 100;
    model.digitalTrimPercent[4] = 100;

    TransportSafetyFrame_build(model, inputs, channels);

    TEST_ASSERT_EQUAL_UINT16(1080, channels[0]);
    TEST_ASSERT_EQUAL_UINT16(250, channels[1]);
    TEST_ASSERT_EQUAL_UINT16(1010, channels[2]);
    TEST_ASSERT_EQUAL_UINT16(1690, channels[3]);
    TEST_ASSERT_EQUAL_UINT16(1040, channels[4]);
}

void test_throttle_output_neutral_validation_uses_final_channel_value() {
    ModelConfig model = {};
    RadioControlSettings inputs = {};
    uint16_t channels[CRSF_CHANNEL_COUNT] = {};
    model.channels[0].source = SRC_AUX_1;
    model.channels[0].minOut = 200;
    model.channels[0].midOut = 1000;
    model.channels[0].maxOut = 1800;
    inputs.inputs[0].function = RADIO_INPUT_THROTTLE;

    channels[0] = 1024;
    uint8_t offset = 0;
    TEST_ASSERT_TRUE(TransportSafetyFrame_throttleOutputsAreNeutral(
        model, inputs, channels, 3, &offset));
    TEST_ASSERT_EQUAL_UINT8(3, offset);

    channels[0] = 1040;
    TEST_ASSERT_FALSE(TransportSafetyFrame_throttleOutputsAreNeutral(
        model, inputs, channels, 3, &offset));
    TEST_ASSERT_EQUAL_UINT8(5, offset);

    channels[0] = 1800;
    TEST_ASSERT_FALSE(TransportSafetyFrame_throttleOutputsAreNeutral(
        model, inputs, channels, 3, &offset));
    TEST_ASSERT_EQUAL_UINT8(100, offset);
}

void test_rx_battery_auto_never_guesses_a_lower_cell_count() {
    RxBatteryConfig config = {};
    config.cellCount = RX_BATTERY_CELLS_AUTO;
    TEST_ASSERT_EQUAL_UINT8(
        0,
        RxBatteryCalibration::resolvedCellCount(4000, config)
    );
    TEST_ASSERT_EQUAL_UINT8(
        0,
        RxBatteryCalibration::resolvedCellCount(25200, config)
    );
    TEST_ASSERT_EQUAL_UINT16(
        0,
        RxBatteryCalibration::millivoltsPerCell(4000, config)
    );

    config.cellCount = RX_BATTERY_CELLS_2S;
    TEST_ASSERT_EQUAL_UINT8(
        2,
        RxBatteryCalibration::resolvedCellCount(4000, config)
    );
    TEST_ASSERT_EQUAL_UINT16(
        2000,
        RxBatteryCalibration::millivoltsPerCell(4000, config)
    );
    TEST_ASSERT_EQUAL_UINT8(
        0,
        RxBatteryCalibration::estimatedPercent(4000, config)
    );
}

void test_endpoint_percent_uses_normalized_travel_not_crsf_counts() {
    ChannelConfig channel = {};
    channel.minOut = CRSF_CHANNEL_MIN;
    channel.midOut = CRSF_CHANNEL_MID;
    channel.maxOut = CRSF_CHANNEL_MAX;
    TEST_ASSERT_EQUAL_UINT8(
        100,
        ChannelValueUtils_endpointPercent(channel, false)
    );
    TEST_ASSERT_EQUAL_UINT8(
        100,
        ChannelValueUtils_endpointPercent(channel, true)
    );

    channel.minOut = channel.midOut -
        (channel.midOut - CRSF_CHANNEL_MIN) * 70 / 100;
    channel.maxOut = channel.midOut +
        (CRSF_CHANNEL_MAX - channel.midOut) * 70 / 100;
    TEST_ASSERT_EQUAL_UINT8(
        70,
        ChannelValueUtils_endpointPercent(channel, false)
    );
    TEST_ASSERT_EQUAL_UINT8(
        70,
        ChannelValueUtils_endpointPercent(channel, true)
    );
}

void test_channel_scaling_has_one_consistent_endpoint_mapping() {
    TEST_ASSERT_EQUAL_INT16(
        -1000,
        ChannelValueUtils_toSignedMeter(CRSF_CHANNEL_MIN)
    );
    TEST_ASSERT_EQUAL_INT16(
        0,
        ChannelValueUtils_toSignedMeter(CRSF_CHANNEL_MID)
    );
    TEST_ASSERT_EQUAL_INT16(
        1000,
        ChannelValueUtils_toSignedMeter(CRSF_CHANNEL_MAX)
    );
    TEST_ASSERT_EQUAL_UINT16(
        CRSF_CHANNEL_MIN,
        ChannelValueUtils_fromSignedMeter(-1000)
    );
    TEST_ASSERT_EQUAL_UINT16(
        CRSF_CHANNEL_MID,
        ChannelValueUtils_fromSignedMeter(0)
    );
    TEST_ASSERT_EQUAL_UINT16(
        CRSF_CHANNEL_MAX,
        ChannelValueUtils_fromSignedMeter(1000)
    );
    TEST_ASSERT_EQUAL_INT16(
        -999,
        ChannelValueUtils_toSignedMeter(CRSF_CHANNEL_MIN + 1)
    );
    TEST_ASSERT_EQUAL_UINT16(
        CRSF_CHANNEL_MIN,
        ChannelValueUtils_fromSignedMeter(-999)
    );

    ChannelConfig channel;
    channel.minOut = 300;
    channel.midOut = 1000;
    channel.maxOut = 1700;
    TEST_ASSERT_EQUAL_UINT16(
        channel.minOut,
        ChannelValueUtils_applyEndpoints(-1000, channel)
    );
    TEST_ASSERT_EQUAL_UINT16(
        channel.maxOut,
        ChannelValueUtils_applyEndpoints(1000, channel)
    );
}

void test_throttle_fault_waits_for_live_control_data() {
    StartupPreflightSnapshot snapshot;
    snapshot.accepted = false;
    snapshot.throttleSafe = false;

    TEST_ASSERT_FALSE(
        StartupPreflight_hasActionableThrottleFault(snapshot)
    );

    snapshot.controlDataReady = true;
    TEST_ASSERT_TRUE(
        StartupPreflight_hasActionableThrottleFault(snapshot)
    );

    snapshot.throttleSafe = true;
    TEST_ASSERT_FALSE(
        StartupPreflight_hasActionableThrottleFault(snapshot)
    );
}

void test_module_detection_rejects_stale_cached_responses() {
    TEST_ASSERT_FALSE(CrsfTransportHealth_responseAtOrAfter(0, 1000));
    TEST_ASSERT_FALSE(CrsfTransportHealth_responseAtOrAfter(999, 1000));
    TEST_ASSERT_TRUE(CrsfTransportHealth_responseAtOrAfter(1000, 1000));
    TEST_ASSERT_TRUE(CrsfTransportHealth_responseAtOrAfter(1001, 1000));

    // A response just after millis() wraps still belongs to an epoch started
    // just before the wrap; the inverse ordering remains stale.
    TEST_ASSERT_TRUE(CrsfTransportHealth_responseAtOrAfter(
        0x00000010UL,
        0xFFFFFFF0UL
    ));
    TEST_ASSERT_FALSE(CrsfTransportHealth_responseAtOrAfter(
        0xFFFFFFF0UL,
        0x00000010UL
    ));
}

void test_packet_rate_labels_cover_parameter_and_rf_mode_inputs() {
    char label[16];
    TEST_ASSERT_TRUE(CrsfPacketRateLabel_normalize(
        "D250(-104dB)",
        label,
        sizeof(label)
    ));
    TEST_ASSERT_EQUAL_STRING("D250", label);

    CrsfPacketRateLabel_fromRfMode(33, label, sizeof(label));
    TEST_ASSERT_EQUAL_STRING("F1000", label);
    CrsfPacketRateLabel_fromRfMode(255, label, sizeof(label));
    TEST_ASSERT_EQUAL_STRING("MODE 255", label);
}

void test_dashboard_presets_round_trip_and_custom_changes_are_detected() {
    for (uint8_t preset = DASHBOARD_PRESET_CLASSIC;
         preset < DASHBOARD_PRESET_CUSTOM;
         preset++) {
        DashboardConfig config;
        DashboardConfig_applyPreset(config, (DashboardPreset)preset);
        TEST_ASSERT_EQUAL_UINT8(
            preset,
            DashboardConfig_detectPreset(config)
        );
    }

    DashboardConfig custom;
    custom.cards[1] = DASHBOARD_CARD_TEMPERATURE;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_PRESET_CUSTOM,
        DashboardConfig_detectPreset(custom)
    );

    DashboardConfig selected;
    selected.activeDashboard = 2;
    DashboardConfig_applyPreset(selected, DASHBOARD_PRESET_RACING);
    TEST_ASSERT_EQUAL_UINT8(2, selected.activeDashboard);
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_PRESET_RACING,
        DashboardConfig_detectPreset(selected)
    );
}

void test_dashboard_schema_one_has_bounded_fixed_records() {
    DashboardLayoutSchema1 layout;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_SCHEMA_VERSION,
        layout.schemaVersion
    );
    TEST_ASSERT_EQUAL_UINT8(1, layout.pageCount);
    TEST_ASSERT_EQUAL_UINT8(0, layout.customEnabledMask);
    TEST_ASSERT_EQUAL_UINT8(8, DASHBOARD_MAX_WIDGETS_PER_PAGE);
    TEST_ASSERT_EQUAL_UINT8(2, DASHBOARD_GRID_CELL_SIZE_PX);
    TEST_ASSERT_EQUAL_UINT8(240, DASHBOARD_GRID_COLUMNS);
    TEST_ASSERT_EQUAL_UINT8(116, DASHBOARD_GRID_ROWS);
    TEST_ASSERT_EQUAL_UINT32(24, sizeof(DashboardWidget));
    TEST_ASSERT_EQUAL_UINT32(204, sizeof(DashboardPage));
    TEST_ASSERT_EQUAL_UINT8(3, DASHBOARD_MAX_CUSTOM_PAGES);
    TEST_ASSERT_EQUAL_UINT8(4, DASHBOARD_MAX_PAGES);
    TEST_ASSERT_EQUAL_UINT32(820, sizeof(DashboardLayoutSchema1));
    TEST_ASSERT_EQUAL_UINT32(7, sizeof(DashboardConfig));
}

void test_dashboard_classic_schema_round_trips_without_repair() {
    DashboardLayoutSchema1 original;
    DashboardLayout_makeClassic(original);
    DashboardLayoutSchema1 decoded = {};
    std::memcpy(&decoded, &original, sizeof(decoded));

    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_VALID,
        DashboardLayout_validateAndRepair(decoded)
    );
    TEST_ASSERT_EQUAL_MEMORY(&original, &decoded, sizeof(original));
    TEST_ASSERT_EQUAL_UINT8(1, decoded.pageCount);
    TEST_ASSERT_EQUAL_UINT8(7, decoded.pages[0].widgetCount);
}

void test_dashboard_custom_slots_are_bounded_and_classic_is_protected() {
    DashboardLayoutSchema1 layout;
    DashboardLayout_makeClassic(layout);
    TEST_ASSERT_EQUAL_UINT8(0, DashboardLayout_customCount(layout));
    TEST_ASSERT_FALSE(DashboardLayout_removeCustom(layout, 0));

    TEST_ASSERT_TRUE(DashboardLayout_addCustom(layout));
    TEST_ASSERT_TRUE(DashboardLayout_addCustom(layout));
    TEST_ASSERT_TRUE(DashboardLayout_addCustom(layout));
    TEST_ASSERT_FALSE(DashboardLayout_addCustom(layout));
    TEST_ASSERT_EQUAL_UINT8(4, layout.pageCount);
    TEST_ASSERT_EQUAL_STRING("CLASSIC", layout.pages[0].title);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 1", layout.pages[1].title);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 2", layout.pages[2].title);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 3", layout.pages[3].title);
    TEST_ASSERT_EQUAL_UINT8(3, DashboardLayout_customCount(layout));
    TEST_ASSERT_TRUE(DashboardLayout_isPageEnabled(layout, 1));
    TEST_ASSERT_TRUE(DashboardLayout_isPageEnabled(layout, 2));
    TEST_ASSERT_TRUE(DashboardLayout_isPageEnabled(layout, 3));

    layout.defaultPage = 3;
    TEST_ASSERT_TRUE(DashboardLayout_removeCustom(layout, 2));
    TEST_ASSERT_EQUAL_UINT8(4, layout.pageCount);
    TEST_ASSERT_EQUAL_UINT8(3, layout.defaultPage);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 1", layout.pages[1].title);
    TEST_ASSERT_FALSE(DashboardLayout_isPageEnabled(layout, 2));
    TEST_ASSERT_EQUAL_UINT8(0, layout.pages[2].widgetCount);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 3", layout.pages[3].title);

    uint8_t recreated = 0;
    TEST_ASSERT_TRUE(DashboardLayout_addCustom(layout, &recreated));
    TEST_ASSERT_EQUAL_UINT8(2, recreated);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 2", layout.pages[2].title);
    TEST_ASSERT_TRUE(DashboardLayout_removeCustom(layout, 3));
    TEST_ASSERT_FALSE(DashboardLayout_removeCustom(layout, 3));
}

void test_dashboard_unknown_schema_is_not_interpreted() {
    DashboardLayoutSchema1 layout;
    layout.schemaVersion = 99;
    layout.pageCount = 3;
    DashboardLayoutSchema1 untouched = layout;

    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_UNSUPPORTED_SCHEMA,
        DashboardLayout_validateAndRepair(layout)
    );
    TEST_ASSERT_EQUAL_MEMORY(&untouched, &layout, sizeof(layout));
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_RESET_TO_CLASSIC,
        DashboardLayout_loadOrDefault(layout)
    );
    TEST_ASSERT_EQUAL_UINT8(DASHBOARD_SCHEMA_VERSION, layout.schemaVersion);
    TEST_ASSERT_EQUAL_STRING("CLASSIC", layout.pages[0].title);
}

void test_dashboard_truncated_record_is_rejected_without_output_change() {
    DashboardLayoutSchema1 original;
    DashboardLayout_makeClassic(original);
    DashboardLayoutSchema1 output;
    output.schemaVersion = 77;
    DashboardLayoutSchema1 untouched = output;

    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_INVALID_LENGTH,
        DashboardLayout_decode(
            &original,
            sizeof(original) - 1,
            output
        )
    );
    TEST_ASSERT_EQUAL_MEMORY(&untouched, &output, sizeof(output));
}

void test_dashboard_repairs_geometry_ids_overlap_and_focus_order() {
    DashboardLayoutSchema1 layout;
    DashboardPage &page = layout.pages[0];
    page.widgetCount = 4;
    page.widgets[0].id = 4;
    page.widgets[0].type = DASHBOARD_WIDGET_VALUE;
    page.widgets[0].source = DASHBOARD_SOURCE_GPS_SPEED;
    page.widgets[0].x = 250;
    page.widgets[0].y = 250;
    page.widgets[0].width = 7;
    page.widgets[0].height = 3;
    page.widgets[0].flags = 0xFF;
    page.widgets[0].focusOrder = 7;

    page.widgets[1] = page.widgets[0];
    page.widgets[1].x = 53;
    page.widgets[1].y = 26;

    page.widgets[2] = page.widgets[0];
    page.widgets[2].id = 7;
    page.widgets[2].type = (DashboardWidgetType)250;

    page.widgets[3] = page.widgets[0];
    page.widgets[3].id = 8;
    page.widgets[3].width = 0;

    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_REPAIRED,
        DashboardLayout_validateAndRepair(layout)
    );
    TEST_ASSERT_EQUAL_UINT8(1, layout.pageCount);
    TEST_ASSERT_EQUAL_UINT8(2, layout.pages[0].widgetCount);
    TEST_ASSERT_NOT_EQUAL(
        layout.pages[0].widgets[0].id,
        layout.pages[0].widgets[1].id
    );
    TEST_ASSERT_FALSE(
        layout.pages[0].widgets[0].x == layout.pages[0].widgets[1].x &&
        layout.pages[0].widgets[0].y == layout.pages[0].widgets[1].y
    );
    TEST_ASSERT_LESS_OR_EQUAL_UINT8(
        DASHBOARD_GRID_COLUMNS,
        layout.pages[0].widgets[0].x +
            layout.pages[0].widgets[0].width
    );
    TEST_ASSERT_LESS_OR_EQUAL_UINT8(
        DASHBOARD_GRID_ROWS,
        layout.pages[0].widgets[0].y +
            layout.pages[0].widgets[0].height
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_WIDGET_FLAG_MASK,
        layout.pages[0].widgets[0].flags
    );
    TEST_ASSERT_NOT_EQUAL(
        layout.pages[0].widgets[0].focusOrder,
        layout.pages[0].widgets[1].focusOrder
    );
}

void test_dashboard_accepts_every_schema_one_widget_type() {
    for (uint8_t rawType = DASHBOARD_WIDGET_MODEL;
         rawType < DASHBOARD_WIDGET_COUNT;
         rawType++) {
        const DashboardWidgetType type = (DashboardWidgetType)rawType;
        if (type == DASHBOARD_WIDGET_RESERVED_11) continue;
        DashboardLayoutSchema1 layout;
        DashboardWidget &candidate = layout.pages[0].widgets[0];
        layout.pages[0].widgetCount = 1;
        candidate.id = 1;
        candidate.type = type;
        const DashboardWidgetDefinition *definition =
            DashboardWidget_definition(type);
        TEST_ASSERT_NOT_NULL(definition);
        candidate.width = definition->minimumWidth;
        candidate.height = definition->minimumHeight;
        if (type == DASHBOARD_WIDGET_SHORTCUT) {
            candidate.action = DASHBOARD_ACTION_SETTINGS;
        } else if (type == DASHBOARD_WIDGET_VALUE ||
            type == DASHBOARD_WIDGET_GAUGE ||
            type == DASHBOARD_WIDGET_STATUS) {
            candidate.source = DASHBOARD_SOURCE_TX_BATTERY;
        } else if (type == DASHBOARD_WIDGET_TIMER) {
            candidate.source = DASHBOARD_SOURCE_TIMER_1;
        } else if (type == DASHBOARD_WIDGET_LAP) {
            candidate.source = DASHBOARD_SOURCE_BEST_LAP;
        } else if (type == DASHBOARD_WIDGET_CHANNEL) {
            candidate.source = DASHBOARD_SOURCE_OUTPUT_CHANNEL;
        }

        DashboardLayoutSchema1 decoded = {};
        std::memcpy(&decoded, &layout, sizeof(decoded));
        TEST_ASSERT_NOT_EQUAL(
            DASHBOARD_LAYOUT_RESET_TO_CLASSIC,
            DashboardLayout_validateAndRepair(decoded)
        );
        TEST_ASSERT_EQUAL_UINT8(type, decoded.pages[0].widgets[0].type);
    }
}

void test_dashboard_widget_registry_covers_every_stable_type() {
    TEST_ASSERT_EQUAL_UINT32(
        DASHBOARD_WIDGET_COUNT,
        DashboardWidget_definitionCount()
    );
    for (uint8_t rawType = DASHBOARD_WIDGET_NONE;
         rawType < DASHBOARD_WIDGET_COUNT;
         rawType++) {
        if (rawType == DASHBOARD_WIDGET_RESERVED_11) continue;
        const DashboardWidgetDefinition *definition =
            DashboardWidget_definition((DashboardWidgetType)rawType);
        TEST_ASSERT_NOT_NULL(definition);
        TEST_ASSERT_EQUAL_UINT8(rawType, definition->id);
        TEST_ASSERT_NOT_NULL(definition->label);
        TEST_ASSERT_TRUE(definition->label[0] != '\0');
        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(
            DASHBOARD_GRID_MIN_WIDGET_WIDTH,
            definition->minimumWidth
        );
        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(
            DASHBOARD_GRID_MIN_WIDGET_HEIGHT,
            definition->minimumHeight
        );
        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(
            definition->minimumWidth,
            definition->maximumWidth
        );
        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(
            definition->minimumHeight,
            definition->maximumHeight
        );
    }
    TEST_ASSERT_NULL(DashboardWidget_definition(
        DASHBOARD_WIDGET_RESERVED_11
    ));
    TEST_ASSERT_NULL(DashboardWidget_definition(
        (DashboardWidgetType)DASHBOARD_WIDGET_COUNT
    ));
}

void test_dashboard_channel_monitor_count_controls_minimum_width() {
    DashboardWidget widget;
    widget.type = DASHBOARD_WIDGET_CHANNEL_MONITOR;

    const uint8_t counts[] = {4, 6, 8, 12};
    const uint8_t preferredWidths[] = {56, 82, 108, 160};
    uint8_t previousWidth = 0;
    for (uint8_t index = 0; index < sizeof(counts); index++) {
        const uint8_t count = counts[index];
        widget.option = count;
        TEST_ASSERT_EQUAL_UINT8(count, DashboardWidget_channelCount(widget));
        TEST_ASSERT_EQUAL_UINT8(
            preferredWidths[index],
            DashboardWidget_preferredChannelWidth(count)
        );
        const uint8_t minimumWidth = DashboardWidget_minimumWidth(widget);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT8(previousWidth, minimumWidth);
        previousWidth = minimumWidth;
    }

    widget.option = 9;
    TEST_ASSERT_EQUAL_UINT8(12, DashboardWidget_channelCount(widget));
    TEST_ASSERT_EQUAL_UINT8(
        160, DashboardWidget_preferredChannelWidth(widget.option));
    DashboardLayoutSchema1 layout;
    layout.pages[0].widgetCount = 1;
    widget.id = 1;
    widget.width = DASHBOARD_GRID_MIN_WIDGET_WIDTH;
    widget.height = 52;
    layout.pages[0].widgets[0] = widget;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_REPAIRED,
        DashboardLayout_validateAndRepair(layout)
    );
    TEST_ASSERT_EQUAL_UINT8(12, layout.pages[0].widgets[0].option);
    TEST_ASSERT_EQUAL_UINT8(
        DashboardWidget_minimumWidth(layout.pages[0].widgets[0]),
        layout.pages[0].widgets[0].width
    );

    DashboardLayoutSchema1 channelLayout;
    DashboardWidget &channel = channelLayout.pages[0].widgets[0];
    channelLayout.pages[0].widgetCount = 1;
    channel.id = 1;
    channel.type = DASHBOARD_WIDGET_CHANNEL;
    channel.source = DASHBOARD_SOURCE_OUTPUT_CHANNEL;
    channel.width = DASHBOARD_GRID_MIN_WIDGET_WIDTH;
    channel.height = DASHBOARD_GRID_MIN_WIDGET_HEIGHT;
    channel.option = 16;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_REPAIRED,
        DashboardLayout_validateAndRepair(channelLayout)
    );
    TEST_ASSERT_EQUAL_UINT8(0, channelLayout.pages[0].widgets[0].option);
}

void test_dashboard_presets_replace_one_page_and_keep_its_slot_name() {
    for (uint8_t rawPreset = DASHBOARD_PRESET_CLASSIC;
         rawPreset < DASHBOARD_PRESET_CUSTOM; rawPreset++) {
        DashboardPage page;
        std::strncpy(page.title, "CUSTOM 2", sizeof(page.title) - 1);
        TEST_ASSERT_TRUE(DashboardLayout_applyPreset(
            page, (DashboardPreset)rawPreset));
        TEST_ASSERT_EQUAL_STRING("CUSTOM 2", page.title);
        TEST_ASSERT_EQUAL_UINT8(7, page.widgetCount);
        TEST_ASSERT_NOT_NULL(DashboardLayout_presetLabel(
            (DashboardPreset)rawPreset));
    }
    DashboardPage page;
    TEST_ASSERT_FALSE(DashboardLayout_applyPreset(
        page, DASHBOARD_PRESET_CUSTOM));
}

void test_dashboard_widget_registry_maps_only_approved_actions() {
    const int expected[DASHBOARD_ACTION_COUNT] = {
        -1,
        UI_GLOBAL_ACTION_DASHBOARD_MODEL,
        UI_GLOBAL_ACTION_DASHBOARD_TRIM,
        UI_GLOBAL_ACTION_DASHBOARD_SERVO,
        UI_GLOBAL_ACTION_DASHBOARD_EXPO,
        UI_GLOBAL_ACTION_DASHBOARD_MIXERS,
        UI_GLOBAL_ACTION_DASHBOARD_CHANNEL_MONITOR,
        UI_GLOBAL_ACTION_DASHBOARD_TX,
        UI_GLOBAL_ACTION_DASHBOARD_SPEED_RUN,
        UI_GLOBAL_ACTION_DASHBOARD_LAP_TIMER,
        UI_GLOBAL_ACTION_DASHBOARD_TIMER_SETTINGS,
        UI_GLOBAL_ACTION_DASHBOARD_RECEIVER,
        UI_GLOBAL_ACTION_DASHBOARD_SETTINGS,
        UI_GLOBAL_ACTION_DASHBOARD_TIMER,
        UI_GLOBAL_ACTION_DASHBOARD_TIMER_2,
        UI_GLOBAL_ACTION_DASHBOARD_BATTERY,
        UI_GLOBAL_ACTION_DASHBOARD_ENDPOINTS,
        UI_GLOBAL_ACTION_DASHBOARD_THROTTLE_HOLD,
        UI_GLOBAL_ACTION_DASHBOARD_DRIVE_MODES,
        UI_GLOBAL_ACTION_DASHBOARD_ABS,
        UI_GLOBAL_ACTION_DASHBOARD_4WS,
        UI_GLOBAL_ACTION_DASHBOARD_FAILSAFE,
        UI_GLOBAL_ACTION_DASHBOARD_CONTROL_ASSIGNMENTS,
        UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_SENSORS,
        UI_GLOBAL_ACTION_DASHBOARD_TELEMETRY_ALERTS,
        UI_GLOBAL_ACTION_DASHBOARD_CONTROL_SETUP,
        UI_GLOBAL_ACTION_DASHBOARD_HOME_EDITOR,
        UI_GLOBAL_ACTION_DASHBOARD_TX_BATTERY
    };
    for (uint8_t rawAction = DASHBOARD_ACTION_NONE;
         rawAction < DASHBOARD_ACTION_COUNT;
         rawAction++) {
        TEST_ASSERT_EQUAL_INT(
            expected[rawAction],
            DashboardWidget_actionId((DashboardActionType)rawAction)
        );
    }
    TEST_ASSERT_EQUAL_INT(-1, DashboardWidget_actionId(
        (DashboardActionType)DASHBOARD_ACTION_COUNT
    ));
}

void test_dashboard_legacy_adapter_keeps_cards_and_shortcuts() {
    DashboardConfig configuration;
    configuration.cards[0] = DASHBOARD_CARD_GPS_SPEED;
    configuration.cards[1] = DASHBOARD_CARD_BEST_LAP;
    configuration.shortcuts[0] = DASHBOARD_SHORTCUT_SPEED_RUN;
    configuration.shortcuts[1] = DASHBOARD_SHORTCUT_LAP_TIMER;
    configuration.shortcuts[2] = DASHBOARD_SHORTCUT_RECEIVER;
    configuration.shortcuts[3] = DASHBOARD_SHORTCUT_SETTINGS;

    DashboardLayoutSchema1 layout;
    DashboardLegacyAdapter_make(configuration, layout);
    TEST_ASSERT_EQUAL_UINT8(2, layout.pageCount);
    TEST_ASSERT_EQUAL_STRING("CLASSIC", layout.pages[0].title);
    TEST_ASSERT_EQUAL_STRING("CUSTOM 1", layout.pages[1].title);
    TEST_ASSERT_TRUE(DashboardLayout_isPageEnabled(layout, 1));
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_SOURCE_GPS_SPEED,
        layout.pages[0].widgets[4].source
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_SOURCE_BEST_LAP,
        layout.pages[0].widgets[5].source
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_ACTION_SPEED_RUN,
        layout.pages[1].widgets[0].action
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_ACTION_LAP_TIMER,
        layout.pages[1].widgets[1].action
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_ACTION_RECEIVER,
        layout.pages[1].widgets[2].action
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_ACTION_SETTINGS,
        layout.pages[1].widgets[3].action
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_VALID,
        DashboardLayout_validateAndRepair(layout)
    );
}

void test_dashboard_widget_presentation_uses_geometry() {
    DashboardWidget widget;
    widget.width = 38;
    widget.height = 29;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_WIDGET_PRESENTATION_SMALL,
        DashboardWidget_presentation(widget)
    );
    widget.width = 38;
    widget.height = 45;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_WIDGET_PRESENTATION_MEDIUM,
        DashboardWidget_presentation(widget)
    );
    widget.width = 60;
    widget.height = 50;
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_WIDGET_PRESENTATION_LARGE,
        DashboardWidget_presentation(widget)
    );
}

void test_dashboard_widget_navigation_follows_geometry() {
    DashboardPage page;
    page.widgetCount = 4;
    const uint8_t positions[4][2] = {
        {4, 2}, {124, 2}, {4, 62}, {124, 62}
    };
    for (uint8_t index = 0; index < page.widgetCount; index++) {
        DashboardWidget &widget = page.widgets[index];
        widget.type = DASHBOARD_WIDGET_VALUE;
        widget.x = positions[index][0];
        widget.y = positions[index][1];
        widget.width = 38;
        widget.height = 29;
        widget.focusOrder = index;
    }
    TEST_ASSERT_EQUAL_INT8(1, DashboardWidget_moveFocus(
        page, 0, DASHBOARD_NAV_RIGHT
    ));
    TEST_ASSERT_EQUAL_INT8(2, DashboardWidget_moveFocus(
        page, 0, DASHBOARD_NAV_DOWN
    ));
    TEST_ASSERT_EQUAL_INT8(0, DashboardWidget_moveFocus(
        page, 1, DASHBOARD_NAV_LEFT
    ));
    TEST_ASSERT_EQUAL_INT8(1, DashboardWidget_moveFocus(
        page, 3, DASHBOARD_NAV_UP
    ));
    TEST_ASSERT_EQUAL_INT8(-1, DashboardWidget_moveFocus(
        page, 0, DASHBOARD_NAV_LEFT
    ));
}

void test_dashboard_validator_applies_widget_specific_size_limits() {
    DashboardLayoutSchema1 layout;
    DashboardWidget &widget = layout.pages[0].widgets[0];
    layout.pages[0].widgetCount = 1;
    widget.id = 1;
    widget.type = DASHBOARD_WIDGET_CLOCK;
    widget.width = DASHBOARD_GRID_COLUMNS;
    widget.height = DASHBOARD_GRID_ROWS;

    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_LAYOUT_REPAIRED,
        DashboardLayout_validateAndRepair(layout)
    );
    const DashboardWidgetDefinition *definition =
        DashboardWidget_definition(DASHBOARD_WIDGET_CLOCK);
    TEST_ASSERT_NOT_NULL(definition);
    TEST_ASSERT_EQUAL_UINT8(definition->maximumWidth, widget.width);
    TEST_ASSERT_EQUAL_UINT8(definition->maximumHeight, widget.height);
}

void test_dashboard_data_registry_covers_every_stable_source_id() {
    TEST_ASSERT_EQUAL_UINT32(DASHBOARD_SOURCE_COUNT,
        DashboardDataSource_count());
    for (uint8_t source = 0; source < DASHBOARD_SOURCE_COUNT; source++) {
        if (source == DASHBOARD_SOURCE_RESERVED_30) continue;
        const DashboardDataSourceDefinition *definition =
            DashboardDataSource_definition((DashboardDataSource)source);
        TEST_ASSERT_NOT_NULL(definition);
        TEST_ASSERT_EQUAL_UINT8(source, definition->id);
        TEST_ASSERT_NOT_NULL(definition->label);
        TEST_ASSERT_TRUE(definition->label[0] != '\0');
        TEST_ASSERT_GREATER_THAN_UINT16(0, definition->refreshIntervalMs);
    }
    TEST_ASSERT_NULL(DashboardDataSource_definition(
        DASHBOARD_SOURCE_RESERVED_30));
    TEST_ASSERT_NULL(DashboardDataSource_definition(
        (DashboardDataSource)DASHBOARD_SOURCE_COUNT));
}

void test_dashboard_data_registry_expires_stale_telemetry() {
    DashboardDataContext context;
    context.nowMs = 1500;
    DashboardDataReading &link =
        context.sources[DASHBOARD_SOURCE_LINK_QUALITY];
    link.configured = true;
    link.valid = true;
    link.updatedAtMs = 1000;
    link.value = 72;

    DashboardDataSample sample;
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_LINK_QUALITY, 0, sample));
    TEST_ASSERT_EQUAL_UINT8(DASHBOARD_DATA_AVAILABLE, sample.availability);
    TEST_ASSERT_EQUAL_STRING("72", sample.valueText);
    TEST_ASSERT_EQUAL_STRING("%", sample.unit);

    context.nowMs = 2000;
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_LINK_QUALITY, 0, sample));
    TEST_ASSERT_EQUAL_UINT8(DASHBOARD_DATA_STALE, sample.availability);
    TEST_ASSERT_EQUAL_STRING("--", sample.valueText);
    TEST_ASSERT_EQUAL_STRING("STALE", sample.stateText);
}

void test_dashboard_data_registry_formats_configured_units() {
    DashboardDataContext context;
    context.nowMs = 500;
    context.imperialUnits = true;
    DashboardDataReading &speed =
        context.sources[DASHBOARD_SOURCE_GPS_SPEED];
    speed.configured = true;
    speed.valid = true;
    speed.updatedAtMs = 500;
    speed.value = 1000;
    DashboardDataReading &temperature =
        context.sources[DASHBOARD_SOURCE_TEMPERATURE];
    temperature.configured = true;
    temperature.valid = true;
    temperature.updatedAtMs = 500;
    temperature.value = 200;
    std::strcpy(temperature.text, "HIGH");
    DashboardDataReading &acceleration =
        context.sources[DASHBOARD_SOURCE_ZERO_TO_50];
    acceleration.configured = true;
    acceleration.valid = true;
    acceleration.updatedAtMs = 500;
    acceleration.value = 2340;

    DashboardDataSample sample;
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_GPS_SPEED, 0, sample));
    TEST_ASSERT_EQUAL_STRING("62.1", sample.valueText);
    TEST_ASSERT_EQUAL_STRING("mph", sample.unit);
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_TEMPERATURE, 0, sample));
    TEST_ASSERT_EQUAL_STRING("68.0", sample.valueText);
    TEST_ASSERT_EQUAL_STRING("F", sample.unit);
    TEST_ASSERT_EQUAL_STRING("HIGH", sample.stateText);
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_ZERO_TO_50, 0, sample));
    TEST_ASSERT_EQUAL_STRING("2.34", sample.valueText);
    TEST_ASSERT_EQUAL_STRING("s", sample.unit);
}

void test_dashboard_channel_sources_require_a_configured_option() {
    DashboardDataContext context;
    context.nowMs = 100;
    DashboardDataSample sample;
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_OUTPUT_CHANNEL, 4, sample));
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_DATA_NOT_CONFIGURED, sample.availability);
    TEST_ASSERT_EQUAL_STRING("NOT SET", sample.stateText);

    DashboardDataReading &channel = context.outputChannels[4];
    channel.configured = true;
    channel.valid = true;
    channel.updatedAtMs = 100;
    channel.value = -35;
    TEST_ASSERT_TRUE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_OUTPUT_CHANNEL, 4, sample));
    TEST_ASSERT_EQUAL_UINT8(DASHBOARD_DATA_AVAILABLE, sample.availability);
    TEST_ASSERT_EQUAL_STRING("-35", sample.valueText);
    TEST_ASSERT_FALSE(DashboardDataSource_collect(
        context, DASHBOARD_SOURCE_OUTPUT_CHANNEL, 16, sample));
}

void test_dashboard_actions_match_configured_features() {
    TEST_ASSERT_EQUAL_INT(
        UI_GLOBAL_ACTION_DASHBOARD_TIMER_2,
        DashboardConfig_cardAction(DASHBOARD_CARD_TIMER_2)
    );
    TEST_ASSERT_EQUAL_INT(
        UI_GLOBAL_ACTION_DASHBOARD_SPEED_RUN,
        DashboardConfig_cardAction(DASHBOARD_CARD_MAX_SPEED)
    );
    TEST_ASSERT_EQUAL_INT(
        UI_GLOBAL_ACTION_DASHBOARD_LAP_TIMER,
        DashboardConfig_shortcutAction(DASHBOARD_SHORTCUT_LAP_TIMER)
    );
    for (uint8_t shortcut = 0;
         shortcut < DASHBOARD_SHORTCUT_COUNT; shortcut++) {
        const DashboardShortcutType type =
            (DashboardShortcutType)shortcut;
        TEST_ASSERT_TRUE(std::strcmp(
            "SHORTCUT", DashboardConfig_shortcutLabel(type)) != 0);
        TEST_ASSERT_GREATER_THAN_INT(
            0, DashboardConfig_shortcutAction(type));
    }
}

void test_dashboard_card_titles_fit_compact_cards() {
    for (uint8_t type = 0; type < DASHBOARD_CARD_COUNT; type++) {
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(
            8,
            std::strlen(DashboardConfig_cardLabel((DashboardCardType)type))
        );
    }
}

void test_dashboard_duplicate_choices_swap_slots() {
    DashboardConfig config;
    TEST_ASSERT_TRUE(DashboardConfig_setCard(
        config, 0, DASHBOARD_CARD_TIMER_2));
    TEST_ASSERT_EQUAL_UINT8(DASHBOARD_CARD_TIMER_2, config.cards[0]);
    TEST_ASSERT_EQUAL_UINT8(DASHBOARD_CARD_TIMER_1, config.cards[1]);

    TEST_ASSERT_TRUE(DashboardConfig_setShortcut(
        config, 0, DASHBOARD_SHORTCUT_SERVO_VIEW));
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_SHORTCUT_SERVO_VIEW, config.shortcuts[0]);
    TEST_ASSERT_EQUAL_UINT8(
        DASHBOARD_SHORTCUT_TRIM, config.shortcuts[1]);
}

void test_dashboard_navigation_matches_the_visible_grid() {
    TEST_ASSERT_EQUAL_UINT8(
        DASH_FOCUS_TX,
        DashboardNavigation_move(
            DASH_FOCUS_MODEL,
            false,
            true,
            false,
            false
        )
    );
    TEST_ASSERT_EQUAL_UINT8(
        DASH_FOCUS_SERVO,
        DashboardNavigation_move(
            DASH_FOCUS_TX,
            false,
            false,
            false,
            true
        )
    );
    TEST_ASSERT_EQUAL_INT(
        UI_GLOBAL_ACTION_DASHBOARD_QUICK_2,
        DashboardNavigation_actionForFocus(DASH_FOCUS_SERVO)
    );
}

void test_corrupted_channel_layout_cannot_validate() {
    ModelConfig model = validModelForSafetyTests();
    model.channels[3].minOut = CRSF_CHANNEL_MAX;
    TEST_ASSERT_EQUAL_UINT8(
        MODEL_VALIDATION_INVALID,
        ModelValidation_normalize(model)
    );

    model = validModelForSafetyTests();
    model.channels[4].source = (ChannelSource)255;
    TEST_ASSERT_EQUAL_UINT8(
        MODEL_VALIDATION_INVALID,
        ModelValidation_normalize(model)
    );
}

void test_recoverable_model_values_are_normalized() {
    ModelConfig model = validModelForSafetyTests();
    model.digitalTrimStepPercent[0] = 99;
    model.failsafe.mode = (FailsafeMode)255;
    model.failsafe.channelPercent[0] = 127;

    TEST_ASSERT_EQUAL_UINT8(
        MODEL_VALIDATION_NORMALIZED,
        ModelValidation_normalize(model)
    );
    TEST_ASSERT_EQUAL_UINT8(20, model.digitalTrimStepPercent[0]);
    TEST_ASSERT_EQUAL_UINT8(FAILSAFE_HOLD, model.failsafe.mode);
    TEST_ASSERT_EQUAL_INT8(100, model.failsafe.channelPercent[0]);
}

void test_transport_inhibits_do_not_freeze_local_controls() {
    RuntimeSafety_begin();
    RuntimeSafety_setStartupInhibit(false);
    RuntimeSafety_setReceiverMatchInhibit(true);

    TEST_ASSERT_TRUE(RuntimeSafety_isTransportInhibitActive());
    TEST_ASSERT_EQUAL_UINT16(1300, RuntimeSafety_applySteering(1300));
    TEST_ASSERT_EQUAL_UINT16(1500, RuntimeSafety_applyThrottle(1500));

    RuntimeSafety_setReceiverMatchInhibit(false);
    RuntimeSafety_setConfigurationInhibit(true);
    TEST_ASSERT_TRUE(RuntimeSafety_isTransportInhibitActive());
    TEST_ASSERT_FALSE(RuntimeSafety_isControlInhibitActive());
}

void test_fault_inhibit_centers_local_primary_controls() {
    RuntimeSafety_begin();
    RuntimeSafety_setStartupInhibit(false);
    RuntimeSafety_setReceiverMatchInhibit(false);
    RuntimeSafety_setFaultInhibit(true);

    TEST_ASSERT_TRUE(RuntimeSafety_isControlInhibitActive());
    TEST_ASSERT_EQUAL_UINT16(
        CRSF_CHANNEL_MID,
        RuntimeSafety_applySteering(CRSF_CHANNEL_MIN)
    );
    TEST_ASSERT_EQUAL_UINT16(
        CRSF_CHANNEL_MID,
        RuntimeSafety_applyThrottle(CRSF_CHANNEL_MAX)
    );
}

void test_display_orientations_keep_expected_geometry() {
    TEST_ASSERT_EQUAL_UINT8(3, DISPLAY_ORIENTATION_DEFAULT);
    TEST_ASSERT_FALSE(DisplayOrientation_isPortrait(
        DISPLAY_ORIENTATION_LANDSCAPE));
    TEST_ASSERT_FALSE(DisplayOrientation_isPortrait(
        DISPLAY_ORIENTATION_LANDSCAPE_FLIPPED));
    TEST_ASSERT_TRUE(DisplayOrientation_isPortrait(
        DISPLAY_ORIENTATION_PORTRAIT_RIGHT));
    TEST_ASSERT_TRUE(DisplayOrientation_isPortrait(
        DISPLAY_ORIENTATION_PORTRAIT_LEFT));
    TEST_ASSERT_EQUAL_UINT16(480,
        DisplayOrientation_width(DISPLAY_ORIENTATION_LANDSCAPE));
    TEST_ASSERT_EQUAL_UINT16(320,
        DisplayOrientation_height(DISPLAY_ORIENTATION_LANDSCAPE));
    TEST_ASSERT_EQUAL_UINT16(320,
        DisplayOrientation_width(DISPLAY_ORIENTATION_PORTRAIT_RIGHT));
    TEST_ASSERT_EQUAL_UINT16(480,
        DisplayOrientation_height(DISPLAY_ORIENTATION_PORTRAIT_RIGHT));
}

}  // namespace

int main(int, char **) {
    UNITY_BEGIN();
    RUN_TEST(test_analog_discovery_rejects_floating_gpio);
    RUN_TEST(test_analog_discovery_requires_repeatable_full_sequence);
    RUN_TEST(test_analog_discovery_rejects_two_coherent_moving_controls);
    RUN_TEST(test_delete_middle_is_resumable);
    RUN_TEST(test_delete_last_skips_model_moves);
    RUN_TEST(test_invalid_delete_journal_is_rejected);
    RUN_TEST(test_compact_model_catalog_tracks_identity_without_full_model_array);
    RUN_TEST(test_elrs_parameter_risk_classification);
    RUN_TEST(test_delete_recovers_at_every_power_loss_boundary);
    RUN_TEST(test_transport_safety_frame_preserves_channel_semantics);
    RUN_TEST(test_throttle_output_neutral_validation_uses_final_channel_value);
    RUN_TEST(test_rx_battery_auto_never_guesses_a_lower_cell_count);
    RUN_TEST(test_endpoint_percent_uses_normalized_travel_not_crsf_counts);
    RUN_TEST(test_channel_scaling_has_one_consistent_endpoint_mapping);
    RUN_TEST(test_throttle_fault_waits_for_live_control_data);
    RUN_TEST(test_module_detection_rejects_stale_cached_responses);
    RUN_TEST(test_packet_rate_labels_cover_parameter_and_rf_mode_inputs);
    RUN_TEST(test_dashboard_presets_round_trip_and_custom_changes_are_detected);
    RUN_TEST(test_dashboard_schema_one_has_bounded_fixed_records);
    RUN_TEST(test_dashboard_classic_schema_round_trips_without_repair);
    RUN_TEST(test_dashboard_custom_slots_are_bounded_and_classic_is_protected);
    RUN_TEST(test_dashboard_unknown_schema_is_not_interpreted);
    RUN_TEST(test_dashboard_truncated_record_is_rejected_without_output_change);
    RUN_TEST(test_dashboard_repairs_geometry_ids_overlap_and_focus_order);
    RUN_TEST(test_dashboard_accepts_every_schema_one_widget_type);
    RUN_TEST(test_dashboard_widget_registry_covers_every_stable_type);
    RUN_TEST(test_dashboard_channel_monitor_count_controls_minimum_width);
    RUN_TEST(test_dashboard_presets_replace_one_page_and_keep_its_slot_name);
    RUN_TEST(test_dashboard_widget_registry_maps_only_approved_actions);
    RUN_TEST(test_dashboard_legacy_adapter_keeps_cards_and_shortcuts);
    RUN_TEST(test_dashboard_widget_presentation_uses_geometry);
    RUN_TEST(test_dashboard_widget_navigation_follows_geometry);
    RUN_TEST(test_dashboard_validator_applies_widget_specific_size_limits);
    RUN_TEST(test_dashboard_data_registry_covers_every_stable_source_id);
    RUN_TEST(test_dashboard_data_registry_expires_stale_telemetry);
    RUN_TEST(test_dashboard_data_registry_formats_configured_units);
    RUN_TEST(test_dashboard_channel_sources_require_a_configured_option);
    RUN_TEST(test_dashboard_actions_match_configured_features);
    RUN_TEST(test_dashboard_card_titles_fit_compact_cards);
    RUN_TEST(test_dashboard_duplicate_choices_swap_slots);
    RUN_TEST(test_dashboard_navigation_matches_the_visible_grid);
    RUN_TEST(test_corrupted_channel_layout_cannot_validate);
    RUN_TEST(test_recoverable_model_values_are_normalized);
    RUN_TEST(test_transport_inhibits_do_not_freeze_local_controls);
    RUN_TEST(test_fault_inhibit_centers_local_primary_controls);
    RUN_TEST(test_display_orientations_keep_expected_geometry);
    return UNITY_END();
}
