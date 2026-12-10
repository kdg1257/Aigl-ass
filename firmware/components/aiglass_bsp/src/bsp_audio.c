/* Audio: PDM mic on I2S0 (RX), MAX98357A on I2S1 (TX). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bsp_board.h"
#include "aiglass_bsp.h"
#include "driver/i2s_pdm.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/semphr.h"


static const char *TAG = "bsp_audio";

#define VOL_MAX 80
#define SPK_CHUNK 512

static i2s_chan_handle_t s_rx, s_tx;
static SemaphoreHandle_t s_spk_lock;
static uint32_t s_tx_rate = 16000;
static uint8_t s_vol = 50;
static bool s_mic_on;

esp_err_t bsp_audio_init(void)
{
    if (s_spk_lock) return ESP_OK;
    s_spk_lock = xSemaphoreCreateMutex();

    /* mic: PDM RX is only available on I2S0 */
    i2s_chan_config_t rx_cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    rx_cc.dma_frame_num = 256;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&rx_cc, NULL, &s_rx), TAG, "rx chan");
    i2s_pdm_rx_config_t pdm = {
        .clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(BSP_MIC_RATE),
        .slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .clk = BSP_MIC_CLK,
            .din = BSP_MIC_DATA,
            .invert_flags = {.clk_inv = false},
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_pdm_rx_mode(s_rx, &pdm), TAG, "pdm rx");

    /* speaker */
    i2s_chan_config_t tx_cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    tx_cc.dma_frame_num = 240;
    tx_cc.auto_clear = true;
    ESP_RETURN_ON_ERROR(i2s_new_channel(&tx_cc, &s_tx, NULL), TAG, "tx chan");
    i2s_std_config_t std = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = BSP_I2S_BCLK,
            .ws = BSP_I2S_LRCLK,
            .dout = BSP_I2S_DOUT,
            .din = I2S_GPIO_UNUSED,
        },
    };
    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(s_tx, &std), TAG, "std tx");
    ESP_LOGI(TAG, "mic PDM %d Hz, speaker I2S ready", BSP_MIC_RATE);
    return ESP_OK;
}

/* ---------------------------------------------------------------- mic */
esp_err_t bsp_mic_start(void)
{
    if (!s_rx) return ESP_ERR_INVALID_STATE;
    if (s_mic_on) return ESP_OK;
    esp_err_t err = i2s_channel_enable(s_rx);
    if (err == ESP_OK) { s_mic_on = true; bsp_load_set(BSP_LOAD_MIC, true); }
    return err;
}

size_t bsp_mic_read(int16_t *buf, size_t samples, TickType_t timeout)
{
    if (!s_mic_on || !buf || samples == 0) return 0;
    size_t got = 0;
    if (i2s_channel_read(s_rx, buf, samples * sizeof(int16_t), &got, timeout) != ESP_OK && got == 0) {
        return 0;
    }
    return got / sizeof(int16_t);
}

esp_err_t bsp_mic_stop(void)
{
    if (!s_mic_on) return ESP_OK;
    s_mic_on = false;
    bsp_load_set(BSP_LOAD_MIC, false);
    return i2s_channel_disable(s_rx);
}

/* ---------------------------------------------------------------- speaker */
esp_err_t bsp_speaker_set_volume(uint8_t pct)
{
    s_vol = pct > VOL_MAX ? VOL_MAX : pct;
    return ESP_OK;
}

uint8_t bsp_speaker_get_volume(void) { return s_vol; }

/* perceptual curve: gain = (vol/100)^2 in Q15 */
static int32_t vol_gain_q15(void)
{
    return (int32_t)s_vol * s_vol * 32768 / 10000;
}

esp_err_t bsp_speaker_play_pcm(const int16_t *pcm, size_t samples, uint32_t rate)
{
    if (!pcm || samples == 0) return ESP_ERR_INVALID_ARG;
    if (rate < 8000 || rate > 48000) return ESP_ERR_INVALID_ARG;
    if (!s_tx) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_spk_lock, portMAX_DELAY);
    esp_err_t err = ESP_OK;
    if (rate != s_tx_rate) {
        i2s_std_clk_config_t clk = I2S_STD_CLK_DEFAULT_CONFIG(rate);
        err = i2s_channel_reconfig_std_clock(s_tx, &clk);
        if (err == ESP_OK) s_tx_rate = rate;
    }
    if (err == ESP_OK) err = i2s_channel_enable(s_tx);
    bsp_load_set(BSP_LOAD_SPK, true);
    if (err == ESP_OK) {
        int16_t chunk[SPK_CHUNK];
        const int32_t g = vol_gain_q15();
        for (size_t off = 0; off < samples && err == ESP_OK; off += SPK_CHUNK) {
            size_t n = samples - off < SPK_CHUNK ? samples - off : SPK_CHUNK;
            for (size_t i = 0; i < n; i++) chunk[i] = (int16_t)((pcm[off + i] * g) >> 15);
            size_t w = 0;
            err = i2s_channel_write(s_tx, chunk, n * sizeof(int16_t), &w, pdMS_TO_TICKS(1000));
        }
        /* flush the DMA tail with silence, then stop the clock (amp idles) */
        int16_t z[SPK_CHUNK] = {0};
        size_t w;
        i2s_channel_write(s_tx, z, sizeof(z), &w, pdMS_TO_TICKS(200));
        i2s_channel_disable(s_tx);
    }
    bsp_load_set(BSP_LOAD_SPK, false);
    xSemaphoreGive(s_spk_lock);
    return err;
}
