#include "wled.h"
#include "ambilight_engine.h"
#include "jpeg_decoder.h"


namespace tvamb {

static constexpr size_t JPEG_WORK_BYTES = 3100;       // esp_jpeg recommended scratch size (independent of image size)
static constexpr TickType_t MUTEX_WAIT = pdMS_TO_TICKS(5);

static void frameSizeToDims(framesize_t fs, uint16_t& w, uint16_t& h) {
  switch (fs) {
    case FRAMESIZE_96X96: w = 96;  h = 96;  break;
    case FRAMESIZE_QVGA:  w = 320; h = 240; break;
    case FRAMESIZE_QQVGA:
    default:              w = 160; h = 120; break;
  }
}

AmbilightEngine::AmbilightEngine() {
  _mutex = xSemaphoreCreateMutex();
}

AmbilightEngine::~AmbilightEngine() {
  // usermods are static and never destroyed in practice; do not delete a mutex a live task may still use
  if (!_taskAlive && _mutex) vSemaphoreDelete(_mutex);
}

bool AmbilightEngine::start(const CameraPins& pins, const CameraSettings& cam, const SensorSettings& sensor, uint8_t targetFps, uint8_t decodeScaleShift) {
  if (_taskAlive || !_mutex) return false;
  _pins = pins;
  _camCfg = cam;
  _scaleShift = decodeScaleShift > 3 ? 3 : decodeScaleShift;
  _targetFps = targetFps;
  if (xSemaphoreTake(_mutex, MUTEX_WAIT) == pdTRUE) {
    _sensor = sensor;
    _stats = FrameStats();
    _stats.camState = CamState::Starting;
    xSemaphoreGive(_mutex);
  }
  _sensorDirty = true;
  _stopRequested = false;
  _taskAlive = true; // set before creation so a second start() cannot race the new task
  if (xTaskCreatePinnedToCore(taskEntry, "tvAmbCam", TASK_STACK, this, TASK_PRIORITY, nullptr, TASK_CORE) != pdPASS) {
    _taskAlive = false;
    return false;
  }
  return true;
}

void AmbilightEngine::updateSensorSettings(const SensorSettings& s) {
  if (xSemaphoreTake(_mutex, MUTEX_WAIT) != pdTRUE) return; // caller re-sends on next config save
  _sensor = s;
  xSemaphoreGive(_mutex);
  _sensorDirty = true;
}

void AmbilightEngine::setZoneConfig(const ZoneGridConfig& grid, const AveragerConfig& avg) {
  if (xSemaphoreTake(_mutex, MUTEX_WAIT) != pdTRUE) return; // caller re-sends on next config save
  _grid = grid;
  _avgCfg = avg;
  xSemaphoreGive(_mutex);
  _gridDirty = true;
}

AmbilightEngine::ZoneRead AmbilightEngine::getZones(RGBColor* out, uint8_t& count, uint32_t& seq) const {
  if (!_mutex || xSemaphoreTake(_mutex, 0) != pdTRUE) return ZoneRead::Busy;
  count = _zoneCount;
  seq = _zoneSeq;
  for (uint8_t i = 0; i < _zoneCount; i++) out[i] = _zones[i];
  xSemaphoreGive(_mutex);
  return count ? ZoneRead::Ok : ZoneRead::NoData;
}

bool AmbilightEngine::withSnapshot(SnapshotSink sink, void* ctx) const {
  if (!_mutex || xSemaphoreTake(_mutex, MUTEX_WAIT) != pdTRUE) return false;
  const bool ok = _snap && _snapLen;
  if (ok) sink(ctx, _snap, _snapLen);
  xSemaphoreGive(_mutex);
  return ok;
}

// Camera task: copy the current JPEG for the calibration page (PSRAM preferred when present).
void AmbilightEngine::updateSnapshot(const uint8_t* jpeg, size_t len) {
  if (len == 0 || len > SNAPSHOT_MAX_BYTES) return;
  if (xSemaphoreTake(_mutex, MUTEX_WAIT) != pdTRUE) return;
  if (_snapCap < len) {
    if (_snap) p_free(_snap);
    _snapCap = 0; _snapLen = 0;
    _snap = (uint8_t*)p_malloc(len + 1024); // headroom so small size changes do not reallocate every frame
    if (_snap) _snapCap = len + 1024;
  }
  if (_snap) { memcpy(_snap, jpeg, len); _snapLen = len; }
  xSemaphoreGive(_mutex);
}

void AmbilightEngine::freeSnapshot() {
  if (!_snap) return;
  if (xSemaphoreTake(_mutex, MUTEX_WAIT) != pdTRUE) return; // retried on the next frame
  p_free(_snap);
  _snap = nullptr; _snapLen = 0; _snapCap = 0;
  xSemaphoreGive(_mutex);
}

bool AmbilightEngine::getStats(FrameStats& out) const {
  if (!_mutex || xSemaphoreTake(_mutex, 0) != pdTRUE) return false;
  out = _stats;
  xSemaphoreGive(_mutex);
  return true;
}

void AmbilightEngine::publish(const FrameStats& s) {
  if (xSemaphoreTake(_mutex, MUTEX_WAIT) != pdTRUE) return; // drop this snapshot, next frame publishes again
  _stats = s;
  xSemaphoreGive(_mutex);
}

bool AmbilightEngine::allocBuffers() {
  uint16_t w, h;
  frameSizeToDims(_camCfg.frameSize, w, h);
  const uint16_t ow = w >> _scaleShift, oh = h >> _scaleShift;
  _rgbSize = (size_t)ow * oh * 3;
  _rgb    = (uint8_t*)d_malloc(_rgbSize);
  _work   = (uint8_t*)d_malloc(JPEG_WORK_BYTES);
  _lookup = (uint8_t*)d_malloc((size_t)ow * oh);
  _lookupW = _lookupH = 0;
  if (!_rgb || !_work || !_lookup) { freeBuffers(); return false; }
  return true;
}

void AmbilightEngine::freeBuffers() {
  if (_rgb)  d_free(_rgb);
  if (_work) d_free(_work);
  if (_lookup) d_free(_lookup);
  _rgb = nullptr; _work = nullptr; _lookup = nullptr; _rgbSize = 0;
  _lookupW = _lookupH = 0;
}

void AmbilightEngine::taskEntry(void* arg) {
  static_cast<AmbilightEngine*>(arg)->run();
  vTaskDelete(nullptr);
}

// Camera task body: init, then capture/decode at the target rate until a stop is requested.
void AmbilightEngine::run() {
  FrameStats st;
  st.camState = CamState::Starting;
  publish(st);

  if (!allocBuffers()) {
    st.camState = CamState::Error;
    st.camError = ESP_ERR_NO_MEM;
    publish(st);
    _taskAlive = false;
    return;
  }

  esp_err_t err = _camera.begin(_pins, _camCfg);
  st.camState = _camera.state();
  st.camError = err;
  st.sensorPid = _camera.sensorPid();
  publish(st);

  TickType_t lastWake = xTaskGetTickCount();
  uint8_t consecutiveFailures = 0;
  while (err == ESP_OK && !_stopRequested) {
    if (_sensorDirty.exchange(false)) {
      SensorSettings s;
      bool have = false;
      if (xSemaphoreTake(_mutex, MUTEX_WAIT) == pdTRUE) { s = _sensor; have = true; xSemaphoreGive(_mutex); }
      if (have) _camera.applySensorSettings(s);
      else _sensorDirty = true; // retry next frame
    }

    const uint32_t t0 = millis();
    camera_fb_t* fb = _camera.grab();
    const uint32_t t1 = millis();
    st.grabFailures = _camera.grabFailures();
    bool frameOk = false;
    if (fb) {
      st.jpegBytes = fb->len;
      const int64_t captureUs = (int64_t)fb->timestamp.tv_sec * 1000000LL + fb->timestamp.tv_usec; // esp_timer clock
      esp_jpeg_image_cfg_t jcfg = {};
      jcfg.indata = fb->buf;
      jcfg.indata_size = fb->len;
      jcfg.outbuf = _rgb;
      jcfg.outbuf_size = _rgbSize;
      jcfg.out_format = JPEG_IMAGE_FORMAT_RGB888;     // ROM decoder native format, byte order R,G,B
      jcfg.out_scale = (esp_jpeg_image_scale_t)_scaleShift;
      jcfg.advanced.working_buffer = _work;
      jcfg.advanced.working_buffer_size = JPEG_WORK_BYTES;
      esp_jpeg_image_output_t img = {};
      const esp_err_t derr = esp_jpeg_decode(&jcfg, &img);
      if ((int32_t)(_snapWantedUntil - millis()) > 0) updateSnapshot(fb->buf, fb->len);
      else freeSnapshot();
      _camera.release(fb);                            // return the frame buffer as early as possible
      if (derr == ESP_OK && img.output_len <= _rgbSize && img.width && img.height && (size_t)img.width * img.height * 3 <= _rgbSize) {
        const size_t px = (size_t)img.width * img.height;

        // (re)build the pixel -> zone lookup when the grid changed or the decoded size is new
        ZoneGridConfig grid;
        AveragerConfig avgCfg;
        bool haveCfg = false;
        if (xSemaphoreTake(_mutex, MUTEX_WAIT) == pdTRUE) { grid = _grid; avgCfg = _avgCfg; haveCfg = true; xSemaphoreGive(_mutex); }
        if (haveCfg && (_gridDirty.exchange(false) || img.width != _lookupW || img.height != _lookupH)) {
          st.gridOk = ZoneGrid::buildLookup(grid, img.width, img.height, _lookup);
          if (st.gridOk) { _lookupW = img.width; _lookupH = img.height; }
          else           { _lookupW = _lookupH = 0; }
        }
        RGBColor zones[MAX_ZONES];
        const uint8_t zoneCount = ZoneGrid::zoneCount(grid);
        if (haveCfg && _lookupW && ZoneAverager::average(_rgb, _lookup, px, zoneCount, avgCfg, zones)) {
          if (xSemaphoreTake(_mutex, MUTEX_WAIT) == pdTRUE) {
            for (uint8_t z = 0; z < zoneCount; z++) _zones[z] = zones[z];
            _zoneCount = zoneCount;
            _zoneSeq++;
            xSemaphoreGive(_mutex);
          }
          const int64_t lat = (esp_timer_get_time() - captureUs) / 1000;
          st.latencyMs = (lat < 0) ? 0 : (lat > 65535 ? 65535 : (uint16_t)lat);
          if (st.latencyMs > st.maxLatencyMs) st.maxLatencyMs = st.latencyMs;
        }

        uint32_t r = 0, g = 0, b = 0;
        const uint8_t* p = _rgb;
        for (size_t i = 0; i < px; i++, p += 3) { r += p[0]; g += p[1]; b += p[2]; }
        st.avgR = r / px; st.avgG = g / px; st.avgB = b / px;
        st.imgW = img.width; st.imgH = img.height;
        st.frames++;
        const uint32_t now = millis();
        if (st.lastFrameMs) {
          const uint32_t dt = now - st.lastFrameMs;
          if (dt) st.fps = st.fps * 0.8f + (1000.0f / dt) * 0.2f;
        }
        st.lastFrameMs = now;
        st.captureMs = t1 - t0;
        st.decodeMs = now - t1;
        if (st.decodeMs > st.maxDecodeMs) st.maxDecodeMs = st.decodeMs;
        frameOk = true;
      } else {
        st.decodeErrors++;
      }
    }
    // a camera that keeps failing (loose wire, hung sensor) is shut down; the usermod restarts it after a backoff
    consecutiveFailures = frameOk ? 0 : consecutiveFailures + 1;
    if (consecutiveFailures >= MAX_CONSECUTIVE_FAILURES) {
      err = ESP_ERR_TIMEOUT;
      st.camState = CamState::Error;
      st.camError = err;
    }
    st.stackFreeMin = uxTaskGetStackHighWaterMark(nullptr); // bytes on ESP-IDF (StackType_t is uint8_t)
    publish(st);

    // pace to the target rate; always block at least one tick so IDLE0 runs and its watchdog is fed
    const uint8_t fps = _targetFps;
    const TickType_t period = pdMS_TO_TICKS(1000 / (fps ? fps : 1));
    if (xTaskDelayUntil(&lastWake, period ? period : 1) == pdFALSE) {
      vTaskDelay(1);
      lastWake = xTaskGetTickCount();
    }
  }

  _camera.end();
  freeBuffers();
  freeSnapshot();
  // no stale colours after stop; wait a little longer here so the effect switches to its fallback colour
  if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) { _zoneCount = 0; xSemaphoreGive(_mutex); }
  if (err == ESP_OK) st.camState = CamState::Off;     // keep Error state visible after a failed init
  publish(st);
  _taskAlive = false;
}

} // namespace tvamb

