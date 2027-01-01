#pragma once

#include "demos/DemoFile.hpp"
#include "fixes/EofFix.hpp"
#include "fixes/StutterFix.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct FixDescriptor
{
	std::string_view m_Name;
	std::string_view m_Summary;
};

struct FixPipelineOptions
{
	// Ordered list of fix names (e.g., {"stutter"}, {"stutter", "eof"}, {"all"}).
	std::vector<std::string> m_Fixes;

	// Shared/per-fix options.
	StutterFixOptions m_Stutter{};
};

struct FixPipelineResult
{
	std::vector<std::string> m_AppliedFixes;
	std::optional<StutterFixStats> m_StutterStats;
	std::optional<EofFixStats> m_EofStats;
	std::vector<std::string> m_Reports;
	std::vector<std::string> m_Warnings;
};

class FixPipeline
{
public:
	static const std::vector<FixDescriptor>& GetRegisteredFixes();

	// Parses a comma-separated fix list (e.g. "stutter,eof") and appends validated canonical fix names.
	static void ParseFixSpec(std::string_view spec, std::vector<std::string>& outFixes);

	static FixPipelineResult Run(DemoFile& demo, const FixPipelineOptions& options);
	static FixPipelineResult RunOnFile(
		const std::filesystem::path& inputPath,
		const std::filesystem::path& outputPath,
		const FixPipelineOptions& options,
		bool dryRun = false);
};
