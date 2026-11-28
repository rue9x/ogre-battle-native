// ogre-install window: drop the ROM onto it, watch the install, press Play.
#pragma once

#define GUI_NO_DISPLAY (-1)   // SDL could not open a video display: use the console instead

// Runs the window until it is closed. Returns 0 when it ran, GUI_NO_DISPLAY when no display exists.
int gui_run(void);
