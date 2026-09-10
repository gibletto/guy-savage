#ifndef GUY_SAVAGE_MGS3_DMAPACK_ABI_H
#define GUY_SAVAGE_MGS3_DMAPACK_ABI_H

#include <stddef.h>
#include <stdint.h>

enum GS_MGS3_DMAPACK_OPCODE {
	GS_MGS3_DMAPACK_POINT = 0,
	GS_MGS3_DMAPACK_LINE = 1,
	GS_MGS3_DMAPACK_TRIANGLE = 2,
	GS_MGS3_DMAPACK_QUAD = 3,
	GS_MGS3_DMAPACK_BOX = 4,
	GS_MGS3_DMAPACK_SPRT = 5,
	GS_MGS3_DMAPACK_RSPRT = 6,
	GS_MGS3_DMAPACK_LINESTRIP = 7,
	GS_MGS3_DMAPACK_TRIANGLESTRIP = 8,
	GS_MGS3_DMAPACK_TRIANGLEFAN = 9,
	GS_MGS3_DMAPACK_VIEWPORT = 10,
	GS_MGS3_DMAPACK_VIEWMAPPING = 11,
	GS_MGS3_DMAPACK_COORDINATESCALE = 12,
	GS_MGS3_DMAPACK_LOADTEXTURE = 13,
	GS_MGS3_DMAPACK_LOADIMAGE = 14,
	GS_MGS3_DMAPACK_RENDERBUFFER = 15,
	GS_MGS3_DMAPACK_DRAWZ = 16,
	GS_MGS3_DMAPACK_TEXTURE = 17,
	GS_MGS3_DMAPACK_ALPHA = 18,
	GS_MGS3_DMAPACK_ORIGINMATRIX = 19,
	GS_MGS3_DMAPACK_BASECOLOR = 20,
	GS_MGS3_DMAPACK_FRAMETEXTURE = 21,
	GS_MGS3_DMAPACK_TEST = 22,
	GS_MGS3_DMAPACK_OFFSET = 23,
	GS_MGS3_DMAPACK_FILTER = 24,
	GS_MGS3_DMAPACK_ANTIALIAS = 25,
	GS_MGS3_DMAPACK_JUMP = 26,
	GS_MGS3_DMAPACK_CALL = 27,
	GS_MGS3_DMAPACK_RETURN = 28,
	GS_MGS3_DMAPACK_END = 29,
	GS_MGS3_DMAPACK_OPCODE_COUNT = 30
};

#pragma pack(push, 1)

typedef struct GS_MGS3_DMAPACK_TAG {
	uint8_t opcode;
	uint8_t reserved01[3];
} GS_MGS3_DMAPACK_TAG;

typedef struct GS_MGS3_DMAPACK_POINT_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t rgba;
	int16_t x;
	int16_t y;
} GS_MGS3_DMAPACK_POINT_RECORD;

typedef struct GS_MGS3_DMAPACK_COLOR_XY {
	uint32_t rgba;
	int16_t x;
	int16_t y;
} GS_MGS3_DMAPACK_COLOR_XY;

typedef struct GS_MGS3_DMAPACK_LINE_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	GS_MGS3_DMAPACK_COLOR_XY vertex[2];
} GS_MGS3_DMAPACK_LINE_RECORD;

typedef struct GS_MGS3_DMAPACK_TRIANGLE_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	GS_MGS3_DMAPACK_COLOR_XY vertex[3];
} GS_MGS3_DMAPACK_TRIANGLE_RECORD;

typedef struct GS_MGS3_DMAPACK_QUAD_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	GS_MGS3_DMAPACK_COLOR_XY vertex[4];
} GS_MGS3_DMAPACK_QUAD_RECORD;

typedef struct GS_MGS3_DMAPACK_BOX_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t rgba;
	int16_t x0;
	int16_t y0;
	int16_t x1;
	int16_t y1;
} GS_MGS3_DMAPACK_BOX_RECORD;

typedef struct GS_MGS3_DMAPACK_SPRT_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t rgba;
	int16_t u0;
	int16_t v0;
	int16_t x0;
	int16_t y0;
	int16_t u1;
	int16_t v1;
	int16_t x1;
	int16_t y1;
} GS_MGS3_DMAPACK_SPRT_RECORD;

typedef struct GS_MGS3_DMAPACK_RSPRT_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t rgba;
	int16_t u0;
	int16_t v0;
	int16_t u1;
	int16_t v1;
	int16_t x0;
	int16_t y0;
	int16_t x1;
	int16_t y1;
	int16_t x2;
	int16_t y2;
	int16_t x3;
	int16_t y3;
} GS_MGS3_DMAPACK_RSPRT_RECORD;

typedef struct GS_MGS3_DMAPACK_STRIP_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t vertexCount;
} GS_MGS3_DMAPACK_STRIP_RECORD;

typedef struct GS_MGS3_DMAPACK_VERTEX_RECORD {
	uint32_t reserved00;
	uint32_t rgba;
	int16_t u;
	int16_t v;
	int16_t x;
	int16_t y;
} GS_MGS3_DMAPACK_VERTEX_RECORD;

typedef struct GS_MGS3_DMAPACK_VIEWPORT_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint16_t x;
	uint16_t y;
	uint16_t width;
	uint16_t height;
} GS_MGS3_DMAPACK_VIEWPORT_RECORD;

typedef struct GS_MGS3_DMAPACK_VIEWMAPPING_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	float x0;
	float y0;
	float x1;
	float y1;
} GS_MGS3_DMAPACK_VIEWMAPPING_RECORD;

typedef struct GS_MGS3_DMAPACK_COORDINATESCALE_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	float vertexScale;
	float textureScale;
} GS_MGS3_DMAPACK_COORDINATESCALE_RECORD;

typedef struct GS_MGS3_DMAPACK_LOADTEXTURE_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t textureId;
} GS_MGS3_DMAPACK_LOADTEXTURE_RECORD;

typedef struct GS_MGS3_DMAPACK_LOADIMAGE_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t width;
	uint32_t height;
	uint16_t vramAddress64;
	uint16_t vramWidth64;
	uint16_t format;
	uint8_t reserved12[2];
	uint32_t imageAddress;
} GS_MGS3_DMAPACK_LOADIMAGE_RECORD;

typedef struct GS_MGS3_DMAPACK_WORD_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t value;
} GS_MGS3_DMAPACK_WORD_RECORD;

typedef struct GS_MGS3_DMAPACK_FLOAT_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	float value;
} GS_MGS3_DMAPACK_FLOAT_RECORD;

typedef struct GS_MGS3_DMAPACK_TEXTURE_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t textureAddress;
} GS_MGS3_DMAPACK_TEXTURE_RECORD;

typedef struct GS_MGS3_DMAPACK_ALPHA_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t alphaLow;
	uint32_t alphaHigh;
} GS_MGS3_DMAPACK_ALPHA_RECORD;

typedef struct GS_MGS3_DMAPACK_ORIGINMATRIX_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint16_t x;
	uint16_t y;
	uint16_t rotation;
	uint16_t scale;
} GS_MGS3_DMAPACK_ORIGINMATRIX_RECORD;

typedef struct GS_MGS3_DMAPACK_OFFSET_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	int16_t x;
	int16_t y;
} GS_MGS3_DMAPACK_OFFSET_RECORD;

typedef struct GS_MGS3_DMAPACK_ANTIALIAS_RECORD {
	uint8_t opcode;
	uint8_t enabled;
	uint8_t reserved02[2];
} GS_MGS3_DMAPACK_ANTIALIAS_RECORD;

typedef struct GS_MGS3_DMAPACK_ADDRESS_RECORD {
	GS_MGS3_DMAPACK_TAG header;
	uint32_t targetAddress;
} GS_MGS3_DMAPACK_ADDRESS_RECORD;

#pragma pack(pop)

#if defined(__cplusplus)
static_assert(sizeof(float) == 4);
static_assert(sizeof(GS_MGS3_DMAPACK_TAG) == 0x04);
static_assert(sizeof(GS_MGS3_DMAPACK_POINT_RECORD) == 0x0c);
static_assert(sizeof(GS_MGS3_DMAPACK_LINE_RECORD) == 0x14);
static_assert(sizeof(GS_MGS3_DMAPACK_TRIANGLE_RECORD) == 0x1c);
static_assert(sizeof(GS_MGS3_DMAPACK_QUAD_RECORD) == 0x24);
static_assert(sizeof(GS_MGS3_DMAPACK_BOX_RECORD) == 0x10);
static_assert(sizeof(GS_MGS3_DMAPACK_SPRT_RECORD) == 0x18);
static_assert(sizeof(GS_MGS3_DMAPACK_RSPRT_RECORD) == 0x20);
static_assert(sizeof(GS_MGS3_DMAPACK_STRIP_RECORD) == 0x08);
static_assert(sizeof(GS_MGS3_DMAPACK_VERTEX_RECORD) == 0x10);
static_assert(sizeof(GS_MGS3_DMAPACK_VIEWPORT_RECORD) == 0x0c);
static_assert(sizeof(GS_MGS3_DMAPACK_VIEWMAPPING_RECORD) == 0x14);
static_assert(sizeof(GS_MGS3_DMAPACK_COORDINATESCALE_RECORD) == 0x0c);
static_assert(sizeof(GS_MGS3_DMAPACK_LOADTEXTURE_RECORD) == 0x08);
static_assert(sizeof(GS_MGS3_DMAPACK_LOADIMAGE_RECORD) == 0x18);
static_assert(sizeof(GS_MGS3_DMAPACK_WORD_RECORD) == 0x08);
static_assert(sizeof(GS_MGS3_DMAPACK_FLOAT_RECORD) == 0x08);
static_assert(sizeof(GS_MGS3_DMAPACK_TEXTURE_RECORD) == 0x08);
static_assert(sizeof(GS_MGS3_DMAPACK_ALPHA_RECORD) == 0x0c);
static_assert(sizeof(GS_MGS3_DMAPACK_ORIGINMATRIX_RECORD) == 0x0c);
static_assert(sizeof(GS_MGS3_DMAPACK_OFFSET_RECORD) == 0x08);
static_assert(sizeof(GS_MGS3_DMAPACK_ANTIALIAS_RECORD) == 0x04);
static_assert(sizeof(GS_MGS3_DMAPACK_ADDRESS_RECORD) == 0x08);

#include <array>
#include <limits>
#include <span>

namespace gs::mgs3_dmapack {

enum class ParseError {
	none,
	truncatedTag,
	unknownOpcode,
	truncatedRecord,
	recordSizeOverflow,
	controlFlowInFlattenedPacket,
	missingEnd
};

enum class PacketForm {
	sourceCommandList,
	flattenedAutoPacket
};

struct RecordMeasure {
	ParseError error = ParseError::none;
	GS_MGS3_DMAPACK_OPCODE opcode = GS_MGS3_DMAPACK_POINT;
	std::size_t size = 0;
	std::uint32_t vertexCount = 0;

	constexpr explicit operator bool() const noexcept
	{
		return error == ParseError::none;
	}
};

struct PacketValidation {
	ParseError error = ParseError::none;
	std::size_t bytesConsumed = 0;
	std::size_t recordCount = 0;

	constexpr explicit operator bool() const noexcept
	{
		return error == ParseError::none;
	}
};

inline constexpr std::array<std::size_t, GS_MGS3_DMAPACK_OPCODE_COUNT>
	fixedRecordSizes = {
		0x0c, 0x14, 0x1c, 0x24, 0x10, 0x18, 0x20, 0, 0, 0,
		0x0c, 0x14, 0x0c, 0x08, 0x18, 0x08, 0x08, 0x08, 0x0c, 0x0c,
		0x08, 0x08, 0x08, 0x08, 0x08, 0x04, 0x08, 0x08, 0x04, 0x04
	};

inline std::uint32_t ReadU32LittleEndian(std::span<const std::uint8_t> bytes,
	std::size_t offset) noexcept
{
	return static_cast<std::uint32_t>(bytes[offset]) |
		(static_cast<std::uint32_t>(bytes[offset + 1]) << 8) |
		(static_cast<std::uint32_t>(bytes[offset + 2]) << 16) |
		(static_cast<std::uint32_t>(bytes[offset + 3]) << 24);
}

inline RecordMeasure MeasureRecord(std::span<const std::uint8_t> bytes) noexcept
{
	RecordMeasure result;
	if (bytes.size() < sizeof(GS_MGS3_DMAPACK_TAG)) {
		result.error = ParseError::truncatedTag;
		return result;
	}

	const std::uint8_t opcodeValue = bytes[0];
	if (opcodeValue >= GS_MGS3_DMAPACK_OPCODE_COUNT) {
		result.error = ParseError::unknownOpcode;
		return result;
	}

	result.opcode = static_cast<GS_MGS3_DMAPACK_OPCODE>(opcodeValue);
	result.size = fixedRecordSizes[opcodeValue];
	if (opcodeValue >= GS_MGS3_DMAPACK_LINESTRIP &&
		opcodeValue <= GS_MGS3_DMAPACK_TRIANGLEFAN) {
		if (bytes.size() < sizeof(GS_MGS3_DMAPACK_STRIP_RECORD)) {
			result.error = ParseError::truncatedRecord;
			return result;
		}
		result.vertexCount = ReadU32LittleEndian(bytes, 4);
		constexpr std::size_t headerSize = sizeof(GS_MGS3_DMAPACK_STRIP_RECORD);
		constexpr std::size_t vertexSize = sizeof(GS_MGS3_DMAPACK_VERTEX_RECORD);
		if (result.vertexCount >
			(std::numeric_limits<std::size_t>::max() - headerSize) / vertexSize) {
			result.error = ParseError::recordSizeOverflow;
			return result;
		}
		result.size = headerSize + static_cast<std::size_t>(result.vertexCount) * vertexSize;
	}

	if (bytes.size() < result.size) {
		result.error = ParseError::truncatedRecord;
	}
	return result;
}

inline PacketValidation ValidatePacket(std::span<const std::uint8_t> bytes,
	PacketForm form) noexcept
{
	PacketValidation result;
	while (result.bytesConsumed < bytes.size()) {
		const auto remaining = bytes.subspan(result.bytesConsumed);
		const RecordMeasure record = MeasureRecord(remaining);
		if (!record) {
			result.error = record.error;
			return result;
		}
		if (form == PacketForm::flattenedAutoPacket &&
			record.opcode >= GS_MGS3_DMAPACK_JUMP &&
			record.opcode <= GS_MGS3_DMAPACK_RETURN) {
			result.error = ParseError::controlFlowInFlattenedPacket;
			return result;
		}

		result.bytesConsumed += record.size;
		++result.recordCount;
		if (record.opcode == GS_MGS3_DMAPACK_END) {
			return result;
		}
	}

	result.error = ParseError::missingEnd;
	return result;
}

}
#endif

#endif
