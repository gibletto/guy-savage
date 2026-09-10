#ifndef GUY_SAVAGE_NATIVE_GS_TRANSFER_H
#define GUY_SAVAGE_NATIVE_GS_TRANSFER_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct GS_NATIVE_GS_TRANSFER {
	unsigned short source_base_64;
	unsigned short source_width_64;
	unsigned char source_format;
	unsigned short destination_base_64;
	unsigned short destination_width_64;
	unsigned char destination_format;
	unsigned short source_x;
	unsigned short source_y;
	unsigned short destination_x;
	unsigned short destination_y;
	unsigned short width;
	unsigned short height;
	unsigned char position_direction;
	unsigned char transfer_direction;
} GS_NATIVE_GS_TRANSFER;

int GS_NativeDecodeGsTransfer( unsigned long long bitbltbuf,
	unsigned long long trxpos, unsigned long long trxreg,
	unsigned long long trxdir, GS_NATIVE_GS_TRANSFER *destination );
unsigned int GS_NativeGsTransferExpectedQwords(
	GS_NATIVE_GS_TRANSFER const *transfer );

#ifdef __cplusplus
}
#endif

#endif
