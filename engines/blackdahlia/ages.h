/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_AGES_H
#define BLACKDAHLIA_AGES_H

#include "common/array.h"
#include "common/hash-str.h"
#include "common/hashmap.h"
#include "common/rect.h"
#include "common/str.h"

namespace Common {
class SeekableReadStream;
}

namespace BlackDahlia {

struct AgesInstruction {
	byte opcode;
	uint16 offset;
	uint16 end;
	uint16 branches[2];
};

using AgesFlags = Common::HashMap<uint16, bool>;
using AgesSceneFlags = Common::HashMap<Common::String, bool, Common::IgnoreCase_Hash, Common::IgnoreCase_EqualTo>;

struct AgesEvent {
	byte kind;
	uint16 offset;
	uint16 body;
	uint16 end;
	Common::Array<AgesInstruction> instructions;
	uint16 menuStyle = 0;
};

struct AgesBlock {
	byte kind;
	Common::String name;
	Common::String media;
	uint16 offset;
	uint16 body;
	uint16 end;
	Common::Array<AgesEvent> events;
	uint16 panoramaProfile = 0;
};

struct AgesViewLink {
	const AgesBlock *target;
	Common::String script;
	Common::String entry;
	Common::Rect region;
	Common::Array<Common::String> transitionMovies;
	bool previewOnly;
	uint eventIndex;
};

struct AgesEntryAction {
	enum Kind { kPlayMovie, kPlaySample, kSetMusic, kSetSubtitle, kSetNextNode, kBlackPalette, kClearScreen,
	            kSetBrightness, kSetInitDisplay, kSetInteraction, kDrawOverlay, kSetPage, kRefreshView, kSetCentering,
	            kOpenDetail, kCloseDetail, kRestoreDetail, kSetEventCursor, kWait, kPlaySpeech, kOpenWorldMap, kScheduleDetail,
	            kRestorePalette, kAppendNotebook, kSetCurrentActive, kPlayLoop, kSetLoopVolume, kShowTaskList,
	            kDialTelephone, kStopSample, kPlayOverlayMovie, kSetActivePlay, kEmergencySave, kLightTable, kReturnToCaller, kCancelEvent, kPromptText,
	            kOpenSatchel, kLoadCursor, kUnloadCursor, kSetCursor, kSetExitSave, kAimTimedMovie, kFillRectangle, kSetToolbar, kTurnKey, kSafeDial, kSealLock, kMuseumDrawers, kLoadLightingTable, kClearLightingTable, kEnableFlashlight, kDisableFlashlight, kRefreshInventory, kSelectDisc, kSetHelp,
	            kTowerButtons, kDoorSymbols, kSetSoundProfile, kCandlePins, kPlanetRings, kVaultLock, kTreasureKeys, kTreasureGear, kTreasureWinch, kWatchWinch, kEndGame, kEnableTorch, kShowCompass, kSetViewVisibility, kTempleCylinders, kSliderLock, kRockPieces, kTrunkTray, kSetMapPause, kSetMapUpdate, kWinslowCrate, kCountFreightFiles, kOverlayWallMap, kTelescopeDials, kTelescopeView,
	            kCuckooClock, kFinalEncounter, kWindowShutters, kPipeValves, kAntechamberBars, kSetDrag, kSantiniSolitaire };
	Kind kind;
	Common::String media;
	uint16 first = 0;
	uint16 second = 0;
	Common::Rect bounds = {};
	bool retainLastFrame = false;
	uint16 third = 0;
	Common::String subtitle = {};
};

struct AgesEntryResult {
	Common::Array<AgesEntryAction> actions;
	Common::String script;
	Common::String entry;
	const AgesBlock *view = nullptr; // Panorama or a script transfer through a fixed view.
};

struct AgesMenuChoice {
	uint16 offset;
	Common::String label;
};

struct AgesCall {
	enum Kind { kNone, kMenu, kDetail, kTextPrompt, kCommand, kSignal };
	Kind kind = kNone;
	uint16 instruction = 0;
	uint16 event = 0;
	uint16 target = 0;
	uint16 choiceEnd = 0;
	uint16 alternateEnd = 0;
	uint16 afterAlternates = 0;
};

struct AgesScript {
	Common::Array<Common::String> symbols;
	Common::Array<Common::String> resources;
	Common::Array<AgesBlock> blocks;

	bool load(Common::SeekableReadStream &input);
	bool executeStartup(AgesFlags &flags, Common::String &script, Common::String &entry) const;
	// Returns false when the condition is malformed or needs unavailable game state.
	bool evaluateCondition(const AgesEvent &event, const AgesInstruction &instruction, const AgesFlags &flags,
	                       bool &value, const AgesSceneFlags *sceneFlags = nullptr,
	                       const Common::String *previousScript = nullptr, const Common::String *reply = nullptr) const;
	bool executeEntry(const Common::String &entry, const Common::String &previousScript, AgesFlags &flags,
	                  AgesSceneFlags &sceneFlags, AgesEntryResult &result) const;
	bool executeViewInit(const AgesBlock &view, const Common::String &previousScript, AgesFlags &flags,
	                    AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call = nullptr) const;
	bool executeViewEvent(const AgesBlock &view, uint index, AgesFlags &flags, AgesSceneFlags &sceneFlags,
	                      AgesEntryResult &result, AgesCall *call = nullptr, bool shiftPressed = false) const;
	bool isShiftHotspot(const AgesEvent &event) const;
	bool executeViewKey(const AgesBlock &view, uint16 key, AgesFlags &flags,
	                    AgesSceneFlags &sceneFlags, AgesEntryResult &result) const;
	bool executeSignal(const AgesBlock &block, const Common::String &name, uint32 randomValue,
	                   AgesFlags &flags, AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call = nullptr) const;
	bool executeSignalEvent(const AgesBlock &block, uint index, AgesFlags &flags, AgesSceneFlags &sceneFlags,
	                        AgesEntryResult &result, AgesCall *call) const;
	bool resumeCall(const AgesBlock &block, const AgesCall &suspended, AgesFlags &flags,
	                AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call = nullptr,
	                const Common::String *reply = nullptr) const;
	bool getMenuChoices(const AgesBlock &block, uint index, const AgesFlags &flags, const AgesSceneFlags &sceneFlags,
	                    Common::Array<AgesMenuChoice> &choices) const;
	bool executeMenuChoice(const AgesBlock &block, uint index, uint16 choiceOffset, AgesFlags &flags,
	                       AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call = nullptr) const;
	Common::Rect getHotspotBounds(const AgesEvent &event, bool detail = false) const;
	uint16 getHotspotCursor(const AgesEvent &event) const;
	Common::String getHotspotLabel(const AgesEvent &event) const;
	const AgesBlock *findDetail(uint16 offset) const;
	const AgesBlock *getInitialView(const Common::String &entry) const;
	Common::Array<AgesViewLink> getLinkedViews(const AgesBlock &view, const AgesFlags *flags = nullptr,
	                                          const AgesSceneFlags *sceneFlags = nullptr) const;

private:
	const AgesEvent *findInit(const AgesBlock &block) const;
	bool executeEvent(const AgesBlock &block, const AgesEvent &event, const Common::String &previousScript,
	                  bool allowReturn, AgesFlags &flags, AgesSceneFlags &sceneFlags, AgesEntryResult &result,
	                  uint16 start = 0, uint16 choiceEnd = 0, AgesCall *call = nullptr, uint32 randomValue = 0,
	                  const Common::String *reply = nullptr, uint16 alternateEnd = 0, uint16 afterAlternates = 0,
	                  uint signalDepth = 0, bool shiftPressed = false) const;
	bool scanMenu(const AgesEvent &menu, const AgesFlags &flags, const AgesSceneFlags *sceneFlags,
	              const Common::String *previousScript, uint depth, uint &remainingNodes, bool &available,
	              Common::Array<AgesMenuChoice> *choices = nullptr) const;
	bool evaluateOperand(const AgesEvent &event, const byte *operand, const AgesFlags &flags,
	                     const AgesSceneFlags *sceneFlags, const Common::String *previousScript,
	                     uint depth, uint &remainingNodes, bool &value, const Common::String *reply = nullptr) const;
	bool readLiteral(uint16 offset, Common::String &value) const;
	bool readMedia(uint16 offset, Common::String &value) const;
	bool readSymbol(uint16 offset, Common::String &value) const;
	const AgesBlock *findExternalMedia(uint16 offset) const;
	bool resolveNavigation(const AgesEvent &event, const AgesFlags &flags, const AgesSceneFlags *sceneFlags,
	                       Common::Array<AgesInstruction> &path) const;
	Common::Array<byte> _bytes;
	uint32 _literalStart = 0;
	uint32 _codeStart = 0;
};

} // namespace BlackDahlia

#endif
