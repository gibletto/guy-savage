#include "native_gs_transfer.h"

#include <cstdint>
#include <limits>

extern "C" int GS_NativeDecodeGsTransfer( unsigned long long bitbltbuf,
	unsigned long long trxpos, unsigned long long trxreg,
	unsigned long long trxdir, GS_NATIVE_GS_TRANSFER *destination )
{
	if( destination == nullptr ) return 0;
	GS_NATIVE_GS_TRANSFER result{};
	result.source_base_64 = static_cast<unsigned short>( bitbltbuf & 0x3fffu );
	result.source_width_64 = static_cast<unsigned short>(
		( bitbltbuf >> 16 ) & 0x3fu );
	result.source_format = static_cast<unsigned char>(
		( bitbltbuf >> 24 ) & 0x3fu );
	result.destination_base_64 = static_cast<unsigned short>(
		( bitbltbuf >> 32 ) & 0x3fffu );
	result.destination_width_64 = static_cast<unsigned short>(
		( bitbltbuf >> 48 ) & 0x3fu );
	result.destination_format = static_cast<unsigned char>(
		( bitbltbuf >> 56 ) & 0x3fu );
	result.source_x = static_cast<unsigned short>( trxpos & 0x7ffu );
	result.source_y = static_cast<unsigned short>( ( trxpos >> 16 ) & 0x7ffu );
	result.destination_x = static_cast<unsigned short>(
		( trxpos >> 32 ) & 0x7ffu );
	result.destination_y = static_cast<unsigned short>(
		( trxpos >> 48 ) & 0x7ffu );
	result.position_direction = static_cast<unsigned char>(
		( trxpos >> 59 ) & 3u );
	result.width = static_cast<unsigned short>( trxreg & 0xfffu );
	result.height = static_cast<unsigned short>( ( trxreg >> 32 ) & 0xfffu );
	result.transfer_direction = static_cast<unsigned char>( trxdir & 3u );
	if( result.width == 0 || result.height == 0 ||
		result.position_direction > 3u || result.transfer_direction > 2u ){
		return 0;
	}
	*destination = result;
	return 1;
}

extern "C" unsigned int GS_NativeGsTransferExpectedQwords(
	GS_NATIVE_GS_TRANSFER const *transfer )
{
	if( transfer == nullptr ) return 0;
	std::uint64_t const area = static_cast<std::uint64_t>( transfer->width ) *
		transfer->height;
	unsigned int divisor = 4;
	switch( transfer->destination_format ){
	case 2:
	case 10:
		divisor = 8;
		break;
	case 19:
	case 27:
		divisor = 16;
		break;
	case 20:
	case 36:
	case 44:
		divisor = 32;
		break;
	default:
		break;
	}
	std::uint64_t const qwords = area / divisor;
	return qwords <= std::numeric_limits<unsigned int>::max() ?
		static_cast<unsigned int>( qwords ) : 0;
}
