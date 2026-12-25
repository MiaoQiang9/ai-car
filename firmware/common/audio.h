#pragma once

#include "core.h"
#include "esp_err.h"

// Single reader. Each call fills the requested samples or fails.
esp_err_t audio_start(void);
esp_err_t audio_read(int16_t *mono, size_t samples);
