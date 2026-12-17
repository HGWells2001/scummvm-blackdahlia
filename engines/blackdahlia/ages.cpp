/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/ages.h"

#include "common/algorithm.h"
#include "common/endian.h"
#include "common/stream.h"
#include "common/util.h"

namespace BlackDahlia {

namespace {

constexpr uint32 kHeaderSize = 0x79;
constexpr uint32 kMaxScriptSize = 4 * 1024 * 1024;
constexpr byte kDetailBlock = 0;
constexpr byte kMovieViewBlock = 1;
constexpr byte kNamedBlock = 2;
constexpr byte kViewBlock = 3;
constexpr byte kFixedViewBlock = 4;
constexpr byte kExternalBlock = 5;
constexpr byte kEventBlock = 6;
constexpr byte kIf = 0x0d;
constexpr byte kElseIf = 0x0e;
constexpr byte kElse = 0x0f;
constexpr byte kStartupAssignment = 0x10;
constexpr byte kScriptTransfer = 0x23;
constexpr byte kBlockTransfer = 0x15;
constexpr byte kMovieRecord = 0x1b;
constexpr byte kCall = 0x1e;
constexpr byte kChoice = 0x16;
constexpr byte kCallMenu = 0x18;
constexpr byte kTextPrompt = 0x19;
constexpr byte kCallDetail = 0x2a;
constexpr byte kBooleanPair = 0x33;
constexpr byte kBooleanNot = 0x34;
constexpr byte kAvailableChoices = 0x35;
constexpr byte kPreviousScript = 0x36;
constexpr byte kEndBlock = 0x38;
constexpr uint kEndRecordSize = 7;
constexpr uint kInstructionHeaderSize = 3;
constexpr uint kMaxExpressionDepth = 64;

struct StringTable {
	uint32 offset;
	uint32 size;
	uint32 textSize;
	uint16 count;
};

bool readString(const byte *text, uint32 size, uint32 offset, Common::String &string) {
	if (offset >= size)
		return false;
	const char *start = reinterpret_cast<const char *>(text + offset);
	const char *end = static_cast<const char *>(memchr(start, 0, size - offset));
	if (!end)
		return false;
	string = Common::String(start, end);
	return true;
}

bool readTable(const Common::Array<byte> &bytes, const StringTable &table,
               Common::Array<Common::String> &strings) {
	if (table.offset < kHeaderSize || table.offset > bytes.size() ||
	    table.size > bytes.size() - table.offset || table.textSize > table.size ||
	    table.size - table.textSize != table.count * 4U)
		return false;

	const byte *text = bytes.data() + table.offset;
	const byte *index = text + table.textSize;
	strings.resize(table.count);
	for (uint i = 0; i < strings.size(); ++i) {
		if (!readString(text, table.textSize, READ_LE_UINT32(index + 4 * i), strings[i]))
			return false;
	}
	return true;
}

bool hasEndRecord(const byte *bytes, uint32 start, uint32 end, byte kind) {
	return end >= start + kEndRecordSize && bytes[end - kEndRecordSize] == kEndBlock &&
	       READ_LE_UINT16(bytes + end - 2) == kind;
}

bool readInstructionSizes(const byte *bytes, uint32 limit, Common::Array<uint16> &sizes) {
	// An AGES descriptor is a zero-terminated list of operand types.
	// Types 11 and 15 include a mode byte and a 16-bit value or offset.
	// Type 13 is a marker and consumes no bytes.
	static constexpr byte operandSizes[] = {0, 4, 2, 2, 2, 2, 4, 2, 2, 1, 2, 3, 1, 0, 2, 3};
	const uint32 offset = READ_LE_UINT32(bytes + 0x46);
	const uint32 rowSize = bytes[0x4a];
	const uint32 count = READ_LE_UINT16(bytes + 0x4b);
	if (offset < kHeaderSize || offset > limit || rowSize == 0 ||
	    count <= kEndBlock || count > 256 || count > (limit - offset) / rowSize)
		return false;

	sizes.resize(count);
	for (uint i = 0; i < count; ++i) {
		const byte *row = bytes + offset + i * rowSize;
		const byte *end = static_cast<const byte *>(memchr(row, 0, rowSize));
		if (!end)
			return false;
		uint16 size = kInstructionHeaderSize;
		for (const byte *operand = row; operand != end; ++operand) {
			if (*operand >= ARRAYSIZE(operandSizes))
				return false;
			size += operandSizes[*operand];
		}
		sizes[i] = size;
	}
	return sizes[kEndBlock] == kEndRecordSize;
}

const AgesInstruction *findInstruction(const AgesEvent &event, uint16 offset) {
	const auto &instructions = event.instructions;
	const auto *match = Common::lowerBound(instructions.begin(), instructions.end(), offset,
	                                      [](const AgesInstruction &record, uint16 address) {
		                                      return record.offset < address;
	                                      });
	return match != instructions.end() && match->offset == offset ? match : nullptr;
}

bool readBranches(const byte *bytes, AgesEvent &event) {
	for (auto &instruction : event.instructions) {
		uint first = 0;
		uint count = 2;
		switch (instruction.opcode) {
		case kIf:
		case kElseIf:
			first = 6;
			break;
		case kChoice:
			first = 8;
			break;
		case 0x1f:
			first = 3;
			break;
		case kElse:
		case kEndBlock:
			first = 3;
			count = 1;
			break;
		default:
			continue;
		}
		if (first + count * 2 > uint(instruction.end - instruction.offset))
			return false;
		for (uint i = 0; i < count; ++i) {
			const uint16 target = READ_LE_UINT16(bytes + instruction.offset + first + i * 2);
			if (target == 0 && instruction.opcode == kEndBlock)
				continue;
			if (!findInstruction(event, target))
				return false;
			instruction.branches[i] = target;
		}
	}
	return true;
}

bool readInstructions(const byte *bytes, const Common::Array<uint16> &sizes, AgesEvent &event) {
	uint32 pc = event.body;
	while (pc < event.end) {
		const byte opcode = bytes[pc];
		if (opcode >= sizes.size() || sizes[opcode] > event.end - pc)
			return false;
		const uint16 next = pc + sizes[opcode];
		event.instructions.push_back({opcode, static_cast<uint16>(pc), next, {}});
		pc = next;
	}
	return !event.instructions.empty() && event.instructions.back().opcode == kEndBlock && readBranches(bytes, event);
}

bool readEvents(const byte *bytes, const Common::Array<uint16> &sizes, AgesBlock &block) {
	static constexpr byte headerSizes[] = {9, 13, 9, 25, 10, 10, 9};
	if (!hasEndRecord(bytes, block.body, block.end, block.kind))
		return false;

	const uint32 limit = block.end - kEndRecordSize;
	uint32 offset = block.body;
	while (offset < limit) {
		const byte kind = bytes[offset];
		if (kind < kEventBlock || kind - kEventBlock >= ARRAYSIZE(headerSizes))
			return false;
		const uint headerSize = headerSizes[kind - kEventBlock];
		if (headerSize > limit - offset)
			return false;
		const uint16 body = READ_LE_UINT16(bytes + offset + headerSize - 4);
		const uint16 end = READ_LE_UINT16(bytes + offset + headerSize - 2);
		if (body != offset + headerSize || end > limit || !hasEndRecord(bytes, body, end, kind))
			return false;

		AgesEvent event = {kind, static_cast<uint16>(offset), body, end, {}};
		if (kind == 7)
			event.menuStyle = READ_LE_UINT16(bytes + offset + 7);
		if (!readInstructions(bytes, sizes, event))
			return false;
		block.events.push_back(Common::move(event));
		offset = end;
	}
	return offset == limit;
}

bool readBlocks(const Common::Array<byte> &bytes, const StringTable &symbols, const StringTable &resources, uint32 offset,
                uint16 count, const Common::Array<uint16> &sizes, Common::Array<AgesBlock> &blocks) {
	static constexpr byte headerSizes[] = {14, 13, 11, 14, 12, 15};
	for (uint i = 0; i < count; ++i) {
		if (offset >= bytes.size() || offset > 0xffff)
			return false;
		const byte *record = bytes.data() + offset;
		const byte kind = record[0];
		if (kind >= ARRAYSIZE(headerSizes) || headerSizes[kind] > bytes.size() - offset)
			return false;

		const uint16 symbol = READ_LE_UINT16(record + 3);
		if (symbol < symbols.offset)
			return false;
		AgesBlock block = {kind, Common::String(), Common::String(), static_cast<uint16>(offset), 0, 0, {}};
		if (kind == kViewBlock)
			block.panoramaProfile = READ_LE_UINT16(record + 8);
		if (!readString(bytes.data() + symbols.offset, symbols.textSize, symbol - symbols.offset, block.name))
			return false;
		if (kind == kViewBlock || kind == kMovieViewBlock || kind == kFixedViewBlock || kind == kExternalBlock || kind == kDetailBlock) {
			const uint16 resource = READ_LE_UINT16(record + 5);
			if (resource < resources.offset ||
			    !readString(bytes.data() + resources.offset, resources.textSize, resource - resources.offset, block.media))
				return false;
		}

		offset += headerSizes[kind];
		if (kind != kExternalBlock) {
			block.body = READ_LE_UINT16(record + headerSizes[kind] - 4);
			block.end = READ_LE_UINT16(record + headerSizes[kind] - 2);
			if (block.body != offset || block.end > bytes.size() || !readEvents(bytes.data(), sizes, block))
				return false;
			offset = block.end;
		}
		blocks.push_back(Common::move(block));
	}
	return offset == bytes.size();
}

} // namespace

bool AgesScript::load(Common::SeekableReadStream &input) {
	if (input.size() < kHeaderSize || input.size() > kMaxScriptSize || !input.seek(0))
		return false;

	Common::Array<byte> bytes;
	bytes.resize(input.size());
	if (input.read(bytes.data(), bytes.size()) != bytes.size())
		return false;

	const byte *header = bytes.data();
	const char signature[] = "AGES Game Script Ver: 2.50\n";
	if (READ_LE_UINT16(header) != 0x00fa ||
	    memcmp(header + 0x1f, signature, sizeof(signature) - 1) != 0)
		return false;

	const StringTable resourceTable = {READ_LE_UINT32(header + 0x51), READ_LE_UINT32(header + 0x55),
	                                  READ_LE_UINT32(header + 0x59), READ_LE_UINT16(header + 0x5d)};
	const StringTable symbolTable = {READ_LE_UINT32(header + 0x5f), READ_LE_UINT32(header + 0x63),
	                                READ_LE_UINT32(header + 0x67), READ_LE_UINT16(header + 0x6b)};
	const uint32 nextBlock = READ_LE_UINT32(header + 0x6d);
	const uint32 codeStart = READ_LE_UINT32(header + 0x71);
	const uint16 blockCount = READ_LE_UINT16(header + 0x75);
	AgesScript parsed;
	if (!readTable(bytes, symbolTable, parsed.symbols) ||
	    !readTable(bytes, resourceTable, parsed.resources) ||
	    symbolTable.offset + symbolTable.size != resourceTable.offset)
		return false;

	Common::Array<uint16> instructionSizes;
	const uint32 literalStart = resourceTable.offset + resourceTable.size;
	if (nextBlock < literalStart || nextBlock != codeStart || codeStart > bytes.size() ||
	    !readInstructionSizes(header, symbolTable.offset, instructionSizes) ||
	    !readBlocks(bytes, symbolTable, resourceTable, codeStart, blockCount, instructionSizes, parsed.blocks))
		return false;

	parsed._literalStart = literalStart;
	parsed._codeStart = codeStart;
	parsed._bytes = Common::move(bytes);
	*this = Common::move(parsed);
	return true;
}

bool AgesScript::executeStartup(AgesFlags &flags, Common::String &script, Common::String &entry) const {
	AgesSceneFlags sceneFlags;
	AgesEntryResult result;
	AgesFlags pending = flags;
	if (!executeEntry("start_game", {}, pending, sceneFlags, result) || result.script.empty() || !result.actions.empty())
		return false;
	flags = Common::move(pending);
	script = Common::move(result.script);
	entry = Common::move(result.entry);
	return true;
}

const AgesBlock *AgesScript::getInitialView(const Common::String &entry) const {
	for (const auto &block : blocks) {
		if (block.kind != kNamedBlock || !block.name.equalsIgnoreCase(entry) ||
		    block.events.empty() || block.events[0].kind != kEventBlock)
			continue;
		const AgesEvent &event = block.events[0];
		const uint16 nameOffset = READ_LE_UINT16(_bytes.data() + event.offset + 3);
		Common::String name;
		if (event.instructions.size() < 2 ||
		    nameOffset < _literalStart || !readString(_bytes.data(), _codeStart, nameOffset, name) ||
		    !name.equalsIgnoreCase("INIT"))
			continue;

		// Resolve the transfer immediately before the closing INIT record.
		const auto &transfer = event.instructions[event.instructions.size() - 2];
		if (transfer.opcode != kBlockTransfer || transfer.end - transfer.offset != 8)
			continue;
		const uint16 target = READ_LE_UINT16(_bytes.data() + transfer.offset + 3);
		for (const auto &view : blocks) {
			if (view.kind == kViewBlock && view.offset == target)
				return &view;
		}
	}
	return nullptr;
}

bool AgesScript::readLiteral(uint16 offset, Common::String &value) const {
	return offset >= _literalStart && readString(_bytes.data(), _codeStart, offset, value);
}

bool AgesScript::readMedia(uint16 offset, Common::String &value) const {
	const uint32 table = READ_LE_UINT32(_bytes.data() + 0x51);
	const uint32 size = READ_LE_UINT32(_bytes.data() + 0x59);
	return offset >= table && offset - table < size && (offset == table || _bytes[offset - 1] == 0) &&
	       readString(_bytes.data() + table, size, offset - table, value) && !value.empty();
}

bool AgesScript::readSymbol(uint16 offset, Common::String &value) const {
	const uint32 table = READ_LE_UINT32(_bytes.data() + 0x5f);
	const uint32 length = READ_LE_UINT32(_bytes.data() + 0x67);
	return offset >= table && offset - table < length && (offset == table || _bytes[offset - 1] == 0) &&
	       readString(_bytes.data() + table, length, offset - table, value) && !value.empty();
}

const AgesBlock *AgesScript::findExternalMedia(uint16 offset) const {
	const auto *external = Common::find_if(blocks.begin(), blocks.end(), [offset](const AgesBlock &candidate) {
		return candidate.offset == offset && candidate.kind == kExternalBlock;
	});
	if (external == blocks.end() || (!external->media.hasSuffixIgnoreCase(".tsh") &&
	                                 !external->media.hasSuffixIgnoreCase(".ssk") &&
	                                 !external->media.hasSuffixIgnoreCase(".wav")))
		return nullptr;
	return external;
}

bool AgesScript::evaluateCondition(const AgesEvent &event, const AgesInstruction &instruction, const AgesFlags &flags,
                                  bool &value, const AgesSceneFlags *sceneFlags, const Common::String *previousScript,
                                  const Common::String *reply) const {
	if ((instruction.opcode != kIf && instruction.opcode != kElseIf && instruction.opcode != kChoice) ||
	    instruction.offset < event.body || instruction.end > event.end || instruction.end > _bytes.size() ||
	    instruction.end - instruction.offset < 6)
		return false;

	bool result;
	uint remainingNodes = _bytes.size() / kInstructionHeaderSize;
	if (!evaluateOperand(event, _bytes.data() + instruction.offset + 3, flags, sceneFlags, previousScript,
	                     0, remainingNodes, result, reply))
		return false;
	value = result;
	return true;
}

bool AgesScript::evaluateOperand(const AgesEvent &event, const byte *operand, const AgesFlags &flags,
                                const AgesSceneFlags *sceneFlags, const Common::String *previousScript,
                                uint depth, uint &remainingNodes, bool &value, const Common::String *reply) const {
	const uint16 argument = READ_LE_UINT16(operand + 1);
	switch (operand[0]) {
	case 1:
		value = flags.getValOrDefault(argument, false);
		return true;
	case 2: {
		Common::String name;
		if (!sceneFlags || !readLiteral(argument, name) || name.empty())
			return false;
		value = sceneFlags->getValOrDefault(name, false);
		return true;
	}
	case 0:
		break;
	default:
		return false;
	}

	// Expression operands point forward from the referring operand into the
	// same handler. Keep a depth limit even for well-ordered records.
	if (depth >= kMaxExpressionDepth || remainingNodes == 0 || argument < (operand - _bytes.data()) + 3)
		return false;
	--remainingNodes;
	const AgesInstruction *node = findInstruction(event, argument);
	if (!node || node->end > event.end || node->end > _bytes.size())
		return false;
	const byte *record = _bytes.data() + argument;
	if (node->opcode == kAvailableChoices && node->end - node->offset == 5) {
		const uint16 index = READ_LE_UINT16(record + 3);
		const AgesEvent *menu = nullptr;
		for (const auto &block : blocks) {
			for (const auto &candidate : block.events) {
				if (candidate.offset == event.offset && index < block.events.size() && block.events[index].kind == 7)
					menu = &block.events[index];
			}
		}
		if (!menu)
			return false;
		return scanMenu(*menu, flags, sceneFlags, previousScript, depth + 1, remainingNodes, value);
	}
	if (node->opcode == kPreviousScript && node->end - node->offset == 5) {
		Common::String name;
		if (!previousScript || !readLiteral(READ_LE_UINT16(record + 3), name))
			return false;
		value = previousScript->equalsIgnoreCase(name);
		return true;
	}
	if (node->opcode == 0x37 && node->end - node->offset == 5) {
		Common::String expected;
		if (!reply || !readLiteral(READ_LE_UINT16(record + 3), expected))
			return false;
		const auto prompt = Common::find_if(event.instructions.begin(), event.instructions.end(), [](const AgesInstruction &instruction) {
			return instruction.opcode == kTextPrompt && instruction.end - instruction.offset == 8;
		});
		if (prompt != event.instructions.end() && _bytes[prompt->offset + 5] == 1) {
			auto answer = *reply;
			answer.toLowercase();
			expected.toLowercase();
			value = !answer.empty() && !expected.empty() && (answer.contains(expected) || expected.contains(answer));
			return true;
		}
		const auto normalize = [](const Common::String &text) {
			Common::String result;
			for (const char character : text) {
				if (Common::isAlnum(byte(character)))
					result += character;
			}
			return result;
		};
		value = normalize(*reply).equalsIgnoreCase(normalize(expected));
		return true;
	}
	bool left;
	if (node->opcode == kBooleanNot && node->end - node->offset == 6) {
		if (!evaluateOperand(event, record + 3, flags, sceneFlags, previousScript, depth + 1, remainingNodes, left, reply))
			return false;
		value = !left;
		return true;
	}
	if (node->opcode != kBooleanPair || node->end - node->offset != 10 || record[6] > 1)
		return false;
	bool right;
	if (!evaluateOperand(event, record + 3, flags, sceneFlags, previousScript, depth + 1, remainingNodes, left, reply) ||
	    !evaluateOperand(event, record + 7, flags, sceneFlags, previousScript, depth + 1, remainingNodes, right, reply))
		return false;
	value = record[6] ? left || right : left && right;
	return true;
}

bool AgesScript::scanMenu(const AgesEvent &menu, const AgesFlags &flags, const AgesSceneFlags *sceneFlags,
                          const Common::String *previousScript, uint depth, uint &remainingNodes, bool &available,
                          Common::Array<AgesMenuChoice> *choices) const {
	available = false;
	auto pc = menu.instructions.begin();
	while (pc && pc != menu.instructions.end() && remainingNodes) {
		--remainingNodes;
		uint16 jump = 0;
		switch (pc->opcode) {
		case kIf:
		case kElseIf:
		case kChoice: {
			if (pc->end - pc->offset < (pc->opcode == kChoice ? 12 : 10))
				return false;
			const byte *record = _bytes.data() + pc->offset;
			bool eligible;
			if (!evaluateOperand(menu, record + 3, flags, sceneFlags, previousScript, depth, remainingNodes, eligible))
				return false;
			if (pc->opcode == kChoice) {
				if (eligible) {
					available = true;
					if (!choices)
						return true;
					Common::String label;
					if (!readLiteral(READ_LE_UINT16(record + 6), label) || label.empty())
						return false;
					choices->push_back({pc->offset, Common::move(label)});
				}
				jump = pc->branches[1];
			} else {
				jump = pc->branches[eligible ? 0 : 1];
			}
			break;
		}
		case kElse:
		case kEndBlock:
			jump = pc->branches[0];
			if (!jump && pc->opcode == kEndBlock)
				return pc->end == menu.end;
			break;
		default:
			return false;
		}
		pc = jump ? findInstruction(menu, jump) : pc + 1;
	}
	return false;
}

bool AgesScript::getMenuChoices(const AgesBlock &block, uint index, const AgesFlags &flags, const AgesSceneFlags &sceneFlags,
                                Common::Array<AgesMenuChoice> &choices) const {
	if (index >= block.events.size() || block.events[index].kind != 7)
		return false;
	Common::Array<AgesMenuChoice> pending;
	uint budget = _bytes.size() / kInstructionHeaderSize;
	bool available;
	if (!scanMenu(block.events[index], flags, &sceneFlags, nullptr, 0, budget, available, &pending))
		return false;
	choices = Common::move(pending);
	return true;
}

bool AgesScript::executeMenuChoice(const AgesBlock &block, uint index, uint16 choiceOffset, AgesFlags &flags,
                                   AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call) const {
	Common::Array<AgesMenuChoice> choices;
	if (!getMenuChoices(block, index, flags, sceneFlags, choices))
		return false;
	for (const auto &choice : choices) {
		if (choice.offset != choiceOffset)
			continue;
		const auto &menu = block.events[index];
		const auto *record = findInstruction(menu, choice.offset);
		if (!record || record->branches[0] >= record->branches[1])
			return false;
		return executeEvent(block, menu, {}, true, flags, sceneFlags, result, record->branches[0], record->branches[1], call);
	}
	return false;
}

bool AgesScript::executeEntry(const Common::String &entry, const Common::String &previousScript,
                             AgesFlags &flags, AgesSceneFlags &sceneFlags, AgesEntryResult &result) const {
	const AgesBlock *target = nullptr;
	for (const auto &block : blocks) {
		if (block.kind != kNamedBlock)
			continue;
		if (entry.empty() && !target)
			target = &block;
		if (block.name.equalsIgnoreCase(entry.empty() ? "start" : entry)) {
			target = &block;
			break;
		}
	}
	const auto *init = target ? findInit(*target) : nullptr;
	if (!init && target && target->events.size() == 1 && target->events.front().kind == 8)
		init = &target->events.front();
	if (!init)
		return false;
	const bool hasHotspots = Common::find_if(target->events.begin(), target->events.end(), [](const AgesEvent &event) {
		return event.kind == 8 || event.kind == 9;
	}) != target->events.end();
	return executeEvent(*target, *init, previousScript, hasHotspots, flags, sceneFlags, result);
}

const AgesEvent *AgesScript::findInit(const AgesBlock &block) const {
	for (const auto &event : block.events) {
		Common::String name;
		if (event.kind == kEventBlock && readLiteral(READ_LE_UINT16(_bytes.data() + event.offset + 3), name) &&
		    name.equalsIgnoreCase("INIT"))
			return &event;
	}
	return nullptr;
}

bool AgesScript::executeViewInit(const AgesBlock &view, const Common::String &previousScript, AgesFlags &flags,
                                AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call) const {
	const auto *init = findInit(view);
	if (!init) {
		result = {};
		return true;
	}
	return executeEvent(view, *init, previousScript, true, flags, sceneFlags, result, 0, 0, call);
}

bool AgesScript::isShiftHotspot(const AgesEvent &event) const {
	if (event.kind != 9 || event.instructions.empty())
		return false;
	const auto &first = event.instructions.front();
	const auto *record = _bytes.data() + first.offset;
	// The click handler reads Shift through operand 250. Elsewhere the same
	// number can name a puzzle flag, such as the result returned by P73.
	return first.opcode == kIf && first.end - first.offset == 10 &&
	       record[3] == 1 && READ_LE_UINT16(record + 4) == 250;
}

bool AgesScript::executeViewEvent(const AgesBlock &view, uint index, AgesFlags &flags, AgesSceneFlags &sceneFlags,
                                 AgesEntryResult &result, AgesCall *call, bool shiftPressed) const {
	for (uint hops = 0; index < view.events.size() && hops < view.events.size(); ++hops) {
		const auto &event = view.events[index];
		if (event.kind != 8 && event.kind != 9)
			return false;
		// Some paired hotspots delegate their entire handler to another event.
		if (event.instructions.size() != 2 || event.instructions.front().opcode != 0x2b)
			return executeEvent(view, event, {}, true, flags, sceneFlags, result, 0, 0, call, 0, nullptr, 0, 0, 0, shiftPressed);
		const auto &delegate = event.instructions.front();
		const auto *record = _bytes.data() + delegate.offset;
		if (delegate.end - delegate.offset != 6 || record[5] > 1)
			return false;
		const uint target = READ_LE_UINT16(record + 3);
		if (target >= view.events.size())
			return false;
		if (record[5] == 1) {
			if (view.events[target].kind != 0x0b)
				return false;
			return executeEvent(view, view.events[target], {}, true, flags, sceneFlags, result, 0, 0, call);
		}
		if (view.events[target].kind == 0x0b)
			return executeEvent(view, event, {}, true, flags, sceneFlags, result, 0, 0, call);
		index = target;
	}
	return false;
}

bool AgesScript::executeViewKey(const AgesBlock &view, uint16 key, AgesFlags &flags,
                                AgesSceneFlags &sceneFlags, AgesEntryResult &result) const {
	for (const auto &event : view.events) {
		if (event.kind == 0x0a && READ_LE_UINT16(_bytes.data() + event.offset + 3) == key)
			return executeEvent(view, event, {}, true, flags, sceneFlags, result);
	}
	return false;
}

bool AgesScript::executeSignal(const AgesBlock &block, const Common::String &name, uint32 randomValue,
                               AgesFlags &flags, AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call) const {
	for (const auto &event : block.events) {
		Common::String candidate;
		if ((event.kind == 0x0b || event.kind == 0x0c) &&
		    readLiteral(READ_LE_UINT16(_bytes.data() + event.offset + 3), candidate) && candidate.equalsIgnoreCase(name))
			return executeEvent(block, event, {}, true, flags, sceneFlags, result, 0, 0, call, randomValue);
	}
	return false;
}

bool AgesScript::executeSignalEvent(const AgesBlock &block, uint index, AgesFlags &flags, AgesSceneFlags &sceneFlags,
                                   AgesEntryResult &result, AgesCall *call) const {
	return index < block.events.size() && block.events[index].kind == 0x0b &&
	       executeEvent(block, block.events[index], {}, true, flags, sceneFlags, result, 0, 0, call);
}

bool AgesScript::resumeCall(const AgesBlock &block, const AgesCall &suspended, AgesFlags &flags,
                           AgesSceneFlags &sceneFlags, AgesEntryResult &result, AgesCall *call, const Common::String *reply) const {
	const AgesEvent *event = Common::find_if(block.events.begin(), block.events.end(), [&](const AgesEvent &candidate) {
		return candidate.offset == suspended.event;
	});
	if (!suspended.kind || event == block.events.end())
		return false;
	const auto *instruction = findInstruction(*event, suspended.instruction);
	const bool prompt = suspended.kind == AgesCall::kTextPrompt;
	if (prompt != (reply != nullptr))
		return false;
	const bool command = suspended.kind == AgesCall::kCommand;
	const byte opcode = command ? 0x1a : prompt ? kTextPrompt : suspended.kind == AgesCall::kMenu ? kCallMenu :
	                    suspended.kind == AgesCall::kSignal ? 0x2b : kCallDetail;
	const uint size = command ? 11 : prompt ? 8 : suspended.kind == AgesCall::kMenu ? 5 : 6;
	if (!instruction || instruction->opcode != opcode || uint(instruction->end - instruction->offset) != size ||
	    READ_LE_UINT16(_bytes.data() + instruction->offset + 3) != suspended.target)
		return false;
	return executeEvent(block, *event, {}, true, flags, sceneFlags, result, instruction->end, suspended.choiceEnd, call, 0, reply,
	                    suspended.alternateEnd, suspended.afterAlternates);
}

Common::Rect AgesScript::getHotspotBounds(const AgesEvent &event, bool detail) const {
	if (event.kind != 9 || uint(event.offset) + 25 > _bytes.size())
		return {};
	const byte *record = _bytes.data() + event.offset;
	const uint16 column = READ_LE_UINT16(record + 9);
	// A circular hotspot can begin one pixel before column zero.
	const int x = detail || column == 0xffff ? int16(column) : column;
	// A panorama hotspot can start above the source, as the C39B grate does.
	const int y = READ_LE_INT16(record + 7);
	const int w = READ_LE_UINT16(record + 13);
	const int h = READ_LE_UINT16(record + 11);
	return w && h && x + w <= 0x7fff && y + h <= 0x7fff ? Common::Rect(x, y, x + w, y + h) : Common::Rect();
}

uint16 AgesScript::getHotspotCursor(const AgesEvent &event) const {
	return event.kind == 9 && uint(event.offset) + 25 <= _bytes.size() ?
	       READ_LE_UINT16(_bytes.data() + event.offset + 15) : 0xffff;
}

Common::String AgesScript::getHotspotLabel(const AgesEvent &event) const {
	Common::String label;
	const uint16 cursor = getHotspotCursor(event);
	if (cursor && cursor != 0xffff)
		readLiteral(READ_LE_UINT16(_bytes.data() + event.offset + 19), label);
	return label;
}

const AgesBlock *AgesScript::findDetail(uint16 offset) const {
	for (const auto &block : blocks) {
		if (block.offset == offset && (block.kind == kDetailBlock || block.kind == kNamedBlock || block.kind == kMovieViewBlock))
			return &block;
	}
	return nullptr;
}

bool AgesScript::executeEvent(const AgesBlock &block, const AgesEvent &init, const Common::String &previousScript,
                             bool allowReturn, AgesFlags &flags, AgesSceneFlags &sceneFlags, AgesEntryResult &result,
                             uint16 start, uint16 choiceEnd, AgesCall *call, uint32 randomValue, const Common::String *reply,
                             uint16 alternateEnd, uint16 afterAlternates, uint signalDepth, bool shiftPressed) const {
	AgesFlags pendingFlags = flags;
	AgesSceneFlags pendingScenes = sceneFlags;
	AgesEntryResult pending;
	const auto &instructions = init.instructions;
	auto pc = start ? findInstruction(init, start) : instructions.begin();
	for (uint steps = 0; steps < instructions.size() && pc && pc != instructions.end(); ++steps) {
		if (choiceEnd && (pc->offset < start || pc->offset >= choiceEnd))
			return false;
		const byte *record = _bytes.data() + pc->offset;
		const int size = pc->end - pc->offset;
		uint16 jump = 0;
		AgesCall suspend;
		switch (pc->opcode) {
		case kTextPrompt: {
			Common::String label;
			if (!call || size != 8 || record[5] > 1 || READ_LE_UINT16(record + 6) != 2 - record[5] ||
			    !readLiteral(READ_LE_UINT16(record + 3), label) || label.empty())
				return false;
			pending.actions.push_back({AgesEntryAction::kPromptText, Common::move(label), READ_LE_UINT16(record + 6)});
			suspend = {AgesCall::kTextPrompt, pc->offset, init.offset, READ_LE_UINT16(record + 3), choiceEnd};
			break;
		}
		case kCallMenu:
			if (!call || size != 5 || READ_LE_UINT16(record + 3) >= block.events.size() ||
			    block.events[READ_LE_UINT16(record + 3)].kind != 7)
				return false;
			suspend = {AgesCall::kMenu, pc->offset, init.offset, READ_LE_UINT16(record + 3), choiceEnd};
			break;
		case kIf:
		case kElseIf: {
			bool condition;
			if (pc == instructions.begin() && isShiftHotspot(init))
				condition = shiftPressed;
			else if (!evaluateCondition(init, *pc, pendingFlags, condition, &pendingScenes, &previousScript, reply))
				return false;
			jump = pc->branches[condition ? 0 : 1];
			break;
		}
		case kElse:
		case kEndBlock:
			jump = pc->branches[0];
			if (alternateEnd && pc->end == alternateEnd && pc->opcode == kEndBlock &&
			    size == kEndRecordSize && READ_LE_UINT16(record + 5) == 0x1f) {
				jump = afterAlternates;
				alternateEnd = 0;
				break;
			}
			if (!jump && (!allowReturn || pc->opcode != kEndBlock ||
			              (choiceEnd ? pc->end != choiceEnd || size != kEndRecordSize ||
			                            READ_LE_UINT16(record + 5) != kChoice : pc->end != init.end)))
				return false;
			break;
		case kStartupAssignment: {
			Common::String name;
			if (size != 14 || !readLiteral(READ_LE_UINT16(record + 3), name))
				return false;
			const uint16 first = READ_LE_UINT16(record + 6);
			if (name.equalsIgnoreCase("music") && record[5] == 2) {
				Common::String media;
				if (!readLiteral(first, media) || media.empty())
					return false;
				const uint16 delay = media.equalsIgnoreCase("fade") && record[8] == 1 ? READ_LE_UINT16(record + 9) : 0;
				const uint16 duration = media.equalsIgnoreCase("fade") && record[11] == 1 ? READ_LE_UINT16(record + 12) : 0;
				pending.actions.push_back({AgesEntryAction::kSetMusic, Common::move(media), delay, duration});
			} else if (name.equalsIgnoreCase("cd") && record[5] == 2) {
				Common::String location;
				if (!readLiteral(first, location) || location.empty())
					return false;
				pending.actions.push_back({AgesEntryAction::kSelectDisc, Common::move(location)});
			} else if (name.equalsIgnoreCase("toolbar") && record[5] == 1) {
				pending.actions.push_back({AgesEntryAction::kSetToolbar, {}, first});
			} else if (name.equalsIgnoreCase("help") && record[5] == 1) {
				pending.actions.push_back({AgesEntryAction::kSetHelp, {}, first});
			} else if (name.equalsIgnoreCase("cursor") && record[5] == 1) {
				pending.actions.push_back({AgesEntryAction::kSetCursor, {}, first});
			} else if (name.equalsIgnoreCase("EXIT_SAVE") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetExitSave, {}, first});
			} else if (name.equalsIgnoreCase("subtitle") && record[5] == 1) {
				pending.actions.push_back({AgesEntryAction::kSetSubtitle, {}, first});
			} else if (name.equalsIgnoreCase("notebook") && record[5] == 1 && first != 0) {
				pending.actions.push_back({AgesEntryAction::kAppendNotebook, {}, first});
			} else if (name.equalsIgnoreCase("active") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetCurrentActive, {}, first});
			} else if (name.equalsIgnoreCase("active_play") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetActivePlay, {}, first});
			} else if (name.equalsIgnoreCase("NEXTNODE") && record[5] == 1 && record[8] == 1) {
				pending.actions.push_back({AgesEntryAction::kSetNextNode, {}, first, READ_LE_UINT16(record + 9), {}, false, READ_LE_UINT16(record + 12)});
			} else if (name.equalsIgnoreCase("drag") && record[5] == 1 && first <= 1 && block.kind == kFixedViewBlock) {
				pending.actions.push_back({AgesEntryAction::kSetDrag, {}, first});
			} else if (name.equalsIgnoreCase("show") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetViewVisibility, {}, first});
			} else if (name.equalsIgnoreCase("CENTERING") && record[5] == 1 && record[8] == 1) {
				pending.actions.push_back({AgesEntryAction::kSetCentering, {}, first, READ_LE_UINT16(record + 9)});
			} else if ((name.equalsIgnoreCase("bright") || name.equalsIgnoreCase("brightness")) && record[5] == 1 && first <= 100) {
				pending.actions.push_back({AgesEntryAction::kSetBrightness, {}, first});
			} else if (name.equalsIgnoreCase("INIT_DISPLAY") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetInitDisplay, {}, first});
			} else if (name.equalsIgnoreCase("page") && record[5] == 1 && (first == 0 || first == 99)) {
				pending.actions.push_back({AgesEntryAction::kSetPage, {}, first});
			} else if (name.equalsIgnoreCase("map_pause") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetMapPause, {}, first});
			} else if (name.equalsIgnoreCase("map_update") && record[5] == 1 && first <= 1) {
				pending.actions.push_back({AgesEntryAction::kSetMapUpdate, {}, first});
			} else if (record[5] == 1 && first <= 1 &&
			           Common::find_if(blocks.begin(), blocks.end(), [&](const AgesBlock &candidate) {
				           return candidate.kind == kExternalBlock && candidate.name.equalsIgnoreCase(name);
			           }) != blocks.end()) {
				pendingScenes[name] = first != 0;
			} else {
				if (record[5] != 1 || name.empty())
					return false;
				uint32 id = 0;
				for (const char *c = name.c_str(); *c; ++c) {
					if (*c < '0' || *c > '9')
						return false;
					id = id * 10 + (*c - '0');
					if (id > 0x7fff)
						return false;
				}
				if (!id)
					return false;
				pendingFlags[id] = record[6] != 0;
			}
			break;
		}
		case kCall: {
			if (size != 5)
				return false;
			const auto *external = findExternalMedia(READ_LE_UINT16(record + 3));
			if (!external)
				return false;
			const auto kind = external->media.hasSuffixIgnoreCase(".wav") ? AgesEntryAction::kPlaySpeech : AgesEntryAction::kPlayMovie;
			pending.actions.push_back({kind, external->media});
			readLiteral(READ_LE_UINT16(_bytes.data() + external->offset + 7), pending.actions.back().subtitle);
			pendingScenes[external->name] = true;
			break;
		}
		case 0x1c: {
			if (size != 16 || record[9] || record[10] > 1 || record[11] > 1 || READ_LE_UINT32(record + 12))
				return false;
			Common::String name, media;
			if (!readSymbol(READ_LE_UINT16(record + 3), name) ||
			    !readMedia(READ_LE_UINT16(record + 5), media) ||
			    (!media.hasSuffixIgnoreCase(".tsh") && !media.hasSuffixIgnoreCase(".ssk") &&
			     !media.hasSuffixIgnoreCase(".smk") && !media.hasSuffixIgnoreCase(".wav")))
				return false;
			if (!pendingScenes.getValOrDefault(name)) {
				const auto kind = media.hasSuffixIgnoreCase(".wav") ? AgesEntryAction::kPlaySpeech : AgesEntryAction::kPlayMovie;
				pending.actions.push_back({kind, Common::move(media)});
				readLiteral(READ_LE_UINT16(record + 7), pending.actions.back().subtitle);
				pendingScenes[name] = true;
			}
			break;
		}
		case 0x1f: {
			if (alternateEnd)
				return false;
			Common::Array<const AgesInstruction *> alternatives;
			const AgesInstruction *candidate = pc;
			while (candidate && candidate->opcode == 0x1f) {
				if (candidate->branches[0] != candidate->end || candidate->branches[1] <= candidate->end)
					return false;
				alternatives.push_back(candidate);
				candidate = findInstruction(init, candidate->branches[1]);
			}
			if (!candidate || candidate->opcode != 0x20 || candidate->end >= init.end)
				return false;
			const auto *chosen = alternatives[randomValue % alternatives.size()];
			jump = chosen->branches[0];
			alternateEnd = chosen->branches[1];
			afterAlternates = candidate->end;
			break;
		}
		case kMovieRecord: {
			Common::String media;
			if (size != 16 || record[9] > 1 || record[10] > 1 || record[11] > 1 ||
			    !readMedia(READ_LE_UINT16(record + 5), media))
				return false;
			const uint16 y = READ_LE_UINT16(record + 12);
			const uint16 x = READ_LE_UINT16(record + 14);
			if (record[9]) {
				if ((block.kind != kDetailBlock && block.kind != kNamedBlock && block.kind != kMovieViewBlock && block.kind != kViewBlock) || x || y)
					return false;
				if (media.hasSuffixIgnoreCase(".pcx"))
					pending.actions.push_back({AgesEntryAction::kRestoreDetail, Common::move(media)});
				else if (media.hasSuffixIgnoreCase(".smk") || media.hasSuffixIgnoreCase(".tsh") || media.hasSuffixIgnoreCase(".ssk"))
					pending.actions.push_back({AgesEntryAction::kPlayMovie, Common::move(media), 0, 0, {}, true});
				else
					return false;
			} else if (media.hasSuffixIgnoreCase(".wav") && !x && !y)
				pending.actions.push_back({AgesEntryAction::kPlaySpeech, Common::move(media)});
			else if (media.hasSuffixIgnoreCase(".bbm") || media.hasSuffixIgnoreCase(".pcx"))
				pending.actions.push_back({AgesEntryAction::kDrawOverlay, Common::move(media), x, y});
			else if (!x && !y)
				pending.actions.push_back({AgesEntryAction::kPlayMovie, Common::move(media)});
			else if ((record[11] || block.kind == kMovieViewBlock || block.kind == kDetailBlock ||
			          (block.kind == kViewBlock && media.hasSuffixIgnoreCase(".smk"))) &&
			         (media.hasSuffixIgnoreCase(".smk") || media.hasSuffixIgnoreCase(".ssk") || media.hasSuffixIgnoreCase(".tsh")))
				pending.actions.push_back({AgesEntryAction::kPlayOverlayMovie, Common::move(media), x, y});
			else
				return false;
			auto &action = pending.actions.back();
			if (action.kind == AgesEntryAction::kPlayMovie || action.kind == AgesEntryAction::kPlayOverlayMovie ||
			    action.kind == AgesEntryAction::kPlaySpeech)
				readLiteral(READ_LE_UINT16(record + 7), action.subtitle);
			Common::String name;
			if (readSymbol(READ_LE_UINT16(record + 3), name))
				pendingScenes[name] = true;
			break;
		}
		case 0x11:
		case 0x12: {
			if (size != 5 || READ_LE_UINT16(record + 3) >= block.events.size())
				return false;
			pending.actions.push_back({AgesEntryAction::kSetInteraction, {}, READ_LE_UINT16(record + 3), uint16(pc->opcode == 0x12)});
			break;
		}
		case 0x3b:
			if (size != 5 || READ_LE_UINT16(record + 3) >= block.events.size())
				return false;
			pending.actions.push_back({AgesEntryAction::kCancelEvent, {}, READ_LE_UINT16(record + 3)});
			break;
		case 0x13:
			if (size != 7 || READ_LE_UINT16(record + 3) >= block.events.size())
				return false;
			pending.actions.push_back({AgesEntryAction::kSetEventCursor, {}, READ_LE_UINT16(record + 3), READ_LE_UINT16(record + 5)});
			break;
		case 0x30:
			if (size != 5 || READ_LE_INT16(record + 3) < 0)
				return false;
			pending.actions.push_back({AgesEntryAction::kWait, {}, READ_LE_UINT16(record + 3)});
			break;
		case 0x25: {
			Common::String media;
			if (size != 14 || !readLiteral(READ_LE_UINT16(record + 3), media) || media.empty() ||
			    READ_LE_UINT16(record + 5) > 100 || READ_LE_UINT16(record + 7) || record[9] > 1)
				return false;
			pending.actions.push_back({record[9] ? AgesEntryAction::kPlayLoop : AgesEntryAction::kPlaySample,
			                           media + ".wav", READ_LE_UINT16(record + 5), READ_LE_UINT16(record + 12)});
			break;
		}
		case 0x28: {
			Common::String media;
			if (size != 15 || !readLiteral(READ_LE_UINT16(record + 3), media) || media.empty() ||
			    READ_LE_UINT16(record + 5) > 100 || READ_LE_UINT32(record + 7))
				return false;
			pending.actions.push_back({AgesEntryAction::kSetLoopVolume, media + ".wav", READ_LE_UINT16(record + 5), READ_LE_UINT16(record + 13)});
			break;
		}
		case 0x26:
		case 0x27: {
			Common::String media;
			if (size != 5 || !readLiteral(READ_LE_UINT16(record + 3), media) || media.empty())
				return false;
			pending.actions.push_back({AgesEntryAction::kStopSample, media + ".wav"});
			break;
		}
		case 0x2e:
			if (size != 4 || record[3] > 1)
				return false;
			pending.actions.push_back({AgesEntryAction::kRefreshView, {}, record[3]});
			break;
		case 0x2b: {
			if (size != 6 || record[5] > 1 || signalDepth >= 8)
				return false;
			const uint index = READ_LE_UINT16(record + 3);
			if (index >= block.events.size() || block.events[index].kind != 0x0b)
				return false;
			const auto &called = block.events[index];
			if (call && !record[5] && Common::find_if(called.instructions.begin(), called.instructions.end(),
			    [&](const AgesInstruction &instruction) {
				    return instruction.opcode == kTextPrompt ||
				           (instruction.opcode == 0x1a && READ_LE_UINT16(_bytes.data() + instruction.offset + 3) == 47);
			    }) != called.instructions.end()) {
				suspend = {AgesCall::kSignal, pc->offset, init.offset, uint16(index), choiceEnd};
				break;
			}
			AgesEntryResult signal;
			if (!executeEvent(block, called, previousScript, true, pendingFlags, pendingScenes,
			                  signal, 0, 0, nullptr, randomValue, nullptr, 0, 0, signalDepth + 1) ||
			    signal.view || !signal.script.empty())
				return false;
			for (auto &action : signal.actions) {
				// Asynchronous signals with waits need a scheduler.
				if (record[5] && action.kind == AgesEntryAction::kWait)
					return false;
				pending.actions.push_back(Common::move(action));
			}
			break;
		}
		case 0x3a:
			if (size != 3 || init.kind != 0x0b || !allowReturn)
				return false;
			break;
		case kCallDetail:
			if (size != 6 || record[5] > 1 || !findDetail(READ_LE_UINT16(record + 3)))
				return false;
			if (record[5])
				pending.actions.push_back({AgesEntryAction::kScheduleDetail, {}, READ_LE_UINT16(record + 3)});
			else if (call)
				suspend = {AgesCall::kDetail, pc->offset, init.offset, READ_LE_UINT16(record + 3), choiceEnd};
			else
				pending.actions.push_back({AgesEntryAction::kOpenDetail, {}, READ_LE_UINT16(record + 3)});
			break;
		case 0x2f:
			if (size != 3 || (block.kind != kDetailBlock && block.kind != kNamedBlock && block.kind != kMovieViewBlock))
				return false;
			pending.actions.push_back(AgesEntryAction{AgesEntryAction::kCloseDetail, {}});
			break;
		case 0x22:
			if (size != 6 || record[3] > 1)
				return false;
			pending.actions.push_back({record[3] ? AgesEntryAction::kRestorePalette : AgesEntryAction::kBlackPalette,
			                           {}, READ_LE_UINT16(record + 4)});
			break;
		case 0x1a: {
			if (size != 11)
				return false;
			const uint16 command = READ_LE_UINT16(record + 3);
			const uint16 argument = READ_LE_UINT16(record + 6);
			if (command == 102 && record[5] == 2 && record[8] == 1 && !READ_LE_UINT16(record + 9)) {
				Common::String media;
				if (!readLiteral(argument, media) || !media.hasSuffixIgnoreCase(".ltb"))
					return false;
				pending.actions.push_back({AgesEntryAction::kLoadLightingTable, Common::move(media)});
				break;
			}
			if (command == 107 && record[5] == 2 && record[8] == 1 && !READ_LE_UINT16(record + 9)) {
				Common::String media;
				if (!readLiteral(argument, media) || !media.equalsIgnoreCase("d02lite.smk"))
					return false;
				pending.actions.push_back({AgesEntryAction::kEnableTorch, Common::move(media)});
				break;
			}
			if (record[5] != 1)
				return false;
			if (command == 109 && record[8] == 2) {
				Common::String media;
				if (!readLiteral(READ_LE_UINT16(record + 9), media) || !media.hasSuffixIgnoreCase(".bbm"))
					return false;
				pending.actions.push_back({AgesEntryAction::kLoadCursor, Common::move(media), argument});
				break;
			}
			if (((command == 32 && argument == 230) || (command == 34 && argument == 231)) &&
			    record[8] == 1 && !READ_LE_UINT16(record + 9)) {
				const auto kind = command == 32 ? AgesEntryAction::kPipeValves : AgesEntryAction::kAntechamberBars;
				pending.actions.push_back({kind, {}, argument});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
				break;
			}
			if (command == 29 && record[8] == 1 && argument >= 1 && argument <= 9 && READ_LE_UINT16(record + 9) == 229) {
				pending.actions.push_back({AgesEntryAction::kWindowShutters, {}, argument, 229});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
				break;
			}
			if (command == 44 && record[8] == 1 && argument < 4) {
				const uint16 flag = READ_LE_UINT16(record + 9);
				if (!flag || flag > 0x7fff)
					return false;
				pending.actions.push_back({AgesEntryAction::kTempleCylinders, {}, argument, flag});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
				break;
			}
			if (command == 46 && argument == 244 && record[8] == 1 && !READ_LE_UINT16(record + 9)) {
				pending.actions.push_back({AgesEntryAction::kSliderLock, {}, argument});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
				break;
			}
			if (command == 47 && argument == 1 && record[8] == 1 && READ_LE_UINT16(record + 9) == 245) {
				pending.actions.push_back({AgesEntryAction::kRockPieces, {}, 245});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
				break;
			}
			if (command == 73 && record[8] == 1 && argument >= 1 && argument <= 2 && READ_LE_UINT16(record + 9) == 250) {
				const auto kind = argument == 1 ? AgesEntryAction::kTelescopeDials : AgesEntryAction::kTelescopeView;
				pending.actions.push_back({kind, {}, 250});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
				break;
			}
			if (record[8] != 1 || READ_LE_UINT16(record + 9))
				return false;
			if (command == 100 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kOpenWorldMap, {}});
			else if (command == 101 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kRefreshInventory, {}});
			else if (command == 103 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kClearLightingTable, {}});
			else if (command == 104 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kEnableFlashlight, {}});
			else if (command == 105 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kEnableTorch, {}});
			else if (command == 106 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kDisableFlashlight, {}});
			else if ((command == 4 || command == 16 || command == 90) && !argument)
				pending.actions.push_back({AgesEntryAction::kDialTelephone, {}, command});
			else if (command == 9 && (argument == 2 || argument == 3))
				pending.actions.push_back({AgesEntryAction::kAimTimedMovie, {}, argument});
			else if ((command == 11 || command == 15 || command == 21 || command == 22 ||
			          command == 27 || command == 35 || command == 36 || command == 38 || command == 39 || command == 40 ||
			          command == 41 || command == 42 || command == 59) && argument > 0 && argument <= (command == 42 ? 0x7ffd : 0x7fff)) {
				const auto kind = command == 59 ? AgesEntryAction::kWinslowCrate :
				                  command == 42 ? AgesEntryAction::kTreasureWinch :
				                  command == 41 ? AgesEntryAction::kTreasureGear :
				                  command == 40 ? AgesEntryAction::kTreasureKeys :
				                  command == 39 ? AgesEntryAction::kVaultLock :
				                  command == 38 ? AgesEntryAction::kPlanetRings :
				                  command == 36 ? AgesEntryAction::kCandlePins :
				                  command == 35 ? AgesEntryAction::kTowerButtons :
				                  command == 27 ? AgesEntryAction::kDoorSymbols :
				                  command == 21 ? AgesEntryAction::kMuseumDrawers :
				                  command == 22 ? AgesEntryAction::kSealLock :
				                  command == 11 ? AgesEntryAction::kSafeDial : AgesEntryAction::kTurnKey;
				pending.actions.push_back({kind, {}, argument});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
			} else if (command == 111 && (argument == 1 || argument == 2))
				pending.actions.push_back({AgesEntryAction::kSetSoundProfile, {}, argument});
			else if (command == 110 && argument > 0)
				pending.actions.push_back({AgesEntryAction::kUnloadCursor, {}, argument});
			else if (command == 31 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kShowCompass, {}});
			else if (command == 43 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kWatchWinch, {}});
			else if (command == 52 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kTrunkTray, {}});
			else if (command == 70 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kOverlayWallMap, {}});
			else if (command == 77 && !argument && block.name.equalsIgnoreCase("window_of_opportunity"))
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kFinalEncounter, {}});
			else if (command == 78 && !argument) {
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kSantiniSolitaire, {}});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
			}
			else if (command == 76 && argument == 251) {
				pending.actions.push_back({AgesEntryAction::kCuckooClock, {}, argument});
				if (call)
					suspend = {AgesCall::kCommand, pc->offset, init.offset, command, choiceEnd};
			}
			else if (command == 61 && argument > 0 && argument <= 0x7fff)
				pending.actions.push_back({AgesEntryAction::kCountFreightFiles, {}, argument});
			else if (command == 108 && !argument)
				pending.actions.push_back(AgesEntryAction{AgesEntryAction::kEmergencySave, {}});
			else if (command == 8 && argument <= 1)
				pending.actions.push_back({AgesEntryAction::kLightTable, {}, argument});
			else if (command == 7 && argument >= 100 && argument < 160)
				pending.actions.push_back({AgesEntryAction::kOpenSatchel, {}, argument});
			else if (command == 999 && !argument) {
				// Closing a modal script also uses 999. Loss handlers disable
				// exit saves before issuing the command.
				const bool loss = Common::find_if(pending.actions.begin(), pending.actions.end(), [](const AgesEntryAction &action) {
					return action.kind == AgesEntryAction::kSetExitSave && action.first == 0;
				}) != pending.actions.end();
				pending.actions.push_back(AgesEntryAction{loss ? AgesEntryAction::kEndGame : AgesEntryAction::kReturnToCaller, {}});
			}
			else if (command == 0 && argument > 0 && argument <= 0x7fff)
				pending.actions.push_back({AgesEntryAction::kShowTaskList, {}, argument});
			else
				return false;
			break;
		}
		case 0x2d: {
			if (size != 15 || READ_LE_UINT16(record + 13))
				return false;
			const uint16 color = READ_LE_UINT16(record + 3);
			const int y = READ_LE_INT16(record + 5);
			const int x = READ_LE_INT16(record + 7);
			const int h = READ_LE_INT16(record + 9);
			const int w = READ_LE_INT16(record + 11);
			if (color > 255 || x + w > 0x7fff || y + h > 0x7fff)
				return false;
			if (w <= 0 || h <= 0)
				pending.actions.push_back({AgesEntryAction::kClearScreen, {}, color});
			else
				pending.actions.push_back({AgesEntryAction::kFillRectangle, {}, color, 0, Common::Rect(x, y, x + w, y + h)});
			break;
		}
		case 0x24: {
			Common::String media;
			if (size != 8 || record[7] > 1 || !readMedia(READ_LE_UINT16(record + 5), media) ||
			    !media.hasSuffixIgnoreCase(".wav"))
				return false;
			pending.actions.push_back({AgesEntryAction::kPlaySample, Common::move(media)});
			break;
		}
		case kBlockTransfer: {
			if (size != 8)
				return false;
			const uint16 target = READ_LE_UINT16(record + 3);
			const auto *view = Common::find_if(blocks.begin(), blocks.end(), [target](const AgesBlock &candidate) {
				return candidate.offset == target && candidate.kind != kExternalBlock;
			});
			if (view == blocks.end())
				return false;
			pending.view = view;
			break;
		}
		case kScriptTransfer:
			if (size != 8 || record[7] != 0 || !readLiteral(READ_LE_UINT16(record + 3), pending.script) ||
			    pending.script.empty() || !readLiteral(READ_LE_UINT16(record + 5), pending.entry))
				return false;
			break;
		default:
			return false;
		}
		const bool returned = !pending.actions.empty() &&
		                      (pending.actions.back().kind == AgesEntryAction::kReturnToCaller ||
		                       pending.actions.back().kind == AgesEntryAction::kEndGame);
		if (suspend.kind || pending.view || !pending.script.empty() || returned || pc->opcode == 0x2f ||
		    pc->opcode == 0x3a || (pc->opcode == kEndBlock && !jump)) {
			if (call) {
				suspend.alternateEnd = alternateEnd;
				suspend.afterAlternates = afterAlternates;
				*call = suspend;
			}
			flags = Common::move(pendingFlags);
			sceneFlags = Common::move(pendingScenes);
			result = Common::move(pending);
			return true;
		}
		pc = jump ? findInstruction(init, jump) : pc + 1;
	}
	return false;
}

// Resolve a navigation handler with flag conditions and no state
// changes other than the presentation settings used by walking clips.
bool AgesScript::resolveNavigation(const AgesEvent &event, const AgesFlags &flags, const AgesSceneFlags *sceneFlags,
                                  Common::Array<AgesInstruction> &path) const {
	const byte *bytes = _bytes.data();
	// Reject unsupported instructions on any arm before choosing a path.
	for (const auto &instruction : event.instructions) {
		switch (instruction.opcode) {
		case kIf:
		case kElseIf:
		case kBooleanPair:
		case kBooleanNot:
			break;
		case kStartupAssignment: {
			if (instruction.end - instruction.offset != 14)
				return false;
			const uint16 offset = READ_LE_UINT16(bytes + instruction.offset + 3);
			Common::String name;
			if (offset < _literalStart || !readString(bytes, _codeStart, offset, name) ||
			    (!name.equalsIgnoreCase("CENTERING") && !name.equalsIgnoreCase("NEXTNODE") &&
			     !name.equalsIgnoreCase("SUBTITLE") &&
			     !(name.equalsIgnoreCase("SHOW") && bytes[instruction.offset + 5] == 1 &&
			       READ_LE_UINT16(bytes + instruction.offset + 6) <= 1) &&
			     !(name.equalsIgnoreCase("PAGE") && bytes[instruction.offset + 5] == 1 &&
			       READ_LE_UINT16(bytes + instruction.offset + 6) == 0)))
				return false;
			break;
		}
		case kElse:
		case kBlockTransfer:
		case kCall:
		case 0x11: // Disable hotspot in the view being left.
		case 0x22: // Fade during a cut to the next view.
		case 0x26: // Stop a scene sample during the transition.
		case 0x27:
		case 0x2d: // Clear the screen or the movie viewport.
		case kMovieRecord:
		case kEndBlock:
			break;
		default:
			return false;
		}
	}
	const auto &instructions = event.instructions;
	auto pc = instructions.begin();
	for (uint steps = 0; steps < instructions.size(); ++steps) {
		uint16 target = 0;
		switch (pc->opcode) {
		case kIf:
		case kElseIf: {
			bool condition;
			if (!evaluateCondition(event, *pc, flags, condition, sceneFlags))
				return false;
			target = pc->branches[condition ? 0 : 1];
			break;
		}
		case kBooleanPair:
		case kBooleanNot:
			// The branch must jump past its embedded expression.
			return false;
		case kElse:
		case kEndBlock:
			target = pc->branches[0];
			if (!target)
				return true;
			break;
		case kBlockTransfer:
			path.push_back(*pc);
			return true;
		default:
			path.push_back(*pc);
			break;
		}
		pc = target ? findInstruction(event, target) : pc + 1;
		if (!pc || pc == instructions.end())
			return false;
	}
	return false;
}

Common::Array<AgesViewLink> AgesScript::getLinkedViews(const AgesBlock &view, const AgesFlags *flags,
                                                     const AgesSceneFlags *sceneFlags) const {
	Common::Array<AgesViewLink> links;
	if (view.kind != kViewBlock || view.body >= view.end || view.end > _bytes.size())
		return links;
	for (uint eventIndex = 0; eventIndex < view.events.size(); ++eventIndex) {
		const auto &handler = view.events[eventIndex];
		if (handler.kind != 9 || handler.instructions.size() < 2)
			continue;

		// The preview still falls back to the final transfer in handlers
		// that require additional AGES actions.
		Common::Array<AgesInstruction> path;
		const bool resolved = flags && resolveNavigation(handler, *flags, sceneFlags, path);
		if (resolved && path.empty())
			continue;
		const auto &instructions = resolved ? path : handler.instructions;
		const uint transferIndex = instructions.size() - (resolved ? 1 : 2);
		const auto &transfer = instructions[transferIndex];
		if ((transfer.opcode != kBlockTransfer && transfer.opcode != kScriptTransfer) ||
		    transfer.end - transfer.offset != 8)
			continue;
		const uint16 target = READ_LE_UINT16(_bytes.data() + transfer.offset + 3);
		// The preview plays ordinary clips in a linear transfer in script order.
		Common::Array<Common::String> movies;
		bool linear = true;
		bool hasAssignments = false;
		for (uint i = 0; i < transferIndex; ++i) {
			const auto &instruction = instructions[i];
			if (instruction.opcode == kStartupAssignment) {
				hasAssignments = true;
				continue;
			}
			if (resolved && (instruction.opcode == 0x11 || instruction.opcode == 0x22 ||
			                 instruction.opcode == 0x26 || instruction.opcode == 0x27 || instruction.opcode == 0x2d))
				continue;
			const byte *record = _bytes.data() + instruction.offset;
			const uint16 size = instruction.end - instruction.offset;
			Common::String movie;
			if (instruction.opcode == kCall && size == 5) {
				const auto *external = findExternalMedia(READ_LE_UINT16(record + 3));
				if (external && !external->media.hasSuffixIgnoreCase(".wav"))
					movie = external->media;
			} else if (instruction.opcode == kMovieRecord && size == 16 &&
			           !record[9] && record[10] <= 1 && record[11] <= 1 && !READ_LE_UINT32(record + 12)) {
				readMedia(READ_LE_UINT16(record + 5), movie);
			}
			if (movie.empty()) {
				movies.clear();
				linear = false;
				break;
			}
			movies.push_back(Common::move(movie));
		}
		// Special coordinates and empty regions still count as list links.
		const Common::Rect region = getHotspotBounds(handler);

		if (transfer.opcode == kScriptTransfer) {
			const byte *changeScript = _bytes.data() + transfer.offset;
			const uint16 entryName = READ_LE_UINT16(changeScript + 5);
			Common::String script, entry;
			if (linear && !hasAssignments && changeScript[7] == 0 && target >= _literalStart && entryName >= _literalStart &&
			    readString(_bytes.data(), _codeStart, target, script) && !script.empty() &&
			    readString(_bytes.data(), _codeStart, entryName, entry))
				links.push_back({nullptr, Common::move(script), Common::move(entry), region, Common::move(movies), false, eventIndex});
			continue;
		}
		for (const auto &candidate : blocks) {
			if ((candidate.kind == kViewBlock || candidate.kind == kFixedViewBlock) && candidate.offset == target && candidate.offset != view.offset) {
			links.push_back({&candidate, {}, {}, region, Common::move(movies), !linear || (hasAssignments && !resolved), eventIndex});
				break;
			}
		}
	}
	return links;
}

} // namespace BlackDahlia
