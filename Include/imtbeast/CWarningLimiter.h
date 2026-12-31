// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <chrono>
#include <mutex>


namespace imtbeast
{


/**
	Lets one warning of a kind through in a minute: anybody in the network can cause them, they must not fill the log.
*/
class CWarningLimiter
{
public:
	/**
		\param	skippedCount	The warnings that were not let through since the last one.
		\return	\c true if the warning should be written.
	*/
	bool Accept(int& skippedCount)
	{
		std::lock_guard<std::mutex> lock(m_mutex);

		const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
		if (m_isUsed && (now - m_lastTime < s_period)){
			++m_skippedCount;

			return false;
		}

		m_isUsed = true;
		m_lastTime = now;
		skippedCount = m_skippedCount;
		m_skippedCount = 0;

		return true;
	}

private:
	static constexpr std::chrono::minutes s_period{1};

	std::mutex m_mutex;
	std::chrono::steady_clock::time_point m_lastTime;
	int m_skippedCount = 0;
	bool m_isUsed = false;
};


} // namespace imtbeast


