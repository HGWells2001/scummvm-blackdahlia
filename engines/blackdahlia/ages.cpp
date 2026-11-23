/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/ages.h"

#include "common/endian.h"
#include "common/stream.h"

namespace BlackDahlia {

namespace {

constexpr uint32 kHeaderSize = 0x79;
constexpr uint32 kMaxScriptSize = 4 * 1024 * 1024;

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
	AgesScript parsed;
	if (!readTable(bytes, symbolTable, parsed.symbols) ||
	    !readTable(bytes, resourceTable, parsed.resources) ||
	    symbolTable.offset + symbolTable.size != resourceTable.offset)
		return false;

	uint32 offset = resourceTable.offset + resourceTable.size;
	if (nextBlock < offset || nextBlock > bytes.size())
		return false;
	while (offset < nextBlock) {
		Common::String literal;
		if (!readString(header, nextBlock, offset, literal))
			return false;
		offset += literal.size() + 1;
		if (!literal.empty())
			parsed.literals.push_back(Common::move(literal));
	}

	*this = Common::move(parsed);
	return true;
}

} // namespace BlackDahlia
