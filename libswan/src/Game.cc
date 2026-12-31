#include "WorldData.h"
#include "systems/FluidSystem.h"
#include "traits/PlayerControllerTrait.h"
#include <swan/constants.h>
#include <swan/HashMap.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <math.h>
#include <sstream>
#include <time.h>
#include <memory>
#include <imgui/imgui.h>
#include <cygnet/gl.h>
#include <stb/stb_image_write.h>

#include <kj/io.h>
#include <capnp/message.h>
#include <capnp/serialize-packed.h>

#ifndef SWAN_HEADLESS
#include <SDL3/SDL.h>
#endif

#include "Clock.h"
#include "swan.capnp.h"
#include "Game.h"
#include "GameServer.h"
#include "GameWindow.h"

#include "traits/InventoryTrait.h"
#include "EntityCollectionImpl.h" // IWYU pragma: keep

namespace Swan {

static constexpr float TICK_DELTA = 1.0 / TICK_RATE;

static std::string formatNow()
{
	time_t now = std::time(nullptr);
	std::tm tm = *localtime(&now);

	std::string s;
	s.resize(256);
	size_t n = strftime(s.data(), s.size(), "%Y:%m:%d %H:%M:%S", &tm);
	s.resize(n);
	return s;
}

Game::Game(GameWindow *win, std::function<bool()> recompileMods, HashMap<ModInfo> mods):
	window_(win),
	recompileMods_(std::move(recompileMods)),
	mods_(std::move(mods))
{
	isServer_ = true;

	const char *val = getenv("SWAN_DEBUG_KEYS");
	if (val && std::string_view(val) == "1") {
		debug_.showInputDebug = true;
	}

	modPaths_.reserve(mods_.size());
	for (auto &[id, mod]: mods_) {
		modPaths_.push_back(mod.path);
	}
}

Game::~Game() = default;

void Game::createWorld(
	std::string worldPath, const std::string &worldgen,
	uint32_t seed)
{
	ScopedTimer timer("create world");

	WorldData data;
	data.loadMods(modPaths_);
	data.buildResources(renderer_, {});

	world_ = std::make_unique<World>(this, seed, std::move(data));
	initInputHandler();
	initCommandHandler();

	for (auto &mod: world_->data().mods_) {
		mod.mod_->start(world_->data(), *this);
	}

	world_->setWorldGen(worldgen);
	world_->addPlane();
#ifndef SWAN_HEADLESS
	localPlayer_ = onPlayerConnected("default");
	cam_.pos = localPlayer_->ref.getBody()->center();
#endif

	hasSortedItems_ = false;
	worldPath_ = std::move(worldPath);
}

void Game::loadWorld(std::string worldPath)
{
	ScopedTimer timer("load world");

	std::ifstream f(worldPath, std::ios::binary);
	if (!f) {
		warn << "Failed to open " << worldPath << '!';
		return;
	}

	std::stringstream ss;
	ss << f.rdbuf();
	f.close();
	if (!f) {
		warn << "Failed to load " << worldPath << '!';
		return;
	}

	auto buffer = std::move(ss).str();
	kj::ArrayInputStream stream({(unsigned char *)buffer.data(), buffer.size()});
	capnp::PackedMessageReader reader(stream);
	auto worldReader = reader.getRoot<proto::World>();

	WorldData data;
	std::vector<std::string> namesByID;
	namesByID.reserve(worldReader.getNamesByID().size());
	for (auto name: worldReader.getNamesByID()) {
		namesByID.push_back(name);
	}

	data.loadMods(modPaths_);
	data.buildResources(renderer_, std::move(namesByID));

	world_ = std::make_unique<World>(this, 0, std::move(data));
	initInputHandler();
	initCommandHandler();

	for (auto &mod: world_->data().mods_) {
		mod.mod_->start(world_->data(), *this);
	}

	world_->deserialize(worldReader);
	hasSortedItems_ = false;
	worldPath_ = std::move(worldPath);

	for (auto p: worldReader.getPlayerData()) {
		std::vector<unsigned char> data;
		data.resize(p.getData().size());
		memcpy(data.data(), &p.getData().front(), p.getData().size());

		playerData_[p.getIdentifier().cStr()] = {
			.plane = p.getPlane(),
			.data = std::move(data),
			.ref = {},
			.collection = p.getCollection(),
		};
	}

#ifndef SWAN_HEADLESS
	localPlayer_ = onPlayerConnected("default");
	cam_.pos = localPlayer_->ref.getBody()->center();
#endif
}

void Game::onMouseMove(float x, float y)
{
	Vec2 pixPos{x, y};
	mousePos_ = (pixPos / cam_.size.as<float>()) * renderer_.winScale();
	pixPos -= uiCam_.size / 2;
	mouseUIPos_ = (pixPos / uiCam_.size / uiCam_.zoom * 2) * renderer_.winScale();
	gui_.onMouseMove(mouseUIPos_);
	hasMouseMoved_ = true;
}

void Game::onScrollWheel(float dy)
{
	didScroll_ += dy;
}

void Game::onViewportSize(int w, int h)
{
	cam_.size = {w, h};
	uiCam_.size = {w, h};
}

Vec2 Game::getMousePos()
{
	return (getMouseScreenPos() * 2 - renderer_.winScale()) / cam_.zoom + cam_.pos;
}

TilePos Game::getMouseTile()
{
	auto pos = (getMouseScreenPos() * 2 - renderer_.winScale()) / cam_.zoom + cam_.pos;
	return TilePos{(int)floor(pos.x), (int)floor(pos.y)};
}

void Game::playSound(
	SoundAsset *asset,
	float volume,
	std::optional<Vec2> center)
{
	soundPlayer_.play(asset, volume, center);
}

void Game::playSound(
	SoundAsset *asset,
	float volume,
	std::optional<Vec2> center,
	SoundHandle &handle)
{
	soundPlayer_.play(asset, volume, center, handle);
}

void Game::drawDebugMenu()
{
	Entity *player = localPlayer_ ? localPlayer_->ref.get() : nullptr;
	Body *playerBody = player ? player->trait<BodyTrait>() : nullptr;
	if (playerBody) {
		ImGui::Text(
			"Position: x=%d y=%d",
			int(round(playerBody->pos.x)),
			int(round(playerBody->pos.y)));
	}

	ImGui::Text("World seed: %u", world_->seed());

	Swan::Ctx &ctx = world_->currentPlane().getContext();
	world_->currentPlane().worldGen_->debugInfo(ctx);
	if (player) {
		player->drawDebug(ctx);
	}

	ImGui::Checkbox("Draw collision boxes", &debug_.drawCollisionBoxes);
	ImGui::Checkbox("Draw chunk boundaries", &debug_.drawChunkBoundaries);
	ImGui::Checkbox("Draw world ticks", &debug_.drawWorldTicks);

#ifndef SWAN_HEADLESS
	bool prevEnableVSync = vsync_;
	ImGui::Checkbox("Enable VSync", &vsync_);
	if (vsync_ && !prevEnableVSync) {
		SDL_GL_SetSwapInterval(1);
	}
	else if (!vsync_ && prevEnableVSync) {
		SDL_GL_SetSwapInterval(0);
	}
#endif

	ImGui::Checkbox("Show fluid particles", &debug_.fluidParticleLocations);
	ImGui::Checkbox("Disable shadows", &debug_.disableShadows);

	ImGui::Checkbox("Hand-break any tile", &debug_.handBreakAny);
	ImGui::Checkbox("God mode", &debug_.godMode);
	ImGui::Checkbox("Infinite items", &debug_.infiniteItems);

	ImGui::Checkbox("Individually serialize entities", &debug_.outputEntityProto);

	ImGui::Checkbox("Show input debug menu", &debug_.showInputDebug);

	if (ImGui::Button("Save World")) {
		triggerSave_ = true;
	}

	ImGui::SameLine();

	if (ImGui::Button("Screenshot")) {
		std::filesystem::create_directories("screenshots");
		auto path = cat("screenshots/", formatNow(), ".png");
		screenshot(path.c_str());
	}

	if (server_) {
		if (ImGui::Button("Stop Server")) {
			server_.reset();
		}
	} else if (ImGui::Button("Start Server")) {
		std::vector<std::string> modIDs;
		modIDs.reserve(mods_.size());
		for (auto &[id, _]: mods_) {
			modIDs.push_back(id);
		}

		server_ = std::make_unique<GameServer>(world_.get(), this, std::move(modIDs));
		server_->listen(nullptr, 11216);
	}

	if (!FrameRecorder::isAvailable()) {
		ImGui::Text("Screen recording unavailable");
	}
	else if (frameRecorder_) {
		ImGui::SameLine();

		if (ImGui::Button("End recording")) {
			frameRecorder_->end();
			frameRecorder_.reset();
			fixedDeltaTime_.reset();
		}
	}
	else {
		ImGui::SameLine();

		if (ImGui::Button("Begin recording")) {
			frameRecorder_.emplace();

			int fps = 60;
			int width = 1920;
			int height = int((float(width) / cam_.size.x) * cam_.size.y);

			fixedDeltaTime_ = 1.0 / fps;
			fpsLimit_ = fps;
			if (!frameRecorder_->begin(width, height, fps, "rec.mp4")) {
				info << "Recording failed!";
				frameRecorder_.reset();
				fixedDeltaTime_.reset();
			}
		}
	}

	if (server_) {
		ImGui::Text("Server running.");
	}

	ImGui::SliderFloat(
		"Time scale", &timeScale_, 0, 3.0, "%.03f",
		ImGuiSliderFlags_Logarithmic);
	if (ImGui::BeginPopupContextItem("Time scale menu")) {
		if (ImGui::MenuItem("Reset")) {
			timeScale_ = 1.0;
		}
		ImGui::EndPopup();
	}

	float oldVolume = soundPlayer_.volume();
	float volume = oldVolume;
	ImGui::SliderFloat(
		"Volume", &volume, 0, 1.0, "%.03f",
		ImGuiSliderFlags_Logarithmic);
	if (ImGui::BeginPopupContextItem("Volume menu")) {
		if (ImGui::MenuItem("Reset")) {
			volume = 1.0;
		}
		ImGui::EndPopup();
	}

	if (volume != oldVolume) {
		soundPlayer_.volume(volume);
	}

	ImGui::SliderFloat(
		"UI scale", &uiCam_.zoom, 0, 1.0, "%.03f",
		ImGuiSliderFlags_Logarithmic);
	if (ImGui::BeginPopupContextItem("UI scale menu")) {
		if (ImGui::MenuItem("Reset")) {
			uiCam_.zoom = 1.0 / 16;
		}
		ImGui::EndPopup();
	}

	std::initializer_list<std::pair<const char *, int>> fpsPresets = {
		{"30", 30},
		{"60", 60},
		{"75", 75},
		{"90", 00},
		{"100", 100},
		{"120", 120},
		{"144", 144},
		{"240", 240},
		{"360", 360},
	};

	bool fpsLimitChanged = ImGui::SliderFloat(
		"FPS limit", &fpsLimit_, 10, 240, "%.00f", 0);
	if (fpsLimitChanged) {
		fpsLimit_ = int(fpsLimit_);
	}

	if (ImGui::BeginPopupContextItem("FPS limit menu")) {
		if (ImGui::MenuItem("Disable")) {
			fpsLimit_ = 0;
		}
		for (auto &[name, num]: fpsPresets) {
			if (ImGui::MenuItem(name)) {
				fpsLimit_ = num;
			}
		}
		ImGui::EndPopup();
	}

	if (fpsLimit_ < 10) {
		fpsLimit_ = 0;
	}

	auto &tile = world_->currentPlane().tiles().get(getMouseTile());
	auto mouseTile = getMouseTile();
	ImGui::Text("Tile: %s (%d, %d)\n", tile.name.c_str(), mouseTile.x, mouseTile.y);

	if (!hasSortedItems_) {
		sortedItems_.clear();
		sortedItems_.reserve(world_->data().items_.size());
		for (auto &item: world_->data().items_) {
			sortedItems_.push_back(&item);
		}
		std::sort(sortedItems_.begin(), sortedItems_.end(), [](Item *a, Item *b) {
			return a->name < b->name;
		});
	}

	ImGui::Text("Give Item:");
	ImGui::BeginChild("Give Item", {0, 200});
	for (auto item: sortedItems_) {
		if (item->hidden) {
			continue;
		}

		if (ImGui::Button(item->name.c_str())) {
			Inventory *inventory = player ? player->trait<InventoryTrait>() : nullptr;
			if (inventory) {
				ItemStack stack(item, 1);

				info << "Giving player " << stack.count() << ' ' << item->name;
				inventory->insert(stack);
			}
		}
	}
	ImGui::EndChild();
}

void Game::drawPerfMenu()
{
	auto &fluids = world_->currentPlane().fluids();
	ImGui::Text("FPS: %d", perf_.fps);
	ImGui::Text("TPS: %d", perf_.tps);
	ImGui::Text(
		"Fluid updates: %d, particles: %d",
		fluids.numUpdates(), fluids.numParticles());

	ImGui::Text("Viewport size: %dx%d", cam_.size.x, cam_.size.y);

	ImGui::Separator();

	ImGui::Text("Entity update: %.2fms avg / %.2fms max",
		perf_.entityUpdateTime.avgMs, perf_.entityTickTime.maxMs);
	ImGui::Text("Entity tick:   %.2fms avg / %.2fms max",
		perf_.entityTickTime.avgMs, perf_.entityTickTime.maxMs);
	ImGui::Text("Tile tick:     %.2fms avg / %.2fms max",
		perf_.tileTickTime.avgMs, perf_.tileTickTime.maxMs);
	ImGui::Text("Fluid update:  %.2fms avg / %.2fms max",
		perf_.fluidUpdateTime.avgMs, perf_.fluidUpdateTime.maxMs);
	ImGui::Text("Fluid tick:    %.2fms avg / %.2fms max",
		perf_.fluidTickTime.avgMs, perf_.fluidTickTime.maxMs);
	ImGui::Text("World tick:    %.2fms avg / %.2f max",
		perf_.worldTickTime.avgMs, perf_.worldTickTime.maxMs);
	ImGui::Text("Chunk count:   %zu (active: %zu)",
		world_->currentPlane().getChunkCount(),
		world_->currentPlane().getActiveChunkCount());
	ImGui::Text("Chunk memory:  %.02f MiB",
		world_->currentPlane().getChunkDataMemUsage() / double(1024 * 1024));
}

void Game::draw()
{
	auto now = std::chrono::duration<double>(
		std::chrono::steady_clock::now().time_since_epoch()).count();
	frameCount_ += 1;

	if (now - fpsUpdateTime_ >= 1) {
		perf_.fps = frameCount_;
		perf_.tps = tickCount_;
		frameCount_ = 0;
		tickCount_ = 0;
		fpsUpdateTime_ += 1;
	}

	if (paused_) {
		ImGui::Begin(
			"Pause Menu", nullptr,
			ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);
		ImGui::SetWindowPos(
			ImVec2(
				ImGui::GetIO().DisplaySize.x / 2 - ImGui::GetWindowWidth() / 2,
				ImGui::GetIO().DisplaySize.y / 2 - ImGui::GetWindowHeight() / 2),
			ImGuiCond_Always);
		ImGui::SetWindowSize(ImVec2(200, 0));

		auto size = ImVec2(ImGui::GetContentRegionAvail().x, 0);
		if (ImGui::Button("Resume", size)) {
			paused_ = false;
		}

		if (window_->fullscreen()) {
			if (ImGui::Button("Exit Fullscreen", size)) {
				window_->toggleFullscreen();
			}
		} else {
			if (ImGui::Button("Fullscreen", size)) {
				window_->toggleFullscreen();
			}
		}

		if (ImGui::Button("Save and Quit", size)) {
			// The main function will automatically save
			shouldQuit_ = true;
		}

		ImGui::End();
	}

	if (debug_.show) {
		ImGui::Begin(
			"Debug Menu", &debug_.show,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);
		ImGui::SetWindowPos(ImVec2(0, 0), ImGuiCond_Always);
		drawDebugMenu();
		ImGui::End();
	}

	for (size_t i = 0; i < debugEntities_.size(); ++i) {
		auto &ref = debugEntities_[i];
		auto ent = ref.get();
		if (!ent) {
			continue;
		}

		ImGui::Begin(
			cat("Entity debug [", i, "]").c_str(), nullptr,
			ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::Text(
			"Debug for %s #%" PRIu64,
			ref.collection()->name().c_str(), ref.id());

		if (auto body = ent->trait<BodyTrait>(); body) {
			auto center = body->center();
			ImGui::Text("x=%.01f y=%.01f w=%.01f, h=%.01f", center.x, center.y, body->size.x, body->size.y);
		}

		ent->drawDebug(world_->currentPlane().getContext());
		ImGui::End();
	}

	int rightPanelY = 0;

	if (perf_.show) {
		ImGui::Begin(
			"Perf Menu", &perf_.show,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);
		ImVec2 pos(
			ImGui::GetIO().DisplaySize.x - ImGui::GetWindowWidth(),
			rightPanelY);
		ImGui::SetWindowPos(pos, ImGuiCond_Always);
		rightPanelY += ImGui::GetWindowHeight();
		drawPerfMenu();
		ImGui::End();
	}

	if (debug_.showInputDebug) {
		ImGui::SetNextWindowSizeConstraints(
			ImVec2(250, 0),
			ImVec2(FLT_MAX, FLT_MAX));
		ImGui::Begin(
			"Input Debug Menu", &debug_.showInputDebug,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing);
		ImVec2 pos(
			ImGui::GetIO().DisplaySize.x - ImGui::GetWindowWidth(),
			rightPanelY);
		ImGui::SetWindowPos(pos, ImGuiCond_Always);
		rightPanelY += ImGui::GetWindowHeight();
		inputHandler_.drawDebug();
		ImGui::End();
	}

	if (popupMessage_ != "") {
		ImGui::Begin(
			"Popup", nullptr,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoFocusOnAppearing |
			ImGuiWindowFlags_NoTitleBar);
		ImGui::SetWindowPos(
			ImVec2(
				ImGui::GetIO().DisplaySize.x / 2 - ImGui::GetWindowWidth() / 2,
				ImGui::GetIO().DisplaySize.y / 2 - ImGui::GetWindowHeight() / 2),
			ImGuiCond_Always);
		ImGui::Text("%s", popupMessage_.c_str());
		ImGui::End();
	}

	renderer_.clear();
	if (localPlayer_) {
		auto &plane = *world_->getPlane(localPlayer_->plane).plane;
		renderer_.setBackgroundColor(plane.worldGen_->backgroundColor(cam_.pos));
		plane.draw(renderer_, cam_.pos);

		auto *controller = localPlayer_->ref.as<PlayerControllerTrait>();
		if (controller) {
			controller->drawUI(plane.getContext(), renderer_);
		}
	}
	gui_.endFrame();
}

void Game::render()
{
	renderer_.render(cam_);
	renderer_.renderUI(uiCam_);

	if (frameRecorder_) {
		renderer_.drawUIRect({
			.pos = mouseUIPos_.add(-0.05, -0.05),
			.size = {0.1, 0.1},
			.outline = {1, 1, 1, 1},
			.fill = {0, 0, 0, 1},
		});
		auto size = frameRecorder_->size();
		frameRecorder_->beginFrame();
		renderer_.render(cam_.withSize(size), {.vflip = true});
		renderer_.renderUI(uiCam_.withSize(size), {.vflip = true});
		frameRecorder_->endFrame();
	}
}

void Game::screenshot(const char *path, int w, int h)
{
#ifndef SWAN_HEADLESS
	if (w < 0) {
		w = 1920;
	} else if (w < 8) {
		w = 8;
	}

	if (h < 0) {
		h = 1080;
	} else if (h < 8) {
		h = 8;
	}

	info << "Writing " << w << 'x' << h << " screenshot to '" << path << "'...";

	GLuint fbo;
	glGenFramebuffers(1, &fbo);
	Cygnet::glCheck();
	SWAN_DEFER(glDeleteFramebuffers(1, &fbo));

	GLuint fboTex;
	glGenTextures(1, &fboTex);
	Cygnet::glCheck();
	SWAN_DEFER(glDeleteTextures(1, &fboTex));

	glBindTexture(GL_TEXTURE_2D, fboTex);
	Cygnet::glCheck();
	glTexImage2D(
		GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0,
		GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	Cygnet::glCheck();

	GLint screenFBO;
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screenFBO);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	Cygnet::glCheck();
	SWAN_DEFER(glBindFramebuffer(GL_FRAMEBUFFER, screenFBO));

	glFramebufferTexture2D(
		GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
		fboTex, 0);
	Cygnet::glCheck();

	int viewport[4];
	glGetIntegerv(GL_VIEWPORT, viewport);
	glViewport(0, 0, w, h);
	Cygnet::glCheck();
	SWAN_DEFER(glViewport(viewport[0], viewport[1], viewport[2], viewport[3]));

	auto cam = cam_.withSize({w, h});
	renderer_.render(cam, {.vflip = true});

	auto pixels = std::make_unique<unsigned char[]>(w * h * 4);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.get());
	Cygnet::glCheck();

	if (!stbi_write_png(path, w, h, 4, pixels.get(), w * 4)) {
		warn << "Writing screenshot failed";
	}
#endif
}

void Game::update(float dt)
{
	dt *= timeScale_;
	inputHandler_.beginFrame();

	if (pauseAction_) {
		paused_ = !paused_;
	}

	if (paused_) {
		inputHandler_.endFrame();
		return;
	}

	if (uiActivateAction_) {
		gui_.triggerActivate();
	}

	if (uiFullscreenToggle_) {
		window_->toggleFullscreen();
	}

	perf_.updateCount += 1;
	if (perf_.updateCount >= 60) {
		perf_.entityUpdateTime.capture(perf_.updateCount);
		perf_.fluidUpdateTime.capture(perf_.updateCount);
		perf_.worldTickTime.capture(perf_.updateCount);
		perf_.updateCount = 0;
	}

	// Zoom the window using the scroll wheel
	cam_.zoom += (float)didScroll_ * 0.05f * cam_.zoom;

	// Zoom using the controller
	if (uiModAction_.direction() > 0) {
		cam_.zoom += -uiCameraZoomAction_.value() * cam_.zoom * dt * 2;
	}

	float zoomLim = debug_.godMode ? 0.002 : 0.0175;
	if (cam_.zoom > 1) {
		cam_.zoom = 1;
	}
	else if (cam_.zoom < zoomLim) {
		cam_.zoom = zoomLim;
	}

	renderer_.setCull({
		.pos = cam_.pos,
		.size = {1 / cam_.zoom, 1 / cam_.zoom},
	});

	if (entityDebugMenuAction_) {
		bool found = false;

		auto tile = getMouseTile();
		auto ents = world_->currentPlane().entities().getInTile(tile);
		for (auto &ent: ents) {
			debugEntities_.push_back(ent.ref);
			found = true;
		}

		auto ent = world_->currentPlane().entities().getTileEntity(tile);
		if (ent) {
			debugEntities_.push_back(ent);
			found = true;
		}

		if (!found) {
			debugEntities_.clear();
		}
	}

	if (debugMenuAction_) {
		debug_.show = !debug_.show;
	}

	if (perfMenuAction_) {
		perf_.show = !perf_.show;
	}

	if (popupMessageTimer_ > 0) {
		popupMessageTimer_ -= dt;
		if (popupMessageTimer_ <= 0) {
			popupMessage_ = "";
		}
	}

	if (triggerReload_ == 1) {
		triggerReload_ = false;
		if (reload()) {
			popupMessage_ = "";
		} else {
			popupMessage_ = "Reload failed!";
			popupMessageTimer_ = 2;
		}
	} else if (reloadModsAction_) {
		popupMessage_ = "Reloading...";
		popupMessageTimer_ = 1;
		triggerReload_ = 3;
	} else if (triggerReload_ > 0) {
		triggerReload_ -= 1;
	}

	if (regenWorldAction_) {
		popupMessage_ = "Regenerating...";
		popupMessageTimer_ = 0.5;
		world_->currentPlane().regenerate();
	}

	if (localPlayer_) {
		// Make the player control itself
		auto *controller = localPlayer_->ref.as<PlayerControllerTrait>();
		if (controller) {
			auto &plane = *world_->getPlane(localPlayer_->plane).plane;
			auto override = plane.entities().overrideCurrentEntity(localPlayer_->ref);
			controller->controlPlayer(plane.getContext(), dt);
		}

		// Make camera follow player
		auto body = localPlayer_->ref.trait<BodyTrait>();
		auto camTarget = body->pos + body->size / 2;
		auto camSqDist = (cam_.pos - camTarget).squareLength();
		if (camSqDist > 20 * 20) {
			cam_.pos = camTarget;
		} else {
			constexpr float HALF_LIFE = 0.05;
			cam_.pos = {
				lerpSmooth(cam_.pos.x, camTarget.x, HALF_LIFE, dt),
				lerpSmooth(cam_.pos.y, camTarget.y, HALF_LIFE, dt),
			};
		}
	}

	// Update the rest of the world
	renderer_.update(dt);
	world_->update(dt);

	soundPlayer_.setCenter(cam_.pos.x, cam_.pos.y);
	didScroll_ = 0;
	hasMouseMoved_ = false;
	inputHandler_.endFrame();

	tickAcc_ += dt;
	if (tickAcc_ > 2) {
		warn << "Skipping ticks due to system overload!";
		tickAcc_ = TICK_DELTA;
	}

	if (tickInProgress_) {
		tickDeadline_.reset();
		if (world_->tick(TICK_DELTA, tickDeadline_)) {
			tickInProgress_ = false;

			if (server_) {
				server_->tick(TICK_DELTA);
			}

			world_->tickDone();
		}
	}
	else if (tickAcc_ >= TICK_DELTA) {
		tick();
		tickAcc_ -= TICK_DELTA;
	}
}

void Game::tick()
{
	if (paused_) {
		return;
	}

	tickCount_ += 1;

	if (triggerSave_) {
		save();
		triggerSave_ = false;
	}

	if (localPlayer_) {
		world_->getPlane(localPlayer_->plane).plane->keepChunksActiveAround(cam_.pos);
	}

	perf_.tickCount += 1;
	if (perf_.tickCount >= 20) {
		perf_.entityTickTime.capture(perf_.tickCount);
		perf_.tileTickTime.capture(perf_.tickCount);
		perf_.fluidTickTime.capture(perf_.tickCount);
		perf_.tickCount = 0;
	}

	tickInProgress_ = true;
	if (world_->tick(TICK_DELTA, tickDeadline_)) {
		tickInProgress_ = false;

		if (server_) {
			server_->tick(TICK_DELTA);
		}

		world_->tickDone();
	}
}

void Game::onQuit()
{
	server_.reset();
	save();
}

void Game::onTileChange(WorldPlane::ID plane, TilePos pos, Tile::ID newID)
{
	if (server_) {
		server_->onTileChange(plane, pos, newID);
	}
}

void Game::onBackgroundTileChange(WorldPlane::ID plane, TilePos pos, Tile::ID newID)
{
	if (server_) {
		server_->onBackgroundTileChange(plane, pos, newID);
	}
}

void Game::save()
{
	ScopedTimer timer("save world");

	if (tickInProgress_) {
		info << "Completing current tick...";
		if (world_->tick(TICK_DELTA, RTDeadline(2))) {
			tickInProgress_ = false;

			if (server_) {
				server_->tick(TICK_DELTA);
			}

			world_->tickDone();
		} else {
			warn << "Failed to complete tick in 2 seconds!";
		}
	}


	capnp::MallocMessageBuilder mb;
	auto world = mb.initRoot<proto::World>();

	info << "Disconnecting players...";
	for (auto &[ident, player]: playerData_) {
		if (player.ref) {
			onPlayerDisconnected(ident);
		}
	}

	info << "Serializing players...";
	auto playerBuilder = world.initPlayerData(playerData_.size());
	for (size_t i = 0; auto &[ident, player]: playerData_) {
		auto p = playerBuilder[i++];
		p.setIdentifier(ident);
		p.setPlane(player.plane);
		p.setCollection(player.collection);
		auto data = p.initData(player.data.size());
		memcpy(&data.front(), player.data.data(), player.data.size());
		info << "* Player '" << ident << "': " << data.size() << " bytes";
	}

	info << "Serializing world...";
	world_->serialize(world);

	kj::VectorOutputStream out;
	capnp::writePackedMessage(out, mb);

	info << "Writing " << (out.getArray().size() / 1024) << "k to " << worldPath_ << "...";
	auto tmpPath = cat(worldPath_, ".tmp");
	std::ofstream f(tmpPath, std::ios::binary);
	if (!f) {
		warn << "Failed to open " << tmpPath << " for writing!";
		return;
	}

	f.write((char *)&out.getArray().front(), out.getArray().size());
	f.close();
	if (!f) {
		warn << "Failed write to " << tmpPath << '!';
		return;
	}

	std::error_code ec;
	std::filesystem::rename(tmpPath, worldPath_, ec);
	if (ec) {
		warn << "Failed to commit file: " << ec.message();
		return;
	}

	info << "Done!";
}

CommandSpec *Game::matchCommand(std::span<CowStr> tokens, std::vector<CowStr> &out)
{
	if (tokens.empty()) {
		return &commandSets_[0].commands[0];
	}

	std::string_view setFilter = "";
	if (tokens[0].str().starts_with("@")) {
		setFilter = tokens[0];
		if (setFilter != "@") {
			setFilter = setFilter.substr(1);
		}

		tokens = tokens.subspan(1);
	}

	if (tokens.empty()) {
		return &commandSets_[0].commands[0];
	}

	for (auto &set: commandSets_) {
		if (setFilter != "" && setFilter != set.name) {
			continue;
		}

		for (auto &cmd: set.commands) {
			if (cmd.pattern.empty()) {
				continue;
			}

			if (!Swan::matchCommand(cmd.pattern, tokens, out)) {
				continue;
			}

			return &cmd;
		}
	}

	return &commandSets_[0].commands[0];
}

void Game::runCommand(Ctx &ctx, std::string_view command, std::string &out)
{
	commandTokensBuf_.clear();
	if (!tokenizeCommand(command, commandTokensBuf_)) {
		out = "Parse error";
		return;
	}

	if (commandTokensBuf_.empty()) {
		out = "";
		return;
	}

	commandArgvBuf_.clear();
	CommandSpec *cmd = matchCommand(commandTokensBuf_, commandArgvBuf_);
	cmd->handler(ctx, commandArgvBuf_, out);
}

bool Game::reload()
{
	RTClock startTime;

	if (!recompileMods_()) {
		warn << "Failed to recompile mods!";
		return false;
	}

	std::vector<std::string> mods;
	for (auto &mod: world_->data().mods_) {
		mods.push_back(mod.path_);
	}

	save();
	soundPlayer_.flush();
	server_.reset();
	world_.reset();
	loadWorld(worldPath_);
	debugEntities_.clear();

	info << "Reloaded in " << startTime.duration() << " seconds.";
	return true;
}

void Game::initInputHandler()
{
	std::vector<ActionSpec> actions;

	actions.push_back({
		.name = "@::pause",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:ESCAPE"},
	});

	actions.push_back({
		.name = "@::entity-debug-menu",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:F1"},
	});

	actions.push_back({
		.name = "@::debug-menu",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:F3"},
	});

	actions.push_back({
		.name = "@::perf-menu",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:F4"},
	});

	actions.push_back({
		.name = "@::reload-mods",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:F5"},
	});

	actions.push_back({
		.name = "@::regen-world",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:F6"},
	});

	actions.push_back({
		.name = "@::ui-activate",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"mouse:LEFT", "button:A"},
	});

	actions.push_back({
		.name = "@::ui-mod",
		.kind = ActionKind::AXIS,
		.defaultInputs = {"axis:LEFT_TRIGGER"},
	});

	actions.push_back({
		.name = "@::ui-camera-zoom",
		.kind = ActionKind::AXIS,
		.defaultInputs = {"axis:RIGHT_Y"},
	});

	actions.push_back({
		.name = "@::ui-fullscreen-toggle",
		.kind = ActionKind::ONESHOT,
		.defaultInputs = {"key:F11"},
	});

	for (auto &mod: world_->data().mods_) {
		for (auto action: mod.mod_->actions_) {
			action.name = cat(mod.name(), "::", action.name);
			actions.push_back(std::move(action));
		}
	}

	inputHandler_.setActions(std::move(actions));
	pauseAction_ = inputHandler_.action("@::pause");
	entityDebugMenuAction_ = inputHandler_.action("@::entity-debug-menu");
	debugMenuAction_ = inputHandler_.action("@::debug-menu");
	perfMenuAction_ = inputHandler_.action("@::perf-menu");
	reloadModsAction_ = inputHandler_.action("@::reload-mods");
	regenWorldAction_ = inputHandler_.action("@::regen-world");
	uiActivateAction_ = inputHandler_.action("@::ui-activate");
	uiModAction_ = inputHandler_.action("@::ui-mod");
	uiCameraZoomAction_ = inputHandler_.action("@::ui-camera-zoom");
	uiFullscreenToggle_ = inputHandler_.action("@::ui-fullscreen-toggle");
}

void Game::initCommandHandler()
{
	commandSets_.clear();
	commandSets_.push_back({
		.name = "@",
		.commands = {},
	});
	auto &builtins = commandSets_.back().commands;

	builtins.push_back({
		.pattern = {},
		.help = "No such command.",
		.handler = +[](Swan::Ctx &ctx, std::span<CowStr>, std::string &out) {
			out = "No such command.";
		},
	});

	builtins.push_back({
		.pattern = {"help"},
		.help = "Show help info.",
		.handler = +[](Swan::Ctx &ctx, std::span<CowStr>, std::string &out) {
			out = "Available commands:\n";
			Game &game = *static_cast<Game *>(&ctx.game);
			for (auto &set: game.commandSets_) {
				for (auto &cmd: set.commands) {
					if (cmd.pattern.empty()) {
						continue;
					}

					out += '[';
					out += set.name;
					out += ']';
					for (auto &part: cmd.pattern) {
						out += ' ';
						out += part;
					}
					out += '\n';
				}
			}
		},
	});

	builtins.push_back({
		.pattern = {"help", "@command..."},
		.help = "Show help info for a given command.",
		.handler = +[](Swan::Ctx &ctx, std::span<CowStr> argv, std::string &out) {
			std::vector<CowStr> params;
			Game &game = *static_cast<Game *>(&ctx.game);
			CommandSpec *command = game.matchCommand(argv, params);
			for (auto &part: command->pattern) {
				if (out != "") {
					out += ' ';
				}
				out += part;
			}
			if (!command->pattern.empty()) {
				out += '\n';
			}

			out += command->help;
		},
	});

	builtins.push_back({
		.pattern = {"echo", "@text..."},
		.help = "Echo back the parameters.",
		.handler = +[](Swan::Ctx &ctx, std::span<Swan::CowStr> params, std::string &out) {
			for (auto &param: params) {
				if (out != "") {
					out += ' ';
				}
				out += param;
			}
		},
	});

	for (auto &mod: world_->data().mods_) {
		commandSets_.push_back({
			.name = std::string(mod.name()),
			.commands = mod.takeCommands(),
		});
	}
}

Game::PlayerData *Game::onPlayerConnected(std::string_view identifier)
{
	auto it = playerData_.find(identifier);
	if (it == playerData_.end()) {
		info << "Spawning new player for client '" << identifier << '\'';
		auto ref = world_->getPlane(0).plane->spawnPlayer();
		return &(playerData_[std::string(identifier)] = PlayerData {
			.plane = 0,
			.data = {},
			.ref = ref,
			.collection = ref.collection()->name(),
		});
	} else {
		info << "Found existing player data for client '" << identifier << '\'';
		auto player = &it->second;
		auto &plane = *world_->getPlane(player->plane).plane;

		kj::ArrayInputStream stream({player->data.data(), player->data.size()});
		player->ref = plane.entities().spawn(player->collection, stream);
		return player;
	}
}

void Game::onPlayerDisconnected(std::string_view identifier)
{
	auto it = playerData_.find(identifier);
	if (it == playerData_.end()) {
		warn << "Non-existent player '" << identifier << "' disconnected?";
		return;
	}

	auto &player = it->second;
	auto &plane = *world_->getPlane(player.plane).plane;
	Entity *ent = player.ref.get();
	if (!ent) {
		warn << "Player '" << identifier << "' with non-existent entity disconnected?";
		return;
	}

	capnp::MallocMessageBuilder mb;
	ent->serialize(plane.getContext(), mb);

	kj::VectorOutputStream out;
	capnp::writePackedMessage(out, mb);
	auto arr = out.getArray();
	player.data.resize(arr.size());
	memcpy(player.data.data(), &arr.front(), arr.size());
	info << "Player '" << identifier << " disconnected.";

	plane.entities().despawnEntityNow(player.ref);
}

}
