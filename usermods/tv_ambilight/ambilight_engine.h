#ifndef WLED_TVAMB_AMBILIGHT_ENGINE_H
#define WLED_TVAMB_AMBILIGHT_ENGINE_H

#include <atomic>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "camera_manager.h"
#include "core/rgb.h"
#include "core/zone_grid.h"
#include "core/zone_averager.h"

namespace tvamb {

// Snapshot of the camera pipeline, readable from the WLED main loop.
struct FrameStats {
  CamState camState = CamState::Off;
  int32_t  camError = 0;          // esp_err_t of the last camera init
  uint16_t sensorPid = 0;
  uint32_t frames = 0;            // successfully decoded frames since start
  uint32_t grabFailures = 0;
  uint32_t decodeErrors = 0;
  float    fps = 0.0f;            // smoothed decoded frames per second
  uint16_t captureMs = 0;         // time blocked in esp_camera_fb_get() for the last frame
  uint16_t decodeMs = 0;          // JPEG decode + statistics for the last frame
  uint16_t maxDecodeMs = 0;
  uint32_t jpegBytes = 0;         // size of the last JPEG
  uint16_t imgW = 0, imgH = 0;    // decoded (downscaled) image size
  uint8_t  avgR = 0, avgG = 0, avgB = 0; // whole-frame average (diagnostic)
  bool     gridOk = true;         // false if the zone grid configuration was rejected
  uint32_t lastFrameMs = 0;       // millis() of the last decoded frame
  uint16_t latencyMs = 0;         // capture start (driver timestamp) -> zones published, last frame
  uint16_t maxLatencyMs = 0;
  uint32_t stackFreeMin = 0;      // camera task stack high-water mark (bytes never used)
};

// Owns the FreeRTOS camera task: capture -> decode (DCT-domain downscale) -> zone averages + statistics.
// All camera and decoder resources are allocated inside the task and freed before it exits.
class AmbilightEngine {
  public:
    static constexpr uint32_t TASK_STACK = 6144;     // ZoneAverager keeps ~2 KB of accumulators on the stack
    static constexpr UBaseType_t TASK_PRIORITY = 1;   // above IDLE, below Wi-Fi/lwIP/AsyncTCP
    static constexpr BaseType_t TASK_CORE = 0;        // WLED renders and drives LEDs on core 1
    static constexpr uint8_t MAX_CONSECUTIVE_FAILURES = 5; // then stop with an error; the usermod retries after a backoff

    AmbilightEngine();
    ~AmbilightEngine();

    // Non-blocking. Returns false if the task is still alive (e.g. stopping) or could not be created.
    bool start(const CameraPins& pins, const CameraSettings& cam, const SensorSettings& sensor, uint8_t targetFps, uint8_t decodeScaleShift);
    void requestStop() { _stopRequested = true; }     // non-blocking; task exits after the current frame
    bool isTaskAlive() const { return _taskAlive; }
    void updateSensorSettings(const SensorSettings& s);
    void setTargetFps(uint8_t fps) { _targetFps = fps; }
    void setZoneConfig(const ZoneGridConfig& grid, const AveragerConfig& avg); // rebuilds the lookup on the next frame
    bool getStats(FrameStats& out) const;             // false if the snapshot was busy (try again later)
    enum class ZoneRead : uint8_t { Ok, Busy, NoData };
    // Latest raw zone averages. Never blocks (render path). Busy = try again next frame (keep previous colours),
    // NoData = camera not delivering. seq increments with every published frame so callers can detect new data.
    ZoneRead getZones(RGBColor* out, uint8_t& count, uint32_t& seq) const;

    // Calibration snapshots: while requested (renewed by each call), the camera task keeps a copy of the latest JPEG.
    // The copy is freed SNAPSHOT_KEEP_MS after the last request.
    static constexpr size_t SNAPSHOT_MAX_BYTES = 32768;
    static constexpr uint32_t SNAPSHOT_KEEP_MS = 10000;
    void requestSnapshot() { _snapWantedUntil = millis() + SNAPSHOT_KEEP_MS; }
    typedef void (*SnapshotSink)(void* ctx, const uint8_t* jpeg, size_t len);
    // Calls sink with the latest snapshot while holding the lock (sink must only copy). False if none/busy.
    bool withSnapshot(SnapshotSink sink, void* ctx) const;

  private:
    static void taskEntry(void* arg);
    void run();
    bool allocBuffers();
    void freeBuffers();
    void publish(const FrameStats& s);

    CameraManager _camera;
    CameraPins _pins = {};
    CameraSettings _camCfg;
    SensorSettings _sensor;                           // guarded by _mutex
    uint8_t _scaleShift = 2;                          // 0..3 -> 1/1, 1/2, 1/4, 1/8

    std::atomic<bool> _taskAlive{false};
    std::atomic<bool> _stopRequested{false};
    std::atomic<bool> _sensorDirty{false};
    std::atomic<uint8_t> _targetFps{5};

    SemaphoreHandle_t _mutex = nullptr;
    FrameStats _stats;                                // guarded by _mutex
    ZoneGridConfig _grid;                             // guarded by _mutex
    AveragerConfig _avgCfg;                           // guarded by _mutex
    std::atomic<bool> _gridDirty{true};
    RGBColor _zones[MAX_ZONES] = {};                  // guarded by _mutex
    uint8_t _zoneCount = 0;                           // guarded by _mutex
    uint32_t _zoneSeq = 0;                            // guarded by _mutex

    uint8_t* _rgb = nullptr;                          // decoded RGB888 image
    size_t _rgbSize = 0;
    uint8_t* _work = nullptr;                         // JPEG decoder scratch buffer
    uint8_t* _lookup = nullptr;                       // zone index per decoded pixel
    std::atomic<uint32_t> _snapWantedUntil{0};
    uint8_t* _snap = nullptr;                         // guarded by _mutex
    size_t _snapLen = 0, _snapCap = 0;                // guarded by _mutex
    void updateSnapshot(const uint8_t* jpeg, size_t len);
    void freeSnapshot();
    uint16_t _lookupW = 0, _lookupH = 0;              // dimensions the lookup was built for
};

} // namespace tvamb

#endif // WLED_TVAMB_AMBILIGHT_ENGINE_H
