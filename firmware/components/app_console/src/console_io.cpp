#include "console_io.hpp"

#include <fcntl.h>
#include <unistd.h>

#include <cstdio>

namespace app_console {
namespace {
constexpr uint32_t kDrainSettleMs = 50;  // lets the rest of a CR/LF pair arrive
}  // namespace

KeyWatch::KeyWatch() : fd_(fileno(stdin)), saved_flags_(fcntl(fd_, F_GETFL, 0)) {
  if (saved_flags_ >= 0) fcntl(fd_, F_SETFL, saved_flags_ | O_NONBLOCK);
}

KeyWatch::~KeyWatch() {
  vTaskDelay(pdMS_TO_TICKS(kDrainSettleMs));
  char c;
  while (read(fd_, &c, 1) > 0) {
  }
  if (saved_flags_ >= 0) fcntl(fd_, F_SETFL, saved_flags_);
}

bool KeyWatch::pressed() {
  char c;
  if (!pressed_ && read(fd_, &c, 1) > 0) pressed_ = true;
  return pressed_;
}

}  // namespace app_console
