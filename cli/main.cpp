#include "DemoInspector.hpp"
#include "FixPipeline.hpp"

#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace
{
	void PrintMainUsage(std::ostream& os, const char* argv0)
	{
		os << "Usage:\n"
		   << "  " << argv0 << " <command> [options] [args...]\n\n"
		   << "DemoLib2 unified CLI for parsing, diagnosing, and rewriting Source Engine / TF2 .dem files.\n\n"
		   << "Commands:\n"
		   << "  parse       Parse a .dem file, show stream stats, and report repairable problems\n"
		   << "  rewrite     Rewrite a .dem file applying --fix=<list> and/or tick-range trimming\n"
		   << "  list-fixes  List all available fixes for --fix=...\n"
		   << "  help        Show help for dl2 or a specific command\n\n"
		   << "Examples:\n"
		   << "  " << argv0 << " parse match.dem\n"
		   << "  " << argv0 << " rewrite --fix=stutter match.dem match_fixed.dem\n"
		   << "  " << argv0 << " rewrite --fix=stutter,eof match.dem match_fixed.dem\n"
		   << "  " << argv0 << " rewrite --fix=stutter match.dem --dry-run\n"
		   << "  " << argv0 << " rewrite --end-tick=5000 match.dem clip.dem\n\n"
		   << "Run '" << argv0 << " help <command>' for command-specific options.\n";
	}

	void PrintParseUsage(std::ostream& os, const char* argv0)
	{
		os << "Usage:\n"
		   << "  " << argv0 << " parse <input.dem>\n\n"
		   << "Parses a .dem file in read-only mode, prints header metadata, tick rate, stream\n"
		   << "composition, and jitter statistics, and reports detected problems along with the\n"
		   << "recommended 'dl2 rewrite --fix=...' command.\n";
	}

	void PrintRewriteUsage(std::ostream& os, const char* argv0)
	{
		os << "Usage:\n"
		   << "  " << argv0 << " rewrite --fix=<fix1>[,<fix2>...] <input.dem> [output.dem] [options]\n"
		   << "  " << argv0 << " rewrite <input.dem> [output.dem] [--end-tick=<N>] [options]\n\n"
		   << "Rewrites a Source Engine / TF2 .dem file, applying a comma-separated pipeline of fixes\n"
		   << "and/or tick-range trimming while preserving raw network payload bytes losslessly.\n\n"
		   << "Available fixes (--fix=...):\n";
		for (const auto& desc : FixPipeline::GetRegisteredFixes())
			os << "  " << std::left << std::setw(12) << desc.m_Name << desc.m_Summary << "\n";
		os << "  " << std::left << std::setw(12) << "all" << "Run all registered fixes in order\n\n"
		   << "Options:\n"
		   << "      --fix=<list>          Comma-separated fixes to apply (can be repeated)\n"
		   << "  -i, --input=<path>        Input .dem file path\n"
		   << "  -o, --output=<path>       Output .dem file path (default: <stem>_fixed.dem)\n"
		   << "  -n, --dry-run             Analyze and print diagnostics without writing output\n"
		   << "      --start-tick=<N>      Only repair ticks >= N (earlier packets kept for delta state)\n"
		   << "      --end-tick=<N>        Trim demo after tick N\n"
		   << "      --preserve-origin     [stutter] Keep original viewOrigin (skip Pass 2)\n"
		   << "      --preserve-angles     [stutter] Keep original viewAngles/localViewAngles (skip Pass 3)\n"
		   << "      --preserve-usercmds   [stutter] Keep original dem_usercmd ticks (still enforces causality)\n"
		   << "      --smooth-window=<N>   [stutter] Hann drift-smoothing window in packets (default: 201)\n"
		   << "      --teleport-speed=<U>  [stutter] Teleport hard-cut threshold in units/tick (default: 100.0)\n"
		   << "      --allow-sourcetv      [stutter] Allow running on SourceTV/HLTV demos (refused by default)\n"
		   << "      --list-fixes          List available fixes and exit\n"
		   << "  -q, --quiet               Suppress diagnostic summary output\n"
		   << "  -h, --help                Show this help message\n";
	}

	void PrintFixList(std::ostream& os)
	{
		os << "Available fixes (use with 'dl2 rewrite --fix=<fix1>[,<fix2>...]'):\n";
		for (const auto& desc : FixPipeline::GetRegisteredFixes())
			os << "  " << std::left << std::setw(12) << desc.m_Name << desc.m_Summary << "\n";
		os << "  " << std::left << std::setw(12) << "all" << "Run all registered fixes in order\n";
	}

	int32_t ParseInt32(const std::string& flag, const std::string& value)
	{
		size_t pos = 0;
		long long parsed = 0;
		try
		{
			parsed = std::stoll(value, &pos, 10);
		}
		catch (const std::exception&)
		{
			throw std::invalid_argument("Invalid integer value for " + flag + ": " + value);
		}

		if (pos != value.size() ||
			parsed < std::numeric_limits<int32_t>::min() ||
			parsed > std::numeric_limits<int32_t>::max())
		{
			throw std::invalid_argument("Integer out of range for " + flag + ": " + value);
		}
		return static_cast<int32_t>(parsed);
	}

	size_t ParseSizeT(const std::string& flag, const std::string& value)
	{
		size_t pos = 0;
		unsigned long long parsed = 0;
		try
		{
			parsed = std::stoull(value, &pos, 10);
		}
		catch (const std::exception&)
		{
			throw std::invalid_argument("Invalid unsigned integer value for " + flag + ": " + value);
		}
		if (pos != value.size() || (!value.empty() && value[0] == '-'))
			throw std::invalid_argument("Invalid unsigned integer value for " + flag + ": " + value);
		return static_cast<size_t>(parsed);
	}

	double ParseDouble(const std::string& flag, const std::string& value)
	{
		size_t pos = 0;
		double parsed = 0.0;
		try
		{
			parsed = std::stod(value, &pos);
		}
		catch (const std::exception&)
		{
			throw std::invalid_argument("Invalid floating-point value for " + flag + ": " + value);
		}
		if (pos != value.size() || parsed < 0.0)
			throw std::invalid_argument("Invalid positive number for " + flag + ": " + value);
		return parsed;
	}

	std::filesystem::path DefaultOutputPath(const std::filesystem::path& inputPath)
	{
		const std::filesystem::path ext = inputPath.has_extension() ? inputPath.extension() : std::filesystem::path(".dem");
		return inputPath.parent_path() / (inputPath.stem().string() + "_fixed" + ext.string());
	}

	// Matches either "--name=value" or "--name value" (and optional short flag "-x value").
	bool MatchValueOption(
		const std::vector<std::string>& args,
		size_t& idx,
		std::string_view longName,
		std::string_view shortName,
		std::string& outValue)
	{
		const std::string& arg = args[idx];
		if (arg == longName || (!shortName.empty() && arg == shortName))
		{
			if (idx + 1 >= args.size())
				throw std::invalid_argument("Missing argument for option " + arg);
			outValue = args[++idx];
			return true;
		}
		const std::string prefix = std::string(longName) + "=";
		if (arg.size() >= prefix.size() && arg.compare(0, prefix.size(), prefix) == 0)
		{
			outValue = arg.substr(prefix.size());
			return true;
		}
		return false;
	}

	int RunParseCommand(const char* argv0, const std::vector<std::string>& args)
	{
		std::filesystem::path inputPath;
		for (size_t i = 0; i < args.size(); ++i)
		{
			const std::string& arg = args[i];
			std::string val;
			if (arg == "-h" || arg == "--help")
			{
				PrintParseUsage(std::cout, argv0);
				return 0;
			}
			else if (arg == "--fix" || arg.rfind("--fix=", 0) == 0)
			{
				throw std::invalid_argument(
					"'parse' is read-only. To apply fixes, run: " + std::string(argv0) + " rewrite " + arg + " <input.dem> [output.dem]");
			}
			else if (MatchValueOption(args, i, "--input", "-i", val))
			{
				inputPath = val;
			}
			else if (!arg.empty() && arg[0] == '-')
			{
				throw std::invalid_argument("Unknown option for 'parse': " + arg);
			}
			else if (inputPath.empty())
			{
				inputPath = arg;
			}
			else
			{
				throw std::invalid_argument("Unexpected extra argument for 'parse': " + arg);
			}
		}

		if (inputPath.empty())
			throw std::invalid_argument("No input .dem file specified. Usage: " + std::string(argv0) + " parse <input.dem>");

		DemoFile demo;
		demo.LoadFromFile(inputPath);
		const DemoInspection info = DemoInspector::Inspect(demo);
		std::cout << "File: " << inputPath.string() << "\n\n"
		          << DemoInspector::FormatReport(demo, info, inputPath, argv0);
		return 0;
	}

	int RunRewriteCommand(const char* argv0, const std::vector<std::string>& args)
	{
		std::filesystem::path inputPath;
		std::filesystem::path outputPath;
		FixPipelineOptions options{};
		bool dryRun = false;
		bool quiet = false;
		std::vector<std::string> positional;

		for (size_t i = 0; i < args.size(); ++i)
		{
			const std::string& arg = args[i];
			std::string val;

			if (arg == "-h" || arg == "--help")
			{
				PrintRewriteUsage(std::cout, argv0);
				return 0;
			}
			else if (arg == "--list-fixes")
			{
				PrintFixList(std::cout);
				return 0;
			}
			else if (MatchValueOption(args, i, "--fix", "", val))
			{
				FixPipeline::ParseFixSpec(val, options.m_Fixes);
			}
			else if (MatchValueOption(args, i, "--input", "-i", val))
			{
				inputPath = val;
			}
			else if (MatchValueOption(args, i, "--output", "-o", val))
			{
				outputPath = val;
			}
			else if (arg == "-n" || arg == "--dry-run")
			{
				dryRun = true;
			}
			else if (arg == "-q" || arg == "--quiet")
			{
				quiet = true;
			}
			else if (MatchValueOption(args, i, "--start-tick", "", val))
			{
				options.m_Stutter.m_StartTick = ParseInt32("--start-tick", val);
			}
			else if (MatchValueOption(args, i, "--end-tick", "", val))
			{
				options.m_Stutter.m_EndTick = ParseInt32("--end-tick", val);
			}
			else if (arg == "--preserve-origin")
			{
				options.m_Stutter.m_PreserveOrigin = true;
			}
			else if (arg == "--preserve-angles")
			{
				options.m_Stutter.m_PreserveAngles = true;
			}
			else if (arg == "--preserve-usercmds")
			{
				options.m_Stutter.m_PreserveUserCmdSpacing = true;
			}
			else if (MatchValueOption(args, i, "--smooth-window", "", val))
			{
				options.m_Stutter.m_SmoothWindow = ParseSizeT("--smooth-window", val);
			}
			else if (MatchValueOption(args, i, "--teleport-speed", "", val))
			{
				options.m_Stutter.m_TeleportSpeedThreshold = ParseDouble("--teleport-speed", val);
			}
			else if (arg == "--allow-sourcetv")
			{
				options.m_Stutter.m_AllowSourceTV = true;
			}
			else if (!arg.empty() && arg[0] == '-')
			{
				throw std::invalid_argument("Unknown option for 'rewrite': " + arg);
			}
			else
			{
				positional.push_back(arg);
			}
		}

		for (const auto& pos : positional)
		{
			if (inputPath.empty())
				inputPath = pos;
			else if (outputPath.empty())
				outputPath = pos;
			else
				throw std::invalid_argument("Unexpected extra positional argument: " + pos);
		}

		if (inputPath.empty())
			throw std::invalid_argument("No input .dem file specified. Run '" + std::string(argv0) + " help rewrite' for usage.");

		if (!dryRun && outputPath.empty())
			outputPath = DefaultOutputPath(inputPath);

		if (!dryRun && std::filesystem::exists(outputPath) && std::filesystem::equivalent(inputPath, outputPath))
		{
			throw std::invalid_argument(
				"Output path must not be the same file as the input path (write to a new file to avoid clobbering the original demo).");
		}

		// If no --fix was passed, rewrite acts as a lossless copy/trim (applying EofFix to update header & dem_stop).
		if (options.m_Fixes.empty())
			options.m_Fixes.push_back("eof");

		const FixPipelineResult result = FixPipeline::RunOnFile(inputPath, outputPath, options, dryRun);

		if (!quiet)
		{
			std::cout << "Input:  " << inputPath.string() << "\n";
			if (dryRun)
				std::cout << "Output: (dry-run; no file written)\n";
			else
				std::cout << "Output: " << outputPath.string() << "\n";

			std::cout << "Fixes:  ";
			for (size_t i = 0; i < result.m_AppliedFixes.size(); ++i)
			{
				if (i > 0)
					std::cout << ", ";
				std::cout << result.m_AppliedFixes[i];
			}
			std::cout << "\n\n";

			for (const auto& report : result.m_Reports)
				std::cout << report << "\n";

			if (!result.m_Warnings.empty())
			{
				std::cout << "Warnings:\n";
				for (const auto& w : result.m_Warnings)
					std::cout << "  - " << w << "\n";
			}
		}

		return 0;
	}
}

int main(int argc, char** argv)
{
	try
	{
		if (argc <= 1)
		{
			PrintMainUsage(std::cout, argv[0]);
			return 1;
		}

		std::vector<std::string> args;
		args.reserve(static_cast<size_t>(argc - 1));
		for (int i = 1; i < argc; ++i)
			args.emplace_back(argv[i]);

		const std::string& verb = args[0];

		if (verb == "-h" || verb == "--help")
		{
			PrintMainUsage(std::cout, argv[0]);
			return 0;
		}

		if (verb == "help")
		{
			if (args.size() >= 2)
			{
				if (args[1] == "parse")
				{
					PrintParseUsage(std::cout, argv[0]);
					return 0;
				}
				if (args[1] == "rewrite")
				{
					PrintRewriteUsage(std::cout, argv[0]);
					return 0;
				}
				if (args[1] == "list-fixes")
				{
					PrintFixList(std::cout);
					return 0;
				}
				throw std::invalid_argument("Unknown command \"" + args[1] + "\"");
			}
			PrintMainUsage(std::cout, argv[0]);
			return 0;
		}

		if (verb == "list-fixes" || verb == "--list-fixes")
		{
			PrintFixList(std::cout);
			return 0;
		}

		if (verb == "parse")
		{
			std::vector<std::string> subArgs(args.begin() + 1, args.end());
			return RunParseCommand(argv[0], subArgs);
		}

		if (verb == "rewrite")
		{
			std::vector<std::string> subArgs(args.begin() + 1, args.end());
			return RunRewriteCommand(argv[0], subArgs);
		}

		throw std::invalid_argument(
			"Unknown command \"" + verb + "\". Expected one of: parse, rewrite, list-fixes, help. Run '" +
			std::string(argv[0]) + " --help' for usage.");
	}
	catch (const std::exception& ex)
	{
		std::cerr << "Error: " << ex.what() << "\n";
		return 1;
	}
}
