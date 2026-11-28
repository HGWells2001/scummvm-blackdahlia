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
	int handleEvent(const Common::Event &event, bool &cursorDirty, bool &clicked);
	int advance(uint32 elapsedMillis);

private:
	enum CursorKind { kNormal, kLeft, kRight, kDrag, kCursorCount };
	enum PressMode { kReleased, kEdgePressed, kDragged };

	struct CursorImage {
		Common::Array<uint32> pixels;
		Common::Point size;
		Common::Point hotspot;

		bool load(Common::SeekableReadStream &input);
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
};

} // namespace BlackDahlia

#endif
