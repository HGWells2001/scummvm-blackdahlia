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
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef BLACKDAHLIA_VAULTLOCK_H
#define BLACKDAHLIA_VAULTLOCK_H

#include "common/scummsys.h"

namespace BlackDahlia {

class VaultLock {
public:
	enum Direction { kUp, kDown, kLeft, kRight };
	static constexpr int kBars = 8;
	static constexpr int kFrames = 118;
	static constexpr int kSteps = 4;
	static constexpr int kCenter = 90;

	struct Rule {
		byte opens[kSteps];
		byte closes[kSteps];
	};

	explicit VaultLock(const Rule (&rules)[kBars]) : _rules(rules) {}

	byte frame() const { return _frame; }
	bool isOpen(int bar) const { return (_closed & (1U << bar)) == 0; }
	bool solved() const { return _closed == 0; }

	bool move(Direction direction, byte &changed, bool &detent) {
		changed = 0;
		detent = false;
		const byte next = neighbor(_frame, direction);
		if (!next)
			return false;
		_frame = next;
		detent = _frame == 109 || _frame == kCenter || (_frame <= 71 && _frame % 10 == 1);
		if (!detent || _history[kSteps - 1] == _frame)
			return true;
		for (int i = 0; i + 1 < kSteps; ++i)
			_history[i] = _history[i + 1];
		_history[kSteps - 1] = _frame;
		for (int bar = 0; bar < kBars; ++bar) {
			const auto &pattern = isOpen(bar) ? _rules[bar].closes : _rules[bar].opens;
			bool match = true;
			for (int i = 0; i < kSteps; ++i)
				match = match && (!pattern[i] || pattern[i] == _history[i]);
			if (match)
				changed |= 1U << bar;
		}
		_closed ^= changed;
		return true;
	}

private:
	static byte neighbor(byte frame, Direction direction) {
		// Native junctions at 0x4984a8, indexed by the frames at 0x4985a8.
		struct Junction {
			byte frame, exits[4];
		};
		static const Junction junctions[] = {
			{1, {0, 80, 2, 0}}, {11, {0, 100, 12, 10}}, {21, {0, 22, 0, 20}},
			{31, {30, 32, 0, 81}}, {41, {40, 0, 0, 42}}, {51, {118, 0, 50, 52}},
			{61, {62, 0, 60, 0}}, {71, {72, 70, 99, 0}}, {80, {1, 79, 0, 0}},
			{90, {108, 110, 89, 91}}, {108, {107, 90, 0, 0}}, {110, {90, 111, 0, 0}},
			{100, {11, 101, 0, 0}}, {81, {0, 0, 31, 82}}, {118, {117, 51, 0, 0}},
			{99, {0, 0, 98, 71}}
		};
		for (const auto &junction : junctions) {
			if (frame == junction.frame)
				return junction.exits[direction];
		}
		struct Run {
			byte start, end;
			int8 offsets[4];
		};
		static const Run runs[] = {
			{1, 20, {0, 0, 1, -1}}, {21, 40, {-1, 1, 0, 0}}, {41, 60, {0, 0, -1, 1}},
			{61, 80, {1, -1, 0, 0}}, {81, 99, {0, 0, -1, 1}}, {100, 118, {-1, 1, 0, 0}}
		};
		for (const auto &run : runs) {
			if (frame >= run.start && frame <= run.end)
				return run.offsets[direction] ? frame + run.offsets[direction] : 0;
		}
		return 0;
	}

	const Rule (&_rules)[kBars];
	byte _frame = kCenter;
	byte _closed = 0xff;
	byte _history[kSteps] = {0, 0, 0, kCenter};
};

} // namespace BlackDahlia

#endif
