/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_PANMOUSE_H
#define BLACKDAHLIA_PANMOUSE_H

#include "common/array.h"
#include "common/rect.h"
#include "graphics/managed_surface.h"

namespace Common {
struct Event;
class FSDirectory;
class SeekableReadStream;
}

namespace BlackDahlia {

class CursorLabel {
public:
	void set(const Graphics::Surface *label);
	bool empty() const { return _label.empty(); }
	void present(const uint32 *pixels, const Common::Point &size, const Common::Point &hotspot, bool visible);

private:
	Graphics::ManagedSurface _label;
	Graphics::ManagedSurface _cursor;
};

class PanoramaMouse {
public:
	explicit PanoramaMouse(const Common::Rect &viewport, bool holdToTurn = false);
	~PanoramaMouse();

	uint load(Common::FSDirectory &data);
	void show(const Common::Point &position);
	void resetPress(const Common::Point &position);
	bool setHotspot(int cursor);
	bool setLabel(const Graphics::Surface *label);
	bool animate(uint32 now);
	Common::Point handleEvent(const Common::Event &event, bool &cursorDirty, bool &clicked);
	int advance(uint32 elapsedMillis);
	bool crossedSpinThreshold(int column, int displacement, int width, uint32 now);

private:
	friend class ScriptMouse;
	enum CursorKind { kNormal, kLeft, kRight, kDrag, kHotspot, kCursorCount };
	enum PressMode { kReleased, kEdgePressed, kPressed, kDragged };

	struct CursorImage {
		Common::Array<uint32> pixels;
		Common::Point size;
		Common::Point hotspot;
		uint frames = 1;
		uint frameMillis = 50;

		bool load(Common::SeekableReadStream &input, uint frameCount = 1);
		bool loadResource(Common::FSDirectory &data, uint resource);
		void makeFallback(CursorKind kind);
	};

	int edgeDirection() const;
	bool refreshCursor(bool labelChanged = false);
	void presentCursor();

	Common::Rect _viewport;
	Common::Point _position;
	Common::Point _pressPosition;
	CursorImage _images[kCursorCount];
	PressMode _press = kReleased;
	const CursorImage *_cursor = nullptr;
	Common::FSDirectory *_data = nullptr;
	CursorImage _scriptImages[24];
	int _hotspot = -1;
	int _dragResource = -1;
	uint32 _animationStart = 0;
	uint _frame = 0;
	int _fraction = 0;
	bool _holdToTurn;
	int _spinDirection = 0;
	uint _spinCrossings = 0;
	uint32 _spinLastCrossing = 0;
	bool _visible = false;
	bool _labelVisible = false;
	CursorLabel _label;
};

// A modal cursor layer restores the caller's cursor when the detail closes.
class ScriptMouse {
public:
	explicit ScriptMouse(Common::FSDirectory &data);
	~ScriptMouse();
	bool select(uint id);
	bool showDefault();
	bool loadCustom(uint id, Common::SeekableReadStream &file);
	bool loadCustomAnimation(uint id, const Common::Array<Graphics::ManagedSurface> &frames,
	                         const byte *palette, byte transparent, uint frameMillis);
	void setLabel(const Graphics::Surface *label);
	void advance(uint32 now);
	uint resource() const { return _resource; }
	uint frame() const { return _frame; }

private:
	void installCustom(uint id);
	bool showResource(uint resource);
	void present();
	Common::FSDirectory &_data;
	PanoramaMouse::CursorImage _images[25];
	uint _resource = 0xffff;
	uint _customId = 0xffff;
	bool _pushed = false;
	bool _wasVisible;
	uint _frame = 0;
	uint32 _animationStart = 0;
	CursorLabel _label;
};

} // namespace BlackDahlia

#endif
