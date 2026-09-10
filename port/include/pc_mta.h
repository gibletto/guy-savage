#ifndef GS_PC_MTA_H
#define GS_PC_MTA_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gs
{
	struct MtaTrack
	{
		std::vector<std::uint8_t> pcm;
		std::array<std::int8_t, 64> automation{};
	};

	bool DecodeMta(void const* data, std::size_t size,
		std::array<MtaTrack, 3>& tracks);
}

#endif
