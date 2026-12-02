/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_PANMOUSE_H
#define BLACKDAHLIA_PANMOUSE_H

#include "common/array.h"
#include "common/rect.h"

namespace Common {
struct Event;
class FSDirectory;
class SeekableReadStream;
}

namespace BlackDahlia {

class PanoramaMouse {
public:
	explicit PanoramaMouse(const Common::Rect &viewport);
	~PanoramaMouse();

	uint load(Common::FSDirectory &data);
	void show(const Common::Point &position);
	void resetPress(const Common::Point &position);
	bool setHotspot(bool enabled);
	int handleEvent(const Common::Event &event, bool &cursorDirty, bool &clicked);
	int advance(uint32 elapsedMillis);

private:
	friend class ScriptMouse;
	enum CursorKind { kNormal, kLeft, kRight, kDrag, kHotspot, kCursorCount };
	enum PressMode { kReleased, kEdgePressed, kDragged };

	struct CursorImage {
		Common::Array<uint32> pixels;
		Common::Point size;
		Common::Point hotspot;
		uint frames = 1;

		bool load(Common::SeekableReadStream &input, uint frameCount = 1);
		void makeFallback(CursorKind kind);
	};

	int edgeDirection() const;
	void refreshCursor();

	Common::Rect _viewport;
	Common::Point _position;
	Common::Point _pressPosition;
	bool _clickCandidate = false;
	CursorImage _images[kCursorCount];
	PressMode _press = kReleased;
	CursorKind _cursor = kCursorCount;
	int _fraction = 0;
	bool _visible = false;
	bool _hotspot = false;
};

// A modal cursor layer restores the caller's cursor when the detail closes.
class ScriptMouse {
public:
	explicit ScriptMouse(Common::FSDirectory &data);
	~ScriptMouse();
	bool select(uint id);
	bool showDefault();
	bool loadCustom(uint id, Common::SeekableReadStream &file);
	void advance(uint32 now);
	uint resource() const { return _resource; }
	uint frame() const { return _frame; }

private:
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
};

} // namespace BlackDahlia

#endif
