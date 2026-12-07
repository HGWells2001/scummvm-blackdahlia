/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/rune_mesh.h"
#include "blackdahlia/ages.h"
#include "blackdahlia/iavf.h"
#include "blackdahlia/lockbox.h"
#include "blackdahlia/panmouse.h"
#include "blackdahlia/vaultlock.h"
#include "blackdahlia/treasurekeys.h"
#include "blackdahlia/winslowcrate.h"

#include "audio/audiostream.h"
#include "audio/decoders/raw.h"
#include "audio/decoders/wave.h"
#include "audio/mixer.h"
#include "backends/keymapper/hardware-input.h"
#include "base/plugins.h"
#include "common/algorithm.h"
#include "common/config-manager.h"
#include "common/endian.h"
#include "common/events.h"
#include "common/file.h"
#include "common/formats/iff_container.h"
#include "common/formats/ini-file.h"
#include "common/fs.h"
#include "common/hashmap.h"
#include "common/memstream.h"
#include "common/ptr.h"
#include "common/random.h"
#include "common/substream.h"
#include "common/system.h"
#include "common/textconsole.h"
#include "common/tokenizer.h"
#include "engines/advancedDetector.h"
#include "engines/engine.h"
#include "engines/util.h"
#include "graphics/cursorman.h"
#include "graphics/font.h"
#include "graphics/managed_surface.h"
#include "graphics/paletteman.h"
#include "graphics/surface.h"
#include "gui/chooser.h"
#include "gui/message.h"
#include "image/iff.h"
#include "image/pcx.h"
#include "video/smk_decoder.h"

#include <math.h>

namespace BlackDahlia {

static const int kWidth = 640;
static const int kHeight = 480;
static constexpr int kPanoramaWidth = 600;
static constexpr int kPanoramaHeight = 300;
// AGES places scene detail hotspots relative to the standard viewport, even
// when the detail artwork is centered in a larger rectangle.
static const Common::Point kSceneHotspotOrigin((kWidth - kPanoramaWidth) / 2, (kHeight - kPanoramaHeight) / 2);

struct InventoryMovieFrame {
	virtual ~InventoryMovieFrame() = default;
	virtual void draw(const Graphics::Surface &frame, const byte *palette) const = 0;
};
static constexpr uint16 kDefaultHelpText = 400;
static const uint kLightTablePieces = 61;
static const byte kDoorInitial[] = {0, 1, 2, 3, 4, 5, 6, 7, 4, 7, 0, 8, 1, 9, 2, 6};
static constexpr uint kDoorSymbolKinds = 10;
static constexpr uint kTelegramPieces = 22;
static constexpr int kTelegramWidth = 800;
static constexpr int kTelegramHeight = 600;

enum class MainMenuChoice {
	kNewGame,
	kContinue,
	kRestore,
	kOptions,
	kIntroduction,
	kExit
};

struct InventoryTestInput {
	Common::Point position;
	Common::EventType type;
	InventoryTestInput(int x, int y, Common::EventType event = Common::EVENT_LBUTTONUP) : position(x, y), type(event) {}
};

enum class ToolbarChoice {
	kOptions,
	kInventory,
	kMap,
	kNotebook,
	kHelp,
	kRestore,
	kSave,
	kExit,
	kCancel
};
static constexpr uint kToolbarActions = uint(ToolbarChoice::kCancel);
static const char *const kDefaultToolbarKeys[kToolbarActions] = {"o", "i", "w", "n", "", "r", "s", "x"};
static constexpr int kRuneUnsetPitch = -32768;
static constexpr int kRunePitchLimit = 184;
static constexpr int kRuneYawPeriod = 1440;
static constexpr uint kRockPieceCount = 12;

static Common::String toolbarKeySetting(uint index) {
	return Common::String::format("blackdahlia_hotkey_%u", index + 1);
}

struct TelegramPiece {
	Common::Point position;
	byte index;
};

struct AgesPanorama {
	Common::Path script;
	Common::Path media;
	uint16 blockOffset = 0;
	int horizontalOffset = 0;
	uint16 brightness = 100;
	bool initDisplay = true;
	int verticalOffset = -1;
	uint16 entryColumn = 0;
	uint16 entryHeading = 0;
};

struct EncounterAudio {
	Audio::Mixer *mixer;
	Audio::SoundHandle steam;
	Audio::SoundHandle shot;

	~EncounterAudio() {
		mixer->stopHandle(steam);
	}
};

struct SavedGame {
	AgesPanorama panorama;
	AgesFlags flags;
	AgesSceneFlags scenes;
	Common::Array<Common::String> notebook;
	uint16 helpText = kDefaultHelpText;
	Common::Path music;
	Common::Path ambient;
	byte ambientVolume = 100;
	Common::Array<Common::Point> lightTablePieces;
	Common::Array<byte> doorSymbols;
	Common::Array<byte> templeFrames;
	Common::Array<byte> caneFrames;
	Common::Array<TelegramPiece> telegramPieces;
	Common::Point telescopeSetting;
	Common::Point runeAngles{kRuneUnsetPitch, 0};
	Common::Array<Common::Point> runePositions;
	Common::Array<Common::Point> rockPositions;
	Common::Array<int8> runeSlots;
	uint32 suitcaseRemaining = 0;
	uint32 fireRemaining = 0;
	bool suitcaseTiedPhase = false;
};

struct PanoramaHotspot {
	Common::Rect bounds;
	int destination;
	bool previewOnly = false;
	uint16 cursor = 9;
	Common::String label;
};

struct PanoramaLink {
	AgesPanorama view;
	Common::Array<Common::Path> movies;
	uint eventIndex;
};

struct ViewInteractionState {
	struct DelayedEvent {
		uint index;
		uint32 started;
		uint32 delay;
	};
	Common::Array<DelayedEvent> delayedEvents;
	Graphics::ManagedSurface panorama;
	Graphics::ManagedSurface videoOverlay;
	const Graphics::Surface *currentFrame = nullptr;
	int horizontalOffset = 0;
	int verticalOffset = -1;
	Common::HashMap<uint, bool> enabled;
	uint16 brightness = 100;
	Common::String loopName;
	uint16 loopVolume = 100;
	uint16 loopColumn = 0;
	uint16 soundProfile = 0;
	int pendingMenu = -1;
	bool watchWinch = false;
	bool storyEnded = false;
	bool mapRequested = false;
	uint32 winchHoverStart = 0;
	Audio::SoundHandle sound;
};

class PanoramaProjection {
public:
	void prepare(int width, int height, int verticalOffset = -1, uint16 profile = 0);
	int normalizeOffset(int offset) const;
	int sourceX(int x, int offset) const;
	int sourceY(int x, int y) const { return _rows[y * kWidth + x]; }
	int width() const { return _width; }
	int verticalOffset() const { return _verticalOffset; }
	bool wrapsHorizontally() const { return _angularWidth == _width; }
	const Common::Rect &viewport() const { return _viewport; }

private:
	int _width = 0;
	int _height = 0;
	int _verticalOffset = 0;
	int _angularWidth = 0;
	int _firstOffset = 0;
	int _lastOffset = 0;
	Common::Rect _viewport;
	Common::Array<uint16> _columns;
	Common::Array<uint16> _rows;
};

int PanoramaProjection::normalizeOffset(int offset) const {
	if (!wrapsHorizontally())
		return CLIP(offset, _firstOffset, _lastOffset);
	return (offset % _width + _width) % _width;
}

int PanoramaProjection::sourceX(int x, int offset) const {
	if (!wrapsHorizontally())
		return _columns[x] + normalizeOffset(offset);
	return ((_columns[x] + offset) % _width + _width) % _width;
}

void PanoramaProjection::prepare(int width, int height, int verticalOffset, uint16 profile) {
	const int viewWidth = kPanoramaWidth;
	const int viewHeight = MIN(kPanoramaHeight, height);
	const int maxOffset = height - viewHeight;
	const int sourceTop = verticalOffset < 0 ? maxOffset / 2 : CLIP(verticalOffset, 0, maxOffset);
	int angularWidth = width;
	switch (profile) {
	case 28: angularWidth = 3072; break;
	case 24: angularWidth = 2560; break;
	case 428: angularWidth = 2432; break;
	case 424: angularWidth = 2048; break;
	default: break;
	}
	if (width == _width && height == _height && sourceTop == _verticalOffset && angularWidth == _angularWidth)
		return;
	_width = width;
	_height = height;
	_verticalOffset = sourceTop;
	_angularWidth = angularWidth;
	const int left = (kWidth - viewWidth) / 2;
	const int top = (kHeight - viewHeight) / 2;
	_viewport = Common::Rect(left, top, left + viewWidth, top + viewHeight);
	_columns.resize(kWidth);
	_rows.resize(kHeight * kWidth);

	// The Windows renderer uses the script profile at 0x418310 for
	// cropped panoramas and the actual image width at 0x418381 otherwise.
	int focal = 300;
	switch (angularWidth) {
	case 3072: focal = 498; break;
	case 2560: focal = 400; break;
	case 2432: focal = 380; break;
	case 2048: focal = 332; break;
	default: break;
	}
	const double radius = angularWidth / (2.0 * M_PI);
	const int cameraCenterY = (height + 1) / 2;
	for (int x = _viewport.left; x < _viewport.right; ++x) {
		const double rayX = (x - kWidth / 2.0) / focal;
		const double verticalScale = 1.0 / sqrt(1.0 + rayX * rayX);
		_columns[x] = kWidth / 2 + int(round(radius * atan(rayX)));
		for (int y = top; y < _viewport.bottom; ++y) {
			const int sourceY = cameraCenterY + int(round((y - top + sourceTop - cameraCenterY) * verticalScale));
			_rows[y * kWidth + x] = CLIP(sourceY, 0, height - 1);
		}
	}
	_firstOffset = -int(_columns[_viewport.left]);
	_lastOffset = width - 1 - int(_columns[_viewport.right - 1]);
}

class BlackDahliaEngine final : public Engine {
public:
	explicit BlackDahliaEngine(OSystem *system) : Engine(system) {}

	bool hasFeature(EngineFeature feature) const override {
		return feature == kSupportsReturnToLauncher || feature == kSupportsLoadingDuringRuntime ||
		       feature == kSupportsSavingDuringRuntime;
	}

	Common::Error run() override;
	Common::Error loadGameStream(Common::SeekableReadStream *stream) override;
	Common::Error saveGameStream(Common::WriteStream *stream, bool isAutosave) override;
	bool canLoadGameStateCurrently(Common::U32String *msg) override { return _saveAvailable; }
	bool canSaveGameStateCurrently(Common::U32String *msg) override { return _saveAvailable; }

private:
	bool interrupted(bool skipOnMouseRelease = true);
	void present(Video::SmackerDecoder &decoder, const Graphics::Surface &frame, bool update = true);
	void presentPanorama(const Graphics::Surface &frame, int offset, const Common::Array<PanoramaHotspot> *regions = nullptr,
	                     int verticalOffset = -1, uint16 profile = 0);
	MainMenuChoice runMainMenu(Common::FSDirectory &data, const Common::Point *testClick = nullptr);
	int runSaveMenu(Common::FSDirectory &data, Common::String *description = nullptr);
	void showOriginalOptions(Common::FSDirectory &data);
	ToolbarChoice runOriginalToolbar(Common::FSDirectory &data, const Common::Point &position, bool detail = false);
	bool requestDetailInventory(Common::FSDirectory &data, const Common::Event &event);
	void showSceneDetails(Common::FSDirectory &data, const Common::Array<Common::Path> &details);
	bool playSceneMovie(Common::FSDirectory &data, const Common::Path &path, Common::Point *lastOrigin = nullptr,
	                    const Common::String &subtitle = {}, const InventoryMovieFrame *inventoryFrame = nullptr);
	bool playPanoramaSpinMovie(Common::FSDirectory &data);
	bool playTransitionMovies(Common::FSDirectory &data, const Common::Array<Common::Path> &movies);
	bool browsePanoramas(Common::FSDirectory &data, bool verifyOnly);
	bool playIavf(Common::FSDirectory &data, const Common::Path &path, Common::Point *lastOrigin,
	              const Common::String &subtitle, uint subtitleFrame, const InventoryMovieFrame *inventoryFrame,
	              bool skipOnMouseRelease = true);
	void setSubtitleTiming(uint seconds) { _subtitleFrame = MAX(1u, seconds * 15); }
	bool verifyIavfFiles(Common::FSDirectory &data);
	bool verifyAgesFiles(Common::FSDirectory &data);
	bool startGame(Common::FSDirectory &data, bool verifyOnly);
	bool playOpening(Common::FSDirectory &data, AgesPanorama &panorama,
	                 Common::Array<Audio::SoundHandle> &samples);
	bool runScriptChain(Common::FSDirectory &data, Common::String scriptName, Common::String entry,
	                    Common::String previousScript, const Common::Path &section, AgesFlags flags,
	                    AgesSceneFlags sceneFlags, AgesPanorama &panorama, Common::Array<Audio::SoundHandle> &samples,
	                    const Common::Point *testTransferClick = nullptr);
	bool showWorldMap(Common::FSDirectory &data, const Common::String &current, Common::String &selected,
	                  const Common::Point *testClick = nullptr, Common::String *entry = nullptr);
	bool verifyWorldMap(Common::FSDirectory &data);
	bool verifySecondCityMaps(Common::FSDirectory &data);
	bool verifyThirdCityMaps(Common::FSDirectory &data);
	bool verifyC06Walks(Common::FSDirectory &data);
	bool verifyC06Dialogue(Common::FSDirectory &data);
	bool verifyTaskList(Common::FSDirectory &data);
	bool verifyMugBook(Common::FSDirectory &data);
	bool verifyTelephone(Common::FSDirectory &data);
	bool verifySecondChapterEntry(Common::FSDirectory &data);
	bool verifyContinuousFirstChapter(Common::FSDirectory &data, bool throughLibrary = false);
	bool verifySaves(Common::FSDirectory &data);
	bool verifyLibrary(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyContinuousDepot(Common::FSDirectory &data, const AgesPanorama &library);
	bool verifyDepotPhone(Common::FSDirectory &data, bool continuous = false, bool liveReply = false);
	bool verifyHolyCard(Common::FSDirectory &data, bool continuous = false);
	bool inspectInventoryDocument(Common::FSDirectory &data, uint16 item, bool verifyOnly = false);
	uint16 chooseInventoryItem(Common::FSDirectory &data, AgesFlags &flags, const Common::String &target = {},
	                           const Common::Array<InventoryTestInput> *testInput = nullptr);
	bool verifyErnieSatchel(Common::FSDirectory &data, AgesPanorama *departure = nullptr);
	bool verifyPhotoIdentification(Common::FSDirectory &data, AgesPanorama *departure = nullptr);
	bool verifyMeryloComplaint(Common::FSDirectory &data);
	bool verifyPhotoHandoff(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyEncounter(Common::FSDirectory &data);
	bool verifyEncounterApproach(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, bool alternate = false);
	bool verifyEncounterAmmo(Common::FSDirectory &data);
	bool verifyDresserLock(Common::FSDirectory &data, bool takeKey = false);
	bool showDresserLock(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                    const AgesBlock &detail, bool verifyOnly, uint depth);
	bool showMuseumDrawers(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag, bool verifyOnly);
	bool showSealLock(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag, bool verifyOnly);
	bool showSafeDial(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag, bool verifyOnly);
	bool showTurnKey(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag, bool verifyOnly);
	bool verifySchoolDialogue(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr);
	bool visitMovieDialogue(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
	                        const AgesBlock &view, AgesPanorama &next,
	                        const Common::Array<Common::Array<uint16>> &testChoices = {});
	bool verifyC13Dialogue(Common::FSDirectory &data, bool continuous = false);
	bool verifyC15Safe(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifySeal(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr);
	bool verifyCD2C(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyContinuousCD2C(Common::FSDirectory &data, const AgesPanorama &party);
	bool verifyC22C(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyMuseum(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyCassandraBook(Common::FSDirectory &data);
	bool showTowerButtons(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                      uint16 resultFlag, bool verifyOnly);
	bool verifyTower(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool visitDreamMovie(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
	                     const AgesBlock &view, AgesPanorama &next, uint16 testEvent = 0);
	bool verifyCassandraTrance(Common::FSDirectory &data, bool solve = false, const AgesPanorama *arrival = nullptr,
	                           AgesPanorama *departure = nullptr);
	bool verifyPlanetPath(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyDreamPool(Common::FSDirectory &data, const AgesPanorama *prior = nullptr, AgesPanorama *departure = nullptr);
	bool verifyDreamDebrief(Common::FSDirectory &data, const AgesPanorama &arrival);
	bool followDreamExit(Common::FSDirectory &data, const Common::Path &scriptPath, const Common::Path &section,
	                     const AgesScript &script, const AgesBlock &view, AgesPanorama &next);
	bool applySceneAmbient(Common::FSDirectory &data, const Common::Path &section, const AgesEntryAction &action);
	bool verifyC41Museum(Common::FSDirectory &data, AgesPanorama *continuation = nullptr);
	bool showCandlePins(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                    uint16 resultFlag, bool verifyOnly);
	bool verifyC41Candles(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifySecretHall(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool showTempleCylinders(Common::FSDirectory &data, const Common::Path &section, uint face, AgesFlags &flags,
	                         uint16 solvedFlag, bool verifyOnly);
	bool showRockPieces(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag, bool verifyOnly);
	bool showPlanetRings(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                     uint16 resultFlag, bool verifyOnly);
	bool showVaultLock(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                   uint16 resultFlag, bool verifyOnly);
	bool verifyVault(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyWinchChase(Common::FSDirectory &data, int outcome, const AgesPanorama *arrival = nullptr,
	                      AgesPanorama *departure = nullptr);
	bool verifyCryptRoute(Common::FSDirectory &data, bool solveTemple, const AgesPanorama *arrival = nullptr,
	                      AgesPanorama *departure = nullptr);
	bool verifyRuneChamber(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyChurchDialogue(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyAirBase(Common::FSDirectory &data, bool trunkOnly, const AgesPanorama *arrival = nullptr,
	                   AgesPanorama *departure = nullptr);
	bool verifyFirstTrain(Common::FSDirectory &data, bool throughSleepers, const AgesPanorama *arrival = nullptr,
	                      AgesPanorama *departure = nullptr);
	bool verifyBaggageCar(Common::FSDirectory &data, bool afterCabin, const AgesPanorama *arrival = nullptr,
	                       AgesPanorama *departure = nullptr, bool liveReply = false);
	bool verifyBaggageTimer(Common::FSDirectory &data, bool escape, const AgesPanorama *arrival = nullptr,
	                         AgesPanorama *departure = nullptr);
	bool verifyConductorDesk(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyWinslowCabin(Common::FSDirectory &data, bool wrongDoors, const AgesPanorama *arrival = nullptr,
	                       AgesPanorama *departure = nullptr);
	bool followTrainRoute(Common::FSDirectory &data, const uint16 *steps, uint count, AgesPanorama &current);
	bool verifyLosAngelesArrival(Common::FSDirectory &data, bool solveCrate, const AgesPanorama *arrival = nullptr,
	                            AgesPanorama *departure = nullptr);
	bool verifyLosAngelesPhone(Common::FSDirectory &data, uint16 choice = 0);
	bool verifyWarehouse(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyFreightOffice(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyLosAngelesPolice(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyLosAngelesMuseum(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyLosAngelesDeparture(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyLizzieIntroduction(Common::FSDirectory &data, AgesPanorama &arrival);
	bool verifySecondLosAngelesMap(Common::FSDirectory &data);
	bool verifyLosAngelesPass(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr);
	bool verifyLosAngelesHotelDialogue(Common::FSDirectory &data, AgesPanorama *departure = nullptr, bool continuous = false);
	bool verifyStationReturn(Common::FSDirectory &data, const AgesPanorama &aisle, AgesPanorama &reception);
	bool verifyLosAngelesAlley(Common::FSDirectory &data, AgesPanorama *departure = nullptr, bool continuous = false);
	bool verifyFireEscapeReturn(Common::FSDirectory &data, AgesPanorama &current, AgesPanorama &station);
	bool verifyLosAngelesRoom(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr,
	                          AgesPanorama *departure = nullptr);
	bool verifyLosAngelesLockers(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr,
	                             AgesPanorama *departure = nullptr);
	bool verifyLosAngelesMarket(Common::FSDirectory &data, bool continuous = false);
	bool verifyLosAngelesStudio(Common::FSDirectory &data, bool continuous = false);
	bool verifyLosAngelesEvidence(Common::FSDirectory &data, AgesPanorama *departure = nullptr, bool continuous = false);
	bool verifyLosAngelesCane(Common::FSDirectory &data, bool continuous = false);
	bool verifyTelegram(Common::FSDirectory &data, bool continuous = false);
	bool verifyTelescopeDials(Common::FSDirectory &data, bool transfer, const AgesPanorama *arrival = nullptr,
	                          AgesPanorama *departure = nullptr);
	bool verifyHouseFire(Common::FSDirectory &data, bool escape, const AgesPanorama *arrival = nullptr,
	                    AgesPanorama *departure = nullptr);
	bool verifyCuckooClock(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyFinalEncounter(Common::FSDirectory &data, int outcome, bool playAll,
	                          const AgesPanorama *arrival = nullptr);
	bool finishHouseFire(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                     const Common::Path &scriptPath);
	bool showLosAngelesCane(Common::FSDirectory &data, bool verifyOnly);
	bool showTelegram(Common::FSDirectory &data, int test = 0);
	bool overlayObservatoryMap(Common::FSDirectory &data, const Common::Path &section, const Graphics::Surface &map,
	                           const Common::Point &origin, bool verifyOnly);
	bool showTelescopeDials(Common::FSDirectory &data, const Common::Path &section, bool verifyOnly);
	bool showCuckooClock(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                    uint16 resultFlag, bool verifyOnly);
	bool runFinalEncounter(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                       const AgesBlock &window, AgesFlags &flags, AgesSceneFlags &scenes,
	                       int testOutcome = -1, bool playAll = false);
	bool showTelescopeView(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                       uint16 solvedFlag, bool verifyOnly);
	bool visitLosAngelesWindow(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
	                           const AgesBlock &view, AgesPanorama &next, uint16 testEvent = 0);
	bool verifyWinslowCrate(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, bool live = false);
	bool showWinslowCrate(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                      uint16 resultFlag, bool verifyOnly);
	bool verifyTrainAndLosAngelesMaps(Common::FSDirectory &data);
	bool pollBaggageTimer(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                      const AgesBlock &room, ViewInteractionState &state, uint32 now, bool &fired);
	bool showRunePuzzle(Common::FSDirectory &data, AgesFlags &flags, bool verifyOnly, Common::Point *inventoryClick = nullptr);
	bool showTreasureKeys(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                      uint16 resultFlag, bool verifyOnly);
	bool verifyTreasureKeys(Common::FSDirectory &data, int doorCount, const AgesPanorama *arrival = nullptr,
	                        AgesPanorama *departure = nullptr);
	bool showTreasureWinch(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                       uint16 firstFlag, bool verifyOnly);
	bool showTreasureGear(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                      uint16 resultFlag, bool verifyOnly);
	bool showDoorSymbols(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                     uint16 resultFlag, bool verifyOnly);
	bool showAntechamberBars(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                         uint16 resultFlag, bool verifyOnly = false);
	bool showPipeValves(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                    uint16 resultFlag, bool verifyOnly = false);
	bool showWindowShutter(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
	                       uint16 window, uint16 resultFlag, bool verifyOnly);
	bool verifySantiniShutters(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr);
	bool verifyGraveyardTunnels(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifySantiniRoute(Common::FSDirectory &data, AgesPanorama &departure);
	bool verifyGraveyardAntechamber(Common::FSDirectory &data, const AgesPanorama &arrival, AgesPanorama &departure);
	bool verifyGraveyardGrate(Common::FSDirectory &data, const AgesPanorama &arrival, AgesPanorama &departure);
	bool verifyCassandraSecondDream(Common::FSDirectory &data, const AgesPanorama &museum, AgesPanorama &departure);
	bool verifyGraveyardFan(Common::FSDirectory &data);
	bool verifyGraveyardLevers(Common::FSDirectory &data);
	bool runExtendedDiagnostics(Common::FSDirectory &data, int bootMode, Common::Error &result);
	bool verifyC29Sullivan(Common::FSDirectory &data, AgesPanorama *departure = nullptr);
	bool verifyC31Casefile(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyDelayedViewEvents(Common::FSDirectory &data);
	bool verifyC21Visit(Common::FSDirectory &data, bool revisit, const AgesPanorama *arrival = nullptr,
	                    AgesPanorama *departure = nullptr);
	bool verifyC15Transfer(Common::FSDirectory &data, bool revisit, const AgesPanorama *arrival = nullptr);
	bool verifyC18Cart(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyC19Vase(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr, AgesPanorama *departure = nullptr);
	bool verifyC19Armoire(Common::FSDirectory &data, const AgesPanorama *arrival = nullptr);
	bool verifyC17Phone(Common::FSDirectory &data, AgesPanorama *departure = nullptr);
	bool verifyContinuousC19(Common::FSDirectory &data, const AgesPanorama &c13a);
	bool verifyContinuousSecondCityEnd(Common::FSDirectory &data, const AgesPanorama &c19a);
	bool visitEncounter(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
	                    const AgesBlock &view, AgesPanorama &next, int testShot = 0, const Common::Point *testClick = nullptr);
	bool moveEncounter(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
	                   AgesEntryResult result, AgesFlags &flags, AgesSceneFlags &scenes, AgesPanorama &next,
	                   EncounterAudio &sound, const Graphics::Surface *source = nullptr);
	bool applyEncounterAction(Common::FSDirectory &data, const Common::Path &section, const AgesEntryAction &action,
	                          EncounterAudio &sound);
	bool showSatchel(Common::FSDirectory &data, const Common::Path &section, uint16 photoFlag,
	                 AgesFlags &flags, bool verifyOnly);
	bool verifyLightTable(Common::FSDirectory &data);
	bool consumeLoadedGame(Common::FSDirectory &data, AgesPanorama &panorama);
	bool playStory(Common::FSDirectory &data, const AgesPanorama &panorama, int bootMode);
	void resetStory();
	bool loadCompass(Common::FSDirectory &data);
	void drawCompass(int offset, int width);
	bool applyLightingAction(Common::FSDirectory &data, const Common::Path &section, const AgesEntryAction &action);
	void startMusicFade(uint16 delay, uint16 duration);
	void updateSceneMusic();
	bool previewScene(Common::FSDirectory &data, int bootMode, const AgesPanorama *panorama = nullptr);
	bool previewView(Common::FSDirectory &data, int bootMode, const AgesPanorama *panorama,
	                 Common::Array<AgesPanorama> &history, AgesPanorama &next);
	bool verifyNavigation(Common::FSDirectory &data);
	bool verifyOfficeLight(Common::FSDirectory &data);
	bool verifyOfficeWalk(Common::FSDirectory &data);
	bool verifyOfficeDetails(Common::FSDirectory &data);
	bool verifyNotebook(Common::FSDirectory &data);
	void showNotebook(Common::FSDirectory &data);
	void playInventoryRejection(Common::FSDirectory &data);
	void showOriginalTextWindow(Common::FSDirectory &data, const Common::String &title, const Common::String &body,
	                            int width, uint16 textId);
	void showOriginalHelp(Common::FSDirectory &data);
	bool showPagedDocument(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                       const AgesBlock &document, bool verifyOnly, uint depth = 0,
	                       const Common::Point *retainedFrame = nullptr, AgesEntryResult *transfer = nullptr,
	                       uint16 testMenuChoice = 0, const Common::Array<uint16> &testEvents = {});
	bool showScriptDetail(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                      const AgesBlock &detail, const Common::Point *testClick, uint depth = 0, int testEvent = -1);
	bool showTaskList(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag);
	bool showLightTable(Common::FSDirectory &data, const Common::Path &section, bool red, bool verifyOnly);
	bool showTextPrompt(Common::FSDirectory &data, const Common::String &label, uint16 style,
	                    Common::String &reply, const char *testReply = nullptr);
	bool showTelephone(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                   const AgesBlock &phone, const char *testDial = nullptr, const char *testReply = nullptr);
	bool visitDepotPhone(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                    const AgesBlock &view, const AgesPanorama &current, AgesPanorama &next,
	                    const char *testDial = nullptr, const char *testReply = nullptr);
	bool pollTransferHotspots(Common::FSDirectory &data, const AgesScript &script, const AgesBlock &view,
	                           const Common::Point &origin, AgesFlags &flags, AgesSceneFlags &scenes,
	                           AgesEntryResult &result, const Common::Point *testClick);
	bool showTransferView(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                      const AgesBlock &view, AgesFlags &flags, AgesSceneFlags &scenes, AgesEntryResult &result,
	                      const Common::Point *testClick);
	bool enterOfficeView(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                     const AgesBlock &view, ViewInteractionState &state, bool &initDisplay);
	bool walkScriptView(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                const AgesBlock &view, const PanoramaLink &link, ViewInteractionState &state, AgesPanorama &next,
	                    const Graphics::Surface *frame = nullptr);
	uint16 chooseDialogue(Common::FSDirectory &data, const Common::Array<AgesMenuChoice> &choices,
	                      uint16 style, uint16 testChoice = 0);
	bool runViewCalls(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                  const AgesBlock &view, uint index, ViewInteractionState &state, const Common::Array<uint16> &testChoices = {},
	                  bool testDetail = false, const Common::Path &scriptPath = {}, AgesPanorama *nextView = nullptr,
	                  uint16 itemFlag = 0, const char *testReply = nullptr);
	bool showInventory(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                   const AgesBlock &view, ViewInteractionState &state, const Common::Path &scriptPath, AgesPanorama &next);
	bool runDelayedViewEvents(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                          const AgesBlock &view, ViewInteractionState &state, uint32 now, bool &fired);
	void fadePaletteToBlack(int steps);
	bool supportsViewHotspot(const AgesScript &script, const AgesBlock &view, uint index) const;
	void registerViewHotspot(const AgesScript &script, const AgesBlock &view, uint index, ViewInteractionState &state,
	                         bool encounter = false) const;
	bool pollWinchWatch(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                    const AgesBlock &view, ViewInteractionState &state, const Common::Point &source, uint32 now);
	bool applyViewEvent(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
	                    const AgesBlock &view, uint index, ViewInteractionState &state,
	                    const Common::Point *testClick = nullptr, bool delayElapsed = false, const char *signal = nullptr);
	AgesFlags _flags;
	AgesSceneFlags _sceneFlags;
	Common::Array<Common::String> _notebook;
	uint16 _helpText = kDefaultHelpText;
	uint _subtitleFrame = 1;
	Common::Array<Common::Point> _lightTablePieces;
	Common::Array<byte> _doorSymbols;
	Common::Array<byte> _templeFrames;
	Common::Array<byte> _caneFrames;
	Common::Array<TelegramPiece> _telegramPieces;
	Common::Array<byte> _menuResume;
	Common::Point _telescopeSetting;
	Common::Point _runeAngles{kRuneUnsetPitch, 0};
	Common::Array<Common::Point> _runePositions;
	Common::Array<Common::Point> _rockPositions;
	Common::Array<int8> _runeSlots;
	uint32 _suitcaseStarted = 0;
	uint32 _suitcaseDelay = 0;
	uint32 _fireStarted = 0;
	uint32 _fireDelay = 0;
	uint8 _freightFileSelections = 0;
	bool _suitcaseTiedPhase = false;
	AgesPanorama _savePanorama;
	Common::ScopedPtr<SavedGame> _loadedGame;
	bool _playingStory = false;
	Common::HardwareInput _toolbarKeys[kToolbarActions];
	bool _saveAvailable = false;
	Video::SmackerDecoder _sceneMusic;
	Common::Path _sceneMusicPath;
	uint32 _sceneMusicFadeStart = 0;
	uint32 _sceneMusicFadeDelay = 0;
	uint32 _sceneMusicFadeDuration = 0;
	byte _sceneMusicFadeVolume = 0;
	bool _sceneMusicFading = false;
	Audio::SoundHandle _sceneAmbient;
	Audio::SoundHandle _inventoryRejection;
	Common::Path _sceneAmbientPath;
	byte _sceneAmbientVolume = 100;
	PanoramaProjection _projection;
	Common::Array<byte> _panoramaPixels;
	Common::Array<byte> _lightingTable;
	Common::Array<Graphics::ManagedSurface> _flashlightFrames;
	uint _lightFrameMillis = 65;
	Graphics::ManagedSurface _compass;
	Graphics::Palette _compassPalette;
	Graphics::Palette _compassScenePalette;
	byte _compassRemap[256] = {};
	int _compassColumn = 0;
	int _compassHeading = 0;
};

bool BlackDahliaEngine::interrupted(bool skipOnMouseRelease) {
	updateSceneMusic();
	Common::Event event;
	while (_eventMan->pollEvent(event)) {
		if (skipOnMouseRelease && event.type == Common::EVENT_LBUTTONUP)
			return true;
		if (event.type == Common::EVENT_KEYDOWN &&
		    (event.kbd.keycode == Common::KEYCODE_ESCAPE || event.kbd.keycode == Common::KEYCODE_SPACE))
			return true;
	}
	return shouldQuit();
}

void BlackDahliaEngine::present(Video::SmackerDecoder &decoder, const Graphics::Surface &frame, bool update) {
	if (decoder.hasDirtyPalette())
		_system->getPaletteManager()->setPalette(decoder.getPalette(), 0, 256);
	const int x = MAX(0, (kWidth - frame.w) / 2);
	const int y = MAX(0, (kHeight - frame.h) / 2);
	_system->copyRectToScreen(frame.getPixels(), frame.pitch, x, y, MIN<int>(frame.w, kWidth), MIN<int>(frame.h, kHeight));
	if (update)
		_system->updateScreen();
}

static bool usableHotspot(const Common::Rect &region, int width) {
	return region.left < width && region.width() <= width;
}

static const PanoramaHotspot *hotspotAt(const Common::Array<PanoramaHotspot> &regions, const Common::Point &position,
                                       const PanoramaProjection &projection, int offset, bool includePreview,
                                       const Common::HashMap<uint, bool> *enabled, bool labelsOnly = false) {
	if (!projection.viewport().contains(position))
		return nullptr;
	const int width = projection.width();
	const int x = projection.sourceX(position.x, offset);
	const int y = projection.sourceY(position.x, position.y);
	const PanoramaHotspot *hit = nullptr;
	for (const auto &region : regions) {
		if ((region.previewOnly && !includePreview) || !usableHotspot(region.bounds, width) ||
		    (labelsOnly && region.label.empty()) ||
		    (enabled && !enabled->getValOrDefault(region.destination, labelsOnly)))
			continue;
		if (!region.bounds.contains(x, y) &&
		    (!projection.wrapsHorizontally() || !region.bounds.contains(x + width, y)))
			continue;
		if (hit && hit->destination != region.destination)
			return nullptr;
		hit = &region;
	}
	return hit;
}

static int hotspotDestination(const Common::Array<PanoramaHotspot> &regions, const Common::Point &position,
                              const PanoramaProjection &projection, int offset, bool includePreview = false,
                              const Common::HashMap<uint, bool> *enabled = nullptr, uint16 *cursor = nullptr) {
	const auto *hit = hotspotAt(regions, position, projection, offset, includePreview, enabled);
	if (!hit)
		return -1;
	if (cursor)
		*cursor = hit->cursor;
	return hit->destination;
}

void BlackDahliaEngine::presentPanorama(const Graphics::Surface &frame, int offset, const Common::Array<PanoramaHotspot> *regions,
                                       int verticalOffset, uint16 profile) {
	_projection.prepare(frame.w, frame.h, verticalOffset, profile);
	offset = _projection.normalizeOffset(offset);
	const Common::Rect &viewport = _projection.viewport();
	_panoramaPixels.resize(kWidth * kHeight);
	memset(_panoramaPixels.data(), 0, _panoramaPixels.size());
	int columns[kWidth];
	for (int x = viewport.left; x < viewport.right; ++x)
		columns[x] = _projection.sourceX(x, offset);
	for (int y = viewport.top; y < viewport.bottom; ++y) {
		byte *row = _panoramaPixels.data() + y * kWidth;
		for (int x = viewport.left; x < viewport.right; ++x)
			row[x] = *static_cast<const byte *>(frame.getBasePtr(columns[x], _projection.sourceY(x, y)));
	}
	if (!_lightingTable.empty() && !_flashlightFrames.empty()) {
		const auto &mask = _flashlightFrames[(_system->getMillis() / _lightFrameMillis) % _flashlightFrames.size()];
		const auto pointer = _eventMan->getMousePos();
		const Common::Point origin(pointer.x - mask.w / 2, pointer.y - mask.h / 2);
		const Common::Rect beam(origin.x, origin.y, origin.x + mask.w, origin.y + mask.h);
		for (int y = viewport.top; y < viewport.bottom; ++y) {
			byte *row = _panoramaPixels.data() + y * kWidth;
			for (int x = viewport.left; x < viewport.right; ++x) {
				const byte light = beam.contains(x, y) ?
					*static_cast<const byte *>(mask.getBasePtr(x - origin.x, y - origin.y)) : 31;
				row[x] = _lightingTable[light * 256 + row[x]];
			}
		}
	}
	if (!_compass.empty())
		drawCompass(offset, frame.w);
	if (regions && !regions->empty()) {
		byte palette[256 * 3];
		_system->getPaletteManager()->grabPalette(palette, 0, 256);
		uint brightest = 0;
		int brightness = -1;
		for (uint i = 0; i < 256; ++i) {
			const int value = palette[3 * i] + palette[3 * i + 1] + palette[3 * i + 2];
			if (value > brightness) {
				brightest = i;
				brightness = value;
			}
		}
		for (const auto &region : *regions) {
			if (!usableHotspot(region.bounds, frame.w))
				continue;
			const auto insideColumn = [&](int x) {
				if (!_projection.wrapsHorizontally())
					return columns[x] >= region.bounds.left && columns[x] < region.bounds.right;
				const int distance = (columns[x] - region.bounds.left + frame.w) % frame.w;
				return distance < region.bounds.width();
			};
			for (int x = viewport.left; x < viewport.right; ++x) {
				if (!insideColumn(x))
					continue;
				const bool side = x == viewport.left || x == viewport.right - 1 || !insideColumn(x - 1) || !insideColumn(x + 1);
				int first = viewport.top;
				while (first < viewport.bottom && _projection.sourceY(x, first) < region.bounds.top)
					++first;
				int end = first;
				while (end < viewport.bottom && _projection.sourceY(x, end) < region.bounds.bottom)
					++end;
				for (int y = first; y < end; ++y) {
					if (side || y == first || y == end - 1)
						_panoramaPixels[y * kWidth + x] = brightest;
				}
			}
		}
	}
	_system->copyRectToScreen(_panoramaPixels.data(), kWidth, 0, 0, kWidth, kHeight);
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

static Common::Array<Common::String> listSceneResources(const AgesScript &script, const char *suffix) {
	Common::Array<Common::String> names;
	for (auto resource : script.resources) {
		resource.toLowercase();
		if (isLocalName(resource, suffix) && Common::find(names.begin(), names.end(), resource) == names.end())
			names.push_back(resource);
	}
	return names;
}

static Common::Array<Common::Path> listDiscSections(Common::FSDirectory &data) {
	Common::ArchiveMemberList members;
	data.listMembers(members);
	Common::Array<Common::Path> sections;
	for (const auto &member : members) {
		const Common::Path path = member->getPathInArchive();
		const Common::Path section = path.getParent();
		if (!section.empty() && section.getParent().empty() && path.baseName().equalsIgnoreCase("_DISKID.ID"))
			sections.push_back(section);
	}
	return sections;
}

static int readScriptGeography(Common::FSDirectory &data, const Common::String &name) {
	Common::File definitions;
	if (!definitions.open(Common::Path("BDAHLIA/SCRIPT/DISKGEOG.DEF"), data))
		return 0;
	while (!definitions.eos() && !definitions.err()) {
		Common::StringTokenizer tokens(definitions.readLine());
		const Common::String code = tokens.nextToken();
		if (code.empty() || code[0] == '#' || !tokens.nextToken().equalsIgnoreCase(name))
			continue;
		int geography = 0;
		for (char digit : code) {
			if (digit < '0' || digit > '9' || geography > 999)
				return 0;
			geography = geography * 10 + digit - '0';
		}
		return geography;
	}
	return 0;
}

static Common::Path readDiscSection(Common::FSDirectory &data, int index) {
	Common::File config;
	Common::INIFile layout;
	Common::String folder;
	if (index <= 0 || !config.open(Common::Path("BDAHLIA/BD.INI"), data) || !layout.loadFromStream(config) ||
	    !layout.getKey(Common::String::format("path%d", index), "DRIVES", folder))
		return {};
	while (folder.hasSuffix("\\") || folder.hasSuffix("/"))
		folder.deleteLastChar();
	if (folder == "." || folder == ".." || !isLocalName(folder, ""))
		return {};
	const Common::Path section(folder);
	return data.hasFile(section.appendComponent("_DISKID.ID")) ? section : Common::Path();
}

static Common::Path findSceneFile(Common::FSDirectory &data, const Common::Path &section,
                                 const Common::String &name, bool movie) {
	const Common::Path original = section.appendComponent(name);
	if (data.hasFile(original))
		return original;
	if (movie) {
		// Some editions use native IAVF .TSH files and others use Smacker .SSK aliases.
		const Common::Path alias = section.appendComponent(name.substr(0, name.size() - 4) + ".ssk");
		if (data.hasFile(alias))
			return alias;
	}
	return Common::Path();
}

static Common::Path resolveDiscFile(Common::FSDirectory &data, const Common::Path &section,
                                    const Common::Array<Common::Path> &sections,
                                    const Common::String &name, bool hasSmackerAlias) {
	const auto local = findSceneFile(data, section, name, hasSmackerAlias);
	if (!local.empty())
		return local;

	Common::Path match;
	for (const auto &other : sections) {
		const auto candidate = findSceneFile(data, other, name, hasSmackerAlias);
		if (candidate.empty())
			continue;
		if (!match.empty())
			return Common::Path();
		match = candidate;
	}
	if (!match.empty())
		debug(2, "Black Dahlia: %s resolved on %s", name.c_str(), match.toString().c_str());
	return match;
}

static Common::Array<Common::Path> resolveSceneResources(Common::FSDirectory &data, const Common::Path &section,
                                                        const Common::Array<Common::Path> &sections,
                                                        const AgesScript &script, bool movies) {
	Common::Array<Common::Path> paths;
	for (const auto &name : listSceneResources(script, movies ? ".tsh" : ".pcx")) {
		const auto match = resolveDiscFile(data, section, sections, name, movies);
		if (!match.empty())
			paths.push_back(match);
	}
	return paths;
}

static Common::SeekableReadStream *alignConvertedSmackerFrame(Common::SeekableReadStream &file) {
	// Some SSK conversions store a first frame whose byte count includes the low
	// size bits. ScummVM's decoder expects a four-byte aligned payload.
	file.seek(12);
	const uint32 frames = file.readUint32LE();
	file.seek(20);
	const uint32 flags = file.readUint32LE();
	file.seek(52);
	const uint32 trees = file.readUint32LE();
	if (!frames || frames > 10000 || (flags & 1) || file.size() > 32 * 1024 * 1024)
		return nullptr;
	file.seek(104);
	const uint32 first = file.readUint32LE();
	const uint32 remainder = first & 3;
	if (!remainder)
		return nullptr;
	const uint64 firstEnd = 104 + 5ULL * frames + trees + first;
	uint64 end = firstEnd;
	for (uint32 i = 1; i < frames; ++i)
		end += file.readUint32LE() & ~3U;
	if (file.err() || end != uint64(file.size()) || firstEnd >= end)
		return nullptr;

	const uint32 padding = 4 - remainder;
	byte *buffer = static_cast<byte *>(malloc(end + padding));
	if (!buffer)
		return nullptr;
	file.seek(0);
	if (file.read(buffer, firstEnd) != firstEnd || file.read(buffer + firstEnd + padding, end - firstEnd) != end - firstEnd) {
		free(buffer);
		return nullptr;
	}
	memset(buffer + firstEnd, 0, padding);
	WRITE_LE_UINT32(buffer + 104, first + padding);
	return new Common::MemoryReadStream(buffer, end + padding, DisposeAfterUse::YES);
}

static bool openSmacker(Common::FSDirectory &data, const Common::Path &path, Video::SmackerDecoder &decoder,
                        bool *hasRingFrame = nullptr) {
	Common::File *clip = new Common::File();
	if (!clip->open(path, data) || clip->size() < 104) {
		delete clip;
		return false;
	}
	const uint32 magic = clip->readUint32BE();
	if (magic != MKTAG('S', 'M', 'K', '2') && magic != MKTAG('S', 'M', 'K', '4')) {
		delete clip;
		return false;
	}
	if (hasRingFrame) {
		clip->seek(20);
		*hasRingFrame = (clip->readUint32LE() & 1) != 0;
	}
	if (path.baseName().hasSuffixIgnoreCase(".ssk")) {
		if (auto *aligned = alignConvertedSmackerFrame(*clip)) {
			delete clip;
			return decoder.loadStream(aligned);
		}
	}
	clip->seek(0);
	return decoder.loadStream(clip);
}

static bool loadAgesScript(Common::FSDirectory &data, const Common::Path &path, AgesScript &script) {
	Common::File file;
	return file.open(path, data) && script.load(file);
}

static bool isPanoramaFile(Common::File &file, bool stillImage) {
	byte header[12];
	if (file.read(header, sizeof(header)) != sizeof(header))
		return false;
	if (stillImage) {
		const int width = READ_LE_UINT16(header + 8) - READ_LE_UINT16(header + 4) + 1;
		const int height = READ_LE_UINT16(header + 10) - READ_LE_UINT16(header + 6) + 1;
		return header[0] == 0x0a && header[3] == 8 && width >= 2 * kWidth && width <= 4096 && height == 512;
	}
	const uint32 magic = READ_BE_UINT32(header);
	const uint32 width = READ_LE_UINT32(header + 4);
	return (magic == MKTAG('S', 'M', 'K', '2') || magic == MKTAG('S', 'M', 'K', '4')) &&
	       width >= 2 * kWidth && width <= 4096 && READ_LE_UINT32(header + 8) == 512;
}

static Common::Array<AgesPanorama> listPanoramas(Common::FSDirectory &data) {
	const Common::Path scriptFolder("BDAHLIA/SCRIPT/");
	Common::ArchiveMemberList members;
	data.listMembers(members);
	Common::HashMap<Common::String, Common::Array<Common::Path> > panoramicMedia;
	Common::Array<Common::Path> scripts;
	for (const auto &member : members) {
		const Common::Path path = member->getPathInArchive();
		const Common::Path section = path.getParent();
		Common::String name = path.baseName();
		name.toLowercase();
		if (section.equalsIgnoreCase(scriptFolder) && isLocalName(name, ".aex")) {
			scripts.push_back(path);
		} else if ((isLocalName(name, ".smk") || isLocalName(name, ".pcx")) && !section.empty() && section.getParent().empty() &&
		           data.hasFile(section.appendComponent("_DISKID.ID"))) {
			Common::File file;
			if (file.open(path, data) && isPanoramaFile(file, name.hasSuffix(".pcx")))
				panoramicMedia[name].push_back(path);
		}
	}

	Common::Array<AgesPanorama> result;
	for (const auto &path : scripts) {
		AgesScript script;
		if (!loadAgesScript(data, path, script))
			continue;
		auto names = listSceneResources(script, ".smk");
		for (const auto &block : script.blocks) {
			Common::String name = block.media;
			name.toLowercase();
			if (isLocalName(name, ".pcx") && Common::find(names.begin(), names.end(), name) == names.end())
				names.push_back(name);
		}
		for (const auto &name : names) {
			const auto variants = panoramicMedia.find(name);
			if (variants != panoramicMedia.end()) {
				for (const auto &media : variants->_value)
					result.push_back({path, media});
			}
		}
	}
	Common::sort(result.begin(), result.end(), [](const AgesPanorama &a, const AgesPanorama &b) {
		if (a.script != b.script)
			return a.script.toString() < b.script.toString();
		return a.media.toString() < b.media.toString();
	});
	return result;
}

static int chooseSceneResource(const char *title, const Common::Array<Common::String> &names) {
	Common::U32StringArray labels;
	for (const auto &name : names)
		labels.push_back(Common::U32String(name));
	GUI::ChooserDialog chooser{Common::U32String(title)};
	chooser.setList(labels);
	const int selected = chooser.runModal();
	return selected >= 0 && static_cast<uint>(selected) < names.size() ? selected : -1;
}

static int chooseSceneFile(const char *title, const Common::Array<Common::Path> &paths) {
	Common::Array<Common::String> names;
	for (const auto &path : paths)
		names.push_back(path.toString());
	return chooseSceneResource(title, names);
}

static bool loadSceneImage(Common::SeekableReadStream &file, Image::PCXDecoder &decoder, bool panorama = false, int panoramaHeight = 512) {
	byte header[128];
	if (file.size() < 128 + 769 || file.read(header, sizeof(header)) != sizeof(header))
		return false;

	const int width = READ_LE_UINT16(header + 8) - READ_LE_UINT16(header + 4) + 1;
	const int height = READ_LE_UINT16(header + 10) - READ_LE_UINT16(header + 6) + 1;
	const uint16 rowWidth = READ_LE_UINT16(header + 66);
	const int maxWidth = panorama ? 4096 : kWidth;
	const int maxHeight = panorama ? panoramaHeight : kHeight;
	if (header[0] != 0x0a || header[1] != 5 || header[2] > 1 || header[3] != 8 || header[65] != 1 ||
	    width <= 0 || width > maxWidth || height <= 0 || height > maxHeight ||
	    rowWidth < width || rowWidth > maxWidth || !file.seek(-769, SEEK_END) || file.readByte() != 0x0c ||
	    !file.seek(0) || !decoder.loadStream(file))
		return false;
	return true;
}

static bool loadSceneImage(Common::FSDirectory &data, const Common::Path &path, Image::PCXDecoder &decoder, bool panorama = false, int panoramaHeight = 512) {
	Common::File file;
	if (!file.open(path, data) || !loadSceneImage(file, decoder, panorama, panoramaHeight))
		return false;
	const auto *surface = decoder.getSurface();
	debug(1, "Black Dahlia: loaded %s %s (%d x %d)", panorama ? "panorama" : "detail", path.baseName().c_str(), surface->w, surface->h);
	return true;
}

static Common::SeekableReadStream *openPuzzleMember(Common::FSDirectory &data, const Common::Path &path,
                                                   const Common::String &member) {
	Common::ScopedPtr<Common::SeekableReadStream> stream(data.createReadStreamForMember(path));
	if (!stream || stream->size() < 10 || stream->size() > 0xffffffff)
		return nullptr;
	const uint count = stream->readUint16LE();
	const uint32 directory = stream->readUint32LE();
	const uint32 size = stream->size();
	if (!count || directory < 10 || directory > size || size - directory != count * 20 || !stream->seek(directory))
		return nullptr;

	uint32 previous = 9;
	uint32 start = 0;
	uint32 end = directory;
	for (uint i = 0; i < count; ++i) {
		const uint32 offset = stream->readUint32LE();
		char name[9] = {};
		char extension[5] = {};
		if (offset <= previous || offset >= directory ||
		    stream->read(name, 8) != 8 || stream->read(extension, 4) != 4 || !stream->skip(4))
			return nullptr;
		if (previous == start)
			end = offset;
		if ((Common::String(name) + "." + extension).equalsIgnoreCase(member)) {
			if (start)
				return nullptr;
			start = offset;
		}
		previous = offset;
	}
	return start ? new Common::SeekableSubReadStream(stream.release(), start, end, DisposeAfterUse::YES) : nullptr;
}

void BlackDahliaEngine::showSceneDetails(Common::FSDirectory &data, const Common::Array<Common::Path> &details) {
	const int selected = chooseSceneFile("Dettagli della scena", details);
	if (selected < 0 || shouldQuit())
		return;

	Image::PCXDecoder decoder;
	if (!loadSceneImage(data, details[selected], decoder)) {
		GUI::MessageDialog error("Impossibile aprire il dettaglio selezionato.");
		error.runModal();
		return;
	}
	const Graphics::Surface &image = *decoder.getSurface();
	_system->getPaletteManager()->setPalette(decoder.getPalette());
	_system->fillScreen(0);
	_system->copyRectToScreen(image.getPixels(), image.pitch, (kWidth - image.w) / 2,
	                          (kHeight - image.h) / 2, image.w, image.h);
	_system->updateScreen();
	while (!interrupted()) {
		_system->updateScreen();
		_system->delayMillis(10);
	}
}

static bool loadFirstSceneScript(Common::FSDirectory &data, Common::Path &path, AgesScript &sceneScript,
                                 Common::String &viewFile, AgesFlags &flags) {
	AgesScript bootScript;
	AgesFlags startupFlags;
	Common::String target;
	Common::String entry;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/BD.AEX"), bootScript) ||
	    !bootScript.executeStartup(startupFlags, target, entry) || !isLocalName(target, ".aex"))
		return false;

	path = Common::Path("BDAHLIA/SCRIPT").appendComponent(target);
	if (!loadAgesScript(data, path, sceneScript))
		return false;
	const AgesBlock *view = sceneScript.getInitialView(entry);
	if (!view || (!isLocalName(view->media, ".smk") && !isLocalName(view->media, ".pcx")))
		return false;
	viewFile = view->media;
	flags = Common::move(startupFlags);
	debug(1, "Black Dahlia: AGES startup target %s/%s -> %s (%s)",
	      target.c_str(), entry.c_str(), view->name.c_str(), viewFile.c_str());
	return true;
}

static bool verifyAgesConditions(const AgesScript &scene, const AgesFlags &flags) {
	// Exercise the original opening condition and the nested dialogue choice
	// in C01A. These offsets identify records in the detected edition.
	uint checked = 0;
	for (const auto &block : scene.blocks) {
		for (const auto &event : block.events) {
			for (const auto &instruction : event.instructions) {
				AgesSceneFlags sceneFlags;
				bool value = false;
				switch (instruction.offset) {
				case 0x8e4:
					if (scene.evaluateCondition(event, instruction, flags, value) ||
					    !scene.evaluateCondition(event, instruction, flags, value, &sceneFlags) || !value)
						return false;
					sceneFlags["BS101A"] = true;
					if (!scene.evaluateCondition(event, instruction, flags, value, &sceneFlags) || value)
						return false;
					break;
				case 0x9e4:
					if (!scene.evaluateCondition(event, instruction, flags, value, &sceneFlags) || value)
						return false;
					for (const char *name : {"bs101ia", "bs101c1a", "bs101c1b", "bs101ic2", "dw106ib", "bs101id"})
						sceneFlags[name] = true;
					if (!scene.evaluateCondition(event, instruction, flags, value, &sceneFlags) || !value)
						return false;
					break;
				case 0xa45:
					for (uint state = 0; state < 8; ++state) {
						const bool left = (state & 1) != 0;
						const bool right = (state & 2) != 0;
						const bool other = (state & 4) != 0;
						sceneFlags["bs101c1a"] = left;
						sceneFlags["bs101c1b"] = right;
						sceneFlags["bs101ic2"] = other;
						if (!scene.evaluateCondition(event, instruction, flags, value, &sceneFlags) ||
						    value != (!(left || right) || !other))
							return false;
					}
					break;
				default:
					continue;
				}
				++checked;
			}
		}
	}
	return checked == 3;
}

static bool verifyAgesMenu(const AgesScript &scene, AgesFlags flags) {
	const auto *view = scene.getInitialView("start");
	if (!view || view->events.size() <= 2)
		return false;
	AgesSceneFlags scenes;
	AgesEntryResult result;
	AgesCall call;
	if (!scene.executeViewEvent(*view, 2, flags, scenes, result, &call) ||
	    call.kind != AgesCall::kMenu || call.instruction != 0xb09 || call.target != 1 || !result.actions.empty())
		return false;
	Common::Array<AgesMenuChoice> choices;
	if (!scene.getMenuChoices(*view, call.target, flags, scenes, choices) ||
	    view->events[call.target].menuStyle != 1 || choices.size() != 2 ||
	    choices[0].offset != 0xa19 || choices[1].offset != 0xa45)
		return false;
	if (!scene.executeMenuChoice(*view, call.target, choices[0].offset, flags, scenes, result) ||
	    result.actions.size() != 2 || result.actions[0].kind != AgesEntryAction::kSetSubtitle ||
	    result.actions[1].kind != AgesEntryAction::kPlayMovie || !scenes.getValOrDefault("bs101ia"))
		return false;
	if (scene.executeMenuChoice(*view, call.target, choices[0].offset, flags, scenes, result) ||
	    !scene.resumeCall(*view, call, flags, scenes, result) || !result.actions.empty())
		return false;
	scenes["bs101c1a"] = scenes["bs101ic2"] = scenes["dw106ib"] = true;
	if (!scene.getMenuChoices(*view, call.target, flags, scenes, choices) ||
	    choices.size() != 1 || choices[0].offset != 0xab3 ||
	    !scene.executeMenuChoice(*view, call.target, choices[0].offset, flags, scenes, result) ||
	    result.actions.size() != 1 || result.actions[0].kind != AgesEntryAction::kPlayMovie ||
	    !scenes.getValOrDefault("bs101id") || !flags.getValOrDefault(105))
		return false;
	return scene.getMenuChoices(*view, call.target, flags, scenes, choices) && choices.empty() &&
	       scene.resumeCall(*view, call, flags, scenes, result) && result.actions.size() == 1 &&
	       result.actions[0].kind == AgesEntryAction::kSetInteraction && result.actions[0].first == 2 &&
	       result.actions[0].second == 0;
}

static bool verifyAgesEntry(Common::FSDirectory &data, const AgesScript &scene, const AgesFlags &startupFlags) {
	AgesFlags flags = startupFlags;
	AgesSceneFlags sceneFlags;
	AgesEntryResult opening;
	using Action = AgesEntryAction;
	if (!scene.executeEntry("start", "bd", flags, sceneFlags, opening) ||
	    !opening.script.equalsIgnoreCase("c02a.aex") || !opening.entry.empty() || opening.view ||
	    !flags.getValOrDefault(101, false) || !flags.getValOrDefault(107, false) ||
	    !sceneFlags.getValOrDefault("bdintro", false) || !sceneFlags.getValOrDefault("bs101a", false))
		return false;
	const auto &actions = opening.actions;
	if (actions.size() != 4 ||
	    actions[0].kind != Action::kPlayMovie || !actions[0].media.equalsIgnoreCase("bdintro.tsh") ||
	    actions[1].kind != Action::kSetMusic || !actions[1].media.equalsIgnoreCase("bdmus01.smk") ||
	    actions[2].kind != Action::kSetSubtitle || actions[2].first != 5 ||
	    actions[3].kind != Action::kPlayMovie || !actions[3].media.equalsIgnoreCase("bs101a.tsh"))
		return false;

	const Common::Path section("P1A");
	const auto discs = listDiscSections(data);
	for (const auto &action : actions) {
		if (action.kind == Action::kPlayMovie &&
		    resolveDiscFile(data, section, discs, action.media, true).empty())
			return false;
	}

	AgesScript office;
	AgesEntryResult arrival;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), office) ||
	    !office.executeEntry(opening.entry, "c01a", flags, sceneFlags, arrival) ||
	    !arrival.view || !arrival.view->name.equalsIgnoreCase("C02N1") ||
	    !sceneFlags.getValOrDefault("cin100a2", false))
		return false;
	AgesEntryResult init;
	if (!office.executeViewInit(*arrival.view, "c01a", flags, sceneFlags, init) ||
	    init.view || !init.script.empty() || init.actions.size() != 2 ||
	    init.actions[0].kind != Action::kSetBrightness || init.actions[0].first != 75 ||
	    init.actions[1].kind != Action::kSetInitDisplay || init.actions[1].first != 0)
		return false;
	flags[319] = true;
	if (!office.executeViewInit(*arrival.view, "c01a", flags, sceneFlags, init) ||
	    init.actions.size() != 1 || init.actions[0].kind != Action::kSetInitDisplay)
		return false;
	flags.erase(319);

	AgesEntryResult returning;
	if (!scene.executeEntry("", "c02a", flags, sceneFlags, returning) ||
	    !returning.script.empty() || !returning.view || !returning.view->name.equalsIgnoreCase("N1") ||
	    returning.actions.size() != 4 ||
	    returning.actions[0].kind != Action::kSetMusic ||
	    returning.actions[1].kind != Action::kSetSubtitle || returning.actions[1].first != 3 ||
	    returning.actions[2].kind != Action::kPlayMovie || !returning.actions[2].media.equalsIgnoreCase("w101a.tsh") ||
	    returning.actions[3].kind != Action::kSetNextNode ||
	    returning.actions[3].first != 156 || returning.actions[3].second != 1300)
		return false;

	AgesEntryResult other;
	return scene.executeEntry("start", "c03a", flags, sceneFlags, other) &&
	       other.view == returning.view && other.actions.size() == 5 &&
	       other.actions[1].kind == Action::kPlayMovie && other.actions[1].media.equalsIgnoreCase("cin101a.tsh") &&
	       other.actions[3].kind == Action::kPlayMovie && other.actions[3].media.equalsIgnoreCase("w101a.tsh");
}

static bool verifyAgesSubtitles(Common::FSDirectory &data, AgesEntryAction *clip = nullptr) {
	AgesScript library;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C09B.AEX"), library))
		return false;
	const auto room = Common::find_if(library.blocks.begin(), library.blocks.end(), [](const AgesBlock &block) {
		return block.offset == 0x30e1;
	});
	AgesFlags flags;
	AgesSceneFlags scenes;
	AgesEntryResult result;
	if (room == library.blocks.end() || !library.executeMenuChoice(*room, 1, 0x3149, flags, scenes, result) ||
	    result.actions.size() != 1 || result.actions[0].kind != AgesEntryAction::kPlayMovie ||
	    !result.actions[0].media.equalsIgnoreCase("hs109ia.tsh") || result.actions[0].subtitle.size() != 793)
		return false;
	if (clip)
		*clip = Common::move(result.actions.front());
	return true;
}

bool BlackDahliaEngine::verifyAgesFiles(Common::FSDirectory &data) {
	const Common::Path scriptFolder("BDAHLIA/SCRIPT/");
	Common::ArchiveMemberList members;
	data.listMembers(members);
	uint files = 0;
	uint blocks = 0;
	uint handlers = 0;
	uint instructions = 0;
	uint branches = 0;
	for (const auto &member : members) {
		const Common::Path path = member->getPathInArchive();
		if (!path.getParent().equalsIgnoreCase(scriptFolder) || !isLocalName(path.baseName(), ".aex"))
			continue;
		AgesScript script;
		if (!loadAgesScript(data, path, script)) {
			warning("Black Dahlia: invalid AGES structure in %s", path.toString().c_str());
			return false;
		}
		++files;
		blocks += script.blocks.size();
		for (const auto &block : script.blocks) {
			handlers += block.events.size();
			for (const auto &event : block.events) {
				instructions += event.instructions.size();
				for (const auto &instruction : event.instructions) {
					for (uint16 branch : instruction.branches)
						branches += branch != 0;
				}
			}
		}
	}
	debug(1, "Black Dahlia: verified %u AGES scripts, %u blocks, %u event handlers, %u instructions and %u branch targets",
	      files, blocks, handlers, instructions, branches);
	Common::Path path;
	Common::String view;
	AgesScript scene;
	AgesFlags flags;
	if (files == 0 || !loadFirstSceneScript(data, path, scene, view, flags) ||
	    !flags.getValOrDefault(20, false) || !flags.getValOrDefault(21, false))
		return false;
	debug(1, "Black Dahlia: executed startup flags 20 and 21");
	if (!verifyAgesConditions(scene, flags)) {
		warning("Black Dahlia: AGES opening condition regression failed");
		return false;
	}
	if (!verifyAgesMenu(scene, flags)) {
		warning("Black Dahlia: AGES menu selection regression failed");
		return false;
	}
	debug(1, "Black Dahlia: verified AGES menu enumeration, selection and caller resumption");
	debug(1, "Black Dahlia: verified AGES scene flags and nested dialogue conditions");
	if (!verifyAgesEntry(data, scene, flags)) {
		warning("Black Dahlia: AGES entry regression failed");
		return false;
	}
	debug(1, "Black Dahlia: executed C01A entry for a new game and both return paths");
	if (!verifyAgesSubtitles(data)) {
		warning("Black Dahlia: could not read the original caption for the library interview");
		return false;
	}
	debug(1, "Black Dahlia: verified AGES text attached to the original library interview");
	return true;
}

bool BlackDahliaEngine::browsePanoramas(Common::FSDirectory &data, bool verifyOnly) {
	const auto panoramas = listPanoramas(data);
	debug(1, "Black Dahlia: catalogued %u script/media pairs", panoramas.size());
	if (panoramas.empty())
		return false;

	if (verifyOnly) {
		const auto discs = listDiscSections(data);
		uint crossDisc = 0;
		uint stillImages = 0;
		for (const auto &panorama : panoramas) {
			if (panorama.media.baseName().hasSuffixIgnoreCase(".pcx")) {
				Image::PCXDecoder image;
				if (!loadSceneImage(data, panorama.media, image, true))
					return false;
				++stillImages;
			} else {
				Video::SmackerDecoder decoder;
				if (!openSmacker(data, panorama.media, decoder) || !decoder.decodeNextFrame()) {
					warning("Black Dahlia: could not decode %s", panorama.media.toString().c_str());
					return false;
				}
			}
			AgesScript script;
			if (!loadAgesScript(data, panorama.script, script))
				return false;
			const Common::Path section = panorama.media.getParent();
			for (bool movies : {false, true}) {
				for (const auto &path : resolveSceneResources(data, section, discs, script, movies)) {
					if (!path.getParent().equalsIgnoreCase(section))
						++crossDisc;
				}
			}
		}
		debug(1, "Black Dahlia: decoded the first frame of all %u catalogue entries", panoramas.size());
		debug(1, "Black Dahlia: verified %u static PCX panoramas", stillImages);
		debug(1, "Black Dahlia: resolved %u cross-disc references", crossDisc);
		return true;
	}

	Common::Array<Common::String> labels;
	for (const auto &panorama : panoramas)
		labels.push_back(Common::String::format("%s - %s", panorama.script.baseName().c_str(), panorama.media.toString().c_str()));
	const int selected = chooseSceneResource("Panorami dei dischi", labels);
	return selected < 0 || shouldQuit() || previewScene(data, 0, &panoramas[selected]);
}

bool BlackDahliaEngine::previewScene(Common::FSDirectory &data, int bootMode, const AgesPanorama *panorama) {
	AgesPanorama current = panorama ? *panorama : AgesPanorama();
	Common::Array<AgesPanorama> history;
	while (!shouldQuit()) {
		AgesPanorama next;
		if (!previewView(data, bootMode, current.script.empty() ? nullptr : &current, history, next))
			return false;
		if (next.script.empty())
			break;
		current = Common::move(next);
	}
	return true;
}

static const AgesBlock *findView(const AgesScript &script, const AgesPanorama *panorama, const Common::Path &media) {
	const AgesBlock *match = nullptr;
	for (const auto &block : script.blocks) {
		if ((block.kind != 3 && !(panorama && panorama->blockOffset && (block.kind == 0 || block.kind == 1 || block.kind == 4))) ||
		    !block.media.equalsIgnoreCase(media.baseName()))
			continue;
		if (panorama && panorama->blockOffset) {
			if (panorama->blockOffset == block.offset)
				return &block;
		} else {
			if (match)
				return nullptr;
			match = &block;
		}
	}
	return match;
}

static constexpr uint32 kSaveMagic = MKTAG('B', 'D', 'S', 'V');
static constexpr uint16 kSaveVersion = 15;

static bool writeSaveString(Common::WriteStream &stream, const Common::String &value) {
	if (value.size() > 0xffff)
		return false;
	stream.writeUint16LE(value.size());
	return stream.write(value.c_str(), value.size()) == value.size();
}

static bool readSaveString(Common::SeekableReadStream &stream, Common::String &value) {
	const uint16 size = stream.readUint16LE();
	if (stream.err() || stream.eos() || size > stream.size() - stream.pos())
		return false;
	Common::Array<char> buffer;
	buffer.resize(size + 1);
	if (stream.read(buffer.data(), size) != size || memchr(buffer.data(), 0, size))
		return false;
	value = Common::String(buffer.data(), size);
	return true;
}

Common::Error BlackDahliaEngine::saveGameStream(Common::WriteStream *stream, bool isAutosave) {
	if (!stream || !_saveAvailable || _flags.size() > 0xffff || _sceneFlags.size() > 0xffff || _notebook.size() > 0xffff)
		return Common::kWritingFailed;
	stream->writeUint32BE(kSaveMagic);
	stream->writeUint16LE(kSaveVersion);
	if (!writeSaveString(*stream, _savePanorama.script.toString()) ||
	    !writeSaveString(*stream, _savePanorama.media.toString()) || !writeSaveString(*stream, _sceneMusicPath.toString()) ||
	    !writeSaveString(*stream, _sceneAmbientPath.toString()))
		return Common::kWritingFailed;
	stream->writeByte(_sceneAmbientVolume);
	stream->writeUint16LE(_savePanorama.blockOffset);
	stream->writeSint32LE(_savePanorama.horizontalOffset);
	stream->writeSint32LE(_savePanorama.verticalOffset);
	stream->writeUint16LE(_savePanorama.entryColumn);
	stream->writeUint16LE(_savePanorama.entryHeading);
	stream->writeUint16LE(_savePanorama.brightness);
	stream->writeByte(_savePanorama.initDisplay);
	stream->writeUint16LE(_flags.size());
	for (const auto &flag : _flags) {
		stream->writeUint16LE(flag._key);
		stream->writeByte(flag._value);
	}
	stream->writeUint16LE(_sceneFlags.size());
	for (const auto &scene : _sceneFlags) {
		if (!writeSaveString(*stream, scene._key))
			return Common::kWritingFailed;
		stream->writeByte(scene._value);
	}
	stream->writeUint16LE(_notebook.size());
	for (const auto &note : _notebook) {
		if (!writeSaveString(*stream, note))
			return Common::kWritingFailed;
	}
	stream->writeByte(_lightTablePieces.size());
	for (const auto &point : _lightTablePieces) {
		stream->writeSint16LE(point.x);
		stream->writeSint16LE(point.y);
	}
	stream->writeByte(_doorSymbols.size());
	if (!_doorSymbols.empty())
		stream->write(_doorSymbols.data(), _doorSymbols.size());
	stream->writeByte(_templeFrames.size());
	if (!_templeFrames.empty())
		stream->write(_templeFrames.data(), _templeFrames.size());
	stream->writeByte(_runeSlots.size());
	for (uint i = 0; i < _runeSlots.size(); ++i) {
		stream->writeByte(_runeSlots[i] + 1);
		stream->writeUint16LE(_runePositions[i].x);
		stream->writeUint16LE(_runePositions[i].y);
	}
	const uint32 elapsed = _system->getMillis() - _suitcaseStarted;
	const bool activeSuitcase = _suitcaseDelay && _savePanorama.script.baseName().equalsIgnoreCase("T03.AEX");
	stream->writeUint32LE(activeSuitcase ? _suitcaseDelay - MIN(elapsed, _suitcaseDelay - 1) : 0);
	stream->writeByte(activeSuitcase && _suitcaseTiedPhase);
	stream->writeByte(_caneFrames.size());
	if (!_caneFrames.empty())
		stream->write(_caneFrames.data(), _caneFrames.size());
	stream->writeSint16LE(_telescopeSetting.x);
	stream->writeSint16LE(_telescopeSetting.y);
	const bool activeFire = _fireDelay && _savePanorama.script.baseName().equalsIgnoreCase("L20.AEX");
	stream->writeUint32LE(activeFire ? _fireDelay - MIN(_system->getMillis() - _fireStarted, _fireDelay - 1) : 0);
	stream->writeByte(_telegramPieces.size());
	for (const auto &piece : _telegramPieces) {
		stream->writeSint16LE(piece.position.x);
		stream->writeSint16LE(piece.position.y);
		stream->writeByte(piece.index);
	}
	stream->writeUint16LE(_helpText);
	stream->writeSint16LE(_runeAngles.x);
	stream->writeSint16LE(_runeAngles.y);
	stream->writeByte(_rockPositions.size());
	for (const auto &piece : _rockPositions) {
		stream->writeSint16LE(piece.x);
		stream->writeSint16LE(piece.y);
	}
	return stream->err() ? Common::kWritingFailed : Common::kNoError;
}

Common::Error BlackDahliaEngine::loadGameStream(Common::SeekableReadStream *stream) {
	if (!stream || stream->readUint32BE() != kSaveMagic)
		return Common::kReadingFailed;
	const uint16 version = stream->readUint16LE();
	if (version < 1 || version > kSaveVersion)
		return Common::kReadingFailed;
	Common::ScopedPtr<SavedGame> saved(new SavedGame());
	Common::String script, media, music, ambient;
	if (!readSaveString(*stream, script) || !readSaveString(*stream, media) ||
	    !readSaveString(*stream, music) || !readSaveString(*stream, ambient))
		return Common::kReadingFailed;
	saved->panorama.script = Common::Path(script);
	saved->panorama.media = Common::Path(media);
	saved->music = Common::Path(music);
	saved->ambient = Common::Path(ambient);
	saved->ambientVolume = stream->readByte();
	saved->panorama.blockOffset = stream->readUint16LE();
	saved->panorama.horizontalOffset = stream->readSint32LE();
	if (version >= 3)
		saved->panorama.verticalOffset = stream->readSint32LE();
	if (version >= 5) {
		saved->panorama.entryColumn = stream->readUint16LE();
		saved->panorama.entryHeading = stream->readUint16LE();
	}
	saved->panorama.brightness = stream->readUint16LE();
	const byte display = stream->readByte();
	if (!saved->panorama.blockOffset || saved->panorama.horizontalOffset < -16384 || saved->panorama.horizontalOffset > 16384 ||
	    saved->panorama.verticalOffset < -1 || saved->panorama.verticalOffset > 0xffff ||
	    saved->panorama.brightness > 100 || saved->ambientVolume > 100 || display > 1 || stream->err() || stream->eos())
		return Common::kReadingFailed;
	saved->panorama.initDisplay = display != 0;

	const uint16 flags = stream->readUint16LE();
	for (uint i = 0; i < flags; ++i) {
		const uint16 id = stream->readUint16LE();
		const byte value = stream->readByte();
		if (id > 0x7fff || value > 1 || saved->flags.contains(id) || stream->err() || stream->eos())
			return Common::kReadingFailed;
		saved->flags[id] = value != 0;
	}
	const uint16 scenes = stream->readUint16LE();
	for (uint i = 0; i < scenes; ++i) {
		Common::String name;
		if (!readSaveString(*stream, name) || name.empty())
			return Common::kReadingFailed;
		const byte value = stream->readByte();
		if (value > 1 || saved->scenes.contains(name) || stream->err() || stream->eos())
			return Common::kReadingFailed;
		saved->scenes[name] = value != 0;
	}
	const uint16 notes = stream->readUint16LE();
	for (uint i = 0; i < notes; ++i) {
		Common::String note;
		if (!readSaveString(*stream, note))
			return Common::kReadingFailed;
		saved->notebook.push_back(Common::move(note));
	}
	if (version >= 2) {
		const byte count = stream->readByte();
		if (count && count != kLightTablePieces)
			return Common::kReadingFailed;
		for (uint i = 0; i < count; ++i) {
			const int x = stream->readSint16LE();
			const int y = stream->readSint16LE();
			if (x < 0 || x >= kWidth || y < 0 || y >= kHeight)
				return Common::kReadingFailed;
			saved->lightTablePieces.push_back(Common::Point(x, y));
		}
	}
	if (version >= 4) {
		const byte count = stream->readByte();
		if (count && count != ARRAYSIZE(kDoorInitial))
			return Common::kReadingFailed;
		byte remaining[kDoorSymbolKinds] = {};
		for (const byte tile : kDoorInitial)
			++remaining[tile];
		for (uint i = 0; i < count; ++i) {
			const byte tile = stream->readByte();
			if (tile >= ARRAYSIZE(remaining) || !remaining[tile])
				return Common::kReadingFailed;
			--remaining[tile];
			saved->doorSymbols.push_back(tile);
		}
	}
	if (version >= 6) {
		const byte count = stream->readByte();
		if (count && count != 16)
			return Common::kReadingFailed;
		for (uint i = 0; i < count; ++i) {
			const byte frame = stream->readByte();
			if (!frame || frame > 48)
				return Common::kReadingFailed;
			saved->templeFrames.push_back(frame);
		}
	}
	if (version >= 7) {
		const uint count = stream->readByte();
		if (count && count != 24)
			return Common::kReadingFailed;
		bool occupied[24] = {};
		for (uint i = 0; i < count; ++i) {
			const int slot = int(stream->readByte()) - 1;
			const uint x = stream->readUint16LE();
			const uint y = stream->readUint16LE();
			if (slot >= 24 || (slot >= 0 && (uint(slot) / 8 != i / 8 || occupied[slot])) ||
			    x >= kWidth || y >= kHeight)
				return Common::kReadingFailed;
			if (slot >= 0)
				occupied[slot] = true;
			saved->runeSlots.push_back(slot);
			saved->runePositions.push_back(Common::Point(x, y));
		}
	}
	if (version >= 8) {
		saved->suitcaseRemaining = stream->readUint32LE();
		const byte tied = stream->readByte();
		if (tied > 1 || (tied && !saved->suitcaseRemaining) ||
		    saved->suitcaseRemaining > 10000 ||
		    (saved->suitcaseRemaining && !saved->panorama.script.baseName().equalsIgnoreCase("T03.AEX")))
			return Common::kReadingFailed;
		saved->suitcaseTiedPhase = tied != 0;
	}
	if (version >= 9) {
		const uint count = stream->readByte();
		if (count && count != 6)
			return Common::kReadingFailed;
		for (uint i = 0; i < count; ++i) {
			const byte frame = stream->readByte();
			if (frame >= 24)
				return Common::kReadingFailed;
			saved->caneFrames.push_back(frame);
		}
	}
	if (version >= 10) {
		saved->telescopeSetting.x = stream->readSint16LE();
		saved->telescopeSetting.y = stream->readSint16LE();
		if (ABS(saved->telescopeSetting.x) > 20 || ABS(saved->telescopeSetting.y) > 45)
			return Common::kReadingFailed;
	}
	if (version >= 11) {
		saved->fireRemaining = stream->readUint32LE();
		if (saved->fireRemaining > 120000 ||
		    (saved->fireRemaining && !saved->panorama.script.baseName().equalsIgnoreCase("L20.AEX")))
			return Common::kReadingFailed;
	}
	if (version >= 12) {
		const uint count = stream->readByte();
		if (count && count != kTelegramPieces)
			return Common::kReadingFailed;
		uint32 pieces = 0;
		for (uint i = 0; i < count; ++i) {
			TelegramPiece piece;
			piece.position.x = stream->readSint16LE();
			piece.position.y = stream->readSint16LE();
			piece.index = stream->readByte();
			if (piece.index >= count || (pieces & (1U << piece.index)) ||
			    !Common::Rect(kTelegramWidth, kTelegramHeight).contains(piece.position))
				return Common::kReadingFailed;
			pieces |= 1U << piece.index;
			saved->telegramPieces.push_back(piece);
		}
	}
	if (version >= 13) {
		saved->helpText = stream->readUint16LE();
		if (!saved->helpText || saved->helpText == 0xffff)
			return Common::kReadingFailed;
	}
	if (version >= 14) {
		saved->runeAngles.x = stream->readSint16LE();
		saved->runeAngles.y = stream->readSint16LE();
		if ((saved->runeAngles.x != kRuneUnsetPitch && ABS(saved->runeAngles.x) > kRunePitchLimit) ||
		    saved->runeAngles.y < 0 || saved->runeAngles.y >= kRuneYawPeriod)
			return Common::kReadingFailed;
	}
	if (version >= 15) {
		const uint count = stream->readByte();
		if (count && count != kRockPieceCount)
			return Common::kReadingFailed;
		for (uint i = 0; i < count; ++i) {
			const int x = stream->readSint16LE();
			const int y = stream->readSint16LE();
			if (!Common::Rect(kWidth, kHeight).contains(x, y))
				return Common::kReadingFailed;
			saved->rockPositions.push_back(Common::Point(x, y));
		}
	}
	if (stream->err() || stream->eos())
		return Common::kReadingFailed;

	Common::FSDirectory data(Common::FSNode(ConfMan.getPath("path")), 4);
	AgesScript ages;
	const auto &view = saved->panorama;
	const Common::Path scriptPath = Common::Path("BDAHLIA/SCRIPT").appendComponent(view.script.baseName());
	if (!isLocalName(view.script.baseName(), ".aex") || !view.script.equalsIgnoreCase(scriptPath) ||
	    !data.hasFile(view.media) || (!saved->music.empty() && !data.hasFile(saved->music)) ||
	    (!saved->ambient.empty() && (!isLocalName(saved->ambient.baseName(), ".wav") || !data.hasFile(saved->ambient))) ||
	    !loadAgesScript(data, view.script, ages) || !findView(ages, &view, view.media))
		return Common::kReadingFailed;
	_loadedGame.reset(saved.release());
	return Common::kNoError;
}

bool BlackDahliaEngine::consumeLoadedGame(Common::FSDirectory &data, AgesPanorama &panorama) {
	if (!_loadedGame)
		return false;
	Common::ScopedPtr<SavedGame> saved(_loadedGame.release());
	Common::ScopedPtr<Audio::SeekableAudioStream> ambient;
	if (!saved->ambient.empty()) {
		auto *stream = data.createReadStreamForMember(saved->ambient);
		ambient.reset(stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr);
		if (!ambient)
			return false;
	}
	if (saved->music != _sceneMusicPath) {
		_sceneMusic.close();
		_sceneMusicPath = Common::Path();
		if (!saved->music.empty()) {
			_sceneMusic.setSoundType(Audio::Mixer::kMusicSoundType);
			if (!openSmacker(data, saved->music, _sceneMusic) || !_sceneMusic.getAudioTrackCount())
				return false;
			_sceneMusicPath = saved->music;
			_sceneMusic.start();
		}
	}
	_mixer->stopHandle(_sceneAmbient);
	_sceneAmbientPath = Common::move(saved->ambient);
	_sceneAmbientVolume = saved->ambientVolume;
	if (ambient)
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &_sceneAmbient, Audio::makeLoopingAudioStream(ambient.release(), 0),
		                   -1, _sceneAmbientVolume * Audio::Mixer::kMaxChannelVolume / 100);
	_flags = Common::move(saved->flags);
	_sceneFlags = Common::move(saved->scenes);
	_notebook = Common::move(saved->notebook);
	_helpText = saved->helpText;
	_lightTablePieces = Common::move(saved->lightTablePieces);
	_doorSymbols = Common::move(saved->doorSymbols);
	_templeFrames = Common::move(saved->templeFrames);
	_caneFrames = Common::move(saved->caneFrames);
	_telegramPieces = Common::move(saved->telegramPieces);
	_telescopeSetting = saved->telescopeSetting;
	_runeAngles = saved->runeAngles;
	_runeSlots = Common::move(saved->runeSlots);
	_rockPositions = Common::move(saved->rockPositions);
	_suitcaseStarted = _system->getMillis();
	_suitcaseDelay = saved->suitcaseRemaining;
	_fireStarted = _system->getMillis();
	_fireDelay = saved->fireRemaining;
	_suitcaseTiedPhase = saved->suitcaseTiedPhase;
	_freightFileSelections = 0;
	_runePositions = Common::move(saved->runePositions);
	_lightingTable.clear();
	_flashlightFrames.clear();
	const auto script = saved->panorama.script.baseName();
	const bool chase = script.equalsIgnoreCase("e05.aex");
	const bool crypt = script.equalsIgnoreCase("e07.aex");
	_compass.free();
	if (script.equalsIgnoreCase("c35b.aex") && !loadCompass(data))
		return false;
	if (chase || crypt || script.equalsIgnoreCase("c23c.aex")) {
		const auto section = saved->panorama.media.getParent();
		if (!applyLightingAction(data, section, {AgesEntryAction::kLoadLightingTable, crypt ? "E07.LTB" : chase ? "E05.LTB" : "C23.LTB"}) ||
		    !applyLightingAction(data, section, {crypt ? AgesEntryAction::kEnableTorch : AgesEntryAction::kEnableFlashlight, {}}) ||
		    (crypt && !loadCompass(data)))
			return false;
	}
	panorama = Common::move(saved->panorama);
	return true;
}

bool BlackDahliaEngine::verifySaves(Common::FSDirectory &data) {
	_savePanorama = {Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), Common::Path("P1A/C02S1.PCX"), 0x14f9,
	                 2230, 75, false, 137};
	_flags[100] = true;
	_flags[102] = false;
	_sceneFlags["JP102PH"] = true;
	_notebook.push_back("Voce di collaudo");
	_helpText = 424;
	_lightTablePieces.resize(kLightTablePieces);
	_lightTablePieces[12] = Common::Point(397, 209);
	_doorSymbols.assign(kDoorInitial, kDoorInitial + ARRAYSIZE(kDoorInitial));
	SWAP(_doorSymbols[0], _doorSymbols[1]);
	_rockPositions.resize(kRockPieceCount);
	_rockPositions[4] = Common::Point(150, 234);
	_sceneMusicPath = Common::Path("P1A/MUSIC/BDMUS01.SMK");
	_sceneAmbientPath = Common::Path("P1A/C04AMB.WAV");
	_sceneAmbientVolume = 50;
	_saveAvailable = true;
	Common::MemoryWriteStreamDynamic bytes(DisposeAfterUse::YES);
	const auto encoded = saveGameStream(&bytes, false);
	const auto persisted = saveGameState(77, "Prova Black Dahlia");
	_saveAvailable = false;
	if (encoded.getCode() != Common::kNoError || persisted.getCode() != Common::kNoError ||
	    !getMetaEngine()->querySaveMetaInfos(ConfMan.getActiveDomainName().c_str(), 77).isValid())
		return false;

	_flags.clear();
	_sceneFlags.clear();
	_notebook.clear();
	_helpText = kDefaultHelpText;
	_lightTablePieces.clear();
	_doorSymbols.clear();
	_rockPositions.clear();
	_sceneMusicPath = Common::Path();
	_sceneAmbientPath = Common::Path();
	_sceneAmbientVolume = 100;
	Common::MemoryReadStream truncated(bytes.getData(), bytes.size() - 1);
	if (loadGameStream(&truncated).getCode() == Common::kNoError || _loadedGame ||
	    loadGameState(77).getCode() != Common::kNoError)
		return false;
	AgesPanorama saved;
	if (!consumeLoadedGame(data, saved) || saved.script != _savePanorama.script || saved.media != _savePanorama.media ||
	    saved.blockOffset != 0x14f9 || saved.horizontalOffset != 2230 || saved.verticalOffset != 137 || saved.brightness != 75 ||
	    saved.initDisplay ||
	    !_flags.getValOrDefault(100) || _flags.getValOrDefault(102, true) || !_sceneFlags.getValOrDefault("jp102ph") ||
	    _notebook.size() != 1 || _notebook[0] != "Voce di collaudo" || _helpText != 424 || _sceneMusicPath.empty() ||
	    _lightTablePieces.size() != kLightTablePieces || _lightTablePieces[12] != Common::Point(397, 209) ||
	    _doorSymbols.size() != ARRAYSIZE(kDoorInitial) || _doorSymbols[0] != 1 || _doorSymbols[1] != 0 ||
	    _rockPositions.size() != kRockPieceCount || _rockPositions[4] != Common::Point(150, 234) ||
	    !_mixer->isSoundHandleActive(_sceneAmbient) || _mixer->getChannelVolume(_sceneAmbient) != Audio::Mixer::kMaxChannelVolume / 2 ||
	    !previewScene(data, 9, &saved))
		return false;
	debug(1, "Black Dahlia: verified save listing, AGES state, notebook and resumed office panorama");
	return true;
}

static bool sameTransitionMovies(const Common::Array<Common::Path> &left, const Common::Array<Common::Path> &right) {
	if (left.size() != right.size())
		return false;
	for (uint i = 0; i < left.size(); ++i) {
		if (!left[i].equalsIgnoreCase(right[i]))
			return false;
	}
	return true;
}

static Common::Array<PanoramaLink> linkedPanoramas(Common::FSDirectory &data, const AgesScript &script,
                                                  const AgesPanorama *panorama, const Common::Path &scriptPath,
                                                  const Common::Path &media, Common::Array<Common::String> &labels,
                                                  Common::Array<PanoramaHotspot> &regions, const AgesFlags *flags = nullptr,
                                                  const AgesSceneFlags *sceneFlags = nullptr) {
	Common::Array<PanoramaLink> result;
	const AgesBlock *view = findView(script, panorama, media);
	if (!view)
		return result;
	const auto section = media.getParent();
	const auto sections = listDiscSections(data);
	for (const auto &link : script.getLinkedViews(*view, flags, sceneFlags)) {
		const AgesBlock *target = link.target;
		Common::Path targetScript = scriptPath;
		AgesScript otherScript;
		if (!target) {
			Common::String filename = link.script;
			if (!filename.hasSuffixIgnoreCase(".aex"))
				filename += ".aex";
			if (!isLocalName(filename, ".aex"))
				continue;
			targetScript = scriptPath.getParent().appendComponent(filename);
			if (!loadAgesScript(data, targetScript, otherScript))
				continue;
			target = otherScript.getInitialView(link.entry.empty() ? Common::String("start") : link.entry);
			if (!target)
				continue;
		}
		Common::Array<Common::Path> movies;
		bool missingMovie = false;
		for (const auto &movie : link.transitionMovies) {
			const bool iavf = isLocalName(movie, ".tsh");
			if (!iavf && !isLocalName(movie, ".smk") && !isLocalName(movie, ".ssk")) {
				missingMovie = true;
				break;
			}
			const Common::Path candidate = resolveDiscFile(data, section, sections, movie, iavf);
			if (candidate.empty()) {
				warning("Black Dahlia: transition %s is unavailable or ambiguous from %s", movie.c_str(),
				        section.toString().c_str());
				missingMovie = true;
				break;
			}
			movies.push_back(candidate);
		}
		if (missingMovie)
			continue;
		uint index = 0;
		while (index < result.size() &&
		       (!result[index].view.script.equalsIgnoreCase(targetScript) || result[index].view.blockOffset != target->offset ||
		        (scriptPath.baseName().equalsIgnoreCase("C02A.AEX") && result[index].eventIndex != link.eventIndex) ||
		        !sameTransitionMovies(result[index].movies, movies)))
			++index;
		if (index < result.size()) {
			if (!link.region.isEmpty())
				regions.push_back({link.region, static_cast<int>(index), link.previewOnly,
				                   script.getHotspotCursor(view->events[link.eventIndex]), script.getHotspotLabel(view->events[link.eventIndex])});
			continue;
		}
		const bool still = isLocalName(target->media, ".pcx");
		if (!still && !isLocalName(target->media, ".smk"))
			continue;
		const bool fixedPhone = target->kind == 4 && targetScript.baseName().equalsIgnoreCase("C06B.AEX");
		if (target->kind == 4 && !fixedPhone)
			continue;
		const auto path = resolveDiscFile(data, section, sections, target->media, false);
		Common::File file;
		if (path.empty() || !file.open(path, data) || (!fixedPhone && !isPanoramaFile(file, still)))
			continue;
		Common::String label = Common::String::format("%s - %s", target->name.c_str(), target->media.c_str());
		if (!link.target)
			label = Common::String::format("%s - %s", targetScript.baseName().c_str(), label.c_str());
		for (const auto &movie : movies)
			label += Common::String::format(" (%s)", movie.baseName().c_str());
		result.push_back({{targetScript, path, target->offset}, Common::move(movies), link.eventIndex});
		labels.push_back(Common::move(label));
		if (!link.region.isEmpty())
			regions.push_back({link.region, static_cast<int>(index), link.previewOnly,
			                   script.getHotspotCursor(view->events[link.eventIndex]), script.getHotspotLabel(view->events[link.eventIndex])});
	}
	return result;
}

bool BlackDahliaEngine::verifyNavigation(Common::FSDirectory &data) {
	const auto sections = listDiscSections(data);
	const Common::Path firstDisc("P1A");
	const Common::Path otherDisc("P4A");
	if (!resolveDiscFile(data, otherDisc, sections, "C06W21.SMK", false).equalsIgnoreCase(Common::Path("P1A/C06W21.SMK")) ||
	    !resolveDiscFile(data, firstDisc, sections, "CIN101A.TSH", true).baseName().equalsIgnoreCase("CIN101A.SSK") ||
	    !resolveDiscFile(data, otherDisc, sections, "CIN101A.TSH", true).empty())
		return false;
	debug(1, "Black Dahlia: verified local alias, unique cross-disc clip and ambiguous clip rejection");

	const Common::Path scriptPath("BDAHLIA/SCRIPT/C06A.AEX");
	AgesScript script;
	if (!loadAgesScript(data, scriptPath, script))
		return false;
	const AgesBlock *entry = script.getInitialView("start");
	if (!entry || !entry->name.equalsIgnoreCase("N2"))
		return false;
	const Common::Path media = Common::Path("P1A").appendComponent(entry->media);
	const AgesPanorama start = {scriptPath, media, entry->offset};
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const AgesFlags initialFlags;
	const auto links = linkedPanoramas(data, script, &start, scriptPath, media, labels, regions, &initialFlags);
	if (links.size() != 2 || !links[0].view.media.baseName().equalsIgnoreCase("c06s1a.smk") ||
	    !links[1].view.media.baseName().equalsIgnoreCase("c06s3a.smk") ||
	    links[0].movies.size() != 1 || links[1].movies.size() != 1 ||
	    !links[0].movies[0].baseName().equalsIgnoreCase("c06w21.smk") ||
	    !links[1].movies[0].baseName().equalsIgnoreCase("c06w23a.smk"))
		return false;
	if (regions.size() != 2 || regions[0].bounds != Common::Rect(1249, 181, 1481, 399) ||
	    regions[1].bounds != Common::Rect(267, 153, 560, 408))
		return false;
	_projection.prepare(2560, 512);
	const Common::Rect &viewport = _projection.viewport();
	if (viewport != Common::Rect(20, 90, 620, 390) || _projection.sourceX(20, 0) != 58 ||
	    _projection.sourceY(20, 90) != 136 || _projection.sourceY(320, 90) != 106 ||
	    _projection.sourceY(320, 389) != 405 ||
	    hotspotDestination(regions, Common::Point(50, 200), _projection, 1200) != 0 ||
	    hotspotDestination(regions, Common::Point(350, 200), _projection, 2500) != 1 ||
	    hotspotDestination(regions, Common::Point(10, 200), _projection, 2500) != -1)
		return false;
	regions.push_back({Common::Rect(2540, 150, 2580, 250), 0});
	if (hotspotDestination(regions, Common::Point(320, 200), _projection, 2250) != 0)
		return false;
	regions.pop_back();
	regions.push_back({Common::Rect(2540, 150, 2580, 250), 0, true});
	if (hotspotDestination(regions, Common::Point(320, 200), _projection, 2250) != -1 ||
	    hotspotDestination(regions, Common::Point(320, 200), _projection, 2250, true) != 0)
		return false;
	regions.pop_back();
	_projection.prepare(2560, 512, 156);
	if (_projection.sourceY(320, 90) != 156 || _projection.sourceY(20, 90) != 176)
		return false;
	_projection.prepare(2560, 512);
	PanoramaMouse mouse(viewport);
	Common::Event event;
	event.mouse = Common::Point(350, 200);
	bool cursorDirty = false;
	bool clicked = false;
	event.type = Common::EVENT_LBUTTONDOWN;
	mouse.handleEvent(event, cursorDirty, clicked);
	event.type = Common::EVENT_LBUTTONUP;
	mouse.handleEvent(event, cursorDirty, clicked);
	if (!clicked)
		return false;
	event.type = Common::EVENT_LBUTTONDOWN;
	mouse.handleEvent(event, cursorDirty, clicked);
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse.x += 30;
	if (mouse.handleEvent(event, cursorDirty, clicked) != Common::Point(-30, 0))
		return false;
	event.type = Common::EVENT_LBUTTONUP;
	mouse.handleEvent(event, cursorDirty, clicked);
	if (clicked)
		return false;
	event.type = Common::EVENT_LBUTTONDOWN;
	event.mouse = Common::Point(viewport.left, 200);
	mouse.handleEvent(event, cursorDirty, clicked);
	if (!mouse.advance(50))
		return false;
	// A modal may consume the release event while the pointer stays at the edge.
	mouse.resetPress(event.mouse);
	if (mouse.advance(50))
		return false;
	event.mouse = Common::Point(320, 240);
	event.type = Common::EVENT_LBUTTONDOWN;
	mouse.handleEvent(event, cursorDirty, clicked);
	event.type = Common::EVENT_MOUSEMOVE;
	event.mouse.y -= 3;
	if (mouse.handleEvent(event, cursorDirty, clicked) != Common::Point())
		return false;
	event.mouse.y -= 30;
	const auto verticalPan = mouse.handleEvent(event, cursorDirty, clicked);
	if (verticalPan != Common::Point(0, 33))
		return false;
	event.type = Common::EVENT_LBUTTONUP;
	mouse.handleEvent(event, cursorDirty, clicked);
	if (clicked)
		return false;
	_projection.prepare(2560, 512, _projection.verticalOffset() + verticalPan.y);
	if (_projection.sourceY(320, 90) != 139 || _projection.sourceY(320, 389) != 438)
		return false;
	_projection.prepare(2560, 512, 512);
	if (_projection.sourceY(320, 389) != 511)
		return false;
	_projection.prepare(2560, 512, 0);
	if (_projection.sourceY(320, 90) != 0)
		return false;
	Common::Array<PanoramaHotspot> extremes;
	extremes.push_back({Common::Rect(315, 0, 325, 10), 0, false, 9});
	extremes.push_back({Common::Rect(315, 500, 325, 512), 1, false, 10});
	uint16 cursor = 0xffff;
	if (hotspotDestination(extremes, Common::Point(320, 90), _projection, 0, false, nullptr, &cursor) != 0 || cursor != 9)
		return false;
	_projection.prepare(2560, 512, 512);
	if (hotspotDestination(extremes, Common::Point(320, 389), _projection, 0, false, nullptr, &cursor) != 1 || cursor != 10)
		return false;
	{
		PanoramaMouse pointer(viewport);
		pointer.load(data);
		pointer.show(Common::Point(320, 240));
		if (!pointer.setHotspot(9) || pointer.animate(100) || !pointer.animate(150) ||
		    !pointer.setHotspot(10) || pointer.animate(200) || !pointer.setHotspot(-1))
			return false;
	}
	AgesScript cassandra;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C30A.AEX"), cassandra))
		return false;
	const auto *croppedView = Common::find_if(cassandra.blocks.begin(), cassandra.blocks.end(), [](const AgesBlock &view) {
		return view.kind == 3 && view.media.equalsIgnoreCase("c30s1.smk");
	});
	if (croppedView == cassandra.blocks.end() || croppedView->panoramaProfile != 24)
		return false;
	_projection.prepare(1300, 512, 0, croppedView->panoramaProfile);
	Common::Array<PanoramaHotspot> croppedRegions;
	croppedRegions.push_back({Common::Rect(0, 50, 5, 58), 0});
	croppedRegions.push_back({Common::Rect(1295, 50, 1305, 58), 1});
	if (_projection.normalizeOffset(-2000) != -58 || _projection.normalizeOffset(2000) != 717 ||
	    _projection.sourceX(320, -2000) != 262 || _projection.sourceX(619, 2000) != 1299 ||
	    _projection.sourceY(20, 90) != 51 ||
	    hotspotDestination(croppedRegions, Common::Point(20, 90), _projection, -2000) != 0 ||
	    hotspotDestination(croppedRegions, Common::Point(20, 90), _projection, 2000) != -1)
		return false;
	_projection.prepare(1300, 512, 212, croppedView->panoramaProfile);
	if (_projection.sourceY(619, 389) != 460 || _projection.sourceY(320, 389) != 511)
		return false;
	debug(1, "Black Dahlia: verified the original cropped panorama profile and both horizontal limits");
	for (int direction : {-1, 1}) {
		PanoramaMouse spinning(viewport, true);
		event.type = Common::EVENT_LBUTTONDOWN;
		event.mouse = Common::Point(320, 240);
		spinning.handleEvent(event, cursorDirty, clicked);
		event.type = Common::EVENT_MOUSEMOVE;
		event.mouse.x += direction * 200;
		spinning.handleEvent(event, cursorDirty, clicked);
		const int tick = spinning.advance(50);
		const int seam = direction < 0 ? 0 : 2559;
		if (tick * direction <= 0 ||
		    spinning.crossedSpinThreshold(seam, tick, 2560, 1000) ||
		    spinning.crossedSpinThreshold(seam, tick, 2560, 2500) ||
		    spinning.crossedSpinThreshold(seam, tick, 2560, 6000) ||
		    spinning.crossedSpinThreshold(seam, tick, 2560, 7200) ||
		    spinning.crossedSpinThreshold(seam, tick, 2560, 8400) ||
		    !spinning.crossedSpinThreshold(seam, tick, 2560, 9600))
			return false;
		spinning.resetPress(event.mouse);
		if (spinning.advance(50) || spinning.crossedSpinThreshold(seam, tick, 2560, 9700))
			return false;
	}

	Video::SmackerDecoder source;
	if (!openSmacker(data, media, source))
		return false;
	const Graphics::Surface *frame = source.decodeNextFrame();
	if (!frame)
		return false;
	_system->getPaletteManager()->setPalette(source.getPalette(), 0, 256);
	presentPanorama(*frame, 2500, &regions);
	for (const auto &link : links) {
		Video::SmackerDecoder decoder;
		if (!openSmacker(data, link.view.media, decoder) || !decoder.decodeNextFrame() ||
		    !playTransitionMovies(data, link.movies))
			return false;
	}
	debug(1, "Black Dahlia: verified cylindrical projection, both vertical limits, hotspot wrap and click versus drag");

	const Common::Path scriptPathWithTwoClips("BDAHLIA/SCRIPT/C35B.AEX");
	AgesScript scriptWithTwoClips;
	if (!loadAgesScript(data, scriptPathWithTwoClips, scriptWithTwoClips))
		return false;
	bool playedTwoClips = false;
	for (const auto &view : scriptWithTwoClips.blocks) {
		if (!view.name.equalsIgnoreCase("N2") || !view.media.equalsIgnoreCase("c35_1s1.pcx"))
			continue;
		const Common::Path startMedia = Common::Path("P3B").appendComponent(view.media);
		const AgesPanorama startView = {scriptPathWithTwoClips, startMedia, view.offset};
		labels.clear();
		regions.clear();
		for (const auto &link : linkedPanoramas(data, scriptWithTwoClips, &startView, scriptPathWithTwoClips,
		                                        startMedia, labels, regions)) {
			if (link.view.media.baseName().equalsIgnoreCase("c35_6s1.pcx") && link.movies.size() == 2 &&
			    link.movies[0].baseName().equalsIgnoreCase("c35_1w1o.smk") &&
			    link.movies[1].baseName().equalsIgnoreCase("c35_6w2i.smk")) {
				Image::PCXDecoder destination;
				if (!playTransitionMovies(data, link.movies) || !loadSceneImage(data, link.view.media, destination, true))
					return false;
				playedTwoClips = true;
				break;
			}
		}
		break;
	}
	if (!playedTwoClips)
		return false;

	const Common::Path crossScriptPath("BDAHLIA/SCRIPT/E03.AEX");
	const Common::Path crossMedia("P4A/E03S1.PCX");
	AgesScript crossScript;
	if (!loadAgesScript(data, crossScriptPath, crossScript))
		return false;
	labels.clear();
	regions.clear();
	bool decodedCrossScript = false;
	for (const auto &link : linkedPanoramas(data, crossScript, nullptr, crossScriptPath, crossMedia, labels, regions)) {
		if (link.view.script.baseName().equalsIgnoreCase("E02.AEX") &&
		    link.view.media.baseName().equalsIgnoreCase("E02S1.SMK")) {
			Video::SmackerDecoder decoder;
			decodedCrossScript = openSmacker(data, link.view.media, decoder) && decoder.decodeNextFrame();
			break;
		}
	}
	if (!decodedCrossScript)
		return false;
	debug(1, "Black Dahlia: verified two-clip transfer and cross-script destination");

	const Common::Path conditionalScriptPath("BDAHLIA/SCRIPT/C02A.AEX");
	const Common::Path conditionalMedia("P1A/C02S2.PCX");
	AgesScript conditionalScript;
	if (!loadAgesScript(data, conditionalScriptPath, conditionalScript))
		return false;
	AgesFlags flags;
	for (bool value : {false, true}) {
		flags[319] = value;
		labels.clear();
		regions.clear();
		const char *expected = value ? "c02w21b.smk" : "c02w21.smk";
		Common::Path expectedMovie;
		for (const auto &link : linkedPanoramas(data, conditionalScript, nullptr, conditionalScriptPath,
		                                        conditionalMedia, labels, regions, &flags)) {
			if (link.view.media.baseName().equalsIgnoreCase("c02s1.pcx") && link.movies.size() == 1 &&
			    link.movies[0].baseName().equalsIgnoreCase(expected)) {
				expectedMovie = link.movies[0];
				break;
			}
		}
		if (expectedMovie.empty() || !playSceneMovie(data, expectedMovie))
			return false;
	}
	debug(1, "Black Dahlia: verified both walking clips selected by AGES flag 319");
	return true;
}

bool BlackDahliaEngine::playTransitionMovies(Common::FSDirectory &data, const Common::Array<Common::Path> &movies) {
	for (const auto &movie : movies) {
		if (shouldQuit())
			return false;
		if (!playSceneMovie(data, movie)) {
			warning("Black Dahlia: could not play transition %s", movie.toString().c_str());
			return false;
		}
	}
	return !shouldQuit();
}

bool BlackDahliaEngine::loadCompass(Common::FSDirectory &data) {
	if (!_compass.empty())
		return true;
	Common::File file;
	Image::IFFDecoder decoder;
	if (!file.open("BDAHLIA/INTERFAC/COMPASS.BBM", data) || !decoder.loadStream(file) || !decoder.getSurface() ||
	    decoder.getSurface()->w != 89 || decoder.getSurface()->h != 89 ||
	    decoder.getSurface()->format.bytesPerPixel != 1 || decoder.getPalette().size() != 256)
		return false;
	_compass.copyFrom(*decoder.getSurface());
	_compassPalette = decoder.getPalette();
	_compassScenePalette.clear();
	return true;
}

void BlackDahliaEngine::drawCompass(int offset, int width) {
	byte rgb[256 * 3];
	_system->getPaletteManager()->grabPalette(rgb, 0, 256);
	if (_compassScenePalette.empty() || memcmp(rgb, _compassScenePalette.data(), sizeof(rgb))) {
		_compassScenePalette = Graphics::Palette(rgb, 256);
		const auto *colors = _compassPalette.data();
		for (uint i = 0; i < 255; ++i)
			_compassRemap[i] = _compassScenePalette.findBestColor(colors[3 * i], colors[3 * i + 1], colors[3 * i + 2]);
	}
	const int shift = (offset + kWidth / 2 - _compassColumn) * 360 / width;
	const double angle = ((shift + _compassHeading) % 360) * (3.14159265358979323846 / 180.0);
	const double sine = sin(angle), cosine = cos(angle);
	const int center = _compass.w / 2;
	for (int y = 0; y < _compass.h; ++y) {
		byte *row = _panoramaPixels.data() + (kHeight - _compass.h + y) * kWidth + kWidth - _compass.w;
		for (int x = 0; x < _compass.w; ++x) {
			const int sourceX = center + int(round((x - center) * cosine - (y - center) * sine));
			const int sourceY = center + int(round((x - center) * sine + (y - center) * cosine));
			if (sourceX < 0 || sourceX >= _compass.w || sourceY < 0 || sourceY >= _compass.h)
				continue;
			const byte pixel = *static_cast<const byte *>(_compass.getBasePtr(sourceX, sourceY));
			if (pixel != 255)
				row[x] = _compassRemap[pixel];
		}
	}
}

bool BlackDahliaEngine::applyLightingAction(Common::FSDirectory &data, const Common::Path &section, const AgesEntryAction &action) {
	switch (action.kind) {
	case AgesEntryAction::kLoadLightingTable: {
		Common::File file;
		if (!isLocalName(action.media, ".ltb") || !file.open(section.appendComponent(action.media), data) ||
		    file.size() != 32 * 256)
			return false;
		Common::Array<byte> table;
		table.resize(file.size());
		if (file.read(table.data(), table.size()) != table.size())
			return false;
		_lightingTable = Common::move(table);
		break;
	}
	case AgesEntryAction::kClearLightingTable:
		_lightingTable.clear();
		break;
	case AgesEntryAction::kDisableFlashlight:
		_compass.free();
		_flashlightFrames.clear();
		break;
	case AgesEntryAction::kEnableTorch: {
		Video::SmackerDecoder video;
		if (_lightingTable.empty() || !openSmacker(data, Common::Path("BDAHLIA/INTERFAC/TORCH.SMK"), video) ||
		    video.getWidth() != 300 || video.getHeight() != 152 || video.getFrameCount() != 11)
			return false;
		Common::Array<Graphics::ManagedSurface> frames;
		for (uint i = 0; i < video.getFrameCount(); ++i) {
			const auto *mask = video.decodeNextFrame();
			if (!mask || mask->format.bytesPerPixel != 1)
				return false;
			for (int y = 0; y < mask->h; ++y) {
				const auto *row = static_cast<const byte *>(mask->getBasePtr(0, y));
				for (int x = 0; x < mask->w; ++x) {
					if (row[x] > 31)
						return false;
				}
			}
			frames.push_back(Graphics::ManagedSurface());
			frames.back().copyFrom(*mask);
		}
		_flashlightFrames = Common::move(frames);
		_lightFrameMillis = 71;
		break;
	}
	case AgesEntryAction::kEnableFlashlight: {
		if (_lightingTable.empty())
			return false;
		Common::Array<Graphics::ManagedSurface> frames;
		frames.resize(6);
		for (uint i = 0; i < frames.size(); ++i) {
			Common::File file;
			Image::IFFDecoder decoder;
			const Common::Path path(Common::String::format("BDAHLIA/INTERFAC/FLITE%u.BBM", i));
			if (!file.open(path, data) || !decoder.loadStream(file) || !decoder.getSurface())
				return false;
			const auto *mask = decoder.getSurface();
			if (mask->w != 92 || mask->h != 92 || mask->format.bytesPerPixel != 1)
				return false;
			for (int y = 0; y < mask->h; ++y) {
				const auto *row = static_cast<const byte *>(mask->getBasePtr(0, y));
				for (int x = 0; x < mask->w; ++x) {
					if (row[x] > 31)
						return false;
				}
			}
			frames[i].copyFrom(*mask);
		}
		_flashlightFrames = Common::move(frames);
		_lightFrameMillis = 65;
		break;
	}
	default:
		return false;
	}
	return true;
}

void BlackDahliaEngine::startMusicFade(uint16 delay, uint16 duration) {
	if (!_sceneMusic.isPlaying())
		return;
	_sceneMusicFadeStart = _system->getMillis();
	_sceneMusicFadeDelay = uint32(delay) * 1000;
	_sceneMusicFadeDuration = uint32(duration) * 1000;
	_sceneMusicFadeVolume = _sceneMusic.getVolume();
	_sceneMusicFading = true;
}

void BlackDahliaEngine::updateSceneMusic() {
	if (!_sceneMusic.isPlaying())
		return;
	if (_sceneMusicFading) {
		const uint32 elapsed = _system->getMillis() - _sceneMusicFadeStart;
		if (elapsed >= _sceneMusicFadeDelay + _sceneMusicFadeDuration) {
			_sceneMusic.close();
			_sceneMusicPath.clear();
			_sceneMusicFading = false;
			return;
		}
		if (elapsed >= _sceneMusicFadeDelay) {
			const auto timeLeft = _sceneMusicFadeDelay + _sceneMusicFadeDuration - elapsed;
			_sceneMusic.setVolume(_sceneMusicFadeVolume * timeLeft / _sceneMusicFadeDuration);
		}
	}
	if (_sceneMusic.endOfVideo()) {
		_sceneMusic.stop();
		if (!_sceneMusic.rewind())
			return;
		_sceneMusic.start();
	}
	while (_sceneMusic.needsUpdate())
		_sceneMusic.decodeNextFrame();
}

bool BlackDahliaEngine::showTaskList(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags, uint16 flag) {
	const auto package = section.join(Common::Path("PUZZLE/P0/PUZZLE.PL"));
	Common::ScopedPtr<Common::SeekableReadStream> drawer(openPuzzleMember(data, package, "C02Z11B.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> paper(openPuzzleMember(data, package, "C02Z11A.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> overlay(openPuzzleMember(data, package, "C02Z11C.BBM"));
	Image::PCXDecoder background, closeup;
	Image::IFFDecoder sheet;
	if (!drawer || !paper || !overlay || !loadSceneImage(*drawer, background) || !loadSceneImage(*paper, closeup) ||
	    !sheet.loadStream(*overlay) || !sheet.getSurface() || sheet.getSurface()->format.bytesPerPixel != 1 ||
	    sheet.getHeader()->masking != 2 || sheet.getHeader()->transparentColor != 255) {
		warning("Black Dahlia: could not decode the task list in %s", package.toString().c_str());
		return false;
	}
	const auto *base = background.getSurface();
	if (base->w > kWidth || base->h > kHeight)
		return false;
	const Common::Point origin((kWidth - base->w) / 2, (kHeight - base->h) / 2);
	const Common::Rect drawerBounds(base->w, base->h);
	const Common::Rect take(246, 174, 410, 240);
	const bool alreadyTaken = flags.getValOrDefault(flag);
	const auto &sheetImage = *sheet.getSurface();
	// P0 constrains the sheet to the line from (174, 84) to (129, 36).
	const int restY = 84, upperY = 36;
	int sheetY = restY;
	int pressY = restY;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	bool reading = false;
	bool dragging = false;
	Common::Point press;
	const auto sheetPosition = [&] { return Common::Point(129 + (sheetY - upperY) * 45 / 48, sheetY); };
	const auto overSheet = [&](const Common::Point &local) {
		const auto pixel = local - sheetPosition();
		return drawerBounds.contains(local) && Common::Rect(sheetImage.w, sheetImage.h).contains(pixel) &&
		       *static_cast<const byte *>(sheetImage.getBasePtr(pixel.x, pixel.y)) != 255;
	};
	const auto canTake = [&](const Common::Point &local) {
		return !alreadyTaken && sheetY < restY && take.contains(local) && !overSheet(local);
	};
	Graphics::ManagedSurface frame(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	Common::Rect viewport = drawerBounds;
	viewport.translate(origin.x, origin.y);
	Graphics::ManagedSurface drawerView(frame, viewport);
	const auto draw = [&] {
		const Image::PCXDecoder &decoder = reading ? closeup : background;
		const auto *image = decoder.getSurface();
		const Common::Point center((kWidth - image->w) / 2, (kHeight - image->h) / 2);
		_system->getPaletteManager()->setPalette(decoder.getPalette());
		frame.clear(0);
		frame.blitFrom(*image, center);
		if (!reading)
			drawerView.transBlitFrom(sheetImage, sheetPosition(), 255);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	draw();
	debug(1, "Black Dahlia: opened the original P0 drawer with the revolver covered");
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			const Common::Point local(event.mouse.x - origin.x, event.mouse.y - origin.y);
			const bool cancel = event.type == Common::EVENT_RBUTTONUP ||
			                    (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE);
			if (cancel || (reading && event.type == Common::EVENT_LBUTTONUP)) {
				if (!reading)
					return true;
				reading = false;
				draw();
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				dragging = false;
			} else if (event.type == Common::EVENT_LBUTTONDOWN && !reading && overSheet(local)) {
				press = local;
				pressY = sheetY;
				dragging = true;
			} else if (event.type == Common::EVENT_MOUSEMOVE) {
				if (dragging) {
					sheetY = CLIP(pressY + local.y - press.y, upperY, restY);
					draw();
				}
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (dragging) {
					reading = ABS(local.x - press.x) <= 1 && ABS(local.y - press.y) <= 1;
					sheetY = reading ? pressY : CLIP(pressY + local.y - press.y, upperY, restY);
					dragging = false;
					draw();
					if (!reading && sheetY < restY)
						debug(1, "Black Dahlia: moved the P0 task list");
				} else if (canTake(local)) {
					flags[flag] = true;
					debug(1, "Black Dahlia: took the revealed P0 revolver");
					return true;
				} else if (!take.contains(local) && !overSheet(local)) {
					return true;
				}
			}
		}
		const auto local = _eventMan->getMousePos() - origin;
		mouse.select(!reading && (dragging || overSheet(local) || canTake(local)) ? 9 : 11);
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

static bool loadTransparentPbm(Common::SeekableReadStream &stream, Graphics::ManagedSurface &image) {
	if (stream.size() < 12 || stream.readUint32BE() != MKTAG('F', 'O', 'R', 'M') ||
	    stream.readUint32BE() != stream.size() - 8 || stream.readUint32BE() != MKTAG('P', 'B', 'M', ' '))
		return false;
	uint16 width = 0, height = 0;
	byte compression = 0;
	while (stream.size() - stream.pos() >= 8) {
		const uint32 type = stream.readUint32BE();
		const uint32 length = stream.readUint32BE();
		const uint32 start = stream.pos();
		if (length > stream.size() - start || (length & 1) > stream.size() - start - length)
			return false;
		if (type == MKTAG('B', 'M', 'H', 'D')) {
			byte header[20];
			if (length != sizeof(header) || stream.read(header, sizeof(header)) != sizeof(header) ||
			    header[8] != 8 || header[9] != 2 || header[10] > 1 || READ_BE_UINT16(header + 12) != 255)
				return false;
			width = READ_BE_UINT16(header);
			height = READ_BE_UINT16(header + 2);
			compression = header[10];
		} else if (type == MKTAG('B', 'O', 'D', 'Y')) {
			if (!width || !height || width > kWidth || height > kHeight)
				return false;
			// These PBM rows include an even-width pad byte even when compressed.
			const uint pitch = (width + 1) & ~1;
			Common::Array<byte> pixels;
			pixels.resize(pitch * height);
			Common::SeekableSubReadStream body(&stream, start, start + length);
			Common::PackBitsReadStream packed(body);
			Common::ReadStream &data = compression ? static_cast<Common::ReadStream &>(packed) : body;
			if (data.read(pixels.data(), pixels.size()) != pixels.size())
				return false;
			image.create(width, height, Graphics::PixelFormat::createFormatCLUT8());
			for (uint row = 0; row < height; ++row)
				memcpy(image.getBasePtr(0, row), pixels.data() + row * pitch, width);
			return true;
		}
		if (!stream.seek(start + length + (length & 1)))
			return false;
	}
	return false;
}

static const char kLightTablePresetKey[] = "leadhead";

static bool readLightTablePreset(Common::FSDirectory &data, const Common::Path &section,
                                 Common::Array<Common::Point> &positions) {
	Common::File file;
	if (!file.open(section.join("PUZZLE/P8/P8.INI"), data))
		return false;

	bool startSection = false;
	bool seen[kLightTablePieces] = {};
	uint count = 0;
	Common::Array<Common::Point> preset;
	preset.resize(kLightTablePieces);
	while (!file.eos()) {
		Common::String line = file.readLine();
		line.trim();
		if (line.empty() || line[0] == ';')
			continue;
		if (line[0] == '[') {
			if (startSection)
				break;
			startSection = line.equalsIgnoreCase("[START]");
			continue;
		}
		if (!startSection)
			continue;

		uint id, row, column;
		char trailing;
		if (sscanf(line.c_str(), "piece %3u = { %5u , %5u } %c", &id, &row, &column, &trailing) != 3 ||
		    id >= kLightTablePieces || seen[id] || row >= kHeight - 1 || column >= kWidth - 1)
			return false;
		seen[id] = true;
		preset[id] = Common::Point(column, row);
		++count;
	}
	if (count != kLightTablePieces)
		return false;
	positions = Common::move(preset);
	return true;
}

bool BlackDahliaEngine::showLightTable(Common::FSDirectory &data, const Common::Path &section, bool red, bool verifyOnly) {
	// Windows VA 0x497508 stores row, column pairs for both modes.
	static const Common::Point starts[kLightTablePieces] = {
		{278, 25}, {241, 45}, {267, 61}, {292, 39}, {330, 64}, {199, 83},
		{249, 120}, {276, 121}, {322, 114}, {334, 99}, {228, 141}, {261, 143},
		{297, 159}, {316, 139}, {333, 139}, {282, 188}, {127, 82}, {117, 136},
		{452, 40}, {214, 164}, {105, 153}, {53, 225}, {327, 395}, {53, 137},
		{545, 197}, {283, 358}, {409, 227}, {159, 29}, {245, 202}, {375, 30},
		{139, 371}, {469, 317}, {94, 389}, {445, 350}, {54, 279}, {449, 183},
		{421, 313}, {108, 36}, {53, 174}, {53, 328}, {532, 137}, {520, 360},
		{139, 420}, {204, 387}, {58, 47}, {527, 263}, {503, 412}, {412, 107},
		{431, 27}, {523, 45}, {471, 94}, {499, 172}, {496, 220}, {504, 282},
		{444, 245}, {537, 163}, {386, 376}, {208, 24}, {53, 410}, {460, 398},
		{83, 104}
	};
	static const byte redPieces[] = {
		1, 2, 5, 6, 7, 8, 9, 19, 21, 22, 23, 24, 25, 27, 28,
		35, 36, 37, 38, 39, 41, 42, 49, 50, 52, 53, 54, 56, 57, 60
	};

	const auto package = section.join("PUZZLE/P8/PUZZLE.PL");
	Common::ScopedPtr<Common::SeekableReadStream> backdrop(openPuzzleMember(data, package, red ? "P8_REDBG.PCX" : "P8_BG.PCX"));
	Image::PCXDecoder background;
	if (!backdrop || !loadSceneImage(*backdrop, background))
		return false;
	debug(1, "Black Dahlia: decoded light-table background (%s)", red ? "red" : "normal");
	const auto *base = background.getSurface();
	const auto palette = background.getPalette();
	if (palette.size() != 256)
		return false;
	Common::Array<byte> lookup;
	if (!red) {
		Common::ScopedPtr<Common::SeekableReadStream> shades(openPuzzleMember(data, package, "P8.TBL"));
		lookup.resize(32 * 32 * 32);
		if (!shades || shades->size() != lookup.size() || shades->read(lookup.data(), lookup.size()) != lookup.size())
			return false;
	}

	Common::Array<Graphics::ManagedSurface> fragments;
	fragments.resize(kLightTablePieces);
	const uint count = red ? ARRAYSIZE(redPieces) : kLightTablePieces;
	for (uint i = 0; i < count; ++i) {
		const uint id = red ? redPieces[i] : i;
		const auto name = Common::String::format(red ? "P8_RED%u.BBM" : "P8_B%u.BBM", id);
		Common::ScopedPtr<Common::SeekableReadStream> stream(openPuzzleMember(data, package, name));
		if (!stream || !loadTransparentPbm(*stream, fragments[id])) {
			warning("Black Dahlia: could not decode light-table fragment %s", name.c_str());
			return false;
		}
	}

	Common::Array<Common::Point> positions = _lightTablePieces;
	if (positions.empty()) {
		for (const auto &position : starts)
			positions.push_back(position);
	}
	const Common::Rect table(53, 24, 590, 450);
	Graphics::ManagedSurface frame(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	debug(1, "Black Dahlia: composing the light table");
	int held = -1;
	Common::Point grab;
	const auto paintPiece = [&](uint id) {
		const auto &piece = fragments[id];
		const auto position = positions[id] + Common::Point(red ? 1 : 0, red ? 1 : 0);
		for (int y = 0; y < piece.h && position.y + y < frame.h; ++y) {
			const auto *source = static_cast<const byte *>(piece.getBasePtr(0, y));
			auto *target = static_cast<byte *>(frame.getBasePtr(position.x, position.y + y));
			for (int x = 0; x < piece.w && position.x + x < frame.w; ++x) {
				const byte value = source[x];
				if (value == 255)
					continue;
				if (!red && value >= 253) {
					const byte *rgb = palette.data() + target[x] * 3;
					const auto shade = [value](byte channel) {
						const uint sixBits = channel >> 2;
						return value == 253 ? sixBits >> 2 : ((sixBits >> 2) + (sixBits >> 1)) >> 1;
					};
					target[x] = lookup[(shade(rgb[0]) << 10) | (shade(rgb[1]) << 5) | shade(rgb[2])];
				} else {
					target[x] = value;
				}
			}
		}
	};
	const auto draw = [&] {
		frame.clear(0);
		frame.blitFrom(*base, Common::Point());
		for (uint i = 0; i < count; ++i) {
			const uint id = red ? redPieces[i] : i;
			if (int(id) != held)
				paintPiece(id);
		}
		if (held >= 0)
			paintPiece(held);
		_system->getPaletteManager()->setPalette(palette);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto hit = [&](const Common::Point &point) {
		for (int i = kLightTablePieces - 1; i >= 0; --i) {
			const auto &piece = fragments[i];
			const auto pixel = point - positions[i];
			if (pixel.x >= 0 && pixel.y >= 0 && pixel.x < piece.w && pixel.y < piece.h &&
			    *static_cast<const byte *>(piece.getBasePtr(pixel.x, pixel.y)) < 253)
				return i;
		}
		return -1;
	};
	const auto movePiece = [&](const Common::Point &point) {
		const auto &piece = fragments[held];
		positions[held] = Common::Point(CLIP(point.x - grab.x, int(table.left), table.right - piece.w),
		                               CLIP(point.y - grab.y, int(table.top), table.bottom - piece.h));
		draw();
	};
	Audio::SoundHandle glass;
	Common::RandomSource soundChoice("blackdahlia-light-table");
	const auto playGlass = [&] {
		const auto name = Common::String::format("P8_GL%u.WAV", soundChoice.getRandomNumberRng(1, 3));
		auto *sample = openPuzzleMember(data, package, name);
		auto *wave = sample ? Audio::makeWAVStream(sample, DisposeAfterUse::YES) : nullptr;
		if (wave) {
			_mixer->stopHandle(glass);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &glass, wave);
		}
	};
	draw();
	if (verifyOnly) {
		if (red) {
			debug(1, "Black Dahlia: drew all %u red light-table fragments", count);
			return true;
		}
		for (int y = table.top; y < table.bottom && held < 0; ++y) {
			for (int x = table.left; x < table.right && held < 0; ++x) {
				const Common::Point point(x, y);
				held = hit(point);
				if (held >= 0) {
					grab = point - positions[held];
					movePiece(point + Common::Point(20, 20));
				}
			}
		}
		if (held < 0 || positions[held] == (_lightTablePieces.empty() ? starts[held] : _lightTablePieces[held]))
			return false;
		_lightTablePieces = Common::move(positions);
		debug(1, "Black Dahlia: moved a light-table fragment using the original mask and bounds");
		return true;
	}

	uint presetKey = 0;
	bool closed = false;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_RBUTTONUP ||
			    (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)) {
				closed = true;
			} else if (red) {
				closed = event.type == Common::EVENT_LBUTTONUP;
			} else if (event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat) {
				const uint16 key = event.kbd.ascii;
				if (key != kLightTablePresetKey[presetKey])
					presetKey = 0;
				if (key == kLightTablePresetKey[presetKey] && ++presetKey == ARRAYSIZE(kLightTablePresetKey) - 1) {
					presetKey = 0;
					if (readLightTablePreset(data, section, positions)) {
						held = -1;
						draw();
						debug(1, "Black Dahlia: aligned light-table fragments from P8.INI");
					} else {
						warning("Black Dahlia: could not read the original P8.INI positions");
					}
				}
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				held = hit(event.mouse);
				if (held >= 0) {
					grab = event.mouse - positions[held];
					playGlass();
				}
			} else if (event.type == Common::EVENT_MOUSEMOVE) {
				if (held >= 0)
					movePiece(event.mouse);
				else
					mouse.select(hit(event.mouse) >= 0 ? 9 : table.contains(event.mouse) ? 23 : 11);
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (held >= 0) {
					movePiece(event.mouse);
					held = -1;
					draw();
				} else {
					closed = !table.contains(event.mouse);
				}
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(glass);
	if (!red && !shouldQuit())
		_lightTablePieces = Common::move(positions);
	return !shouldQuit();
}

bool BlackDahliaEngine::showSatchel(Common::FSDirectory &data, const Common::Path &section, uint16 photoFlag,
                                   AgesFlags &flags, bool verifyOnly) {
	const auto package = section.join("PUZZLE/P7/PUZZLE.PL");
	const auto load = [&](const Common::String &name, Image::PCXDecoder &image) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(openPuzzleMember(data, package, name));
		return stream && loadSceneImage(*stream, image);
	};
	Image::PCXDecoder background, portrait;
	ScriptMouse mouse(data);
	if (!load("SATCHEL.PCX", background) || !load("MOB_PIC.PCX", portrait) || !mouse.showDefault() ||
	    background.getSurface()->w != kWidth || background.getSurface()->h != kHeight ||
	    portrait.getSurface()->w != kWidth || portrait.getSurface()->h != kHeight)
		return false;

	struct Paper {
		Graphics::ManagedSurface image;
		Common::Point position;
		byte transparent;
	};
	constexpr int kPhoto = 8;
	const Common::Rect area(0, 63, kWidth, 455);
	Paper papers[kPhoto + 1];
	Common::Array<int> stack;
	for (int i = kPhoto; i >= 0; --i) {
		Image::PCXDecoder image;
		if (!load(Common::String::format("P7_B%d.PCX", i), image))
			return false;
		auto &paper = papers[i];
		paper.image.copyFrom(*image.getSurface());
		paper.position = Common::Point(i >= 5 ? 290 : 30, 75);
		paper.transparent = *static_cast<const byte *>(paper.image.getBasePtr(0, 0));
		if (i != kPhoto || !flags.getValOrDefault(photoFlag))
			stack.push_back(i);
	}

	Graphics::ManagedSurface frame;
	bool viewingPhoto = false;
	const auto draw = [&]() {
		if (viewingPhoto) {
			_system->getPaletteManager()->setPalette(portrait.getPalette());
			const auto *photo = portrait.getSurface();
			_system->copyRectToScreen(photo->getPixels(), photo->pitch, 0, 0, kWidth, kHeight);
		} else {
			frame.copyFrom(*background.getSurface());
			for (const int index : stack) {
				const auto &paper = papers[index];
				const int bottom = MIN(int(area.bottom), paper.position.y + paper.image.h);
				const int right = MIN(int(area.right), paper.position.x + paper.image.w);
				for (int y = MAX(int(area.top), int(paper.position.y)); y < bottom; ++y) {
					const auto *source = static_cast<const byte *>(paper.image.getBasePtr(0, y - paper.position.y));
					auto *row = static_cast<byte *>(frame.getBasePtr(0, y));
					for (int x = MAX(int(area.left), int(paper.position.x)); x < right; ++x) {
						const byte pixel = source[x - paper.position.x];
						if (pixel != paper.transparent)
							row[x] = pixel;
					}
				}
			}
			_system->getPaletteManager()->setPalette(background.getPalette());
			_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, kWidth, kHeight);
		}
		_system->updateScreen();
	};
	const auto covers = [&](const Paper &paper, const Common::Point &point) {
		const Common::Point local = point - paper.position;
		return Common::Rect(paper.image.w, paper.image.h).contains(local) &&
		       *static_cast<const byte *>(paper.image.getBasePtr(local.x, local.y)) != paper.transparent;
	};
	const auto pick = [&](const Common::Point &point) {
		if (area.contains(point)) {
			for (int i = int(stack.size()) - 1; i >= 0; --i) {
				if (covers(papers[stack[i]], point))
					return i;
			}
		}
		return -1;
	};
	const auto move = [&](int index, const Common::Point &position) {
		auto &paper = papers[index];
		paper.position = Common::Point(CLIP(int(position.x), 0, kWidth - paper.image.w),
		                              CLIP(int(position.y), int(area.top), area.bottom - paper.image.h));
	};
	const auto lift = [&](int slot) {
		const int index = stack[slot];
		stack.remove_at(slot);
		if (index == kPhoto) {
			flags[photoFlag] = true;
			viewingPhoto = true;
		} else {
			stack.push_back(index);
		}
		return index;
	};

	draw();
	if (verifyOnly) {
		if (flags.getValOrDefault(photoFlag))
			return stack.size() == kPhoto && stack.front() != kPhoto;
		const auto &photo = papers[kPhoto];
		for (int y = photo.position.y; y < photo.position.y + photo.image.h / 2; ++y) {
			for (int x = photo.position.x; x < photo.position.x + photo.image.w; ++x) {
				const Common::Point point(x, y);
				int slot = pick(point);
				if (slot < 0 || stack[slot] == kPhoto || !covers(photo, point))
					continue;
				while (slot >= 0 && stack[slot] != kPhoto) {
					move(lift(slot), Common::Point(0, area.bottom));
					slot = pick(point);
				}
				if (slot < 0 || lift(slot) != kPhoto)
					return false;
				draw();
				debug(1, "Black Dahlia: verified uncovering, selecting and displaying the satchel photograph");
				return viewingPhoto && flags.getValOrDefault(photoFlag);
			}
		}
		return false;
	}

	int held = -1;
	Common::Point grip;
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				if (!viewingPhoto)
					return true;
				viewingPhoto = false;
				draw();
			} else if (viewingPhoto) {
				if (event.type == Common::EVENT_LBUTTONDOWN) {
					viewingPhoto = false;
					draw();
				}
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				const int slot = pick(event.mouse);
				if (slot >= 0) {
					const int index = lift(slot);
					if (index != kPhoto) {
						held = index;
						grip = event.mouse - papers[index].position;
					}
					draw();
				} else if (!area.contains(event.mouse)) {
					return true;
				}
			} else if (event.type == Common::EVENT_MOUSEMOVE) {
				if (held >= 0) {
					move(held, event.mouse - grip);
					draw();
				} else {
					mouse.select(pick(event.mouse) >= 0 ? 9 : area.contains(event.mouse) ? 23 : 11);
				}
			} else if (event.type == Common::EVENT_LBUTTONUP && held >= 0) {
				move(held, event.mouse - grip);
				held = -1;
				draw();
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::showTelephone(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                     const AgesBlock &phone, const char *testDial, const char *testReply) {
	using Action = AgesEntryAction;
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult init;
	if (!script.executeViewInit(phone, {}, flags, scenes, init) || init.view || !init.script.empty())
		return false;

	Common::Array<uint> keys, exits;
	uint16 dialCommand = 0;
	for (uint i = 0; i < phone.events.size(); ++i) {
		const auto &event = phone.events[i];
		if (event.kind != 8 && event.kind != 9)
			continue;
		AgesFlags probeFlags = flags;
		AgesSceneFlags probeScenes = scenes;
		AgesEntryResult plan;
		if (!script.executeViewEvent(phone, i, probeFlags, probeScenes, plan) || plan.view || !plan.script.empty()) {
			warning("Black Dahlia: could not read phone event at 0x%x", event.offset);
			return false;
		}
		if (event.kind == 8 && plan.actions.size() == 1 && plan.actions[0].kind == Action::kDialTelephone)
			dialCommand = plan.actions[0].first;
		else if (event.kind == 9 && !plan.actions.empty() && plan.actions.back().kind == Action::kCloseDetail &&
		         (plan.actions.size() == 1 ||
		          (plan.actions.size() == 2 && plan.actions[0].kind == Action::kSetNextNode)))
			exits.push_back(i);
		else if (event.kind == 9 && plan.actions.size() == 2 &&
		         plan.actions[0].kind == Action::kStopSample &&
		         (plan.actions[1].kind == Action::kPlayOverlayMovie || plan.actions[1].kind == Action::kPlayMovie))
			keys.push_back(i);
		else
			return false;
	}
	if (!dialCommand || keys.size() != 10 || exits.empty())
		return false;

	Image::PCXDecoder background;
	ScriptMouse mouse(data);
	if (!loadSceneImage(data, section.appendComponent(phone.media), background) || !mouse.showDefault())
		return false;
	const auto *image = background.getSurface();
	const Common::Point origin((kWidth - image->w) / 2, (kHeight - image->h) / 2);
	const auto draw = [&] {
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(image->getPixels(), image->pitch, origin.x, origin.y, image->w, image->h);
		_system->updateScreen();
	};
	const auto bounds = [&](uint index) { return script.getHotspotBounds(phone.events[index], true); };
	struct PhoneAudio {
		Audio::Mixer *mixer;
		Audio::SoundHandle tone, speech;
		~PhoneAudio() {
			mixer->stopHandle(tone);
			mixer->stopHandle(speech);
		}
	} audio{_mixer, {}, {}};

	const auto playKey = [&](const Action &action) {
		Video::SmackerDecoder video;
		const Common::Point position = kSceneHotspotOrigin + Common::Point(action.first, action.second);
		if (!openSmacker(data, section.appendComponent(action.media), video) ||
		    position.x < 0 || position.y < 0 ||
		    position.x + video.getWidth() > kWidth || position.y + video.getHeight() > kHeight)
			return false;
		video.start();
		uint frames = 0;
		while (!video.endOfVideo() && !shouldQuit()) {
			if (!video.needsUpdate()) {
				_system->delayMillis(5);
				continue;
			}
			const auto *frame = video.decodeNextFrame();
			if (!frame)
				return false;
			if (video.hasDirtyPalette())
				_system->getPaletteManager()->setPalette(video.getPalette(), 0, 256);
			_system->copyRectToScreen(frame->getPixels(), frame->pitch, position.x, position.y, frame->w, frame->h);
			_system->updateScreen();
			++frames;
		}
		draw();
		return frames && !shouldQuit();
	};
	bool closed = false;
	const auto play = [&](const AgesEntryResult &plan) {
		if (plan.view || !plan.script.empty())
			return false;
		for (const auto &action : plan.actions) {
			switch (action.kind) {
			case Action::kPlaySample:
				// INIT registers the sample before starting its loop.
				break;
			case Action::kStopSample:
				_mixer->stopHandle(audio.tone);
				break;
			case Action::kPlayLoop:
			case Action::kPlaySpeech: {
				auto *stream = data.createReadStreamForMember(section.appendComponent(action.media));
				auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
				if (!wave)
					return false;
				if (action.kind == Action::kPlayLoop) {
					_mixer->stopHandle(audio.tone);
					_mixer->playStream(Audio::Mixer::kSFXSoundType, &audio.tone, Audio::makeLoopingAudioStream(wave, 0));
				} else {
					_mixer->playStream(Audio::Mixer::kSpeechSoundType, &audio.speech, wave);
					while (_mixer->isSoundHandleActive(audio.speech) && !interrupted()) {
						updateSceneMusic();
						_system->updateScreen();
						_system->delayMillis(10);
					}
					_mixer->stopHandle(audio.speech);
				}
				break;
			}
			case Action::kPlayOverlayMovie:
				if (!playKey(action))
					return false;
				break;
			case Action::kPlayMovie: {
				const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
				if (path.empty() || !playSceneMovie(data, path, nullptr, action.subtitle))
					return false;
				draw();
				break;
			}
			case Action::kSetSubtitle:
				setSubtitleTiming(action.first);
				break;
			case Action::kSetNextNode:
				// The containing fixed view selects the next panorama after returning.
				break;
			case Action::kCloseDetail:
				closed = true;
				break;
			default:
				return false;
			}
		}
		return !shouldQuit();
	};
	draw();
	debug(1, "Black Dahlia: opened telephone keypad %s", phone.media.c_str());
	if (!play(init))
		return false;
	Common::RandomSource replyRandom("blackdahlia-phone");
	Common::String digits;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		if (testDial) {
			event.type = Common::EVENT_KEYDOWN;
			event.kbd.keycode = *testDial ? Common::KeyCode(*testDial++) : Common::KEYCODE_ESCAPE;
		} else if (!_eventMan->pollEvent(event)) {
			mouse.advance(_system->getMillis());
			_system->updateScreen();
			_system->delayMillis(10);
			continue;
		}
		int digit = -1;
		if (event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat) {
			const auto key = event.kbd.keycode;
			if (key == Common::KEYCODE_ESCAPE)
				closed = true;
			else if (key >= Common::KEYCODE_0 && key <= Common::KEYCODE_9)
				digit = key - Common::KEYCODE_0;
			else if (key >= Common::KEYCODE_KP0 && key <= Common::KEYCODE_KP9)
				digit = key - Common::KEYCODE_KP0;
		} else if (event.type == Common::EVENT_LBUTTONUP || event.type == Common::EVENT_MOUSEMOVE) {
			const Common::Point local = event.mouse - kSceneHotspotOrigin;
			for (uint i = 0; i < keys.size(); ++i) {
				if (bounds(keys[i]).contains(local)) {
					digit = i;
					break;
				}
			}
			const auto exit = Common::find_if(exits.begin(), exits.end(), [&](uint index) { return bounds(index).contains(local); });
			if (event.type == Common::EVENT_MOUSEMOVE) {
				if (digit >= 0)
					mouse.select(script.getHotspotCursor(phone.events[keys[digit]]));
				else if (exit != exits.end())
					mouse.select(script.getHotspotCursor(phone.events[*exit]));
				else
					mouse.showDefault();
				continue;
			}
			debug(2, "Black Dahlia: telephone click at (%d,%d), digit %d", event.mouse.x, event.mouse.y, digit);
			closed = digit < 0 && exit != exits.end();
		} else if (event.type == Common::EVENT_RBUTTONUP) {
			closed = true;
		}
		if (digit < 0)
			continue;
		AgesEntryResult key, response;
		if (!script.executeViewEvent(phone, keys[digit], flags, scenes, key) || !play(key))
			return false;
		debug(1, "Black Dahlia: telephone dialed %d", digit);
		digits += char('0' + digit);
		if (digits.size() == 6) {
			// The native handler selects one of the three six-digit tables at 0x497474.
			const char *number = dialCommand == 4 ? "267259" : dialCommand == 16 ? "425637" : "267404";
			const bool connected = digits == number;
			if (dialCommand == 90 && digits == "267401")
				flags[301] = true;
			AgesCall prompt;
			if (!script.executeSignal(phone, connected ? "good_call" : "bad_call", replyRandom.getRandomNumber(65535),
			                          flags, scenes, response, &prompt))
				return false;
			if (prompt.kind == AgesCall::kTextPrompt) {
				if (response.actions.empty() || response.actions.back().kind != Action::kPromptText)
					return false;
				const auto label = response.actions.back().media;
				const uint16 style = response.actions.back().first;
				response.actions.pop_back();
				if (!play(response))
					return false;
				Common::String reply;
				if (!showTextPrompt(data, label, style, reply, testReply) ||
				    !script.resumeCall(phone, prompt, flags, scenes, response, nullptr, &reply))
					return false;
				draw();
			}
			if (!play(response))
				return false;
			digits.clear();
		}
	}
	if (!closed)
		return false;
	_flags = Common::move(flags);
	_sceneFlags = Common::move(scenes);
	return true;
}

bool BlackDahliaEngine::visitDepotPhone(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                      const AgesBlock &view, const AgesPanorama &current, AgesPanorama &next,
                                      const char *testDial, const char *testReply) {
	using Action = AgesEntryAction;
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult init;
	Image::PCXDecoder image;
	ScriptMouse mouse(data);
	if (!script.executeViewInit(view, {}, flags, scenes, init) || init.view || !init.script.empty() ||
	    init.actions.size() != 2 || init.actions[0].kind != Action::kBlackPalette || init.actions[1].kind != Action::kClearScreen ||
	    !loadSceneImage(data, current.media, image, true, 768) || !mouse.showDefault())
		return false;
	const auto *surface = image.getSurface();
	// Native type 4 blits a flat crop into the same window as the cylindrical views.
	const int width = MIN(kPanoramaWidth, int(surface->w));
	const int height = MIN(kPanoramaHeight, int(surface->h));
	const int maxX = surface->w - width;
	const int maxY = surface->h - height;
	const Common::Point origin((kWidth - width) / 2, (kHeight - height) / 2);
	const Common::Rect viewport(origin.x, origin.y, origin.x + width, origin.y + height);
	const Common::Point crop(CLIP(current.horizontalOffset + origin.x, 0, maxX),
	                         current.verticalOffset < 0 ? maxY / 2 : CLIP(current.verticalOffset, 0, maxY));
	const auto draw = [&]() {
		_system->getPaletteManager()->setPalette(image.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(surface->getBasePtr(crop.x, crop.y), surface->pitch, origin.x, origin.y, width, height);
		_system->updateScreen();
	};
	const auto interact = [&](uint index) {
		AgesEntryResult result;
		AgesCall call;
		if (!script.executeViewEvent(view, index, flags, scenes, result, &call) || !result.script.empty())
			return false;
		if (call.kind == AgesCall::kDetail) {
			const auto *detail = script.findDetail(call.target);
			if (!detail || !detail->name.equalsIgnoreCase("phone") || result.actions.size() != 2 ||
			    result.actions[0].kind != Action::kBlackPalette || result.actions[1].kind != Action::kClearScreen)
				return false;
			AgesFlags previousFlags = Common::move(_flags);
			AgesSceneFlags previousScenes = Common::move(_sceneFlags);
			_flags = Common::move(flags);
			_sceneFlags = Common::move(scenes);
			const bool opened = showTelephone(data, section, script, *detail, testDial, testReply);
			flags = Common::move(_flags);
			scenes = Common::move(_sceneFlags);
			_flags = Common::move(previousFlags);
			_sceneFlags = Common::move(previousScenes);
			if (!opened || !script.resumeCall(view, call, flags, scenes, result) || !result.script.empty())
				return false;
		} else if (call.kind != AgesCall::kNone) {
			return false;
		}
		if (result.view) {
			if (result.view->kind != 3 || result.actions.size() != 1 || result.actions[0].kind != Action::kSetNextNode)
				return false;
			const auto target = resolveDiscFile(data, section, listDiscSections(data), result.view->media, false);
			if (target.empty())
				return false;
			next = {current.script, target, result.view->offset, int(result.actions[0].second) - kWidth / 2};
			next.verticalOffset = result.actions[0].first;
		} else if (result.actions.size() != 3 || result.actions[0].kind != Action::kBlackPalette ||
		           result.actions[1].kind != Action::kClearScreen || result.actions[2].kind != Action::kRefreshView) {
			return false;
		}
		_flags = flags;
		_sceneFlags = scenes;
		draw();
		return true;
	};

	draw();
	debug(1, "Black Dahlia: entered fixed view %s at (%d,%d), %dx%d from (%d,%d)",
	      view.name.c_str(), origin.x, origin.y, width, height, crop.x, crop.y);
	if (testDial)
		return interact(1);
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return interact(2);
			if (event.type != Common::EVENT_MOUSEMOVE && event.type != Common::EVENT_LBUTTONUP)
				continue;
			if (!viewport.contains(event.mouse)) {
				if (event.type == Common::EVENT_MOUSEMOVE)
					mouse.showDefault();
				continue;
			}
			const Common::Point source = event.mouse - origin + crop;
			bool hit = false;
			for (uint index = 0; index < view.events.size(); ++index) {
				if (!script.getHotspotBounds(view.events[index], true).contains(source))
					continue;
				hit = true;
				if (event.type == Common::EVENT_MOUSEMOVE)
					mouse.select(script.getHotspotCursor(view.events[index]));
				else if (!interact(index) || !next.script.empty())
					return !next.script.empty();
				break;
			}
			if (!hit && event.type == Common::EVENT_MOUSEMOVE)
				mouse.showDefault();
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

static bool isConductorDeskDetail(const AgesBlock &detail) {
	return detail.kind == 0 && (detail.name.equalsIgnoreCase("t02_desk") ||
	                           detail.name.equalsIgnoreCase("t02z1a") || detail.name.equalsIgnoreCase("t02_room_assign"));
}

static bool isTrainDoorDetail(const AgesBlock &detail) {
	return detail.kind == 2 && (detail.name.equalsIgnoreCase("t04doors") || detail.name.equalsIgnoreCase("winslow_door"));
}

static bool isWinslowCrateDetail(const AgesBlock &detail) {
	return detail.kind == 2 && detail.name.equalsIgnoreCase("winslow_crate");
}

static bool isWinslowCabinDetail(const AgesBlock &detail) {
	return detail.kind == 0 && (detail.media.equalsIgnoreCase("t05z1a.tsh") || detail.media.equalsIgnoreCase("t05z4a.smk"));
}

static bool isLosAngelesPhone(const AgesBlock &detail) {
	return detail.kind == 1 && detail.name.equalsIgnoreCase("phone_code") && detail.media.equalsIgnoreCase("l01s2.smk");
}

static bool isWarehouseMovie(const AgesBlock &view) {
	return view.kind == 1 && (view.media.equalsIgnoreCase("l02h.smk") ||
	                         view.media.equalsIgnoreCase("l02b.smk") || view.media.equalsIgnoreCase("l02r.smk"));
}

static bool isFreightOfficeDetail(const AgesBlock &detail) {
	return detail.media.hasPrefixIgnoreCase("l03z") ||
	       (detail.kind == 2 && detail.name.equalsIgnoreCase("memo") && detail.offset == 0x13c3);
}

static bool isLosAngelesMuseumDetail(const AgesBlock &detail) {
	return detail.media.hasPrefixIgnoreCase("l06z") ||
	       (detail.media.hasPrefixIgnoreCase("l06d") && detail.name.hasPrefixIgnoreCase("drawer")) ||
	       (detail.kind == 2 && detail.name.equalsIgnoreCase("nsdrawer1"));
}

static bool isLosAngelesPassDetail(const AgesBlock &detail) {
	return detail.media.equalsIgnoreCase("l08z1.pcx") || detail.media.equalsIgnoreCase("l08z1b.pcx");
}

static bool isLosAngelesHallDoor(const AgesBlock &detail) {
	return detail.kind == 2 && detail.name.equalsIgnoreCase("do_door") && detail.offset == 0x0825;
}

static bool isLosAngelesRoomDetail(const AgesBlock &detail) {
	return detail.media.hasPrefixIgnoreCase("l12z");
}

static bool isLosAngelesLockerDetail(const AgesBlock &detail) {
	return detail.media.hasPrefixIgnoreCase("l14z") ||
	       (detail.kind == 2 && detail.name.equalsIgnoreCase("es_locker"));
}

static bool isLosAngelesStudioDetail(const AgesBlock &detail) {
	return detail.media.equalsIgnoreCase("l16z1.pcx") || detail.media.equalsIgnoreCase("l16z1a.pcx");
}

static bool isLosAngelesEvidenceDetail(const AgesBlock &detail) {
	return detail.media.hasPrefixIgnoreCase("l17z") || detail.media.hasPrefixIgnoreCase("l18z") ||
	       detail.media.hasPrefixIgnoreCase("l21z") ||
	       (detail.kind == 2 && detail.name.equalsIgnoreCase("trash") && detail.offset == 0x286f);
}

static bool isBurningHouseDetail(const AgesBlock &detail) {
	return detail.media.hasPrefixIgnoreCase("l20z") || detail.media.hasPrefixIgnoreCase("l20c") ||
	       (detail.kind == 2 && detail.offset == 0x1c0a && detail.name.equalsIgnoreCase("cabinet3"));
}

static bool isOfficeCabinetDetail(const AgesBlock &detail) {
	return detail.kind == 0 && (detail.name.equalsIgnoreCase("c02_cabinet") ||
	                            detail.name.equalsIgnoreCase("inside_cabinet") ||
	                            detail.name.equalsIgnoreCase("straus_letter") ||
	                            detail.name.equalsIgnoreCase("sullivan_memo"));
}

static bool isCryptObjectDetail(const AgesBlock &detail) {
	return detail.name.hasPrefixIgnoreCase("e07h3z") ||
	       detail.name.equalsIgnoreCase("e08mid") || detail.name.equalsIgnoreCase("e08mid1") ||
	       detail.name.equalsIgnoreCase("e08mid3") || detail.name.equalsIgnoreCase("e10z1") ||
	       detail.name.equalsIgnoreCase("e10z2") || detail.name.equalsIgnoreCase("e10z3");
}

bool BlackDahliaEngine::showScriptDetail(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                        const AgesBlock &detail, const Common::Point *testClick, uint depth, int testEvent) {
	if (depth >= 16)
		return false;
	if (detail.kind == 0 && detail.name.equalsIgnoreCase("dresser_lock"))
		return showDresserLock(data, section, script, detail, testClick != nullptr, depth);
	if (detail.kind == 0 && detail.name.equalsIgnoreCase("phone"))
		return showTelephone(data, section, script, detail, testClick ? "" : nullptr);
	if (detail.kind == 0 && detail.name.equalsIgnoreCase("gun_drawer")) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		for (uint i = 0; i < detail.events.size(); ++i) {
			if (detail.events[i].kind != 8)
				continue;
			using Action = AgesEntryAction;
			if (!script.executeViewEvent(detail, i, flags, scenes, result) || result.view || !result.script.empty() ||
			    result.actions.size() != 2 || result.actions[0].kind != Action::kShowTaskList ||
			    result.actions[1].kind != Action::kCloseDetail || !showTaskList(data, section, flags, result.actions[0].first))
				return false;
			_flags = Common::move(flags);
			_sceneFlags = Common::move(scenes);
			return true;
		}
		return false;
	}
	if (isConductorDeskDetail(detail) || isWinslowCabinDetail(detail) || isLosAngelesPhone(detail) ||
	    isFreightOfficeDetail(detail) || isLosAngelesMuseumDetail(detail) || isLosAngelesPassDetail(detail) ||
	    isLosAngelesRoomDetail(detail) || isLosAngelesLockerDetail(detail) || isLosAngelesStudioDetail(detail) ||
	    isLosAngelesEvidenceDetail(detail) || isBurningHouseDetail(detail) || isOfficeCabinetDetail(detail) ||
	    isCryptObjectDetail(detail) ||
	    detail.media.equalsIgnoreCase("l02z1.pcx") ||
	    detail.kind == 2 || (detail.kind == 0 && (detail.name.equalsIgnoreCase("police_report") ||
	                                          detail.name.equalsIgnoreCase("holy_card") ||
	                                          detail.name.equalsIgnoreCase("counter") ||
	                                          detail.name.equalsIgnoreCase("wolf_tooth") ||
	                                          detail.name.equalsIgnoreCase("floorboard") ||
	                                          detail.name.equalsIgnoreCase("lockbox") ||
	                                          detail.name.equalsIgnoreCase("vase_mid") ||
	                                          detail.name.equalsIgnoreCase("safe") ||
	                                          detail.name.equalsIgnoreCase("seal_puzzle") ||
	                                          detail.name.equalsIgnoreCase("book3") ||
	                                          detail.name.equalsIgnoreCase("turntable_zoom") ||
	                                          detail.name.hasPrefixIgnoreCase("c31z") ||
	                                          detail.name.equalsIgnoreCase("raven_book") ||
	                                          detail.name.equalsIgnoreCase("raven_feather") ||
	                                          detail.name.equalsIgnoreCase("level_4_pass") ||
	                                          detail.name.equalsIgnoreCase("armoir") ||
	                                          detail.name.equalsIgnoreCase("armoir_handle") ||
	                                          detail.name.equalsIgnoreCase("armoir_inside") ||
	                                          detail.name.equalsIgnoreCase("armoir_mid1_2") ||
	                                          detail.name.equalsIgnoreCase("e13z7") ||
	                                          detail.name.equalsIgnoreCase("porter_station") ||
	                                          detail.name.equalsIgnoreCase("baggage_chart") ||
	                                          detail.name.equalsIgnoreCase("baggage_chart2") ||
	                                          detail.name.equalsIgnoreCase("train_map2") ||
	                                          detail.name.equalsIgnoreCase("get_string") ||
	                                          detail.name.equalsIgnoreCase("ashes"))))
		return showPagedDocument(data, section, script, detail, testClick != nullptr, depth);
	const bool still = isLocalName(detail.media, ".pcx");
	if (!still && !isLocalName(detail.media, ".ssk") && !isLocalName(detail.media, ".smk"))
		return false;
	Common::Array<Common::Rect> exits;
	Common::Array<uint> interactive;
	for (uint i = 0; i < detail.events.size(); ++i) {
		AgesFlags flags = _flags;
		AgesSceneFlags sceneFlags = _sceneFlags;
		AgesEntryResult leave;
		const auto bounds = script.getHotspotBounds(detail.events[i], true);
		if (!bounds.isEmpty() && script.executeViewEvent(detail, i, flags, sceneFlags, leave) &&
		    !leave.view && leave.script.empty()) {
			if (leave.actions.size() == 1 && leave.actions[0].kind == AgesEntryAction::kCloseDetail) {
				exits.push_back(bounds);
				interactive.push_back(i);
			} else if (leave.actions.size() == 2 && leave.actions[0].kind == AgesEntryAction::kOpenDetail &&
			           leave.actions[1].kind == AgesEntryAction::kRestoreDetail)
				interactive.push_back(i);
		}
	}
	if (exits.empty())
		return false;
	Image::PCXDecoder decoder;
	Video::SmackerDecoder animation;
	const Graphics::Surface *image = nullptr;
	if (still) {
		if (!loadSceneImage(data, section.appendComponent(detail.media), decoder))
			return false;
		image = decoder.getSurface();
		_system->getPaletteManager()->setPalette(decoder.getPalette());
	} else {
		if (!openSmacker(data, section.appendComponent(detail.media), animation) ||
		    animation.getWidth() > kWidth || animation.getHeight() > kHeight)
			return false;
		animation.start();
		uint frames = 0;
		while (!animation.endOfVideo() && !shouldQuit()) {
			updateSceneMusic();
			if (animation.needsUpdate()) {
				if (const auto *frame = animation.decodeNextFrame()) {
					image = frame;
					present(animation, *image);
					++frames;
				}
			} else {
				_system->delayMillis(5);
			}
			Common::Event ignored;
			while (_eventMan->pollEvent(ignored)) {}
		}
		animation.stop();
		debug(1, "Black Dahlia: detail %s displayed %u frames", detail.media.c_str(), frames);
	}
	if (!image || image->w > kWidth || image->h > kHeight || shouldQuit())
		return false;
	const Common::Point origin((kWidth - image->w) / 2, (kHeight - image->h) / 2);
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto updateCursor = [&](const Common::Point &position) {
		for (const auto index : interactive) {
			if (script.getHotspotBounds(detail.events[index], true).contains(position - kSceneHotspotOrigin))
				return mouse.select(script.getHotspotCursor(detail.events[index]));
		}
		return mouse.showDefault();
	};
	Graphics::ManagedSurface restored;
	const auto inspect = [&](uint index) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		AgesCall call;
		if (!script.executeViewEvent(detail, index, flags, scenes, result, &call) || result.view || !result.script.empty() ||
		    !result.actions.empty() || call.kind != AgesCall::kDetail)
			return false;
		const auto *child = script.findDetail(call.target);
		if (!child)
			return false;
		const uint originalNoteCount = _notebook.size();
		AgesFlags originalFlags = Common::move(_flags);
		AgesSceneFlags originalScenes = Common::move(_sceneFlags);
		_flags = Common::move(flags);
		_sceneFlags = Common::move(scenes);
		byte palette[256 * 3];
		_system->getPaletteManager()->grabPalette(palette, 0, 256);
		Image::PCXDecoder background;
		if (!showScriptDetail(data, section, script, *child, testClick, depth + 1) ||
		    !script.resumeCall(detail, call, _flags, _sceneFlags, result) || result.view || !result.script.empty() ||
		    result.actions.size() != 1 || result.actions[0].kind != AgesEntryAction::kRestoreDetail ||
		    !loadSceneImage(data, section.appendComponent(result.actions[0].media), background) ||
		    background.getSurface()->w != image->w || background.getSurface()->h != image->h) {
			_flags = Common::move(originalFlags);
			_sceneFlags = Common::move(originalScenes);
			_notebook.resize(originalNoteCount);
			_system->getPaletteManager()->setPalette(palette, 0, 256);
			_system->fillScreen(0);
			_system->copyRectToScreen(image->getPixels(), image->pitch, origin.x, origin.y, image->w, image->h);
			_system->updateScreen();
			return false;
		}
		restored.copyFrom(*background.getSurface());
		image = restored.surfacePtr();
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->copyRectToScreen(image->getPixels(), image->pitch, origin.x, origin.y, image->w, image->h);
		_system->updateScreen();
		return true;
	};
	const auto exitsAt = [&](const Common::Point &point) {
		for (const auto &bounds : exits) {
			if (bounds.contains(point - kSceneHotspotOrigin))
				return true;
		}
		return false;
	};
	_system->fillScreen(0);
	_system->copyRectToScreen(image->getPixels(), image->pitch, origin.x, origin.y, image->w, image->h);
	_system->updateScreen();
	if (testClick) {
		if (!updateCursor(*testClick))
			return false;
		const uint before = mouse.resource();
		if (testEvent >= 0 && !inspect(testEvent))
			return false;
		// The child owns a cursor layer; its destruction restores this one.
		return mouse.resource() == before && exitsAt(*testClick);
	}
	Common::Event event;
	while (!shouldQuit()) {
		updateSceneMusic();
		updateCursor(_eventMan->getMousePos());
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_LBUTTONUP) {
				bool inspected = false;
				for (uint i = 0; i < detail.events.size(); ++i) {
					if (script.getHotspotBounds(detail.events[i], true).contains(event.mouse - kSceneHotspotOrigin) &&
					    inspect(i)) {
						inspected = true;
						break;
					}
				}
				if (inspected)
					continue;
			}
			if ((event.type == Common::EVENT_LBUTTONUP && exitsAt(event.mouse)) ||
			    (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE))
				return true;
		}
		_system->delayMillis(10);
	}
	return false;
}

static bool readGameText(Common::FSDirectory &data, uint16 id, Common::String &text) {
	Common::File file;
	if (!id || !file.open("BDAHLIA/SCRIPT/GAMETEXT.TF", data) || file.size() < 4 || file.size() > 16 * 1024 * 1024)
		return false;
	const uint32 count = file.readUint32LE();
	if (id > count || count > (file.size() - 4) / 4 || !file.seek(id * 4))
		return false;
	const uint32 offset = file.readUint32LE();
	if (offset < (count + 1) * 4 || offset >= file.size() || !file.seek(offset))
		return false;
	Common::String entry;
	while (file.pos() < file.size()) {
		const byte character = file.readByte();
		if (file.err())
			return false;
		if (!character) {
			text = Common::move(entry);
			return true;
		}
		entry += static_cast<char>(character);
	}
	return false;
}


static bool loadPaddedPbm(Common::SeekableReadStream &stream, Graphics::ManagedSurface &sprite,
                          byte *palette = nullptr, uint16 transparent = 255);
static void remapInterfaceBitmap(Graphics::ManagedSurface &surface, const byte *rgb,
                                 const Graphics::Palette &palette, int transparent);

class InterfaceFont : public Graphics::Font {
public:
	bool load(Common::FSDirectory &data, const Common::Path &path) {
		Common::File file;
		byte header[12];
		if (!file.open(path, data) || file.read(header, sizeof(header)) != sizeof(header) ||
		    READ_BE_UINT32(header) != MKTAG('N', 'F', '2', 'T') || !header[5] ||
		    uint(header[4]) + header[5] > 256)
			return false;

		_first = header[4];
		_height = header[7];
		_maxWidth = header[8];
		_space = header[11];
		_glyphs.resize(header[5]);
		for (auto &glyph : _glyphs) {
			glyph.offset = file.readUint32LE();
			glyph.width = file.readByte();
			glyph.height = file.readByte();
			glyph.x = file.readSByte();
			glyph.y = file.readSByte();
		}

		// The glyphs share a type-2 GM bitmap with a two-entry palette.
		byte bitmap[28];
		if (file.read(bitmap, sizeof(bitmap)) != sizeof(bitmap) ||
		    bitmap[0] != 2 || bitmap[1] != 1 || bitmap[3] > 1 || bitmap[4] != 2 ||
		    READ_LE_UINT16(bitmap + 20) != 0 || READ_LE_UINT16(bitmap + 22) != 1)
			return false;
		_transparent = bitmap[3];
		const uint pixelCount = READ_LE_UINT16(bitmap + 24);
		const uint packedSize = READ_LE_UINT16(bitmap + 26);
		if (!pixelCount || !packedSize || packedSize > file.size() - file.pos())
			return false;
		Common::Array<byte> packed;
		packed.resize(packedSize);
		if (file.read(packed.data(), packedSize) != packedSize || packed[0] > 1)
			return false;
		uint nibble = 2;
		const auto readNibbles = [&packed, &nibble](uint count) {
			uint value = 0;
			for (uint i = 0; i < count; ++i, ++nibble)
				value |= ((packed[nibble / 2] >> ((nibble % 2) * 4)) & 15) << (i * 4);
			return value;
		};
		_pixels.resize(pixelCount);
		_pixels[0] = packed[0];
		for (uint pos = 1; pos < pixelCount;) {
			if (nibble >= packedSize * 2)
				return false;
			const uint token = readNibbles(1);
			uint color = _pixels[pos - 1];
			uint run = 1;
			if (token >= 14) {
				if (nibble + 2 > packedSize * 2)
					return false;
				const uint value = readNibbles(2);
				if (token == 15) {
					color = value;
				} else {
					run = value + 2;
					if (value == 255) {
						if (nibble + 4 > packedSize * 2)
							return false;
						const uint high = readNibbles(2);
						run = (high << 8) + readNibbles(2) + 2;
					}
				}
			} else {
				color = (color + bitmap[5 + token]) & 1;
			}
			if (color > 1 || run > pixelCount - pos)
				return false;
			memset(_pixels.data() + pos, color, run);
			pos += run;
		}
		for (const auto &glyph : _glyphs)
			if (glyph.offset > pixelCount || uint(glyph.width) * glyph.height > pixelCount - glyph.offset)
				return false;
		return true;
	}

	int getFontHeight() const override { return _height; }
	int getMaxCharWidth() const override { return _maxWidth; }

	int getCharWidth(uint32 chr) const override {
		const Glyph *glyph = findGlyph(chr);
		return glyph ? glyph->width + glyph->x + 1 : _space;
	}

	int averageCharWidth() const {
		int width = 0;
		for (const auto &glyph : _glyphs)
			width += glyph.width + glyph.x + 1;
		return (width + _space) / int(_glyphs.size());
	}

	void drawChar(Graphics::Surface *dst, uint32 chr, int x, int y, uint32 color) const override {
		const Glyph *glyph = findGlyph(chr);
		if (!glyph)
			return;
		x += glyph->x;
		y += glyph->y;
		Common::Rect bounds(x, y, x + glyph->width, y + glyph->height);
		bounds.clip(dst->w, dst->h);
		for (int row = bounds.top; row < bounds.bottom; ++row) {
			const byte *pixels = _pixels.data() + glyph->offset + (row - y) * glyph->width;
			for (int column = bounds.left; column < bounds.right; ++column)
				if (pixels[column - x] != _transparent)
					dst->setPixel(column, row, color);
		}
	}

private:
	struct Glyph {
		uint32 offset;
		byte width, height;
		int8 x, y;
	};

	const Glyph *findGlyph(uint32 chr) const {
		if (chr >= 128) {
			const auto encoded = Common::U32String(chr).encode(Common::kWindows1252);
			chr = encoded.empty() ? '?' : byte(encoded[0]);
		}
		if (chr >= _first && chr - _first < _glyphs.size())
			return &_glyphs[chr - _first];
		return nullptr;
	}

	Common::Array<Glyph> _glyphs;
	Common::Array<byte> _pixels;
	uint _first = 0;
	int _height = 0, _maxWidth = 0, _space = 0;
	byte _transparent = 0;
};

class HotspotCaption {
public:
	bool update(Common::FSDirectory &data, const Common::String &text) {
		if (text == _text)
			return false;
		_text = text;
		_surface.free();
		if (text.empty())
			return true;
		if (!_triedFont) {
			_triedFont = true;
			_hasFont = _font.load(data, Common::Path("BDAHLIA/INTERFAC/SMALL.FNT"));
		}
		if (_hasFont) {
			const Common::U32String caption(text, Common::kWindows1252);
			const int textWidth = _font.getStringWidth(caption);
			const auto format = Graphics::PixelFormat::createFormatRGBA32();
			const uint32 black = format.RGBToColor(0, 0, 0);
			_surface.create(textWidth + 4, _font.getFontHeight() + 4, format);
			_surface.clear(black);
			_surface.fillRect(Common::Rect(1, 1, _surface.w - 1, _surface.h - 1), format.RGBToColor(255, 255, 255));
			_font.drawString(_surface.surfacePtr(), caption, 2, 2, textWidth, black);
		}
		return true;
	}

	const Graphics::Surface *surface() { return _surface.empty() ? nullptr : _surface.surfacePtr(); }

private:
	InterfaceFont _font;
	Graphics::ManagedSurface _surface;
	Common::String _text;
	bool _triedFont = false;
	bool _hasFont = false;
};

class MovieSubtitles {
public:
	MovieSubtitles(Common::FSDirectory &data, const Common::String &text, uint startFrame) : _startFrame(startFrame) {
		if (!ConfMan.getBool("subtitles") || text.empty() ||
		    !_font.load(data, Common::Path("BDAHLIA/INTERFAC/SMALL.FNT")))
			return;
		_font.wordWrapText(Common::U32String(text, Common::kWindows1252), kSubtitleWidth - 10, _lines);
		if (!_lines.empty())
			_strip.create(kSubtitleWidth, kRows * kLineHeight, Graphics::PixelFormat::createFormatCLUT8());
	}

	bool active() const { return !_lines.empty(); }

	void draw(OSystem &system, const byte *colors, uint frame, uint count) {
		if (frame < _startFrame)
			return;
		// Native style 1 shows three lines under the 600x300 movie and scrolls
		// through the remaining lines during the rest of the clip.
		const uint last = _lines.size() > kRows ? _lines.size() - kRows : 0;
		const uint remaining = count > _startFrame ? count - _startFrame : 0;
		const uint interval = MAX<uint>(1, remaining / (last + 1));
		const uint first = MIN(last, (frame - _startFrame) / interval);
		const Graphics::Palette palette(colors, 256);
		const byte ink = palette.findBestColor(255, 255, 255);
		_strip.clear(palette.findBestColor(0, 0, 0));
		for (uint row = 0; row < kRows && first + row < _lines.size(); ++row)
			_font.drawString(_strip.surfacePtr(), _lines[first + row], 5, row * kLineHeight, kSubtitleWidth - 10, ink);
		const int screenX = (kWidth - kSubtitleWidth) / 2;
		system.copyRectToScreen(_strip.getPixels(), _strip.pitch, screenX, 395, _strip.w, _strip.h);
		if (frame == _startFrame)
			debug(1, "Black Dahlia: showing original movie subtitles from frame %u", frame);
	}

private:
	static constexpr int kSubtitleWidth = 400;
	static constexpr uint kRows = 3;
	static constexpr uint kLineHeight = 14;
	const uint _startFrame;
	InterfaceFont _font;
	Common::Array<Common::U32String> _lines;
	Graphics::ManagedSurface _strip;
};

bool BlackDahliaEngine::playSceneMovie(Common::FSDirectory &data, const Common::Path &path, Common::Point *lastOrigin,
                                       const Common::String &subtitle, const InventoryMovieFrame *inventoryFrame) {
	const uint subtitleFrame = _subtitleFrame;
	_subtitleFrame = 1;
	if (path.baseName().hasSuffixIgnoreCase(".tsh"))
		return playIavf(data, path, lastOrigin, subtitle, subtitleFrame, inventoryFrame);

	Video::SmackerDecoder decoder;
	decoder.setSoundType(Audio::Mixer::kSpeechSoundType);
	if (!openSmacker(data, path, decoder))
		return false;

	MovieSubtitles captions(data, subtitle, subtitleFrame);
	const bool cursorWasVisible = CursorMan.isVisible();
	CursorMan.showMouse(false);
	if (!inventoryFrame)
		_system->fillScreen(0);
	decoder.start();
	uint displayed = 0;
	const Graphics::Surface *lastFrame = nullptr;
	while (!decoder.endOfVideo() && !interrupted()) {
		if (decoder.needsUpdate()) {
			if (const Graphics::Surface *frame = decoder.decodeNextFrame()) {
				lastFrame = frame;
				++displayed;
				if (inventoryFrame)
					inventoryFrame->draw(*frame, decoder.getPalette());
				else
					present(decoder, *frame, !captions.active());
				if (captions.active()) {
					captions.draw(*_system, decoder.getPalette(), displayed, decoder.getFrameCount());
					_system->updateScreen();
				}
				if (lastOrigin)
					*lastOrigin = Common::Point(MAX(0, (kWidth - frame->w) / 2), MAX(0, (kHeight - frame->h) / 2));
			}
		} else {
			_system->delayMillis(5);
		}
	}
	const bool completed = decoder.endOfVideo();
	if (lastOrigin && captions.active() && lastFrame) {
		_system->fillScreen(0);
		present(decoder, *lastFrame);
	}
	decoder.stop();
	CursorMan.showMouse(cursorWasVisible);
	debug(1, "Black Dahlia: movie %s displayed %u frames, %u audio tracks, %s",
	      path.baseName().c_str(), displayed, decoder.getAudioTrackCount(), completed ? "completed" : "skipped");
	return displayed || !completed;
}

static Graphics::Palette prepareDialogPalette(Graphics::ManagedSurface &backdrop, const byte *sceneColors,
                                               byte *interfaceColors) {
	const int firstInterfaceColor = 248;
	const Graphics::Palette sceneRange(sceneColors, firstInterfaceColor);
	byte sceneIndices[256];
	for (int i = 0; i < firstInterfaceColor; ++i)
		sceneIndices[i] = i;
	for (int i = firstInterfaceColor; i < 256; ++i) {
		const byte *rgb = sceneColors + i * 3;
		sceneIndices[i] = memcmp(rgb, interfaceColors + i * 3, 3) == 0 ? i :
		                  sceneRange.findBestColor(rgb[0], rgb[1], rgb[2]);
	}
	for (int y = 0; y < backdrop.h; ++y) {
		auto *row = static_cast<byte *>(backdrop.getBasePtr(0, y));
		for (int x = 0; x < backdrop.w; ++x)
			row[x] = sceneIndices[row[x]];
	}
	memcpy(interfaceColors, sceneColors, firstInterfaceColor * 3);
	return Graphics::Palette(interfaceColors, 256);
}

bool BlackDahliaEngine::showTextPrompt(Common::FSDirectory &data, const Common::String &label, uint16 style,
                                     Common::String &reply, const char *testReply) {
	const Common::Path path("BDAHLIA/INTERFAC");
	InterfaceFont font;
	Common::File paletteFile;
	Graphics::ManagedSurface paletteTile, background, backdrop, frame;
	byte sceneColors[256 * 3], interfaceColors[256 * 3];
	if ((style != 1 && style != 2) || !font.load(data, path.appendComponent("SMALL.FNT")) ||
	    !paletteFile.open(path.appendComponent("DBMENU0.BBM"), data) ||
	    !loadPaddedPbm(paletteFile, paletteTile, interfaceColors))
		return false;
	const auto *screen = _system->lockScreen();
	if (!screen)
		return false;
	background.copyFrom(*screen);
	_system->unlockScreen();
	if (background.format.bytesPerPixel != 1)
		return false;
	_system->getPaletteManager()->grabPalette(sceneColors, 0, 256);
	backdrop.copyFrom(background);
	const auto palette = prepareDialogPalette(backdrop, sceneColors, interfaceColors);

	// Opcode 0x19 uses the borderless SMALL.FNT style and allows 60 input bytes.
	const uint limit = 60;
	const int lineHeight = 14;
	const int height = 2 * lineHeight + 2;
	const int top = MIN(style == 2 ? kHeight - 20 : 395, kHeight - height);
	const Common::U32String title(label, Common::kWindows1252);
	const int ink = 254, caretInk = 248;
	const int margin = 2;
	const int fieldWidth = font.averageCharWidth() * (int(limit) + 1) + 2 * margin;
	const int width = MIN(kWidth, MAX(font.getStringWidth(title) + 10, fieldWidth));
	const int left = (kWidth - width) / 2;
	const int textX = left + margin;
	const int textY = top + lineHeight;
	const int textWidth = width - 2 * margin;
	Common::U32String value;
	uint caret = 0, first = 0;
	uint32 caretTime = _system->getMillis();
	bool caretVisible = true;
	const auto draw = [&]() {
		frame.copyFrom(backdrop);
		font.drawString(frame.surfacePtr(), title, left, top, width, ink, Graphics::kTextAlignCenter);
		while (first < caret && font.getStringWidth(value.substr(first, caret - first)) >= textWidth)
			++first;
		font.drawString(frame.surfacePtr(), value.substr(first), textX, textY, textWidth, ink, Graphics::kTextAlignLeft, 0, false);
		if (caretVisible) {
			const int x = textX + font.getStringWidth(value.substr(first, caret - first));
			frame.vLine(x, textY + 1, textY + font.getFontHeight() - 1, caretInk);
		}
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};

	_system->getPaletteManager()->setPalette(palette);
	draw();
	debug(1, "Black Dahlia: opened original AGES text input in style %u at (%d,%d), %dx%d",
	      style, left, top, width, height);
	if (testReply) {
		Common::Event event;
		event.type = Common::EVENT_KEYDOWN;
		for (const char *letter = testReply; *letter; ++letter) {
			event.kbd.keycode = Common::KEYCODE_INVALID;
			event.kbd.ascii = byte(*letter);
			_eventMan->pushEvent(event);
		}
		event.kbd.keycode = Common::KEYCODE_RETURN;
		event.kbd.ascii = Common::ASCII_RETURN;
		_eventMan->pushEvent(event);
	}

	const bool keyboardWasVisible = _system->getFeatureState(OSystem::kFeatureVirtualKeyboard);
	_system->setFeatureState(OSystem::kFeatureVirtualKeyboard, true);
	bool closed = false;
	reply.clear();
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type != Common::EVENT_KEYDOWN)
				continue;
			const auto key = event.kbd.keycode;
			if (key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) {
				reply = value.encode(Common::kWindows1252);
				closed = true;
			} else if (key == Common::KEYCODE_ESCAPE) {
				closed = true;
			} else if (key == Common::KEYCODE_LEFT && caret) {
				--caret;
			} else if (key == Common::KEYCODE_RIGHT && caret < value.size()) {
				++caret;
			} else if (key == Common::KEYCODE_HOME) {
				caret = 0;
			} else if (key == Common::KEYCODE_END) {
				caret = value.size();
			} else if (key == Common::KEYCODE_BACKSPACE && caret) {
				value.deleteChar(--caret);
			} else if (key == Common::KEYCODE_DELETE && caret < value.size()) {
				value.deleteChar(caret);
			} else if ((key < 256 || (key >= Common::KEYCODE_KP0 && key <= Common::KEYCODE_KP9)) &&
			           event.kbd.ascii >= 32 && event.kbd.ascii != 127 && value.size() < limit &&
			           !(event.kbd.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_META))) {
				const Common::U32String character(event.kbd.ascii);
				const auto cp1252 = character.encode(Common::kWindows1252);
				if (!cp1252.empty() && Common::U32String(cp1252, Common::kWindows1252) == character)
					value.insertChar(event.kbd.ascii, caret++);
			}
			if (!closed) {
				first = MIN(first, caret);
				caretTime = _system->getMillis();
				caretVisible = true;
				draw();
			}
		}
		if (!closed && _system->getMillis() - caretTime >= 500) {
			caretTime = _system->getMillis();
			caretVisible = !caretVisible;
			draw();
		}
		_system->delayMillis(10);
	}
	_system->setFeatureState(OSystem::kFeatureVirtualKeyboard, keyboardWasVisible);
	_system->getPaletteManager()->setPalette(sceneColors, 0, 256);
	_system->copyRectToScreen(background.getPixels(), background.pitch, 0, 0, background.w, background.h);
	_system->updateScreen();
	return closed && !shouldQuit();
}

uint16 BlackDahliaEngine::chooseDialogue(Common::FSDirectory &data, const Common::Array<AgesMenuChoice> &choices,
                                        uint16 style, uint16 testChoice) {
	if (choices.empty())
		return 0;
	const Common::Path path("BDAHLIA/INTERFAC");
	InterfaceFont font;
	if (!font.load(data, path.appendComponent("SMALL.FNT")))
		return 0;
	const int padding = 2;
	const int lineHeight = 14;
	const int visible = MIN<int>(choices.size(), 3);
	const int last = choices.size() - visible;
	const bool scrollButtons = style == 1 && last > 0;
	const int textLimit = kWidth - 2 * padding;
	int textWidth = 0;
	int rowHeight = lineHeight;
	Common::Array<Common::Array<Common::U32String>> labels;
	for (const auto &choice : choices) {
		Common::Array<Common::U32String> lines;
		font.wordWrapText(Common::U32String(choice.label.c_str(), Common::kWindows1252), textLimit, lines);
		if (lines.empty())
			lines.push_back(Common::U32String());
		for (const auto &line : lines)
			textWidth = MAX(textWidth, font.getStringWidth(line));
		rowHeight = MAX(rowHeight, int(lines.size()) * lineHeight);
		labels.push_back(Common::move(lines));
	}
	auto *screen = _system->lockScreen();
	if (!screen)
		return 0;
	Graphics::ManagedSurface background;
	background.copyFrom(*screen);
	_system->unlockScreen();
	if (background.format.bytesPerPixel != 1)
		return 0;
	Graphics::ManagedSurface frame;
	byte sceneColors[256 * 3], interfaceColors[256 * 3];
	_system->getPaletteManager()->grabPalette(sceneColors, 0, 256);
	Common::File paletteFile;
	Graphics::ManagedSurface paletteTile;
	if (!paletteFile.open(path.appendComponent("DBMENU0.BBM"), data) ||
	    !loadPaddedPbm(paletteFile, paletteTile, interfaceColors))
		return 0;
	// DBMENU installs the reserved UI colors even for the unframed dialogue styles.
	Graphics::ManagedSurface backdrop;
	backdrop.copyFrom(background);
	const auto palette = prepareDialogPalette(backdrop, sceneColors, interfaceColors);
	Graphics::ManagedSurface arrows[4];
	const byte arrowKey = 4;
	if (scrollButtons) {
		for (uint i = 0; i < ARRAYSIZE(arrows); ++i) {
			Common::File file;
			byte rgb[256 * 3];
			if (!file.open(path.appendComponent(Common::String::format("MNARROW%u.BBM", i)), data) ||
			    !loadPaddedPbm(file, arrows[i], rgb, arrowKey))
				return 0;
			remapInterfaceBitmap(arrows[i], rgb, palette, arrowKey);
		}
	}

	// AGES places three rows beneath the picture, with a second layout anchored at the bottom.
	const int width = MIN(kWidth, MAX(textWidth, 2 * arrows[0].w) + 2 * padding);
	const int height = visible * rowHeight + 2;
	const int left = (kWidth - width) / 2;
	const int bottomMargin = scrollButtons ? arrows[0].h + 5 : 0;
	const int top = MAX(0, MIN(style == 2 ? kHeight - 20 : 395, kHeight - height - bottomMargin));
	const Common::Rect panel(left, top, left + width, top + height);
	const Common::Rect previous(panel.left, panel.bottom + 5, panel.left + arrows[0].w, panel.bottom + 5 + arrows[0].h);
	const Common::Rect following(panel.right - arrows[2].w, panel.bottom + 5, panel.right, panel.bottom + 5 + arrows[2].h);
	const byte ink = 254, activeInk = 251, highlight = 248;
	int first = 0, selected = 0;
	Common::Point pointer = _eventMan->getMousePos();
	const auto getRow = [&](int row) {
		const int y = panel.top + 1 + row * rowHeight;
		return Common::Rect(panel.left, y, panel.right, y + rowHeight);
	};
	const auto draw = [&]() {
		frame.copyFrom(backdrop);
		for (int row = 0; row < visible; ++row) {
			const int i = first + row;
			const auto &lines = labels[i];
			const Common::Rect bounds = getRow(row);
			if (i == selected)
				frame.fillRect(bounds, highlight);
			int lineY = bounds.top + (rowHeight - int(lines.size()) * lineHeight) / 2;
			for (const auto &line : lines) {
				font.drawString(frame.surfacePtr(), line, bounds.left + padding, lineY, width - 2 * padding,
				                i == selected ? activeInk : ink);
				lineY += lineHeight;
			}
		}
		if (scrollButtons && first)
			frame.transBlitFrom(arrows[previous.contains(pointer) ? 1 : 0], Common::Point(previous.left, previous.top), arrowKey);
		if (scrollButtons && first < last)
			frame.transBlitFrom(arrows[following.contains(pointer) ? 3 : 2], Common::Point(following.left, following.top), arrowKey);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto hit = [&](const Common::Point &pos) {
		for (int row = 0; row < visible; ++row) {
			if (getRow(row).contains(pos))
				return first + row;
		}
		return -1;
	};
	const auto scrollAt = [&](const Common::Point &pos) {
		if (!scrollButtons)
			return 0;
		if (first && previous.contains(pos))
			return -1;
		return first < last && following.contains(pos) ? 1 : 0;
	};
	const auto moveSelection = [&](int direction) {
		selected = CLIP(selected < 0 ? first : selected + direction, 0, int(choices.size()) - 1);
		if (selected < first)
			first = selected;
		else if (selected >= first + visible)
			first = selected - visible + 1;
	};
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return 0;
	if (testChoice) {
		const auto *choice = Common::find_if(choices.begin(), choices.end(), [testChoice](const AgesMenuChoice &item) {
			return item.offset == testChoice;
		});
		if (choice == choices.end())
			return 0;
		selected = choice - choices.begin();
		first = MIN(selected, last);
	}
	_system->getPaletteManager()->setPalette(palette);
	draw();
	debug(1, "Black Dahlia: opened original AGES choices in style %u at (%d,%d), %dx%d",
	      style, panel.left, panel.top, panel.width(), panel.height());

	if (testChoice) {
		const Common::Rect row = getRow(selected - first);
		Common::Event event;
		event.mouse = Common::Point(row.left + 2, row.top + 2);
		event.type = Common::EVENT_MOUSEMOVE;
		_eventMan->pushEvent(event);
		event.type = Common::EVENT_LBUTTONDOWN;
		_eventMan->pushEvent(event);
		event.type = Common::EVENT_LBUTTONUP;
		_eventMan->pushEvent(event);
	}
	int pressed = -1;
	int scrollPressed = 0;
	uint16 result = 0;
	bool done = false;
	while (!done && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!done && _eventMan->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_MOUSEMOVE: {
				const int previousScroll = scrollAt(pointer);
				pointer = event.mouse;
				const int next = hit(pointer);
				const int scroll = scrollAt(pointer);
				if (next >= 0 || scroll)
					mouse.select(9);
				else
					mouse.showDefault();
				if (next != selected || scroll != previousScroll) {
					selected = next;
					draw();
				}
				break;
			}
			case Common::EVENT_LBUTTONDOWN:
				pressed = hit(event.mouse);
				scrollPressed = scrollAt(event.mouse);
				break;
			case Common::EVENT_LBUTTONUP:
				if (pressed >= 0 && hit(event.mouse) == pressed) {
					result = choices[pressed].offset;
					done = true;
				} else if (scrollPressed && scrollAt(event.mouse) == scrollPressed) {
					first += scrollPressed;
					selected = -1;
					draw();
				}
				pressed = -1;
				scrollPressed = 0;
				break;
			case Common::EVENT_WHEELUP:
			case Common::EVENT_WHEELDOWN:
				moveSelection(event.type == Common::EVENT_WHEELUP ? -1 : 1);
				draw();
				break;
			case Common::EVENT_FOCUS_LOST:
				pressed = -1;
				scrollPressed = 0;
				break;
			case Common::EVENT_KEYDOWN:
				if (event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					done = true;
				} else if (event.kbd.keycode == Common::KEYCODE_RETURN || event.kbd.keycode == Common::KEYCODE_KP_ENTER) {
					if (selected >= 0) {
						result = choices[selected].offset;
						done = true;
					}
				} else if (event.kbd.keycode == Common::KEYCODE_UP || event.kbd.keycode == Common::KEYCODE_DOWN) {
					moveSelection(event.kbd.keycode == Common::KEYCODE_UP ? -1 : 1);
					draw();
				}
				break;
			default:
				break;
			}
		}
		if (testChoice && !done)
			break;
		if (!done) {
			mouse.advance(_system->getMillis());
			_system->updateScreen();
			_system->delayMillis(10);
		}
	}
	_system->getPaletteManager()->setPalette(sceneColors, 0, 256);
	_system->copyRectToScreen(background.getPixels(), background.pitch, 0, 0, background.w, background.h);
	_system->updateScreen();
	return result;
}

static bool isSinglePageDocument(const AgesBlock &document) {
	const auto oneAction = [](const AgesEvent &event, byte opcode) {
		const auto &instructions = event.instructions;
		return (instructions.size() == 2 && instructions[0].opcode == opcode) ||
		       (instructions.size() == 4 && instructions[0].opcode == 0x22 &&
		        instructions[1].opcode == 0x2d && instructions[2].opcode == opcode);
	};
	if (document.kind == 0 && isLocalName(document.media, ".pcx"))
		return document.events.size() == 1 && document.events[0].kind == 9 && oneAction(document.events[0], 0x2f);
	return document.kind == 2 && document.events.size() == 2 && document.events[0].kind == 6 &&
	       document.events[1].kind == 9 && oneAction(document.events[0], 0x1b) && oneAction(document.events[1], 0x2f);
}

static Common::String inventorySignal(Common::FSDirectory &data, uint16 flag, const Common::String &viewName,
                                      const AgesFlags &flags, const AgesSceneFlags &scenes);
bool BlackDahliaEngine::showPagedDocument(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                         const AgesBlock &document, bool verifyOnly, uint depth,
                                         const Common::Point *retainedFrame, AgesEntryResult *transfer,
	                                         uint16 testMenuChoice, const Common::Array<uint16> &testEvents) {
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	const bool seatingChart = document.name.equalsIgnoreCase("t02_room_assign");
	const bool baggageList = document.name.equalsIgnoreCase("baggage_chart2");
	const bool requisition = document.name.equalsIgnoreCase("l16_requisition");
	const bool phoneCode = isLosAngelesPhone(document);
	const bool inventoryDetail = section == Common::Path("BDAHLIA/INVENTOR");
	const bool cabinet = document.name.equalsIgnoreCase("c02_cabinet");
	const bool cabinetInterior = document.name.equalsIgnoreCase("inside_cabinet");
	const bool artifactSlot = document.name.equalsIgnoreCase("e08mid1");
	const bool rockPool = document.name.equalsIgnoreCase("e10z3");
	const bool cryptMovie = isCryptObjectDetail(document) &&
	                        (document.kind == 1 || document.media.hasSuffixIgnoreCase(".tsh"));
	if (seatingChart || baggageList || requisition || document.media.equalsIgnoreCase("l17z1a.pcx"))
		scenes[document.name] = true;
	Common::Array<Common::String> notes;
	AgesEntryResult init;
	AgesCall initCall;
	if (!script.executeViewInit(document, {}, flags, scenes, init,
	                            document.name.equalsIgnoreCase("candle_puzzle") ? &initCall : nullptr) ||
	    init.view || !init.script.empty()) {
		debug(1, "Black Dahlia: could not evaluate document INIT for %s", document.name.c_str());
		return false;
	}
	struct DocumentAudio {
		Audio::Mixer *mixer;
		Audio::SoundHandle handle;
		~DocumentAudio() { mixer->stopHandle(handle); }
	} speech{_mixer, {}};
	Graphics::ManagedSurface page;
	Common::HashMap<uint, bool> enabled;
	Common::HashMap<uint, uint16> cursors;
	for (uint i = 0; i < document.events.size(); ++i) {
		if (document.events[i].kind == 9)
			cursors[i] = script.getHotspotCursor(document.events[i]);
	}
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	Common::Point origin;
	const auto hotspotOrigin = [&]() { return inventoryDetail ? origin : kSceneHotspotOrigin; };
	byte pagePalette[256 * 3];
	const bool collectible = document.name.equalsIgnoreCase("holy_card");
	const bool counter = document.name.equalsIgnoreCase("counter");
	const bool lockboxInventory = document.name.equalsIgnoreCase("inv18");
	const bool armoireHandle = document.name.equalsIgnoreCase("armoir_handle");
	const bool runeBagDetail = document.name.equalsIgnoreCase("e13z7");
	const bool observatoryMap = document.name.equalsIgnoreCase("L17_wall_map");
	const bool acceptsInventory = cabinet || armoireHandle || runeBagDetail || observatoryMap || artifactSlot || rockPool;
	const bool burningHouse = isBurningHouseDetail(document);
	const bool airBaseTrunk = document.name.equalsIgnoreCase("trunk");
	const bool santiniBaseboard = document.name.equalsIgnoreCase("baseboard");
	const bool santiniHole = document.name.equalsIgnoreCase("hole");
	uint16 freightHintFlag = 0;
	const Common::Point trayOrigin(96, 204);
	Common::Array<Graphics::ManagedSurface> trayFrames, trayMasks;
	int trayFrame = 9;
	int trayDragX = -1;
	int trayDragFrame = 9;
	const auto moveTray = [&](int x) {
		trayFrame = CLIP(trayDragFrame - (x - trayDragX) / 25, 0, 9);
	};
	const auto overTray = [&](const Common::Point &position) {
		const Common::Point local = position - trayOrigin;
		return !trayMasks.empty() && local.x >= 0 && local.y >= 0 && local.x < trayMasks[trayFrame].w &&
		       local.y < trayMasks[trayFrame].h &&
		       *static_cast<const byte *>(trayMasks[trayFrame].getBasePtr(local.x, local.y)) == 254;
	};
	const bool matchbook = document.name.equalsIgnoreCase("inv21");
	const auto orderedEvent = [&](uint i) { return collectible || counter ? document.events.size() - i - 1 : i; };
	const auto drawPage = [&]() {
		if (page.empty())
			return;
		_system->getPaletteManager()->setPalette(pagePalette, 0, 256);
		_system->fillScreen(0);
		_system->copyRectToScreen(page.getPixels(), page.pitch, origin.x, origin.y, page.w, page.h);
		if (!trayFrames.empty()) {
			const auto &frame = trayFrames[trayFrame];
			_system->copyRectToScreen(frame.getPixels(), frame.pitch, trayOrigin.x, trayOrigin.y, frame.w, frame.h);
		}
		_system->updateScreen();
	};
	const auto grabOpening = [&](const Common::Point &topLeft) {
		if (topLeft.x < 0 || topLeft.y < 0 || topLeft.x >= kWidth / 2 || topLeft.y >= kHeight / 2)
			return false;
		auto *screen = _system->lockScreen();
		if (!screen)
			return false;
		const Common::Rect area(topLeft.x, topLeft.y, kWidth - topLeft.x, kHeight - topLeft.y);
		if (screen->w >= area.right && screen->h >= area.bottom && screen->format.bytesPerPixel == 1)
			page.copyFrom(screen->getSubArea(area));
		_system->unlockScreen();
		if (page.empty())
			return false;
		origin = Common::Point(area.left, area.top);
		_system->getPaletteManager()->grabPalette(pagePalette, 0, 256);
		return true;
	};
	const auto hotspotAt = [&](const Common::Point &position) {
		if (overTray(position))
			return -1;
		int selected = -1;
		int area = 0;
		for (uint i = 0; i < document.events.size(); ++i) {
			const uint index = orderedEvent(i);
			const auto bounds = script.getHotspotBounds(document.events[index], true);
			if (!enabled.getValOrDefault(index, true) || !bounds.contains(position - hotspotOrigin()))
				continue;
			const int size = bounds.width() * bounds.height();
			if (selected < 0 || size < area) {
				selected = index;
				area = size;
			}
		}
		return selected;
	};
	HotspotCaption caption;
	int labeledHotspot = -1;
	const auto updateLabel = [&](int index) {
		if (index == labeledHotspot)
			return;
		labeledHotspot = index;
		const Common::String text = index < 0 ? Common::String() : script.getHotspotLabel(document.events[index]);
		if (caption.update(data, text)) {
			mouse.setLabel(caption.surface());
			if (caption.surface())
				debug(2, "Black Dahlia: document %s mouse label: %s", document.name.c_str(), text.c_str());
		}
	};
	const auto updateCursor = [&](const Common::Point &position) {
		if (trayDragX >= 0 || overTray(position)) {
			updateLabel(-1);
			return mouse.select(9);
		}
		const int index = hotspotAt(position);
		const bool selected = index < 0 ? mouse.showDefault() : mouse.select(cursors.getValOrDefault(index, 0xffff));
		updateLabel(selected ? index : -1);
		return selected;
	};
	const auto apply = [&](const AgesEntryResult &result, bool &closed, AgesFlags &pending) {
		Common::String filename;
		for (const auto &action : result.actions) {
			switch (action.kind) {
			case AgesEntryAction::kBlackPalette:
				fadePaletteToBlack(action.first);
				break;
			case AgesEntryAction::kClearScreen:
				_system->fillScreen(action.first);
				break;
			case AgesEntryAction::kSetMusic:
				if (action.media.equalsIgnoreCase("fade")) {
					startMusicFade(action.first, action.second);
				} else if ((airBaseTrunk || burningHouse) && action.media.equalsIgnoreCase("restore")) {
					_sceneMusicFading = false;
					_sceneMusic.setVolume(Audio::Mixer::kMaxChannelVolume);
				} else if ((airBaseTrunk || burningHouse) && action.media.equalsIgnoreCase("stop")) {
					_sceneMusicFading = false;
					_sceneMusic.close();
					_sceneMusicPath.clear();
				} else {
					return false;
				}
				break;
			case AgesEntryAction::kClearLightingTable:
				if (!airBaseTrunk || !applyLightingAction(data, section, action))
					return false;
				break;
			case AgesEntryAction::kEmergencySave:
				if (!airBaseTrunk)
					return false;
				if (_saveAvailable && _playingStory)
					saveAutosaveIfEnabled();
				break;
			case AgesEntryAction::kTrunkTray: {
				if (!airBaseTrunk)
					return false;
				const auto package = section.join("PUZZLE/P52/PUZZLE.PL");
				Video::SmackerDecoder frames, masks;
				Common::ScopedPtr<Common::SeekableReadStream> sprite(openPuzzleMember(data, package, "E16DR.SMK"));
				Common::ScopedPtr<Common::SeekableReadStream> mask(openPuzzleMember(data, package, "E16HS.SMK"));
				if (!sprite || !mask || !frames.loadStream(sprite.release()) || !masks.loadStream(mask.release()) ||
				    frames.getFrameCount() != 10 ||
				    masks.getFrameCount() != frames.getFrameCount())
					return false;
				for (uint i = 0; i < frames.getFrameCount(); ++i) {
					const auto *picture = frames.decodeNextFrame();
					const auto *region = masks.decodeNextFrame();
					if (!picture || !region || picture->w != 456 || picture->h != 200 ||
					    region->w != picture->w || region->h != picture->h)
						return false;
					trayFrames.push_back(Graphics::ManagedSurface());
					trayFrames.back().copyFrom(*picture);
					trayMasks.push_back(Graphics::ManagedSurface());
					trayMasks.back().copyFrom(*region);
				}
				break;
			}
			case AgesEntryAction::kSetSubtitle:
				setSubtitleTiming(action.first);
				break;
			case AgesEntryAction::kCountFreightFiles:
				if (!isFreightOfficeDetail(document) || !document.name.hasPrefixIgnoreCase("cabinet"))
					return false;
				freightHintFlag = action.first;
				break;
			case AgesEntryAction::kSetToolbar:
				if (!document.name.equalsIgnoreCase("train_map2"))
					return false;
				break;
			case AgesEntryAction::kSetCurrentActive:
				if (!phoneCode || action.first)
					return false;
				break;
			case AgesEntryAction::kPlayMovie: {
				const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
				const bool grab = matchbook || (lockboxInventory && page.empty()) || action.retainLastFrame ||
				                  ((document.name.equalsIgnoreCase("nsdrawer1") || document.name.equalsIgnoreCase("inv35")) &&
				                   page.empty());
				Common::Point topLeft(-1, -1);
				if (path.empty() || !playSceneMovie(data, path, grab ? &topLeft : nullptr, action.subtitle) ||
				    (grab && !grabOpening(topLeft)))
					return false;
				break;
			}
			case AgesEntryAction::kAppendNotebook: {
				Common::String text;
				if (!readGameText(data, action.first, text))
					return false;
				notes.push_back(Common::move(text));
				break;
			}
			case AgesEntryAction::kSetPage:
			case AgesEntryAction::kRestorePalette:
			case AgesEntryAction::kRefreshInventory:
				break;
			case AgesEntryAction::kSealLock:
				if (!showSealLock(data, section, pending, action.first, verifyOnly))
					return false;
				break;
			case AgesEntryAction::kCandlePins:
				if (!showCandlePins(data, section, pending, action.first, verifyOnly))
					return false;
				break;
			case AgesEntryAction::kSafeDial:
				if (!showSafeDial(data, section, pending, action.first, verifyOnly))
					return false;
				break;
			case AgesEntryAction::kRockPieces:
				if (!showRockPieces(data, section, pending, action.first, verifyOnly))
					return false;
				break;
			case AgesEntryAction::kStopSample:
				if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
					_mixer->stopHandle(_sceneAmbient);
					_sceneAmbientPath.clear();
				}
				break;
			case AgesEntryAction::kOpenSatchel:
				if (!counter || !showSatchel(data, section, action.first, pending, verifyOnly))
					return false;
				break;
			case AgesEntryAction::kDrawOverlay:
				if (action.first || action.second)
					return false;
				// In this document the scripted image replaces the page.
				// fall through
			case AgesEntryAction::kRestoreDetail:
				filename = action.media;
				break;
			case AgesEntryAction::kSetInteraction:
				enabled[action.first] = action.second != 0;
				if (rockPool)
					debug(2, "Black Dahlia: P47 detail event %u enabled=%u", action.first, action.second);
				break;
			case AgesEntryAction::kSetEventCursor:
				cursors[action.first] = action.second;
				break;
			case AgesEntryAction::kPlaySample: {
				if (!isLocalName(action.media, ".wav"))
					return false;
				auto *stream = data.createReadStreamForMember(section.appendComponent(action.media));
				auto *sound = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
				if (!sound)
					return false;
				Audio::SoundHandle handle;
				_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, sound);
				break;
			}
			case AgesEntryAction::kPlaySpeech: {
				if (!isLocalName(action.media, ".wav"))
					return false;
				auto path = section.appendComponent(action.media);
				if (!data.hasFile(path))
					path = resolveDiscFile(data, section, listDiscSections(data), action.media, false);
				auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
				auto *sound = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
				if (!sound)
					return false;
				_mixer->stopHandle(speech.handle);
				_mixer->playStream(Audio::Mixer::kSpeechSoundType, &speech.handle, sound);
				break;
			}
			case AgesEntryAction::kWait: {
				const uint32 start = _system->getMillis();
				while (_system->getMillis() - start < uint32(action.first) * 100 && !shouldQuit()) {
					updateSceneMusic();
					Common::Event ignored;
					while (_eventMan->pollEvent(ignored)) {}
					updateCursor(_eventMan->getMousePos());
					mouse.advance(_system->getMillis());
					_system->updateScreen();
					_system->delayMillis(5);
				}
				if (shouldQuit())
					return false;
				break;
			}
			case AgesEntryAction::kCloseDetail:
				closed = true;
				break;
			case AgesEntryAction::kOpenWorldMap:
				if (!santiniHole || !transfer)
					return false;
				transfer->actions.push_back(action);
				break;
			case AgesEntryAction::kOverlayWallMap:
				if (!observatoryMap || !overlayObservatoryMap(data, section, *page.surfacePtr(), origin, verifyOnly))
					return false;
				break;
			default:
				return false;
			}
		}
		if (!filename.empty()) {
			Image::PCXDecoder image;
			if (!isLocalName(filename, ".pcx") || !loadSceneImage(data, section.appendComponent(filename), image) ||
			    image.getSurface()->w > kWidth || image.getSurface()->h > kHeight)
				return false;
			page.copyFrom(*image.getSurface());
			origin = Common::Point((kWidth - page.w) / 2, (kHeight - page.h) / 2);
			_system->getPaletteManager()->setPalette(image.getPalette());
			_system->getPaletteManager()->grabPalette(pagePalette, 0, 256);
			if (airBaseTrunk)
				trayFrame = pending.getValOrDefault(301) ? 0 : 9;
		}
		drawPage();
		return true;
	};
	bool closed = false;
	if (retainedFrame && !grabOpening(*retainedFrame))
		return false;
	if (document.name.equalsIgnoreCase("mug_book") && !grabOpening(Common::Point(20, 14)))
		return false;
	if (document.kind == 0 || phoneCode || cryptMovie || document.name.equalsIgnoreCase("todo_list_drawer")) {
		AgesEntryResult background;
		if (cabinetInterior || cryptMovie || document.name.equalsIgnoreCase("wolf_tooth") || document.name.equalsIgnoreCase("armoir_inside") ||
		    document.name.equalsIgnoreCase("t02z1a") || isWinslowCabinDetail(document) || phoneCode || airBaseTrunk ||
		    ((burningHouse || isFreightOfficeDetail(document) || isLosAngelesMuseumDetail(document) ||
		      isLosAngelesRoomDetail(document) || isLosAngelesEvidenceDetail(document)) &&
		     document.media.hasSuffixIgnoreCase(".tsh"))) {
			const auto opening = resolveDiscFile(data, section, listDiscSections(data), document.media, true);
			Common::Point topLeft(-1, -1);
			if (opening.empty() || !playSceneMovie(data, opening, &topLeft) || !grabOpening(topLeft))
				return false;
			if (cabinetInterior)
				scenes[document.name] = true;
		} else {
			background.actions.push_back({AgesEntryAction::kRestoreDetail,
			                              document.kind == 0 ? document.media : Common::String("C02Z11D.PCX")});
			if (!apply(background, closed, flags))
				return false;
		}
	}
	if (!apply(init, closed, flags)) {
		debug(1, "Black Dahlia: could not apply document INIT for %s", document.name.c_str());
		return false;
	}
	if (initCall.kind != AgesCall::kNone &&
	    (initCall.kind != AgesCall::kCommand || initCall.target != 36 ||
	     !script.resumeCall(document, initCall, flags, scenes, init) || init.view || !init.script.empty() ||
	     !apply(init, closed, flags)))
		return false;
	const auto execute = [&](uint index, uint16 item = 0) {
		AgesEntryResult result;
		AgesFlags pending = flags;
		AgesSceneFlags pendingScenes = scenes;
		AgesCall call;
		const bool freightFile = freightHintFlag && index >= 2 && index < document.events.size() &&
		                         document.events[index].kind == 9;
		if (freightFile && _freightFileSelections == 14)
			pending[freightHintFlag] = true;
		if (item) {
			const auto name = inventorySignal(data, item, document.name, pending, pendingScenes);
			if (name.empty() || !pending.getValOrDefault(item) ||
			    (!observatoryMap && pending.getValOrDefault(item + 60)))
				return false;
			if (!observatoryMap)
				pending[item + 60] = true;
			if (!script.executeSignal(document, name, 0, pending, pendingScenes, result, &call))
				return false;
		} else if (!enabled.getValOrDefault(index, true) ||
		           !script.executeViewEvent(document, index, pending, pendingScenes, result, &call)) {
			return false;
		}
		const uint noteCount = notes.size();
		const auto applyEvent = [&]() {
			if (result.view || (!result.script.empty() && !transfer) || !apply(result, closed, pending))
				return false;
			if (!result.script.empty()) {
				transfer->script = result.script;
				transfer->entry = result.entry;
				closed = true;
			}
			return true;
		};
		bool ok = applyEvent();
		AgesCall signalCaller;
		if (ok && call.kind == AgesCall::kSignal && rockPool) {
			signalCaller = call;
			ok = script.executeSignalEvent(document, signalCaller.target, pending, pendingScenes, result, &call) && applyEvent();
		}
		if (ok && call.kind == AgesCall::kCommand && (call.target == 11 || call.target == 22 || call.target == 47)) {
			AgesCall next;
			ok = script.resumeCall(document, call, pending, pendingScenes, result, &next) && applyEvent();
			call = next;
		}
		if (ok && signalCaller.kind && !call.kind && !closed)
			ok = script.resumeCall(document, signalCaller, pending, pendingScenes, result) && applyEvent();
		for (uint calls = 0; ok && call.kind == AgesCall::kDetail; ++calls) {
			if (calls >= 16) {
				ok = false;
				break;
			}
			const auto *child = script.findDetail(call.target);
			if (child && child->name.equalsIgnoreCase("show_casefile")) {
				AgesEntryResult refresh;
				ok = script.executeViewInit(*child, {}, pending, pendingScenes, refresh) &&
				     !refresh.view && refresh.script.empty() && !refresh.actions.empty() &&
				     refresh.actions.back().kind == AgesEntryAction::kCloseDetail;
				if (ok) {
					refresh.actions.pop_back();
					ok = apply(refresh, closed, pending);
				}
			} else {
				const uint originalNotes = _notebook.size();
				AgesFlags originalFlags = Common::move(_flags);
				AgesSceneFlags originalScenes = Common::move(_sceneFlags);
				_flags = Common::move(pending);
				_sceneFlags = Common::move(pendingScenes);
				const Common::Point testPoint(kWidth / 2, kHeight / 2);
				ok = child && (santiniBaseboard && child->name.equalsIgnoreCase("hole") ?
				               showPagedDocument(data, section, script, *child, verifyOnly, depth + 1, nullptr, transfer) :
				               showScriptDetail(data, section, script, *child, verifyOnly ? &testPoint : nullptr, depth + 1));
				pending = Common::move(_flags);
				pendingScenes = Common::move(_sceneFlags);
				_flags = Common::move(originalFlags);
				_sceneFlags = Common::move(originalScenes);
				for (uint i = originalNotes; ok && i < _notebook.size(); ++i)
					notes.push_back(Common::move(_notebook[i]));
				_notebook.resize(originalNotes);
			}
			AgesCall next;
			ok = ok && script.resumeCall(document, call, pending, pendingScenes, result, &next) && applyEvent();
			call = next;
		}
		if (ok && call.kind == AgesCall::kMenu) {
			Common::Array<AgesMenuChoice> choices;
			ok = script.getMenuChoices(document, call.target, pending, pendingScenes, choices);
			if (ok) {
				const uint16 target = verifyOnly && !choices.empty() ?
				                      (testMenuChoice ? testMenuChoice : choices.front().offset) : 0;
				const uint16 selected = chooseDialogue(data, choices, document.events[call.target].menuStyle, target);
				ok = !target || selected == target;
				if (ok && selected)
					ok = script.executeMenuChoice(document, call.target, selected, pending, pendingScenes, result) && apply(result, closed, pending);
			}
			ok = ok && script.resumeCall(document, call, pending, pendingScenes, result) && apply(result, closed, pending);
		}
		if (!ok) {
			debug(1, "Black Dahlia: could not execute document event %u for %s", index, document.name.c_str());
			notes.resize(noteCount);
			drawPage();
			return false;
		}
		flags = Common::move(pending);
		scenes = Common::move(pendingScenes);
		if (freightFile)
			_freightFileSelections = (_freightFileSelections + 1) % 15;
		return true;
	};
	uint left = 0;
	uint right = 0;
	const uint32 activeStart = _system->getMillis();
	for (uint i = 0; i < document.events.size(); ++i) {
		if (document.events[i].kind == 8 && !execute(i))
			return false;
		if (document.events[i].kind == 9) {
			// The two navigation handlers are the final events in these documents.
			left = right;
			right = i;
		}
	}
	if (page.empty() && !closed)
		return false;
	const bool laterCasefile = document.name.equalsIgnoreCase("casefile") &&
		Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
			return block.name.equalsIgnoreCase("show_casefile");
		}) != script.blocks.end();
	if (verifyOnly && retainedFrame) {
		const bool takeDahlia = document.name.equalsIgnoreCase("dahlia_treasure") && flags.getValOrDefault(237);
		const auto exit = Common::find_if(document.events.begin(), document.events.end(), [&](const AgesEvent &event) {
			return takeDahlia ? event.offset == 0x11d9 : script.getHotspotCursor(event) == 11;
		});
		if (exit == document.events.end() || !execute(exit - document.events.begin()) || !closed)
			return false;
	} else if (verifyOnly && santiniBaseboard) {
		if (!execute(1) || !closed || !flags.getValOrDefault(132) || !transfer || transfer->actions.empty())
			return false;
	} else if (verifyOnly && santiniHole) {
		if (!execute(2) || closed || !flags.getValOrDefault(130) ||
		    !execute(3) || !closed || !flags.getValOrDefault(132) || flags.getValOrDefault(53) ||
		    !scenes.getValOrDefault("jp333b2") || !transfer || transfer->actions.size() != 1)
			return false;
		debug(1, "Black Dahlia: verified the letter, envelope and original map request in C33A");
	} else if (verifyOnly && !testEvents.empty()) {
		for (uint16 offset : testEvents) {
			const auto action = Common::find_if(document.events.begin(), document.events.end(), [offset](const AgesEvent &event) {
				return event.offset == offset;
			});
			if (action == document.events.end() || !execute(action - document.events.begin())) {
				warning("Black Dahlia: could not activate detail event %04x in %s", offset, document.name.c_str());
				return false;
			}
		}
		const auto exit = Common::find_if(document.events.begin(), document.events.end(), [&](const AgesEvent &event) {
			return script.getHotspotCursor(event) == 11;
		});
		if (exit == document.events.end() || !execute(exit - document.events.begin()) || !closed)
			return false;
	} else if (verifyOnly && laterCasefile) {
		uint tabs = 0;
		uint exit = document.events.size();
		for (uint i = 0; i < document.events.size(); ++i) {
			if (document.events[i].kind != 9 || !enabled.getValOrDefault(i, true))
				continue;
			if (script.getHotspotCursor(document.events[i]) == 11) {
				exit = i;
				continue;
			}
			if (!execute(i) || closed)
				return false;
			++tabs;
		}
		if (tabs != 19 || enabled.getValOrDefault(20, true) ||
		    exit == document.events.size() || !execute(exit) || !closed)
			return false;
		debug(1, "Black Dahlia: verified C31A's nineteen casefile tabs and the return to their index");
	} else if (verifyOnly && document.name.hasPrefixIgnoreCase("c31z")) {
		if (!closed) {
			const auto exit = Common::find_if(document.events.begin(), document.events.end(), [&](const AgesEvent &event) {
				return script.getHotspotCursor(event) == 11;
			});
			if (exit == document.events.end() || !execute(exit - document.events.begin()) || !closed)
				return false;
		}
	} else if (verifyOnly && document.name.equalsIgnoreCase("casefile")) {
		if (!execute(left) || closed || !flags.getValOrDefault(318) ||
		    !execute(1) || closed || !flags.getValOrDefault(22) || !flags.getValOrDefault(23) ||
		    !execute(right) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("police_report")) {
		if (document.events.size() < 3)
			return false;
		const Common::String finsterLabel = script.getHotspotLabel(document.events[1]);
		const Common::String detectiveLabel = script.getHotspotLabel(document.events[2]);
		if (finsterLabel.empty() || detectiveLabel.empty() || finsterLabel == detectiveLabel ||
		    !script.getHotspotLabel(document.events[right]).empty() ||
		    !execute(1) || execute(1) || !scenes.getValOrDefault("bs101c1a") ||
		    !execute(2) || execute(2) || !scenes.getValOrDefault("bs101ic2") ||
		    !execute(right) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("finster")) {
		if (!closed || !scenes.getValOrDefault("bs101ic1"))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("mug_book")) {
		const bool revisited = flags.getValOrDefault(102);
		if (flags.getValOrDefault(301) == revisited || flags.getValOrDefault(302) != revisited ||
		    !scenes.getValOrDefault("jp103vo1") || _mixer->isSoundHandleActive(speech.handle) == revisited)
			return false;
		for (uint16 pageFlag = revisited ? 303 : 302; pageFlag <= 308; ++pageFlag) {
			if (!execute(right) || !flags.getValOrDefault(pageFlag) || !flags.getValOrDefault(102))
				return false;
		}
		if (execute(right) || !execute(left) || flags.getValOrDefault(308) || !execute(2) || !closed)
			return false;
		debug(1, "Black Dahlia: verified C03A album pages and flag 102 (%s)", revisited ? "revisit" : "first visit");
	} else if (verifyOnly && document.name.equalsIgnoreCase("invitation")) {
		if (!execute(right) || !closed)
			return false;
	} else if (verifyOnly && counter) {
		if (!execute(2) || closed || !flags.getValOrDefault(106) ||
		    !execute(2) || closed || !flags.getValOrDefault(106) || !execute(0) || !closed)
			return false;
	} else if (verifyOnly && collectible) {
		if (!execute(right) || !closed || !flags.getValOrDefault(103))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("inv3")) {
		if (!execute(right) || !flags.getValOrDefault(331) || !flags.getValOrDefault(29) ||
		    !execute(right) || flags.getValOrDefault(331) || !flags.getValOrDefault(29))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("floorboard")) {
		if (!execute(right) || !flags.getValOrDefault(118) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("lockbox")) {
		if (!execute(right) || !flags.getValOrDefault(301) || !execute(right) || !closed)
			return false;
	} else if (verifyOnly && lockboxInventory) {
		if (!execute(left) || !flags.getValOrDefault(119) || !execute(right) || !flags.getValOrDefault(114))
			return false;
	} else if (verifyOnly && armoireHandle) {
		if (!execute(0, 114) || !flags.getValOrDefault(174) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("seal_puzzle")) {
		if (!execute(right) || !flags.getValOrDefault(227) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("c30book")) {
		if (!flags.getValOrDefault(301) || flags.getValOrDefault(302) ||
		    !execute(2) || !flags.getValOrDefault(302) ||
		    !execute(1) || !flags.getValOrDefault(301) || flags.getValOrDefault(302) ||
		    !execute(right) || !closed)
			return false;
		debug(1, "Black Dahlia: verified both C30A book pages and the exit");
	} else if (verifyOnly && (document.name.equalsIgnoreCase("book3") || document.name.equalsIgnoreCase("raven_book"))) {
		if (!execute(right) || !flags.getValOrDefault(113) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("raven_feather")) {
		if (!flags.getValOrDefault(113) || !scenes.getValOrDefault("vo212a") || !execute(right) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("safe")) {
		if (!execute(right) || !flags.getValOrDefault(42) || !execute(left) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("safe_puzzle")) {
		if (!execute(right) || !flags.getValOrDefault(222) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("safe_open")) {
		if (!execute(2) || !execute(1) || closed || !execute(3) ||
		    !scenes.getValOrDefault("c15z20f") || !execute(1) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("pensky_file")) {
		for (int flag = 302; flag <= 305; ++flag) {
			if (!execute(right) || !flags.getValOrDefault(flag) || closed)
				return false;
		}
		if (!execute(right) || !scenes.getValOrDefault("c15z20f") || !execute(1) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("level_4_pass")) {
		if (!execute(right) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("armoir")) {
		if (!execute(right) || !flags.getValOrDefault(109) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("armoir_inside")) {
		if (!execute(1) || !flags.getValOrDefault(109) || !execute(0) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("armoir_mid1")) {
		if (!execute(3) || !flags.getValOrDefault(109) || !execute(1) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("armoir_mid1_2")) {
		if (!flags.getValOrDefault(109) || !execute(right) || !execute(left) || !closed)
			return false;
	} else if (verifyOnly && matchbook) {
		const uint flip = 2, open = 4;
		if (document.events.size() <= open || document.events[flip].offset != 0x1d58 ||
		    document.events[open].offset != 0x1e03 || !flags.getValOrDefault(35))
			return false;
		if (!execute(open) || !scenes.getValOrDefault("inv21b1") || !execute(right) || !execute(flip)) {
			warning("Black Dahlia: matchbook opening failed (flipped %d, open enabled %d, opened %d)",
			        flags.getValOrDefault(331), enabled.getValOrDefault(open, true), scenes.getValOrDefault("inv21b1"));
			return false;
		}
	} else if (verifyOnly && document.name.equalsIgnoreCase("wolf_tooth")) {
		if (!execute(right) || !flags.getValOrDefault(112) || !execute(left) || (!closed && !execute(left)) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("ashes")) {
		if (!execute(right) || !closed || !scenes.getValOrDefault("cin2d1b") || notes.size() != 1)
			return false;
	} else if (verifyOnly && (document.name.equalsIgnoreCase("vase_mid") || document.name.equalsIgnoreCase("vase"))) {
		const auto bounds = script.getHotspotBounds(document.events[right], true);
		const Common::Point nested = hotspotOrigin() + Common::Point(bounds.left + bounds.width() / 2, bounds.top + bounds.height() / 2);
		if (hotspotAt(nested) != int(right) || !execute(right) || (!closed && !execute(left)) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("vase_stuff")) {
		if (!closed && (!execute(right) || !closed))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("cart_closeup")) {
		const auto bounds = script.getHotspotBounds(document.events[right], true);
		const Common::Point statuette = hotspotOrigin() + Common::Point(bounds.left + bounds.width() / 2, bounds.top + bounds.height() / 2);
		if (hotspotAt(statuette) != int(right) || !execute(right) || !flags.getValOrDefault(108) ||
		    enabled.getValOrDefault(right, true) || !execute(left) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("read_book1")) {
		if (!flags.getValOrDefault(301))
			return false;
		for (uint16 flag = 302; flag <= 306; ++flag) {
			if (!execute(right) || !flags.getValOrDefault(flag) || closed)
				return false;
		}
		for (uint16 flag = 306; flag >= 302; --flag) {
			if (!execute(left) || flags.getValOrDefault(flag) || closed)
				return false;
		}
		if (!execute(left) || !closed)
			return false;
		debug(1, "Black Dahlia: verified the six library book pages and scripted exit");
	} else if (verifyOnly && document.name.equalsIgnoreCase("candlesticks")) {
		if (!execute(left) || !closed || !flags.getValOrDefault(131))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("candle_puzzle")) {
		if (!flags.getValOrDefault(233) || !execute(right) || !flags.getValOrDefault(131) ||
		    enabled.getValOrDefault(right, true) || !execute(left))
			return false;
	} else if (verifyOnly && airBaseTrunk) {
		const auto letters = Common::find_if(document.events.begin(), document.events.end(), [](const AgesEvent &event) {
			return event.offset == 0x1585;
		});
		if (letters == document.events.end() || trayFrames.size() != 10)
			return false;
		const auto bounds = script.getHotspotBounds(*letters, true);
		const Common::Point point = hotspotOrigin() + Common::Point(bounds.left + bounds.width() / 2, bounds.top + bounds.height() / 2);
		if (!overTray(point))
			return false;
		trayDragX = point.x;
		trayDragFrame = trayFrame;
		moveTray(point.x + 225);
		trayDragX = -1;
		drawPage();
		if (hotspotAt(point) != letters - document.events.begin() || !execute(letters - document.events.begin()) ||
		    !closed || !flags.getValOrDefault(140) || !flags.getValOrDefault(150))
			return false;
	} else if (verifyOnly && runeBagDetail) {
		if (!execute(0, 104))
			return false;
		if (flags.getValOrDefault(220)) {
			if (!closed || flags.getValOrDefault(104) || !scenes.getValOrDefault("e13d"))
				return false;
		} else if (closed || !flags.getValOrDefault(104) || flags.getValOrDefault(164) || !execute(right) || !closed) {
			return false;
		}
	} else if (verifyOnly && document.name.equalsIgnoreCase("t02_desk")) {
		if (!execute(2) || closed || !execute(1) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("t02z1a")) {
		if (!execute(1) || closed || !execute(0) || !closed)
			return false;
	} else if (verifyOnly && seatingChart) {
		if (!flags.getValOrDefault(301) || execute(right) ||
		    !execute(left) || !flags.getValOrDefault(302) ||
		    !execute(left) || !flags.getValOrDefault(303) || execute(left) ||
		    !execute(right) || flags.getValOrDefault(303) ||
		    !execute(right) || flags.getValOrDefault(302) || execute(right) ||
		    !execute(1) || !closed)
			return false;
		debug(1, "Black Dahlia: verified all three conductor seating chart pages and both navigation limits");
	} else if (verifyOnly && phoneCode) {
		if (!closed || !scenes.getValOrDefault("to5l1ie"))
			return false;
	} else if (verifyOnly && isWinslowCabinDetail(document)) {
		if (!execute(right) || !closed)
			return false;
	} else if (verifyOnly && document.media.equalsIgnoreCase("l02z1.pcx")) {
		if (!execute(right) || !closed || !flags.getValOrDefault(141))
			return false;
	} else if (verifyOnly && isFreightOfficeDetail(document)) {
		const auto eventAt = [&](uint16 address) {
			const auto event = Common::find_if(document.events.begin(), document.events.end(),
			                                  [address](const AgesEvent &candidate) { return candidate.offset == address; });
			return event != document.events.end() && execute(event - document.events.begin());
		};
		if (document.name.equalsIgnoreCase("memo")) {
			if (!flags.getValOrDefault(301) || !execute(right) || !flags.getValOrDefault(302) ||
			    !execute(right) || !flags.getValOrDefault(303) || !execute(right) || !flags.getValOrDefault(301))
				return false;
		} else if (document.media.equalsIgnoreCase("l03z1.pcx") || document.media.equalsIgnoreCase("l03z1a.tsh")) {
			if (!execute(right) || closed)
				return false;
		} else if (document.media.equalsIgnoreCase("l03z1a1.pcx")) {
			if (flags.getValOrDefault(301) || !execute(right) || !flags.getValOrDefault(301) ||
			    !execute(right) || flags.getValOrDefault(301))
				return false;
		} else if (document.media.equalsIgnoreCase("l03z2.pcx")) {
			if (!eventAt(0x1555) || !eventAt(0x158b) || !eventAt(0x15c1) || !flags.getValOrDefault(63))
				return false;
		} else if (document.media.equalsIgnoreCase("l03z2a.tsh") || document.media.equalsIgnoreCase("l03z2b.tsh")) {
			const bool first = document.media.equalsIgnoreCase("l03z2a.tsh");
			const uint attempts = first ? 8 : 7;
			for (uint i = 0; i < attempts; ++i) {
				if (!execute(2 + i) || closed || flags.getValOrDefault(63))
					return false;
			}
			if (!first && (!scenes.getValOrDefault("jp5l3ee") || flags.getValOrDefault(freightHintFlag)))
				return false;
		} else if (document.media.equalsIgnoreCase("l03z2c.tsh")) {
			if (!eventAt(0x2082) || closed || !flags.getValOrDefault(63))
				return false;
		} else if (document.media.equalsIgnoreCase("l03z4a.pcx")) {
			if (execute(left) || !execute(right) || execute(right) || !execute(left) || execute(left))
				return false;
		}
		const auto exit = Common::find_if(document.events.begin(), document.events.end(), [&](const AgesEvent &event) {
			return event.kind == 9 && script.getHotspotCursor(event) == 11;
		});
		if (exit == document.events.end() || !execute(exit - document.events.begin()) || !closed)
			return false;
	} else if (verifyOnly && document.kind == 2 && document.name.equalsIgnoreCase("wrong_file")) {
		if (!closed)
			return false;
	} else if (verifyOnly && document.media.equalsIgnoreCase("l08z1.pcx")) {
		if (!execute(right) || !closed || !flags.getValOrDefault(147) || !flags.getValOrDefault(74))
			return false;
	} else if (verifyOnly && (document.media.equalsIgnoreCase("l12z6.pcx") || document.media.equalsIgnoreCase("l12z6a.pcx"))) {
		if (!execute(right) || !closed || !flags.getValOrDefault(145) || !scenes.getValOrDefault("jp612b"))
			return false;
	} else if (verifyOnly && document.media.equalsIgnoreCase("l14z3338.pcx")) {
		if (!execute(1) || closed || !scenes.getValOrDefault("jp614b") || flags.getValOrDefault(144) ||
		    !execute(5) || closed || !flags.getValOrDefault(144) || !flags.getValOrDefault(73) ||
		    !execute(0) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("es_locker")) {
		if (!execute(right) || closed || !execute(left) || closed || !flags.getValOrDefault(144) ||
		    execute(left) || !execute(1) || !closed)
			return false;
	} else if (verifyOnly && document.media.equalsIgnoreCase("l14z2a1.pcx")) {
		if (!execute(right) || !closed || !flags.getValOrDefault(144))
			return false;
	} else if (verifyOnly && document.media.equalsIgnoreCase("l16z1.pcx")) {
		if (!execute(right) || closed || !scenes.getValOrDefault("l16_requisition") ||
		    !scenes.getValOrDefault("vo616b") || !execute(left) || !closed)
			return false;
	} else if (verifyOnly && requisition) {
		if (!scenes.getValOrDefault("vo616b") || !execute(right) || !closed)
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("inv35")) {
		if (!execute(right) || closed || !flags.getValOrDefault(149) || execute(right))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("inv48")) {
		if (!execute(right) || closed || !flags.getValOrDefault(331) ||
		    !execute(right) || closed || flags.getValOrDefault(331))
			return false;
	} else if (verifyOnly && document.name.equalsIgnoreCase("todo_list_drawer")) {
		if (!execute(right) || closed || !execute(left) || !closed)
			return false;
	} else if (verifyOnly && observatoryMap) {
		if (!execute(0, 149) || !closed || flags.getValOrDefault(209))
			return false;
	} else if (verifyOnly && burningHouse) {
		if (document.media.equalsIgnoreCase("l20z1.pcx") && (!execute(2) || closed))
			return false;
		if (document.kind == 2 && document.name.equalsIgnoreCase("cabinet3")) {
			if (!transfer || !execute(right) || !closed || transfer->script.empty())
				return false;
		} else {
			const auto exitEvent = Common::find_if(document.events.begin(), document.events.end(),
			    [&](const AgesEvent &event) { return script.getHotspotCursor(event) == 11; });
			if (exitEvent == document.events.end() || !execute(exitEvent - document.events.begin()) || !closed)
				return false;
		}
	} else if (verifyOnly && isLosAngelesEvidenceDetail(document)) {
		if (document.kind == 2 && document.name.equalsIgnoreCase("trash")) {
			if (execute(3) || !execute(2) || !flags.getValOrDefault(148) || execute(2) ||
			    !execute(3) || !flags.getValOrDefault(76) || !scenes.getValOrDefault("vo617b") ||
			    !execute(4) || !execute(5) || !execute(1) || !closed)
				return false;
		} else if (document.media.equalsIgnoreCase("l17z2_1.pcx") || document.media.equalsIgnoreCase("l18z1a.pcx")) {
			if (!execute(right) || !closed)
				return false;
		} else if (document.media.equalsIgnoreCase("l18z1.tsh")) {
			if (!execute(right) || closed || !flags.getValOrDefault(146) || execute(right) ||
			    !execute(left) || !closed)
				return false;
		} else {
			const auto exit = Common::find_if(document.events.begin(), document.events.end(), [&](const AgesEvent &event) {
				return event.kind == 9 && script.getHotspotCursor(event) == 11;
			});
			if (exit == document.events.end() || !execute(exit - document.events.begin()) || !closed)
				return false;
		}
	} else if (verifyOnly && isLosAngelesMuseumDetail(document)) {
		const auto eventAt = [&](uint16 address) {
			const auto event = Common::find_if(document.events.begin(), document.events.end(),
			                                  [address](const AgesEvent &candidate) { return candidate.offset == address; });
			return event != document.events.end() && execute(event - document.events.begin());
		};
		if (document.name.equalsIgnoreCase("nightstand")) {
			for (uint16 address : {0x0da0, 0x0dd6, 0x0dfc, 0x0e58}) {
				if (!eventAt(address))
					return false;
			}
			if (!flags.getValOrDefault(143) || !flags.getValOrDefault(66))
				return false;
		} else if (document.name.equalsIgnoreCase("nsdrawer1")) {
			if (flags.getValOrDefault(143) ? eventAt(0x0f3d) : !eventAt(0x0f3d))
				return false;
		} else if (document.name.equalsIgnoreCase("nsdrawer3")) {
			if (!eventAt(0x102c) || !eventAt(0x0ff6))
				return false;
		} else if (document.name.equalsIgnoreCase("closet")) {
			if (!eventAt(0x0cfa))
				return false;
		} else if (document.name.equalsIgnoreCase("dresser")) {
			for (uint16 address : {0x1175, 0x11ab, 0x11e1, 0x124d, 0x12ef}) {
				if (!eventAt(address))
					return false;
			}
		}
		const auto exit = Common::find_if(document.events.begin(), document.events.end(), [&](const AgesEvent &event) {
			return event.kind == 9 && script.getHotspotCursor(event) == 11;
		});
		if (exit == document.events.end() || !execute(exit - document.events.begin()) || !closed)
			return false;
	} else if (verifyOnly && (document.name.equalsIgnoreCase("porter_station") ||
	                          document.name.equalsIgnoreCase("baggage_chart") ||
	                          document.name.equalsIgnoreCase("train_map"))) {
		if (!execute(right) || closed || !execute(left) || !closed)
			return false;
	} else if (verifyOnly && (baggageList || document.name.equalsIgnoreCase("train_map2") || document.name.equalsIgnoreCase("get_string"))) {
		if (!execute(right) || !closed)
			return false;
	} else if (verifyOnly && cabinet) {
		if (execute(0, 100) || !execute(1) || closed || !execute(0, 126) || !closed ||
		    !flags.getValOrDefault(186) || !scenes.getValOrDefault("inside_cabinet"))
			return false;
	} else if (verifyOnly && cabinetInterior) {
		if (!execute(1) || closed || !execute(2) || closed || !execute(0) || !closed)
			return false;
		debug(1, "Black Dahlia: verified both documents inside the office cabinet");
	} else if (verifyOnly && artifactSlot) {
		if (execute(0, 100) || !execute(0, 133) || !closed || flags.getValOrDefault(133))
			return false;
	} else if (verifyOnly && rockPool) {
		if (execute(0, 100) || !execute(0, 134) || !closed || !flags.getValOrDefault(245) || flags.getValOrDefault(134))
			return false;
	} else if (verifyOnly && isCryptObjectDetail(document)) {
		const bool inspect = document.name.equalsIgnoreCase("e08mid") || document.name.equalsIgnoreCase("e08mid3") ||
		                     document.name.equalsIgnoreCase("e07h3z4") || document.name.equalsIgnoreCase("e10z1") ||
		                     document.name.equalsIgnoreCase("e10z2");
		if (!execute(inspect ? right : left) || (!closed && !execute(left)))
			return false;
	} else if (verifyOnly && (isSinglePageDocument(document) || isOfficeCabinetDetail(document))) {
		if (page.empty() || !execute(right) || !closed)
			return false;
		debug(1, "Black Dahlia: verified the scripted detail and exit for %s", document.name.c_str());
	} else if (verifyOnly) {
		if (document.name.equalsIgnoreCase("pensky_notes") &&
		    (_system->getMillis() - activeStart < 2000 || !_mixer->isSoundHandleActive(speech.handle)))
			return false;
		// Both four-page documents exercise each transition in both directions.
		if ((!document.name.equalsIgnoreCase("nazi_notes") && !document.name.equalsIgnoreCase("pensky_notes")) ||
		    !flags.getValOrDefault(301))
			return false;
		for (uint16 pageFlag = 302; pageFlag <= 304; ++pageFlag) {
			if (!execute(right) || !flags.getValOrDefault(pageFlag))
				return false;
			const auto bounds = script.getHotspotBounds(document.events[left], true);
			if (!updateCursor(hotspotOrigin() + Common::Point(bounds.left + bounds.width() / 2, bounds.top + bounds.height() / 2)) ||
			    mouse.resource() != 0)
				return false;
			mouse.advance(1000);
			mouse.advance(1050);
			if (mouse.frame() != 1)
				return false;
			mouse.advance(1750);
			if (mouse.frame() != 0)
				return false;
			mouse.showDefault();
		}
		if (execute(right))
			return false;
		for (uint16 pageFlag = 304; pageFlag >= 302; --pageFlag) {
			if (!execute(left) || flags.getValOrDefault(pageFlag))
				return false;
		}
		if (cursors.getValOrDefault(left) != 11 || !mouse.select(cursors[left]) || mouse.resource() != 11 ||
		    !mouse.select(10) || mouse.resource() != 10 || !mouse.showDefault() || mouse.resource() != 23)
			return false;
		if (!execute(left) || !closed)
			return false;
		debug(1, "Black Dahlia: verified four pages and ACTIVE for %s", document.name.c_str());
	} else {
		Common::Event event;
		while (!closed && !shouldQuit()) {
			if (burningHouse && _fireDelay && _system->getMillis() - _fireStarted >= _fireDelay)
				break;
			updateSceneMusic();
			while (!closed && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					closed = true;
				if (event.type == Common::EVENT_LBUTTONDOWN && overTray(event.mouse)) {
					trayDragX = event.mouse.x;
					trayDragFrame = trayFrame;
				}
				if (trayDragX >= 0 && (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONUP)) {
					moveTray(event.mouse.x);
					drawPage();
					if (event.type == Common::EVENT_LBUTTONUP)
						trayDragX = -1;
					continue;
				}
				if (acceptsInventory && requestDetailInventory(data, event)) {
					updateLabel(-1);
					const uint16 item = chooseInventoryItem(data, flags, (cabinet || artifactSlot || rockPool) ? document.name : Common::String());
					const bool handled = !item || (runeBagDetail && item == 104 && !flags.getValOrDefault(220) ?
					                               showRunePuzzle(data, flags, false) : execute(0, item));
					if (!handled && !shouldQuit())
						playInventoryRejection(data);
					if (!closed)
						drawPage();
				}
				if (event.type != Common::EVENT_LBUTTONUP)
					continue;
				const int index = hotspotAt(event.mouse);
				if (rockPool)
					debug(2, "Black Dahlia: P47 detail click (%d,%d) selected %d", event.mouse.x, event.mouse.y, index);
				if (index >= 0) {
					updateLabel(-1);
					execute(index);
				}
			}
			if (!closed && !shouldQuit()) {
				updateCursor(_eventMan->getMousePos());
				mouse.advance(_system->getMillis());
				// The backend composites the cursor even when the page pixels are unchanged.
				_system->updateScreen();
				_system->delayMillis(10);
			}
		}
	}
	if (shouldQuit())
		return false;
	_flags = Common::move(flags);
	_sceneFlags = Common::move(scenes);
	for (auto &note : notes)
		_notebook.push_back(Common::move(note));
	return true;
}

static bool isPanoramaDocumentCall(const AgesScript &script, const AgesCall &call) {
	if (call.kind != AgesCall::kDetail)
		return false;
	const auto *detail = script.findDetail(call.target);
	return detail && (detail->name.equalsIgnoreCase("gun_drawer") || detail->name.equalsIgnoreCase("todo_list_drawer") ||
	                  detail->name.equalsIgnoreCase("mug_book") || detail->name.equalsIgnoreCase("phone") ||
	                  detail->name.equalsIgnoreCase("holy_card") || detail->name.equalsIgnoreCase("counter") ||
	                  detail->name.equalsIgnoreCase("newspaper") || detail->name.equalsIgnoreCase("dresser_lock") ||
	                  isOfficeCabinetDetail(*detail) || isCryptObjectDetail(*detail) ||
	                  detail->name.equalsIgnoreCase("floorboard") || detail->name.equalsIgnoreCase("baseboard") ||
	                  detail->name.equalsIgnoreCase("ashes") || detail->name.equalsIgnoreCase("cart_closeup") ||
	                  detail->name.equalsIgnoreCase("vase_mid") || detail->name.equalsIgnoreCase("armoir") ||
	                  detail->name.equalsIgnoreCase("safe") || detail->name.equalsIgnoreCase("seal_puzzle") ||
	                  detail->name.equalsIgnoreCase("candlesticks") || detail->name.equalsIgnoreCase("treasure") ||
	                  detail->name.equalsIgnoreCase("dahlia_treasure") ||
	                  detail->name.equalsIgnoreCase("book3") || detail->name.equalsIgnoreCase("turntable_zoom") ||
	                  detail->name.hasPrefixIgnoreCase("e13z") || detail->name.equalsIgnoreCase("trunk") ||
	                  detail->name.equalsIgnoreCase("porter_station") || isTrainDoorDetail(*detail) || isWinslowCrateDetail(*detail) ||
	                  detail->name.equalsIgnoreCase("train_map") || detail->name.equalsIgnoreCase("baggage_chart") ||
	                  detail->name.equalsIgnoreCase("get_string") || isConductorDeskDetail(*detail) || isWinslowCabinDetail(*detail) ||
	                  isLosAngelesPhone(*detail) || isFreightOfficeDetail(*detail) || isLosAngelesMuseumDetail(*detail) ||
	                  isLosAngelesPassDetail(*detail) || isLosAngelesHallDoor(*detail) || isLosAngelesRoomDetail(*detail) ||
	                  isLosAngelesLockerDetail(*detail) || isLosAngelesStudioDetail(*detail) ||
	                  isLosAngelesEvidenceDetail(*detail) || isBurningHouseDetail(*detail) ||
	                  detail->name.equalsIgnoreCase("cuckoo_puzzle") ||
	                  detail->media.equalsIgnoreCase("l02z1.pcx") ||
	                  isSinglePageDocument(*detail));
}

static bool isPanoramaPuzzleCall(const AgesCall &call) {
	return call.kind == AgesCall::kCommand && (call.target == 21 || call.target == 27 || call.target == 29 || call.target == 32 || call.target == 34 || call.target == 35 ||
	       call.target == 38 || call.target == 39 || call.target == 40 || call.target == 41 || call.target == 42 ||
	       call.target == 44 || call.target == 73);
}

static bool supportsGameEnd(const AgesEntryResult &result) {
	return !result.actions.empty() && result.actions.back().kind == AgesEntryAction::kEndGame &&
	       !result.view && result.script.empty();
}

static bool startsBaggageTimer(const AgesBlock &view, const AgesEntryResult &result) {
	return view.media.equalsIgnoreCase("t03s2.pcx") && !result.view && result.script.empty() &&
	       !result.actions.empty() && result.actions.back().kind == AgesEntryAction::kScheduleDetail;
}

static bool supportsScriptTransfer(const AgesEntryResult &result) {
	if (result.script.empty() || result.view)
		return false;
	for (const auto &action : result.actions) {
		if (action.kind != AgesEntryAction::kPlayMovie && action.kind != AgesEntryAction::kSetSubtitle &&
		    action.kind != AgesEntryAction::kStopSample && action.kind != AgesEntryAction::kSetLoopVolume &&
		    action.kind != AgesEntryAction::kClearLightingTable &&
		    action.kind != AgesEntryAction::kDisableFlashlight && action.kind != AgesEntryAction::kSetViewVisibility &&
		    action.kind != AgesEntryAction::kSetNextNode && action.kind != AgesEntryAction::kSetCentering &&
		    action.kind != AgesEntryAction::kSetHelp && action.kind != AgesEntryAction::kSetCurrentActive &&
		    action.kind != AgesEntryAction::kAppendNotebook &&
		    action.kind != AgesEntryAction::kSetToolbar &&
		    action.kind != AgesEntryAction::kBlackPalette && action.kind != AgesEntryAction::kClearScreen &&
		    !(action.kind == AgesEntryAction::kSetMusic && (action.media.equalsIgnoreCase("stop") ||
		      action.media.equalsIgnoreCase("fade") || action.media.equalsIgnoreCase("restore"))))
			return false;
	}
	return true;
}

static bool supportsMovieTransfer(const AgesEntryResult &result) {
	if (!result.view || !result.script.empty())
		return false;
	if (result.view->kind == 3 && (result.view->media.equalsIgnoreCase("c33s1a.pcx") ||
	                              result.view->media.equalsIgnoreCase("c33s1b.pcx"))) {
		using Action = AgesEntryAction;
		const auto &actions = result.actions;
		return (actions.size() == 3 && actions[0].kind == Action::kPlaySample &&
		        actions[1].kind == Action::kBlackPalette && actions[2].kind == Action::kClearScreen) ||
		       (result.view->media.equalsIgnoreCase("c33s1b.pcx") && actions.size() == 4 &&
		        actions[0].kind == Action::kSetCurrentActive && actions[1].kind == Action::kSetSubtitle &&
		        actions[2].kind == Action::kPlayMovie && actions[3].kind == Action::kSetNextNode);
	}
	if (result.view->kind == 2 && result.view->name.equalsIgnoreCase("window_of_opportunity")) {
		using Action = AgesEntryAction;
		return Common::find_if(result.actions.begin(), result.actions.end(), [](const AgesEntryAction &action) {
			return action.kind != Action::kSetToolbar &&
			       !(action.kind == Action::kSetMusic && action.media.equalsIgnoreCase("stop"));
		}) == result.actions.end();
	}
	const bool losAngeles = isWarehouseMovie(*result.view) || result.view->media.equalsIgnoreCase("l02s1.smk") ||
	                       result.view->media.hasPrefixIgnoreCase("l08s") ||
	                       result.view->media.hasPrefixIgnoreCase("l16s2_") ||
	                       (result.view->kind == 2 && result.view->offset == 0x08c3 &&
	                        result.view->name.equalsIgnoreCase("window"));
	if (!losAngeles && result.view->kind != 1 && result.view->kind != 2)
		return false;
	return Common::find_if(result.actions.begin(), result.actions.end(), [losAngeles](const AgesEntryAction &action) {
		using Action = AgesEntryAction;
		return action.kind != Action::kBlackPalette && action.kind != Action::kClearScreen &&
		       !(losAngeles && (action.kind == Action::kPlayMovie || action.kind == Action::kSetSubtitle ||
		                        action.kind == Action::kSetToolbar || action.kind == Action::kSetCurrentActive ||
		                        action.kind == Action::kRefreshView || action.kind == Action::kSetNextNode));
	}) == result.actions.end();
}

static bool isGrateCinematic(const AgesBlock &view, const AgesEntryResult &result) {
	using Action = AgesEntryAction;
	const auto &actions = result.actions;
	return view.media.equalsIgnoreCase("c39s1.smk") && !result.view && result.script.empty() &&
	       actions.size() == 5 && actions[0].kind == Action::kStopSample &&
	       actions[1].kind == Action::kSetMusic && actions[1].media.equalsIgnoreCase("fade") &&
	       actions[2].kind == Action::kSetSubtitle && actions[3].kind == Action::kPlayMovie &&
	       actions[4].kind == Action::kSetInteraction;
}

static bool isTunnelFanSwitch(const AgesBlock &view, const AgesEntryResult &result) {
	using Action = AgesEntryAction;
	const auto &actions = result.actions;
	return view.media.equalsIgnoreCase("c35_4s1.smk") && !result.view && result.script.empty() &&
	       actions.size() == 7 && actions[0].kind == Action::kSetPage &&
	       actions[1].kind == Action::kPlaySample && actions[2].kind == Action::kDrawOverlay &&
	       (actions[3].kind == Action::kStopSample || actions[3].kind == Action::kPlayLoop) &&
	       actions[4].kind == Action::kSetMapPause && actions[5].kind == Action::kSetPage &&
	       actions[6].kind == Action::kRefreshView;
}

static bool isTunnelLever(const AgesBlock &view, const AgesEntryResult &result) {
	using Action = AgesEntryAction;
	if (!view.media.equalsIgnoreCase("c35_2s1b.pcx") || result.view || !result.script.empty())
		return false;
	uint overlays = 0;
	for (const auto &action : result.actions) {
		if (action.kind == Action::kPlayOverlayMovie) {
			if (!action.media.hasSuffixIgnoreCase(".smk"))
				return false;
			++overlays;
		} else if (action.kind != Action::kSetPage && action.kind != Action::kSetInteraction &&
		           action.kind != Action::kSetActivePlay &&
		           action.kind != Action::kPlaySample) {
			return false;
		}
	}
	return overlays == 2;
}

static bool supportsPanoramaInsert(const AgesEntryResult &result) {
	using Action = AgesEntryAction;
	if (result.view || !result.script.empty())
		return false;
	uint movies = 0;
	bool activePlay = false;
	for (const auto &action : result.actions) {
		switch (action.kind) {
		case Action::kPlayOverlayMovie:
			if (!isLocalName(action.media, ".smk"))
				return false;
			++movies;
			break;
		case Action::kSetActivePlay:
			activePlay = action.first == 1;
			break;
		case Action::kSetPage:
		case Action::kPlaySample:
		case Action::kSetInteraction:
		case Action::kRefreshView:
			break;
		default:
			return false;
		}
	}
	return activePlay && movies == 1;
}

static Common::String inventorySignal(Common::FSDirectory &data, uint16 flag, const Common::String &viewName,
                                      const AgesFlags &flags, const AgesSceneFlags &scenes) {
	if (flag < 100 || flag >= 160)
		return {};
	Common::String targets;
	if (!readGameText(data, flag + 160, targets))
		return {};

	if (targets.hasPrefix("~~")) {
		targets = targets.substr(2);
	} else if (targets.hasPrefix("~!")) {
		const size_t end = targets.find('~', 2);
		if (end == Common::String::npos || end == 2)
			return {};
		uint id = 0;
		size_t index = 2;
		for (; index < end && Common::isDigit(targets[index]); ++index) {
			id = id * 10 + targets[index] - '0';
			if (id > 0x7fff)
				return {};
		}
		const bool blocked = index == end ? !id || flags.getValOrDefault(id) :
		                     scenes.getValOrDefault(targets.substr(2, end - 2));
		if (blocked)
			return {};
		targets = targets.substr(end + 1);
	} else if (targets.hasPrefix("~")) {
		const size_t end = targets.find('~', 1);
		if (end == Common::String::npos || end == 1)
			return {};
		if (!scenes.getValOrDefault(targets.substr(1, end - 1)))
			return {};
		targets = targets.substr(end + 1);
	}
	const bool numbered = targets.size() >= 3 && targets[0] >= '1' && targets[0] <= '9' && targets[1] == ':';
	Common::StringTokenizer views(numbered ? targets.substr(2) : targets, "/");
	while (!views.empty()) {
		if (views.nextToken().equalsIgnoreCase(viewName))
			return numbered ? Common::String::format("use_inventory%c", targets[0]) : Common::String("use_inventory");
	}
	return {};
}

static bool drawPanoramaPatch(const Graphics::Surface &patch, uint column, uint row,
                               Graphics::ManagedSurface &target, int transparent) {
	if (target.empty() || patch.format.bytesPerPixel != 1 || patch.w > target.w || row >= uint(target.h))
		return false;
	for (int y = 0; y < patch.h && row + y < uint(target.h); ++y) {
		const auto *source = static_cast<const byte *>(patch.getBasePtr(0, y));
		auto *destination = static_cast<byte *>(target.getBasePtr(0, row + y));
		for (int x = 0; x < patch.w; ++x) {
			if (source[x] != transparent)
				destination[(column + x) % target.w] = source[x];
		}
	}
	return true;
}

static bool loadRuneTexture(Common::SeekableReadStream &stream, Graphics::ManagedSurface &texture) {
	byte header[28];
	if (stream.read(header, sizeof(header)) != sizeof(header) || header[0] != 2 || header[4] != 2 ||
	    READ_LE_UINT16(header + 20) != 0)
		return false;
	const uint colors = uint(header[1]) + 1;
	const uint width = READ_LE_UINT16(header + 22);
	const uint height = READ_LE_UINT16(header + 24);
	const uint packedSize = READ_LE_UINT16(header + 26);
	if (!width || width > 128 || !height || height > 128 || !packedSize ||
	    stream.size() != int64(sizeof(header) + packedSize + colors))
		return false;
	Common::Array<byte> packed;
	packed.resize(packedSize);
	byte remap[256];
	if (stream.read(packed.data(), packedSize) != packedSize || stream.read(remap, colors) != colors)
		return false;
	texture.create(width, height, Graphics::PixelFormat::createFormatCLUT8());
	uint nibble = 2;
	const auto readByte = [&]() {
		const uint index = nibble / 2;
		const uint value = (packed[index] | (uint(packed[index + (nibble & 1)]) << 8)) >> ((nibble & 1) * 4);
		nibble += 2;
		return value & 0xff;
	};
	uint color = packed[0];
	uint count = 1;
	for (uint pixel = 0; pixel < width * height;) {
		if (!count) {
			if (nibble >= packedSize * 2)
				return false;
			const uint token = (packed[nibble / 2] >> ((nibble & 1) * 4)) & 15;
			++nibble;
			count = 1;
			if (token == 15 || token == 14) {
				if (nibble + 2 > packedSize * 2)
					return false;
				const uint value = readByte();
				if (token == 15) {
					color = value;
				} else if (value != 255) {
					count = value + 2;
				} else {
					if (nibble + 4 > packedSize * 2)
						return false;
					count = readByte() * 256;
					count += readByte() + 2;
				}
			} else {
				color = (color + header[5 + token]) % colors;
			}
		}
		if (color >= colors || count > width * height - pixel)
			return false;
		while (count) {
			*static_cast<byte *>(texture.getBasePtr(pixel % width, pixel / width)) = remap[color];
			++pixel;
			--count;
		}
	}
	return true;
}

bool BlackDahliaEngine::showRunePuzzle(Common::FSDirectory &data, AgesFlags &flags, bool verifyOnly, Common::Point *inventoryClick) {
	const Common::Path folder("BDAHLIA/INVENTOR/PUZZLE/P2");
	Common::ScopedPtr<Common::FSDirectory> assets(data.getSubDirectory(folder));
	if (!assets)
		return false;
	const Common::Path package("RUNES.PL");
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(*assets, package, "BG.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> paletteFile(openPuzzleMember(*assets, package, "BG.RTP"));
	Image::PCXDecoder background;
	Common::File layout;
	if (!backgroundFile || !background.loadStream(*backgroundFile) || background.getSurface()->w != 500 ||
	    background.getSurface()->h != 450 || !layout.open(Common::Path("RUNES.DAT"), *assets) ||
	    layout.size() != 308) {
		warning("Black Dahlia: could not read the P2 background or layout");
		return false;
	}
	// The P2 line renderer reads entry 8 of the RGB444-to-index table at 0x4a36b4.
	if (!paletteFile || paletteFile->size() != 768 + 4096 || !paletteFile->seek(768 + 8))
		return false;
	const byte wireColor = paletteFile->readByte();
	const int32 initialPitch = layout.readSint32LE();
	const int32 initialYaw = layout.readSint32LE();
	if (ABS(int64(initialPitch)) > kRunePitchLimit || ABS(int64(initialYaw)) > kRuneYawPeriod / 2)
		return false;
	const Common::Rect area(500, 450);
	const Common::Point center(250, 224);
	const Common::Point savedCenter(kWidth / 2, kHeight / 2);
	// Earlier versions stored loose pieces in screen coordinates relative to (320,240).
	const Common::Point savedOffset = savedCenter - Common::Point(area.width() / 2, area.height() / 2);
	// The P2 setup at 0x4367c7 sets both focal distances and the camera and gem translations.
	const float focalX = 512;
	const float focalY = 480;
	const float freeDepth = 154200;
	const float gemDepth = freeDepth + 20000;
	static const char *const tiers[] = {"TOP", "MID", "BOT"};
	Graphics::ManagedSurface textures[26];
	RuneMesh pieces[24], gem, tip;
	Common::Array<Common::Point> start;
	const auto loadMesh = [&](RuneMesh &mesh, const Common::String &name) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(*assets, package, name));
		return file && mesh.load(*file);
	};
	const auto loadTexture = [&](Graphics::ManagedSurface &texture, const Common::String &name) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(*assets, package, name));
		return file && loadRuneTexture(*file, texture);
	};
	Common::Array<Common::String> textureNames;
	for (uint i = 0; i < ARRAYSIZE(pieces); ++i) {
		const int32 x = layout.readSint32LE();
		const int32 y = layout.readSint32LE();
		const int32 z = layout.readSint32LE();
		if (x < -70000 || x > 70000 || y < -60000 || y > 60000 || z)
			return false;
		// The saved coordinates are relative to the 640x480 screen center in earlier saves.
		start.push_back(center + savedOffset + Common::Point(int(x * focalX / freeDepth), -int(y * focalY / freeDepth)));
		const char *tier = tiers[i / 8];
		const uint number = i % 8 + 1;
		const auto texture = Common::String::format("%s%u", tier, number);
		textureNames.push_back(texture);
		if (!loadMesh(pieces[i], Common::String::format("%s%02u.GS", tier, number)) ||
		    pieces[i].parts.size() != 1 || !loadTexture(textures[i], texture + ".MCG")) {
			warning("Black Dahlia: could not read P2 rune %u", i);
			return false;
		}
	}
	textureNames.push_back("TOP");
	textureNames.push_back("TIP");
	if (!loadMesh(gem, "GEM.GS") || gem.parts.size() != 25 || !loadMesh(tip, "TOP.GS") ||
	    !loadTexture(textures[24], "TOP.MCG") || !loadTexture(textures[25], "TIP.MCG"))
		return false;
	// The final record follows the 24 loose pieces. It is the attached cap's initial actor position.
	const auto capX = layout.readSint32LE();
	const auto capY = layout.readSint32LE();
	const auto capZ = layout.readSint32LE();
	if (ABS(int64(capX)) > 70000 || ABS(int64(capY)) > 60000 || ABS(int64(capZ)) > 70000)
		return false;
	const Common::Point gemPosition = center;
	if (_runeSlots.empty()) {
		_runeSlots.resize(start.size(), -1);
		_runePositions = start;
	}
	const auto solved = [&]() {
		if (_runeSlots[0] < 0)
			return false;
		const int shift = _runeSlots[0];
		for (uint i = 0; i < _runeSlots.size(); ++i) {
			if (_runeSlots[i] != int(i / 8 * 8 + (shift + 8 - i % 8) % 8))
				return false;
		}
		return true;
	};
	const auto place = [&](uint piece, const Common::Point &point, int slot) {
		if (!area.contains(point))
			return false;
		if (slot >= 0 && uint(slot) / 8 == piece / 8) {
			for (uint other = 0; other < _runeSlots.size(); ++other) {
				if (other != piece && _runeSlots[other] == slot) {
					_runeSlots[other] = _runeSlots[piece];
					if (_runeSlots[other] < 0)
						_runePositions[other] = _runePositions[piece];
				}
			}
			_runeSlots[piece] = slot;
		} else {
			_runeSlots[piece] = -1;
			_runePositions[piece] = point + savedOffset;
		}
		return true;
	};
	Graphics::ManagedSurface display(area.width(), area.height(), Graphics::PixelFormat::createFormatCLUT8());
	RuneRasterizer raster(*display.surfacePtr(), area);
	const auto &palette = background.getPalette();
	// These dark stone colors are part of the original TIP.MCG palette.
	static const byte stoneColors[] = {205, 192, 186};
	const auto slotAt = [&](const Common::Point &pos) {
		const int object = raster.objectAt(pos);
		if (object >= 24 && object < 48)
			return 47 - object;
		return object >= 0 && object < 24 ? _runeSlots[object] : -1;
	};
	const float angleUnit = float(2 * M_PI / kRuneYawPeriod);
	const auto wrapYaw = [](int angle) { return ((angle % kRuneYawPeriod) + kRuneYawPeriod) % kRuneYawPeriod; };
	const Common::Point initialAngles(initialPitch, wrapYaw(initialYaw));
	Common::Point angles = _runeAngles.x == kRuneUnsetPitch ? initialAngles : _runeAngles;
	const float actorScale = 4;
	Common::Array<RuneRotation> looseRotations;
	struct FaceBounds {
		float minX = 1e20f, minY = 1e20f, maxX = -1e20f, maxY = -1e20f;
		void include(const RuneVector &point) {
			minX = MIN(minX, point.x);
			minY = MIN(minY, point.y);
			maxX = MAX(maxX, point.x);
			maxY = MAX(maxY, point.y);
		}
	};
	FaceBounds socketBounds[ARRAYSIZE(pieces)];
	Common::Array<RuneRotation> socketRotations;
	RuneMapping faceMappings[ARRAYSIZE(pieces)];
	for (uint i = 0; i < ARRAYSIZE(pieces); ++i) {
		const auto &part = pieces[i].parts.front();
		const auto &mark = textureNames[i];
		RuneVector normal{};
		const RuneMapping *axes = nullptr;
		float minU = 1e20f, maxU = -1e20f, minV = 1e20f, maxV = -1e20f;
		for (const auto &face : part.faces) {
			const auto &material = part.materials[face.material];
			const uint texture = material.texture;
			if (texture && part.textures[texture - 1].equalsIgnoreCase(mark)) {
				if (!axes)
					axes = &part.mappings[material.mapping];
				for (const uint vertex : face.vertices) {
					const float u = axes->u(part.vertices[vertex]);
					const float v = axes->v(part.vertices[vertex]);
					minU = MIN(minU, u);
					maxU = MAX(maxU, u);
					minV = MIN(minV, v);
					maxV = MAX(maxV, v);
				}
				const auto &direction = part.normals[face.normal];
				normal = {normal.x + direction.x, normal.y + direction.y, normal.z + direction.z};
			}
		}
		if (!axes || maxU <= minU || maxV <= minV)
			return false;
		// One mapping for the complete rune face keeps its triangles aligned.
		// The 128-wide lower-tier textures contain two copies of the symbol.
		const float scaleU = (MIN<int>(textures[i].w, 64) - 1) / (maxU - minU);
		const float scaleV = (textures[i].h - 1) / (maxV - minV);
		faceMappings[i] = {(axes->uOrigin - minU) * scaleU, axes->ux * scaleU, axes->uy * scaleU, axes->uz * scaleU,
		                   (axes->vOrigin - minV) * scaleV, axes->vx * scaleV, axes->vy * scaleV, axes->vz * scaleV};
		looseRotations.push_back(RuneRotation::facing(normal));
		const auto &socket = gem.parts[23 - i];
		socketRotations.push_back(RuneRotation::facing(socket.normals[socket.faces.front().normal]));
		for (const auto &vertex : socket.vertices)
			socketBounds[i].include(socketRotations[i].apply(vertex));
		if (socketBounds[i].maxX <= socketBounds[i].minX || socketBounds[i].maxY <= socketBounds[i].minY)
			return false;
	}
	int dragged = -1;
	bool rotating = false;
	Common::Point pointer = _eventMan->getMousePos();
	const auto render = [&](const RunePart &part, const RuneVector &translation, const Common::Point &origin,
	                       const RuneRotation &rotation, float distance, int8 object, bool wireframe = false, int slot = -1) {
		for (const auto &face : part.faces) {
			const auto &material = part.materials[face.material];
			const RuneMapping *mapping = &part.mappings[material.mapping];
			const Graphics::Surface *texture = nullptr;
			const auto light = rotation.apply(part.normals[face.normal]);
			if (slot >= 0) {
				if (light.z > 0)
					texture = textures[object].surfacePtr();
			} else if (material.texture && !wireframe) {
				const auto &name = part.textures[material.texture - 1];
				for (uint i = 0; i < textureNames.size(); ++i) {
					if (textureNames[i].equalsIgnoreCase(name)) {
						texture = textures[i].surfacePtr();
						if (object >= 0 && object < 24 && i == uint(object))
							mapping = &faceMappings[i];
						break;
					}
				}
			}
			const int shade = CLIP(int((light.x + light.y + light.z * 0.5f) / 12000) + 1, 0, 2);
			const byte color = stoneColors[shade];
			RuneVertexOnScreen projected[3];
			bool visible = true;
			for (uint corner = 0; corner < 3; ++corner) {
				const auto &local = part.vertices[face.vertices[corner]];
				const auto camera = rotation.apply({local.x + translation.x, local.y + translation.y, local.z + translation.z});
				const float depth = distance - camera.z * actorScale;
				if (depth < 20000) {
					visible = false;
					break;
				}
				float u = mapping->u(local), v = mapping->v(local);
				if (slot >= 0 && texture) {
					// A seated rune fills the original socket face. Use its outward axes
					// so the symbol stays upright and the pieces share the gem's edges.
					const auto point = socketRotations[slot].apply(local);
					const auto &bounds = socketBounds[slot];
					u = (point.x - bounds.minX) * (MIN<int>(texture->w, 64) - 1) / (bounds.maxX - bounds.minX);
					v = (bounds.maxY - point.y) * (texture->h - 1) / (bounds.maxY - bounds.minY);
				}
				projected[corner] = {
					center.x + ((origin.x - center.x) * distance + focalX * camera.x * actorScale) / depth,
					center.y + ((origin.y - center.y) * distance - focalY * camera.y * actorScale) / depth,
					1 / depth, u, v
				};
			}
			if (visible)
				raster.draw(projected, texture, wireframe ? wireColor : color, object, wireframe);
		}
	};
	const auto renderPuzzle = [&](bool showCarried = true) {
		display.copyFrom(*background.getSurface());
		raster.clear();
		const RuneRotation model(angles.x * angleUnit, angles.y * angleUnit);
		const RuneVector zero{};
		int occupants[ARRAYSIZE(pieces)];
		Common::fill(occupants, occupants + ARRAYSIZE(occupants), -1);
		for (uint i = 0; i < ARRAYSIZE(pieces); ++i) {
			if (int(i) != dragged && _runeSlots[i] >= 0)
				occupants[_runeSlots[i]] = i;
		}
		for (uint part = 0; part < gem.parts.size(); ++part) {
			const int slot = 23 - int(part);
			if (slot < 0 || occupants[slot] < 0)
				render(gem.parts[part], zero, gemPosition, model, gemDepth, 24 + part, true);
		}
		for (uint slot = 0; slot < ARRAYSIZE(occupants); ++slot) {
			if (occupants[slot] >= 0)
				render(gem.parts[23 - slot], zero, gemPosition, model, gemDepth, occupants[slot], false, slot);
		}
		for (const auto &part : tip.parts)
			render(part, part.center, gemPosition, model, gemDepth, 48);
		for (uint i = 0; i < ARRAYSIZE(pieces); ++i) {
			if (int(i) == dragged)
				continue;
			const auto &part = pieces[i].parts.front();
			if (_runeSlots[i] < 0)
				render(part, zero, _runePositions[i] - savedOffset, looseRotations[i], freeDepth, i);
		}
		if (dragged >= 0 && showCarried)
			render(pieces[dragged].parts.front(), zero, pointer, looseRotations[dragged], freeDepth - 40000, dragged);
	};
	renderPuzzle();
	if (verifyOnly) {
		const auto originalAngles = angles;
		const Common::Rect gemArea(180, 130, 320, 295);
		Common::Array<Common::Point> socketPixels;
		for (uint slot = 0; slot < ARRAYSIZE(pieces); ++slot) {
			const uint piece = slot / 8 * 8 + (slot + 3) % 8;
			const auto &facing = socketRotations[slot];
			angles.x = CLIP(int(std::round(std::atan2(facing.sinPitch, facing.cosPitch) / angleUnit)),
			                -kRunePitchLimit, kRunePitchLimit);
			angles.y = wrapYaw(int(std::round(std::atan2(facing.sinYaw, facing.cosYaw) / angleUnit)));
			renderPuzzle();
			socketPixels.clear();
			for (int y = gemArea.top; y < gemArea.bottom; ++y) {
				for (int x = gemArea.left; x < gemArea.right; ++x) {
					const Common::Point point(x, y);
					if (slotAt(point) == int(slot))
						socketPixels.push_back(point);
				}
			}
			_runeSlots[piece] = slot;
			renderPuzzle();
			uint visibleGlyph = 0;
			for (const auto &point : socketPixels) {
				if (raster.objectAt(point) != int(piece))
					continue;
				byte r, g, b;
				palette.get(*static_cast<const byte *>(display.getBasePtr(point.x, point.y)), r, g, b);
				visibleGlyph += r > 148 && g > 103 && b < 88;
			}
			_runeSlots[piece] = -1;
			if (visibleGlyph < 12) {
				warning("Black Dahlia: rune %u in socket %u shows only %u glyph pixels", piece, slot, visibleGlyph);
				return false;
			}
		}
		angles = originalAngles;
		debug(1, "Black Dahlia: verified an outward-facing rune glyph in every P2 socket");
		const auto coveredPoint = [&](const Common::Point &middle, int radius, int object, bool socket) {
			const auto hitAt = [&](const Common::Point &point) { return socket ? slotAt(point) : raster.objectAt(point); };
			Common::Point best(-1, -1);
			int distance = radius * 2 + 1;
			for (int y = middle.y - radius; y <= middle.y + radius; ++y) {
				for (int x = middle.x - radius; x <= middle.x + radius; ++x) {
					const int candidate = ABS(middle.x - x) + ABS(middle.y - y);
					const Common::Point point(x, y);
					if (candidate < distance && hitAt(point) == object &&
					    hitAt(point + Common::Point(-1, 0)) == object && hitAt(point + Common::Point(1, 0)) == object &&
					    hitAt(point + Common::Point(0, -1)) == object && hitAt(point + Common::Point(0, 1)) == object) {
						best = point;
						distance = candidate;
					}
				}
			}
			return best;
		};
		for (uint i = 0; i < _runeSlots.size(); ++i) {
			const int slot = i / 8 * 8 + (11 - i % 8) % 8;
			Common::Point from, to;
			int turn = 0;
			for (; turn < 8; ++turn) {
				renderPuzzle();
				from = coveredPoint(_runePositions[i] - savedOffset, 32, i, false);
				dragged = i;
				renderPuzzle(false);
				to = coveredPoint(gemPosition, 80, slot, true);
				dragged = -1;
				if (from.x >= 0 && to.x >= 0)
					break;
				angles.y = wrapYaw(angles.y + kRuneYawPeriod / 8);
			}
			if (turn == 8 || !place(i, to, slotAt(to)) || solved() != (i == 23)) {
				warning("Black Dahlia: could not reach rune %u or socket %d", i, slot);
				return false;
			}
			debug(1, "Black Dahlia: P2 step %u at (%d,%d) to (%d,%d) after %d turns", i + 1, from.x, from.y, to.x, to.y, turn);
		}
		if (!place(0, gemPosition, 2) || solved() || !place(0, gemPosition, 3) || !solved())
			return false;
		_runeAngles = angles;
		flags[220] = true;
		debug(1, "Black Dahlia: verified original P2 meshes, picking and placement");
		return true;
	}
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto findRune = [&](const Common::Point &point) {
		const int index = raster.objectAt(point);
		return index >= 0 && index < 24 ? index : -1;
	};
	auto *screen = _system->lockScreen();
	if (!screen)
		return false;
	Graphics::ManagedSurface caller;
	caller.copyFrom(*screen);
	_system->unlockScreen();
	if (caller.format.bytesPerPixel != 1)
		return false;
	byte callerColors[768];
	_system->getPaletteManager()->grabPalette(callerColors, 0, 256);
	const Graphics::Palette oldPalette(callerColors, 256);
	// Preserve the inventory list and buttons beside the original 500x450 puzzle view.
	byte remap[256];
	for (int i = 0; i < 256; ++i) {
		byte r, g, b;
		oldPalette.get(i, r, g, b);
		remap[i] = palette.findBestColor(r, g, b);
	}
	Graphics::ManagedSurface frame;
	frame.copyFrom(caller);
	for (int y = 0; y < frame.h; ++y) {
		auto *row = static_cast<byte *>(frame.getBasePtr(0, y));
		for (int x = 0; x < frame.w; ++x)
			row[x] = remap[row[x]];
	}
	const auto show = [&]() {
		for (int y = 0; y < area.height(); ++y) {
			auto *row = static_cast<byte *>(display.getBasePtr(0, y));
			const auto *below = static_cast<const byte *>(frame.getBasePtr(0, y));
			for (int x = 0; x < area.width(); ++x) {
				if (row[x] == 4)
					row[x] = below[x];
			}
		}
		_system->copyRectToScreen(display.getPixels(), display.pitch, 0, 0, area.width(), area.height());
	};
	_system->getPaletteManager()->setPalette(palette);
	_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	show();
	debug(1, "Black Dahlia: opened the original inventory rune puzzle with GS models");
	bool close = false;
	Audio::SoundHandle sound;
	while (!close && !shouldQuit()) {
		bool changed = false;
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_MOUSEMOVE:
				if (rotating) {
					const auto delta = event.mouse - pointer;
					// The native handler at 0x438402 uses four quarter-degrees per pixel.
					angles.x = CLIP(angles.x + delta.x * 4, -kRunePitchLimit, kRunePitchLimit);
					angles.y = wrapYaw(angles.y + delta.y * 4);
				}
				pointer = event.mouse;
				changed |= dragged >= 0 || rotating;
				break;
			case Common::EVENT_LBUTTONDOWN:
				dragged = findRune(event.mouse);
				rotating = dragged < 0 && raster.objectAt(event.mouse) >= 24;
				pointer = event.mouse;
				changed = true;
				break;
			case Common::EVENT_LBUTTONUP:
				if (dragged >= 0) {
					// Hit-test the gemstone without the carried tile in front of it.
					const int piece = dragged;
					renderPuzzle(false);
					const int slot = slotAt(event.mouse);
					dragged = -1;
					if (place(piece, event.mouse, slot)) {
						const Common::Path effect(_runeSlots[piece] >= 0 ? "GEM1.WAV" : "GEM2.WAV");
						auto *stream = assets->createReadStreamForMember(effect);
						auto *sample = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
						_mixer->stopHandle(sound);
						if (sample)
							_mixer->playStream(Audio::Mixer::kSFXSoundType, &sound, sample);
					}
				} else if (!rotating && !area.contains(event.mouse)) {
					if (inventoryClick)
						*inventoryClick = event.mouse;
					close = true;
				}
				rotating = false;
				changed = true;
				break;
			case Common::EVENT_RBUTTONUP:
				close = true;
				break;
			case Common::EVENT_FOCUS_LOST:
				dragged = -1;
				rotating = false;
				changed = true;
				break;
			case Common::EVENT_KEYDOWN:
				if (event.kbd.keycode == Common::KEYCODE_ESCAPE)
					close = true;
				if (event.kbd.keycode == Common::KEYCODE_r) {
					for (auto &slot : _runeSlots)
						slot = -1;
					_runePositions = start;
					angles = initialAngles;
					dragged = -1;
					changed = true;
				}
				break;
			case Common::EVENT_WHEELUP:
			case Common::EVENT_WHEELDOWN:
				angles.y = wrapYaw(angles.y + (event.type == Common::EVENT_WHEELUP ? kRuneYawPeriod / 8 : -kRuneYawPeriod / 8));
				changed = true;
				break;
			default:
				break;
			}
		}
		if (dragged >= 0 || rotating || raster.objectAt(pointer) >= 0)
			mouse.select(9);
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		if (changed) {
			renderPuzzle();
			show();
		}
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(sound);
	_system->getPaletteManager()->setPalette(callerColors, 0, 256);
	_system->copyRectToScreen(caller.getPixels(), caller.pitch, 0, 0, caller.w, caller.h);
	_system->updateScreen();
	_runeAngles = angles;
	flags[220] = solved();
	if (flags.getValOrDefault(220))
		debug(1, "Black Dahlia: assembled the original P2 rune gemstone");
	return !shouldQuit();
}

static bool drawPanoramaOverlay(Common::FSDirectory &data, const Common::Path &section, const AgesEntryAction &action,
                                Graphics::ManagedSurface &target) {
	const bool bbm = isLocalName(action.media, ".bbm");
	if ((!bbm && !isLocalName(action.media, ".pcx")) || target.empty())
		return false;
	Common::File file;
	Image::IFFDecoder iff;
	Image::PCXDecoder pcx;
	Image::ImageDecoder &decoder = bbm ? static_cast<Image::ImageDecoder &>(iff) : pcx;
	if (!file.open(section.appendComponent(action.media), data) || !decoder.loadStream(file))
		return false;
	const auto *patch = decoder.getSurface();
	const int transparent = bbm && iff.getHeader()->masking == 2 ? iff.getHeader()->transparentColor : -1;
	return patch && drawPanoramaPatch(*patch, action.first, action.second, target, transparent);
}

static bool restoreRuneInserts(Common::FSDirectory &data, const Common::Path &section, const AgesBlock &view,
                               const AgesFlags &flags, Graphics::ManagedSurface &overlay) {
	static const struct {
		const char *view;
		uint16 flag;
		uint16 x;
		uint16 y;
		const char *media;
	} inserts[] = {
		{"N3", 351, 380, 236, "e13s3p1b.smk"},
		{"N3", 352, 380, 236, "e13s3p1c.smk"},
		{"N5", 354, 1648, 234, "e13s5p1b.smk"},
		{"N5", 355, 1648, 234, "e13s5p1c.smk"},
		{"N5", 357, 2004, 234, "e13s5p2b.smk"},
		{"N5", 358, 2004, 234, "e13s5p2c.smk"}
	};
	for (const auto &insert : inserts) {
		if (!view.name.equalsIgnoreCase(insert.view) || !flags.getValOrDefault(insert.flag))
			continue;
		Video::SmackerDecoder movie;
		if (!openSmacker(data, section.appendComponent(insert.media), movie) || !movie.getFrameCount())
			return false;
		const Graphics::Surface *last = nullptr;
		for (uint i = 0; i < movie.getFrameCount(); ++i) {
			last = movie.decodeNextFrame();
			if (!last)
				return false;
		}
		if (!drawPanoramaPatch(*last, insert.x, insert.y, overlay, -1))
			return false;
	}
	return true;
}

void BlackDahliaEngine::fadePaletteToBlack(int steps) {
	byte previous[256 * 3];
	_system->getPaletteManager()->grabPalette(previous, 0, 256);
	byte palette[256 * 3];
	const int count = MAX(1, steps);
	for (int step = count; step > 0 && !shouldQuit(); --step) {
		for (uint i = 0; i < ARRAYSIZE(palette); ++i)
			palette[i] = previous[i] * (step - 1) / count;
		_system->getPaletteManager()->setPalette(palette, 0, 256);
		_system->updateScreen();
	}
}

bool BlackDahliaEngine::runViewCalls(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                    const AgesBlock &view, uint index, ViewInteractionState &state,
                                    const Common::Array<uint16> &testChoices, bool testDetail,
                                    const Common::Path &scriptPath, AgesPanorama *nextView, uint16 itemFlag,
                                    const char *testReply) {
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult result;
	AgesCall initial;
	if (itemFlag) {
		if (itemFlag == 138 && view.media.equalsIgnoreCase("t03s2.pcx") && !_suitcaseDelay)
			return false;
		const auto signal = inventorySignal(data, itemFlag, view.name, flags, scenes);
		if (signal.empty() || !flags.getValOrDefault(itemFlag) || flags.getValOrDefault(itemFlag + 60))
			return false;
		flags[itemFlag + 60] = true;
		if (!script.executeSignal(view, signal, 0, flags, scenes, result, &initial))
			return false;
	} else if (!state.enabled.getValOrDefault(index, false) ||
	           !script.executeViewEvent(view, index, flags, scenes, result, &initial) ||
	           (initial.kind != AgesCall::kMenu && !isPanoramaDocumentCall(script, initial) && !isPanoramaPuzzleCall(initial) &&
	            !supportsScriptTransfer(result) && !supportsMovieTransfer(result) && !supportsGameEnd(result) &&
	            !supportsPanoramaInsert(result) && !isTunnelLever(view, result) && !isTunnelFanSwitch(view, result) && !isGrateCinematic(view, result) && !startsBaggageTimer(view, result)) ||
	           (result.view && !supportsMovieTransfer(result))) {
		return false;
	}

	auto enabled = state.enabled;
	auto delayedEvents = state.delayedEvents;
	Graphics::ManagedSurface updated;
	AgesPanorama destination;
	int horizontalOffset = 0;
	int verticalOffset = -1;
	Common::String nextScript;
	Common::String nextEntry;
	const bool treasureRoom = scriptPath.baseName().equalsIgnoreCase("E03.AEX");
	const bool warehouse = scriptPath.baseName().equalsIgnoreCase("L02.AEX");
	Common::Point movieOrigin(-1, -1);
	Common::String promptLabel;
	uint16 promptStyle = 0;
	uint32 suitcaseDelay = 0;
	uint32 fireDelay = 0;
	const bool fireTimeout = view.name.equalsIgnoreCase("fire_timer") && scriptPath.baseName().equalsIgnoreCase("L20.AEX");
	const auto apply = [&](const AgesEntryResult &step) {
		if (((step.view || !step.script.empty()) && (!nextView || scriptPath.empty())) ||
		    (step.view && step.view->kind != 2 && step.view->kind != 3 && !supportsMovieTransfer(step)) || shouldQuit())
			return false;
		for (const auto &action : step.actions) {
			switch (action.kind) {
			case AgesEntryAction::kSetViewVisibility:
				if (action.first)
					_system->updateScreen();
				break;
			case AgesEntryAction::kSetExitSave:
				if (action.first || !supportsGameEnd(step))
					return false;
				break;
			case AgesEntryAction::kEndGame:
				state.storyEnded = true;
				break;
			case AgesEntryAction::kCancelEvent: {
				const auto event = Common::find_if(delayedEvents.begin(), delayedEvents.end(),
				                                  [&](const ViewInteractionState::DelayedEvent &pending) {
					                                  return pending.index == action.first;
				                                  });
				if (event != delayedEvents.end())
					delayedEvents.remove_at(event - delayedEvents.begin());
				break;
			}
			case AgesEntryAction::kSetCurrentActive:
				if (itemFlag)
					return false;
				enabled[index] = action.first != 0;
				break;
			case AgesEntryAction::kSetInteraction:
				enabled[action.first] = action.second != 0;
				break;
			case AgesEntryAction::kSetHelp:
				_helpText = action.first ? action.first : kDefaultHelpText;
				break;
			case AgesEntryAction::kSetCentering:
				if (!state.panorama.empty())
					presentPanorama(*state.panorama.surfacePtr(), int(action.second) - kWidth / 2, nullptr, action.first, view.panoramaProfile);
				break;
			case AgesEntryAction::kSetNextNode:
				horizontalOffset = int(action.second) - kWidth / 2;
				verticalOffset = action.first;
				break;
			case AgesEntryAction::kPlayMovie: {
				const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
				const bool retain = treasureRoom || (warehouse && action.media.equalsIgnoreCase("rc5l2ic2.tsh"));
				if (path.empty() || !playSceneMovie(data, path, retain ? &movieOrigin : nullptr, action.subtitle)) {
					warning("Black Dahlia: could not play %s from %s", action.media.c_str(), section.toString().c_str());
					return false;
				}
				break;
			}
			case AgesEntryAction::kScheduleDetail: {
				const auto *timer = script.findDetail(action.first);
				AgesEntryResult deferred;
				AgesFlags timerFlags = flags;
				AgesSceneFlags timerScenes = scenes;
				if (!timer ||
				    !script.executeViewEvent(*timer, 0, timerFlags, timerScenes, deferred) || deferred.actions.empty() ||
				    deferred.actions.front().kind != AgesEntryAction::kWait)
					return false;
				const uint16 delay = deferred.actions.front().first;
				if (startsBaggageTimer(view, step) && timer->name.equalsIgnoreCase("329") && delay == 100)
					suitcaseDelay = uint32(delay) * 100;
				else if (view.media.equalsIgnoreCase("l20s1.pcx") && timer->name.equalsIgnoreCase("fire_timer") && delay == 1200)
					fireDelay = uint32(delay) * 100;
				else
					return false;
				break;
			}
			case AgesEntryAction::kWait:
				if (!fireTimeout || action.first != 1200)
					return false;
				break;
			case AgesEntryAction::kPlayLoop:
				if ((!view.media.equalsIgnoreCase("l20s1.pcx") && !view.media.equalsIgnoreCase("c35_4s1.smk")) ||
				    !applySceneAmbient(data, section, action))
					return false;
				break;
			case AgesEntryAction::kPlayOverlayMovie: {
				const bool animated = !state.videoOverlay.empty();
				if (animated ? !state.currentFrame : state.panorama.empty())
					return false;
				if (!animated && updated.empty())
					updated.copyFrom(state.panorama);
				auto &target = animated ? state.videoOverlay : updated;
				Video::SmackerDecoder movie;
				if (!openSmacker(data, section.appendComponent(action.media), movie) || !movie.getFrameCount())
					return false;
				Graphics::ManagedSurface composited;
				movie.start();
				while (!movie.endOfVideo() && !shouldQuit()) {
					updateSceneMusic();
					if (movie.needsUpdate()) {
						const auto *patch = movie.decodeNextFrame();
						if (!patch || !drawPanoramaPatch(*patch, action.first, action.second, target, -1))
							return false;
						if (animated) {
							composited.copyFrom(*state.currentFrame);
							composited.transBlitFrom(target, Common::Point(), 255);
						}
						const auto *picture = animated ? composited.surfacePtr() : target.surfacePtr();
					presentPanorama(*picture, state.horizontalOffset, nullptr, state.verticalOffset, view.panoramaProfile);
					}
					Common::Event event;
					while (_eventMan->pollEvent(event)) {}
					_system->delayMillis(5);
				}
				break;
			}
			case AgesEntryAction::kDrawOverlay: {
				if (action.first || action.second) {
					if (updated.empty())
						updated.copyFrom(state.videoOverlay.empty() ? state.panorama : state.videoOverlay);
					if (!drawPanoramaOverlay(data, section, action, updated))
						return false;
					break;
				}
				Image::PCXDecoder image;
				if (!isLocalName(action.media, ".pcx") ||
				    !loadSceneImage(data, section.appendComponent(action.media), image))
					return false;
				const auto *surface = image.getSurface();
				_system->getPaletteManager()->setPalette(image.getPalette());
				_system->fillScreen(0);
				_system->copyRectToScreen(surface->getPixels(), surface->pitch, (kWidth - surface->w) / 2,
				                          (kHeight - surface->h) / 2, surface->w, surface->h);
				_system->updateScreen();
				break;
			}
			case AgesEntryAction::kBlackPalette:
				fadePaletteToBlack(action.first);
				break;
			case AgesEntryAction::kClearScreen:
				_system->fillScreen(0);
				break;
			case AgesEntryAction::kSetMusic:
				if (action.media.equalsIgnoreCase("fade")) {
					startMusicFade(action.first, action.second);
				} else if (action.media.equalsIgnoreCase("restore")) {
					_sceneMusicFading = false;
					_sceneMusic.setVolume(Audio::Mixer::kMaxChannelVolume);
				} else if (action.media.equalsIgnoreCase("stop")) {
					_sceneMusic.close();
					_sceneMusicPath.clear();
					_sceneMusicFading = false;
				} else {
					return false;
				}
				break;
			case AgesEntryAction::kAppendNotebook: {
				Common::String text;
				if (!readGameText(data, action.first, text))
					return false;
				_notebook.push_back(Common::move(text));
				break;
			}
			case AgesEntryAction::kTreasureWinch:
				if (!showTreasureWinch(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kTreasureGear:
				if (!showTreasureGear(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kWinslowCrate:
				if (!showWinslowCrate(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kTelescopeDials:
				if (!showTelescopeDials(data, section, testDetail))
					return false;
				break;
			case AgesEntryAction::kTelescopeView:
				if (!showTelescopeView(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kAntechamberBars:
				if (!showAntechamberBars(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kPipeValves:
				if (!showPipeValves(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kWindowShutters:
				if (!showWindowShutter(data, section, flags, action.first, action.second, testDetail))
					return false;
				break;
			case AgesEntryAction::kEmergencySave:
				if (_playingStory && _saveAvailable)
					saveAutosaveIfEnabled();
				break;
			case AgesEntryAction::kCuckooClock:
				if (!showCuckooClock(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kTreasureKeys:
				if (!showTreasureKeys(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kTempleCylinders:
				if (!showTempleCylinders(data, section, action.first, flags, action.second, testDetail))
					return false;
				break;
			case AgesEntryAction::kPlanetRings:
				if (!showPlanetRings(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kVaultLock:
				if (!showVaultLock(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kTowerButtons:
				if (!showTowerButtons(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kDoorSymbols:
				if (!showDoorSymbols(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kSetLoopVolume:
				if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
					_sceneAmbientVolume = action.first;
					_mixer->setChannelVolume(_sceneAmbient, action.first * Audio::Mixer::kMaxChannelVolume / 100);
				} else if (state.loopName.equalsIgnoreCase(action.media)) {
					state.loopVolume = action.first;
				}
				break;
			case AgesEntryAction::kMuseumDrawers:
				if (!showMuseumDrawers(data, section, flags, action.first, testDetail))
					return false;
				break;
			case AgesEntryAction::kLoadLightingTable:
			case AgesEntryAction::kClearLightingTable:
			case AgesEntryAction::kEnableFlashlight:
			case AgesEntryAction::kDisableFlashlight:
			case AgesEntryAction::kEnableTorch:
				if (!applyLightingAction(data, section, action))
					return false;
				break;
			case AgesEntryAction::kStopSample:
				if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
					_mixer->stopHandle(_sceneAmbient);
					_sceneAmbientPath.clear();
				}
				if (state.loopName.equalsIgnoreCase(action.media)) {
					_mixer->stopHandle(state.sound);
					state.loopName.clear();
				}
				break;
			case AgesEntryAction::kPlaySpeech:
			case AgesEntryAction::kPlaySample: {
				if (!isLocalName(action.media, ".wav"))
					return false;
				auto *stream = data.createReadStreamForMember(section.appendComponent(action.media));
				auto *sample = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
				if (!sample)
					return false;
				_mixer->stopHandle(state.sound);
				const auto type = action.kind == AgesEntryAction::kPlaySpeech ? Audio::Mixer::kSpeechSoundType : Audio::Mixer::kSFXSoundType;
				const byte volume = action.first ? action.first * Audio::Mixer::kMaxChannelVolume / 100 : Audio::Mixer::kMaxChannelVolume;
				int balance = 0;
				if (action.second && !state.panorama.empty()) {
					const int width = state.panorama.w;
					const int center = (state.horizontalOffset + kWidth / 2 + width) % width;
					int delta = int(action.second) - center;
					if (delta > width / 2)
						delta -= width;
					else if (delta < -width / 2)
						delta += width;
					balance = CLIP(delta * 127 / (kWidth / 2), -127, 127);
				}
				_mixer->playStream(type, &state.sound, sample, -1, volume, balance);
				break;
			}
			case AgesEntryAction::kSetSubtitle:
				setSubtitleTiming(action.first);
				break;
			case AgesEntryAction::kPromptText:
				promptLabel = action.media;
				promptStyle = action.first;
				break;
			case AgesEntryAction::kSetToolbar:
			case AgesEntryAction::kSetPage:
			case AgesEntryAction::kSetActivePlay:
			case AgesEntryAction::kSetMapPause:
			case AgesEntryAction::kSetMapUpdate:
			case AgesEntryAction::kRestorePalette:
			case AgesEntryAction::kRefreshView:
				// The panorama host redraws on return. Subtitles are still pending.
				break;
			default:
				return false;
			}
		}
		if (step.view && step.view->kind == 2 && step.view->name.equalsIgnoreCase("window_of_opportunity")) {
			state.storyEnded = runFinalEncounter(data, section, script, *step.view, flags, scenes);
			return state.storyEnded;
		}
		if (step.view && step.view->kind == 2) {
			nextScript = scriptPath.baseName();
			nextEntry = step.view->name;
			return !shouldQuit();
		}
		if (step.view) {
			const auto media = resolveDiscFile(data, section, listDiscSections(data), step.view->media, false);
			if (media.empty())
				return false;
			destination = {scriptPath, media, step.view->offset, horizontalOffset, state.brightness};
			destination.verticalOffset = verticalOffset;
			if (verticalOffset < 0 && (step.view->media.equalsIgnoreCase("c33s1a.pcx") ||
			                           step.view->media.equalsIgnoreCase("c33s1b.pcx"))) {
				destination.horizontalOffset = state.horizontalOffset;
				destination.verticalOffset = state.verticalOffset;
			}
			if (step.view->media.equalsIgnoreCase("l08s2.smk")) {
				// Alice's panorama supplies its entrance camera in the target INIT.
				AgesEntryResult init;
				if (!script.executeViewInit(*step.view, {}, flags, scenes, init))
					return false;
				for (const auto &action : init.actions) {
					if (action.kind == AgesEntryAction::kSetNextNode) {
						destination.horizontalOffset = int(action.second) - kWidth / 2;
						destination.verticalOffset = action.first;
					}
				}
			}
		}
		nextScript = step.script;
		nextEntry = step.entry;
		return !shouldQuit();
	};
	const auto openDetail = [&](const AgesCall &call) {
		const auto *child = script.findDetail(call.target);
		if (!child)
			return false;
		if (isLosAngelesHallDoor(*child)) {
			AgesEntryResult door;
			return script.executeViewInit(*child, {}, flags, scenes, door) && apply(door);
		}
		if (child->kind == 2 && child->name.equalsIgnoreCase("solve_p44")) {
			AgesEntryResult solution;
			return script.executeViewInit(*child, {}, flags, scenes, solution) && apply(solution);
		}
		if (isTrainDoorDetail(*child)) {
			AgesEntryResult door;
			if (!script.executeViewEvent(*child, 0, flags, scenes, door))
				return false;
			if (!door.actions.empty() && door.actions.back().kind == AgesEntryAction::kCloseDetail)
				door.actions.pop_back();
			return apply(door);
		}
		if (isWinslowCrateDetail(*child)) {
			AgesEntryResult crate;
			AgesCall puzzle;
			if (!script.executeViewInit(*child, {}, flags, scenes, crate, &puzzle) ||
			    puzzle.kind != AgesCall::kCommand || puzzle.target != 59 || !apply(crate) ||
			    !script.resumeCall(*child, puzzle, flags, scenes, crate) || crate.actions.empty() ||
			    crate.actions.back().kind != AgesEntryAction::kCloseDetail)
				return false;
			crate.actions.pop_back();
			return apply(crate);
		}
		if (child->name.equalsIgnoreCase("cuckoo_puzzle")) {
			AgesEntryResult clock;
			AgesCall puzzle;
			if (!script.executeViewInit(*child, {}, flags, scenes, clock, &puzzle) ||
			    puzzle.kind != AgesCall::kCommand || puzzle.target != 76 || !apply(clock) ||
			    !script.resumeCall(*child, puzzle, flags, scenes, clock))
				return false;
			if (!clock.actions.empty() && clock.actions.back().kind == AgesEntryAction::kCloseDetail)
				clock.actions.pop_back();
			return apply(clock);
		}
		AgesFlags originalFlags = Common::move(_flags);
		AgesSceneFlags originalScenes = Common::move(_sceneFlags);
		_flags = Common::move(flags);
		_sceneFlags = Common::move(scenes);
		const Common::Point testPoint(kWidth / 2, kHeight / 2);
		const bool verify = testDetail || !testChoices.empty();
		AgesEntryResult transfer;
		const bool retain = movieOrigin.x >= 0 &&
		                    ((treasureRoom && (child->name.equalsIgnoreCase("treasure") ||
		                                       child->name.equalsIgnoreCase("dahlia_treasure"))) ||
		                     (warehouse && child->name.equalsIgnoreCase("unzoom_ship_log")));
		const bool opened = retain || isBurningHouseDetail(*child) || child->name.equalsIgnoreCase("trunk") ||
		                            child->name.equalsIgnoreCase("baseboard") ?
		                            showPagedDocument(data, section, script, *child, verify, 0, retain ? &movieOrigin : nullptr, &transfer) :
		                            showScriptDetail(data, section, script, *child, verify ? &testPoint : nullptr);
		if (opened && !transfer.script.empty()) {
			nextScript = transfer.script;
			nextEntry = transfer.entry;
		}
		if (opened && !transfer.actions.empty() && transfer.actions.front().kind == AgesEntryAction::kOpenWorldMap)
			state.mapRequested = true;
		flags = Common::move(_flags);
		scenes = Common::move(_sceneFlags);
		_flags = Common::move(originalFlags);
		_sceneFlags = Common::move(originalScenes);
		return opened;
	};

	struct DialogueFrame {
		AgesCall call;
		bool resume;
	};
	Common::Array<DialogueFrame> stack;
	if (initial.kind)
		stack.push_back({initial, false});
	uint testIndex = 0;
	const uint originalNotes = _notebook.size();
	bool ok = apply(result);
	for (uint steps = 0; ok && !stack.empty() && steps < 128 && !shouldQuit(); ++steps) {
		AgesCall next;
		const auto frame = stack.back();
		if (frame.resume) {
			stack.pop_back();
			ok = script.resumeCall(view, frame.call, flags, scenes, result, &next) && apply(result);
		} else if (frame.call.kind == AgesCall::kTextPrompt) {
			stack.pop_back();
			if (promptLabel.empty()) {
				ok = false;
			} else {
				Common::String reply;
				ok = showTextPrompt(data, promptLabel, promptStyle, reply, testReply);
				promptLabel.clear();
				ok = ok && script.resumeCall(view, frame.call, flags, scenes, result, &next, &reply) && apply(result);
			}
		} else {
			stack.back().resume = true;
			if (frame.call.kind == AgesCall::kMenu) {
				Common::Array<AgesMenuChoice> choices;
				ok = script.getMenuChoices(view, frame.call.target, flags, scenes, choices);
				if (ok) {
					const uint16 style = view.events[frame.call.target].menuStyle;
					uint16 selected = 0;
					if (testChoices.empty()) {
						selected = chooseDialogue(data, choices, style);
					} else if (testIndex < testChoices.size()) {
						const uint16 target = testChoices[testIndex++];
						if (target) {
							selected = chooseDialogue(data, choices, style, target);
							ok = selected == target;
						}
					} else {
						ok = false;
					}
					if (ok && selected)
						ok = script.executeMenuChoice(view, frame.call.target, selected, flags, scenes, result, &next) && apply(result);
				}
			} else if (frame.call.kind == AgesCall::kSignal) {
				ok = script.executeSignalEvent(view, frame.call.target, flags, scenes, result, &next) && apply(result);
			} else {
				ok = isPanoramaPuzzleCall(frame.call) || (frame.call.kind == AgesCall::kDetail && openDetail(frame.call));
			}
		}
		if (ok && (state.storyEnded || !destination.script.empty() || !nextScript.empty()))
			stack.clear();
		else if (ok && next.kind)
			stack.push_back({next, false});
	}
	if (!ok || !stack.empty() || testIndex != testChoices.size() || shouldQuit()) {
		_notebook.resize(originalNotes);
		return false;
	}
	if (!nextScript.empty()) {
		const auto current = scriptPath.baseName();
		Common::Array<Audio::SoundHandle> samples;
		const Common::Point testClick(kWidth / 2, kHeight / 2);
		const bool transferred = runScriptChain(data, nextScript, nextEntry, current.substr(0, current.size() - 4),
		                                       section, flags, scenes, *nextView, samples,
		                                       testDetail && nextScript.equalsIgnoreCase("c21c.aex") ? &testClick : nullptr);
		if (!transferred) {
			for (auto &sample : samples)
				_mixer->stopHandle(sample);
			_notebook.resize(originalNotes);
		}
		if (transferred && !nextView->script.baseName().equalsIgnoreCase("T03.AEX"))
			_suitcaseDelay = 0;
		if (transferred && !nextView->script.baseName().equalsIgnoreCase("L20.AEX"))
			_fireDelay = 0;
		return transferred;
	}
	// The receipt can be presented again after the parcel has had time to arrive.
	if (warehouse && itemFlag == 139 && flags.getValOrDefault(139))
		flags[199] = false;
	_flags = Common::move(flags);
	_sceneFlags = Common::move(scenes);
	state.enabled = Common::move(enabled);
	state.delayedEvents = Common::move(delayedEvents);
	if (!updated.empty()) {
		if (state.videoOverlay.empty())
			state.panorama = Common::move(updated);
		else
			state.videoOverlay = Common::move(updated);
	}
	if (!destination.script.empty())
		*nextView = Common::move(destination);
	if (suitcaseDelay) {
		_suitcaseStarted = _system->getMillis();
		_suitcaseDelay = suitcaseDelay;
		_suitcaseTiedPhase = false;
	}
	if (fireDelay) {
		_fireStarted = _system->getMillis();
		_fireDelay = fireDelay;
	}
	return true;
}

class LockboxPreview {
public:
	bool load(Common::FSDirectory &data) {
		_assets.reset(data.getSubDirectory(Common::Path("BDAHLIA/INVENTOR/PUZZLE/P14")));
		if (!_assets)
			return false;
		Common::ScopedPtr<Common::SeekableReadStream> background(member("BG.PCX"));
		Image::PCXDecoder image;
		if (!background || !image.loadStream(*background) ||
		    image.getSurface()->w != 500 || image.getSurface()->h != 450)
			return false;
		palette = image.getPalette();
		_board.copyFrom(*image.getSurface());
		for (uint i = 0; i < ARRAYSIZE(_masks); ++i) {
			Common::ScopedPtr<Common::SeekableReadStream> stream(member(Common::String::format("T%u.BBM", i)));
			if (!stream || !loadPaddedPbm(*stream, _masks[i]))
				return false;
		}
		for (uint i = 0; i < ARRAYSIZE(_frames); ++i) {
			Common::ScopedPtr<Common::SeekableReadStream> stream(member(Common::String::format("A%02u.BBM", i)));
			if (!stream || !loadPaddedPbm(*stream, _frames[i]))
				return false;
		}
		return true;
	}

	int hit(Common::Point point) const {
		for (int i = ARRAYSIZE(kLockboxControls) - 1; i >= 0; --i) {
			const auto &control = kLockboxControls[i];
			const auto &mask = _masks[control.mask];
			const Common::Point local = point - control.origin;
			if (_mechanism.enabled(i) && Common::Rect(mask.w, mask.h).contains(local) &&
			    *static_cast<const byte *>(mask.getBasePtr(local.x, local.y)) != 255)
				return i;
		}
		return -1;
	}

	bool press(Common::Point point) {
		_control = hit(point);
		_start = point;
		return holding();
	}

	bool holding() const { return _control >= 0; }
	bool solved() const { return _mechanism.solved(); }
	void cancel() { _control = -1; }

	void draw(Graphics::ManagedSurface &view, Common::Point point) const {
		view.copyFrom(_board);
		if (!holding())
			return;
		const auto motion = _mechanism.movement(_control, point.x - _start.x);
		const int step = _mechanism.travelFrames(motion, point - _start);
		const int last = kLockboxAnimations[motion.animation].count - 1;
		if (motion.animation == 16)
			return;
		const int frame = CLIP(step, 0, last);
		blit(view, motion.animation, motion.reverse ? last - frame : frame);
	}

	const char *move(Common::Point point) {
		if (_control != 17)
			return nullptr;
		const auto motion = _mechanism.movement(_control, 0);
		const int steps = _mechanism.travelFrames(motion, point - _start);
		if (!steps)
			return nullptr;
		_start = point;
		_mechanism.spin(steps);
		blit(_board, 16, _mechanism.wheelFrame());
		return "P14WHEEL.WAV";
	}

	const char *release(Common::Point point) {
		if (!holding())
			return nullptr;
		const int control = _control;
		const auto motion = _mechanism.movement(control, point.x - _start.x);
		const auto &animation = kLockboxAnimations[motion.animation];
		const int last = animation.count - 1;
		const int steps = _mechanism.travelFrames(motion, point - _start);
		move(point);
		cancel();
		if (control == 17) {
			const auto automatic = _mechanism.settleWheel();
			if (automatic.animation >= 0) {
				const auto &part = kLockboxAnimations[automatic.animation];
				blit(_board, automatic.animation, automatic.reverse ? 0 : part.count - 1);
				return "P14END.WAV";
			}
			return nullptr;
		}
		// The lamp is a click. The other controls return to their resting
		// position when released before the halfway point.
		if (control == 9) {
			blit(_board, motion.animation, last);
		} else if (steps <= last / 2 || (control == 6 && _mechanism.latchBlocked())) {
			return nullptr;
		} else {
			blit(_board, motion.animation, motion.reverse ? 0 : last);
		}
		_mechanism.finish(control, motion);
		if (solved())
			return "P14END.WAV";
		return control == 10 || control == 11 ? "P14DOOR.WAV" : "P14WINDO.WAV";
	}

	Common::SeekableReadStream *member(const Common::String &name) const {
		return openPuzzleMember(*_assets, Common::Path("PUZZLE.PL"), name);
	}

	Graphics::Palette palette;

private:
	void blit(Graphics::ManagedSurface &view, int animation, int frame) const {
		const auto &part = kLockboxAnimations[animation];
		view.transBlitFrom(_frames[part.first + frame], part.origin, 255);
	}

	Common::ScopedPtr<Common::FSDirectory> _assets;
	Graphics::ManagedSurface _board, _frames[65], _masks[17];
	LockboxMechanism _mechanism;
	Common::Point _start;
	int _control = -1;
};

static bool appendLockboxTestInputs(Common::FSDirectory &data, Common::Array<InventoryTestInput> &events) {
	LockboxPreview box;
	if (!box.load(data))
		return false;
	// Try the latch before either key can be exposed, then operate the
	// original controls using real positions inside the bitmap masks.
	static const struct {
		int control;
		Common::Point delta;
	} turns[] = {
		{17,{0,90}}, {9,{0,0}}, {15,{0,35}}, {0,{0,-92}}, {17,{0,-150}},
		{2,{-90,-70}}, {1,{0,94}}, {16,{0,-35}}, {17,{0,150}},
		{10,{-125,31}}, {11,{-30,7}}, {4,{-39,13}}, {6,{0,-40}}
	};
	if (box.hit({297, 355}) == 6 || box.solved())
		return false;
	for (const auto &turn : turns) {
		const auto &control = kLockboxControls[turn.control];
		Common::Point point(-1, -1);
		for (int y = control.origin.y; y < 450 && point.x < 0; ++y) {
			for (int x = control.origin.x; x < 500; ++x) {
				const Common::Point candidate(x, y);
				if (box.hit(candidate) == turn.control) {
					point = candidate;
					break;
				}
			}
		}
		const Common::Point end = point + turn.delta;
		if (point.x < 0 || !box.press(point)) {
			warning("Black Dahlia: unavailable P14 control %d in solution", turn.control);
			return false;
		}
		box.move(end);
		box.release(end);
		events.push_back({point.x, point.y + 1, Common::EVENT_LBUTTONDOWN});
		events.push_back({end.x, end.y + 1, Common::EVENT_MOUSEMOVE});
		events.push_back({end.x, end.y + 1});
	}
	return box.solved();
}

bool BlackDahliaEngine::inspectInventoryDocument(Common::FSDirectory &data, uint16 item, bool verifyOnly) {
	if (!_flags.getValOrDefault(item))
		return false;
	if (item == 118 && !_flags.getValOrDefault(223)) {
		if (!verifyOnly)
			return false;
		AgesFlags casket;
		casket[118] = true;
		Common::Array<InventoryTestInput> events;
		if (!appendLockboxTestInputs(data, events))
			return false;
		events.push_back({567, 451});
		if (chooseInventoryItem(data, casket, {}, &events) || !casket.getValOrDefault(223) ||
		    casket.getValOrDefault(119) || casket.getValOrDefault(114))
			return false;
		_flags[223] = true;
		_flags[202] = true;
	}
	AgesScript inventory;
	if ((item != 103 && item != 118 && item != 121 && item != 135 && item != 148) ||
	    (item == 148 && !_flags.getValOrDefault(249)) ||
	    !loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/INVENTOR.AEX"), inventory))
		return false;
	const auto name = Common::String::format("inv%u", item - 100);
	for (const auto &detail : inventory.blocks) {
		if ((detail.kind == 0 || detail.kind == 2) && detail.name.equalsIgnoreCase(name))
			return showPagedDocument(data, Common::Path("BDAHLIA/INVENTOR"), inventory, detail, verifyOnly, 0);
	}
	return false;
}

void BlackDahliaEngine::playInventoryRejection(Common::FSDirectory &data) {
	auto *file = data.createReadStreamForMember(Common::Path("BDAHLIA/INTERFAC/INVENTOR/NOINV.WAV"));
	if (auto *wave = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr) {
		_mixer->stopHandle(_inventoryRejection);
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &_inventoryRejection, wave);
		debug(1, "Black Dahlia: played the original inventory rejection sound");
	}
}

class RockPieces {
public:
	bool load(Common::FSDirectory &assets, bool poolView, const Common::Array<Common::Point> &saved = {}) {
		static const Common::Point inventory[] = {
			{406, 123}, {106, 307}, {149, 39}, {204, 158}, {393, 362}, {386, 26},
			{16, 41}, {79, 181}, {230, 318}, {17, 267}, {309, 116}, {369, 256}
		};
		static const Common::Point pool[] = {
			{385, 188}, {117, 305}, {200, 94}, {256, 225}, {332, 352}, {468, 110},
			{36, 81}, {153, 189}, {209, 358}, {42, 217}, {318, 54}, {426, 285}
		};
		const int variant = poolView ? 1 : 0;
		Common::ScopedPtr<Common::SeekableReadStream> background(openPuzzleMember(assets, Common::Path("PUZZLE.PL"),
		                                                     Common::String::format("P47%d.PCX", variant)));
		Image::PCXDecoder image;
		if (!background || !image.loadStream(*background))
			return false;
		palette = image.getPalette();
		const auto format = Graphics::PixelFormat::createFormatCLUT8();
		if (poolView && (image.getSurface()->w != 600 || image.getSurface()->h != 452))
			return false;
		_bounds = poolView ? Common::Rect(20, 15, 620, 465) : Common::Rect(500, 450);
		_background.create(poolView ? kWidth : 500, poolView ? kHeight : 450, format);
		_background.clear(0);
		if (poolView)
			_background.blitFrom(*image.getSurface(), Common::Point(20, 15));
		positions.clear();
		for (uint i = 0; i < kRockPieceCount; ++i) {
			const auto name = Common::String::format("P47%d_%u.BBM", variant, i);
			Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(assets, Common::Path("PUZZLE.PL"), name));
			byte colors[768];
			if (!file || !loadPaddedPbm(*file, _sprites[i], colors))
				return false;
			if (!poolView && !i)
				palette = Graphics::Palette(colors, 256);
			if (memcmp(palette.data(), colors, sizeof(colors)))
				remapInterfaceBitmap(_sprites[i], colors, palette, 255);
			positions.push_back(saved.size() == kRockPieceCount ? saved[i] : (poolView ? pool[i] : inventory[i]));
			if (!fits(i, positions[i]))
				return false;
		}
		_pool = poolView;
		_held = -1;
		return true;
	}

	int hit(const Common::Point &point) const {
		for (int i = kRockPieceCount - 1; i >= 0; --i) {
			const auto &piece = _sprites[i];
			const Common::Point local = point - positions[i];
			if (Common::Rect(piece.w, piece.h).contains(local) &&
			    *static_cast<const byte *>(piece.getBasePtr(local.x, local.y)) != 255)
				return i;
		}
		return -1;
	}

	bool press(const Common::Point &point) {
		_held = hit(point);
		if (_held >= 0)
			_anchor = point - positions[_held];
		return _held >= 0;
	}

	bool move(const Common::Point &point) {
		if (_held < 0)
			return false;
		const auto &piece = _sprites[_held];
		const Common::Point candidate(CLIP<int>(point.x - _anchor.x, _bounds.left, _bounds.right - piece.w),
		                              CLIP<int>(point.y - _anchor.y, _bounds.top, _bounds.bottom - piece.h));
		if (candidate == positions[_held] || (_pool && collides(_held, candidate)))
			return false;
		positions[_held] = candidate;
		return true;
	}

	int held() const { return _held; }
	void release() { _held = -1; }

	void draw(Graphics::ManagedSurface &frame) const {
		frame.copyFrom(_background);
		for (uint i = 0; i < kRockPieceCount; ++i)
			if (int(i) != _held)
				frame.transBlitFrom(_sprites[i], positions[i], 255);
		if (_held >= 0)
			frame.transBlitFrom(_sprites[_held], positions[_held], 255);
	}

	bool solved() const {
		for (uint column = 0; column < 4; ++column) {
			if (column && positions[column].x <= positions[column - 1].x)
				return false;
			const auto offset = positions[column] - solution[column];
			for (uint i = column + 4; i < kRockPieceCount; i += 4) {
				const auto delta = positions[i] - solution[i] - offset;
				if (ABS(delta.x) > 10 || ABS(delta.y) > 10)
					return false;
			}
		}
		return true;
	}

	static const Common::Point solution[kRockPieceCount];
	Common::Array<Common::Point> positions;
	Graphics::Palette palette;

private:
	bool fits(uint index, const Common::Point &position) const {
		const auto &piece = _sprites[index];
		return _bounds.contains(Common::Rect(position.x, position.y, position.x + piece.w, position.y + piece.h));
	}

	bool collides(uint index, const Common::Point &position) const {
		const auto &piece = _sprites[index];
		for (uint i = 0; i < kRockPieceCount; ++i) {
			if (i == index)
				continue;
			const auto &other = _sprites[i];
			const auto pt = positions[i];
			Common::Rect overlap(position.x, position.y, position.x + piece.w, position.y + piece.h);
			overlap.clip(Common::Rect(pt.x, pt.y, pt.x + other.w, pt.y + other.h));
			if (overlap.isEmpty())
				continue;
			for (int y = overlap.top; y < overlap.bottom; ++y) {
				const auto *a = static_cast<const byte *>(piece.getBasePtr(overlap.left - position.x, y - position.y));
				const auto *b = static_cast<const byte *>(other.getBasePtr(overlap.left - pt.x, y - pt.y));
				for (int x = 0; x < overlap.width(); ++x)
					if (a[x] != 255 && b[x] != 255)
						return true;
			}
		}
		return false;
	}

	Graphics::ManagedSurface _background, _sprites[kRockPieceCount];
	Common::Rect _bounds;
	Common::Point _anchor;
	int _held = -1;
	bool _pool = false;
};

const Common::Point RockPieces::solution[kRockPieceCount] = {
	{149, 160}, {223, 159}, {297, 161}, {372, 160}, {150, 234}, {225, 233},
	{298, 234}, {373, 234}, {148, 306}, {223, 307}, {298, 307}, {372, 307}
};

bool BlackDahliaEngine::showRockPieces(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                     uint16 flag, bool verifyOnly) {
	const Common::Path package("PUZZLE.PL");
	Common::ScopedPtr<Common::FSDirectory> assets(data.getSubDirectory(section.join("PUZZLE/P47")));
	RockPieces board;
	if (!assets || !board.load(*assets, true, _rockPositions))
		return false;
	Common::ScopedPtr<Common::SeekableReadStream> table(openPuzzleMember(*assets, package, "P471.LTB"));
	Common::ScopedPtr<Common::SeekableReadStream> movie(openPuzzleMember(*assets, package, "P471_OP.SMK"));
	byte lighting[32 * 256];
	Video::SmackerDecoder reflection;
	if (!table || table->size() != sizeof(lighting) || table->read(lighting, sizeof(lighting)) != sizeof(lighting) ||
	    !movie || !reflection.loadStream(movie.release()) || reflection.getWidth() != 300 || reflection.getHeight() != 228)
		return false;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	Graphics::ManagedSurface frame;
	Audio::SoundHandle rocks;
	_system->getPaletteManager()->setPalette(board.palette);
	reflection.start();
	const Graphics::Surface *mask = reflection.decodeNextFrame();
	if (!mask)
		return false;
	const auto draw = [&]() {
		board.draw(frame);
		for (int y = 0; y < 450; ++y) {
			auto *row = static_cast<byte *>(frame.getBasePtr(20, y + 15));
			const auto *levels = static_cast<const byte *>(mask->getBasePtr(0, y / 2));
			for (int x = 0; x < 600; ++x)
				if (levels[x / 2] < 32)
					row[x] = lighting[levels[x / 2] * 256 + row[x]];
		}
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
	};
	draw();
	debug(1, "Black Dahlia: opened the original P47 pool with twelve rock pieces");
	bool closed = false;
	if (verifyOnly) {
		if (board.solved())
			return false;
		board.positions.assign(RockPieces::solution, RockPieces::solution + kRockPieceCount);
		board.positions[4].x += 12;
		if (board.solved())
			return false;
		board.positions[4] = RockPieces::solution[4];
		if (!board.solved())
			return false;
		closed = true;
	}
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		bool dirty = false;
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if ((event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) ||
			    (event.type == Common::EVENT_LBUTTONUP && board.held() < 0 && event.mouse.y < 70)) {
				closed = true;
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				dirty |= board.press(event.mouse);
			} else if (event.type == Common::EVENT_MOUSEMOVE) {
				dirty |= board.move(event.mouse);
			} else if (event.type == Common::EVENT_LBUTTONUP && board.held() >= 0) {
				board.release();
				dirty = true;
				closed = board.solved();
				auto *stream = openPuzzleMember(*assets, package, "P47_ROCK.WAV");
				if (auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr) {
					_mixer->stopHandle(rocks);
					_mixer->playStream(Audio::Mixer::kSFXSoundType, &rocks, wave);
				}
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				board.release();
				dirty = true;
			}
		}
		if (reflection.endOfVideo() && !reflection.rewind())
			return false;
		if (reflection.needsUpdate()) {
			mask = reflection.decodeNextFrame();
			if (!mask)
				return false;
			dirty = true;
		}
		if (dirty)
			draw();
		const auto pt = _eventMan->getMousePos();
		mouse.select(board.held() >= 0 || board.hit(pt) >= 0 ? 9 : pt.y < 70 ? 11 : 23);
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(rocks);
	const bool solved = !shouldQuit() && board.held() < 0 && board.solved();
	_rockPositions = Common::move(board.positions);
	if (solved) {
		flags[flag] = true;
		debug(1, "Black Dahlia: solved P47 and revealed the pool runes");
	}
	return !shouldQuit();
}

uint16 BlackDahliaEngine::chooseInventoryItem(Common::FSDirectory &data, AgesFlags &flags, const Common::String &target,
                                             const Common::Array<InventoryTestInput> *testInput) {
	Common::Array<AgesMenuChoice> items;
	const auto refreshItems = [&]() {
		items.clear();
		for (uint16 flag = 100; flag < 160; ++flag) {
			Common::String label;
			if (flags.getValOrDefault(flag) && readGameText(data, flag + 100, label) && !label.empty())
				items.push_back({flag, Common::move(label)});
		}
	};
	refreshItems();
	if (items.empty()) {
		Common::String notice;
		if (readGameText(data, 78, notice))
			showOriginalTextWindow(data, {}, notice, 300, 78);
		return 0;
	}
	const Common::Path path("BDAHLIA/INTERFAC/INVENTOR");
	const Common::Path objects("BDAHLIA/INVENTOR");
	Image::PCXDecoder inventory;
	if (!loadSceneImage(data, path.appendComponent("INVENTOR.PCX"), inventory) ||
	    inventory.getSurface()->w != kWidth || inventory.getSurface()->h != kHeight)
		return 0;
	AgesScript script;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/INVENTOR.AEX"), script))
		return 0;
	const Common::Point buttonOrigins[] = {{519, 401}, {519, 435}, {500, 366}, {538, 377}, {572, 377}};
	Graphics::ManagedSurface buttons[ARRAYSIZE(buttonOrigins)];
	for (uint i = 0; i < ARRAYSIZE(buttons); ++i) {
		Common::File file;
		if (!file.open(path.appendComponent(Common::String::format("INV%u.BBM", i)), data) ||
		    !loadPaddedPbm(file, buttons[i]))
			return 0;
	}
	InterfaceFont font;
	if (!font.load(data, Common::Path("BDAHLIA/INTERFAC/SMALL.FNT")))
		return 0;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return 0;
	Graphics::ManagedSurface caller, frame, preview;
	Graphics::ManagedSurface gripBackground, gripMask, gripFrames[6];
	Common::ScopedPtr<RockPieces> rockPreview;
	Common::ScopedPtr<LockboxPreview> lockbox;
	Graphics::Palette gripPalette;
	Common::ScopedPtr<Common::FSDirectory> gripAssets;
	const Common::Path gripPackage("PUZZLE.PL");
	const Common::Point gripOrigin(48, 140), gripMaskOrigin(48, 141);
	bool gripAvailable = false;
	int gripPress = -1;
	int gripFrame = 0;
	auto *screen = _system->lockScreen();
	if (!screen)
		return 0;
	caller.copyFrom(*screen);
	_system->unlockScreen();
	byte callerColors[256 * 3];
	_system->getPaletteManager()->grabPalette(callerColors, 0, 256);
	const auto palette = inventory.getPalette();
	const byte ink = palette.findBestColor(36, 24, 16);
	const byte active = palette.findBestColor(199, 186, 148);
	Graphics::Palette displayPalette = palette;
	bool interfaceColors[256] = {};
	const auto reserveColors = [&](const Graphics::Surface &surface, int transparent) {
		for (int y = 0; y < surface.h; ++y) {
			const auto *pixels = static_cast<const byte *>(surface.getBasePtr(0, y));
			for (int x = 0; x < surface.w; ++x) {
				if (pixels[x] != transparent)
					interfaceColors[pixels[x]] = true;
			}
		}
	};
	reserveColors(*inventory.getSurface(), -1);
	for (auto &button : buttons)
		reserveColors(*button.surfacePtr(), 255);
	interfaceColors[ink] = interfaceColors[active] = true;
	const int rowHeight = font.getFontHeight() + 1;
	const auto listRows = [&]() { return items.size() > 25 ? 24 : 25; };
	const Common::Rect list(502, 20, kWidth, 20 + 25 * rowHeight);
	const Common::Rect useButton(519, 401, 622, 432), exitButton(519, 435, 622, 466);
	const Common::Rect previous(166, 452, 190, 480), next(474, 452, 500, 480);
	const Common::Rect previewArea(500, 452);
	uint first = 0;
	int selected = 0;
	int hover = -1;
	Common::Rect runeDetail;
	const AgesBlock *picture = nullptr;
	AgesFlags previewFlags = flags;
	Common::Array<bool> enabled;
	Common::Array<uint16> cursors;
	Audio::SoundHandle previewVoice;
	Common::ScopedPtr<Audio::AudioStream> queuedVoice;
	uint32 voiceDue = 0;
	bool refreshList = false;
	int cropY = 0;
	int dragY = -1;
	int dragCrop = 0;
	bool canDrag = false;
	bool dragged = false;
	const auto previewOrigin = [&]() {
		return Common::Point((previewArea.width() - preview.w) / 2, MAX(0, (previewArea.height() - preview.h) / 2));
	};
	const auto scrollDirection = [&](const Common::Point &pos) {
		if (items.size() <= 25)
			return 0;
		for (uint i = 3; i < ARRAYSIZE(buttons); ++i) {
			const auto origin = buttonOrigins[i];
			const Common::Rect area(origin.x, origin.y, origin.x + buttons[i].w, origin.y + buttons[i].h);
			if (area.contains(pos))
				return i == 3 && first > 0 ? -1 : i == 4 && first + listRows() < items.size() ? 1 : 0;
		}
		return 0;
	};
	const auto draw = [&]() {
		frame.copyFrom(*inventory.getSurface());
		if (!preview.empty()) {
			const Common::Rect crop(0, cropY, preview.w, cropY + MIN<int>(preview.h, previewArea.height()));
			frame.blitFrom(preview, crop, previewOrigin());
		}
		if (hover >= 0)
			frame.transBlitFrom(buttons[hover], buttonOrigins[hover], 255);
		if (items.size() > 25) {
			for (uint i = 2; i < ARRAYSIZE(buttons); ++i)
				frame.transBlitFrom(buttons[i], buttonOrigins[i], 255);
		}
		for (uint i = first; i < items.size() && i < first + listRows(); ++i) {
			const int y = list.top + (i - first) * rowHeight;
			if (int(i) == selected)
				frame.fillRect(Common::Rect(list.left, y, list.right, y + rowHeight), active);
			font.drawString(frame.surfacePtr(), items[i].label, list.left + 5, y, list.width() - 10, ink);
		}
		_system->getPaletteManager()->setPalette(displayPalette);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto copyPreview = [&](const Graphics::Surface &source, const byte *colors) {
		bool used[256] = {};
		for (int y = 0; y < source.h; ++y) {
			const auto *pixels = static_cast<const byte *>(source.getBasePtr(0, y));
			for (int x = 0; x < source.w; ++x)
				used[pixels[x]] = true;
		}
		displayPalette = palette;
		byte translation[256] = {};
		uint slot = 0;
		for (uint color = 0; color < ARRAYSIZE(used); ++color) {
			if (!used[color])
				continue;
			while (slot < ARRAYSIZE(interfaceColors) && interfaceColors[slot])
				++slot;
			const byte *rgb = colors + 3 * color;
			if (slot == ARRAYSIZE(interfaceColors)) {
				translation[color] = displayPalette.findBestColor(rgb[0], rgb[1], rgb[2]);
				continue;
			}
			displayPalette.set(slot, rgb[0], rgb[1], rgb[2]);
			translation[color] = slot++;
		}
		preview.create(source.w, source.h, Graphics::PixelFormat::createFormatCLUT8());
		for (int y = 0; y < source.h; ++y) {
			const auto *src = static_cast<const byte *>(source.getBasePtr(0, y));
			auto *dst = static_cast<byte *>(preview.getBasePtr(0, y));
			for (int x = 0; x < source.w; ++x)
				dst[x] = translation[src[x]];
		}
		cropY = CLIP(cropY, 0, MAX(0, preview.h - previewArea.height()));
	};
	const auto renderMovieFrame = [&](const Graphics::Surface &source, const byte *colors) {
		if (source.w <= previewArea.width() && source.h <= previewArea.height()) {
			copyPreview(source, colors);
			draw();
		}
	};
	struct PreviewMovie final : InventoryMovieFrame {
		explicit PreviewMovie(const decltype(renderMovieFrame) &render) : render(render) {}
		void draw(const Graphics::Surface &source, const byte *colors) const override { render(source, colors); }
		const decltype(renderMovieFrame) &render;
	} previewMovie(renderMovieFrame);
	const auto drawGrip = [&](int index) {
		Graphics::ManagedSurface revolver;
		revolver.copyFrom(gripBackground);
		revolver.blitFrom(gripFrames[index], gripOrigin);
		copyPreview(*revolver.surfacePtr(), gripPalette.data());
	};
	const auto drawRockPreview = [&]() {
		Graphics::ManagedSurface stones;
		rockPreview->draw(stones);
		copyPreview(*stones.surfacePtr(), rockPreview->palette.data());
	};
	const auto drawLockbox = [&](Common::Point point) {
		Graphics::ManagedSurface casket;
		lockbox->draw(casket, point);
		copyPreview(*casket.surfacePtr(), lockbox->palette.data());
	};
	const auto playLockboxSound = [&](const char *name) {
		if (!name)
			return;
		auto *file = lockbox->member(name);
		if (auto *sound = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr) {
			_mixer->stopHandle(previewVoice);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &previewVoice, sound);
		}
	};
	const auto loadGrip = [&]() {
		gripAssets.reset(data.getSubDirectory(objects.join("PUZZLE/PINV0")));
		if (!gripAssets)
			return false;
		const auto read = [&](const char *name, Image::PCXDecoder &image) {
			Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(*gripAssets, gripPackage, name));
			return file && image.loadStream(*file);
		};
		Image::PCXDecoder background, mask;
		if (!read("INV0.PCX", background) || !read("INV0MASK.PCX", mask) ||
		    background.getSurface()->w != 500 || background.getSurface()->h != 450 ||
		    mask.getSurface()->w != 107 || mask.getSurface()->h != 227)
			return false;
		gripBackground.create(previewArea.width(), previewArea.height(), Graphics::PixelFormat::createFormatCLUT8());
		gripBackground.clear(0);
		gripBackground.blitFrom(*background.getSurface());
		gripMask.copyFrom(*mask.getSurface());
		gripPalette = background.getPalette();
		for (uint i = 0; i < ARRAYSIZE(gripFrames); ++i) {
			Image::PCXDecoder image;
			const auto name = Common::String::format("INV0HND%u.PCX", i);
			if (!read(name.c_str(), image) || image.getSurface()->w != 156 || image.getSurface()->h != 252)
				return false;
			gripFrames[i].copyFrom(*image.getSurface());
			remapInterfaceBitmap(gripFrames[i], image.getPalette().data(), gripPalette, -1);
		}
		drawGrip(0);
		return true;
	};
	const auto gripHit = [&](const Common::Point &pos) {
		const Common::Point local = pos - gripMaskOrigin;
		return gripAvailable && Common::Rect(gripMask.w, gripMask.h).contains(local) &&
		       *static_cast<const byte *>(gripMask.getBasePtr(local.x, local.y)) != 255;
	};
	const auto moveGrip = [&](int index) {
		if (gripFrame == index)
			return;
		gripFrame = index;
		drawGrip(gripFrame);
		draw();
		if (index == 0 || index == ARRAYSIZE(gripFrames) - 1) {
			auto *file = openPuzzleMember(*gripAssets, gripPackage, index ? "GUN2.WAV" : "GUN1.WAV");
			if (auto *sound = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr) {
				_mixer->stopHandle(previewVoice);
				_mixer->playStream(Audio::Mixer::kSFXSoundType, &previewVoice, sound);
			}
		}
	};
	const auto loadArt = [&](const Common::Path &resource, bool tall = false) {
		const auto media = resource.baseName();
		if (isLocalName(media, ".smk") || isLocalName(media, ".tsh"))
			return playSceneMovie(data, resource, nullptr, {}, &previewMovie);
		Image::PCXDecoder art;
		if (!isLocalName(media, ".pcx") || !loadSceneImage(data, resource, art, tall, 800))
			return false;
		const auto *source = art.getSurface();
		if (source->w > previewArea.width() || (!tall && source->h > previewArea.height()))
			return false;
		copyPreview(*source, art.getPalette().data());
		debug(1, "Black Dahlia: opened original inventory page %s at row %d", media.c_str(), cropY);
		return true;
	};
	const auto apply = [&](const AgesEntryResult &plan) {
		uint32 delay = 0;
		for (const auto &action : plan.actions) {
			switch (action.kind) {
			case AgesEntryAction::kSetNextNode:
				cropY = action.first;
				break;
			case AgesEntryAction::kSetDrag:
				canDrag = action.first != 0;
				break;
			case AgesEntryAction::kClearScreen:
				preview.free();
				displayPalette = palette;
				break;
			case AgesEntryAction::kSetInteraction:
				enabled[action.first] = action.second != 0;
				break;
			case AgesEntryAction::kSetEventCursor:
				cursors[action.first] = action.second;
				break;
			case AgesEntryAction::kRefreshInventory:
				refreshList = true;
				break;
			case AgesEntryAction::kWait:
				delay += 100 * action.first;
				break;
			case AgesEntryAction::kAppendNotebook: {
				Common::String note;
				if (!readGameText(data, action.first, note))
					return false;
				if (Common::find(_notebook.begin(), _notebook.end(), note) == _notebook.end())
					_notebook.push_back(Common::move(note));
				break;
			}
			case AgesEntryAction::kDrawOverlay:
			case AgesEntryAction::kRestoreDetail:
			case AgesEntryAction::kPlayMovie:
				if (action.first || action.second || !loadArt(objects.appendComponent(action.media)))
					return false;
				break;
			case AgesEntryAction::kPlaySample:
			case AgesEntryAction::kPlaySpeech: {
				if (!isLocalName(action.media, ".wav"))
					return false;
				auto *file = data.createReadStreamForMember(objects.appendComponent(action.media));
				queuedVoice.reset(file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr);
				if (!queuedVoice)
					return false;
				voiceDue = _system->getMillis() + delay;
				break;
			}
			default:
				return false;
			}
		}
		return true;
	};
	const auto commit = [&](AgesFlags &pending, AgesSceneFlags &scenes) {
		// The inventory's page switches use the same scratch flag numbers as scene details.
		for (const auto &flag : pending) {
			if (flag._key < 300)
				flags[flag._key] = flag._value;
		}
		previewFlags = Common::move(pending);
		_sceneFlags = Common::move(scenes);
		if (refreshList) {
			const uint16 current = items[selected].offset;
			refreshItems();
			const auto row = Common::find_if(items.begin(), items.end(), [current](const AgesMenuChoice &item) {
				return item.offset == current;
			});
			selected = MIN<int>(row - items.begin(), items.size() - 1);
			first = MIN<uint>(first, selected);
			refreshList = false;
		}
	};
	const auto loadPreview = [&](const AgesBlock &view, const AgesEntryResult &transition, AgesFlags &pending, AgesSceneFlags &scenes) {
		AgesEntryResult init;
		if ((view.kind != 0 && view.kind != 2 && view.kind != 4) ||
		    !script.executeViewInit(view, {}, pending, scenes, init) || init.view || !init.script.empty())
			return false;
		picture = nullptr;
		enabled.clear();
		cursors.clear();
		for (const auto &handler : view.events) {
			enabled.push_back(true);
			cursors.push_back(script.getHotspotCursor(handler));
		}
		cropY = 0;
		canDrag = false;
		if (!apply(transition) || !apply(init) ||
		    (!view.media.empty() && !loadArt(objects.appendComponent(view.media), view.kind == 4)))
			return false;
		for (uint i = 0; i < view.events.size(); ++i) {
			if (view.events[i].kind != 8)
				continue;
			AgesEntryResult plan;
			if (!script.executeViewEvent(view, i, pending, scenes, plan) ||
			    plan.view || !plan.script.empty() || !apply(plan))
				return false;
		}
		picture = &view;
		canDrag = canDrag && preview.h > previewArea.height();
		return true;
	};
	const auto updatePreview = [&]() {
		_mixer->stopHandle(previewVoice);
		queuedVoice.reset();
		preview.free();
		displayPalette = palette;
		picture = nullptr;
		previewFlags = flags;
		runeDetail = {};
		gripAvailable = false;
		rockPreview.reset();
		lockbox.reset();
		gripPress = -1;
		gripFrame = 0;
		canDrag = false;
		cropY = 0;
		dragY = -1;
		dragged = false;
		const uint16 item = items[selected].offset;
		if (item == 118 && !flags.getValOrDefault(223)) {
			lockbox.reset(new LockboxPreview());
			if (!lockbox->load(data)) {
				lockbox.reset();
				warning("Black Dahlia: could not load the original P14 assets");
				return;
			}
			drawLockbox({});
			debug(1, "Black Dahlia: opened the original unsolved P14 lockbox");
			return;
		}
		if (item == 134) {
			Common::ScopedPtr<Common::FSDirectory> assets(data.getSubDirectory(objects.join("PUZZLE/P47")));
			rockPreview.reset(new RockPieces);
			if (!assets || !rockPreview->load(*assets, false)) {
				rockPreview.reset();
				return;
			}
			drawRockPreview();
			debug(1, "Black Dahlia: opened the original P47 inventory pieces");
			return;
		}
		if (item == 100 && !flags.getValOrDefault(126)) {
			gripAvailable = loadGrip();
			return;
		}
		if ((item == 135 && !flags.getValOrDefault(248)) || (item == 148 && !flags.getValOrDefault(249))) {
			loadArt(objects.appendComponent(item == 135 ? "INV35.PCX" : "INV48A.PCX"));
			return;
		}
		if (item == 137) {
			loadArt(Common::Path("BDAHLIA/INTERFAC/WMAP/WMAP5A.PCX"));
			return;
		}
		const auto name = Common::String::format("inv%u", item - 100);
		for (const auto &view : script.blocks) {
			if (!view.name.equalsIgnoreCase(name))
				continue;
			AgesFlags pending = previewFlags;
			AgesSceneFlags scenes = _sceneFlags;
			if (!loadPreview(view, {}, pending, scenes))
				return;
			commit(pending, scenes);
			if (item == 104 && !view.events.empty()) {
				runeDetail = script.getHotspotBounds(view.events.front(), true);
				const auto origin = previewOrigin();
				runeDetail.translate(origin.x, origin.y);
			}
			return;
		}
	};
	const auto select = [&](int index) {
		if (items.empty())
			return;
		selected = CLIP(index, 0, int(items.size()) - 1);
		if (selected < int(first))
			first = selected;
		else if (selected >= int(first) + listRows())
			first = selected - listRows() + 1;
		updatePreview();
		draw();
	};
	const auto hitItem = [&](const Common::Point &pos) -> int {
		const uint index = first + (MAX<int>(pos.y, list.top) - list.top) / rowHeight;
		return list.contains(pos) && index < first + listRows() && index < items.size() ? int(index) : -1;
	};
	const auto pageHotspot = [&](const Common::Point &pos) -> int {
		if (!picture || !runeDetail.isEmpty() || !previewArea.contains(pos))
			return -1;
		const Common::Point source = pos + Common::Point(0, cropY);
		for (uint i = 0; i < picture->events.size(); ++i) {
			if (enabled[i] && script.getHotspotBounds(picture->events[i], true).contains(source))
				return i;
		}
		return -1;
	};
	const auto followPage = [&](int index) {
		AgesFlags pending = previewFlags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult transition;
		if (script.executeViewEvent(*picture, index, pending, scenes, transition) && transition.script.empty() &&
		    (transition.view ? loadPreview(*transition.view, transition, pending, scenes) : apply(transition))) {
			commit(pending, scenes);
			draw();
		}
	};
	const auto scrollPreview = [&](int row) {
		if (!canDrag)
			return;
		const int nextRow = CLIP(row, 0, preview.h - previewArea.height());
		if (nextRow != cropY) {
			cropY = nextRow;
			draw();
		}
	};
	updatePreview();
	draw();
	debug(1, "Black Dahlia: opened the original INVENTOR.PCX inventory");
	uint16 result = 0;
	bool closed = false;
	const auto useItem = [&]() {
		const uint16 item = items[selected].offset;
		if (item == 118 && !flags.getValOrDefault(223)) {
			playInventoryRejection(data);
			return;
		}
		const bool inspectedItem = item == 103 || item == 104 || item == 118 || item == 121 || item == 135 || item == 148;
		if (!target.empty() && !inspectedItem &&
		    (flags.getValOrDefault(item + 60) || inventorySignal(data, item, target, flags, _sceneFlags).empty())) {
			playInventoryRejection(data);
			return;
		}
		result = item;
		closed = true;
	};
	const auto clickInventory = [&](const Common::Point &pos) {
		const int scroll = scrollDirection(pos);
		const int item = hitItem(pos);
		if (exitButton.contains(pos))
			closed = true;
		else if (useButton.contains(pos) && selected >= 0)
			useItem();
		else if (previous.contains(pos) || next.contains(pos))
			select(selected + (previous.contains(pos) ? -1 : 1));
		else if (scroll) {
			first += scroll;
			draw();
		} else if (item >= 0) {
			select(item);
		} else {
			return false;
		}
		return true;
	};
	uint testClick = 0;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		if (queuedVoice && _system->getMillis() >= voiceDue) {
			_mixer->stopHandle(previewVoice);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &previewVoice, queuedVoice.release());
		}
		Common::Event event;
		if (testInput) {
			if (testClick == testInput->size())
				break;
			const auto &input = (*testInput)[testClick++];
			event.type = input.type;
			event.mouse = input.position;
			_eventMan->pushEvent(event);
		}
		while (!closed && _eventMan->pollEvent(event)) {
			const auto pos = event.mouse;
			if (event.type == Common::EVENT_MOUSEMOVE) {
				if (lockbox && lockbox->holding()) {
					const auto local = pos - previewOrigin();
					playLockboxSound(lockbox->move(local));
					drawLockbox(local);
					draw();
				}
				if (rockPreview && rockPreview->move(pos - previewOrigin())) {
					drawRockPreview();
					draw();
				}
				if (gripPress >= 0)
					moveGrip(CLIP((pos.y - gripPress) / 10, 0, int(ARRAYSIZE(gripFrames)) - 1));
				if (dragY >= 0 && (dragged || ABS(pos.y - dragY) > 4)) {
					dragged = true;
					scrollPreview(dragCrop + dragY - pos.y);
				}
				const int button = useButton.contains(pos) && selected >= 0 ? 0 : exitButton.contains(pos) ? 1 : -1;
				if (button != hover) {
					hover = button;
					draw();
				}
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				if (lockbox && lockbox->holding()) {
					lockbox->cancel();
					drawLockbox({});
					draw();
				}
				if (rockPreview && rockPreview->held() >= 0) {
					rockPreview->release();
					drawRockPreview();
					draw();
				}
				if (gripPress >= 0)
					moveGrip(0);
				gripPress = -1;
				dragY = -1;
				dragged = false;
			} else if (event.type == Common::EVENT_RBUTTONUP) {
				closed = true;
			} else if (event.type == Common::EVENT_LBUTTONDOWN && lockbox && lockbox->press(pos - previewOrigin())) {
				continue;
			} else if (event.type == Common::EVENT_LBUTTONDOWN && gripHit(pos)) {
				gripPress = pos.y;
			} else if (event.type == Common::EVENT_LBUTTONDOWN && rockPreview && rockPreview->press(pos - previewOrigin())) {
				drawRockPreview();
				draw();
			} else if (event.type == Common::EVENT_LBUTTONDOWN && canDrag && previewArea.contains(pos)) {
				dragY = pos.y;
				dragCrop = cropY;
				dragged = false;
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (lockbox && lockbox->holding()) {
					const auto local = pos - previewOrigin();
					const auto *sound = lockbox->release(local);
					if (lockbox->solved()) {
						flags[223] = true;
						flags[202] = true;
						updatePreview();
						debug(1, "Black Dahlia: solved P14 and exposed the original lockbox contents");
					} else {
						playLockboxSound(sound);
						drawLockbox(local);
					}
					draw();
					continue;
				}
				if (rockPreview && rockPreview->held() >= 0) {
					rockPreview->release();
					drawRockPreview();
					draw();
					continue;
				}
				if (gripPress >= 0) {
					gripPress = -1;
					if (gripFrame == ARRAYSIZE(gripFrames) - 1) {
						const auto view = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
							return block.name.equalsIgnoreCase("inv0");
						});
						AgesFlags pending = previewFlags;
						AgesSceneFlags scenes = _sceneFlags;
						if (view != script.blocks.end() && loadPreview(*view, {}, pending, scenes)) {
							commit(pending, scenes);
							gripAvailable = false;
							debug(1, "Black Dahlia: opened the original revolver grip in the inventory");
						}
					} else {
						moveGrip(0);
					}
					continue;
				}
				dragY = -1;
				if (dragged) {
					dragged = false;
					continue;
				}
				if (clickInventory(pos))
					continue;
				const int page = pageHotspot(pos);
				if (page >= 0) {
					followPage(page);
				} else if (runeDetail.contains(pos)) {
					Common::Point inventoryClick(-1, -1);
					if (showRunePuzzle(data, flags, false, &inventoryClick)) {
						draw();
						debug(1, "Black Dahlia: returned to inventory from the rune puzzle");
						if (Common::Rect(kWidth, kHeight).contains(inventoryClick))
							clickInventory(inventoryClick);
					}
				}
			} else if (event.type == Common::EVENT_WHEELDOWN || event.type == Common::EVENT_WHEELUP) {
				const int direction = event.type == Common::EVENT_WHEELUP ? -1 : 1;
				if (canDrag && previewArea.contains(pos))
					scrollPreview(cropY + direction * 24);
				else
					select(selected + direction);
			} else if (event.type == Common::EVENT_KEYDOWN) {
				const auto key = event.kbd.keycode;
				if (key == Common::KEYCODE_ESCAPE)
					closed = true;
				else if ((key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) && selected >= 0)
					useItem();
				else if (key == Common::KEYCODE_UP || key == Common::KEYCODE_DOWN) {
					select(selected + (key == Common::KEYCODE_UP ? -1 : 1));
				}
			}
		}
		const auto pointer = _eventMan->getMousePos();
		const int page = pageHotspot(pointer);
		if (page >= 0 && !dragged)
			mouse.select(cursors[page]);
		else if (useButton.contains(pointer) || exitButton.contains(pointer) || hitItem(pointer) >= 0 ||
		         previous.contains(pointer) || next.contains(pointer) || scrollDirection(pointer) || runeDetail.contains(pointer) ||
		         gripPress >= 0 || gripHit(pointer) ||
		         (lockbox && (lockbox->holding() || lockbox->hit(pointer - previewOrigin()) >= 0)) ||
		         (rockPreview && (rockPreview->held() >= 0 || rockPreview->hit(pointer - previewOrigin()) >= 0)))
			mouse.select(9);
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(previewVoice);
	_system->getPaletteManager()->setPalette(callerColors, 0, 256);
	_system->copyRectToScreen(caller.getPixels(), caller.pitch, 0, 0, caller.w, caller.h);
	_system->updateScreen();
	return result;
}

bool BlackDahliaEngine::showInventory(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                      const AgesBlock &view, ViewInteractionState &state, const Common::Path &scriptPath,
                                      AgesPanorama &next) {
	const uint16 item = chooseInventoryItem(data, _flags, view.name);
	bool timerFired = false;
	if (scriptPath.baseName().equalsIgnoreCase("T03.AEX") &&
	    !pollBaggageTimer(data, section, script, view, state, _system->getMillis(), timerFired))
		return false;
	if (state.storyEnded)
		return true;
	if (!item || shouldQuit())
		return false;
	if (item == 135) {
		if (!_flags.getValOrDefault(248) && !showLosAngelesCane(data, false))
			return false;
		return !_flags.getValOrDefault(248) || inspectInventoryDocument(data, item);
	}
	if (item == 148) {
		if (!_flags.getValOrDefault(249) && !showTelegram(data))
			return false;
		return !_flags.getValOrDefault(249) || inspectInventoryDocument(data, item);
	}
	if (item == 104) {
		const auto signal = inventorySignal(data, item, view.name, _flags, _sceneFlags);
		if (signal.empty() || _flags.getValOrDefault(164))
			return showRunePuzzle(data, _flags, false);
	}
	if ((item == 103 || item == 118 || item == 121) ? inspectInventoryDocument(data, item) : runViewCalls(data, section, script, view, 0, state, {}, false, scriptPath, &next, item))
		return true;
	playInventoryRejection(data);
	return false;
}

static bool supportsMenuPrefix(const AgesEntryResult &result) {
	return Common::find_if(result.actions.begin(), result.actions.end(), [](const AgesEntryAction &action) {
		return action.kind != AgesEntryAction::kSetSubtitle && action.kind != AgesEntryAction::kPlayMovie;
	}) == result.actions.end();
}

bool BlackDahliaEngine::supportsViewHotspot(const AgesScript &script, const AgesBlock &view, uint index) const {
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult plan;
	AgesCall call;
	if (!script.executeViewEvent(view, index, flags, scenes, plan, &call))
		return false;
	if (supportsGameEnd(plan))
		return true;
	if (plan.view)
		return supportsMovieTransfer(plan);
	if (!plan.script.empty())
		return supportsScriptTransfer(plan);
	if (call.kind == AgesCall::kMenu)
		return supportsMenuPrefix(plan);
	if (isPanoramaDocumentCall(script, call) || isPanoramaPuzzleCall(call) || supportsPanoramaInsert(plan) ||
	    isTunnelLever(view, plan) || isTunnelFanSwitch(view, plan) || isGrateCinematic(view, plan) || startsBaggageTimer(view, plan))
		return true;
	if (call.kind == AgesCall::kDetail) {
		// The detail handler still uses the flattened event plan.
		flags = _flags;
		scenes = _sceneFlags;
		if (!script.executeViewEvent(view, index, flags, scenes, plan) || plan.view || !plan.script.empty())
			return false;
	}

	using Action = AgesEntryAction;
	const auto &actions = plan.actions;
	if (Common::find_if(actions.begin(), actions.end(), [](const AgesEntryAction &action) {
		return action.kind == Action::kDrawOverlay;
	}) != actions.end()) {
		for (const auto &action : actions) {
			if (action.kind != Action::kDrawOverlay && action.kind != Action::kSetPage &&
			    action.kind != Action::kRefreshView && action.kind != Action::kSetInteraction &&
			    action.kind != Action::kPlaySpeech && action.kind != Action::kPlayMovie)
				return false;
		}
		return true;
	}
	if (actions.size() == 2 && actions[0].kind == Action::kOpenDetail && actions[1].kind == Action::kRefreshView) {
		const auto *detail = script.findDetail(actions[0].first);
		return detail && (isLocalName(detail->media, ".pcx") || isLocalName(detail->media, ".ssk"));
	}
	if (actions.size() == 3 && actions[0].kind == Action::kOpenWorldMap &&
	    actions[1].kind == Action::kRestorePalette && actions[2].kind == Action::kRefreshView)
		return true;
	if (actions.size() == 1 && actions.front().kind == Action::kPlaySpeech)
		return isLocalName(actions.front().media, ".wav");
	if ((actions.size() == 3 || actions.size() == 6) &&
	    actions[actions.size() - 3].kind == Action::kLightTable &&
	    actions[actions.size() - 2].kind == Action::kRestorePalette && actions.back().kind == Action::kRefreshView)
		return actions.size() == 3 || (actions[0].kind == Action::kBlackPalette &&
		                              actions[1].kind == Action::kClearScreen && actions[2].kind == Action::kPlayMovie);
	const uint movie = !actions.empty() && actions.front().kind == Action::kSetSubtitle ? 1 : 0;
	return movie < actions.size() && actions[movie].kind == Action::kPlayMovie &&
	       Common::find_if(actions.begin() + movie + 1, actions.end(), [](const AgesEntryAction &action) {
		       return action.kind != Action::kSetInteraction;
	       }) == actions.end();
}

void BlackDahliaEngine::registerViewHotspot(const AgesScript &script, const AgesBlock &view, uint index,
                                           ViewInteractionState &state, bool encounter) const {
	if (!state.enabled.contains(index) && (encounter || supportsViewHotspot(script, view, index)))
		state.enabled[index] = true;
}

bool BlackDahliaEngine::applyViewEvent(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                      const AgesBlock &view, uint index, ViewInteractionState &state,
                                      const Common::Point *testClick, bool delayElapsed, const char *signal) {
	if (!signal && !state.enabled.getValOrDefault(index, true))
		return false;
	AgesFlags flags = _flags;
	AgesSceneFlags sceneFlags = _sceneFlags;
	AgesEntryResult result;
	const bool evaluated = signal ? script.executeSignal(view, signal, 0, flags, sceneFlags, result) :
	                               script.executeViewEvent(view, index, flags, sceneFlags, result);
	if (!evaluated || result.view || !result.script.empty())
		return false;

	Graphics::ManagedSurface updated;
	Common::HashMap<uint, bool> enabled = state.enabled;
	uint16 brightness = state.brightness;
	Common::ScopedPtr<Audio::SeekableAudioStream> sample;
	Common::Path movie;
	Common::String subtitle;
	const AgesBlock *detail = nullptr;
	int fadeSteps = -1;
	int lightTable = -1;
	bool clearScreen = false;
	byte volume = Audio::Mixer::kMaxChannelVolume;
	Audio::Mixer::SoundType soundType = Audio::Mixer::kSFXSoundType;
	for (const auto &action : result.actions) {
		switch (action.kind) {
		case AgesEntryAction::kPlayLoop:
			if (!applySceneAmbient(data, section, action))
				return false;
			break;
		case AgesEntryAction::kWatchWinch:
			state.watchWinch = true;
			break;
		case AgesEntryAction::kSetSoundProfile:
			state.soundProfile = action.first;
			break;
		case AgesEntryAction::kSetLoopVolume:
			if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
				if (!applySceneAmbient(data, section, action))
					return false;
				break;
			}
			if (!state.loopName.equalsIgnoreCase(action.media))
				return false;
			state.loopVolume = action.first;
			state.loopColumn = action.second;
			break;
		case AgesEntryAction::kSetInteraction:
			enabled[action.first] = action.second != 0;
			break;
		case AgesEntryAction::kSetBrightness:
			brightness = action.first;
			break;
		case AgesEntryAction::kSetPage:
		case AgesEntryAction::kSetMapPause:
		case AgesEntryAction::kSetMapUpdate:
		case AgesEntryAction::kRestorePalette:
		case AgesEntryAction::kRefreshView:
			// Scene overlays are kept in source coordinates and projected
			// together when the event completes.
			break;
		case AgesEntryAction::kSetSubtitle:
			setSubtitleTiming(action.first);
			break;
		case AgesEntryAction::kOpenDetail:
			if (detail)
				return false;
			detail = script.findDetail(action.first);
			if (!detail)
				return false;
			break;
		case AgesEntryAction::kBlackPalette:
			fadeSteps = action.first;
			break;
		case AgesEntryAction::kClearScreen:
			clearScreen = true;
			break;
		case AgesEntryAction::kLightTable:
			lightTable = action.first;
			break;
		case AgesEntryAction::kPlayMovie:
			if (!movie.empty())
				return false;
			movie = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
			subtitle = action.subtitle;
			if (movie.empty())
				return false;
			break;
		case AgesEntryAction::kWait:
			if (!delayElapsed)
				return false;
			break;
		case AgesEntryAction::kPlaySpeech:
		case AgesEntryAction::kPlaySample: {
			if (sample || !isLocalName(action.media, ".wav"))
				return false;
			auto *stream = data.createReadStreamForMember(section.appendComponent(action.media));
			sample.reset(stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr);
			if (!sample)
				return false;
			if (action.first)
				volume = action.first * Audio::Mixer::kMaxChannelVolume / 100;
			if (action.kind == AgesEntryAction::kPlaySpeech)
				soundType = Audio::Mixer::kSpeechSoundType;
			break;
		}
		case AgesEntryAction::kDrawOverlay:
			if (updated.empty())
				updated.copyFrom(state.videoOverlay.empty() ? state.panorama : state.videoOverlay);
			if (!drawPanoramaOverlay(data, section, action, updated))
				return false;
			break;
		default:
			return false;
		}
	}
	if (fadeSteps >= 0)
		fadePaletteToBlack(fadeSteps);
	if (clearScreen) {
		_system->fillScreen(0);
		_system->updateScreen();
	}
	const AgesFlags beforeDetail = _flags;
	if (shouldQuit() || (!movie.empty() && !playSceneMovie(data, movie, nullptr, subtitle)) ||
	    (lightTable >= 0 && !showLightTable(data, section, lightTable != 0, testClick != nullptr)) ||
	    (detail && !showScriptDetail(data, section, script, *detail, testClick)))
		return false;
	if (detail) {
		for (const auto &flag : _flags) {
			if (flag._value != beforeDetail.getValOrDefault(flag._key))
				flags[flag._key] = flag._value;
		}
	}
	if (!updated.empty()) {
		if (state.videoOverlay.empty())
			state.panorama = Common::move(updated);
		else
			state.videoOverlay = Common::move(updated);
	}
	state.enabled = Common::move(enabled);
	state.brightness = brightness;
	if (view.name.equalsIgnoreCase("C22N3") && !_flags.getValOrDefault(124) && flags.getValOrDefault(124))
		flags[184] = false;
	_flags = Common::move(flags);
	_sceneFlags = Common::move(sceneFlags);
	if (sample) {
		_mixer->stopHandle(state.sound);
		_mixer->playStream(soundType, &state.sound, sample.release(), -1, volume);
	}
	return true;
}

bool BlackDahliaEngine::enterOfficeView(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                       const AgesBlock &view, ViewInteractionState &state, bool &initDisplay) {
	AgesFlags flags = _flags;
	AgesSceneFlags sceneFlags = _sceneFlags;
	AgesEntryResult init;
	if (!script.executeViewInit(view, {}, flags, sceneFlags, init) || init.view || !init.script.empty())
		return false;
	for (const auto &action : init.actions) {
		switch (action.kind) {
		case AgesEntryAction::kBlackPalette:
		case AgesEntryAction::kClearScreen:
			// The initial panorama acquires the palette when its frame is displayed.
			break;
		case AgesEntryAction::kPlaySample: {
			const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, false);
			auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
			auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
			if (!wave)
				return false;
			_mixer->playStream(Audio::Mixer::kSFXSoundType, nullptr, wave);
			break;
		}
		case AgesEntryAction::kPlayLoop: {
			const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, false);
			auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
			auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
			if (!wave)
				return false;
			state.loopName = action.media;
			state.loopVolume = action.first ? action.first : 100;
			_mixer->stopHandle(state.sound);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &state.sound, Audio::makeLoopingAudioStream(wave, 0), -1,
			                   state.loopVolume * Audio::Mixer::kMaxChannelVolume / 100);
			break;
		}
		case AgesEntryAction::kSetBrightness:
			state.brightness = action.first;
			break;
		case AgesEntryAction::kSetInitDisplay:
			initDisplay = action.first != 0;
			break;
		case AgesEntryAction::kSetInteraction:
			state.enabled[action.first] = action.second != 0;
			break;
		case AgesEntryAction::kLoadCursor:
			// A movie encounter installs its own cursor when it opens.
			break;
		case AgesEntryAction::kSetNextNode:
			// The transition has already set the camera. Keep saved camera offsets here.
			break;
		case AgesEntryAction::kEmergencySave:
			// The interactive host makes the view saveable when its first frame is shown.
			break;
		case AgesEntryAction::kSetHelp:
			_helpText = action.first ? action.first : kDefaultHelpText;
			break;
		case AgesEntryAction::kSetMapPause:
		case AgesEntryAction::kSetMapUpdate:
		case AgesEntryAction::kSetToolbar:
			// INIT and ACTIVE finish before the panorama decoder starts.
			break;
		default:
			return false;
		}
	}
	_flags = Common::move(flags);
	_sceneFlags = Common::move(sceneFlags);
	if (view.media.equalsIgnoreCase("l10s3.pcx") && _sceneFlags.getValOrDefault("l10z1")) {
		using Action = AgesEntryAction;
		if (!drawPanoramaOverlay(data, section, {Action::kDrawOverlay, "l10winl.bbm", 0, 274}, state.panorama) ||
		    !drawPanoramaOverlay(data, section, {Action::kDrawOverlay, "l10winr.bbm", 2493, 274}, state.panorama))
			return false;
	}
	for (uint i = 0; i < view.events.size(); ++i) {
		if (view.events[i].kind != 8)
			continue;
		if (view.media.equalsIgnoreCase("l02b.smk"))
			continue; // The fixed-view host opens the service menu after presenting its first frame.
		if (view.media.equalsIgnoreCase("l08s1.smk")) {
			// Maxwell's ACTIVE menu opens over the first panorama frame.
			state.pendingMenu = i;
			state.enabled[i] = true;
			continue;
		}
		AgesFlags pendingFlags = _flags;
		AgesSceneFlags pendingScenes = _sceneFlags;
		AgesEntryResult pending;
		if (!script.executeViewEvent(view, i, pendingFlags, pendingScenes, pending))
			return false;
		if (!pending.actions.empty() && pending.actions.front().kind == AgesEntryAction::kWait &&
		    !pending.view && pending.script.empty()) {
			const auto existing = Common::find_if(state.delayedEvents.begin(), state.delayedEvents.end(),
			                                      [i](const ViewInteractionState::DelayedEvent &event) { return event.index == i; });
			if (existing == state.delayedEvents.end())
				state.delayedEvents.push_back({i, _system->getMillis(), uint32(pending.actions[0].first) * 100});
		} else if (!applyViewEvent(data, section, script, view, i, state)) {
			return false;
		}
	}
	return true;
}

bool BlackDahliaEngine::runDelayedViewEvents(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                            const AgesBlock &view, ViewInteractionState &state, uint32 now, bool &fired) {
	for (uint i = 0; i < state.delayedEvents.size();) {
		const auto event = state.delayedEvents[i];
		if (now - event.started < event.delay) {
			++i;
			continue;
		}
		state.delayedEvents.remove_at(i);
		if (!applyViewEvent(data, section, script, view, event.index, state, nullptr, true))
			return false;
		fired = true;
	}
	return true;
}

bool BlackDahliaEngine::pollBaggageTimer(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                       const AgesBlock &room, ViewInteractionState &state, uint32 now, bool &fired) {
	if (!_suitcaseDelay || now - _suitcaseStarted < _suitcaseDelay)
		return true;
	const auto *timer = script.findDetail(0x1f70);
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult result;
	if (!timer || !timer->name.equalsIgnoreCase("329") ||
	    !script.executeViewEvent(*timer, 0, flags, scenes, result) ||
	    result.actions.empty() || result.actions.front().kind != AgesEntryAction::kWait ||
	    result.view || !result.script.empty())
		return false;
	if (!_suitcaseTiedPhase && result.actions.size() > 1 && result.actions[1].kind == AgesEntryAction::kWait) {
		if (!result.actions[1].first || result.actions[1].first > 100)
			return false;
		_suitcaseStarted += _suitcaseDelay;
		_suitcaseDelay = uint32(result.actions[1].first) * 100;
		_suitcaseTiedPhase = true;
		return true;
	}
	for (const auto &action : result.actions) {
		switch (action.kind) {
		case AgesEntryAction::kSetSubtitle:
			setSubtitleTiming(action.first);
			break;
		case AgesEntryAction::kWait:
		case AgesEntryAction::kCloseDetail:
			break;
		case AgesEntryAction::kStopSample:
			if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
				_mixer->stopHandle(_sceneAmbient);
				_sceneAmbientPath.clear();
			}
			break;
		case AgesEntryAction::kSetMusic:
			if (!action.media.equalsIgnoreCase("stop"))
				return false;
			_sceneMusic.close();
			_sceneMusicPath.clear();
			_sceneMusicFading = false;
			break;
		case AgesEntryAction::kSetExitSave:
			if (action.first || !supportsGameEnd(result))
				return false;
			break;
		case AgesEntryAction::kEndGame:
			state.storyEnded = true;
			break;
		case AgesEntryAction::kPlayMovie: {
			const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
			if (path.empty() || !playSceneMovie(data, path, nullptr, action.subtitle))
				return false;
			break;
		}
		default:
			return false;
		}
	}
	_suitcaseDelay = 0;
	_suitcaseTiedPhase = false;
	_flags = Common::move(flags);
	_sceneFlags = Common::move(scenes);
	fired = true;
	return state.storyEnded || applyViewEvent(data, section, script, room, 0, state, nullptr, false, "suitcase_check");
}

bool BlackDahliaEngine::pollWinchWatch(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                       const AgesBlock &view, ViewInteractionState &state, const Common::Point &source,
                                       uint32 now) {
	if (!state.watchWinch)
		return true;
	// The original checks the projected mouse coordinates, including when the camera moves.
	if (!Common::Rect(1211, 241, 1320, 375).contains(source)) {
		state.winchHoverStart = 0;
		return true;
	}
	if (!state.winchHoverStart)
		state.winchHoverStart = now;
	if (now - state.winchHoverStart <= 500)
		return true;
	state.watchWinch = false;
	return applyViewEvent(data, section, script, view, 0, state, nullptr, false, "found_winch");
}

bool BlackDahliaEngine::walkScriptView(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                  const AgesBlock &view, const PanoramaLink &link, ViewInteractionState &state, AgesPanorama &next,
                                     const Graphics::Surface *frame) {
	if (!state.enabled.getValOrDefault(link.eventIndex, true))
		return false;
	AgesFlags flags = _flags;
	AgesSceneFlags sceneFlags = _sceneFlags;
	AgesEntryResult walk;
	if (!script.executeViewEvent(view, link.eventIndex, flags, sceneFlags, walk) || !walk.view || !walk.script.empty() ||
	    walk.view->offset != link.view.blockOffset)
		return false;

	AgesPanorama destination = link.view;
	destination.brightness = state.brightness;
	const auto discs = listDiscSections(data);
	Common::Array<Common::Path> movies;
	int centering = -1;
	int centeringY = -1;
	for (const auto &action : walk.actions) {
		switch (action.kind) {
		case AgesEntryAction::kSetCentering:
			centering = action.second;
			centeringY = action.first;
			break;
		case AgesEntryAction::kSetNextNode:
			destination.horizontalOffset = int(action.second) - kWidth / 2;
			destination.verticalOffset = action.first;
			destination.entryColumn = action.second;
			destination.entryHeading = action.third;
			break;
		case AgesEntryAction::kSetViewVisibility:
			if (action.first)
				_system->updateScreen();
			break;
		case AgesEntryAction::kSetPage:
			if (action.first != 0)
				return false;
			break;
		case AgesEntryAction::kSetSubtitle:
		case AgesEntryAction::kSetInteraction:
		case AgesEntryAction::kRestorePalette:
			// Walking is modal and the destination initializes its own hotspots.
			break;
		case AgesEntryAction::kBlackPalette:
		case AgesEntryAction::kFillRectangle:
		case AgesEntryAction::kStopSample:
		case AgesEntryAction::kClearScreen:
			break;
		case AgesEntryAction::kPlayMovie: {
			const bool iavf = isLocalName(action.media, ".tsh");
			if (!iavf && !isLocalName(action.media, ".smk") && !isLocalName(action.media, ".ssk"))
				return false;
			const auto path = resolveDiscFile(data, section, discs, action.media, iavf);
			if (path.empty())
				return false;
			movies.push_back(path);
			break;
		}
		default:
			debug(1, "Black Dahlia: unsupported walk action %u in %s", uint(action.kind), view.name.c_str());
			return false;
		}
	}
	if (!sameTransitionMovies(link.movies, movies))
		return false;
	const bool still = destination.media.baseName().hasSuffixIgnoreCase(".pcx");
	if (still) {
		Image::PCXDecoder target;
		if (!loadSceneImage(data, destination.media, target, true, walk.view->kind == 4 ? 768 : 512))
			return false;
	} else {
		Video::SmackerDecoder target;
		if (!openSmacker(data, destination.media, target) || target.getWidth() < kWidth || !target.decodeNextFrame())
			return false;
	}
	const auto *source = frame ? frame : state.panorama.surfacePtr();
	if (centering >= 0 && source && source->w > 0)
		presentPanorama(*source, centering - kWidth / 2, nullptr, centeringY, view.panoramaProfile);
	uint movieIndex = 0;
	for (const auto &action : walk.actions) {
		switch (action.kind) {
		case AgesEntryAction::kBlackPalette:
			fadePaletteToBlack(action.first);
			break;
		case AgesEntryAction::kStopSample:
			if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
				_mixer->stopHandle(_sceneAmbient);
				_sceneAmbientPath.clear();
			}
			if (state.loopName.equalsIgnoreCase(action.media)) {
				_mixer->stopHandle(state.sound);
				state.loopName.clear();
			}
			break;
		case AgesEntryAction::kFillRectangle:
			_system->fillScreen(action.bounds, action.first);
			_system->updateScreen();
			break;
		case AgesEntryAction::kClearScreen:
			_system->fillScreen(action.first);
			_system->updateScreen();
			break;
		case AgesEntryAction::kSetSubtitle:
			setSubtitleTiming(action.first);
			break;
		case AgesEntryAction::kPlayMovie:
			if (shouldQuit() || !playSceneMovie(data, movies[movieIndex++], nullptr, action.subtitle))
				return false;
			break;
		default:
			break;
		}
	}

	_flags = Common::move(flags);
	_sceneFlags = Common::move(sceneFlags);
	next = Common::move(destination);
	return true;
}

bool BlackDahliaEngine::verifyOfficeLight(Common::FSDirectory &data) {
	const Common::Path section("P1A");
	AgesScript script;
	Image::PCXDecoder image;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), script) ||
	    !loadSceneImage(data, section.appendComponent("C02S1.PCX"), image, true))
		return false;
	const auto *view = script.getInitialView("start");
	if (!view || !view->name.equalsIgnoreCase("C02N1") || view->events.size() <= 5 ||
	    script.getHotspotBounds(view->events[3]) != Common::Rect(742, 193, 779, 240))
		return false;
	ViewInteractionState state;
	state.panorama.copyFrom(*image.getSurface());
	bool initDisplay = true;
	const bool activated = enterOfficeView(data, section, script, *view, state, initDisplay) &&
	                       state.brightness == 75 && !initDisplay;
	const bool initial = activated && state.enabled.getValOrDefault(3) && !state.enabled.getValOrDefault(4) &&
	                     !state.enabled.getValOrDefault(5) && !applyViewEvent(data, section, script, *view, 4, state);
	Common::Array<PanoramaHotspot> switches;
	for (uint i = 3; i <= 4; ++i)
		switches.push_back({script.getHotspotBounds(view->events[i]), int(i)});
	_projection.prepare(state.panorama.w, state.panorama.h);
	const Common::Point click(320, 200);
	const int offIndex = hotspotDestination(switches, click, _projection, 425, false, &state.enabled);
	const bool lightOn = initial && offIndex == 3 && applyViewEvent(data, section, script, *view, offIndex, state) &&
	                     _flags.getValOrDefault(319) && state.brightness == 100 &&
	                     !state.enabled.getValOrDefault(3) && state.enabled.getValOrDefault(4) &&
	                     state.enabled.getValOrDefault(5);
	const byte lit = *static_cast<const byte *>(state.panorama.getBasePtr(745, 209));
	const int onIndex = hotspotDestination(switches, click, _projection, 425, false, &state.enabled);
	const bool lightOff = lightOn && onIndex == 4 && applyViewEvent(data, section, script, *view, onIndex, state) &&
	                      !_flags.getValOrDefault(319) && state.brightness == 75 &&
	                      state.enabled.getValOrDefault(3) && !state.enabled.getValOrDefault(4) &&
	                      !state.enabled.getValOrDefault(5) &&
	                      lit != *static_cast<const byte *>(state.panorama.getBasePtr(745, 209));
	_mixer->stopHandle(state.sound);
	const bool runes = lightOff && !applyViewEvent(data, section, script, *view, 5, state) &&
	                   applyViewEvent(data, section, script, *view, 3, state) &&
	                   applyViewEvent(data, section, script, *view, 5, state) &&
	                   _flags.getValOrDefault(104) && _flags.getValOrDefault(122) &&
	                   !state.enabled.getValOrDefault(5) && !applyViewEvent(data, section, script, *view, 5, state);
	_mixer->stopHandle(state.sound);
	if (runes)
		debug(1, "Black Dahlia: verified C02N1 ACTIVE, light on/off, overlays and rune discovery");
	return runes;
}

bool BlackDahliaEngine::verifyOfficeWalk(Common::FSDirectory &data) {
	const Common::Path section("P1A");
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C02A.AEX");
	AgesScript script;
	if (!loadAgesScript(data, scriptPath, script))
		return false;
	const auto *entrance = script.getInitialView("start");
	if (!entrance)
		return false;
	_flags[1] = true;
	_flags[104] = true;
	_flags[122] = true;
	for (int lit = 0; lit <= 1; ++lit) {
		_flags[319] = lit != 0;
		AgesPanorama current = {scriptPath, section.appendComponent(entrance->media), entrance->offset};
		for (uint leg = 0; leg < 2; ++leg) {
			const auto *view = findView(script, &current, current.media);
			Image::PCXDecoder image;
			if (!view || !loadSceneImage(data, current.media, image, true))
				return false;
			ViewInteractionState state;
			state.panorama.copyFrom(*image.getSurface());
			state.brightness = current.brightness;
			bool initDisplay = true;
			if (!enterOfficeView(data, section, script, *view, state, initDisplay))
				return false;
			if (leg == 0 ? initDisplay || state.enabled.getValOrDefault(5, true)
			             : state.enabled.getValOrDefault(7, true))
				return false;
			Common::Array<Common::String> labels;
			Common::Array<PanoramaHotspot> regions;
			const auto links = linkedPanoramas(data, script, &current, scriptPath, current.media, labels, regions,
			                                   &_flags, &_sceneFlags);
			const char *target = leg == 0 ? "c02s2.pcx" : "c02s1.pcx";
			const char *movie = leg == 0 ? "c02w12.smk" : lit ? "c02w21b.smk" : "c02w21.smk";
			const auto *link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
				return candidate.view.media.baseName().equalsIgnoreCase(target);
			});
			AgesPanorama next;
			if (link == links.end() || link->movies.size() != 1 || !link->movies[0].baseName().equalsIgnoreCase(movie) ||
			    !walkScriptView(data, section, script, *view, *link, state, next) ||
			    next.horizontalOffset != (leg == 0 ? 2550 : 990) - kWidth / 2 ||
			    next.brightness != (lit ? 100 : 75) || !_flags.getValOrDefault(104) || !_flags.getValOrDefault(122))
				return false;
			current = Common::move(next);
		}
	}
	debug(1, "Black Dahlia: verified office round trips with both lighting states and destination INIT");
	return true;
}

bool BlackDahliaEngine::verifyOfficeDetails(Common::FSDirectory &data) {
	{
		ScriptMouse cursors(data);
		for (uint id = 0; id <= 22; ++id) {
			if (!cursors.select(id))
				return false;
			if (id == 0 || id == 9) {
				cursors.advance(1000);
				cursors.advance(1050);
				if (cursors.frame() != 1)
					return false;
			}
		}
		if (!cursors.showDefault())
			return false;
		debug(1, "Black Dahlia: verified 23 native cursor slots and both animated strips");
	}
	const Common::Path section("P1A");
	AgesScript script;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), script))
		return false;
	const auto *view = script.getInitialView("start");
	if (!view)
		return false;
	ViewInteractionState state;
	const Common::Point inside(320, 240);
	const Common::Point outside(639, 479);
	for (const auto &test : {Common::Point(7, 0x2bd6), Common::Point(8, 0x2c0e), Common::Point(9, 0x2c46),
	                         Common::Point(10, 0x2c7e), Common::Point(11, 0x2cb6)}) {
		AgesEntryResult result;
		if (!script.executeViewEvent(*view, test.x, _flags, _sceneFlags, result) ||
		    result.actions.size() != 2 || result.actions[0].kind != AgesEntryAction::kOpenDetail ||
		    result.actions[0].first != test.y ||
		    applyViewEvent(data, section, script, *view, test.x, state, &outside) ||
		    !applyViewEvent(data, section, script, *view, test.x, state, &inside))
			return false;
	}
	for (const auto &block : script.blocks) {
		if (!block.name.equalsIgnoreCase("N2"))
			continue;
		for (uint index = 8; index <= 10; ++index) {
			if (!applyViewEvent(data, section, script, block, index, state, &inside))
				return false;
		}
		for (uint index = 4; index <= 5; ++index) {
			if (!applyViewEvent(data, section, script, block, index, state, &inside))
				return false;
		}
		const auto *drawer = script.findDetail(0x22f0);
		if (!drawer || !showScriptDetail(data, section, script, *drawer, &inside, 0, 1))
			return false;
		if (!showScriptDetail(data, section, script, *drawer, &inside, 0, 2))
			return false;
		const auto *cabinet = script.findDetail(0x2625);
		if (!cabinet || !showScriptDetail(data, section, script, *cabinet, &inside, 0, 1))
			return false;
		debug(1, "Black Dahlia: verified eight office detail interactions and their exit hotspots");
		return verifyNotebook(data);
	}
	return false;
}

bool BlackDahliaEngine::verifyNotebook(Common::FSDirectory &data) {
	AgesScript script;
	Common::File source;
	Common::String expected;
	if (!source.open("BDAHLIA/SCRIPT/C01A.AEX", data) || !script.load(source) ||
	    readGameText(data, 0, expected) || readGameText(data, 0xffff, expected) ||
	    !readGameText(data, 321, expected) || expected.size() != 58)
		return false;
	const auto *invitation = script.findDetail(0xd50);
	const auto *view = script.getInitialView("start");
	if (!invitation || !view)
		return false;
	const uint initialCount = _notebook.size();
	ViewInteractionState state;
	state.enabled[2] = true;
	if (!runViewCalls(data, Common::Path("P1A"), script, *view, 2, state, {0xa45}) ||
	    !state.enabled.getValOrDefault(2) ||
	    _notebook.size() != initialCount + 1 || _notebook.back() != expected || !_flags.getValOrDefault(318) ||
	    !showPagedDocument(data, Common::Path("P1A"), script, *invitation, true) ||
	    _notebook.size() != initialCount + 1)
		return false;
	debug(1, "Black Dahlia: verified the panorama dialogue handler, nested report dialogue, map unlocks and notebook repeat guard");
	return true;
}

void BlackDahliaEngine::showNotebook(Common::FSDirectory &data) {
	const Common::Path path("BDAHLIA/INTERFAC/NOTEBOOK");
	Image::PCXDecoder book;
	if (!loadSceneImage(data, path.appendComponent("NOTEBOOK.PCX"), book))
		return;
	Graphics::ManagedSurface paper, arrows[2], caller, frame;
	paper.copyFrom(*book.getSurface());
	byte arrowColors[2][256 * 3];
	for (uint i = 0; i < ARRAYSIZE(arrows); ++i) {
		Common::File file;
		if (!file.open(path.appendComponent(Common::String::format("NOTE%u.BBM", i)), data) ||
		    !loadPaddedPbm(file, arrows[i], arrowColors[i], 0))
			return;
	}
	auto *screen = _system->lockScreen();
	if (!screen)
		return;
	caller.copyFrom(*screen);
	_system->unlockScreen();
	byte colors[256 * 3];
	_system->getPaletteManager()->grabPalette(colors, 0, 256);
	const Graphics::Palette palette(colors, 256);
	remapInterfaceBitmap(paper, book.getPalette().data(), palette, 255);
	for (uint i = 0; i < ARRAYSIZE(arrows); ++i)
		remapInterfaceBitmap(arrows[i], arrowColors[i], palette, 0);
	const Common::Point origin((kWidth - paper.w) / 2, (kHeight - paper.h) / 2);
	const Common::Point up = origin + Common::Point(227, 350);
	const Common::Point down = origin + Common::Point(227, 369);
	const Common::Rect previous(up.x, up.y, up.x + arrows[0].w, up.y + arrows[0].h);
	const Common::Rect following(down.x, down.y, down.x + arrows[1].w, down.y + arrows[1].h);
	InterfaceFont font;
	if (!font.load(data, Common::Path("BDAHLIA/INTERFAC/CASUAL.FNT")))
		return;
	const byte ink = palette.findBestColor(36, 24, 16);
	const int lineHeight = 19;
	const int visibleLines = 17;
	Common::Array<Common::U32String> lines;
	for (const auto &note : _notebook) {
		Common::Array<Common::U32String> wrapped;
		font.wordWrapText(Common::U32String(note.c_str(), Common::kWindows1252), 230, wrapped);
		for (const auto &line : wrapped)
			lines.push_back(line);
		lines.push_back(Common::U32String());
	}
	if (!lines.empty())
		lines.pop_back();
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return;
	int first = 0;
	const int last = MAX(0, int(lines.size()) - visibleLines);
	const auto draw = [&]() {
		frame.copyFrom(caller);
		frame.transBlitFrom(paper, origin, 255);
		if (first)
			frame.transBlitFrom(arrows[0], up, 0);
		if (first < last)
			frame.transBlitFrom(arrows[1], down, 0);
		for (int i = first; i < int(lines.size()) && i < first + visibleLines; ++i)
			font.drawString(frame.surfacePtr(), lines[i], origin.x + 10, origin.y + 35 + (i - first) * lineHeight, 230, ink);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	draw();
	debug(1, "Black Dahlia: opened the original NOTEBOOK.PCX with %u notes", _notebook.size());
	const Common::Rect bounds(origin.x, origin.y, origin.x + paper.w, origin.y + paper.h);
	bool closed = false;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			int scroll = 0;
			const bool overUp = first && previous.contains(event.mouse);
			const bool overDown = first < last && following.contains(event.mouse);
			if (event.type == Common::EVENT_MOUSEMOVE) {
				if (overUp || overDown)
					mouse.select(9);
				else
					mouse.showDefault();
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				scroll = overUp ? -1 : overDown ? 1 : 0;
				closed = !bounds.contains(event.mouse);
			} else if (event.type == Common::EVENT_RBUTTONUP) {
				closed = true;
			} else if (event.type == Common::EVENT_WHEELDOWN || event.type == Common::EVENT_WHEELUP) {
				scroll = event.type == Common::EVENT_WHEELUP ? -1 : 1;
			} else if (event.type == Common::EVENT_KEYDOWN) {
				const auto key = event.kbd.keycode;
				closed = key == Common::KEYCODE_ESCAPE || key == Common::KEYCODE_j;
				scroll = key == Common::KEYCODE_UP ? -1 : key == Common::KEYCODE_DOWN ? 1 :
				         key == Common::KEYCODE_PAGEUP ? -visibleLines : key == Common::KEYCODE_PAGEDOWN ? visibleLines : 0;
			}
			const int next = CLIP(first + scroll, 0, last);
			if (next != first) {
				first = next;
				draw();
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_system->copyRectToScreen(caller.getPixels(), caller.pitch, 0, 0, caller.w, caller.h);
	_system->updateScreen();
}

void BlackDahliaEngine::showOriginalHelp(Common::FSDirectory &data) {
	Common::String title, body;
	if (readGameText(data, _helpText, title) && readGameText(data, _helpText + 1, body))
		showOriginalTextWindow(data, title, body, 400, _helpText);
}

void BlackDahliaEngine::showOriginalTextWindow(Common::FSDirectory &data, const Common::String &title,
                                               const Common::String &body, int width, uint16 textId) {
	const Common::Path path("BDAHLIA/INTERFAC");
	InterfaceFont font;
	if (!font.load(data, path.appendComponent("SMALL.FNT")))
		return;

	Graphics::ManagedSurface assets[17], background, backdrop, frame;
	byte originalColors[256 * 3];
	for (uint i = 0; i < ARRAYSIZE(assets); ++i) {
		Common::File file;
		if (!file.open(path.appendComponent(Common::String::format("DBMENU%u.BBM", i)), data) ||
		    !loadPaddedPbm(file, assets[i], i == 0 ? originalColors : nullptr))
			return;
	}
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return;
	auto *screen = _system->lockScreen();
	if (!screen)
		return;
	background.copyFrom(*screen);
	_system->unlockScreen();
	if (background.format.bytesPerPixel != 1)
		return;

	byte sceneColors[256 * 3], interfaceColors[256 * 3];
	_system->getPaletteManager()->grabPalette(sceneColors, 0, 256);
	memcpy(interfaceColors, originalColors, sizeof(interfaceColors));
	backdrop.copyFrom(background);
	const auto palette = prepareDialogPalette(backdrop, sceneColors, interfaceColors);
	for (auto &asset : assets)
		remapInterfaceBitmap(asset, originalColors, palette, 255);

	const int lineHeight = 14;
	const int tile = 16;
	const int heading = 16;
	const int padding = 6;
	const int scrollWidth = 19;
	Common::Array<Common::U32String> lines;
	Common::String text;
	for (char ch : body)
		if (ch != '\r')
			text += ch;
	const Common::U32String paragraph(text, Common::kWindows1252);
	int textWidth = width - 2 * padding;
	font.wordWrapText(paragraph, textWidth, lines);
	if (lines.size() > 10) {
		lines.clear();
		textWidth -= scrollWidth;
		font.wordWrapText(paragraph, textWidth, lines);
	}
	if (lines.empty())
		return;
	const int visible = MIN<int>(10, lines.size());
	const int limit = lines.size() - visible;
	const int height = heading + visible * lineHeight + 4 + 2;
	const int left = (kWidth - width) / 2;
	const int top = (kHeight - height) / 2;
	const Common::Rect bounds(left, top, left + width, top + height);
	const Common::Rect close(bounds.right - 13, top + 3, bounds.right - 2, top + 14);
	const Common::Rect up(bounds.right - 16, top + heading + 2, bounds.right - 3, top + heading + 15);
	const Common::Rect down(bounds.right - 16, bounds.bottom - 16, bounds.right - 3, bounds.bottom - 3);
	const Common::Rect track = limit ? Common::Rect(up.left, up.bottom, up.right, down.top) : Common::Rect();
	const byte ink = palette.findBestColor(originalColors[12], originalColors[13], originalColors[14]);
	const byte titleInk = palette.findBestColor(originalColors[27], originalColors[28], originalColors[29]);
	const int trackLength = MAX(0, track.height() - assets[13].h);
	int first = 0;
	Common::Point pointer = _eventMan->getMousePos();
	const auto draw = [&]() {
		frame.copyFrom(backdrop);
		for (int y = top; y < bounds.bottom; y += tile) {
			const int row = y == top ? 0 : y + tile >= bounds.bottom ? 2 : 1;
			for (int x = left; x < bounds.right; x += tile) {
				const int column = x == left ? 0 : x + tile >= bounds.right ? 2 : 1;
				frame.transBlitFrom(assets[3 * row + column],
				                    Common::Point(MIN(x, bounds.right - tile), MIN(y, bounds.bottom - tile)), 255);
			}
		}
		font.drawString(frame.surfacePtr(), Common::U32String(title, Common::kWindows1252), left + padding, top + 2,
		                width - 2 * padding - close.width() - 3, titleInk);
		frame.transBlitFrom(assets[close.contains(pointer) ? 16 : 15], Common::Point(close.left, close.top), 255);
		if (limit) {
			for (int y = track.top; y < track.bottom; y += assets[14].h)
				frame.transBlitFrom(assets[14], Common::Point(track.left, MIN(y, track.bottom - assets[14].h)), 255);
			const int thumb = track.top + first * trackLength / limit;
			frame.transBlitFrom(assets[13], Common::Point(track.left, thumb), 255);
			frame.transBlitFrom(assets[up.contains(pointer) ? 11 : 9], Common::Point(up.left, up.top), 255);
			frame.transBlitFrom(assets[down.contains(pointer) ? 12 : 10], Common::Point(down.left, down.top), 255);
		}
		for (int i = 0; i < visible; ++i)
			font.drawString(frame.surfacePtr(), lines[first + i], left + padding, top + heading + 2 + i * lineHeight,
			                textWidth, ink);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	_system->getPaletteManager()->setPalette(palette);
	draw();
	if (title.empty())
		debug(1, "Black Dahlia: opened the original DBMENU notice %u", textId);
	else
		debug(1, "Black Dahlia: opened original contextual help %u (%u lines)", textId, lines.size());
	bool closed = false, dragging = false;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			int scroll = 0;
			switch (event.type) {
			case Common::EVENT_MOUSEMOVE:
				pointer = event.mouse;
				if (close.contains(pointer) || (limit && (up.contains(pointer) || down.contains(pointer) || track.contains(pointer))))
					mouse.select(9);
				else
					mouse.showDefault();
				if (dragging && trackLength)
					first = CLIP((pointer.y - track.top - assets[13].h / 2) * limit / trackLength, 0, limit);
				draw();
				break;
			case Common::EVENT_LBUTTONDOWN:
				dragging = limit && track.contains(event.mouse);
				if (dragging && trackLength) {
					first = CLIP((event.mouse.y - track.top - assets[13].h / 2) * limit / trackLength, 0, limit);
					draw();
				}
				break;
			case Common::EVENT_LBUTTONUP:
				if (!dragging) {
					closed = close.contains(event.mouse);
					scroll = up.contains(event.mouse) ? -1 : down.contains(event.mouse) ? 1 : 0;
				}
				dragging = false;
				break;
			case Common::EVENT_FOCUS_LOST:
				dragging = false;
				break;
			case Common::EVENT_RBUTTONUP:
				closed = true;
				break;
			case Common::EVENT_WHEELDOWN:
			case Common::EVENT_WHEELUP:
				scroll = event.type == Common::EVENT_WHEELUP ? -1 : 1;
				break;
			case Common::EVENT_KEYDOWN:
				closed = event.kbd.keycode == Common::KEYCODE_ESCAPE;
				scroll = event.kbd.keycode == Common::KEYCODE_UP ? -1 :
				         event.kbd.keycode == Common::KEYCODE_DOWN ? 1 :
				         event.kbd.keycode == Common::KEYCODE_PAGEUP ? -visible :
				         event.kbd.keycode == Common::KEYCODE_PAGEDOWN ? visible : 0;
				break;
			default:
				break;
			}
			const int next = CLIP(first + scroll, 0, limit);
			if (next != first) {
				first = next;
				draw();
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_system->getPaletteManager()->setPalette(sceneColors, 0, 256);
	_system->copyRectToScreen(background.getPixels(), background.pitch, 0, 0, background.w, background.h);
	_system->updateScreen();
}

bool BlackDahliaEngine::showWorldMap(Common::FSDirectory &data, const Common::String &current,
                                    Common::String &selected, const Common::Point *testClick, Common::String *entry) {
	// The detected Windows edition stores map records at 0x496718, 372 bytes each.
	struct Location { const char *name; int x, y; uint16 flag; };
	static const Location firstMap[] = {
		{"c01a", 180, 204, 20}, {"c02a", 356, 216, 21}, {"c03a", 0, 195, 22},
		{"c05a", 380, 92, 23}, {"c06a", 178, 66, 24}
	};
	static const Location firstPhotos[] = {
		{"c03a1", 0, 193, 22}, {"c05a1", 378, 91, 23}, {"c06a1", 178, 65, 24}
	};
	static const Location secondMap[] = {
		{"c02b", 356, 218, 25}, {"c03b", 0, 195, 26}, {"c06b", 179, 66, 27},
		{"c07b", 381, 93, 28}, {"c08b", 0, 52, 29}, {"c09b", 181, 210, 30}
	};
	static const Location secondPhotos[] = {{"c07b1", 378, 91, 28}, {"c08b1", 0, 51, 29}};
	static const Location thirdMap[] = {
		{"c12a", 11, 89, 31}, {"c13a", 271, 169, 32}, {"c15a", 175, 253, 33},
		{"c16a", 5, 214, 34}, {"c17a", 149, 107, 35}, {"c26a", 415, 225, 38}
	};
	static const Location thirdPhotos[] = {{"c15a1", 175, 253, 33}, {"c17a1", 148, 108, 35}, {"c26a1", 416, 226, 38}};
	static const Location fourthMap[] = {
		{"c12b", 11, 89, 39}, {"c15b", 175, 253, 40}, {"c16b", 5, 214, 41}, {"c21b", 149, 107, 42},
		{"c22b", 319, 50, 43}, {"c24b", 415, 225, 44}, {"c26b", 271, 168, 45}
	};
	static const Location fourthPhotos[] = {
		{"c15b1", 175, 253, 40}, {"c21b1", 148, 108, 42}, {"c22b1", 318, 49, 43}, {"c24b1", 416, 225, 44}
	};
	static const Location fifthMap[] = {
		{"c29a", 0, 101, 49}, {"c30a", 221, 107, 50}, {"c31a", 299, 12, 51},
		{"c32a", 20, 233, 52}, {"c33a", 108, 28, 53}, {"c34a", 394, 242, 54}, {"c40", 139, 226, 55}
	};
	static const Location fifthPhotos[] = {
		{"c31a1", 299, 12, 51}, {"c33a1", 108, 28, 53}, {"c34a1", 394, 242, 54}, {"c40a1", 139, 226, 55}
	};
	static const Location sixthMap[] = {
		{"c30b", 221, 107, 56}, {"c32b", 20, 233, 57}, {"c34b", 394, 242, 58}, {"c40", 139, 226, 59}
	};
	static const Location trainMap[] = {
		{"t01", 45, 86, 77}, {"t02", 376, 274, 78}, {"t03", 192, 273, 79},
		{"t04a", 190, 88, 80}, {"t04b", 338, 86, 81}, {"t04c", 45, 177, 82},
		{"t04d", 190, 178, 83}, {"t04e", 338, 176, 84}, {"t04f", 40, 274, 85}
	};
	static const Location losAngelesMap[] = {
		{"l01", 230, 230, 60}, {"l02", 9, 249, 61}, {"l03", 258, 0, 62}, {"l04", 418, 19, 63},
		{"l05", 383, 174, 64}, {"l06", 33, 63, 65}, {"l07", 209, 152, 66}
	};
	static const Location losAngelesPhotos[] = {
		{"l03a", 258, 0, 62}, {"l04a", 418, 19, 63}, {"l05a", 383, 174, 64}, {"l07a", 209, 152, 66}
	};
	static const Location secondLosAngelesMap[] = {
		{"l08", 189, 223, 67}, {"l09", 84, 55, 68}, {"l14", 419, 145, 72}, {"l15", 310, 199, 73},
		{"l16", 264, 44, 74}, {"l17", 9, 235, 75}, {"l18", 414, 17, 76}
	};
	static const Location secondLosAngelesPhotos[] = {
		{"l15a", 310, 199, 73}, {"l16a", 264, 44, 74}, {"l17a", 9, 235, 75}, {"l18a", 414, 17, 76}
	};
	struct MapLayout {
		const char *image;
		const char *animation;
		const char *lightTable;
		Common::Point animationOrigin;
		const Location *locations;
		uint locationCount;
		const Location *photos;
		uint photoCount;
	};
	static const MapLayout layouts[] = {
		{"WMAP1A.PCX", "WMAP1.SMK", "WMAP1.LTB", {0, 0}, firstMap, ARRAYSIZE(firstMap), firstPhotos, ARRAYSIZE(firstPhotos)},
		{"WMAP1B.PCX", "WMAP1.SMK", "WMAP1.LTB", {0, 0}, secondMap, ARRAYSIZE(secondMap), secondPhotos, ARRAYSIZE(secondPhotos)},
		{"WMAP2A.PCX", "WMAP2.SMK", "WMAP2.LTB", {0, 0}, thirdMap, ARRAYSIZE(thirdMap), thirdPhotos, ARRAYSIZE(thirdPhotos)},
		{"WMAP2B.PCX", "WMAP2.SMK", "WMAP2.LTB", {0, 0}, fourthMap, ARRAYSIZE(fourthMap), fourthPhotos, ARRAYSIZE(fourthPhotos)},
		{"WMAP3A.PCX", "WMAP3.SMK", nullptr, {460, 0}, fifthMap, ARRAYSIZE(fifthMap), fifthPhotos, ARRAYSIZE(fifthPhotos)},
		{"WMAP3B.PCX", "WMAP3.SMK", nullptr, {460, 0}, sixthMap, ARRAYSIZE(sixthMap), nullptr, 0},
		{"WMAP5A.PCX", nullptr, nullptr, {}, trainMap, ARRAYSIZE(trainMap), nullptr, 0},
		{"WMAP5B.PCX", "WMAP5B.SMK", nullptr, {0, 235}, losAngelesMap, ARRAYSIZE(losAngelesMap), losAngelesPhotos, ARRAYSIZE(losAngelesPhotos)},
		{"WMAP6A.PCX", "WMAP6A.SMK", nullptr, {0, 152}, secondLosAngelesMap, ARRAYSIZE(secondLosAngelesMap),
		 secondLosAngelesPhotos, ARRAYSIZE(secondLosAngelesPhotos)}
	};
	// DISKGEOG leaves the shared tower in the caller's chapter.
	const int geography = current.equalsIgnoreCase("c40") ?
	                      (_flags.getValOrDefault(6) ? 606 : 505) : readScriptGeography(data, current);
	const auto finishTransfer = [&]() {
		if (selected.empty())
			return true;

		// Command 100 runs the current disc's WMAP script before the destination starts.
		const Common::Path path(Common::String::format("BDAHLIA/SCRIPT/WMAP%d.AEX", geography / 100));
		AgesScript script;
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		if (!loadAgesScript(data, path, script) || !script.executeEntry({}, current, flags, scenes, result) ||
		    result.view || !result.script.empty() || result.actions.empty() ||
		    result.actions.back().kind != AgesEntryAction::kReturnToCaller) {
			warning("Black Dahlia: unsupported world map transfer script '%s'", path.toString().c_str());
			return false;
		}
		for (uint i = 0; i + 1 < result.actions.size(); ++i) {
			// WMAP6 dismisses the original contextual help before leaving.
			if (result.actions[i].kind != AgesEntryAction::kSetHelp || result.actions[i].first != 0)
				return false;
		}
		_flags = Common::move(flags);
		_sceneFlags = Common::move(scenes);
		if (result.actions.size() > 1)
			_helpText = kDefaultHelpText;
		return true;
	};

	selected.clear();
	if (entry)
		entry->clear();
	if (_flags.getValOrDefault(256) || _flags.getValOrDefault(257)) {
		selected = _flags.getValOrDefault(256) ? "c30a.aex" : "c30b.aex";
		if (entry)
			*entry = "exit_dreams";
		return finishTransfer();
	}

	const int mapNumber = geography % 100;
	if (mapNumber < 1 || mapNumber > int(ARRAYSIZE(layouts)))
		return false;
	const auto &layout = layouts[mapNumber - 1];
	const auto *locations = layout.locations;
	const auto *photos = layout.photos;
	const uint locationCount = layout.locationCount;
	const uint photoCount = layout.photoCount;
	const Common::Path folder("BDAHLIA/INTERFAC/WMAP");
	Image::PCXDecoder image;
	if (!loadSceneImage(data, folder.appendComponent(layout.image), image) ||
	    image.getSurface()->w != (layout.locations == trainMap ? 500 : 600) || image.getSurface()->h > kHeight - 15)
		return false;
	Graphics::ManagedSurface background;
	background.copyFrom(*image.getSurface());
	Common::Array<byte> lightMap;
	Video::SmackerDecoder lighting;
	if (layout.animation && !openSmacker(data, folder.appendComponent(layout.animation), lighting))
		return false;
	if (layout.lightTable) {
		Common::File file;
		lightMap.resize(32 * 256);
		if (!file.open(folder.appendComponent(layout.lightTable), data) ||
		    file.size() != lightMap.size() || file.read(lightMap.data(), lightMap.size()) != lightMap.size() ||
		    lighting.getWidth() != 300 || lighting.getHeight() != 224)
			return false;
	}
	const Graphics::Surface *illumination = nullptr;
	Common::Array<Graphics::ManagedSurface> highlights;
	highlights.resize(locationCount);
	const auto compose = [](Graphics::ManagedSurface &target, const Graphics::Surface &source, int x, int y) {
		for (int row = 0; row < source.h && y + row < target.h; ++row) {
			const auto *pixels = static_cast<const byte *>(source.getBasePtr(0, row));
			auto *destination = static_cast<byte *>(target.getBasePtr(0, y + row));
			for (int column = 0; column < source.w && x + column < target.w; ++column) {
				if (pixels[column] != 255)
					destination[x + column] = pixels[column];
			}
		}
	};
	for (uint i = 0; i < locationCount; ++i) {
		Common::File file;
		if (!file.open(folder.appendComponent(Common::String(locations[i].name) + ".bbm"), data) ||
		    !loadPaddedPbm(file, highlights[i]))
			return false;
	}
	for (uint i = 0; i < photoCount; ++i) {
		if (!_flags.getValOrDefault(photos[i].flag))
			continue;
		Common::File alternate;
		Graphics::ManagedSurface photo;
		if (!alternate.open(folder.appendComponent(Common::String(photos[i].name) + ".bbm"), data) ||
		    !loadPaddedPbm(alternate, photo))
			return false;
		compose(background, *photo.surfacePtr(), photos[i].x, photos[i].y);
	}
	const Common::Point origin((kWidth - background.w) / 2, 15);
	const auto hit = [&](const Common::Point &position) {
		for (int i = int(locationCount) - 1; i >= 0; --i) {
			const Common::Rect bounds(locations[i].x, locations[i].y,
			                          locations[i].x + highlights[i].w, locations[i].y + highlights[i].h);
			if (_flags.getValOrDefault(locations[i].flag) && bounds.contains(position.x - origin.x, position.y - origin.y))
				return i;
		}
		return -1;
	};
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	int previous = -2;
	const auto paint = [&](int hover, bool force) {
		if (hover == previous && !force)
			return true;
		Graphics::ManagedSurface frame;
		frame.copyFrom(background);
		if (hover >= 0) {
			compose(frame, *highlights[hover].surfacePtr(), locations[hover].x, locations[hover].y);
			mouse.select(9);
		} else
			mouse.showDefault();
		if (illumination && lightMap.empty())
			compose(frame, *illumination, layout.animationOrigin.x, layout.animationOrigin.y);
		else if (illumination) {
			for (int y = 0; y < frame.h; ++y) {
				auto *pixels = static_cast<byte *>(frame.getBasePtr(0, y));
				for (int x = 0; x < frame.w; ++x) {
					const byte level = y < illumination->h * 2 ?
					                   *static_cast<const byte *>(illumination->getBasePtr(x / 2, y / 2)) : 31;
					if (level != 255) {
						if (level >= 32)
							return false;
						pixels[x] = lightMap[level * 256 + pixels[x]];
					}
				}
			}
		}
		_system->getPaletteManager()->setPalette(image.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
		_system->updateScreen();
		previous = hover;
		return true;
	};
	const auto choose = [&](const Common::Point &position) {
		const int index = hit(position);
		if (index < 0)
			return false;
		if (!current.equalsIgnoreCase(locations[index].name))
			selected = Common::String(locations[index].name) + ".aex";
		return true;
	};
	if (testClick) {
		if (!layout.animation) {
			if (!paint(hit(*testClick), true))
				return false;
			choose(*testClick);
			return finishTransfer();
		}
		uint frames = 0;
		bool changed = false;
		Graphics::ManagedSurface previousMask;
		while (!lighting.endOfVideo()) {
			illumination = lighting.decodeNextFrame();
			if (!illumination || !paint(hit(*testClick), true))
				return false;
			if (!previousMask.empty()) {
				for (int y = 0; y < illumination->h; ++y)
					changed |= memcmp(previousMask.getBasePtr(0, y), illumination->getBasePtr(0, y), illumination->w) != 0;
			}
			previousMask.copyFrom(*illumination);
			++frames;
		}
		if (frames < 30 || !changed)
			return false;
		debug(1, "Black Dahlia: verified %u world map animation frames from %s", frames, layout.animation);
		choose(*testClick);
		return finishTransfer();
	}
	// The CD3 maps play their small overlay at the rate in the map record.
	const Common::Rational rate = !layout.animation || layout.lightTable ?
	                              Common::Rational(1) : Common::Rational(10) / lighting.getFrameRate();
	debug(1, "Black Dahlia: opened world map %s", layout.image);
	if (layout.animation)
		lighting.setRate(rate);
	while (!shouldQuit()) {
		updateSceneMusic();
		if (layout.animation && lighting.endOfVideo()) {
			lighting.stop();
			if (!lighting.rewind())
				return false;
			lighting.setRate(rate);
		}
		bool lightDirty = false;
		if (layout.animation && lighting.needsUpdate()) {
			illumination = lighting.decodeNextFrame();
			if (!illumination)
				return false;
			lightDirty = true;
		}
		if (!paint(hit(_eventMan->getMousePos()), lightDirty))
			return false;
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_LBUTTONUP && choose(event.mouse))
				return finishTransfer();
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return true;
		}
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::verifyWorldMap(Common::FSDirectory &data) {
	AgesFlags saved = _flags;
	AgesSceneFlags savedScenes = _sceneFlags;
	_flags.clear();
	_flags[20] = _flags[21] = _flags[101] = true;
	_sceneFlags.clear();
	_sceneFlags["bdintro"] = _sceneFlags["bs101a"] = _sceneFlags["cin100a1"] = _sceneFlags["cin100a2"] = true;
	const auto check = [&]() {
		AgesScript sullivanScript;
		if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C01A.AEX"), sullivanScript))
			return false;
		bool availability = false;
		for (const auto &view : sullivanScript.blocks) {
			if (view.kind != 3 || view.name != "N1")
				continue;
			AgesFlags flags = _flags;
			AgesSceneFlags scenes;
			AgesEntryResult available, exhausted;
			if (!sullivanScript.executeViewInit(view, "c02a", flags, scenes, available) || !available.actions.empty())
				return false;
			for (const char *name : {"bs101ia", "bs101c1a", "bs101c1b", "bs101ic2", "dw106ib", "bs101id"})
				scenes[name] = true;
			if (!sullivanScript.executeViewInit(view, "c02a", flags, scenes, exhausted) || exhausted.actions.size() != 1 ||
			    exhausted.actions[0].kind != AgesEntryAction::kSetInteraction || exhausted.actions[0].first != 2 ||
			    exhausted.actions[0].second != 0)
				return false;
			availability = true;
		}
		if (!availability)
			return false;
		AgesScript office;
		if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), office))
			return false;
		bool handler = false;
		for (const auto &block : office.blocks) {
			if (block.name != "C02N1")
				continue;
			for (uint i = 0; i < block.events.size(); ++i) {
				AgesFlags flags = _flags;
				AgesSceneFlags scenes;
				AgesEntryResult result;
				if (office.executeViewEvent(block, i, flags, scenes, result) && result.actions.size() == 3 &&
				    result.actions[0].kind == AgesEntryAction::kOpenWorldMap &&
				    result.actions[1].kind == AgesEntryAction::kRestorePalette)
					handler = true;
			}
		}
		Common::String selected;
		const Common::Point disabled(100, 300), sullivan(300, 320), ownOffice(500, 350), outside(639, 479);
		if (!handler || !showWorldMap(data, "c02a", selected, &disabled) || !selected.empty() ||
		    !showWorldMap(data, "c02a", selected, &outside) || !selected.empty() ||
		    !showWorldMap(data, "c02a", selected, &ownOffice) || !selected.empty() ||
		    !showWorldMap(data, "c02a", selected, &sullivan) || !selected.equalsIgnoreCase("c01a.aex"))
			return false;
		AgesPanorama target;
		Common::Array<Audio::SoundHandle> samples;
		AgesPanorama source{Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), Common::Path("P1A/C02S1.PCX")};
		for (const auto &view : office.blocks) {
			if (view.kind == 3 && view.name == "C02N1")
				source.blockOffset = view.offset;
		}
		source.horizontalOffset = 1000 - kWidth / 2;
		Common::Event event;
		event.mouse = Common::Point(320, 240);
		event.type = Common::EVENT_LBUTTONDOWN;
		_eventMan->pushEvent(event);
		event.type = Common::EVENT_LBUTTONUP;
		_eventMan->pushEvent(event);
		event.mouse = sullivan;
		_eventMan->pushEvent(event);
		Common::Array<AgesPanorama> history;
		const bool transferred = previewView(data, 0, &source, history, target);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!transferred || !target.script.baseName().equalsIgnoreCase("c01a.aex") ||
		    !target.media.baseName().equalsIgnoreCase("c01s1.smk") || target.horizontalOffset != 1300 - kWidth / 2)
			return false;
		if (!previewScene(data, 1, &target))
			return false;
		const auto *view = findView(sullivanScript, &target, target.media);
		ViewInteractionState state;
		bool display = true;
		if (!view || !enterOfficeView(data, Common::Path("P1A"), sullivanScript, *view, state, display) ||
		    !showWorldMap(data, "c01a", selected, &ownOffice) || !selected.equalsIgnoreCase("c02a.aex") ||
		    !runScriptChain(data, selected, {}, "c01a", Common::Path("P1A"), _flags, _sceneFlags, target, samples) ||
		    !target.script.baseName().equalsIgnoreCase("c02a.aex") || !target.media.baseName().equalsIgnoreCase("c02s1.pcx"))
			return false;
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		samples.clear();
		// The report sets flag 22. Use the same map selection and entry path as gameplay.
		_flags[22] = true;
		if (!showWorldMap(data, "c02a", selected, &disabled) || !selected.equalsIgnoreCase("c03a.aex"))
			return false;
		const bool visited = runScriptChain(data, selected, {}, "c02a", Common::Path("P1A"), _flags, _sceneFlags, target, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!visited || !target.media.baseName().equalsIgnoreCase("c03s1.smk") || target.blockOffset != 0x194e ||
		    target.horizontalOffset != 1255 - kWidth / 2 || !_sceneFlags.getValOrDefault("pm103a") ||
		    !previewScene(data, 1, &target))
			return false;

		AgesScript third;
		if (!loadAgesScript(data, target.script, third))
			return false;
		const auto *thirdView = findView(third, &target, target.media);
		ViewInteractionState thirdState;
		if (!thirdView || !enterOfficeView(data, Common::Path("P1A"), third, *thirdView, thirdState, display))
			return false;
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult returning;
		AgesCall menu;
		if (!third.executeEntry({}, "c02a", flags, scenes, returning) ||
		    Common::find_if(returning.actions.begin(), returning.actions.end(), [](const AgesEntryAction &action) {
			    return action.kind == AgesEntryAction::kPlayMovie && action.media.equalsIgnoreCase("w103a.tsh");
		    }) == returning.actions.end() ||
		    !third.executeViewEvent(*thirdView, 2, flags, scenes, returning, &menu) || menu.kind != AgesCall::kMenu)
			return false;
		debug(1, "Black Dahlia: verified unlocked C03A map destination, its arrival and return branch");
		_flags[23] = true;
		const Common::Point finster(470, 160);
		samples.clear();
		if (!showWorldMap(data, "c03a", selected, &finster) || !selected.equalsIgnoreCase("c05a.aex"))
			return false;
		const bool entered = runScriptChain(data, selected, {}, "c03a", Common::Path("P1A"), _flags, _sceneFlags, target, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!entered || target.blockOffset != 0x18f4 || !target.media.baseName().equalsIgnoreCase("c05s1.smk") ||
		    !_sceneFlags.getValOrDefault("cin104a") || !_mixer->isSoundHandleActive(_sceneAmbient) ||
		    _mixer->getChannelVolume(_sceneAmbient) != Audio::Mixer::kMaxChannelVolume / 2 ||
		    !previewScene(data, 1, &target))
			return false;
		AgesScript fifth;
		if (!loadAgesScript(data, target.script, fifth))
			return false;
		flags = _flags;
		scenes = _sceneFlags;
		AgesEntryResult revisit;
		if (!fifth.executeEntry({}, "c03a", flags, scenes, revisit) ||
		    Common::find_if(revisit.actions.begin(), revisit.actions.end(), [](const AgesEntryAction &action) {
			    return action.kind == AgesEntryAction::kPlayMovie && action.media.equalsIgnoreCase("cin104a.tsh");
		    }) != revisit.actions.end())
			return false;
		const auto *fifthView = findView(fifth, &target, target.media);
		ViewInteractionState fifthState;
		fifthState.enabled[3] = true;
		if (!fifthView || !enterOfficeView(data, Common::Path("P1A"), fifth, *fifthView, fifthState, display) ||
		    !runViewCalls(data, Common::Path("P1A"), fifth, *fifthView, 3, fifthState, {0x195e, 0x19b2}) ||
		    !_flags.getValOrDefault(24) || !_sceneFlags.getValOrDefault("hf105ib2"))
			return false;
		const Common::Point unlocked(260, 140);
		if (!showWorldMap(data, "c05a", selected, &unlocked) || !selected.equalsIgnoreCase("c06a.aex"))
			return false;
		debug(1, "Black Dahlia: verified C05A nested dialogue and the unlocked C06A map selection");
		debug(1, "Black Dahlia: verified C05A map arrival, looping ambient volume and once-only scene");
		debug(1, "Black Dahlia: verified first world map, disabled destinations and C02A/C01A round trip");
		return true;
	};
	const bool ok = check();
	_flags = Common::move(saved);
	_sceneFlags = Common::move(savedScenes);
	_mixer->stopHandle(_sceneAmbient);
	_sceneMusic.close();
	_sceneMusicPath = Common::Path();
	return ok;
}

bool BlackDahliaEngine::verifySecondCityMaps(Common::FSDirectory &data) {
	const Common::Point currentPhoto(108, 180);
	const Common::Point thirdDestination(392, 276);
	const Common::Point lockedPhoto(280, 360);
	Common::String selected;
	_flags[31] = true;
	_flags[32] = true;
	_flags[34] = true;
	if (!showWorldMap(data, "c12a", selected, &currentPhoto) || !selected.empty() ||
	    !showWorldMap(data, "c12a", selected, &lockedPhoto) || !selected.empty() ||
	    !showWorldMap(data, "c12a", selected, &thirdDestination) || !selected.equalsIgnoreCase("c13a.aex"))
		return false;
	_flags[39] = true;
	if (!showWorldMap(data, "c12b", selected, &thirdDestination) || !selected.empty())
		return false;
	_flags[45] = true;
	if (!showWorldMap(data, "c12b", selected, &thirdDestination) || !selected.equalsIgnoreCase("c26b.aex"))
		return false;
	debug(1, "Black Dahlia: verified both WMAP2 layouts and their independent AGES flags");
	return true;
}

bool BlackDahliaEngine::verifyThirdCityMaps(Common::FSDirectory &data) {
	const Common::Point police(74, 160);
	const Common::Point museum(80, 277);
	const Common::Point dream(211, 278);
	Common::String selected, entry;
	_flags[50] = true;
	if (!showWorldMap(data, "c30a", selected, &police) || !selected.empty())
		return false;
	_flags[49] = _flags[51] = _flags[52] = _flags[55] = true;
	if (!showWorldMap(data, "c30a", selected, &police) || !selected.equalsIgnoreCase("c29a.aex") ||
	    !showWorldMap(data, "c30a", selected, &dream) || !selected.equalsIgnoreCase("c40.aex"))
		return false;
	if (!showWorldMap(data, "c30b", selected, &museum) || !selected.empty())
		return false;
	_flags[57] = true;
	if (!showWorldMap(data, "c30b", selected, &museum) || !selected.equalsIgnoreCase("c32b.aex"))
		return false;
	_flags[256] = true;
	_helpText = 424;
	if (!showWorldMap(data, "d02a", selected, &museum, &entry) || !selected.equalsIgnoreCase("c30a.aex") ||
	    !entry.equalsIgnoreCase("exit_dreams") || _helpText != 424)
		return false;
	_flags[256] = false;
	_flags[257] = true;
	if (!showWorldMap(data, "d04b", selected, &museum, &entry) || !selected.equalsIgnoreCase("c30b.aex") ||
	    !entry.equalsIgnoreCase("exit_dreams") || _helpText != kDefaultHelpText)
		return false;
	debug(1, "Black Dahlia: verified both CD3 maps and the two scripted dream destinations");
	return true;
}

bool BlackDahliaEngine::verifyC06Walks(Common::FSDirectory &data) {
	const Common::Path section("P1A");
	const Common::Point depot(260, 140);
	_flags[20] = _flags[21] = _flags[24] = true;
	Common::String selected;
	if (!showWorldMap(data, "c05a", selected, &depot) || !selected.equalsIgnoreCase("c06a.aex"))
		return false;
	AgesPanorama arrival;
	Common::Array<Audio::SoundHandle> samples;
	const bool entered = runScriptChain(data, selected, {}, "c05a", section, _flags, _sceneFlags, arrival, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	if (!entered || arrival.blockOffset != 0x1565 || arrival.horizontalOffset != 518 - kWidth / 2 ||
	    !arrival.media.baseName().equalsIgnoreCase("c06s2a.smk") || !previewScene(data, 1, &arrival))
		return false;

	AgesScript script;
	if (!loadAgesScript(data, arrival.script, script))
		return false;
	const auto walk = [&](const AgesPanorama &source, uint16 block, int angle, AgesPanorama &next) {
		const auto *view = findView(script, &source, source.media);
		ViewInteractionState state;
		bool display = true;
		Video::SmackerDecoder video;
		if (!view || !enterOfficeView(data, section, script, *view, state, display) ||
		    !openSmacker(data, source.media, video))
			return false;
		const auto *frame = video.decodeNextFrame();
		if (!frame)
			return false;
		_system->getPaletteManager()->setPalette(video.getPalette(), 0, 256);
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &source, source.script, source.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [block](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == block;
		});
		return link != links.end() && walkScriptView(data, section, script, *view, *link, state, next, frame) &&
		       next.blockOffset == block && next.horizontalOffset == angle - kWidth / 2 && previewScene(data, 1, &next);
	};
	AgesPanorama destination, returned;
	if (!walk(arrival, 0x141c, 10, destination) || !walk(destination, 0x1565, 10, returned) ||
	    !walk(arrival, 0x167d, 12, destination) || !walk(destination, 0x1565, 1790, returned))
		return false;
	debug(1, "Black Dahlia: verified C06A map arrival and both scripted round trips");
	return true;
}

bool BlackDahliaEngine::verifyC06Dialogue(Common::FSDirectory &data) {
	const Common::Path section("P1A");
	AgesScript script;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C06A.AEX"), script))
		return false;
	const AgesPanorama roomPath = {Common::Path(), section.appendComponent("C06S1A.SMK"), 0x141c};
	const AgesPanorama platformPath = {Common::Path(), section.appendComponent("C06S3A.SMK"), 0x167d};
	const auto *room = findView(script, &roomPath, roomPath.media);
	const auto *platform = findView(script, &platformPath, platformPath.media);
	ViewInteractionState roomState, platformState;
	bool display = true;
	if (!room || !platform || !enterOfficeView(data, section, script, *room, roomState, display) ||
	    !supportsViewHotspot(script, *room, 1))
		return false;
	roomState.enabled[1] = true;
	if (!runViewCalls(data, section, script, *room, 1, roomState, {0x1437}) ||
	    !_sceneFlags.getValOrDefault("dw106ia") || !runViewCalls(data, section, script, *room, 1, roomState, {0x1483}) ||
	    !_sceneFlags.getValOrDefault("dw106ib"))
		return false;
	// With both choices exhausted, the same hotspot executes the external clip directly.
	ViewInteractionState revisited;
	if (!enterOfficeView(data, section, script, *room, revisited, display) || !supportsViewHotspot(script, *room, 1) ||
	    !applyViewEvent(data, section, script, *room, 1, revisited) || !_sceneFlags.getValOrDefault("dw106pb"))
		return false;
	debug(1, "Black Dahlia: verified both C06A N1 choices and the direct conversation");

	if (!enterOfficeView(data, section, script, *platform, platformState, display) ||
	    !supportsViewHotspot(script, *platform, 2))
		return false;
	platformState.enabled[2] = true;
	if (!runViewCalls(data, section, script, *platform, 2, platformState, {0x16c9}) ||
	    !_sceneFlags.getValOrDefault("e106ia") || platformState.enabled.getValOrDefault(2) ||
	    runViewCalls(data, section, script, *platform, 2, platformState, {0x16c9}))
		return false;
	debug(1, "Black Dahlia: verified C06A N3 dialogue and exhausted hotspot");
	return true;
}

bool BlackDahliaEngine::verifyTaskList(Common::FSDirectory &data) {
	const auto fail = [](const char *step) {
		warning("Black Dahlia: task list regression failed at %s", step);
		return false;
	};
	AgesScript script;
	const Common::Path section("P1A");
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), script))
		return fail("script load");
	const auto *detail = script.findDetail(0x221a);
	const auto view = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.offset == 0x1bc3;
	});
	if (!detail || view == script.blocks.end())
		return fail("drawer and panorama lookup");
	const auto input = [&](Common::EventType type, const Common::Point &at) {
		Common::Event event;
		event.type = type;
		event.mouse = at;
		_eventMan->pushEvent(event);
	};
	const Common::Point note(280, 240), lifted(280, 192), gun(400, 288);
	const uint drawer = 2;
	ViewInteractionState state;
	Image::PCXDecoder backdrop;
	if (!loadSceneImage(data, section.appendComponent(view->media), backdrop, true))
		return fail("panorama loading");
	state.panorama.copyFrom(*backdrop.getSurface());
	bool display = true;
	if (!enterOfficeView(data, section, script, *view, state, display) || !supportsViewHotspot(script, *view, drawer))
		return fail("hotspot discovery");
	state.enabled[drawer] = true;
	input(Common::EVENT_LBUTTONDOWN, gun);
	input(Common::EVENT_LBUTTONUP, gun);
	input(Common::EVENT_RBUTTONUP, note);
	input(Common::EVENT_RBUTTONUP, note);
	if (!runViewCalls(data, section, script, *view, drawer, state) || _flags.getValOrDefault(100))
		return fail("panorama call and covered revolver");
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult plan;
	AgesCall initial, next;
	if (!script.executeViewEvent(*view, drawer, flags, scenes, plan, &initial) ||
	    initial.kind != AgesCall::kDetail || initial.target != 0x221a || !plan.actions.empty())
		return fail("initial call");
	input(Common::EVENT_LBUTTONDOWN, note);
	input(Common::EVENT_LBUTTONUP, note);
	input(Common::EVENT_RBUTTONUP, note);
	input(Common::EVENT_LBUTTONDOWN, note);
	input(Common::EVENT_MOUSEMOVE, lifted);
	input(Common::EVENT_LBUTTONUP, lifted);
	input(Common::EVENT_LBUTTONDOWN, gun);
	input(Common::EVENT_LBUTTONUP, gun);
	if (_flags.getValOrDefault(100) || !runViewCalls(data, section, script, *view, drawer, state, {}, true) ||
	    !_flags.getValOrDefault(100))
		return fail("drawer selection and task list continuation");
	flags = _flags;
	using Action = AgesEntryAction;
	if (!script.resumeCall(*view, initial, flags, scenes, plan, &next) || next.kind != AgesCall::kDetail ||
	    next.target != 0x224d || plan.actions.size() != 3 || plan.actions[0].kind != Action::kSetSubtitle ||
	    plan.actions[1].kind != Action::kPlayMovie || !plan.actions[1].media.equalsIgnoreCase("JP102B.TSH") ||
	    plan.actions[2].kind != Action::kDrawOverlay || !plan.actions[2].media.equalsIgnoreCase("C02Z11D.PCX") ||
	    !supportsViewHotspot(script, *view, drawer))
		return fail("post-selection continuation");
	input(Common::EVENT_RBUTTONUP, note);
	if (!showScriptDetail(data, section, script, *detail, nullptr) || !_flags.getValOrDefault(100))
		return fail("drawer revisit");
	debug(1, "Black Dahlia: verified the P0 task list and its AGES flag");
	return true;
}

bool BlackDahliaEngine::verifyMugBook(Common::FSDirectory &data) {
	const Common::Path section("P1A");
	AgesScript script;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C03A.AEX"), script))
		return false;
	const auto *view = script.getInitialView("start");
	const uint book = 4;
	ViewInteractionState state;
	bool display = true;
	if (!view || view->offset != 0x194e || view->events.size() <= book || view->events[book].offset != 0x1ad3 ||
	    !enterOfficeView(data, section, script, *view, state, display) || !supportsViewHotspot(script, *view, book)) {
		warning("Black Dahlia: invalid C03A album hotspot");
		return false;
	}
	state.enabled[book] = true;
	if (_flags.getValOrDefault(102) || !runViewCalls(data, section, script, *view, book, state, {}, true) ||
	    !_flags.getValOrDefault(102) || !runViewCalls(data, section, script, *view, book, state, {}, true)) {
		warning("Black Dahlia: C03A album did not complete the first visit and revisit");
		return false;
	}
	return true;
}

bool BlackDahliaEngine::verifyTelephone(Common::FSDirectory &data) {
	AgesScript script;
	const Common::Path section("P1A");
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), script))
		return false;
	const auto *phone = script.findDetail(0x1e9b);
	const auto view = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.offset == 0x1bc3;
	});
	if (!phone || view == script.blocks.end())
		return false;
	const auto event = Common::find_if(view->events.begin(), view->events.end(), [](const AgesEvent &candidate) {
		return candidate.offset == 0x1dec;
	});
	const uint hotspot = event - view->events.begin();
	if (event == view->events.end() || !supportsViewHotspot(script, *view, hotspot)) {
		warning("Black Dahlia: invalid telephone hotspot");
		return false;
	}
	ViewInteractionState state;
	state.enabled[hotspot] = true;
	if (!runViewCalls(data, section, script, *view, hotspot, state, {}, true) ||
	    _sceneFlags.getValOrDefault("jp102ph")) {
		warning("Black Dahlia: telephone did not return from cancellation");
		return false;
	}

	using Action = AgesEntryAction;
	for (uint seed = 0; seed < 2; ++seed) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult plan;
		if (!script.executeSignal(*phone, "bad_call", seed, flags, scenes, plan) ||
		    plan.actions.size() != 2 || plan.actions[0].kind != Action::kPlaySpeech ||
		    !plan.actions[0].media.equalsIgnoreCase(seed ? "JP102PHB.WAV" : "JP102PHA.WAV") ||
		    plan.actions[1].kind != Action::kPlayLoop) {
			warning("Black Dahlia: could not resolve an incorrect telephone response");
			return false;
		}
	}
	if (!showTelephone(data, section, script, *phone, "012345") || _sceneFlags.getValOrDefault("jp102ph") ||
	    !showTelephone(data, section, script, *phone, "267404") || !_sceneFlags.getValOrDefault("jp102ph")) {
		warning("Black Dahlia: telephone did not handle incorrect and correct numbers");
		return false;
	}
	debug(1, "Black Dahlia: verified telephone keypad, both failure branches and the JP102PH story flag");
	return true;
}

bool BlackDahliaEngine::verifySecondChapterEntry(Common::FSDirectory &data) {
	const Common::Path firstDisc("P1A");
	const Common::Path secondDisc = readDiscSection(data, 2);
	if (readScriptGeography(data, "cd1b") != 202 || !secondDisc.equalsIgnoreCase(Common::Path("P1B"))) {
		warning("Black Dahlia: could not resolve section 2 from the original configuration");
		return false;
	}
	_flags[20] = _flags[21] = _flags[22] = _flags[23] = _flags[24] = true;
	_flags[100] = _flags[101] = _flags[102] = _flags[105] = _flags[107] = true;
	_sceneFlags["cin100a2"] = _sceneFlags["jp102ph"] = true;
	AgesScript office;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), office))
		return false;
	{
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult entry;
		if (!office.executeEntry({}, "c01a", flags, scenes, entry) || !entry.view || entry.view->offset != 0x14a1) {
			warning("Black Dahlia: C02A did not select desk_note with the required flags");
			return false;
		}
	}
	for (const uint16 required : {100, 102, 105}) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult entry;
		flags[required] = false;
		if (!office.executeEntry({}, "c01a", flags, scenes, entry) || !entry.view || entry.view->kind != 3)
			return false;
	}

	const Common::Point click(25, 240);
	AgesPanorama arrival;
	Common::Array<Audio::SoundHandle> samples;
	const bool transferred = runScriptChain(data, "c02a.aex", {}, "c01a", firstDisc, _flags, _sceneFlags, arrival, samples, &click);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	if (!transferred || !arrival.script.baseName().equalsIgnoreCase("c09b.aex") ||
	    !arrival.media.equalsIgnoreCase(secondDisc.appendComponent("c09s1.smk")) || arrival.blockOffset != 0x30e1 ||
	    arrival.horizontalOffset != 787 - kWidth / 2 ||
	    !_sceneMusicPath.equalsIgnoreCase(secondDisc.join("MUSIC/BDMUS01.SMK")) ||
	    !_flags.getValOrDefault(1) || _flags.getValOrDefault(24) || !_flags.getValOrDefault(25) ||
	    !_flags.getValOrDefault(26) || !_flags.getValOrDefault(27) || !_flags.getValOrDefault(30) ||
	    !previewScene(data, 19, &arrival)) {
		warning("Black Dahlia: could not verify the transfer from desk_note to C09B");
		return false;
	}
	Common::String selected;
	const Common::Point officePhoto(490, 350), libraryPhoto(260, 325), lockedPhoto(490, 140);
	if (!showWorldMap(data, "c09b", selected, &officePhoto) || !selected.equalsIgnoreCase("c02b.aex") ||
	    !showWorldMap(data, "c09b", selected, &libraryPhoto) || !selected.empty() ||
	    !showWorldMap(data, "c09b", selected, &lockedPhoto) || !selected.empty())
		return false;
	_flags[28] = _flags[29] = true;
	if (!showWorldMap(data, "c09b", selected, &lockedPhoto) || !selected.equalsIgnoreCase("c07b.aex"))
		return false;
	debug(1, "Black Dahlia: verified desk_note, CD1B transfer, C09B arrival and second map");
	return true;
}

bool BlackDahliaEngine::verifyContinuousFirstChapter(Common::FSDirectory &data, bool throughLibrary) {
	const Common::Path disc("P1A");
	Common::Array<Audio::SoundHandle> samples;
	AgesPanorama current;
	const auto fail = [](const char *step) {
		warning("Black Dahlia: continuous CD1 regression failed at %s", step);
		return false;
	};
	if (!playOpening(data, current, samples) || !current.script.baseName().equalsIgnoreCase("C02A.AEX"))
		return fail("opening");

	AgesScript script;
	const AgesBlock *view = nullptr;
	ViewInteractionState state;
	const auto prepare = [&]() {
		if (!loadAgesScript(data, current.script, script))
			return false;
		view = findView(script, &current, current.media);
		state = ViewInteractionState();
		state.brightness = current.brightness;
		Image::PCXDecoder backdrop;
		if (current.media.baseName().hasSuffixIgnoreCase(".pcx")) {
			if (!loadSceneImage(data, current.media, backdrop, true))
				return false;
			state.panorama.copyFrom(*backdrop.getSurface());
		}
		bool display = current.initDisplay;
		return view && enterOfficeView(data, disc, script, *view, state, display);
	};
	const auto walk = [&](const char *media) {
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions,
		                                   &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [media](const PanoramaLink &candidate) {
			return candidate.view.media.baseName().equalsIgnoreCase(media);
		});
		if (link == links.end())
			return false;
		Video::SmackerDecoder movie;
		const Graphics::Surface *frame = state.panorama.empty() ? nullptr : state.panorama.surfacePtr();
		if (!frame) {
			if (!openSmacker(data, current.media, movie) || !(frame = movie.decodeNextFrame()))
				return false;
			_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
		}
		AgesPanorama next;
		if (!walkScriptView(data, disc, script, *view, *link, state, next, frame))
			return false;
		current = Common::move(next);
		return prepare();
	};
	const auto travel = [&](const Common::Point &pos, const char *target, const Common::Point *detail = nullptr) {
		bool available = false;
		for (uint i = 0; i < view->events.size() && !available; ++i) {
			if (view->events[i].kind != 9 || !state.enabled.getValOrDefault(i, true))
				continue;
			AgesFlags flags = _flags;
			AgesSceneFlags scenes = _sceneFlags;
			AgesEntryResult plan;
			available = script.executeViewEvent(*view, i, flags, scenes, plan) &&
			            plan.actions.size() == 3 && plan.actions[0].kind == AgesEntryAction::kOpenWorldMap;
		}
		if (!available)
			return false;
		const auto scriptFile = current.script.baseName();
		const auto previous = scriptFile.substr(0, scriptFile.size() - 4);
		Common::String selected;
		if (!showWorldMap(data, previous, selected, &pos) || !selected.equalsIgnoreCase(target))
			return false;
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		samples.clear();
		return runScriptChain(data, selected, {}, previous, disc, _flags, _sceneFlags, current, samples, detail);
	};
	const auto event = [&](uint index, const Common::Array<uint16> &choices, bool detail = false) {
		if (!state.enabled.getValOrDefault(index, true) || !supportsViewHotspot(script, *view, index))
			return false;
		state.enabled[index] = true;
		return runViewCalls(data, disc, script, *view, index, state, choices, detail, current.script);
	};
	if (!prepare() || !walk("C02S2.PCX") || view->offset != 0x1bc3 || _flags.getValOrDefault(100))
		return fail("walking to the desk");
	const auto drawerInput = [&](Common::EventType type, const Common::Point &pos) {
		Common::Event event;
		event.type = type;
		event.mouse = pos;
		_eventMan->pushEvent(event);
	};
	drawerInput(Common::EVENT_LBUTTONDOWN, {280, 240});
	drawerInput(Common::EVENT_MOUSEMOVE, {280, 192});
	drawerInput(Common::EVENT_LBUTTONUP, {280, 192});
	drawerInput(Common::EVENT_LBUTTONUP, {400, 288});
	if (!event(2, {}, true) || !_flags.getValOrDefault(100))
		return fail("drawer and task list continuation");
	const auto *phone = script.findDetail(0x1e9b);
	if (!phone || _sceneFlags.getValOrDefault("jp102ph") ||
	    !showTelephone(data, disc, script, *phone, "267404") || !_sceneFlags.getValOrDefault("jp102ph") ||
	    !walk("C02S1.PCX"))
		return fail("telephone and office return");

	const Common::Point sullivan(300, 320), merylo(100, 300), finster(470, 160), depot(260, 140), office(500, 350);
	if (!travel(sullivan, "c01a.aex") || !prepare() || !event(2, {0xa45}) ||
	    !_flags.getValOrDefault(22) || !_flags.getValOrDefault(23) ||
	    !_sceneFlags.getValOrDefault("bs101c1a") || !_sceneFlags.getValOrDefault("bs101ic2"))
		return fail("Sullivan and the two documents");
	if (!travel(merylo, "c03a.aex") || !prepare() || !event(2, {0x19b6}) ||
	    !event(4, {}, true) || !_flags.getValOrDefault(102))
		return fail("Merylo and the photo album");
	if (!travel(finster, "c05a.aex") || !prepare() || !event(3, {0x195e, 0x19b2}) ||
	    !_flags.getValOrDefault(24))
		return fail("Finster and the depot destination");
	if (!travel(depot, "c06a.aex") || !prepare() || !walk("C06S1A.SMK") ||
	    !event(1, {0x1437}) || !event(1, {0x1483}) || !_sceneFlags.getValOrDefault("dw106ib") ||
	    !walk("C06S2A.SMK"))
		return fail("depot arrival and conversations");
	if (!travel(sullivan, "c01a.aex") || !prepare() || !event(2, {0xab3}) || !_flags.getValOrDefault(105))
		return fail("return to Sullivan");

	const Common::Point pickUp(25, 240);
	if (!travel(office, "c02a.aex", &pickUp) || !current.script.baseName().equalsIgnoreCase("c09b.aex") ||
	    current.blockOffset != 0x30e1 || !previewScene(data, 19, &current))
		return fail("desk note and CD1B transfer");
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	debug(1, "Black Dahlia: verified continuous opening, drawer, telephone, interviews and CD1B transfer");
	if (!throughLibrary)
		return true;
	_savePanorama = current;
	_saveAvailable = true;
	const auto checkpoint = saveGameState(76, "CD1B");
	_saveAvailable = false;
	return checkpoint.getCode() == Common::kNoError && verifyLibrary(data, &current);
}

bool BlackDahliaEngine::verifyContinuousC19(Common::FSDirectory &data, const AgesPanorama &c13a) {
	if (!c13a.script.baseName().equalsIgnoreCase("c13a.aex") || c13a.blockOffset != 0x1c39 ||
	    !_flags.getValOrDefault(33) || !_flags.getValOrDefault(121) || !_sceneFlags.getValOrDefault("bs213ib1"))
		return false;
	AgesPanorama c18a, c19a, vase;
	if (!verifyC15Transfer(data, false, &c13a) || !verifyC17Phone(data, &c18a) ||
	    !verifyC18Cart(data, &c18a, &c19a) || !verifyC19Vase(data, &c19a, &vase))
		return false;
	debug(1, "Black Dahlia: verified continuous progress from the C15A interview to the C19A vase");
	_savePanorama = vase;
	_saveAvailable = true;
	const auto checkpoint = saveGameState(71, "C19A");
	_saveAvailable = false;
	return checkpoint.getCode() == Common::kNoError;
}

bool BlackDahliaEngine::verifyContinuousSecondCityEnd(Common::FSDirectory &data, const AgesPanorama &c19a) {
	const auto section = readDiscSection(data, 3);
	AgesScript apartment;
	if (section.empty() || !c19a.script.baseName().equalsIgnoreCase("c19a.aex") || c19a.blockOffset != 0x118f ||
	    !_flags.getValOrDefault(111) || !_flags.getValOrDefault(118) ||
	    !loadAgesScript(data, c19a.script, apartment))
		return false;
	bool display = true;
	const auto walk = [&](const AgesScript &script, const AgesPanorama &from, uint16 destination, AgesPanorama &next) {
		const auto *room = findView(script, &from, from.media);
		ViewInteractionState state;
		Image::PCXDecoder backdrop;
		if (!room || !loadSceneImage(data, from.media, backdrop, true) ||
		    !enterOfficeView(data, section, script, *room, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &from, from.script, from.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [destination](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == destination;
		});
		return link != links.end() && walkScriptView(data, section, script, *room, *link, state, next, backdrop.getSurface());
	};
	AgesPanorama hall;
	if (!walk(apartment, c19a, 0x0ebe, hall) || !verifyC19Armoire(data, &hall))
		return false;

	const auto travel = [&](const char *from, const Common::Point &photo, const char *target, AgesPanorama &next) {
		Common::String selected;
		if (!showWorldMap(data, from, selected, &photo) || !selected.equalsIgnoreCase(target))
			return false;
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = runScriptChain(data, selected, {}, from, section, _flags, _sceneFlags, next, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return entered;
	};
	const auto dialogue = [&](const AgesPanorama &current, uint index, const Common::Array<uint16> &choices) {
		AgesScript script;
		if (!loadAgesScript(data, current.script, script))
			return false;
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		if (!room || index >= room->events.size() || !enterOfficeView(data, section, script, *room, state, display))
			return false;
		registerViewHotspot(script, *room, index, state);
		for (auto choice : choices)
			if (!runViewCalls(data, section, script, *room, index, state, {choice}))
				return false;
		return true;
	};
	const Common::Point housePhoto(100, 330), newsPhoto(392, 276), c15Photo(280, 360);
	AgesPanorama outside, bedroom, news, c15a, revisit, next;
	AgesScript house;
	if (!travel("c19a", housePhoto, "c16a.aex", outside) || !loadAgesScript(data, outside.script, house) ||
	    !walk(house, outside, 0x0b90, bedroom))
		return false;
	const auto *lock = house.findDetail(0x0d58);
	if (!lock || inventorySignal(data, 119, lock->name, _flags, _sceneFlags).empty() ||
	    !showDresserLock(data, section, house, *lock, true, 0) || !_flags.getValOrDefault(112)) {
		warning("Black Dahlia: could not recover the tooth from C16A with the key from the strongbox");
		return false;
	}
	if (!travel("c16a", newsPhoto, "c13a.aex", news) || !dialogue(news, 2, {0x1d29, 0x1d51}) ||
	    !_flags.getValOrDefault(38) || !travel("c13a", c15Photo, "c15a.aex", c15a) ||
	    !c15a.script.baseName().equalsIgnoreCase("c15a.aex") || !dialogue(c15a, 1, {0x1651, 0x1687, 0x16af}) ||
	    !travel("c15a", newsPhoto, "c13a.aex", revisit) || !travel("c13a", c15Photo, "c15a.aex", next) ||
	    !next.script.baseName().equalsIgnoreCase("c15b.aex") || next.blockOffset != 0x0d90 ||
	    !_flags.getValOrDefault(3) || !_flags.getValOrDefault(40) || !previewScene(data, 19, &next)) {
		warning("Black Dahlia: could not complete the original invitation and interview route to CD2B");
		return false;
	}
	debug(1, "Black Dahlia: verified continuous progress from the C19A invitation to CD2B");
	_savePanorama = next;
	_saveAvailable = true;
	const auto checkpoint = saveGameState(70, "CD2B");
	_saveAvailable = false;
	return checkpoint.getCode() == Common::kNoError;
}

bool BlackDahliaEngine::verifyContinuousDepot(Common::FSDirectory &data, const AgesPanorama &library) {
	if (!library.script.baseName().equalsIgnoreCase("c09b.aex") || library.blockOffset != 0x30e1 ||
	    !_flags.getValOrDefault(27) || !_flags.getValOrDefault(123) ||
	    !_sceneFlags.getValOrDefault("hs109ic1") || !_sceneFlags.getValOrDefault("hs109ie1"))
		return false;
	AgesPanorama louie;
	if (!verifyDepotPhone(data, true) || !verifyHolyCard(data, true) || !verifyErnieSatchel(data, &louie))
		return false;
	_savePanorama = louie;
	_saveAvailable = true;
	const auto checkpoint = saveGameState(74, "C07N2");
	_saveAvailable = false;
	return checkpoint.getCode() == Common::kNoError;
}

bool BlackDahliaEngine::verifyDepotPhone(Common::FSDirectory &data, bool continuous, bool liveReply) {
	const Common::Path section = readDiscSection(data, 2);
	const Common::Point depotPhoto(250, 115), clubPhoto(490, 140);
	if (!continuous)
		_flags[25] = _flags[27] = _flags[30] = true;
	Common::String selected;
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	if (section.empty() || !showWorldMap(data, "c09b", selected, &clubPhoto) || !selected.empty() ||
	    !showWorldMap(data, "c09b", selected, &depotPhoto) || !selected.equalsIgnoreCase("c06b.aex"))
		return false;
	const bool arrived = runScriptChain(data, selected, {}, "c09b", section, _flags, _sceneFlags, current, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!arrived || current.blockOffset != 0xcb7 || !loadAgesScript(data, current.script, script))
		return false;
	for (const uint16 target : {0x0d55, 0x0ed3, 0x10cc, 0x11a1}) {
		const auto *from = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		Video::SmackerDecoder decoder;
		if (!from || !enterOfficeView(data, section, script, *from, state, display) || !openSmacker(data, current.media, decoder))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &link) {
			return link.view.blockOffset == target;
		});
		const auto *frame = decoder.decodeNextFrame();
		AgesPanorama next;
		if (link == links.end() || !frame || !walkScriptView(data, section, script, *from, *link, state, next, frame))
			return false;
		current = Common::move(next);
	}
	const auto *phone = findView(script, &current, current.media);
	AgesPanorama result;
	if (!phone)
		return false;
	if (!liveReply &&
	    (!visitDepotPhone(data, section, script, *phone, current, result, "267259", "non valido") ||
	     !result.script.empty() || _flags.getValOrDefault(28) || _flags.getValOrDefault(208)))
		return false;
	if (!visitDepotPhone(data, section, script, *phone, current, result, liveReply ? nullptr : "267259",
	                     liveReply ? nullptr : "  LOUIE--Fischterwald ") ||
	    result.blockOffset != 0x10cc || !result.media.baseName().equalsIgnoreCase("c06s5.smk") ||
	    !_flags.getValOrDefault(208) || !_flags.getValOrDefault(28) || !_sceneFlags.getValOrDefault("jp106h") ||
	    !showWorldMap(data, "c06b", selected, &clubPhoto) || !selected.equalsIgnoreCase("c07b.aex")) {
		warning("Black Dahlia: could not verify the depot telephone and the club unlock");
		return false;
	}
	debug(1, "Black Dahlia: verified the original depot route, telephone reply and C07B map unlock");
	return true;
}

bool BlackDahliaEngine::verifyHolyCard(Common::FSDirectory &data, bool continuous) {
	const auto section = readDiscSection(data, 2);
	if (!continuous)
		_flags[25] = _flags[28] = true;
	const Common::Point clubPhoto(490, 140), erniePhoto(70, 92);
	Common::String selected;
	if (section.empty() || !showWorldMap(data, "c06b", selected, &erniePhoto) || !selected.empty() ||
	    !showWorldMap(data, "c06b", selected, &clubPhoto) || !selected.equalsIgnoreCase("c07b.aex"))
		return false;
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	const bool arrived = runScriptChain(data, selected, {}, "c06b", section, _flags, _sceneFlags, current, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	Image::PCXDecoder image;
	if (!arrived || current.blockOffset != 0x16d7 || !loadAgesScript(data, current.script, script) ||
	    !loadSceneImage(data, current.media, image, true))
		return false;
	const auto *view = findView(script, &current, current.media);
	const uint card = 3;
	ViewInteractionState state;
	state.panorama.copyFrom(*image.getSurface());
	bool display = true;
	if (!view || view->events.size() <= card || view->events[card].offset != 0x17bb ||
	    !enterOfficeView(data, section, script, *view, state, display) || !supportsViewHotspot(script, *view, card))
		return false;
	registerViewHotspot(script, *view, card, state);
	if (!state.enabled.getValOrDefault(card) ||
	    !runViewCalls(data, section, script, *view, card, state, {}, true) || !_flags.getValOrDefault(103) ||
	    state.enabled.getValOrDefault(card, true) || _flags.getValOrDefault(29) || !inspectInventoryDocument(data, 103, true) ||
	    !_flags.getValOrDefault(29) || !showWorldMap(data, "c07b", selected, &erniePhoto) ||
	    !selected.equalsIgnoreCase("c08b.aex")) {
		warning("Black Dahlia: could not collect and inspect the holy card to unlock C08B");
		return false;
	}
	debug(1, "Black Dahlia: verified the holy card pickup, both inventory pages and C08B map unlock");
	return true;
}

bool BlackDahliaEngine::verifyErnieSatchel(Common::FSDirectory &data, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 2);
	const Common::Point erniePhoto(70, 92), clubPhoto(490, 140);
	Common::String selected;
	if (!departure)
		_flags[28] = _flags[29] = _flags[123] = true;
	const auto arrive = [&](const char *previous, AgesPanorama &view) {
		Common::Array<Audio::SoundHandle> samples;
		const bool ok = runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, view, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return ok;
	};
	AgesPanorama current;
	if (section.empty() || !showWorldMap(data, "c07b", selected, &erniePhoto) || !selected.equalsIgnoreCase("c08b.aex") ||
	    !arrive("c07b", current) || current.blockOffset != 0x148d)
		return false;
	AgesScript script;
	if (!loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	const uint ernie = 3;
	ViewInteractionState roomState;
	bool display = true;
	if (!room || room->events.size() <= ernie || room->events[ernie].offset != 0x15d8 ||
	    !enterOfficeView(data, section, script, *room, roomState, display))
		return false;
	registerViewHotspot(script, *room, ernie, roomState);
	AgesPanorama examine;
	for (const uint16 choice : {0x14a8, 0x14d4, 0x14fc, 0x151a, 0x155a}) {
		if (!runViewCalls(data, section, script, *room, ernie, roomState, {choice}, false, current.script, &examine)) {
			warning("Black Dahlia: could not complete Ernie's topic at 0x%x", choice);
			return false;
		}
	}
	if (examine.blockOffset != 0x164f || !_sceneFlags.getValOrDefault("ee108ia") ||
	    !_sceneFlags.getValOrDefault("ee108id") || _flags.getValOrDefault(106))
		return false;
	Image::PCXDecoder image;
	if (!loadSceneImage(data, examine.media, image, true))
		return false;
	ViewInteractionState state;
	state.panorama.copyFrom(*image.getSurface());
	const auto *view = findView(script, &examine, examine.media);
	const uint counter = 2;
	if (!view || view->events.size() <= counter || view->events[counter].offset != 0x1705 ||
	    !enterOfficeView(data, section, script, *view, state, display))
		return false;
	registerViewHotspot(script, *view, counter, state);
	if (!runViewCalls(data, section, script, *view, counter, state, {}, true) || !_flags.getValOrDefault(106) ||
	    !showWorldMap(data, "c08b", selected, &clubPhoto) || !selected.equalsIgnoreCase("c07b.aex") ||
	    !arrive("c08b", current) || current.blockOffset != 0x1bd2) {
		warning("Black Dahlia: could not collect the satchel photograph and return to Louie");
		return false;
	}
	debug(1, "Black Dahlia: verified Ernie's dialogue, the original satchel handlers and the return to Louie");
	if (departure) {
		*departure = Common::move(current);
		debug(1, "Black Dahlia: verified continuous progress from Helen through the depot and Ernie to Louie");
	}
	return true;
}

bool BlackDahliaEngine::verifyMeryloComplaint(Common::FSDirectory &data) {
	const Common::Path section("P1A");
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C03A.AEX");
	AgesScript script;
	if (!loadAgesScript(data, scriptPath, script))
		return false;
	const auto *room = script.getInitialView("start");
	ViewInteractionState state;
	bool display = true;
	const uint merylo = 2;
	const uint album = 4;
	if (!room || !enterOfficeView(data, section, script, *room, state, display) ||
	    !supportsViewHotspot(script, *room, merylo) || state.enabled.getValOrDefault(album, true))
		return false;
	state.enabled[merylo] = true;
	if (!runViewCalls(data, section, script, *room, merylo, state, {0x19b6}) ||
	    !_sceneFlags.getValOrDefault("pm103ia") || !state.enabled.getValOrDefault(album))
		return false;
	debug(1, "Black Dahlia: verified mouse selection of Merylo's Finster complaint topic and the album unlock");
	return true;
}

bool BlackDahliaEngine::verifyPhotoIdentification(Common::FSDirectory &data, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 2);
	const Common::Point meryloPhoto(85, 260);
	const char *previous = departure ? "c07b" : "c08b";
	if (!departure)
		_flags[26] = true;
	Common::String selected;
	if (section.empty() || !showWorldMap(data, previous, selected, &meryloPhoto) || !selected.equalsIgnoreCase("c03b.aex"))
		return false;
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	const bool arrived = runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, current, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!arrived || current.blockOffset != 0xc80 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *view = findView(script, &current, current.media);
	const uint merylo = 2;
	bool display = true;
	if (!view || view->events.size() <= merylo || view->events[merylo].offset != 0x0d10)
		return false;
	if (!departure) {
		ViewInteractionState initial;
		if (!enterOfficeView(data, section, script, *view, initial, display) || initial.enabled.getValOrDefault(merylo, true))
			return false;
		_flags[106] = true;
	}
	ViewInteractionState withPhoto;
	if (!enterOfficeView(data, section, script, *view, withPhoto, display) || withPhoto.enabled.contains(merylo) ||
	    !supportsViewHotspot(script, *view, merylo))
		return false;
	registerViewHotspot(script, *view, merylo, withPhoto);
	if (!runViewCalls(data, section, script, *view, merylo, withPhoto, {0x0cd6}) ||
	    !_sceneFlags.getValOrDefault("pm103id") || withPhoto.enabled.getValOrDefault(merylo, true)) {
		warning("Black Dahlia: could not complete the photograph identification with Merylo");
		return false;
	}
	if (departure) {
		*departure = Common::move(current);
		return true;
	}

	AgesScript club;
	const AgesPanorama clubView{Common::Path("BDAHLIA/SCRIPT/C07B.AEX"), section.appendComponent("C07S1B.SMK"), 0x1bd2};
	if (!loadAgesScript(data, clubView.script, club))
		return false;
	const auto *louie = findView(club, &clubView, clubView.media);
	AgesEntryResult result;
	if (!louie || !club.executeSignal(*louie, "use_inventory", 0, _flags, _sceneFlags, result) ||
	    !result.script.equalsIgnoreCase("c10b.aex") || !_sceneFlags.getValOrDefault("lf107ib"))
		return false;
	debug(1, "Black Dahlia: verified Merylo's identification and the resulting Louie script branch");
	return true;
}

bool BlackDahliaEngine::verifyPhotoHandoff(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 2);
	const AgesPanorama clubView = arrival ? *arrival :
	    AgesPanorama{Common::Path("BDAHLIA/SCRIPT/C07B.AEX"), section.appendComponent("C07S1B.SMK"), 0x1bd2};
	if (arrival && (!clubView.script.baseName().equalsIgnoreCase("c07b.aex") || clubView.blockOffset != 0x1bd2 ||
	                !_flags.getValOrDefault(106) || _sceneFlags.getValOrDefault("pm103id")))
		return false;
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, clubView.script, script))
		return false;
	const auto *louie = findView(script, &clubView, clubView.media);
	ViewInteractionState state;
	AgesPanorama next;
	if (!arrival)
		_flags[106] = true;
	if (!louie || !runViewCalls(data, section, script, *louie, 0, state, {}, false, clubView.script, &next, 106) ||
	    !_sceneFlags.getValOrDefault("lf107pa") || _flags.getValOrDefault(166) || !next.script.empty()) {
		warning("Black Dahlia: Louie's refusal did not leave the photograph available for retry");
		return false;
	}
	if (arrival) {
		AgesPanorama identified, returned;
		Common::String selected;
		const Common::Point clubPhoto(490, 140);
		Common::Array<Audio::SoundHandle> samples;
		const bool returnedToLouie = verifyPhotoIdentification(data, &identified) &&
		    identified.script.baseName().equalsIgnoreCase("c03b.aex") &&
		    showWorldMap(data, "c03b", selected, &clubPhoto) && selected.equalsIgnoreCase("c07b.aex") &&
		    runScriptChain(data, selected, {}, "c03b", section, _flags, _sceneFlags, returned, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!returnedToLouie || returned.blockOffset != clubView.blockOffset)
			return false;
	} else {
		_sceneFlags["pm103id"] = true;
	}
	if (!runViewCalls(data, section, script, *louie, 0, state, {}, false, clubView.script, &next, 106) ||
	    !_sceneFlags.getValOrDefault("lf107ib") || !_flags.getValOrDefault(166) ||
	    !next.script.baseName().equalsIgnoreCase("c10b.aex") || next.blockOffset != 0x0a0e ||
	    !next.media.equalsIgnoreCase(section.appendComponent("c10s1.smk"))) {
		warning("Black Dahlia: expected C10B/N1 on %s after LF107IB, got %s at 0x%x with %s (scene %d, flag 166 %d)",
		        section.toString().c_str(), next.script.toString().c_str(), next.blockOffset, next.media.toString().c_str(),
		        _sceneFlags.getValOrDefault("lf107ib"), _flags.getValOrDefault(166));
		return false;
	}
	debug(1, "Black Dahlia: verified Louie's refusal and the transfer after showing the identified photograph");
	if (departure)
		*departure = Common::move(next);
	return true;
}




static bool loadPaddedPbm(Common::SeekableReadStream &stream, Graphics::ManagedSurface &sprite,
                          byte *palette, uint16 transparent) {
	if (stream.size() < 12 || stream.readUint32BE() != MKTAG('F', 'O', 'R', 'M') ||
	    stream.readUint32BE() != stream.size() - 8 || stream.readUint32BE() != MKTAG('P', 'B', 'M', ' '))
		return false;
	uint16 width = 0, height = 0;
	bool compressed = false;
	bool paletteLoaded = false;
	while (stream.size() - stream.pos() >= 8) {
		const uint32 type = stream.readUint32BE();
		const uint32 length = stream.readUint32BE();
		const int64 chunk = stream.pos();
		if (int64(length) + (length & 1) > stream.size() - chunk)
			return false;
		if (type == MKTAG('B', 'M', 'H', 'D') && length == 20) {
			width = stream.readUint16BE();
			height = stream.readUint16BE();
			stream.skip(4);
			const byte planes = stream.readByte();
			const byte masking = stream.readByte();
			const byte compression = stream.readByte();
			stream.skip(1);
			if (!width || !height || width > kWidth || height > kHeight ||
			    planes != 8 || masking != 2 || compression > 1 || stream.readUint16BE() != transparent)
				return false;
			compressed = compression != 0;
		} else if (type == MKTAG('C', 'M', 'A', 'P') && palette && length == 256 * 3) {
			paletteLoaded = stream.read(palette, length) == length;
		} else if (type == MKTAG('B', 'O', 'D', 'Y') && width && height) {
			// These PBMs align every row to two bytes, including ByteRun1 images.
			const uint32 stride = (width + 1U) & ~1U;
			Common::ScopedPtr<Common::SeekableReadStream> body(stream.readStream(length));
			Common::Array<byte> pixels;
			pixels.resize(stride * height);
			if (!body)
				return false;
			if (compressed) {
				Common::PackBitsReadStream decoded(*body);
				if (decoded.read(pixels.data(), pixels.size()) != pixels.size())
					return false;
			} else if (length != pixels.size() || body->read(pixels.data(), pixels.size()) != pixels.size()) {
				return false;
			}
			sprite.create(width, height, Graphics::PixelFormat::createFormatCLUT8());
			for (uint y = 0; y < height; ++y)
				memcpy(sprite.getBasePtr(0, y), pixels.data() + stride * y, width);
			return !palette || paletteLoaded;
		}
		if (!stream.seek(chunk + length + (length & 1)))
			return false;
	}
	return false;
}

static void remapInterfaceBitmap(Graphics::ManagedSurface &surface, const byte *rgb,
                                 const Graphics::Palette &palette, int transparent) {
	byte translation[256];
	for (int i = 0; i < 256; ++i)
		translation[i] = i == transparent ? byte(i) : palette.findBestColor(rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]);
	for (int y = 0; y < surface.h; ++y) {
		auto *row = static_cast<byte *>(surface.getBasePtr(0, y));
		for (int x = 0; x < surface.w; ++x)
			row[x] = translation[row[x]];
	}
}


bool BlackDahliaEngine::showTempleCylinders(Common::FSDirectory &data, const Common::Path &section, uint face,
                                            AgesFlags &flags, uint16 resultFlag, bool verifyOnly) {
	static const byte start[] = {1, 20, 30, 40, 1, 2, 3, 4, 1, 2, 3, 4, 1, 2, 3, 4};
	static const byte answer[] = {33, 36, 45, 24, 48, 12, 6, 36, 39, 21, 48, 18, 21, 6, 12, 9};
	static const Common::Point positions[4][4] = {
		{{118, 54}, {118, 142}, {118, 225}, {118, 290}},
		{{95, 51}, {95, 142}, {95, 228}, {95, 292}},
		{{126, 48}, {126, 143}, {126, 234}, {126, 302}},
		{{108, 51}, {108, 152}, {108, 236}, {108, 305}}
	};
	const Common::Point origin(20, 15);
	const auto package = section.join("PUZZLE/P44/PUZZLE.PL");
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(
		openPuzzleMember(data, package, Common::String::format("P44_BG%u.PCX", face)));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 450)
		return false;
	Graphics::ManagedSurface display, masks[4];
	Common::Array<Graphics::ManagedSurface> frames[4];
	for (uint row = 0; row < 4; ++row) {
		Common::ScopedPtr<Common::SeekableReadStream> mask(
			openPuzzleMember(data, package, Common::String::format("P44_T%u%u.BBM", face, row)));
		if (!mask || !loadPaddedPbm(*mask, masks[row]))
			return false;
		Video::SmackerDecoder video;
		auto *stream = openPuzzleMember(data, package, Common::String::format("P44_S%u%u.SMK", face, row));
		if (!stream || !video.loadStream(stream) || video.getFrameCount() != 48)
			return false;
		frames[row].resize(48);
		for (auto &frame : frames[row]) {
			const auto *next = video.decodeNextFrame();
			if (!next || next->format.bytesPerPixel != 1)
				return false;
			frame.copyFrom(*next);
		}
	}
	if (_templeFrames.empty())
		_templeFrames.assign(start, start + ARRAYSIZE(start));
	const auto draw = [&]() {
		display.copyFrom(*background.getSurface());
		for (uint row = 0; row < 4; ++row)
			display.transBlitFrom(frames[row][_templeFrames[4 * face + row] - 1], positions[face][row], 255);
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(display.getPixels(), display.pitch, origin.x, origin.y, display.w, display.h);
		_system->updateScreen();
	};
	const auto hit = [&](const Common::Point &pos) {
		for (uint row = 0; row < 4; ++row) {
			const auto xy = pos - origin - positions[face][row];
			const auto &mask = masks[row];
			if (xy.x >= 0 && xy.y >= 0 && xy.x < mask.w && xy.y < mask.h &&
			    *static_cast<const byte *>(mask.getBasePtr(xy.x, xy.y)) != 255)
				return int(row);
		}
		return -1;
	};
	const auto turn = [&](uint row, int direction) {
		auto &frame = _templeFrames[4 * face + row];
		frame = (frame - 1 + direction + 48) % 48 + 1;
	};
	draw();
	if (verifyOnly) {
		for (uint row = 0; row < 4; ++row) {
			while (_templeFrames[4 * face + row] != answer[4 * face + row])
				turn(row, 1);
		}
		draw();
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		const auto leave = [&](const Common::Point &point) {
			const auto local = point - origin;
			return local.y >= 0 && local.y < 450 && ((local.x >= 0 && local.x < 100) ||
			       (local.x >= 499 && local.x < 599));
		};
		Audio::SoundHandle effects;
		int row = -1, lastX = 0;
		bool closed = false;
		while (!closed && !shouldQuit() && memcmp(_templeFrames.data(), answer, sizeof(answer))) {
			Common::Event event;
			while (!closed && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					closed = true;
				} else if (event.type == Common::EVENT_LBUTTONDOWN) {
					row = hit(event.mouse);
					lastX = event.mouse.x;
				} else if (event.type == Common::EVENT_MOUSEMOVE && row >= 0 && ABS(event.mouse.x - lastX) > 20) {
					const int direction = event.mouse.x > lastX ? 1 : -1;
					turn(row, direction);
					lastX = event.mouse.x;
					if (!_mixer->isSoundHandleActive(effects)) {
						auto *stream = openPuzzleMember(data, package, "P44TURN.WAV");
						auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
						if (wave)
							_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, wave);
					}
					draw();
				} else if (event.type == Common::EVENT_LBUTTONUP || event.type == Common::EVENT_FOCUS_LOST) {
					closed = row < 0 && event.type == Common::EVENT_LBUTTONUP && leave(event.mouse);
					row = -1;
				}
			}
			const auto pos = _eventMan->getMousePos();
			mouse.select(row >= 0 || hit(pos) >= 0 ? 9 : leave(pos) ? 11 : 0);
			mouse.advance(_system->getMillis());
			updateSceneMusic();
			_system->updateScreen();
			_system->delayMillis(10);
		}
		_mixer->stopHandle(effects);
	}
	const bool solved = memcmp(_templeFrames.data(), answer, sizeof(answer)) == 0;
	flags[resultFlag] = solved;
	return !shouldQuit();
}

bool BlackDahliaEngine::showPlanetRings(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                        uint16 resultFlag, bool verifyOnly) {
	const auto folder = section.join("PUZZLE/P38");
	const auto package = folder.appendComponent("PUZZLE.PL");
	Common::File file;
	Common::INIFile config;
	if (!file.open(folder.appendComponent("P38.INI"), data) || !config.loadFromStream(file))
		return false;
	const auto number = [&](const Common::String &sectionName, const Common::String &key, int low, int high, int &value) {
		Common::String text;
		if (!config.getKey(key, sectionName, text))
			return false;
		text.trim();
		char *end;
		const long parsed = strtol(text.c_str(), &end, 10);
		if (end == text.c_str() || *end || parsed < low || parsed > high)
			return false;
		value = parsed;
		return true;
	};

	const uint planetCount = 7;
	int angles[planetCount], base[planetCount], radius[planetCount], displacement[planetCount][planetCount];
	for (uint i = 0; i < planetCount; ++i) {
		const auto angle = Common::String::format("angle%u", i);
		if (!number("base", angle, 0, 360, base[i]) || !number("start", angle, 0, 360, angles[i]) ||
		    !number("radius", Common::String::format("r%u", i), 1, 200, radius[i]))
			return false;
		const auto planet = Common::String::format("planet%u", i);
		for (uint j = 0; j < planetCount; ++j) {
			if (!number(planet, Common::String::format("ring%u", j), -360, 360, displacement[i][j]))
				return false;
		}
	}

	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P38_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 450)
		return false;
	Graphics::ManagedSurface planets[planetCount][8], sun, display;
	const auto sprite = [&](const Common::String &name, Graphics::ManagedSurface &surface) {
		Common::ScopedPtr<Common::SeekableReadStream> member(openPuzzleMember(data, package, name));
		return member && loadPaddedPbm(*member, surface);
	};
	for (uint i = 0; i < planetCount; ++i) {
		for (uint j = 0; j < 8; ++j) {
			if (!sprite(Common::String::format("P38_M%u%u.BBM", i, j), planets[i][j]))
				return false;
		}
	}
	if (!sprite("P38_SUN.BBM", sun))
		return false;

	const Common::Point origin(20, 15), center(296, 218), sunPosition(251, 174);
	const Common::Rect sunBounds(sunPosition.x, sunPosition.y, sunPosition.x + sun.w, sunPosition.y + sun.h);
	const Common::Rect leftExit(0, 0, 90, 450), rightExit(510, 0, 600, 450);
	const double degreesToRadians = 3.14159265358979323846 / 180.0;
	const auto wrap = [](int degrees) { return (degrees % 360 + 360) % 360; };
	const auto orbitPoint = [&](uint planet, int angle) {
		const double radians = angle * degreesToRadians;
		return center + Common::Point(int(cos(radians) * radius[planet]), -int(sin(radians) * radius[planet]));
	};
	const auto frame = [&](uint planet) { return wrap(angles[planet] - base[planet]) / 45; };
	const auto offset = [&](uint planet, const Graphics::ManagedSurface &image) {
		return orbitPoint(planet, angles[planet]) - Common::Point(image.w / 2, image.h / 2);
	};
	const auto opaqueAt = [](const Graphics::ManagedSurface &image, const Common::Point &pos) {
		return pos.x >= 0 && pos.y >= 0 && pos.x < image.w && pos.y < image.h &&
		       *static_cast<const byte *>(image.getBasePtr(pos.x, pos.y)) != 255;
	};
	const auto hit = [&](const Common::Point &local) {
		for (uint i = 0; i < planetCount; ++i) {
			const auto &mask = planets[i][0];
			if (opaqueAt(mask, local - offset(i, mask)))
				return int(i);
		}
		return -1;
	};
	bool unlocked = false;
	const auto draw = [&]() {
		display.copyFrom(*background.getSurface());
		for (uint i = 0; i < planetCount; ++i) {
			const auto &image = planets[i][frame(i)];
			display.transBlitFrom(image, offset(i, planets[i][0]), 255);
		}
		if (unlocked)
			display.transBlitFrom(sun, sunPosition, 255);
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(display.getPixels(), display.pitch, origin.x, origin.y, display.w, display.h);
		_system->updateScreen();
	};
	Audio::SoundHandle effects;
	const auto play = [&](const char *name) {
		_mixer->stopHandle(effects);
		auto *stream = openPuzzleMember(data, package, name);
		auto *sound = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (sound)
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, sound);
	};
	const auto turn = [&](uint planet, const Common::Point &point) {
		const auto delta = point - center;
		if (delta == Common::Point())
			return;
		const int destination = wrap(int(atan2(-delta.y, delta.x) / degreesToRadians + 0.5));
		const int movement = destination - angles[planet];
		if (!movement)
			return;
		bool changedFrame = false;
		for (uint i = 0; i < planetCount; ++i) {
			const int before = frame(i);
			angles[i] = wrap(angles[i] + movement * displacement[planet][i]);
			changedFrame |= before != frame(i);
		}
		if (changedFrame)
			play("P38_TURN.WAV");
		draw();
	};
	const auto pressSun = [&]() {
		for (uint i = 0; i < planetCount; ++i) {
			if (frame(i)) {
				play("P38CENTR.WAV");
				return;
			}
		}
		play("P38LOCK.WAV");
		unlocked = true;
		draw();
	};

	draw();
	if (verifyOnly) {
		pressSun();
		if (unlocked)
			return false;
		// Target the middle of each winning 45-degree band to allow for pixel rounding.
		static const int turns[] = {61, 116, 199, 204, 145, 152, 166};
		for (uint i = 0; i < planetCount; ++i)
			turn(i, orbitPoint(i, wrap(angles[i] + turns[i])));
		pressSun();
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		int dragged = -1;
		bool closed = false;
		while (!closed && !unlocked && !shouldQuit()) {
			Common::Event event;
			while (!closed && !unlocked && _eventMan->pollEvent(event)) {
				const auto local = event.mouse - origin;
				switch (event.type) {
				case Common::EVENT_KEYDOWN:
					closed = event.kbd.keycode == Common::KEYCODE_ESCAPE;
					break;
				case Common::EVENT_LBUTTONDOWN:
					dragged = hit(local);
					if (dragged >= 0)
						play("P38GROAN.WAV");
					break;
				case Common::EVENT_MOUSEMOVE:
					if (dragged >= 0)
						turn(dragged, local);
					break;
				case Common::EVENT_LBUTTONUP:
					if (dragged < 0 && opaqueAt(sun, local - sunPosition))
						pressSun();
					else if (dragged < 0)
						closed = leftExit.contains(local) || rightExit.contains(local);
					dragged = -1;
					break;
				case Common::EVENT_FOCUS_LOST:
					dragged = -1;
					break;
				default:
					break;
				}
			}
			const auto local = _eventMan->getMousePos() - origin;
			mouse.select(dragged >= 0 || hit(local) >= 0 || sunBounds.contains(local) ? 9 :
			             leftExit.contains(local) || rightExit.contains(local) ? 11 : 0);
			mouse.advance(_system->getMillis());
			updateSceneMusic();
			_system->updateScreen();
			_system->delayMillis(10);
		}
	}
	if (unlocked) {
		const uint32 end = _system->getMillis() + 50;
		while (_system->getMillis() < end && !shouldQuit()) {
			updateSceneMusic();
			_system->updateScreen();
			_system->delayMillis(5);
		}
		flags[resultFlag] = true;
		debug(1, "Black Dahlia: aligned all seven P38 planetary rings and opened the vault");
	}
	return (!verifyOnly || unlocked) && !shouldQuit();
}

bool BlackDahliaEngine::showWinslowCrate(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                       uint16 resultFlag, bool verifyOnly) {
	const auto package = section.join("PUZZLE/P59/PUZZLE.PL");
	Image::PCXDecoder pictures[3];
	const char *const pictureNames[] = {"P59_BG.PCX", "P59_BOX.PCX", "P59_BOT.PCX"};
	for (uint i = 0; i < ARRAYSIZE(pictures); ++i) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(data, package, pictureNames[i]));
		if (!file || !loadSceneImage(*file, pictures[i]) ||
		    pictures[i].getSurface()->w != 600 || pictures[i].getSurface()->h != 450) {
			warning("Black Dahlia: could not load P59 picture %s", pictureNames[i]);
			return false;
		}
	}
	Graphics::ManagedSurface frame;
	frame.copyFrom(*pictures[0].getSurface());
	Graphics::ManagedSurface sprites[66], masks[WinslowCrate::kHotspotCount], extra[5];
	const auto loadShapes = [&](Graphics::ManagedSurface *surfaces, uint count, const char *prefix) {
		for (uint i = 0; i < count; ++i) {
			Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(
				data, package, Common::String::format("P59_%s%u.BBM", prefix, i)));
			if (!file || !loadTransparentPbm(*file, surfaces[i])) {
				warning("Black Dahlia: could not load P59 sprite %s%u", prefix, i);
				return false;
			}
		}
		return true;
	};
	if (!loadShapes(sprites, ARRAYSIZE(sprites), "I") || !loadShapes(masks, ARRAYSIZE(masks), "HS") ||
	    !loadShapes(extra, ARRAYSIZE(extra), "EX"))
		return false;
	static const int16 patchOrigins[][2] = {
		{455, 106}, {452, 54}, {452, 54}, {536, 88}, {407, 53}, {440, 54},
		{474, 310}, {479, 106}, {440, 202}, {487, 209}, {532, 86}, {535, 90},
		{469, 239}, {474, 256}, {443, 194}, {466, 211}, {486, 216}, {470, 109},
		{550, 216}, {552, 218}, {472, 294}, {513, 209}, {60, 196}, {58, 191},
		{15, 161}, {18, 163}, {440, 193}, {455, 106}, {451, 52}, {447, 44},
		{536, 89}, {440, 56}, {405, 54}, {474, 310}, {474, 297}, {473, 297},
		{492, 107}, {450, 50}, {551, 215}, {470, 241}, {473, 259}, {444, 196},
		{443, 204}, {441, 204}, {466, 225}, {556, 222}, {552, 219}, {498, 326},
		{488, 200}, {60, 196}, {470, 244}, {18, 167}, {21, 189}, {491, 104},
		{352, 17}, {348, 16}, {490, 107}, {352, 16}, {479, 112}, {83, 241},
		{83, 241}, {466, 211}, {551, 216}, {552, 218}, {65, 196}, {443, 203}
	};
	static_assert(ARRAYSIZE(patchOrigins) == ARRAYSIZE(sprites), "P59 sprite positions");
	const Common::Point origin((kWidth - frame.w) / 2, (kHeight - frame.h) / 2);
	const Common::Rect exteriorExitTop(origin.x, origin.y, origin.x + 270, origin.y + 75);
	const Common::Rect exteriorExitBottom(origin.x, origin.y + 400, origin.x + 600, kHeight);
	const Common::Rect inspectionCenter(origin.x + 100, origin.y, origin.x + 500, origin.y + frame.h);
	WinslowCrate crate;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto bounds = [&](int id) {
		const auto &shape = crate.shape(id);
		const auto &mask = shape.extra ? extra[shape.mask] : masks[shape.mask];
		const auto corner = origin + shape.origin;
		return Common::Rect(corner.x, corner.y, corner.x + mask.w, corner.y + mask.h);
	};
	const auto hit = [&](const Common::Point &pos) {
		for (int i = WinslowCrate::kHotspotCount - 1; i >= 0; --i) {
			if (!crate.enabled(i) || !bounds(i).contains(pos))
				continue;
			const auto &shape = crate.shape(i);
			const auto &mask = shape.extra ? extra[shape.mask] : masks[shape.mask];
			const auto local = pos - origin - shape.origin;
			if (*static_cast<const byte *>(mask.getBasePtr(local.x, local.y)) != 255)
				return i;
		}
		return -1;
	};
	const auto draw = [&]() {
		const auto view = crate.view();
		const auto &surface = view == WinslowCrate::kExterior ? *frame.surfacePtr() : *pictures[view].getSurface();
		_system->getPaletteManager()->setPalette(pictures[view].getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(surface.getPixels(), surface.pitch, origin.x, origin.y, surface.w, surface.h);
		_system->updateScreen();
	};
	const auto click = [&](int target) {
		Common::Array<byte> patches;
		const auto sound = crate.click(target, patches);
		for (const byte sprite : patches) {
			const auto &point = patchOrigins[sprite];
			frame.transBlitFrom(sprites[sprite], Common::Point(point[0], point[1]), 255);
		}
		if (sound != WinslowCrate::kNoSound) {
			const char *const names[] = {nullptr, "P59PIN.WAV", "P59METAL.WAV", "P59SLIDE.WAV"};
			auto *file = openPuzzleMember(data, package, names[sound]);
			auto *sample = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
			if (sample) {
				Audio::SoundHandle handle;
				_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, sample);
			}
		}
		draw();
		return sound != WinslowCrate::kNoSound;
	};
	draw();
	if (verifyOnly) {
		using Crate = WinslowCrate;
		const int sequence[] = {Crate::kShortPin, Crate::kTopHole, Crate::kLongPin, Crate::kUpperRightHole,
		                        Crate::kUpperLatch, Crate::kLid, Crate::kUpperLatch, Crate::kLowerLatch,
		                        Crate::kLongPin, Crate::kAboveSlide, Crate::kSlide, Crate::kShortPin,
		                        Crate::kBelowSlide, Crate::kHandle, Crate::kTopHole, Crate::kPlate,
		                        Crate::kFrontPlateSeat, Crate::kHandle, Crate::kFrontHole};
		if (crate.enabled(Crate::kHandle) || crate.enabled(Crate::kFrontHole) ||
		    crate.enabled(Crate::kLid) || flags.getValOrDefault(resultFlag))
			return false;
		for (uint i = 0; i < ARRAYSIZE(sequence); ++i) {
			const int target = sequence[i];
			const auto area = bounds(target);
			const int centerX = (area.left + area.right) / 2;
			const int centerY = (area.top + area.bottom) / 2;
			int distance = kWidth + kHeight;
			Common::Point reachable(-1, -1);
			for (int y = area.top; y < area.bottom; ++y) {
				for (int x = area.left; x < area.right; ++x) {
					const int candidate = ABS(centerX - x) + ABS(centerY - y);
					if (candidate < distance && hit(Common::Point(x, y)) == target) {
						reachable = {int16(x), int16(y)};
						distance = candidate;
					}
				}
			}
			if (reachable.x < 0 || !click(target) || crate.solved() != (i + 1 == ARRAYSIZE(sequence))) {
				warning("Black Dahlia: P59 verification failed at hotspot %d (step %u, x %d)", target, i + 1, reachable.x);
				return false;
			}
			debug(1, "Black Dahlia: P59 step %u at (%d,%d)", i + 1, reachable.x, reachable.y);
			if (target == Crate::kLid) {
				crate.inspectCompartments();
				draw();
				crate.closeInspection();
				draw();
			}
		}
		flags[resultFlag] = true;
		debug(1, "Black Dahlia: verified movable crate parts, both inspection views and P59 completion");
		return true;
	}
	debug(1, "Black Dahlia: opened the original P59 crate");
	while (!shouldQuit()) {
		updateSceneMusic();
		const auto pointer = _eventMan->getMousePos();
		const int hotspot = crate.view() == WinslowCrate::kExterior ? hit(pointer) : -1;
		if (crate.view() != WinslowCrate::kExterior)
			mouse.select(inspectionCenter.contains(pointer) ? 9 : 11);
		else if (hotspot >= 0 || exteriorExitTop.contains(pointer) || exteriorExitBottom.contains(pointer))
			mouse.select(hotspot >= 0 ? 9 : 11);
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			const bool escape = event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE;
			if (crate.view() != WinslowCrate::kExterior) {
				if (escape || (event.type == Common::EVENT_LBUTTONUP && !inspectionCenter.contains(event.mouse))) {
					crate.closeInspection();
					draw();
				} else if (event.type == Common::EVENT_LBUTTONUP) {
					crate.inspectCompartments();
					draw();
				}
			} else if (escape || event.type == Common::EVENT_RBUTTONUP) {
				return true;
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				const int target = hit(event.mouse);
				if (target < 0 && (exteriorExitTop.contains(event.mouse) || exteriorExitBottom.contains(event.mouse)))
					return true;
				if (target >= 0 && click(target) && crate.solved()) {
					flags[resultFlag] = true;
					return true;
				}
			}
		}
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::showTreasureGear(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                          uint16 resultFlag, bool verifyOnly) {
	static const Common::Point upPositions[] = {{104, 20}, {157, 20}, {205, 20}, {252, 20}, {301, 20}, {350, 20}, {399, 20}};
	static const Common::Point downPositions[] = {{90, 90}, {145, 90}, {196, 90}, {248, 90}, {300, 90}, {352, 90}, {404, 90}};
	static const uint gearEnds[] = {25, 52, 76, 102, 126, 152, 177, 205};
	const auto folder = section.join("PUZZLE/P41");
	const auto package = folder.appendComponent("PUZZLE.PL");
	Common::File rules;
	Common::INIFile config;
	if (!rules.open(folder.appendComponent("P41.INI"), data) || !config.loadFromStream(rules))
		return false;
	const auto number = [&](const char *key, const Common::String &group, int low, int high, int &value) {
		Common::String text;
		if (!config.getKey(key, group, text))
			return false;
		text.trim();
		char *end;
		const long result = strtol(text.c_str(), &end, 10);
		if (end == text.c_str() || *end || result < low || result > high)
			return false;
		value = result;
		return true;
	};
	int answer, weight[ARRAYSIZE(upPositions)][2];
	if (!number("num", "ANSWER", -7, 42, answer))
		return false;
	for (uint i = 0; i < ARRAYSIZE(upPositions); ++i) {
		const auto group = Common::String::format("BAR %u", i);
		if (!number("up", group, -1, 6, weight[i][0]) || !number("down", group, -1, 6, weight[i][1]))
			return false;
	}

	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P41_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h > 452)
		return false;
	Graphics::ManagedSurface levers[ARRAYSIZE(upPositions)][2], button, panel;
	const auto sprite = [&](const Common::String &name, Graphics::ManagedSurface &surface) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(data, package, name));
		return file && loadPaddedPbm(*file, surface);
	};
	for (uint i = 0; i < ARRAYSIZE(upPositions); ++i) {
		if (!sprite(Common::String::format("P41_LU%u.BBM", i), levers[i][0]) ||
		    !sprite(Common::String::format("P41_LD%u.BBM", i), levers[i][1]))
			return false;
	}
	if (!sprite("P41_AREA.BBM", panel) || !sprite("P41_BUT.BBM", button))
		return false;
	Video::SmackerDecoder gear, arm;
	const auto loadMovie = [&](const char *name, Video::SmackerDecoder &decoder, uint frames) {
		auto *stream = openPuzzleMember(data, package, name);
		return stream && decoder.loadStream(stream) && decoder.getFrameCount() == frames;
	};
	if (!loadMovie("P41_GEAR.SMK", gear, gearEnds[ARRAYSIZE(gearEnds) - 1]) || !loadMovie("P41_ARM.SMK", arm, 9))
		return false;
	const auto *gearFrame = gear.decodeNextFrame();
	if (!gearFrame || gearFrame->format.bytesPerPixel != 1)
		return false;
	Graphics::ManagedSurface armFrames[9], display;
	for (auto &frame : armFrames) {
		const auto *next = arm.decodeNextFrame();
		if (!next || next->format.bytesPerPixel != 1)
			return false;
		frame.copyFrom(*next);
	}
	const Common::Point origin(20, 15), buttonPosition(445, 232);
	bool down[ARRAYSIZE(upPositions)] = {};
	const auto position = [&](uint lever) { return down[lever] ? downPositions[lever] : upPositions[lever]; };
	const auto draw = [&](int armFrame = -1) {
		display.copyFrom(*background.getSurface());
		display.blitFrom(*gearFrame, Common::Point(48, 155));
		display.transBlitFrom(panel, Common::Point(90, 20), 255);
		for (uint i = 0; i < ARRAYSIZE(upPositions); ++i)
			display.transBlitFrom(levers[i][down[i]], position(i), 255);
		if (armFrame >= 0)
			display.blitFrom(armFrames[armFrame], Common::Point(301, 192));
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(display.getPixels(), display.pitch, origin.x, origin.y, display.w, display.h);
		_system->updateScreen();
	};
	const auto hit = [&](const Common::Point &pos) {
		const auto local = pos - origin;
		const auto solid = [&](const Graphics::ManagedSurface &mask, const Common::Point &topLeft) {
			const auto point = local - topLeft;
			return Common::Rect(mask.w, mask.h).contains(point) &&
			       *static_cast<const byte *>(mask.getBasePtr(point.x, point.y)) != 255;
		};
		for (uint i = 0; i < ARRAYSIZE(upPositions); ++i) {
			if (solid(levers[i][down[i]], position(i)))
				return int(i);
		}
		return solid(button, buttonPosition) ? int(ARRAYSIZE(upPositions)) : -1;
	};
	const auto playSound = [&](const char *name) {
		auto *sample = openPuzzleMember(data, package, name);
		auto *wave = sample ? Audio::makeWAVStream(sample, DisposeAfterUse::YES) : nullptr;
		Audio::SoundHandle handle;
		if (wave)
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, wave);
		return handle;
	};

	uint stage = 0, frameNumber = 1;
	const auto press = [&]() {
		int sum = 0;
		for (uint i = 0; i < ARRAYSIZE(upPositions); ++i)
			sum += weight[i][down[i]];
		playSound("P41_BUTN.WAV");
		if (sum != answer) {
			const uint reach = sum < 0 ? 2 : sum < 6 ? 4 : sum < 10 ? 6 : 9;
			const auto motor = playSound("P41_GEAR.WAV");
			for (uint i = 0; i < reach && !shouldQuit(); ++i) {
				draw(i);
				updateSceneMusic();
				_system->delayMillis(30);
			}
			_mixer->stopHandle(motor);
			playSound("P41_DOWN.WAV");
			for (int i = reach - 1; i >= 0 && !shouldQuit(); --i) {
				draw(i);
				updateSceneMusic();
				_system->delayMillis(30);
			}
			draw();
			return !shouldQuit();
		}
		const auto motor = playSound("P41_GEAR.WAV");
		const uint end = gearEnds[stage];
		while (frameNumber < end && !shouldQuit()) {
			gearFrame = gear.decodeNextFrame();
			if (!gearFrame) {
				_mixer->stopHandle(motor);
				return false;
			}
			++frameNumber;
			if (frameNumber == end - 15)
				playSound("P41_UP.WAV");
			if (frameNumber == end - 12) {
				_mixer->stopHandle(motor);
				playSound("P41_DOWN.WAV");
			}
			draw();
			updateSceneMusic();
			_system->delayMillis(30);
		}
		_mixer->stopHandle(motor);
		++stage;
		return !shouldQuit();
	};
	const auto toggle = [&](uint lever) {
		down[lever] = !down[lever];
		playSound("P41_LEVR.WAV");
		draw();
	};
	draw();
	if (verifyOnly) {
		if (hit(origin + buttonPosition + Common::Point(16, 14)) != 7 || !press() || stage)
			return false;
		for (const uint lever : {0, 3, 5, 6})
			toggle(lever);
		for (uint i = 0; i < ARRAYSIZE(gearEnds); ++i) {
			if (!press() || stage != i + 1)
				return false;
		}
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		const auto canLeave = [](const Common::Point &pos) { return pos.x < 85 || pos.x > 520; };
		while (!shouldQuit() && stage < ARRAYSIZE(gearEnds)) {
			const auto pos = _eventMan->getMousePos();
			const int region = hit(pos);
			mouse.select(region >= 0 ? 9 : canLeave(pos) ? 11 : 0);
			mouse.advance(_system->getMillis());
			updateSceneMusic();
			_system->updateScreen();
			Common::Event event;
			while (stage < ARRAYSIZE(gearEnds) && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return true;
				if (event.type != Common::EVENT_LBUTTONUP)
					continue;
				const int target = hit(event.mouse);
				if (target == int(ARRAYSIZE(upPositions))) {
					if (!press())
						return false;
				} else if (target >= 0) {
					toggle(target);
				} else if (canLeave(event.mouse)) {
					return true;
				}
			}
			_system->delayMillis(10);
		}
	}
	if (stage != ARRAYSIZE(gearEnds) || shouldQuit())
		return false;
	flags[resultFlag] = true;
	debug(1, "Black Dahlia: verified all eight advances of the P41 gear");
	return true;
}

bool BlackDahliaEngine::showTreasureWinch(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                         uint16 firstFlag, bool verifyOnly) {
	static const Common::Point switches[] = {{171, 293}, {265, 310}, {174, 334}, {265, 352}};
	const Common::Point origin(20, 15);
	const auto folder = section.join("PUZZLE/P42");
	const auto package = folder.appendComponent("PUZZLE.PL");
	bool left = flags.getValOrDefault(firstFlag);
	bool right = flags.getValOrDefault(firstFlag + 1);
	bool lowered = flags.getValOrDefault(firstFlag + 2);

	Image::PCXDecoder backgrounds[2];
	for (uint i = 0; i < ARRAYSIZE(backgrounds); ++i) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(data, package, i ? "P42_BG2.PCX" : "P42_BG.PCX"));
		if (!file || !backgrounds[i].loadStream(*file) || backgrounds[i].getSurface()->w != 600 ||
		    backgrounds[i].getSurface()->h > 465 || backgrounds[i].getSurface()->format.bytesPerPixel != 1) {
			warning("Black Dahlia: cannot load P42 background %u", i);
			return false;
		}
	}
	Graphics::ManagedSurface mechanisms[4], knobs[4], masks[4], display;
	const auto loadSprite = [&](const char *prefix, uint i, Graphics::ManagedSurface &surface) {
		const auto name = Common::String::format("P42_%s%u.BBM", prefix, i);
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(data, package, name));
		if (file && loadPaddedPbm(*file, surface))
			return true;
		warning("Black Dahlia: cannot load P42 sprite %s", name.c_str());
		return false;
	};
	for (uint i = 0; i < ARRAYSIZE(switches); ++i) {
		if (!loadSprite("L", i, mechanisms[i]) || !loadSprite("O", i, knobs[i]) || !loadSprite("PR", i, masks[i]))
			return false;
	}
	const auto draw = [&]() {
		display.copyFrom(*backgrounds[lowered].getSurface());
		display.transBlitFrom(mechanisms[left ? 2 : 0], Common::Point(145, 148), 255);
		display.transBlitFrom(mechanisms[right ? 1 : 3], Common::Point(332, 181), 255);
		display.transBlitFrom(knobs[left ? 2 : 0], Common::Point(159, 267), 255);
		display.transBlitFrom(knobs[right ? 1 : 3], Common::Point(255, 290), 255);
		_system->getPaletteManager()->setPalette(backgrounds[lowered].getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(display.getPixels(), display.pitch, origin.x, origin.y, display.w, display.h);
		_system->updateScreen();
	};
	const auto hit = [&](const Common::Point &pos) {
		const bool enabled[] = {!left, right, left, !right};
		for (uint i = 0; i < ARRAYSIZE(switches); ++i) {
			const auto xy = pos - origin - switches[i];
			if (enabled[i] && xy.x >= 0 && xy.y >= 0 && xy.x < masks[i].w && xy.y < masks[i].h &&
			    *static_cast<const byte *>(masks[i].getBasePtr(xy.x, xy.y)) != 255)
				return int(i);
		}
		return -1;
	};
	const auto leave = [&](const Common::Point &pos) {
		return Common::Rect(origin.x, origin.y, origin.x + 600, origin.y + 75).contains(pos);
	};
	Audio::SoundHandle movement;
	const auto press = [&](int target) {
		const bool useLeft = target == 0 || target == 2;
		if (useLeft)
			left = target == 0;
		else
			right = target == 3;
		_mixer->stopHandle(movement);
		auto *file = openPuzzleMember(data, package, target == 0 || target == 3 ? "P42LEFT.WAV" : "P42RIGHT.WAV");
		auto *wave = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
		if (wave)
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &movement, wave);
		draw();
		if (left && right && !lowered) {
			if (!playSceneMovie(data, folder.appendComponent("P42ROPE.TSH"))) {
				warning("Black Dahlia: cannot play P42 rope movie");
				return false;
			}
			lowered = true;
			draw();
			debug(1, "Black Dahlia: lowered the P42 rope with both winch switches");
		}
		return true;
	};
	draw();
	bool ok = true;
	if (verifyOnly && lowered) {
		ok = hit(switches[1] + origin + Common::Point(15, 15)) == 1 && press(1) && left && !right;
	} else if (verifyOnly) {
		for (int target : {0, 2, 0, 3}) {
			const auto point = switches[target] + origin + Common::Point(15, 15);
			if (hit(point) != target || !press(target)) {
				warning("Black Dahlia: cannot activate P42 switch %d", target);
				ok = false;
				break;
			}
		}
		ok = ok && left && right && lowered;
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		bool closed = false;
		while (!closed && ok && !shouldQuit()) {
			const auto pos = _eventMan->getMousePos();
			mouse.select(hit(pos) >= 0 ? 9 : leave(pos) ? 11 : 0);
			mouse.advance(_system->getMillis());
			updateSceneMusic();
			_system->updateScreen();
			Common::Event event;
			while (!closed && ok && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					closed = true;
				} else if (event.type == Common::EVENT_LBUTTONUP) {
					const int target = hit(event.mouse);
					if (target >= 0) {
						ok = press(target);
						mouse.showDefault();
					} else {
						closed = leave(event.mouse);
					}
				}
			}
			_system->delayMillis(10);
		}
	}
	_mixer->stopHandle(movement);
	if (!ok || shouldQuit())
		return false;
	flags[firstFlag] = left;
	flags[firstFlag + 1] = right;
	flags[firstFlag + 2] = lowered;
	return true;
}

bool BlackDahliaEngine::showTreasureKeys(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                          uint16 resultFlag, bool verifyOnly) {
	const auto folder = section.join("PUZZLE/P40");
	const auto package = folder.appendComponent("PUZZLE.PL");
	Common::File rules;
	Common::INIFile config;
	if (!rules.open(folder.appendComponent("P40.INI"), data) || !config.loadFromStream(rules))
		return false;
	const auto number = [&](const Common::String &key, const Common::String &group) {
		Common::String value;
		if (!config.getKey(key, group, value))
			return -1;
		value.trim();
		return value.size() == 1 && value[0] >= '0' && value[0] <= '7' ? value[0] - '0' : -1;
	};
	int answer[8];
	byte allowed[8] = {};
	for (int hole = 0; hole < 8; ++hole) {
		answer[hole] = number(Common::String::format("keyhole %d", hole), "ANSWER");
		const auto group = Common::String::format("lock %d", hole);
		for (int i = 1; i <= 6; ++i) {
			const int key = number(Common::String::format("which %d", i), group);
			if (key >= 0)
				allowed[hole] |= 1U << key;
		}
		if (answer[hole] < 0 || !(allowed[hole] & (1U << answer[hole])))
			return false;
	}
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P40_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h > 452)
		return false;
	Graphics::ManagedSurface rackSprites[8], insertedSprites[8], turnedSprites[8];
	const auto loadSprite = [&](char form, int key, Graphics::ManagedSurface &sprite) {
		Common::ScopedPtr<Common::SeekableReadStream> file(
		    openPuzzleMember(data, package, Common::String::format("P40_%c%d.BBM", form, key)));
		return file && loadPaddedPbm(*file, sprite);
	};
	for (int key = 0; key < 8; ++key) {
		if (!loadSprite('K', key, rackSprites[key]) || !loadSprite('U', key, insertedSprites[key]) ||
		    !loadSprite('R', key, turnedSprites[key]))
			return false;
	}
	int rack[] = {0, 1, 2, 3, 4, 5, 6, 7};
	int holes[] = {-1, -1, -1, -1, -1, -1, -1, -1};
	bool turned[8] = {};
	const Common::Point origin(20, 15);
	Graphics::ManagedSurface display;
	const auto draw = [&]() {
		display.copyFrom(*background.getSurface());
		for (int i = 0; i < 8; ++i) {
			if (rack[i] >= 0)
				display.transBlitFrom(rackSprites[rack[i]], kTreasureRackSprites[rack[i]][i], 255);
			if (holes[i] >= 0) {
				const int key = holes[i];
				display.transBlitFrom(turned[i] ? turnedSprites[key] : insertedSprites[key],
				                      turned[i] ? kTreasureTurnedSprites[i][key] : kTreasureInsertedSprites[i][key], 255);
			}
		}
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(display.getPixels(), display.pitch, origin.x, origin.y, display.w, display.h);
		_system->updateScreen();
	};
	const auto playSound = [&](const char *name) {
		auto *sample = openPuzzleMember(data, package, name);
		auto *wave = sample ? Audio::makeWAVStream(sample, DisposeAfterUse::YES) : nullptr;
		if (wave) {
			Audio::SoundHandle handle;
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, wave);
		}
	};
	const auto turn = [&](int hole) {
		if (holes[hole] < 0 || !(allowed[hole] & (1U << holes[hole])))
			return false;
		turned[hole] = !turned[hole];
		playSound("P40TURN.WAV");
		draw();
		return true;
	};
	const auto solved = [&]() {
		for (int i = 0; i < 8; ++i) {
			if (!turned[i] || holes[i] != answer[i])
				return false;
		}
		return true;
	};
	const auto hit = [&](const Common::Point &pos) {
		const auto local = pos - origin;
		for (int slot = 0; slot < 8; ++slot) {
			const auto home = kTreasureRackSprites[0][slot];
			const Common::Rect rackArea(home.x - 6, home.y - 7, home.x + 30, home.y + 82);
			if (rackArea.contains(local))
				return slot;
			const auto hole = kTreasureHoles[slot];
			const Common::Rect lockArea(hole.x - 6, hole.y - 8, hole.x + 36, hole.y + 31);
			if (lockArea.contains(local))
				return slot + 8;
		}
		return -1;
	};
	draw();
	if (verifyOnly) {
		if (hit(origin + kTreasureHoles[0]) != 8 || turn(0))
			return false;
		holes[0] = 0;
		if (turn(0))
			return false;
		holes[0] = 5;
		if (!turn(0) || solved() || !turn(0))
			return false;
		for (int hole = 0; hole < 8; ++hole) {
			const int key = answer[hole];
			if (rack[key] != key)
				return false;
			rack[key] = -1;
			holes[hole] = key;
			if (!turn(hole))
				return false;
		}
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		int held = -1, source = -1, pressedLock = -1;
		Common::Point pressed;
		const auto canLeave = [&](const Common::Point &pos) {
			return pos.x < origin.x + 97 || pos.x > origin.x + 471;
		};
		const auto grab = [&](int &slot, int index) {
			Common::ScopedPtr<Common::SeekableReadStream> cursor(
			    openPuzzleMember(data, package, Common::String::format("P40_F%d.BBM", slot)));
			if (!cursor || !mouse.loadCustom(24, *cursor))
				return false;
			held = slot;
			slot = -1;
			source = index;
			playSound("P40KEY.WAV");
			draw();
			return true;
		};
		while (!shouldQuit() && !solved()) {
			Common::Event event;
			while (_eventMan->pollEvent(event) && !solved()) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return true;
				const int slot = hit(event.mouse);
				if (event.type == Common::EVENT_LBUTTONDOWN) {
					pressed = event.mouse;
					pressedLock = -1;
					if (held >= 0)
						continue;
					if (slot >= 0 && slot < 8 && rack[slot] >= 0) {
						if (!grab(rack[slot], slot))
							return false;
					} else if (slot >= 8) {
						pressedLock = slot - 8;
					} else if (canLeave(event.mouse)) {
						return true;
					}
				} else if (event.type == Common::EVENT_MOUSEMOVE && pressedLock >= 0 &&
				           holes[pressedLock] >= 0 && !turned[pressedLock] &&
				           MAX(ABS(event.mouse.x - pressed.x), ABS(event.mouse.y - pressed.y)) > 4) {
					if (!grab(holes[pressedLock], pressedLock + 8))
						return false;
					pressedLock = -1;
				} else if (event.type == Common::EVENT_LBUTTONUP) {
					if (pressedLock >= 0 && slot == pressedLock + 8)
						turn(pressedLock);
					pressedLock = -1;
					if (held < 0 || slot < 0)
						continue;
					int &destination = slot < 8 ? rack[slot] : holes[slot - 8];
					if (destination < 0 && (slot != source || event.mouse != pressed)) {
						destination = held;
						held = -1;
						playSound(slot < 8 ? "P40KEY.WAV" : "P40INSRT.WAV");
						draw();
					}
				} else if (event.type == Common::EVENT_FOCUS_LOST) {
					pressedLock = -1;
					if (held >= 0) {
						(source < 8 ? rack[source] : holes[source - 8]) = held;
						held = -1;
						draw();
					}
				}
			}
			const auto pos = _eventMan->getMousePos();
			const int slot = hit(pos);
			mouse.select(held >= 0 ? 24 : slot >= 0 ? 9 : canLeave(pos) ? 11 : 0);
			mouse.advance(_system->getMillis());
			updateSceneMusic();
			_system->updateScreen();
			_system->delayMillis(10);
		}
	}
	if (!solved() || shouldQuit())
		return false;
	flags[resultFlag] = true;
	debug(1, "Black Dahlia: verified all eight P40 keyholes and their final combination");
	return true;
}

bool BlackDahliaEngine::showVaultLock(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                       uint16 resultFlag, bool verifyOnly) {
	if (flags.getValOrDefault(resultFlag))
		return true;
	static const Common::Point barPositions[] = {{223, 16}, {311, 16}, {456, 159}, {456, 244},
	                                             {312, 377}, {226, 377}, {78, 243}, {78, 160}};
	const auto folder = section.join("PUZZLE/P39");
	const auto package = folder.appendComponent("PUZZLE.PL");
	Common::File rulesFile;
	Common::INIFile config;
	if (!rulesFile.open(folder.appendComponent("P39_INI.INI"), data) || !config.loadFromStream(rulesFile))
		return false;
	VaultLock::Rule rules[VaultLock::kBars];
	for (int bar = 0; bar < VaultLock::kBars; ++bar) {
		const auto sectionName = Common::String::format("BAR %d", bar);
		for (int i = 0; i < VaultLock::kSteps; ++i) {
			const auto readPoint = [&](const char *name, byte &point) {
				Common::String value;
				if (!config.getKey(Common::String::format("%s pt%d", name, i), sectionName, value))
					return false;
				value.trim();
				char *end;
				const long number = strtol(value.c_str(), &end, 10);
				if (end == value.c_str() || *end || number < 0 || number > VaultLock::kFrames)
					return false;
				point = number;
				return true;
			};
			if (!readPoint("open", rules[bar].opens[i]) || !readPoint("close", rules[bar].closes[i]))
				return false;
		}
	}
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P39_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w > kWidth || background.getSurface()->h > kHeight)
		return false;
	Graphics::ManagedSurface bars[VaultLock::kBars][11];
	for (int bar = 0; bar < VaultLock::kBars; ++bar) {
		for (int i = 0; i < 11; ++i) {
			Common::ScopedPtr<Common::SeekableReadStream> sprite(
			    openPuzzleMember(data, package, Common::String::format("P39_K%d%d.BBM", bar, i)));
			if (!sprite || !loadPaddedPbm(*sprite, bars[bar][i]))
				return false;
		}
	}
	Common::Array<Graphics::ManagedSurface> images, masks;
	const auto loadFrames = [&](const char *member, Common::Array<Graphics::ManagedSurface> &frames) {
		Video::SmackerDecoder movie;
		auto *stream = openPuzzleMember(data, package, member);
		if (!stream || !movie.loadStream(stream) || movie.getWidth() != 312 || movie.getHeight() != 300 ||
		    movie.getFrameCount() != VaultLock::kFrames)
			return false;
		frames.resize(VaultLock::kFrames);
		for (auto &frame : frames) {
			const auto *next = movie.decodeNextFrame();
			if (!next || next->format.bytesPerPixel != 1)
				return false;
			frame.copyFrom(*next);
		}
		return true;
	};
	if (!loadFrames("P39_SMK.SMK", images) || !loadFrames("P39_HS.SMK", masks))
		return false;

	VaultLock lock(rules);
	Graphics::ManagedSurface display;
	const Common::Point origin(20, 15), lever(126, 76);
	const auto draw = [&](byte changed = 0, int animation = 10) {
		display.copyFrom(*background.getSurface());
		display.transBlitFrom(images[lock.frame() - 1], lever, 4);
		for (int bar = 0; bar < VaultLock::kBars; ++bar) {
			const int phase = changed & (1U << bar) ? animation : 10;
			display.transBlitFrom(bars[bar][lock.isOpen(bar) ? 10 - phase : phase], barPositions[bar], 255);
		}
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(display.getPixels(), display.pitch, origin.x, origin.y, display.w, display.h);
		_system->updateScreen();
	};
	const auto grip = [&](const Common::Point &pos) {
		const auto local = pos - origin - lever;
		const auto &mask = masks[lock.frame() - 1];
		return Common::Rect(mask.w, mask.h).contains(local) &&
		       *static_cast<const byte *>(mask.getBasePtr(local.x, local.y)) != 255;
	};
	const auto playSound = [&](const char *name) {
		auto *sample = openPuzzleMember(data, package, name);
		auto *wave = sample ? Audio::makeWAVStream(sample, DisposeAfterUse::YES) : nullptr;
		Audio::SoundHandle handle;
		if (wave)
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, wave);
		return handle;
	};
	const auto move = [&](VaultLock::Direction direction, bool animate) {
		byte changed;
		bool detent;
		if (!lock.move(direction, changed, detent))
			return false;
		if (animate && detent)
			playSound("P39_LEVR.WAV");
		if (animate && changed) {
			const auto piston = playSound("P39PISTN.WAV");
			for (int step = 0; step < 11 && !shouldQuit(); ++step) {
				draw(changed, step);
				updateSceneMusic();
				_system->delayMillis(56);
			}
			_mixer->stopHandle(piston);
			playSound("P39_END.WAV");
		}
		draw();
		return true;
	};
	draw();
	if (verifyOnly) {
		if (!grip(origin + lever + Common::Point(155, 146)) || lock.solved())
			return false;
		struct Drag {
			VaultLock::Direction direction;
			int frames;
		};
		const Drag route[] = {{VaultLock::kUp, 10}, {VaultLock::kLeft, 10}, {VaultLock::kRight, 10},
		                      {VaultLock::kDown, 10}, {VaultLock::kUp, 10}, {VaultLock::kRight, 10},
		                      {VaultLock::kLeft, 20}, {VaultLock::kDown, 20}, {VaultLock::kRight, 10},
		                      {VaultLock::kUp, 10}, {VaultLock::kDown, 10}, {VaultLock::kRight, 10},
		                      {VaultLock::kUp, 10}, {VaultLock::kLeft, 20}, {VaultLock::kRight, 10}};
		for (const auto &step : route) {
			for (int frame = 0; frame < step.frames && !lock.solved(); ++frame) {
				if (!move(step.direction, false))
					return false;
			}
		}
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		bool dragging = false;
		Common::Point anchor;
		const auto canLeave = [](const Common::Point &pos) {
			return Common::Rect(15, 20, 129, 470).contains(pos) || Common::Rect(475, 20, 615, 470).contains(pos);
		};
		while (!shouldQuit() && !lock.solved()) {
			Common::Event event;
			while (!lock.solved() && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return true;
				if (event.type == Common::EVENT_LBUTTONDOWN) {
					dragging = grip(event.mouse);
					anchor = event.mouse;
					if (!dragging && canLeave(event.mouse))
						return true;
				} else if (event.type == Common::EVENT_LBUTTONUP || event.type == Common::EVENT_FOCUS_LOST) {
					dragging = false;
				} else if (event.type == Common::EVENT_MOUSEMOVE && dragging) {
					const int dx = event.mouse.x - anchor.x;
					const int dy = event.mouse.y - anchor.y;
					if (MAX(ABS(dx), ABS(dy)) <= 10)
						continue;
					const auto direction = ABS(dx) > ABS(dy) ? (dx > 0 ? VaultLock::kRight : VaultLock::kLeft) :
					                                           (dy > 0 ? VaultLock::kDown : VaultLock::kUp);
					if (move(direction, true))
						anchor = event.mouse;
				}
			}
			const auto pos = _eventMan->getMousePos();
			mouse.select(dragging || grip(pos) ? 9 : canLeave(pos) ? 11 : 0);
			mouse.advance(_system->getMillis());
			updateSceneMusic();
			_system->updateScreen();
			_system->delayMillis(10);
		}
	}
	if (!lock.solved() || shouldQuit())
		return false;
	flags[resultFlag] = true;
	debug(1, "Black Dahlia: opened all eight P39 vault bars");
	return true;
}

bool BlackDahliaEngine::showCandlePins(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                        uint16 resultFlag, bool verifyOnly) {
	static const Common::Point regions[] = {{27, 162}, {61, 184}, {73, 193}, {151, 248}, {236, 309},
	                                        {34, 152}, {71, 177}, {89, 189}, {167, 244}, {255, 302}};
	static const Common::Point turns[] = {{24, 143}, {60, 170}, {71, 173}, {150, 230}, {238, 295}};
	static const Common::Point pins[] = {{320, 320}, {312, 383}, {298, 409}, {350, 380}, {377, 312}};
	static const int goal[] = {0, 2, 0, 2, 2};
	const auto folder = section.join("PUZZLE/P36");
	const auto package = folder.appendComponent("PUZZLE.PL");
	Common::File ini;
	Common::INIFile layout;
	if (!ini.open(folder.appendComponent("P36.INI"), data) || !layout.loadFromStream(ini))
		return false;
	int deltas[5][5];
	for (uint part = 0; part < ARRAYSIZE(pins); ++part) {
		const auto sectionName = Common::String::format("PART %u", part);
		for (uint pin = 0; pin < ARRAYSIZE(pins); ++pin) {
			Common::String value;
			if (!layout.getKey(Common::String::format("pin %u", pin), sectionName, value))
				return false;
			value.trim();
			if (value != "-1" && value != "0" && value != "1" && value != "2")
				return false;
			deltas[part][pin] = atoi(value.c_str());
		}
	}
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P36_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 452)
		return false;

	Graphics::ManagedSurface markers[5][3], masks[ARRAYSIZE(regions)];
	const auto loadSprite = [&](const Common::String &name, Graphics::ManagedSurface &sprite) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(data, package, name));
		return file && loadPaddedPbm(*file, sprite);
	};
	Common::Array<Graphics::ManagedSurface> frames[ARRAYSIZE(turns)];
	for (uint part = 0; part < ARRAYSIZE(turns); ++part) {
		for (uint level = 0; level < 3; ++level) {
			if (!loadSprite(Common::String::format("P36_B%u%u.BBM", part, level), markers[part][level]))
				return false;
		}
		Video::SmackerDecoder movie;
		auto *stream = openPuzzleMember(data, package, Common::String::format("P36_S%u.SMK", part));
		if (!stream || !movie.loadStream(stream) || movie.getFrameCount() != 6 ||
		    turns[part].x + movie.getWidth() > 600 || turns[part].y + movie.getHeight() > 452)
			return false;
		frames[part].resize(movie.getFrameCount());
		for (auto &frame : frames[part]) {
			const auto *next = movie.decodeNextFrame();
			if (!next || next->format.bytesPerPixel != 1)
				return false;
			frame.copyFrom(*next);
		}
	}
	for (uint i = 0; i < ARRAYSIZE(regions); ++i) {
		if (!loadSprite(Common::String::format("P36_T%u.BBM", i), masks[i]))
			return false;
	}
	const Common::Point origin(20, 15);
	const auto hit = [&](const Common::Point &pos) {
		for (uint i = 0; i < ARRAYSIZE(regions); ++i) {
			const auto local = pos - origin - regions[i];
			if (Common::Rect(masks[i].w, masks[i].h).contains(local) &&
			    *static_cast<const byte *>(masks[i].getBasePtr(local.x, local.y)) != 255)
				return int(i);
		}
		return -1;
	};
	const auto canLeave = [](const Common::Point &pos) {
		static const Common::Rect exits[] = {{0, 0, 130, 130}, {315, 0, 445, 335},
		                                     {0, 319, 130, 579}, {489, 319, 619, 469}};
		return Common::find_if(exits, exits + ARRAYSIZE(exits), [&](const Common::Rect &rect) {
			return rect.contains(pos);
		}) != exits + ARRAYSIZE(exits);
	};
	int levels[5] = {};
	Graphics::ManagedSurface frame;
	const auto draw = [&](int part = -1, uint step = 0) {
		frame.copyFrom(*background.getSurface());
		if (part >= 0)
			frame.blitFrom(frames[part][step], turns[part]);
		for (uint pin = 0; pin < ARRAYSIZE(pins); ++pin)
			frame.transBlitFrom(markers[pin][levels[pin]], pins[pin], 255);
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto playSound = [&](const char *name) {
		auto *sample = openPuzzleMember(data, package, name);
		auto *wave = sample ? Audio::makeWAVStream(sample, DisposeAfterUse::YES) : nullptr;
		if (wave) {
			Audio::SoundHandle handle;
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, wave);
		}
	};
	const auto turn = [&](uint region) {
		const uint part = region % ARRAYSIZE(turns);
		const bool forward = region < ARRAYSIZE(turns);
		playSound("P36_TURN.WAV");
		const uint count = frames[part].size();
		for (uint i = 0; i < count && !shouldQuit(); ++i) {
			draw(part, forward ? i : count - i - 1);
			const uint32 start = _system->getMillis();
			while (!shouldQuit() && _system->getMillis() - start < 100) {
				updateSceneMusic();
				Common::Event ignored;
				while (_eventMan->pollEvent(ignored)) {}
				_system->delayMillis(5);
			}
		}
		if (!shouldQuit())
			playSound("P36_CLIC.WAV");
		bool matches = true;
		for (uint i = 0; i < ARRAYSIZE(pins); ++i) {
			levels[i] = CLIP(levels[i] + deltas[part][i] * (forward ? 1 : -1), 0, 2);
			matches = matches && levels[i] == goal[i];
		}
		draw();
		return matches;
	};
	bool solved = false;
	draw();
	if (verifyOnly) {
		const uint sequence[] = {1, 9, 2};
		for (const auto region : sequence) {
			bool reachable = false;
			for (int y = 0; y < masks[region].h && !reachable; ++y) {
				for (int x = 0; x < masks[region].w && !reachable; ++x)
					reachable = hit(origin + regions[region] + Common::Point(x, y)) == int(region);
			}
			if (!reachable || solved)
				return false;
			solved = turn(region);
		}
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		while (!shouldQuit() && !solved) {
			updateSceneMusic();
			const auto pos = _eventMan->getMousePos();
			mouse.select(hit(pos) >= 0 ? 9 : canLeave(pos) ? 11 : 0);
			mouse.advance(_system->getMillis());
			_system->updateScreen();
			Common::Event event;
			while (!solved && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return true;
				if (event.type != Common::EVENT_LBUTTONUP)
					continue;
				const int region = hit(event.mouse);
				if (region >= 0)
					solved = turn(region);
				else if (canLeave(event.mouse))
					return true;
			}
			_system->delayMillis(10);
		}
	}
	if (!solved || shouldQuit())
		return false;
	flags[resultFlag] = true;
	debug(1, "Black Dahlia: verified the P36 candle pins and result %u", resultFlag);
	return true;
}

bool BlackDahliaEngine::showTowerButtons(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                          uint16 resultFlag, bool verifyOnly) {
	// Native positions at 0x498318 and the sequence checked at 0x4263ad.
	static const Common::Point buttons[] = {{174, 3}, {253, 2}, {341, 6}, {197, 110}, {239, 157}, {338, 111}};
	static const uint sequence[] = {4, 1, 3, 2, 0, 5, 3, 5};
	const Common::Path package = section.join("PUZZLE/P35/PUZZLE.PL");
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P35_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 452)
		return false;
	Graphics::ManagedSurface highlights[ARRAYSIZE(buttons)];
	for (uint i = 0; i < ARRAYSIZE(buttons); ++i) {
		Common::ScopedPtr<Common::SeekableReadStream> file(
		    openPuzzleMember(data, package, Common::String::format("P35_B%u.BBM", i)));
		if (!file || !loadPaddedPbm(*file, highlights[i]))
			return false;
	}
	const Common::Point origin(20, 15);
	const auto hit = [&](const Common::Point &position) {
		for (uint i = 0; i < ARRAYSIZE(buttons); ++i) {
			const auto relative = position - origin - buttons[i];
			if (Common::Rect(highlights[i].w, highlights[i].h).contains(relative) &&
			    *static_cast<const byte *>(highlights[i].getBasePtr(relative.x, relative.y)) != 255)
				return int(i);
		}
		return -1;
	};
	const auto draw = [&](int hover) {
		Graphics::ManagedSurface frame;
		frame.copyFrom(*background.getSurface());
		if (hover >= 0)
			frame.transBlitFrom(highlights[hover], buttons[hover], 255);
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
		_system->updateScreen();
	};
	uint completed = 0;
	const auto press = [&](uint button) {
		completed = button == sequence[completed] ? completed + 1 : 0;
		return completed == ARRAYSIZE(sequence);
	};
	if (verifyOnly) {
		if (press(4) || press(2) || completed)
			return false;
		for (const auto button : sequence) {
			bool reachable = false;
			for (int y = 0; y < highlights[button].h && !reachable; ++y) {
				for (int x = 0; x < highlights[button].w && !reachable; ++x)
					reachable = hit(origin + buttons[button] + Common::Point(x, y)) == int(button);
			}
			if (!reachable)
				return false;
			draw(button);
			press(button);
		}
	} else {
		ScriptMouse mouse(data);
		if (!mouse.showDefault())
			return false;
		int previous = -2;
		while (!shouldQuit() && completed < ARRAYSIZE(sequence)) {
			updateSceneMusic();
			const int hover = hit(_eventMan->getMousePos());
			if (hover != previous) {
				if (hover >= 0)
					mouse.select(9);
				else
					mouse.showDefault();
				draw(hover);
				previous = hover;
			}
			mouse.advance(_system->getMillis());
			_system->updateScreen();
			Common::Event event;
			while (_eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return true;
				if (event.type != Common::EVENT_LBUTTONUP)
					continue;
				const int button = hit(event.mouse);
				if (button >= 0) {
					if (press(button))
						break;
				} else if (event.mouse.x < origin.x + 166 || event.mouse.x >= origin.x + 440) {
					return true;
				}
			}
			_system->delayMillis(10);
		}
	}
	if (shouldQuit() || completed != ARRAYSIZE(sequence))
		return false;
	auto *stream = openPuzzleMember(data, package, "P35_DOOR.WAV");
	auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
	if (!wave)
		return false;
	Audio::SoundHandle effects;
	_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, wave);
	flags[resultFlag] = true;
	return true;
}

bool BlackDahliaEngine::showDoorSymbols(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                         uint16 resultFlag, bool verifyOnly) {
	// Native board, target and socket coordinates at 0x497e70, 0x497eb0 and 0x497ef0.
	static const byte solution[] = {1, 2, 7, 3, 2, 6, 9, 0, 0, 5, 6, 4, 7, 8, 1, 4};
	static const Common::Point sockets[] = {
		{144, 30}, {138, 83}, {140, 135}, {138, 187}, {139, 240}, {139, 292}, {141, 344}, {137, 395},
		{432, 32}, {433, 85}, {432, 136}, {433, 188}, {432, 239}, {435, 293}, {432, 344}, {429, 398}
	};
	static constexpr byte kEmpty = 99;
	const Common::Path package = section.join("PUZZLE/P27/PUZZLE.PL");
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P27_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 450)
		return false;
	const Common::Point origin(20, 15);
	Common::Array<Graphics::ManagedSurface> holes(ARRAYSIZE(sockets));
	Common::Array<Graphics::ManagedSurface> symbols(kDoorSymbolKinds);
	const auto loadSprites = [&](Common::Array<Graphics::ManagedSurface> &images, const char *names) {
		for (uint i = 0; i < images.size(); ++i) {
			Common::ScopedPtr<Common::SeekableReadStream> member(openPuzzleMember(data, package, Common::String::format(names, i)));
			if (!member || !loadPaddedPbm(*member, images[i]) || images[i].w != 37 || images[i].h != 37)
				return false;
		}
		return true;
	};
	if (!loadSprites(holes, "P27_H%u.BBM") || !loadSprites(symbols, "P27_S%u.BBM"))
		return false;

	Video::SmackerDecoder left, right;
	const auto openSide = [&](Video::SmackerDecoder &decoder, const char *name) {
		auto *stream = openPuzzleMember(data, package, name);
		return stream && decoder.loadStream(stream);
	};
	if (!openSide(left, "P27_SID1.SMK") || !openSide(right, "P27_SID2.SMK"))
		return false;

	Common::Array<byte> board = _doorSymbols;
	if (board.empty())
		board.assign(kDoorInitial, kDoorInitial + ARRAYSIZE(kDoorInitial));
	byte held = kEmpty;
	Audio::SoundHandle effects;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto choose = [&](uint index) {
		const byte next = board[index];
		board[index] = held;
		const bool removing = held == kEmpty;
		held = next;
		auto *stream = openPuzzleMember(data, package, removing ? "P27PULL.WAV" : "P27SPIN.WAV");
		auto *sound = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (!sound)
			return false;
		_mixer->stopHandle(effects);
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, sound);
		if (held == kEmpty)
			return mouse.showDefault();
		const auto name = Common::String::format("P27_S%u.BBM", held);
		Common::ScopedPtr<Common::SeekableReadStream> tile(openPuzzleMember(data, package, name));
		return tile && mouse.loadCustom(24, *tile) && mouse.select(24);
	};

	Graphics::ManagedSurface frame;
	const Graphics::Surface *leftFrame = left.decodeNextFrame();
	const Graphics::Surface *rightFrame = right.decodeNextFrame();
	if (!leftFrame || !rightFrame)
		return false;
	const auto paint = [&]() {
		frame.copyFrom(*background.getSurface());
		frame.blitFrom(*leftFrame, Common::Point(0, 0));
		frame.blitFrom(*rightFrame, Common::Point(488, 0));
		for (uint i = 0; i < board.size(); ++i) {
			const auto &piece = board[i] == kEmpty ? holes[i] : symbols[board[i]];
			frame.transBlitFrom(piece, sockets[i], 255);
		}
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto solved = [&]() {
		return held == kEmpty && memcmp(board.data(), solution, sizeof(solution)) == 0;
	};
	const auto hit = [&](const Common::Point &pos) {
		const Common::Point local = pos - origin;
		for (uint i = 0; i < ARRAYSIZE(sockets); ++i) {
			if (Common::Rect(sockets[i].x, sockets[i].y, sockets[i].x + 41, sockets[i].y + 41).contains(local))
				return int(i);
		}
		return -1;
	};

	bool ok = true;
	if (verifyOnly) {
		paint();
		ok = !solved() && hit(sockets[0] + origin + Common::Point(18, 18)) == 0;
		for (uint i = 0; ok && i < board.size(); ++i) {
			if (board[i] == solution[i])
				continue;
			uint next = i + 1;
			while (next < board.size() && board[next] != solution[i])
				++next;
			ok = next < board.size() && choose(next) && held != kEmpty && choose(i) && choose(next);
			paint();
		}
		ok = ok && solved();
		if (ok)
			debug(1, "Black Dahlia: verified the P27 board, tile swaps and the original target");
	} else {
		left.setRate(Common::Rational(10) / left.getFrameRate());
		right.setRate(Common::Rational(10) / right.getFrameRate());
		const auto animateSide = [](Video::SmackerDecoder &decoder, const Graphics::Surface *&surface) {
			if (decoder.endOfVideo() && !decoder.rewind())
				return false;
			if (decoder.needsUpdate())
				surface = decoder.decodeNextFrame();
			return surface != nullptr;
		};
		bool done = false;
		while (!done && !shouldQuit() && !solved()) {
			updateSceneMusic();
			Common::Event event;
			while (_eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					done = true;
					break;
				}
				if (event.type != Common::EVENT_LBUTTONUP)
					continue;
				const int index = hit(event.mouse);
				if (index >= 0)
					ok = choose(index);
				else if (!Common::Rect(144, 0, 480, 450).contains(event.mouse - origin))
					done = true;
				if (!ok || done || solved())
					break;
			}
			if (!ok || !animateSide(left, leftFrame) || !animateSide(right, rightFrame)) {
				ok = false;
				break;
			}
			const int index = hit(_eventMan->getMousePos());
			if (held == kEmpty) {
				if (index >= 0)
					mouse.select(9);
				else
					mouse.showDefault();
			}
			mouse.advance(_system->getMillis());
			paint();
			_system->delayMillis(10);
		}
	}
	_mixer->stopHandle(effects);
	if (!ok || shouldQuit())
		return false;
	if (held != kEmpty) {
		auto empty = Common::find(board.begin(), board.end(), kEmpty);
		if (empty == board.end())
			return false;
		*empty = held;
	}
	if (solved())
		flags[resultFlag] = true;
	_doorSymbols = Common::move(board);
	return true;
}

bool BlackDahliaEngine::showMuseumDrawers(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                         uint16 flag, bool verifyOnly) {
	const auto package = section.join(Common::Path("PUZZLE/P21/PUZZLE.PL"));
	constexpr uint kDrawers = 11;
	constexpr uint kSides = 4;
	Image::PCXDecoder backgrounds[kSides], centre;
	Graphics::ManagedSurface doors[kSides][kDrawers + 1];
	const auto loadPcx = [&](const Common::String &name, Image::PCXDecoder &image) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(openPuzzleMember(data, package, name));
		return stream && loadSceneImage(*stream, image) && image.getSurface()->w == 600 &&
		       image.getSurface()->h <= 452 && image.getSurface()->format.bytesPerPixel == 1;
	};
	if (!loadPcx("P21_CNTR.PCX", centre))
		return false;
	for (uint side = 0; side < kSides; ++side) {
		if (!loadPcx(Common::String::format("P21_V%u.PCX", side), backgrounds[side]))
			return false;
		for (uint drawer = 0; drawer <= kDrawers; ++drawer) {
			const auto name = Common::String::format("P21_V%u%u.BBM", side, drawer);
			Common::ScopedPtr<Common::SeekableReadStream> stream(openPuzzleMember(data, package, name));
			if (!stream || !loadPaddedPbm(*stream, doors[side][drawer]))
				return false;
		}
	}
	// The native table at 0x497b40 stores y then x for each face of the case.
	static const Common::Point origins[kSides][kDrawers + 1] = {
		{{355, 179}, {324, 197}, {240, 203}, {103, 196}, {61, 175}, {77, 149},
		 {130, 120}, {198, 101}, {269, 96}, {318, 100}, {347, 121}, {268, 157}},
		{{313, 116}, {340, 130}, {355, 155}, {354, 187}, {322, 203}, {242, 211},
		 {110, 204}, {59, 187}, {75, 159}, {125, 133}, {198, 113}, {263, 166}},
		{{136, 126}, {202, 109}, {271, 104}, {319, 107}, {347, 127}, {364, 153},
		 {362, 185}, {325, 203}, {242, 210}, {104, 202}, {60, 182}, {269, 162}},
		{{102, 203}, {64, 190}, {78, 160}, {132, 132}, {203, 114}, {267, 111},
		 {315, 115}, {344, 133}, {359, 156}, {354, 189}, {323, 205}, {264, 166}}
	};
	const Common::Point pictureOrigin(15, 20);
	const Common::Rect clockwise(15, 384, 315, 470);
	const Common::Rect counterclockwise(316, 384, 616, 470);
	const Common::Rect drawerFront(15, 20, 614, 396);
	const Common::Rect drawerExit(15, 397, 614, 480);
	constexpr int kNoControl = -1, kNextSide = 12, kPreviousSide = 13;
	uint side = 3;
	int closeup = -1;
	bool opened[kDrawers] = {};
	bool recordOrder = true;
	Common::Array<byte> order;
	Graphics::ManagedSurface frame(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;

	const auto draw = [&](const Image::PCXDecoder &image, bool displayDrawers) {
		frame.clear(0);
		frame.blitFrom(*image.getSurface(), pictureOrigin);
		if (displayDrawers) {
			for (uint drawer = 0; drawer < kDrawers; ++drawer) {
				if (opened[drawer])
					frame.transBlitFrom(doors[side][drawer], origins[side][drawer] + pictureOrigin, 255);
			}
		}
		_system->getPaletteManager()->setPalette(image.getPalette());
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto targetAt = [&](const Common::Point &pos) {
		if (clockwise.contains(pos))
			return kNextSide;
		if (counterclockwise.contains(pos))
			return kPreviousSide;
		for (int drawer = kDrawers; drawer >= 0; --drawer) {
			const auto &mask = doors[side][drawer];
			const auto local = pos - origins[side][drawer] - pictureOrigin;
			if (Common::Rect(mask.w, mask.h).contains(local) &&
			    *static_cast<const byte *>(mask.getBasePtr(local.x, local.y)) != 255)
				return drawer;
		}
		return kNoControl;
	};
	const auto displayClip = [&](int drawer, bool opening, bool animated) {
		const auto name = Common::String::format("P21_%c%d.SMK", opening ? 'O' : 'C', drawer);
		auto *stream = openPuzzleMember(data, package, name);
		Video::SmackerDecoder decoder;
		if (!stream || !decoder.loadStream(stream) || decoder.getWidth() != 600 || decoder.getHeight() != 452)
			return false;
		if (!animated) {
			const auto *picture = decoder.decodeNextFrame();
			if (!picture)
				return false;
			_system->getPaletteManager()->setPalette(decoder.getPalette(), 0, 256);
			_system->copyRectToScreen(picture->getPixels(), picture->pitch, pictureOrigin.x, pictureOrigin.y, picture->w, picture->h);
			_system->updateScreen();
			return true;
		}
		auto *audioFile = openPuzzleMember(data, package, opening ? "P21_OPEN.WAV" : "P21_CLSE.WAV");
		auto *sound = audioFile ? Audio::makeWAVStream(audioFile, DisposeAfterUse::YES) : nullptr;
		if (!sound)
			return false;
		_mixer->playStream(Audio::Mixer::kSFXSoundType, nullptr, sound);
		decoder.start();
		while (!decoder.endOfVideo() && !shouldQuit()) {
			updateSceneMusic();
			Common::Event event;
			while (_eventMan->pollEvent(event)) {}
			if (decoder.needsUpdate()) {
				const auto *picture = decoder.decodeNextFrame();
				if (!picture)
					return false;
				_system->getPaletteManager()->setPalette(decoder.getPalette(), 0, 256);
				_system->copyRectToScreen(picture->getPixels(), picture->pitch, pictureOrigin.x, pictureOrigin.y, picture->w, picture->h);
				_system->updateScreen();
			}
			_system->delayMillis(5);
		}
		return !shouldQuit();
	};
	const auto toggleDrawer = [&](uint drawer) {
		if (!opened[drawer] && drawer == 10 && !flags.getValOrDefault(360)) {
			const auto hint = section.join(Common::Path("PUZZLE/P21/JP223B.TSH"));
			if (!playSceneMovie(data, hint))
				return false;
			flags[360] = true;
		}
		const bool opening = !opened[drawer];
		if (!displayClip(drawer, opening, true))
			return false;
		opened[drawer] = opening;
		if (!opening)
			recordOrder = false;
		else if (recordOrder)
			order.push_back(drawer);
		if (Common::find(opened, opened + kDrawers, true) == opened + kDrawers) {
			order.clear();
			recordOrder = true;
		}
		static const byte solution[] = {4, 6, 9, 10, 7, 2, 3, 5, 0, 1, 8};
		if (recordOrder && order.size() == ARRAYSIZE(solution) && memcmp(order.data(), solution, sizeof(solution)) == 0)
			flags[flag] = true;
		return true;
	};

	draw(backgrounds[side], true);
	if (verifyOnly) {
		if (!toggleDrawer(0) || !toggleDrawer(1) || !toggleDrawer(0) || !toggleDrawer(1) ||
		    !recordOrder || !order.empty() || flags.getValOrDefault(flag))
			return false;
		for (uint drawer : {4, 6, 9, 10, 7, 2, 3, 5, 0, 1, 8}) {
			bool reachable = false;
			for (uint view = 0; view < kSides && !reachable; ++view) {
				side = view;
				const auto origin = origins[view][drawer] + pictureOrigin;
				for (int y = 0; y < doors[view][drawer].h && !reachable; ++y) {
					for (int x = 0; x < doors[view][drawer].w; ++x) {
						if (targetAt(origin + Common::Point(x, y)) == int(drawer)) {
							reachable = true;
							break;
						}
					}
				}
			}
			if (!reachable || !toggleDrawer(drawer))
				return false;
		}
		debug(1, "Black Dahlia: verified P21's reset and the original drawer order");
		return flags.getValOrDefault(flag);
	}

	while (!flags.getValOrDefault(flag) && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				if (closeup < 0)
					return true;
				closeup = -1;
				draw(backgrounds[side], true);
				continue;
			}
			if (event.type == Common::EVENT_MOUSEMOVE) {
				const int target = closeup < 0 ? targetAt(event.mouse) : closeup;
				if (target < 0)
					mouse.showDefault();
				else
					mouse.select(target == kNextSide ? 2 : target == kPreviousSide ? 1 :
					             closeup >= 0 && !drawerFront.contains(event.mouse) ? 11 : 9);
			}
			if (event.type != Common::EVENT_LBUTTONUP)
				continue;
			if (closeup == int(kDrawers) || (closeup >= 0 && drawerExit.contains(event.mouse))) {
				closeup = -1;
				draw(backgrounds[side], true);
			} else if (closeup >= 0) {
				if (drawerFront.contains(event.mouse) && !toggleDrawer(closeup))
					return false;
			} else {
				const int target = targetAt(event.mouse);
				if (target == kNextSide || target == kPreviousSide) {
					side = (side + (target == kNextSide ? 1 : kSides - 1)) % kSides;
					draw(backgrounds[side], true);
				} else if (target >= 0) {
					closeup = target;
					if (target == int(kDrawers))
						draw(centre, false);
					else if (!displayClip(target, !opened[target], false))
						return false;
				}
			}
			if (flags.getValOrDefault(flag))
				break;
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return !shouldQuit();
}

bool BlackDahliaEngine::showSealLock(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                    uint16 flag, bool verifyOnly) {
	const auto package = section.join(Common::Path("PUZZLE/P22/PUZZLE.PL"));
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P22_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !loadSceneImage(*backgroundFile, background))
		return false;
	const auto *base = background.getSurface();
	if (base->w != 600 || base->h != 452 || base->format.bytesPerPixel != 1)
		return false;

	const auto loadSprite = [&](const Common::String &name, Graphics::ManagedSurface &sprite) {
		Common::ScopedPtr<Common::SeekableReadStream> stream(openPuzzleMember(data, package, name));
		if (stream && loadPaddedPbm(*stream, sprite))
			return true;
		warning("Black Dahlia: could not load seal sprite %s", name.c_str());
		return false;
	};
	Graphics::ManagedSurface open, slot, masks[5], rings[5][4], pieces[2][4][4];
	if (!loadSprite("P22_OPEN.BBM", open) || !loadSprite("P22_SLOT.BBM", slot))
		return false;
	for (uint ring = 0; ring < ARRAYSIZE(rings); ++ring) {
		if (!loadSprite(Common::String::format("P22_HS%u.BBM", ring), masks[ring]))
			return false;
		for (uint phase = 0; phase < 4; ++phase) {
			if (!loadSprite(Common::String::format("P22_R%u%u.BBM", ring + 1, phase + 1), rings[ring][phase]))
				return false;
		}
	}
	for (uint type = 0; type < 2; ++type) {
		for (uint color = 0; color < 4; ++color) {
			for (uint side = 0; side < 4; ++side) {
				if (!loadSprite(Common::String::format("P22_B%u%u%u.BBM", type + 1, color + 1, side + 1),
				                pieces[type][color][side]))
					return false;
			}
		}
	}

	const Common::Point maskOrigins[] = {{150, 99}, {162, 121}, {179, 145}, {193, 169}, {208, 196}};
	const Common::Point ringOrigins[] = {{146, 94}, {163, 119}, {174, 137}, {189, 158}, {207, 185}};
	const Common::Point pieceOrigins[] = {{297, 314}, {347, 313}, {337, 348}, {296, 358}};
	const uint paintOrder[] = {2, 3, 1, 0};

	// Columns store the front piece first. Ten through thirteen are the seal pieces.
	Common::Array<int> columns[] = {{0, 10, 11}, {1, 12}, {2}, {3, 13}};
	uint rotation = 0;
	const auto targetAt = [&](const Common::Point &point) {
		for (uint i = 0; i < ARRAYSIZE(masks); ++i) {
			const auto local = point - maskOrigins[i];
			if (Common::Rect(masks[i].w, masks[i].h).contains(local) &&
			    *static_cast<const byte *>(masks[i].getBasePtr(local.x, local.y)) != 255)
				return int(i);
		}
		return -1;
	};

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	Graphics::ManagedSurface surface(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	const auto draw = [&](int dragged = -1, int distance = 0) {
		surface.clear(0);
		surface.blitFrom(*base, Common::Point(20, 14));
		if (dragged >= 0 && distance) {
			const int phase = CLIP(distance / 20 + (distance < 0 ? 3 : 0), 0, 3);
			surface.transBlitFrom(rings[dragged][phase], ringOrigins[dragged], 255);
		}
		surface.transBlitFrom(open, Common::Point(291, 313), 255);
		surface.transBlitFrom(slot, Common::Point(268, 229), 255);
		for (int row = 4; row >= 0; --row) {
			for (uint side : paintOrder) {
				const auto &column = columns[(side + rotation) % 4];
				if (uint(row) >= column.size() || column[row] < 0)
					continue;
				const int piece = column[row];
				const Common::Point origin = pieceOrigins[side] - Common::Point(13 * row, 16 * row);
				surface.transBlitFrom(pieces[piece / 10][piece % 10][side], origin, 255);
			}
		}
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->copyRectToScreen(surface.getPixels(), surface.pitch, 0, 0, surface.w, surface.h);
		_system->updateScreen();
	};
	Audio::SoundHandle movement;
	const auto operate = [&](int control, int distance) {
		if (control < 0 || ABS(distance) < 40)
			return true;
		const char *sound;
		if (control == 0) {
			const uint step = distance > 0 ? 3 : 1;
			const int front[] = {columns[0][0], columns[1][0], columns[2][0], columns[3][0]};
			for (uint i = 0; i < 4; ++i)
				columns[i][0] = front[(i + 4 - step) % 4];
			rotation = (rotation + step) % 4;
			sound = "P22_ROT.WAV";
		} else {
			auto &column = columns[(rotation + control - 1) % 4];
			if (distance > 0 && column.front() >= 0)
				column.insert_at(0, -1);
			else if (distance < 0 && column.front() < 0 && column.size() > 1)
				column.remove_at(0);
			else
				return true;
			sound = "P22_SLID.WAV";
		}
		_mixer->stopHandle(movement);
		auto *stream = openPuzzleMember(data, package, sound);
		auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (!wave)
			return false;
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &movement, wave);
		const int first = columns[0][0];
		if (first >= 10 && first <= 13 && columns[1][0] == 10 + (first - 9) % 4 &&
		    columns[2][0] == 10 + (first - 8) % 4 && columns[3][0] == 10 + (first - 7) % 4)
			flags[flag] = true;
		return true;
	};
	draw();
	if (verifyOnly) {
		Common::Point hit[5];
		for (uint i = 0; i < ARRAYSIZE(hit); ++i) {
			hit[i] = Common::Point(-1, -1);
			for (int y = 0; y < masks[i].h && hit[i].x < 0; ++y) {
				for (int x = 0; x < masks[i].w; ++x) {
					const auto point = maskOrigins[i] + Common::Point(x, y);
					if (targetAt(point) == int(i)) {
						hit[i] = point;
						break;
					}
				}
			}
			if (hit[i].x < 0)
				return false;
		}
		if (!operate(targetAt(hit[0]), 30) || rotation != 0 || flags.getValOrDefault(flag))
			return false;
		const Common::Point moves[] = {
			{3, 50}, {0, 50}, {4, 50}, {0, 50}, {1, 50}, {0, 50},
			{2, 50}, {3, -50}, {4, -50}, {0, 50}, {1, -50}, {2, -50}
		};
		for (uint i = 0; i < ARRAYSIZE(moves); ++i) {
			if (!operate(targetAt(hit[moves[i].x]), moves[i].y) ||
			    flags.getValOrDefault(flag) != (i == ARRAYSIZE(moves) - 1))
				return false;
			draw();
		}
		debug(1, "Black Dahlia: verified the P22 seal through its original ring controls");
		return true;
	}

	int dragged = -1;
	int startX = 0;
	while (!flags.getValOrDefault(flag) && !shouldQuit()) {
		updateSceneMusic();
		const int hover = targetAt(_eventMan->getMousePos());
		if (hover < 0 && dragged < 0)
			mouse.showDefault();
		else if (!mouse.select(9))
			return false;
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return true;
			if (event.type == Common::EVENT_LBUTTONDOWN) {
				dragged = targetAt(event.mouse);
				startX = event.mouse.x;
			} else if (event.type == Common::EVENT_MOUSEMOVE && dragged >= 0) {
				draw(dragged, event.mouse.x - startX);
			} else if (event.type == Common::EVENT_LBUTTONUP && dragged >= 0) {
				if (!operate(dragged, event.mouse.x - startX))
					return false;
				dragged = -1;
				draw();
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return !shouldQuit();
}

bool BlackDahliaEngine::showSafeDial(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                    uint16 flag, bool verifyOnly) {
	const auto package = section.join(Common::Path("PUZZLE/P11/PUZZLE.PL"));
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P11_BG.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> maskFile(openPuzzleMember(data, package, "HANDLE.BBM"));
	Image::PCXDecoder background;
	Image::IFFDecoder mask;
	if (!backgroundFile || !maskFile || !loadSceneImage(*backgroundFile, background) || !mask.loadStream(*maskFile) ||
	    !mask.getSurface() || mask.getSurface()->w != 334 || mask.getSurface()->h != 66 ||
	    mask.getSurface()->format.bytesPerPixel != 1 || mask.getHeader()->masking != 2)
		return false;
	const auto *base = background.getSurface();
	if (base->w != 600 || base->h != 450 || base->format.bytesPerPixel != 1)
		return false;

	Video::SmackerDecoder decoder;
	constexpr int kPositions = 60;
	auto *dialStream = openPuzzleMember(data, package, "P11_DIAL.SMK");
	if (!dialStream || !decoder.loadStream(dialStream) || decoder.getFrameCount() != kPositions ||
	    decoder.getWidth() != 92 || decoder.getHeight() != 116)
		return false;
	Graphics::ManagedSurface dial[kPositions];
	for (auto &frame : dial) {
		const auto *surface = decoder.decodeNextFrame();
		if (!surface || surface->format.bytesPerPixel != 1)
			return false;
		frame.copyFrom(*surface);
	}

	const Common::Rect increase(405, 170, 505, 325);
	const Common::Rect decrease(506, 170, 606, 325);
	const auto *maskImage = mask.getSurface();
	const Common::Rect handle(15, 213, 15 + maskImage->w, 213 + maskImage->h);
	const uint32 transparent = mask.getHeader()->transparentColor;
	enum Control { kNone, kIncrease, kDecrease, kHandle };
	const auto targetAt = [&](const Common::Point &point) {
		if (increase.contains(point))
			return kIncrease;
		if (decrease.contains(point))
			return kDecrease;
		if (handle.contains(point) &&
		    *static_cast<const byte *>(maskImage->getBasePtr(point.x - handle.left, point.y - handle.top)) != transparent)
			return kHandle;
		return kNone;
	};

	enum Phase { kFirstNumber, kSecondNumber, kThirdNumber };
	Phase phase = kFirstNumber;
	int position = 0;
	int previous = -1;
	int first = -1;
	int second = -1;
	uint passes = 0;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto draw = [&]() {
		_system->getPaletteManager()->setPalette(background.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(base->getPixels(), base->pitch, 15, 20, base->w, base->h);
		const auto &frame = dial[position];
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 466, 173, frame.w, frame.h);
		_system->updateScreen();
	};
	Audio::SoundHandle clickSound;
	const auto operate = [&](Control control) {
		if (control == kNone)
			return true;
		_mixer->stopHandle(clickSound);
		auto *stream = openPuzzleMember(data, package, control == kHandle ? "HANDLE.WAV" : "LOCK.WAV");
		auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (!wave)
			return false;
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &clickSound, wave);

		// The native counter records the position immediately before reversal.
		if (control != kHandle) {
			position = (position + (control == kIncrease ? 1 : kPositions - 1)) % kPositions;
			draw();
		}
		switch (phase) {
		case kFirstNumber:
			if (control == kIncrease) {
				first = previous;
				phase = kSecondNumber;
			} else if (control == kDecrease) {
				previous = position;
			}
			break;
		case kSecondNumber:
			if (control == kDecrease) {
				if (passes == 1) {
					second = previous;
					phase = kThirdNumber;
				} else {
					phase = kFirstNumber;
				}
				passes = 0;
			} else if (control == kIncrease) {
				if (position == first)
					++passes;
				previous = position;
			}
			break;
		case kThirdNumber:
			if (control == kDecrease) {
				if (position == second)
					++passes;
				previous = position;
			} else if (control == kIncrease) {
				phase = kFirstNumber;
				passes = 0;
			} else if (!passes && first == 19 && second == 6 && position == 33) {
				// The native executable compares the zero-based values at 0x41f13e.
				flags[flag] = true;
			}
			break;
		}
		return true;
	};
	draw();
	if (verifyOnly) {
		Common::Point handlePoint(-1, -1);
		for (int y = handle.top; y < handle.bottom && handlePoint.x < 0; ++y) {
			for (int x = handle.left; x < handle.right; ++x) {
				if (targetAt(Common::Point(x, y)) == kHandle) {
					handlePoint = Common::Point(x, y);
					break;
				}
			}
		}
		const auto backward = targetAt(Common::Point(530, 240));
		const auto forward = targetAt(Common::Point(440, 240));
		const auto pull = targetAt(handlePoint);
		const auto turns = [&](Control control, int count) {
			for (int i = 0; i < count; ++i) {
				if (!operate(control))
					return false;
			}
			return true;
		};
		if (backward != kDecrease || forward != kIncrease || pull != kHandle ||
		    !operate(pull) || !operate(backward) || position != 59 ||
		    !turns(backward, 40) || position != 19 || !turns(forward, 47) || position != 6 ||
		    !turns(backward, 33) || position != 33 || !operate(pull) || flags.getValOrDefault(flag) ||
		    !turns(backward, 14) || position != 19 || !turns(forward, 107) || position != 6 ||
		    !turns(backward, 33) || position != 33 || !operate(pull) || !flags.getValOrDefault(flag))
			return false;
		debug(1, "Black Dahlia: verified P11 wrapping, rejected a missed revolution and unlocked the safe");
		return true;
	}

	while (!flags.getValOrDefault(flag) && !shouldQuit()) {
		updateSceneMusic();
		const Control hover = targetAt(_eventMan->getMousePos());
		if (hover == kNone)
			mouse.showDefault();
		else if (!mouse.select(hover == kHandle ? 9 : hover == kIncrease ? 1 : 2))
			return false;
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return true;
			if (event.type == Common::EVENT_LBUTTONUP && !operate(targetAt(event.mouse)))
				return false;
			if (flags.getValOrDefault(flag))
				break;
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return !shouldQuit();
}

bool BlackDahliaEngine::showTurnKey(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                   uint16 flag, bool verifyOnly) {
	const auto package = section.join(Common::Path("PUZZLE/P15/PUZZLE.PL"));
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P15_BG.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> maskFile(openPuzzleMember(data, package, "HOTSPOT1.BBM"));
	Image::PCXDecoder background;
	Image::IFFDecoder mask, positions[6];
	if (!backgroundFile || !maskFile || !loadSceneImage(*backgroundFile, background) || !mask.loadStream(*maskFile) ||
	    !mask.getSurface() || mask.getSurface()->w != 102 || mask.getSurface()->h != 185)
		return false;
	for (uint i = 0; i < ARRAYSIZE(positions); ++i) {
		Common::ScopedPtr<Common::SeekableReadStream> file(
		    openPuzzleMember(data, package, Common::String::format("P15_POS%u.BBM", i)));
		if (!file || !positions[i].loadStream(*file) || !positions[i].getSurface() ||
		    positions[i].getHeader()->masking != 2 || positions[i].getHeader()->transparentColor != 255)
			return false;
	}
	const auto *base = background.getSurface();
	if (base->w != 600 || base->h != 452 || base->format.bytesPerPixel != 1)
		return false;
	const Common::Rect left(140, 255, 280, 352);
	const Common::Rect right(280, 255, 420, 352);
	const Common::Rect handle(186, 280, 266, 465);
	const auto targetAt = [&](const Common::Point &point) {
		if (handle.contains(point) &&
		    *static_cast<const byte *>(mask.getSurface()->getBasePtr(point.x - handle.left, point.y - handle.top)) != 255)
			return 2;
		return left.contains(point) ? 0 : right.contains(point) ? 1 : -1;
	};

	// The three controls select their next positions from the table at 0x497aa0.
	static const byte transitions[3][6] = {{99, 0, 1, 99, 3, 4}, {1, 2, 99, 4, 5, 99}, {3, 4, 5, 0, 1, 2}};
	static const byte solution[9] = {1, 4, 3, 0, 1, 2, 5, 4, 1};
	byte position = 1;
	Common::Array<byte> history{position};
	Graphics::ManagedSurface frame(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto draw = [&]() {
		_system->getPaletteManager()->setPalette(background.getPalette());
		frame.clear(0);
		frame.blitFrom(*base, Common::Point(20, 14));
		frame.transBlitFrom(*positions[position].getSurface(), Common::Point(80, 254), 255);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	const auto turn = [&](int control) {
		if (control < 0 || transitions[control][position] == 99)
			return true;
		const byte next = transitions[control][position];
		const char *sound = control != 2 ? "LOCK1.WAV" : next >= 3 ? "LOCK3.WAV" : "LOCK2.WAV";
		auto *stream = openPuzzleMember(data, package, sound);
		auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (!wave)
			return false;
		_mixer->playStream(Audio::Mixer::kSFXSoundType, nullptr, wave);
		position = next;
		if (history.size() == ARRAYSIZE(solution))
			history.remove_at(0);
		history.push_back(position);
		if (history.size() == ARRAYSIZE(solution) && memcmp(history.data(), solution, sizeof(solution)) == 0)
			flags[flag] = true;
		draw();
		return true;
	};
	draw();
	if (verifyOnly) {
		Common::Point handlePoint(-1, -1);
		for (int y = handle.top; y < handle.bottom && handlePoint.x < 0; ++y) {
			for (int x = handle.left; x < handle.right; ++x) {
				if (targetAt(Common::Point(x, y)) == 2) {
					handlePoint = Common::Point(x, y);
					break;
				}
			}
		}
		const Common::Point leftPoint(150, 260), rightPoint(300, 260);
		if (handlePoint.x < 0 || !turn(targetAt(leftPoint)) || position != 0 ||
		    !turn(targetAt(leftPoint)) || position != 0 || !turn(targetAt(rightPoint)) || position != 1 ||
		    flags.getValOrDefault(flag))
			return false;
		const Common::Point moves[] = {handlePoint, leftPoint, handlePoint, rightPoint, rightPoint, handlePoint, leftPoint, handlePoint};
		for (const auto &point : moves) {
			if (!turn(targetAt(point)))
				return false;
		}
		return flags.getValOrDefault(flag);
	}
	while (!flags.getValOrDefault(flag) && !shouldQuit()) {
		updateSceneMusic();
		const int hover = targetAt(_eventMan->getMousePos());
		if (hover < 0)
			mouse.showDefault();
		else if (!mouse.select(hover == 2 ? (position < 3 ? 6 : 7) : hover + 1))
			return false;
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return true;
			if (event.type == Common::EVENT_LBUTTONUP && !turn(targetAt(event.mouse)))
				return false;
			if (flags.getValOrDefault(flag))
				break;
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return !shouldQuit();
}

bool BlackDahliaEngine::showDresserLock(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                       const AgesBlock &detail, bool verifyOnly, uint depth) {
	Image::PCXDecoder image;
	if (!loadSceneImage(data, section.appendComponent(detail.media), image))
		return false;
	const auto *frame = image.getSurface();
	const Common::Point origin((kWidth - frame->w) / 2, (kHeight - frame->h) / 2);
	const auto show = [&] {
		_system->getPaletteManager()->setPalette(image.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(frame->getPixels(), frame->pitch, origin.x, origin.y, frame->w, frame->h);
		_system->updateScreen();
	};
	const auto use = [&](uint16 item) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		const auto signal = inventorySignal(data, item, detail.name, flags, scenes);
		if (!flags.getValOrDefault(item) || signal.empty())
			return false;
		flags[item + 60] = true;
		AgesEntryResult result;
		AgesCall command, child;
		if (!script.executeSignal(detail, signal, 0, flags, scenes, result, &command) ||
		    command.kind != AgesCall::kCommand || result.actions.size() != 2 ||
		    result.actions[0].kind != AgesEntryAction::kPlayMovie || result.actions[1].kind != AgesEntryAction::kTurnKey)
			return false;
		const auto opening = resolveDiscFile(data, section, listDiscSections(data), result.actions[0].media, true);
		if (opening.empty() || !playSceneMovie(data, opening) ||
		    !showTurnKey(data, section, flags, result.actions[1].first, verifyOnly) ||
		    !script.resumeCall(detail, command, flags, scenes, result, &child))
			return false;
		if (child.kind == AgesCall::kDetail) {
			const auto *tooth = script.findDetail(child.target);
			if (!tooth)
				return false;
			int paletteSteps = -1;
			for (const auto &action : result.actions) {
				if (action.kind == AgesEntryAction::kBlackPalette)
					paletteSteps = action.first;
				else if (action.kind != AgesEntryAction::kClearScreen)
					return false;
			}
			if (paletteSteps >= 0)
				fadePaletteToBlack(paletteSteps);
			_system->fillScreen(0);
			AgesFlags previousFlags = Common::move(_flags);
			AgesSceneFlags previousScenes = Common::move(_sceneFlags);
			_flags = Common::move(flags);
			_sceneFlags = Common::move(scenes);
			const Common::Point verify(0, 0);
			const bool opened = showScriptDetail(data, section, script, *tooth, verifyOnly ? &verify : nullptr, depth + 1);
			flags = Common::move(_flags);
			scenes = Common::move(_sceneFlags);
			_flags = Common::move(previousFlags);
			_sceneFlags = Common::move(previousScenes);
			if (!opened || !script.resumeCall(detail, child, flags, scenes, result))
				return false;
		}
		if (result.actions.empty() || result.actions.back().kind != AgesEntryAction::kCloseDetail)
			return false;
		_flags = Common::move(flags);
		_sceneFlags = Common::move(scenes);
		return true;
	};
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	show();
	if (verifyOnly)
		return use(119);
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return true;
			if (event.type == Common::EVENT_LBUTTONUP) {
				for (const auto &exit : detail.events) {
					if (script.getHotspotBounds(exit, true).contains(event.mouse.x - origin.x, event.mouse.y - origin.y))
						return true;
				}
			}
			if (requestDetailInventory(data, event)) {
				const uint16 item = chooseInventoryItem(data, _flags, detail.name);
				if (item && use(item))
					return true;
				if (item && !shouldQuit())
					playInventoryRejection(data);
				show();
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::verifyDresserLock(Common::FSDirectory &data, bool takeKey) {
	const auto section = readDiscSection(data, 3);
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C16A.AEX"), script))
		return false;
	const auto *lock = script.findDetail(0x0d58);
	if (takeKey) {
		const AgesPanorama bedroom{Common::Path("BDAHLIA/SCRIPT/C16A.AEX"), section.appendComponent("C16S2.PCX"), 0x0b90};
		const auto *view = findView(script, &bedroom, bedroom.media);
		ViewInteractionState state;
		const uint floorboard = 2;
		state.enabled[floorboard] = true;
		if (!view || !runViewCalls(data, section, script, *view, floorboard, state, {}, true) ||
		    !_flags.getValOrDefault(118) || _flags.getValOrDefault(119) ||
		    !inspectInventoryDocument(data, 118, true) || !_flags.getValOrDefault(119)) {
			warning("Black Dahlia: could not recover the strongbox and retrieve its key");
			return false;
		}
	} else {
		_flags[119] = true;
	}
	if (!lock || !showDresserLock(data, section, script, *lock, true, 0) || !_flags.getValOrDefault(224) ||
	    !_flags.getValOrDefault(112) || !inventorySignal(data, 119, lock->name, _flags, _sceneFlags).empty()) {
		warning("Black Dahlia: could not open the dresser and recover the wolf tooth");
		return false;
	}
	debug(1, "Black Dahlia: verified P15’s invalid turn, solution and original wolf tooth collection");
	return true;
}

static bool hitsEncounterMask(const Graphics::Surface &mask, const Common::Point &click, const Common::Rect &frame) {
	if (!frame.contains(click))
		return false;
	const int x = (click.x - frame.left) / 2;
	const int y = (click.y - frame.top) / 2;
	return x < mask.w && y < mask.h && *static_cast<const byte *>(mask.getBasePtr(x, y)) == 0x20;
}

bool BlackDahliaEngine::applyEncounterAction(Common::FSDirectory &data, const Common::Path &section,
                                             const AgesEntryAction &action, EncounterAudio &sound) {
	switch (action.kind) {
	case AgesEntryAction::kPlayMovie: {
		const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
		return !path.empty() && playSceneMovie(data, path, nullptr, action.subtitle);
	}
	case AgesEntryAction::kPlaySample:
	case AgesEntryAction::kPlayLoop: {
		const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, false);
		auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
		auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (!wave)
			return false;
		const bool loop = action.kind == AgesEntryAction::kPlayLoop;
		auto &handle = loop ? sound.steam : sound.shot;
		_mixer->stopHandle(handle);
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &handle, loop ? Audio::makeLoopingAudioStream(wave, 0) : wave,
		                   -1, action.first ? action.first * Audio::Mixer::kMaxChannelVolume / 100 : Audio::Mixer::kMaxChannelVolume);
		return true;
	}
	case AgesEntryAction::kStopSample:
		if (action.media.equalsIgnoreCase("c10mus.wav")) {
			_mixer->stopHandle(_sceneAmbient);
			_sceneAmbientPath.clear();
		} else if (action.media.equalsIgnoreCase("c10steam.wav")) {
			_mixer->stopHandle(sound.steam);
		}
		return true;
	case AgesEntryAction::kFillRectangle:
		_system->fillScreen(action.bounds, action.first);
		return true;
	case AgesEntryAction::kBlackPalette:
		fadePaletteToBlack(action.first);
		return true;
	case AgesEntryAction::kClearScreen:
		_system->fillScreen(action.first);
		return true;
	case AgesEntryAction::kSetSubtitle:
		setSubtitleTiming(action.first);
		return true;
	default:
		return false;
	}
}

bool BlackDahliaEngine::moveEncounter(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
                                      AgesEntryResult result, AgesFlags &flags, AgesSceneFlags &scenes, AgesPanorama &next,
                                      EncounterAudio &sound, const Graphics::Surface *source) {
	const auto section = current.media.getParent();
	int horizontal = 0;
	int vertical = -1;
	for (uint transfers = 0; transfers < 4 && !shouldQuit(); ++transfers) {
		bool returned = false;
		for (const auto &action : result.actions) {
			switch (action.kind) {
			case AgesEntryAction::kSetCentering: {
				if (!source || source->w < kWidth)
					return false;
				const int column = int(action.second) - kWidth / 2;
				const int offset = (column % source->w + source->w) % source->w;
				presentPanorama(*source, offset, nullptr, action.first);
				break;
			}
			case AgesEntryAction::kSetNextNode:
				horizontal = int(action.second) - kWidth / 2;
				vertical = action.first;
				break;
			case AgesEntryAction::kEmergencySave:
			case AgesEntryAction::kSetExitSave:
			case AgesEntryAction::kUnloadCursor:
				// N1 saved the checkpoint on entry. The cursor is scoped to the node.
				break;
			case AgesEntryAction::kSetCursor:
				if (action.first != 0)
					return false;
				break;
			case AgesEntryAction::kEndGame:
				next = {};
				returned = true;
				break;
			case AgesEntryAction::kReturnToCaller:
				returned = true;
				break;
			default:
				if (!applyEncounterAction(data, section, action, sound)) {
					warning("Black Dahlia: could not play encounter action %u in %s",
					        uint(action.kind), current.media.baseName().c_str());
					return false;
				}
			}
		}
		if (shouldQuit())
			return true;
		if (returned)
			return true;
		if (!result.script.empty()) {
			Common::Array<Audio::SoundHandle> samples;
			const bool transferred = runScriptChain(data, result.script, result.entry, "c10b", section, flags, scenes, next, samples);
			if (!transferred) {
				for (auto &sample : samples)
					_mixer->stopHandle(sample);
			}
			return transferred;
		}
		if (!result.view)
			return false;
		const auto &block = *result.view;
		if (block.kind == 2) {
			if (!script.executeEntry(block.name, {}, flags, scenes, result))
				return false;
			continue;
		}
		const auto media = resolveDiscFile(data, section, listDiscSections(data), block.media, false);
		if (media.empty())
			return false;
		next = {current.script, media, block.offset, horizontal};
		next.verticalOffset = vertical;
		_flags = Common::move(flags);
		_sceneFlags = Common::move(scenes);
		return true;
	}
	return shouldQuit();
}

bool BlackDahliaEngine::visitEncounter(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
                                       const AgesBlock &view, AgesPanorama &next, int testShot, const Common::Point *testClick) {
	const auto section = current.media.getParent();
	const bool still = view.kind == 0;
	EncounterAudio sound{_mixer, {}, {}};
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult init;
	if (!script.executeViewInit(view, {}, flags, scenes, init))
		return false;
	ScriptMouse mouse(data);
	uint cursorId = 24;
	for (const auto &action : init.actions) {
		if (action.kind == AgesEntryAction::kSetCursor)
			cursorId = action.first;
		else if (!applyEncounterAction(data, section, action, sound))
			return false;
	}
	const auto *n1 = script.getInitialView("start");
	AgesEntryResult cursorSetup;
	AgesFlags setupFlags;
	AgesSceneFlags setupScenes;
	bool loadedCursor = false;
	if (n1 && script.executeViewInit(*n1, {}, setupFlags, setupScenes, cursorSetup)) {
		for (const auto &action : cursorSetup.actions) {
			if (action.kind != AgesEntryAction::kLoadCursor)
				continue;
			Common::File cursor;
			loadedCursor = isLocalName(action.media, ".bbm") &&
			               cursor.open(section.appendComponent(action.media), data) && mouse.loadCustom(action.first, cursor);
		}
	}
	if (!loadedCursor || !mouse.select(cursorId))
		return false;

	uint activeIndex = 0;
	while (activeIndex < view.events.size() && view.events[activeIndex].kind != 8)
		++activeIndex;
	AgesFlags deadlineFlags = flags;
	AgesSceneFlags deadlineScenes = scenes;
	AgesEntryResult deadlinePlan;
	if (!script.executeViewEvent(view, activeIndex, deadlineFlags, deadlineScenes, deadlinePlan))
		return false;
	uint32 wait = 0;
	uint32 hudAt = 0;
	uint16 maskNumber = 0;
	Common::String hudName;
	Common::Point hudOrigin;
	Common::Array<AgesEntryAction> afterWait;
	for (const auto &action : deadlinePlan.actions) {
		switch (action.kind) {
		case AgesEntryAction::kAimTimedMovie:
			maskNumber = action.first;
			break;
		case AgesEntryAction::kWait:
			wait += uint32(action.first) * 100;
			break;
		case AgesEntryAction::kDrawOverlay:
			hudAt = wait;
			hudName = action.media;
			hudOrigin = Common::Point(ABS(int16(action.first)), ABS(int16(action.second)));
			break;
		default:
			afterWait.push_back(action);
			break;
		}
	}
	deadlinePlan.actions = Common::move(afterWait);

	Image::PCXDecoder backdrop;
	Video::SmackerDecoder movie, masks;
	const Graphics::Surface *background = nullptr;
	if (still) {
		if (!loadSceneImage(data, current.media, backdrop))
			return false;
		background = backdrop.getSurface();
		_system->getPaletteManager()->setPalette(backdrop.getPalette());
	} else {
		movie.setSoundType(Audio::Mixer::kSFXSoundType);
		if (!openSmacker(data, current.media, movie))
			return false;
	}
	const int width = still ? background->w : movie.getWidth();
	const int height = still ? background->h : movie.getHeight();
	if (width <= 0 || height <= 0 || width > kWidth || height > kHeight)
		return false;
	const Common::Rect area((kWidth - width) / 2, (kHeight - height) / 2,
	                        (kWidth + width) / 2, (kHeight + height) / 2);
	const Graphics::Surface *mask = nullptr;
	if (maskNumber) {
		const auto package = section.join(Common::Path("PUZZLE/P9/PUZZLE.PL"));
		auto *stream = openPuzzleMember(data, package, Common::String::format("C10S%uAM.SMK", maskNumber));
		if (!stream || !masks.loadStream(stream) || 2 * masks.getWidth() != width ||
		    2 * masks.getHeight() < height || masks.getFrameCount() < movie.getFrameCount())
			return false;
		// The timed clip uses the HUD position shared by the two preceding views.
		hudName = "bullets.bbm";
		hudOrigin = Common::Point(544, 466);
	}
	Common::File hudFile;
	Image::IFFDecoder hud;
	if (!isLocalName(hudName, ".bbm") || !hudFile.open(section.appendComponent(hudName), data) ||
	    !hud.loadStream(hudFile) || !hud.getSurface() || hud.getHeader()->masking != 2)
		return false;
	const auto *bullets = hud.getSurface();

	const auto hotspotAt = [&](const Common::Point &position) -> int {
		// AGES registers the rectangles against the standard scene window.
		// The separate P9 pixel mask is relative to the centered movie.
		const Common::Point local = position - kSceneHotspotOrigin;
		// In the first shooting views the target is registered after, and
		// lies inside, the broad area that handles missed shots.
		for (uint i = view.events.size(); i > 0; --i) {
			if (script.getHotspotBounds(view.events[i - 1], true).contains(local))
				return i - 1;
		}
		return -1;
	};
	const Common::Rect screenBounds(kWidth, kHeight);
	Graphics::ManagedSurface frame(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	const auto draw = [&](bool showHud) {
		frame.clear(0);
		frame.blitFrom(*background, Common::Point(area.left, area.top));
		if (showHud) {
			int bulletWidth = bullets->w;
			for (uint16 flag = 301; flag <= 306; ++flag) {
				if (flags.getValOrDefault(flag))
					bulletWidth -= 13;
			}
			if (bulletWidth > 0) {
				const Common::Rect remaining(bulletWidth, bullets->h);
				frame.transBlitFrom(*bullets, remaining, hudOrigin, hud.getHeader()->transparentColor);
			}
		}
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, kWidth, kHeight);
		_system->updateScreen();
	};

	const uint32 started = _system->getMillis();
	uint32 stopped = 0;
	bool hudVisible = false;
	bool redraw = true;
	if (!still)
		movie.start();
	while (!shouldQuit()) {
		const uint32 now = _system->getMillis();
		if (!still && movie.endOfVideo()) {
			if (maskNumber) {
				if (!stopped)
					stopped = now;
			} else if (!movie.rewind()) {
				return false;
			}
		}
		if (!still && movie.needsUpdate()) {
			background = movie.decodeNextFrame();
			if (!background)
				return false;
			if (maskNumber && !(mask = masks.decodeNextFrame()))
				return false;
			if (movie.hasDirtyPalette())
				_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
			redraw = true;
		}
		const bool showHud = maskNumber || now - started >= hudAt;
		if (background && (redraw || showHud != hudVisible)) {
			draw(showHud);
			hudVisible = showHud;
			redraw = false;
		}
		if (maskNumber ? (stopped && now - stopped >= wait) : now - started >= wait) {
			movie.stop();
			if (testClick)
				return false;
			return moveEncounter(data, current, script, Common::move(deadlinePlan), deadlineFlags, deadlineScenes, next, sound);
		}

		Common::Point click(-1, -1);
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return !testShot;
			if (event.type == Common::EVENT_LBUTTONUP && !testShot)
				click = event.mouse;
		}
		if (testClick && background && showHud) {
			click = *testClick;
		} else if (testShot > 0 && mask && !stopped) {
			for (int y = area.top; y < area.bottom && click.x < 0; y += 2) {
				for (int x = area.left; x < area.right; x += 2) {
					const Common::Point point(x, y);
					if (hitsEncounterMask(*mask, point, area) && hotspotAt(point) >= 0) {
						click = point;
						break;
					}
				}
			}
		}
		const int hover = hotspotAt(_eventMan->getMousePos());
		const uint selectedCursor = hover < 0 ? cursorId : script.getHotspotCursor(view.events[hover]);
		if (!mouse.select(selectedCursor))
			return false;
		const int hot = screenBounds.contains(click) && background ? hotspotAt(click) : -1;
		if (hot >= 0) {
			AgesEntryResult result;
			AgesCall call;
			if (!script.executeViewEvent(view, hot, flags, scenes, result, &call))
				return false;
			const bool hit = mask && !stopped && hitsEncounterMask(*mask, click, area);
			if (call.kind) {
				if (call.kind != AgesCall::kDetail)
					return false;
				for (const auto &action : result.actions) {
					if (!applyEncounterAction(data, section, action, sound))
						return false;
				}
				const auto *bulletsBlock = script.findDetail(call.target);
				if (!bulletsBlock || !script.executeViewInit(*bulletsBlock, {}, flags, scenes, result) ||
				    result.actions.size() != 2 || result.actions[0].kind != AgesEntryAction::kFillRectangle ||
				    result.actions[1].kind != AgesEntryAction::kCloseDetail ||
				    !script.resumeCall(view, call, flags, scenes, result))
					return false;
				redraw = true;
				if (hit && !result.view && !script.executeSignal(view, "win", 0, flags, scenes, result))
					return false;
			}
			if (result.view) {
				movie.stop();
				if (testClick && testShot < 0 &&
				    (!flags.getValOrDefault(306) || !result.view->name.equalsIgnoreCase("loose")))
					return false;
				return moveEncounter(data, current, script, Common::move(result), flags, scenes, next, sound);
			}
			for (const auto &action : result.actions) {
				if (!applyEncounterAction(data, section, action, sound))
					return false;
			}
		}
		_system->delayMillis(5);
	}
	return true;
}

bool BlackDahliaEngine::verifyEncounter(Common::FSDirectory &data) {
	const auto section = readDiscSection(data, 2);
	const auto scriptPath = Common::Path("BDAHLIA/SCRIPT/C10B.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, scriptPath, script))
		return false;
	AgesScript school;
	AgesFlags arrivalFlags;
	AgesSceneFlags arrivalScenes;
	AgesEntryResult arrival;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C12A.AEX"), school) ||
	    !school.executeEntry({}, "cd2a", arrivalFlags, arrivalScenes, arrival) ||
	    !arrival.view || !arrival.view->media.equalsIgnoreCase("c12s0.smk")) {
		warning("Black Dahlia: could not interpret the C12A entry after CD2A");
		return false;
	}
	const auto exercise = [&](const char *name, const char *media, uint16 offset, int testShot, AgesPanorama &next) {
		const AgesPanorama current{scriptPath, section.appendComponent(media), offset};
		const auto *view = findView(script, &current, current.media);
		if (!view || !view->name.equalsIgnoreCase(name))
			return false;
		for (uint16 flag = 301; flag <= 306; ++flag)
			_flags[flag] = false;
		if (!visitEncounter(data, current, script, *view, next, testShot)) {
			warning("Black Dahlia: could not play encounter branch %s", name);
			return false;
		}
		return true;
	};
	AgesPanorama lost;
	if (!exercise("N3B", "c10s3a.smk", 0x0f41, -1, lost) || !lost.script.empty() || _flags.getValOrDefault(121))
		return false;
	AgesPanorama won;
	if (!exercise("N2B", "c10s2a.ssk", 0x0ce6, 1, won) ||
	    !won.script.baseName().equalsIgnoreCase("c12a.aex") || !_flags.getValOrDefault(121) ||
	    !won.media.baseName().equalsIgnoreCase("c12s0.smk")) {
		warning("Black Dahlia: a hit in the original mask did not advance to C12A (got %s, %s)",
		        won.script.toString().c_str(), won.media.toString().c_str());
		return false;
	}
	debug(1, "Black Dahlia: verified C10B timeout and successful hit into CD2A/C12A");
	return true;
}

bool BlackDahliaEngine::verifyEncounterAmmo(Common::FSDirectory &data) {
	const auto section = readDiscSection(data, 2);
	const AgesPanorama current{Common::Path("BDAHLIA/SCRIPT/C10B.AEX"), section.appendComponent("C10S2.SMK"), 0x0b84};
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, current.script, script))
		return false;
	const auto *view = findView(script, &current, current.media);
	AgesPanorama next;
	const Common::Point miss(320, 240);
	if (!view || !visitEncounter(data, current, script, *view, next, -1, &miss) ||
	    !next.script.empty() || _flags.getValOrDefault(121))
		return false;
	debug(1, "Black Dahlia: verified C10B's loss after all six shots missed");
	return true;
}

bool BlackDahliaEngine::verifyEncounterApproach(Common::FSDirectory &data, const AgesPanorama *arrival, bool alternate) {
	const auto section = readDiscSection(data, 2);
	const AgesPanorama entrance = arrival ? *arrival :
	    AgesPanorama{Common::Path("BDAHLIA/SCRIPT/C10B.AEX"), section.appendComponent("C10S1.SMK"), 0x0a0e};
	AgesScript script;
	if (section.empty() || !entrance.script.baseName().equalsIgnoreCase("c10b.aex") ||
	    entrance.blockOffset != 0x0a0e || !loadAgesScript(data, entrance.script, script))
		return false;
	const auto *n1 = findView(script, &entrance, entrance.media);
	ViewInteractionState state;
	bool display = true;
	if (!n1 || !enterOfficeView(data, section, script, *n1, state, display)) {
		warning("Black Dahlia: could not initialize C10B/N1");
		return false;
	}
	const uint16 doorOffset = alternate ? 0x0b37 : 0x0a96;
	const auto door = Common::find_if(n1->events.begin(), n1->events.end(), [doorOffset](const AgesEvent &event) {
		return event.offset == doorOffset;
	});
	AgesEntryResult transition;
	EncounterAudio sound{_mixer, {}, {}};
	AgesPanorama aim, moving, won;
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	if (door == n1->events.end() || !script.executeViewEvent(*n1, door - n1->events.begin(), flags, scenes, transition)) {
		warning("Black Dahlia: could not interpret the C10B/N1 doorway");
		return false;
	}
	Video::SmackerDecoder panorama;
	if (!openSmacker(data, entrance.media, panorama))
		return false;
	const auto *frame = panorama.decodeNextFrame();
	if (!frame)
		return false;
	_system->getPaletteManager()->setPalette(panorama.getPalette(), 0, 256);
	if (!moveEncounter(data, entrance, script, Common::move(transition), flags, scenes, aim, sound, frame) ||
	    aim.blockOffset != (alternate ? 0x0dea : 0x0b84)) {
		warning("Black Dahlia: the C10B/N1 doorway did not lead to its original target");
		return false;
	}
	const auto *first = findView(script, &aim, aim.media);
	// Screen positions taken from the visible bottle and the valve in the original frames.
	const Common::Point target = alternate ? Common::Point(465, 379) : Common::Point(233, 100);
	if (!first || !visitEncounter(data, aim, script, *first, moving, 1, &target) ||
	    moving.blockOffset != (alternate ? 0x0f41 : 0x0ce6) || _flags.getValOrDefault(301) == alternate) {
		warning("Black Dahlia: the C10B target did not lead to its timed panorama");
		return false;
	}
	const auto *second = findView(script, &moving, moving.media);
	if (!second || !visitEncounter(data, moving, script, *second, won, 1) ||
	    !won.script.baseName().equalsIgnoreCase("c12a.aex") || !_flags.getValOrDefault(121))
		return false;
	debug(1, "Black Dahlia: verified C10B from N1 through %s to C12A", alternate ? "N3 and N3B" : "N2 and N2B");
	if (arrival) {
		_savePanorama = won;
		_saveAvailable = true;
		const auto checkpoint = saveGameState(73, "CD2A");
		_saveAvailable = false;
		return checkpoint.getCode() == Common::kNoError;
	}
	return true;
}

bool BlackDahliaEngine::visitMovieDialogue(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
                                            const AgesBlock &view, AgesPanorama &next,
                                            const Common::Array<Common::Array<uint16>> &testChoices) {
	const auto section = current.media.getParent();
	ViewInteractionState state;
	bool display = true;
	if (!enterOfficeView(data, section, script, view, state, display))
		return false;
	const bool warehouse = isWarehouseMovie(view);
	bool serviceMenu = warehouse && view.media.equalsIgnoreCase("l02b.smk");
	Common::Array<uint> hotspots;
	for (uint i = 0; i < view.events.size(); ++i) {
		if (!script.getHotspotBounds(view.events[i], true).isEmpty() && (serviceMenu || state.enabled.getValOrDefault(i, true)) &&
		    supportsViewHotspot(script, view, i)) {
			if (!state.enabled.contains(i))
				state.enabled[i] = true;
			hotspots.push_back(i);
		}
	}
	Video::SmackerDecoder movie;
	bool loop = false;
	if (hotspots.empty() || !openSmacker(data, current.media, movie, &loop) ||
	    movie.getWidth() > kWidth || movie.getHeight() > kHeight)
		return false;
	const Common::Point origin((kWidth - movie.getWidth()) / 2, (kHeight - movie.getHeight()) / 2);
	const auto hotspotAt = [&](const Common::Point &point) -> int {
		for (uint index : hotspots) {
			if (state.enabled.getValOrDefault(index) &&
			    script.getHotspotBounds(view.events[index], true).contains(point.x - origin.x, point.y - origin.y))
				return index;
		}
		return -1;
	};
	const auto warehouseExit = [&]() -> int {
		for (uint index : hotspots) {
			if (state.enabled.getValOrDefault(index) && script.getHotspotCursor(view.events[index]) == 11)
				return index;
		}
		return -1;
	};

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	_system->fillScreen(0);
	movie.start();
	const Graphics::Surface *frame = nullptr;
	uint testIndex = 0;
	while (!shouldQuit()) {
		updateSceneMusic();
		if (loop && movie.endOfVideo() && !movie.rewind())
			return false;
		if (movie.needsUpdate()) {
			frame = movie.decodeNextFrame();
			if (!frame)
				return false;
			present(movie, *frame);
		}
		const int hover = hotspotAt(_eventMan->getMousePos());
		if (hover < 0)
			mouse.showDefault();
		else if (!mouse.select(script.getHotspotCursor(view.events[hover])))
			return false;

		int clicked = -1;
		bool openInventory = false;
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				if (!warehouse)
					return testChoices.empty();
				clicked = warehouseExit();
			}
			if (warehouse && event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat && event.kbd.keycode == Common::KEYCODE_i)
				openInventory = true;
			if (event.type == Common::EVENT_LBUTTONUP && testChoices.empty())
				clicked = hotspotAt(event.mouse);
		}
		Common::Array<uint16> choices;
		if (frame && serviceMenu) {
			serviceMenu = false;
			clicked = 2;
			state.enabled[clicked] = true;
		}
		if (frame && !testChoices.empty()) {
			if (testIndex >= testChoices.size())
				return false;
			clicked = hotspots.front();
			choices = testChoices[testIndex++];
		}
		if (frame && (openInventory || clicked >= 0)) {
			movie.pauseVideo(true);
			const bool handled = openInventory ? showInventory(data, section, script, view, state, current.script, next) :
			                     runViewCalls(data, section, script, view, clicked, state, choices, false, current.script, &next);
			if (!handled && !openInventory)
				return shouldQuit();
			if (!next.script.empty())
				return testChoices.empty() || testIndex == testChoices.size();
			movie.pauseVideo(false);
			_system->fillScreen(0);
			_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
			present(movie, *frame);
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return true;
}

bool BlackDahliaEngine::verifySchoolDialogue(Common::FSDirectory &data, const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 2);
	AgesPanorama current;
	if (arrival) {
		current = *arrival;
	} else {
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = runScriptChain(data, "cd2a", {}, "c10b", section, _flags, _sceneFlags, current, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!entered)
			return false;
	}
	AgesScript script;
	if (!current.script.baseName().equalsIgnoreCase("c12a.aex") || current.blockOffset != 0x1daa ||
	    !loadAgesScript(data, current.script, script))
		return false;
	const auto *view = findView(script, &current, current.media);
	const Common::Array<Common::Array<uint16>> choices{{0x1dc4, 0x1e48}};
	AgesPanorama next;
	if (!view || !visitMovieDialogue(data, current, script, *view, next, choices) || next.blockOffset != 0x1fca ||
	    next.horizontalOffset != 2550 - kWidth / 2 || next.verticalOffset != 106 ||
	    !_sceneFlags.getValOrDefault("pm212ia1") || _sceneFlags.getValOrDefault("pm212ib1") ||
	    !_sceneFlags.getValOrDefault("pm212b") || !previewScene(data, 19, &next)) {
		warning("Black Dahlia: could not complete the school dialogue and reach C12A/N1");
		return false;
	}
	debug(1, "Black Dahlia: verified C12A's opening, nested movie dialogue and first panorama");
	return true;
}

bool BlackDahliaEngine::verifyC13Dialogue(Common::FSDirectory &data, bool continuous) {
	const auto section = readDiscSection(data, 3);
	if (section.empty())
		return false;
	const auto arrive = [&](const char *name, const char *from, const Common::Point &photo, AgesPanorama &current) {
		Common::String selected;
		if (continuous && (!showWorldMap(data, from, selected, &photo) || !selected.equalsIgnoreCase(name)))
			return false;
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = runScriptChain(data, name, {}, from, section, _flags, _sceneFlags, current, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return entered;
	};
	const auto dialogue = [&](const AgesPanorama &current, const Common::Array<uint16> &choices, bool unlocked) {
		AgesScript script;
		if (current.blockOffset != 0x1c39 || current.verticalOffset != 156 || !loadAgesScript(data, current.script, script))
			return false;
		const auto *view = findView(script, &current, current.media);
		ViewInteractionState state;
		const uint interview = 2;
		bool display = true;
		if (!view || !enterOfficeView(data, section, script, *view, state, display) ||
		    !supportsViewHotspot(script, *view, interview) || state.enabled.contains(interview))
			return false;
		registerViewHotspot(script, *view, interview, state);
		Common::Array<AgesMenuChoice> available;
		if (!script.getMenuChoices(*view, 1, _flags, _sceneFlags, available) ||
		    (Common::find_if(available.begin(), available.end(), [](const AgesMenuChoice &choice) {
			    return choice.offset == 0x1cc1;
		    }) != available.end()) != unlocked)
			return false;
		for (uint16 choice : choices) {
			if (!runViewCalls(data, section, script, *view, interview, state, {choice}))
				return false;
		}
		return true;
	};
	const Common::Point c13Photo(392, 276), c16Photo(100, 330), c15Photo(270, 360);
	AgesPanorama current, residence, returned;
	if (!arrive("c13a.aex", "c12a", c13Photo, current) || !dialogue(current, {0x1c85, 0x1ca3}, false) ||
	    !_sceneFlags.getValOrDefault("bs213ia") || !_sceneFlags.getValOrDefault("bs213ib") || _flags.getValOrDefault(33) ||
	    !arrive("c16a.aex", "c13a", c16Photo, residence) || _sceneFlags.getValOrDefault("cin2d1b"))
		return false;

	AgesScript house;
	if (!loadAgesScript(data, residence.script, house))
		return false;
	const auto *outside = findView(house, &residence, residence.media);
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, house, &residence, residence.script, residence.media, labels, regions, &_flags, &_sceneFlags);
	const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x0b90;
	});
	bool display = true;
	ViewInteractionState exterior;
	AgesPanorama bedroom;
	if (!outside || link == links.end() || !enterOfficeView(data, section, house, *outside, exterior, display) ||
	    !walkScriptView(data, section, house, *outside, *link, exterior, bedroom))
		return false;
	const auto *inside = findView(house, &bedroom, bedroom.media);
	ViewInteractionState interior;
	const uint ashes = 3;
	const uint notesBefore = _notebook.size();
	if (!inside || !enterOfficeView(data, section, house, *inside, interior, display) ||
	    !supportsViewHotspot(house, *inside, ashes))
		return false;
	registerViewHotspot(house, *inside, ashes, interior);
	if (!runViewCalls(data, section, house, *inside, ashes, interior, {}, true) ||
	    !_sceneFlags.getValOrDefault("cin2d1b") || _notebook.size() != notesBefore + 1)
		return false;
	if (continuous) {
		const uint floorboard = 2;
		registerViewHotspot(house, *inside, floorboard, interior);
		if (!runViewCalls(data, section, house, *inside, floorboard, interior, {}, true) ||
		    !_flags.getValOrDefault(118)) {
			warning("Black Dahlia: could not collect the strongbox from C16A during the investigation");
			return false;
		}
	}
	if (!arrive("c13a.aex", "c16a", c13Photo, returned) || !dialogue(returned, {0x1cc1}, true) ||
	    !_sceneFlags.getValOrDefault("bs213ib1") || !_flags.getValOrDefault(33)) {
		warning("Black Dahlia: C13A did not unlock C15A after the original C16A ashes scene");
		return false;
	}
	debug(1, "Black Dahlia: verified C13A interviews, C16A's ashes and the C15A unlock");
	if (continuous) {
		Common::String selected;
		if (!showWorldMap(data, "c13a", selected, &c15Photo) || !selected.equalsIgnoreCase("c15a.aex"))
			return false;
		_savePanorama = returned;
		_saveAvailable = true;
		const auto checkpoint = saveGameState(72, "C13A");
		_saveAvailable = false;
		return checkpoint.getCode() == Common::kNoError;
	}
	return true;
}

bool BlackDahliaEngine::verifyC15Safe(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 3);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C15B.AEX");
	AgesScript script;
	Common::String expectedNote;
	if (section.empty() || !loadAgesScript(data, scriptPath, script) || !readGameText(data, 320, expectedNote))
		return false;
	const AgesBlock *safeRoom = nullptr;
	ViewInteractionState state;
	if (arrival) {
		Image::PCXDecoder backdrop;
		const auto *hall = findView(script, arrival, arrival->media);
		bool display = true;
		if (!hall || arrival->blockOffset != 0x0d90 || !loadSceneImage(data, arrival->media, backdrop, true) ||
		    !enterOfficeView(data, section, script, *hall, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, arrival, scriptPath, arrival->media, labels, regions, &_flags, &_sceneFlags);
		const auto toSafe = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &link) {
			return link.view.blockOffset == 0x100d;
		});
		AgesPanorama current;
		if (toSafe == links.end() || !walkScriptView(data, section, script, *hall, *toSafe, state, current, backdrop.getSurface()))
			return false;
		state = ViewInteractionState();
		safeRoom = findView(script, &current, current.media);
		if (!safeRoom || !enterOfficeView(data, section, script, *safeRoom, state, display))
			return false;
	}
	for (const auto &room : script.blocks) {
		if (safeRoom && &room != safeRoom)
			continue;
		for (uint i = 0; i < room.events.size(); ++i) {
			if (room.events[i].offset != 0x1117)
				continue;
			registerViewHotspot(script, room, i, state);
			AgesPanorama next;
			if (!state.enabled.getValOrDefault(i) ||
			    !runViewCalls(data, section, script, room, i, state, {}, true, scriptPath, &next) ||
			    !next.script.baseName().equalsIgnoreCase("c12b.aex") || next.blockOffset != 0x077c ||
			    !_flags.getValOrDefault(222) || !_flags.getValOrDefault(42) || !_flags.getValOrDefault(120) ||
			    !_sceneFlags.getValOrDefault("dw215b") || _notebook.empty() || _notebook.back() != expectedNote) {
				warning("Black Dahlia: the P11 solution did not complete the original AGES event");
				return false;
			}
			debug(1, "Black Dahlia: verified C15B's safe, the pass, the C21B unlock flag and the C12B transfer");
			if (departure)
				*departure = Common::move(next);
			return true;
		}
	}
	return false;
}

bool BlackDahliaEngine::verifySeal(Common::FSDirectory &data, const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 3);
	AgesPanorama entrance, next;
	Common::Array<Audio::SoundHandle> samples;
	bool entered = false;
	if (arrival) {
		entrance = *arrival;
		entered = !section.empty() && entrance.script.baseName().equalsIgnoreCase("c24b.aex");
	} else if (!section.empty()) {
		_flags[116] = true; // Mode 43 delivers the invitation in C26B.
		entered = runScriptChain(data, "c24b", {}, "c21b", section, _flags, _sceneFlags, entrance, samples);
	}
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || entrance.blockOffset != 0x0984 || !loadAgesScript(data, entrance.script, script))
		return false;
	const auto *room = findView(script, &entrance, entrance.media);
	ViewInteractionState state;
	const uint seal = 3;
	bool display = true;
	if (!room || (arrival && !enterOfficeView(data, section, script, *room, state, display)))
		return false;
	registerViewHotspot(script, *room, seal, state);
	if (!state.enabled.getValOrDefault(seal) ||
	    !runViewCalls(data, section, script, *room, seal, state, {}, true, entrance.script, &next) ||
	    !_flags.getValOrDefault(227) || !_flags.getValOrDefault(43) || !_flags.getValOrDefault(117) ||
	    _flags.getValOrDefault(116) || !next.script.baseName().equalsIgnoreCase("c22b.aex")) {
		warning("Black Dahlia: the P22 solution did not complete the original C24B event");
		return false;
	}
	debug(1, "Black Dahlia: verified C24B's seal and transfer to C22B");
	return true;
}

bool BlackDahliaEngine::verifyDelayedViewEvents(Common::FSDirectory &data) {
	const auto section = readDiscSection(data, 3);
	struct Exterior {
		const char *script;
		const char *view;
		const char *scene;
		uint32 delay;
	};
	const Exterior exteriors[] = {
		{"C26A.AEX", "C26N0", "vo226b", 5000},
		{"C22B.AEX", "C22N0", "vo222c", 2000}
	};
	for (const auto &exterior : exteriors) {
		AgesScript script;
		const Common::Path folder("BDAHLIA/SCRIPT");
		if (section.empty() || !loadAgesScript(data, folder.appendComponent(exterior.script), script))
			return false;
		const auto *view = script.getInitialView("start");
		ViewInteractionState state;
		bool display = true;
		bool fired = false;
		if (!view || !view->name.equalsIgnoreCase(exterior.view) ||
		    !enterOfficeView(data, section, script, *view, state, display) || state.delayedEvents.size() != 1 ||
		    state.delayedEvents.front().delay != exterior.delay || !supportsViewHotspot(script, *view, 1))
			return false;
		const uint32 start = state.delayedEvents.front().started;
		if (!runDelayedViewEvents(data, section, script, *view, state, start + exterior.delay - 1, fired) ||
		    fired || _sceneFlags.getValOrDefault(exterior.scene) ||
		    !runDelayedViewEvents(data, section, script, *view, state, start + exterior.delay, fired) ||
		    !fired || !state.delayedEvents.empty() || !_sceneFlags.getValOrDefault(exterior.scene) ||
		    !_mixer->isSoundHandleActive(state.sound) || !supportsViewHotspot(script, *view, 1))
			return false;
		_mixer->stopHandle(state.sound);
	}
	debug(1, "Black Dahlia: verified both delayed exterior lines and the map hotspots");
	return true;
}

bool BlackDahliaEngine::verifyMuseum(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 4);
	AgesPanorama entrance, second, next;
	Common::Array<Audio::SoundHandle> samples;
	if (arrival)
		entrance = *arrival;
	const bool entered = !section.empty() && (arrival ||
	                     runScriptChain(data, "c23c", {}, "c22c", section, _flags, _sceneFlags, entrance, samples));
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || entrance.blockOffset != 0x0bdf || !loadAgesScript(data, entrance.script, script))
		return false;

	const auto *outside = findView(script, &entrance, entrance.media);
	ViewInteractionState first;
	bool display = true;
	Image::PCXDecoder image;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &entrance, entrance.script, entrance.media, labels, regions, &_flags, &_sceneFlags);
	const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x0e0c;
	});
	if (!outside || link == links.end() || !enterOfficeView(data, section, script, *outside, first, display) ||
	    !loadSceneImage(data, entrance.media, image, true) ||
	    !walkScriptView(data, section, script, *outside, *link, first, second, image.getSurface()))
		return false;
	const auto *room = findView(script, &second, second.media);
	if (!room)
		return false;
	const auto puzzle = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x0f90;
	});
	if (puzzle == room->events.end())
		return false;
	ViewInteractionState state;
	Common::String expectedNote;
	if (!readGameText(data, 323, expectedNote))
		return false;
	const uint index = puzzle - room->events.begin();
	if (arrival) {
		if (!enterOfficeView(data, section, script, *room, state, display))
			return false;
		registerViewHotspot(script, *room, index, state);
	} else {
		state.enabled[index] = true;
	}
	if (!supportsViewHotspot(script, *room, index) ||
	    !runViewCalls(data, section, script, *room, index, state, {}, true, entrance.script, &next) ||
	    !_flags.getValOrDefault(115) || !_flags.getValOrDefault(136) || !_flags.getValOrDefault(5) ||
	    Common::find(_notebook.begin(), _notebook.end(), expectedNote) == _notebook.end() ||
	    !_lightingTable.empty() || !_flashlightFrames.empty() || !next.script.baseName().equalsIgnoreCase("c30a.aex") || !previewScene(data, 1, &next)) {
		warning("Black Dahlia: the P21 solution did not complete the museum event");
		return false;
	}
	_mixer->stopHandle(state.sound);
	if (departure)
		*departure = next;
	debug(1, "Black Dahlia: verified the museum route, P21 and the exit to %s", next.script.baseName().c_str());
	return true;
}

bool BlackDahliaEngine::verifyCassandraBook(Common::FSDirectory &data) {
	const auto section = readDiscSection(data, 5);
	const Common::Path path("BDAHLIA/SCRIPT/C30A.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, path, script))
		return false;
	const auto *room = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.kind == 3 && block.name.equalsIgnoreCase("N1");
	});
	if (room == script.blocks.end())
		return false;
	const auto conversation = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x284e;
	});
	if (conversation == room->events.end())
		return false;

	_sceneFlags["cin3d2b"] = true;
	const uint index = conversation - room->events.begin();
	ViewInteractionState state;
	state.enabled[index] = true;
	Common::String note;
	if (!readGameText(data, 334, note))
		return false;
	if (!supportsViewHotspot(script, *room, index) ||
	    !runViewCalls(data, section, script, *room, index, state, {0x265d}, true) ||
	    !_sceneFlags.getValOrDefault("mc330ie") || !state.enabled.getValOrDefault(index, false) ||
	    Common::find(_notebook.begin(), _notebook.end(), note) == _notebook.end())
		return false;
	debug(1, "Black Dahlia: verified Cassandra's dialogue leads to the astrology book");
	return true;
}

bool BlackDahliaEngine::applySceneAmbient(Common::FSDirectory &data, const Common::Path &section, const AgesEntryAction &action) {
	if (action.kind == AgesEntryAction::kPlayLoop) {
		const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, false);
		auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
		auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
		if (!wave)
			return false;
		_mixer->stopHandle(_sceneAmbient);
		_mixer->playStream(Audio::Mixer::kSFXSoundType, &_sceneAmbient, Audio::makeLoopingAudioStream(wave, 0));
		_sceneAmbientPath = path;
		_sceneAmbientVolume = action.first ? action.first : 100;
	} else {
		if (!_sceneAmbientPath.baseName().equalsIgnoreCase(action.media))
			return false;
		_sceneAmbientVolume = action.first;
	}
	_mixer->setChannelVolume(_sceneAmbient, _sceneAmbientVolume * Audio::Mixer::kMaxChannelVolume / 100);
	return true;
}

bool BlackDahliaEngine::followDreamExit(Common::FSDirectory &data, const Common::Path &scriptPath, const Common::Path &section,
                                       const AgesScript &script, const AgesBlock &view, AgesPanorama &next) {
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult result;
	if (!script.executeViewKey(view, 27, flags, scenes, result) || result.script.empty() || result.view)
		return false;
	for (const auto &action : result.actions) {
		if (action.kind != AgesEntryAction::kBlackPalette)
			return false;
		fadePaletteToBlack(action.first);
	}
	const auto name = scriptPath.baseName();
	Common::Array<Audio::SoundHandle> samples;
	return runScriptChain(data, result.script, result.entry, name.substr(0, name.size() - 4), section, flags, scenes, next, samples);
}

bool BlackDahliaEngine::visitDreamMovie(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
                                         const AgesBlock &view, AgesPanorama &next, uint16 testEvent) {
	Video::SmackerDecoder movie;
	movie.setSoundType(Audio::Mixer::kSFXSoundType);
	bool ring = false;
	if (!openSmacker(data, current.media, movie, &ring) || movie.getWidth() > kWidth || movie.getHeight() > kHeight)
		return false;
	const auto section = current.media.getParent();
	const Common::Point origin((kWidth - movie.getWidth()) / 2, (kHeight - movie.getHeight()) / 2);
	AgesEntryResult init;
	if (!script.executeViewInit(view, {}, _flags, _sceneFlags, init) || init.view || !init.script.empty())
		return false;
	for (const auto &action : init.actions) {
		if (action.kind != AgesEntryAction::kSetLoopVolume || !applySceneAmbient(data, section, action))
			return false;
	}
	// Movie frames are centered separately. The AGES hotspots retain the
	// panorama reference origin, including the exit strips above and below it.
	const Common::Point controlOrigin(20, 90);
	const auto select = [&](const Common::Point &pos) -> int {
		for (uint i = 0; i < view.events.size(); ++i) {
			if (script.getHotspotBounds(view.events[i], true).contains(pos - controlOrigin))
				return i;
		}
		return -1;
	};
	const auto prepare = [&](int index, AgesFlags &flags, AgesSceneFlags &scenes, AgesEntryResult &result) {
		if (index < 0 || !script.executeViewEvent(view, index, flags, scenes, result) ||
		    (!result.view && result.script.empty() && result.actions.empty()))
			return false;
		for (const auto &action : result.actions) {
			if (action.kind != AgesEntryAction::kPlaySample && action.kind != AgesEntryAction::kBlackPalette &&
			    action.kind != AgesEntryAction::kClearScreen && action.kind != AgesEntryAction::kSetCurrentActive &&
			    action.kind != AgesEntryAction::kPlayMovie && action.kind != AgesEntryAction::kRestorePalette)
				return false;
		}
		return true;
	};
	const auto follow = [&](AgesFlags &flags, AgesSceneFlags &scenes, const AgesEntryResult &result) {
		_saveAvailable = false;
		movie.close();
		for (const auto &action : result.actions) {
			if (action.kind == AgesEntryAction::kBlackPalette)
				fadePaletteToBlack(action.first);
			else if (action.kind == AgesEntryAction::kClearScreen)
				_system->fillScreen(action.first);
			else if (action.kind == AgesEntryAction::kPlaySample) {
				const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, false);
				auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
				auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
				if (!wave)
					return false;
				Audio::SoundHandle effects;
				_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, wave);
			} else if (action.kind == AgesEntryAction::kPlayMovie) {
				const auto path = resolveDiscFile(data, section, listDiscSections(data), action.media, true);
				if (path.empty() || !playSceneMovie(data, path, nullptr, action.subtitle))
					return false;
			}
		}
		if (!result.script.empty() || (result.view && result.view->kind == 2)) {
			const auto target = result.script.empty() ? current.script.baseName() : result.script;
			const auto entry = result.view ? result.view->name : result.entry;
			const auto name = current.script.baseName();
			Common::Array<Audio::SoundHandle> samples;
			if (!runScriptChain(data, target, entry, name.substr(0, name.size() - 4), section, flags, scenes, next, samples))
				return false;
		} else {
			next = current;
			if (result.view) {
				const auto path = resolveDiscFile(data, section, listDiscSections(data), result.view->media, false);
				if (path.empty())
					return false;
				next = {current.script, path, result.view->offset};
			}
			_flags = Common::move(flags);
			_sceneFlags = Common::move(scenes);
		}
		return true;
	};

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	if (testEvent) {
		const auto event = Common::find_if(view.events.begin(), view.events.end(), [&](const AgesEvent &candidate) {
			return candidate.offset == testEvent;
		});
		if (event == view.events.end())
			return false;
		const auto rect = script.getHotspotBounds(*event, true);
		const auto point = controlOrigin + Common::Point(rect.left + rect.width() / 2, rect.top + rect.height() / 2);
		if (select(point) != event - view.events.begin())
			return false;
		const auto *frame = movie.decodeNextFrame();
		if (!frame)
			return false;
		_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
		_system->copyRectToScreen(frame->getPixels(), frame->pitch, origin.x, origin.y, frame->w, frame->h);
		_system->updateScreen();
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		return prepare(event - view.events.begin(), flags, scenes, result) && follow(flags, scenes, result);
	}
	_system->fillScreen(0);
	movie.start();
	bool displayed = false;
	while (!shouldQuit()) {
		updateSceneMusic();
		if (ring && movie.endOfVideo() && !movie.rewind())
			return false;
		if (movie.needsUpdate()) {
			const auto *frame = movie.decodeNextFrame();
			if (!frame)
				return false;
			if (movie.hasDirtyPalette())
				_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
			_system->copyRectToScreen(frame->getPixels(), frame->pitch, origin.x, origin.y, frame->w, frame->h);
			displayed = true;
		}
		_saveAvailable = displayed && _playingStory;
		if (_saveAvailable)
			_savePanorama = current;
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		const int hover = select(_eventMan->getMousePos());
		if (prepare(hover, flags, scenes, result))
			mouse.select(script.getHotspotCursor(view.events[hover]));
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			int index = event.type == Common::EVENT_LBUTTONUP ? select(event.mouse) : -1;
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				// Every planet movie keeps the upper exit in the same position.
				index = select(Common::Point(kWidth / 2, 20));
			}
			if (index >= 0) {
				flags = _flags;
				scenes = _sceneFlags;
				if (prepare(index, flags, scenes, result))
					return follow(flags, scenes, result);
			}
		}
		if (_loadedGame && consumeLoadedGame(data, next))
			return true;
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::verifyPlanetPath(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 5);
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (arrival)
		current = *arrival;
	if (section.empty() || (!arrival && !runScriptChain(data, "d03a", {}, "d02a", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x097f || !_flags.getValOrDefault(301) || !loadAgesScript(data, current.script, script))
		return false;
	struct PlanetLink {
		uint16 event, destination;
	};
	const PlanetLink route[] = {{0x09fb, 0x1146}, {0x1229, 0x0d7d}, {0x0e60, 0x0ec0}, {0x0f3c, 0x13cc},
	                            {0x14af, 0x1289}, {0x136c, 0x1003}, {0x10e6, 0x0c13}, {0x0c8f, 0x150f}};
	for (const auto &link : route) {
		const auto *planet = findView(script, &current, current.media);
		AgesPanorama next;
		if (!planet || !visitDreamMovie(data, current, script, *planet, next, link.event) ||
		    next.blockOffset != link.destination || !_flags.getValOrDefault(301))
			return false;
		current = Common::move(next);
	}
	const auto *earth = findView(script, &current, current.media);
	AgesPanorama next;
	if (!earth || !visitDreamMovie(data, current, script, *earth, next, 0x1659) ||
	    !next.script.baseName().equalsIgnoreCase("d04a.aex"))
		return false;
	if (departure)
		*departure = next;
	debug(1, "Black Dahlia: verified the D03A planet route and the transfer to D04A");
	return true;
}

bool BlackDahliaEngine::verifyDreamPool(Common::FSDirectory &data, const AgesPanorama *prior, AgesPanorama *departure) {
	struct PoolVisit {
		const char *script, *returnScript;
		int disc;
		uint16 arrival, shore, pool, vision, leavePool;
		bool carriesObject;
	};
	const PoolVisit visits[] = {
		{"d04a", "C30A.AEX", 5, 0x0800, 0x0898, 0x0928, 0x0991, 0x0954, false},
		{"d04b", "C41B.AEX", 6, 0x0b04, 0x0b9c, 0x0f7f, 0x104c, 0x0fab, true}
	};
	for (const auto &visit : visits) {
		if (prior && !prior->script.baseName().equalsIgnoreCase(Common::String(visit.script) + ".aex"))
			continue;
		const auto section = readDiscSection(data, visit.disc);
		AgesPanorama arrival;
		Common::Array<Audio::SoundHandle> samples;
		if (section.empty())
			return false;
		if (!prior) {
			_flags.clear();
			_sceneFlags.clear();
			_flags[131] = visit.carriesObject;
		}
		if (prior) {
			arrival = *prior;
		} else if (visit.carriesObject) {
			// Cassandra's first trance has already played MC330IC earlier in the story.
			_sceneFlags["mc330ic"] = true;
			AgesPanorama room;
			AgesScript cassandra;
			if (!runScriptChain(data, "c30b", {}, "cd3b", section, _flags, _sceneFlags, room, samples) ||
			    room.blockOffset != 0x0b39 || !loadAgesScript(data, room.script, cassandra))
				return false;
			const auto *speaker = findView(cassandra, &room, room.media);
			ViewInteractionState dialogue;
			bool display = true;
			const uint converse = 2;
			if (!speaker || speaker->events.size() <= converse || speaker->events[converse].offset != 0x0bb7 ||
			    !enterOfficeView(data, section, cassandra, *speaker, dialogue, display) ||
			    !supportsViewHotspot(cassandra, *speaker, converse))
				return false;
			dialogue.enabled[converse] = true;
			if (!runViewCalls(data, section, cassandra, *speaker, converse, dialogue, {0x0b72}, false, room.script, &arrival) ||
			    !_flags.getValOrDefault(257))
				return false;
		} else {
			_flags[256] = true;
			if (!runScriptChain(data, visit.script, {}, "d03a", section, _flags, _sceneFlags, arrival, samples))
				return false;
		}
		if (arrival.blockOffset != visit.arrival)
			return false;
		AgesScript script;
		ViewInteractionState arrivalState;
		bool display = true;
		Video::SmackerDecoder video;
		if (!loadAgesScript(data, arrival.script, script) || !openSmacker(data, arrival.media, video))
			return false;
		const auto *start = findView(script, &arrival, arrival.media);
		if (!start || !enterOfficeView(data, section, script, *start, arrivalState, display) ||
		    !_mixer->isSoundHandleActive(_sceneAmbient) || _sceneAmbientVolume != 10)
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &arrival, arrival.script, arrival.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [&](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == visit.shore;
		});
		const auto *frame = video.decodeNextFrame();
		AgesPanorama shore;
		if (link == links.end() || !frame || !walkScriptView(data, section, script, *start, *link, arrivalState, shore, frame))
			return false;
		const auto *view = findView(script, &shore, shore.media);
		ViewInteractionState state;
		const uint poolIndex = 1;
		AgesPanorama pool;
		if (!view || !enterOfficeView(data, section, script, *view, state, display) || _sceneAmbientVolume != 20 ||
		    !supportsViewHotspot(script, *view, poolIndex))
			return false;
		state.enabled[poolIndex] = true;
		if (!runViewCalls(data, section, script, *view, poolIndex, state, {}, false, shore.script, &pool) || pool.blockOffset != visit.pool)
			return false;
		const auto *water = findView(script, &pool, pool.media);
		AgesPanorama result;
		if (!water || !visitDreamMovie(data, pool, script, *water, result, visit.vision) || !_flags.getValOrDefault(328))
			return false;
		if (visit.carriesObject) {
			if (!result.script.baseName().equalsIgnoreCase(visit.returnScript) || result.blockOffset != 0x1c8e ||
			    !_sceneFlags.getValOrDefault("de3d4b") || !_sceneFlags.getValOrDefault("cin330b1"))
				return false;
		} else {
			AgesPanorama outside;
			if (prior) {
				const uint16 clueEvents[] = {0x0a59, 0x0b85};
				const char *clueScenes[] = {"as3d4a", "de3d4a"};
				for (uint i = 0; i < ARRAYSIZE(clueEvents); ++i) {
					AgesPanorama nextVision;
					if (!visitDreamMovie(data, result, script, *water, nextVision, clueEvents[i]) ||
					    nextVision.blockOffset != visit.pool || !_sceneFlags.getValOrDefault(clueScenes[i]))
						return false;
					result = Common::move(nextVision);
				}
			}
			if (result.blockOffset != visit.pool || _sceneAmbientVolume != 30 ||
			    !visitDreamMovie(data, result, script, *water, outside, visit.leavePool) || outside.blockOffset != visit.shore ||
			    !followDreamExit(data, outside.script, section, script, *view, result) ||
			    !result.script.baseName().equalsIgnoreCase(visit.returnScript))
				return false;
		}
		if (_flags.getValOrDefault(visit.carriesObject ? 257 : 256))
			return false;
		debug(1, "Black Dahlia: verified the walk, pool vision and scripted return in %s", visit.script);
		if (prior) {
			if (departure)
				*departure = result;
			return true;
		}
	}
	return true;
}

bool BlackDahliaEngine::verifyCassandraTrance(Common::FSDirectory &data, bool solve, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 5);
	const Common::Path path("BDAHLIA/SCRIPT/C30A.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, path, script))
		return false;
	const auto *room = arrival ? findView(script, arrival, arrival->media) :
	                            Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.kind == 3 && block.name.equalsIgnoreCase("N1");
	});
	if (room == script.blocks.end())
		return false;
	const auto conversation = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x284e;
	});
	if (conversation == room->events.end())
		return false;

	const uint index = conversation - room->events.begin();
	ViewInteractionState state;
	bool display = true;
	AgesPanorama dream;
	if (arrival) {
		if (!enterOfficeView(data, section, script, *room, state, display))
			return false;
		registerViewHotspot(script, *room, index, state);
		if (!runViewCalls(data, section, script, *room, index, state, {0x25a8}) || !_sceneFlags.getValOrDefault("mc330ia") ||
		    !runViewCalls(data, section, script, *room, index, state, {0x25c6, 0x27ec}, true, path, &dream) ||
		    !_sceneFlags.getValOrDefault("mc330ib"))
			return false;
	} else {
		_sceneFlags["mc330ib"] = true;
		state.enabled[index] = true;
		if (!supportsViewHotspot(script, *room, index) ||
		    !runViewCalls(data, section, script, *room, index, state, {0x25e9}, true, path, &dream))
			return false;
	}
	if (!_flags.getValOrDefault(256) || !dream.script.baseName().equalsIgnoreCase("d02a.aex") ||
	    !dream.media.baseName().equalsIgnoreCase("d02s1.smk") || _helpText != 424)
		return false;
	debug(1, "Black Dahlia: verified Cassandra's first trance and the D02A entrance");
	if (!solve)
		return true;

	AgesScript dreamScript;
	if (!loadAgesScript(data, dream.script, dreamScript))
		return false;
	const auto *doorView = findView(dreamScript, &dream, dream.media);
	if (!doorView)
		return false;
	ViewInteractionState door;
	if (!enterOfficeView(data, section, dreamScript, *doorView, door, display) ||
	    door.soundProfile != 1 || !door.loopName.equalsIgnoreCase("sdoor_m2.wav") ||
	    !previewScene(data, 1, &dream)) {
		_mixer->stopHandle(door.sound);
		return false;
	}
	AgesFlags exitFlags = _flags;
	AgesSceneFlags exitScenes = _sceneFlags;
	AgesEntryResult exit;
	const auto hotspot = Common::find_if(doorView->events.begin(), doorView->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x09d6;
	});
	if (!dreamScript.executeViewKey(*doorView, 27, exitFlags, exitScenes, exit) ||
	    !exit.script.equalsIgnoreCase("c30a") || !exit.entry.equalsIgnoreCase("exit_dreams") ||
	    hotspot == doorView->events.end()) {
		_mixer->stopHandle(door.sound);
		return false;
	}
	const uint doorIndex = hotspot - doorView->events.begin();
	if (arrival)
		registerViewHotspot(dreamScript, *doorView, doorIndex, door);
	else
		door.enabled[doorIndex] = true;
	AgesPanorama next;
	const bool opened = supportsViewHotspot(dreamScript, *doorView, doorIndex) &&
	                    runViewCalls(data, section, dreamScript, *doorView, doorIndex, door, {}, true, dream.script, &next);
	_mixer->stopHandle(door.sound);
	if (!opened || !_flags.getValOrDefault(228) || !next.script.baseName().equalsIgnoreCase("d03a.aex") || _helpText != 438)
		return false;
	if (departure) {
		*departure = next;
		return true;
	}
	AgesScript planets;
	if (!loadAgesScript(data, next.script, planets))
		return false;
	const auto *moon = findView(planets, &next, next.media);
	AgesPanorama saturn;
	if (!moon || moon->offset != 0x097f || !visitDreamMovie(data, next, planets, *moon, saturn, 0x09fb) ||
	    saturn.blockOffset != 0x1146)
		return false;
	const auto *planet = findView(planets, &saturn, saturn.media);
	AgesPanorama returned;
	if (!planet || !visitDreamMovie(data, saturn, planets, *planet, returned, 0x116e) ||
	    !returned.script.baseName().equalsIgnoreCase("c30a.aex") || _flags.getValOrDefault(256) ||
	    _helpText != kDefaultHelpText)
		return false;
	debug(1, "Black Dahlia: verified the D02A door, D03A planet transfer and return to Cassandra");
	return true;
}

bool BlackDahliaEngine::verifyDreamDebrief(Common::FSDirectory &data, const AgesPanorama &arrival) {
	const auto section = readDiscSection(data, 5);
	AgesScript script;
	if (section.empty() || !arrival.script.baseName().equalsIgnoreCase("c30a.aex") || !loadAgesScript(data, arrival.script, script))
		return false;
	const auto *room = findView(script, &arrival, arrival.media);
	if (!room)
		return false;
	const auto event = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &candidate) {
		return candidate.offset == 0x284e;
	});
	ViewInteractionState state;
	bool display = true;
	if (event == room->events.end() || !enterOfficeView(data, section, script, *room, state, display))
		return false;
	const uint index = event - room->events.begin();
	registerViewHotspot(script, *room, index, state);
	const bool complete = runViewCalls(data, section, script, *room, index, state, {0x2762}) &&
	                      _sceneFlags.getValOrDefault("mc330if");
	_mixer->stopHandle(state.sound);
	return complete;
}

bool BlackDahliaEngine::showWindowShutter(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                          uint16 window, uint16 resultFlag, bool verifyOnly) {
	if (window < 1 || window > 9)
		return false;
	const uint index = window - 1;
	const Common::Path pack = section.appendComponent("PUZZLE").appendComponent("P29").appendComponent("PUZZLE.PL");
	const auto memberName = [index](const char *name) { return Common::String::format(name, index); };
	Common::ScopedPtr<Common::SeekableReadStream> backdrop(openPuzzleMember(data, pack, memberName("P29_BG%u.PCX")));
	Common::ScopedPtr<Common::SeekableReadStream> maskFile(openPuzzleMember(data, pack, memberName("P29_B%u.BBM")));
	auto *movie = openPuzzleMember(data, pack, memberName("P29_L%u.SMK"));
	Image::PCXDecoder background;
	Graphics::ManagedSurface grip;
	Video::SmackerDecoder clip;
	if (!movie || !clip.loadStream(movie) || clip.getFrameCount() != 16 || !backdrop ||
	    !background.loadStream(*backdrop) || background.getSurface()->w != 600 || background.getSurface()->h != 450 ||
	    !maskFile || !loadPaddedPbm(*maskFile, grip))
		return false;

	// Window coordinates from the PE tables at 0x497f70, 0x497fb8, 0x498000 and 0x498090.
	const Common::Point gripOrigins[] = {{57, 108}, {35, 134}, {73, 126}, {109, 86}, {57, 108},
	                                     {35, 134}, {73, 126}, {109, 86}, {109, 86}};
	const Common::Point filmOrigins[] = {{106, 34}, {133, 19}, {118, 0}, {80, 0}, {106, 34},
	                                     {133, 19}, {118, 0}, {80, 0}, {80, 0}};
	const int leftEdge[] = {104, 130, 116, 83, 104, 130, 116, 83, 83};
	const int rightEdge[] = {486, 493, 555, 447, 486, 493, 555, 447, 447};
	const Common::Point origin(20, 15);
	const Common::Point gripOrigin = origin + gripOrigins[index];
	const Common::Rect gripBounds(gripOrigin.x, gripOrigin.y, gripOrigin.x + grip.w, gripOrigin.y + grip.h);
	const Common::Rect leftExit(20, 15, 20 + leftEdge[index], 465);
	const Common::Rect rightExit(20 + rightEdge[index], 15, 620, 465);
	const auto palette = background.getPalette();
	Graphics::ManagedSurface frames[16];
	for (auto &frame : frames) {
		const auto *picture = clip.decodeNextFrame();
		if (!picture || picture->format.bytesPerPixel != 1 || !clip.getPalette())
			return false;
		frame.copyFrom(*picture);
		remapInterfaceBitmap(frame, clip.getPalette(), palette, -1);
	}

	const auto isGrip = [&](const Common::Point &pos) {
		return gripBounds.contains(pos) && grip.getPixel(pos.x - gripOrigin.x, pos.y - gripOrigin.y) != 255;
	};
	const auto isExit = [&](const Common::Point &pos) { return leftExit.contains(pos) || rightExit.contains(pos); };
	const int last = ARRAYSIZE(frames) - 1;
	int frameIndex = 0;
	int dragX = 0;
	const auto dragTo = [&](int x) {
		const int delta = x - dragX;
		const int steps = delta > 10 ? (delta - 1) / 10 : delta < -10 ? (delta + 1) / 10 : 0;
		const int next = CLIP(frameIndex + steps, 0, last);
		const int moved = next - frameIndex;
		dragX += moved * 10;
		frameIndex = next;
		return moved != 0;
	};
	const auto opened = [&]() { return window == 9 && frameIndex == last; };
	if (verifyOnly) {
		if (dragTo(10) || !dragTo(11) || frameIndex != 1 || !dragTo(220) || frameIndex != last)
			return false;
		const bool solved = opened();
		if (!dragTo(-20) || frameIndex != 0)
			return false;
		if (solved)
			flags[resultFlag] = true;
		debug(1, "Black Dahlia: verified P29 shutter %u, %s", window, solved ? "released at its solved position" : "no clue");
		return true;
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	Graphics::ManagedSurface screen(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	const auto draw = [&]() {
		screen.clear(0);
		screen.blitFrom(*background.getSurface(), origin);
		if (frameIndex)
			screen.blitFrom(frames[frameIndex], origin + filmOrigins[index]);
		_system->copyRectToScreen(screen.getPixels(), screen.pitch, 0, 0, kWidth, kHeight);
		_system->updateScreen();
	};
	Audio::SoundHandle flap;
	const auto playFlap = [&]() {
		auto *file = openPuzzleMember(data, pack, "P29_FLAP.WAV");
		if (auto *wave = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr) {
			_mixer->stopHandle(flap);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &flap, wave);
		}
	};
	_system->getPaletteManager()->setPalette(palette);
	draw();
	debug(1, "Black Dahlia: opened original P29 shutter %u", window);
	bool dragging = false;
	bool closed = false;
	uint32 closeAt = 0;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_MOUSEMOVE) {
				if (dragging && dragTo(event.mouse.x)) {
					draw();
					playFlap();
				}
				if (dragging || isGrip(event.mouse))
					mouse.select(9);
				else if (isExit(event.mouse))
					mouse.select(11);
				else
					mouse.showDefault();
			} else if (event.type == Common::EVENT_LBUTTONDOWN && !closeAt && isGrip(event.mouse)) {
				dragging = true;
				dragX = event.mouse.x;
			} else if (event.type == Common::EVENT_LBUTTONUP && dragging) {
				dragging = false;
				if (opened()) {
					flags[resultFlag] = true;
					closed = true;
				} else if (frameIndex) {
					closeAt = _system->getMillis() + 50;
				}
			} else if (event.type == Common::EVENT_FOCUS_LOST && dragging) {
				dragging = false;
				if (frameIndex)
					closeAt = _system->getMillis() + 50;
			} else if (event.type == Common::EVENT_RBUTTONUP ||
			           (event.type == Common::EVENT_LBUTTONUP && isExit(event.mouse)) ||
			           (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)) {
				closed = true;
			}
		}
		const uint32 now = _system->getMillis();
		if (!closed && closeAt && int32(now - closeAt) >= 0) {
			--frameIndex;
			closeAt = frameIndex ? now + 50 : 0;
			draw();
			playFlap();
		}
		mouse.advance(now);
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(flap);
	return !shouldQuit();
}

bool BlackDahliaEngine::showPipeValves(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                       uint16 resultFlag, bool verifyOnly) {
	const auto folder = section.join("PUZZLE/P32");
	const auto pack = folder.appendComponent("PUZZLE.PL");
	Common::File file;
	Common::INIFile config;
	if (!file.open(folder.appendComponent("P32.INI"), data) || !config.loadFromStream(file))
		return false;
	const auto number = [&](const Common::String &group, const Common::String &key, int low, int high, int &value) {
		Common::String text;
		if (!config.getKey(key, group, text))
			return false;
		text.trim();
		char *end;
		const long parsed = strtol(text.c_str(), &end, 10);
		if (end == text.c_str() || *end || parsed < low || parsed > high)
			return false;
		value = parsed;
		return true;
	};

	const uint valveCount = 4;
	const uint gaugeFrames = 21;
	int answer, pressure[valveCount], step[valveCount][valveCount];
	if (!number("ANSWER", "num", 1, gaugeFrames, answer))
		return false;
	for (uint i = 0; i < valveCount; ++i) {
		if (!number("GAUGE", Common::String::format("start %u", i), 1, 400, pressure[i]))
			return false;
		const auto wheel = Common::String::format("WHEEL %u", i);
		for (uint j = 0; j < valveCount; ++j) {
			if (!number(wheel, Common::String::format("gauge %u", j), -400, 400, step[i][j]))
				return false;
		}
	}

	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, pack, "P32_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 450)
		return false;
	const auto palette = background.getPalette();
	Graphics::ManagedSurface valves[valveCount][4], gauges[valveCount][gaugeFrames], reference;
	const auto loadSprite = [&](const Common::String &name, Graphics::ManagedSurface &surface) {
		Common::ScopedPtr<Common::SeekableReadStream> member(openPuzzleMember(data, pack, name));
		return member && loadPaddedPbm(*member, surface);
	};
	if (!loadSprite("P32_ANS.BBM", reference))
		return false;
	for (uint i = 0; i < valveCount; ++i) {
		for (uint j = 0; j < 4; ++j) {
			if (!loadSprite(Common::String::format("P32_W%u%u.BBM", i, j), valves[i][j]))
				return false;
		}
		Video::SmackerDecoder clip;
		auto *member = openPuzzleMember(data, pack, Common::String::format("P32_%u.SMK", i));
		if (!member || !clip.loadStream(member) || clip.getFrameCount() != gaugeFrames)
			return false;
		for (auto &frame : gauges[i]) {
			const auto *picture = clip.decodeNextFrame();
			if (!picture || picture->format.bytesPerPixel != 1 || !clip.getPalette())
				return false;
			frame.copyFrom(*picture);
			remapInterfaceBitmap(frame, clip.getPalette(), palette, -1);
		}
	}

	// The PE tables at 0x498170, 0x498198 and 0x4981c8 store y before x.
	const Common::Point origin(20, 15), referencePosition(246, 355);
	const Common::Point gaugePositions[valveCount] = {{46, 170}, {280, 112}, {480, 38}, {520, 112}};
	const Common::Point valvePositions[valveCount] = {{10, 306}, {198, 253}, {336, 360}, {503, 298}};
	const Common::Point centers[valveCount] = {{71, 373}, {262, 323}, {390, 420}, {565, 363}};
	const Common::Rect exitRegion(20, 15, 620, 42);
	int rotations[valveCount] = {};
	const auto turn = [&](uint valve, int direction) {
		const int next = rotations[valve] + direction;
		if (next < 0 || next > 401)
			return false;
		rotations[valve] = next;
		for (uint i = 0; i < valveCount; ++i)
			pressure[i] = CLIP(pressure[i] + direction * step[valve][i], 1, 400);
		return true;
	};
	const auto solved = [&]() {
		for (int value : pressure) {
			if (value / 20 + 1 != answer)
				return false;
		}
		return true;
	};
	const auto angle = [&](uint valve, const Common::Point &pos) {
		const auto delta = pos - centers[valve];
		return atan2(-double(delta.x), double(delta.y)) * (180.0 / 3.14159265358979323846);
	};
	const auto dragTo = [&](uint valve, const Common::Point &pos, double &previous) {
		const double current = angle(valve, pos);
		double movement = current - previous;
		if (movement > 180)
			movement -= 360;
		else if (movement < -180)
			movement += 360;
		const int direction = movement > 8 ? -1 : movement < -8 ? 1 : 0;
		if (!direction || !turn(valve, direction))
			return 0;
		previous = current;
		return direction;
	};

	if (verifyOnly) {
		if (solved() || turn(0, -1))
			return false;
		double previous = angle(0, centers[0] + Common::Point(1, -30));
		if (dragTo(0, centers[0] + Common::Point(-1, -30), previous) ||
		    dragTo(0, centers[0] + Common::Point(-10, -30), previous) != 1)
			return false;
		for (uint i = 0; i < 4; ++i)
			turn(0, 1);
		for (uint i = 0; i < 26; ++i)
			turn(3, 1);
		if (pressure[2] != 400)
			return false;
		for (uint i = 0; i < 22; ++i)
			turn(2, 1);
		for (uint i = 0; i < 25; ++i)
			turn(1, 1);
		if (pressure[3] != 1 || solved())
			return false;
		for (uint i = 0; i < 15; ++i)
			turn(1, -1);
		for (uint i = 0; i < 5; ++i)
			turn(0, -1);
		if (!solved())
			return false;
		flags[resultFlag] = true;
		debug(1, "Black Dahlia: verified original P32 valve travel, pressure bounds and gauge solution");
		return true;
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	Graphics::ManagedSurface screen(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	const auto draw = [&]() {
		screen.clear(0);
		screen.blitFrom(*background.getSurface(), origin);
		screen.transBlitFrom(reference, origin + referencePosition, 255);
		for (uint i = 0; i < valveCount; ++i) {
			screen.blitFrom(gauges[i][pressure[i] / 20], origin + gaugePositions[i]);
			screen.transBlitFrom(valves[i][rotations[i] % 4], origin + valvePositions[i], 255);
		}
		_system->copyRectToScreen(screen.getPixels(), screen.pitch, 0, 0, kWidth, kHeight);
		_system->updateScreen();
	};
	const auto valveAt = [&](const Common::Point &pos) {
		for (uint i = 0; i < valveCount; ++i) {
			const auto local = pos - origin - valvePositions[i];
			const auto &picture = valves[i][rotations[i] % 4];
			if (local.x >= 0 && local.y >= 0 && local.x < picture.w && local.y < picture.h)
				return int(i);
		}
		return -1;
	};
	Audio::SoundHandle effects;
	const auto play = [&](const char *name) {
		auto *member = openPuzzleMember(data, pack, name);
		if (auto *wave = member ? Audio::makeWAVStream(member, DisposeAfterUse::YES) : nullptr) {
			_mixer->stopHandle(effects);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, wave);
		}
	};
	_system->getPaletteManager()->setPalette(palette);
	draw();
	debug(1, "Black Dahlia: opened original P32 pipe valves");
	int active = -1;
	int lastDirection = 0;
	double previous = 0;
	bool closed = false;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_MOUSEMOVE: {
				const int direction = active < 0 ? 0 : dragTo(active, event.mouse, previous);
				if (direction) {
					draw();
					if (direction != lastDirection)
						play(direction > 0 ? "P32STEM2.WAV" : "P32STEAM.WAV");
					lastDirection = direction;
				}
				if (active >= 0 || valveAt(event.mouse) >= 0)
					mouse.select(9);
				else if (exitRegion.contains(event.mouse))
					mouse.select(11);
				else
					mouse.showDefault();
				break;
			}
			case Common::EVENT_LBUTTONDOWN:
				active = valveAt(event.mouse);
				if (active >= 0) {
					previous = angle(active, event.mouse);
					lastDirection = 0;
					play("P32WHEEL.WAV");
				}
				break;
			case Common::EVENT_LBUTTONUP:
				if (active >= 0 && solved()) {
					flags[resultFlag] = true;
					debug(1, "Black Dahlia: solved original P32 pipe valves");
					closed = true;
				} else if (active < 0 && exitRegion.contains(event.mouse)) {
					closed = true;
				}
				active = -1;
				break;
			case Common::EVENT_FOCUS_LOST:
				active = -1;
				break;
			case Common::EVENT_RBUTTONUP:
				closed = true;
				break;
			case Common::EVENT_KEYDOWN:
				closed = event.kbd.keycode == Common::KEYCODE_ESCAPE;
				break;
			default:
				break;
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(effects);
	return !shouldQuit();
}

bool BlackDahliaEngine::showAntechamberBars(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                             uint16 resultFlag, bool verifyOnly) {
	const auto folder = section.join("PUZZLE/P34");
	const auto pack = folder.appendComponent("PUZZLE.PL");
	Common::File file;
	Common::INIFile config;
	if (!file.open(folder.appendComponent("P34.INI"), data) || !config.loadFromStream(file))
		return false;

	const uint leverCount = 8, barCount = 6;
	const int leverFrames = 5, barFrames = 26;
	const byte unchanged = 99;
	byte settings[leverCount][barCount];
	for (uint i = 0; i < leverCount; ++i) {
		const auto group = Common::String::format("LEVER %u", i);
		for (uint j = 0; j < barCount; ++j) {
			Common::String text;
			if (!config.getKey(Common::String::format("bar %u", j), group, text))
				return false;
			text.trim();
			if (text != "0" && text != "1" && text != "99")
				return false;
			settings[i][j] = text == "99" ? unchanged : text[0] - '0';
		}
	}

	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, pack, "P34_BG.PCX"));
	Image::PCXDecoder background;
	if (!backgroundFile || !background.loadStream(*backgroundFile) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 450)
		return false;
	const auto palette = background.getPalette();
	Graphics::ManagedSurface levers[leverCount][leverFrames], bars[barCount][barFrames];
	const auto preload = [&](const Common::String &name, Graphics::ManagedSurface *frames, uint count) {
		Video::SmackerDecoder clip;
		auto *member = openPuzzleMember(data, pack, name);
		if (!member || !clip.loadStream(member) || clip.getFrameCount() != count)
			return false;
		for (uint i = 0; i < count; ++i) {
			const auto *picture = clip.decodeNextFrame();
			if (!picture || picture->format.bytesPerPixel != 1 || !clip.getPalette())
				return false;
			frames[i].copyFrom(*picture);
			remapInterfaceBitmap(frames[i], clip.getPalette(), palette, -1);
		}
		return true;
	};
	for (uint i = 0; i < leverCount; ++i) {
		if (!preload(Common::String::format("P34_L%u.SMK", i), levers[i], leverFrames))
			return false;
	}
	for (uint i = 0; i < barCount; ++i) {
		if (!preload(Common::String::format("P34_B%u.SMK", i), bars[i], barFrames))
			return false;
	}

	// Hit origin, hit size, lever frame and bar frame from PE 0x498208 to 0x4982f7.
	const Common::Point origin(20, 15);
	const Common::Point leverHits[leverCount] = {{219, 261}, {219, 222}, {255, 138}, {286, 138},
	                                           {309, 222}, {309, 261}, {287, 323}, {260, 323}};
	const int leverWidths[leverCount] = {40, 40, 29, 29, 46, 46, 25, 25};
	const int leverHeights[leverCount] = {37, 37, 60, 60, 38, 38, 80, 80};
	const Common::Point leverPositions[leverCount] = {{218, 260}, {218, 219}, {253, 138}, {285, 138},
	                                                {311, 221}, {311, 260}, {286, 323}, {255, 323}};
	const Common::Point barPositions[barCount] = {{180, 257}, {180, 203}, {240, 66}, {294, 66}, {375, 193}, {375, 242}};
	const Common::Rect exitRegion(20, 15, 620, 42);

	bool leverDown[leverCount] = {}, opened[barCount] = {};
	int leverFrame[leverCount] = {}, barFrame[barCount] = {};
	const auto solved = [&]() {
		for (bool bar : opened) {
			if (!bar)
				return false;
		}
		return true;
	};
	const auto activate = [&](uint lever, bool (&moving)[barCount]) {
		leverDown[lever] = !leverDown[lever];
		for (uint bar = 0; bar < barCount; ++bar) {
			const byte target = settings[lever][bar];
			moving[bar] = target != unchanged && opened[bar] != bool(target);
			if (moving[bar])
				opened[bar] = target != 0;
		}
	};

	if (verifyOnly) {
		bool moving[barCount] = {};
		if (solved())
			return false;
		activate(4, moving);
		if (!opened[3] || !opened[5] || opened[2])
			return false;
		activate(0, moving);
		if (moving[3] || !opened[3] || !opened[4] || solved())
			return false;
		activate(6, moving);
		activate(3, moving);
		if (!solved())
			return false;
		flags[resultFlag] = true;
		debug(1, "Black Dahlia: verified all original P34 bars and the lever solution");
		return true;
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	Graphics::ManagedSurface screen(kWidth, kHeight, Graphics::PixelFormat::createFormatCLUT8());
	const auto draw = [&]() {
		screen.clear(0);
		screen.blitFrom(*background.getSurface(), origin);
		for (uint i = 0; i < barCount; ++i)
			screen.blitFrom(bars[i][barFrame[i]], origin + barPositions[i]);
		for (uint i = 0; i < leverCount; ++i)
			screen.blitFrom(levers[i][leverFrame[i]], origin + leverPositions[i]);
		_system->copyRectToScreen(screen.getPixels(), screen.pitch, 0, 0, kWidth, kHeight);
		_system->updateScreen();
	};
	const auto leverAt = [&](const Common::Point &pos) {
		for (uint i = 0; i < leverCount; ++i) {
			const auto local = pos - origin - leverHits[i];
			if (local.x >= 0 && local.y >= 0 && local.x < leverWidths[i] && local.y < leverHeights[i])
				return int(i);
		}
		return -1;
	};
	Audio::SoundHandle effects;
	const auto play = [&](const char *name) {
		auto *member = openPuzzleMember(data, pack, name);
		if (auto *wave = member ? Audio::makeWAVStream(member, DisposeAfterUse::YES) : nullptr) {
			_mixer->stopHandle(effects);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, wave);
		}
	};
	_system->getPaletteManager()->setPalette(palette);
	draw();
	debug(1, "Black Dahlia: opened original P34 antechamber bars");
	int active = -1;
	bool moving[barCount] = {};
	int barStep = 0;
	uint32 nextFrame = 0;
	bool closed = false;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_MOUSEMOVE) {
				if (leverAt(event.mouse) >= 0)
					mouse.select(9);
				else if (exitRegion.contains(event.mouse))
					mouse.select(11);
				else
					mouse.showDefault();
			} else if (active < 0 && event.type == Common::EVENT_LBUTTONUP && leverAt(event.mouse) >= 0) {
				active = leverAt(event.mouse);
				activate(active, moving);
				barStep = 0;
				nextFrame = _system->getMillis() + 50;
				play("P34LEVER.WAV");
			} else if (event.type == Common::EVENT_RBUTTONUP ||
			           (event.type == Common::EVENT_LBUTTONUP && exitRegion.contains(event.mouse)) ||
			           (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)) {
				closed = true;
			}
		}
		const uint32 now = _system->getMillis();
		if (!closed && active >= 0 && int32(now - nextFrame) >= 0) {
			const int target = leverDown[active] ? leverFrames - 1 : 0;
			int &lever = leverFrame[active];
			if (lever != target) {
				lever += leverDown[active] ? 1 : -1;
				nextFrame = now + 50;
				if (lever == target && Common::find(moving, moving + barCount, true) != moving + barCount)
					play("P34STEAM.WAV");
			} else {
				++barStep;
				bool moved = false;
				for (uint bar = 0; bar < barCount; ++bar) {
					if (moving[bar]) {
						barFrame[bar] = opened[bar] ? barStep : barFrames - 1 - barStep;
						moved = true;
					}
				}
				nextFrame = now + 30;
				if (!moved || barStep == barFrames - 1)
					active = -1;
			}
			draw();
			if (active < 0 && solved()) {
				flags[resultFlag] = true;
				debug(1, "Black Dahlia: solved original P34 antechamber bars");
				closed = true;
			}
		}
		mouse.advance(now);
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(effects);
	return !shouldQuit();
}

bool BlackDahliaEngine::verifySantiniShutters(Common::FSDirectory &data, const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 5);
	const Common::Path path("BDAHLIA/SCRIPT/C33A.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, path, script))
		return false;
	AgesPanorama light{path, section.appendComponent("C33S1B.PCX"), 0x1584, 540, 100};
	light.verticalOffset = 132;
	if (arrival)
		light = *arrival;
	AgesPanorama dark, returned;
	const auto interact = [&](const AgesPanorama &source, uint16 eventOffset, AgesPanorama &destination) {
		const auto *room = findView(script, &source, source.media);
		ViewInteractionState state;
		bool display = true;
		if (!room || !enterOfficeView(data, section, script, *room, state, display))
			return false;
		const auto event = Common::find_if(room->events.begin(), room->events.end(), [eventOffset](const AgesEvent &candidate) {
			return candidate.offset == eventOffset;
		});
		if (event == room->events.end())
			return false;
		state.horizontalOffset = source.horizontalOffset;
		state.verticalOffset = source.verticalOffset;
		const uint index = event - room->events.begin();
		registerViewHotspot(script, *room, index, state);
		const bool handled = supportsViewHotspot(script, *room, index) &&
		                     runViewCalls(data, section, script, *room, index, state, {}, true, path, &destination);
		_mixer->stopHandle(state.sound);
		return handled && (eventOffset != 0x15c8 || state.mapRequested);
	};
	if (!interact(light, 0x1718, dark) || dark.blockOffset != 0x1f18 ||
	    dark.horizontalOffset != light.horizontalOffset || dark.verticalOffset != light.verticalOffset)
		return false;
	AgesPanorama noTransfer;
	if (!interact(dark, 0x1ff2, noTransfer) || !noTransfer.script.empty() ||
	    !_flags.getValOrDefault(229) || !_flags.getValOrDefault(129) || !_sceneFlags.getValOrDefault("jp333a"))
		return false;
	if (!interact(dark, 0x20a7, returned) || returned.blockOffset != light.blockOffset ||
	    returned.horizontalOffset != light.horizontalOffset || returned.verticalOffset != light.verticalOffset)
		return false;
	debug(1, "Black Dahlia: verified the light switch, shutter clue and return in C33A");
	if (!arrival) {
		_flags[53] = true;
		_sceneFlags["as3d4a"] = true; // D04A's fourth rock reveals the baseboard.
	}
	return interact(returned, 0x15c8, noTransfer) && !_flags.getValOrDefault(53) &&
	       _flags.getValOrDefault(130) && _flags.getValOrDefault(132) && _sceneFlags.getValOrDefault("jp333b2");
}

bool BlackDahliaEngine::verifyGraveyardTunnels(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 6);
	AgesPanorama current;
	AgesScript script;
	Common::Array<Audio::SoundHandle> samples;
	if (arrival)
		current = *arrival;
	const bool entered = !section.empty() &&
	                     (arrival || runScriptChain(data, "c35b", {}, "c34b", section, _flags, _sceneFlags, current, samples));
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	if (!entered || current.blockOffset != 0x1f8c || _compass.empty() ||
	    !loadAgesScript(data, current.script, script))
		return false;

	const uint16 route[] = {0x2054, 0x23bc, 0x24bf, 0x3257, 0x2626, 0x39a0, 0x3aa3, 0x3e10, 0x3f13, 0x4050};
	for (uint16 target : route) {
		const auto *room = findView(script, &current, current.media);
		if (!room)
			return false;
		ViewInteractionState state;
		bool display = true;
		if (!enterOfficeView(data, section, script, *room, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		AgesPanorama next;
		if (link == links.end() || !walkScriptView(data, section, script, *room, *link, state, next)) {
			warning("Black Dahlia: could not walk through C35B from %04x to %04x", current.blockOffset, target);
			return false;
		}
		current = Common::move(next);
		if (target == 0x3f13) {
			_savePanorama = current;
			_saveAvailable = true;
			const auto saved = saveGameState(62, "C35B compass regression");
			_saveAvailable = false;
			AgesPanorama restored;
			if (saved.getCode() != Common::kNoError || loadGameState(62).getCode() != Common::kNoError ||
			    !consumeLoadedGame(data, restored) || restored.blockOffset != current.blockOffset ||
			    restored.entryColumn != current.entryColumn || restored.entryHeading != current.entryHeading ||
			    restored.horizontalOffset != current.horizontalOffset || _compass.empty())
				return false;
			current = Common::move(restored);
		}
	}
	const auto *valves = findView(script, &current, current.media);
	ViewInteractionState state;
	bool display = true;
	AgesPanorama next;
	if (!valves || !enterOfficeView(data, section, script, *valves, state, display) || _flags.getValOrDefault(230))
		return false;
	registerViewHotspot(script, *valves, 0, state);
	if (!supportsViewHotspot(script, *valves, 0) ||
	    !runViewCalls(data, section, script, *valves, 0, state, {}, true, current.script, &next) ||
	    !_flags.getValOrDefault(230) || !_sceneFlags.getValOrDefault("jp336a") ||
	    !next.script.baseName().equalsIgnoreCase("c37b.aex")) {
		warning("Black Dahlia: could not continue from the C35B valves");
		return false;
	}
	if (departure)
		*departure = next;
	debug(1, "Black Dahlia: verified C35B compass, ten walks, P32 and the transfer to C37B");
	return true;
}

bool BlackDahliaEngine::verifySantiniRoute(Common::FSDirectory &data, AgesPanorama &departure) {
	const auto section = readDiscSection(data, 5);
	const Common::Path casefilePath("BDAHLIA/SCRIPT/C31A.AEX");
	AgesScript casefile;
	if (section.empty() || !loadAgesScript(data, casefilePath, casefile) || !_sceneFlags.getValOrDefault("de3d4a") ||
	    !_sceneFlags.getValOrDefault("as3d4a"))
		return false;
	const auto *suspect = casefile.findDetail(0x284c);
	const auto *cemetery = casefile.findDetail(0x2a1f);
	const auto inspect = [&](const AgesBlock *detail, const Common::Array<uint16> &events) {
		return detail && showPagedDocument(data, section, casefile, *detail, true, 0, nullptr, nullptr, 0, events);
	};
	Common::String selected;
	const Common::Point records(360, 60), santini(174, 90), graveyard(460, 315);
	Common::Array<Audio::SoundHandle> samples;
	const auto travel = [&](const char *from, const Common::Point &marker, const char *target, AgesPanorama &next) {
		if (!showWorldMap(data, from, selected, &marker) || !selected.equalsIgnoreCase(target))
			return false;
		samples.clear();
		const bool entered = runScriptChain(data, selected, {}, from, section, _flags, _sceneFlags, next, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return entered;
	};
	AgesPanorama office, house;
	if (!travel("c41a", records, "c31a.aex", office) || office.blockOffset != 0x2100 ||
	    !inspect(suspect, {0x29ab, 0x28c4, 0x28c4, 0x29d5}) || !_sceneFlags.getValOrDefault("pm331ic") ||
	    !_flags.getValOrDefault(53) || !inspect(cemetery, {0x2a76}) || !_flags.getValOrDefault(54) ||
	    !travel("c31a", santini, "c33a.aex", house))
		return false;
	if (house.blockOffset == 0x14a9) {
		AgesScript script;
		if (!loadAgesScript(data, house.script, script))
			return false;
		const auto *room = findView(script, &house, house.media);
		ViewInteractionState state;
		bool display = true;
		const uint conversation = 1;
		if (!room || room->events.size() <= conversation || room->events[conversation].offset != 0x14f7 ||
		    !enterOfficeView(data, section, script, *room, state, display))
			return false;
		registerViewHotspot(script, *room, conversation, state);
		if (!runViewCalls(data, section, script, *room, conversation, state, {0x14c4}) ||
		    !_sceneFlags.getValOrDefault("ms333ia") ||
		    !runViewCalls(data, section, script, *room, conversation, state, {}, true, house.script, &house))
			return false;
	}
	if (house.blockOffset != 0x1584 || !verifySantiniShutters(data, &house) ||
	    !travel("c33a", graveyard, "c34a.aex", departure) || !_flags.getValOrDefault(6))
		return false;
	debug(1, "Black Dahlia: verified the casefile clues, Santini's house and the transfer to CD3B");
	return true;
}

bool BlackDahliaEngine::verifyGraveyardFan(Common::FSDirectory &data) {
	const auto section = readDiscSection(data, 6);
	AgesScript script;
	Video::SmackerDecoder video;
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C35B.AEX");
	if (section.empty() || !loadAgesScript(data, scriptPath, script) ||
	    !openSmacker(data, section.appendComponent("C35_4S1.SMK"), video))
		return false;
	const auto room = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.kind == 3 && block.offset == 0x28c9;
	});
	ViewInteractionState state;
	bool display = true;
	state.videoOverlay.create(video.getWidth(), video.getHeight(), Graphics::PixelFormat::createFormatCLUT8());
	state.videoOverlay.clear(255);
	if (room == script.blocks.end() || room->events.size() <= 2 || room->events[2].offset != 0x2980 ||
	    !enterOfficeView(data, section, script, *room, state, display) || !_flags.getValOrDefault(301))
		return false;
	registerViewHotspot(script, *room, 2, state);
	if (!runViewCalls(data, section, script, *room, 2, state) || _flags.getValOrDefault(301) ||
	    !runViewCalls(data, section, script, *room, 2, state) || !_flags.getValOrDefault(301) ||
	    !_sceneAmbientPath.baseName().equalsIgnoreCase("c35fan.wav"))
		return false;
	debug(1, "Black Dahlia: verified both C35B fan switch positions and the original ambient loop");
	return true;
}

bool BlackDahliaEngine::verifyGraveyardLevers(Common::FSDirectory &data) {
	const auto section = readDiscSection(data, 6);
	AgesScript script;
	Image::PCXDecoder image;
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C35B.AEX");
	if (section.empty() || !loadAgesScript(data, scriptPath, script) ||
	    !loadSceneImage(data, section.appendComponent("C35_2S1B.PCX"), image, true))
		return false;
	const auto room = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.kind == 3 && block.offset == 0x2de1;
	});
	ViewInteractionState state;
	bool display = true;
	state.panorama.copyFrom(*image.getSurface());
	_system->getPaletteManager()->setPalette(image.getPalette());
	if (room == script.blocks.end() || room->events.size() <= 11 ||
	    !enterOfficeView(data, section, script, *room, state, display) || _flags.getValOrDefault(301))
		return false;
	for (uint index : {3, 5, 7, 9, 11})
		registerViewHotspot(script, *room, index, state);
	if (state.enabled.getValOrDefault(7, true) || state.enabled.getValOrDefault(11, true) ||
	    !runViewCalls(data, section, script, *room, 3, state) || !_flags.getValOrDefault(301) ||
	    !runViewCalls(data, section, script, *room, 3, state) || _flags.getValOrDefault(301))
		return false;
	for (const uint up : {5, 9}) {
		const uint down = up + 2;
		if (!runViewCalls(data, section, script, *room, up, state) || state.enabled.getValOrDefault(up, true) ||
		    !state.enabled.getValOrDefault(down) || !runViewCalls(data, section, script, *room, down, state) ||
		    !state.enabled.getValOrDefault(up) || state.enabled.getValOrDefault(down, true))
			return false;
	}
	debug(1, "Black Dahlia: verified all three C35B control-room levers and their original clips");
	return true;
}

bool BlackDahliaEngine::verifyGraveyardAntechamber(Common::FSDirectory &data, const AgesPanorama &arrival,
                                                     AgesPanorama &departure) {
	const auto section = readDiscSection(data, 6);
	AgesPanorama grave, winslow, outside, chamber;
	if (section.empty() || !verifyGraveyardTunnels(data, &arrival, &grave) || grave.blockOffset != 0x096f)
		return false;
	AgesScript script;
	bool display = true;
	ViewInteractionState state;
	if (!loadAgesScript(data, grave.script, script))
		return false;
	const auto *cross = findView(script, &grave, grave.media);
	if (!cross || !enterOfficeView(data, section, script, *cross, state, display) ||
	    cross->events.size() < 3 || cross->events[2].offset != 0x0a19 ||
	    !applyViewEvent(data, section, script, *cross, 2, state) || !_sceneFlags.getValOrDefault("vo337b"))
		return false;
	while (_mixer->isSoundHandleActive(state.sound) && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {}
		_system->delayMillis(10);
	}

	const Common::Point museum(80, 277);
	Common::String selected;
	Common::Array<Audio::SoundHandle> samples;
	if (!showWorldMap(data, "c37b", selected, &museum) || !selected.equalsIgnoreCase("c32b.aex") ||
	    !runScriptChain(data, selected, {}, "c37b", section, _flags, _sceneFlags, winslow, samples) ||
	    !loadAgesScript(data, winslow.script, script))
		return false;
	const auto *office = findView(script, &winslow, winslow.media);
	state = {};
	if (!office || !enterOfficeView(data, section, script, *office, state, display))
		return false;
	const auto person = Common::find_if(office->events.begin(), office->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x0751;
	});
	if (person == office->events.end())
		return false;
	const uint speaker = person - office->events.begin();
	registerViewHotspot(script, *office, speaker, state);
	if ((!_sceneFlags.getValOrDefault("dw332ib") && !runViewCalls(data, section, script, *office, speaker, state, {0x06a0})) ||
	    (!_sceneFlags.getValOrDefault("dw332ib1") && !runViewCalls(data, section, script, *office, speaker, state, {0x06be})) ||
	    !runViewCalls(data, section, script, *office, speaker, state, {0x06f4}, false, winslow.script, &outside) ||
	    !_sceneFlags.getValOrDefault("dw332ib2") || outside.blockOffset != 0x0a85 ||
	    !loadAgesScript(data, outside.script, script))
		return false;

	const auto *openCross = findView(script, &outside, outside.media);
	state = {};
	if (!openCross || !enterOfficeView(data, section, script, *openCross, state, display))
		return false;
	registerViewHotspot(script, *openCross, 0, state);
	if (!runViewCalls(data, section, script, *openCross, 0, state, {}, false, outside.script, &chamber) ||
	    !chamber.script.baseName().equalsIgnoreCase("c38b.aex") || !loadAgesScript(data, chamber.script, script))
		return false;
	const auto *gate = findView(script, &chamber, chamber.media);
	state = {};
	if (!gate || !enterOfficeView(data, section, script, *gate, state, display) || _flags.getValOrDefault(231))
		return false;
	registerViewHotspot(script, *gate, 0, state);
	if (!runViewCalls(data, section, script, *gate, 0, state, {}, true, chamber.script, &departure) ||
	    !_flags.getValOrDefault(231) || !departure.script.baseName().equalsIgnoreCase("c39b.aex"))
		return false;
	debug(1, "Black Dahlia: verified the C37B cross clue, Winslow dialogue, P34 and arrival in C39B");
	return true;
}

bool BlackDahliaEngine::verifyGraveyardGrate(Common::FSDirectory &data, const AgesPanorama &arrival, AgesPanorama &departure) {
	const auto section = readDiscSection(data, 6);
	AgesScript script;
	if (section.empty() || !arrival.script.baseName().equalsIgnoreCase("c39b.aex") ||
	    !loadAgesScript(data, arrival.script, script))
		return false;
	const auto *room = findView(script, &arrival, arrival.media);
	ViewInteractionState state;
	bool display = true;
	if (!room || !enterOfficeView(data, section, script, *room, state, display)) {
		warning("Black Dahlia: could not initialize C39B with ambient %s", _sceneAmbientPath.toString().c_str());
		return false;
	}
	const auto grate = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x08b1;
	});
	if (grate == room->events.end())
		return false;
	const uint index = grate - room->events.begin();
	registerViewHotspot(script, *room, index, state);
	const bool played = runViewCalls(data, section, script, *room, index, state);
	if (!played || !_sceneFlags.getValOrDefault("cin339b2") || state.enabled.getValOrDefault(index, true)) {
		AgesEntryResult plan;
		auto flags = _flags;
		auto scenes = _sceneFlags;
		if (script.executeViewEvent(*room, index, flags, scenes, plan)) {
			for (const auto &action : plan.actions)
				debug(1, "Black Dahlia: C39B grate planned %u %s", uint(action.kind), action.media.c_str());
		}
		warning("Black Dahlia: could not complete the C39B grate");
		return false;
	}

	const Common::Point tower(209, 274);
	Common::String selected;
	Common::Array<Audio::SoundHandle> samples;
	if (!showWorldMap(data, "c39b", selected, &tower) || !selected.equalsIgnoreCase("c40.aex") ||
	    !runScriptChain(data, selected, {}, "c39b", section, _flags, _sceneFlags, departure, samples) ||
	    !departure.script.baseName().equalsIgnoreCase("c41b.aex"))
		return false;
	debug(1, "Black Dahlia: verified CIN339B2 and the original map route to the C41B museum");
	return true;
}

bool BlackDahliaEngine::verifyCassandraSecondDream(Common::FSDirectory &data, const AgesPanorama &museum,
                                                      AgesPanorama &departure) {
	const auto section = readDiscSection(data, 6);
	const Common::Point cassandra(293, 165);
	Common::String selected;
	Common::Array<Audio::SoundHandle> samples;
	AgesPanorama room, dream;
	AgesScript script;
	if (section.empty() || !museum.script.baseName().equalsIgnoreCase("c41b.aex") || museum.blockOffset != 0x1643 ||
	    !_flags.getValOrDefault(131) || !showWorldMap(data, "c41b", selected, &cassandra) ||
	    !selected.equalsIgnoreCase("c30b.aex") ||
	    !runScriptChain(data, selected, {}, "c41b", section, _flags, _sceneFlags, room, samples) ||
	    !loadAgesScript(data, room.script, script))
		return false;
	const auto *speaker = findView(script, &room, room.media);
	ViewInteractionState state;
	bool display = true;
	const uint converse = 2;
	if (!speaker || speaker->events.size() <= converse || speaker->events[converse].offset != 0x0bb7 ||
	    !enterOfficeView(data, section, script, *speaker, state, display))
		return false;
	registerViewHotspot(script, *speaker, converse, state);
	if (!runViewCalls(data, section, script, *speaker, converse, state, {0x0b72}, false, room.script, &dream) ||
	    !_flags.getValOrDefault(257) || !dream.script.baseName().equalsIgnoreCase("d04b.aex"))
		return false;
	return verifyDreamPool(data, &dream, &departure);
}

bool BlackDahliaEngine::verifyC29Sullivan(Common::FSDirectory &data, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 5);
	const Common::Point police(74, 160);
	Common::String selected;
	if (!departure)
		_flags[49] = _flags[50] = true;
	if (!showWorldMap(data, "c30a", selected, &police) || !selected.equalsIgnoreCase("c29a.aex"))
		return false;
	AgesPanorama panorama;
	Common::Array<Audio::SoundHandle> samples;
	const bool entered = !section.empty() &&
	                     runScriptChain(data, selected, {}, "c30a", section, _flags, _sceneFlags, panorama, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || panorama.blockOffset != 0x152e || !loadAgesScript(data, panorama.script, script))
		return false;
	const auto *room = findView(script, &panorama, panorama.media);
	if (!room)
		return false;
	const auto speaker = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x1619;
	});
	if (speaker == room->events.end())
		return false;
	const uint index = speaker - room->events.begin();
	ViewInteractionState state;
	state.enabled[index] = true;
	bool display = true;
	if (!enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, index) ||
	    _flags.getValOrDefault(51) || !runViewCalls(data, section, script, *room, index, state, {0x157a}) ||
	    !_sceneFlags.getValOrDefault("bs329ia") || !_flags.getValOrDefault(51) ||
	    !runViewCalls(data, section, script, *room, index, state, {0x15b4}) || !_sceneFlags.getValOrDefault("bs329ib"))
		return false;
	const Common::Point file(360, 60);
	if (!showWorldMap(data, "c29a", selected, &file) || !selected.equalsIgnoreCase("c31a.aex"))
		return false;
	debug(1, "Black Dahlia: verified C29A Sullivan replies and unlocked C31A");
	if (departure) {
		samples.clear();
		const bool arrived = runScriptChain(data, selected, {}, "c29a", section, _flags, _sceneFlags, *departure, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return arrived && departure->blockOffset == 0x2100 && departure->script.baseName().equalsIgnoreCase("c31a.aex");
	}
	return true;
}

bool BlackDahliaEngine::verifyC31Casefile(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 5);
	AgesPanorama panorama;
	Common::Array<Audio::SoundHandle> samples;
	if (arrival)
		panorama = *arrival;
	const bool entered = !section.empty() &&
	                     (arrival || runScriptChain(data, "c31a", {}, "c29a", section, _flags, _sceneFlags, panorama, samples));
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	Common::String note;
	if (!entered || panorama.blockOffset != 0x2100 || !loadAgesScript(data, panorama.script, script) ||
	    !readGameText(data, 332, note))
		return false;
	const auto *room = findView(script, &panorama, panorama.media);
	if (!room)
		return false;
	const auto speaker = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x2352;
	});
	if (speaker == room->events.end())
		return false;
	const uint index = speaker - room->events.begin();
	ViewInteractionState state;
	bool display = true;
	if (!enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, index))
		return false;
	registerViewHotspot(script, *room, index, state);
	if (!runViewCalls(data, section, script, *room, index, state, {0x214c}, true) ||
	    !_sceneFlags.getValOrDefault("pm331ia") || !_sceneFlags.getValOrDefault("pm331a1b") ||
	    Common::find(_notebook.begin(), _notebook.end(), note) == _notebook.end())
		return false;
	Common::String hessNote, destination;
	const Common::Point tower(209, 274);
	if (!readGameText(data, 335, hessNote) || !runViewCalls(data, section, script, *room, index, state, {0x2242}) ||
	    !_flags.getValOrDefault(127) || !_flags.getValOrDefault(55) ||
	    Common::find(_notebook.begin(), _notebook.end(), hessNote) == _notebook.end() ||
	    !showWorldMap(data, "c31a", destination, &tower) || !destination.equalsIgnoreCase("c40.aex"))
		return false;
	debug(1, "Black Dahlia: verified C31A's casefile, Hess interview, notebook entries and the tower map marker");
	if (departure) {
		samples.clear();
		const bool arrived = runScriptChain(data, destination, {}, "c31a", section, _flags, _sceneFlags, *departure, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return arrived && departure->script.baseName().equalsIgnoreCase("c40.aex");
	}
	return true;
}

bool BlackDahliaEngine::verifyTower(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 5);
	Common::String selected;
	const Common::Point tower(209, 274);
	const Common::Point cassandra(293, 165);
	if (section.empty())
		return false;
	AgesPanorama entrance, destination;
	if (arrival) {
		entrance = *arrival;
	} else {
		_flags[50] = _flags[55] = true;
		if (!showWorldMap(data, "c31a", selected, &tower) || !selected.equalsIgnoreCase("c40.aex"))
			return false;
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = runScriptChain(data, selected, {}, "c31a", section, _flags, _sceneFlags, entrance, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!entered || !showWorldMap(data, "c40", selected, &cassandra) || !selected.equalsIgnoreCase("c30a.aex"))
			return false;
	}
	AgesScript script;
	if (entrance.blockOffset != 0x05ef || !loadAgesScript(data, entrance.script, script)) {
		warning("Black Dahlia: tower entrance offset=%04x", entrance.blockOffset);
		return false;
	}
	const auto *view = findView(script, &entrance, entrance.media);
	if (!view)
		return false;
	const auto door = Common::find_if(view->events.begin(), view->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x0681;
	});
	if (door == view->events.end() || _flags.getValOrDefault(232))
		return false;
	const uint index = door - view->events.begin();
	ViewInteractionState state;
	registerViewHotspot(script, *view, index, state);
	const bool supported = supportsViewHotspot(script, *view, index);
	if (!supported ||
	    !runViewCalls(data, section, script, *view, index, state, {}, true, entrance.script, &destination) ||
	    !_flags.getValOrDefault(232) || !destination.script.baseName().equalsIgnoreCase("c41a.aex")) {
		warning("Black Dahlia: tower hotspot=%d solved=%d destination=%s", supported, _flags.getValOrDefault(232), destination.script.toString().c_str());
		return false;
	}
	debug(1, "Black Dahlia: verified the tower map, the delegated door hotspot, P35 and C41A");
	if (departure)
		*departure = destination;
	return true;
}

bool BlackDahliaEngine::verifyC41Museum(Common::FSDirectory &data, AgesPanorama *continuation) {
	const auto section = readDiscSection(data, 5);
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	if (continuation)
		current = *continuation;
	const bool entered = !section.empty() &&
	                     (continuation || runScriptChain(data, "c41a", {}, "c40", section, _flags, _sceneFlags, current, samples));
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || current.blockOffset != 0x08f4 || !loadAgesScript(data, current.script, script))
		return false;
	const uint16 destinations[] = {0x0ac3, 0x0c7c, 0x08f4};
	Common::Array<uint16> inspected;
	for (const uint16 target : destinations) {
		const auto *view = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		Image::PCXDecoder frame;
		if (!view || !enterOfficeView(data, section, script, *view, state, display) ||
		    !loadSceneImage(data, current.media, frame, true))
			return false;
		for (uint index = 0; index < view->events.size(); ++index) {
			AgesFlags flags = _flags;
			AgesSceneFlags scenes = _sceneFlags;
			AgesEntryResult result;
			AgesCall call;
			if (!script.executeViewEvent(*view, index, flags, scenes, result, &call) || !isPanoramaDocumentCall(script, call) ||
			    Common::find(inspected.begin(), inspected.end(), call.target) != inspected.end())
				continue;
			state.enabled[index] = true;
			if (!supportsViewHotspot(script, *view, index) ||
			    !runViewCalls(data, section, script, *view, index, state, {}, true))
				return false;
			inspected.push_back(call.target);
		}
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		AgesPanorama next;
		if (link == links.end() || !walkScriptView(data, section, script, *view, *link, state, next, frame.getSurface()))
			return false;
		current = Common::move(next);
	}
	if (inspected.size() != 11)
		return false;
	debug(1, "Black Dahlia: verified C41A's three walks and %u scripted exhibit details", inspected.size());
	if (continuation)
		*continuation = current;
	return true;
}

bool BlackDahliaEngine::verifyC41Candles(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 6);
	AgesPanorama entrance;
	if (arrival)
		entrance = *arrival;
	else
		_sceneFlags["cin339b2"] = true; // Standalone fixture for the original grate film.
	Common::Array<Audio::SoundHandle> samples;
	const bool entered = !section.empty() &&
	                     (arrival || runScriptChain(data, "c41b", {}, "c40", section, _flags, _sceneFlags, entrance, samples));
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || entrance.blockOffset != 0x1643 || !loadAgesScript(data, entrance.script, script))
		return false;
	const auto *foyer = findView(script, &entrance, entrance.media);
	Image::PCXDecoder frame;
	ViewInteractionState foyerState;
	bool display = true;
	if (!foyer || !loadSceneImage(data, entrance.media, frame, true) ||
	    !enterOfficeView(data, section, script, *foyer, foyerState, display))
		return false;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &entrance, entrance.script, entrance.media, labels, regions, &_flags, &_sceneFlags);
	const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x1812;
	});
	AgesPanorama exhibit;
	if (link == links.end() || !walkScriptView(data, section, script, *foyer, *link, foyerState, exhibit, frame.getSurface()))
		return false;
	const auto *view = findView(script, &exhibit, exhibit.media);
	ViewInteractionState state;
	const uint candles = 5;
	if (!view || view->events.size() <= candles || view->events[candles].offset != 0x1968 ||
	    !enterOfficeView(data, section, script, *view, state, display) || !state.enabled.getValOrDefault(candles, true) ||
	    !supportsViewHotspot(script, *view, candles))
		return false;
	if (!state.enabled.contains(candles))
		state.enabled[candles] = true;
	if (!runViewCalls(data, section, script, *view, candles, state, {}, true) ||
	    !_flags.getValOrDefault(233) || !_flags.getValOrDefault(131))
		return false;
	debug(1, "Black Dahlia: verified the C41B candlestick and the inventory reward through the original script");
	if (departure) {
		labels.clear();
		regions.clear();
		const auto exits = linkedPanoramas(data, script, &exhibit, exhibit.script, exhibit.media, labels, regions, &_flags, &_sceneFlags);
		const auto exit = Common::find_if(exits.begin(), exits.end(), [](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == 0x1643;
		});
		if (exit == exits.end() || !loadSceneImage(data, exhibit.media, frame, true) ||
		    !walkScriptView(data, section, script, *view, *exit, state, *departure, frame.getSurface()))
			return false;
	}
	return true;
}

bool BlackDahliaEngine::verifySecretHall(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 6);
	AgesPanorama entrance;
	if (arrival)
		entrance = *arrival;
	else
		_sceneFlags["de3d4b"] = true;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (section.empty() || (!arrival && !runScriptChain(data, "c41b", {}, "c30b", section, _flags, _sceneFlags, entrance, samples)) ||
	    entrance.blockOffset != 0x1c8e || !loadAgesScript(data, entrance.script, script))
		return false;
	const auto *room = findView(script, &entrance, entrance.media);
	ViewInteractionState roomState;
	bool display = true;
	if (!room || !enterOfficeView(data, section, script, *room, roomState, display) ||
	    !supportsViewHotspot(script, *room, 1) || !applyViewEvent(data, section, script, *room, 1, roomState) ||
	    roomState.enabled.getValOrDefault(1, true))
		return false;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &entrance, entrance.script, entrance.media, labels, regions, &_flags, &_sceneFlags);
	const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x1d63;
	});
	Video::SmackerDecoder video;
	if (link == links.end() || !openSmacker(data, entrance.media, video))
		return false;
	const auto *frame = video.decodeNextFrame();
	AgesPanorama hall;
	if (!frame || !walkScriptView(data, section, script, *room, *link, roomState, hall, frame))
		return false;
	const auto *view = findView(script, &hall, hall.media);
	ViewInteractionState state;
	if (!view || !enterOfficeView(data, section, script, *view, state, display) || state.delayedEvents.size() != 1)
		return false;
	const auto event = state.delayedEvents.front();
	bool fired = false;
	if (event.delay != 10000 || !runDelayedViewEvents(data, section, script, *view, state, event.started + event.delay - 1, fired) ||
	    fired || !runDelayedViewEvents(data, section, script, *view, state, event.started + event.delay, fired) ||
	    !fired || !_sceneFlags.getValOrDefault("pm341pa"))
		return false;
	const uint exit = 4;
	if (view->events.size() <= exit || view->events[exit].offset != 0x1e65 || !supportsViewHotspot(script, *view, exit))
		return false;
	state.enabled[exit] = true;
	AgesPanorama flashback;
	if (!runViewCalls(data, section, script, *view, exit, state, {}, false, hall.script, &flashback) ||
	    !flashback.script.baseName().equalsIgnoreCase("e02.aex"))
		return false;
	debug(1, "Black Dahlia: verified C41B's secret hall, timed vision, and CD4 transfer");
	if (departure)
		*departure = flashback;
	return true;
}

bool BlackDahliaEngine::verifyVault(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 7);
	AgesPanorama entrance;
	if (arrival)
		entrance = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	Common::String entryNote;
	if (section.empty() || !readGameText(data, 326, entryNote) ||
	    (!arrival && !runScriptChain(data, "e02", {}, "cd4", section, _flags, _sceneFlags, entrance, samples)) ||
	    entrance.blockOffset != 0x1656 || Common::find(_notebook.begin(), _notebook.end(), entryNote) == _notebook.end() ||
	    !loadAgesScript(data, entrance.script, script))
		return false;
	const auto *room = findView(script, &entrance, entrance.media);
	ViewInteractionState state;
	bool display = true;
	const uint detail = 0, lock = 2, otherSide = 3;
	if (!room || room->events.size() <= otherSide || room->events[lock].offset != 0x16de ||
	    !enterOfficeView(data, section, script, *room, state, display) ||
	    !supportsViewHotspot(script, *room, detail) || !supportsViewHotspot(script, *room, lock) ||
	    !supportsViewHotspot(script, *room, otherSide))
		return false;
	state.enabled[detail] = true;
	state.enabled[otherSide] = true;
	AgesPanorama passage;
	if (!runViewCalls(data, section, script, *room, detail, state, {}, true) ||
	    !runViewCalls(data, section, script, *room, otherSide, state, {}, true, entrance.script, &passage) ||
	    !_flags.getValOrDefault(234) || !passage.script.baseName().equalsIgnoreCase("e03.aex"))
		return false;
	debug(1, "Black Dahlia: verified E02's detail, delegated lock hotspot and transfer into E03");
	if (departure)
		*departure = passage;
	return true;
}

bool BlackDahliaEngine::verifyTreasureKeys(Common::FSDirectory &data, int doorCount, const AgesPanorama *arrival,
                                            AgesPanorama *departure) {
	const auto section = readDiscSection(data, 7);
	AgesPanorama entrance;
	if (arrival)
		entrance = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (section.empty() || (!arrival && !runScriptChain(data, "e03", {}, "e02", section, _flags, _sceneFlags, entrance, samples)) ||
	    entrance.blockOffset != 0x0b16 || !loadAgesScript(data, entrance.script, script))
		return false;
	const auto *room = findView(script, &entrance, entrance.media);
	ViewInteractionState state;
	bool display = true;
	const uint firstDoor = 1;
	if (!room || room->events.size() <= firstDoor || room->events[firstDoor].offset != 0x0b4c ||
	    !enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, firstDoor))
		return false;
	state.enabled[firstDoor] = true;
	AgesPanorama next;
	if (!runViewCalls(data, section, script, *room, firstDoor, state, {}, true, entrance.script, &next) ||
	    !_flags.getValOrDefault(235) || !_flags.getValOrDefault(341) || !next.script.empty())
		return false;
	debug(1, "Black Dahlia: verified the first E03 door, treasure film and interactive return");
	if (doorCount >= 2) {
		const uint door = 2;
		if (room->events.size() <= door || room->events[door].offset != 0x0d3d || !supportsViewHotspot(script, *room, door))
			return false;
		state.enabled[door] = true;
		if (!runViewCalls(data, section, script, *room, door, state, {}, true, entrance.script, &next) ||
		    !_flags.getValOrDefault(236) || !_flags.getValOrDefault(345) || !next.script.empty())
			return false;
		debug(1, "Black Dahlia: verified the second E03 door and its treasure film");
	}
	if (doorCount >= 3) {
		const auto event = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &candidate) {
			return candidate.offset == 0x0f54;
		});
		if (event == room->events.end()) {
			warning("Black Dahlia: cannot find the third E03 door");
			return false;
		}
		const uint door = event - room->events.begin();
		if (!supportsViewHotspot(script, *room, door)) {
			warning("Black Dahlia: unsupported third E03 door event");
			return false;
		}
		state.enabled[door] = true;
		if (!runViewCalls(data, section, script, *room, door, state, {}, true, entrance.script, &next) ||
		    !_flags.getValOrDefault(237) || _flags.getValOrDefault(239) ||
		    !next.script.baseName().equalsIgnoreCase("e05.aex")) {
			warning("Black Dahlia: third E03 door did not transfer to E05");
			return false;
		}
		debug(1, "Black Dahlia: verified the third E03 door and the transfer to E05");
		if (departure)
			*departure = next;
	}
	return true;
}

bool BlackDahliaEngine::verifyWinchChase(Common::FSDirectory &data, int outcome, const AgesPanorama *arrival,
                                          AgesPanorama *departure) {
	const auto section = readDiscSection(data, 7);
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (section.empty() || (!arrival && !runScriptChain(data, "e05", {}, "e03", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x0ca9 || _lightingTable.empty() || _flashlightFrames.empty() ||
	    !loadAgesScript(data, current.script, script))
		return false;
	const auto walk = [&](uint16 target) {
		const auto *view = findView(script, &current, current.media);
		ViewInteractionState state;
		Image::PCXDecoder image;
		bool display = true;
		if (!view || !loadSceneImage(data, current.media, image, true) ||
		    !enterOfficeView(data, section, script, *view, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target && !candidate.movies.empty();
		});
		AgesPanorama next;
		if (link == links.end() || !walkScriptView(data, section, script, *view, *link, state, next, image.getSurface()))
			return false;
		current = Common::move(next);
		return true;
	};
	if (!walk(0x0db5))
		return false;
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState state;
	bool display = true;
	const Common::Point winch(1250, 300);
	if (!room || !enterOfficeView(data, section, script, *room, state, display) || !state.watchWinch ||
	    !pollWinchWatch(data, section, script, *room, state, winch, 1000) ||
	    !pollWinchWatch(data, section, script, *room, state, winch, 1500) || _sceneFlags.getValOrDefault("vo405f") ||
	    !pollWinchWatch(data, section, script, *room, state, Common::Point(1250, 375), 1501) ||
	    !pollWinchWatch(data, section, script, *room, state, winch, 1600) ||
	    !pollWinchWatch(data, section, script, *room, state, winch, 2101) || !_sceneFlags.getValOrDefault("vo405f") ||
	    state.watchWinch)
		return false;
	_mixer->stopHandle(state.sound);
	if (!walk(0x0ca9) || !walk(0x099d) || !walk(0x0ef3))
		return false;
	const auto *winchRoom = findView(script, &current, current.media);
	ViewInteractionState controls;
	if (!winchRoom || !enterOfficeView(data, section, script, *winchRoom, controls, display))
		return false;
	const auto event = Common::find_if(winchRoom->events.begin(), winchRoom->events.end(), [](const AgesEvent &candidate) {
		return candidate.offset == 0x0f7e;
	});
	if (event == winchRoom->events.end())
		return false;
	const uint index = event - winchRoom->events.begin();
	controls.enabled[index] = true;
	AgesPanorama next;
	if (!supportsViewHotspot(script, *winchRoom, index) ||
	    !runViewCalls(data, section, script, *winchRoom, index, controls, {}, true, current.script, &next) ||
	    !_flags.getValOrDefault(239) || !_flags.getValOrDefault(240) || !_flags.getValOrDefault(241))
		return false;
	if (outcome == 2 &&
	    (!runViewCalls(data, section, script, *winchRoom, index, controls, {}, true, current.script, &next) ||
	     !_flags.getValOrDefault(239) || _flags.getValOrDefault(240) || !_flags.getValOrDefault(241)))
		return false;
	if (!walk(0x0ab6))
		return false;
	debug(1, "Black Dahlia: verified E05's flashlight hint, working winch and return to N1B");
	if (!outcome)
		return true;
	const auto *trap = findView(script, &current, current.media);
	ViewInteractionState result;
	if (!trap || !enterOfficeView(data, section, script, *trap, result, display))
		return false;
	const auto exit = Common::find_if(trap->events.begin(), trap->events.end(), [](const AgesEvent &candidate) {
		return candidate.offset == 0x0ba3;
	});
	if (exit == trap->events.end())
		return false;
	const uint exitIndex = exit - trap->events.begin();
	result.enabled[exitIndex] = true;
	if (!supportsViewHotspot(script, *trap, exitIndex) ||
	    !runViewCalls(data, section, script, *trap, exitIndex, result, {}, false, current.script, &next))
		return false;
	if (outcome == 2) {
		if (result.storyEnded || !next.script.baseName().equalsIgnoreCase("e07.aex") || next.blockOffset != 0x3e7e ||
		    _flashlightFrames.size() != 11 || _compass.empty() || !previewScene(data, 1, &next))
			return false;
		debug(1, "Black Dahlia: verified the escape from E05 and the torch and compass of E07");
		if (departure)
			*departure = next;
		return true;
	}
	if (!result.storyEnded || !next.script.empty() || !_sceneFlags.getValOrDefault("e05lose")) {
		warning("Black Dahlia: E05 loss state terminal=%d transfer=%s film=%d", result.storyEnded,
		        next.script.toString().c_str(), _sceneFlags.getValOrDefault("e05lose"));
		return false;
	}
	debug(1, "Black Dahlia: verified E05's trap and game over");
	return true;
}

bool BlackDahliaEngine::verifyCryptRoute(Common::FSDirectory &data, bool solveTemple, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	const auto section = readDiscSection(data, 8);
	AgesScript script;
	if (section.empty() || (!arrival && !runScriptChain(data, "e07", {}, "e05", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x3e7e || !loadAgesScript(data, current.script, script))
		return false;
	static const uint16 destinations[] = {0x3f5b, 0x55f3, 0x5712, 0x446f, 0x58f1};
	for (const uint16 target : destinations) {
		const auto *view = findView(script, &current, current.media);
		ViewInteractionState state;
		Image::PCXDecoder frame;
		bool display = true;
		if (!view || !loadSceneImage(data, current.media, frame, true) ||
		    !enterOfficeView(data, section, script, *view, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target && !candidate.movies.empty();
		});
		AgesPanorama next;
		if (link == links.end() || !walkScriptView(data, section, script, *view, *link, state, next, frame.getSurface())) {
			warning("Black Dahlia: could not walk to E07 block 0x%x", target);
			return false;
		}
		current = Common::move(next);
	}
	if (current.entryHeading != 300 || !previewScene(data, 1, &current))
		return false;
	_savePanorama = current;
	_saveAvailable = true;
	const auto saved = saveGameState(76, "E07 compass regression");
	_saveAvailable = false;
	AgesPanorama restored;
	if (saved.getCode() != Common::kNoError || loadGameState(76).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, restored) || restored.entryColumn != current.entryColumn ||
	    restored.entryHeading != current.entryHeading || _flashlightFrames.size() != 11 || _compass.empty())
		return false;
	const auto *room = findView(script, &restored, restored.media);
	if (!room)
		return false;
	const auto event = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &candidate) {
		return candidate.offset == 0x59e3;
	});
	if (event == room->events.end())
		return false;
	const uint exit = event - room->events.begin();
	ViewInteractionState state;
	bool display = true;
	AgesPanorama temple;
	if (!enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, exit)) {
		warning("Black Dahlia: E07/N19 exit is unavailable");
		return false;
	}
	state.enabled[exit] = true;
	if (!runViewCalls(data, section, script, *room, exit, state, {}, false, current.script, &temple) ||
	    !temple.script.baseName().equalsIgnoreCase("E11.AEX") || temple.blockOffset != 0x0c6f ||
	    !_flashlightFrames.empty() || !_compass.empty()) {
		warning("Black Dahlia: E07/N19 exit did not reach E11's third door");
		return false;
	}
	debug(1, "Black Dahlia: verified the crypt route through E07/N19 to the third temple door");
	if (!solveTemple) {
		if (departure)
			*departure = temple;
		return true;
	}
	if (!loadAgesScript(data, temple.script, script))
		return false;
	const auto *hall = findView(script, &temple, temple.media);
	ViewInteractionState hallState;
	Video::SmackerDecoder movie;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	if (!hall || !enterOfficeView(data, section, script, *hall, hallState, display) || !openSmacker(data, temple.media, movie))
		return false;
	const auto *frame = movie.decodeNextFrame();
	if (!frame)
		return false;
	_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
	const auto links = linkedPanoramas(data, script, &temple, temple.script, temple.media, labels, regions, &_flags, &_sceneFlags);
	const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x10fd;
	});
	AgesPanorama cylinders;
	if (link == links.end() || !walkScriptView(data, section, script, *hall, *link, hallState, cylinders, frame)) {
		warning("Black Dahlia: could not reach the temple cylinders");
		return false;
	}
	const auto *puzzle = findView(script, &cylinders, cylinders.media);
	ViewInteractionState controls;
	if (!puzzle || !enterOfficeView(data, section, script, *puzzle, controls, display))
		return false;
	AgesPanorama destination;
	for (const uint16 hotspot : {0x12a6, 0x12db, 0x1310, 0x1345}) {
		const auto button = Common::find_if(puzzle->events.begin(), puzzle->events.end(), [hotspot](const AgesEvent &candidate) {
			return candidate.offset == hotspot;
		});
		if (button == puzzle->events.end())
			return false;
		const uint index = button - puzzle->events.begin();
		if (!controls.enabled.contains(index) && supportsViewHotspot(script, *puzzle, index))
			controls.enabled[index] = true;
		if (!supportsViewHotspot(script, *puzzle, index) ||
		    !runViewCalls(data, section, script, *puzzle, index, controls, {}, true, cylinders.script, &destination)) {
			warning("Black Dahlia: could not run temple cylinder hotspot 0x%x", hotspot);
			return false;
		}
		if (_flags.getValOrDefault(243) != (hotspot == 0x1345))
			return false;
		if (hotspot == 0x12a6) {
			const auto positions = _templeFrames;
			_savePanorama = cylinders;
			_saveAvailable = true;
			const auto savedFace = saveGameState(75, "E11 cylinders regression");
			_saveAvailable = false;
			AgesPanorama loaded;
			if (savedFace.getCode() != Common::kNoError || loadGameState(75).getCode() != Common::kNoError ||
			    !consumeLoadedGame(data, loaded) || loaded.blockOffset != cylinders.blockOffset ||
			    _templeFrames.size() != positions.size() ||
			    memcmp(_templeFrames.data(), positions.data(), positions.size()) != 0)
				return false;
		}
	}
	if (!destination.script.baseName().equalsIgnoreCase("e13.aex") || destination.blockOffset != 0x1371)
		return false;
	debug(1, "Black Dahlia: verified all four temple cylinder hotspots, their persistence, and transfer to E13");
	if (departure)
		*departure = destination;
	return true;
}

bool BlackDahliaEngine::verifyRuneChamber(Common::FSDirectory &data, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if ((!arrival && !runScriptChain(data, "e13", {}, "e11", readDiscSection(data, 8), _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x1371 || !loadAgesScript(data, current.script, script))
		return false;
	const auto section = current.media.getParent();
	const auto walk = [&](uint16 target) {
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		if (!room || !enterOfficeView(data, section, script, *room, state, display))
			return false;
		const bool still = isLocalName(current.media.baseName(), ".pcx");
		Image::PCXDecoder image;
		Video::SmackerDecoder movie;
		const Graphics::Surface *frame = nullptr;
		if (still && loadSceneImage(data, current.media, image, true)) {
			frame = image.getSurface();
			_system->getPaletteManager()->setPalette(image.getPalette());
		} else if (!still && openSmacker(data, current.media, movie)) {
			frame = movie.decodeNextFrame();
			_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
		}
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		AgesPanorama next;
		if (!frame || link == links.end() || !walkScriptView(data, section, script, *room, *link, state, next, frame)) {
			warning("Black Dahlia: could not walk to E13 block 0x%x", target);
			return false;
		}
		current = Common::move(next);
		return true;
	};
	const auto click = [&](uint16 address, AgesPanorama &destination) {
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		if (!room || !enterOfficeView(data, section, script, *room, state, display))
			return false;
		const auto hotspot = Common::find_if(room->events.begin(), room->events.end(), [address](const AgesEvent &event) {
			return event.offset == address;
		});
		if (hotspot == room->events.end())
			return false;
		const uint index = hotspot - room->events.begin();
		Video::SmackerDecoder movie;
		if (isLocalName(current.media.baseName(), ".smk") && openSmacker(data, current.media, movie)) {
			state.currentFrame = movie.decodeNextFrame();
			state.horizontalOffset = current.horizontalOffset;
			state.verticalOffset = current.verticalOffset;
			_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
			state.videoOverlay.create(movie.getWidth(), movie.getHeight(), Graphics::PixelFormat::createFormatCLUT8());
			state.videoOverlay.clear(255);
			if (!restoreRuneInserts(data, section, *room, _flags, state.videoOverlay))
				return false;
		}
		if (!state.enabled.contains(index) && supportsViewHotspot(script, *room, index))
			state.enabled[index] = true;
		const bool handled = runViewCalls(data, section, script, *room, index, state, {}, true, current.script, &destination);
		_mixer->stopHandle(state.sound);
		if (!handled)
			warning("Black Dahlia: could not run E13 hotspot 0x%x", address);
		return handled;
	};
	AgesPanorama destination;
	if (!arrival)
		_flags[104] = true; // Standalone fixture for the bag recovered from Helen.
	if (!_flags.getValOrDefault(104))
		return false;
	if (!walk(0x14d6) || !click(0x1748, destination) || !_flags.getValOrDefault(104))
		return false;
	if (!showRunePuzzle(data, _flags, true) || !_flags.getValOrDefault(220))
		return false;
	_savePanorama = current;
	_saveAvailable = true;
	const auto savedRunes = saveGameState(74, "Rune bag regression");
	_saveAvailable = false;
	const auto placed = _runeSlots;
	const auto angle = _runeAngles;
	_runeSlots.clear();
	_runePositions.clear();
	_runeAngles = {kRuneUnsetPitch, 0};
	AgesPanorama restored;
	if (savedRunes.getCode() != Common::kNoError || loadGameState(74).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, restored) || restored.blockOffset != current.blockOffset ||
	    _runeSlots.size() != placed.size() || memcmp(_runeSlots.data(), placed.data(), placed.size()) != 0 || _runeAngles != angle ||
	    !_flags.getValOrDefault(220))
		return false;
	if (!click(0x17c1, destination) || _flags.getValOrDefault(104) || !_sceneFlags.getValOrDefault("e13d") ||
	    !click(0x1748, destination) || !walk(0x17ee) || !click(0x1926, destination) || _flags.getValOrDefault(246))
		return false;
	for (const uint16 windowFlag : {350, 351}) {
		if (!click(0x1a06, destination) || !_flags.getValOrDefault(windowFlag))
			return false;
	}
	if (!walk(0x1b4f) || !walk(0x1c8a))
		return false;
	for (const uint16 windowFlag : {353, 354, 355}) {
		if (!click(0x1de0, destination) || !_flags.getValOrDefault(windowFlag))
			return false;
	}
	for (const uint16 windowFlag : {356, 357}) {
		if (!click(0x1eff, destination) || !_flags.getValOrDefault(windowFlag))
			return false;
	}
	if (!walk(0x14d6) || !walk(0x17ee) || !click(0x1926, destination) || !_flags.getValOrDefault(246) ||
	    !click(0x1b20, destination) || !_flags.getValOrDefault(142) ||
	    !destination.script.baseName().equalsIgnoreCase("E14.AEX") || destination.blockOffset != 0x2076)
		return false;
	debug(1, "Black Dahlia: verified E13 rune windows, goggles and dagger, and transfer to E14");
	if (departure)
		*departure = destination;
	return true;
}

bool BlackDahliaEngine::verifyChurchDialogue(Common::FSDirectory &data, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	const auto section = readDiscSection(data, 8);
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!arrival)
		_flags[142] = true; // Standalone fixture for the dagger acquired on leaving E13.
	if (!_flags.getValOrDefault(142))
		return false;
	if ((!arrival && !runScriptChain(data, "e14", {}, "e13", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x2076 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *view = findView(script, &current, current.media);
	const Common::Array<Common::Array<uint16>> choices = {{0x2090}, {0x20bc}, {}};
	AgesPanorama next;
	if (!view || !visitMovieDialogue(data, current, script, *view, next, choices) ||
	    !_sceneFlags.getValOrDefault("vh414ia") || !_sceneFlags.getValOrDefault("vh414ib") ||
	    _flags.getValOrDefault(142) || !next.script.baseName().equalsIgnoreCase("E16.AEX") ||
	    next.blockOffset != 0x1372 || !previewScene(data, 1, &next))
		return false;
	debug(1, "Black Dahlia: verified both church dialogue topics and transfer to the air base");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyAirBase(Common::FSDirectory &data, bool trunkOnly, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (trunkOnly) {
		const Common::Path path("BDAHLIA/SCRIPT/E16.AEX");
		if (!loadAgesScript(data, path, script))
			return false;
		const auto *trunk = script.findDetail(0x149d);
		AgesEntryResult transfer;
		return trunk && showPagedDocument(data, readDiscSection(data, 9), script, *trunk, true, 0, nullptr, &transfer) &&
		       transfer.script.equalsIgnoreCase("cd5a") && _flags.getValOrDefault(140) && _flags.getValOrDefault(150);
	}
	if ((!arrival && !runScriptChain(data, "e16", {}, "e14", readDiscSection(data, 8), _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x1372 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	const auto section = current.media.getParent();
	ViewInteractionState state;
	bool display = true;
	if (!room || room->events.size() != 4 || !enterOfficeView(data, section, script, *room, state, display) ||
	    state.enabled.getValOrDefault(3, true) || !supportsViewHotspot(script, *room, 2))
		return false;
	state.enabled[2] = true;
	AgesPanorama next;
	if (!runViewCalls(data, section, script, *room, 2, state, {0x13a2}, false, current.script, &next) ||
	    state.enabled.getValOrDefault(3, true) ||
	    !runViewCalls(data, section, script, *room, 2, state, {0x13ce}, false, current.script, &next) ||
	    !_sceneFlags.getValOrDefault("lj416ia") || !_sceneFlags.getValOrDefault("lj416ib") ||
	    !state.enabled.getValOrDefault(3, false) || !supportsViewHotspot(script, *room, 3) ||
	    !runViewCalls(data, section, script, *room, 3, state, {}, true, current.script, &next) ||
	    !_flags.getValOrDefault(140) || !_flags.getValOrDefault(150) ||
	    !next.script.baseName().equalsIgnoreCase("T01.AEX"))
		return false;
	debug(1, "Black Dahlia: verified Jennings, P52, Collins's letters and the transfer to the train");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyFirstTrain(Common::FSDirectory &data, bool throughSleepers, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	const bool fromDining = !throughSleepers || (arrival && arrival->script.baseName().equalsIgnoreCase("t01.aex"));
	const auto section = readDiscSection(data, fromDining ? 9 : 10);
	if ((!arrival && !runScriptChain(data, fromDining ? "cd5a" : "t04a", {}, fromDining ? "e16" : "t01",
	                                section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != (fromDining ? 0x2292 : 0x1156) || !loadAgesScript(data, current.script, script))
		return false;
	const auto walk = [&](uint16 target) {
		const auto section = current.media.getParent();
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		Video::SmackerDecoder movie;
		bool display = true;
		if (!room || !openSmacker(data, current.media, movie))
			return false;
		const auto *frame = movie.decodeNextFrame();
		if (!frame)
			return false;
		state.videoOverlay.create(frame->w, frame->h, Graphics::PixelFormat::createFormatCLUT8());
		state.videoOverlay.clear(255);
		if (!enterOfficeView(data, section, script, *room, state, display)) {
			warning("Black Dahlia: could not initialize train block 0x%x", current.blockOffset);
			return false;
		}
		_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		AgesPanorama next;
		if (link == links.end() || !walkScriptView(data, section, script, *room, *link, state, next, frame)) {
			warning("Black Dahlia: could not walk to train block 0x%x", target);
			return false;
		}
		current = Common::move(next);
		return true;
	};
	const auto click = [&](uint address, AgesPanorama &next) {
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		if (!room)
			return false;
		Video::SmackerDecoder movie;
		if (current.media.baseName().hasSuffixIgnoreCase(".smk") && openSmacker(data, current.media, movie)) {
			state.videoOverlay.create(movie.getWidth(), movie.getHeight(), Graphics::PixelFormat::createFormatCLUT8());
			state.videoOverlay.clear(255);
		}
		const auto section = current.media.getParent();
		if (!enterOfficeView(data, section, script, *room, state, display))
			return false;
		const auto handler = Common::find_if(room->events.begin(), room->events.end(), [address](const AgesEvent &event) {
			return event.offset == address;
		});
		if (handler == room->events.end())
			return false;
		const uint index = handler - room->events.begin();
		if (!supportsViewHotspot(script, *room, index))
			return false;
		state.enabled[index] = true;
		return runViewCalls(data, section, script, *room, index, state, {}, true, current.script, &next);
	};
	if (fromDining) {
		AgesPanorama next;
		if (!walk(0x23e8) || !_sceneFlags.getValOrDefault("jp5t1e") || !_sceneFlags.getValOrDefault("jp5t1f") ||
		    !walk(0x2520) || !click(0x2566, next) || !click(0x252e, next) ||
		    !next.script.baseName().equalsIgnoreCase("T04A.AEX") || next.blockOffset != 0x1156 ||
		    !loadAgesScript(data, next.script, script))
			return false;
		current = Common::move(next);
	}
	if (!walk(0x123d) || !walk(0x1386) || !walk(0x1567))
		return false;
	if (fromDining)
		debug(1, "Black Dahlia: verified the dining car, seating chart and corridor of the first passenger car");
	if (throughSleepers) {
		static const uint16 sleepers[][4] = {
			{0x1687, 0x12c9, 0x1412, 0x15e3},
			{0x16cd, 0x13b3, 0x15b8, 0x1789},
			{0x1863, 0x14cf, 0x16bf, 0x18a0},
			{0x198a, 0x11fc, 0x13cd, 0x1516},
			{0x15f0, 0x1212, 0x135b, 0x152c}
		};
		for (const auto &car : sleepers) {
			AgesPanorama next;
			if (!click(car[0], next) || next.script.empty() || !loadAgesScript(data, next.script, script)) {
				warning("Black Dahlia: could not open the gangway at 0x%x", car[0]);
				return false;
			}
			current = Common::move(next);
			for (uint i = 1; i < ARRAYSIZE(car); ++i) {
				if (!walk(car[i]))
					return false;
			}
		}
		AgesPanorama baggage;
		if (!click(0x1606, baggage) || !baggage.script.baseName().equalsIgnoreCase("T03.AEX") || baggage.blockOffset != 0x1422)
			return false;
		debug(1, "Black Dahlia: verified all six passenger corridors and arrival at the baggage car");
		current = Common::move(baggage);
	}
	if (departure)
		*departure = current;
	return true;
}

bool BlackDahliaEngine::verifyBaggageCar(Common::FSDirectory &data, bool afterCabin, const AgesPanorama *arrival,
                                         AgesPanorama *departure, bool liveReply) {
	const auto section = readDiscSection(data, 10);
	if (!arrival)
		_sceneFlags["jp5t1e"] = true; // Standalone fixture for the ashtray scene in the dining car.
	if (afterCabin && !arrival) {
		// Modes 82 and 85 cover these earlier branches.
		_flags[198] = true;
		_sceneFlags["cin5t2a"] = true;
		_sceneFlags["cin5t5a"] = true;
		_sceneFlags["co5t2ib"] = true;
	}
	AgesPanorama current;
	if (arrival)
		current = *arrival;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if ((!arrival && !runScriptChain(data, "t03", {}, "t04f", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x1422 || !loadAgesScript(data, current.script, script))
		return false;
	for (const uint16 target : {0x19e0, 0x2057, 0}) {
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		Image::PCXDecoder image;
		bool display = true;
		if (!room || !loadSceneImage(data, current.media, image, true))
			return false;
		state.panorama.copyFrom(*image.getSurface());
		_system->getPaletteManager()->setPalette(image.getPalette());
		if (!enterOfficeView(data, section, script, *room, state, display)) {
			warning("Black Dahlia: could not initialize baggage car block 0x%x", current.blockOffset);
			return false;
		}
		const auto click = [&](uint16 address, AgesPanorama &destination) {
			const auto hotspot = Common::find_if(room->events.begin(), room->events.end(), [address](const AgesEvent &event) {
				return event.offset == address;
			});
			if (hotspot == room->events.end())
				return false;
			const uint index = hotspot - room->events.begin();
			if (!state.enabled.contains(index) && supportsViewHotspot(script, *room, index))
				state.enabled[index] = true;
			if (!runViewCalls(data, section, script, *room, index, state, {}, true, current.script, &destination)) {
				AgesFlags flags = _flags;
				AgesSceneFlags scenes = _sceneFlags;
				AgesEntryResult plan;
				AgesCall call;
				const bool parsed = script.executeViewEvent(*room, index, flags, scenes, plan, &call);
				warning("Black Dahlia: could not execute baggage car hotspot 0x%x (event %u, enabled %d, parsed %d, call %u, actions %u)",
				        address, index, state.enabled.getValOrDefault(index, false), parsed, uint(call.kind), plan.actions.size());
				return false;
			}
			return true;
		};
		AgesPanorama next;
		if (current.blockOffset == 0x1422) {
			// A continuous return from Winslow already has the route map from the first conductor visit.
			if ((!afterCabin || !arrival) && !click(0x16de, next))
				return false;
			if (!_flags.getValOrDefault(137) || state.enabled.getValOrDefault(8, true) ||
			    state.enabled.getValOrDefault(9, true))
				return false;
		}
		if (!target) {
			if (!click(0x2278, next) || !next.script.baseName().equalsIgnoreCase("T02.AEX") ||
			    next.blockOffset != 0x1a01)
				return false;
			current = Common::move(next);
			break;
		}
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		if (link == links.end() || !walkScriptView(data, section, script, *room, *link, state, next))
			return false;
		current = Common::move(next);
	}
	if (!loadAgesScript(data, current.script, script))
		return false;
	const auto *hall = findView(script, &current, current.media);
	ViewInteractionState walkState;
	Image::PCXDecoder hallImage;
	if (!hall || !loadSceneImage(data, current.media, hallImage, true))
		return false;
	_system->getPaletteManager()->setPalette(hallImage.getPalette());
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
	const auto office = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x1b83;
	});
	AgesPanorama destination;
	if (office == links.end() || !walkScriptView(data, section, script, *hall, *office, walkState, destination, hallImage.getSurface()))
		return false;
	const auto *room = findView(script, &destination, destination.media);
	ViewInteractionState state;
	AgesPanorama next;
	bool display = true;
	const uint conductor = 1;
	if (!room || room->events.size() <= conductor || room->events[conductor].offset != 0x1c43) {
		warning("Black Dahlia: conductor office lacks event 0x1c43 at index %u", conductor);
		return false;
	}
	if (!enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, conductor)) {
		warning("Black Dahlia: could not initialize the conductor's dialogue");
		return false;
	}
	state.enabled[conductor] = true;
	const uint16 choice = afterCabin ? 0x1c14 : 0x1b9e;
	if (!runViewCalls(data, section, script, *room, conductor, state, {choice}, false, current.script, &next, 0,
	                  liveReply ? nullptr : "Matt Collins")) {
		warning("Black Dahlia: could not complete conductor choice 0x%x", choice);
		return false;
	}
	if (!afterCabin && (!_sceneFlags.getValOrDefault("co5t2ia") || !_sceneFlags.getValOrDefault("co5t2ib"))) {
		warning("Black Dahlia: conductor conversation did not finish (IA %d, IB %d)",
		        _sceneFlags.getValOrDefault("co5t2ia"), _sceneFlags.getValOrDefault("co5t2ib"));
		return false;
	}
	const auto walkTo = [&](const AgesPanorama &from, const AgesBlock &view, ViewInteractionState &local,
	                        uint16 target, AgesPanorama &to) {
		const auto route = linkedPanoramas(data, script, &from, from.script, from.media, labels, regions, &_flags, &_sceneFlags);
		const auto found = Common::find_if(route.begin(), route.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		return found != route.end() && walkScriptView(data, section, script, view, *found, local, to);
	};
	if (afterCabin) {
		if (!_sceneFlags.getValOrDefault("co5t2if"))
			return false;
		ViewInteractionState returnState;
		if (!walkTo(destination, *room, state, 0x1a01, current) ||
		    hall->events.size() <= 2 || hall->events[2].offset != 0x1ab6 || !supportsViewHotspot(script, *hall, 2))
			return false;
		returnState.enabled[2] = true;
		if (!runViewCalls(data, section, script, *hall, 2, returnState, {}, true, current.script, &next) ||
		    !next.script.baseName().equalsIgnoreCase("T03.AEX") || next.blockOffset != 0x2057 ||
		    !loadAgesScript(data, next.script, script))
			return false;
		for (uint16 target : {0x19e0, 0x1422}) {
			current = Common::move(next);
			const auto *baggage = findView(script, &current, current.media);
			ViewInteractionState walk;
			if (!baggage || !walkTo(current, *baggage, walk, target, next))
				return false;
		}
		const auto *baggage = findView(script, &next, next.media);
		ViewInteractionState plan;
		Image::PCXDecoder backdrop;
		if (!baggage || !loadSceneImage(data, next.media, backdrop, true))
			return false;
		plan.panorama.copyFrom(*backdrop.getSurface());
		_system->getPaletteManager()->setPalette(backdrop.getPalette());
		AgesPanorama stay;
		if (!enterOfficeView(data, section, script, *baggage, plan, display) || !plan.enabled.getValOrDefault(8) ||
		    !runViewCalls(data, section, script, *baggage, 8, plan, {}, true, next.script, &stay) ||
		    !_sceneFlags.getValOrDefault("baggage_chart2"))
			return false;
		debug(1, "Black Dahlia: verified the second conductor conversation and baggage chart inspection");
		if (departure)
			*departure = next;
		return true;
	}
	if (departure) {
		ViewInteractionState returnState;
		if (!walkTo(destination, *room, state, 0x1a01, current) ||
		    hall->events.size() <= 2 || hall->events[2].offset != 0x1ab6)
			return false;
		registerViewHotspot(script, *hall, 2, returnState);
		if (!runViewCalls(data, section, script, *hall, 2, returnState, {}, true, current.script, &next) ||
		    !next.script.baseName().equalsIgnoreCase("t03.aex") || next.blockOffset != 0x2057 ||
		    !loadAgesScript(data, next.script, script))
			return false;
		for (uint16 target : {0x19e0, 0x1422}) {
			current = Common::move(next);
			const auto *baggage = findView(script, &current, current.media);
			ViewInteractionState local;
			if (!baggage || !walkTo(current, *baggage, local, target, next))
				return false;
		}
		*departure = next;
	}

	debug(1, "Black Dahlia: verified the train blueprint, the initial baggage gates, and asked the conductor about Collins");
	return true;
}

bool BlackDahliaEngine::verifyBaggageTimer(Common::FSDirectory &data, bool escape, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	const auto section = readDiscSection(data, 10);
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (arrival)
		current = *arrival;
	else
		_sceneFlags["co5t2ib"] = true; // Standalone fixture for the conversation enabling the spool.
	if ((!arrival && !runScriptChain(data, "t03", {}, "t04f", section, _flags, _sceneFlags, current, samples)) ||
	    !loadAgesScript(data, current.script, script))
		return false;
	const auto walk = [&](const AgesBlock &room, ViewInteractionState &state, uint16 target) {
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		AgesPanorama next;
		if (link == links.end() || !walkScriptView(data, section, script, room, *link, state, next))
			return false;
		current = Common::move(next);
		return true;
	};
	const auto enter = [&](const AgesBlock &room, ViewInteractionState &state) {
		Image::PCXDecoder image;
		bool display = true;
		if (!loadSceneImage(data, current.media, image, true))
			return false;
		state.panorama.copyFrom(*image.getSurface());
		_system->getPaletteManager()->setPalette(image.getPalette());
		return enterOfficeView(data, section, script, room, state, display);
	};
	const auto click = [&](const AgesBlock &room, ViewInteractionState &state, uint16 address, AgesPanorama &next) {
		const auto event = Common::find_if(room.events.begin(), room.events.end(), [address](const AgesEvent &candidate) {
			return candidate.offset == address;
		});
		if (event == room.events.end())
			return false;
		const uint index = event - room.events.begin();
		if (!state.enabled.contains(index) && supportsViewHotspot(script, room, index))
			state.enabled[index] = true;
		return runViewCalls(data, section, script, room, index, state, {}, true, current.script, &next);
	};
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState initial;
	AgesPanorama next;
	if (!room || !enter(*room, initial) || !click(*room, initial, 0x1742, next) ||
	    !_flags.getValOrDefault(138) || initial.enabled.getValOrDefault(9, true) ||
	    !walk(*room, initial, 0x19e0))
		return false;
	room = findView(script, &current, current.media);
	ViewInteractionState state;
	bool fired = false;
	if (!room || !enter(*room, state) || !inventorySignal(data, 138, room->name, _flags, _sceneFlags).empty()) {
		warning("Black Dahlia: could not initialize the suitcase panorama");
		return false;
	}
	if (!click(*room, state, 0x1ce3, next)) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		const bool parsed = script.executeViewEvent(*room, 7, flags, scenes, result);
		warning("Black Dahlia: suitcase hotspot failed (enabled %d, parsed %d, actions %u)",
		        state.enabled.getValOrDefault(7, false), parsed, result.actions.size());
		return false;
	}
	if (_suitcaseDelay != 10000 ||
	    !pollBaggageTimer(data, section, script, *room, state, _suitcaseStarted + _suitcaseDelay - 1, fired) || fired)
		return false;
	if (!escape) {
		if (!pollBaggageTimer(data, section, script, *room, state, _suitcaseStarted + _suitcaseDelay, fired) ||
		    !fired || state.storyEnded || _suitcaseDelay || _sceneFlags.getValOrDefault("jp5t3a") ||
		    !click(*room, state, 0x1ce3, next))
			return false;
		fired = false;
	}
	if (!runViewCalls(data, section, script, *room, 0, state, {}, true, current.script, &next, 138) ||
	    _flags.getValOrDefault(138) || !_flags.getValOrDefault(198) || !_sceneFlags.getValOrDefault("jp5t3b") ||
	    !pollBaggageTimer(data, section, script, *room, state, _suitcaseStarted + _suitcaseDelay, fired) ||
	    fired || !_suitcaseTiedPhase || _suitcaseDelay != 10000)
		return false;
	if (!escape) {
		if (!pollBaggageTimer(data, section, script, *room, state, _suitcaseStarted + _suitcaseDelay, fired) ||
		    !fired || !state.storyEnded || _suitcaseDelay)
			return false;
		debug(1, "Black Dahlia: verified the suitcase fallback, retry and timed game over");
		return true;
	}
	_suitcaseStarted = _system->getMillis();
	_savePanorama = current;
	_saveAvailable = true;
	const auto saved = saveGameState(73, "T03 suitcase regression");
	_saveAvailable = false;
	_suitcaseDelay = 0;
	if (saved.getCode() != Common::kNoError || loadGameState(73).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, current) || !_suitcaseDelay || !_suitcaseTiedPhase ||
	    !walk(*room, state, 0x2057))
		return false;
	room = findView(script, &current, current.media);
	ViewInteractionState exit;
	if (!room || !enter(*room, exit) || !click(*room, exit, 0x2278, next) ||
	    !next.script.baseName().equalsIgnoreCase("T02.AEX") || next.blockOffset != 0x2446 || _suitcaseDelay)
		return false;
	debug(1, "Black Dahlia: verified the tied suitcase, timer persistence and escape to the vacant conductor's office");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyConductorDesk(Common::FSDirectory &data, const AgesPanorama *arrival,
                                            AgesPanorama *departure) {
	const auto section = readDiscSection(data, 10);
	AgesPanorama hallway, office, next;
	if (arrival)
		office = *arrival;
	else
		_sceneFlags["cin5t2b"] = true; // Standalone fixture for the vacant conductor's office.
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	if (arrival) {
		if (office.blockOffset != 0x2446 || !loadAgesScript(data, office.script, script))
			return false;
	} else {
		if (!runScriptChain(data, "t02", {}, "t03", section, _flags, _sceneFlags, hallway, samples) ||
		    hallway.blockOffset != 0x1ae5 || !loadAgesScript(data, hallway.script, script))
			return false;
		const auto *hall = findView(script, &hallway, hallway.media);
		Image::PCXDecoder image;
		if (!hall || !loadSceneImage(data, hallway.media, image, true))
			return false;
		ViewInteractionState walkState;
		_system->getPaletteManager()->setPalette(image.getPalette());
		const auto links = linkedPanoramas(data, script, &hallway, hallway.script, hallway.media, labels, regions, &_flags, &_sceneFlags);
		const auto entrance = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == 0x2446;
		});
		if (entrance == links.end() || !walkScriptView(data, section, script, *hall, *entrance, walkState, office, image.getSurface()))
			return false;
	}
	const auto *room = findView(script, &office, office.media);
	ViewInteractionState state;
	const uint desk = 0;
	if (!room || room->events.empty() || room->events[desk].offset != 0x2454 || !supportsViewHotspot(script, *room, desk))
		return false;
	state.enabled[desk] = true;
	if (!runViewCalls(data, section, script, *room, desk, state, {}, true, office.script, &next) ||
	    !next.script.empty() || !_sceneFlags.getValOrDefault("t02_room_assign") ||
	    !_flags.getValOrDefault(301) || _flags.getValOrDefault(302) || _flags.getValOrDefault(303))
		return false;
	const auto exits = linkedPanoramas(data, script, &office, office.script, office.media, labels, regions, &_flags, &_sceneFlags);
	const auto exit = Common::find_if(exits.begin(), exits.end(), [&](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x1ae5;
	});
	if (exit == exits.end() || !walkScriptView(data, section, script, *room, *exit, state, next))
		return false;
	debug(1, "Black Dahlia: verified the vacant conductor office, drawer, seating chart and return to the hallway");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::followTrainRoute(Common::FSDirectory &data, const uint16 *steps, uint count, AgesPanorama &current) {
	for (uint i = 0; i < count; ++i) {
		const uint16 address = steps[i];
		debug(1, "Black Dahlia: train route step %u at %s/%04x uses %04x", i + 1,
		      current.script.baseName().c_str(), current.blockOffset, address);
		const auto section = current.media.getParent();
		AgesScript script;
		if (!loadAgesScript(data, current.script, script))
			return false;
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		Image::PCXDecoder image;
		Video::SmackerDecoder movie;
		const Graphics::Surface *frame = nullptr;
		if (current.media.baseName().hasSuffixIgnoreCase(".pcx")) {
			if (!loadSceneImage(data, current.media, image, true))
				return false;
			frame = image.getSurface();
			state.panorama.copyFrom(*frame);
			_system->getPaletteManager()->setPalette(image.getPalette());
		} else if (openSmacker(data, current.media, movie)) {
			frame = movie.decodeNextFrame();
			if (!frame)
				return false;
			state.videoOverlay.create(frame->w, frame->h, Graphics::PixelFormat::createFormatCLUT8());
			state.videoOverlay.clear(255);
			_system->getPaletteManager()->setPalette(movie.getPalette(), 0, 256);
		}
		if (!room || !frame || !enterOfficeView(data, section, script, *room, state, display))
			return false;
		const auto trigger = Common::find_if(room->events.begin(), room->events.end(), [address](const AgesEvent &event) {
			return event.offset == address;
		});
		AgesPanorama next;
		if (trigger != room->events.end()) {
			const auto index = uint(trigger - room->events.begin());
			registerViewHotspot(script, *room, index, state);
			if (!runViewCalls(data, section, script, *room, index, state, {}, false, current.script, &next) ||
			    next.script.empty())
				return false;
		} else {
			Common::Array<Common::String> labels;
			Common::Array<PanoramaHotspot> regions;
			const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
			const auto link = Common::find_if(links.begin(), links.end(), [address](const PanoramaLink &candidate) {
				return candidate.view.blockOffset == address;
			});
			if (link == links.end() || !walkScriptView(data, section, script, *room, *link, state, next, frame))
				return false;
		}
		current = Common::move(next);
	}
	return true;
}

bool BlackDahliaEngine::verifyWinslowCabin(Common::FSDirectory &data, bool wrongDoors, const AgesPanorama *arrival,
                                           AgesPanorama *departure) {
	const auto section = readDiscSection(data, 10);
	AgesPanorama current, next;
	if (arrival)
		current = *arrival;
	else
		_sceneFlags["t02_room_assign"] = true; // Standalone fixture for the conductor's seating chart.
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if ((!arrival && !runScriptChain(data, "t04d", {}, "t04c", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x1361 || !loadAgesScript(data, current.script, script))
		return false;
	const auto click = [&](uint16 address, ViewInteractionState &state) {
		const auto *room = findView(script, &current, current.media);
		if (!room)
			return false;
		const auto event = Common::find_if(room->events.begin(), room->events.end(), [address](const AgesEvent &candidate) {
			return candidate.offset == address;
		});
		if (event == room->events.end())
			return false;
		const uint index = event - room->events.begin();
		if (!state.enabled.contains(index) && supportsViewHotspot(script, *room, index))
			state.enabled[index] = true;
		return runViewCalls(data, section, script, *room, index, state, {}, true, current.script, &next);
	};
	ViewInteractionState corridor;
	if (wrongDoors) {
		for (uint16 flag : {251, 252, 253}) {
			if (!click(0x1473, corridor) || !_flags.getValOrDefault(flag) || corridor.storyEnded)
				return false;
		}
		if (!click(0x1473, corridor) || !corridor.storyEnded || !next.script.empty() ||
		    !_sceneFlags.getValOrDefault("cin5t4b") || !_sceneFlags.getValOrDefault("t03lose"))
			return false;
		debug(1, "Black Dahlia: verified the three wrong-door warnings and the fourth attempt's game over");
		return true;
	}
	if (!click(0x149e, corridor) || !next.script.baseName().equalsIgnoreCase("T05.AEX") ||
	    next.blockOffset != 0x0b31 || !_sceneFlags.getValOrDefault("jp5t4b") ||
	    !loadAgesScript(data, next.script, script))
		return false;
	current = Common::move(next);
	next = {};
	ViewInteractionState cabin;
	if (!click(0x0b8c, cabin) || !_sceneFlags.getValOrDefault("jp5t5a") || !next.script.empty() ||
	    !click(0x0c0a, cabin) || !_sceneFlags.getValOrDefault("cin5t5a") ||
	    !next.script.baseName().equalsIgnoreCase("T04D.AEX") || next.blockOffset != 0x14cf)
		return false;
	debug(1, "Black Dahlia: verified Winslow's door, the two cabin papers and the return to T04D");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesArrival(Common::FSDirectory &data, bool solveCrate, const AgesPanorama *arrival,
                                                AgesPanorama *departure) {
	const auto section = readDiscSection(data, 10);
	AgesPanorama current, seat, next;
	if (arrival) {
		current = *arrival;
	} else {
		if (solveCrate) {
			if (!verifyWinslowCrate(data))
				return false;
		} else {
			_flags[247] = true; // Standalone fixture for the solved crate.
		}
		_sceneFlags["cin5t1a"] = true;
		_sceneFlags["cin5t5a"] = true;
		_sceneFlags["cin5t2b"] = true;
	}
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if ((!arrival && !runScriptChain(data, "t01", {}, "t04a", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x25dd || !_flags.getValOrDefault(247) || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	Image::PCXDecoder image;
	if (!room || !loadSceneImage(data, current.media, image, true))
		return false;
	ViewInteractionState walkState;
	_system->getPaletteManager()->setPalette(image.getPalette());
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
	const auto aisle = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x269d;
	});
	if (aisle == links.end() || !walkScriptView(data, section, script, *room, *aisle, walkState, seat, image.getSurface())) {
		warning("Black Dahlia: could not reach Alice in T01/N3");
		return false;
	}
	const auto *diningRoom = findView(script, &seat, seat.media);
	ViewInteractionState state;
	const uint alice = 2;
	if (!diningRoom || diningRoom->events.size() <= alice || diningRoom->events[alice].offset != 0x2756 ||
	    !supportsViewHotspot(script, *diningRoom, alice)) {
		warning("Black Dahlia: Alice's dialogue hotspot is unavailable (block 0x%x, events %u)",
		        seat.blockOffset, diningRoom ? diningRoom->events.size() : 0);
		return false;
	}
	state.enabled[alice] = true;
	for (const uint16 choice : {0x26d3, 0x26ff, 0x2727}) {
		if (!runViewCalls(data, section, script, *diningRoom, alice, state, {choice}, false, seat.script, &next) ||
		    !next.script.empty()) {
			warning("Black Dahlia: could not complete Alice's choice 0x%x", choice);
			return false;
		}
	}
	if (!runViewCalls(data, section, script, *diningRoom, alice, state, {}, true, seat.script, &next) ||
	    !next.script.baseName().equalsIgnoreCase("L01.AEX") || next.blockOffset != 0x118c ||
	    !_flags.getValOrDefault(60) || !_flags.getValOrDefault(61) || !_flags.getValOrDefault(65) ||
	    _flags.getValOrDefault(137) || _flags.getValOrDefault(138))
		return false;
	debug(1, "Black Dahlia: verified Alice's conversation, CD5B transfer and arrival in Los Angeles");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesPhone(Common::FSDirectory &data, uint16 choice) {
	const auto section = readDiscSection(data, 11);
	AgesScript script;
	if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/L01.AEX"), script))
		return false;
	const auto *room = script.getInitialView("start");
	const uint phoneHotspot = 1;
	const auto *phone = script.findDetail(0x136b);
	if (!room || room->offset != 0x118c || room->events.size() <= phoneHotspot ||
	    room->events[phoneHotspot].offset != 0x11b9 || !supportsViewHotspot(script, *room, phoneHotspot) || !phone)
		return false;
	if (choice == 0x13f2 || !choice) {
		if (!showPagedDocument(data, section, script, *phone, true, 0, nullptr, nullptr, 0x13f2) ||
		    !_flags.getValOrDefault(64) || _flags.getValOrDefault(62) || !_sceneFlags.getValOrDefault("to5l1ic"))
			return false;
	}
	if (choice == 0x13f2)
		return true;
	if (!choice)
		_sceneFlags["rc5l2ic2"] = true; // Standalone fixture for the freight clue.
	if (!showPagedDocument(data, section, script, *phone, true, 0, nullptr, nullptr, 0x141e) ||
	    !_flags.getValOrDefault(62) || !_sceneFlags.getValOrDefault("to5l1id"))
		return false;
	debug(1, "Black Dahlia: verified the hotel telephone, police and freight map unlocks");
	return true;
}

bool BlackDahliaEngine::verifyTrainAndLosAngelesMaps(Common::FSDirectory &data) {
	const Common::Point baggage(280, 300);
	Common::String selected;
	if (!showWorldMap(data, "t01", selected, &baggage) || !selected.empty())
		return false;
	_flags[79] = true;
	if (!showWorldMap(data, "t01", selected, &baggage) || !selected.equalsIgnoreCase("t03.aex"))
		return false;
	const Common::Point freight(282, 20);
	if (!showWorldMap(data, "l01", selected, &freight) || !selected.empty())
		return false;
	_flags[62] = true;
	_sceneFlags["sc5l2ib2"] = true;
	if (!showWorldMap(data, "l01", selected, &freight) || !selected.equalsIgnoreCase("l03.aex") ||
	    !_flags.getValOrDefault(361))
		return false;
	debug(1, "Black Dahlia: verified the train and Los Angeles maps, locked destinations and WMAP11");
	return true;
}

bool BlackDahliaEngine::verifyWarehouse(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 11);
	if (!arrival) {
		_flags[61] = true; // Standalone fixture for the CD5B map.
		_flags[60] = true;
	} else if (!arrival->script.baseName().equalsIgnoreCase("l01.aex")) {
		return false;
	}
	Common::String selected;
	const Common::Point warehouse(34, 269);
	const Common::Point hotel(253, 250);
	if (!showWorldMap(data, "l01", selected, &warehouse) || !selected.equalsIgnoreCase("l02.aex"))
		return false;
	AgesPanorama current, next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, "l01", section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x1fd8 || !loadAgesScript(data, current.script, script))
		return false;
	const auto click = [&](uint16 address, const Common::Array<uint16> &choices = {}, uint16 item = 0) {
		const auto *room = findView(script, &current, current.media);
		if (!room)
			return false;
		ViewInteractionState state;
		uint index = 0;
		if (!item) {
			const auto handler = Common::find_if(room->events.begin(), room->events.end(), [&](const AgesEvent &event) {
				return event.offset == address;
			});
			if (handler == room->events.end())
				return false;
			index = handler - room->events.begin();
			if (!supportsViewHotspot(script, *room, index))
				return false;
			state.enabled[index] = true;
		}
		next = {};
		if (!runViewCalls(data, section, script, *room, index, state, choices, true, current.script, &next, item)) {
			warning("Black Dahlia: warehouse event 0x%x failed (item %u)", address, item);
			return false;
		}
		if (!next.script.empty())
			current = Common::move(next);
		return true;
	};
	if (!click(0x2092) || !_flags.getValOrDefault(141) || !click(0x201c) || current.blockOffset != 0x21a6 ||
	    !click(0x2217, {0x21c0}) || !_sceneFlags.getValOrDefault("sc5l2ia") ||
	    !click(0, {}, 141) || current.blockOffset != 0x2301 || !_sceneFlags.getValOrDefault("sc5l2ib") ||
	    !click(0x2435, {0x23a8}) || current.blockOffset != 0x21a6 || _flags.getValOrDefault(141) ||
	    !_flags.getValOrDefault(139) || !_sceneFlags.getValOrDefault("sc5l2ib1") ||
	    !click(0x2297) || current.blockOffset != 0x1fd8 ||
	    !click(0x2057) || current.blockOffset != 0x247b ||
	    !click(0, {}, 139) || current.blockOffset != 0x247b || !_flags.getValOrDefault(139) ||
	    _flags.getValOrDefault(199) || !_sceneFlags.getValOrDefault("rc5l2pb") ||
	    !click(0x2783) || current.blockOffset != 0x1fd8)
		return false;
	// WMAP11 advances the express parcel through two travel steps and arrival.
	const auto travel = [&](const char *from, const Common::Point &marker, const char *destination, bool enter) {
		if (!showWorldMap(data, from, selected, &marker) || !selected.equalsIgnoreCase(destination))
			return false;
		if (!enter)
			return true;
		return runScriptChain(data, selected, {}, from, section, _flags, _sceneFlags, current, samples);
	};
	if (!travel("l02", hotel, "l01.aex", arrival != nullptr) || !_flags.getValOrDefault(361) ||
	    !travel("l01", warehouse, "l02.aex", arrival != nullptr) || !_flags.getValOrDefault(362) ||
	    !travel("l02", hotel, "l01.aex", arrival != nullptr) || !_flags.getValOrDefault(365) ||
	    !travel("l01", warehouse, "l02.aex", true) ||
	    !click(0x2057) || current.blockOffset != 0x247b ||
	    !click(0, {}, 139) || current.blockOffset != 0x1fd8 ||
	    _flags.getValOrDefault(139) || !_sceneFlags.getValOrDefault("rc5l2ic2"))
		return false;
	const auto receiving = inventorySignal(data, 139, "l02_receiving", _flags, _sceneFlags);
	if (!receiving.empty())
		return false;
	debug(1, "Black Dahlia: verified the warehouse package, express service and receiving clue for ABC Freight");
	if (departure && !travel("l02", hotel, "l01.aex", true))
		return false;
	if (departure)
		*departure = current;
	return true;
}

bool BlackDahliaEngine::verifyWinslowCrate(Common::FSDirectory &data, const AgesPanorama *arrival, bool live) {
	const auto section = readDiscSection(data, 10);
	AgesPanorama current, next;
	if (arrival)
		current = *arrival;
	else
		_sceneFlags["baggage_chart2"] = true; // Standalone fixture for the baggage chart.
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if ((!arrival && !runScriptChain(data, "t03", {}, "t02", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x2057 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	const uint crate = 7;
	Image::PCXDecoder backdrop;
	if (!room || room->events.size() <= crate || room->events[crate].offset != 0x22d3 ||
	    !loadSceneImage(data, current.media, backdrop, true))
		return false;
	ViewInteractionState state;
	state.panorama.copyFrom(*backdrop.getSurface());
	bool display = true;
	if (!enterOfficeView(data, section, script, *room, state, display) || !state.enabled.getValOrDefault(crate, true) ||
	    !supportsViewHotspot(script, *room, crate)) {
		warning("Black Dahlia: the crate hotspot is unavailable (enabled %d)", state.enabled.getValOrDefault(crate, true));
		return false;
	}
	state.enabled[crate] = true;
	if (_flags.getValOrDefault(247) ||
	    !runViewCalls(data, section, script, *room, crate, state, {}, !live, current.script, &next) ||
	    !next.script.empty() || !_flags.getValOrDefault(247) || !_sceneFlags.getValOrDefault("jp5t3e") ||
	    state.enabled.getValOrDefault(crate, true)) {
		warning("Black Dahlia: crate command ended with flag %d, film %d and hotspot enabled %d",
		        _flags.getValOrDefault(247), _sceneFlags.getValOrDefault("jp5t3e"), state.enabled.getValOrDefault(crate, true));
		return false;
	}
	debug(1, "Black Dahlia: verified AGES command 59, JP5T3E and the solved crate hotspot");
	return true;
}

bool BlackDahliaEngine::verifyFreightOffice(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 11);
	if (!arrival)
		_flags[62] = true; // Standalone fixture for the call from the hotel.
	else if (!arrival->script.baseName().equalsIgnoreCase("l01.aex"))
		return false;
	Common::String selected;
	const Common::Point freight(282, 20);
	if (!showWorldMap(data, "l01", selected, &freight) || !selected.equalsIgnoreCase("l03.aex"))
		return false;
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, "l01", section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x10c0 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	Image::PCXDecoder backdrop;
	if (!room || !loadSceneImage(data, current.media, backdrop, true))
		return false;
	ViewInteractionState state;
	state.panorama.copyFrom(*backdrop.getSurface());
	for (uint index : {0, 2, 1}) {
		state.enabled[index] = true;
		if (!supportsViewHotspot(script, *room, index) ||
		    !runViewCalls(data, section, script, *room, index, state, {}, true, current.script))
			return false;
	}
	if (!_flags.getValOrDefault(63) || !_sceneFlags.getValOrDefault("jp5l3a") ||
	    !_sceneFlags.getValOrDefault("vo5l3c") || !_sceneFlags.getValOrDefault("vo5l3d"))
		return false;
	const Common::Point station(441, 39);
	if (!previewScene(data, 19, &current) ||
	    !showWorldMap(data, "l03", selected, &station) || !selected.equalsIgnoreCase("l04.aex"))
		return false;
	debug(1, "Black Dahlia: verified the freight desk, memo, cabinets, correct manifest and station unlock");
	if (departure)
		*departure = current;
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesPolice(Common::FSDirectory &data, const AgesPanorama *arrival,
                                               AgesPanorama *departure) {
	const auto section = readDiscSection(data, 11);
	if (!arrival) {
		_flags[63] = true;
		_flags[64] = true;
		_sceneFlags["cin5t1b2"] = true;
	} else if (!arrival->script.baseName().equalsIgnoreCase("l07.aex")) {
		return false;
	}
	const char *previous = arrival ? "l07" : "l03";
	Common::String selected;
	const Common::Point station(441, 39);
	if (!showWorldMap(data, previous, selected, &station) || !selected.equalsIgnoreCase("l04.aex"))
		return false;
	AgesPanorama hotel, diner, next;
	Common::Array<Audio::SoundHandle> samples;
	if (!runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, hotel, samples) ||
	    !hotel.script.baseName().equalsIgnoreCase("l01.aex") || _flags.getValOrDefault(63) ||
	    !_sceneFlags.getValOrDefault("sg5l4ia"))
		return false;
	const Common::Point restaurant(407, 195);
	AgesScript script;
	if (!showWorldMap(data, "l01", selected, &restaurant) || !selected.equalsIgnoreCase("l05.aex") ||
	    !runScriptChain(data, selected, {}, "l01", section, _flags, _sceneFlags, diner, samples) ||
	    diner.blockOffset != 0x0652 || !loadAgesScript(data, diner.script, script))
		return false;
	const auto *room = findView(script, &diner, diner.media);
	ViewInteractionState state;
	bool display = true;
	if (!room || !enterOfficeView(data, section, script, *room, state, display))
		return false;
	const auto eventAt = [&](uint16 address) {
		return Common::find_if(room->events.begin(), room->events.end(),
		                       [address](const AgesEvent &event) { return event.offset == address; });
	};
	const auto maxwellEvent = eventAt(0x06b0);
	const auto menu = eventAt(0x0736);
	const auto voice = eventAt(0x0760);
	if (maxwellEvent == room->events.end() || menu == room->events.end() || voice == room->events.end() ||
	    !supportsViewHotspot(script, *room, maxwellEvent - room->events.begin()) ||
	    !supportsViewHotspot(script, *room, menu - room->events.begin()) ||
	    !supportsViewHotspot(script, *room, voice - room->events.begin()) ||
	    !applyViewEvent(data, section, script, *room, voice - room->events.begin(), state) ||
	    !_sceneFlags.getValOrDefault("vo5l5a"))
		return false;
	const uint maxwell = maxwellEvent - room->events.begin();
	state.enabled[maxwell] = true;
	for (const uint16 choice : {0x066d, 0x068b}) {
		if (!runViewCalls(data, section, script, *room, maxwell, state, {choice}, false, diner.script, &next) || !next.script.empty())
			return false;
	}
	if (!_sceneFlags.getValOrDefault("sm5l5ia") || !_sceneFlags.getValOrDefault("sm5l5ib") ||
	    !runViewCalls(data, section, script, *room, maxwell, state, {}, true, diner.script, &next) ||
	    !next.script.baseName().equalsIgnoreCase("l01.aex") || _flags.getValOrDefault(64) ||
	    !_sceneFlags.getValOrDefault("cin5l5b"))
		return false;
	debug(1, "Black Dahlia: verified the L04 station, both Maxwell topics, the diner voice and the hotel return");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesMuseum(Common::FSDirectory &data, const AgesPanorama *arrival,
                                               AgesPanorama *departure) {
	const auto section = readDiscSection(data, 11);
	if (!arrival)
		_flags[65] = true; // Standalone fixture for the CD5B map.
	else if (!arrival->script.baseName().equalsIgnoreCase("l03.aex"))
		return false;
	const char *previous = arrival ? "l03" : "l01";
	Common::String selected;
	const Common::Point museum(57, 84);
	if (!showWorldMap(data, previous, selected, &museum) || !selected.equalsIgnoreCase("l06.aex"))
		return false;
	AgesPanorama current, next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x0aa2 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState state;
	bool display = true;
	if (!room || !enterOfficeView(data, section, script, *room, state, display))
		return false;
	const auto click = [&](uint16 address, const Common::Array<uint16> &choices = {}) {
		const auto event = Common::find_if(room->events.begin(), room->events.end(),
		                                  [address](const AgesEvent &candidate) { return candidate.offset == address; });
		if (event == room->events.end())
			return false;
		const uint index = event - room->events.begin();
		if (!supportsViewHotspot(script, *room, index))
			return false;
		if (!state.enabled.contains(index))
			state.enabled[index] = true;
		if (choices.empty() && (address == 0x0b2b || address == 0x0b87))
			return applyViewEvent(data, section, script, *room, index, state);
		return runViewCalls(data, section, script, *room, index, state, choices, true, current.script, &next);
	};
	if (!click(0x0b2b, {0x0ae8}) || !click(0x0b2b, {0x0b06}) || !click(0x0b2b) ||
	    !_sceneFlags.getValOrDefault("mu5l6ia") || !_sceneFlags.getValOrDefault("mu5l6ib") ||
	    !_sceneFlags.getValOrDefault("mu5l6pc") ||
	    !click(0x0b87) || !_sceneFlags.getValOrDefault("jp5l6a") ||
	    !click(0x0c63) || !click(0x0be5) || !click(0x0c39) ||
	    !_flags.getValOrDefault(143) || !_flags.getValOrDefault(66))
		return false;
	const Common::Point nextDestination(231, 173);
	if (!previewScene(data, 19, &current) ||
	    !showWorldMap(data, "l06", selected, &nextDestination) || !selected.equalsIgnoreCase("l07.aex"))
		return false;
	debug(1, "Black Dahlia: verified Underhill, the museum details, the letter and the L07 unlock");
	if (departure)
		*departure = current;
	return true;
}

bool BlackDahliaEngine::verifyLizzieIntroduction(Common::FSDirectory &data, AgesPanorama &arrival) {
	const auto section = readDiscSection(data, 11);
	Common::String selected;
	const Common::Point lizzie(231, 173);
	if (!showWorldMap(data, "l06", selected, &lizzie) || !selected.equalsIgnoreCase("l07.aex"))
		return false;
	AgesPanorama next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, "l06", section, _flags, _sceneFlags, arrival, samples) ||
	    arrival.blockOffset != 0x1b47 || !loadAgesScript(data, arrival.script, script))
		return false;
	const auto *outside = findView(script, &arrival, arrival.media);
	ViewInteractionState exterior;
	return outside && runViewCalls(data, section, script, *outside, 0, exterior, {}, true, arrival.script, &next, 140) &&
	       _sceneFlags.getValOrDefault("ib5l7ia") && next.script.empty();
}

bool BlackDahliaEngine::verifyLosAngelesDeparture(Common::FSDirectory &data, const AgesPanorama *arrival,
                                                  AgesPanorama *departure) {
	const auto section = readDiscSection(data, 11);
	Common::String selected = "l07.aex";
	AgesPanorama current, next;
	if (!arrival) {
		_flags[66] = _flags[143] = _flags[140] = true;
		if (!verifyLizzieIntroduction(data, current))
			return false;
		_sceneFlags["sg5l4ia"] = _sceneFlags["cin5l5b"] = true;
	} else {
		const Common::Point lizzie(231, 173);
		if (!arrival->script.baseName().equalsIgnoreCase("l01.aex") ||
		    !_sceneFlags.getValOrDefault("ib5l7ia") || !_sceneFlags.getValOrDefault("sg5l4ia") ||
		    !_sceneFlags.getValOrDefault("cin5l5b") || !showWorldMap(data, "l01", selected, &lizzie) ||
		    !selected.equalsIgnoreCase("l07.aex"))
			return false;
	}
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, "l01", section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x1bfe || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	if (!room)
		return false;
	const auto event = Common::find_if(room->events.begin(), room->events.end(),
	                                  [](const AgesEvent &candidate) { return candidate.offset == 0x1cd4; });
	if (event == room->events.end())
		return false;
	const uint index = event - room->events.begin();
	ViewInteractionState state;
	bool display = true;
	if (!enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, index))
		return false;
	state.enabled[index] = true;
	if (!runViewCalls(data, section, script, *room, index, state, {0x1c42}, false, current.script, &next) ||
	    !next.script.empty() || !_sceneFlags.getValOrDefault("es5l7ia") ||
	    !runViewCalls(data, section, script, *room, index, state, {0x1c60}, false, current.script, &next) ||
	    !next.script.baseName().equalsIgnoreCase("l08.aex") || next.blockOffset != 0x25fb ||
	    !_sceneFlags.getValOrDefault("cin5l7b") || !_flags.getValOrDefault(10))
		return false;
	debug(1, "Black Dahlia: verified Ike, Lizzie, CD6A and the entrance to L08");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifySecondLosAngelesMap(Common::FSDirectory &data) {
	Common::String selected;
	const Common::Point first(213, 267), second(107, 89), third(444, 181);
	_flags[67] = true; // CD6A enables the first three locations.
	_flags[68] = true;
	_flags[72] = true;
	_sceneFlags["cin608b"] = true; // The hotel reception has already started the pass request.
	if (!showWorldMap(data, "l08", selected, &first) || !selected.empty() || _flags.getValOrDefault(367) ||
	    !showWorldMap(data, "l08", selected, &second) || !selected.equalsIgnoreCase("l09.aex") ||
	    !_flags.getValOrDefault(367) || _flags.getValOrDefault(369) ||
	    !showWorldMap(data, "l09", selected, &third) || !selected.equalsIgnoreCase("l14.aex") ||
	    !_flags.getValOrDefault(369))
		return false;
	debug(1, "Black Dahlia: verified the CD6 map and both WMAP12 steps for the hotel pass");
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesPass(Common::FSDirectory &data, const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 12);
	const Common::Path path("BDAHLIA/SCRIPT/L08.AEX");
	AgesScript script;
	if (!loadAgesScript(data, path, script))
		return false;
	const auto *room = Common::find_if(script.blocks.begin(), script.blocks.end(),
	                                  [](const AgesBlock &block) { return block.offset == 0x25fb; });
	const uint pass = 2;
	Image::PCXDecoder backdrop;
	if (room == script.blocks.end() || room->events.size() <= pass || room->events[pass].offset != 0x2692 ||
	    !loadSceneImage(data, section.appendComponent(room->media), backdrop, true))
		return false;
	ViewInteractionState after;
	after.panorama.copyFrom(*backdrop.getSurface());
	bool display = true;
	if (arrival) {
		if (!arrival->script.baseName().equalsIgnoreCase("l08.aex") || arrival->blockOffset != room->offset)
			return false;
	} else {
		ViewInteractionState before;
		before.panorama.copyFrom(after.panorama);
		if (!enterOfficeView(data, section, script, *room, before, display) ||
		    before.enabled.getValOrDefault(pass, true) || display)
			return false;
		_sceneFlags["cin608b"] = true; // Standalone fixture for the hotel request.
		_flags[68] = true;
		_flags[72] = true;
		Common::String selected;
		const Common::Point alley(107, 89), station(444, 181);
		if (!showWorldMap(data, "l08", selected, &alley) || !selected.equalsIgnoreCase("l09.aex") ||
		    !showWorldMap(data, "l09", selected, &station) || !selected.equalsIgnoreCase("l14.aex"))
			return false;
	}
	if (!_flags.getValOrDefault(369) || !enterOfficeView(data, section, script, *room, after, display) ||
	    !after.enabled.getValOrDefault(pass) || !supportsViewHotspot(script, *room, pass))
		return false;
	if (!runViewCalls(data, section, script, *room, pass, after, {}, true, path) ||
	    after.enabled.getValOrDefault(pass, true) || !_flags.getValOrDefault(147) ||
	    !_flags.getValOrDefault(74) || !_sceneFlags.getValOrDefault("vo608e"))
		return false;
	debug(1, "Black Dahlia: verified the hotel pass after two trips, item 147 and the L16 unlock");
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesHotelDialogue(Common::FSDirectory &data, AgesPanorama *departure, bool continuous) {
	const auto section = readDiscSection(data, 12);
	if (!continuous)
		_sceneFlags["jp612b"] = true; // Standalone fixture for the event in L12.
	AgesPanorama current, next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, "l08", {}, continuous ? "l14" : "l12", section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x273a || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState maxwell;
	bool display = true;
	if (!room || !enterOfficeView(data, section, script, *room, maxwell, display) ||
	    maxwell.pendingMenu < 0 ||
	    !runViewCalls(data, section, script, *room, maxwell.pendingMenu, maxwell, {0x2778}, false, current.script, &next) ||
	    !next.script.empty() || !maxwell.enabled.getValOrDefault(2) ||
	    !runViewCalls(data, section, script, *room, 2, maxwell, {0x27d4}, false, current.script, &next) ||
	    next.blockOffset != 0x28a2 || next.horizontalOffset != 715 - kWidth / 2 ||
	    next.verticalOffset != 106 || !_sceneFlags.getValOrDefault("cin608c"))
		return false;
	current = Common::move(next);
	next = {};
	const auto *alice = findView(script, &current, current.media);
	ViewInteractionState conversation;
	conversation.enabled[2] = true;
	if (!alice || !enterOfficeView(data, section, script, *alice, conversation, display) ||
	    !runViewCalls(data, section, script, *alice, 2, conversation, {0x28db}, false, current.script, &next) ||
	    !next.script.empty() ||
	    !runViewCalls(data, section, script, *alice, 2, conversation, {}, false, current.script, &next) ||
	    next.blockOffset != 0x25fb || !_sceneFlags.getValOrDefault("ac608pa"))
		return false;
	debug(1, "Black Dahlia: verified Maxwell's active menu, both hotel dialogues and the return to reception");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesAlley(Common::FSDirectory &data, AgesPanorama *departure, bool continuous) {
	const auto section = readDiscSection(data, 12);
	if (!continuous)
		_flags[68] = true; // Standalone fixture for CD6A's map unlock.
	Common::String selected;
	const Common::Point alley(107, 89);
	if (!showWorldMap(data, "l08", selected, &alley) || !selected.equalsIgnoreCase("l09.aex"))
		return false;
	AgesPanorama current, next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, "l08", section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x1c59 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	const auto eventAt = [](const AgesBlock &view, uint16 address) {
		return Common::find_if(view.events.begin(), view.events.end(),
		                       [address](const AgesEvent &event) { return event.offset == address; });
	};
	if (!room)
		return false;
	const auto ike = eventAt(*room, 0x21fb);
	ViewInteractionState exterior;
	bool display = true;
	if (ike == room->events.end() || !enterOfficeView(data, section, script, *room, exterior, display))
		return false;
	const uint ikeIndex = ike - room->events.begin();
	exterior.enabled[ikeIndex] = true;
	const Common::Array<Common::Array<uint16>> topics{{0x1ca4}, {0x1cc2, 0x1e7a}, {0x1cef, 0x1ef7}, {0x1d1c, 0x1f74}};
	for (const auto &choices : topics) {
		if (!supportsViewHotspot(script, *room, ikeIndex) ||
		    !runViewCalls(data, section, script, *room, ikeIndex, exterior, choices, false, current.script, &next) ||
		    !next.script.empty())
			return false;
	}
	if (!_sceneFlags.getValOrDefault("ib6a1a") || !_sceneFlags.getValOrDefault("ib6a1b1") ||
	    !_sceneFlags.getValOrDefault("ib6a1b2b"))
		return false;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto route = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
	const auto walk = Common::find_if(route.begin(), route.end(), [](const PanoramaLink &link) {
		return link.view.blockOffset == 0x22a4;
	});
	Video::SmackerDecoder movie;
	const auto *frame = openSmacker(data, current.media, movie) ? movie.decodeNextFrame() : nullptr;
	if (walk == route.end() || !frame || !walkScriptView(data, section, script, *room, *walk, exterior, next, frame))
		return false;
	current = Common::move(next);
	room = findView(script, &current, current.media);
	ViewInteractionState steps;
	if (!room || !enterOfficeView(data, section, script, *room, steps, display))
		return false;
	const auto stairs = eventAt(*room, 0x2352);
	if (stairs == room->events.end())
		return false;
	const uint index = stairs - room->events.begin();
	steps.enabled[index] = true;
	next = {};
	if (!supportsViewHotspot(script, *room, index) ||
	    !runViewCalls(data, section, script, *room, index, steps, {}, true, current.script, &next) ||
	    !next.script.baseName().equalsIgnoreCase("l10.aex") || next.blockOffset != 0x0883)
		return false;
	debug(1, "Black Dahlia: verified Ike's nested dialogue, alley walk and stairs to L10");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::visitLosAngelesWindow(Common::FSDirectory &data, const AgesPanorama &current, const AgesScript &script,
                                            const AgesBlock &view, AgesPanorama &next, uint16 testEvent) {
	const auto section = current.media.getParent();
	Image::PCXDecoder image;
	ScriptMouse mouse(data);
	if (!loadSceneImage(data, current.media, image, true, 600) ||
	    image.getSurface()->w != 600 || image.getSurface()->h != 600 || !mouse.showDefault())
		return false;
	const Common::Point origin((kWidth - kPanoramaWidth) / 2, (kHeight - kPanoramaHeight) / 2);
	const Common::Rect viewport(origin.x, origin.y, origin.x + kPanoramaWidth, origin.y + kPanoramaHeight);
	const int maxCrop = image.getSurface()->h - viewport.height();
	int crop = CLIP(current.verticalOffset, 0, maxCrop);
	const auto draw = [&](const Graphics::Surface &surface) {
		_system->copyRectToScreen(surface.getBasePtr(0, crop), surface.pitch, origin.x, origin.y, viewport.width(), viewport.height());
		_system->updateScreen();
	};
	_system->fillScreen(0);
	_system->getPaletteManager()->setPalette(image.getPalette());
	draw(*image.getSurface());
	const auto scroll = [&](int row) {
		const int target = CLIP(row, 0, maxCrop);
		if (target != crop) {
			crop = target;
			draw(*image.getSurface());
		}
	};
	const auto select = [&](const Common::Point &pos) -> int {
		if (!viewport.contains(pos))
			return -1;
		const Common::Point source = pos - origin + Common::Point(0, crop);
		for (uint i = 0; i < view.events.size(); ++i) {
			if (script.getHotspotBounds(view.events[i], true).contains(source))
				return i;
		}
		return -1;
	};
	const auto interact = [&](uint index) {
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult result;
		if (!script.executeViewEvent(view, index, flags, scenes, result))
			return false;
		int column = current.horizontalOffset;
		int row = crop;
		for (const auto &action : result.actions) {
			switch (action.kind) {
			case AgesEntryAction::kPlaySample: {
				auto *file = data.createReadStreamForMember(section.appendComponent(action.media));
				auto *wave = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
				if (!wave)
					return false;
				_mixer->playStream(Audio::Mixer::kSFXSoundType, nullptr, wave);
				break;
			}
			case AgesEntryAction::kPlayMovie: {
				Video::SmackerDecoder clip;
				if (!openSmacker(data, section.appendComponent(action.media), clip) ||
				    clip.getWidth() != image.getSurface()->w || clip.getHeight() != image.getSurface()->h)
					return false;
				clip.start();
				while (!clip.endOfVideo() && !interrupted()) {
					updateSceneMusic();
					if (clip.needsUpdate()) {
						const auto *frame = clip.decodeNextFrame();
						if (!frame)
							return false;
						if (clip.hasDirtyPalette())
							_system->getPaletteManager()->setPalette(clip.getPalette(), 0, 256);
						draw(*frame);
					}
					_system->delayMillis(5);
				}
				break;
			}
			case AgesEntryAction::kSetNextNode:
				column = int(action.second) - kWidth / 2;
				row = action.first;
				break;
			case AgesEntryAction::kSetPage:
			case AgesEntryAction::kSetActivePlay:
				break;
			default:
				return false;
			}
		}
		if (result.view) {
			if (result.view->kind != 3 && result.view->kind != 4)
				return false;
			next = {current.script, section.appendComponent(result.view->media), result.view->offset, column, current.brightness};
			next.verticalOffset = row;
			_flags = Common::move(flags);
			_sceneFlags = Common::move(scenes);
			return !shouldQuit();
		}
		Common::Array<Audio::SoundHandle> samples;
		return !result.script.empty() && runScriptChain(data, result.script, result.entry, "l11", section, flags, scenes, next, samples);
	};
	if (testEvent) {
		for (uint i = 0; i < view.events.size(); ++i) {
			if (view.events[i].offset != testEvent)
				continue;
			auto bounds = script.getHotspotBounds(view.events[i], true);
			scroll(bounds.top + bounds.height() / 2 - viewport.height() / 2);
			bounds.clip(Common::Rect(0, crop, viewport.width(), crop + viewport.height()));
			if (bounds.isEmpty())
				return false;
			const Common::Point point = origin + Common::Point(bounds.left + bounds.width() / 2, bounds.top - crop + bounds.height() / 2);
			return select(point) == int(i) && mouse.select(script.getHotspotCursor(view.events[i])) && interact(i);
		}
		return false;
	}
	int dragY = -1;
	int dragTop = crop;
	bool dragged = false;
	debug(1, "Black Dahlia: opened fixed view %s at (%d,%d), %dx%d from row %d",
	      view.name.c_str(), origin.x, origin.y, viewport.width(), viewport.height(), crop);
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return interact(0);
			if ((event.type == Common::EVENT_WHEELUP || event.type == Common::EVENT_WHEELDOWN) && viewport.contains(event.mouse))
				scroll(crop + (event.type == Common::EVENT_WHEELUP ? -24 : 24));
			if (event.type == Common::EVENT_LBUTTONDOWN && viewport.contains(event.mouse)) {
				dragY = event.mouse.y;
				dragTop = crop;
				dragged = false;
			} else if (dragY >= 0 && event.type == Common::EVENT_MOUSEMOVE && (dragged || ABS(event.mouse.y - dragY) > 4)) {
				dragged = true;
				scroll(dragTop + dragY - event.mouse.y);
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				dragY = -1;
				dragged = false;
			} else if (event.type == Common::EVENT_LBUTTONUP && dragY >= 0) {
				dragY = -1;
				if (dragged)
					continue;
				const int target = select(event.mouse);
				if (target >= 0)
					return interact(target);
			}
		}
		const int target = select(_eventMan->getMousePos());
		if (target >= 0)
			mouse.select(script.getHotspotCursor(view.events[target]));
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::verifyLosAngelesRoom(Common::FSDirectory &data, const AgesPanorama *arrival,
                                            AgesPanorama *departure) {
	const auto section = readDiscSection(data, 12);
	AgesPanorama current, next;
	if (arrival)
		current = *arrival;
	else
		_sceneFlags["ib6a1b1"] = true; // Standalone fixture for Ike's clue about the window.
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if ((!arrival && !runScriptChain(data, "l10", {}, "l09", section, _flags, _sceneFlags, current, samples)) ||
	    current.blockOffset != 0x0883 || !loadAgesScript(data, current.script, script))
		return false;
	const auto resolveEvent = [](const AgesBlock &view, uint16 address) {
		return Common::find_if(view.events.begin(), view.events.end(),
		                       [address](const AgesEvent &event) { return event.offset == address; });
	};
	const auto click = [&](const AgesBlock &view, ViewInteractionState &state, uint16 address, bool document = false) {
		const auto event = resolveEvent(view, address);
		if (event == view.events.end())
			return false;
		const uint index = event - view.events.begin();
		if (!state.enabled.contains(index))
			state.enabled[index] = true;
		next = {};
		return supportsViewHotspot(script, view, index) &&
		       runViewCalls(data, section, script, view, index, state, {}, document, current.script, &next);
	};
	bool display = true;
	for (const uint16 target : {0x098b, 0x0aba}) {
		const auto *room = findView(script, &current, current.media);
		Image::PCXDecoder backdrop;
		ViewInteractionState state;
		if (!room || !loadSceneImage(data, current.media, backdrop, true) ||
		    !enterOfficeView(data, section, script, *room, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [target](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == target;
		});
		if (link == links.end() || !walkScriptView(data, section, script, *room, *link, state, next, backdrop.getSurface()))
			return false;
		current = Common::move(next);
	}
	const auto *hallway = findView(script, &current, current.media);
	ViewInteractionState hall;
	Image::PCXDecoder backdrop;
	if (!hallway || !loadSceneImage(data, current.media, backdrop, true))
		return false;
	hall.panorama.copyFrom(*backdrop.getSurface());
	if (!enterOfficeView(data, section, script, *hallway, hall, display))
		return false;
	const auto openWindow = resolveEvent(*hallway, 0x0bcb);
	const auto door = resolveEvent(*hallway, 0x0c75);
	if (door == hallway->events.end() || openWindow == hallway->events.end() ||
	    !applyViewEvent(data, section, script, *hallway, door - hallway->events.begin(), hall) ||
	    !_sceneFlags.getValOrDefault("jp610a") ||
	    !applyViewEvent(data, section, script, *hallway, openWindow - hallway->events.begin(), hall) ||
	    !_sceneFlags.getValOrDefault("l10z1") ||
	    !click(*hallway, hall, 0x0b78) || !next.script.baseName().equalsIgnoreCase("l11.aex") ||
	    next.blockOffset != 0x07fa || !loadAgesScript(data, next.script, script))
		return false;
	current = Common::move(next);
	const auto *escape = findView(script, &current, current.media);
	ViewInteractionState outside;
	if (!escape || !enterOfficeView(data, section, script, *escape, outside, display) ||
	    !click(*escape, outside, 0x0855) || next.blockOffset != 0x0954)
		return false;
	current = Common::move(next);
	const uint16 events[] = {0x09bc, 0x0ab7, 0x0ba4, 0x0c91};
	const uint16 targets[] = {0x0a4f, 0x0b3c, 0x0c29, 0x0840};
	for (uint i = 0; i < ARRAYSIZE(events); ++i) {
		const auto *window = findView(script, &current, current.media);
		if (!window || !visitLosAngelesWindow(data, current, script, *window, next, events[i]) ||
		    next.blockOffset != targets[i])
			return false;
		current = Common::move(next);
	}
	if (!current.script.baseName().equalsIgnoreCase("l12.aex") || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState bedroom;
	if (!room || !enterOfficeView(data, section, script, *room, bedroom, display) ||
	    !click(*room, bedroom, 0x0874, true) || !_flags.getValOrDefault(145) ||
	    !_sceneFlags.getValOrDefault("jp612b") || !click(*room, bedroom, 0x09b0) ||
	    !next.script.baseName().equalsIgnoreCase("l11.aex") || next.blockOffset != 0x07fa)
		return false;
	debug(1, "Black Dahlia: verified the hallway, fire escape, four window views and L12 key");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::verifyFireEscapeReturn(Common::FSDirectory &data, AgesPanorama &current,
                                             AgesPanorama &station) {
	const auto section = readDiscSection(data, 12);
	const auto transfer = [&](uint16 address, const char *destination, uint16 block) {
		AgesScript script;
		AgesPanorama next;
		if (!loadAgesScript(data, current.script, script))
			return false;
		const auto *room = findView(script, &current, current.media);
		ViewInteractionState state;
		bool display = true;
		if (!room || !enterOfficeView(data, section, script, *room, state, display))
			return false;
		const auto *event = Common::find_if(room->events.begin(), room->events.end(),
		                                    [address](const AgesEvent &event) { return event.offset == address; });
		if (event == room->events.end())
			return false;
		const uint index = event - room->events.begin();
		registerViewHotspot(script, *room, index, state);
		if (!runViewCalls(data, section, script, *room, index, state, {}, false, current.script, &next) ||
		    !next.script.baseName().equalsIgnoreCase(destination) || next.blockOffset != block)
			return false;
		current = Common::move(next);
		return true;
	};
	if (!current.script.baseName().equalsIgnoreCase("l11.aex") || current.blockOffset != 0x07fa ||
	    !_flags.getValOrDefault(145) || !_sceneFlags.getValOrDefault("jp612b") ||
	    !transfer(0x082d, "L10.AEX", 0x0aba))
		return false;
	AgesScript hall;
	if (!loadAgesScript(data, current.script, hall))
		return false;
	for (const uint16 target : {0x098b, 0x0883}) {
		const auto *room = findView(hall, &current, current.media);
		Image::PCXDecoder backdrop;
		ViewInteractionState state;
		bool display = true;
		if (!room || !loadSceneImage(data, current.media, backdrop, true))
			return false;
		state.panorama.copyFrom(*backdrop.getSurface());
		_system->getPaletteManager()->setPalette(backdrop.getPalette());
		if (!enterOfficeView(data, section, hall, *room, state, display))
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto route = linkedPanoramas(data, hall, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
		const auto walk = Common::find_if(route.begin(), route.end(), [target](const PanoramaLink &link) {
			return link.view.blockOffset == target;
		});
		AgesPanorama next;
		if (walk == route.end() || !walkScriptView(data, section, hall, *room, *walk, state, next, backdrop.getSurface()))
			return false;
		current = Common::move(next);
	}
	const Common::Point marker(444, 181);
	Common::String selected;
	Common::Array<Audio::SoundHandle> samples;
	if (!transfer(0x090b, "L09.AEX", 0x22a4) ||
	    !showWorldMap(data, "l09", selected, &marker) || !selected.equalsIgnoreCase("l14.aex") ||
	    !runScriptChain(data, selected, {}, "l09", section, _flags, _sceneFlags, station, samples) ||
	    station.blockOffset != 0x10ce)
		return false;
	debug(1, "Black Dahlia: returned from the fire escape, used the original staircase and reached L14");
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesLockers(Common::FSDirectory &data, const AgesPanorama *arrival,
                                               AgesPanorama *departure) {
	const auto section = readDiscSection(data, 12);
	AgesPanorama current, next;
	if (arrival) {
		current = *arrival;
	} else {
		_flags[72] = true; // Standalone fixture for CD6A's map unlock.
		Common::String selected;
		const Common::Point station(444, 181);
		Common::Array<Audio::SoundHandle> samples;
		if (!showWorldMap(data, "l08", selected, &station) || !selected.equalsIgnoreCase("l14.aex") ||
		    !runScriptChain(data, selected, {}, "l08", section, _flags, _sceneFlags, current, samples))
			return false;
	}
	AgesScript script;
	if (current.blockOffset != 0x10ce || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	Image::PCXDecoder backdrop;
	if (!room || !loadSceneImage(data, current.media, backdrop, true))
		return false;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &current, current.script, current.media, labels, regions, &_flags, &_sceneFlags);
	const auto aisle = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &link) {
		return link.view.blockOffset == 0x126d;
	});
	ViewInteractionState foyer;
	if (aisle == links.end() || !walkScriptView(data, section, script, *room, *aisle, foyer, next, backdrop.getSurface()))
		return false;
	current = Common::move(next);
	room = findView(script, &current, current.media);
	ViewInteractionState locked, unlocked;
	bool display = true;
	if (!room)
		return false;
	const auto event = Common::find_if(room->events.begin(), room->events.end(),
	                                  [](const AgesEvent &candidate) { return candidate.offset == 0x143b; });
	if (event == room->events.end())
		return false;
	const uint index = event - room->events.begin();
	if (!arrival) {
		if (!enterOfficeView(data, section, script, *room, locked, display) ||
		    locked.enabled.getValOrDefault(index, true))
			return false;
		_flags[145] = true; // Standalone fixture for the key found inside L12.
	}
	if (!enterOfficeView(data, section, script, *room, unlocked, display) ||
	    !unlocked.enabled.getValOrDefault(index, true) || !supportsViewHotspot(script, *room, index))
		return false;
	unlocked.enabled[index] = true;
	if (!runViewCalls(data, section, script, *room, index, unlocked, {}, true, current.script) ||
	    !_flags.getValOrDefault(144) || !_flags.getValOrDefault(73))
		return false;
	if (departure) {
		*departure = current;
	} else {
		Common::String selected;
		const Common::Point market(334, 231);
		if (!showWorldMap(data, "l14", selected, &market) || !selected.equalsIgnoreCase("l15.aex"))
			return false;
	}
	debug(1, "Black Dahlia: verified both locker outcomes and the receipt unlocking L15");
	return true;
}

bool BlackDahliaEngine::verifyStationReturn(Common::FSDirectory &data, const AgesPanorama &aisle, AgesPanorama &reception) {
	const auto section = readDiscSection(data, 12);
	AgesScript script;
	if (!aisle.script.baseName().equalsIgnoreCase("l14.aex") || aisle.blockOffset != 0x126d ||
	    !loadAgesScript(data, aisle.script, script))
		return false;
	const auto *room = findView(script, &aisle, aisle.media);
	Image::PCXDecoder backdrop;
	ViewInteractionState state;
	bool display = true;
	if (!room || !loadSceneImage(data, aisle.media, backdrop, true))
		return false;
	state.panorama.copyFrom(*backdrop.getSurface());
	_system->getPaletteManager()->setPalette(backdrop.getPalette());
	if (!enterOfficeView(data, section, script, *room, state, display))
		return false;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto route = linkedPanoramas(data, script, &aisle, aisle.script, aisle.media, labels, regions, &_flags, &_sceneFlags);
	const auto walk = Common::find_if(route.begin(), route.end(), [](const PanoramaLink &link) {
		return link.view.blockOffset == 0x10ce;
	});
	AgesPanorama foyer;
	const Common::Point hotel(213, 267), station(444, 181);
	Common::String selected;
	if (walk == route.end() || !walkScriptView(data, section, script, *room, *walk, state, foyer, backdrop.getSurface()) ||
	    !showWorldMap(data, "l14", selected, &hotel) || !selected.equalsIgnoreCase("l08.aex") ||
	    !verifyLosAngelesHotelDialogue(data, &reception, true))
		return false;

	// The hotel only starts preparing the pass after CIN608B on this visit.
	Common::Array<Audio::SoundHandle> samples;
	if (!showWorldMap(data, "l08", selected, &station) || !selected.equalsIgnoreCase("l14.aex") ||
	    !_flags.getValOrDefault(367) ||
	    !runScriptChain(data, selected, {}, "l08", section, _flags, _sceneFlags, foyer, samples) ||
	    foyer.blockOffset != 0x10ce ||
	    !showWorldMap(data, "l14", selected, &hotel) || !selected.equalsIgnoreCase("l08.aex") ||
	    !runScriptChain(data, selected, {}, "l14", section, _flags, _sceneFlags, reception, samples) ||
	    !verifyLosAngelesPass(data, &reception))
		return false;
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesMarket(Common::FSDirectory &data, bool continuous) {
	const auto section = readDiscSection(data, 12);
	if (!continuous)
		_flags[73] = true; // Mode 103 unlocks the market.
	Common::String selected;
	const Common::Point market(334, 231);
	const char *previous = continuous ? "l08" : "l14";
	if (!showWorldMap(data, previous, selected, &market) || !selected.equalsIgnoreCase("l15.aex"))
		return false;
	AgesPanorama current, next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x11cd || !loadAgesScript(data, current.script, script))
		return false;
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState state;
	bool display = true;
	const uint wellington = 2;
	if (!room || room->events.size() <= wellington || room->events[wellington].offset != 0x129c ||
	    !enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, wellington))
		return false;
	state.enabled[wellington] = true;
	for (const uint16 choice : {0x1219, 0x1237, 0x125f}) {
		if (!runViewCalls(data, section, script, *room, wellington, state, {choice}, false, current.script, &next) ||
		    !next.script.empty())
			return false;
	}
	if (!_flags.getValOrDefault(135) || !_sceneFlags.getValOrDefault("dw615id") || state.enabled.getValOrDefault(wellington))
		return false;
	debug(1, "Black Dahlia: verified all three Wellington topics and receipt of the cane");
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesStudio(Common::FSDirectory &data, bool continuous) {
	const auto section = readDiscSection(data, 12);
	if (!continuous)
		_flags[74] = true; // Mode 99 retrieves the studio pass.
	Common::String selected;
	const Common::Point studio(289, 68);
	const char *previous = continuous ? "l15" : "l08";
	if (!showWorldMap(data, previous, selected, &studio) || !selected.equalsIgnoreCase("l16.aex"))
		return false;
	AgesPanorama current, next;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	if (!runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x1593 || !loadAgesScript(data, current.script, script))
		return false;
	const auto *outside = findView(script, &current, current.media);
	ViewInteractionState yard;
	bool display = true;
	if (!outside || !enterOfficeView(data, section, script, *outside, yard, display))
		return false;
	const uint crate = 1, entrance = 0;
	if (outside->events.size() <= crate || outside->events[crate].offset != 0x15dc ||
	    outside->events[entrance].offset != 0x15a1)
		return false;
	yard.enabled[crate] = true;
	yard.enabled[entrance] = true;
	if (!supportsViewHotspot(script, *outside, crate) ||
	    !runViewCalls(data, section, script, *outside, crate, yard, {}, true, current.script, &next) ||
	    !_sceneFlags.getValOrDefault("l16_requisition") || !_sceneFlags.getValOrDefault("vo616b") ||
	    !supportsViewHotspot(script, *outside, entrance) ||
	    !runViewCalls(data, section, script, *outside, entrance, yard, {}, false, current.script, &next) ||
	    next.blockOffset != 0x1892)
		return false;
	current = Common::move(next);
	next = {};
	const auto *room = findView(script, &current, current.media);
	ViewInteractionState state;
	const uint alice = 2;
	if (!room || room->events.size() <= alice || room->events[alice].offset != 0x1960 ||
	    !enterOfficeView(data, section, script, *room, state, display) || !supportsViewHotspot(script, *room, alice))
		return false;
	state.enabled[alice] = true;
	for (const uint16 choice : {0x1905, 0x1923}) {
		if (!runViewCalls(data, section, script, *room, alice, state, {choice}, false, current.script, &next) ||
		    !next.script.empty())
			return false;
	}
	if (!_flags.getValOrDefault(75) ||
	    !runViewCalls(data, section, script, *room, alice, state, {}, false, current.script, &next) ||
	    next.blockOffset != 0x1a9f || !_sceneFlags.getValOrDefault("ac616pa"))
		return false;
	if (!continuous) {
		const Common::Point map(32, 267);
		if (!showWorldMap(data, "l16", selected, &map) || !selected.equalsIgnoreCase("l17.aex"))
			return false;
	}
	debug(1, "Black Dahlia: verified the studio requisition, both Alice topics and L17");
	return true;
}

bool BlackDahliaEngine::verifyLosAngelesEvidence(Common::FSDirectory &data, AgesPanorama *departure, bool continuous) {
	const auto section = readDiscSection(data, 12);
	if (!continuous)
		_flags[75] = true; // Standalone fixture for the observatory unlock.
	Common::String selected;
	const Common::Point observatory(32, 267);
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	AgesScript script;
	const auto enterObservatory = [&](const char *previous) {
		AgesPanorama entrance;
		if (!showWorldMap(data, previous, selected, &observatory) || !selected.equalsIgnoreCase("l17.aex") ||
		    !runScriptChain(data, selected, {}, previous, section, _flags, _sceneFlags, entrance, samples) ||
		    entrance.blockOffset != 0x1e0c || !loadAgesScript(data, entrance.script, script))
			return false;
		const auto *room = findView(script, &entrance, entrance.media);
		if (!room)
			return false;
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &entrance, entrance.script, entrance.media, labels, regions, &_flags, &_sceneFlags);
		const auto path = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &link) {
			return link.view.blockOffset == 0x215b;
		});
		Video::SmackerDecoder movie;
		const auto *frame = openSmacker(data, entrance.media, movie) ? movie.decodeNextFrame() : nullptr;
		ViewInteractionState state;
		return path != links.end() && frame && walkScriptView(data, section, script, *room, *path, state, current, frame);
	};
	if (!enterObservatory("l16"))
		return false;
	const auto detail = [&](uint16 address) {
		const auto *room = findView(script, &current, current.media);
		if (!room)
			return false;
		const auto event = Common::find_if(room->events.begin(), room->events.end(),
		                                  [address](const AgesEvent &candidate) { return candidate.offset == address; });
		if (event == room->events.end())
			return false;
		const uint index = event - room->events.begin();
		ViewInteractionState state;
		state.enabled[index] = true;
		return supportsViewHotspot(script, *room, index) &&
		       runViewCalls(data, section, script, *room, index, state, {}, true, current.script);
	};
	if (!detail(0x21e7) || !_flags.getValOrDefault(148) || !_flags.getValOrDefault(76))
		return false;
	const Common::Point cemetery(438, 52);
	if (!showWorldMap(data, "l17", selected, &cemetery) || !selected.equalsIgnoreCase("l18.aex") ||
	    !runScriptChain(data, selected, {}, "l17", section, _flags, _sceneFlags, current, samples) ||
	    current.blockOffset != 0x07b3 || !loadAgesScript(data, current.script, script) ||
	    !detail(0x083b) || !detail(0x0865) || !_flags.getValOrDefault(146))
		return false;
	debug(1, "Black Dahlia: verified the observatory telegram, cemetery clue and note in the urn");
	if (departure) {
		if (!enterObservatory("l18"))
			return false;
		*departure = current;
	}
	return true;
}

bool BlackDahliaEngine::overlayObservatoryMap(Common::FSDirectory &data, const Common::Path &section,
                                             const Graphics::Surface &map, const Common::Point &origin,
                                             bool verifyOnly) {
	const Common::Path folder = section.join("PUZZLE/P70");
	Image::PCXDecoder lensImage;
	Common::File tableFile;
	byte table[0x1300];
	if (map.w != 600 || map.h != 450 || map.format.bytesPerPixel != 1 ||
	    !loadSceneImage(data, folder.appendComponent("P70OVL2.PCX"), lensImage) ||
	    !tableFile.open(folder.appendComponent("P70OVL.RTP"), data) ||
	    tableFile.size() != sizeof(table) || tableFile.read(table, sizeof(table)) != sizeof(table))
		return false;
	for (uint i = 0; i < 0x300; ++i) {
		if (table[i] >= 64)
			return false;
	}

	Common::Array<byte> blend;
	blend.resize(256 * 256);
	// VA 0x484f20 mixes two six-bit RGB triples, then uses their upper four bits
	// as an RGB index into the RTP table. The lens supplies alpha 151 at 0x432643.
	for (uint source = 0; source < 256; ++source) {
		for (uint destination = 0; destination < 256; ++destination) {
			uint rgb = 0;
			for (uint channel = 0; channel < 3; ++channel) {
				const uint mixed = 151 * table[source * 3 + channel] + 105 * table[destination * 3 + channel];
				rgb = (rgb << 4) | (mixed >> 10);
			}
			blend[source * 256 + destination] = table[0x300 + rgb];
		}
	}

	const auto *lens = lensImage.getSurface();
	const Common::Rect area(map.w, map.h);
	Graphics::ManagedSurface frame;
	const auto draw = [&](const Common::Point &pointer) {
		frame.copyFrom(map);
		const Common::Point topLeft = pointer - origin - Common::Point(lens->w / 2, lens->h / 2);
		Common::Rect visible(topLeft.x, topLeft.y, topLeft.x + lens->w, topLeft.y + lens->h);
		visible.clip(area);
		for (int y = visible.top; y < visible.bottom; ++y) {
			const byte *source = static_cast<const byte *>(lens->getBasePtr(visible.left - topLeft.x, y - topLeft.y));
			byte *destination = static_cast<byte *>(frame.getBasePtr(visible.left, y));
			for (int x = 0; x < visible.width(); ++x) {
				if (source[x] != 255)
					destination[x] = blend[source[x] * 256 + destination[x]];
			}
		}
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
	};
	if (verifyOnly) {
		draw(origin + Common::Point(300, 225));
		if (frame.getPixel(131, 5) != 222 || frame.getPixel(0, 0) != map.getPixel(0, 0))
			return false;
		draw(origin);
		if (frame.getPixel(0, 0) != 124 || frame.getPixel(599, 449) != map.getPixel(599, 449))
			return false;
		draw(origin + Common::Point(599, 449));
		if (frame.getPixel(430, 229) != 125 || frame.getPixel(0, 0) != map.getPixel(0, 0))
			return false;
		_system->updateScreen();
		debug(1, "Black Dahlia: verified P70's native palette blend and clipping at both corners");
		return true;
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto canLeave = [&](const Common::Point &pos) {
		const auto local = pos - origin;
		return area.contains(local) && (local.y < 27 || local.y >= 350);
	};
	Common::Point previous(-1, -1);
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if ((event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) ||
			    (event.type == Common::EVENT_LBUTTONUP && canLeave(event.mouse)))
				return true;
		}
		const auto pointer = _eventMan->getMousePos();
		if (previous != pointer) {
			draw(pointer);
			previous = pointer;
		}
		if (canLeave(pointer))
			mouse.select(11);
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::showTelescopeDials(Common::FSDirectory &data, const Common::Path &section, bool verifyOnly) {
	const auto package = section.join("PUZZLE/P73/PUZZLE.PL");
	Image::PCXDecoder background;
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P73_BG.PCX"));
	if (!backgroundFile || !loadSceneImage(*backgroundFile, background) ||
	    background.getSurface()->w != 600 || background.getSurface()->h != 450) {
		warning("Black Dahlia: could not load the P73 dial backdrop");
		return false;
	}

	const auto loadTile = [&](const Common::String &name, Graphics::ManagedSurface &tile) {
		Common::ScopedPtr<Common::SeekableReadStream> file(openPuzzleMember(data, package, name));
		if (!file || !loadPaddedPbm(*file, tile)) {
			warning("Black Dahlia: could not load P73 tile %s", name.c_str());
			return false;
		}
		return true;
	};
	// The native placement tables at 0x4998d0 and 0x4998f0 store y, x.
	const Common::Point digitPositions[] = {{105, 37}, {191, 37}, {416, 45}, {486, 48}};
	const Common::Point signPositions[] = {{47, 37}, {355, 38}};
	const Common::Point wheelPositions[] = {{19, 111}, {475, 114}};
	const Common::Rect controls[] = {{15, 111, 105, 156}, {95, 111, 185, 156},
	                               {474, 111, 564, 156}, {555, 111, 645, 156}};
	const Common::Rect exitBounds(0, 260, 600, 450);
	const Common::Point origin(20, 15);
	const uint digitCounts[] = {3, 10, 5, 10};
	const char *digitPrefixes[] = {"L0", "L1", "R0", "R1"};
	Common::Array<Graphics::ManagedSurface> digits[4], wheels[2];
	Graphics::ManagedSurface signs[2][2];
	for (uint digit = 0; digit < ARRAYSIZE(digits); ++digit) {
		digits[digit].resize(digitCounts[digit]);
		for (uint index = 0; index < digitCounts[digit]; ++index) {
			if (!loadTile(Common::String::format("P73_%s%u.BBM", digitPrefixes[digit], index), digits[digit][index]))
				return false;
		}
	}
	for (uint side = 0; side < ARRAYSIZE(signs); ++side) {
		for (uint sign = 0; sign < ARRAYSIZE(signs[side]); ++sign) {
			if (!loadTile(Common::String::format("P73_S%u%u.BBM", side, sign), signs[side][sign]))
				return false;
		}
		Video::SmackerDecoder wheel;
		auto *file = openPuzzleMember(data, package, Common::String::format("P73_W%u.SMK", side));
		if (!file || !wheel.loadStream(file) || wheel.getFrameCount() != 54) {
			warning("Black Dahlia: could not load P73 wheel %u", side);
			return false;
		}
		wheels[side].resize(wheel.getFrameCount());
		for (auto &frame : wheels[side]) {
			const auto *picture = wheel.decodeNextFrame();
			if (!picture)
				return false;
			frame.copyFrom(*picture);
		}
	}

	Common::Point selected = _telescopeSetting;
	uint wheelFrame[2] = {};
	Graphics::ManagedSurface frame;
	_system->getPaletteManager()->setPalette(background.getPalette());
	_system->fillScreen(0);
	const auto draw = [&]() {
		frame.copyFrom(*background.getSurface());
		const uint values[] = {uint(ABS(selected.x) / 10), uint(ABS(selected.x) % 10),
		                       uint(ABS(selected.y) / 10), uint(ABS(selected.y) % 10)};
		for (uint i = 0; i < ARRAYSIZE(digits); ++i)
			frame.transBlitFrom(digits[i][values[i]], digitPositions[i], 255);
		frame.transBlitFrom(signs[0][selected.x >= 0], signPositions[0], 255);
		frame.transBlitFrom(signs[1][selected.y >= 0], signPositions[1], 255);
		for (uint i = 0; i < ARRAYSIZE(wheels); ++i)
			frame.transBlitFrom(wheels[i][wheelFrame[i]], wheelPositions[i], 255);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
	};
	const auto controlAt = [&](const Common::Point &pointer) -> int {
		const Common::Point local = pointer - origin;
		for (uint i = 0; i < ARRAYSIZE(controls); ++i) {
			if (controls[i].contains(local))
				return i;
		}
		return -1;
	};
	Audio::SoundHandle effects;
	const auto turn = [&](uint control, bool sound) {
		const uint side = control / 2;
		const int direction = (control & 1) ? 1 : -1;
		int16 &value = side ? selected.y : selected.x;
		const int limit = side ? 45 : 20;
		const int next = CLIP(int(value) + direction, -limit, limit);
		if (next == value)
			return;
		value = next;
		wheelFrame[side] = (wheelFrame[side] + 54 + direction) % 54;
		if (sound) {
			auto *file = openPuzzleMember(data, package, "P73FLIP.WAV");
			auto *sample = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
			if (sample) {
				_mixer->stopHandle(effects);
				_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, sample);
			}
		}
		draw();
	};
	draw();
	if (verifyOnly) {
		if (selected != Common::Point() || controlAt(origin + Common::Point(33, 130)) != 0 ||
		    controlAt(origin + Common::Point(572, 130)) != 3)
			return false;
		for (int i = 0; i < 21; ++i)
			turn(0, false);
		if (selected.x != -20)
			return false;
		for (int i = 0; i < 25; ++i)
			turn(1, false);
		for (int i = 0; i < 27; ++i)
			turn(3, false);
		_telescopeSetting = selected;
		_system->updateScreen();
		debug(1, "Black Dahlia: verified P73 dial controls, reversal and signed limits");
		return selected == Common::Point(5, 27);
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	bool closed = false;
	int held = -1;
	uint32 repeatAt = 0;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				closed = true;
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				held = controlAt(event.mouse);
				if (held >= 0) {
					turn(held, true);
					repeatAt = _system->getMillis() + 180;
				} else if (exitBounds.contains(event.mouse - origin)) {
					closed = true;
				}
			} else if (event.type == Common::EVENT_LBUTTONUP || event.type == Common::EVENT_FOCUS_LOST) {
				held = -1;
			}
		}
		const uint32 now = _system->getMillis();
		const auto pointer = _eventMan->getMousePos();
		if (held >= 0 && controlAt(pointer) == held && now >= repeatAt) {
			turn(held, true);
			repeatAt = now + 90;
		}
		if (controlAt(pointer) >= 0)
			mouse.select(9);
		else if (exitBounds.contains(pointer - origin))
			mouse.select(11);
		else
			mouse.showDefault();
		mouse.advance(now);
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(effects);
	_telescopeSetting = selected;
	return !shouldQuit();
}

bool BlackDahliaEngine::showTelescopeView(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                         uint16 solvedFlag, bool verifyOnly) {
	const Common::Path folder = section.join("PUZZLE/P73");
	const auto package = folder.appendComponent("PUZZLE.PL");
	Image::PCXDecoder landscapeImage, spotImage;
	Common::ScopedPtr<Common::SeekableReadStream> landscapeFile(openPuzzleMember(data, package, "P73_LAND.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> spotFile(openPuzzleMember(data, package, "P73_SPOT.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> lighting(openPuzzleMember(data, package, "P73_LAND.LTB"));
	byte levels[32 * 256];
	if (!landscapeFile || !loadSceneImage(*landscapeFile, landscapeImage, true, 975) ||
	    !spotFile || !loadSceneImage(*spotFile, spotImage) || !lighting ||
	    lighting->size() != sizeof(levels) || lighting->read(levels, sizeof(levels)) != sizeof(levels))
		return false;
	const auto *landscape = landscapeImage.getSurface();
	const auto *spot = spotImage.getSurface();
	if (landscape->w != 1200 || landscape->h != 975 || spot->w != 175 || spot->h != 175)
		return false;
	Graphics::ManagedSurface scales[2], pointers[2];
	for (uint i = 0; i < ARRAYSIZE(scales); ++i) {
		const auto scaleName = Common::String::format("P73_G%u.BBM", i);
		const auto pointerName = Common::String::format("P73_A%u.BBM", i);
		Common::ScopedPtr<Common::SeekableReadStream> scaleFile(openPuzzleMember(data, package, scaleName));
		Common::ScopedPtr<Common::SeekableReadStream> pointerFile(openPuzzleMember(data, package, pointerName));
		if (!scaleFile || !loadPaddedPbm(*scaleFile, scales[i]) ||
		    !pointerFile || !loadPaddedPbm(*pointerFile, pointers[i]))
			return false;
	}

	const Common::Point origin(145, 65);
	const Common::Rect view(origin.x, origin.y, origin.x + 350, origin.y + 350);
	Common::Point source((20 - _telescopeSetting.x) * 15, (_telescopeSetting.y + 45) * 9);
	Graphics::ManagedSurface frame(view.width(), view.height(), Graphics::PixelFormat::createFormatCLUT8());
	const auto draw = [&]() {
		_system->getPaletteManager()->setPalette(landscapeImage.getPalette());
		for (int y = 0; y < frame.h; ++y) {
			const auto *ground = static_cast<const byte *>(landscape->getBasePtr(source.y, source.x + y));
			const auto *mask = static_cast<const byte *>(spot->getBasePtr(0, y / 2));
			auto *row = static_cast<byte *>(frame.getBasePtr(0, y));
			for (int x = 0; x < frame.w; ++x)
				row[x] = levels[MIN<int>(31, mask[x / 2]) * 256 + ground[x]];
		}
		frame.transBlitFrom(scales[0], Common::Point(62, 80), 255);
		frame.transBlitFrom(scales[1], Common::Point(62, 210), 255);
		frame.transBlitFrom(pointers[0], Common::Point(79, 83 + 3 * (source.x / 15)), 255);
		frame.transBlitFrom(pointers[1], Common::Point(101 + 2 * (source.y / 9), 205), 255);
		_system->fillScreen(0);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
	};
	// The first entry in the PE table at 0x499918 ends the puzzle. The next
	// three select the alternate films without changing the AGES result flag.
	const Common::Point targets[] = {{5, 27}, {-8, -45}, {-10, -25}, {2, 5}};
	const auto targetAt = [&]() -> int {
		const Common::Point aim(20 - source.x / 15, source.y / 9 - 45);
		for (uint i = 0; i < ARRAYSIZE(targets); ++i) {
			if (aim == targets[i])
				return i;
		}
		return -1;
	};
	draw();
	if (verifyOnly) {
		const auto correct = source;
		source = Common::Point(0, 0);
		draw();
		if (targetAt() != -1)
			return false;
		source = correct;
		draw();
		_system->updateScreen();
		if (targetAt() != 0)
			return false;
		flags[solvedFlag] = true;
		debug(1, "Black Dahlia: verified P73 landscape sampling and the native target coordinates");
		return true;
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	bool held = false;
	Common::Point previous;
	Common::RandomSource filmChoice("blackdahlia-telescope");
	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN) {
				if (event.kbd.keycode == Common::KEYCODE_ESCAPE)
					return true;
				switch (event.kbd.keycode) {
				case Common::KEYCODE_LEFT: source.y -= 9; break;
				case Common::KEYCODE_RIGHT: source.y += 9; break;
				case Common::KEYCODE_UP: source.x -= 15; break;
				case Common::KEYCODE_DOWN: source.x += 15; break;
				default: continue;
				}
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				held = view.contains(event.mouse);
				previous = event.mouse;
			} else if (event.type == Common::EVENT_MOUSEMOVE && held) {
				source.x += event.mouse.y - previous.y;
				source.y += event.mouse.x - previous.x;
				previous = event.mouse;
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				held = false;
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (event.mouse.y < 60 || event.mouse.y >= 439)
					return true;
				if (held) {
					const int target = targetAt();
					if (target == 0) {
						flags[solvedFlag] = true;
						return true;
					}
					if (target > 0) {
						const bool alternate = filmChoice.getRandomBit();
						const char *film = target == 1 ? (alternate ? "TE2617A2.SSK" : "TE2617A.SSK") :
						                   target == 2 ? (alternate ? "TE3617EE.SSK" : "TE3617A.SSK") : "TE1617A.SSK";
						if (!playSceneMovie(data, folder.appendComponent(film)))
							return false;
					}
				}
				held = false;
			} else {
				continue;
			}
			source.x = CLIP<int>(source.x, 0, 614);
			source.y = CLIP<int>(source.y, 0, 813);
			draw();
		}
		const auto pointer = _eventMan->getMousePos();
		if (pointer.y < 60 || pointer.y >= 439)
			mouse.select(11);
		else if (view.contains(pointer))
			mouse.select(9);
		else
			mouse.showDefault();
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::showCuckooClock(Common::FSDirectory &data, const Common::Path &section, AgesFlags &flags,
                                      uint16 resultFlag, bool verifyOnly) {
	const auto package = section.join("PUZZLE/P76/PUZZLE.PL");
	Image::PCXDecoder background, note;
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(data, package, "P76_BG.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> noteFile(openPuzzleMember(data, package, "P76_NOTE.PCX"));
	if (!backgroundFile || !noteFile || !loadSceneImage(*backgroundFile, background) ||
	    !loadSceneImage(*noteFile, note) || background.getSurface()->w != 600 || background.getSurface()->h != 450 ||
	    note.getSurface()->w != 600 || note.getSurface()->h != 450)
		return false;

	const char *const names[] = {"P76_MIN.SMK", "P76_HOUR.SMK", "P76_DOOR.SMK"};
	const uint counts[] = {24, 24, 89};
	const Common::Point sizes[] = {{144, 144}, {144, 144}, {128, 220}};
	Common::Array<Graphics::ManagedSurface> frames[ARRAYSIZE(names)];
	for (uint i = 0; i < ARRAYSIZE(names); ++i) {
		auto *file = openPuzzleMember(data, package, names[i]);
		Video::SmackerDecoder clip;
		if (!file || !clip.loadStream(file) || clip.getFrameCount() != counts[i] ||
		    clip.getWidth() != sizes[i].x || clip.getHeight() != sizes[i].y)
			return false;
		frames[i].resize(counts[i]);
		for (auto &frame : frames[i]) {
			const auto *picture = clip.decodeNextFrame();
			if (!picture)
				return false;
			frame.copyFrom(*picture);
		}
	}

	const Common::Point origin(20, 15), hands(271, 84), door(275, 240), centre(338, 157);
	const Common::Rect noteBounds(189, 270, 281, 395);
	const Common::Rect leftExit(20, 15, 134, 465), rightExit(475, 15, 615, 465);
	const auto canLeave = [&](const Common::Point &pos) { return leftExit.contains(pos) || rightExit.contains(pos); };
	uint hand[2] = {1, 19};
	int doorFrame = 0;
	bool doorMoving = false;
	bool reading = false;
	uint32 nextDoorFrame = 0;
	Graphics::ManagedSurface frame;
	Audio::SoundHandle effects;
	const auto sound = [&](const char *name) {
		auto *file = openPuzzleMember(data, package, name);
		auto *sample = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
		if (sample) {
			_mixer->stopHandle(effects);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &effects, sample);
		}
	};
	const auto draw = [&]() {
		if (reading) {
			frame.copyFrom(*note.getSurface());
		} else {
			frame.copyFrom(*background.getSurface());
			frame.blitFrom(frames[2][doorFrame], door - origin);
			frame.transBlitFrom(frames[0][hand[0] - 1], hands - origin, 255);
			frame.transBlitFrom(frames[1][hand[1] - 1], hands - origin, 255);
		}
		_system->getPaletteManager()->setPalette(reading ? note.getPalette() : background.getPalette());
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, origin.x, origin.y, frame.w, frame.h);
	};
	const auto turn = [&](uint index, int direction, bool audible) {
		const uint previous = hand[index];
		hand[index] = (int(previous) + 23 + direction) % 24 + 1;
		if (audible)
			sound("P76TICK.WAV");
		// VA 0x434d20 opens the door when the minute hand crosses its start
		// clockwise at an odd hour index. The solution expires when it closes.
		if (!doorMoving && index == 0 && previous == 24 && hand[0] == 1 && (hand[1] & 1)) {
			doorMoving = true;
			nextDoorFrame = _system->getMillis() + 50;
			if (audible)
				sound("P76OPEN.WAV");
		}
		draw();
	};
	const auto solved = [&]() { return doorMoving && hand[0] == 23 && hand[1] == 11; };
	_system->fillScreen(0);
	draw();
	if (verifyOnly) {
		for (uint i = 0; i < 8; ++i)
			turn(1, -1, false);
		turn(0, -1, false);
		turn(0, -1, false);
		if (solved() || hand[0] != 23 || hand[1] != 11)
			return false;
		turn(0, 1, false);
		turn(0, 1, false);
		if (!doorMoving)
			return false;
		turn(0, -1, false);
		turn(0, -1, false);
		flags[resultFlag] = solved();
		_system->updateScreen();
		debug(1, "Black Dahlia: verified P76 hand wrap, the cuckoo door and timed solution");
		return flags.getValOrDefault(resultFlag);
	}

	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto handAt = [&](const Common::Point &pointer) -> int {
		const auto local = pointer - hands;
		if (!Common::Rect(144, 144).contains(local))
			return -1;
		for (int i = 1; i >= 0; --i) {
			if (frames[i][hand[i] - 1].getPixel(local.x, local.y) != 255)
				return i;
		}
		return -1;
	};
	const auto angle = [&](const Common::Point &p) {
		return int(lround(atan2(centre.y - p.y, p.x - centre.x) * (180.0 / M_PI)));
	};
	int held = -1;
	int previousAngle = 0;
	bool closed = false;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		const uint32 now = _system->getMillis();
		if (doorMoving && int32(now - nextDoorFrame) >= 0) {
			const uint ticks = (now - nextDoorFrame) / 50 + 1;
			nextDoorFrame += ticks * 50;
			const int previous = doorFrame;
			doorFrame += ticks;
			if (previous < 57 && doorFrame >= 57)
				_mixer->stopHandle(effects);
			if (doorFrame >= int(counts[2])) {
				doorFrame = 0;
				doorMoving = false;
				sound("P76CLOSE.WAV");
			}
			draw();
		}
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
				closed = true;
			} else if (event.type == Common::EVENT_LBUTTONDOWN && !reading) {
				held = handAt(event.mouse);
				previousAngle = angle(event.mouse);
			} else if (event.type == Common::EVENT_MOUSEMOVE && held >= 0) {
				const int current = angle(event.mouse);
				const int delta = (current - previousAngle + 540) % 360 - 180;
				if (ABS(delta) > 8) {
					turn(held, delta < 0 ? 1 : -1, true);
					previousAngle = current;
				}
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (reading) {
					reading = false;
					draw();
				} else if (held >= 0 && solved()) {
					flags[resultFlag] = true;
					closed = true;
				} else if (held < 0 && canLeave(event.mouse)) {
					closed = true;
				} else if (held < 0 && !doorMoving && noteBounds.contains(event.mouse)) {
					reading = true;
					draw();
				}
				held = -1;
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				held = -1;
			}
		}
		const auto pointer = _eventMan->getMousePos();
		if (reading || canLeave(pointer))
			mouse.select(11);
		else if (held >= 0 || handAt(pointer) >= 0 || (!doorMoving && noteBounds.contains(pointer)))
			mouse.select(9);
		else
			mouse.showDefault();
		mouse.advance(now);
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_mixer->stopHandle(effects);
	return !shouldQuit();
}

bool BlackDahliaEngine::showLosAngelesCane(Common::FSDirectory &data, bool verifyOnly) {
	const Common::Path folder("BDAHLIA/INVENTOR/PUZZLE/P67");
	Common::ScopedPtr<Common::FSDirectory> assets(data.getSubDirectory(folder));
	if (!assets)
		return false;
	const Common::Path package("PUZZLE.PL");
	Image::PCXDecoder background, palette;
	Common::ScopedPtr<Common::SeekableReadStream> backgroundFile(openPuzzleMember(*assets, package, "P67_BG.PCX"));
	Common::ScopedPtr<Common::SeekableReadStream> paletteFile(openPuzzleMember(*assets, package, "P67_COL.PCX"));
	if (!backgroundFile || !paletteFile || !loadSceneImage(*backgroundFile, background) ||
	    !loadSceneImage(*paletteFile, palette) || background.getSurface()->w != 500 || background.getSurface()->h != 450) {
		warning("Black Dahlia: could not load the P67 backdrop or palette");
		return false;
	}
	// Windows VA 0x4996e0 gives the positions within P67_BG; the first four layers are the rings.
	const Common::Point positions[] = {{234, 296}, {214, 274}, {190, 250}, {170, 230}, {0, 25}, {250, 318}};
	const Common::Point origin((kWidth - 500) / 2, (kHeight - 450) / 2);
	constexpr int frameCount = 24;
	Common::Array<Graphics::ManagedSurface> frames[ARRAYSIZE(positions)];
	for (uint i = 0; i < ARRAYSIZE(frames); ++i) {
		auto *file = openPuzzleMember(*assets, package, Common::String::format("P67_C%u.SMK", i));
		Video::SmackerDecoder clip;
		if (!file || !clip.loadStream(file) || clip.getFrameCount() != frameCount) {
			warning("Black Dahlia: could not load P67 layer %u", i);
			return false;
		}
		for (int j = 0; j < frameCount; ++j) {
			const auto *frame = clip.decodeNextFrame();
			if (!frame || positions[i].x + frame->w > 500 || positions[i].y + frame->h > 450) {
				warning("Black Dahlia: could not read P67 layer %u frame %d", i, j);
				return false;
			}
			frames[i].push_back(Graphics::ManagedSurface());
			frames[i].back().copyFrom(*frame);
		}
	}
	if (_caneFrames.empty())
		_caneFrames.resize(ARRAYSIZE(positions));
	Graphics::ManagedSurface image;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	const auto draw = [&]() {
		image.copyFrom(*background.getSurface());
		for (int i = ARRAYSIZE(frames) - 1; i >= 0; --i)
			image.transBlitFrom(frames[i][_caneFrames[i]], positions[i], 0);
		_system->getPaletteManager()->setPalette(palette.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(image.getPixels(), image.pitch, origin.x, origin.y, image.w, image.h);
		_system->updateScreen();
	};
	const auto solved = [&]() {
		const int differences[] = {3, 6, 21};
		for (uint i = 0; i < ARRAYSIZE(differences); ++i) {
			if ((_caneFrames[i] + frameCount - _caneFrames[3]) % frameCount != differences[i])
				return false;
		}
		return true;
	};
	const auto hit = [&](const Common::Point &pos) -> int {
		for (uint i = 0; i < 5; ++i) {
			const auto &frame = frames[i][_caneFrames[i]];
			const auto local = pos - origin - positions[i];
			if (Common::Rect(frame.w, frame.h).contains(local) &&
			    *static_cast<const byte *>(frame.getBasePtr(local.x, local.y)) != 0)
				return i;
		}
		return -1;
	};
	Audio::SoundHandle clickSound;
	const auto turn = [&](int part, int delta) {
		if (part == 4) {
			for (auto &frame : _caneFrames)
				frame = (frame + frameCount + delta) % frameCount;
		} else {
			_caneFrames[part] = (_caneFrames[part] + frameCount + delta) % frameCount;
		}
		auto *file = openPuzzleMember(*assets, package, "P67CLICK.WAV");
		auto *sample = file ? Audio::makeWAVStream(file, DisposeAfterUse::YES) : nullptr;
		if (sample) {
			_mixer->stopHandle(clickSound);
			_mixer->playStream(Audio::Mixer::kSFXSoundType, &clickSound, sample);
		}
		draw();
	};
	draw();
	if (verifyOnly) {
		if (solved())
			return false;
		turn(4, 5);
		turn(0, 3);
		turn(1, 6);
		if (solved())
			return false;
		turn(2, -3);
	} else {
		int part = -1;
		int lastY = 0;
		bool closed = false;
		while (!closed && !solved() && !shouldQuit()) {
			updateSceneMusic();
			Common::Event event;
			while (!solved() && _eventMan->pollEvent(event)) {
				if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					closed = true;
					break;
				}
				if (event.type == Common::EVENT_LBUTTONDOWN) {
					part = hit(event.mouse);
					lastY = event.mouse.y;
				} else if (event.type == Common::EVENT_LBUTTONUP) {
					part = -1;
				} else if (event.type == Common::EVENT_MOUSEMOVE && part >= 0 && ABS(event.mouse.y - lastY) > 10) {
					turn(part, event.mouse.y < lastY ? 1 : -1);
					lastY = event.mouse.y;
				}
			}
			if (part >= 0 || hit(_eventMan->getMousePos()) >= 0)
				mouse.select(9);
			else
				mouse.showDefault();
			mouse.advance(_system->getMillis());
			_system->updateScreen();
			_system->delayMillis(10);
		}
	}
	_mixer->stopHandle(clickSound);
	_flags[248] = solved();
	if (_flags.getValOrDefault(248))
		debug(1, "Black Dahlia: aligned the four P67 rings");
	return !shouldQuit() && (!verifyOnly || _flags.getValOrDefault(248));
}

bool BlackDahliaEngine::verifyLosAngelesCane(Common::FSDirectory &data, bool continuous) {
	if (!continuous)
		_flags[135] = true; // Mode 104 obtains the cane from Wellington.
	if (!showLosAngelesCane(data, true) || !_flags.getValOrDefault(248) ||
	    !inspectInventoryDocument(data, 135, true) || !_flags.getValOrDefault(149))
		return false;
	const auto frames = _caneFrames;
	const auto section = readDiscSection(data, 12);
	_savePanorama = {Common::Path("BDAHLIA/SCRIPT/L17.AEX"), section.appendComponent("L17S1.SMK"), 0x1e0c};
	_saveAvailable = true;
	const auto saved = saveGameState(76, "P67 cane regression");
	_saveAvailable = false;
	_caneFrames.clear();
	AgesPanorama loaded;
	if (saved.getCode() != Common::kNoError || loadGameState(76).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, loaded) || _caneFrames.size() != frames.size() ||
	    memcmp(_caneFrames.data(), frames.data(), frames.size()) != 0 || !_flags.getValOrDefault(149))
		return false;
	debug(1, "Black Dahlia: verified the cane, relative ring combination, treasure map and save restoration");
	return true;
}

bool BlackDahliaEngine::showTelegram(Common::FSDirectory &data, int test) {
	static const Common::Point initial[kTelegramPieces] = {
		{172, 141}, {562, 142}, {407, 15}, {22, 306}, {277, 31}, {288, 436},
		{527, 6}, {28, 2}, {669, 333}, {35, 454}, {551, 279}, {671, 224},
		{405, 286}, {168, 423}, {269, 233}, {405, 114}, {585, 446}, {430, 396},
		{145, 277}, {169, 13}, {25, 178}, {644, 32}
	};
	// Each telegram is a separate chain of pairwise offsets (Italian PE 0x499820).
	static const Common::Point offsets[kTelegramPieces] = {
		{0, 0}, {0, -114}, {0, -104}, {-73, 26}, {-8, 192}, {-92, 0},
		{-9, -54}, {1, -91}, {-116, -83}, {5, 101}, {0, 127}, {0, 0},
		{0, -76}, {0, -81}, {-91, 42}, {-2, 115}, {-106, 0}, {-1, -88},
		{0, -93}, {-105, -10}, {17, 118}, {-16, 73}
	};
	const Common::Path folder("BDAHLIA/INVENTOR/PUZZLE/P68");
	Common::ScopedPtr<Common::FSDirectory> assets(data.getSubDirectory(folder));
	if (!assets)
		return false;
	const Common::Path archive("PUZZLE.PL");
	Graphics::ManagedSurface sprites[kTelegramPieces];
	byte palette[256 * 3];
	for (uint i = 0; i < kTelegramPieces; ++i) {
		Common::ScopedPtr<Common::SeekableReadStream> file(
			openPuzzleMember(*assets, archive, Common::String::format("P68_P%u.BBM", i)));
		if (!file || !loadPaddedPbm(*file, sprites[i], i == 0 ? palette : nullptr)) {
			debug(1, "Black Dahlia: could not load P68 piece %u", i);
			return false;
		}
	}
	if (_telegramPieces.empty()) {
		for (uint i = 0; i < kTelegramPieces; ++i)
			_telegramPieces.push_back({initial[i], byte(i)});
	}
	const Common::Rect viewport(500, 450);
	Common::Point camera(149, 74);
	Common::Point anchor;
	bool holding = false;
	const auto hit = [&](const Common::Point &pos) -> int {
		if (!viewport.contains(pos))
			return -1;
		for (int layer = kTelegramPieces - 1; layer >= 0; --layer) {
			const auto &piece = _telegramPieces[layer];
			const auto &sprite = sprites[piece.index];
			const auto pixel = pos + camera - piece.position;
			if (Common::Rect(sprite.w, sprite.h).contains(pixel) &&
			    *static_cast<const byte *>(sprite.getBasePtr(pixel.x, pixel.y)) != 255)
				return layer;
		}
		return -1;
	};
	const auto grab = [&](const Common::Point &pos) {
		const int layer = hit(pos);
		if (layer < 0)
			return false;
		auto piece = _telegramPieces.remove_at(layer);
		_telegramPieces.push_back(piece);
		anchor = pos + camera - piece.position;
		holding = true;
		return true;
	};
	const auto move = [&](const Common::Point &pos) {
		auto &piece = _telegramPieces.back();
		const auto &sprite = sprites[piece.index];
		const auto target = pos + camera - anchor;
		piece.position = Common::Point(CLIP<int>(target.x, 0, kTelegramWidth - sprite.w),
		                              CLIP<int>(target.y, 0, kTelegramHeight - sprite.h));
	};
	const auto pan = [&](const Common::Point &delta) {
		const Common::Point next(CLIP<int>(camera.x + delta.x, 0, kTelegramWidth - viewport.width()),
		                         CLIP<int>(camera.y + delta.y, 0, kTelegramHeight - viewport.height()));
		if (next == camera)
			return false;
		camera = next;
		return true;
	};
	const auto solved = [&]() {
		Common::Point positions[kTelegramPieces];
		for (const auto &piece : _telegramPieces)
			positions[piece.index] = piece.position;
		for (uint i = 1; i < kTelegramPieces; ++i) {
			if (i == 11)
				continue;
			const auto difference = positions[i - 1] - positions[i] - offsets[i];
			if (ABS(difference.x) > 10 || ABS(difference.y) > 10)
				return false;
		}
		return true;
	};
	Graphics::ManagedSurface board(kTelegramWidth, kTelegramHeight, Graphics::PixelFormat::createFormatCLUT8());
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	_system->getPaletteManager()->setPalette(palette, 0, 256);
	_system->fillScreen(0);
	const auto draw = [&]() {
		board.clear(0);
		for (const auto &piece : _telegramPieces)
			board.transBlitFrom(sprites[piece.index], piece.position, 255);
		_system->copyRectToScreen(board.getBasePtr(camera.x, camera.y), board.pitch, 0, 0,
		                          viewport.width(), viewport.height());
	};
	draw();
	if (test == 1) {
		if (solved() || !pan(Common::Point(-800, -600)) || camera != Common::Point() ||
		    !pan(Common::Point(800, 600)) || camera != Common::Point(300, 150))
			return false;
		for (int y = 20; y < 430; ++y) {
			for (int x = 20; x < 475; ++x) {
				const Common::Point pos(x, y);
				const int layer = hit(pos);
				if (layer < 0 || uint(layer) == kTelegramPieces - 1)
					continue;
				const auto start = _telegramPieces[layer];
				if (!grab(pos))
					return false;
				move(pos - Common::Point(7, 9));
				return _telegramPieces.back().index == start.index &&
				       _telegramPieces.back().position == start.position - Common::Point(7, 9) && !solved();
			}
		}
		return false;
	}
	if (test == 2) {
		Common::Point positions[kTelegramPieces];
		positions[0] = Common::Point(5, 50);
		positions[11] = Common::Point(405, 55);
		for (uint i = 1; i < kTelegramPieces; ++i) {
			if (i != 11)
				positions[i] = positions[i - 1] - offsets[i];
		}
		for (auto &piece : _telegramPieces)
			piece.position = positions[piece.index];
		auto &piece = *Common::find_if(_telegramPieces.begin(), _telegramPieces.end(),
		                              [](const TelegramPiece &entry) { return entry.index == 0; });
		piece.position.x += 11;
		if (solved())
			return false;
		--piece.position.x;
		if (!solved())
			return false;
		_flags[249] = true;
		return true;
	}
	bool closed = false;
	bool dirty = false;
	uint32 lastPan = _system->getMillis();
	while (!closed && !_flags.getValOrDefault(249) && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && !_flags.getValOrDefault(249) && _eventMan->pollEvent(event)) {
			switch (event.type) {
			case Common::EVENT_KEYDOWN:
				closed = event.kbd.keycode == Common::KEYCODE_ESCAPE;
				break;
			case Common::EVENT_RBUTTONUP:
				closed = true;
				break;
			case Common::EVENT_LBUTTONDOWN:
				if (!holding && grab(event.mouse))
					dirty = true;
				break;
			case Common::EVENT_MOUSEMOVE:
				if (holding) {
					move(event.mouse);
					dirty = true;
				}
				break;
			case Common::EVENT_LBUTTONUP:
				if (holding) {
					move(event.mouse);
					holding = false;
					dirty = true;
					_flags[249] = solved();
				}
				break;
			case Common::EVENT_FOCUS_LOST:
				holding = false;
				break;
			default:
				break;
			}
		}
		const auto pos = _eventMan->getMousePos();
		const uint32 now = _system->getMillis();
		if (now - lastPan >= 20 && viewport.contains(pos)) {
			const Common::Point delta(pos.x < 10 ? -5 : pos.x >= viewport.right - 10 ? 5 : 0,
			                          pos.y < 10 ? -5 : pos.y >= viewport.bottom - 10 ? 5 : 0);
			if (pan(delta)) {
				if (holding)
					move(pos);
				dirty = true;
			}
			lastPan = now;
		}
		mouse.select(holding || hit(pos) >= 0 ? 9 : 0);
		mouse.advance(now);
		if (dirty) {
			draw();
			dirty = false;
		}
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return !shouldQuit();
}

bool BlackDahliaEngine::verifyTelegram(Common::FSDirectory &data, bool continuous) {
	if (!continuous)
		_flags[148] = true; // Mode 106 takes the fragments in L17.
	if (!showTelegram(data, 1) || _flags.getValOrDefault(249))
		return false;
	debug(1, "Black Dahlia: P68 loaded and moved a fragment");
	const auto pieces = _telegramPieces;
	const auto section = readDiscSection(data, 12);
	_savePanorama = {Common::Path("BDAHLIA/SCRIPT/L17.AEX"), section.appendComponent("L17S1.SMK"), 0x1e0c};
	_saveAvailable = true;
	const auto saved = saveGameState(76, "P68 telegram regression");
	_saveAvailable = false;
	_telegramPieces.clear();
	AgesPanorama loaded;
	if (saved.getCode() != Common::kNoError || loadGameState(76).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, loaded) || _telegramPieces.size() != pieces.size())
		return false;
	for (uint i = 0; i < pieces.size(); ++i) {
		if (_telegramPieces[i].index != pieces[i].index || _telegramPieces[i].position != pieces[i].position)
			return false;
	}
	debug(1, "Black Dahlia: P68 restored fragment positions and drawing order");
	if (!showTelegram(data, 2) || !_flags.getValOrDefault(249) || !inspectInventoryDocument(data, 148, true))
		return false;
	debug(1, "Black Dahlia: verified P68 scroll, piece order, save restoration and both telegrams");
	return true;
}

bool BlackDahliaEngine::verifyTelescopeDials(Common::FSDirectory &data, bool transfer, const AgesPanorama *arrival,
                                            AgesPanorama *departure) {
	const auto section = readDiscSection(data, 12);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/L17.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, scriptPath, script))
		return false;
	const AgesPanorama panorama = arrival ? *arrival : AgesPanorama{scriptPath, section.appendComponent("L17S2.SMK"), 0x215b};
	if (panorama.blockOffset != 0x215b || !panorama.script.equalsIgnoreCase(scriptPath))
		return false;
	const auto *room = findView(script, &panorama, panorama.media);
	if (!room)
		return false;
	const auto dials = Common::find_if(room->events.begin(), room->events.end(),
	                                 [](const AgesEvent &event) { return event.offset == 0x223b; });
	if (dials == room->events.end())
		return false;
	const uint index = dials - room->events.begin();
	ViewInteractionState state;
	state.enabled[index] = true;
	if (!supportsViewHotspot(script, *room, index)) {
		warning("Black Dahlia: P73 dial handler 0x223b is unavailable");
		return false;
	}
	if (!runViewCalls(data, section, script, *room, index, state, {}, true, scriptPath) ||
	    _telescopeSetting != Common::Point(5, 27) || _flags.getValOrDefault(250)) {
		warning("Black Dahlia: P73 dial handler did not return the expected coordinates");
		return false;
	}

	_savePanorama = panorama;
	_saveAvailable = true;
	const auto saved = saveGameState(76, "P73 dial regression");
	_saveAvailable = false;
	_telescopeSetting = Common::Point();
	AgesPanorama loaded;
	if (saved.getCode() != Common::kNoError || loadGameState(76).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, loaded) || loaded.blockOffset != panorama.blockOffset ||
	    _telescopeSetting != Common::Point(5, 27))
		return false;
	debug(1, "Black Dahlia: restored both P73 dial settings in the observatory panorama");
	if (!transfer)
		return true;
	const auto scope = Common::find_if(room->events.begin(), room->events.end(),
	                                 [](const AgesEvent &event) { return event.offset == 0x227f; });
	if (scope == room->events.end())
		return false;
	const uint scopeIndex = scope - room->events.begin();
	state.enabled[scopeIndex] = true;
	AgesPanorama next;
	if (!supportsViewHotspot(script, *room, scopeIndex) ||
	    !runViewCalls(data, section, script, *room, scopeIndex, state, {}, true, scriptPath, &next) ||
	    !next.script.baseName().equalsIgnoreCase("L20.AEX") || next.blockOffset != 0x0ed4 ||
	    !_flags.getValOrDefault(250))
		return false;
	debug(1, "Black Dahlia: verified P73 and the CD6B transfer to L20/N1");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::finishHouseFire(Common::FSDirectory &data, const Common::Path &section,
                                       const AgesScript &script, const Common::Path &scriptPath) {
	const auto *timer = script.findDetail(0x1009);
	ViewInteractionState timeout;
	timeout.enabled[0] = true;
	_fireDelay = 0;
	return timer && runViewCalls(data, section, script, *timer, 0, timeout, {}, false, scriptPath) &&
	       timeout.storyEnded;
}

bool BlackDahliaEngine::verifyHouseFire(Common::FSDirectory &data, bool escape, const AgesPanorama *arrival,
                                       AgesPanorama *departure) {
	const auto section = readDiscSection(data, 12);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/L20.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, scriptPath, script))
		return false;
	const AgesPanorama entrance = arrival ? *arrival : AgesPanorama{scriptPath, section.appendComponent("L20S1.PCX"), 0x0ed4};
	if (entrance.blockOffset != 0x0ed4 || !entrance.script.equalsIgnoreCase(scriptPath))
		return false;
	const auto *room = findView(script, &entrance, entrance.media);
	if (!room || room->events.empty() || room->events.front().offset != 0x0ee2)
		return false;
	ViewInteractionState state;
	state.enabled[0] = true;
	AgesPanorama upstairs;
	if (!runViewCalls(data, section, script, *room, 0, state, {}, true, scriptPath, &upstairs) ||
	    upstairs.blockOffset != 0x108d || _fireDelay != 120000)
		return false;
	_savePanorama = upstairs;
	_saveAvailable = true;
	const auto saved = saveGameState(76, "L20 fire regression");
	_saveAvailable = false;
	_fireDelay = 0;
	if (saved.getCode() != Common::kNoError || loadGameState(76).getCode() != Common::kNoError ||
	    !consumeLoadedGame(data, upstairs) || !_fireDelay || _fireDelay > 120000)
		return false;
	debug(1, "Black Dahlia: verified both sides of the portrait and restored the L20 fire timer");
	if (escape) {
		const auto *room2 = findView(script, &upstairs, upstairs.media);
		if (!room2)
			return false;
		for (uint i = 0; i < room2->events.size(); ++i) {
			const uint16 offset = room2->events[i].offset;
			if (offset != 0x116b && offset != 0x12b8 && offset != 0x1405)
				continue;
			state.enabled[i] = true;
			AgesPanorama next;
			if (!runViewCalls(data, section, script, *room2, i, state, {}, true, scriptPath, &next))
				return false;
			if (next.script.baseName().equalsIgnoreCase("l21.aex")) {
				if (_fireDelay || next.blockOffset != 0x0789)
					return false;
				debug(1, "Black Dahlia: escaped L20 by finding the cabinet key before the fire");
				if (departure)
					*departure = next;
				return true;
			}
		}
		return false;
	}
	return finishHouseFire(data, section, script, scriptPath);
}

bool BlackDahliaEngine::verifyCuckooClock(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 12);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/L21.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, scriptPath, script))
		return false;
	const AgesPanorama hall = arrival ? *arrival : AgesPanorama{scriptPath, section.appendComponent("L21S1.SMK"), 0x0789};
	if (hall.blockOffset != 0x0789 || !hall.script.equalsIgnoreCase(scriptPath))
		return false;
	const auto *room = findView(script, &hall, hall.media);
	if (!room)
		return false;
	const auto clock = Common::find_if(room->events.begin(), room->events.end(),
	                                 [](const AgesEvent &event) { return event.offset == 0x0865; });
	if (clock == room->events.end())
		return false;
	const uint index = clock - room->events.begin();
	ViewInteractionState state;
	state.enabled[index] = true;
	AgesPanorama next;
	if (!supportsViewHotspot(script, *room, index) ||
	    !runViewCalls(data, section, script, *room, index, state, {}, true, scriptPath, &next) ||
	    !_flags.getValOrDefault(251) || !next.script.baseName().equalsIgnoreCase("L22.AEX") ||
	    next.blockOffset != 0x0d5b)
		return false;
	debug(1, "Black Dahlia: verified the cuckoo clock solution and arrival in L22/N1");
	if (departure)
		*departure = next;
	return true;
}

bool BlackDahliaEngine::runFinalEncounter(Common::FSDirectory &data, const Common::Path &section,
                                         const AgesScript &script, const AgesBlock &window,
                                         AgesFlags &flags, AgesSceneFlags &scenes, int testOutcome, bool playAll) {
	using Action = AgesEntryAction;
	AgesEntryResult start;
	if (window.events.empty() || !script.executeViewEvent(window, 0, flags, scenes, start) ||
	    start.view || !start.script.empty() || start.actions.size() != 1 ||
	    start.actions.front().kind != Action::kFinalEncounter)
		return false;

	// Native VA 0x434f8e creates the three regions in the 600x450 scene.
	// The final two regions select a specific target instead of the empty area.
	const Common::Rect targets[] = {{20, 15, 320, 315}, {345, 60, 425, 206}, {445, 55, 483, 201}};
	const char *const signals[] = {"shoot_nothing", "shoot_winslow", "shoot_dahlia", "times_up"};
	constexpr uint aimFrame = 4905;
	const auto hit = [&](const Common::Point &pos) -> int {
		for (int i = ARRAYSIZE(targets) - 1; i >= 0; --i) {
			if (targets[i].contains(pos))
				return i;
		}
		return -1;
	};
	const auto folder = section.join("PUZZLE/P77");
	Video::SmackerDecoder movie;
	movie.setSoundType(Audio::Mixer::kSpeechSoundType);
	if (!openSmacker(data, folder.appendComponent("CIN622B.SSK"), movie) ||
	    movie.getWidth() != 600 || movie.getHeight() != 296 || movie.getFrameCount() <= aimFrame)
		return false;

	int outcome = -1;
	uint displayed = 0;
	const bool accelerated = testOutcome >= 0 && !playAll;
	{
		ScriptMouse mouse(data);
		Common::File cursor;
		if (!cursor.open(folder.appendComponent("CROSHAIR.BBM"), data) || !mouse.loadCustom(24, cursor))
			return false;
		CursorMan.showMouse(false);
		_system->fillScreen(0);
		if (!accelerated)
			movie.start();
		while (!movie.endOfVideo() && outcome < 0 && !shouldQuit()) {
			updateSceneMusic();
			if (accelerated || movie.needsUpdate()) {
				const auto *picture = movie.decodeNextFrame();
				if (!picture)
					return false;
				++displayed;
				if (!accelerated || displayed >= aimFrame)
					present(movie, *picture);
				if (displayed == aimFrame + 1) {
					if (testOutcome < 0)
						_system->warpMouse(kWidth / 2, kHeight / 2);
					if (!mouse.select(24))
						return false;
					debug(1, "Black Dahlia: P77 input enabled at frame %u", movie.getCurFrame());
				}
			}
			Common::Event event;
			while (outcome < 0 && _eventMan->pollEvent(event)) {
				if (testOutcome < 0 && displayed > aimFrame && event.type == Common::EVENT_LBUTTONUP)
					outcome = hit(event.mouse);
			}
			if (testOutcome >= 0 && testOutcome < int(ARRAYSIZE(targets)) && displayed > aimFrame) {
				const auto &bounds = targets[testOutcome];
				outcome = hit(Common::Point(bounds.left + bounds.width() / 2, bounds.top + bounds.height() / 2));
				if (outcome != testOutcome)
					return false;
			}
			if (displayed > aimFrame) {
				mouse.advance(_system->getMillis());
				if (!accelerated)
					_system->updateScreen();
			}
			if (!accelerated)
				_system->delayMillis(5);
		}
		movie.stop();
	}
	if (shouldQuit())
		return true;
	if (outcome < 0)
		outcome = ARRAYSIZE(signals) - 1;
	if (testOutcome >= 0 && outcome != testOutcome)
		return false;

	const auto discs = listDiscSections(data);
	const auto play = [&](const AgesEntryResult &result) {
		for (const auto &action : result.actions) {
			switch (action.kind) {
			case Action::kPlayMovie: {
				const auto path = resolveDiscFile(data, section, discs, action.media, true);
				if (path.empty() || !playSceneMovie(data, path, nullptr, action.subtitle))
					return false;
				break;
			}
			case Action::kWait: {
				const uint32 startTime = _system->getMillis();
				while (!shouldQuit() && _system->getMillis() - startTime < uint32(action.first) * 100) {
					Common::Event event;
					while (_eventMan->pollEvent(event)) {}
					_system->delayMillis(10);
				}
				break;
			}
			case Action::kSetSubtitle:
				setSubtitleTiming(action.first);
				break;
			case Action::kEndGame:
			case Action::kReturnToCaller:
				break;
			default:
				return false;
			}
		}
		return true;
	};
	AgesEntryResult chosen, ending;
	const bool win = outcome == 2;
	const auto *endingName = win ? "win_the_game" : "lose_the_game";
	if (!script.executeSignal(window, signals[outcome], 0, flags, scenes, chosen) || !chosen.view ||
	    !chosen.script.empty() || !chosen.view->name.equalsIgnoreCase(endingName) || !play(chosen) ||
	    !script.executeViewInit(*chosen.view, {}, flags, scenes, ending) || ending.view || !ending.script.empty() ||
	    ending.actions.empty() || ending.actions.back().kind != Action::kReturnToCaller ||
	    !play(ending))
		return false;
	debug(1, "Black Dahlia: L22 dispatched %s to %s after %u frames", signals[outcome], endingName, displayed);
	return true;
}

bool BlackDahliaEngine::verifyFinalEncounter(Common::FSDirectory &data, int outcome, bool playAll,
                                            const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 13);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/L22.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, scriptPath, script))
		return false;
	const AgesPanorama hall = arrival ? *arrival : AgesPanorama{scriptPath, section.appendComponent("L22S1.SMK"), 0x0d5b};
	if (hall.blockOffset != 0x0d5b || !hall.script.equalsIgnoreCase(scriptPath))
		return false;
	const auto *entry = findView(script, &hall, hall.media);
	if (!entry)
		return false;
	Common::Array<Common::String> names;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &hall, scriptPath, hall.media, names, regions, &_flags, &_sceneFlags);
	const auto path = Common::find_if(links.begin(), links.end(),
	                                 [](const PanoramaLink &link) { return link.view.blockOffset == 0x0e60; });
	Video::SmackerDecoder movie;
	const auto *frame = openSmacker(data, hall.media, movie) ? movie.decodeNextFrame() : nullptr;
	ViewInteractionState state;
	AgesPanorama second;
	if (path == links.end() || !frame || !walkScriptView(data, section, script, *entry, *path, state, second, frame))
		return false;
	const auto *room = findView(script, &second, second.media);
	AgesEntryResult action;
	return room && !room->events.empty() && room->events.front().offset == 0x0e6e &&
	       script.executeViewEvent(*room, 0, _flags, _sceneFlags, action) && action.view &&
	       supportsMovieTransfer(action) && runFinalEncounter(data, section, script, *action.view, _flags, _sceneFlags,
	                                                         outcome, playAll);
}

bool BlackDahliaEngine::verifyC22C(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 4);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C22C.AEX");
	AgesScript script;
	AgesPanorama entrance, second, third, next;
	Common::Array<Audio::SoundHandle> samples;
	if (arrival)
		entrance = *arrival;
	else
		_sceneFlags["cin222a"] = true; // Mode 45 plays the full first visit.
	const bool entered = !section.empty() && (arrival ||
	                     runScriptChain(data, "c22c", {}, "cd2c", section, _flags, _sceneFlags, entrance, samples));
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	if (!entered || entrance.blockOffset != 0x09f9 || !loadAgesScript(data, scriptPath, script))
		return false;
	const auto walk = [&](const AgesPanorama &source, const AgesBlock &view, ViewInteractionState &state,
	                      uint16 destination, AgesPanorama &target) {
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &source, scriptPath, source.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [destination](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == destination;
		});
		Video::SmackerDecoder decoder;
		const auto *frame = openSmacker(data, source.media, decoder) ? decoder.decodeNextFrame() : nullptr;
		return link != links.end() && frame && walkScriptView(data, section, script, view, *link, state, target, frame);
	};
	bool display = true;
	const auto *outside = findView(script, &entrance, entrance.media);
	ViewInteractionState exterior;
	if (!outside || !enterOfficeView(data, section, script, *outside, exterior, display) ||
	    !walk(entrance, *outside, exterior, 0x0ad3, second) || !_sceneFlags.getValOrDefault("dw222ib"))
		return false;
	const auto *yard = findView(script, &second, second.media);
	ViewInteractionState yardState;
	Video::SmackerDecoder decoder;
	if (!yard || !openSmacker(data, second.media, decoder))
		return false;
	yardState.videoOverlay.create(decoder.getWidth(), decoder.getHeight(), Graphics::PixelFormat::createFormatCLUT8());
	yardState.videoOverlay.clear(255);
	if (!enterOfficeView(data, section, script, *yard, yardState, display) || yardState.delayedEvents.size() != 1)
		return false;
	const auto timer = yardState.delayedEvents.front();
	bool fired = false;
	const uint dish = 5;
	if (!runDelayedViewEvents(data, section, script, *yard, yardState, timer.started + timer.delay, fired) ||
	    !fired || !_sceneFlags.getValOrDefault("c22z2a") || !supportsViewHotspot(script, *yard, dish) ||
	    !applyViewEvent(data, section, script, *yard, dish, yardState) || !_flags.getValOrDefault(124) ||
	    yardState.enabled.getValOrDefault(dish, true) || !walk(second, *yard, yardState, 0x0d0d, third))
		return false;
	_mixer->stopHandle(yardState.sound);
	debug(1, "Black Dahlia: verified C22C's two walks and the dish pickup");

	const auto *room = findView(script, &third, third.media);
	ViewInteractionState roomState;
	Image::PCXDecoder image;
	if (!room || !loadSceneImage(data, third.media, image, true))
		return false;
	roomState.panorama.copyFrom(*image.getSurface());
	if (!enterOfficeView(data, section, script, *room, roomState, display) ||
	    !runViewCalls(data, section, script, *room, 0, roomState, {}, false, scriptPath, &next, 124) ||
	    !_flags.getValOrDefault(304) || !_flags.getValOrDefault(184) || _flags.getValOrDefault(124)) {
		warning("Black Dahlia: could not place the dish in C22C");
		return false;
	}
	if (arrival)
		registerViewHotspot(script, *room, 1, roomState);
	else
		roomState.enabled[1] = true;
	if (!supportsViewHotspot(script, *room, 1) ||
	    !runViewCalls(data, section, script, *room, 1, roomState, {}, false, scriptPath, &next) ||
	    !next.script.baseName().equalsIgnoreCase("c23c.aex") || !_flags.getValOrDefault(48) ||
	    _lightingTable.size() != 32 * 256 || _flashlightFrames.size() != 6 || !previewScene(data, 1, &next)) {
		warning("Black Dahlia: could not transfer from the C22C apparatus to the museum");
		return false;
	}
	_mixer->stopHandle(roomState.sound);
	if (departure)
		*departure = next;
	debug(1, "Black Dahlia: verified the C22C listening apparatus and transfer to C23C");
	return true;
}

bool BlackDahliaEngine::verifyCD2C(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 3);
	const Common::Path schoolPath("BDAHLIA/SCRIPT/C12B.AEX");
	AgesScript school;
	if (section.empty() || !loadAgesScript(data, schoolPath, school))
		return false;
	if (!arrival) {
		_flags[112] = true; // Mode 34 takes the tooth from the dresser.
		_sceneFlags["wp221id"] = true; // The priest's story about his dreams reveals the feather.
		AgesScript party;
		AgesFlags before = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult locked;
		if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C22B.AEX"), party) ||
		    !party.executeEntry({}, "c12b", before, scenes, locked) || !locked.view ||
		    !locked.script.empty() || locked.view->offset != 0x0528)
			return false;
	} else if (!_flags.getValOrDefault(112) || !_flags.getValOrDefault(43) || !_sceneFlags.getValOrDefault("wp221id")) {
		return false;
	}
	const auto *room = arrival ? findView(school, arrival, arrival->media) : school.getInitialView("start");
	if (!room)
		return false;
	const auto book = Common::find_if(room->events.begin(), room->events.end(), [](const AgesEvent &event) {
		return event.offset == 0x08e5;
	});
	if (book == room->events.end())
		return false;
	const uint index = book - room->events.begin();
	ViewInteractionState state;
	bool display = true;
	if (arrival && !enterOfficeView(data, section, school, *room, state, display))
		return false;
	registerViewHotspot(school, *room, index, state);
	if (!state.enabled.getValOrDefault(index) ||
	    !runViewCalls(data, section, school, *room, index, state, {}, true) || !_flags.getValOrDefault(113))
		return false;

	if (!arrival)
		_flags[39] = _flags[43] = true; // CD2B and the seal make both map locations available.
	const Common::Point destination(430, 135);
	Common::String selected;
	if (!showWorldMap(data, "c12b", selected, &destination) || !selected.equalsIgnoreCase("c22b.aex"))
		return false;
	AgesPanorama next;
	Common::Array<Audio::SoundHandle> samples;
	const bool entered = runScriptChain(data, selected, {}, "c12b", section, _flags, _sceneFlags, next, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	if (!entered || !next.script.baseName().equalsIgnoreCase("c22c.aex") || next.blockOffset != 0x09f9 ||
	    !_flags.getValOrDefault(4) || _flags.getValOrDefault(43)) {
		warning("Black Dahlia: unexpected CD2C destination %s/%x with media %s and flags 4=%d, 43=%d",
		        next.script.baseName().c_str(), next.blockOffset, next.media.toString().c_str(),
		        _flags.getValOrDefault(4), _flags.getValOrDefault(43));
		return false;
	}
	if (!next.media.baseName().equalsIgnoreCase("c22s1.smk"))
		return false;
	debug(1, "Black Dahlia: verified the raven feather and the tooth-gated CD2C transfer");
	if (departure)
		*departure = Common::move(next);
	return true;
}

bool BlackDahliaEngine::verifyContinuousCD2C(Common::FSDirectory &data, const AgesPanorama &party) {
	const auto section = readDiscSection(data, 3);
	AgesPanorama temple, school, next;
	if (section.empty() || !_flags.getValOrDefault(112) || !_flags.getValOrDefault(116) ||
	    !verifySeal(data, &party))
		return false;
	const auto travel = [&](const char *from, const Common::Point &photo, const char *target, AgesPanorama &destination) {
		Common::String selected;
		if (!showWorldMap(data, from, selected, &photo) || !selected.equalsIgnoreCase(target))
			return false;
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = runScriptChain(data, selected, {}, from, section, _flags, _sceneFlags, destination, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return entered;
	};
	if (!travel("c22b", Common::Point(230, 160), "c21b.aex", temple))
		return false;
	AgesScript script;
	if (!loadAgesScript(data, temple.script, script))
		return false;
	const auto *priest = findView(script, &temple, temple.media);
	ViewInteractionState state;
	bool display = true;
	if (!priest || !enterOfficeView(data, section, script, *priest, state, display))
		return false;
	registerViewHotspot(script, *priest, 1, state);
	if (!runViewCalls(data, section, script, *priest, 1, state, {0x2085}) ||
	    !_sceneFlags.getValOrDefault("wp221id") ||
	    !travel("c21b", Common::Point(108, 180), "c12b.aex", school) ||
	    !verifyCD2C(data, &school, &next))
		return false;
	debug(1, "Black Dahlia: verified continuous progress from the C24B seal to CD2C");
	_savePanorama = next;
	_saveAvailable = true;
	const auto checkpoint = saveGameState(68, "CD2C");
	_saveAvailable = false;
	return checkpoint.getCode() == Common::kNoError;
}

bool BlackDahliaEngine::verifyC21Visit(Common::FSDirectory &data, bool revisit, const AgesPanorama *arrival,
                                       AgesPanorama *departure) {
	const auto section = readDiscSection(data, 3);
	AgesPanorama school, temple;
	Common::Array<Audio::SoundHandle> samples;
	const auto enter = [&](const char *name, const char *from, AgesPanorama &destination) {
		const bool ok = runScriptChain(data, name, {}, from, section, _flags, _sceneFlags, destination, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		samples.clear();
		return ok;
	};
	const Common::Point priestPhoto(230, 160);
	if (!arrival) {
		_flags[3] = _flags[39] = _flags[42] = true; // Mode 40 exercises the safe that unlocks flag 42.
		_sceneFlags["cin101a"] = true;
	}
	if (revisit)
		_sceneFlags["jp221a"] = _sceneFlags["wp221ia"] = _sceneFlags["wp221ib"] = true;
	Common::String selected;
	if (arrival)
		school = *arrival;
	else if (!enter("c12b", "c15b", school))
		return false;
	if (section.empty() || !school.script.baseName().equalsIgnoreCase("c12b.aex") || school.blockOffset != 0x077c ||
	    !previewScene(data, 1, &school) || !showWorldMap(data, "c12b", selected, &priestPhoto) ||
	    !selected.equalsIgnoreCase("c21b.aex") || !enter(selected.c_str(), "c12b", temple) ||
	    temple.blockOffset != 0x1fa4 || !_sceneFlags.getValOrDefault(revisit ? "cin221a" : "jp221a") ||
	    !previewScene(data, 1, &temple))
		return false;

	AgesScript script;
	if (!loadAgesScript(data, temple.script, script))
		return false;
	const auto *view = findView(script, &temple, temple.media);
	ViewInteractionState state;
	const uint interview = 1;
	if (!view)
		return false;
	registerViewHotspot(script, *view, interview, state);
	if (!revisit) {
		if (!runViewCalls(data, section, script, *view, interview, state, {0x1fbf}) ||
		    !_sceneFlags.getValOrDefault("wp221ia") || _flags.getValOrDefault(44) ||
		    !runViewCalls(data, section, script, *view, interview, state, {0x1fdd}) ||
		    !_sceneFlags.getValOrDefault("wp221ib"))
			return false;
		debug(1, "Black Dahlia: verified C12B, the map arrival at C21B and the two priest interviews");
		if (!departure)
			return true;
	}

	const Common::Point missionPhoto(392, 276);
	const Common::Point partyPhoto(510, 305);
	if (!arrival)
		_flags[45] = true; // CD2B enables the mission.
	AgesPanorama mission, returned;
	if (!runViewCalls(data, section, script, *view, interview, state, {0x2009}) ||
	    !_sceneFlags.getValOrDefault("wp221ic") || _flags.getValOrDefault(44) ||
	    !showWorldMap(data, "c21b", selected, &missionPhoto) || !selected.equalsIgnoreCase("c26b.aex") ||
	    !enter(selected.c_str(), "c21b", mission) || mission.blockOffset != 0x15cb)
		return false;
	AgesScript missionScript;
	if (!loadAgesScript(data, mission.script, missionScript))
		return false;
	const auto *missionView = findView(missionScript, &mission, mission.media);
	ViewInteractionState missionState;
	bool display = true;
	const uint brother = 3;
	if (!arrival)
		_flags[109] = true; // Mode 39 acquires the invitation from the armoire.
	if (!missionView || !enterOfficeView(data, section, missionScript, *missionView, missionState, display) ||
	    !supportsViewHotspot(missionScript, *missionView, brother))
		return false;
	registerViewHotspot(missionScript, *missionView, brother, missionState);
	if (!runViewCalls(data, section, missionScript, *missionView, brother, missionState, {0x1617}) ||
	    !_sceneFlags.getValOrDefault("jm226ia") ||
	    !runViewCalls(data, section, missionScript, *missionView, brother, missionState, {0x1653}) ||
	    !_sceneFlags.getValOrDefault("jm226ic") ||
	    !runViewCalls(data, section, missionScript, *missionView, 0, missionState, {}, false, mission.script, &returned, 109) ||
	    !_sceneFlags.getValOrDefault("jm226ic1") || _flags.getValOrDefault(109) || !_flags.getValOrDefault(116))
		return false;
	debug(1, "Black Dahlia: verified the mission's dialogues and acceptance of the invitation");
	if (!showWorldMap(data, "c26b", selected, &priestPhoto) || !selected.equalsIgnoreCase("c21b.aex") ||
	    !enter(selected.c_str(), "c26b", returned) || returned.blockOffset != temple.blockOffset ||
	    !runViewCalls(data, section, script, *view, interview, state, {0x2027}) ||
	    !_sceneFlags.getValOrDefault("wp221ic1") || !_flags.getValOrDefault(44) ||
	    !showWorldMap(data, "c21b", selected, &partyPhoto) || !selected.equalsIgnoreCase("c24b.aex"))
		return false;
	debug(1, "Black Dahlia: verified the return to C21B after the party invitation and selection of C24B");
	if (departure)
		return enter(selected.c_str(), "c21b", *departure) && departure->script.baseName().equalsIgnoreCase("c24b.aex");
	return true;
}

bool BlackDahliaEngine::verifyC15Transfer(Common::FSDirectory &data, bool revisit, const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 3);
	const Common::Point photo(280, 360);
	Common::String selected;
	if (!arrival)
		_flags[33] = true;
	if (section.empty() || !showWorldMap(data, "c13a", selected, &photo) || !selected.equalsIgnoreCase("c15a.aex"))
		return false;
	const auto enter = [&](AgesPanorama &destination) {
		Common::Array<Audio::SoundHandle> samples;
		const bool ok = runScriptChain(data, selected, {}, "c13a", section, _flags, _sceneFlags, destination, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return ok;
	};
	AgesPanorama first;
	AgesScript script;
	if (!enter(first) || first.blockOffset != 0x1618 || !_sceneFlags.getValOrDefault("dw215a") ||
	    !loadAgesScript(data, first.script, script))
		return false;
	const auto *view = findView(script, &first, first.media);
	ViewInteractionState state;
	bool display = true;
	const uint interview = 1;
	if (!view || !enterOfficeView(data, section, script, *view, state, display) || !supportsViewHotspot(script, *view, interview))
		return false;
	registerViewHotspot(script, *view, interview, state);
	if (!runViewCalls(data, section, script, *view, interview, state, {0x1633}) || !_sceneFlags.getValOrDefault("dw215ia"))
		return false;
	if (arrival)
		return true;
	if (!supportsViewHotspot(script, *view, interview) || !applyViewEvent(data, section, script, *view, interview, state) ||
	    !_sceneFlags.getValOrDefault("dw215pc"))
		return false;

	if (revisit) {
		// Modes 36 and 38 cover the acquisition of these two scene flags and the photograph.
		_sceneFlags["hc217ib"] = _sceneFlags["cin219b"] = true;
		_flags[111] = true;
		AgesPanorama newsOffice;
		Common::Array<Audio::SoundHandle> samples;
		const bool arrived = runScriptChain(data, "c13a", {}, "c19a", section, _flags, _sceneFlags, newsOffice, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		AgesScript news;
		if (!arrived || !loadAgesScript(data, newsOffice.script, news))
			return false;
		const auto *interviewView = findView(news, &newsOffice, newsOffice.media);
		ViewInteractionState newsState;
		newsState.enabled[2] = true;
		if (!interviewView || _flags.getValOrDefault(38) ||
		    !runViewCalls(data, section, news, *interviewView, 2, newsState, {0x1d29}) ||
		    !_sceneFlags.getValOrDefault("bs213id") || _flags.getValOrDefault(38) ||
		    !runViewCalls(data, section, news, *interviewView, 2, newsState, {0x1d51}) ||
		    !_sceneFlags.getValOrDefault("bs213ie") || !_flags.getValOrDefault(38))
			return false;
		debug(1, "Black Dahlia: verified C13A's two follow-up choices and the flag for C26A");

		// Mode 32 covers the earlier talk unlocked by the ashes.
		_sceneFlags["bs213ib1"] = true;
		for (uint16 choice : {0x1651, 0x1687, 0x16af}) {
			if (!runViewCalls(data, section, script, *view, interview, state, {choice}))
				return false;
		}
		if (!_sceneFlags.getValOrDefault("dw215ib") || !_sceneFlags.getValOrDefault("dw215ic") ||
		    !_sceneFlags.getValOrDefault("dw215id"))
			return false;
	} else {
		_sceneFlags["dw215ib"] = _sceneFlags["dw215ic"] = _sceneFlags["dw215id"] = true;
		_flags[111] = _flags[38] = true;
	}
	// The missing invitation must keep C15A active when reentered.
	AgesFlags flags = _flags;
	AgesSceneFlags scenes = _sceneFlags;
	AgesEntryResult locked;
	if (!script.executeEntry({}, "c13a", flags, scenes, locked) || !locked.view || !locked.script.empty())
		return false;
	_flags[109] = true;
	AgesPanorama next;
	if (!enter(next) || !next.script.baseName().equalsIgnoreCase("c15b.aex") || next.blockOffset != 0x0d90 ||
	    !_flags.getValOrDefault(3) || !_flags.getValOrDefault(40) || _flags.getValOrDefault(33) ||
	    !previewScene(data, 19, &next))
		return false;
	debug(1, "Black Dahlia: verified C15A's first interview, exhausted reply and CD2B transfer");
	return true;
}

bool BlackDahliaEngine::verifyC18Cart(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 3);
	AgesPanorama market;
	Common::Array<Audio::SoundHandle> samples;
	bool entered = false;
	if (arrival) {
		market = *arrival;
		entered = market.script.baseName().equalsIgnoreCase("c18a.aex");
	} else if (!section.empty()) {
		entered = runScriptChain(data, "c18a", {}, "c17a", section, _flags, _sceneFlags, market, samples);
	}
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	Image::PCXDecoder backdrop;
	if (!entered || market.blockOffset != 0x075f || !loadAgesScript(data, market.script, script) ||
	    !loadSceneImage(data, market.media, backdrop, true))
		return false;
	const auto *street = findView(script, &market, market.media);
	AgesPanorama cart;
	ViewInteractionState state;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &market, market.script, market.media, labels, regions, &_flags, &_sceneFlags);
	const auto approach = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &link) {
		return link.view.blockOffset == 0x0845;
	});
	if (!street || approach == links.end() || !walkScriptView(data, section, script, *street, *approach, state, cart, backdrop.getSurface()))
		return false;
	const auto *view = findView(script, &cart, cart.media);
	if (!view || !supportsViewHotspot(script, *view, 0) || !supportsViewHotspot(script, *view, 1))
		return false;
	state.enabled[0] = state.enabled[1] = true;
	AgesPanorama next;
	if (!applyViewEvent(data, section, script, *view, 1, state) || _flags.getValOrDefault(108) ||
	    !runViewCalls(data, section, script, *view, 0, state, {}, true) || !_flags.getValOrDefault(108) ||
	    !runViewCalls(data, section, script, *view, 1, state, {}, false, cart.script, &next) ||
	    !next.script.baseName().equalsIgnoreCase("c19a.aex") || next.blockOffset != 0x0ebe || _flags.getValOrDefault(108))
		return false;
	debug(1, "Black Dahlia: verified C18A's cart and item-gated transfer to C19A");
	if (departure)
		*departure = Common::move(next);
	return true;
}

bool BlackDahliaEngine::verifyC19Vase(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 3);
	AgesPanorama current;
	Common::Array<Audio::SoundHandle> samples;
	bool entered = false;
	if (arrival) {
		current = *arrival;
		entered = current.script.baseName().equalsIgnoreCase("c19a.aex");
	} else if (!section.empty()) {
		entered = runScriptChain(data, "c19a", {}, "c18a", section, _flags, _sceneFlags, current, samples);
	}
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || current.blockOffset != 0x0ebe || !loadAgesScript(data, current.script, script))
		return false;

	const auto walkToVase = [&](const AgesPanorama &source, AgesPanorama &target) {
		const auto *view = findView(script, &source, source.media);
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &source, source.script, source.media, labels, regions, &_flags, &_sceneFlags);
		const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
			return candidate.view.blockOffset == 0x118f;
		});
		Image::PCXDecoder image;
		ViewInteractionState state;
		return view && link != links.end() && loadSceneImage(data, source.media, image, true) &&
		       walkScriptView(data, section, script, *view, *link, state, target, image.getSurface());
	};
	const auto search = [&](const AgesPanorama &source, AgesPanorama &destination) {
		const auto *view = findView(script, &source, source.media);
		ViewInteractionState state;
		const uint vase = 2;
		state.enabled[vase] = true;
		return view && supportsViewHotspot(script, *view, vase) &&
		       runViewCalls(data, section, script, *view, vase, state, {}, true, source.script, &destination);
	};
	AgesPanorama room, first, second, third, returned;
	if (!walkToVase(current, room) || !search(room, first) || !first.script.empty() ||
	    !_flags.getValOrDefault(110) || !_flags.getValOrDefault(37) || _flags.getValOrDefault(111) ||
	    !search(room, second) || second.blockOffset != 0x102a || !_sceneFlags.getValOrDefault("cin219b") ||
	    !walkToVase(second, returned) || !search(returned, third) || !third.script.empty() || !_flags.getValOrDefault(111)) {
		warning("Black Dahlia: could not complete the three visits to the original C19A vase");
		return false;
	}
	debug(1, "Black Dahlia: verified all three C19A vase visits and the flag 111 acquisition");
	if (departure)
		*departure = Common::move(returned);
	return true;
}

bool BlackDahliaEngine::verifyC19Armoire(Common::FSDirectory &data, const AgesPanorama *arrival) {
	const auto section = readDiscSection(data, 3);
	const Common::Path path("BDAHLIA/SCRIPT/C19A.AEX");
	AgesScript script;
	if (!arrival)
		_flags[118] = true; // Awarded by the floorboard in C16A.
	if (section.empty() || !inspectInventoryDocument(data, 118, true) || !_flags.getValOrDefault(114) ||
	    !loadAgesScript(data, path, script))
		return false;
	const AgesPanorama current = arrival ? *arrival : AgesPanorama{path, section.appendComponent("C19S1.PCX"), 0x0ebe};
	const auto *room = findView(script, &current, current.media);
	const uint armoire = 4;
	ViewInteractionState state;
	bool display = true;
	if (!room || (arrival && !enterOfficeView(data, section, script, *room, state, display)))
		return false;
	registerViewHotspot(script, *room, armoire, state);
	if (!state.enabled.getValOrDefault(armoire) ||
	    !runViewCalls(data, section, script, *room, armoire, state, {}, true) ||
	    !_flags.getValOrDefault(109) || !_sceneFlags.getValOrDefault("cin2d1c")) {
		warning("Black Dahlia: could not open the armoire and recover the invitation");
		return false;
	}
	debug(1, "Black Dahlia: verified the ring's inventory route and the C19A invitation");
	return true;
}

bool BlackDahliaEngine::verifyC17Phone(Common::FSDirectory &data, AgesPanorama *departure) {
	const auto section = readDiscSection(data, 3);
	if (!departure)
		_flags[121] = true; // Awarded by the winning C10B script.
	const Common::Point photo(230, 160);
	Common::String selected;
	if (section.empty() || !inspectInventoryDocument(data, 121, true) ||
	    !showWorldMap(data, "c15a", selected, &photo) || !selected.equalsIgnoreCase("c17a.aex"))
		return false;
	AgesPanorama outside;
	Common::Array<Audio::SoundHandle> samples;
	const bool entered = runScriptChain(data, selected, {}, "c15a", section, _flags, _sceneFlags, outside, samples);
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	AgesScript script;
	if (!entered || outside.blockOffset != 0x130e || !loadAgesScript(data, outside.script, script))
		return false;
	const auto *foyer = findView(script, &outside, outside.media);
	ViewInteractionState foyerState;
	bool display = true;
	const uint guide = 3, card = 4;
	if (!foyer || !enterOfficeView(data, section, script, *foyer, foyerState, display) ||
	    !supportsViewHotspot(script, *foyer, card) || !applyViewEvent(data, section, script, *foyer, card, foyerState))
		return false;
	registerViewHotspot(script, *foyer, guide, foyerState);
	if (!runViewCalls(data, section, script, *foyer, guide, foyerState, {0x1370}) ||
	    !runViewCalls(data, section, script, *foyer, guide, foyerState, {0x138e}) ||
	    !_sceneFlags.getValOrDefault("hc217ia") || !_sceneFlags.getValOrDefault("hc217ib"))
		return false;

	Video::SmackerDecoder entrance;
	AgesPanorama landing;
	Common::Array<Common::String> labels;
	Common::Array<PanoramaHotspot> regions;
	const auto links = linkedPanoramas(data, script, &outside, outside.script, outside.media, labels, regions, &_flags, &_sceneFlags);
	const auto link = Common::find_if(links.begin(), links.end(), [](const PanoramaLink &candidate) {
		return candidate.view.blockOffset == 0x15b4;
	});
	if (link == links.end() || !openSmacker(data, outside.media, entrance) ||
	    !walkScriptView(data, section, script, *foyer, *link, foyerState, landing, entrance.decodeNextFrame()))
		return false;
	const auto *view = findView(script, &landing, landing.media);
	const auto *phone = script.findDetail(0x167c);
	if (!view || !phone || !showTelephone(data, section, script, *phone, "012345") ||
	    _sceneFlags.getValOrDefault("cin217b") || !showTelephone(data, section, script, *phone, "425637") ||
	    !_sceneFlags.getValOrDefault("cin217b"))
		return false;

	ViewInteractionState phoneState;
	const uint call = 1;
	phoneState.enabled[call] = true;
	AgesPanorama next;
	if (!runViewCalls(data, section, script, *view, call, phoneState, {}, true, landing.script, &next) ||
	    !next.script.baseName().equalsIgnoreCase("c18a.aex") || next.blockOffset != 0x075f || !_flags.getValOrDefault(36))
		return false;
	debug(1, "Black Dahlia: verified the matchbook reveal, C17A telephone and transfer to C18A");
	if (departure)
		*departure = Common::move(next);
	return true;
}

bool BlackDahliaEngine::verifyLibrary(Common::FSDirectory &data, const AgesPanorama *arrival, AgesPanorama *departure) {
	const Common::Path section = readDiscSection(data, 2);
	const Common::Path scriptPath("BDAHLIA/SCRIPT/C09B.AEX");
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, scriptPath, script))
		return false;
	const AgesPanorama entrance = arrival ? *arrival :
	    AgesPanorama{scriptPath, section.appendComponent("C09S1.SMK"), 0x30e1, 787 - kWidth / 2};
	if (!arrival) {
		_flags[1] = true;
		_sceneFlags["jp109a"] = true;
	} else if (!entrance.script.baseName().equalsIgnoreCase("c09b.aex") || entrance.blockOffset != 0x30e1 ||
	           !_flags.getValOrDefault(1) || !_flags.getValOrDefault(25) || !_flags.getValOrDefault(30) ||
	           !_flags.getValOrDefault(101) || !_sceneFlags.getValOrDefault("jp109a")) {
		warning("Black Dahlia: CD1B did not supply the original library entrance state");
		return false;
	}
	const auto *view = findView(script, &entrance, entrance.media);
	const uint helen = 6;
	ViewInteractionState state;
	bool display = true;
	if (!view || view->events.size() <= helen || view->events[helen].offset != 0x3425 ||
	    !enterOfficeView(data, section, script, *view, state, display) || !supportsViewHotspot(script, *view, helen)) {
		warning("Black Dahlia: Helen's dialogue hotspot is unavailable");
		return false;
	}
	if (!arrival)
		state.enabled[helen] = true;
	else
		registerViewHotspot(script, *view, helen, state);
	for (const uint16 document : {0x34a0, 0x34ca, 0x34f4}) {
		const auto event = Common::find_if(view->events.begin(), view->events.end(), [document](const AgesEvent &candidate) {
			return candidate.offset == document;
		});
		const uint index = event - view->events.begin();
		if (event == view->events.end() || !supportsViewHotspot(script, *view, index))
			return false;
		if (!arrival)
			state.enabled[index] = true;
		else
			registerViewHotspot(script, *view, index, state);
		if (!runViewCalls(data, section, script, *view, index, state, {}, true)) {
			warning("Black Dahlia: could not open the library detail at 0x%x", document);
			return false;
		}
	}
	if (!runViewCalls(data, section, script, *view, helen, state, {0x3149}) || !_sceneFlags.getValOrDefault("hs109ia") ||
	    !runViewCalls(data, section, script, *view, helen, state, {0x3167}) || !_sceneFlags.getValOrDefault("hs109ib")) {
		warning("Black Dahlia: could not complete Helen's first two topics");
		return false;
	}
	if (state.enabled.getValOrDefault(5, true)) {
		warning("Black Dahlia: the light table is available before Helen has discussed it");
		return false;
	}
	if (!arrival)
		_flags[25] = _flags[30] = true;
	const Common::Point officePhoto(490, 350), libraryPhoto(260, 325);
	Common::String selected;
	const auto refreshLibrary = [&]() {
		state.enabled.clear();
		if (!enterOfficeView(data, section, script, *view, state, display))
			return false;
		registerViewHotspot(script, *view, helen, state);
		return true;
	};
	const auto choicesContain = [&](uint16 choice) {
		Common::Array<AgesMenuChoice> choices;
		if (!script.getMenuChoices(*view, 1, _flags, _sceneFlags, choices))
			return false;
		return Common::find_if(choices.begin(), choices.end(), [choice](const AgesMenuChoice &candidate) {
			return candidate.offset == choice;
		}) != choices.end();
	};
	AgesScript office;
	const Common::Path officePath("BDAHLIA/SCRIPT/C02B.AEX");
	AgesPanorama officePanorama{officePath, section.appendComponent("C02S1.PCX")};
	AgesPanorama libraryPanorama = entrance;
	if (!loadAgesScript(data, officePath, office))
		return false;
	const auto mapAvailable = [&](const AgesScript &source, const AgesPanorama &panorama) {
		const auto *room = findView(source, &panorama, panorama.media);
		AgesFlags flags = _flags;
		AgesSceneFlags scenes = _sceneFlags;
		AgesEntryResult init;
		if (!room || !source.executeViewInit(*room, {}, flags, scenes, init))
			return false;
		Common::HashMap<uint, bool> enabled;
		for (const auto &action : init.actions)
			if (action.kind == AgesEntryAction::kSetInteraction)
				enabled[action.first] = action.second != 0;
		for (uint i = 0; i < room->events.size(); ++i) {
			if (room->events[i].kind != 9 || !enabled.getValOrDefault(i, true))
				continue;
			AgesFlags eventFlags = flags;
			AgesSceneFlags eventScenes = scenes;
			AgesEntryResult event;
			if (source.executeViewEvent(*room, i, eventFlags, eventScenes, event) &&
			    event.actions.size() == 3 && event.actions.front().kind == AgesEntryAction::kOpenWorldMap)
				return true;
		}
		return false;
	};
	const auto travel = [&](bool fromOffice) {
		const char *from = fromOffice ? "c02b" : "c09b";
		const char *to = fromOffice ? "c09b.aex" : "c02b.aex";
		const auto &photo = fromOffice ? libraryPhoto : officePhoto;
		if ((arrival && !mapAvailable(fromOffice ? office : script, fromOffice ? officePanorama : libraryPanorama)) ||
		    !showWorldMap(data, from, selected, &photo) || !selected.equalsIgnoreCase(to))
			return false;
		if (!arrival)
			return true;
		auto &destination = fromOffice ? libraryPanorama : officePanorama;
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = runScriptChain(data, selected, {}, from, section, _flags, _sceneFlags, destination, samples);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		return entered && destination.script.baseName().equalsIgnoreCase(to);
	};
	// Only actual transfers after HS109IC advance the three map flags.
	if (choicesContain(0x3185) || !travel(false) || _flags.getValOrDefault(323)) {
		warning("Black Dahlia: could not reach the office before showing the runes to Helen");
		return false;
	}
	Image::PCXDecoder image;
	ViewInteractionState officeState;
	const AgesBlock *officeView = nullptr;
	if (!(officeView = findView(office, &officePanorama, officePanorama.media)) ||
	    !loadSceneImage(data, officePanorama.media, image, true))
		return false;
	officeState.panorama.copyFrom(*image.getSurface());
	if (!enterOfficeView(data, section, office, *officeView, officeState, display) ||
	    !applyViewEvent(data, section, office, *officeView, 3, officeState) ||
	    !officeState.enabled.getValOrDefault(5) || !applyViewEvent(data, section, office, *officeView, 5, officeState) ||
	    !_flags.getValOrDefault(104)) {
		warning("Black Dahlia: could not recover the rune bag in the office");
		return false;
	}
	if (arrival && (!travel(true) || !refreshLibrary())) {
		warning("Black Dahlia: could not bring the rune bag back to the library");
		return false;
	}
	if (!runViewCalls(data, section, script, *view, 0, state, {}, false, {}, nullptr, 104) ||
	    _flags.getValOrDefault(104) || !_flags.getValOrDefault(164) || !_sceneFlags.getValOrDefault("hs109ic")) {
		warning("Black Dahlia: could not show the rune bag to Helen");
		return false;
	}
	if (!showWorldMap(data, "c09b", selected, &libraryPhoto) || !selected.empty() || _flags.getValOrDefault(323))
		return false;
	for (uint16 flag = 323; flag <= 325; ++flag) {
		if (!travel(arrival && flag == 324) || !_flags.getValOrDefault(flag) || _flags.getValOrDefault(flag + 1)) {
			warning("Black Dahlia: could not advance the library travel flag %u", flag);
			return false;
		}
	}
	if (arrival && !travel(true))
		return false;
	if (!refreshLibrary() || !choicesContain(0x3185) ||
	    !runViewCalls(data, section, script, *view, helen, state, {0x3185}) ||
	    !_sceneFlags.getValOrDefault("hs109ic1") || !_flags.getValOrDefault(123) ||
	    choicesContain(0x3185) || choicesContain(0x31e1)) {
		warning("Black Dahlia: could not verify the rune dialogue unlocked by the second map");
		return false;
	}
	if (!arrival)
		_flags[101] = true; // The casefile is collected in the first chapter.
	if (!runViewCalls(data, section, script, *view, 0, state, {}, true, {}, nullptr, 101) ||
	    !_flags.getValOrDefault(161) || !_sceneFlags.getValOrDefault("hs109id") ||
	    runViewCalls(data, section, script, *view, 0, state, {}, true, {}, nullptr, 101) ||
	    !refreshLibrary() || !choicesContain(0x31e1) ||
	    !runViewCalls(data, section, script, *view, helen, state, {0x31e1})) {
		warning("Black Dahlia: could not reread the library book from Helen's dialogue");
		return false;
	}

	const auto walk = [&](const AgesPanorama &source, uint16 block, const char *clip, AgesPanorama &destination) {
		const auto *from = findView(script, &source, source.media);
		Video::SmackerDecoder video;
		ViewInteractionState walkState;
		if (!from || !previewScene(data, 19, &source) ||
		    !enterOfficeView(data, section, script, *from, walkState, display) || !openSmacker(data, source.media, video))
			return false;
		const auto *frame = video.decodeNextFrame();
		if (!frame)
			return false;
		_system->getPaletteManager()->setPalette(video.getPalette(), 0, 256);
		Common::Array<Common::String> labels;
		Common::Array<PanoramaHotspot> regions;
		const auto links = linkedPanoramas(data, script, &source, scriptPath, source.media, labels, regions, &_flags, &_sceneFlags);
		const auto route = Common::find_if(links.begin(), links.end(), [&](const PanoramaLink &link) {
			return link.view.blockOffset == block;
		});
		return route != links.end() && route->movies.size() == 1 && route->movies[0].baseName().equalsIgnoreCase(clip) &&
		       walkScriptView(data, section, script, *from, *route, walkState, destination, frame) &&
		       destination.blockOffset == block && destination.horizontalOffset == 10 - kWidth / 2;
	};
	AgesPanorama table, returned;
	if (!walk(libraryPanorama, 0x3525, "HS109IE1.SSK", table) || !_sceneFlags.getValOrDefault("hs109ie1") ||
	    !walk(table, 0x30e1, "C09W21.SMK", returned) || !previewScene(data, 19, &returned)) {
		warning("Black Dahlia: could not complete the C09B library round trip");
		return false;
	}
	AgesPanorama dialogueDestination;
	ViewInteractionState revisit;
	if (!enterOfficeView(data, section, script, *view, revisit, display) || !supportsViewHotspot(script, *view, helen))
		return false;
	if (!arrival)
		revisit.enabled[helen] = true;
	else
		registerViewHotspot(script, *view, helen, revisit);
	if (!runViewCalls(data, section, script, *view, helen, revisit, {0x3224}, false, scriptPath, &dialogueDestination) ||
	    dialogueDestination.blockOffset != 0x3525 || dialogueDestination.horizontalOffset != 10 - kWidth / 2 ||
	    !previewScene(data, 19, &dialogueDestination))
		return false;
	debug(1, "Black Dahlia: verified Helen's dialogue and the C09B round trip to the light table");
	if (arrival)
		debug(1, "Black Dahlia: verified continuous library progress and the original office round trips");
	if (departure && (!walk(dialogueDestination, 0x30e1, "C09W21.SMK", *departure) || !mapAvailable(script, *departure)))
		return false;
	return true;
}

bool BlackDahliaEngine::verifyLightTable(Common::FSDirectory &data) {
	const Common::Path section = readDiscSection(data, 2);
	AgesScript script;
	if (section.empty() || !loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C09B.AEX"), script))
		return false;
	const auto view = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
		return block.offset == 0x3525;
	});
	if (view == script.blocks.end())
		return false;
	ViewInteractionState state;
	bool display = true;
	if (!enterOfficeView(data, section, script, *view, state, display))
		return false;
	const Common::Point diagnosticClick(320, 240);
	for (const uint16 handler : {0x3597, 0x35f2}) {
		const auto event = Common::find_if(view->events.begin(), view->events.end(), [handler](const AgesEvent &candidate) {
			return candidate.offset == handler;
		});
		const uint index = event - view->events.begin();
		if (event == view->events.end() || !supportsViewHotspot(script, *view, index) ||
		    !applyViewEvent(data, section, script, *view, index, state, &diagnosticClick) ||
		    _lightTablePieces.size() != kLightTablePieces) {
			warning("Black Dahlia: light-table regression failed for hotspot 0x%x", handler);
			return false;
		}
	}
	Common::Event event;
	event.type = Common::EVENT_KEYDOWN;
	for (const char *letter = kLightTablePresetKey; *letter; ++letter) {
		event.kbd = Common::KeyState(static_cast<Common::KeyCode>(*letter), *letter);
		_eventMan->pushEvent(event);
	}
	event.kbd = Common::KeyState(Common::KEYCODE_ESCAPE);
	_eventMan->pushEvent(event);
	if (!showLightTable(data, section, false, false) ||
	    _lightTablePieces[0] != Common::Point(278, 25) ||
	    _lightTablePieces[1] != Common::Point(244, 46) ||
	    _lightTablePieces[60] != Common::Point(423, 197)) {
		warning("Black Dahlia: original P8.INI alignment regression failed");
		return false;
	}
	return true;
}

bool BlackDahliaEngine::showTransferView(Common::FSDirectory &data, const Common::Path &section, const AgesScript &script,
                                        const AgesBlock &view, AgesFlags &flags, AgesSceneFlags &scenes, AgesEntryResult &result,
                                        const Common::Point *testClick) {
	AgesEntryResult init;
	if (!script.executeViewInit(view, {}, flags, scenes, init) || init.view || !init.script.empty() ||
	    init.actions.size() != 1 || init.actions[0].kind != AgesEntryAction::kEmergencySave) {
		warning("Black Dahlia: could not run the fixed-view INIT for %s", view.name.c_str());
		return false;
	}

	Common::Point origin(-1, -1);
	if (isLocalName(view.media, ".pcx")) {
		Image::PCXDecoder image;
		if (!loadSceneImage(data, section.appendComponent(view.media), image))
			return false;
		const auto *surface = image.getSurface();
		origin = Common::Point((kWidth - surface->w) / 2, (kHeight - surface->h) / 2);
		_system->getPaletteManager()->setPalette(image.getPalette());
		_system->fillScreen(0);
		_system->copyRectToScreen(surface->getPixels(), surface->pitch, origin.x, origin.y, surface->w, surface->h);
		_system->updateScreen();
	} else {
		const auto movie = resolveDiscFile(data, section, listDiscSections(data), view.media, true);
		if (movie.empty() || !playSceneMovie(data, movie, &origin) || origin.x < 0)
			return false;
	}
	return pollTransferHotspots(data, script, view, origin, flags, scenes, result, testClick) && result.actions.empty();
}

bool BlackDahliaEngine::pollTransferHotspots(Common::FSDirectory &data, const AgesScript &script, const AgesBlock &view,
                                             const Common::Point &origin, AgesFlags &flags, AgesSceneFlags &scenes,
                                             AgesEntryResult &result, const Common::Point *testClick) {
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return false;
	debug(1, "Black Dahlia: entered fixed view %s", view.name.c_str());
	if (testClick) {
		Common::Event click;
		click.type = Common::EVENT_LBUTTONUP;
		click.mouse = *testClick;
		_eventMan->pushEvent(click);
	}

	while (!shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)
				return false;
			if (event.type != Common::EVENT_MOUSEMOVE && event.type != Common::EVENT_LBUTTONUP)
				continue;
			const Common::Point local(event.mouse.x - origin.x, event.mouse.y - origin.y);
			bool hover = false;
			for (uint i = 0; i < view.events.size(); ++i) {
				if (!script.getHotspotBounds(view.events[i], true).contains(local))
					continue;
				hover = true;
				if (event.type == Common::EVENT_MOUSEMOVE)
					mouse.select(script.getHotspotCursor(view.events[i]));
				else
					return script.executeViewEvent(view, i, flags, scenes, result) && !result.view &&
					       !result.script.empty();
				break;
			}
			if (!hover && event.type == Common::EVENT_MOUSEMOVE)
				mouse.showDefault();
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	return false;
}

bool BlackDahliaEngine::playOpening(Common::FSDirectory &data, AgesPanorama &panorama,
                                    Common::Array<Audio::SoundHandle> &samples) {
	const Common::Path scripts("BDAHLIA/SCRIPT");
	const Common::Path section("P1A");
	AgesFlags flags;
	AgesSceneFlags sceneFlags;
	AgesScript boot;
	Common::String scriptName, entry;
	if (!loadAgesScript(data, scripts.appendComponent("BD.AEX"), boot) ||
	    !boot.executeStartup(flags, scriptName, entry))
		return false;

	return runScriptChain(data, scriptName, entry, "bd", section, flags, sceneFlags, panorama, samples);
}

bool BlackDahliaEngine::runScriptChain(Common::FSDirectory &data, Common::String scriptName, Common::String entry,
                                      Common::String previousScript, const Common::Path &initialSection, AgesFlags flags,
                                      AgesSceneFlags sceneFlags, AgesPanorama &panorama, Common::Array<Audio::SoundHandle> &samples,
                                      const Common::Point *testTransferClick) {
	const Common::Path scripts("BDAHLIA/SCRIPT");
	const auto discs = listDiscSections(data);
	Common::Path section = initialSection;
	struct PendingAmbient {
		Audio::Mixer *mixer;
		Audio::SoundHandle handle;
		bool transferred = false;
		~PendingAmbient() {
			if (!transferred)
				mixer->stopHandle(handle);
		}
	} ambient{_mixer, {}};
	Common::String ambientName;
	Common::Array<Common::String> sampleNames;
	const uint previousSamples = samples.size();
	Common::Path ambientPath;
	byte ambientVolume = 100;
	bool emergencySave = false;
	bool preserveAmbient = false;
	int horizontalOffset = 0;
	int verticalOffset = -1;
	for (uint transfers = 0; transfers < 32 && !shouldQuit(); ++transfers) {
		if (!scriptName.empty() && !scriptName.contains('.'))
			scriptName += ".aex";
		if (!isLocalName(scriptName, ".aex"))
			return false;
		const auto sceneName = scriptName.substr(0, scriptName.size() - 4);
		const int geography = readScriptGeography(data, sceneName);
		const auto disc = readDiscSection(data, geography / 100);
		if (!disc.empty())
			section = disc;
		const auto scriptPath = scripts.appendComponent(scriptName);
		AgesScript script;
		AgesEntryResult result;
		if (!loadAgesScript(data, scriptPath, script) || !script.executeEntry(entry, previousScript, flags, sceneFlags, result)) {
			warning("Black Dahlia: could not execute entry of %s", scriptName.c_str());
			return false;
		}
		if (result.view && result.view->kind == 3 && !scriptName.equalsIgnoreCase("C02A.AEX")) {
			AgesEntryResult init;
			if (!script.executeViewInit(*result.view, previousScript, flags, sceneFlags, init) ||
			    init.view || !init.script.empty())
				return false;
			for (const auto &action : init.actions) {
				if (action.kind != AgesEntryAction::kPlayLoop || !scriptName.equalsIgnoreCase("D02A.AEX"))
					result.actions.push_back(action);
			}
		}
		Common::Point cardOrigin(-1, -1);
		const auto apply = [&]() {
			for (const auto &action : result.actions) {
				if (shouldQuit())
					return false;
				switch (action.kind) {
				case AgesEntryAction::kPlayMovie: {
					const auto movie = resolveDiscFile(data, section, discs, action.media, true);
					if (movie.empty() || !playSceneMovie(data, movie, nullptr, action.subtitle))
						return false;
					break;
				}
				case AgesEntryAction::kRestoreDetail: {
					Image::PCXDecoder image;
					const auto path = resolveDiscFile(data, section, discs, action.media, false);
					if (path.empty() || !loadSceneImage(data, path, image))
						return false;
					const auto *picture = image.getSurface();
					cardOrigin = Common::Point((kWidth - picture->w) / 2, (kHeight - picture->h) / 2);
					if (cardOrigin.x < 0 || cardOrigin.y < 0)
						return false;
					_system->getPaletteManager()->setPalette(image.getPalette());
					_system->fillScreen(0);
					_system->copyRectToScreen(picture->getPixels(), picture->pitch, cardOrigin.x, cardOrigin.y, picture->w, picture->h);
					_system->updateScreen();
					break;
				}
				case AgesEntryAction::kWait: {
					const uint32 start = _system->getMillis();
					while (_system->getMillis() - start < uint32(action.first) * 100 && !shouldQuit()) {
						updateSceneMusic();
						Common::Event event;
						while (_eventMan->pollEvent(event)) {}
						_system->updateScreen();
						_system->delayMillis(10);
					}
					break;
				}
				case AgesEntryAction::kPlaySpeech:
				case AgesEntryAction::kPlaySample: {
					const auto sample = resolveDiscFile(data, section, discs, action.media, false);
					auto *stream = sample.empty() ? nullptr : data.createReadStreamForMember(sample);
					auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
					if (!wave)
						return false;
					Audio::SoundHandle handle;
					const auto type = action.kind == AgesEntryAction::kPlaySpeech ? Audio::Mixer::kSpeechSoundType : Audio::Mixer::kSFXSoundType;
					_mixer->playStream(type, &handle, wave);
					samples.push_back(handle);
					sampleNames.push_back(action.media);
					break;
				}
				case AgesEntryAction::kStopSample:
					if (ambientName.equalsIgnoreCase(action.media)) {
						_mixer->stopHandle(ambient.handle);
						ambientName.clear();
						ambientPath.clear();
					}
					if (_sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
						_mixer->stopHandle(_sceneAmbient);
						_sceneAmbientPath.clear();
						preserveAmbient = false;
					}
					for (uint i = 0; i < sampleNames.size(); ++i) {
						if (sampleNames[i].equalsIgnoreCase(action.media))
							_mixer->stopHandle(samples[previousSamples + i]);
					}
					break;
				case AgesEntryAction::kPlayLoop: {
					const auto path = resolveDiscFile(data, section, discs, action.media, false);
					auto *stream = path.empty() ? nullptr : data.createReadStreamForMember(path);
					auto *wave = stream ? Audio::makeWAVStream(stream, DisposeAfterUse::YES) : nullptr;
					if (!wave)
						return false;
					_mixer->stopHandle(ambient.handle);
					const uint16 volume = action.first ? action.first : 100;
					_mixer->playStream(Audio::Mixer::kSFXSoundType, &ambient.handle, Audio::makeLoopingAudioStream(wave, 0),
					                   -1, volume * Audio::Mixer::kMaxChannelVolume / 100);
					ambientName = action.media;
					ambientPath = path;
					ambientVolume = volume;
					break;
				}
				case AgesEntryAction::kSetLoopVolume:
					ambientVolume = action.first;
					if (ambientName.equalsIgnoreCase(action.media)) {
						_mixer->setChannelVolume(ambient.handle, action.first * Audio::Mixer::kMaxChannelVolume / 100);
					} else if (ambientName.empty() && _sceneAmbientPath.baseName().equalsIgnoreCase(action.media)) {
						preserveAmbient = true;
					} else {
						return false;
					}
					break;
				case AgesEntryAction::kOpenDetail: {
					const auto *subroutine = script.findDetail(action.first);
					AgesEntryResult nested;
					if (!subroutine || subroutine->kind != 2 || !subroutine->media.empty() ||
					    !script.executeViewInit(*subroutine, previousScript, flags, sceneFlags, nested) ||
					    nested.view || !nested.script.empty() || !nested.actions.empty())
						return false;
					break;
				}
				case AgesEntryAction::kSelectDisc: {
					const int target = readScriptGeography(data, action.media) / 100;
					if (target > 0) {
						const auto requested = readDiscSection(data, target);
						if (requested.empty())
							return false;
						section = requested;
					}
					break;
				}
				case AgesEntryAction::kSetMusic: {
					if (action.media.equalsIgnoreCase("fade")) {
						startMusicFade(action.first, action.second);
						break;
					}
					if (action.media.equalsIgnoreCase("restore")) {
						_sceneMusicFading = false;
						_sceneMusic.setVolume(Audio::Mixer::kMaxChannelVolume);
						break;
					}
					if (action.media.equalsIgnoreCase("stop")) {
						_sceneMusicFading = false;
						_sceneMusic.close();
						_sceneMusicPath = Common::Path();
						break;
					}
					auto music = findSceneFile(data, section.appendComponent("MUSIC"), action.media, false);
					if (music.empty())
						music = findSceneFile(data, Common::Path("BDAHLIA/SOUND"), action.media, false);
					if (music.empty()) {
						warning("Black Dahlia: music %s is missing in %s", action.media.c_str(), section.toString().c_str());
						return false;
					}
					if (_sceneMusicPath != music) {
						_sceneMusic.setSoundType(Audio::Mixer::kMusicSoundType);
						if (!openSmacker(data, music, _sceneMusic) || !_sceneMusic.getAudioTrackCount())
							return false;
						_sceneMusicFading = false;
						_sceneMusic.setVolume(Audio::Mixer::kMaxChannelVolume);
						_sceneMusicPath = music;
						_sceneMusic.start();
						updateSceneMusic();
					}
					break;
				}
				case AgesEntryAction::kBlackPalette: {
					const byte black[256 * 3] = {};
					_system->getPaletteManager()->setPalette(black, 0, 256);
					_system->updateScreen();
					break;
				}
				case AgesEntryAction::kClearScreen:
					_system->fillScreen(0);
					_system->updateScreen();
					break;
				case AgesEntryAction::kSetHelp:
					_helpText = action.first ? action.first : kDefaultHelpText;
					break;
				case AgesEntryAction::kSetSubtitle:
					setSubtitleTiming(action.first);
					break;
				case AgesEntryAction::kSetToolbar:
				case AgesEntryAction::kSetMapPause:
				case AgesEntryAction::kSetMapUpdate:
					debug(2, "Black Dahlia: deferred opening presentation setting %u (%u, %u)",
					      uint(action.kind), action.first, action.second);
					break;
				case AgesEntryAction::kSetNextNode:
					// The AGES horizontal position is the center of the projected
					// view. The preview projection includes half a screen of bias.
					horizontalOffset = action.second - kWidth / 2;
					verticalOffset = action.first;
					panorama.entryColumn = action.second;
					panorama.entryHeading = action.third;
					break;
				case AgesEntryAction::kSetBrightness:
					panorama.brightness = action.first;
					break;
				case AgesEntryAction::kSetInitDisplay:
					panorama.initDisplay = action.first != 0;
					break;
				case AgesEntryAction::kRestorePalette:
					// The destination view installs its palette when it opens.
					break;
				case AgesEntryAction::kSetInteraction:
				case AgesEntryAction::kLoadCursor:
					// The destination view applies its INIT again when it opens.
					break;
				case AgesEntryAction::kLoadLightingTable:
				case AgesEntryAction::kClearLightingTable:
				case AgesEntryAction::kEnableFlashlight:
				case AgesEntryAction::kDisableFlashlight:
				case AgesEntryAction::kEnableTorch:
					if (action.kind == AgesEntryAction::kEnableTorch && _lightingTable.empty() &&
					    sceneName.equalsIgnoreCase("e07") &&
					    !applyLightingAction(data, section, {AgesEntryAction::kLoadLightingTable, "E07.LTB"}))
						return false;
					if (!applyLightingAction(data, section, action))
						return false;
					break;
				case AgesEntryAction::kAppendNotebook: {
					Common::String text;
					if (!readGameText(data, action.first, text))
						return false;
					_notebook.push_back(Common::move(text));
					break;
				}
				case AgesEntryAction::kShowCompass:
					if (!loadCompass(data))
						return false;
					break;
				case AgesEntryAction::kEmergencySave:
					emergencySave = true;
					break;
				default:
					warning("Black Dahlia: unsupported entry action %u in %s", uint(action.kind), scriptName.c_str());
					return false;
				}
			}
			return !shouldQuit();
		};
		if (!apply())
			return false;
		if (scriptName.equalsIgnoreCase("CD3A.AEX") && !result.view && result.script.empty() && cardOrigin.x >= 0) {
			const auto card = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
				return block.kind == 2 && block.name.equalsIgnoreCase("start");
			});
			if (card == script.blocks.end() || !pollTransferHotspots(data, script, *card, cardOrigin, flags, sceneFlags,
			                                                          result, testTransferClick) || !apply())
				return false;
		}
		if (result.view && result.view->kind == 0) {
			const auto *view = result.view;
			if (!showTransferView(data, section, script, *view, flags, sceneFlags, result, testTransferClick))
				return false;
			emergencySave = true;
		}
		if (result.view && result.view->kind == 2 && result.view->media.empty()) {
			entry = result.view->name;
			continue;
		}
		if (result.view) {
			const auto viewPath = resolveDiscFile(data, section, discs, result.view->media, false);
			if (viewPath.empty())
				return false;
			panorama.script = scriptPath;
			panorama.media = viewPath;
			panorama.blockOffset = result.view->offset;
			panorama.horizontalOffset = horizontalOffset;
			panorama.verticalOffset = verticalOffset;
			if (preserveAmbient && ambientPath.empty()) {
				_mixer->setChannelVolume(_sceneAmbient, ambientVolume * Audio::Mixer::kMaxChannelVolume / 100);
			} else {
				_mixer->stopHandle(_sceneAmbient);
				_sceneAmbient = ambient.handle;
				_sceneAmbientPath = Common::move(ambientPath);
				ambient.transferred = true;
			}
			_sceneAmbientVolume = ambientVolume;
			if (sceneName.equalsIgnoreCase("e07") &&
			    (previousScript.equalsIgnoreCase("e08") || previousScript.equalsIgnoreCase("e10")) &&
			    !applySceneAmbient(data, section, {AgesEntryAction::kPlayLoop, "torch.wav", 25}))
				return false;
			_flags = Common::move(flags);
			_sceneFlags = Common::move(sceneFlags);
			if (emergencySave && _playingStory) {
				_savePanorama = panorama;
				_saveAvailable = true;
				saveAutosaveIfEnabled();
				_saveAvailable = false;
			}
			debug(1, "Black Dahlia: script chain entered %s/%s", scriptName.c_str(), result.view->name.c_str());
			return true;
		}
		previousScript = sceneName;
		scriptName = Common::move(result.script);
		entry = Common::move(result.entry);
	}
	return false;
}

bool BlackDahliaEngine::startGame(Common::FSDirectory &data, bool verifyOnly) {
	AgesPanorama panorama;
	Common::Array<Audio::SoundHandle> samples;
	const bool opened = playOpening(data, panorama, samples);
	const bool expected = !verifyOnly || (panorama.script.baseName().equalsIgnoreCase("c02a.aex") &&
	                                       panorama.media.baseName().equalsIgnoreCase("c02s1.pcx") &&
	                                       panorama.horizontalOffset == 2550 - kWidth / 2 && panorama.verticalOffset == 106 &&
	                                       _sceneFlags.getValOrDefault("cin100a2", false) &&
	                                       _flags.getValOrDefault(101, false) && _flags.getValOrDefault(107, false));
	const bool ok = opened && expected && playStory(data, panorama, verifyOnly ? 9 : 0);
	if (!opened || !expected)
		resetStory();
	for (auto &sample : samples)
		_mixer->stopHandle(sample);
	return ok || shouldQuit();
}

bool BlackDahliaEngine::playStory(Common::FSDirectory &data, const AgesPanorama &panorama, int bootMode) {
	_playingStory = bootMode == 0;
	const bool ok = previewScene(data, bootMode, &panorama);
	resetStory();
	return ok || shouldQuit();
}

void BlackDahliaEngine::resetStory() {
	_playingStory = false;
	_saveAvailable = false;
	_loadedGame.reset();
	_notebook.clear();
	_helpText = kDefaultHelpText;
	_lightTablePieces.clear();
	_doorSymbols.clear();
	_templeFrames.clear();
	_caneFrames.clear();
	_telegramPieces.clear();
	_telescopeSetting = Common::Point();
	_runeAngles = {kRuneUnsetPitch, 0};
	_runeSlots.clear();
	_runePositions.clear();
	_rockPositions.clear();
	_suitcaseDelay = 0;
	_suitcaseTiedPhase = false;
	_freightFileSelections = 0;
	_fireDelay = 0;
	_flags.clear();
	_sceneFlags.clear();
	_mixer->stopHandle(_sceneAmbient);
	_sceneAmbientPath = Common::Path();
	_sceneAmbientVolume = 100;
	_sceneMusic.close();
	_sceneMusicPath = Common::Path();
	_sceneMusicFading = false;
	_lightingTable.clear();
	_flashlightFrames.clear();
	_compass.free();
}

bool BlackDahliaEngine::previewView(Common::FSDirectory &data, int bootMode, const AgesPanorama *panorama,
                                   Common::Array<AgesPanorama> &history, AgesPanorama &next) {
	const bool singlePass = bootMode == 1;
	Common::Path scriptPath;
	Common::String viewFile;
	const Common::Path section = panorama ? panorama->media.getParent() : Common::Path("P1A");
	AgesScript sceneScript;
	if (panorama) {
		scriptPath = panorama->script;
		if (!loadAgesScript(data, scriptPath, sceneScript))
			return false;
	} else if (!loadFirstSceneScript(data, scriptPath, sceneScript, viewFile, _flags)) {
		return false;
	}

	const auto discs = listDiscSections(data);
	const auto movies = resolveSceneResources(data, section, discs, sceneScript, true);
	if (bootMode == 4) {
		Common::Path shortest;
		uint32 minFrames = 0;
		for (const auto &movie : movies) {
			if (movie.baseName().hasSuffixIgnoreCase(".tsh"))
				continue;
			Video::SmackerDecoder decoder;
			decoder.setSoundType(Audio::Mixer::kSpeechSoundType);
			if (!openSmacker(data, movie, decoder) || !decoder.decodeNextFrame())
				return false;
			const uint32 frames = decoder.getFrameCount();
			debug(1, "Black Dahlia: verified %s (%u frames, %u audio tracks)",
			      movie.baseName().c_str(), frames, decoder.getAudioTrackCount());
			if (shortest.empty() || frames < minFrames) {
				shortest = movie;
				minFrames = frames;
			}
		}
		return !shortest.empty() && playSceneMovie(data, shortest);
	}

	const Common::Path media = panorama ? panorama->media : section.appendComponent(viewFile);
	const bool school = scriptPath.baseName().equalsIgnoreCase("C12A.AEX") ||
	                    scriptPath.baseName().equalsIgnoreCase("C12B.AEX");
	const bool warehouse = scriptPath.baseName().equalsIgnoreCase("L02.AEX");
	const bool hotelWindow = scriptPath.baseName().equalsIgnoreCase("L11.AEX");
	if (panorama && !singlePass && (school || warehouse || scriptPath.baseName().equalsIgnoreCase("E14.AEX"))) {
		const auto *view = findView(sceneScript, panorama, media);
		if (view && view->kind == 1)
			return visitMovieDialogue(data, *panorama, sceneScript, *view, next);
	}
	const bool encounter = scriptPath.baseName().equalsIgnoreCase("C10B.AEX");
	if (panorama && !singlePass && encounter) {
		const auto *view = findView(sceneScript, panorama, media);
		if (view && (view->kind == 0 || view->kind == 1))
			return visitEncounter(data, *panorama, sceneScript, *view, next);
	}
	const auto scriptName = scriptPath.baseName();
	const bool poolDream = scriptName.equalsIgnoreCase("D04A.AEX") || scriptName.equalsIgnoreCase("D04B.AEX");
	if (panorama && !singlePass && (scriptName.equalsIgnoreCase("D03A.AEX") || poolDream)) {
		const auto *view = findView(sceneScript, panorama, media);
		if (view && view->kind == 1)
			return visitDreamMovie(data, *panorama, sceneScript, *view, next);
	}
	if (panorama && !singlePass && (hotelWindow || scriptPath.baseName().equalsIgnoreCase("C06B.AEX"))) {
		const auto *view = findView(sceneScript, panorama, media);
		if (view && view->kind == 4)
			return hotelWindow ? visitLosAngelesWindow(data, *panorama, sceneScript, *view, next) :
			       visitDepotPhone(data, section, sceneScript, *view, *panorama, next);
	}
	const bool stillImage = media.baseName().hasSuffixIgnoreCase(".pcx");
	Common::Array<Common::String> linkLabels;
	Common::Array<PanoramaHotspot> linkRegions;
	auto links = linkedPanoramas(data, sceneScript, panorama, scriptPath, media, linkLabels, linkRegions,
	                                   &_flags, _sceneFlags.empty() ? nullptr : &_sceneFlags);

	Video::SmackerDecoder decoder;
	Image::PCXDecoder image;
	bool hasRingFrame = false;
	if (stillImage ? !loadSceneImage(data, media, image, true)
	               : !openSmacker(data, media, decoder, &hasRingFrame) || decoder.getWidth() < kWidth)
		return false;
	const bool verifyLoop = bootMode == 28 || bootMode == 177;
	const bool loop = !stillImage && (bootMode == 0 || verifyLoop);
	if (verifyLoop && !loop)
		return false;
	if (verifyLoop && hasRingFrame != (bootMode == 28))
		return false;
	uint loops = 0;
	const int width = stillImage ? image.getSurface()->w : decoder.getWidth();
	const int height = stillImage ? image.getSurface()->h : decoder.getHeight();

	debug(1, "Black Dahlia: %s -> %s (%u symbols, %u resources), %u x %u",
	      scriptPath.baseName().c_str(), media.toString().c_str(), sceneScript.symbols.size(),
	      sceneScript.resources.size(), width, height);
	Common::Array<Common::Path> details;
	for (const auto &detail : resolveSceneResources(data, section, discs, sceneScript, false)) {
		Common::File file;
		if (file.open(detail, data) && !isPanoramaFile(file, true))
			details.push_back(detail);
	}
	if (singlePass) {
		for (const auto &detail : details) {
			Image::PCXDecoder detailImage;
			if (!loadSceneImage(data, detail, detailImage))
				return false;
		}
	}
	_system->fillScreen(0);
	const auto *projectionView = findView(sceneScript, panorama, media);
	const uint16 projectionProfile = projectionView ? projectionView->panoramaProfile : 0;
	_projection.prepare(width, height, panorama ? panorama->verticalOffset : -1, projectionProfile);
	int verticalOffset = _projection.verticalOffset();
	const int maxVerticalOffset = height - _projection.viewport().height();
	PanoramaMouse mouse(_projection.viewport(), _projection.wrapsHorizontally());
	const uint originalCursors = mouse.load(data);
	debug(1, "Black Dahlia: loaded %u original mouse cursors", originalCursors);
	if (!singlePass)
		mouse.show(_eventMan->getMousePos());
	const Graphics::Surface *frame = nullptr;
	uint frameCount = 0;
	const int initialOffset = panorama ? panorama->horizontalOffset : 0;
	int offset = _projection.normalizeOffset(initialOffset);
	ViewInteractionState interaction;
	interaction.brightness = panorama ? panorama->brightness : 100;
	const auto applyPalette = [&](const byte *palette, uint entries) {
		byte adjusted[256 * 3];
		for (uint i = 0; i < entries * 3; ++i)
			adjusted[i] = palette[i] * interaction.brightness / 100;
		_system->getPaletteManager()->setPalette(adjusted, 0, entries);
	};
	const auto restorePalette = [&]() {
		applyPalette(stillImage ? image.getPalette().data() : decoder.getPalette(),
		             stillImage ? image.getPalette().size() : 256);
	};
	const AgesBlock *interactiveView = nullptr;
	Common::Array<PanoramaHotspot> clickRegions;
	bool initDisplay = !panorama || panorama->initDisplay;
	const bool ownOffice = scriptName.equalsIgnoreCase("C02A.AEX") || scriptName.equalsIgnoreCase("C02B.AEX");
	const bool firstLocation = scriptName.equalsIgnoreCase("C01A.AEX") || scriptName.equalsIgnoreCase("C03A.AEX") ||
	                           scriptName.equalsIgnoreCase("C03B.AEX") || scriptName.equalsIgnoreCase("C05A.AEX") ||
	                           scriptName.equalsIgnoreCase("C13A.AEX") || scriptName.equalsIgnoreCase("C15A.AEX") ||
	                           scriptName.equalsIgnoreCase("C21B.AEX") || scriptName.equalsIgnoreCase("C24B.AEX");
	const bool depot = scriptName.equalsIgnoreCase("C06A.AEX") || scriptName.equalsIgnoreCase("C06B.AEX");
	const bool library = scriptName.equalsIgnoreCase("C09B.AEX");
	const bool club = scriptName.equalsIgnoreCase("C07B.AEX");
	const bool ernie = scriptName.equalsIgnoreCase("C08B.AEX");
	const bool residence = scriptName.equalsIgnoreCase("C16A.AEX") || scriptName.equalsIgnoreCase("C17A.AEX") ||
	                       scriptName.equalsIgnoreCase("C18A.AEX");
	const bool office = scriptName.equalsIgnoreCase("C15B.AEX");
	const bool apartment = scriptName.equalsIgnoreCase("C19A.AEX");
	const bool c26b = scriptName.equalsIgnoreCase("C26B.AEX");
	const bool c22c = scriptName.equalsIgnoreCase("C22C.AEX");
	const bool museum = scriptName.equalsIgnoreCase("C23C.AEX");
	const bool firstDream = scriptName.equalsIgnoreCase("D02A.AEX");
	const bool vault = scriptName.equalsIgnoreCase("E02.AEX") || scriptName.equalsIgnoreCase("E03.AEX");
	const bool chase = scriptName.equalsIgnoreCase("E05.AEX");
	const bool crypt = scriptName.equalsIgnoreCase("E07.AEX");
	const bool temple = scriptName.equalsIgnoreCase("E11.AEX");
	const bool runeChamber = scriptName.equalsIgnoreCase("E13.AEX");
	const bool airBase = scriptName.equalsIgnoreCase("E16.AEX");
	const bool losAngeles = scriptName.equalsIgnoreCase("L01.AEX") || warehouse ||
	                        scriptName.equalsIgnoreCase("L03.AEX") || scriptName.equalsIgnoreCase("L05.AEX") ||
	                        scriptName.equalsIgnoreCase("L06.AEX") || scriptName.equalsIgnoreCase("L07.AEX") ||
	                        scriptName.equalsIgnoreCase("L08.AEX") || scriptName.equalsIgnoreCase("L09.AEX") ||
	                        scriptName.equalsIgnoreCase("L10.AEX") || hotelWindow || scriptName.equalsIgnoreCase("L12.AEX") ||
	                        scriptName.equalsIgnoreCase("L14.AEX") || scriptName.equalsIgnoreCase("L15.AEX") ||
	                        scriptName.equalsIgnoreCase("L16.AEX") || scriptName.equalsIgnoreCase("L17.AEX") ||
	                        scriptName.equalsIgnoreCase("L18.AEX") || scriptName.equalsIgnoreCase("L20.AEX") ||
	                        scriptName.equalsIgnoreCase("L21.AEX") || scriptName.equalsIgnoreCase("L22.AEX");
	const bool baggage = scriptName.equalsIgnoreCase("T03.AEX");
	const bool train = scriptName.equalsIgnoreCase("T01.AEX") || scriptName.equalsIgnoreCase("T02.AEX") || scriptName.equalsIgnoreCase("T05.AEX") ||
	                   baggage || scriptName.hasPrefixIgnoreCase("T04");
	if (!baggage)
		_suitcaseDelay = 0;
	if (panorama && crypt) {
		_compassColumn = panorama->entryColumn;
		_compassHeading = panorama->entryHeading;
	}
	const bool towerAnnex = scriptName.equalsIgnoreCase("C41B.AEX");
	const bool towerMuseum = scriptName.equalsIgnoreCase("C41A.AEX") || towerAnnex;
	const bool thirdCity = scriptName.equalsIgnoreCase("C29A.AEX") || scriptName.equalsIgnoreCase("C30A.AEX") ||
	                       scriptName.equalsIgnoreCase("C30B.AEX") ||
	                       scriptName.equalsIgnoreCase("C31A.AEX") || scriptName.equalsIgnoreCase("C32A.AEX") ||
	                       scriptName.equalsIgnoreCase("C32B.AEX") || scriptName.equalsIgnoreCase("C34A.AEX") ||
	                       scriptName.equalsIgnoreCase("C39B.AEX") || scriptName.equalsIgnoreCase("C40.AEX");
	const bool tunnels = scriptName.equalsIgnoreCase("C35B.AEX");
	if (!tunnels && !crypt)
		_compass.free();
	const bool secretRooms = scriptName.equalsIgnoreCase("C37B.AEX") || scriptName.equalsIgnoreCase("C38B.AEX");
	const bool santini = scriptName.equalsIgnoreCase("C33A.AEX");
	const bool timedExterior = scriptName.equalsIgnoreCase("C26A.AEX") || scriptName.equalsIgnoreCase("C22B.AEX");
	if (!singlePass && (ownOffice || firstLocation || depot || library || club || ernie || encounter || school ||
	                   residence || office || apartment || c26b || c22c || museum || timedExterior || thirdCity || santini || tunnels || secretRooms ||
	                   firstDream || poolDream || towerMuseum || vault || chase || crypt || temple || runeChamber || airBase || train ||
	                   losAngeles)) {
		const auto *view = findView(sceneScript, panorama, media);
		if (view && ((ownOffice && (view->name.equalsIgnoreCase("C02N1") || view->name.equalsIgnoreCase("N2"))) ||
		             ((firstLocation || encounter || school || thirdCity) && view->name.equalsIgnoreCase("N1")) ||
		             (santini && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2") ||
		                          view->name.equalsIgnoreCase("N3"))) ||
		             ((residence || apartment) && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2"))) ||
		             (apartment && view->name.equalsIgnoreCase("N3")) ||
		             (c26b && view->name.equalsIgnoreCase("C26N1")) ||
		             (firstDream && view->name.equalsIgnoreCase("D02S1")) ||
		             (poolDream && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2"))) ||
		             ((museum || towerMuseum) && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2") ||
		                         view->name.equalsIgnoreCase("N3"))) ||
		             (towerAnnex && (view->name.equalsIgnoreCase("N4") || view->name.equalsIgnoreCase("N5"))) ||
		             (vault && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2"))) ||
		             chase || crypt || temple || runeChamber || airBase || train || losAngeles || tunnels || secretRooms ||
		             (c22c && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2") ||
		                       view->name.equalsIgnoreCase("C22N3"))) ||
		             (timedExterior && (view->name.equalsIgnoreCase("C26N0") || view->name.equalsIgnoreCase("C22N0"))) ||
		             (office && (view->name.equalsIgnoreCase("N2") || view->name.equalsIgnoreCase("N3") ||
		                         view->name.equalsIgnoreCase("N4"))) ||
		             (club && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("C07N2"))) ||
		             (ernie && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2") ||
		                        view->name.equalsIgnoreCase("N3"))) ||
		             (library && (view->name.equalsIgnoreCase("C09N1") || view->name.equalsIgnoreCase("N2"))) ||
		             (depot && (view->name.equalsIgnoreCase("N1") || view->name.equalsIgnoreCase("N2") ||
		                        view->name.equalsIgnoreCase("N3") || view->name.equalsIgnoreCase("N4") ||
		                        view->name.equalsIgnoreCase("N5"))))) {
			if (stillImage) {
				interaction.panorama.copyFrom(*image.getSurface());
			} else if ((c22c && view->name.equalsIgnoreCase("N2")) ||
			           (tunnels && view->name.equalsIgnoreCase("N9")) ||
			           (train && scriptName.hasPrefixIgnoreCase("T04")) ||
			           (runeChamber && (view->name.equalsIgnoreCase("N3") || view->name.equalsIgnoreCase("N5")))) {
				interaction.videoOverlay.create(decoder.getWidth(), decoder.getHeight(), Graphics::PixelFormat::createFormatCLUT8());
				interaction.videoOverlay.clear(255);
				if (runeChamber && !restoreRuneInserts(data, section, *view, _flags, interaction.videoOverlay))
					return false;
			}
			if (!enterOfficeView(data, section, sceneScript, *view, interaction, initDisplay))
				return false;
			interactiveView = view;
			for (uint index = 0; index < view->events.size(); ++index) {
				const auto bounds = sceneScript.getHotspotBounds(view->events[index]);
				if (bounds.isEmpty())
					continue;
				clickRegions.push_back({bounds, int(index), false, sceneScript.getHotspotCursor(view->events[index]),
				                        sceneScript.getHotspotLabel(view->events[index])});
				registerViewHotspot(sceneScript, *view, index, interaction, encounter);
			}
		}
	}
	if (bootMode == 9 && (!interactiveView || interaction.brightness != 75 || initDisplay))
		return false;
	if (bootMode == 19 && !interactiveView)
		return false;
	if (stillImage) {
		frame = interactiveView ? interaction.panorama.surfacePtr() : image.getSurface();
		if (initDisplay || train) {
			restorePalette();
			presentPanorama(*frame, offset, nullptr, verticalOffset, projectionProfile);
			frameCount = 1;
		}
	} else {
		decoder.start();
	}
	bool done = false;
	bool showRegions = false;
	uint32 priorTick = _system->getMillis();
	uint32 lastPanoramaFrame = priorTick;
	Graphics::ManagedSurface composited;
	HotspotCaption caption;

	while (!done && !shouldQuit()) {
		updateSceneMusic();
		if (interactiveView && _fireDelay && scriptName.equalsIgnoreCase("L20.AEX") &&
		    _system->getMillis() - _fireStarted >= _fireDelay) {
			decoder.pauseVideo(true);
			return finishHouseFire(data, section, sceneScript, scriptPath);
		}
		if (stillImage && frameCount == 0) {
			restorePalette();
			presentPanorama(*frame, offset, nullptr, verticalOffset, projectionProfile);
			frameCount = 1;
		}
		if ((bootMode == 9 || bootMode == 19) && frameCount)
			break;
		if (frameCount && interactiveView && interaction.pendingMenu >= 0) {
			const uint menu = interaction.pendingMenu;
			interaction.pendingMenu = -1;
			decoder.pauseVideo(true);
			if (!runViewCalls(data, section, sceneScript, *interactiveView, menu, interaction, {}, false, scriptPath, &next))
				return false;
			if (!next.script.empty())
				return true;
			decoder.pauseVideo(false);
			restorePalette();
			presentPanorama(*frame, offset, nullptr, verticalOffset, projectionProfile);
			mouse.resetPress(_eventMan->getMousePos());
			priorTick = _system->getMillis();
		}
		Common::Event event;
		const uint32 now = _system->getMillis();
		int pan = mouse.advance(now - priorTick);
		const int column = ((offset + kWidth / 2) % width + width) % width;
		if (!singlePass && frame && mouse.crossedSpinThreshold(column, pan, width, now)) {
			offset = _projection.normalizeOffset(offset + pan);
			decoder.pauseVideo(true);
			if (!playPanoramaSpinMovie(data))
				warning("Black Dahlia: could not play the panorama spin movie");
			decoder.pauseVideo(false);
			if (shouldQuit())
				break;
			restorePalette();
			presentPanorama(*frame, offset, showRegions ? &linkRegions : nullptr, verticalOffset, projectionProfile);
			mouse.resetPress(_eventMan->getMousePos());
			priorTick = _system->getMillis();
			debug(1, "Black Dahlia: restored the panorama and cursor after JPSPINEE");
			continue;
		}
		const auto panHorizontally = [&](int delta) {
			pan = _projection.normalizeOffset(offset + pan + delta) - offset;
		};
		const int priorVerticalOffset = verticalOffset;
		const auto panVertically = [&](int delta) {
			if (delta) {
				verticalOffset = CLIP(verticalOffset + delta, 0, maxVerticalOffset);
				_projection.prepare(width, height, verticalOffset, projectionProfile);
			}
		};
		priorTick = now;
		bool cursorDirty = false;
		bool openDetails = false;
		bool openMovies = false;
		bool openLinks = false;
		bool openNotebook = false;
		bool openInventory = false;
		int clickedLink = -1;
		bool goBack = false;
		bool redrawRegions = !_flashlightFrames.empty();
		if (baggage && interactiveView && _suitcaseDelay) {
			bool fired = false;
			if (!pollBaggageTimer(data, section, sceneScript, *interactiveView, interaction, now, fired))
				return false;
			if (interaction.storyEnded)
				return true;
			if (fired) {
				frame = interaction.panorama.surfacePtr();
				restorePalette();
				redrawRegions = true;
			}
		}
		if (interactiveView && interaction.watchWinch) {
			const auto pointer = _eventMan->getMousePos();
			const Common::Point source = _projection.viewport().contains(pointer) ?
				Common::Point(_projection.sourceX(pointer.x, offset + pan), _projection.sourceY(pointer.x, pointer.y)) :
				Common::Point();
			if (!pollWinchWatch(data, section, sceneScript, *interactiveView, interaction, source, now))
				return false;
		}
		if (interactiveView && !interaction.delayedEvents.empty()) {
			if (!runDelayedViewEvents(data, section, sceneScript, *interactiveView, interaction, now, redrawRegions))
				return false;
			if (redrawRegions) {
				restorePalette();
				priorTick = _system->getMillis();
			}
		}
		const auto pollPanoramaEvent = [&] {
			_saveAvailable = _playingStory && panorama && panorama->blockOffset && frame;
			if (_saveAvailable) {
				_savePanorama = *panorama;
				_savePanorama.horizontalOffset = _projection.normalizeOffset(offset + pan);
				_savePanorama.verticalOffset = verticalOffset;
				_savePanorama.brightness = interaction.brightness;
				_savePanorama.initDisplay = initDisplay;
			}
			const bool ready = _eventMan->pollEvent(event);
			_saveAvailable = false;
			return ready && !_loadedGame;
		};
		const auto updateCaption = [&](const Common::String &text) {
			if (caption.update(data, text)) {
				cursorDirty |= mouse.setLabel(caption.surface());
				if (caption.surface())
					debug(2, "Black Dahlia: scene %s/%s mouse label: %s", scriptName.c_str(),
					      projectionView->name.c_str(), text.c_str());
			}
		};
		const auto updatePointer = [&](const Common::Point &position) {
			const auto *hit = hotspotAt(clickRegions, position, _projection, offset + pan, false, &interaction.enabled);
			if (!hit)
				hit = hotspotAt(linkRegions, position, _projection, offset + pan, showRegions, nullptr);
			const auto *label = hit;
			// Some authored hotspots, such as the visited doors in E11, have
			// labels even when their action is unavailable in this runtime.
			if (!hit)
				label = hotspotAt(clickRegions, position, _projection, offset + pan, false, &interaction.enabled, true);
			const auto *cursor = hit ? hit : label;
			cursorDirty |= mouse.setHotspot(cursor ? (cursor->cursor <= 23 ? cursor->cursor : 9) : -1);
			updateCaption(label ? label->label : Common::String());
		};
		const auto returnToMenu = [&]() {
			if (_playingStory && panorama && panorama->blockOffset && frame) {
				Common::MemoryWriteStreamDynamic snapshot(DisposeAfterUse::YES);
				_saveAvailable = true;
				if (saveGameStream(&snapshot, false).getCode() == Common::kNoError) {
					_menuResume.resize(snapshot.size());
					memcpy(_menuResume.data(), snapshot.getData(), snapshot.size());
				}
				_saveAvailable = false;
			}
			done = true;
		};
		const auto openMap = [&]() {
			Common::String selected, mapEntry;
			const auto name = scriptPath.baseName();
			const auto current = name.substr(0, name.size() - 4);
			if (!stillImage)
				decoder.pauseVideo(true);
			if (showWorldMap(data, current, selected, nullptr, &mapEntry) && !selected.empty()) {
				Common::Array<Audio::SoundHandle> samples;
				if (runScriptChain(data, selected, mapEntry, current, section, _flags, _sceneFlags, next, samples)) {
					_mixer->stopHandle(interaction.sound);
					return true;
				}
			}
			if (!stillImage)
				decoder.pauseVideo(false);
			restorePalette();
			redrawRegions = true;
			priorTick = _system->getMillis();
			mouse.resetPress(_eventMan->getMousePos());
			return false;
		};
		while (pollPanoramaEvent()) {
			const bool toolbarAvailable = !singlePass && _playingStory && interactiveView && frame && !encounter;
			const bool keyPress = event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat;
			const bool openToolbar = toolbarAvailable &&
			    (event.type == Common::EVENT_RBUTTONUP ||
			     (keyPress && event.kbd.keycode == Common::KEYCODE_ESCAPE && !firstDream && !poolDream));
			ToolbarChoice toolbar = ToolbarChoice::kCancel;
			if (toolbarAvailable && keyPress && event.kbd.keycode != Common::KEYCODE_ESCAPE) {
				const auto key = Common::KeyboardHardwareInputSet::normalizeKeyState(event.kbd);
				for (uint i = 0; i < kToolbarActions; ++i) {
					const auto &binding = _toolbarKeys[i];
					if (binding.type == Common::kHardwareInputTypeKeyboard && key == binding.key) {
						toolbar = ToolbarChoice(i);
						break;
					}
				}
			}
			if (openToolbar || toolbar != ToolbarChoice::kCancel) {
				updateCaption({});
				if (!stillImage)
					decoder.pauseVideo(true);
				if (openToolbar)
					toolbar = runOriginalToolbar(data, _eventMan->getMousePos());
				switch (toolbar) {
				case ToolbarChoice::kOptions:
					showOriginalOptions(data);
					break;
				case ToolbarChoice::kInventory:
					openInventory = true;
					break;
				case ToolbarChoice::kMap:
					for (uint i = 0; i < interactiveView->events.size(); ++i) {
						if (interactiveView->events[i].kind != 9 || !interaction.enabled.getValOrDefault(i, true))
							continue;
						AgesFlags flags = _flags;
						AgesSceneFlags scenes = _sceneFlags;
						AgesEntryResult plan;
						if (sceneScript.executeViewEvent(*interactiveView, i, flags, scenes, plan) &&
						    plan.actions.size() == 3 && plan.actions[0].kind == AgesEntryAction::kOpenWorldMap) {
							if (openMap())
								return true;
							break;
						}
					}
					break;
				case ToolbarChoice::kNotebook:
					openNotebook = true;
					break;
				case ToolbarChoice::kRestore: {
					const int slot = runSaveMenu(data);
					if (slot >= 0)
						loadGameState(slot);
					break;
				}
				case ToolbarChoice::kSave: {
					auto description = _savePanorama.script.baseName();
					const int slot = runSaveMenu(data, &description);
					if (slot >= 0) {
						_saveAvailable = true;
						const auto saved = saveGameState(slot, description);
						if (saved.getCode() != Common::kNoError)
							warning("Black Dahlia: could not write save slot %d", slot);
						_saveAvailable = false;
					}
					break;
				}
				case ToolbarChoice::kExit:
					returnToMenu();
					break;
				case ToolbarChoice::kHelp:
					showOriginalHelp(data);
					break;
				case ToolbarChoice::kCancel:
					break;
				}
				if (!stillImage)
					decoder.pauseVideo(false);
				restorePalette();
				redrawRegions = true;
				priorTick = _system->getMillis();
				mouse.resetPress(_eventMan->getMousePos());
				break;
			}
			if (event.type == Common::EVENT_KEYDOWN) {
				if (interactiveView && (firstDream || poolDream) && keyPress && event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					if (!stillImage)
						decoder.pauseVideo(true);
					if (followDreamExit(data, scriptPath, section, sceneScript, *interactiveView, next)) {
						_mixer->stopHandle(interaction.sound);
						return true;
					}
					if (!stillImage)
						decoder.pauseVideo(false);
				}
				if (keyPress && (event.kbd.keycode == Common::KEYCODE_ESCAPE || event.kbd.keycode == Common::KEYCODE_BACKSPACE))
					returnToMenu();
				else if (event.kbd.keycode == Common::KEYCODE_LEFT)
					panHorizontally(-48);
				else if (event.kbd.keycode == Common::KEYCODE_RIGHT)
					panHorizontally(48);
				else if (event.kbd.keycode == Common::KEYCODE_UP)
					panVertically(-32);
				else if (event.kbd.keycode == Common::KEYCODE_DOWN)
					panVertically(32);
				else if (!_playingStory && keyPress && event.kbd.keycode == Common::KEYCODE_d)
					openDetails = true;
				else if (!_playingStory && keyPress && event.kbd.keycode == Common::KEYCODE_v)
					openMovies = true;
				else if (!_playingStory && !event.kbdRepeat && event.kbd.keycode == Common::KEYCODE_n)
					openLinks = true;
				else if (!event.kbdRepeat && event.kbd.keycode == Common::KEYCODE_j)
					openNotebook = true;
				else if (interactiveView && !toolbarAvailable && !event.kbdRepeat && event.kbd.keycode == Common::KEYCODE_i)
					openInventory = true;
				else if (!_playingStory && keyPress && event.kbd.keycode == Common::KEYCODE_b)
					goBack = true;
				else if (!_playingStory && !singlePass && keyPress && event.kbd.keycode == Common::KEYCODE_h) {
					showRegions = !showRegions;
					redrawRegions = true;
				}
			} else if (!singlePass) {
				if (!_playingStory && event.type == Common::EVENT_RBUTTONUP)
					openDetails = true;
				bool clicked = false;
				if (frame && event.type == Common::EVENT_LBUTTONDOWN)
					updatePointer(event.mouse);
				const Common::Point drag = mouse.handleEvent(event, cursorDirty, clicked);
				if (drag.x)
					panHorizontally(drag.x);
				panVertically(drag.y);
				if (clicked && clickedLink < 0 && frame) {
					updateCaption({});
					if (interactiveView) {
						const int index = hotspotDestination(clickRegions, event.mouse, _projection, offset + pan, false,
						                                     &interaction.enabled);
						if (encounter && panorama && index >= 0) {
							AgesFlags flags = _flags;
							AgesSceneFlags scenes = _sceneFlags;
							AgesEntryResult transition;
							EncounterAudio sound{_mixer, {}, {}};
							decoder.pauseVideo(true);
							_mixer->stopHandle(interaction.sound);
							return sceneScript.executeViewEvent(*interactiveView, index, flags, scenes, transition) &&
							       moveEncounter(data, *panorama, sceneScript, Common::move(transition), flags, scenes, next, sound, frame);
						}
						AgesFlags mapFlags = _flags;
						AgesSceneFlags mapScenes = _sceneFlags;
						AgesEntryResult mapPlan;
						if (index >= 0 && sceneScript.executeViewEvent(*interactiveView, index, mapFlags, mapScenes, mapPlan) &&
						    mapPlan.actions.size() == 3 && mapPlan.actions[0].kind == AgesEntryAction::kOpenWorldMap) {
							if (openMap())
								return true;
							continue;
						}
						AgesCall call;
						if (index >= 0 && sceneScript.executeViewEvent(*interactiveView, index, mapFlags, mapScenes, mapPlan, &call) &&
						    ((call.kind == AgesCall::kMenu && supportsMenuPrefix(mapPlan)) || isPanoramaDocumentCall(sceneScript, call) ||
						     isPanoramaPuzzleCall(call) ||
						     supportsScriptTransfer(mapPlan) || supportsMovieTransfer(mapPlan) || supportsGameEnd(mapPlan) ||
						     supportsPanoramaInsert(mapPlan) || isTunnelLever(*interactiveView, mapPlan) ||
						     isTunnelFanSwitch(*interactiveView, mapPlan) ||
						     isGrateCinematic(*interactiveView, mapPlan) || startsBaggageTimer(*interactiveView, mapPlan))) {
							if (!stillImage)
								decoder.pauseVideo(true);
							interaction.currentFrame = frame;
							interaction.horizontalOffset = _projection.normalizeOffset(offset + pan);
							interaction.verticalOffset = verticalOffset;
							const bool handled = runViewCalls(data, section, sceneScript, *interactiveView, index, interaction,
							                                  {}, false, scriptPath, &next);
							interaction.currentFrame = nullptr;
							if (handled && (!next.script.empty() || interaction.storyEnded)) {
								_mixer->stopHandle(interaction.sound);
								return true;
							}
							if (handled && interaction.mapRequested) {
								interaction.mapRequested = false;
								if (openMap())
									return true;
							}
							if (!handled && !shouldQuit())
								warning("Black Dahlia: could not complete interaction %d in %s", index, scriptPath.toString().c_str());
							if (!stillImage)
								decoder.pauseVideo(false);
							else
								frame = interaction.panorama.surfacePtr();
							restorePalette();
							redrawRegions = true;
							priorTick = _system->getMillis();
							mouse.resetPress(_eventMan->getMousePos());
							continue;
						}
						if (index >= 0 && !stillImage)
							decoder.pauseVideo(true);
						const bool handled = index >= 0 &&
						                     applyViewEvent(data, section, sceneScript, *interactiveView, index, interaction);
						if (index >= 0 && !stillImage)
							decoder.pauseVideo(false);
						if (handled) {
							if (stillImage)
								frame = interaction.panorama.surfacePtr();
							restorePalette();
							redrawRegions = true;
							linkLabels.clear();
							linkRegions.clear();
							links = linkedPanoramas(data, sceneScript, panorama, scriptPath, media, linkLabels, linkRegions,
							                        &_flags, &_sceneFlags);
							priorTick = _system->getMillis();
							mouse.resetPress(_eventMan->getMousePos());
							continue;
						}
						if (index >= 0 && !shouldQuit()) {
							restorePalette();
							redrawRegions = true;
						}
					}
					clickedLink = hotspotDestination(linkRegions, event.mouse, _projection, offset + pan, showRegions);
					openLinks |= clickedLink >= 0;
				}
			}
		}
		if (_loadedGame) {
			if (consumeLoadedGame(data, next)) {
				history.clear();
				_mixer->stopHandle(interaction.sound);
				return true;
			}
			warning("Black Dahlia: could not restore the selected save");
			restorePalette();
			redrawRegions = true;
		}
		if (done || (singlePass && (stillImage || decoder.endOfVideo())))
			break;
		if (goBack && !history.empty() && !shouldQuit()) {
			_mixer->stopHandle(interaction.sound);
			next = Common::move(history.back());
			history.pop_back();
			return true;
		}
		if (!singlePass && frame && (openInventory || openNotebook || openLinks ||
		                             (openDetails && !details.empty()) || (openMovies && !movies.empty()))) {
			updateCaption({});
			if (!stillImage)
				decoder.pauseVideo(true);
			if (openInventory) {
				if (showInventory(data, section, sceneScript, *interactiveView, interaction, scriptPath, next)) {
					if (!next.script.empty() || interaction.storyEnded) {
						_mixer->stopHandle(interaction.sound);
						return true;
					}
					// The listening apparatus changes state within this view. The original
					// N3 INIT resets the dish and glasses only on entry.
					if (!c22c || !interactiveView->name.equalsIgnoreCase("C22N3")) {
						interaction.enabled.clear();
						if (!enterOfficeView(data, section, sceneScript, *interactiveView, interaction, initDisplay))
							return false;
					}
					for (const auto &region : clickRegions) {
						const uint index = region.destination;
						registerViewHotspot(sceneScript, *interactiveView, index, interaction);
					}
				}
			} else if (openNotebook) {
				showNotebook(data);
			} else if (openLinks) {
				if (links.empty()) {
					GUI::MessageDialog notice("Nessuna vista collegata disponibile.");
					notice.runModal();
				} else {
					const int selected = clickedLink >= 0 ? clickedLink : chooseSceneResource("Viste collegate", linkLabels);
					if (selected >= 0 && !shouldQuit()) {
						const auto &link = links[selected];
						const bool scriptedWalk = interactiveView && link.view.script.equalsIgnoreCase(scriptPath);
						const bool moved = scriptedWalk ? walkScriptView(data, section, sceneScript, *interactiveView, link, interaction, next, frame)
						                              : playTransitionMovies(data, link.movies);
						if (moved) {
							_mixer->stopHandle(interaction.sound);
							const AgesBlock *view = findView(sceneScript, panorama, media);
							const uint16 blockOffset = view ? view->offset : 0;
							history.push_back({scriptPath, media, blockOffset, offset, interaction.brightness, initDisplay, verticalOffset});
							if (!scriptedWalk)
								next = link.view;
							return true;
						}
						if (!shouldQuit()) {
							warning("Black Dahlia: could not play transition from %s to %s",
							        scriptPath.toString().c_str(), link.view.script.toString().c_str());
							if (!_playingStory) {
								GUI::MessageDialog error("Impossibile riprodurre la transizione.");
								error.runModal();
							}
						}
					}
				}
			} else if (openMovies && !movies.empty()) {
				const int selected = chooseSceneFile("Filmati della scena", movies);
				if (selected >= 0 && !shouldQuit() && !playSceneMovie(data, movies[selected])) {
					GUI::MessageDialog error("Impossibile riprodurre il filmato selezionato.");
					error.runModal();
				}
			} else {
				showSceneDetails(data, details);
			}
			if (!stillImage)
				decoder.pauseVideo(false);
			priorTick = _system->getMillis();
			if (shouldQuit())
				break;
			mouse.resetPress(_eventMan->getMousePos());
			if (stillImage)
				restorePalette();
			else
				applyPalette(decoder.getPalette(), 256);
			_system->fillScreen(0);
			presentPanorama(*frame, offset, showRegions ? &linkRegions : nullptr, verticalOffset, projectionProfile);
		}
		// Animated panoramas advance every 100 ms in the Windows view update.
		const uint32 frameTime = _system->getMillis();
		const bool frameDue = !stillImage && (!frameCount || frameTime - lastPanoramaFrame >= 100);
		if (frameDue && loop && decoder.endOfVideo()) {
			++loops;
			if (verifyLoop && loops == 2)
				break;
			if (!decoder.rewind())
				return false;
			// A ring frame already presented frame zero at the end of the last cycle.
			if (hasRingFrame && !decoder.decodeNextFrame())
				return false;
		}
		const bool nextFrame = frameDue && !decoder.endOfVideo();
		if (nextFrame) {
			if (const Graphics::Surface *decoded = decoder.decodeNextFrame()) {
				frame = decoded;
				++frameCount;
				lastPanoramaFrame = frameTime;
			}
		}
		if (!singlePass && frame) {
			updatePointer(_eventMan->getMousePos());
			cursorDirty |= mouse.animate(now);
		}
		if (interaction.soundProfile && !interaction.loopName.empty()) {
			// The native volume table uses six knots in sixteenths of the ring.
			static const int sectors[][6] = {{1, 3, 5, 12, 14, 16}, {1, 2, 3, 6, 15, 16}};
			static const int gains[][6] = {{100, 75, 45, 45, 75, 100}, {100, 1, 1, 1, 1, 100}};
			const uint profile = interaction.soundProfile - 1;
			const int center = ((offset + pan + kWidth / 2 - interaction.loopColumn) % width + width) % width;
			const int sector = center * 16;
			uint knot = 0;
			while (knot < 4 && sector > sectors[profile][knot + 1] * width)
				++knot;
			const int span = (sectors[profile][knot + 1] - sectors[profile][knot]) * width;
			const int position = MAX(0, sector - sectors[profile][knot] * width);
			const int gain = gains[profile][knot] + (gains[profile][knot + 1] - gains[profile][knot]) * position / span;
			_mixer->setChannelVolume(interaction.sound, gain * interaction.loopVolume * Audio::Mixer::kMaxChannelVolume / 10000);
		}
		if (frame && (nextFrame || pan || verticalOffset != priorVerticalOffset || redrawRegions)) {
			_projection.prepare(width, height, verticalOffset, projectionProfile);
			offset = _projection.normalizeOffset(offset + pan);
			if (!stillImage && decoder.hasDirtyPalette())
				applyPalette(decoder.getPalette(), 256);
			const Graphics::Surface *visible = frame;
			if (!interaction.videoOverlay.empty()) {
				composited.copyFrom(*frame);
				composited.transBlitFrom(interaction.videoOverlay, Common::Point(), 255);
				visible = composited.surfacePtr();
			}
			presentPanorama(*visible, offset, showRegions ? &linkRegions : nullptr, verticalOffset, projectionProfile);
		} else if (cursorDirty) {
			_system->updateScreen();
		}
		_system->delayMillis(5);
	}
	_mixer->stopHandle(interaction.sound);
	if (verifyLoop) {
		debug(1, "Black Dahlia: projected %u frames in %u Smacker cycles", frameCount, loops);
		return loops == 2 && frameCount == 2 * decoder.getFrameCount() - (hasRingFrame ? 1 : 0);
	}
	debug(1, "Black Dahlia: scene preview displayed %u frames", frameCount);
	return frameCount != 0 || done || shouldQuit();
}

bool BlackDahliaEngine::verifyIavfFiles(Common::FSDirectory &data) {
	Common::ArchiveMemberList members;
	data.listMembers(members);
	Common::Path shortest;
	uint32 duration = 0;
	uint files = 0;
	uint segments = 0;
	for (const auto &member : members) {
		const Common::Path path = member->getPathInArchive();
		if (!path.baseName().hasSuffixIgnoreCase(".tsh"))
			continue;
		Common::File file;
		IavfMovie movie;
		if (!file.open(path, data) || !movie.load(file)) {
			warning("Black Dahlia: unsupported IAVF file %s", path.toString().c_str());
			return false;
		}
		for (const auto &segment : movie.segments) {
			Video::SmackerDecoder decoder;
			Common::SeekableReadStream *stream = segment.openSmacker(file);
			if (!stream || !decoder.loadStream(stream) || !decoder.decodeNextFrame()) {
				warning("Black Dahlia: cannot decode segment of %s", path.toString().c_str());
				return false;
			}
			++segments;
		}
		const uint32 millis = movie.toMilliseconds(movie.audio.size());
		if (shortest.empty() || millis < duration) {
			shortest = path;
			duration = millis;
		}
		++files;
	}
	debug(1, "Black Dahlia: verified %u IAVF files and %u segments", files, segments);
	return !shortest.empty() && playSceneMovie(data, shortest);
}

bool BlackDahliaEngine::playPanoramaSpinMovie(Common::FSDirectory &data) {
	const Common::Path movie("BDAHLIA/INTERFAC/JPSPINEE.TSH");
	debug(1, "Black Dahlia: starting panorama spin movie JPSPINEE");
	// The button used to spin is still down when the movie starts.
	return playIavf(data, movie, nullptr, {}, 1, nullptr, false);
}

bool BlackDahliaEngine::playIavf(Common::FSDirectory &data, const Common::Path &path, Common::Point *lastOrigin,
                                const Common::String &subtitle, uint subtitleFrame,
                                const InventoryMovieFrame *inventoryFrame, bool skipOnMouseRelease) {
	Common::File file;
	if (!file.open(path, data))
		return false;

	IavfMovie movie;
	if (!movie.load(file))
		return false;
	MovieSubtitles captions(data, subtitle, subtitleFrame);
	uint frameCount = 0;
	if (captions.active())
		for (const auto &segment : movie.segments)
			frameCount += segment.frames.size();
	uint displayed = 0;

	const bool cursorWasVisible = CursorMan.isVisible();
	CursorMan.showMouse(false);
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
			CursorMan.showMouse(cursorWasVisible);
			return false;
		}

		if (!inventoryFrame)
			_system->fillScreen(0);
		const Graphics::Surface *lastFrame = nullptr;
		for (const auto &packet : segment.frames) {
			const uint32 due = movie.toMilliseconds(packet.audioPosition);
			do {
				skip = interrupted(skipOnMouseRelease);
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
				CursorMan.showMouse(cursorWasVisible);
				return false;
			}
			lastFrame = frame;
			if (inventoryFrame)
				inventoryFrame->draw(*frame, decoder.getPalette());
			else
				present(decoder, *frame, !captions.active());
			if (captions.active()) {
				captions.draw(*_system, decoder.getPalette(), ++displayed, frameCount);
				_system->updateScreen();
			}
			if (lastOrigin)
				*lastOrigin = Common::Point(MAX(0, (kWidth - frame->w) / 2), MAX(0, (kHeight - frame->h) / 2));
		}
		if (lastOrigin && captions.active() && lastFrame && (skip || &segment == &movie.segments.back())) {
			_system->fillScreen(0);
			present(decoder, *lastFrame);
		}
	}

	while (!skip && _mixer->isSoundHandleActive(handle)) {
		skip = interrupted(skipOnMouseRelease);
		_system->delayMillis(5);
	}
	_mixer->stopHandle(handle);
	CursorMan.showMouse(cursorWasVisible);
	debug(1, "Black Dahlia: IAVF %s %s (%u segments)",
	      path.toString().c_str(), skip ? "skipped" : "completed", movie.segments.size());
	return true;
}

MainMenuChoice BlackDahliaEngine::runMainMenu(Common::FSDirectory &data, const Common::Point *testClick) {
	const Common::Path path("BDAHLIA/INTERFAC/MAINMENU");
	const Common::Point origin(20, 15);
	// Positions from the Italian PE table at 0x496378, relative to MAINMENU.SMK.
	const Common::Point positions[] = {{337, 201}, {288, 239}, {279, 277}, {429, 315}, {335, 353}, {508, 391}};
	Graphics::ManagedSurface buttons[ARRAYSIZE(positions)];
	for (uint i = 0; i < ARRAYSIZE(buttons); ++i) {
		Common::File file;
		if (!file.open(path.appendComponent(Common::String::format("MENU%u.BBM", i)), data) ||
		    !loadPaddedPbm(file, buttons[i], nullptr, 254))
			return MainMenuChoice::kExit;
	}
	Video::SmackerDecoder decoder;
	if (!openSmacker(data, path.appendComponent("MAINMENU.SMK"), decoder) ||
	    decoder.getWidth() + origin.x > kWidth || decoder.getHeight() + origin.y > kHeight)
		return MainMenuChoice::kExit;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return MainMenuChoice::kExit;
	const auto hit = [&](const Common::Point &pos) -> int {
		for (uint i = 0; i < ARRAYSIZE(buttons); ++i) {
			const auto &button = buttons[i];
			if (Common::Rect(button.w, button.h).contains(pos - origin - positions[i]))
				return i;
		}
		return -1;
	};
	Graphics::ManagedSurface image;
	int selected = -1;
	int pressed = -1;
	_system->fillScreen(0);
	decoder.start();
	const Graphics::Surface *frame = decoder.decodeNextFrame();
	if (!frame)
		return MainMenuChoice::kExit;
	debug(1, "Black Dahlia: opened the original MAINMENU.SMK and its six hotspots");
	if (testClick) {
		Common::Event event;
		event.mouse = *testClick;
		event.type = Common::EVENT_MOUSEMOVE;
		_eventMan->pushEvent(event);
		event.type = Common::EVENT_LBUTTONDOWN;
		_eventMan->pushEvent(event);
		event.type = Common::EVENT_LBUTTONUP;
		_eventMan->pushEvent(event);
	}
	bool dirty = true;
	while (!shouldQuit()) {
		if (dirty) {
			image.copyFrom(*frame);
			if (selected >= 0)
				image.transBlitFrom(buttons[selected], positions[selected], 254);
			_system->getPaletteManager()->setPalette(decoder.getPalette(), 0, 256);
			_system->copyRectToScreen(image.getPixels(), image.pitch, origin.x, origin.y, image.w, image.h);
			dirty = false;
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		Common::Event event;
		while (_eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_MOUSEMOVE) {
				const int hover = hit(event.mouse);
				if (hover != selected) {
					selected = hover;
					if (selected >= 0)
						mouse.select(9);
					else
						mouse.showDefault();
					dirty = true;
				}
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				pressed = hit(event.mouse);
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (pressed >= 0 && hit(event.mouse) == pressed)
					return MainMenuChoice(pressed);
				pressed = -1;
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				pressed = -1;
			} else if (event.type == Common::EVENT_KEYDOWN) {
				const auto key = event.kbd.keycode;
				if (key == Common::KEYCODE_ESCAPE)
					return MainMenuChoice::kExit;
				if ((key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) && selected >= 0)
					return MainMenuChoice(selected);
				if (key == Common::KEYCODE_UP || key == Common::KEYCODE_DOWN) {
					const int count = ARRAYSIZE(buttons);
					selected = selected < 0 ? (key == Common::KEYCODE_UP ? count - 1 : 0) :
					           (selected + (key == Common::KEYCODE_UP ? -1 : 1) + count) % count;
					dirty = true;
				}
			}
		}
		if (testClick)
			return MainMenuChoice::kExit;
		if (decoder.endOfVideo()) {
			if (!decoder.rewind())
				return MainMenuChoice::kExit;
			decoder.start();
		}
		if (decoder.needsUpdate()) {
			if (const auto *next = decoder.decodeNextFrame()) {
				frame = next;
				dirty = true;
			}
		}
		_system->delayMillis(10);
	}
	return MainMenuChoice::kExit;
}

int BlackDahliaEngine::runSaveMenu(Common::FSDirectory &data, Common::String *description) {
	const bool saving = description != nullptr;
	const Common::Path path("BDAHLIA/INTERFAC/SAVE");
	Image::PCXDecoder background;
	if (!loadSceneImage(data, path.appendComponent("SAVE.PCX"), background) ||
	    background.getSurface()->w != kWidth || background.getSurface()->h != kHeight)
		return -1;
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return -1;
	Graphics::ManagedSurface caller;
	byte callerColors[256 * 3];
	if (saving) {
		auto *screen = _system->lockScreen();
		if (!screen)
			return -1;
		caller.copyFrom(*screen);
		_system->unlockScreen();
		if (caller.format.bytesPerPixel != 1)
			return -1;
		_system->getPaletteManager()->grabPalette(callerColors, 0, 256);
	}
	auto saves = getMetaEngine()->listSaves(_targetName.c_str());
	if (saving) {
		for (int slot = 0; slot <= getMetaEngine()->getMaximumSaveSlot(); ++slot) {
			if (slot == getAutosaveSlot() ||
			    Common::find_if(saves.begin(), saves.end(), [slot](const SaveStateDescriptor &save) {
				    return save.getSaveSlot() == slot;
			    }) != saves.end())
				continue;
			saves.push_back(SaveStateDescriptor(getMetaEngine(), slot, Common::String()));
			break;
		}
	}
	const auto &palette = background.getPalette();
	Graphics::ManagedSurface saveArt[4];
	for (uint i = 0; i < (saving ? 3u : ARRAYSIZE(saveArt)); ++i) {
		Common::File file;
		byte colors[256 * 3];
		if (!file.open(path.appendComponent(Common::String::format("SAVE%u.BBM", i)), data) ||
		    !loadPaddedPbm(file, saveArt[i], colors))
			return -1;
		remapInterfaceBitmap(saveArt[i], colors, palette, i == 2 ? -1 : 255);
	}
	InterfaceFont font;
	if (!font.load(data, Common::Path("BDAHLIA/INTERFAC/CASUAL.FNT")))
		return -1;
	const byte ink = palette.findBestColor(245, 238, 210);
	const byte paperInk = palette.findBestColor(50, 37, 27);
	Common::String pageLabel;
	if (!readGameText(data, 67, pageLabel))
		return -1;
	const auto pageNumber = pageLabel.find("%d");
	if (pageNumber == Common::String::npos)
		return -1;
	Common::String restoreTitle, restoreOptions[2];
	if (!saving && (!readGameText(data, 74, restoreTitle) || !readGameText(data, 60, restoreOptions[0]) ||
	                !readGameText(data, 61, restoreOptions[1])))
		return -1;
	const uint pageSize = 9;
	const uint lastPage = saves.empty() ? 0 : (saves.size() - 1) / pageSize;
	uint page = saving ? lastPage : 0;
	// The original book turns the localized page label a quarter turn inside this strip.
	const Common::Rect pageMarker(84, 95, 107, 164);
	Graphics::ManagedSurface pageLabelMask(pageMarker.height(), font.getFontHeight(),
	                                      Graphics::PixelFormat::createFormatCLUT8());
	const auto card = [](uint index) {
		static const int columns[] = {138, 298, 456};
		static const int rows[] = {11, 169, 325};
		const int x = columns[index % 3];
		const int y = rows[index / 3];
		return Common::Rect(x, y, x + 136, y + 141);
	};
	Graphics::ManagedSurface pageFrame, frame, pendingPhoto;
	if (saving) {
		pendingPhoto.create(120, 75, Graphics::PixelFormat::createFormatCLUT8());
		byte translation[256];
		for (uint i = 0; i < ARRAYSIZE(translation); ++i)
			translation[i] = palette.findBestColor(callerColors[i * 3], callerColors[i * 3 + 1], callerColors[i * 3 + 2]);
		for (int y = 0; y < pendingPhoto.h; ++y) {
			auto *row = static_cast<byte *>(pendingPhoto.getBasePtr(0, y));
			for (int x = 0; x < pendingPhoto.w; ++x)
				row[x] = translation[caller.getPixel(x * caller.w / pendingPhoto.w, y * caller.h / pendingPhoto.h)];
		}
	}
	const auto caption = [](const Common::Rect &box) {
		return Common::Rect(box.left, box.top + 105, box.left + 150, box.top + 141);
	};
	const auto preparePage = [&]() {
		pageFrame.copyFrom(*background.getSurface());
		if (page)
			pageFrame.blitFrom(saveArt[2], Common::Point(4, 0));
		Common::String label = pageLabel;
		label.replace(pageNumber, 2, Common::String::format("%u", page + 1));
		pageLabelMask.clear(0);
		font.drawString(pageLabelMask.surfacePtr(), label, 0, 0, pageLabelMask.w, 1, Graphics::kTextAlignCenter);
		const int labelLeft = pageMarker.left + (pageMarker.width() - pageLabelMask.h) / 2;
		for (int y = 0; y < pageLabelMask.h; ++y) {
			for (int x = 0; x < pageLabelMask.w; ++x) {
				if (pageLabelMask.getPixel(x, y))
					pageFrame.setPixel(labelLeft + y, pageMarker.bottom - 1 - x, 0xaf);
			}
		}
		for (uint i = 0; i < pageSize && page * pageSize + i < saves.size(); ++i) {
			const auto box = card(i);
			const auto &save = saves[page * pageSize + i];
			const auto info = getMetaEngine()->querySaveMetaInfos(_targetName.c_str(), save.getSaveSlot());
			const auto *thumbnail = info.getThumbnail();
			if (thumbnail && thumbnail->w && thumbnail->h && thumbnail->format.bytesPerPixel > 1) {
				pageFrame.transBlitFrom(saveArt[0], Common::Point(box.left, box.top), 255);
				for (int y = 0; y < 75; ++y) {
					auto *row = static_cast<byte *>(pageFrame.getBasePtr(box.left + 8, box.top + 7 + y));
					for (int x = 0; x < 120; ++x) {
						byte r, g, b;
						const uint32 pixel = thumbnail->getPixel(x * thumbnail->w / 120, y * thumbnail->h / 75);
						thumbnail->format.colorToRGB(pixel, r, g, b);
						row[x] = palette.findBestColor(r, g, b);
					}
				}
			}
			const auto text = caption(box);
			font.drawString(pageFrame.surfacePtr(), Common::U32String(save.getDescription(), Common::kUtf8),
			                text.left + 4, text.top + 2, box.width() - 8, ink, Graphics::kTextAlignCenter);
		}
	};
	const uint nameLimit = 60;
	int editing = -1;
	int restoring = -1;
	int restoreChoice = -1;
	int restorePress = -1;
	uint caret = 0;
	Common::U32String label;
	// BD_WIN.EXE draws SAVE3 at (264,134), with the caption and prompt inset 10 pixels.
	const Common::Point restoreOrigin(264, 134);
	const Common::Rect restoreCaption(274, 144, 454, 194);
	const Common::Rect restorePrompt(274, 209, 454, 281);
	const int restoreRowHeight = font.getFontHeight() + 4;
	const auto restoreRow = [&](int index) {
		const int y = restorePrompt.top + (1 + index) * restoreRowHeight;
		return Common::Rect(restorePrompt.left, y, restorePrompt.right, y + restoreRowHeight);
	};
	const auto draw = [&]() {
		frame.copyFrom(pageFrame);
		if (editing >= 0) {
			const auto box = card(editing);
			const auto text = caption(box);
			frame.transBlitFrom(saveArt[1], Common::Point(box.left, box.top), 255);
			frame.blitFrom(pendingPhoto, Common::Point(box.left + 8, box.top + 7));
			frame.blitFrom(*background.getSurface(), text, Common::Point(text.left, text.top));
			uint start = 0;
			const int pen = text.left + 4;
			const int width = text.width() - 10;
			while (start < caret && font.getStringWidth(label.substr(start, caret - start)) >= width)
				++start;
			font.drawString(frame.surfacePtr(), label.substr(start), pen, text.top + 2, width, ink);
			const int cursor = pen + font.getStringWidth(label.substr(start, caret - start));
			frame.vLine(cursor, text.top + 2, text.top + font.getFontHeight() + 1, ink);
		}
		if (restoring >= 0) {
			const auto &save = saves[page * pageSize + restoring];
			frame.transBlitFrom(saveArt[3], restoreOrigin, 255);
			font.drawString(frame.surfacePtr(), Common::U32String(save.getDescription(), Common::kUtf8),
			                restoreCaption.left, restoreCaption.top + 2, restoreCaption.width(), paperInk);
			font.drawString(frame.surfacePtr(), restoreTitle, restorePrompt.left, restorePrompt.top,
			                restorePrompt.width(), paperInk);
			for (int index = 0; index < 2; ++index) {
				const auto row = restoreRow(index);
				font.drawString(frame.surfacePtr(), restoreOptions[index], row.left, row.top + 2, row.width(),
				                index == restoreChoice ? 254 : paperInk);
			}
		}
		_system->getPaletteManager()->setPalette(palette);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	preparePage();
	draw();
	debug(1, "Black Dahlia: opened the original SAVE.PCX %s screen", saving ? "save" : "restore");
	int pressed = -1;
	int pagePress = 0;
	const auto pageDirection = [&](const Common::Point &pos) {
		// The original book assigns its left and right margins to commands 0x10e and 0x10f.
		if (pos.x < 120 && page > 0)
			return -1;
		if (pos.x >= 590 && page < lastPage)
			return 1;
		return 0;
	};
	const auto turnPage = [&](int direction) {
		const uint next = CLIP<int>(int(page) + direction, 0, lastPage);
		if (next == page)
			return;
		page = next;
		pressed = -1;
		pagePress = 0;
		preparePage();
		draw();
		debug(1, "Black Dahlia: turned the original save book to page %u", page + 1);
	};
	const auto hit = [&](const Common::Point &pos) {
		for (uint i = 0; i < pageSize && page * pageSize + i < saves.size(); ++i) {
			const auto &save = saves[page * pageSize + i];
			if (card(i).contains(pos) && (!saving || (!save.getWriteProtectedFlag() && save.getSaveSlot() != getAutosaveSlot())))
				return int(i);
		}
		return -1;
	};
	int result = -1;
	bool closed = false;
	const auto pickRestore = [&](const Common::Point &pos) {
		for (int index = 0; index < 2; ++index) {
			if (restoreRow(index).contains(pos))
				return index;
		}
		return -1;
	};
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (restoring >= 0) {
				int answer = -1;
				if (event.type == Common::EVENT_KEYDOWN) {
					const auto key = event.kbd.keycode;
					if (key == Common::KEYCODE_ESCAPE)
						answer = 1;
					else if (key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER)
						answer = restoreChoice;
					else if (key == Common::KEYCODE_UP || key == Common::KEYCODE_DOWN) {
						restoreChoice = restoreChoice < 0 ? 0 : 1 - restoreChoice;
						draw();
					}
				} else if (event.type == Common::EVENT_RBUTTONUP) {
					answer = 1;
				} else if (event.type == Common::EVENT_MOUSEMOVE) {
					const int index = pickRestore(event.mouse);
					if (restoreChoice != index) {
						restoreChoice = index;
						draw();
					}
					if (index >= 0)
						mouse.select(9);
					else
						mouse.showDefault();
				} else if (event.type == Common::EVENT_LBUTTONDOWN) {
					restorePress = pickRestore(event.mouse);
				} else if (event.type == Common::EVENT_LBUTTONUP) {
					if (pickRestore(event.mouse) == restorePress)
						answer = restorePress;
					restorePress = -1;
				} else if (event.type == Common::EVENT_FOCUS_LOST) {
					restorePress = -1;
				}
				if (answer == 0) {
					result = saves[page * pageSize + restoring].getSaveSlot();
					closed = true;
				} else if (answer == 1) {
					restoring = restoreChoice = restorePress = -1;
					mouse.showDefault();
					draw();
					debug(1, "Black Dahlia: cancelled the original SAVE3.BBM restore prompt");
				}
				continue;
			}
			if (editing >= 0) {
				if (event.type == Common::EVENT_RBUTTONUP ||
				    (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)) {
					editing = -1;
					draw();
				} else if (event.type == Common::EVENT_KEYDOWN) {
					const auto key = event.kbd.keycode;
					if (key == Common::KEYCODE_RETURN || key == Common::KEYCODE_KP_ENTER) {
						if (!label.empty())
							*description = label.encode(Common::kUtf8);
						result = saves[page * pageSize + editing].getSaveSlot();
						closed = true;
					} else if (key == Common::KEYCODE_LEFT && caret) {
						--caret;
					} else if (key == Common::KEYCODE_RIGHT && caret < label.size()) {
						++caret;
					} else if (key == Common::KEYCODE_HOME) {
						caret = 0;
					} else if (key == Common::KEYCODE_END) {
						caret = label.size();
					} else if (key == Common::KEYCODE_BACKSPACE && caret) {
						label.deleteChar(--caret);
					} else if (key == Common::KEYCODE_DELETE && caret < label.size()) {
						label.deleteChar(caret);
					} else if (key < 256 && event.kbd.ascii >= 32 && event.kbd.ascii != 127 && label.size() < nameLimit &&
					           !(event.kbd.flags & (Common::KBD_CTRL | Common::KBD_ALT | Common::KBD_META))) {
						label.insertChar(event.kbd.ascii, caret++);
					}
					if (!closed)
						draw();
				}
				continue;
			}
			if (event.type == Common::EVENT_RBUTTONUP ||
			    (event.type == Common::EVENT_KEYDOWN && event.kbd.keycode == Common::KEYCODE_ESCAPE)) {
				closed = true;
			} else if (event.type == Common::EVENT_MOUSEMOVE) {
				if (hit(event.mouse) >= 0 || pageDirection(event.mouse))
					mouse.select(9);
				else
					mouse.showDefault();
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				pressed = hit(event.mouse);
				pagePress = pressed < 0 ? pageDirection(event.mouse) : 0;
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				pressed = -1;
				pagePress = 0;
			} else if (event.type == Common::EVENT_LBUTTONUP && pressed >= 0) {
				if (hit(event.mouse) == pressed) {
					const auto &save = saves[page * pageSize + pressed];
					if (saving) {
						editing = pressed;
						label = Common::U32String(save.getDescription(), Common::kUtf8).substr(0, nameLimit);
						caret = label.size();
						mouse.showDefault();
						draw();
						debug(1, "Black Dahlia: editing original save caption for slot %d", save.getSaveSlot());
					} else {
						restoring = pressed;
						mouse.showDefault();
						draw();
						debug(1, "Black Dahlia: opened the original SAVE3.BBM restore prompt for slot %d", save.getSaveSlot());
					}
				}
				pressed = -1;
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (pagePress && pagePress == pageDirection(event.mouse))
					turnPage(pagePress);
				pagePress = 0;
			} else if (event.type == Common::EVENT_WHEELUP || event.type == Common::EVENT_WHEELDOWN) {
				turnPage(event.type == Common::EVENT_WHEELUP ? -1 : 1);
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	if (saving) {
		_system->getPaletteManager()->setPalette(callerColors, 0, 256);
		_system->copyRectToScreen(caller.getPixels(), caller.pitch, 0, 0, caller.w, caller.h);
		_system->updateScreen();
	}
	return result;
}

bool BlackDahliaEngine::requestDetailInventory(Common::FSDirectory &data, const Common::Event &event) {
	if (event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat) {
		const auto &binding = _toolbarKeys[uint(ToolbarChoice::kInventory)];
		return binding.type == Common::kHardwareInputTypeKeyboard &&
		       binding.key == Common::KeyboardHardwareInputSet::normalizeKeyState(event.kbd);
	}
	if (event.type == Common::EVENT_RBUTTONUP)
		return runOriginalToolbar(data, event.mouse, true) == ToolbarChoice::kInventory;
	return false;
}

ToolbarChoice BlackDahliaEngine::runOriginalToolbar(Common::FSDirectory &data, const Common::Point &position, bool detail) {
	const Common::Path path("BDAHLIA/INTERFAC/TOOLBAR");
	Graphics::ManagedSurface assets[kToolbarActions + 1], caller, frame;
	byte colors[256 * 3];
	_system->getPaletteManager()->grabPalette(colors, 0, 256);
	const Graphics::Palette palette(colors, 256);
	for (uint i = 0; i < ARRAYSIZE(assets); ++i) {
		Common::File file;
		byte rgb[256 * 3];
		if (!file.open(path.appendComponent(Common::String::format("TB%u.BBM", i)), data) ||
		    !loadPaddedPbm(file, assets[i], rgb))
			return ToolbarChoice::kCancel;
		remapInterfaceBitmap(assets[i], rgb, palette, 255);
	}
	auto *screen = _system->lockScreen();
	if (!screen)
		return ToolbarChoice::kCancel;
	caller.copyFrom(*screen);
	_system->unlockScreen();
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return ToolbarChoice::kCancel;
	const auto &panel = assets[0];
	const Common::Point origin(CLIP<int>(position.x - panel.w / 2, 0, kWidth - panel.w),
	                           CLIP<int>(position.y - panel.h / 2, 0, kHeight - panel.h));
	const Common::Point first = origin + Common::Point(21, 14);
	const int rowHeight = 18;
	const Common::Rect buttons(first.x, first.y, first.x + assets[1].w, first.y + kToolbarActions * rowHeight);
	const auto hit = [&](const Common::Point &pos) {
		const int row = buttons.contains(pos) ? (pos.y - first.y) / rowHeight : -1;
		return !detail || row == int(ToolbarChoice::kInventory) ? row : -1;
	};
	int hover = -1;
	int pressed = -1;
	const auto draw = [&]() {
		frame.copyFrom(caller);
		frame.transBlitFrom(panel, origin, 255);
		if (hover >= 0)
			frame.transBlitFrom(assets[hover + 1], first + Common::Point(0, hover * rowHeight), 255);
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	draw();
	debug(1, "Black Dahlia: opened the original TB0.BBM toolbar");
	bool closed = false;
	ToolbarChoice result = ToolbarChoice::kCancel;
	while (!closed && !shouldQuit()) {
		updateSceneMusic();
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_MOUSEMOVE) {
				const int row = hit(event.mouse);
				if (row != hover) {
					hover = row;
					if (hover >= 0)
						mouse.select(9);
					else
						mouse.showDefault();
					draw();
				}
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				pressed = hit(event.mouse);
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (pressed >= 0 && pressed == hit(event.mouse))
					result = ToolbarChoice(pressed);
				closed = true;
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				pressed = -1;
			} else if (event.type == Common::EVENT_RBUTTONUP ||
			           (event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat && event.kbd.keycode == Common::KEYCODE_ESCAPE)) {
				closed = true;
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	_system->copyRectToScreen(caller.getPixels(), caller.pitch, 0, 0, caller.w, caller.h);
	_system->updateScreen();
	return result;
}

void BlackDahliaEngine::showOriginalOptions(Common::FSDirectory &data) {
	const Common::Path path("BDAHLIA/INTERFAC/OPTION");
	Common::File backgroundFile, sliderFile;
	Graphics::ManagedSurface panel, slider, background, frame;
	byte sourcePalette[256 * 3], sliderPalette[256 * 3];
	if (!backgroundFile.open(path.appendComponent("OPTION1.BBM"), data) ||
	    !loadPaddedPbm(backgroundFile, panel, sourcePalette) ||
	    !sliderFile.open(path.appendComponent("OPTION2.BBM"), data) || !loadPaddedPbm(sliderFile, slider, sliderPalette))
		return;
	auto *screen = _system->lockScreen();
	if (!screen)
		return;
	background.copyFrom(*screen);
	_system->unlockScreen();
	byte colors[256 * 3];
	_system->getPaletteManager()->grabPalette(colors, 0, 256);
	const Graphics::Palette palette(colors, 256);
	remapInterfaceBitmap(panel, sourcePalette, palette, 255);
	remapInterfaceBitmap(slider, sliderPalette, palette, 255);
	const Common::Point origin((kWidth - panel.w) / 2, (kHeight - panel.h) / 2);
	const Common::Rect volume(origin.x + 24, origin.y + 25, origin.x + 180, origin.y + 45);
	const Common::Rect panelBounds(origin.x, origin.y, origin.x + panel.w, origin.y + panel.h);
	const auto field = [&](uint row) {
		const int y = origin.y + 68 + 18 * row;
		return Common::Rect(origin.x + 103, y, origin.x + 183, y + 14);
	};
	InterfaceFont font;
	if (!font.load(data, Common::Path("BDAHLIA/INTERFAC/SMALL.FNT")))
		return;
	const Common::KeyboardHardwareInputSet keyboard(Common::defaultKeys, Common::defaultModifiers);
	const byte ink = palette.findBestColor(250, 240, 218);
	ScriptMouse mouse(data);
	if (!mouse.showDefault())
		return;
	int music = CLIP<int>(ConfMan.getInt("music_volume"), 0, Audio::Mixer::kMaxMixerVolume);
	int armed = -1;
	bool changed = false;
	const auto draw = [&]() {
		frame.copyFrom(background);
		frame.transBlitFrom(panel, origin, 255);
		const int x = volume.left + music * (volume.width() - slider.w) / Audio::Mixer::kMaxMixerVolume;
		frame.transBlitFrom(slider, Common::Point(x, volume.top), 255);
		for (uint i = 0; i < kToolbarActions; ++i) {
			const auto box = field(i);
			auto label = _toolbarKeys[i].description;
			if (label.size() == 1)
				label.toUppercase();
			if (int(i) == armed)
				frame.frameRect(box, ink);
			font.drawString(frame.surfacePtr(), label, box.left + 5, box.top + 1, box.width() - 10, ink);
		}
		_system->copyRectToScreen(frame.getPixels(), frame.pitch, 0, 0, frame.w, frame.h);
		_system->updateScreen();
	};
	draw();
	debug(1, "Black Dahlia: opened the original OPTION1.BBM screen");
	bool dragging = false;
	bool closed = false;
	while (!closed && !shouldQuit()) {
		Common::Event event;
		while (!closed && _eventMan->pollEvent(event)) {
			if (event.type == Common::EVENT_RBUTTONUP) {
				closed = true;
			} else if (event.type == Common::EVENT_KEYDOWN && !event.kbdRepeat) {
				if (event.kbd.keycode == Common::KEYCODE_ESCAPE) {
					closed = armed < 0;
					armed = -1;
					if (!closed)
						draw();
				} else if (armed >= 0) {
					const auto binding = keyboard.findHardwareInput(event);
					if (binding.type == Common::kHardwareInputTypeKeyboard) {
						_toolbarKeys[armed] = binding;
						ConfMan.set(toolbarKeySetting(armed), binding.id);
						debug(1, "Black Dahlia: assigned original shortcut %d to %s", armed + 1, binding.id.c_str());
						armed = -1;
						changed = true;
						draw();
					}
				}
			} else if (event.type == Common::EVENT_LBUTTONDOWN) {
				dragging = volume.contains(event.mouse);
			} else if (event.type == Common::EVENT_LBUTTONUP) {
				if (!dragging) {
					closed = !panelBounds.contains(event.mouse);
					armed = -1;
					for (uint i = 0; i < kToolbarActions; ++i)
						if (field(i).contains(event.mouse))
							armed = i;
					if (!closed)
						draw();
				}
				dragging = false;
			} else if (event.type == Common::EVENT_FOCUS_LOST) {
				dragging = false;
			}
			if (dragging && (event.type == Common::EVENT_MOUSEMOVE || event.type == Common::EVENT_LBUTTONDOWN)) {
				music = CLIP<int>((event.mouse.x - volume.left) * Audio::Mixer::kMaxMixerVolume / (volume.width() - 1),
				                  0, Audio::Mixer::kMaxMixerVolume);
				ConfMan.setInt("music_volume", music);
				syncSoundSettings();
				changed = true;
				draw();
			}
		}
		mouse.advance(_system->getMillis());
		_system->updateScreen();
		_system->delayMillis(10);
	}
	if (changed)
		ConfMan.flushToDisk();
	_system->copyRectToScreen(background.getPixels(), background.pitch, 0, 0, background.w, background.h);
	_system->updateScreen();
}

bool BlackDahliaEngine::runExtendedDiagnostics(Common::FSDirectory &data, int bootMode, Common::Error &result) {
	if (bootMode == 120 || bootMode == 123) {
		if (!verifyContinuousFirstChapter(data, bootMode == 123))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso continuo fino a CD1B.");
	} else if (bootMode == 124 || bootMode == 125) {
		AgesPanorama arrival, departure;
		const bool toDepot = bootMode == 125;
		if (loadGameState(76).getCode() != Common::kNoError || !consumeLoadedGame(data, arrival) ||
		    !verifyLibrary(data, &arrival, toDepot ? &departure : nullptr)) {
			result = Common::Error(Common::kUnknownError, "Impossibile riprendere la prova continua da CD1B.");
		} else if (toDepot) {
			_savePanorama = departure;
			_saveAvailable = true;
			const auto checkpoint = saveGameState(75, "C09B");
			_saveAvailable = false;
			if (checkpoint.getCode() != Common::kNoError || !verifyContinuousDepot(data, departure))
				result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C09B a Louie.");
		}
	} else if (bootMode == 126) {
		AgesPanorama library;
		if (loadGameState(75).getCode() != Common::kNoError || !consumeLoadedGame(data, library) ||
		    !verifyContinuousDepot(data, library))
			result = Common::Error(Common::kUnknownError, "Impossibile riprendere la prova da C09B.");
	} else if (bootMode == 127) {
		AgesEntryAction clip{AgesEntryAction::kPlayMovie, {}};
		const auto section = readDiscSection(data, 2);
		Common::Path path;
		if (!section.empty() && verifyAgesSubtitles(data, &clip))
			path = resolveDiscFile(data, section, listDiscSections(data), clip.media, true);
		if (path.empty() || !playSceneMovie(data, path, nullptr, clip.subtitle))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i sottotitoli della biblioteca.");
	} else if (bootMode == 128) {
		AgesPanorama louie, encounter;
		if (loadGameState(74).getCode() != Common::kNoError || !consumeLoadedGame(data, louie) ||
		    !verifyPhotoHandoff(data, &louie, &encounter) || !verifyEncounterApproach(data, &encounter))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso da Louie a CD2A.");
	} else if (bootMode == 130) {
		AgesPanorama school;
		if (loadGameState(73).getCode() != Common::kNoError || !consumeLoadedGame(data, school) ||
		    !_flags.getValOrDefault(121) || !verifySchoolDialogue(data, &school) || !verifyC13Dialogue(data, true))
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire le indagini dopo CD2A.");
	} else if (bootMode == 131) {
		AgesPanorama c13a;
		if (loadGameState(72).getCode() != Common::kNoError || !consumeLoadedGame(data, c13a) ||
		    !verifyContinuousC19(data, c13a))
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C13A a C19A.");
	} else if (bootMode == 132) {
		AgesPanorama c19a;
		if (loadGameState(71).getCode() != Common::kNoError || !consumeLoadedGame(data, c19a) ||
		    !verifyContinuousSecondCityEnd(data, c19a))
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C19A a CD2B.");
	} else if (bootMode == 133) {
		AgesPanorama office, school, party;
		if (loadGameState(70).getCode() != Common::kNoError || !consumeLoadedGame(data, office) ||
		    !_flags.getValOrDefault(109) || !verifyC15Safe(data, &office, &school) ||
		    !verifyC21Visit(data, false, &school, &party)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da CD2B a C24B.");
		} else {
			_savePanorama = party;
			_saveAvailable = true;
			result = saveGameState(69, "C24B");
			_saveAvailable = false;
		}
	} else if (bootMode == 136) {
		AgesPanorama party;
		if (loadGameState(69).getCode() != Common::kNoError || !consumeLoadedGame(data, party) ||
		    !verifyContinuousCD2C(data, party))
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C24B a CD2C.");
	} else if (bootMode == 137) {
		AgesPanorama country, museum, cassandra;
		if (loadGameState(68).getCode() != Common::kNoError || !consumeLoadedGame(data, country) ||
		    !_flags.getValOrDefault(4) || !verifyC22C(data, &country, &museum) ||
		    !verifyMuseum(data, &museum, &cassandra)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da CD2C a CD3A.");
		} else {
			_savePanorama = cassandra;
			_saveAvailable = true;
			result = saveGameState(67, "CD3A");
			_saveAvailable = false;
		}
	} else if (bootMode == 138) {
		AgesPanorama cassandra, planets, pool;
		if (loadGameState(67).getCode() != Common::kNoError || !consumeLoadedGame(data, cassandra) ||
		    !cassandra.script.baseName().equalsIgnoreCase("c30a.aex") || !_flags.getValOrDefault(5) ||
		    !verifyCassandraTrance(data, true, &cassandra, &planets) || !verifyPlanetPath(data, &planets, &pool)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da CD3A alla vasca del sogno.");
		} else {
			_savePanorama = pool;
			_saveAvailable = true;
			result = saveGameState(66, "D04A");
			_saveAvailable = false;
		}
	} else if (bootMode == 139) {
		for (uint16 item = 100; item < 160; ++item)
			_flags[item] = true;
		if (chooseInventoryItem(data, _flags, "C09N1") != 101)
			result = Common::Error(Common::kUnknownError, "Impossibile verificare lo scorrimento dell'inventario.");
		else {
			debug(1, "Black Dahlia: verified selection of inventory item 101 after scrolling");
			_flags.clear();
			chooseInventoryItem(data, _flags);
		}
	} else if (bootMode == 186 || bootMode == 187 || bootMode == 188) {
		const auto section = readDiscSection(data, 8);
		const auto checkBranch = [&](const char *name, bool live) {
			const bool artifact = Common::String(name).equalsIgnoreCase("e08");
			const Common::Path path = Common::Path("BDAHLIA/SCRIPT").appendComponent(Common::String(name) + ".aex");
			AgesScript script;
			if (section.empty() || !loadAgesScript(data, path, script))
				return false;
			if (live) {
				const auto *detail = script.findDetail(artifact ? 0x09e2 : 0x0963);
				_flags[artifact ? 133 : 134] = true;
				return detail && showScriptDetail(data, section, script, *detail, nullptr) &&
				       (artifact ? !_flags.getValOrDefault(133) : _flags.getValOrDefault(245));
			}
			AgesPanorama current, returned;
			Common::Array<Audio::SoundHandle> samples;
			if (!applySceneAmbient(data, section, {AgesEntryAction::kPlayLoop, "torch.wav", 25}) ||
			    !runScriptChain(data, name, {}, "e07", section, _flags, _sceneFlags, current, samples))
				return false;
			const auto *room = findView(script, &current, current.media);
			ViewInteractionState state;
			bool display = true;
			if (!room || !enterOfficeView(data, section, script, *room, state, display))
				return false;
			if (artifact) {
				AgesScript crypt;
				if (!loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/E07.AEX"), crypt))
					return false;
				const auto *relic = crypt.findDetail(0x4be7);
				const Common::Point verify(0, 0);
				if (!relic || !showScriptDetail(data, section, crypt, *relic, &verify) || !_flags.getValOrDefault(133))
					return false;
			}
			for (uint index = 0; index < (artifact ? 1U : 2U); ++index) {
				registerViewHotspot(script, *room, index, state);
				if (!runViewCalls(data, section, script, *room, index, state, {}, true, current.script))
					return false;
			}
			Common::String runeNote;
			if ((artifact ? _flags.getValOrDefault(133) : !_flags.getValOrDefault(245)) ||
			    !readGameText(data, artifact ? 328 : 330, runeNote) ||
			    Common::find(_notebook.begin(), _notebook.end(), runeNote) == _notebook.end())
				return false;
			const uint door = room->events.size() - 1;
			registerViewHotspot(script, *room, door, state);
			return runViewCalls(data, section, script, *room, door, state, {}, false, current.script, &returned) &&
			       returned.script.baseName().equalsIgnoreCase("e07.aex");
		};
		const bool ok = bootMode == 186 ? checkBranch("e08", false) && checkBranch("e10", false)
		                               : checkBranch(bootMode == 187 ? "e10" : "e08", true);
		if (!ok)
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il manufatto o i pezzi di roccia.");
		else
			debug(1, "Black Dahlia: verified the original crypt object sequence");
	} else if (bootMode == 184 || bootMode == 185) {
		const auto openOfficeCabinet = [&](const char *name, const Common::Path &section, bool verify) {
			const AgesPanorama office{Common::Path("BDAHLIA/SCRIPT").appendComponent(name),
			                          section.appendComponent("C02S1.PCX"), 0x14f9, 1740};
			_flags[100] = _flags[103] = _flags[126] = true;
			_flags[186] = false;
			_sceneFlags["inside_cabinet"] = false;
			if (!verify)
				return previewScene(data, 0, &office) && _flags.getValOrDefault(186) &&
				       _sceneFlags.getValOrDefault("inside_cabinet");
			AgesScript script;
			if (!loadAgesScript(data, office.script, script))
				return false;
			const auto *room = findView(script, &office, office.media);
			if (!room)
				return false;
			const auto cabinet = Common::find_if(room->events.begin(), room->events.end(),
			    [](const AgesEvent &event) { return event.offset == 0x19b2; });
			if (cabinet == room->events.end())
				return false;
			const uint index = cabinet - room->events.begin();
			ViewInteractionState state;
			registerViewHotspot(script, *room, index, state);
			return runViewCalls(data, section, script, *room, index, state, {}, true) && _flags.getValOrDefault(186) &&
			       _sceneFlags.getValOrDefault("inside_cabinet") &&
			       runViewCalls(data, section, script, *room, index, state, {}, true);
		};
		if (!openOfficeCabinet("C02A.AEX", Common::Path("P1A"), bootMode == 185) ||
		    (bootMode == 185 && !openOfficeCabinet("C02B.AEX", Common::Path("P1B"), true)))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare lo sportello dell'ufficio e la sicura.");
	} else if (bootMode == 183) {
		_flags[100] = true;
		if (chooseInventoryItem(data, _flags) || !_flags.getValOrDefault(126))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il revolver nell'inventario.");
	} else if (bootMode == 180 || bootMode == 181 || bootMode == 182) {
		// Live fixtures for a static panorama, an animated panorama, and a
		// pair of temple doors whose labels depend on whether they were visited.
		const bool lockers = bootMode == 180;
		const bool temple = bootMode == 182;
		const char *script = lockers ? "L14.AEX" : temple ? "E11.AEX" : "C30A.AEX";
		const char *media = lockers ? "L14S1.PCX" : temple ? "E11S1.SMK" : "C30S1.SMK";
		const auto section = readDiscSection(data, lockers ? 12 : temple ? 8 : 5);
		const uint16 view = lockers ? 0x126d : temple ? 0x0c6f : 0x2557;
		const int column = lockers ? 1100 : temple ? 195 : -200;
		_flags[145] = lockers;
		_flags[261] = temple;
		AgesPanorama scene{Common::Path("BDAHLIA/SCRIPT").appendComponent(script),
		                   section.appendComponent(media), view, column};
		if (!previewScene(data, 0, &scene))
			result = Common::Error(Common::kUnknownError, "Impossibile collaudare le etichette della scena.");
	} else if (bootMode == 179) {
		Common::Event release;
		release.type = Common::EVENT_LBUTTONUP;
		release.mouse = Common::Point(kWidth / 2, kHeight / 2);
		_eventMan->pushEvent(release);
		if (!playPanoramaSpinMovie(data))
			result = Common::Error(Common::kUnknownError, "Impossibile riprodurre il filmato della rotazione.");
	} else if (bootMode == 178) {
		const Common::Array<InventoryTestInput> clicks = {{252, 230}, {192, 314}, {243, 267},
		    {529, 42}, {255, 232}, {250, 236}, {529, 56}, {251, 230}, {251, 230},
		    {529, 70}, {269, 252}, {301, 191}, {529, 84}, {252, 230}, {529, 98},
		    {258, 236}, {258, 236}, {258, 236}, {258, 236}, {258, 236}, {258, 236}, {258, 236},
		    {529, 112}, {250, 241}, {250, 241}, {529, 126}, {529, 140}, {529, 154}, {252, 210},
		    {265, 225}, {265, 225}, {567, 451}};
		for (uint16 item : {107, 109, 111, 121, 128, 130, 133, 137, 139, 150})
			_flags[item] = true;
		// Test the casket separately because it inserts two rows on pickup.
		Common::Array<InventoryTestInput> casket;
		AgesFlags casketFlags;
		casketFlags[118] = true;
		const Common::Array<InventoryTestInput> lockedCasket = {{251, 256}, {207, 231}, {567, 415}, {567, 451}};
		const Common::Array<InventoryTestInput> partialGrip = {{105, 220, Common::EVENT_LBUTTONDOWN},
		    {105, 240, Common::EVENT_MOUSEMOVE}, {105, 240}, {84, 280}, {567, 451}};
		const Common::Array<InventoryTestInput> fullGrip = {{105, 220, Common::EVENT_LBUTTONDOWN},
		    {105, 285, Common::EVENT_MOUSEMOVE}, {105, 285}, {84, 280}, {250, 230}, {567, 451}};
		AgesFlags revolverFlags;
		revolverFlags[100] = true;
		if (chooseInventoryItem(data, revolverFlags, {}, &partialGrip) || revolverFlags.getValOrDefault(126) ||
		    chooseInventoryItem(data, revolverFlags, {}, &fullGrip) || !revolverFlags.getValOrDefault(126) ||
		    chooseInventoryItem(data, _flags, {}, &clicks) ||
		    chooseInventoryItem(data, casketFlags, {}, &lockedCasket) ||
		    casketFlags.getValOrDefault(119) || casketFlags.getValOrDefault(114) || casketFlags.getValOrDefault(223) ||
		    !appendLockboxTestInputs(data, casket) ||
		    _flags.getValOrDefault(301) || _flags.getValOrDefault(331))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare gli oggetti interattivi dell'inventario.");
		else {
			casket.push_back({251, 256});
			casket.push_back({207, 231});
			casket.push_back({567, 451});
			if (chooseInventoryItem(data, casketFlags, {}, &casket) || !casketFlags.getValOrDefault(223) ||
			    !casketFlags.getValOrDefault(119) || !casketFlags.getValOrDefault(114))
				result = Common::Error(Common::kUnknownError, "Impossibile verificare il completamento della cassetta P14.");
			else
				debug(1, "Black Dahlia: verified inventory object clicks, revolver and casket pickups, and isolated page flags");
		}
	} else if (bootMode == 174) {
		_flags[101] = _flags[105] = _flags[122] = _flags[123] = _flags[125] = true;
		Common::String expected;
		if (chooseInventoryItem(data, _flags) || !readGameText(data, 321, expected) ||
		    _notebook.size() != 1 || _notebook.front() != expected)
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i documenti alti dell'inventario.");
		else
			debug(1, "Black Dahlia: verified the original inventory note without duplicates");
	} else if (bootMode == 175) {
		Common::Array<Audio::SoundHandle> samples;
		Common::Array<AgesPanorama> history;
		AgesPanorama current, next;
		const auto section = readDiscSection(data, 12);
		bool ok = !section.empty() &&
		          runScriptChain(data, "l11", "window", "l10", section, _flags, _sceneFlags, current, samples);
		const uint16 views[] = {0x0954, 0x0a4f, 0x0b3c, 0x0c29};
		for (uint16 view : views) {
			if (!ok)
				break;
			next = {};
			ok = current.blockOffset == view && previewView(data, 0, &current, history, next);
			current = Common::move(next);
		}
		if (!ok || !current.script.baseName().equalsIgnoreCase("L12.AEX") || current.blockOffset != 0x0840)
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le quattro viste della finestra.");
		else
			debug(1, "Black Dahlia: verified the four original window views and entry to L12");
	} else if (bootMode == 176) {
		const Common::Path path("BDAHLIA/SCRIPT/C02A.AEX");
		AgesScript script;
		const auto *room = loadAgesScript(data, path, script) ? script.getInitialView("start") : nullptr;
		if (!room) {
			result = Common::Error(Common::kReadingFailed, "Impossibile aprire il panorama dell'ufficio.");
		} else {
			AgesPanorama office{path, Common::Path("P1A").appendComponent(room->media), room->offset, 960};
			office.verticalOffset = 106;
			if (!previewScene(data, 0, &office))
				result = Common::Error(Common::kUnknownError, "Impossibile collaudare la rotazione dell'ufficio.");
		}
	} else if (bootMode == 140) {
		AgesPanorama pool, cassandra, casefile;
		if (loadGameState(66).getCode() != Common::kNoError || !consumeLoadedGame(data, pool) ||
		    !pool.script.baseName().equalsIgnoreCase("d04a.aex") || !_flags.getValOrDefault(256) ||
		    !verifyDreamPool(data, &pool, &cassandra) || !verifyDreamDebrief(data, cassandra) ||
		    !verifyC29Sullivan(data, &casefile)) {
			result = Common::Error(Common::kUnknownError, "Impossibile ritornare dal sogno e raggiungere C31A.");
		} else {
			_savePanorama = casefile;
			_saveAvailable = true;
			result = saveGameState(65, "C31A");
			_saveAvailable = false;
		}
	} else if (bootMode == 141) {
		AgesPanorama casefile, tower, museum;
		if (loadGameState(65).getCode() != Common::kNoError || !consumeLoadedGame(data, casefile) ||
		    !casefile.script.baseName().equalsIgnoreCase("c31a.aex") || !verifyC31Casefile(data, &casefile, &tower) ||
		    !verifyTower(data, &tower, &museum) || !verifyC41Museum(data, &museum)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C31A al museo della torre.");
		} else {
			_savePanorama = museum;
			_saveAvailable = true;
			result = saveGameState(64, "C41A");
			_saveAvailable = false;
		}
	} else if (bootMode == 142 || bootMode == 143) {
		const auto section = readDiscSection(data, 5);
		bool verified = !section.empty();
		for (uint16 window = bootMode == 142 ? 1 : 9; verified && window <= 9; ++window)
			verified = showWindowShutter(data, section, _flags, window, 229, bootMode == 142) &&
			           _flags.getValOrDefault(229) == (window == 9);
		if (!verified)
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le imposte di C33A.");
		else
			debug(1, "Black Dahlia: verified the original P29 window clue");
	} else if (bootMode == 144) {
		if (!verifySantiniShutters(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare luci e imposte di C33A.");
	} else if (bootMode == 145) {
		AgesPanorama museum, next;
		if (loadGameState(64).getCode() != Common::kNoError || !consumeLoadedGame(data, museum) ||
		    !museum.script.baseName().equalsIgnoreCase("c41a.aex") || !verifySantiniRoute(data, next)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C41A a CD3B.");
		} else {
			_savePanorama = next;
			_saveAvailable = true;
			result = saveGameState(63, "CD3B");
			_saveAvailable = false;
		}
	} else if (bootMode == 146 || bootMode == 147) {
		const auto section = readDiscSection(data, 6);
		bool verified = !section.empty();
		if (verified && bootMode == 146) {
			AgesScript script;
			AgesSceneFlags scenes;
			AgesEntryResult plan;
			AgesCall call;
			scenes["jp336a"] = true;
			verified = loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C35B.AEX"), script);
			const auto room = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
				return block.kind == 3 && block.offset == 0x4050;
			});
			verified = verified && room != script.blocks.end() && script.executeViewEvent(*room, 0, _flags, scenes, plan, &call) &&
			           call.kind == AgesCall::kCommand && call.target == 32 && call.instruction == 0x40a1 &&
			           plan.actions.size() == 1 && plan.actions[0].kind == AgesEntryAction::kPipeValves &&
			           plan.actions[0].first == 230;
		}
		if (!verified || !showPipeValves(data, section, _flags, 230, bootMode == 146) ||
		    (bootMode == 146 && !_flags[230]))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le valvole di C35B.");
	} else if (bootMode == 148) {
		if (!verifyGraveyardTunnels(data))
			result = Common::Error(Common::kUnknownError, "Impossibile attraversare il labirinto C35B.");
	} else if (bootMode == 149 || bootMode == 150) {
		const auto section = readDiscSection(data, 6);
		bool verified = !section.empty();
		if (verified && bootMode == 149) {
			AgesScript script;
			AgesSceneFlags scenes;
			AgesEntryResult plan;
			AgesCall call;
			verified = loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C38B.AEX"), script);
			const auto room = Common::find_if(script.blocks.begin(), script.blocks.end(), [](const AgesBlock &block) {
				return block.kind == 3 && block.offset == 0x066d;
			});
			verified = verified && room != script.blocks.end() && script.executeViewEvent(*room, 0, _flags, scenes, plan, &call) &&
			           call.kind == AgesCall::kCommand && call.target == 34 && call.instruction == 0x0694 &&
			           plan.actions.size() == 1 && plan.actions[0].kind == AgesEntryAction::kAntechamberBars &&
			           plan.actions[0].first == 231;
		}
		if (!verified || !showAntechamberBars(data, section, _flags, 231, bootMode == 149) ||
		    (bootMode == 149 && !_flags[231]))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le leve di C38B.");
	} else if (bootMode == 151 || bootMode == 152) {
		AgesPanorama tunnels, chamber;
		const auto section = readDiscSection(data, 6);
		Common::Array<Audio::SoundHandle> samples;
		const bool entered = bootMode == 151 ?
			runScriptChain(data, "cd3b", {}, "c34a", section, _flags, _sceneFlags, tunnels, samples) :
			loadGameState(63).getCode() == Common::kNoError && consumeLoadedGame(data, tunnels);
		for (auto &sample : samples)
			_mixer->stopHandle(sample);
		if (!entered || !_flags.getValOrDefault(6) || !verifyGraveyardAntechamber(data, tunnels, chamber)) {
			result = Common::Error(Common::kUnknownError, "Impossibile raggiungere C39B.");
		} else if (bootMode == 152) {
			_savePanorama = chamber;
			_saveAvailable = true;
			result = saveGameState(61, "C39B");
			_saveAvailable = false;
		}
	} else if (bootMode == 153) {
		const auto section = readDiscSection(data, 6);
		AgesPanorama chamber, museum;
		Common::Array<Audio::SoundHandle> samples;
		_flags[6] = _flags[59] = _flags[232] = true;
		if (section.empty() || !runScriptChain(data, "c39b", {}, "c38b", section, _flags, _sceneFlags, chamber, samples) ||
		    !verifyGraveyardGrate(data, chamber, museum))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la grata di C39B.");
	} else if (bootMode == 154) {
		AgesPanorama grate, museum, foyer, hall, vault;
		if (loadGameState(61).getCode() != Common::kNoError || !consumeLoadedGame(data, grate) ||
		    !verifyGraveyardGrate(data, grate, museum) || !verifyC41Candles(data, &museum, &foyer) ||
		    !verifyCassandraSecondDream(data, foyer, hall) || !verifySecretHall(data, &hall, &vault)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da C39B a E02.");
		} else {
			_savePanorama = vault;
			_saveAvailable = true;
			result = saveGameState(60, "E02");
			_saveAvailable = false;
		}
	} else if (bootMode == 155) {
		if (!verifyGraveyardFan(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'interruttore di C35B.");
	} else if (bootMode == 156) {
		if (!verifyGraveyardLevers(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le leve del labirinto C35B.");
	} else if (bootMode == 157) {
		AgesPanorama vault, treasure, winch, crypt;
		if (loadGameState(60).getCode() != Common::kNoError || !consumeLoadedGame(data, vault) ||
		    !vault.script.baseName().equalsIgnoreCase("e02.aex") || !verifyVault(data, &vault, &treasure) ||
		    !verifyTreasureKeys(data, 3, &treasure, &winch) || !verifyWinchChase(data, 2, &winch, &crypt)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da E02 a E07.");
		} else {
			_savePanorama = crypt;
			_saveAvailable = true;
			result = saveGameState(59, "E07");
			_saveAvailable = false;
		}
	} else if (bootMode == 158) {
		AgesPanorama crypt, runes, church;
		if (loadGameState(59).getCode() != Common::kNoError || !consumeLoadedGame(data, crypt) ||
		    !crypt.script.baseName().equalsIgnoreCase("e07.aex") || !verifyCryptRoute(data, true, &crypt, &runes) ||
		    !verifyRuneChamber(data, &runes, &church)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da E07 a E14.");
		} else {
			_savePanorama = church;
			_saveAvailable = true;
			result = saveGameState(58, "E14");
			_saveAvailable = false;
		}
	} else if (bootMode == 159) {
		AgesPanorama church, airBase, dining;
		if (loadGameState(58).getCode() != Common::kNoError || !consumeLoadedGame(data, church) ||
		    !church.script.baseName().equalsIgnoreCase("e14.aex") || !verifyChurchDialogue(data, &church, &airBase) ||
		    !verifyAirBase(data, false, &airBase, &dining)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da E14 al treno.");
		} else {
			_savePanorama = dining;
			_saveAvailable = true;
			result = saveGameState(57, "T01");
			_saveAvailable = false;
		}
	} else if (bootMode == 160) {
		AgesPanorama dining, baggage;
		if (loadGameState(57).getCode() != Common::kNoError || !consumeLoadedGame(data, dining) ||
		    !dining.script.baseName().equalsIgnoreCase("t01.aex") || !verifyFirstTrain(data, true, &dining, &baggage)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da T01 al vagone bagagli.");
		} else {
			_savePanorama = baggage;
			_saveAvailable = true;
			result = saveGameState(56, "T03");
			_saveAvailable = false;
		}
	} else if (bootMode == 161) {
		AgesPanorama baggage, string, office, hallway;
		if (loadGameState(56).getCode() != Common::kNoError || !consumeLoadedGame(data, baggage) ||
		    !baggage.script.baseName().equalsIgnoreCase("t03.aex") || !verifyBaggageCar(data, false, &baggage, &string) ||
		    !verifyBaggageTimer(data, true, &string, &office) || !verifyConductorDesk(data, &office, &hallway)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da T03 all'ufficio vuoto.");
		} else {
			_savePanorama = hallway;
			_saveAvailable = true;
			result = saveGameState(55, "T02");
			_saveAvailable = false;
		}
	} else if (bootMode == 162) {
		AgesPanorama hallway, cabinExit;
		const uint16 route[] = {0x1b54, 0x19e0, 0x1422, 0x1698, 0x135b, 0x1212, 0x112b, 0x117d,
		                        0x13cd, 0x11fc, 0x1115, 0x1167, 0x16bf, 0x14cf, 0x1361};
		if (loadGameState(55).getCode() != Common::kNoError || !consumeLoadedGame(data, hallway) ||
		    !hallway.script.baseName().equalsIgnoreCase("t02.aex") || !_sceneFlags.getValOrDefault("t02_room_assign") ||
		    !followTrainRoute(data, route, ARRAYSIZE(route), hallway) ||
		    !verifyWinslowCabin(data, false, &hallway, &cabinExit)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da T02 alla cabina di Winslow.");
		} else {
			_savePanorama = cabinExit;
			_saveAvailable = true;
			result = saveGameState(54, "T04D");
			_saveAvailable = false;
		}
	} else if (bootMode == 163) {
		AgesPanorama cabinExit, chart, losAngeles;
		const uint16 towardBaggage[] = {0x16bf, 0x18a0, 0x198a, 0x11fc, 0x13cd, 0x1516, 0x15f0,
		                                 0x1212, 0x135b, 0x152c, 0x1606};
		const uint16 towardCrate[] = {0x19e0, 0x2057};
		const uint16 towardDining[] = {0x19e0, 0x1422, 0x1698, 0x135b, 0x1212, 0x112b, 0x117d,
		                                0x13cd, 0x11fc, 0x1115, 0x1167, 0x16bf, 0x14cf, 0x1361, 0x143b,
		                                0x15b8, 0x13b3, 0x1244, 0x131e, 0x1412, 0x12c9, 0x115a, 0x1234,
		                                0x1386, 0x123d, 0x1156, 0x11a8};
		if (loadGameState(54).getCode() != Common::kNoError || !consumeLoadedGame(data, cabinExit) ||
		    !cabinExit.script.baseName().equalsIgnoreCase("t04d.aex") || !_sceneFlags.getValOrDefault("cin5t5a") ||
		    !followTrainRoute(data, towardBaggage, ARRAYSIZE(towardBaggage), cabinExit) ||
		    !verifyBaggageCar(data, true, &cabinExit, &chart) ||
		    !followTrainRoute(data, towardCrate, ARRAYSIZE(towardCrate), chart) || !verifyWinslowCrate(data, &chart) ||
		    !followTrainRoute(data, towardDining, ARRAYSIZE(towardDining), chart) ||
		    !verifyLosAngelesArrival(data, false, &chart, &losAngeles)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire dalla cabina a Los Angeles.");
		} else {
			_savePanorama = losAngeles;
			_saveAvailable = true;
			result = saveGameState(53, "L01");
			_saveAvailable = false;
		}
	} else if (bootMode == 164) {
		AgesPanorama hotel, afterDelivery, freight;
		if (loadGameState(53).getCode() != Common::kNoError || !consumeLoadedGame(data, hotel) ||
		    !hotel.script.baseName().equalsIgnoreCase("l01.aex") || !verifyLosAngelesPhone(data, 0x13f2) ||
		    !verifyWarehouse(data, &hotel, &afterDelivery) || !verifyLosAngelesPhone(data, 0x141e) ||
		    !verifyFreightOffice(data, &afterDelivery, &freight)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire dall'hotel a ABC Trasporti.");
		} else {
			_savePanorama = freight;
			_saveAvailable = true;
			result = saveGameState(52, "L03");
			_saveAvailable = false;
		}
	} else if (bootMode == 165) {
		AgesPanorama freight, museum, lizzie, hotel, l08;
		if (loadGameState(52).getCode() != Common::kNoError || !consumeLoadedGame(data, freight) ||
		    !verifyLosAngelesMuseum(data, &freight, &museum) || !verifyLizzieIntroduction(data, lizzie) ||
		    !verifyLosAngelesPolice(data, &lizzie, &hotel) || !verifyLosAngelesDeparture(data, &hotel, &l08)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da L03 a CD6A.");
		} else {
			_savePanorama = l08;
			_saveAvailable = true;
			result = saveGameState(51, "L08");
			_saveAvailable = false;
		}
	} else if (bootMode == 168) {
		AgesPanorama hotel, corridor, escape, station;
		if (loadGameState(51).getCode() != Common::kNoError || !consumeLoadedGame(data, hotel) ||
		    !hotel.script.baseName().equalsIgnoreCase("l08.aex") || hotel.blockOffset != 0x25fb ||
		    !verifyLosAngelesAlley(data, &corridor, true) || !verifyLosAngelesRoom(data, &corridor, &escape) ||
		    !verifyFireEscapeReturn(data, escape, station)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire da L08 a L14.");
		} else {
			_savePanorama = station;
			_saveAvailable = true;
			result = saveGameState(50, "L14");
			_saveAvailable = false;
		}
	} else if (bootMode == 169) {
		AgesPanorama station, lockers, hotel;
		if (loadGameState(50).getCode() != Common::kNoError || !consumeLoadedGame(data, station) ||
		    !station.script.baseName().equalsIgnoreCase("l14.aex") || !_flags.getValOrDefault(145) ||
		    !verifyLosAngelesLockers(data, &station, &lockers) || !verifyStationReturn(data, lockers, hotel)) {
			result = Common::Error(Common::kUnknownError, "Impossibile ritirare la ricevuta e il lasciapassare.");
		} else {
			_savePanorama = hotel;
			_saveAvailable = true;
			result = saveGameState(49, "L08");
			_saveAvailable = false;
		}
	} else if (bootMode == 170) {
		AgesPanorama hotel, observatory;
		if (loadGameState(49).getCode() != Common::kNoError || !consumeLoadedGame(data, hotel) ||
		    !hotel.script.baseName().equalsIgnoreCase("l08.aex") || !_flags.getValOrDefault(147) ||
		    !verifyLosAngelesMarket(data, true) || !verifyLosAngelesStudio(data, true) ||
		    !verifyLosAngelesEvidence(data, &observatory, true) || !verifyLosAngelesCane(data, true) ||
		    !verifyTelegram(data, true)) {
			result = Common::Error(Common::kUnknownError, "Impossibile completare gli indizi di Los Angeles.");
		} else {
			_savePanorama = observatory;
			_saveAvailable = true;
			result = saveGameState(48, "L17");
			_saveAvailable = false;
		}
	} else if (bootMode == 171) {
		AgesPanorama observatory, house, clock, finale;
		if (loadGameState(48).getCode() != Common::kNoError || !consumeLoadedGame(data, observatory) ||
		    !_flags.getValOrDefault(149) || !_flags.getValOrDefault(249) ||
		    !verifyTelescopeDials(data, true, &observatory, &house) || !verifyHouseFire(data, true, &house, &clock) ||
		    !verifyCuckooClock(data, &clock, &finale)) {
			result = Common::Error(Common::kUnknownError, "Impossibile proseguire dall'osservatorio a L22.");
		} else {
			_savePanorama = finale;
			_saveAvailable = true;
			result = saveGameState(47, "L22");
			_saveAvailable = false;
		}
	} else if (bootMode == 172) {
		AgesPanorama finale;
		if (loadGameState(47).getCode() != Common::kNoError || !consumeLoadedGame(data, finale) ||
		    !_flags.getValOrDefault(251) || !verifyFinalEncounter(data, 2, true, &finale))
			result = Common::Error(Common::kUnknownError, "Impossibile completare il finale della partita.");
	} else {
		return false;
	}
	return true;
}

Common::Error BlackDahliaEngine::run() {
	initGraphics(kWidth, kHeight);
	const Common::KeyboardHardwareInputSet keyboard(Common::defaultKeys, Common::defaultModifiers);
	for (uint i = 0; i < kToolbarActions; ++i) {
		const auto setting = toolbarKeySetting(i);
		_toolbarKeys[i] = keyboard.findHardwareInput(ConfMan.hasKey(setting) ? ConfMan.get(setting) : kDefaultToolbarKeys[i]);
	}
	const bool cursorWasVisible = CursorMan.isVisible();
	CursorMan.showMouse(false);
	Common::FSDirectory data(Common::FSNode(ConfMan.getPath("path")), 4);
	Common::Error result = Common::kNoError;
	const int bootMode = ConfMan.getInt("boot_param");
	if (runExtendedDiagnostics(data, bootMode, result)) {
		CursorMan.showMouse(cursorWasVisible);
		return result;
	}
	if (bootMode == 1 || bootMode == 2 || bootMode == 4) {
		if (!previewScene(data, bootMode))
			result = Common::Error(Common::kUnknownError, "Impossibile aprire la prima scena di Black Dahlia.");
	} else if (bootMode == 5) {
		if (!browsePanoramas(data, true))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il catalogo dei panorami.");
	} else if (bootMode == 6) {
		if (!verifyIavfFiles(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i filmati IAVF.");
	} else if (bootMode == 7) {
		if (!verifyAgesFiles(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare gli script AGES.");
	} else if (bootMode == 8) {
		if (!verifyNavigation(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i collegamenti AGES.");
	} else if (bootMode == 9) {
		if (!startGame(data, true))
			result = Common::Error(Common::kUnknownError, "Impossibile eseguire l'apertura di Black Dahlia.");
	} else if (bootMode == 10) {
		if (!verifyOfficeLight(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'interruttore dell'ufficio.");
	} else if (bootMode == 11) {
		if (!verifyOfficeWalk(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i trasferimenti nell'ufficio.");
	} else if (bootMode == 67) {
		AgesScript script;
		const AgesBlock *casefile = nullptr;
		if (loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C01A.AEX"), script))
			casefile = script.findDetail(0x0b72);
		if (!casefile || (!showPagedDocument(data, Common::Path("P1A"), script, *casefile, false) && !shouldQuit()))
			result = Common::Error(Common::kUnknownError, "Impossibile aprire il fascicolo di Finster.");
	} else if (bootMode == 12) {
		if (!verifyOfficeDetails(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i dettagli dell'ufficio.");
	} else if (bootMode == 13) {
		if (!verifyWorldMap(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la prima mappa.");
	} else if (bootMode == 190) {
		for (uint16 flag = 20; flag <= 24; ++flag)
			_flags[flag] = true;
		Common::String selected;
		if (!showWorldMap(data, "c02a", selected, nullptr) || !selected.empty())
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le foto della prima mappa.");
	} else if (bootMode == 14) {
		if (!verifyC06Walks(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso di C06A.");
	} else if (bootMode == 15) {
		if (!verifyC06Dialogue(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i dialoghi di C06A.");
	} else if (bootMode == 16) {
		if (!verifyTaskList(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la lista delle attivita.");
	} else if (bootMode == 189) {
		AgesScript script;
		const Common::Path section("P1A");
		const auto *detail = loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C02A.AEX"), script) ? script.findDetail(0x221a) : nullptr;
		if (!detail || !showScriptDetail(data, section, script, *detail, nullptr) || !_flags.getValOrDefault(100))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare lo spostamento della lista.");
	} else if (bootMode == 17) {
		if (!verifyMugBook(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'album fotografico.");
	} else if (bootMode == 18) {
		if (!verifyTelephone(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il telefono.");
	} else if (bootMode == 19) {
		if (!verifySecondChapterEntry(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il passaggio a CD1B.");
	} else if (bootMode == 20) {
		if (!verifySaves(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i salvataggi.");
	} else if (bootMode == 21) {
		if (!verifyLibrary(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la biblioteca.");
	} else if (bootMode == 22) {
		if (!verifyLightTable(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il tavolo luminoso.");
	} else if (bootMode == 23 || bootMode == 166) {
		if (!verifyDepotPhone(data, false, bootMode == 166))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il telefono del deposito.");
	} else if (bootMode == 24) {
		if (!verifyHolyCard(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il santino.");
	} else if (bootMode == 25) {
		if (!verifyErnieSatchel(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la valigia di Ernie.");
	} else if (bootMode == 26) {
		if (!verifyPhotoIdentification(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'identificazione della fotografia.");
	} else if (bootMode == 27) {
		if (!verifyPhotoHandoff(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la consegna della fotografia.");
	} else if (bootMode == 28) {
		const AgesPanorama panorama{Common::Path("BDAHLIA/SCRIPT/C06A.AEX"), Common::Path("P1A/C06S2A.SMK"), 0x1565};
		if (!previewScene(data, bootMode, &panorama))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il ciclo del panorama animato.");
	} else if (bootMode == 177) {
		const AgesPanorama library{Common::Path("BDAHLIA/SCRIPT/C09B.AEX"), Common::Path("P1B/C09S2.SMK"), 0x3525};
		const AgesPanorama yard{Common::Path("BDAHLIA/SCRIPT/C22C.AEX"), Common::Path("P2C/C22S1.SMK"), 0x09f9};
		if (!previewScene(data, bootMode, &library) || !previewScene(data, bootMode, &yard))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i cicli dei panorami senza raccordo.");
	} else if (bootMode == 29) {
		if (!verifyEncounter(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'incontro di C10B.");
	} else if (bootMode == 129) {
		if (!verifyEncounterApproach(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il primo bersaglio di C10B.");
	} else if (bootMode == 134) {
		if (!verifyEncounterAmmo(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'esaurimento dei colpi di C10B.");
	} else if (bootMode == 135) {
		if (!verifyEncounterApproach(data, nullptr, true))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il ramo N3 di C10B.");
	} else if (bootMode == 30) {
		if (!verifySecondCityMaps(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le mappe WMAP2.");
	} else if (bootMode == 31) {
		if (!verifySchoolDialogue(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il dialogo di C12A.");
	} else if (bootMode == 32) {
		if (!verifyC13Dialogue(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il dialogo di C13A.");
	} else if (bootMode == 35 || bootMode == 41) {
		if (!verifyC15Transfer(data, bootMode == 41))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il passaggio da C15A a CD2B.");
	} else if (bootMode == 37) {
		if (!verifyC18Cart(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il carretto di C18A.");
	} else if (bootMode == 38) {
		if (!verifyC19Vase(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il vaso di C19A.");
	} else if (bootMode == 40) {
		if (!verifyC15Safe(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la cassaforte di C15B.");
	} else if (bootMode == 44) {
		if (!verifySeal(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il sigillo di C24B.");
	} else if (bootMode == 46) {
		if (!verifyMeryloComplaint(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il dialogo di Merylo sulla querela.");
	} else if (bootMode == 50) {
		if (!verifyThirdCityMaps(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le mappe di CD3.");
	} else if (bootMode == 54) {
		if (!verifyC31Casefile(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il fascicolo di C31A.");
	} else if (bootMode == 58) {
		if (!verifyC41Museum(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il museo C41A.");
	} else if (bootMode == 59) {
		if (!verifyC41Candles(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i candelabri di C41B.");
	} else if (bootMode == 56) {
		if (!verifyTower(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la torre C40.");
	} else if (bootMode == 53 || bootMode == 57) {
		if (!verifyCassandraTrance(data, bootMode == 57))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il primo sogno di Cassandra.");
	} else if (bootMode == 60) {
		if (!verifyPlanetPath(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso planetario di D03A.");
	} else if (bootMode == 61) {
		if (!verifyDreamPool(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le visioni del sogno D04.");
	} else if (bootMode == 62) {
		if (!verifySecretHall(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il passaggio segreto verso CD4.");
	} else if (bootMode == 63) {
		if (!verifyVault(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la serratura di E02.");
	} else if (bootMode == 72) {
		const auto section = readDiscSection(data, 8);
		for (uint face = 0; face < 4; ++face) {
			if (!showTempleCylinders(data, section, face, _flags, 243, true) ||
			    _flags.getValOrDefault(243) != (face == 3)) {
				result = Common::Error(Common::kUnknownError, "Impossibile verificare i cilindri del tempio.");
				break;
			}
		}
		if (result.getCode() == Common::kNoError)
			debug(1, "Black Dahlia: verified all sixteen P44 cylinders and flag 243");
	} else if (bootMode == 82 || bootMode == 83) {
		if (!verifyBaggageTimer(data, bootMode == 82))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il timer della valigia.");
	} else if (bootMode == 81 || bootMode == 87 || bootMode == 167) {
		if (!verifyBaggageCar(data, bootMode == 87, nullptr, nullptr, bootMode == 167))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il vagone bagagli.");
	} else if (bootMode == 84) {
		if (!verifyConductorDesk(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il registro delle cabine.");
	} else if (bootMode == 85 || bootMode == 86) {
		if (!verifyWinslowCabin(data, bootMode == 86))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la cabina di Winslow.");
	} else if (bootMode == 88 || bootMode == 93) {
		if (!verifyLosAngelesArrival(data, bootMode == 93))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'arrivo a Los Angeles.");
	} else if (bootMode == 89) {
		if (!verifyLosAngelesPhone(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il telefono dell'albergo.");
	} else if (bootMode == 90) {
		if (!verifyTrainAndLosAngelesMaps(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la mappa del treno e di Los Angeles.");
	} else if (bootMode == 91) {
		if (!verifyWarehouse(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il magazzino di Los Angeles.");
	} else if (bootMode == 92 || bootMode == 173) {
		if (!verifyWinslowCrate(data, nullptr, bootMode == 173))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la cassa di Winslow.");
	} else if (bootMode == 94) {
		if (!verifyFreightOffice(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'ufficio di ABC Trasporti.");
	} else if (bootMode == 95) {
		if (!verifyLosAngelesPolice(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare gli incontri con la polizia a Los Angeles.");
	} else if (bootMode == 96) {
		if (!verifyLosAngelesMuseum(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il museo di Los Angeles.");
	} else if (bootMode == 97) {
		if (!verifyLosAngelesDeparture(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'incontro con Lizzie e il cambio del disco.");
	} else if (bootMode == 98) {
		if (!verifySecondLosAngelesMap(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la seconda mappa di Los Angeles.");
	} else if (bootMode == 99) {
		if (!verifyLosAngelesPass(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il lasciapassare di Los Angeles.");
	} else if (bootMode == 100) {
		if (!verifyLosAngelesHotelDialogue(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i colloqui di L08.");
	} else if (bootMode == 101) {
		if (!verifyLosAngelesAlley(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i colloqui e il vicolo di L09.");
	} else if (bootMode == 102) {
		if (!verifyLosAngelesRoom(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la finestra e la camera di L12.");
	} else if (bootMode == 103) {
		if (!verifyLosAngelesLockers(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare gli armadietti di L14.");
	} else if (bootMode == 104) {
		if (!verifyLosAngelesMarket(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare Wellington in L15.");
	} else if (bootMode == 105) {
		if (!verifyLosAngelesStudio(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il lavoro di Alice in L16.");
	} else if (bootMode == 106) {
		if (!verifyLosAngelesEvidence(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare gli indizi di L17 e L18.");
	} else if (bootMode == 107) {
		if (!verifyLosAngelesCane(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il bastone e la mappa del tesoro.");
	} else if (bootMode == 108) {
		AgesScript script;
		const AgesBlock *map = nullptr;
		if (loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/L17.AEX"), script))
			map = script.findDetail(0x20ba);
		_flags[149] = true;
		const auto section = readDiscSection(data, 12);
		if (section.empty() || !map || !showPagedDocument(data, section, script, *map, true) ||
		    !showPagedDocument(data, section, script, *map, true))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la lente sulla mappa di L17.");
	} else if (bootMode == 121) {
		const Common::Point click(480, 345);
		if (runMainMenu(data, &click) != MainMenuChoice::kOptions)
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il menu originale.");
	} else if (bootMode == 122) {
		AgesScript script;
		Image::PCXDecoder background;
		Common::Array<AgesMenuChoice> choices, alternate;
		AgesSceneFlags scenes;
		const AgesBlock *merylo = nullptr;
		if (loadAgesScript(data, Common::Path("BDAHLIA/SCRIPT/C03A.AEX"), script))
			merylo = script.getInitialView("start");
		if (merylo && script.getMenuChoices(*merylo, 1, _flags, scenes, choices)) {
			// Collect the original labels across the three successive states of this menu.
			scenes["pm103ib"] = true;
			if (script.getMenuChoices(*merylo, 1, _flags, scenes, alternate) &&
			    !alternate.empty() && alternate.back().offset == 0x19f7)
				choices.push_back(alternate.back());
			scenes["pm103ib1"] = scenes["dw106ib"] = true;
			if (script.getMenuChoices(*merylo, 1, _flags, scenes, alternate) &&
			    !alternate.empty() && alternate.back().offset == 0x1a1f)
				choices.push_back(alternate.back());
		}
		if (choices.size() != 4 || !loadSceneImage(data, Common::Path("P1A/C01Z1B.PCX"), background)) {
			result = Common::Error(Common::kUnknownError, "Impossibile preparare la prova delle scelte originali.");
		} else {
			const auto *image = background.getSurface();
			_system->getPaletteManager()->setPalette(background.getPalette());
			_system->fillScreen(0);
			_system->copyRectToScreen(image->getPixels(), image->pitch,
			                          (kWidth - image->w) / 2, (kHeight - image->h) / 2, image->w, image->h);
			if (chooseDialogue(data, choices, merylo->events[1].menuStyle) == 0x1a1f)
				debug(1, "Black Dahlia: verified the original scroll arrows and fourth dialogue choice");
			else if (!shouldQuit())
				result = Common::Error(Common::kUnknownError, "Impossibile selezionare la quarta scelta originale.");
		}
	} else if (bootMode == 119) {
		if (!verifyTelegram(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il telegramma P68.");
	} else if (bootMode >= 114 && bootMode <= 118) {
		if (!verifyFinalEncounter(data, bootMode == 118 ? 2 : bootMode - 114, bootMode == 118))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il finale di L22.");
	} else if (bootMode == 113) {
		if (!verifyCuckooClock(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'orologio a cucù e il passaggio a L22.");
	} else if (bootMode == 111 || bootMode == 112) {
		if (!verifyHouseFire(data, bootMode == 112))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il ritratto e l'incendio in L20.");
	} else if (bootMode == 109 || bootMode == 110) {
		if (!verifyTelescopeDials(data, bootMode == 110))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare i quadranti del telescopio in L17.");
	} else if (bootMode == 78 || bootMode == 80) {
		if (!verifyFirstTrain(data, bootMode == 80))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il vagone ristorante.");
	} else if (bootMode == 77 || bootMode == 79) {
		if (!verifyAirBase(data, bootMode == 79))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il baule alla base aerea.");
	} else if (bootMode == 76) {
		if (!verifyChurchDialogue(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il colloquio nella chiesa.");
	} else if (bootMode == 75) {
		if (!showRunePuzzle(data, _flags, true) || !_flags.getValOrDefault(220))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il sacco di rune.");
	} else if (bootMode == 74) {
		if (!verifyRuneChamber(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la camera delle rune E13.");
	} else if (bootMode == 71 || bootMode == 73) {
		if (!verifyCryptRoute(data, bootMode == 73))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso nella cripta E07.");
	} else if (bootMode >= 68 && bootMode <= 70) {
		if (!verifyWinchChase(data, bootMode - 68))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso dell'argano in E05.");
	} else if (bootMode >= 64 && bootMode <= 66) {
		if (!verifyTreasureKeys(data, bootMode - 63))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare le porte del tesoro di E03.");
	} else if (bootMode == 55) {
		if (!showDoorSymbols(data, readDiscSection(data, 5), _flags, 228, true) || !_flags.getValOrDefault(228))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il puzzle della porta.");
	} else if (bootMode == 52) {
		if (!verifyC29Sullivan(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il colloquio di C29A.");
	} else if (bootMode == 51) {
		if (!verifyCassandraBook(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il libro di Cassandra.");
	} else if (bootMode == 49) {
		if (!verifyMuseum(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il museo C23C.");
	} else if (bootMode == 48) {
		if (!verifyC22C(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il percorso di C22C.");
	} else if (bootMode == 47) {
		if (!verifyDelayedViewEvents(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare gli eventi differiti di C26A e C22B.");
	} else if (bootMode == 45) {
		if (!verifyCD2C(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il passaggio a CD2C.");
	} else if (bootMode == 42 || bootMode == 43) {
		if (!verifyC21Visit(data, bootMode == 43))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'arrivo e i dialoghi di C21B.");
	} else if (bootMode == 39) {
		if (!verifyC19Armoire(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare l'armadio di C19A.");
	} else if (bootMode == 36) {
		if (!verifyC17Phone(data))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare il telefono di C17A.");
	} else if (bootMode == 33 || bootMode == 34) {
		if (!verifyDresserLock(data, bootMode == 34))
			result = Common::Error(Common::kUnknownError, "Impossibile verificare la serratura di C16A.");
	} else {
		if (!bootMode && ConfMan.hasKey("save_slot")) {
			AgesPanorama saved;
			const int slot = ConfMan.getInt("save_slot");
			if (loadGameState(slot).getCode() != Common::kNoError || !consumeLoadedGame(data, saved) ||
			    !playStory(data, saved, 0))
				result = Common::Error(Common::kReadingFailed, "Impossibile caricare la partita.");
		}
		while (!shouldQuit() && result.getCode() == Common::kNoError) {
			const auto choice = runMainMenu(data);
			if (shouldQuit() || choice == MainMenuChoice::kExit)
				break;
			bool ok = true;
			if (choice == MainMenuChoice::kNewGame) {
				_menuResume.clear();
				ok = startGame(data, false);
			} else if (choice == MainMenuChoice::kIntroduction) {
				ok = playSceneMovie(data, Common::Path("P1A/BDINTRO.TSH"));
			} else if (choice == MainMenuChoice::kContinue) {
				bool loaded;
				if (_menuResume.empty()) {
					loaded = loadGameState(getAutosaveSlot()).getCode() == Common::kNoError;
				} else {
					Common::MemoryReadStream snapshot(_menuResume.data(), _menuResume.size());
					loaded = loadGameStream(&snapshot).getCode() == Common::kNoError;
					_menuResume.clear();
				}
				if (loaded) {
					AgesPanorama saved;
					ok = consumeLoadedGame(data, saved) && playStory(data, saved, 0);
				}
			} else if (choice == MainMenuChoice::kRestore) {
				const int slot = runSaveMenu(data);
				if (slot >= 0 && loadGameState(slot).getCode() == Common::kNoError) {
					_menuResume.clear();
					AgesPanorama saved;
					ok = consumeLoadedGame(data, saved) && playStory(data, saved, 0);
				}
			} else if (choice == MainMenuChoice::kOptions) {
				showOriginalOptions(data);
			}
			if (!ok)
				warning("Black Dahlia: could not open the selected scene");
		}
	}
	CursorMan.showMouse(cursorWasVisible);
	return result;
}

class MetaEngine final : public AdvancedMetaEngine<ADGameDescription> {
public:
	const char *getName() const override { return "blackdahlia"; }

	bool hasFeature(MetaEngineFeature feature) const override {
		return feature == kSupportsListSaves || feature == kSupportsLoadingDuringStartup ||
		       feature == kSupportsDeleteSave || feature == kSavesSupportMetaInfo ||
		       feature == kSavesSupportThumbnail || feature == kSavesSupportCreationDate ||
		       feature == kSavesSupportPlayTime || feature == kSimpleSavesNames || feature == kSavesUseExtendedFormat;
	}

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
