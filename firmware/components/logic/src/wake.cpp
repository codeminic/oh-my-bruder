#include "logic/wake.hpp"

namespace logic {

WakeReason wake_reason_from(WakeSource s) {
  switch (s) {
    case WakeSource::Ext0: return WakeReason::Motion;
    case WakeSource::Touchpad: return WakeReason::Touch;
    case WakeSource::Other: break;
  }
  return WakeReason::ColdBoot;
}

}  // namespace logic
