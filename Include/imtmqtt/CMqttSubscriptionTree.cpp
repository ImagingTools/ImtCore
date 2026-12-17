// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttSubscriptionTree.h>

#include <QtCore/QByteArrayList>
#include <QtCore/QList>
#include <QtCore/QSet>

namespace imtmqtt
{

struct CMqttSubscriptionTree::Node
{
	Node* parent = nullptr;
	QByteArray level;
	QHash<QByteArray, Node*> children;
	SubscriberMap subscribers;

	// Only used on the root. Reverse index avoids scanning the trie on disconnect.
	QHash<QByteArray, QSet<Node*>> byClient;
	int count = 0;

	void Prune(Node* node)
	{
		while(node->parent && node->children.isEmpty() && node->subscribers.isEmpty()){
			Node* parentNode = node->parent;
			parentNode->children.remove(node->level);
			delete node;
			node = parentNode;
		}
	}
};

CMqttSubscriptionTree::CMqttSubscriptionTree()
	: m_rootPtr(std::make_unique<Node>())
{
}

CMqttSubscriptionTree::~CMqttSubscriptionTree()
{
	// Iterative destruction also handles filters with many empty levels.
	QList<Node*> pending;
	pending.append(m_rootPtr->children.values());
	while(!pending.isEmpty()){
		Node* node = pending.takeLast();
		pending.append(node->children.values());
		delete node;
	}
}

bool CMqttSubscriptionTree::Subscribe(const QByteArray& clientId, const QByteArray& topicFilter, int qos)
{
	QWriteLocker locker(&m_lock);
	Node* node = m_rootPtr.get();
	const auto levels = topicFilter.split('/');
	for(const auto& level : levels){
		Node* child = node->children.value(level, nullptr);
		if(!child){
			child = new Node;
			child->parent = node;
			child->level = level;
			node->children.insert(level, child);
		}
		node = child;
	}
	const bool isNew = !node->subscribers.contains(clientId);
	node->subscribers.insert(clientId, qos);
	if(isNew){
		m_rootPtr->byClient[clientId].insert(node);
		++m_rootPtr->count;
	}
	return isNew;
}

bool CMqttSubscriptionTree::Unsubscribe(const QByteArray& clientId, const QByteArray& topicFilter)
{
	QWriteLocker locker(&m_lock);
	Node* node = m_rootPtr.get();
	const auto levels = topicFilter.split('/');
	for(const auto& level : levels){
		node = node->children.value(level, nullptr);
		if(!node){
			return false;
		}
	}
	if(!node->subscribers.remove(clientId)){
		return false;
	}
	auto it = m_rootPtr->byClient.find(clientId);
	if(it != m_rootPtr->byClient.end()){
		it.value().remove(node);
		if(it.value().isEmpty()){
			m_rootPtr->byClient.erase(it);
		}
	}
	--m_rootPtr->count;
	m_rootPtr->Prune(node);
	return true;
}

void CMqttSubscriptionTree::RemoveClient(const QByteArray& clientId)
{
	QWriteLocker locker(&m_lock);
	const auto nodes = m_rootPtr->byClient.take(clientId);
	// Remove and prune together: an unprocessed terminal is still non-empty,
	// so pruning cannot invalidate an unprocessed node in the reverse index.
	for(Node* node : nodes){
		if(node->subscribers.remove(clientId)){
			--m_rootPtr->count;
		}
		m_rootPtr->Prune(node);
	}
}

CMqttSubscriptionTree::SubscriberMap CMqttSubscriptionTree::Match(const QByteArray& topicName) const
{
	SubscriberMap result;
	if(topicName.isEmpty()){
		return result;
	}
	QReadLocker locker(&m_lock);
	const auto levels = topicName.split('/');
	const bool systemTopic = topicName.startsWith('$');
	struct Cursor { const Node* node; qsizetype depth; };
	QList<Cursor> pending;
	pending.append(Cursor{m_rootPtr.get(), 0});
	auto merge = [&result](const SubscriberMap& subscribers){
		for(auto it = subscribers.cbegin(); it != subscribers.cend(); ++it){
			auto current = result.find(it.key());
			if(current == result.end()){
				result.insert(it.key(), it.value());
			}
			else if(current.value() < it.value()){
				current.value() = it.value();
			}
		}
	};
	while(!pending.isEmpty()){
		const auto cursor = pending.takeLast();
		const bool allowWildcard = cursor.depth != 0 || !systemTopic;
		if(allowWildcard){
			const Node* wildcard = cursor.node->children.value("#", nullptr);
			if(wildcard){
				merge(wildcard->subscribers);
			}
		}
		if(cursor.depth == levels.size()){
			merge(cursor.node->subscribers);
			continue;
		}
		const Node* exact = cursor.node->children.value(levels.at(cursor.depth), nullptr);
		if(exact){
			pending.append(Cursor{exact, cursor.depth + 1});
		}
		if(allowWildcard){
			const Node* wildcard = cursor.node->children.value("+", nullptr);
			if(wildcard && wildcard != exact){
				pending.append(Cursor{wildcard, cursor.depth + 1});
			}
		}
	}
	return result;
}

int CMqttSubscriptionTree::GetSubscriptionCount() const
{
	QReadLocker locker(&m_lock);
	return m_rootPtr->count;
}

} // namespace imtmqtt
