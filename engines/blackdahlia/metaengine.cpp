/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/ages.h"
#include "blackdahlia/iavf.h"
#include "blackdahlia/panmouse.h"

#include "audio/audiostream.h"
#include "audio/decoders/raw.h"
#include "audio/mixer.h"
#include "base/plugins.h"
#include "common/config-manager.h"
#include "common/events.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "engines/advancedDetector.h"
#include "engines/engine.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "graphics/paletteman.h"
#include "graphics/surface.h"
#include "gui/message.h"
#include "video/smk_decoder.h"

namespace BlackDahlia {

static const int kWidth = 640;
static const int kHeight = 480;

class BlackDahliaEngine final : public Engine {
public:
	explicit BlackDahliaEngine(OSystem *system) : Engine(system) {}

	bool hasFeature(EngineFeature feature) const override {
		return feature == kSupportsReturnToLauncher;
	}

	Common::Error run() override;

private:
	bool interrupted();
	void present(Video::SmackerDecoder &decoder, const Graphics::Surface &frame);
	void presentPanorama(Video::SmackerDecoder &decoder, const Graphics::Surface &frame, int offset);
	void drawMenuBackground(Common::FSDirectory &data);
	bool runMainMenu(Common::FSDirectory &data);
	bool previewIntro(Common::FSDirectory &data);
	bool previewFirstScene(Common::FSDirectory &data, bool singlePass);
};

bool BlackDahliaEngine::interrupted() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		if (event.type == Common::EVENT_LBUTTONUP)
			return true;
		if (event.type == Common::EVENT_KEYDOWN &&
		    (event.kbd.keycode == Common::KEYCODE_ESCAPE || event.kbd.keycode == Common::KEYCODE_SPACE))
			return true;
	}
	return shouldQuit();
}

void BlackDahliaEngine::present(Video::SmackerDecoder &decoder, const Graphics::Surface &frame) {
	if (decoder.hasDirtyPalette())
		_system->getPaletteManager()->setPalette(decoder.getPalette(), 0, 256);
	const int x = MAX(0, (kWidth - frame.w) / 2);
	const int y = MAX(0, (kHeight - frame.h) / 2);
	_system->copyRectToScreen(frame.getPixels(), frame.pitch, x, y, MIN<int>(frame.w, kWidth), MIN<int>(frame.h, kHeight));
	_system->updateScreen();
}

void BlackDahliaEngine::presentPanorama(Video::SmackerDecoder &decoder, const Graphics::Surface &frame, int offset) {
	if (decoder.hasDirtyPalette())
		_system->getPaletteManager()->setPalette(decoder.getPalette(), 0, 256);
	const int height = MIN<int>(kHeight, frame.h);
	const int sourceY = (frame.h - height) / 2;
	const int targetY = (kHeight - height) / 2;
	const int firstWidth = MIN<int>(kWidth, frame.w - offset);
	_system->copyRectToScreen(frame.getBasePtr(offset, sourceY), frame.pitch, 0, targetY, firstWidth, height);
	if (firstWidth < kWidth)
		_system->copyRectToScreen(frame.getBasePtr(0, sourceY), frame.pitch, firstWidth, targetY, kWidth - firstWidth, height);
	_system->updateScreen();
}

static bool isLocalName(const Common::String &name, const char *suffix) {
	if (!name.hasSuffixIgnoreCase(suffix) || name.size() <= strlen(suffix))
		return false;
	for (char c : name) {
		if (!(Common::isAlnum(c) || c == '_' || c == '-' || c == '.'))
			return false;
	}
	return true;
}

bool BlackDahliaEngine::previewFirstScene(Common::FSDirectory &data, bool singlePass) {
	Common::File scriptFile;
	AgesScript bootScript;
	AgesScript sceneScript;
	if (!scriptFile.open("BDAHLIA/SCRIPT/BD.AEX", data) || !bootScript.load(scriptFile))
		return false;
	scriptFile.close();

	Common::String sceneName;
	for (const auto &literal : bootScript.literals) {
		if (isLocalName(literal, ".aex")) {
			sceneName = literal;
			break;
		}
	}
	if (sceneName.empty() ||
	    !scriptFile.open(Common::Path("BDAHLIA/SCRIPT").appendComponent(sceneName), data) ||
	    !sceneScript.load(scriptFile))
		return false;

	Common::String panoramicName;
	for (const auto &resource : sceneScript.resources) {
		if (isLocalName(resource, ".smk")) {
			panoramicName = resource;
			break;
		}
	}
	if (panoramicName.empty())
		return false;

	Common::File *clip = new Common::File();
	if (!clip->open(Common::Path("P1A").appendComponent(panoramicName), data)) {
		delete clip;
		return false;
	}

	Video::SmackerDecoder decoder;
	if (!decoder.loadStream(clip) || decoder.getWidth() < kWidth)
		return false;

	debug(1, "Black Dahlia: %s -> %s (%u symbols, %u resources), %u x %u",
	      sceneName.c_str(), panoramicName.c_str(), sceneScript.symbols.size(),
	      sceneScript.resources.size(), decoder.getWidth(), decoder.getHeight());
	_system->fillScreen(0);
	const int viewportHeight = MIN<int>(kHeight, decoder.getHeight());
	const int viewportY = (kHeight - viewportHeight) / 2;
	PanoramaMouse mouse(Common::Rect(0, viewportY, kWidth, viewportY + viewportHeight));
	const uint originalCursors = mouse.load(data);
	debug(1, "Black Dahlia: loaded %u original mouse cursors", originalCursors);
	if (!singlePass)
		mouse.show(_eventMan->getMousePos());
	decoder.start();
	const Graphics::Surface *frame = nullptr;
	uint frameCount = 0;
	int offset = 0;
	bool done = false;
	uint32 priorTick = _system->getMillis();

	while (!done && !shouldQuit()) {
		Common::Event event;
		const uint32 now = _system->getMillis();
		int pan = mouse.advance(now - priorTick);
		priorTick = now;
		bool cursorDirty = false;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN) {
				if (event.kbd.keycode == Common::KEYCODE_ESCAPE)
					done = true;
				else if (event.kbd.keycode == Common::KEYCODE_LEFT)
					pan -= 48;
				else if (event.kbd.keycode == Common::KEYCODE_RIGHT)
					pan += 48;
			} else if (!singlePass) {
				pan += mouse.handleEvent(event, cursorDirty);
			}
		}
		if (done || (singlePass && decoder.endOfVideo()))
			break;
		const bool nextFrame = decoder.needsUpdate();
		if (nextFrame) {
			if (const Graphics::Surface *decoded = decoder.decodeNextFrame()) {
				frame = decoded;
				++frameCount;
			}
		}
		if (frame && (nextFrame || pan)) {
			offset = (offset + pan) % frame->w;
			if (offset < 0)
				offset += frame->w;
			presentPanorama(decoder, *frame, offset);
		} else if (cursorDirty) {
			_system->updateScreen();
		}
		_system->delayMillis(5);
	}
	debug(1, "Black Dahlia: scene preview displayed %u frames", frameCount);
	return frameCount != 0 || done || shouldQuit();
}

bool BlackDahliaEngine::previewIntro(Common::FSDirectory &data) {
	Common::File file;
	if (!file.open("P1A/BDINTRO.TSH", data))
		return false;

	IavfMovie movie;
	if (!movie.load(file))
		return false;

	uint8 flags = movie.bits == 16 ? (Audio::FLAG_16BITS | Audio::FLAG_LITTLE_ENDIAN) : Audio::FLAG_UNSIGNED;
	if (movie.channels == 2)
		flags |= Audio::FLAG_STEREO;

	Audio::SoundHandle handle;
	_mixer->playStream(Audio::Mixer::kMusicSoundType, &handle,
	                   Audio::makeRawStream(movie.audio.data(), movie.audio.size(), movie.sampleRate,
	                                        flags, DisposeAfterUse::NO));
	const uint32 start = _system->getMillis();
	bool skip = false;

	for (const auto &segment : movie.segments) {
		if (skip)
			break;
		Common::SeekableReadStream *stream = segment.openSmacker(file);
		Video::SmackerDecoder decoder;
		if (!stream || !decoder.loadStream(stream)) {
			_mixer->stopHandle(handle);
			return false;
		}

		_system->fillScreen(0);
		for (const auto &packet : segment.frames) {
			const uint32 due = movie.toMilliseconds(packet.audioPosition);
			do {
				skip = interrupted();
				if (skip)
					break;
				const uint32 elapsed = _mixer->isSoundHandleActive(handle) ?
					_mixer->getSoundElapsedTime(handle) : _system->getMillis() - start;
				if (elapsed >= due)
					break;
				_system->delayMillis(5);
			} while (true);
			if (skip)
				break;

			const Graphics::Surface *frame = decoder.decodeNextFrame();
			if (!frame) {
				_mixer->stopHandle(handle);
				return false;
			}
			present(decoder, *frame);
		}
	}

	while (!skip && _mixer->isSoundHandleActive(handle)) {
		skip = interrupted();
		_system->delayMillis(5);
	}
	_mixer->stopHandle(handle);
	debug(1, "Black Dahlia: IAVF intro %s (%u segments in source)", skip ? "skipped" : "completed", movie.segments.size());
	return true;
}

void BlackDahliaEngine::drawMenuBackground(Common::FSDirectory &data) {
	_system->fillScreen(0);
	Common::File *clip = new Common::File();
	if (!clip->open("BDAHLIA/INTERFAC/MAINMENU/MAINMENU.SMK", data)) {
		delete clip;
		return;
	}

	Video::SmackerDecoder decoder;
	if (!decoder.loadStream(clip))
		return;
	if (const Graphics::Surface *frame = decoder.decodeNextFrame())
		present(decoder, *frame);
}

bool BlackDahliaEngine::runMainMenu(Common::FSDirectory &data) {
	drawMenuBackground(data);

	// The intro hides the mouse. Give the menu its own visible cursor layer
	// before ScummVM opens the dialog and installs the active theme's cursor.
	PanoramaMouse menuCursor(Common::Rect(0, 0, kWidth, kHeight));
	menuCursor.load(data);
	menuCursor.show(Common::Point(kWidth / 2, kHeight / 2));

	GUI::MessageDialog dialog("Black Dahlia", "Prima scena", "Esci");
	return dialog.runModal() == GUI::kMessageOK && !shouldQuit();
}

Common::Error BlackDahliaEngine::run() {
	initGraphics(kWidth, kHeight);
	const bool cursorWasVisible = CursorMan.isVisible();
	CursorMan.showMouse(false);
	Common::FSDirectory data(Common::FSNode(ConfMan.getPath("path")), 4);
	Common::Error result = Common::kNoError;
	const int bootMode = ConfMan.getInt("boot_param");
	if (bootMode == 1 || bootMode == 2) {
		if (!previewFirstScene(data, bootMode == 1))
			result = Common::Error(Common::kUnknownError, "Impossibile aprire la prima scena di Black Dahlia.");
	} else if (bootMode != 3 && !previewIntro(data)) {
		result = Common::Error(Common::kUnknownError, "Impossibile decodificare l'introduzione di Black Dahlia.");
	} else if (!shouldQuit() && runMainMenu(data) && !previewFirstScene(data, false)) {
		result = Common::Error(Common::kUnknownError, "Impossibile aprire la prima scena di Black Dahlia.");
	}
	CursorMan.showMouse(cursorWasVisible);
	return result;
}

class MetaEngine final : public AdvancedMetaEngine<ADGameDescription> {
public:
	const char *getName() const override { return "blackdahlia"; }

	Common::Error createInstance(OSystem *system, Engine **engine,
	                             const ADGameDescription *) const override {
		*engine = new BlackDahliaEngine(system);
		return Common::kNoError;
	}
};

} // namespace BlackDahlia

#if PLUGIN_ENABLED_DYNAMIC(BLACKDAHLIA)
REGISTER_PLUGIN_DYNAMIC(BLACKDAHLIA, PLUGIN_TYPE_ENGINE, BlackDahlia::MetaEngine);
#else
REGISTER_PLUGIN_STATIC(BLACKDAHLIA, PLUGIN_TYPE_ENGINE, BlackDahlia::MetaEngine);
#endif

