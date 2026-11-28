/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/panmouse.h"

#include "common/endian.h"
#include "common/events.h"
#include "common/file.h"
#include "common/fs.h"
#include "graphics/cursorman.h"
#include "graphics/pixelformat.h"

namespace BlackDahlia {

static constexpr int kEdgeWidth = 32;
static constexpr int kEdgePixelsPerSecond = 320;
static constexpr Graphics::PixelFormat kCursorFormat = Graphics::PixelFormat::createFormatRGBA32();

bool PanoramaMouse::CursorImage::load(Common::SeekableReadStream &input) {
	// These cursors are uncompressed chunky PBM bitmaps with word-padded rows.
	if (input.size() < 12 || input.readUint32BE() != MKTAG('F', 'O', 'R', 'M'))
		return false;
	const uint32 formSize = input.readUint32BE();
	if (formSize < 4 || formSize > input.size() - 8 || input.readUint32BE() != MKTAG('P', 'B', 'M', ' '))
		return false;

	const int64 end = static_cast<int64>(formSize) + 8;
	Common::Point dimensions;
	Common::Point anchor(-1, -1);
	uint16 transparent = 0;
	byte palette[768];
	bool hasPalette = false;
	int64 body = -1;
	uint32 bodySize = 0;
	while (end - input.pos() >= 8) {
		const uint32 tag = input.readUint32BE();
		const uint32 length = input.readUint32BE();
		const int64 start = input.pos();
		const int64 next = start + length + (length & 1);
		if (next > end)
			return false;

		switch (tag) {
		case MKTAG('B', 'M', 'H', 'D'): {
			byte header[20];
			if (length != sizeof(header) || input.read(header, sizeof(header)) != sizeof(header) ||
			    header[8] != 8 || header[9] != 2 || header[10] != 0)
				return false;
			const uint16 width = READ_BE_UINT16(header);
			const uint16 height = READ_BE_UINT16(header + 2);
			transparent = READ_BE_UINT16(header + 12);
			if (!width || width > 64 || !height || height > 64 || transparent > 255)
				return false;
			dimensions = Common::Point(width, height);
			break;
		}
		case MKTAG('C', 'M', 'A', 'P'):
			if (length != sizeof(palette) || input.read(palette, sizeof(palette)) != sizeof(palette))
				return false;
			hasPalette = true;
			break;
		case MKTAG('G', 'R', 'A', 'B'):
			if (length != 4)
				return false;
			anchor.x = input.readSint16BE();
			anchor.y = input.readSint16BE();
			break;
		case MKTAG('B', 'O', 'D', 'Y'):
			body = start;
			bodySize = length;
			break;
		default:
			break;
		}
		if (!input.seek(next))
			return false;
	}

	const uint pitch = (dimensions.x + 1) & ~1;
	if (!dimensions.x || !hasPalette || body < 0 || bodySize != pitch * dimensions.y ||
	    anchor.x < 0 || anchor.x >= dimensions.x || anchor.y < 0 || anchor.y >= dimensions.y ||
	    !input.seek(body))
		return false;

	Common::Array<uint32> decoded;
	decoded.resize(dimensions.x * dimensions.y);
	for (int y = 0; y < dimensions.y; ++y) {
		byte row[64];
		if (input.read(row, pitch) != pitch)
			return false;
		for (int x = 0; x < dimensions.x; ++x) {
			const byte color = row[x];
			const byte *rgb = palette + 3 * color;
			decoded[y * dimensions.x + x] = color == transparent ? 0 : kCursorFormat.RGBToColor(rgb[0], rgb[1], rgb[2]);
		}
	}
	pixels = Common::move(decoded);
	size = dimensions;
	hotspot = anchor;
	return true;
}

void PanoramaMouse::CursorImage::makeFallback(CursorKind kind) {
	static const char *const shapes[kCursorCount][9] = {
		{"#........", "##.......", "#+#......", "#++#.....", "#+++#....",
		 "#++++#...", "#++#####.", "#+#......", "##......."},
		{".........", "...#.....", "..##.....", ".#+######", "#+++++++#",
		 ".#+######", "..##.....", "...#.....", "........."},
		{".........", ".....#...", ".....##..", "######+#.", "#+++++++#",
		 "######+#.", ".....##..", ".....#...", "........."},
		{".........", "..#...#..", ".##...##.", "#+#####+#", "#+++++++#",
		 "#+#####+#", ".##...##.", "..#...#..", "........."}
	};
	size = Common::Point(9, 9);
	hotspot = kind == kNormal ? Common::Point(0, 0) : Common::Point(4, 4);
	pixels.resize(81);
	for (int y = 0; y < size.y; ++y) {
		for (int x = 0; x < size.x; ++x) {
			const char pixel = shapes[kind][y][x];
			pixels[y * size.x + x] = pixel == '.' ? 0 :
				(pixel == '#' ? kCursorFormat.RGBToColor(0, 0, 0) : kCursorFormat.RGBToColor(255, 255, 255));
		}
	}
}

PanoramaMouse::PanoramaMouse(const Common::Rect &viewport) : _viewport(viewport) {}

PanoramaMouse::~PanoramaMouse() {
	if (_visible) {
		CursorMan.showMouse(false);
		CursorMan.popCursor();
	}
}

uint PanoramaMouse::load(Common::FSDirectory &data) {
	static const char *const files[] = {
		"BDAHLIA/INTERFAC/MOUSE/MOUSE23.BBM",
		"BDAHLIA/INTERFAC/MOUSE/MOUSE1.BBM",
		"BDAHLIA/INTERFAC/MOUSE/MOUSE2.BBM"
	};

	uint count = 0;
	for (uint i = 0; i < ARRAYSIZE(files); ++i) {
		Common::File file;
		if (file.open(files[i], data) && _images[i].load(file))
			++count;
		else
			_images[i].makeFallback(static_cast<CursorKind>(i));
	}
	_images[kDrag].makeFallback(kDrag);
	return count;
}

void PanoramaMouse::show(const Common::Point &position) {
	_position = position;
	const CursorImage &image = _images[kNormal];
	CursorMan.pushCursor(image.pixels.data(), image.size.x, image.size.y, image.hotspot.x, image.hotspot.y, 0, &kCursorFormat);
	_cursor = kNormal;
	_visible = true;
	refreshCursor();
	CursorMan.showMouse(true);
}

int PanoramaMouse::edgeDirection() const {
	if (!_viewport.contains(_position))
		return 0;
	if (_position.x < _viewport.left + kEdgeWidth)
		return -1;
	if (_position.x >= _viewport.right - kEdgeWidth)
		return 1;
	return 0;
}

void PanoramaMouse::resetPress(const Common::Point &position) {
	_position = position;
	_press = kReleased;
	_clickCandidate = false;
	_fraction = 0;
	refreshCursor();
}

void PanoramaMouse::refreshCursor() {
	if (!_visible)
		return;
	const int edge = edgeDirection();
	const CursorKind kind = _press == kDragged ? kDrag : edge < 0 ? kLeft : edge > 0 ? kRight : kNormal;
	if (kind == _cursor)
		return;
	_cursor = kind;
	const CursorImage &image = _images[kind];
	CursorMan.replaceCursor(image.pixels.data(), image.size.x, image.size.y, image.hotspot.x, image.hotspot.y, 0, &kCursorFormat);
}

int PanoramaMouse::handleEvent(const Common::Event &event, bool &cursorDirty, bool &clicked) {
	int pan = 0;
	clicked = false;
	switch (event.type) {
	case Common::EVENT_LBUTTONDOWN:
		_position = event.mouse;
		_press = kReleased;
		_clickCandidate = false;
		if (_viewport.contains(_position)) {
			_press = edgeDirection() ? kEdgePressed : kDragged;
			_pressPosition = _position;
			_clickCandidate = _press == kDragged;
			_fraction = 0;
		}
		break;
	case Common::EVENT_LBUTTONUP:
		_position = event.mouse;
		clicked = _clickCandidate && _viewport.contains(_position) && !edgeDirection() &&
		          ABS(_position.x - _pressPosition.x) <= 4 && ABS(_position.y - _pressPosition.y) <= 4;
		_clickCandidate = false;
		_press = kReleased;
		_fraction = 0;
		break;
	case Common::EVENT_MOUSEMOVE:
		if (!_viewport.contains(event.mouse) || ABS(event.mouse.x - _pressPosition.x) > 4 ||
		    ABS(event.mouse.y - _pressPosition.y) > 4)
			_clickCandidate = false;
		if (_press == kDragged)
			pan = _position.x - event.mouse.x;
		_position = event.mouse;
		break;
	case Common::EVENT_FOCUS_LOST:
		resetPress(Common::Point(-1, -1));
		break;
	default:
		return 0;
	}
	refreshCursor();
	cursorDirty = _visible;
	return pan;
}

int PanoramaMouse::advance(uint32 elapsedMillis) {
	const int direction = _press == kEdgePressed ? edgeDirection() : 0;
	if (!direction) {
		_fraction = 0;
		return 0;
	}
	const int displacement = direction * kEdgePixelsPerSecond * static_cast<int>(MIN<uint32>(elapsedMillis, 50)) + _fraction;
	_fraction = displacement % 1000;
	return displacement / 1000;
}

} // namespace BlackDahlia
