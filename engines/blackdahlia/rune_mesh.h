/* ScummVM - Graphic Adventure Engine
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef BLACKDAHLIA_RUNE_MESH_H
#define BLACKDAHLIA_RUNE_MESH_H

#include <cmath>

#include "common/algorithm.h"
#include "common/array.h"
#include "common/rect.h"
#include "common/str.h"
#include "common/stream.h"
#include "graphics/surface.h"

namespace BlackDahlia {

struct RuneVector {
	float x, y, z;
};

struct RuneFace {
	uint32 vertices[3];
	uint32 normal;
	uint32 material;
};

struct RuneMaterial {
	uint16 texture;
	uint32 mapping;
};

struct RuneMapping {
	float uOrigin, ux, uy, uz;
	float vOrigin, vx, vy, vz;

	// The renderer subtracts the world-space origin when it moves these axes to the camera.
	float u(const RuneVector &p) const { return uOrigin + ux * p.x + uy * p.y + uz * p.z; }
	float v(const RuneVector &p) const { return vOrigin + vx * p.x + vy * p.y + vz * p.z; }
};

struct RunePart {
	RuneVector center;
	Common::Array<RuneVector> vertices, normals;
	Common::Array<RuneFace> faces;
	Common::Array<RuneMaterial> materials;
	Common::Array<Common::String> textures;
	Common::Array<RuneMapping> mappings;
};

// The version 4 PART reader in the Italian game starts at VA 0x46b940.
class RuneMesh {
public:
	bool load(Common::SeekableReadStream &stream) {
		if (stream.readUint32BE() != MKTAG('P', 'H', 'S', 'G'))
			return false;
		const uint count = stream.readUint32LE();
		if (!count || count > 32 || stream.readUint32LE() || stream.readSint32LE() != -4)
			return false;
		parts.resize(count);
		for (auto &part : parts) {
			if (!readPart(stream, part))
				return false;
		}
		return !stream.err() && stream.pos() == stream.size();
	}

	Common::Array<RunePart> parts;

private:
	static bool arraySize(Common::SeekableReadStream &stream, uint entrySize, uint &count) {
		count = stream.readUint32LE();
		if (!count || count > 512 || stream.size() - stream.pos() < int64((count + 31) / 32 * 4 + count * entrySize))
			return false;
		for (uint word = 0; word < (count + 31) / 32; ++word) {
			if (stream.readUint32LE())
				return false;
		}
		return true;
	}

	static RuneVector vector(Common::SeekableReadStream &stream) {
		return {float(stream.readSint32LE()), float(stream.readSint32LE()), float(stream.readSint32LE())};
	}

	static bool vectors(Common::SeekableReadStream &stream, Common::Array<RuneVector> &result) {
		uint count;
		if (!arraySize(stream, 12, count))
			return false;
		result.resize(count);
		for (auto &value : result) {
			value = vector(stream);
			if (std::fabs(value.x) > 65536 || std::fabs(value.y) > 65536 || std::fabs(value.z) > 65536)
				return false;
		}
		return true;
	}

	static bool readPart(Common::SeekableReadStream &stream, RunePart &part) {
		if (stream.readUint32BE() != MKTAG('T', 'R', 'A', 'P') || !stream.skip(4))
			return false;
		part.center = vector(stream);
		if (std::fabs(part.center.x) > 65536 || std::fabs(part.center.y) > 65536 || std::fabs(part.center.z) > 65536)
			return false;
		uint count;
		if (!stream.skip(24) || !vectors(stream, part.vertices) || !arraySize(stream, 40, count))
			return false;
		part.faces.resize(count);
		for (auto &face : part.faces) {
			if (!stream.skip(8))
				return false;
			for (auto &index : face.vertices) {
				const uint vertex = stream.readUint32LE();
				if (!vertex || vertex > part.vertices.size())
					return false;
				index = vertex - 1;
			}
			if (!stream.skip(8))
				return false;
			face.normal = stream.readUint32LE();
			face.material = stream.readUint32LE();
			if (!stream.skip(4))
				return false;
		}
		if (!vectors(stream, part.normals) || !arraySize(stream, 16, count))
			return false;
		part.materials.resize(count);
		for (auto &material : part.materials) {
			stream.readUint32LE(); // Diffuse material attributes.
			material.texture = stream.readUint16LE();
			if (stream.readUint16LE()) // No second texture in the P2 models.
				return false;
			material.mapping = stream.readUint32LE();
			stream.readUint32LE(); // Material tint.
		}
		if (!arraySize(stream, 8, count))
			return false;
		part.textures.resize(count);
		for (auto &name : part.textures) {
			char bytes[9] = {};
			if (stream.read(bytes, 8) != 8)
				return false;
			name = bytes;
		}
		if (!arraySize(stream, 32, count))
			return false;
		part.mappings.resize(count);
		for (auto &mapping : part.mappings) {
			float values[8];
			for (float &value : values) {
				value = stream.readFloatLE();
				if (!std::isfinite(value) || std::fabs(value) > 65536)
					return false;
			}
			// Two offsets, followed by the U and V gradients used at 0x46aba3 and 0x46ac81.
			mapping = {values[0], values[2], values[3], values[4], values[1], values[5], values[6], values[7]};
		}
		for (const auto &face : part.faces) {
			if (face.normal >= part.normals.size() || face.material >= part.materials.size())
				return false;
		}
		for (const auto &material : part.materials) {
			if (material.texture > part.textures.size() || material.mapping >= part.mappings.size())
				return false;
		}
		return stream.skip(4);
	}
};

struct RuneRotation {
	float sinPitch, cosPitch, sinYaw, cosYaw;

	RuneRotation(float pitch, float yaw)
		: sinPitch(std::sin(pitch)), cosPitch(std::cos(pitch)), sinYaw(std::sin(yaw)), cosYaw(std::cos(yaw)) {}

	RuneVector apply(const RuneVector &point) const {
		const float z = cosYaw * point.z - sinYaw * point.x;
		return {cosYaw * point.x + sinYaw * point.z,
		        cosPitch * point.y - sinPitch * z,
		        sinPitch * point.y + cosPitch * z};
	}

	static RuneRotation facing(const RuneVector &normal) {
		return RuneRotation(std::atan2(normal.y, std::sqrt(normal.x * normal.x + normal.z * normal.z)),
		                    std::atan2(-normal.x, normal.z));
	}
};

struct RuneVertexOnScreen {
	float x, y, depth, u, v;
};

// Depth and object ids use the same coverage test as the displayed polygons.
class RuneRasterizer {
public:
	RuneRasterizer(Graphics::Surface &target, const Common::Rect &area)
		: _target(target), _area(area) {
		_depth.resize(area.width() * area.height());
		_colorDepth.resize(_depth.size());
		_objects.resize(_depth.size());
		clear();
	}

	void clear() {
		Common::fill(_depth.begin(), _depth.end(), -1e20f);
		Common::fill(_colorDepth.begin(), _colorDepth.end(), -1e20f);
		Common::fill(_objects.begin(), _objects.end(), int8(-1));
	}

	int objectAt(const Common::Point &point) const {
		return _area.contains(point) ? _objects[(point.y - _area.top) * _area.width() + point.x - _area.left] : -1;
	}

	void draw(const RuneVertexOnScreen (&vertices)[3], const Graphics::Surface *texture, byte color, int8 object,
	          bool wireframe, bool useColorKey = true) {
		const auto &a = vertices[0];
		const auto &b = vertices[1];
		const auto &c = vertices[2];
		const float area = edge(a, b, c.x, c.y);
		if (std::fabs(area) < 0.001f)
			return;
		if (wireframe) {
			for (uint i = 0; i < 3; ++i) {
				const auto &start = vertices[i];
				const auto &end = vertices[(i + 1) % 3];
				_target.drawLine(int(std::round(start.x)), int(std::round(start.y)),
				                 int(std::round(end.x)), int(std::round(end.y)), color);
			}
		}
		Common::Rect bounds(int(std::floor(MIN(a.x, MIN(b.x, c.x)))),
		                    int(std::floor(MIN(a.y, MIN(b.y, c.y)))),
		                    int(std::ceil(MAX(a.x, MAX(b.x, c.x)))),
		                    int(std::ceil(MAX(a.y, MAX(b.y, c.y)))));
		bounds.clip(_area);
		for (int y = bounds.top; y < bounds.bottom; ++y) {
			for (int x = bounds.left; x < bounds.right; ++x) {
				const float wa = edge(b, c, x + 0.5f, y + 0.5f) / area;
				const float wb = edge(c, a, x + 0.5f, y + 0.5f) / area;
				const float wc = 1 - wa - wb;
				if (wa < 0 || wb < 0 || wc < 0)
					continue;
				const float depth = a.depth * wa + b.depth * wb + c.depth * wc;
				const uint index = (y - _area.top) * _area.width() + x - _area.left;
				if (depth >= _depth[index]) {
					_depth[index] = depth;
					_objects[index] = object;
				}
				if (wireframe || depth < _colorDepth[index])
					continue;
				byte pixel = color;
				if (texture) {
					const float aw = a.depth * wa;
					const float bw = b.depth * wb;
					const float cw = c.depth * wc;
					const int u = wrap((a.u * aw + b.u * bw + c.u * cw) / depth, texture->w);
					const int v = wrap((a.v * aw + b.v * bw + c.v * cw) / depth, texture->h);
					const byte texel = *static_cast<const byte *>(texture->getBasePtr(u, v));
					if (!useColorKey || (texel != 4 && texel != 252))
						pixel = texel;
				}
				_target.setPixel(x, y, pixel);
				_colorDepth[index] = depth;
			}
		}
	}

private:
	static float edge(const RuneVertexOnScreen &a, const RuneVertexOnScreen &b, float x, float y) {
		return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
	}

	static int wrap(float value, int width) {
		const int position = int(std::fmod(std::floor(value), float(width)));
		return position < 0 ? position + width : position;
	}

	Graphics::Surface &_target;
	Common::Rect _area;
	Common::Array<float> _depth;
	Common::Array<float> _colorDepth;
	Common::Array<int8> _objects;
};

} // namespace BlackDahlia

#endif
