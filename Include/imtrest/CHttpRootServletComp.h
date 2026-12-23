// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QCache>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imthttp/IRequestServlet.h>


namespace imtrest
{


class CHttpRootServletComp:
			public ilog::CLoggerComponentBase,
			virtual public imthttp::IRequestServlet
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CHttpRootServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
		I_ASSIGN_MULTI_0(m_requestHandlersCompPtr, "RequestHandlers", "List of request handlers", false);
		I_ASSIGN(m_autoCompressionAttrPtr, "AutoCompression", "Automatic data compression", true, false);
		I_ASSIGN(m_compressionLevelAttrPtr, "CompressionLevel", "Compression level for automatic compression", true, 8);
	I_END_COMPONENT

	CHttpRootServletComp();

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

protected:
	enum EncodingType
	{
		ET_NONE,
		ET_GZIP,
		ET_DEFLATE
	};

	virtual imthttp::IRequestServlet* FindRequestHandler(const QByteArray& commandId) const;

	/**
		Compressed body of a response. A response with an entity tag is compressed once per command and tag: the tag
		changes with the content of the command, so the cached body cannot be stale.
	*/
	QByteArray GetCompressedData(const QByteArray& commandId, const imthttp::IResponse& response, EncodingType encodingType) const;
	static QByteArray Compress(const QByteArray& data, EncodingType encodingType);

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	I_MULTIATTR(QByteArray, m_commandIdsAttrPtr);
	I_MULTIREF(imthttp::IRequestServlet, m_requestHandlersCompPtr);
	I_ATTR(bool, m_autoCompressionAttrPtr);
	I_ATTR(int, m_compressionLevelAttrPtr);

	typedef QMap<QByteArray, imthttp::IRequestServlet*> HandlersMap;

	HandlersMap m_handlersMap;
	mutable QMutex m_handlersMapMutex;

	// key: command, entity tag and encoding; cost: size in bytes
	mutable QCache<QByteArray, QByteArray> m_compressedDataCache;
	mutable QMutex m_compressedDataCacheMutex;
};


} // namespace imtrest


