// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttTopicFilter.h>


// Qt includes
#include <QtCore/QByteArrayList>

// ImtCore includes
#include <imtmqtt/CMqttWireTools.h>


namespace imtmqtt
{


// public static methods

bool CMqttTopicFilter::IsValidTopicName(const QByteArray& topicName)
{
	if(topicName.isEmpty() || (topicName.size() > CMqttWireTools::s_maxStringLength)){
		return false;
	}

	return !topicName.contains('+') && !topicName.contains('#');
}


bool CMqttTopicFilter::IsValidTopicFilter(const QByteArray& topicFilter)
{
	if(topicFilter.isEmpty() || (topicFilter.size() > CMqttWireTools::s_maxStringLength)){
		return false;
	}

	const QByteArrayList levels = topicFilter.split('/');
	const int levelCount = levels.size();
	for(int index = 0; index < levelCount; ++index){
		const QByteArray& level = levels.at(index);
		if(level.contains('#')){
			if((level.size() != 1) || (index != levelCount - 1)){
				return false;
			}

			continue;
		}

		if(level.contains('+') && (level.size() != 1)){
			return false;
		}
	}

	return true;
}


bool CMqttTopicFilter::IsMatch(const QByteArray& topicFilter, const QByteArray& topicName)
{
	if(topicFilter.isEmpty() || topicName.isEmpty()){
		return false;
	}

	const char firstFilterChar = topicFilter.at(0);
	if(topicName.startsWith('$') && ((firstFilterChar == '+') || (firstFilterChar == '#'))){
		return false;
	}

	const QByteArrayList filterLevels = topicFilter.split('/');
	const QByteArrayList nameLevels = topicName.split('/');
	const int filterLevelCount = filterLevels.size();
	const int nameLevelCount = nameLevels.size();

	for(int index = 0; index < filterLevelCount; ++index){
		const QByteArray& filterLevel = filterLevels.at(index);
		if(filterLevel == "#"){
			// '#' also matches the parent level, so the name may end right before it.
			return true;
		}

		if(index >= nameLevelCount){
			return false;
		}

		if((filterLevel != "+") && (filterLevel != nameLevels.at(index))){
			return false;
		}
	}

	return filterLevelCount == nameLevelCount;
}


} // namespace imtmqtt

