/* ScummVM - Graphic Adventure Engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "base/plugins.h"
#include "engines/advancedDetector.h"

namespace BlackDahlia {

static const PlainGameDescriptor kGames[] = {
	{"blackdahlia", "Black Dahlia"},
	{nullptr, nullptr}
};

static const ADGameDescription kEditions[] = {
	{
		"blackdahlia", "Media preview",
		AD_ENTRY3s("BDAHLIA/SCRIPT/BD.AEX", "a07a078789287687dcab38065838d6c7", 1139,
		           "BDAHLIA/INTERFAC/MAINMENU/MAINMENU.SMK", "7c9baa6dbd93fe902c27e3ec97da2ad9", 1434368,
		           "P1A/BDINTRO.TSH", "48d1e131614bce12713133bec1ba1091", 61160748),
		Common::UNK_LANG, Common::kPlatformWindows, ADGF_UNSTABLE, GUIO1(GUIO_NOASPECT)
	},
	AD_TABLE_END_MARKER
};

class Detection final : public AdvancedMetaEngineDetection<ADGameDescription> {
public:
	Detection() : AdvancedMetaEngineDetection(kEditions, kGames) {
		_flags = kADFlagMatchFullPaths;
		_maxScanDepth = 4;
	}

	const char *getName() const override { return "blackdahlia"; }
	const char *getEngineName() const override { return "Black Dahlia"; }
	const char *getOriginalCopyright() const override { return "Black Dahlia (C) 1998 Take-Two Interactive"; }
};

} // namespace BlackDahlia

REGISTER_PLUGIN_STATIC(BLACKDAHLIA_DETECTION, PLUGIN_TYPE_ENGINE_DETECTION, BlackDahlia::Detection);
