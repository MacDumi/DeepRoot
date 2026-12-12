#include "battery.h"

#include <algorithm>
#include <cinttypes>
#include <climits>

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_cali_scheme.h>
#include <esp_adc/adc_continuous.h>
#include <esp_log.h>
#include <esp_openthread.h>
#include <esp_openthread_lock.h>
#include <esp_rom_sys.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <openthread/link.h>
#include <openthread/thread.h>

#include "adc_bus.h"
#include "app_config.h"

namespace battery {

static const char *TAG = "battery";

using namespace app_config::battery;

static constexpr size_t kCurvePoints = sizeof(kCurve) / sizeof(kCurve[0]);

static adc_cali_handle_t s_cali = nullptr;
static bool s_cali_enabled = false;

/* Piecewise-linear interpolation across kCurve. */
static uint8_t curve_lookup(int mv)
{
    if (mv >= kCurve[0].mv) {
        return kCurve[0].percent;
    }
    if (mv <= kCurve[kCurvePoints - 1].mv) {
        return kCurve[kCurvePoints - 1].percent;
    }

    for (size_t i = 1; i < kCurvePoints; ++i) {
        if (mv >= kCurve[i].mv) {
            const CurvePoint &hi = kCurve[i - 1];
            const CurvePoint &lo = kCurve[i];
            const int span = hi.mv - lo.mv;
            const int delta = hi.percent - lo.percent;
            return static_cast<uint8_t>(lo.percent + (mv - lo.mv) * delta / span);
        }
    }
    return 0;
}

esp_err_t init(void)
{
    adc_cali_curve_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = ADC_UNIT_1;
    cali_cfg.chan = kBatteryChannel;
    cali_cfg.atten = kAttenuation;
    cali_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) == ESP_OK) {
        s_cali_enabled = true;
    } else {
        /* Without calibration the raw counts are not millivolts */
        ESP_LOGW(TAG, "ADC calibration unavailable; battery will report unknown");
    }

    ESP_LOGI(TAG, "battery sense on ADC channel %d", kBatteryChannel);
    return ESP_OK;
}

esp_err_t read_millivolts(int *out_mv)
{
    if (out_mv == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!s_cali_enabled) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    adc_oneshot_unit_handle_t adc = nullptr;
    esp_err_t err = adc_bus::open(kBatteryChannel, kAttenuation, &adc);
    if (err != ESP_OK) {
        return err;
    }

    uint32_t sum = 0;
    for (int i = 0; i < kOversampleCount; ++i) {
        if (i > 0) {
            esp_rom_delay_us(kSampleIntervalUs);
        }

        int raw = 0;
        err = adc_oneshot_read(adc, kBatteryChannel, &raw);
        if (err != ESP_OK) {
            break;
        }
        sum += static_cast<uint32_t>(raw);
    }

    adc_bus::close();
    if (err != ESP_OK) {
        return err;
    }

    const int raw_mean =
        static_cast<int>((sum + kOversampleCount / 2) / kOversampleCount);

    return adc_cali_raw_to_voltage(s_cali, raw_mean, out_mv);
}

/* Make the radio transmit now: one MAC data poll to the parent.
 *
 * Only valid as an attached sleepy child. */
static bool send_data_poll(void)
{
    if (!esp_openthread_lock_acquire(kLoadOtLockTimeout)) {
        return false;
    }
    otInstance *instance = esp_openthread_get_instance();
    bool sent = false;
    if (instance != nullptr && otThreadGetDeviceRole(instance) == OT_DEVICE_ROLE_CHILD &&
        !otThreadGetLinkMode(instance).mRxOnWhenIdle) {
        sent = otLinkSendDataRequest(instance) == OT_ERROR_NONE;
    }
    esp_openthread_lock_release();
    return sent;
}

/* Lowest and highest cell voltage across a data poll, from 200 us block
 * averages of continuous ADC samples. */
static esp_err_t capture_under_load(int *min_mv, int *max_mv)
{
    if (min_mv == nullptr || max_mv == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_cali_enabled) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    esp_err_t err = adc_bus::acquire();
    if (err != ESP_OK) {
        return err;
    }

    static uint8_t s_frame[kLoadFrameBytes];   // static: keeps 512 B off the task stack
    adc_continuous_handle_t handle = nullptr;
    bool started = false;
    bool poll_sent = false;
    uint32_t samples = 0;
    uint32_t block_sum = 0;
    uint32_t block_len = 0;
    int min_raw = INT_MAX;
    int max_raw = INT_MIN;
    TickType_t t0 = 0;
    adc_continuous_handle_cfg_t handle_cfg = {};
    adc_digi_pattern_config_t pattern = {};
    adc_continuous_config_t cfg = {};

    handle_cfg.max_store_buf_size = kLoadPoolBytes;
    handle_cfg.conv_frame_size = kLoadFrameBytes;
    err = adc_continuous_new_handle(&handle_cfg, &handle);
    if (err != ESP_OK) {
        handle = nullptr;
        goto cleanup;
    }

    pattern.atten = kAttenuation;
    pattern.channel = kBatteryChannel;
    pattern.unit = ADC_UNIT_1;
    pattern.bit_width = SOC_ADC_DIGI_MAX_BITWIDTH;
    cfg.pattern_num = 1;
    cfg.adc_pattern = &pattern;
    cfg.sample_freq_hz = kLoadSampleHz;
    cfg.conv_mode = ADC_CONV_SINGLE_UNIT_1;
    cfg.format = ADC_DIGI_OUTPUT_FORMAT_TYPE2;
    err = adc_continuous_config(handle, &cfg);
    if (err != ESP_OK) {
        goto cleanup;
    }

    err = adc_continuous_start(handle);
    if (err != ESP_OK) {
        goto cleanup;
    }
    started = true;
    t0 = xTaskGetTickCount();

    for (;;) {
        const TickType_t elapsed = xTaskGetTickCount() - t0;
        if (!poll_sent && elapsed >= pdMS_TO_TICKS(kLoadBaselineMs)) {
            if (!send_data_poll()) {
                err = ESP_ERR_INVALID_STATE;   // nothing transmitted: the window would only show rest
                goto cleanup;
            }
            poll_sent = true;
            t0 = xTaskGetTickCount();          // window counts from the poll
            continue;
        }
        if (poll_sent && elapsed >= pdMS_TO_TICKS(kLoadWindowMs)) {
            break;
        }
        uint32_t len = 0;
        err = adc_continuous_read(handle, s_frame, sizeof(s_frame), &len, kLoadReadTimeoutMs);
        if (err == ESP_ERR_TIMEOUT) {
            continue;
        }
        if (err != ESP_OK) {
            goto cleanup;
        }

        if (!poll_sent) {
            continue;
        }
        for (uint32_t i = 0; i + SOC_ADC_DIGI_RESULT_BYTES <= len; i += SOC_ADC_DIGI_RESULT_BYTES) {
            const auto *s = reinterpret_cast<const adc_digi_output_data_t *>(&s_frame[i]);
            if (s->type2.channel != static_cast<uint32_t>(kBatteryChannel)) {
                continue;
            }
            block_sum += s->type2.data;
            ++samples;
            if (++block_len == kLoadBlockSamples) {
                const int avg = static_cast<int>((block_sum + kLoadBlockSamples / 2) / kLoadBlockSamples);
                min_raw = std::min(min_raw, avg);
                max_raw = std::max(max_raw, avg);
                block_sum = 0;
                block_len = 0;
            }
        }
    }
    err = ESP_OK;

cleanup:
    if (started) {
        const esp_err_t stop_err = adc_continuous_stop(handle);
        if (stop_err != ESP_OK) {
            ESP_LOGE(TAG, "ADC continuous stop failed: %s", esp_err_to_name(stop_err));
        }
    }
    if (handle != nullptr) {
        const esp_err_t deinit_err = adc_continuous_deinit(handle);
        if (deinit_err != ESP_OK) {
            /* The APB pm lock would stay alive and light sleep could be blocked. */
            ESP_LOGE(TAG, "ADC continuous deinit failed: %s", esp_err_to_name(deinit_err));
        }
    }
    adc_bus::release();
    ESP_LOGD(TAG, "under-load capture: %" PRIu32 " samples", samples);

    if (err != ESP_OK) {
        return err;
    }
    if (samples < kLoadMinSamples || min_raw == INT_MAX) {
        return ESP_ERR_INVALID_SIZE;
    }
    err = adc_cali_raw_to_voltage(s_cali, min_raw, min_mv);
    if (err == ESP_OK) {
        err = adc_cali_raw_to_voltage(s_cali, max_raw, max_mv);
    }
    return err;
}

nullable<uint8_t> read_percent(bool under_load)
{
    nullable<uint8_t> unknown;

    int cell_mv = 0;
    if (read_millivolts(&cell_mv) != ESP_OK) {
        ESP_LOGW(TAG, "battery ADC read failed");
        return unknown;
    }

    if (cell_mv < kMinPlausibleMv || cell_mv > kMaxPlausibleMv) {
        ESP_LOGW(TAG, "%d mV/cell outside plausible alkaline range (%d-%d), "
                      "reporting null -- check the sense pin",
                 cell_mv, kMinPlausibleMv, kMaxPlausibleMv);
        return unknown;
    }

    uint8_t percent = curve_lookup(cell_mv);
    ESP_LOGI(TAG, "battery %d mV -> %u%%", cell_mv, percent);

    if (!under_load) {
        return nullable<uint8_t>(percent);
    }

    int min_mv = 0;
    int max_mv = 0;
    const esp_err_t err = capture_under_load(&min_mv, &max_mv);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "battery under load not measured (%s); using the at-rest estimate",
                 esp_err_to_name(err));
        return nullable<uint8_t>(percent);
    }

    const uint8_t load_percent = curve_lookup(min_mv);
    percent = std::min(percent, load_percent);
    ESP_LOGI(TAG, "battery under load: min %d mV -> %u%% (max %d mV, sag %d mV); reporting %u%%",
             min_mv, load_percent, max_mv, max_mv - min_mv, percent);
    return nullable<uint8_t>(percent);
}

}  // namespace battery
