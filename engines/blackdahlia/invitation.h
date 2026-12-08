/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef BLACKDAHLIA_INVITATION_H
#define BLACKDAHLIA_INVITATION_H

#include "blackdahlia/rune_mesh.h"
#include "graphics/managed_surface.h"

namespace BlackDahlia {

struct InvitationFold {
	int8 x = 0, y = 0;
	int8 level = 0;
	bool back = false;

	int side(const Common::Point &p) const { return x * p.x + y * p.y - level; }
	bool valid() const {
		return ABS(x) <= 1 && ABS(y) <= 1 && (x || y) && ABS(level) <= 70;
	}
};

static constexpr uint kInvitationFoldLimit = 16;
static constexpr int kInvitationTurn = 1440;

// Each GS part supplies one of the 32 triangles in the creased sheet.
class FoldingInvitation {
public:
	bool reset(const RuneMesh &mesh) {
		if (mesh.parts.size() != kTriangles)
			return false;
		for (uint i = 0; i < kTriangles; ++i) {
			const auto &part = mesh.parts[i];
			if (part.faces.size() != 2)
				return false;
			for (uint j = 0; j < 3; ++j) {
				const auto &point = part.vertices[part.faces[1].vertices[j]];
				const int x = int(part.center.x + point.x) + 3400;
				const int y = -int(part.center.z + point.z) - 1700;
				if (ABS(x) > 3400 || ABS(y) > 3400 || x % 1700 || y % 1700)
					return false;
				_flat[i].points[j] = Common::Point(x / 1700, y / 1700);
			}
			_flat[i].layer = i;
			_triangles[i] = _flat[i];
		}
		return true;
	}

	void restore(const Common::Array<InvitationFold> &history) {
		for (uint i = 0; i < kTriangles; ++i)
			_triangles[i] = _flat[i];
		for (const auto &fold : history)
			apply(fold);
	}

	uint32 moving(const InvitationFold &fold) const {
		if (!fold.valid())
			return 0;
		uint32 mask = 0;
		bool stationary = false;
		for (uint i = 0; i < kTriangles; ++i) {
			const auto &points = _triangles[i].points;
			const int a = fold.side(points[0]), b = fold.side(points[1]), c = fold.side(points[2]);
			const int lo = MIN(a, MIN(b, c)), hi = MAX(a, MAX(b, c));
			if (lo < 0 && hi > 0)
				return 0;
			if (hi > 0)
				mask |= uint32(1) << i;
			stationary |= lo < 0;
		}
		return stationary ? mask : 0;
	}

	bool apply(const InvitationFold &fold) {
		const uint32 mask = moving(fold);
		if (!mask)
			return false;
		uint ordered[kTriangles];
		for (uint i = 0; i < kTriangles; ++i)
			ordered[_triangles[i].layer] = i;
		const int divisor = fold.x * fold.x + fold.y * fold.y;
		uint next = 0;
		if (!fold.back)
			for (uint i : ordered)
				if (!(mask & (uint32(1) << i)))
					_triangles[i].layer = next++;
		for (int rank = kTriangles - 1; rank >= 0; --rank) {
			const uint i = ordered[rank];
			if (!(mask & (uint32(1) << i)))
				continue;
			_triangles[i].layer = next++;
			for (auto &point : _triangles[i].points) {
				const int twiceDistance = 2 * fold.side(point) / divisor;
				point.x -= fold.x * twiceDistance;
				point.y -= fold.y * twiceDistance;
			}
		}
		if (fold.back)
			for (uint i : ordered)
				if (!(mask & (uint32(1) << i)))
					_triangles[i].layer = next++;
		return true;
	}

	void draw(RuneRasterizer &raster, const Graphics::ManagedSurface (&art)[2], Common::Point angles,
	          const InvitationFold &fold = {}, float progress = 0) {
		const float radians = float(M_PI) / (kInvitationTurn / 2);
		const RuneRotation rotation(angles.y * radians, angles.x * radians);
		_back = rotation.cosPitch * rotation.cosYaw < 0;
		const uint32 mask = progress ? moving(fold) : 0;
		const float c = std::cos(progress * float(M_PI)), s = std::sin(progress * float(M_PI));
		const float divisor = fold.x * fold.x + fold.y * fold.y;
		raster.clear();
		for (uint i = 0; i < kTriangles; ++i) {
			for (uint j = 0; j < 3; ++j) {
				const auto &p = _triangles[i].points[j];
				RuneVector v = {float(p.x), -float(p.y), (_triangles[i].layer - 15.5f) * 0.002f};
				if (mask & (uint32(1) << i)) {
					const float displacement = fold.side(p) / divisor;
					v.x -= fold.x * displacement * (1 - c);
					v.y += fold.y * displacement * (1 - c);
					v.z = v.z * c + (fold.back ? -1 : 1) * s * displacement * std::sqrt(divisor);
				}
				const auto camera = rotation.apply(v);
				const float depth = 1 / (6.2f - camera.z);
				_projected[i][j] = {249 + 512 * camera.x * depth, 224 - 480 * camera.y * depth, depth, 0, 0};
			}
			const auto &a = _projected[i][0];
			const auto &b = _projected[i][1];
			const auto &c0 = _projected[i][2];
			const bool back = ((b.x - a.x) * (c0.y - a.y) - (b.y - a.y) * (c0.x - a.x)) *
			                  winding(_flat[i].points) < 0;
			for (uint j = 0; j < 3; ++j) {
				const auto &p = _flat[i].points[j];
				_projected[i][j].u = (2 + (back ? -p.x : p.x)) * 127.999f;
				_projected[i][j].v = (2 + p.y) * 127.999f;
			}
			raster.draw(_projected[i], &art[back].rawSurface(), 0, i, false, false);
		}
	}

	// With the cursor near a crease, the triangle on its side determines the flap.
	InvitationFold pick(const RuneRasterizer &raster, Common::Point pointer) const {
		const int i = raster.objectAt(pointer);
		if (i < 0)
			return {};
		const auto &points = _triangles[i].points;
		InvitationFold nearest;
		float distance = 14;
		for (uint j = 0; j < 3; ++j) {
			const uint next = (j + 1) % 3;
			const auto delta = points[next] - points[j];
			InvitationFold fold;
			fold.x = delta.y;
			fold.y = -delta.x;
			fold.level = fold.x * points[j].x + fold.y * points[j].y;
			if (fold.side(points[(j + 2) % 3]) < 0) {
				fold.x = -fold.x;
				fold.y = -fold.y;
				fold.level = -fold.level;
			}
			fold.back = _back;
			const float d = edgeDistance(_projected[i][j], _projected[i][next], pointer);
			if (d < distance && moving(fold) && hasOppositeEdge(fold, points[j], points[next])) {
				nearest = fold;
				distance = d;
			}
		}
		return nearest;
	}

	bool atOuterFold(const RuneRasterizer &raster, Common::Point pointer, const InvitationFold &last) const {
		const int i = raster.objectAt(pointer);
		if (i < 0)
			return false;
		for (uint j = 0; j < 3; ++j) {
			const uint next = (j + 1) % 3;
			if (!last.side(_triangles[i].points[j]) && !last.side(_triangles[i].points[next]) &&
			    edgeDistance(_projected[i][j], _projected[i][next], pointer) < 12)
				return true;
		}
		return false;
	}

private:
	static constexpr int kTriangles = 32;
	struct Triangle {
		Common::Point points[3];
		uint layer;
	};
	Triangle _flat[kTriangles], _triangles[kTriangles];
	RuneVertexOnScreen _projected[kTriangles][3];
	bool _back = false;

	static int winding(const Common::Point (&points)[3]) {
		const auto u = points[1] - points[0];
		const auto v = points[2] - points[0];
		return u.x * v.y - u.y * v.x;
	}

	static float edgeDistance(const RuneVertexOnScreen &a, const RuneVertexOnScreen &b, Common::Point p) {
		const float x = b.x - a.x, y = b.y - a.y;
		const float norm = x * x + y * y;
		if (norm < 1)
			return 100;
		return std::fabs(x * (p.y - a.y) - y * (p.x - a.x)) / std::sqrt(norm);
	}

	bool hasOppositeEdge(const InvitationFold &fold, Common::Point a, Common::Point b) const {
		for (const auto &triangle : _triangles) {
			bool hasA = false, hasB = false, opposite = false;
			for (const auto &point : triangle.points) {
				hasA |= point == a;
				hasB |= point == b;
				opposite |= fold.side(point) < 0;
			}
			if (hasA && hasB && opposite)
				return true;
		}
		return false;
	}
};

} // namespace BlackDahlia

#endif
