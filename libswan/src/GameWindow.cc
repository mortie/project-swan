#include "GameWindow.h"

#ifndef SWAN_HEADLESS
#include <SDL3/SDL.h>
#endif

namespace Swan {

void GameWindow::toggleFullscreen()
{
#ifndef SWAN_HEADLESS
	if (!win_) {
		return;
	}

	fullscreen_ = !fullscreen_;
	SDL_SetWindowFullscreen(win_, fullscreen_);
#endif
}

}
