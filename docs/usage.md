**English** | [Español](usage.es.md)

# Using the driver

The parameters of a connection are described in the [README](../README.md#connection-string-parameters). The options of the setup dialog are the same parameters.

## Connecting

With a data source, or without one:

```
DSN=myDb;UID=user;PWD=password
DRIVER=Firebird ODBC Driver;DBNAME=server:C:\data\my.fdb;UID=user;PWD=password;CHARSET=UTF8
```

The attributes of the connection string come first. What is missing is taken from the `FILEDSN` or the `DSN`.

### Registering the driver on Linux

Add it to `odbcinst.ini` and the data source to `odbc.ini`:

```ini
# odbcinst.ini
[Firebird ODBC Driver]
Description = Firebird ODBC driver
Driver      = /usr/local/lib/libOdbcFb.so

# odbc.ini
[myDb]
Driver       = Firebird ODBC Driver
Dbname       = localhost:/data/my.fdb
CharacterSet = UTF8
```

## Passwords

A password saved in a data source is stored in a reversible form: anyone who can read the data source can recover it. If that matters, leave it empty and give it when connecting.

## Transactions

Each connection has one transaction. With autocommit on, which is the default, every statement is committed on its own.

| `SQL_ATTR_TXN_ISOLATION` | Firebird transaction |
|---|---|
| `SQL_TXN_READ_COMMITTED` (default) | Read committed, record version |
| `SQL_TXN_READ_UNCOMMITTED` | Read committed, no record version |
| `SQL_TXN_REPEATABLE_READ` | Snapshot |
| `SQL_TXN_SERIALIZABLE` | Snapshot table stability: locks whole tables |

Readers and writers do not block each other, except with table stability. Two transactions that change the same record conflict: the second one waits, or fails at once with `NOWAIT=Y`. `LOCKTIMEOUT` limits the wait.

### One transaction over several databases

Turn autocommit off, and before doing anything else on each connection:

```c
SQLSetConnectAttr(dbc, 4000, (SQLPOINTER)1, 0);   /* join the shared transaction */
```

Then end it with `SQLEndTran` on the environment; Firebird commits it in two phases. The value 0 leaves it. Up to 16 connections can take part, and one that has already started its transaction cannot join.

## Threads

With `SAFETHREAD=Y`, the default, connections and statements can be used from several threads: calls on the same connection run one after another. Use one connection per thread to work in parallel.

`SAFETHREAD=N` removes that protection. Use it only if no connection is ever used by two threads.

## Cursors

Forward-only and static cursors are available. A keyset or dynamic cursor behaves as a static one: it does not show changes made after it was opened. A static cursor keeps its rows in memory, so forward-only is the best choice for large results.

`SQLSetPos` cannot insert, update or delete rows (`HYC00`). Use SQL statements. With a static cursor, `SQL_REFRESH` writes the rows to the bound columns again, without reading changes from the database.

Reading several rows per call (`SQL_ATTR_ROW_ARRAY_SIZE`) and sending several parameter sets per call (`SQL_ATTR_PARAMSET_SIZE`) are both faster than going one by one.

## Stored procedures

`{call MYPROC(?, ?)}` works for both kinds of procedures. The driver uses `SELECT * FROM MYPROC(...)` if the procedure returns rows with `SUSPEND`, and `EXECUTE PROCEDURE` if not. You can also write either statement yourself.

## Arrays

An array column is read and written as text: `{1,2,3}` or `{'a','b','c'}`. An apostrophe inside an element is doubled. Elements that are not given are set to zero or to an empty string.

## Clarion

Clarion can work with tables and fields whose names mix upper and lower case:

1. Create the data source with the three options under *Identifiers* checked.
2. Import the tables into the dictionary from the ODBC source. Do not open them in an application yet.
3. In the *External Name* of every field, type its name between quotes, for example `"Order_Number"`.

In the SQL you write yourself, put those names between double quotes.

Leave *Safe with threads* checked: Clarion applications use several threads.

## Languages of the dialogs

The setup, connect and About windows, and the messages of the setup, are in the language of the regional format of Windows: English, Spanish, Italian, Russian, Ukrainian, German, French, Portuguese (of Brazil), Indonesian, Chinese (simplified), Japanese, Hindi, Bengali, Arabic and Urdu. Arabic and Urdu are laid out from right to left. For other languages they are in English, as are the windows of *Services* and the messages of Firebird.

German, French, Portuguese, Indonesian, Chinese, Japanese, Hindi, Bengali, Arabic and Urdu were translated with an AI assistant (Claude), and **no native speaker has reviewed them**. Corrections are welcome, as an issue or a pull request: the texts of the setup and About windows are in [OdbcJdbcSetup/res](../OdbcJdbcSetup/res), those of the connect window in [Res](../Res), one file per language.

---

This guide replaces the help file of earlier versions, by Vladimir Tsvigun, Paul Beach and Paul Reeves. The Clarion notes come from Jorge Andrés Brugger, Vernon Godwin and Vladimir Tsvigun.
