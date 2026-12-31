#pragma once

struct SDL_Window;

namespace Swan {

class GameWindow {
public:
	void setWindow(SDL_Window *win) { win_ = win; }

	void toggleFullscreen();
	bool fullscreen() { return fullscreen_; }

private:
	SDL_Window *win_ = nullptr;
	bool fullscreen_ = false;
};

}
