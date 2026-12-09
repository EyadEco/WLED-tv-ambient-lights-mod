#ifndef WLED_TVAMB_CAMERA_MANAGER_H
#define WLED_TVAMB_CAMERA_MANAGER_H

#include <stdint.h>
#include "esp_err.h"
#include "esp_camera.h"

namespace tvamb {

// Pin indices into CameraPins::pin[] (order matters for config keys and pin allocation).
enum CamPin : uint8_t {
  CAM_D0 = 0, CAM_D1, CAM_D2, CAM_D3, CAM_D4, CAM_D5, CAM_D6, CAM_D7,
  CAM_VSYNC, CAM_HREF, CAM_PCLK, CAM_XCLK, CAM_SDA, CAM_SCL, CAM_PWDN, CAM_RESET,
  CAM_PIN_COUNT
};

struct CameraPins {
  int8_t pin[CAM_PIN_COUNT];
  static bool isOutput(uint8_t idx) { return idx >= CAM_XCLK; } // XCLK, SDA (open drain), SCL, PWDN, RESET drive the line
  static bool isOptional(uint8_t idx) { return idx == CAM_PWDN || idx == CAM_RESET; }
};

// Sensor settings that can be changed while the camera runs (applied from the camera task only).
struct SensorSettings {
  bool hmirror = false;
  bool vflip = false;
  bool autoExposure = true;   // false -> fixed aecValue (recommended once calibrated, TV content fools AEC)
  uint16_t aecValue = 300;    // 0..1200
  bool autoGain = true;
  uint8_t agcGain = 0;        // 0..30
  bool autoWhiteBalance = true;
  uint8_t wbMode = 0;         // 0 auto, 1 sunny, 2 cloudy, 3 office, 4 home (used when AWB is on)
  int8_t brightness = 0;      // -2..2
  int8_t contrast = 0;        // -2..2
  int8_t saturation = 0;      // -2..2
};

// Settings that need a camera re-init when changed.
struct CameraSettings {
  uint32_t xclkHz = 20000000;
  uint8_t fbCount = 1;        // 1 or 2 (2 + GRAB_LATEST lowers latency, costs one more JPEG buffer)
  uint8_t jpegQuality = 12;   // 0..63, lower = better quality, larger frames
  framesize_t frameSize = FRAMESIZE_QQVGA;
};

enum class CamState : uint8_t { Off, Starting, Running, Error };

// Thin wrapper around esp32-camera. All methods must be called from the same (camera) task.
class CameraManager {
  public:
    // XCLK uses LEDC low-speed timer 3 / channel 7; the matching WLED LEDC indices are reserved in tv_ambilight.cpp
    static constexpr ledc_timer_t   XCLK_LEDC_TIMER   = LEDC_TIMER_3;
    static constexpr ledc_channel_t XCLK_LEDC_CHANNEL = LEDC_CHANNEL_7;
    // esp32-camera on classic ESP32 allocates one 8 x 4096 byte DMA ring in JPEG mode (target/esp32/ll_cam.c); not used on S3
    static constexpr size_t DMA_RING_BYTES = 8 * 4096;

    esp_err_t begin(const CameraPins& pins, const CameraSettings& cfg);
    void end();
    camera_fb_t* grab();               // nullptr on failure
    void release(camera_fb_t* fb);
    esp_err_t applySensorSettings(const SensorSettings& s);

    CamState state() const { return _state; }
    esp_err_t lastError() const { return _lastError; }
    uint16_t sensorPid() const { return _pid; }
    uint32_t grabFailures() const { return _grabFailures; }

  private:
    CamState _state = CamState::Off;
    esp_err_t _lastError = ESP_OK;
    uint16_t _pid = 0;
    uint32_t _grabFailures = 0;
};

} // namespace tvamb

#endif // WLED_TVAMB_CAMERA_MANAGER_H
