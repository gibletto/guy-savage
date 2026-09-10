#include "pc_mta.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

namespace
{
	constexpr std::uint32_t StreamTypeMta = 0x00110001U;
	constexpr std::uint32_t StreamTypeEnd = 0x000000f0U;
	constexpr std::size_t StreamTagSize = 16;
	constexpr std::size_t MtaHeaderSize = 2048;
	constexpr std::size_t MtaHeadOffset = 64;
	constexpr std::size_t MtaChannelOffset = 248;
	constexpr std::size_t MtaChannelSize = 112;
	constexpr std::size_t MtaAutomationOffset = 48;
	constexpr std::size_t MtaDataHeaderOffset = 2040;
	constexpr std::size_t MtaStereoBlockSize = 272;
	constexpr std::size_t MtaFramesPerBlock = 256;
	constexpr std::size_t MtaPcmBytesPerBlock = MtaFramesPerBlock * 4;

	constexpr std::int16_t MtaDelta[32][8] = {
		{    1,    5,    9,   13,   16,   20,   24,   28 },
		{    2,    6,   11,   15,   20,   24,   29,   33 },
		{    2,    7,   13,   18,   23,   28,   34,   39 },
		{    3,    9,   15,   21,   28,   34,   40,   46 },
		{    3,   11,   18,   26,   33,   41,   48,   56 },
		{    4,   13,   22,   31,   40,   49,   58,   67 },
		{    5,   16,   26,   37,   48,   59,   69,   80 },
		{    6,   19,   31,   44,   57,   70,   82,   95 },
		{    7,   22,   38,   53,   68,   83,   99,  114 },
		{    9,   27,   45,   63,   81,   99,  117,  135 },
		{   10,   32,   53,   75,   96,  118,  139,  161 },
		{   12,   38,   64,   90,  115,  141,  167,  193 },
		{   15,   45,   76,  106,  137,  167,  198,  228 },
		{   18,   54,   91,  127,  164,  200,  237,  273 },
		{   21,   65,  108,  152,  195,  239,  282,  326 },
		{   25,   77,  129,  181,  232,  284,  336,  388 },
		{   30,   92,  153,  215,  276,  338,  399,  461 },
		{   36,  109,  183,  256,  329,  402,  476,  549 },
		{   43,  130,  218,  305,  392,  479,  567,  654 },
		{   52,  156,  260,  364,  468,  572,  676,  780 },
		{   62,  186,  310,  434,  558,  682,  806,  930 },
		{   73,  221,  368,  516,  663,  811,  958, 1106 },
		{   87,  263,  439,  615,  790,  966, 1142, 1318 },
		{  104,  314,  523,  733,  942, 1152, 1361, 1571 },
		{  124,  374,  623,  873, 1122, 1372, 1621, 1871 },
		{  148,  445,  743, 1040, 1337, 1634, 1932, 2229 },
		{  177,  531,  885, 1239, 1593, 1947, 2301, 2655 },
		{  210,  632, 1053, 1475, 1896, 2318, 2739, 3161 },
		{  251,  753, 1255, 1757, 2260, 2762, 3264, 3766 },
		{  299,  897, 1495, 2093, 2692, 3290, 3888, 4486 },
		{  356, 1068, 1781, 2493, 3206, 3918, 4631, 5343 },
		{  424, 1273, 2121, 2970, 3819, 4668, 5516, 6365 },
	};

	std::uint32_t ReadLe32(std::uint8_t const* data)
	{
		return static_cast<std::uint32_t>(data[0]) |
			static_cast<std::uint32_t>(data[1]) << 8 |
			static_cast<std::uint32_t>(data[2]) << 16 |
			static_cast<std::uint32_t>(data[3]) << 24;
	}

	std::int16_t ReadLe16Signed(std::uint8_t const* data)
	{
		return static_cast<std::int16_t>(static_cast<std::uint16_t>(data[0]) |
			static_cast<std::uint16_t>(data[1]) << 8);
	}

	int ShiftRight14(int value)
	{
		if (value >= 0) return value / 0x4000;
		return -((-value + 0x3fff) / 0x4000);
	}

	unsigned NextRate(unsigned rate, unsigned magnitude)
	{
		if (magnitude < 4) return rate == 0 ? 0 : rate - 1;
		return (std::min)(31U, rate + 2U * (magnitude - 3U));
	}

	bool DecodeChannel(std::uint8_t const* source, std::size_t source_size,
		std::size_t compressed_offset, std::size_t output_offset,
		std::array<std::int16_t, MtaFramesPerBlock * 2>& output)
	{
		if (source_size < MtaStereoBlockSize ||
			compressed_offset + 128 > source_size)
		{
			return false;
		}
		int pcm = ReadLe16Signed(source + (output_offset == 0 ? 8 : 12));
		const int initial_rate = ReadLe16Signed(
			source + (output_offset == 0 ? 4 : 6));
		if (initial_rate < 0 || initial_rate >= 32) return false;
		unsigned rate = static_cast<unsigned>(initial_rate);
		for (std::size_t sample = 0; sample < MtaFramesPerBlock; ++sample)
		{
			const std::uint8_t packed = source[compressed_offset + sample / 2];
			const unsigned nibble = (sample & 1U) == 0 ? packed & 15U : packed >> 4;
			const unsigned magnitude = nibble & 7U;
			const int delta = MtaDelta[rate][magnitude];
			pcm += (nibble & 8U) == 0 ? delta : -delta;
			const int decoded = ShiftRight14(pcm * 0x3fff) - 1;
			output[output_offset + sample] = static_cast<std::int16_t>(decoded);
			rate = NextRate(rate, magnitude);
		}
		return true;
	}

	bool DecodeStereoBlock(std::uint8_t const* source, std::size_t source_size,
		std::array<std::int16_t, MtaFramesPerBlock * 2>& output)
	{
		output.fill(0);
		return DecodeChannel(source, source_size, 16, 0, output) &&
			DecodeChannel(source, source_size, 144, MtaFramesPerBlock, output);
	}

	void AppendInterleaved(
		std::array<std::int16_t, MtaFramesPerBlock * 2> const& decoded,
		std::vector<std::uint8_t>& pcm)
	{
		for (std::size_t frame = 0; frame < MtaFramesPerBlock; ++frame)
		{
			const std::uint16_t left = static_cast<std::uint16_t>(decoded[frame]);
			const std::uint16_t right = static_cast<std::uint16_t>(
				decoded[MtaFramesPerBlock + frame]);
			pcm.push_back(static_cast<std::uint8_t>(left));
			pcm.push_back(static_cast<std::uint8_t>(left >> 8));
			pcm.push_back(static_cast<std::uint8_t>(right));
			pcm.push_back(static_cast<std::uint8_t>(right >> 8));
		}
	}

	bool ParseHeader(std::uint8_t const* header,
		std::array<gs::MtaTrack, 3>& tracks, std::uint32_t& packet_size,
		std::uint32_t& packet_count, std::uint32_t& frame_count)
	{
		if (std::memcmp(header, "MTAF", 4) != 0 ||
			std::memcmp(header + MtaHeadOffset, "HEAD", 4) != 0 ||
			std::memcmp(header + MtaDataHeaderOffset, "DATA", 4) != 0 ||
			ReadLe32(header + MtaHeadOffset + 4) != 176 ||
			ReadLe32(header + MtaHeadOffset + 12) != 6)
		{
			return false;
		}
		frame_count = ReadLe32(header + MtaHeadOffset + 28);
		packet_size = ReadLe32(header + MtaHeadOffset + 32);
		packet_count = ReadLe32(header + MtaHeadOffset + 40);
		if (packet_size != tracks.size() * MtaStereoBlockSize ||
			packet_count > (std::numeric_limits<std::uint32_t>::max)() /
				MtaFramesPerBlock ||
			frame_count != packet_count * MtaFramesPerBlock ||
			static_cast<std::uint64_t>(ReadLe32(
				header + MtaDataHeaderOffset + 4)) !=
			static_cast<std::uint64_t>(packet_size) * packet_count)
		{
			return false;
		}
		for (std::size_t track = 0; track < tracks.size(); ++track)
		{
			const std::size_t channel = MtaChannelOffset + track * 2 * MtaChannelSize;
			if (std::memcmp(header + channel, "TRKP", 4) != 0 ||
				ReadLe32(header + channel + 4) != 104 ||
				static_cast<std::int32_t>(ReadLe32(header + channel + 8)) != 0)
			{
				return false;
			}
			std::copy_n(reinterpret_cast<std::int8_t const*>(
				header + channel + MtaAutomationOffset),
				tracks[track].automation.size(), tracks[track].automation.begin());
			tracks[track].pcm.reserve(
				static_cast<std::size_t>(frame_count) * 4);
		}
		return true;
	}
}

bool gs::DecodeMta(void const* data, std::size_t size,
	std::array<MtaTrack, 3>& tracks)
{
	if (data == nullptr || size < StreamTagSize + MtaHeaderSize) return false;
	std::array<MtaTrack, 3> decoded_tracks;
	std::uint8_t const* bytes = static_cast<std::uint8_t const*>(data);
	std::uint32_t mta_packet_size = 0;
	std::uint32_t expected_packets = 0;
	std::uint32_t expected_frames = 0;
	std::uint32_t decoded_packets = 0;
	bool have_header = false;
	bool have_end = false;

	for (std::size_t offset = 0; offset + StreamTagSize <= size;)
	{
		const std::uint32_t type = ReadLe32(bytes + offset);
		const std::uint32_t packet_size = ReadLe32(bytes + offset + 4);
		const std::uint32_t option = ReadLe32(bytes + offset + 12);
		if (packet_size < StreamTagSize || packet_size > size - offset) return false;
		std::uint8_t const* body = bytes + offset + StreamTagSize;
		const std::size_t body_size = packet_size - StreamTagSize;

		if (type == StreamTypeEnd)
		{
			have_end = true;
			break;
		}
		if (type == StreamTypeMta && !have_header)
		{
			if (body_size != MtaHeaderSize ||
				!ParseHeader(body, decoded_tracks, mta_packet_size,
					expected_packets, expected_frames))
			{
				return false;
			}
			have_header = true;
		}
		else if (type == StreamTypeMta && option != 0)
		{
			if (!have_header || decoded_packets > expected_packets ||
				option > expected_packets - decoded_packets ||
				body_size != static_cast<std::size_t>(mta_packet_size) * option)
			{
				return false;
			}
			std::uint8_t const* cursor = body;
			for (std::uint32_t packet = 0; packet < option; ++packet)
			{
				for (std::size_t track = 0; track < decoded_tracks.size(); ++track)
				{
					if ((ReadLe32(cursor) & 0xffU) != track) return false;
					std::array<std::int16_t, MtaFramesPerBlock * 2> block;
					if (!DecodeStereoBlock(cursor, MtaStereoBlockSize, block)) return false;
					AppendInterleaved(block, decoded_tracks[track].pcm);
					cursor += MtaStereoBlockSize;
				}
				++decoded_packets;
			}
		}
		offset += packet_size;
	}

	if (!have_header || !have_end || decoded_packets != expected_packets) return false;
	for (MtaTrack const& track : decoded_tracks)
	{
		if (track.pcm.size() != static_cast<std::size_t>(expected_frames) * 4)
		{
			return false;
		}
	}
	tracks = std::move(decoded_tracks);
	return true;
}
