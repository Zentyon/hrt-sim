#include <Arduino.h>
#include <driver/i2s.h>
#include "pinout.h"
#include "audio.h"

// 1 = pin SD del ampli en LOW todo el tiempo (ampli apagado). Era una prueba
// de alimentacion del TFT; descartada, se deja en 0 (audio normal).
#define TEMP_SD_LOW 0

// 16 kHz: tasa de la voz Opus (.bop) y de los beeps. Un solo driver
// para todo (si cada uno usara su tasa habria que reinstalarlo).
#define SAMPLE_RATE 16000

// Amplitud de beeps rebajada (antes 22000): menos pico de corriente en el
// 3V3 compartido con TFT/teclado, que es lo que corrompe el panel.
#define BEEP_AMP 12000

void audioMute();
void audioUnmute();

// Escribe todo el bloque, tolerando escrituras parciales del DMA. Si el
// driver se atasca, aborta el bloque completo (nunca deja medio bloque).
static bool audioWriteAll(const int16_t *data, size_t samples, TickType_t timeout)
{
    if (!data || samples == 0) return true;
    const uint8_t *p = (const uint8_t *)data;
    size_t remaining = samples * sizeof(int16_t);
    while (remaining > 0)
    {
        size_t written = 0;
        esp_err_t err = i2s_write(I2S_NUM_0, p, remaining, &written, timeout);
        if (err != ESP_OK || written == 0) return false;
        p += written;
        remaining -= written;
    }
    return true;
}

void beep(int freq, int durationMs)
{
    int frames = SAMPLE_RATE * durationMs / 1000;
    if (frames <= 0) return;

    audioUnmute();

    // Generacion por bloques con fase continua: sin malloc y sin picos
    // de memoria que fragmenten el heap.
    static int16_t chunk[256];
    const int ramp = SAMPLE_RATE * 5 / 1000;  // rampa de 5 ms
    double phase = 0.0;
    const double step = 2.0 * 3.14159265358979 * freq / SAMPLE_RATE;

    int done = 0;
    while (done < frames)
    {
        int n = frames - done;
        if (n > (int)(sizeof(chunk) / sizeof(chunk[0]))) n = sizeof(chunk) / sizeof(chunk[0]);

        for (int i = 0; i < n; i++)
        {
            int idx = done + i;
            float env = 1.0f;
            if (idx < ramp)                 env = (float)idx / ramp;
            else if (idx > frames - ramp)   env = (float)(frames - idx) / ramp;
            chunk[i] = (int16_t)(sin(phase) * BEEP_AMP * env);
            phase += step;
        }
        if (!audioWriteAll(chunk, n, pdMS_TO_TICKS(200))) break;
        done += n;
    }

    // Cola de silencio para que el ampli termine en cero.
    static const int16_t silence[256] = {0};
    audioWriteAll(silence, 256, pdMS_TO_TICKS(200));
    delay(20);
    audioMute();
}

bool initAudio()
{
    pinMode(PIN_I2S_SD, OUTPUT);
    digitalWrite(PIN_I2S_SD, HIGH);
    delay(10);

    i2s_config_t i2s_config = {};
    i2s_config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    i2s_config.sample_rate = SAMPLE_RATE;
    i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    i2s_config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
    i2s_config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    i2s_config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    // 8 x 512 frames = 256 ms de margen: absorbe los stalls de LittleFS
    // al leer/decodificar Opus sin underrun.
    i2s_config.dma_buf_count = 8;
    i2s_config.dma_buf_len = 512;
    i2s_config.use_apll = false;

    esp_err_t err = i2s_driver_install(I2S_NUM_0, &i2s_config, 0, NULL);
    if (err != ESP_OK) return false;

    i2s_pin_config_t pin_config = {};
    pin_config.bck_io_num = PIN_I2S_BCLK;
    pin_config.ws_io_num = PIN_I2S_LRC;
    pin_config.data_out_num = PIN_I2S_DIN;
    // I2S_PIN_NO_CHANGE (-1) hace que el driver intente configurar un
    // pin invalido y dispare "gpio_pullup_en" en consola. Usamos un
    // GPIO real libre (RX2 = 16) como data_in (no se usa en modo TX).
    pin_config.data_in_num = 16;

    err = i2s_set_pin(I2S_NUM_0, &pin_config);
    if (err != ESP_OK) return false;

    i2s_zero_dma_buffer(I2S_NUM_0);

    // SD en HIGH (o LOW si TEMP_SD_LOW): el silencio se hace por datos
    // (ver audioMute()).
    digitalWrite(PIN_I2S_SD, TEMP_SD_LOW ? LOW : HIGH);
    return true;
}

void audioUnmute()
{
    digitalWrite(PIN_I2S_SD, TEMP_SD_LOW ? LOW : HIGH);
    delay(2);
}

void audioMute()
{
    // Silencio por datos, no por SD: se vacia el DMA con ceros.
    i2s_zero_dma_buffer(I2S_NUM_0);
}

void audioWritePCMGain(const int16_t* data, size_t samples, float gain)
{
    if (!data || samples == 0) return;

    // Bloque estatico: evita malloc/free en cada frase (fragmentacion).
    static int16_t buf[512];
    size_t pos = 0;
    while (pos < samples)
    {
        size_t n = samples - pos;
        if (n > sizeof(buf) / sizeof(buf[0])) n = sizeof(buf) / sizeof(buf[0]);

        for (size_t i = 0; i < n; i++)
        {
            float s = (float)data[pos + i] * gain;
            if (s > 32767.0f) s = 32767.0f;
            if (s < -32768.0f) s = -32768.0f;
            buf[i] = (int16_t)s;
        }
        if (!audioWriteAll(buf, n, pdMS_TO_TICKS(500))) break;
        pos += n;
    }
}

void audioWritePCM(const int16_t* data, size_t samples)
{
    audioWritePCMGain(data, samples, 1.0f);
}

void audioPlayPCM(const int16_t* pcm, size_t sampleCount, float gain)
{
    if (!pcm || sampleCount == 0) return;

    audioUnmute();
    audioWritePCMGain(pcm, sampleCount, gain);

    static const int16_t silence[256] = {0};
    audioWriteAll(silence, 256, pdMS_TO_TICKS(200));
    delay(20);
    audioMute();
}
