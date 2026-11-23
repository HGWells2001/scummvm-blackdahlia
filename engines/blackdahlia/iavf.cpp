/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "blackdahlia/iavf.h"

#include "common/endian.h"
#include "common/memstream.h"

namespace BlackDahlia {

static const uint32 kSmackerHeader = 104;
static const uint32 kMaxSetup = 4 * 1024 * 1024;
static const uint32 kMaxTrack = 128 * 1024 * 1024;

uint32 IavfMovie::toMilliseconds(uint32 audioPosition) const {
	return static_cast<uint64>(audioPosition) * 1000 / (sampleRate * channels * (bits / 8));
}

bool IavfMovie::load(Common::SeekableReadStream &input) {
	if (input.size() < 145 || input.readUint32BE() != MKTAG('I', 'A', 'V', 'F') ||
	    input.readUint32BE() != MKTAG('2', '.', '0', '0'))
		return false;

	input.seek(28);
	sampleRate = input.readUint16LE();
	channels = input.readByte();
	bits = input.readByte();
	if (!sampleRate || (channels != 1 && channels != 2) || (bits != 8 && bits != 16))
		return false;

	// The preloads supply the Smacker header, frame types and Huffman trees.
	Common::Array<Common::Array<byte> > preloads;
	IavfFrame pending = {};
	bool hasPending = false;
	uint32 audioPosition = 0;
	input.seek(145);
	while (input.size() - input.pos() >= 14) {
		const uint16 command = input.readUint16LE();
		const uint32 first = input.readUint32LE();
		const uint32 second = input.readUint32LE();
		const uint32 third = input.readUint32LE();
		const int64 left = input.size() - input.pos();
		switch (command) {
		case 0x66: { // PCM chunk, including any implied silence.
			if (third > second || third > left || second > kMaxTrack - audio.size())
				return false;
			const uint32 offset = audio.size();
			audio.resize(offset + second, bits == 8 ? 128 : 0);
			if (third && input.read(&audio[offset], third) != third)
				return false;
			break;
		}
		case 0x67: // Present the next frame at this position in the PCM track.
			audioPosition = second;
			break;
		case 0x68: // The preview clears between every segment.
		case 0x75: // Prebuffer control.
			break;
		case 0x6c: { // Frame payload. Low bits of the size hold Smacker flags.
			const uint32 size = first & ~3U;
			if (segments.empty() || hasPending || !size || size > left)
				return false;
			pending = {input.pos(), first, audioPosition};
			hasPending = true;
			if (!input.skip(size))
				return false;
			break;
		}
		case 0x77: // Present the loaded packet.
			if (!hasPending || segments.back().frames.size() >= 10000)
				return false;
			segments.back().frames.push_back(pending);
			hasPending = false;
			break;
		case 0x78: // Cache setup for a later branch.
			if (!first || first > 128 || second < kSmackerHeader || second > kMaxSetup || second > left)
				return false;
			if (preloads.size() <= first)
				preloads.resize(first + 1);
			if (!preloads[first].empty())
				return false;
			preloads[first].resize(second);
			if (input.read(preloads[first].data(), second) != second)
				return false;
			break;
		case 0x7d: { // Use a preloaded Smacker with a name and a region descriptor.
			if (hasPending || second >= preloads.size() || preloads[second].size() != first ||
			    first < kSmackerHeader || left < 24 || segments.size() >= 128)
				return false;
			const uint32 nameLength = input.readUint32LE();
			if (nameLength > left - 24 || !input.skip(nameLength + 20))
				return false;
			segments.push_back(IavfSegment());
			segments.back().setup = Common::move(preloads[second]);
			break;
		}
		case 0x70:
			return !hasPending && !segments.empty() && !audio.empty() &&
			       audioPosition <= audio.size() && !(audio.size() % (channels * (bits / 8)));
		default:
			return false;
		}
	}
	return false;
}

Common::SeekableReadStream *IavfSegment::openSmacker(Common::SeekableReadStream &input) const {
	const byte *header = setup.data();
	if (setup.size() < kSmackerHeader || READ_BE_UINT32(header) != MKTAG('S', 'M', 'K', '2'))
		return nullptr;

	const uint32 width = READ_LE_UINT32(header + 4);
	const uint32 height = READ_LE_UINT32(header + 8);
	const uint32 flags = READ_LE_UINT32(header + 20);
	const uint32 declaredFrames = READ_LE_UINT32(header + 12);
	const uint32 treeSize = READ_LE_UINT32(header + 52);
	if (!width || width > 640 || width % 4 || !height || height > 480 || height % 4 ||
	    (flags & 1) || !declaredFrames || frames.size() != declaredFrames ||
	    static_cast<uint64>(kSmackerHeader) + declaredFrames + treeSize > setup.size())
		return nullptr;

	const uint32 prefixSize = kSmackerHeader + frames.size() * 4;
	const uint32 treeEnd = prefixSize + frames.size() + treeSize;
	uint64 size = treeEnd;
	for (const auto &frame : frames)
		size += frame.size & ~3U;
	if (size > kMaxTrack)
		return nullptr;

	byte *stream = static_cast<byte *>(malloc(size));
	if (!stream)
		return nullptr;

	memcpy(stream, header, kSmackerHeader);
	memcpy(stream + prefixSize, header + kSmackerHeader, treeEnd - prefixSize);

	uint32 offset = treeEnd;
	for (uint32 i = 0; i < frames.size(); ++i) {
		const IavfFrame &frame = frames[i];
		const uint32 frameBytes = frame.size & ~3U;
		WRITE_LE_UINT32(stream + kSmackerHeader + i * 4, frame.size);
		if (!input.seek(frame.offset) || input.read(stream + offset, frameBytes) != frameBytes) {
			free(stream);
			return nullptr;
		}
		offset += frameBytes;
	}
	return new Common::MemoryReadStream(stream, offset, DisposeAfterUse::YES);
}

} // namespace BlackDahlia
