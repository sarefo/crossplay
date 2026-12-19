#pragma once
#include <I18n.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "activities/Activity.h"
#include "components/themes/BaseTheme.h"

class QrDisplayActivity final : public Activity {
 public:
  explicit QrDisplayActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string textPayload,
                             std::string linkUrl = {})
      : Activity("QrDisplay", renderer, mappedInput),
        textPayload(std::move(textPayload)),
        linkUrl(std::move(linkUrl)) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct ControlBar {
    Rect left{};
    Rect middle{};
    Rect right{};
    bool hasControls = false;
  };

  void buildChunks();
  ControlBar controlBarLayout() const;

  std::string textPayload;
  std::string linkUrl;
  std::vector<std::string> chunks;
  size_t chunkIndex = 0;
  bool showLink = false;
};
