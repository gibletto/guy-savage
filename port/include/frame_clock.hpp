#ifndef GS_FRAME_CLOCK_HPP
#define GS_FRAME_CLOCK_HPP

#include <chrono>
#include <cstdint>

namespace gs::timing
{

	inline constexpr std::uint64_t NtscRefreshNumerator = 60000;
	inline constexpr std::uint64_t NtscRefreshDenominator = 1001;

	inline constexpr double NtscFramesPerSecond =
		static_cast<double>(NtscRefreshNumerator) /
		static_cast<double>(NtscRefreshDenominator);

	constexpr std::chrono::duration<double> NtscFrameDuration()
	{
		return std::chrono::duration<double>(
			static_cast<double>(NtscRefreshDenominator) /
			static_cast<double>(NtscRefreshNumerator));
	}

	template<class Clock>
	class NtscDeadline final
	{
	public:
		using Duration = typename Clock::duration;
		using TimePoint = typename Clock::time_point;
		using Rep = typename Duration::rep;

		static constexpr std::uint64_t TickNumerator =
			NtscRefreshDenominator * Clock::period::den;
		static constexpr std::uint64_t TickDenominator =
			NtscRefreshNumerator * Clock::period::num;
		static_assert(TickDenominator != 0);

		void Reset(TimePoint now)
		{
			next_ = now;
			remainder_ = 0;
		}

		void Advance()
		{
			next_ += Duration(static_cast<Rep>(TickNumerator / TickDenominator));
			remainder_ += TickNumerator % TickDenominator;
			if (remainder_ >= TickDenominator)
			{
				next_ += Duration(static_cast<Rep>(remainder_ / TickDenominator));
				remainder_ %= TickDenominator;
			}
		}

		TimePoint Next() const { return next_; }
		Duration FrameDurationFloor() const
		{
			return Duration(static_cast<Rep>(TickNumerator / TickDenominator));
		}

	private:
		TimePoint next_{};
		std::uint64_t remainder_ = 0;
	};
}

#endif
