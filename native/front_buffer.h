// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "preview_mailbox.h"
#include <SDL.h>
#include <memory>

namespace vrx {
// Owns two persistent scanout buffers: native-sized video and a transparent UI.
// SDL retains the DRM fd, VT/input and hardware cursor. No SDL swaps after setup.
class FrontBufferDisplay {
public:
 explicit FrontBufferDisplay(SDL_Window* window);
 ~FrontBufferDisplay();
 FrontBufferDisplay(const FrontBufferDisplay&) = delete;
 FrontBufferDisplay& operator=(const FrontBufferDisplay&) = delete;
 SDL_Renderer* renderer() const;
 void upload(const PreviewMailbox::Image& image);
 void layout(bool stretch);
 void blank();
 void flush();
private:
 struct Impl;
 std::unique_ptr<Impl> impl_;
};
}
