#include "interface/CmdArgs.hpp"

namespace
{
	const BaseCmdArgs*& CurrentBaseCmdArgsPtr()
	{
		static const BaseCmdArgs s_DefaultArgs{};
		static const BaseCmdArgs* s_CurrentArgs = &s_DefaultArgs;
		return s_CurrentArgs;
	}
}

const BaseCmdArgs& GetBaseCmdArgs()
{
	return *CurrentBaseCmdArgsPtr();
}

void SetBaseCmdArgs(const BaseCmdArgs& args)
{
	CurrentBaseCmdArgsPtr() = &args;
}
