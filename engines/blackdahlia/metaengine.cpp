/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/iavf.h"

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
	void previewMenu(Common::FSDirectory &data);
	bool previewIntro(Common::FSDirectory &data);
};

bool BlackDahliaEngine::interrupted() {
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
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

void BlackDahliaEngine::previewMenu(Common::FSDirectory &data) {
	Common::File *clip = new Common::File();
	if (!clip->open("BDAHLIA/INTERFAC/MAINMENU/MAINMENU.SMK", data)) {
		delete clip;
		return;
	}

	Video::SmackerDecoder decoder;
	if (!decoder.loadStream(clip))
		return;
	_system->fillScreen(0);
	decoder.start();
	while (!decoder.endOfVideo() && !interrupted()) {
		if (decoder.needsUpdate()) {
			if (const Graphics::Surface *frame = decoder.decodeNextFrame())
				present(decoder, *frame);
		} else {
			_system->delayMillis(5);
		}
	}
	debug(1, "Black Dahlia: menu media preview finished");
}

Common::Error BlackDahliaEngine::run() {
	initGraphics(kWidth, kHeight);
	const bool cursorWasVisible = CursorMan.showMouse(false);
	Common::FSDirectory data(Common::FSNode(ConfMan.getPath("path")), 4);
	const bool introPlayed = previewIntro(data);
	if (introPlayed && !shouldQuit())
		previewMenu(data);
	CursorMan.showMouse(cursorWasVisible);
	return introPlayed ? Common::Error(Common::kNoError) :
		Common::Error(Common::kUnknownError, "Could not decode Black Dahlia's introductory movie.");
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
