#include "QrUtils.h"

#include <Utf8.h>
#include <qrcode.h>

#include <algorithm>
#include <array>
#include <memory>

#include "CrossPointSettings.h"
#include "Logging.h"

namespace {

// Exact ISO/IEC 18004 byte-mode ECC_LOW payload capacities matching qrcode.c's
// NUM_RAW_DATA_MODULES / NUM_ERROR_CORRECTION_CODEWORDS tables for versions
// 1..26 (capped at V26 = 1367 B to keep qrcode_initBytes()'s stack VLAs safe).
constexpr std::array<uint16_t, 26> kByteCapacityLow = {
    17,  32,  53,  78,  106, 134, 154, 192, 230, 271,  321,  367,  425,
    458, 520, 586, 644, 718, 792, 858, 929, 1003, 1091, 1171, 1273, 1367,
};

// Mandatory QR quiet zone (4 light modules on each side).
constexpr int kQuietZoneModules = 4;

int pickVersion(const size_t len) {
  for (size_t i = 0; i < kByteCapacityLow.size(); ++i) {
    if (len <= kByteCapacityLow[i]) return static_cast<int>(i + 1);
  }
  return static_cast<int>(kByteCapacityLow.size());
}

}  // namespace

void QrUtils::drawQrCode(const GfxRenderer& renderer, const Rect& bounds, const std::string& textPayload) {
  if (bounds.width <= 0 || bounds.height <= 0 || textPayload.empty()) return;

  constexpr size_t kMaxCapacity = kByteCapacityLow.back();
  size_t len = textPayload.length();
  std::string truncated;
  const char* payload = textPayload.c_str();
  if (len > kMaxCapacity) {
    len = static_cast<size_t>(utf8SafeTruncateBuffer(textPayload.c_str(), static_cast<int>(kMaxCapacity)));
    truncated = textPayload.substr(0, len);
    payload = truncated.c_str();
  }

  const int version = pickVersion(len);
  const uint32_t bufferSize = qrcode_getBufferSize(static_cast<uint8_t>(version));
  auto qrcodeBytes = std::make_unique<uint8_t[]>(bufferSize);
  if (!qrcodeBytes) {
    LOG_ERR("QR", "OOM allocating QR buffer (%lu bytes)", static_cast<unsigned long>(bufferSize));
    return;
  }

  QRCode qrcode;
  const int8_t res = qrcode_initText(&qrcode, qrcodeBytes.get(), static_cast<uint8_t>(version), ECC_LOW, payload);
  if (res != 0) {
    LOG_ERR("QR", "Failed to encode QR version %d (%u bytes)", version, static_cast<unsigned>(len));
    return;
  }

  // Reserve a 4-module light quiet zone on all four sides for reliable phone scanning.
  const int totalModules = static_cast<int>(qrcode.size) + 2 * kQuietZoneModules;
  const int maxDim = std::min(bounds.width, bounds.height);
  const int px = std::max(1, maxDim / totalModules);

  const int boxSize = totalModules * px;
  const int boxX = bounds.x + (bounds.width - boxSize) / 2;
  const int boxY = bounds.y + (bounds.height - boxSize) / 2;
  const int xOff = boxX + kQuietZoneModules * px;
  const int yOff = boxY + kQuietZoneModules * px;

  // Always render physically dark modules on a physically light quiet zone,
  // even when Night Mode inverts display output polarity.
  const bool inverted = SETTINGS.screenInverted != 0;
  const bool lightInk = inverted;
  const bool darkInk = !inverted;

  renderer.fillRect(boxX, boxY, boxSize, boxSize, lightInk);
  for (uint8_t cy = 0; cy < qrcode.size; ++cy) {
    for (uint8_t cx = 0; cx < qrcode.size; ++cx) {
      if (qrcode_getModule(&qrcode, cx, cy)) {
        renderer.fillRect(xOff + px * cx, yOff + px * cy, px, px, darkInk);
      }
    }
  }
}
