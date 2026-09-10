#ifndef __MGS00_EFFECT_PALETTE_H__
#define __MGS00_EFFECT_PALETTE_H__

#include "../../system/libdg/libdg.h"

void MGS00_ResetEffectPalettes( void ) ;

#define MGS00_EFFECT_DRAW_WIDTH		512
#define MGS00_EFFECT_DRAW_HEIGHT		448
#define MGS00_EFFECT_PASS32_COUNT	( MGS00_EFFECT_DRAW_WIDTH / 16 )
#define MGS00_EFFECT_PASS8_COUNT	( MGS00_EFFECT_DRAW_WIDTH / 64 )
#define MGS00_EFFECT_VU_SPRITE_COUNT	( 64 * 32 / ( 8 * 2 ) )
#define MGS00_EFFECT_PACKET_SIZE		0x29f0

typedef struct _MGS00_EFFECT_VIFCODE {
	u_int vifcode[ 4 ] ;
} MGS00_EFFECT_VIFCODE ;

typedef struct _MGS00_EFFECT_VU_SPRITE {
	u_long64 uv0 ;
	u_long64 xyz0 ;
	u_long64 uv1 ;
	u_long64 xyz1 ;
} MGS00_EFFECT_VU_SPRITE ;

typedef struct _MGS00_EFFECT_VU1_SETUP_PACKET {
	DG_DMATAG dmatag0 ;
	struct {
		MGS00_EFFECT_VIFCODE vifcode0 ;
		struct {
			u_int param[ 4 ] ;
			DG_GIFTAG giftag0 ;
			struct {
				DG_GSREG frame ;
				DG_GSREG tex0 ;
				DG_GSREG prim ;
			} data0 ;
			DG_GIFTAG giftag1 ;
		} pack0 ;
		MGS00_EFFECT_VIFCODE vifcode1 ;
		struct {
			MGS00_EFFECT_VU_SPRITE sprt[
				MGS00_EFFECT_VU_SPRITE_COUNT ] ;
		} pack1 ;
		MGS00_EFFECT_VIFCODE vifcode2 ;
		struct {
			DG_GIFTAG giftag2 ;
			struct {
				DG_GSREG scissor ;
				DG_GSREG offset ;
				DG_GSREG texflush ;
				DG_GSREG clamp ;
				DG_GSREG tex1 ;
				DG_GSREG alpha ;
				DG_GSREG rgba ;
			} data2 ;
		} pack2 ;
	} initData ;
	DG_DMATAG dmatag1 ;
} MGS00_EFFECT_VU1_SETUP_PACKET ;

typedef struct _MGS00_EFFECT_GS_SPRITE {
	DG_GSREG uv0 ;
	DG_GSREG xyz0 ;
	DG_GSREG uv1 ;
	DG_GSREG xyz1 ;
} MGS00_EFFECT_GS_SPRITE ;

typedef struct _MGS00_EFFECT_PASS32 {
	DG_GIFTAG giftag ;
	struct {
		DG_GSREG texflush ;
		DG_GSREG frame ;
		DG_GSREG scissor ;
		DG_GSREG offset ;
		DG_GSREG clamp ;
		DG_GSREG tex0 ;
		DG_GSREG alpha ;
		DG_GSREG prim ;
		DG_GSREG rgbq ;
		MGS00_EFFECT_GS_SPRITE sprt[ MGS00_EFFECT_PASS32_COUNT ] ;
	} data ;
} MGS00_EFFECT_PASS32 ;

typedef struct _MGS00_EFFECT_PASS1 {
	DG_GIFTAG giftag ;
	struct {
		DG_GSREG frame ;
		DG_GSREG scissor ;
		DG_GSREG offset ;
		DG_GSREG texflush ;
		DG_GSREG clamp ;
		DG_GSREG tex0 ;
		DG_GSREG alpha ;
		DG_GSREG prim ;
		DG_GSREG rgbq ;
		MGS00_EFFECT_GS_SPRITE sprt[ MGS00_EFFECT_PASS32_COUNT ] ;
	} data ;
} MGS00_EFFECT_PASS1 ;

typedef struct _MGS00_EFFECT_PASS8 {
	DG_GIFTAG giftag ;
	struct {
		DG_GSREG texflush ;
		DG_GSREG frame ;
		DG_GSREG scissor ;
		DG_GSREG offset ;
		DG_GSREG clamp ;
		DG_GSREG tex0 ;
		DG_GSREG alpha ;
		DG_GSREG prim ;
		DG_GSREG rgbq ;
		MGS00_EFFECT_GS_SPRITE sprt[ MGS00_EFFECT_PASS8_COUNT ] ;
	} data ;
} MGS00_EFFECT_PASS8 ;

typedef struct _MGS00_EFFECT_INIT_PACKET {
	DG_GIFTAG giftag ;
	struct {
		DG_GSREG texflush ;
		DG_GSREG clamp ;
		DG_GSREG texa ;
		DG_GSREG tex1 ;
		DG_GSREG test ;
	} data ;
} MGS00_EFFECT_INIT_PACKET ;

typedef struct _MGS00_EFFECT_RESET_PACKET {
	DG_GIFTAG giftag ;
	struct {
		DG_GSREG scissor ;
		DG_GSREG offset ;
		DG_GSREG test ;
		DG_GSREG tex1 ;
		DG_GSREG texflush ;
	} data ;
} MGS00_EFFECT_RESET_PACKET ;

typedef struct _MGS00_EFFECT_ALL_PACKET {
	DG_DMATAG dmatagWait ;
	DG_LOADIMAGE loadGreenClut ;
	DG_LOADIMAGE loadEffectClut ;
	DG_DMATAG dmatagInit ;
	MGS00_EFFECT_INIT_PACKET initPacket ;
	DG_DMATAG dmatag0 ;
	MGS00_EFFECT_PASS32 gifPacket0 ;
	DG_DMATAG dmatag1 ;
	MGS00_EFFECT_PASS1 gifPacket1 ;
	DG_DMATAG dmatag2 ;
	MGS00_EFFECT_PASS8 gifPacket2 ;
	DG_DMATAG dmatag3 ;
	MGS00_EFFECT_PASS8 gifPacket3 ;
	MGS00_EFFECT_VU1_SETUP_PACKET vu1Setup ;
	DG_DMATAG dmatagReset ;
	MGS00_EFFECT_RESET_PACKET resetPacket ;
	DG_DMATAG dmatagEnd ;
} MGS00_EFFECT_ALL_PACKET ;

typedef struct _MGS00_EFFECT_PALETTE_MANAGER {
	DG_DMAPACK *dmapack ;
	u_int reserved04 ;
	u_int reserved08 ;
	struct _MGS00_EFFECT_PALETTE_MANAGER *self ;
	MGS00_EFFECT_ALL_PACKET *allocAddr ;
} MGS00_EFFECT_PALETTE_MANAGER ;

typedef struct _MGS00_EFFECT_PALETTE_WORK {
	ACT_NODE actor ;
	MGS00_EFFECT_PALETTE_MANAGER *manager ;
	u_int reserved44[ 3 ] ;
} MGS00_EFFECT_PALETTE_WORK ;

typedef char mgs00_effect_vifcode_size_check[
	sizeof( MGS00_EFFECT_VIFCODE ) == 0x10 ? 1 : -1 ] ;
typedef char mgs00_effect_vu1_packet_size_check[
	sizeof( MGS00_EFFECT_VU1_SETUP_PACKET ) == 0x1130 ? 1 : -1 ] ;
typedef char mgs00_effect_packet_size_check[
	sizeof( MGS00_EFFECT_ALL_PACKET ) == MGS00_EFFECT_PACKET_SIZE ? 1 : -1 ] ;
typedef char mgs00_effect_packet_offset_check[
	offsetof( MGS00_EFFECT_ALL_PACKET, loadGreenClut ) == 0x10 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, loadEffectClut ) == 0x90 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, initPacket ) == 0x120 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, gifPacket0 ) == 0x190 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, gifPacket1 ) == 0xa40 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, gifPacket2 ) == 0x12f0 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, gifPacket3 ) == 0x15a0 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, vu1Setup ) == 0x1840 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, resetPacket ) == 0x2980 &&
	offsetof( MGS00_EFFECT_ALL_PACKET, dmatagEnd ) == 0x29e0 ? 1 : -1 ] ;
typedef char mgs00_effect_manager_size_check[
	sizeof( MGS00_EFFECT_PALETTE_MANAGER ) == 0x8 + 3 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_effect_work_size_check[
	sizeof( MGS00_EFFECT_PALETTE_WORK ) == 0x20 + 12 * sizeof( void * ) ? 1 : -1 ] ;
typedef char mgs00_effect_work_offset_check[
	offsetof( MGS00_EFFECT_PALETTE_WORK, manager ) == 0x18 + 10 * sizeof( void * ) ? 1 : -1 ] ;

u_long MGS00_NewMonochrome( void ) ;
u_long MGS00_NewEffectPalette( void ) ;

#endif
