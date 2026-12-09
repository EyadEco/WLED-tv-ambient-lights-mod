#include "wled.h"
#include "camera_manager.h"


namespace tvamb {

// Initialise the OV2640 through esp32-camera. Must run on the camera task (core 0): the driver installs its
// I2S0 interrupt on the calling core, which keeps camera ISRs off the core running WLED's LED output.
esp_err_t CameraManager::begin(const CameraPins& pins, const CameraSettings& cfg) {
  if (_state == CamState::Running) return ESP_OK;
  _state = CamState::Starting;
  _grabFailures = 0;

#if defined(CONFIG_IDF_TARGET_ESP32)
  // classic ESP32: the JPEG DMA ring must be one contiguous DMA-capable block; refuse early instead of failing deep inside the driver
  const size_t largestDma = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
  if (largestDma < DMA_RING_BYTES + 4096) {
    DEBUG_PRINTF_P(PSTR("TVAmb: largest DMA block %u B too small for camera\n"), (unsigned)largestDma);
    _lastError = ESP_ERR_NO_MEM;
    _state = CamState::Error;
    return _lastError;
  }
#endif
  // frame buffers go to PSRAM when present (e.g. S3 N16R8); without PSRAM they stay in internal DRAM
  const bool usePsram = psramFound() && ESP.getPsramSize() > 0;

  camera_config_t c = {};
  c.pin_d0 = pins.pin[CAM_D0]; c.pin_d1 = pins.pin[CAM_D1]; c.pin_d2 = pins.pin[CAM_D2]; c.pin_d3 = pins.pin[CAM_D3];
  c.pin_d4 = pins.pin[CAM_D4]; c.pin_d5 = pins.pin[CAM_D5]; c.pin_d6 = pins.pin[CAM_D6]; c.pin_d7 = pins.pin[CAM_D7];
  c.pin_vsync = pins.pin[CAM_VSYNC];
  c.pin_href  = pins.pin[CAM_HREF];
  c.pin_pclk  = pins.pin[CAM_PCLK];
  c.pin_xclk  = pins.pin[CAM_XCLK];
  c.pin_sccb_sda = pins.pin[CAM_SDA];
  c.pin_sccb_scl = pins.pin[CAM_SCL];
  c.pin_pwdn  = pins.pin[CAM_PWDN];
  c.pin_reset = pins.pin[CAM_RESET];
  c.xclk_freq_hz = (int)cfg.xclkHz;
  c.ledc_timer   = XCLK_LEDC_TIMER;
  c.ledc_channel = XCLK_LEDC_CHANNEL;
  c.pixel_format = PIXFORMAT_JPEG;
  c.frame_size   = cfg.frameSize;
  c.jpeg_quality = cfg.jpegQuality;
  c.fb_count     = cfg.fbCount;
  c.fb_location  = usePsram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  c.grab_mode    = (cfg.fbCount > 1) ? CAMERA_GRAB_LATEST : CAMERA_GRAB_WHEN_EMPTY;
  c.sccb_i2c_port = 1;                  // camera SCCB on I2C port 1; WLED's Wire uses port 0

  _lastError = esp_camera_init(&c);
  if (_lastError != ESP_OK) {
    DEBUG_PRINTF_P(PSTR("TVAmb: esp_camera_init failed 0x%x\n"), (unsigned)_lastError);
    esp_camera_deinit(); // release whatever the driver allocated before failing
    _state = CamState::Error;
    return _lastError;
  }

  sensor_t* s = esp_camera_sensor_get();
  _pid = s ? s->id.PID : 0;
  if (_pid != OV2640_PID) {
    // other sensors may work, but settings and timing were only planned for the OV2640
    DEBUG_PRINTF_P(PSTR("TVAmb: unexpected sensor PID 0x%x\n"), (unsigned)_pid);
  }
  _state = CamState::Running;
  return ESP_OK;
}

void CameraManager::end() {
  if (_state == CamState::Off) return;
  esp_camera_deinit(); // safe to call after a failed init as well
  _state = CamState::Off;
}

camera_fb_t* CameraManager::grab() {
  if (_state != CamState::Running) return nullptr;
  camera_fb_t* fb = esp_camera_fb_get(); // blocks this task only; driver has its own timeout
  if (!fb) { _grabFailures++; return nullptr; }
  if (fb->format != PIXFORMAT_JPEG || fb->len == 0) {
    esp_camera_fb_return(fb);
    _grabFailures++;
    return nullptr;
  }
  return fb;
}

void CameraManager::release(camera_fb_t* fb) {
  if (fb) esp_camera_fb_return(fb);
}

esp_err_t CameraManager::applySensorSettings(const SensorSettings& v) {
  if (_state != CamState::Running) return ESP_ERR_INVALID_STATE;
  sensor_t* s = esp_camera_sensor_get();
  if (!s) return ESP_FAIL;
  int err = 0; // sensor setters return 0 on success
  if (s->set_hmirror)       err |= s->set_hmirror(s, v.hmirror);
  if (s->set_vflip)         err |= s->set_vflip(s, v.vflip);
  if (s->set_brightness)    err |= s->set_brightness(s, v.brightness);
  if (s->set_contrast)      err |= s->set_contrast(s, v.contrast);
  if (s->set_saturation)    err |= s->set_saturation(s, v.saturation);
  if (s->set_whitebal)      err |= s->set_whitebal(s, v.autoWhiteBalance);
  if (s->set_awb_gain)      err |= s->set_awb_gain(s, v.autoWhiteBalance);
  if (s->set_wb_mode)       err |= s->set_wb_mode(s, v.wbMode);
  if (s->set_exposure_ctrl) err |= s->set_exposure_ctrl(s, v.autoExposure);
  if (!v.autoExposure && s->set_aec_value) err |= s->set_aec_value(s, v.aecValue);
  if (s->set_gain_ctrl)     err |= s->set_gain_ctrl(s, v.autoGain);
  if (!v.autoGain && s->set_agc_gain) err |= s->set_agc_gain(s, v.agcGain);
  return err ? ESP_FAIL : ESP_OK;
}

} // namespace tvamb

