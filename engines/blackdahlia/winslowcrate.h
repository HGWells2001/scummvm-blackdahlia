/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * ScummVM is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with ScummVM.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef BLACKDAHLIA_WINSLOWCRATE_H
#define BLACKDAHLIA_WINSLOWCRATE_H

#include "common/array.h"
#include "common/rect.h"

namespace BlackDahlia {

// Coordinates in the 600x450 crate picture, before centering on the screen.
class WinslowCrate {
public:
	enum Hotspot {
		kShortPin, kLongPin, kHandle, kPlate, kSlide, kUpperLatch, kLowerLatch,
		kTopHole, kUpperRightHole, kShortPinSeat, kLongPinSeat, kFrontHole,
		kLowerRightHole, kBelowSlide, kAboveSlide, kLeftHole, kLeftRightHole,
		kLeftPlateSeat, kFrontPlateSeat, kLid, kHotspotCount
	};
	enum View { kExterior, kCompartments, kBottles };
	enum Sound { kNoSound, kPin, kMetal, kSlideSound };

	struct Shape {
		Common::Point origin;
		byte mask;
		bool extra;
	};

	WinslowCrate() {
		static const int16 coordinates[kHotspotCount][2] = {
			{444, 55}, {496, 334}, {26, 193}, {56, 172}, {476, 313},
			{407, 53}, {474, 112}, {450, 102}, {538, 77}, {440, 56},
			{477, 298}, {467, 240}, {552, 212}, {495, 321}, {509, 211},
			{56, 188}, {81, 236}, {56, 172}, {443, 195}, {147, 84}
		};
		for (int i = 0; i < kHotspotCount; ++i)
			_shapes[i] = {{coordinates[i][0], coordinates[i][1]}, byte(i), false};
	}

	View view() const { return _view; }
	int heldPart() const { return _held; }
	bool solved() const {
		return !_upperDown && _lowerUp && _position[kPlate] == kFrontPlateSeat &&
		       _position[kHandle] == kFrontHole;
	}
	const Shape &shape(int i) const { return _shapes[i]; }

	bool enabled(int h) const {
		switch (h) {
		case kShortPin: return true;
		case kLongPin: return _slideDown || _position[kLongPin] != kAboveSlide;
		case kHandle: return _examined;
		case kPlate: return _examined && _position[kHandle] != kLeftHole &&
		                    (_position[kPlate] == kLeftPlateSeat ||
		                     (!_upperDown && _lowerUp && _position[kShortPin] != kFrontHole));
		case kSlide: return !_upperDown && _lowerUp &&
		                    (_position[kLongPin] == kAboveSlide || !_slideDown) &&
		                    _position[kShortPin] != kBelowSlide && _position[kHandle] != kFrontHole;
		case kUpperLatch: return !_lowerUp && _position[kHandle] != kTopHole &&
		                         (_position[kShortPin] != kShortPinSeat || _held == kShortPin);
		case kLowerLatch: return !_upperDown && _position[kShortPin] != kShortPinSeat &&
		                         _position[kLongPin] != kLongPinSeat;
		case kLid: return _lidAvailable && _held < 0;
		default: return accepts(h);
		}
	}

	Sound click(int h, Common::Array<byte> &patches) {
		patches.clear();
		if (!enabled(h) || (_held >= 0 && h <= kLowerLatch))
			return kNoSound;
		if (h <= kPlate) {
			_held = h;
			patches.push_back(removal(h));
			return kPin;
		}
		if (h >= kTopHole && h <= kFrontPlateSeat) {
			place(h, patches);
			return kPin;
		}
		switch (h) {
		case kSlide:
			_slideDown = !_slideDown;
			_shapes[kSlide].origin = _slideDown ? Common::Point(477, 298) : Common::Point(491, 209);
			patches.push_back(_slideDown ? 48 : 20);
			patches.push_back(_slideDown ? 35 : 9);
			return kSlideSound;
		case kUpperLatch:
			_upperDown = !_upperDown;
			_lidAvailable = true;
			_shapes[kUpperLatch] = _upperDown ? Shape{{492, 106}, 0, true} : Shape{{403, 49}, kUpperLatch, false};
			patches.push_back(_upperDown ? 54 : 58);
			if (_upperDown) {
				patches.push_back(_position[kShortPin] == kTopHole ? 27 : 0);
				patches.push_back(_position[kLongPin] == kUpperRightHole ? 30 : 3);
			} else if (!_lowerUp) {
				patches.push_back(6);
				if (_position[kLongPin] == kLongPinSeat)
					patches.push_back(33);
				else if (_position[kLongPin] == kLowerRightHole)
					patches.push_back(46);
			}
			patches.push_back(_upperDown ? (_slideDown ? 53 : 36) : (_lowerUp ? 57 : 55));
			return kMetal;
		case kLowerLatch:
			_lowerUp = !_lowerUp;
			_shapes[kLowerLatch] = _lowerUp ? Shape{{350, 13}, 1, true} : Shape{{476, 107}, kLowerLatch, false};
			if (_lowerUp) {
				patches.push_back(7);
				if (_position[kLongPin] == kLowerRightHole)
					patches.push_back(46);
				patches.push_back(57);
			} else {
				patches.push_back(55);
				patches.push_back(58);
				patches.push_back(_slideDown ? 6 : 16);
				if (_slideDown && _position[kLongPin] == kLowerRightHole)
					patches.push_back(46);
			}
			return kMetal;
		case kLid:
			_view = kCompartments;
			_examined = true;
			return kMetal;
		default:
			return kNoSound;
		}
	}

	void closeInspection() { _view = kExterior; }
	void inspectCompartments() { _view = _view == kBottles ? kCompartments : kBottles; }

private:
	bool accepts(int h) const {
		if (_held < 0 || h < kTopHole || h > kFrontPlateSeat)
			return false;
		for (int part = kShortPin; part <= kPlate; ++part) {
			if (part != _held && _position[part] == h)
				return false;
		}
		switch (_held) {
		case kShortPin:
			return h == kTopHole || h == kShortPinSeat || h == kFrontHole ||
			       (h == kBelowSlide && !_slideDown && _lowerUp) ||
			       (h == kLeftHole && !_slideDown && _position[kHandle] != kLeftHole);
		case kLongPin:
			return h == kUpperRightHole || h == kLongPinSeat || h == kLowerRightHole ||
			       (_lowerUp && (h == kAboveSlide ||
			                     (h == kLeftRightHole && _position[kHandle] != kLeftHole)));
		case kHandle:
			return h == kTopHole || h == kLeftHole ||
			       (h == kFrontHole && _position[kPlate] == kFrontPlateSeat);
		case kPlate:
			return h == kLeftPlateSeat ||
			       (h == kFrontPlateSeat && !_upperDown && _lowerUp && !_slideDown && _position[kShortPin] != kFrontHole &&
			        _position[kHandle] != kFrontHole);
		default:
			return false;
		}
	}

	byte removal(int part) const {
		switch (_position[part]) {
		case kTopHole: return part == kShortPin ? 0 : (_upperDown ? 2 : 37);
		case kShortPinSeat: return _upperDown ? 5 : 4;
		case kUpperRightHole: return _upperDown ? 3 : 11;
		case kLongPinSeat: return _lowerUp ? 35 : 6;
		case kFrontHole:
			if (part == kShortPin)
				return _position[kPlate] == kFrontPlateSeat ? 13 : 12;
			return 9;
		case kLowerRightHole: return _upperDown ? 62 : (_lowerUp ? 18 : 63);
		case kBelowSlide: return 20;
		case kAboveSlide: return 21;
		case kLeftHole: return part == kShortPin ? 22 : 24;
		case kLeftRightHole: return 25;
		case kLeftPlateSeat: return 25;
		default: return 43;
		}
	}

	byte placement(int part, int socket) const {
		switch (socket) {
		case kTopHole: return part == kShortPin ? 27 : (_upperDown ? 29 : 28);
		case kUpperRightHole: return _upperDown ? 30 : 10;
		case kShortPinSeat: return _upperDown ? 32 : 31;
		case kLongPinSeat: return _lowerUp ? 34 : 33;
		case kFrontHole:
			if (part == kShortPin)
				return _position[kPlate] == kFrontPlateSeat ? 40 : 50;
			return 44;
		case kLowerRightHole: return _upperDown ? 38 : 46;
		case kBelowSlide: return 47;
		case kAboveSlide: return 48;
		case kLeftHole: return part == kShortPin ? 49 : 51;
		case kLeftRightHole: return 54;
		case kLeftPlateSeat: return 24;
		default: return 42;
		}
	}

	void place(int h, Common::Array<byte> &patches) {
		patches.push_back(placement(_held, h));
		if (_held == kHandle) {
			if (h == kLeftHole)
				_shapes[kHandle] = {{14, 193}, 4, true};
			else if (h == kTopHole)
				_shapes[kHandle] = {{455, 54}, 3, true};
			else
				_shapes[kHandle] = {{479, 235}, 2, false};
		} else if (_held == kPlate) {
			_shapes[kPlate] = h == kFrontPlateSeat ? Shape{{446, 209}, 17, false} :
			                                            Shape{{41, 168}, 3, false};
		} else {
			static const Common::Point pinSeats[] = {
				{450, 102}, {537, 81}, {437, 52}, {496, 334}, {467, 240},
				{551, 215}, {495, 322}, {511, 210}, {56, 193}, {86, 235}
			};
			_shapes[_held].origin = pinSeats[h - kTopHole];
		}
		_position[_held] = h;
		if (h == kAboveSlide)
			_lidAvailable = false;
		_held = -1;
		if (_position[kShortPin] == kShortPinSeat || _position[kLongPin] == kLongPinSeat)
			_lidAvailable = _examined || _upperDown;
	}

	Shape _shapes[kHotspotCount];
	int _position[4] = {kShortPinSeat, kLongPinSeat, kLeftHole, kLeftPlateSeat};
	int _held = -1;
	bool _slideDown = true;
	bool _upperDown = false;
	bool _lowerUp = false;
	bool _examined = false;
	bool _lidAvailable = false;
	View _view = kExterior;
};

} // namespace BlackDahlia

#endif
