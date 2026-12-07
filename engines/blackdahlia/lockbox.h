/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_LOCKBOX_H
#define BLACKDAHLIA_LOCKBOX_H

#include "common/rect.h"
#include "common/util.h"

#include <initializer_list>

namespace BlackDahlia {

// Original P14 placement and movement tables at 0x497780 and 0x49795c.
struct LockboxAnimation {
	Common::Point origin;
	int first, count;
	Common::Point travel;
};

static const LockboxAnimation kLockboxAnimations[] = {
	{{112,161}, 0,3,{20,0}}, {{112,161}, 3,4,{0,-80}}, {{68,246}, 7,4,{20,0}},
	{{68,246},11,5,{-77,-65}}, {{198,232},16,3,{30,14}}, {{178,326},19,3,{-28,7}},
	{{289,309},22,3,{-21,5}}, {{234,202},25,6,{-114,23}}, {{233,214},31,3,{-15,4}},
	{{289,326},34,3,{0,-20}}, {{234,202},37,6,{-114,23}}, {{112,161},43,4,{0,-80}},
	{{144,6},47,4,{0,17}}, {{112,161},51,4,{0,-80}}, {{234,202},55,4,{-40,35}},
	{{234,202},59,4,{-40,35}}, {{392,38},63,2,{0,20}}
};

struct LockboxControl {
	Common::Point origin;
	int mask;
};

static const LockboxControl kLockboxControls[] = {
	{{113,243},0}, {{112,160},1}, {{144,312},2}, {{68,243},3}, {{213,327},4},
	{{178,332},5}, {{290,345},6}, {{315,310},7}, {{295,314},8}, {{112,160},1},
	{{305,202},9}, {{248,214},10}, {{233,217},11}, {{211,241},12}, {{209,257},13},
	{{144,6},14}, {{144,21},15}, {{395,41},16}
};

class LockboxMechanism {
public:
	bool enabled(int control) const { return (_enabled & (1U << control)) != 0; }
	bool solved() const { return _solved; }
	bool latchBlocked() const { return !_parts[5]; }
	int wheelFrame() const { return _wheelFrame; }

	struct Movement {
		int animation;
		bool reverse;
	};

	Movement movement(int control, int horizontal) const {
		static const Movement movements[] = {
			{1,false}, {1,true}, {3,false}, {3,true}, {5,false}, {5,true},
			{9,false}, {6,false}, {6,true}, {0,false}, {7,false}, {8,false},
			{8,true}, {4,false}, {4,true}, {12,false}, {12,true}, {16,false}
		};
		Movement result = movements[control];
		if (control == 0 || control == 1)
			result.animation = !_parts[2] ? 1 : _parts[3] ? 13 : 11;
		if (control == 10 || (control == 11 && horizontal >= 0 && !_parts[6])) {
			result.animation = _parts[5] ? (_parts[4] ? 14 : 7) : (_parts[4] ? 15 : 10);
			result.reverse = control == 11;
		}
		return result;
	}

	int travelFrames(Movement motion, Common::Point delta) const {
		const auto &animation = kLockboxAnimations[motion.animation];
		const Common::Point axis = animation.travel;
		const int distance = (axis.x > 0 ? delta.x : axis.x < 0 ? -delta.x : 0) +
		                     (axis.y > 0 ? delta.y : axis.y < 0 ? -delta.y : 0);
		int frame = (motion.reverse ? -distance : distance) /
		            ((ABS(axis.x) + ABS(axis.y)) / animation.count);
		if (!motion.reverse && !_parts[12] &&
		    (motion.animation == 1 || motion.animation == 11 || motion.animation == 13))
			frame = MIN(frame, 1);
		if (motion.animation == 9 && latchBlocked())
			frame = MIN(frame, 1);
		return frame;
	}

	void spin(int steps) {
		if (!steps)
			return;
		const int previous = _wheel;
		_wheel = CLIP(_wheel + steps, -7, 7);
		if (_wheel != previous)
			_wheelFrame ^= 1;
		if (ABS(_wheel) >= 4)
			_wheelLatch = true;
	}

	// The wheel moves the two spring-loaded parts at opposite stops.
	Movement settleWheel() {
		Movement automatic = {-1, false};
		if (_wheelLatch && _parts[0] && _wheel >= 5) {
			_wheelLatch = false;
			if (!_parts[12] && !_parts[1]) {
				_parts[0] = false;
				set({9,14}, {0});
				automatic = {0, true};
			}
		} else if (_wheelLatch && !_parts[2] && _wheel <= -5) {
			_wheelLatch = false;
			if (_parts[12] && _parts[1]) {
				_parts[2] = true;
				set({2}, {});
				automatic = {2, false};
			}
		}
		if (ABS(_wheel) < 5)
			_wheelLatch = false;
		return automatic;
	}

	// Hotspot transitions from the jump table at 0x41f2f4.
	void finish(int control, Movement motion) {
		_parts[motion.animation] = !_parts[motion.animation];
		switch (control) {
		case 0:
			set({1}, {0});
			if (_parts[12] && _parts[3] && !_parts[5])
				set({3}, {});
			if (_parts[12] && !_parts[3] && _parts[2])
				set({2}, {});
			_parts[1] = _parts[11] = _parts[13] = true;
			break;
		case 1:
			set({0}, {1,2,3});
			_parts[1] = _parts[11] = _parts[13] = false;
			break;
		case 2: set({3,4}, {2}); _parts[3] = true; break;
		case 3: set({2}, {3,4}); _parts[3] = false; break;
		case 4: set({5,6,7}, {3,4}); _parts[5] = true; break;
		case 5:
			set({4}, {5,6,7});
			if (enabled(1))
				set({3}, {});
			_parts[5] = false;
			break;
		case 6: _solved = true; break;
		case 7: set({8}, {5,6,7,10}); _parts[6] = true; break;
		case 8:
			set({5,6,7}, {8});
			if (!_parts[7])
				set({10}, {});
			_parts[6] = false;
			break;
		case 9: set({0,15}, {9,14}); _parts[0] = true; break;
		case 10: set({11,13}, {10}); _parts[7] = _parts[10] = true; break;
		case 11:
			if (motion.animation == 8) {
				set({12}, {});
				_parts[8] = true;
			} else {
				set({10}, {});
				if (!_parts[4])
					set({13}, {});
				_parts[7] = _parts[10] = false;
			}
			set({}, {11});
			break;
		case 12: set({11}, {12}); _parts[8] = false; break;
		case 13: set({14}, {13}); _parts[4] = true; break;
		case 14: set({13}, {14}); _parts[4] = false; break;
		case 15: set({16}, {15}); _parts[12] = true; break;
		case 16: set({15}, {16}); _parts[12] = false; break;
		default: break;
		}
	}

private:
	void set(std::initializer_list<int> on, std::initializer_list<int> off) {
		for (int control : on)
			_enabled |= 1U << control;
		for (int control : off)
			_enabled &= ~(1U << control);
	}

	uint32 _enabled = (1U << 9) | (1U << 10) | (1U << 13) | (1U << 17);
	bool _parts[17] = {};
	bool _solved = false, _wheelLatch = false;
	int _wheel = 0, _wheelFrame = 0;
};

} // namespace BlackDahlia

#endif
