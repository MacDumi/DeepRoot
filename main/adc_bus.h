/*
 * Shared ADC1 access, opened per reading
 *
 */

#pragma once

#include <esp_adc/adc_oneshot.h>
#include <esp_err.h>

namespace adc_bus {

/** Create the lock. Call once, before any open(). */
esp_err_t init(void);

/** Bring the ADC up with one channel configured, and take exclusive use of it.
 *
 * Blocks while another reader holds the bus. Every successful open() must be
 * matched by close(). On failure the bus is not held.
 *
 * @param channel  ADC1 channel to configure
 * @param atten    attenuation for that channel
 * @param[out] out the unit handle, valid until close()
 */
esp_err_t open(adc_channel_t channel, adc_atten_t atten, adc_oneshot_unit_handle_t *out);

/** Power the ADC down and give up the bus. */
void close(void);

/** Take exclusive use of the ADC without creating a oneshot unit, for a reader
 * that drives it through the continuous (DMA) driver itself.
 *
 * Blocks while another reader holds the bus. Every successful acquire() must be
 * matched by release(). Do not call open() while holding it. */
esp_err_t acquire(void);

/** Give up the bus taken with acquire(). */
void release(void);

}  // namespace adc_bus
