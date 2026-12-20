#pragma once

namespace extdisplay {
// Reports whether the interactive session currently shows its desktop to this process.
//
// When a workstation is locked, or the user switched to another session, the input desktop is
// no longer accessible and the secure desktop owns the screen. Capturing and sending pixels in
// that state would leak whatever the switch left behind, so the stream pauses instead.
bool DesktopIsAccessible();
} // namespace extdisplay
