#include "EmbeddedVoiceDriver.h"

#include <ESP_I2S.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mp3dec.h>

#include "Debug.h"

namespace {

struct VoiceAsset {
    const uint8_t *start;
    const uint8_t *end;
};

#define VOICE_ASSET(name) \
    extern const uint8_t name##_start[] \
        asm("_binary_assets_voicepack_" #name "_mp3_start"); \
    extern const uint8_t name##_end[] \
        asm("_binary_assets_voicepack_" #name "_mp3_end")

VOICE_ASSET(center_throttle);
VOICE_ASSET(inactivity_warning);
VOICE_ASSET(link_quality_low);
VOICE_ASSET(new_lap_record);
VOICE_ASSET(new_speed_record);
VOICE_ASSET(output_locked);
VOICE_ASSET(receiver_connected);
VOICE_ASSET(receiver_disconnected);
VOICE_ASSET(receiver_model_mismatch);
VOICE_ASSET(source_tx);
VOICE_ASSET(system_fault);
VOICE_ASSET(telemetry_lost);
VOICE_ASSET(temperature_critical);
VOICE_ASSET(temperature_high);
VOICE_ASSET(throttle_hold_active);
VOICE_ASSET(timer_complete);
VOICE_ASSET(transmitter_battery_critical);
VOICE_ASSET(transmitter_battery_low);
VOICE_ASSET(update_complete);
VOICE_ASSET(update_failed);
VOICE_ASSET(vehicle_armed);
VOICE_ASSET(vehicle_battery_critical);
VOICE_ASSET(vehicle_battery_low);
VOICE_ASSET(vehicle_still_connected);

#undef VOICE_ASSET

constexpr uint32_t AUDIO_TASK_STACK = 12288;
constexpr UBaseType_t AUDIO_TASK_PRIORITY = 1;

I2SClass output;
TaskHandle_t audioTask = nullptr;
portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
EmbeddedVoiceDriverSnapshot state;
int8_t bclkPin = -1;
int8_t wordSelectPin = -1;
int8_t dataPin = -1;
uint8_t volumePercent = 70;
volatile bool stopRequested = false;
volatile EmbeddedVoiceClip requestedClip = EMBEDDED_VOICE_NONE;

VoiceAsset assetFor(EmbeddedVoiceClip clip) {
    switch (clip) {
        case EMBEDDED_VOICE_SOURCE_TX:
            return {source_tx_start, source_tx_end};
        case EMBEDDED_VOICE_TX_BATTERY_LOW:
            return {transmitter_battery_low_start,
                transmitter_battery_low_end};
        case EMBEDDED_VOICE_TX_BATTERY_CRITICAL:
            return {transmitter_battery_critical_start,
                transmitter_battery_critical_end};
        case EMBEDDED_VOICE_VEHICLE_BATTERY_LOW:
            return {vehicle_battery_low_start, vehicle_battery_low_end};
        case EMBEDDED_VOICE_VEHICLE_BATTERY_CRITICAL:
            return {vehicle_battery_critical_start,
                vehicle_battery_critical_end};
        case EMBEDDED_VOICE_LINK_QUALITY_LOW:
            return {link_quality_low_start, link_quality_low_end};
        case EMBEDDED_VOICE_TELEMETRY_LOST:
            return {telemetry_lost_start, telemetry_lost_end};
        case EMBEDDED_VOICE_RECEIVER_CONNECTED:
            return {receiver_connected_start, receiver_connected_end};
        case EMBEDDED_VOICE_RECEIVER_DISCONNECTED:
            return {receiver_disconnected_start, receiver_disconnected_end};
        case EMBEDDED_VOICE_RECEIVER_MODEL_MISMATCH:
            return {receiver_model_mismatch_start,
                receiver_model_mismatch_end};
        case EMBEDDED_VOICE_CENTER_THROTTLE:
            return {center_throttle_start, center_throttle_end};
        case EMBEDDED_VOICE_THROTTLE_HOLD_ACTIVE:
            return {throttle_hold_active_start, throttle_hold_active_end};
        case EMBEDDED_VOICE_VEHICLE_ARMED:
            return {vehicle_armed_start, vehicle_armed_end};
        case EMBEDDED_VOICE_TIMER_COMPLETE:
            return {timer_complete_start, timer_complete_end};
        case EMBEDDED_VOICE_TEMPERATURE_HIGH:
            return {temperature_high_start, temperature_high_end};
        case EMBEDDED_VOICE_TEMPERATURE_CRITICAL:
            return {temperature_critical_start, temperature_critical_end};
        case EMBEDDED_VOICE_SYSTEM_FAULT:
            return {system_fault_start, system_fault_end};
        case EMBEDDED_VOICE_OUTPUT_LOCKED:
            return {output_locked_start, output_locked_end};
        case EMBEDDED_VOICE_NEW_SPEED_RECORD:
            return {new_speed_record_start, new_speed_record_end};
        case EMBEDDED_VOICE_NEW_LAP_RECORD:
            return {new_lap_record_start, new_lap_record_end};
        case EMBEDDED_VOICE_UPDATE_FAILED:
            return {update_failed_start, update_failed_end};
        case EMBEDDED_VOICE_UPDATE_COMPLETE:
            return {update_complete_start, update_complete_end};
        case EMBEDDED_VOICE_INACTIVITY_WARNING:
            return {inactivity_warning_start, inactivity_warning_end};
        case EMBEDDED_VOICE_VEHICLE_STILL_CONNECTED:
            return {vehicle_still_connected_start,
                vehicle_still_connected_end};
        default:
            return {nullptr, nullptr};
    }
}

void updatePlaybackState(
    bool playing,
    EmbeddedVoiceClip clip = EMBEDDED_VOICE_NONE
) {
    portENTER_CRITICAL(&stateMux);
    state.playing = playing;
    state.activeClip = playing ? clip : EMBEDDED_VOICE_NONE;
    portEXIT_CRITICAL(&stateMux);
}

void reportError() {
    portENTER_CRITICAL(&stateMux);
    state.errorCount++;
    portEXIT_CRITICAL(&stateMux);
}

bool playAsset(const VoiceAsset &asset, uint8_t levelPercent) {
    if (asset.start == nullptr || asset.end <= asset.start) return false;
    const uint8_t *read = asset.start;
    int available = (int)(asset.end - asset.start);
    HMP3Decoder decoder = MP3InitDecoder();
    if (decoder == nullptr) return false;
    int16_t samples[MAX_NCHAN * MAX_NGRAN * MAX_NSAMP];
    bool decodedFrame = false;
    while (available > 0 && !stopRequested) {
        const int offset = MP3FindSyncWord(
            const_cast<unsigned char *>(read), available);
        if (offset < 0) break;
        read += offset;
        available -= offset;
        MP3FrameInfo info = {};
        const int error = MP3Decode(
            decoder,
            const_cast<unsigned char **>(&read),
            &available,
            samples,
            0
        );
        if (error != 0) {
            MP3FreeDecoder(decoder);
            return false;
        }
        MP3GetLastFrameInfo(decoder, &info);
        if (info.bitsPerSample != 16 || info.outputSamps <= 0 ||
            info.outputSamps > MAX_NCHAN * MAX_NGRAN * MAX_NSAMP) {
            MP3FreeDecoder(decoder);
            return false;
        }
        const int32_t level = constrain(levelPercent, 0, 100);
        if (info.nChans == 1) {
            for (int index = info.outputSamps - 1; index >= 0; index--) {
                const int16_t sample = (int16_t)(
                    ((int32_t)samples[index] * level) / 100);
                samples[index * 2] = sample;
                samples[index * 2 + 1] = sample;
            }
            info.outputSamps *= 2;
        } else {
            for (int index = 0; index < info.outputSamps; index++) {
                samples[index] = (int16_t)(
                    ((int32_t)samples[index] * level) / 100);
            }
        }
        if (!output.configureTX(
                info.samprate,
                I2S_DATA_BIT_WIDTH_16BIT,
                I2S_SLOT_MODE_STEREO) ||
            output.write(
                reinterpret_cast<const uint8_t *>(samples),
                (size_t)info.outputSamps * sizeof(int16_t)) !=
                (size_t)info.outputSamps * sizeof(int16_t)) {
            MP3FreeDecoder(decoder);
            return false;
        }
        decodedFrame = true;
    }
    MP3FreeDecoder(decoder);
    return decodedFrame || stopRequested;
}

bool playKeyClick(uint8_t levelPercent) {
    constexpr int FRAME_COUNT = 640;
    constexpr int CHUNK_FRAMES = 128;
    int16_t samples[CHUNK_FRAMES * 2];
    const int32_t level = constrain(levelPercent, 0, 100);
    for (int offset = 0; offset < FRAME_COUNT && !stopRequested;
         offset += CHUNK_FRAMES) {
        const int frames = min(CHUNK_FRAMES, FRAME_COUNT - offset);
        for (int index = 0; index < frames; index++) {
            const int frame = offset + index;
            const int32_t envelope = FRAME_COUNT - frame;
            const int32_t amplitude =
                (7000L * level * envelope) / (100L * FRAME_COUNT);
            const int16_t sample = (frame / 8) % 2 == 0
                ? (int16_t)amplitude : (int16_t)-amplitude;
            samples[index * 2] = sample;
            samples[index * 2 + 1] = sample;
        }
        const size_t bytes = (size_t)frames * 2U * sizeof(int16_t);
        if (output.write(reinterpret_cast<const uint8_t *>(samples), bytes) !=
            bytes) return false;
    }
    return !stopRequested;
}

void audioTaskMain(void *) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        const EmbeddedVoiceClip clip = requestedClip;
        requestedClip = EMBEDDED_VOICE_NONE;
        stopRequested = false;
        int8_t bclk = -1;
        int8_t ws = -1;
        int8_t data = -1;
        uint8_t level = 0;
        portENTER_CRITICAL(&stateMux);
        bclk = bclkPin;
        ws = wordSelectPin;
        data = dataPin;
        level = volumePercent;
        const bool configured = state.configured;
        portEXIT_CRITICAL(&stateMux);
        if (!configured || clip == EMBEDDED_VOICE_NONE) continue;

        output.end();
        output.setPins(bclk, ws, data);
        if (!output.begin(
                I2S_MODE_STD,
                32000,
                I2S_DATA_BIT_WIDTH_16BIT,
                I2S_SLOT_MODE_STEREO)) {
            reportError();
            updatePlaybackState(false);
            continue;
        }
        portENTER_CRITICAL(&stateMux);
        state.ready = true;
        portEXIT_CRITICAL(&stateMux);
        updatePlaybackState(true, clip);
        const bool played = clip == EMBEDDED_VOICE_KEY_CLICK
            ? playKeyClick(level)
            : playAsset(assetFor(clip), level);
        if (!played) {
            reportError();
            DEBUG_PRINTLN("[AUDIO] Embedded voice playback failed");
        }
        output.end();
        updatePlaybackState(false);
    }
}

bool pinsValid(int8_t bclk, int8_t ws, int8_t data) {
    return bclk >= 0 && ws >= 0 && data >= 0 &&
        bclk != ws && bclk != data && ws != data;
}

}  // namespace

void EmbeddedVoiceDriver_configure(
    int8_t newBclkPin,
    int8_t newWordSelectPin,
    int8_t newDataPin,
    uint8_t newVolumePercent
) {
    stopRequested = true;
    portENTER_CRITICAL(&stateMux);
    bclkPin = newBclkPin;
    wordSelectPin = newWordSelectPin;
    dataPin = newDataPin;
    volumePercent = (uint8_t)constrain(newVolumePercent, 0, 100);
    state.configured = pinsValid(bclkPin, wordSelectPin, dataPin);
    state.ready = state.configured;
    if (!state.configured) {
        state.playing = false;
        state.activeClip = EMBEDDED_VOICE_NONE;
    }
    portEXIT_CRITICAL(&stateMux);
    if (state.configured && audioTask == nullptr) {
        if (xTaskCreatePinnedToCore(
                audioTaskMain,
                "VoiceAudio",
                AUDIO_TASK_STACK,
                nullptr,
                AUDIO_TASK_PRIORITY,
                &audioTask,
                1) != pdPASS) {
            portENTER_CRITICAL(&stateMux);
            state.configured = false;
            state.ready = false;
            state.errorCount++;
            portEXIT_CRITICAL(&stateMux);
        }
    }
}

void EmbeddedVoiceDriver_setVolume(uint8_t newVolumePercent) {
    portENTER_CRITICAL(&stateMux);
    volumePercent = (uint8_t)constrain(newVolumePercent, 0, 100);
    portEXIT_CRITICAL(&stateMux);
}

bool EmbeddedVoiceDriver_play(EmbeddedVoiceClip clip) {
    if (clip == EMBEDDED_VOICE_NONE || audioTask == nullptr) return false;
    portENTER_CRITICAL(&stateMux);
    const bool accepted = state.configured && !state.playing;
    if (accepted) {
        state.playing = true;
        state.activeClip = clip;
    }
    portEXIT_CRITICAL(&stateMux);
    if (!accepted) return false;
    requestedClip = clip;
    xTaskNotifyGive(audioTask);
    return true;
}

void EmbeddedVoiceDriver_stop() {
    stopRequested = true;
}

EmbeddedVoiceDriverSnapshot EmbeddedVoiceDriver_snapshot() {
    portENTER_CRITICAL(&stateMux);
    const EmbeddedVoiceDriverSnapshot snapshot = state;
    portEXIT_CRITICAL(&stateMux);
    return snapshot;
}
