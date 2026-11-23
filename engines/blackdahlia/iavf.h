/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_IAVF_H
#define BLACKDAHLIA_IAVF_H

#include "common/array.h"

namespace Common {
class SeekableReadStream;
}

namespace BlackDahlia {

struct IavfFrame {
	int64 offset;
	uint32 size;
	uint32 audioPosition;
};

struct IavfSegment {
	Common::Array<byte> setup;
	Common::Array<IavfFrame> frames;

	Common::SeekableReadStream *openSmacker(Common::SeekableReadStream &input) const;
};

struct IavfMovie {
	Common::Array<IavfSegment> segments;
	Common::Array<byte> audio;
	uint16 sampleRate = 0;
	byte channels = 0;
	byte bits = 0;

	uint32 toMilliseconds(uint32 audioPosition) const;
	bool load(Common::SeekableReadStream &input);
};

} // namespace BlackDahlia

#endif
