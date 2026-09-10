#pragma once

#include <cstdint>
#include <vector>

namespace gs
{
	struct MotionQuaternion
	{
		float x = 0.0F;
		float y = 0.0F;
		float z = 0.0F;
		float w = 1.0F;
	};

	struct MotionTranslation
	{
		float x = 0.0F;
		float y = 0.0F;
		float z = 0.0F;
	};

	bool SampleMotion(std::uint32_t archive_id, int motion_index,
		std::uint32_t frame, std::vector<MotionQuaternion>& rotations);
	bool SampleMotionAtTime(std::uint32_t archive_id, int motion_index,
		float motion_time_ticks, std::vector<MotionQuaternion>& rotations);
	bool SampleMotionTranslationStep(std::uint32_t archive_id, int motion_index,
		std::uint32_t frame, MotionTranslation& step);
	bool SampleMotionTranslationDelta(std::uint32_t archive_id, int motion_index,
		float previous_time_ticks, float current_time_ticks,
		MotionTranslation& step);
	bool SampleMotionTranslationPosition(std::uint32_t archive_id,
		int motion_index, std::uint32_t frame, MotionTranslation& position);
	bool SampleMotionTranslationPositionAtTime(std::uint32_t archive_id,
		int motion_index, float motion_time_ticks, MotionTranslation& position);
	float MotionDurationTicks(std::uint32_t archive_id, int motion_index);
	std::uint32_t MotionFrameCount(std::uint32_t archive_id, int motion_index);
}
