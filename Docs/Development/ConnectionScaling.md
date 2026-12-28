# Many clients at the same time

What a server spends must depend on the work that is done at the moment, not on the number of the connected clients. A connected client that asks for nothing costs its socket and the data of its subscriptions: no thread, no connection to the database.

## What limits what

| Resource | Limit | Attribute | Default |
|---|---|---|---|
| Connections to a database, per process and database | `imtdb::CDatabaseConnectionPool` | `MaxConnections` of `DatabaseEngine` | 25 |
| Time a thread waits for one of them | the query fails after it | `ConnectionWaitTimeoutMs` | 10000 |
| Time an unused one stays open | | `ConnectionIdleTimeoutMs` | 60000 |
| Threads that process HTTP and GraphQL requests | `imthttp::CWorkerManagerComp` | `ThreadsLimit` of `WorkerManager` | set by the composition |
| Threads that process WebSocket messages | `imthttp::CWebSocketServerComp` | `MessageThreadsLimit` | 32 |
| Threads that read and write HTTP sockets | `imthttp::CMultiThreadServer` | `ThreadsLimit` of `TcpServer`, at most the number of the cores (or 4) | |
| Open HTTP connections. At the limit no more are accepted, the next clients wait in the queue of the system (up to 1000) | `imthttp::CMultiThreadServer` | `ConnectionsLimit` of `TcpServer` | 10000 |

`max_connections` of PostgreSQL must be greater than the sum of `MaxConnections` of all programs that use the server. A database that reads another one through `postgres_fdw` opens up to one more connection there for each of its own: with ProLife and Puma on one PostgreSQL that is 25 (ProLife) + 25 (its foreign tables) + 25 (Puma).

## Rules for the code

**A piece of work is a scope.** A thread takes a connection with its first query and gives it back when the outermost `imtbase::CThreadWorkScope` ends. The requests, the WebSocket messages and the checks of the subscriptions have a scope already. A background thread that lives long and works from time to time needs its own one around each piece of work, otherwise it keeps a connection until it ends:

```cpp
while (WaitForWork()){
	imtbase::CThreadWorkScope workScope;

	ProcessWork();
}
```

- A `QSqlQuery` must not outlive its scope: the connection belongs to another thread then.
- A transaction ends in the scope that has begun it. A forgotten one is rolled back with an error in the log.
- After a change of the settings of the database a work that has begun before ends in the previous database, the next work begins in the new one. An open transaction never moves.
- Do not start other threads that need the database and wait for them inside of a scope: with all connections in use everybody waits for everybody.

**The thread of the server only passes the data.** All WebSocket sockets live there: a handler or an observer that waits in it stops all clients.

**A response is sent by the ID of the request, not by the ID of the client.** `CWebSocketRequest::GetRequestId()` is made by the server and is unique, `IResponseDispatcher::SendResponse()` finds the client by it. `GetQueryId()` is the ID that the client has given to its subscription: it belongs into the message, and two clients can have the same one. A `query` is registered with both (`CWebSocketServerComp::RegisterQuery()`): a worker answers it later by the ID of the server, the client gets the answer with its own ID.

**No search through all clients for one of them.** An operation of one client (subscribe, stop, disconnect) finds its data by a key. With a search in a list the cost of a reconnect of N clients grows as N².

## When the limit is reached

The log says `All 25 connections to the database '…' are in use, none has become free in 10000 ms`. First look for long queries and long transactions; more connections help only while the database server has free cores.
