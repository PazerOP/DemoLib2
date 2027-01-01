#include "FixPipeline.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>

namespace
{
	std::string NormalizeToken(std::string_view token)
	{
		size_t begin = 0;
		size_t end = token.size();
		while (begin < end && std::isspace(static_cast<unsigned char>(token[begin])))
			++begin;
		while (end > begin && std::isspace(static_cast<unsigned char>(token[end - 1])))
			--end;

		std::string out;
		out.reserve(end - begin);
		for (size_t i = begin; i < end; ++i)
			out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(token[i]))));
		return out;
	}

	bool IsKnownFix(std::string_view name)
	{
		for (const auto& desc : FixPipeline::GetRegisteredFixes())
		{
			if (desc.m_Name == name)
				return true;
		}
		return false;
	}

	std::string BuildValidFixList()
	{
		std::string list;
		for (const auto& desc : FixPipeline::GetRegisteredFixes())
		{
			if (!list.empty())
				list += ", ";
			list += desc.m_Name;
		}
		list += ", all";
		return list;
	}

	void AppendUnique(std::vector<std::string>& out, const std::string& name)
	{
		if (std::find(out.begin(), out.end(), name) == out.end())
			out.push_back(name);
	}
}

const std::vector<FixDescriptor>& FixPipeline::GetRegisteredFixes()
{
	static const std::vector<FixDescriptor> s_Fixes = {
		{ "stutter", "4-pass POV demo stutter repair (NET_Tick timing, viewOrigin, viewAngles, usercmd spacing)" },
		{ "eof",     "Repair crash-truncated demos, reconstruct header length/signon fields, and write dem_stop" },
	};
	return s_Fixes;
}

void FixPipeline::ParseFixSpec(std::string_view spec, std::vector<std::string>& outFixes)
{
	if (spec.empty())
		throw std::invalid_argument("Empty --fix specification. Valid fixes: " + BuildValidFixList());

	size_t pos = 0;
	bool parsedAny = false;
	while (pos <= spec.size())
	{
		const size_t comma = spec.find(',', pos);
		const std::string_view part = (comma == std::string_view::npos)
			? spec.substr(pos)
			: spec.substr(pos, comma - pos);

		const std::string name = NormalizeToken(part);
		if (!name.empty())
		{
			parsedAny = true;
			if (name == "all")
			{
				for (const auto& desc : GetRegisteredFixes())
					AppendUnique(outFixes, std::string(desc.m_Name));
			}
			else if (IsKnownFix(name))
			{
				AppendUnique(outFixes, name);
			}
			else
			{
				throw std::invalid_argument(
					"Unknown fix \"" + name + "\". Valid fixes: " + BuildValidFixList());
			}
		}

		if (comma == std::string_view::npos)
			break;
		pos = comma + 1;
	}

	if (!parsedAny)
		throw std::invalid_argument("Empty --fix specification. Valid fixes: " + BuildValidFixList());
}

FixPipelineResult FixPipeline::Run(DemoFile& demo, const FixPipelineOptions& options)
{
	if (options.m_Fixes.empty())
		throw std::invalid_argument("No fixes requested. Specify --fix=<fix1>[,<fix2>,...] (valid: " + BuildValidFixList() + ").");

	FixPipelineResult result{};

	for (const auto& rawName : options.m_Fixes)
	{
		const std::string name = NormalizeToken(rawName);
		if (name == "stutter")
		{
			StutterFixStats stats = StutterFixer::FixDemo(demo, options.m_Stutter);
			result.m_Reports.push_back(StutterFixer::FormatReport(stats, options.m_Stutter));
			for (const auto& w : stats.m_Warnings)
				result.m_Warnings.push_back(w);
			result.m_StutterStats = std::move(stats);
			result.m_AppliedFixes.push_back(name);
		}
		else if (name == "eof")
		{
			EofFixOptions eofOpts{};
			eofOpts.m_StartTick = options.m_Stutter.m_StartTick;
			eofOpts.m_EndTick = options.m_Stutter.m_EndTick;
			eofOpts.m_FallbackTickInterval = options.m_Stutter.m_FallbackTickInterval;

			EofFixStats stats = EofFix::Apply(demo, eofOpts);
			result.m_Reports.push_back(EofFix::FormatReport(stats));
			for (const auto& w : stats.m_Warnings)
				result.m_Warnings.push_back(w);
			result.m_EofStats = std::move(stats);
			result.m_AppliedFixes.push_back(name);
		}
		else
		{
			throw std::invalid_argument("Unknown fix \"" + rawName + "\". Valid fixes: " + BuildValidFixList());
		}
	}

	return result;
}

FixPipelineResult FixPipeline::RunOnFile(
	const std::filesystem::path& inputPath,
	const std::filesystem::path& outputPath,
	const FixPipelineOptions& options,
	bool dryRun)
{
	DemoFile demo;
	demo.LoadFromFile(inputPath);
	FixPipelineResult result = Run(demo, options);

	if (!dryRun)
		demo.SaveToFile(outputPath);

	return result;
}
