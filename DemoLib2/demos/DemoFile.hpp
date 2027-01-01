#pragma once

#include "BitIO/BitIOWriter.hpp"
#include "demos/DemoCommandType.hpp"
#include "demos/DemoHeader.hpp"
#include "net/data/IGameStreamElement.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

class IDemoCommand;

class DemoFile final : public IGameStreamElement
{
public:
	DemoHeader& GetHeader() { return m_Header; }
	const DemoHeader& GetHeader() const { return m_Header; }

	auto& GetCommands() { return m_Commands; }
	const auto& GetCommands() const { return m_Commands; }

	std::optional<int32_t> GetStopTick() const { return m_StopTick; }
	void SetStopTick(int32_t stopTick) { m_StopTick = stopTick; }
	void ClearStopTick() { m_StopTick.reset(); }

	bool WasTruncated() const { return m_Truncated; }

	void LoadFromFile(const std::filesystem::path& path);
	void SaveToFile(const std::filesystem::path& path) const;
	void LoadFromMemory(std::shared_ptr<const std::byte[]> data, size_t size);
	BitIOWriter SaveToMemory() const;

	void ApplyWorldState(WorldState& world) const override;

	using DemoCmdVec = std::vector<std::shared_ptr<IDemoCommand>>;

	static std::shared_ptr<IDemoCommand> ReadCommand(BitIOReader& reader, int32_t* outStopTick = nullptr, bool* outSawStop = nullptr);
	static DemoCmdVec& ReadCommands(BitIOReader& reader, DemoCmdVec& commands, std::optional<int32_t>* outStopTick = nullptr, bool* outTruncated = nullptr);

protected:
	void ReadElementInternal(BitIOReader& reader) override;
	void WriteElementInternal(BitIOWriter& writer) const override;
	IStreamElement* CreateNewInstance() const override { return new DemoFile(); }

private:
	static std::shared_ptr<IDemoCommand> CreateDemoCommand(DemoCommandType type);

	DemoHeader m_Header;
	DemoCmdVec m_Commands;
	std::optional<int32_t> m_StopTick;
	bool m_Truncated = false;
};