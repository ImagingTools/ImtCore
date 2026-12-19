// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>
#include <idoc/IUndoManager.h>
#include <iser/ISerializable.h>
#include <imod/IObserver.h>

// ImtCore includes
#include <imtdoc/CDocumentMethod.h>
#include <imtdoc/IDocumentServiceEventHandler.h>


namespace iprm { class IParamsSet; }
namespace imtbase { class IOperationContext; }


/**
	\defgroup imtdoc imtdoc
	\brief Server-side multi-user document management.

	The \c imtdoc module provides the interface and infrastructure for
	managing documents in a multi-user server environment.  It is built
	around the following main abstractions:

	- \c IDocumentService — the primary service interface through which
	  clients create, open, save, close, and observe documents.
	- \c CDocumentServiceBase — the thread-safe implementation base
	  that serialises task execution and maintains the per-workspace
	  document registry.
	- \c TCollectionDocumentServiceWrap — a CRTP-style mixin that adds
	  collection-backed open/save/close semantics on top of any
	  \c CDocumentServiceBase-derived class.
	- A family of typed \c CEventBase subclasses that carry document
	  lifecycle notifications to registered \c IDocumentServiceEventHandler
	  observers.
*/
namespace imtdoc
{


/**
	\ingroup imtdoc
	\brief Primary interface for server-side, multi-user document management.

	Clients interact with the document service exclusively through this
	interface.  All mutating operations (create, open, save, close) are
	\e asynchronous: \c BeginDocumentTask enqueues the work and returns a
	unique task-ID; the caller then blocks in \c WaitForTaskFinished until
	the operation completes.

	Every document instance is identified by the combination of a
	\e workspaceId (the workspace that owns the instance: a user, or a user in an organization) and a
	\e documentId (a UUID assigned when the instance is created or opened).
	Several workspaces may hold independent instances of the same underlying
	object at the same time.

	Event notifications about document lifecycle changes are delivered to
	\c IDocumentServiceEventHandler observers registered via
	\c RegisterEventHandler / \c UnregisterEventHandler.

	\note Implementations must be thread-safe.
*/
class IDocumentService : virtual public iser::ISerializable
{
public:
	/**
		\brief Outcome codes returned by synchronous accessor methods.
	*/
	enum OperationStatus
	{
		OS_OK = 0,             ///< The operation completed successfully.
		OS_INVALID_WORKSPACE_ID,    ///< The supplied \a workspaceId is unknown or empty.
		OS_INVALID_DOCUMENT_ID,///< The supplied \a documentId is unknown or empty.
		OS_INVALID_DOCUMENT_DATA,///< The document data failed validation.
		OS_FAILED              ///< A generic, unspecified failure occurred.
	};

	/**
		\brief Identifies the kind of asynchronous document operation
		started by \c BeginDocumentTask.
	*/
	enum TaskType
	{
		TT_NEW,   ///< Create a new blank document
		TT_OPEN,  ///< Open an existing document by its source reference
		TT_SAVE,  ///< Save a document
		TT_CLOSE  ///< Close a document
	};

	/**
		\brief Input parameters for \c BeginDocumentTask.

		Only the fields relevant to the chosen \c TaskType need to be
		filled in; the rest can be left at their default values.

		| Field                      | TT_NEW | TT_OPEN | TT_SAVE | TT_CLOSE |
		|----------------------------|:------:|:-------:|:-------:|:--------:|
		| workspaceId                |   X    |    X    |    X    |    X     |
		| documentTypeId             |   X    |         |         |          |
		| proposedSourceDocumentId   |  (opt) |         |         |          |
		| initParamsPtr              |  (opt) |         |         |          |
		| documentSourceRef          |        |    X    |         |          |
		| documentId                 |        |         |    X    |    X     |
		| documentName               |        |         |  (opt)  |          |
		| singleDocumentInstance     |  (opt) |  (opt)  |         |          |
	*/
	struct TaskParams
	{
		QByteArray workspaceId;
		QByteArray documentTypeId;
		QByteArray proposedSourceDocumentId;
		QByteArray documentSourceRef; ///< Implementation-specific reference to the document source to open (TT_OPEN only).
		QByteArray documentId;
		QString documentName;
		const imtbase::IOperationContext* operationContextPtr = nullptr; ///< Optional operation context for tenant/owner propagation during save.
		QByteArray languageId; ///< Optional. Language of the caller, the validators answer in it (TT_SAVE).
		const istd::IChangeable* defaultDataPtr = nullptr;
		const iprm::IParamsSet* initParamsPtr = nullptr; ///< Optional initialization parameters passed to the init delegate (TT_NEW only).
		bool singleDocumentInstance = false; ///< Optional. For \c TT_OPEN, when \c true the document is opened in single-instance mode: opening a second instance of an already-open document is forbidden. For \c TT_NEW, when \c true the newly created document is marked as single-instance so that it cannot be opened again elsewhere. Defaults to \c false.
	};

	/**
		\brief Result returned by \c WaitForTaskFinished.
	*/
	struct TaskResult
	{
		OperationStatus status = OS_OK;
		QByteArray documentId;    ///< Set for TT_NEW and TT_OPEN on success
		QString errorMessage;
	};

	/**
		\brief Immediate-error output for \c BeginDocumentTask.

		Populated when the task fails already during its setup (e.g.\ missing
		required parameters).  The returned task ID stays valid and
		\c WaitForTaskFinished gives the same failure.
	*/
	struct Error
	{
		OperationStatus status = OS_OK;
		QString message;
		bool HasError() const { return status != OS_OK; }
	};

	struct DocumentInfo
	{
		QByteArray typeId;        ///< Registered object type-ID of the document.
		QByteArray documentSourceRef; ///< Implementation-specific reference to the document source, empty for unsaved documents.
		QString name;             ///< Human-readable document name.
		bool isDirty = false;     ///< \c true when the document has unsaved changes.
		bool hasNameProvider = false; ///< \c true when a name provider is registered for this type.
		bool isLoading = false;   ///< \c true while the document data is still being loaded asynchronously.
		bool singleDocumentInstance = false; ///< \c true when opened with \c TaskParams::singleDocumentInstance.
		bool isReadOnly = false;  ///< \c true when the document can only be closed (e.g.\ a document opened from an object revision).
	};

	/**
		\brief Per-instance document descriptor returned by \c GetOpenedDocumentList.
	*/
	struct DocumentListItem : public DocumentInfo
	{
		QByteArray documentId; ///< Unique instance ID assigned when the document was opened.
	};
	typedef QList<DocumentListItem> DocumentList; ///< Ordered list of open document instances.

	/**
		\brief Snapshot of an open document instance, extended with the owning workspace ID.

		Used as the payload of document-lifecycle notifications (e.g.\ when the
		QML layer subscribes to document-change events via GraphQL subscriptions).
	*/
	struct DocumentNotification : public DocumentListItem
	{
		QByteArray workspaceId; ///< Identity of the workspace that owns this document instance.
	};
	typedef std::shared_ptr<DocumentNotification> DocumentNotificationPtr;

	/**
		\brief Start an asynchronous document operation.

		\param taskType  The kind of operation to perform.
		\param params    Input parameters (see \c TaskParams for which
		                 fields are required per task type).
		\param errorPtr  Optional.  Receives an immediate error description
		                 when the task fails already during its setup.
		\return          A unique task ID that can be passed to
		                 \c WaitForTaskFinished; a failure of the task is
		                 reported by its result.
	*/
	virtual QByteArray BeginDocumentTask(
				TaskType taskType,
				const TaskParams& params,
				Error* errorPtr = nullptr) = 0;

	/**
		\brief Block until the task identified by \a taskId has finished.

		\param taskId  A task ID previously returned by
		               \c BeginDocumentTask.
		\return        The result of the completed task.

		\note If called from the GUI / main thread the implementation
		      must keep the Qt event loop alive (e.g.\ via
		      \c QCoreApplication::processEvents) to avoid dead-locks
		      with completion handlers that are posted to the main
		      thread.
	*/
	virtual TaskResult WaitForTaskFinished(const QByteArray& taskId) = 0;

	/**
		\brief Return all open document instances for the given workspace.

		\param workspaceId  Identity of the session whose documents should be listed.
		\return        Ordered list of \c DocumentListItem descriptors; empty
		               when no documents are open for \a workspaceId.
	*/
	virtual DocumentList GetOpenedDocumentList(const QByteArray& workspaceId) const = 0;

	/**
		\brief Retrieve the human-readable name of an open document.

		\param workspaceId        Owning workspace.
		\param documentId    Instance ID of the document.
		\param documentName  Receives the current name on success.
		\return              \c OS_OK, \c OS_INVALID_WORKSPACE_ID, or
		                     \c OS_INVALID_DOCUMENT_ID.
	*/
	virtual OperationStatus GetDocumentName(const QByteArray& workspaceId, const QByteArray& documentId, QString& documentName) const = 0;

	/**
		\brief Change the human-readable name of an open document.

		\param workspaceId        Owning workspace.
		\param documentId    Instance ID of the document.
		\param documentName  New name to assign.
		\return              \c OS_OK on success, or an appropriate error code.
		                     \c OS_FAILED for a read-only document.
	*/
	virtual OperationStatus SetDocumentName(const QByteArray& workspaceId, const QByteArray& documentId, const QString& documentName) = 0;

	/**
		\brief Return a non-owning pointer to the document's data object.

		The pointer remains valid only as long as the document is open.
		Prefer \c GetDocumentData when shared ownership is needed.

		\return  Pointer to the data object, or \c nullptr when not found.
	*/
	virtual const istd::IChangeable* GetDocumentPtr(const QByteArray& workspaceId, const QByteArray& documentId) const = 0;

	/**
		\brief Retrieve a shared-ownership handle to the document's data object.

		\param documentPtr  Receives the shared pointer on success.
		\return             \c OS_OK, \c OS_INVALID_WORKSPACE_ID, or
		                    \c OS_INVALID_DOCUMENT_ID.
	*/
	virtual OperationStatus GetDocumentData(const QByteArray & workspaceId, const QByteArray & documentId, istd::IChangeableSharedPtr& documentPtr) const = 0;

	/**
		\brief Replace the in-memory data of an open document.

		A deep copy of \a document is stored; the undo manager is \e not
		automatically updated.

		\return  \c OS_OK on success, or an appropriate error code.
		         \c OS_FAILED for a loading or read-only document.
	*/
	virtual OperationStatus SetDocumentData(const QByteArray& workspaceId, const QByteArray& documentId, const istd::IChangeable& document) = 0;

	/**
		\brief Invoke \a method on the live document object, under the service's internal lock.

		Unlike \c GetDocumentData / \c SetDocumentData, this doesn't copy the document out and back in, so
		\a method's own change notification (if any) reaches observers as-is.

		\return  \c OS_OK on success, or an appropriate error code. \c OS_FAILED also covers the case
		         where the open document is not of the type \a method was bound to, in which case
		         \a method was not called, and a loading or read-only document.
	*/
	virtual OperationStatus ExecuteDocumentMethod(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				const CDocumentMethod& method) = 0;

	/**
		\brief Result of \c HandleDocument for a method returning \a Ret.

		\c value is set if and only if the method was called (\c status is \c OS_OK). A returned reference
		is copied while the document is locked; for a \c void method \c value holds \c std::monostate.
	*/
	template <typename Ret>
	struct MethodResult
	{
		typedef std::conditional_t<std::is_void_v<Ret>, std::monostate, std::decay_t<Ret>> Value;

		OperationStatus status = OS_FAILED;
		std::optional<Value> value;
	};

	/**
		\brief Call \a method with \a args on the live document object, under the service's internal lock.

		\a method may be any member function of any type the document object can be cast to with
		\c dynamic_cast: \c const or not, \c noexcept or not, with any parameters and any return type.
		\a args are forwarded to \a method as they are passed here, so lvalue references (output parameters),
		rvalue references and non-copyable types are supported. The call is synchronous, \a args are not stored.

		A \c const method can be called on a read-only document. Changes made by a non-\c const method are
		grouped by \c istd::CChangeGroup. An overloaded method has to be selected by \c static_cast, and
		default arguments of \a method are not available.

		\par Example
		\code
			IDocumentService::MethodResult<QString> textResult =
						documentService.HandleDocument(workspaceId, documentId, &iprm::ITextParam::GetText);

			std::unique_ptr<MyItem> itemPtr = std::make_unique<MyItem>();
			int itemIndex = -1;
			documentService.HandleDocument(workspaceId, documentId, &MyDocument::InsertItem, std::move(itemPtr), itemIndex);
		\endcode

		\return  \c status is \c OS_OK if \a method was called, \c OS_INVALID_WORKSPACE_ID or \c OS_INVALID_DOCUMENT_ID
		         for an unknown workspace or document, or \c OS_FAILED if the document is loading, is read-only
		         for a non-\c const method, or is not of the type \a method belongs to.
	*/
	template <typename Method, typename... Args>
	auto HandleDocument(const QByteArray& workspaceId, const QByteArray& documentId, Method method, Args&&... args)
	{
		static_assert(std::is_member_function_pointer_v<Method>, "Method must be a pointer to a member function");

		typedef typename MemberFunctionClass<Method>::Type Document;
		typedef std::bool_constant<std::is_invocable_v<Method, const Document&, Args&&...>> IsConstMethod;

		static_assert(
					std::is_invocable_v<Method, Document&, Args&&...>,
					"Method cannot be called with the given arguments");

		typedef std::invoke_result_t<Method, Document&, Args&&...> Ret;
		typedef MethodResult<Ret> Result;

		static_assert(
					std::is_void_v<Ret> || std::is_constructible_v<
								typename Result::Value,
								std::conditional_t<
											std::is_reference_v<Ret>,
											std::add_lvalue_reference_t<std::remove_reference_t<Ret>>,
											Ret>>,
					"Method result cannot be stored in MethodResult::value, return it by value or by copyable reference");

		Result result;

		auto access = [&](istd::IChangeable& document){
			Document* documentPtr = dynamic_cast<Document*>(&document);
			if (documentPtr == nullptr){
				return false;
			}

			if constexpr (IsConstMethod::value){
				InvokeMethod<Ret>(result.value, method, std::as_const(*documentPtr), std::forward<Args>(args)...);
			}
			else{
				InvokeMethod<Ret>(result.value, method, *documentPtr, std::forward<Args>(args)...);
			}

			return true;
		};

		TDocumentAccessor<decltype(access)> accessor(access, IsConstMethod::value);

		result.status = AccessDocument(workspaceId, documentId, accessor);
		if (result.status == OS_OK && !result.value.has_value()){
			result.status = OS_FAILED;
		}

		return result;
	}

	/**
		\brief Call \a function with the live document object as a \c const \a Document, under the service's
		internal lock.

		For a read that needs more than one method of the document, e.g. a conversion to a representation. Unlike
		\c GetDocumentData it doesn't copy the document, so whatever the document keeps between reads is kept.
		\a function must not keep a reference to the document after it returns.

		\return  \c OS_OK if \a function was called, \c OS_INVALID_WORKSPACE_ID or \c OS_INVALID_DOCUMENT_ID
		         for an unknown workspace or document, or \c OS_FAILED if the document is loading or is not
		         a \a Document.
	*/
	template <typename Document, typename Function>
	OperationStatus ReadDocument(const QByteArray& workspaceId, const QByteArray& documentId, Function&& function)
	{
		auto access = [&](istd::IChangeable& document){
			const Document* documentPtr = dynamic_cast<const Document*>(&document);
			if (documentPtr == nullptr){
				return false;
			}

			std::forward<Function>(function)(*documentPtr);

			return true;
		};

		TDocumentAccessor<decltype(access)> accessor(access, true);

		return AccessDocument(workspaceId, documentId, accessor);
	}

	/**
		\brief Retrieve the undo manager associated with an open document.

		\param undoManagerPtr  Receives a raw (non-owning) pointer to the undo
		                       manager on success. For read-only documents,
		                       mutating undo-manager operations are disabled.
		\return                \c OS_OK on success, or an appropriate error code.
	*/
	virtual OperationStatus GetDocumentUndoManager(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				idoc::IUndoManager*& undoManagerPtr) const = 0;

	/**
		\brief Subscribe \a observer to model-change notifications for an open document.

		\return  \c OS_OK on success, or an appropriate error code.
	*/
	virtual OperationStatus RegisterDocumentObserver(const QByteArray& workspaceId, const QByteArray& documentId, imod::IObserver& observer) = 0;

	/**
		\brief Unsubscribe \a observer from model-change notifications.

		\return  \c OS_OK on success, or an appropriate error code.
	*/
	virtual OperationStatus UnregisterDocumentObserver(const QByteArray& workspaceId, const QByteArray& documentId, imod::IObserver& observer) = 0;

	/**
		\brief Register a service-level event handler.

		The handler will receive all document lifecycle events (created,
		opened, loaded, changed, saved, saved-as, renamed, closed,
		undo/redo state changed) via \c IDocumentServiceEventHandler::ProcessEvent.
		Registration is additive: the same handler may not be registered twice.

		\param handler  The handler to add; must outlive the service or be
		                unregistered before it is destroyed.
	*/
	virtual void RegisterEventHandler(IDocumentServiceEventHandler& handler) = 0;

	/**
		\brief Unregister a previously registered event handler.

		\param handler  The handler to remove.  Has no effect when \a handler
		                is not currently registered.
	*/
	virtual void UnregisterEventHandler(IDocumentServiceEventHandler& handler) = 0;

protected:
	/**
		\brief Accessor of the live data object of a document, see \c AccessDocument.
	*/
	class IDocumentAccessor: virtual public istd::IPolymorphic
	{
	public:
		/**
			\brief \c true if \c Access doesn't change the document, so a read-only document can be accessed too.
		*/
		virtual bool IsReadOnlyAccess() const = 0;

		/**
			\brief Access the live data object of a document.

			\return  \c false if \a document is not of the type supported by this accessor.
		*/
		virtual bool Access(istd::IChangeable& document) = 0;
	};

	/**
		\brief Let \a accessor access the live document object, under the service's internal lock.

		Implementation part of \c HandleDocument, not available to the users of the service.
		Changes made by \a accessor are grouped by \c istd::CChangeGroup if it is not a read-only access.

		\return  \c OS_OK if \a accessor accessed the document, \c OS_INVALID_WORKSPACE_ID or
		         \c OS_INVALID_DOCUMENT_ID for an unknown workspace or document, or \c OS_FAILED if the document is
		         loading, is read-only for a non-read-only access, or \a accessor rejected its type.
	*/
	virtual OperationStatus AccessDocument(
				const QByteArray& workspaceId,
				const QByteArray& documentId,
				IDocumentAccessor& accessor) = 0;

private:
	template <typename Method>
	struct MemberFunctionClass;

	template <typename Function, typename Class>
	struct MemberFunctionClass<Function Class::*>
	{
		typedef Class Type;
	};

	template <typename Function>
	class TDocumentAccessor: public IDocumentAccessor
	{
	public:
		TDocumentAccessor(Function& function, bool isReadOnlyAccess)
			:m_function(function),
			m_isReadOnlyAccess(isReadOnlyAccess)
		{
		}

		// reimplemented (IDocumentAccessor)
		virtual bool IsReadOnlyAccess() const override
		{
			return m_isReadOnlyAccess;
		}

		virtual bool Access(istd::IChangeable& document) override
		{
			return m_function(document);
		}

	private:
		Function& m_function;
		bool m_isReadOnlyAccess;
	};

	template <typename Ret, typename Value, typename Method, typename Document, typename... Args>
	static void InvokeMethod(std::optional<Value>& value, Method method, Document& document, Args&&... args)
	{
		if constexpr (std::is_void_v<Ret>){
			std::invoke(method, document, std::forward<Args>(args)...);

			value.emplace();
		}
		else{
			if constexpr (std::is_reference_v<Ret>){
				auto&& methodResult = std::invoke(method, document, std::forward<Args>(args)...);
				value.emplace(methodResult);
			}
			else{
				value.emplace(std::invoke(method, document, std::forward<Args>(args)...));
			}
		}
	}
};


} // namespace imtdoc


Q_DECLARE_METATYPE(imtdoc::IDocumentService::DocumentNotification);
