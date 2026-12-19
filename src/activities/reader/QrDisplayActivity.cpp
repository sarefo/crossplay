#include "QrDisplayActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/QrUtils.h"

namespace {

// Cap each QR chunk at 360 bytes so every chunk fits in QR Version <= 12
// (65x65 modules + 4-module quiet zone = 73 modules -> >= 5 px/module on a
// 480 px short axis, scanning reliably on phone cameras).
constexpr size_t kMaxQrChunkBytes = 360;
constexpr int kBarHeight = 40;
constexpr int kBarGap = 8;

bool rectContains(const Rect& r, const int x, const int y) {
  return r.width > 0 && r.height > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

void drawBarButton(const GfxRenderer& renderer, const Rect& rect, const char* label, const bool enabled = true) {
  if (!enabled || rect.width <= 0 || rect.height <= 0 || !label || !*label) return;
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, metrics.controlRadius, Color::White);
  renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, metrics.controlRadius, true);
  UITheme::drawCenteredWrappedText(renderer, rect, UI_10_FONT_ID, label, 1, true, EpdFontFamily::REGULAR,
                                   UITheme::TextVerticalAlignment::CENTER);
}

}  // namespace

void QrDisplayActivity::buildChunks() {
  chunks.clear();
  size_t pos = 0;
  const size_t total = textPayload.size();
  while (pos < total) {
    while (pos < total && (textPayload[pos] == ' ' || textPayload[pos] == '\n' || textPayload[pos] == '\r')) {
      ++pos;
    }
    if (pos >= total) break;
    const size_t remaining = total - pos;
    if (remaining <= kMaxQrChunkBytes) {
      chunks.push_back(textPayload.substr(pos));
      break;
    }
    size_t cut =
        static_cast<size_t>(utf8SafeTruncateBuffer(textPayload.c_str() + pos, static_cast<int>(kMaxQrChunkBytes)));
    if (cut == 0) cut = 1;
    // Prefer breaking at the last whitespace in the second half of the chunk
    // so words stay intact across consecutive QR scans.
    size_t wordCut = cut;
    while (wordCut > cut / 2 && textPayload[pos + wordCut] != ' ' && textPayload[pos + wordCut] != '\n' &&
           textPayload[pos + wordCut] != '\r') {
      --wordCut;
    }
    if (wordCut > cut / 2) cut = wordCut;
    chunks.push_back(textPayload.substr(pos, cut));
    pos += cut;
  }
}

QrDisplayActivity::ControlBar QrDisplayActivity::controlBarLayout() const {
  ControlBar bar;
  const bool hasLink = !linkUrl.empty();
  const bool multiChunk = chunks.size() > 1;
  if (!hasLink && !multiChunk) return bar;

  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int barX = safe.x + 16;
  const int barW = safe.width - 32;
  const int barY = safe.y + safe.height - kBarHeight - 8;
  if (barW <= 0 || barY <= safe.y) return bar;

  bar.hasControls = true;
  if (hasLink && (showLink || !multiChunk)) {
    const int halfW = (barW - kBarGap) / 2;
    const int rightW = barW - halfW - kBarGap;
    bar.left = Rect{barX, barY, halfW, kBarHeight};
    bar.right = Rect{barX + halfW + kBarGap, barY, rightW, kBarHeight};
  } else {
    const int thirdW = (barW - 2 * kBarGap) / 3;
    const int lastW = barW - 2 * thirdW - 2 * kBarGap;
    bar.left = Rect{barX, barY, thirdW, kBarHeight};
    bar.middle = Rect{barX + thirdW + kBarGap, barY, thirdW, kBarHeight};
    bar.right = Rect{barX + 2 * (thirdW + kBarGap), barY, lastW, kBarHeight};
  }
  return bar;
}

void QrDisplayActivity::onEnter() {
  Activity::onEnter();
  buildChunks();
  chunkIndex = 0;
  showLink = !linkUrl.empty();
  requestUpdate();
}

void QrDisplayActivity::onExit() { Activity::onExit(); }

void QrDisplayActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  const bool hasLink = !linkUrl.empty();
  const bool hasText = !chunks.empty();
  const bool multiChunk = chunks.size() > 1;

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (hasLink && hasText) {
      showLink = !showLink;
      requestUpdate();
    } else {
      finish();
    }
    return;
  }

  const bool nextPressed = mappedInput.wasReleased(MappedInputManager::Button::PageForward) ||
                           mappedInput.wasReleased(MappedInputManager::Button::Down) ||
                           mappedInput.wasReleased(MappedInputManager::Button::Right);
  const bool prevPressed = mappedInput.wasReleased(MappedInputManager::Button::PageBack) ||
                           mappedInput.wasReleased(MappedInputManager::Button::Up) ||
                           mappedInput.wasReleased(MappedInputManager::Button::Left);

  if (nextPressed) {
    if (showLink && hasText) {
      showLink = false;
      chunkIndex = 0;
      requestUpdate();
    } else if (!showLink && chunkIndex + 1 < chunks.size()) {
      ++chunkIndex;
      requestUpdate();
    }
    return;
  }
  if (prevPressed) {
    if (!showLink && chunkIndex > 0) {
      --chunkIndex;
      requestUpdate();
    } else if (!showLink && chunkIndex == 0 && hasLink) {
      showLink = true;
      requestUpdate();
    }
    return;
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;

  const ControlBar bar = controlBarLayout();
  if (!bar.hasControls) {
    finish();
    return;
  }

  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const auto& metrics = UITheme::getInstance().getMetrics();
  if (y < safe.y + metrics.headerHeight) {
    finish();
    return;
  }

  if (hasLink && (showLink || !multiChunk)) {
    if (rectContains(bar.left, x, y) && hasText) {
      showLink = !showLink;
      requestUpdate();
      return;
    }
    if (rectContains(bar.right, x, y)) {
      finish();
      return;
    }
  } else {
    if (rectContains(bar.left, x, y)) {
      if (chunkIndex > 0) {
        --chunkIndex;
        requestUpdate();
      }
      return;
    }
    if (rectContains(bar.middle, x, y)) {
      if (hasLink) {
        showLink = true;
        requestUpdate();
      } else {
        finish();
      }
      return;
    }
    if (rectContains(bar.right, x, y)) {
      if (chunkIndex + 1 < chunks.size()) {
        ++chunkIndex;
        requestUpdate();
      }
      return;
    }
    // Tapping the left/right side of the QR area also steps through chunks.
    if (y < bar.left.y) {
      if (x < renderer.getScreenWidth() / 3 && chunkIndex > 0) {
        --chunkIndex;
        requestUpdate();
      } else if (x >= (renderer.getScreenWidth() * 2) / 3 && chunkIndex + 1 < chunks.size()) {
        ++chunkIndex;
        requestUpdate();
      }
    }
  }
}

void QrDisplayActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);

  char subtitle[32] = "";
  if (showLink) {
    std::snprintf(subtitle, sizeof(subtitle), "Link");
  } else if (chunks.size() > 1) {
    std::snprintf(subtitle, sizeof(subtitle), "%u / %u", static_cast<unsigned>(chunkIndex + 1),
                  static_cast<unsigned>(chunks.size()));
  }
  GUI.drawHeader(renderer, Rect{safe.x, safe.y, safe.width, metrics.headerHeight}, tr(STR_DISPLAY_QR),
                 subtitle[0] ? subtitle : nullptr);

  const ControlBar bar = controlBarLayout();
  const int topY = safe.y + metrics.headerHeight + metrics.verticalSpacing;
  const int bottomY = bar.hasControls ? (bar.left.y - metrics.verticalSpacing) : (safe.y + safe.height - 12);
  const int availW = safe.width - 24;
  const int availH = bottomY - topY;

  const std::string& activePayload = showLink ? linkUrl : (chunkIndex < chunks.size() ? chunks[chunkIndex] : linkUrl);
  if (availW > 0 && availH > 0 && !activePayload.empty()) {
    const Rect qrBounds(safe.x + 12, topY, availW, availH);
    QrUtils::drawQrCode(renderer, qrBounds, activePayload);
  }

  if (bar.hasControls) {
    const bool hasLink = !linkUrl.empty();
    const bool multiChunk = chunks.size() > 1;
    if (hasLink && (showLink || !multiChunk)) {
      drawBarButton(renderer, bar.left, showLink ? "PAGE" : "LINK", !chunks.empty());
      drawBarButton(renderer, bar.right, tr(STR_DONE));
    } else {
      drawBarButton(renderer, bar.left, "<", chunkIndex > 0);
      drawBarButton(renderer, bar.middle, hasLink ? "LINK" : tr(STR_DONE));
      drawBarButton(renderer, bar.right, ">", chunkIndex + 1 < chunks.size());
    }
  } else {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }

  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}
