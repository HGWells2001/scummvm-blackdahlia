/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_AGES_H
#define BLACKDAHLIA_AGES_H

#include "common/array.h"
#include "common/str.h"

namespace Common {
class SeekableReadStream;
}

namespace BlackDahlia {

struct AgesScript {
	Common::Array<Common::String> symbols;
	Common::Array<Common::String> resources;
	Common::Array<Common::String> literals;

	bool load(Common::SeekableReadStream &input);
};

} // namespace BlackDahlia

#endif
