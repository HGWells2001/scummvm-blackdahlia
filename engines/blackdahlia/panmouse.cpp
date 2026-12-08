/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/panmouse.h"

#include "common/endian.h"
#include "common/events.h"
#include "common/file.h"
#include "common/fs.h"
#include "common/system.h"
#include "graphics/cursorman.h"
#include "graphics/pixelformat.h"

namespace BlackDahlia {

static constexpr int kEdgeWidth = 32;
static constexpr int kEdgePixelsPerSecond = 320;
static constexpr int kTurnPixelsPerSecondPerMousePixel = 12;
static constexpr uint32 kSpinInterval = 3000;
static constexpr Graphics::PixelFormat kCursorFormat = Graphics::PixelFormat::createFormatRGBA32();

bool PanoramaMouse::CursorImage::load(Common::SeekableReadStream &input, uint frameCount) {
	// Chunky PBM bitmaps use word-padded rows, optionally with ByteRun1.
	if (input.size() < 12 || input.readUint32BE() != MKTAG('F', 'O', 'R', 'M'))
		return false;
	const uint32 formSize = input.readUint32BE();
	if (formSize < 4 || formSize > input.size() - 8 || input.readUint32BE() != MKTAG('P', 'B', 'M', ' '))
		return false;

	const int64 end = static_cast<int64>(formSize) + 8;
	Common::Point dimensions;
	Common::Point anchor(-1, -1);
	uint16 transparent = 0;
	byte compression = 0;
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
			    header[8] != 8 || header[9] != 2 || header[10] > 1)
				return false;
			const uint16 width = READ_BE_UINT16(header);
			const uint16 height = READ_BE_UINT16(header + 2);
			transparent = READ_BE_UINT16(header + 12);
			compression = header[10];
			if (!frameCount || frameCount > 15 || !width || width > 64 * frameCount || width % frameCount ||
			    !height || height > 64 || transparent > 255)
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
	if (!dimensions.x || !hasPalette || body < 0 || (!compression && bodySize != pitch * dimensions.y) ||
	    anchor.x < 0 || anchor.x >= dimensions.x || anchor.y < 0 || anchor.y >= dimensions.y ||
	    !input.seek(body))
		return false;

	Common::Array<uint32> decoded;
	decoded.resize(dimensions.x * dimensions.y);
	Common::Array<byte> row;
	row.resize(pitch);
	const uint frameWidth = dimensions.x / frameCount;
	for (int y = 0; y < dimensions.y; ++y) {
		if (!compression) {
			if (input.read(row.data(), pitch) != pitch)
				return false;
		} else {
			uint x = 0;
			while (x < pitch) {
				if (input.pos() >= body + bodySize)
					return false;
				const int count = input.readSByte();
				if (count == -128)
					continue;
				const uint length = count < 0 ? 1 - count : count + 1;
				if (length > pitch - x || input.pos() + (count < 0 ? 1 : length) > body + bodySize)
					return false;
				if (count < 0) {
					const byte value = input.readByte();
					memset(row.data() + x, value, length);
				} else if (input.read(row.data() + x, length) != length)
					return false;
				x += length;
			}
		}
		for (int x = 0; x < dimensions.x; ++x) {
			const byte color = row[x];
			const byte *rgb = palette + 3 * color;
			const uint destination = (x / frameWidth * dimensions.y + y) * frameWidth + x % frameWidth;
			decoded[destination] = color == transparent ? 0 : kCursorFormat.RGBToColor(rgb[0], rgb[1], rgb[2]);
		}
	}
	pixels = Common::move(decoded);
	size = dimensions;
	size.x = frameWidth;
	frames = frameCount;
	frameMillis = 50;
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

PanoramaMouse::PanoramaMouse(const Common::Rect &viewport, bool holdToTurn) : _viewport(viewport), _holdToTurn(holdToTurn) {}

ScriptMouse::ScriptMouse(Common::FSDirectory &data) : _data(data), _wasVisible(CursorMan.isVisible()) {}

ScriptMouse::~ScriptMouse() {
	if (_pushed) {
		CursorMan.popCursor();
		CursorMan.showMouse(_wasVisible);
	}
}

bool ScriptMouse::select(uint id) {
	// Native cursor slots 0 and 9 exchange the numbered bitmap names.
	if (id == _customId && !_images[24].pixels.empty())
		return showResource(24);
	return id <= 23 ? showResource(id == 0 ? 9 : id == 9 ? 0 : id) : showDefault();
}

bool ScriptMouse::showDefault() {
	return showResource(23);
}

bool ScriptMouse::loadCustom(uint id, Common::SeekableReadStream &file) {
	if (id < 24 || !_images[24].load(file))
		return false;
	installCustom(id);
	return true;
}

bool ScriptMouse::loadCustomAnimation(uint id, const Common::Array<Graphics::ManagedSurface> &frames,
                                      const byte *palette, byte transparent, uint frameMillis) {
	if (id < 24 || frames.empty() || !frameMillis)
		return false;
	const int width = frames.front().w;
	const int height = frames.front().h;
	PanoramaMouse::CursorImage image;
	image.size = Common::Point(width, height);
	image.hotspot = Common::Point(width / 2, height / 2);
	image.frames = frames.size();
	image.frameMillis = frameMillis;
	image.pixels.resize(width * height * frames.size());
	auto *dest = image.pixels.data();
	for (const auto &frame : frames) {
		if (frame.w != width || frame.h != height || frame.format.bytesPerPixel != 1)
			return false;
		for (int y = 0; y < height; ++y) {
			const auto *row = static_cast<const byte *>(frame.getBasePtr(0, y));
			for (int x = 0; x < width; ++x) {
				const byte color = row[x];
				const auto *rgb = palette + 3 * color;
				*dest++ = color == transparent ? 0 : kCursorFormat.RGBToColor(rgb[0], rgb[1], rgb[2]);
			}
		}
	}
	_images[24] = Common::move(image);
	installCustom(id);
	return true;
}

void ScriptMouse::installCustom(uint id) {
	_customId = id;
	if (_resource == 24 && _pushed) {
		_frame = 0;
		_animationStart = 0;
		present();
	}
}

bool PanoramaMouse::CursorImage::loadResource(Common::FSDirectory &data, uint resource) {
	Common::File file;
	if (!file.open(Common::Path(Common::String::format("BDAHLIA/INTERFAC/MOUSE/MOUSE%u.BBM", resource)), data) ||
	    !load(file, resource == 0 || resource == 9 ? 15 : 1))
		return false;

	// The native setup overrides the BBM GRAB coordinates for script cursors.
	hotspot = Common::Point(size.x / 2, size.y / 2);
	if (resource == 0)
		hotspot = Common::Point(0, 0);
	else if (resource == 9 || resource == 10)
		hotspot.y = 0;
	else if (resource <= 8) {
		static const int x[] = {0, 0, -2, -1, -1, 0, -2, 0, -2};
		static const int y[] = {0, -1, -1, 0, -2, 0, 0, -2, -2};
		hotspot.x = x[resource] == -1 ? size.x / 2 : x[resource] == -2 ? size.x : 0;
		hotspot.y = y[resource] == -1 ? size.y / 2 : y[resource] == -2 ? size.y : 0;
	}
	return true;
}

bool ScriptMouse::showResource(uint resource) {
	if (_resource == resource) {
		CursorMan.showMouse(true);
		return true;
	}
	auto &image = _images[resource];
	if (image.pixels.empty() && !image.loadResource(_data, resource))
		return false;
	_frame = 0;
	_animationStart = 0;
	_resource = resource;
	if (!_pushed)
		CursorMan.pushCursor(image.pixels.data(), image.size.x, image.size.y, image.hotspot.x, image.hotspot.y, 0, &kCursorFormat);
	else
		present();
	_pushed = true;
	CursorMan.showMouse(true);
	return true;
}

void ScriptMouse::setLabel(const Graphics::Surface *label) {
	if (_label.empty() && !label)
		return;
	_label.set(label);
	if (_pushed)
		present();
}

void CursorLabel::set(const Graphics::Surface *label) {
	if (label)
		_label.copyFrom(*label);
	else
		_label.free();
}

void CursorLabel::present(const uint32 *pixels, const Common::Point &size, const Common::Point &hotspot, bool visible) {
	if (!visible || empty()) {
		CursorMan.replaceCursor(pixels, size.x, size.y, hotspot.x, hotspot.y, 0, &kCursorFormat);
		return;
	}
	const int width = MAX<int>(size.x, _label.w);
	const int height = size.y + _label.h;
	_cursor.create(width, height, kCursorFormat);
	_cursor.clear(0);
	_cursor.copyRectToSurface(pixels, size.x * sizeof(*pixels), 0, 0, size.x, size.y);
	_cursor.copyRectToSurface(_label.getPixels(), _label.pitch, 0, size.y, _label.w, _label.h);
	// SDL's color key ignores alpha and would also erase the black lettering.
	Common::Array<byte> mask;
	mask.resize(width * height);
	for (int y = 0; y < height; ++y) {
		const auto *row = static_cast<const uint32 *>(_cursor.getBasePtr(0, y));
		for (int x = 0; x < width; ++x)
			mask[y * width + x] = row[x] ? kCursorMaskOpaque : kCursorMaskTransparent;
	}
	CursorMan.replaceCursor(*_cursor.surfacePtr(), hotspot.x, hotspot.y, 0, mask.data());
}

void ScriptMouse::present() {
	const auto &image = _images[_resource];
	const uint32 *pixels = image.pixels.data() + _frame * image.size.x * image.size.y;
	_label.present(pixels, image.size, image.hotspot, true);
}

void ScriptMouse::advance(uint32 now) {
	if (!_pushed || _images[_resource].frames == 1)
		return;
	if (!_animationStart)
		_animationStart = now;
	const auto &image = _images[_resource];
	const uint frame = ((now - _animationStart) / image.frameMillis) % image.frames;
	if (frame != _frame) {
		_frame = frame;
		present();
	}
}

PanoramaMouse::~PanoramaMouse() {
	if (_visible) {
		CursorMan.showMouse(false);
		CursorMan.popCursor();
	}
}

uint PanoramaMouse::load(Common::FSDirectory &data) {
	_data = &data;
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
	_images[kHotspot].makeFallback(kNormal);
	return count;
}

void PanoramaMouse::show(const Common::Point &position) {
	_position = position;
	const CursorImage &image = _images[kNormal];
	CursorMan.pushCursor(image.pixels.data(), image.size.x, image.size.y, image.hotspot.x, image.hotspot.y, 0, &kCursorFormat);
	_cursor = &image;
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
	_fraction = 0;
	_hotspot = -1;
	_dragResource = -1;
	_spinCrossings = 0;
	_spinDirection = 0;
	refreshCursor();
	if (_visible)
		CursorMan.showMouse(true);
}

bool PanoramaMouse::setHotspot(int cursor) {
	_hotspot = cursor;
	return refreshCursor();
}

bool PanoramaMouse::setLabel(const Graphics::Surface *label) {
	if (_label.empty() && !label)
		return false;
	_label.set(label);
	return refreshCursor(true);
}

bool PanoramaMouse::refreshCursor(bool labelChanged) {
	if (!_visible)
		return false;
	const int edge = edgeDirection();
	const CursorImage *image = &_images[kNormal];
	int resource = -1;
	bool labelVisible = false;
	if (_press == kDragged) {
		image = &_images[_holdToTurn ? kNormal : kDrag];
		resource = _dragResource;
	} else if (_hotspot >= 0 && _viewport.contains(_position) && _press != kEdgePressed) {
		image = &_images[kHotspot];
		resource = _hotspot == 0 ? 9 : _hotspot == 9 ? 0 : _hotspot;
		labelVisible = !_label.empty();
	} else if (edge) {
		image = &_images[edge < 0 ? kLeft : kRight];
	}
	if (_data && resource >= 0 && resource < int(ARRAYSIZE(_scriptImages))) {
		auto &script = _scriptImages[resource];
		if (!script.pixels.empty() || script.loadResource(*_data, resource))
			image = &script;
	}
	const bool imageChanged = image != _cursor;
	if (!imageChanged && labelVisible == _labelVisible && !(labelChanged && labelVisible))
		return false;
	_cursor = image;
	_labelVisible = labelVisible;
	if (imageChanged) {
		_animationStart = 0;
		_frame = 0;
	}
	presentCursor();
	return true;
}

void PanoramaMouse::presentCursor() {
	const auto &image = *_cursor;
	const auto *pixels = image.pixels.data() + _frame * image.size.x * image.size.y;
	_label.present(pixels, image.size, image.hotspot, _labelVisible);
}

bool PanoramaMouse::animate(uint32 now) {
	if (!_visible || _cursor->frames == 1)
		return false;
	if (!_animationStart)
		_animationStart = now;
	const uint frame = ((now - _animationStart) / 50) % _cursor->frames;
	if (frame == _frame)
		return false;
	_frame = frame;
	presentCursor();
	return true;
}

Common::Point PanoramaMouse::handleEvent(const Common::Event &event, bool &cursorDirty, bool &clicked) {
	Common::Point pan;
	clicked = false;
	switch (event.type) {
	case Common::EVENT_LBUTTONDOWN:
		_position = event.mouse;
		_press = kReleased;
		_spinCrossings = 0;
		_spinDirection = 0;
		if (_viewport.contains(_position)) {
			_press = edgeDirection() && _hotspot < 0 ? kEdgePressed : kPressed;
			_pressPosition = _position;
			_fraction = 0;
		}
		break;
	case Common::EVENT_LBUTTONUP:
		_position = event.mouse;
		clicked = _press == kPressed && _viewport.contains(_position) &&
		          ABS(_position.x - _pressPosition.x) <= 4 && ABS(_position.y - _pressPosition.y) <= 4;
		_press = kReleased;
		_dragResource = -1;
		_fraction = 0;
		break;
	case Common::EVENT_MOUSEMOVE:
		if (_press == kPressed &&
		    (!_viewport.contains(event.mouse) || ABS(event.mouse.x - _pressPosition.x) > 4 ||
		     ABS(event.mouse.y - _pressPosition.y) > 4)) {
			_press = kDragged;
			_position = _pressPosition;
		}
		if (_press == kDragged) {
			pan = _position - event.mouse;
			const int turn = _holdToTurn ? event.mouse.x - _pressPosition.x : pan.x;
			if (pan.y < 0)
				_dragResource = turn < 0 ? 19 : turn > 0 ? 21 : 15;
			else if (pan.y > 0)
				_dragResource = turn < 0 ? 20 : turn > 0 ? 22 : 16;
			else if (turn)
				_dragResource = turn < 0 ? 17 : 18;
			else if (_holdToTurn)
				_dragResource = -1;
			if (_holdToTurn)
				pan.x = 0;
		}
		_position = event.mouse;
		break;
	case Common::EVENT_FOCUS_LOST:
		resetPress(Common::Point(-1, -1));
		break;
	default:
		return pan;
	}
	refreshCursor();
	cursorDirty |= _visible;
	return pan;
}

int PanoramaMouse::advance(uint32 elapsedMillis) {
	int speed = 0;
	if (_press == kEdgePressed)
		speed = edgeDirection() * kEdgePixelsPerSecond;
	else if (_press == kDragged && _holdToTurn)
		speed = (_position.x - _pressPosition.x) * kTurnPixelsPerSecondPerMousePixel;
	if (!speed) {
		_fraction = 0;
		return 0;
	}
	const int displacement = speed * static_cast<int>(MIN<uint32>(elapsedMillis, 50)) + _fraction;
	_fraction = displacement % 1000;
	return displacement / 1000;
}

bool PanoramaMouse::crossedSpinThreshold(int column, int displacement, int width, uint32 now) {
	if (_press != kDragged || !_holdToTurn || !displacement)
		return false;
	const int direction = displacement < 0 ? -1 : 1;
	if (direction != _spinDirection) {
		_spinDirection = direction;
		_spinCrossings = 0;
	}
	const int next = column + displacement;
	if (next >= 0 && next < width)
		return false;
	// The first crossing starts the clock. Three more fast crossings in
	// the same direction trigger JPSPINEE in the Windows mouse handler.
	if (_spinCrossings && now - _spinLastCrossing >= kSpinInterval)
		_spinCrossings = 0;
	_spinLastCrossing = now;
	return ++_spinCrossings == 4;
}

} // namespace BlackDahlia
