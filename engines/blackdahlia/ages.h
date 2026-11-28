/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_AGES_H
#define BLACKDAHLIA_AGES_H

#include "common/array.h"
#include "common/hashmap.h"
#include "common/rect.h"
#include "common/str.h"

namespace Common {
class SeekableReadStream;
}

namespace BlackDahlia {

struct AgesInstruction {
	byte opcode;
	uint16 offset;
	uint16 end;
	uint16 branches[2];
};

using AgesFlags = Common::HashMap<uint16, bool>;

struct AgesEvent {
	byte kind;
	uint16 offset;
	uint16 body;
	uint16 end;
	Common::Array<AgesInstruction> instructions;
};

struct AgesBlock {
	byte kind;
	Common::String name;
	Common::String media;
	uint16 offset;
	uint16 body;
	uint16 end;
	Common::Array<AgesEvent> events;
};

struct AgesViewLink {
	const AgesBlock *target;
	Common::String script;
	Common::String entry;
	Common::Rect region;
	Common::Array<Common::String> transitionMovies;
	bool previewOnly;
};

struct AgesScript {
	Common::Array<Common::String> symbols;
	Common::Array<Common::String> resources;
	Common::Array<AgesBlock> blocks;

	bool load(Common::SeekableReadStream &input);
	bool executeStartup(AgesFlags &flags, Common::String &script, Common::String &entry) const;
	const AgesBlock *getInitialView(const Common::String &entry) const;
	Common::Array<AgesViewLink> getLinkedViews(const AgesBlock &view, const AgesFlags *flags = nullptr) const;

private:
	Common::Array<byte> _bytes;
	uint32 _literalStart = 0;
	uint32 _codeStart = 0;
};

} // namespace BlackDahlia

#endif
