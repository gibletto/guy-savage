#include "pc_runtime.h"
#include "pc_audio.h"
#include "pc_mta.h"
#include "native_sound_voice.h"
#include "native_sound_tables.h"
#include "frame_clock.hpp"
extern "C" {
#include "../../src/system/libgv/jsifman.h"
}

#include <windows.h>
#include <xaudio2.h>
#include <xaudio2fx.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

extern "C" u_int ACT_FrameCount;

namespace
{
	constexpr std::uint8_t VagLoopEnd = 0x01;
	constexpr std::size_t VagPacketSize = 16;
	constexpr std::size_t VagSamplesPerPacket = 28;
	constexpr std::size_t SequenceCount = 2048;
	constexpr std::size_t MaximumSequenceNotes = 128;
	constexpr std::uint32_t OpenNoteEndTick =
		(std::numeric_limits<std::uint32_t>::max)();

#pragma pack(push, 1)
	struct Iwav
	{
		std::uint32_t adsr;
		std::uint32_t address;
		std::uint16_t frequency;
		std::uint16_t size;
		std::uint8_t padding[4];
	};

	struct Ipat
	{
		std::int16_t wave;
		std::int8_t volume;
		std::int8_t pan;
		std::int8_t center;
		std::int8_t fine;
		std::int8_t note_low;
		std::int8_t note_high;
		std::uint8_t padding[8];
	};
#pragma pack(pop)

	static_assert(sizeof(Iwav) == 16);
	static_assert(sizeof(Ipat) == 16);

	struct Chunk
	{
		std::uint8_t const* data = nullptr;
		std::size_t size = 0;
	};

	struct Sample
	{
		std::vector<std::int16_t> pcm;
		std::uint32_t frequency = 48000;
		std::uint32_t adsr = 0;
	};

	struct Note
	{
		std::uint16_t wave = 0;
		std::uint8_t note = 60;
		std::uint8_t center = 60;
		std::int8_t fine = 0;
		int pitch = 60 * 128;
		std::uint32_t adsr = 0;
		int reverb = 0;
		int channel_pan = 64;
		int instrument_pan = 64;
		int mix_level = -1;
		int mix_power = 16384;
		int mix_curve = 0;
		float volume = 1.0F;
		float pan = 0.0F;
	};

	struct ScheduledNote
	{
		Note note{};
		std::uint32_t tick = 0;
		std::uint32_t end_tick = OpenNoteEndTick;
		std::uint32_t delay_frames = 0;
		std::uint32_t duration_frames = 0;
	};

	struct ResolvedSequence
	{
		std::vector<ScheduledNote> notes;
		std::uint16_t sequence_id = 0;
		std::uint8_t group = 0;
		std::uint8_t priority = 0;
		std::uint8_t maximum_instances = 0;
		std::uint32_t duration_frames = 0;
	};

	struct TempoEvent
	{
		std::uint32_t tick = 0;
		std::uint32_t microseconds_per_quarter = 500000;
	};

	struct PendingNote
	{
		Note note{};
		std::uint32_t frames_remaining = 0;
		std::uint32_t duration_frames = 0;
		std::uint32_t instance = 0;
		std::uint16_t sequence_id = 0;
		std::uint8_t group = 0;
		std::uint32_t external_handle = 0;
		float base_volume = 0.0F;
		float spatial_pan = 0.0F;
	};

	struct ActiveVoice
	{
		IXAudio2SourceVoice* voice = nullptr;
		std::uint32_t instance = 0;
		std::uint16_t sequence_id = 0;
		std::uint8_t group = 0;
		std::uint32_t external_handle = 0;
		float base_volume = 0.0F;
		float base_pan = 0.0F;
		std::vector<std::int16_t> pcm;
		std::uint32_t adsr = 0;
		std::uint32_t frequency = 48000;
		float frequency_ratio = 1.0F;
		bool releasing = false;
		bool reverb = false;
		float dry_left = 0.0F;
		float dry_right = 0.0F;
		int mix_level = -1;
		int mix_power = 16384;
		int mix_curve = 0;
	};

	struct ActiveSequence
	{
		std::uint32_t instance = 0;
		std::uint16_t sequence_id = 0;
		std::uint16_t voice_group = 0;
		std::uint8_t group = 0;
		std::uint8_t priority = 0;
		std::uint32_t frames_remaining = 0;
		std::uint32_t external_handle = 0;
		unsigned status_slot = 0;
	};

	struct BgmTrack
	{
		WAVEFORMATEX format{};
		std::vector<std::uint8_t> pcm;
		std::array<std::int8_t, 64> automation{};
		IXAudio2SourceVoice* voice = nullptr;
		float volume = 0.0F;
		float target_volume = 0.0F;
		float volume_step = 0.0F;
		std::uint32_t fade_frames = 0;
	};

	IXAudio2* AudioEngine;
	IXAudio2MasteringVoice* MasterVoice;
	IXAudio2SubmixVoice* ReverbVoice;
	unsigned ReverbMode = 0;
	unsigned ReverbDepth = 0;
	float MasterVolume = 1.0F;
	HMODULE AudioLibrary;
	CO_MTA_USAGE_COOKIE AudioMtaCookie;
	std::vector<Sample> Samples;
	std::vector<ActiveVoice> ActiveVoices;
	std::vector<ActiveSequence> ActiveSequences;
	std::vector<PendingNote> PendingNotes;
	std::vector<std::uint8_t> TpatData;
	std::vector<Ipat> IpatTable;
	std::vector<std::uint32_t> TseqTable;
	std::vector<std::uint8_t> IseqData;
	std::array<BgmTrack, 3> BgmTracks;
	std::uint32_t LoadedSoundPackId;
	std::uint32_t NextSequenceInstance = 1;
	bool BgmTracksLoaded;
	bool BgmPlaying;
	bool BgmPaused;

	bool AudioTraceEnabled()
	{
#if defined(_MSC_VER)
		std::size_t required = 0;
		return getenv_s(&required, nullptr, 0, "GS_TRACE_AUDIO") == 0 &&
			required != 0;
#else
		return GS_Environment("GS_TRACE_AUDIO") != nullptr;
#endif
	}

	std::uint32_t ReadLe32(std::uint8_t const* data)
	{
		return static_cast<std::uint32_t>(data[0]) |
			static_cast<std::uint32_t>(data[1]) << 8 |
			static_cast<std::uint32_t>(data[2]) << 16 |
			static_cast<std::uint32_t>(data[3]) << 24;
	}

	std::uint16_t ReadLe16(std::uint8_t const* data)
	{
		return static_cast<std::uint16_t>(data[0] | data[1] << 8);
	}

	bool ReadFile(std::filesystem::path const& path,
		std::vector<std::uint8_t>& data)
	{
		std::error_code error;
		const std::uintmax_t size = std::filesystem::file_size(path, error);
		if (error || size == 0 || size >
			static_cast<std::uintmax_t>((std::numeric_limits<std::size_t>::max)()))
		{
			return false;
		}
		std::ifstream stream(path, std::ios::binary);
		if (!stream) return false;
		data.resize(static_cast<std::size_t>(size));
		stream.read(reinterpret_cast<char*>(data.data()),
			static_cast<std::streamsize>(data.size()));
		return stream.good() || stream.gcount() ==
			static_cast<std::streamsize>(data.size());
	}

	bool LoadWave(std::filesystem::path const& path, BgmTrack& track)
	{
		std::vector<std::uint8_t> file;
		if (!ReadFile(path, file) || file.size() < 12 ||
			std::memcmp(file.data(), "RIFF", 4) != 0 ||
			std::memcmp(file.data() + 8, "WAVE", 4) != 0)
		{
			return false;
		}

		WAVEFORMATEX format{};
		std::uint8_t const* samples = nullptr;
		std::size_t sample_size = 0;
		for (std::size_t offset = 12; offset + 8 <= file.size();)
		{
			const std::uint32_t chunk_size = ReadLe32(file.data() + offset + 4);
			offset += 8;
			if (chunk_size > file.size() - offset) return false;
			if (std::memcmp(file.data() + offset - 8, "fmt ", 4) == 0 &&
				chunk_size >= 16)
			{
				format.wFormatTag = ReadLe16(file.data() + offset);
				format.nChannels = ReadLe16(file.data() + offset + 2);
				format.nSamplesPerSec = ReadLe32(file.data() + offset + 4);
				format.nAvgBytesPerSec = ReadLe32(file.data() + offset + 8);
				format.nBlockAlign = ReadLe16(file.data() + offset + 12);
				format.wBitsPerSample = ReadLe16(file.data() + offset + 14);
			}
			else if (std::memcmp(file.data() + offset - 8, "data", 4) == 0)
			{
				samples = file.data() + offset;
				sample_size = chunk_size;
			}
			offset += (static_cast<std::size_t>(chunk_size) + 1) & ~1ULL;
		}
		if (format.wFormatTag != WAVE_FORMAT_PCM || format.nChannels != 2 ||
			format.wBitsPerSample != 16 || format.nSamplesPerSec != 48000 ||
			samples == nullptr || sample_size == 0 ||
			sample_size % format.nBlockAlign != 0)
		{
			return false;
		}
		track.format = format;
		track.pcm.assign(samples, samples + sample_size);
		return true;
	}

	bool LoadMta(std::filesystem::path const& path)
	{
		std::vector<std::uint8_t> file;
		std::array<gs::MtaTrack, 3> decoded;
		if (!ReadFile(path, file) || !gs::DecodeMta(file.data(), file.size(), decoded))
		{
			return false;
		}
		for (std::size_t index = 0; index < BgmTracks.size(); ++index)
		{
			BgmTrack& track = BgmTracks[index];
			track.format.wFormatTag = WAVE_FORMAT_PCM;
			track.format.nChannels = 2;
			track.format.nSamplesPerSec = 48000;
			track.format.wBitsPerSample = 16;
			track.format.nBlockAlign = 4;
			track.format.nAvgBytesPerSec = 48000 * 4;
			track.pcm = std::move(decoded[index].pcm);
			track.automation = decoded[index].automation;
		}
		return true;
	}

	int Base64Value(char value)
	{
		if (value >= 'A' && value <= 'Z') return value - 'A';
		if (value >= 'a' && value <= 'z') return value - 'a' + 26;
		if (value >= '0' && value <= '9') return value - '0' + 52;
		if (value == '+') return 62;
		if (value == '/') return 63;
		return -1;
	}

	std::vector<std::uint8_t> DecodeBase64(std::string const& source)
	{
		std::vector<std::uint8_t> result;
		unsigned int bits = 0;
		int bit_count = 0;
		for (char value : source)
		{
			if (value == '=') break;
			const int decoded = Base64Value(value);
			if (decoded < 0) continue;
			bits = bits << 6 | static_cast<unsigned int>(decoded);
			bit_count += 6;
			if (bit_count >= 8)
			{
				bit_count -= 8;
				result.push_back(static_cast<std::uint8_t>(bits >> bit_count));
				bits &= (1U << bit_count) - 1U;
			}
		}
		return result;
	}

	bool LoadAutomation(std::filesystem::path const& path)
	{
		std::vector<std::uint8_t> file;
		if (!ReadFile(path, file)) return false;
		const std::string xml(file.begin(), file.end());
		std::size_t position = 0;
		int channel = 0;
		int track = 0;
		while (track < static_cast<int>(BgmTracks.size()))
		{
			const std::size_t begin = xml.find("<tblAt>", position);
			if (begin == std::string::npos) return false;
			const std::size_t end = xml.find("</tblAt>", begin + 7);
			if (end == std::string::npos) return false;
			if ((channel & 1) == 0)
			{
				const std::vector<std::uint8_t> decoded = DecodeBase64(
					xml.substr(begin + 7, end - begin - 7));
				if (decoded.size() != BgmTracks[track].automation.size()) return false;
				for (std::size_t index = 0; index < decoded.size(); ++index)
				{
					BgmTracks[track].automation[index] =
						static_cast<std::int8_t>(decoded[index]);
				}
				++track;
			}
			position = end + 8;
			++channel;
		}
		return true;
	}

	void DestroyBgmVoices()
	{
		for (BgmTrack& track : BgmTracks)
		{
			if (track.voice != nullptr)
			{
				track.voice->DestroyVoice();
				track.voice = nullptr;
			}
		}
		BgmPlaying = false;
		BgmPaused = false;
	}

	void ResetBgmTracks()
	{
		DestroyBgmVoices();
		for (BgmTrack& track : BgmTracks) track = {};
		BgmTracksLoaded = false;
	}

	void SetBgmAccessTime(unsigned int access_time)
	{
		if (access_time >= 32) return;
		for (BgmTrack& track : BgmTracks)
		{
			const int volume = std::clamp(
				static_cast<int>(track.automation[access_time * 2]), 0, 127);
			const int automation_ticks = (std::max)(0,
				static_cast<int>(track.automation[access_time * 2 + 1]));
			/* Stem level runs through the driver's volume curve like the PS2;
			   plain volume/127 left the combat stem nearly as loud as the base. */
			track.target_volume = static_cast<float>(
				gs_sound::SoundVolume[volume]) / 16383.0F;
			/* The fade value is the crossfade length in frames; the /5 turned
			   a ~10-frame swell into a 2-frame pop. */
			track.fade_frames = static_cast<std::uint32_t>(automation_ticks);
			if (track.fade_frames == 0)
			{
				track.volume = track.target_volume;
				track.volume_step = 0.0F;
				if (track.voice != nullptr) track.voice->SetVolume(track.volume);
			}
			else
			{
				track.volume_step = (track.target_volume - track.volume) /
					static_cast<float>(track.fade_frames);
			}
		}
	}

	std::uint16_t ReadBe16(std::uint8_t const* data)
	{
		return static_cast<std::uint16_t>(data[0] << 8 | data[1]);
	}

	std::uint32_t ReadBe32(std::uint8_t const* data)
	{
		return static_cast<std::uint32_t>(data[0]) << 24 |
			static_cast<std::uint32_t>(data[1]) << 16 |
			static_cast<std::uint32_t>(data[2]) << 8 | data[3];
	}

	bool ReadVariable(std::uint8_t const*& cursor, std::uint8_t const* end,
		std::uint32_t& value)
	{
		value = 0;
		for (int count = 0; count < 4; ++count)
		{
			if (cursor == end) return false;
			const std::uint8_t byte = *cursor++;
			value = value << 7 | (byte & 0x7fU);
			if ((byte & 0x80U) == 0) return true;
		}
		return false;
	}

	bool FindChunk(std::uint8_t const* data, std::size_t size,
		char const name[5], Chunk& result)
	{
		if (size < 64 || std::memcmp(data, "IPSQ", 4) != 0) return false;
		const std::uint32_t ipsq_size = *reinterpret_cast<std::uint32_t const*>(data + 8);
		const std::size_t bpvg_offset = static_cast<std::size_t>(ipsq_size) + 8;
		if (bpvg_offset > size) return false;

		std::size_t offset = 8 + *reinterpret_cast<std::uint32_t const*>(data + 4);
		while (offset + 8 <= bpvg_offset)
		{
			const std::uint32_t chunk_size =
				*reinterpret_cast<std::uint32_t const*>(data + offset + 4);
			if (std::memcmp(data + offset, name, 4) == 0)
			{
				if (chunk_size > bpvg_offset - offset - 8) return false;
				result = {data + offset + 8, chunk_size};
				return true;
			}
			if (chunk_size > bpvg_offset - offset - 8) return false;
			if (std::memcmp(data + offset, "TERM", 4) == 0) break;
			offset += 8 + chunk_size;
		}
		return false;
	}

	bool FindWaveData(std::uint8_t const* data, std::size_t size, Chunk& result)
	{
		if (size < 16 || std::memcmp(data, "IPSQ", 4) != 0) return false;
		const std::uint32_t ipsq_size = *reinterpret_cast<std::uint32_t const*>(data + 8);
		const std::size_t offset = static_cast<std::size_t>(ipsq_size) + 8;
		if (offset + 8 > size || std::memcmp(data + offset, "BPVG", 4) != 0) return false;
		const std::uint32_t wave_size =
			*reinterpret_cast<std::uint32_t const*>(data + offset + 4);
		if (wave_size > size - offset - 8) return false;
		result = {data + offset + 8, wave_size};
		return true;
	}

	Sample DecodeSample(Iwav const& iwav, Chunk const& waves)
	{
		Sample result;
		result.frequency = iwav.frequency != 0 ? iwav.frequency : 48000;
		result.adsr = iwav.adsr;
		if (iwav.address >= waves.size) return result;

		std::uint8_t const* cursor = waves.data + iwav.address;
		const std::size_t maximum_packets = std::min<std::size_t>(
			static_cast<std::size_t>(iwav.size) + 8,
			(waves.size - iwav.address) / VagPacketSize);
		std::size_t first_packet = 0;
		while (first_packet < maximum_packets)
		{
			std::array<std::uint8_t, VagPacketSize> empty{};
			if (std::memcmp(cursor + first_packet * VagPacketSize,
				empty.data(), empty.size()) != 0) break;
			++first_packet;
		}

		double previous1 = 0.0;
		double previous2 = 0.0;
		static constexpr double coefficients[5][2] = {
			{0.0, 0.0},
			{60.0 / 64.0, 0.0},
			{115.0 / 64.0, -52.0 / 64.0},
			{98.0 / 64.0, -55.0 / 64.0},
			{122.0 / 64.0, -60.0 / 64.0},
		};

		result.pcm.reserve((maximum_packets - first_packet) * VagSamplesPerPacket);
		for (std::size_t packet = first_packet; packet < maximum_packets; ++packet)
		{
			std::uint8_t const* source = cursor + packet * VagPacketSize;
			if ((source[1] & VagLoopEnd) != 0) break;
			const unsigned predictor = source[0] >> 4;
			const unsigned shift = source[0] & 0x0f;
			if (predictor >= 5 || shift > 12) break;

			for (std::size_t index = 0; index < VagSamplesPerPacket; ++index)
			{
				const std::uint8_t packed = source[2 + index / 2];
				int nibble = (index & 1) == 0 ? packed & 0x0f : packed >> 4;
				if ((nibble & 8) != 0) nibble -= 16;
				double sample = static_cast<double>(nibble << 12) /
					static_cast<double>(1U << shift);
				sample += previous1 * coefficients[predictor][0] +
					previous2 * coefficients[predictor][1];
				previous2 = previous1;
				previous1 = sample;
				const long rounded = std::lround(sample);
				result.pcm.push_back(static_cast<std::int16_t>(std::clamp<long>(
					rounded, std::numeric_limits<std::int16_t>::min(),
					std::numeric_limits<std::int16_t>::max())));
			}
		}
		return result;
	}

	bool DecodeSoundPack(std::uint8_t const* bytes, std::size_t size,
		std::uint32_t pack_id)
	{
		Chunk iwav;
		Chunk ipat;
		Chunk tpat;
		Chunk tseq;
		Chunk iseq;
		Chunk waves;
		if (!FindChunk(bytes, size, "IWAV", iwav) ||
			!FindChunk(bytes, size, "IPAT", ipat) ||
			!FindChunk(bytes, size, "TPAT", tpat) ||
			!FindChunk(bytes, size, "TSEQ", tseq) ||
			!FindChunk(bytes, size, "ISEQ", iseq) ||
			!FindWaveData(bytes, size, waves) ||
			iwav.size % sizeof(Iwav) != 0 || ipat.size % sizeof(Ipat) != 0 ||
			tseq.size < SequenceCount * sizeof(std::uint32_t))
		{
			return false;
		}

		Iwav const* iwav_table = reinterpret_cast<Iwav const*>(iwav.data);
		Samples.reserve(iwav.size / sizeof(Iwav));
		for (std::size_t index = 0; index < iwav.size / sizeof(Iwav); ++index)
		{
			Samples.push_back(DecodeSample(iwav_table[index], waves));
		}
		TpatData.assign(tpat.data, tpat.data + tpat.size);
		IpatTable.assign(reinterpret_cast<Ipat const*>(ipat.data),
			reinterpret_cast<Ipat const*>(ipat.data + ipat.size));
		TseqTable.assign(reinterpret_cast<std::uint32_t const*>(tseq.data),
			reinterpret_cast<std::uint32_t const*>(tseq.data + SequenceCount * 4));
		IseqData.assign(iseq.data, iseq.data + iseq.size);
		LoadedSoundPackId = pack_id;
		return true;
	}

	bool ResolveProgramNote(int program, std::uint8_t note,
		std::uint8_t velocity, std::uint8_t sequence_volume,
		std::uint8_t channel_volume, std::uint8_t channel_pan, Note& result)
	{
		if (static_cast<std::size_t>(program) * 4 + 4 > TpatData.size()) return false;
		const std::uint32_t program_value =
			*reinterpret_cast<std::uint32_t const*>(TpatData.data() + program * 4);
		const std::size_t first = program_value & 0x1ffU;
		const std::size_t count = program_value >> 16 & 0x1ffU;
		for (std::size_t index = first;
			index < first + count && index < IpatTable.size(); ++index)
		{
			Ipat const& instrument = IpatTable[index];
			if (note < static_cast<std::uint8_t>(instrument.note_low) ||
				note > static_cast<std::uint8_t>(instrument.note_high) ||
				instrument.wave < 0 ||
				static_cast<std::size_t>(instrument.wave) >= Samples.size())
			{
				continue;
			}

			result.wave = static_cast<std::uint16_t>(instrument.wave);
			result.note = note;
			result.center = static_cast<std::uint8_t>(instrument.center);
			result.fine = instrument.fine;
			result.pitch = note * 128;
			result.adsr = Samples[result.wave].adsr;
			result.channel_pan = channel_pan;
			result.instrument_pan = static_cast<std::uint8_t>(instrument.pan) & 127;
			result.volume = static_cast<float>(sequence_volume) / 127.0F *
				static_cast<float>(std::max<int>(instrument.volume, 0)) / 127.0F *
				static_cast<float>(velocity) / 127.0F *
				static_cast<float>(channel_volume) / 127.0F;
			result.pan = static_cast<float>(gs_sound::CombinePan(
				result.channel_pan, result.instrument_pan));
			return true;
		}
		return false;
	}

	std::uint32_t ParseTrack(std::uint8_t const* cursor, std::uint8_t const* end,
		std::uint8_t sequence_volume, std::vector<ScheduledNote>& notes,
		std::vector<TempoEvent>& tempos, int program_offset = 0)
	{
		std::array<gs_sound::Channel, 16> channels{};
		std::array<int, 16 * 128> active_notes{};
		active_notes.fill(-1);
		std::uint8_t running_status = 0;
		std::uint32_t tick = 0;

		while (cursor < end && notes.size() < MaximumSequenceNotes)
		{
			std::uint32_t delta;
			if (!ReadVariable(cursor, end, delta)) return tick;
			tick += delta;
			if (cursor == end) return tick;

			std::uint8_t status = *cursor;
			if ((status & 0x80U) != 0)
			{
				++cursor;
				if (status < 0xf0U) running_status = status;
			}
			else
			{
				if (running_status == 0) return tick;
				status = running_status;
			}

			if (status == 0xffU)
			{
				if (cursor == end) return tick;
				const std::uint8_t type = *cursor++;
				std::uint32_t length;
				if (!ReadVariable(cursor, end, length) || length >
					static_cast<std::uint32_t>(end - cursor)) return tick;
				if (type == 0x51U && length == 3)
				{
					tempos.push_back({tick,
						static_cast<std::uint32_t>(cursor[0]) << 16 |
						static_cast<std::uint32_t>(cursor[1]) << 8 | cursor[2]});
				}
				cursor += length;
				if (type == 0x2fU) break;
				continue;
			}
			if (status == 0xf0U || status == 0xf7U)
			{
				std::uint32_t length;
				if (!ReadVariable(cursor, end, length) || length >
					static_cast<std::uint32_t>(end - cursor)) return tick;
				cursor += length;
				continue;
			}

			const std::uint8_t channel = status & 0x0fU;
			switch (status & 0xf0U)
			{
			case 0x80U:
				if (end - cursor < 2) return tick;
				{
					const std::uint8_t note = *cursor++;
					++cursor;
					const std::size_t key = channel * 128 + note;
					if (active_notes[key] >= 0)
					{
						notes[active_notes[key]].end_tick = tick;
						active_notes[key] = -1;
					}
				}
				break;
			case 0xa0U:
				if (end - cursor < 2) return tick;
				cursor += 2;
				break;
			case 0xe0U:
				if (end - cursor < 2) return tick;
				channels[channel].bend = cursor[0] | (cursor[1] << 7);
				cursor += 2;
				break;
			case 0x90U:
				if (end - cursor < 2) return tick;
				{
					const std::uint8_t note = *cursor++;
					const std::uint8_t velocity = *cursor++;
					const std::size_t key = channel * 128 + note;
					if (active_notes[key] >= 0)
					{
						notes[active_notes[key]].end_tick = tick;
						active_notes[key] = -1;
					}
					Note resolved;
					if (velocity != 0 && ResolveProgramNote(
						channels[channel].program, note, velocity, sequence_volume,
						static_cast<std::uint8_t>(channels[channel].volume),
						static_cast<std::uint8_t>(channels[channel].pan), resolved))
					{
						resolved.pitch = channels[channel].Pitch(note);
						resolved.adsr = channels[channel].Adsr(resolved.adsr);
						resolved.reverb = channels[channel].reverb;
						resolved.volume *= channels[channel].expression / 127.0F;
						resolved.mix_level = gs_sound::MixLevel(channels[channel].volume,
							channels[channel].expression, velocity, sequence_volume);
						resolved.mix_power = gs_sound::PanPower(resolved.channel_pan, resolved.instrument_pan);
						active_notes[key] = static_cast<int>(notes.size());
						notes.push_back({resolved, tick});
					}
				}
				break;
			case 0xb0U:
				if (end - cursor < 2) return tick;
				{
					const std::uint8_t controller = *cursor++;
					const std::uint8_t value = *cursor++;
					channels[channel].Control(controller, value);
				}
				break;
			case 0xc0U:
				if (cursor == end) return tick;
				channels[channel].Program(*cursor++, program_offset);
				break;
			case 0xd0U:
				if (cursor == end) return tick;
				++cursor;
				break;
			default:
				return tick;
			}
		}

		for (int active : active_notes)
		{
			if (active >= 0 && notes[active].end_tick == OpenNoteEndTick)
			{
				notes[active].end_tick = tick;
			}
		}
		return tick;
	}

	std::uint32_t TickToFrame(std::uint32_t tick, std::uint16_t division,
		std::vector<TempoEvent> const& tempos)
	{
		if (division == 0 || (division & 0x8000U) != 0) return 0;
		std::uint32_t previous_tick = 0;
		std::uint32_t tempo = 500000;
		double microseconds = 0.0;
		for (TempoEvent const& event : tempos)
		{
			if (event.tick > tick) break;
			if (event.tick > previous_tick)
			{
				microseconds += static_cast<double>(event.tick - previous_tick) *
					static_cast<double>(tempo) / division;
				previous_tick = event.tick;
			}
			if (event.microseconds_per_quarter != 0)
			{
				tempo = event.microseconds_per_quarter;
			}
		}
		microseconds += static_cast<double>(tick - previous_tick) *
			static_cast<double>(tempo) / division;
		return static_cast<std::uint32_t>(std::max<long long>(0,
			std::llround(microseconds *
				gs::timing::NtscFramesPerSecond / 1000000.0)));
	}

	ResolvedSequence ResolveSequence(std::uint32_t sound_id)
	{
		ResolvedSequence result;
		std::vector<TempoEvent> tempos;
		const std::size_t index = sound_id & 0x7ffU;
		result.sequence_id = static_cast<std::uint16_t>(index);
		if (index >= TseqTable.size()) return result;
		const std::uint32_t address = TseqTable[index] & 0x00ffffffU;
		if (address == 0x00ffffffU || address + 30 > IseqData.size()) return result;

		std::uint8_t const* sequence = IseqData.data() + address;
		result.group = sequence[0];
		result.priority = sequence[1];
		result.maximum_instances = sequence[6];
		const std::uint8_t sequence_volume = sequence[2];
		const int program_offset = static_cast<std::int16_t>(sequence[4] | (sequence[5] << 8));
		std::uint8_t const* cursor = sequence + 16;
		std::uint8_t const* end = IseqData.data() + IseqData.size();
		if (end - cursor < 14 || std::memcmp(cursor, "MThd", 4) != 0) return result;
		const std::uint32_t header_size = ReadBe32(cursor + 4);
		if (header_size < 6 || header_size > static_cast<std::uint32_t>(end - cursor - 8)) return result;
		const std::uint16_t track_count = ReadBe16(cursor + 10);
		const std::uint16_t division = ReadBe16(cursor + 12);
		cursor += 8 + header_size;

		std::uint32_t sequence_end_tick = 0;
		for (std::uint16_t track = 0;
			track < track_count && result.notes.size() < MaximumSequenceNotes; ++track)
		{
			if (end - cursor < 8 || std::memcmp(cursor, "MTrk", 4) != 0) break;
			const std::uint32_t track_size = ReadBe32(cursor + 4);
			cursor += 8;
			if (track_size > static_cast<std::uint32_t>(end - cursor)) break;
			sequence_end_tick = (std::max)(sequence_end_tick,
				ParseTrack(cursor, cursor + track_size, sequence_volume,
					result.notes, tempos, program_offset));
			cursor += track_size;
		}
		std::stable_sort(tempos.begin(), tempos.end(),
			[](TempoEvent const& left, TempoEvent const& right)
			{
				return left.tick < right.tick;
			});
		for (ScheduledNote& note : result.notes)
		{
			note.note.mix_curve = sequence[7];
			note.delay_frames = TickToFrame(note.tick, division, tempos);
			if (note.end_tick != OpenNoteEndTick)
			{
				const std::uint32_t end_frame =
					TickToFrame(note.end_tick, division, tempos);
				note.duration_frames = (std::max)(1U,
					end_frame > note.delay_frames ?
					end_frame - note.delay_frames : 1U);
			}
		}
		result.duration_frames = (std::max)(1U,
			TickToFrame(sequence_end_tick, division, tempos));
		return result;
	}

	void ApplyReverb()
	{
		if (ReverbVoice == nullptr) return;

		const XAUDIO2FX_REVERB_I3DL2_PARAMETERS room = XAUDIO2FX_I3DL2_PRESET_ROOM;
		XAUDIO2FX_REVERB_PARAMETERS parameters{};
		ReverbConvertI3DL2ToNative(&room, &parameters);
		ReverbVoice->SetEffectParameters(0, &parameters, sizeof(parameters));
		ReverbVoice->SetVolume(ReverbMode == 0 ? 0.0F :
			static_cast<float>(ReverbDepth << 8) / 32767.0F);
	}

	bool InitializeEngine()
	{
		if (AudioEngine != nullptr) return true;
		if (AudioMtaCookie == nullptr)
		{

			if (FAILED(CoIncrementMTAUsage(&AudioMtaCookie))) return false;
		}
		AudioLibrary = LoadLibraryW(L"xaudio2_9.dll");
		if (AudioLibrary == nullptr) return false;
		using CreateAudio = HRESULT (WINAPI *)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
		const auto create_audio = std::bit_cast<CreateAudio>(
			GetProcAddress(AudioLibrary, "XAudio2Create"));
		if (create_audio == nullptr ||
			FAILED(create_audio(&AudioEngine, 0, XAUDIO2_DEFAULT_PROCESSOR)))
		{
			FreeLibrary(AudioLibrary);
			AudioLibrary = nullptr;
			return false;
		}
		if (FAILED(AudioEngine->CreateMasteringVoice(&MasterVoice, 2, 48000)))
		{
			AudioEngine->Release();
			AudioEngine = nullptr;
			FreeLibrary(AudioLibrary);
			AudioLibrary = nullptr;
			return false;
		}
		MasterVoice->SetVolume(MasterVolume);
		const auto create_reverb = std::bit_cast<decltype(&CreateAudioReverb)>(
			GetProcAddress(AudioLibrary, "CreateAudioReverb"));
		IUnknown* effect = nullptr;
		if (create_reverb != nullptr && SUCCEEDED(create_reverb(&effect)))
		{
			XAUDIO2_EFFECT_DESCRIPTOR descriptor{effect, TRUE, 2};
			XAUDIO2_EFFECT_CHAIN chain{1, &descriptor};
			if (FAILED(AudioEngine->CreateSubmixVoice(&ReverbVoice, 2, 48000,
				0, 0, nullptr, &chain))) ReverbVoice = nullptr;
			effect->Release();
			ApplyReverb();
		}
		if (ReverbVoice == nullptr) DBG_Printf("PC SD: reverb initialization unavailable\n");
		if (AudioTraceEnabled()) std::fprintf(stderr,
			"[audio-device] stereo=1 rate=48000 reverb=%d mode=%u depth=%u\n",
			ReverbVoice != nullptr, ReverbMode, ReverbDepth);
		return true;
	}

	void ReleaseVoice(ActiveVoice& active)
	{
		if (active.releasing) return;
		active.releasing = true;
		XAUDIO2_VOICE_STATE state{};
		active.voice->GetState(&state);
		const std::size_t first = static_cast<std::size_t>((std::min)(
			state.SamplesPlayed, static_cast<UINT64>(active.pcm.size())));
		std::vector<std::int16_t> tail;
		gs_sound::Envelope envelope(active.adsr);
		envelope.Release(32767);
		const double step = 48000.0 / (active.frequency * active.frequency_ratio);
		std::uint64_t clock = 0;
		for (std::size_t index = first; index < active.pcm.size(); ++index)
		{
			const auto target = static_cast<std::uint64_t>((index - first + 1) * step);
			while (clock < target && !envelope.Done()) { envelope.Tick(); ++clock; }
			if (envelope.Done()) break;
			tail.push_back(static_cast<std::int16_t>(
				static_cast<int>(active.pcm[index]) * envelope.Level() / 32768));
		}
		active.voice->Stop(0);
		active.voice->FlushSourceBuffers();

		float volume = 0.0F;
		active.voice->GetVolume(&volume);
		active.voice->DestroyVoice();
		active.voice = nullptr;
		active.pcm = std::move(tail);
		if (active.pcm.empty()) return;
		WAVEFORMATEX format{WAVE_FORMAT_PCM, 1, active.frequency,
			active.frequency * 2, 2, 16, 0};
		XAUDIO2_SEND_DESCRIPTOR destinations[2] = {{0, MasterVoice}, {0, ReverbVoice}};
		XAUDIO2_VOICE_SENDS sends{ReverbVoice == nullptr ? 1U : 2U, destinations};
		if (FAILED(AudioEngine->CreateSourceVoice(&active.voice, &format, 0, 4.0F,
			nullptr, &sends))) return;
		active.voice->SetFrequencyRatio(active.frequency_ratio);
		active.voice->SetVolume(volume);
		const float dry[2] = {active.dry_left, active.dry_right};
		active.voice->SetOutputMatrix(MasterVoice, 1, 2, dry);
		if (ReverbVoice != nullptr)
		{
			const float wet[2] = {active.reverb ? dry[0] : 0.0F, active.reverb ? dry[1] : 0.0F};
			active.voice->SetOutputMatrix(ReverbVoice, 1, 2, wet);
		}
		XAUDIO2_BUFFER buffer{};
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		buffer.AudioBytes = static_cast<UINT32>(active.pcm.size() * 2);
		buffer.pAudioData = reinterpret_cast<BYTE const*>(active.pcm.data());
		if (FAILED(active.voice->SubmitSourceBuffer(&buffer)) || FAILED(active.voice->Start()))
		{
			active.voice->DestroyVoice();
			active.voice = nullptr;
		}
	}

	void CancelSequenceInstance(std::uint32_t instance)
	{
		PendingNotes.erase(std::remove_if(PendingNotes.begin(), PendingNotes.end(),
			[instance](PendingNote const& pending)
			{
				return pending.instance == instance;
			}), PendingNotes.end());

		for (auto voice = ActiveVoices.begin(); voice != ActiveVoices.end();)
		{
			if (voice->instance != instance)
			{
				++voice;
				continue;
			}
			ReleaseVoice(*voice);
			if (voice->voice == nullptr) voice = ActiveVoices.erase(voice);
			else ++voice;
		}
	}

	bool SequenceMatches(ActiveSequence const& active,
		ResolvedSequence const& sequence, std::uint16_t voice_group)
	{
		if (sequence.group == 0)
		{
			return active.group == 0 &&
				active.sequence_id == sequence.sequence_id;
		}
		return active.group == sequence.group &&
			active.voice_group == voice_group;
	}

	int FindFreeSequenceSlot()
	{
		bool occupied[JSIFMAN_SEQUENCE_COUNT]{};
		for (ActiveSequence const& sequence : ActiveSequences)
		{
			occupied[sequence.status_slot] = true;
		}
		for (int slot = 0; slot < JSIFMAN_SEQUENCE_COUNT; ++slot)
		{
			if (!occupied[slot]) return slot;
		}
		return -1;
	}

	int AdmitSequence(ResolvedSequence const& sequence,
		std::uint16_t voice_group)
	{
		const std::size_t maximum = sequence.maximum_instances == 0 ?
			1U : sequence.maximum_instances;
		std::size_t count = 0;
		auto victim = ActiveSequences.end();
		for (auto active = ActiveSequences.begin();
			active != ActiveSequences.end(); ++active)
		{
			if (!SequenceMatches(*active, sequence, voice_group)) continue;
			++count;
			if (victim == ActiveSequences.end() ||
				(sequence.group != 0 && active->priority < victim->priority))
			{
				victim = active;
			}
		}
		if (count < maximum) return FindFreeSequenceSlot();
		if (victim == ActiveSequences.end() ||
			sequence.priority < victim->priority)
		{
			return -1;
		}
		const std::uint32_t instance = victim->instance;
		const int slot = static_cast<int>(victim->status_slot);
		ActiveSequences.erase(victim);
		CancelSequenceInstance(instance);
		return slot;
	}

	void SetVoicePan(IXAudio2SourceVoice* voice, float sample_pan,
		float spatial_pan, bool reverb = false)
	{
		const int angle = static_cast<int>(sample_pan + spatial_pan * 4.0F);
		const float matrix[2] = {gs_sound::PanLevel(angle, 0) / 16384.0F,
			gs_sound::PanLevel(angle, 1) / 16384.0F};
		voice->SetOutputMatrix(MasterVoice, 1, 2, matrix);
		if (ReverbVoice != nullptr)
		{
			const float wet[2] = {reverb ? matrix[0] : 0.0F, reverb ? matrix[1] : 0.0F};
			voice->SetOutputMatrix(ReverbVoice, 1, 2, wet);
		}
	}

	std::vector<std::int16_t> EnvelopePcm(Sample const& sample,
		std::uint32_t adsr, float ratio, std::uint32_t duration_frames)
	{
		std::vector<std::int16_t> pcm;
		pcm.reserve(sample.pcm.size());
		gs_sound::Envelope envelope(adsr);
		const double clock_per_sample = 48000.0 / (sample.frequency * ratio);
		const std::uint64_t key_off = duration_frames == 0 ? UINT64_MAX :
			static_cast<std::uint64_t>(duration_frames) * 800;
		std::uint64_t clock = 0;
		for (std::size_t index = 0; index < sample.pcm.size(); ++index)
		{
			const auto target = static_cast<std::uint64_t>((index + 1) * clock_per_sample);
			while (clock < target && !envelope.Done())
			{
				if (clock == key_off) envelope.Release();
				envelope.Tick();
				++clock;
			}
			if (envelope.Done()) break;
			pcm.push_back(static_cast<std::int16_t>(
				static_cast<int>(sample.pcm[index]) * envelope.Level() / 32768));
		}
		return pcm;
	}

	void StartNote(Note const& note, std::uint32_t duration_frames,
		std::uint16_t sequence_id, std::uint8_t group, std::uint32_t instance,
		std::uint32_t external_handle = 0, float base_volume = -1.0F,
		float spatial_pan = 0.0F)
	{
		if (note.wave >= Samples.size() || Samples[note.wave].pcm.empty()) return;
		Sample const& sample = Samples[note.wave];
		WAVEFORMATEX format{};
		format.wFormatTag = WAVE_FORMAT_PCM;
		format.nChannels = 1;
		format.nSamplesPerSec = sample.frequency;
		format.wBitsPerSample = 16;
		format.nBlockAlign = sizeof(std::int16_t);
		format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

		IXAudio2SourceVoice* voice = nullptr;
		XAUDIO2_SEND_DESCRIPTOR destinations[2] = {{0, MasterVoice}, {0, ReverbVoice}};
		XAUDIO2_VOICE_SENDS sends{ReverbVoice == nullptr ? 1U : 2U, destinations};
		if (FAILED(AudioEngine->CreateSourceVoice(&voice, &format, 0, 4.0F,
			nullptr, &sends))) return;
		const float frequency_ratio = (std::max)(XAUDIO2_MIN_FREQ_RATIO,
			gs_sound::PitchRegister(note.pitch, note.center, note.fine) / 4096.0F);
		voice->SetFrequencyRatio(frequency_ratio);
		voice->SetVolume(std::clamp(note.volume, 0.0F, 1.5F));
		SetVoicePan(voice, note.pan, spatial_pan, note.reverb != 0);
		if (note.reverb != 0 && ReverbDepth != static_cast<unsigned>(note.reverb))
		{
			ReverbDepth = note.reverb;
			ApplyReverb();
			if (AudioTraceEnabled()) std::fprintf(stderr,
				"[audio-reverb] frame=%u mode=%u depth=%u\n", ACT_FrameCount, ReverbMode, ReverbDepth);
		}
		ActiveVoice active{};
		active.pcm = EnvelopePcm(sample, note.adsr, frequency_ratio, duration_frames);
		if (active.pcm.empty()) { voice->DestroyVoice(); return; }

		XAUDIO2_BUFFER buffer{};
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		buffer.AudioBytes = static_cast<UINT32>(active.pcm.size() * sizeof(std::int16_t));
		buffer.pAudioData = reinterpret_cast<BYTE const*>(active.pcm.data());
		if (FAILED(voice->SubmitSourceBuffer(&buffer)) || FAILED(voice->Start()))
		{
			voice->DestroyVoice();
			return;
		}
		active.voice = voice;
		active.instance = instance;
		active.sequence_id = sequence_id;
		active.group = group;
		active.external_handle = external_handle;
		active.base_volume = base_volume < 0.0F ? note.volume : base_volume;
		active.base_pan = note.pan;
		active.adsr = note.adsr;
		active.frequency = sample.frequency;
		active.frequency_ratio = frequency_ratio;
		active.reverb = note.reverb != 0;
		active.mix_level = note.mix_level;
		active.mix_power = note.mix_power;
		active.mix_curve = note.mix_curve;
		active.dry_left = gs_sound::PanLevel(static_cast<int>(note.pan + spatial_pan * 4.0F), 0) / 16384.0F;
		active.dry_right = gs_sound::PanLevel(static_cast<int>(note.pan + spatial_pan * 4.0F), 1) / 16384.0F;
		ActiveVoices.push_back(std::move(active));
	}

	void QueueSequence(ResolvedSequence const& sequence, float caller_gain,
		std::uint32_t external_handle = 0, float spatial_pan = 0.0F,
		std::uint16_t voice_group = 0, unsigned curve = 0)
	{

		const int slot = AdmitSequence(sequence, voice_group);
		if (slot < 0) return;
		std::uint32_t instance = NextSequenceInstance++;
		if (NextSequenceInstance == 0) NextSequenceInstance = 1;
		ActiveSequences.push_back({instance, sequence.sequence_id, voice_group,
			sequence.group, sequence.priority, sequence.duration_frames,
			external_handle, static_cast<unsigned>(slot)});
		for (ScheduledNote const& scheduled : sequence.notes)
		{
			Note note = scheduled.note;
			const float base_volume = note.volume;
			note.volume = note.mix_level < 0 ? note.volume * caller_gain :
				gs_sound::MixVolume(note.mix_level, note.mix_power, caller_gain,
					note.mix_curve + static_cast<int>(curve & 127U));
			if (scheduled.delay_frames == 0)
			{
				StartNote(note, scheduled.duration_frames,
					sequence.sequence_id, sequence.group, instance, external_handle,
					base_volume, spatial_pan);
			}
			else
			{
				PendingNotes.push_back({note, scheduled.delay_frames,
					scheduled.duration_frames, instance, sequence.sequence_id,
					sequence.group,
					external_handle, base_volume, spatial_pan});
			}
		}
		GS_PC_AudioPublishStatus();
	}

	float VoiceGainFromPackedAttenuation(std::uint32_t attenuation)
	{
		return (127 - gs_sound::CommandAttenuation(attenuation)) / 128.0F;
	}

	float VoiceGainFrom3DAttenuation(std::uint32_t attenuation)
	{
		return VoiceGainFromPackedAttenuation(attenuation);
	}

	float VoicePanFrom3DAzimuth(std::uint32_t pan, std::uint32_t attenuation = 0)
	{
		return static_cast<float>((pan + ((attenuation & 64U) != 0 ? 32U : 0U)) & 0x3fU);
	}

	void UpdateExternalVoice(std::uint32_t handle, float gain,
		float spatial_pan, unsigned curve = 0)
	{
		for (PendingNote& pending : PendingNotes)
		{
			if (pending.external_handle != handle) continue;
			pending.note.volume = pending.note.mix_level < 0 ? pending.base_volume * gain :
				gs_sound::MixVolume(pending.note.mix_level, pending.note.mix_power, gain,
					pending.note.mix_curve + static_cast<int>(curve & 127U));
			pending.spatial_pan = spatial_pan;
		}
		for (ActiveVoice& voice : ActiveVoices)
		{
			if (voice.external_handle != handle) continue;
			const float volume = voice.mix_level < 0 ? voice.base_volume * gain :
				gs_sound::MixVolume(voice.mix_level, voice.mix_power, gain,
					voice.mix_curve + static_cast<int>(curve & 127U));
			voice.voice->SetVolume(std::clamp(volume, 0.0F, 1.5F));
			SetVoicePan(voice.voice, voice.base_pan, spatial_pan, voice.reverb);
			voice.dry_left = gs_sound::PanLevel(static_cast<int>(voice.base_pan + spatial_pan * 4.0F), 0) / 16384.0F;
			voice.dry_right = gs_sound::PanLevel(static_cast<int>(voice.base_pan + spatial_pan * 4.0F), 1) / 16384.0F;
		}
	}

	void StopExternalVoice(std::uint32_t handle)
	{
		ActiveSequences.erase(std::remove_if(ActiveSequences.begin(),
			ActiveSequences.end(), [handle](ActiveSequence const& sequence)
			{
				return sequence.external_handle == handle;
			}), ActiveSequences.end());
		PendingNotes.erase(std::remove_if(PendingNotes.begin(), PendingNotes.end(),
			[handle](PendingNote const& pending)
			{
				return pending.external_handle == handle;
			}), PendingNotes.end());
		for (auto voice = ActiveVoices.begin(); voice != ActiveVoices.end();)
		{
			if (voice->external_handle != handle)
			{
				++voice;
				continue;
			}
			ReleaseVoice(*voice);
			if (voice->voice == nullptr) voice = ActiveVoices.erase(voice);
			else ++voice;
		}
		GS_PC_AudioPublishStatus();
	}

	void AdvancePendingNotes()
	{
		for (auto pending = PendingNotes.begin(); pending != PendingNotes.end();)
		{
			if (pending->frames_remaining != 0) --pending->frames_remaining;
			if (pending->frames_remaining == 0)
			{
				StartNote(pending->note, pending->duration_frames,
					pending->sequence_id, pending->group, pending->instance,
					pending->external_handle, pending->base_volume,
					pending->spatial_pan);
				pending = PendingNotes.erase(pending);
			}
			else
			{
				++pending;
			}
		}
	}

	void AdvanceSequences()
	{
		for (auto sequence = ActiveSequences.begin();
			sequence != ActiveSequences.end();)
		{
			if (sequence->frames_remaining != 0) --sequence->frames_remaining;
			if (sequence->frames_remaining == 0)
			{
				sequence = ActiveSequences.erase(sequence);
			}
			else
			{
				++sequence;
			}
		}
		GS_PC_AudioPublishStatus();
	}
}

extern "C" void GS_PC_AudioPublishStatus(void)
{
	for (JSIFMAN_SEQUENCE_STATUS& record : JSIFMAN_SoundStatus.sequence)
	{
		record.state |= JSIFMAN_SEQUENCE_INACTIVE;
		record.handle = 0;
	}
	for (ActiveSequence const& sequence : ActiveSequences)
	{
		JSIFMAN_SEQUENCE_STATUS& record = JSIFMAN_SoundStatus.sequence[sequence.status_slot];
		record.state = (record.state & 0xfe000000U) | (sequence.sequence_id & 0xfffU) |
			(static_cast<unsigned>(sequence.voice_group & 0xfffU) << 13);
		record.handle = sequence.external_handle;
	}
}

extern "C" int GS_PC_AudioLoadSoundPack(void const* data, u_int size, u_int pack_id)
{
	GS_PC_AudioShutdown();
	if (data == nullptr || size < 64) return -1;
	std::uint8_t const* bytes = static_cast<std::uint8_t const*>(data);
	if (!DecodeSoundPack(bytes, size, pack_id) ||
		!InitializeEngine())
	{
		GS_PC_AudioShutdown();
		return -1;
	}
	DBG_Printf("PC SD: loaded IPSQ pack %04X (%u samples, %u sequences)\n",
		pack_id, static_cast<unsigned int>(Samples.size()),
		static_cast<unsigned int>(SequenceCount));
	return 0;
}

extern "C" int GS_PC_AudioActivateSoundPack(u_int pack_id)
{

	return pack_id == LoadedSoundPackId && !Samples.empty();
}

extern "C" int GS_PC_AudioLoadBgmTracks(wchar_t const* data_root)
{
	ResetBgmTracks();
	if (data_root == nullptr || !InitializeEngine()) return -1;

	const std::filesystem::path root(data_root);
	const std::filesystem::path vox = root / L"VOX.DAT";
	if (LoadMta(vox))
	{
		BgmTracksLoaded = true;
		SetBgmAccessTime(0);
		DBG_Printf("PC SD: decoded MTA BGM stems from %ls\n", vox.c_str());
		return 0;
	}
	const std::array<std::filesystem::path, 3> candidates = {
		root / L"pc" / L"audio" / L"mgs00",
		root.parent_path() / L"build" / L"vox-dat" / L"source" / L"mgs00",
		root / L"mgs00",
	};
	for (std::filesystem::path const& directory : candidates)
	{
		bool loaded = LoadAutomation(directory / L"mgs00.mta.xml");
		for (std::size_t index = 0; loaded && index < BgmTracks.size(); ++index)
		{
			const std::filesystem::path wave = directory /
				(L"mgs00." + std::to_wstring(index) + L".wav");
			loaded = LoadWave(wave, BgmTracks[index]);
		}
		if (loaded)
		{
			BgmTracksLoaded = true;
			SetBgmAccessTime(0);
			DBG_Printf("PC SD: loaded MTA BGM stems from %ls\n",
				directory.c_str());
			return 0;
		}
		for (BgmTrack& track : BgmTracks)
		{
			track.pcm.clear();
			track.automation.fill(0);
		}
	}
	DBG_Printf("PC SD: VOX.DAT and packaged MTA BGM stems unavailable\n");
	return -1;
}

extern "C" void GS_PC_AudioSetMasterVolume(float volume)
{
	MasterVolume = std::clamp(volume, 0.0F, 1.0F);
	if (MasterVoice != nullptr) MasterVoice->SetVolume(MasterVolume);
}

extern "C" void GS_PC_AudioSetReverb(u_int mode, u_int depth)
{
	ReverbMode = mode & 15U;
	ReverbDepth = depth & 127U;
	ApplyReverb();
}

extern "C" void GS_PC_AudioPlaySound(u_int sound_id)
{
	GS_PC_AudioPlaySoundWithVolume(sound_id, 0);
}

extern "C" void GS_PC_AudioPlaySoundWithVolume(u_int sound_id, u_int attenuation)
{
	GS_PC_AudioPlaySoundTracked(sound_id, attenuation, 0);
}

extern "C" void GS_PC_AudioPlaySoundTracked(u_int sound_id, u_int attenuation,
	u_int handle)
{
	if (AudioEngine == nullptr) return;
	const ResolvedSequence sequence = ResolveSequence(sound_id);
	QueueSequence(sequence, VoiceGainFromPackedAttenuation(attenuation), handle,
		VoicePanFrom3DAzimuth(0, attenuation));
	DBG_Printf("PC SD: play %08X (%u notes)\n", sound_id,
		static_cast<unsigned int>(sequence.notes.size()));
}

extern "C" void GS_PC_AudioPlaySound3D(u_int sound_id, u_int handle,
	u_int pan, u_int attenuation)
{
	GS_PC_AudioPlaySound3DGrouped(sound_id, handle, pan, attenuation, 0, 0);
}

extern "C" void GS_PC_AudioPlaySound3DGrouped(u_int sound_id, u_int handle,
	u_int pan, u_int attenuation, u_int voice_group, u_int curve)
{
	if (AudioEngine == nullptr) return;
	const ResolvedSequence sequence = ResolveSequence(sound_id);
	if (AudioTraceEnabled())
	{
		std::fprintf(stderr,
			"[audio-host] frame=%u play3d id=%08X handle=%08X group=%u max=%u "
			"notes=%u active=%u pending=%u\n",
			ACT_FrameCount, sound_id, handle,
			static_cast<unsigned int>(sequence.group),
			static_cast<unsigned int>(sequence.maximum_instances),
			static_cast<unsigned int>(sequence.notes.size()),
			static_cast<unsigned int>(ActiveSequences.size()),
			static_cast<unsigned int>(PendingNotes.size()));
	}
	QueueSequence(sequence, VoiceGainFrom3DAttenuation(attenuation), handle,
		VoicePanFrom3DAzimuth(pan, attenuation),
		static_cast<std::uint16_t>(voice_group & 0xfffU), curve);
	DBG_Printf("PC SD: play3d %08X handle=%08X pan=%u attenuation=%u (%u notes)\n",
		sound_id, handle, pan & 0x3fU, (std::min)(attenuation, 64U),
		static_cast<unsigned int>(sequence.notes.size()));
}

extern "C" void GS_PC_AudioUpdateSound3D(u_int handle, u_int pan,
	u_int attenuation)
{
	GS_PC_AudioUpdateSound3DComplete(handle, pan, attenuation, 0);
}

extern "C" void GS_PC_AudioUpdateSound3DComplete(u_int handle, u_int pan,
	u_int attenuation, u_int curve)
{
	UpdateExternalVoice(handle, VoiceGainFrom3DAttenuation(attenuation),
		VoicePanFrom3DAzimuth(pan, attenuation), curve);
}

extern "C" void GS_PC_AudioStopSound(u_int handle)
{
	StopExternalVoice(handle);
}

extern "C" int GS_PC_AudioPlayBgm(u_int vox_id)
{
	if (!BgmTracksLoaded || !InitializeEngine()) return 0;
	DestroyBgmVoices();
	for (BgmTrack& track : BgmTracks)
	{
		if (FAILED(AudioEngine->CreateSourceVoice(&track.voice, &track.format)))
		{
			DestroyBgmVoices();
			return 0;
		}
		XAUDIO2_BUFFER buffer{};
		buffer.AudioBytes = static_cast<UINT32>(track.pcm.size());
		buffer.pAudioData = track.pcm.data();
		buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
		if (FAILED(track.voice->SubmitSourceBuffer(&buffer)))
		{
			DestroyBgmVoices();
			return 0;
		}
		track.voice->SetVolume(track.volume);
	}
	for (BgmTrack& track : BgmTracks)
	{
		if (FAILED(track.voice->Start()))
		{
			DestroyBgmVoices();
			return 0;
		}
	}
	BgmPlaying = true;
	BgmPaused = false;
	SetBgmAccessTime(0);
	DBG_Printf("PC SD: play MTA BGM %08X (3 stereo stems)\n", vox_id);
	return 1;
}

extern "C" void GS_PC_AudioPauseBgm(void)
{
	if (!BgmPlaying || BgmPaused) return;
	for (BgmTrack& track : BgmTracks)
	{
		if (track.voice != nullptr) track.voice->Stop(0);
	}
	BgmPaused = true;
}

extern "C" void GS_PC_AudioResumeBgm(void)
{
	if (!BgmPlaying || !BgmPaused) return;
	for (BgmTrack& track : BgmTracks)
	{
		if (track.voice != nullptr) track.voice->Start(0);
	}
	BgmPaused = false;
}

extern "C" void GS_PC_AudioStopBgm(void)
{
	DestroyBgmVoices();
}

extern "C" void GS_PC_AudioSetBgmAccessTime(u_long value)
{
	SetBgmAccessTime(static_cast<unsigned int>(value & 0x7f));
}

extern "C" int GS_PC_AudioBgmStatus(void)
{
	if (!BgmPlaying) return 0;
	if (BgmPaused) return 1;
	for (BgmTrack const& track : BgmTracks)
	{
		if (track.voice == nullptr) return 0;
		XAUDIO2_VOICE_STATE state{};
		track.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		if (state.BuffersQueued == 0) return 2;
	}
	return 1;
}

extern "C" void GS_PC_AudioStopAll(void)
{
	DestroyBgmVoices();
	PendingNotes.clear();
	ActiveSequences.clear();
	for (ActiveVoice& voice : ActiveVoices)
	{
		voice.voice->Stop(0);
		voice.voice->DestroyVoice();
	}
	ActiveVoices.clear();
	NextSequenceInstance = 1;
	GS_PC_AudioPublishStatus();
}

extern "C" void GS_PC_AudioUpdate(void)
{
	for (BgmTrack& track : BgmTracks)
	{
		if (track.fade_frames == 0) continue;
		track.volume += track.volume_step;
		--track.fade_frames;
		if (track.fade_frames == 0) track.volume = track.target_volume;
		if (track.voice != nullptr) track.voice->SetVolume(track.volume);
	}
	AdvanceSequences();
	AdvancePendingNotes();
	for (auto voice = ActiveVoices.begin(); voice != ActiveVoices.end();)
	{
		XAUDIO2_VOICE_STATE state{};
		voice->voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		if (state.BuffersQueued == 0)
		{
			voice->voice->DestroyVoice();
			voice = ActiveVoices.erase(voice);
		}
		else
		{
			++voice;
		}
	}
}

extern "C" void GS_PC_AudioShutdown(void)
{
	ResetBgmTracks();
	for (ActiveVoice& voice : ActiveVoices)
	{
		voice.voice->DestroyVoice();
	}
	ActiveVoices.clear();
	PendingNotes.clear();
	ActiveSequences.clear();
	if (ReverbVoice != nullptr)
	{
		ReverbVoice->DestroyVoice();
		ReverbVoice = nullptr;
	}
	if (MasterVoice != nullptr)
	{
		MasterVoice->DestroyVoice();
		MasterVoice = nullptr;
	}
	if (AudioEngine != nullptr)
	{
		AudioEngine->Release();
		AudioEngine = nullptr;
	}
	if (AudioLibrary != nullptr)
	{
		FreeLibrary(AudioLibrary);
		AudioLibrary = nullptr;
	}
	if (AudioMtaCookie != nullptr)
	{
		CoDecrementMTAUsage(AudioMtaCookie);
		AudioMtaCookie = nullptr;
	}
	Samples.clear();
	TpatData.clear();
	IpatTable.clear();
	TseqTable.clear();
	IseqData.clear();
	LoadedSoundPackId = 0;
	NextSequenceInstance = 1;
	GS_PC_AudioPublishStatus();
}
