#ifndef GUY_SAVAGE_NATIVE_SOUND_VOICE_H
#define GUY_SAVAGE_NATIVE_SOUND_VOICE_H

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include "native_sound_tables.h"

namespace gs_sound
{

inline int CombinePan(int first, int second)
{

	if (first > 0) --first;
	if (second > 0) --second;
	if (first < 64)
	{
		if (second < 64) return 2048 - SoundPanCombine[second * 64 + 63 - first];
		return 1792 - SoundPanCombine[first * 64 - 64 + second];
	}
	if (second < 64) return SoundPanCombine[second * 64 - 64 + first];
	return 256 + SoundPanCombine[(127 - first) * 64 - 64 + second];
}

inline int PanLevel(int angle, int side)
{

	int index = angle & 255;
	if (index < 64) index += 64;
	else if (index < 192) index = 191 - index;
	else index -= 192;
	return SoundPan[side == 0 ? index : 127 - index];
}

inline unsigned PitchRegister(int pitch, int center, int fine)
{

	const int units = pitch - center * 128 + fine;
	int octave = units / 1536;
	int within = units % 1536;
	if (within < 0) { within += 1536; --octave; }
	unsigned value = (static_cast<unsigned>(SoundPitchNote[within / 128]) *
		SoundPitchFine[within % 128]) >> 16;
	const int shift = 2 - octave;
	if (shift > 0 && shift < 32) value = (value + (1U << (shift - 1))) >> shift;
	else if (shift >= 32) value = 0;
	return (std::min)(value, 0x3fffU);
}

inline int MixLevel(int volume, int expression, int velocity, int sequence_volume)
{

	const int level = (((volume + 1) * (expression + 1) * (velocity + 1)) >> 14) - 1;
	return (std::max)(0, (level * (sequence_volume + 1)) >> 7);
}

inline int PanPower(int channel, int instrument)
{
	const int pan = std::abs(channel - 64) > std::abs(instrument - 64) ? channel : instrument;
	return SoundPan[pan < 64 ? pan : 127 - pan];
}

inline int CommandAttenuation(unsigned wire)
{

	const int magnitude = static_cast<int>((wire & 127U) * 2);
	return magnitude < 128 ? magnitude : (std::min)(256 - magnitude, 127);
}

inline float MixVolume(int level, int pan_power, float gain, int curve)
{

	level = (level * static_cast<int>(gain * 128.0F)) >> 7;
	level = (level * 127) >> 7;
	level = std::clamp((level * pan_power) >> 14, 0, 127);
	const int amount = std::clamp(curve * 2, 0, 255);

	return (amount * level + (128 - amount) * SoundVolume[level] / 128) / 16384.0F;
}

struct Channel
{
	int bank = 0;
	int program = 0;
	int volume = 127;
	int expression = 127;
	int pan = 64;
	int bend = 8192;
	int bend_range = 2;
	int reverb = 0;
	int nrpn_high = 127;
	int nrpn_low = 127;
	int rpn_high = 127;
	int rpn_low = 127;
	std::uint32_t adsr_mask = 0xffffffffU;
	std::uint32_t adsr_bits = 0;

	void Program(int value, int offset)
	{

		program = value + offset + ((bank & 127) << 7);
		adsr_mask = 0xffffffffU;
		adsr_bits = 0;
	}

	void Control(int controller, int value)
	{
		switch (controller)
		{
		case 0: bank = (bank & 127) | (value << 7); break;
		case 32: bank = (bank & 0x3f8) | value; break;
		case 7: volume = value; break;
		case 11: expression = value; break;
		case 10: pan = value; break;
		case 91: reverb = value; break;
		case 99: nrpn_high = value; rpn_high = rpn_low = 127; break;
		case 98: nrpn_low = value; rpn_high = rpn_low = 127; break;
		case 101: rpn_high = value; nrpn_high = nrpn_low = 127; break;
		case 100: rpn_low = value; nrpn_high = nrpn_low = 127; break;
		case 6:
		{
			if (nrpn_high == 127 && nrpn_low == 127)
			{
				if (rpn_high == 0 && rpn_low == 0) bend_range = value;
				break;
			}

			std::uint32_t mask, bits;
			switch ((nrpn_high << 7) | nrpn_low)
			{
			case 0: mask = 0xdfff80ffU; bits = (127U - value) << 8; break;
			case 1: mask = 0xdfff7fffU; bits = static_cast<unsigned>(value) << 15; break;
			case 2: mask = 0xdfffff0fU; bits = (15U - value) << 4; break;
			case 3: mask = 0xdffffff0U; bits = static_cast<unsigned>(value); break;
			case 4: mask = 0xc03fffffU; bits = (127U - value) << 22; break;
			case 5: mask = 0x1fffffffU; bits = static_cast<unsigned>(value) << 30; break;
			case 6: mask = 0xdfe0ffffU; bits = (31U - value) << 16; break;
			case 7: mask = 0xdfdfffffU; bits = static_cast<unsigned>(value) << 21; break;
			default: return;
			}
			adsr_mask &= mask;
			adsr_bits = (adsr_bits & mask) | bits;
			break;
		}
		}
	}

	int Pitch(int note) const
	{

		return std::clamp(note * 128 + (bend - 8192) * bend_range / 64, 0, 16383);
	}

	std::uint32_t Adsr(std::uint32_t sample) const
	{
		return (sample & adsr_mask) | adsr_bits;
	}
};

class Envelope
{
public:
	explicit Envelope(std::uint32_t registers) : adsr(registers) {}
	void Release() { phase = 3; counter = 0; }
	void Release(int initial) { level = initial; Release(); }
	int Level() const { return level; }
	bool Done() const { return phase == 4; }
	int Tick()
	{
		if (Done()) return 0;
		unsigned shift;
		int step;
		bool exponential;
		bool decreasing;
		switch (phase)
		{
		case 0:
			shift = (adsr >> 10) & 31;
			step = 7 - ((adsr >> 8) & 3);
			exponential = (adsr & 0x8000U) != 0;
			decreasing = false;
			break;
		case 1:
			shift = (adsr >> 4) & 15;
			step = -8;
			exponential = decreasing = true;
			break;
		case 2:
			if (((adsr >> 22) & 127) == 127) return level;
			shift = (adsr >> 24) & 31;
			step = 7 - ((adsr >> 22) & 3);
			decreasing = (adsr & 0x40000000U) != 0;
			if (decreasing) step = -step - 1;
			exponential = (adsr & 0x80000000U) != 0;
			break;
		default:
			shift = (adsr >> 16) & 31;
			step = -8;
			exponential = (adsr & 0x200000U) != 0;
			decreasing = true;
			break;
		}
		unsigned increment = 32768U >> (shift > 11 ? shift - 11 : 0);
		step *= 1 << (shift < 11 ? 11 - shift : 0);
		if (exponential)
		{
			if (decreasing) step = (step * level) >> 15;
			else if (level > 0x6000) increment >>= 2;
		}
		counter += (std::max)(1U, increment);
		if (counter >= 32768)
		{
			counter = 0;
			level = std::clamp(level + step, 0, 32767);
		}
		if (phase == 0 && level == 32767) phase = 1;
		else if (phase == 1 && level <= static_cast<int>(((adsr & 15) + 1) * 2048)) phase = 2;
		else if (phase == 3 && level == 0) phase = 4;
		return level;
	}

private:
	std::uint32_t adsr;
	unsigned counter = 0;
	int phase = 0;
	int level = 0;
};

}
#endif
