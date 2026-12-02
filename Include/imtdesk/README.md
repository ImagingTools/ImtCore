# imtdesk Module

## Overview

The **imtdesk** module provides the core domain model for the Service Desk
ticketing system. It defines interfaces and ACF component implementations for
support tickets with type, priority, status, and environment fields.

## Key Features

- **Tickets**: Service Desk tickets with type, priority, status, and environment fields
- **Ticket Lifecycle**: Open → InProgress → Resolved → Closed
- **Service Interface**: `ITicketService` for ticket CRUD operations
- **Integration**: Tickets can be linked to conversations and messages from imtchat

## Architecture

### Interfaces

| Interface         | Purpose                                        |
|-------------------|------------------------------------------------|
| `ISupportTicket`  | Ticket data (title, type, status, priority)    |
| `ITicketService`  | Ticket CRUD operations                         |
| `ITask`           | Internal work: one assignee, watchers, schedule; optionally done for a ticket |

### ACF Components

| Component             | Implements       |
|-----------------------|------------------|
| `CSupportTicketComp`  | `ISupportTicket` |
| `CTaskComp`           | `ITask` (component wrapper of the `CTask` data model) |

### Design Patterns

- **Interface Segregation**: Clean separation between chat and ticketing domains
- **Component Pattern**: ACF-based components with `I_BEGIN_COMPONENT` / `I_END_COMPONENT`
- **Immutable IDs**: IDs use `QByteArray`; display strings use `QString`

## Tickets and Tasks

A ticket is the request of a customer; a task is the internal work done for it. A task refers to its
ticket (`ITask::GetTicketId`), a ticket may have several tasks, and a task without a ticket is internal
work, for example on a project. A task has exactly one responsible user (`GetAssigneeId`) and any number
of watchers (`GetWatcherIds`), who follow it without being responsible for it. The schedule (start, due
date, planned effort) belongs to the task. The tasks are stored by `imtdeskdb::CTaskDbDelegateComp` in the
`Tasks` and `TaskWatchers` tables (composition `ImtDeskVoce/TaskSqlRepository`).

## Related Modules

- **imtdeskdb** — PostgreSQL/SQLite persistence layer
- **imtdeskgql** — GraphQL API binding
- **imtdeskgui** — QML user interface
- **imtchat** — Chat domain model
