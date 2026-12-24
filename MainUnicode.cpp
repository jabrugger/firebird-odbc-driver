/*
 *  
 *     The contents of this file are subject to the Initial 
 *     Developer's Public License Version 1.0 (the "License"); 
 *     you may not use this file except in compliance with the 
 *     License. You may obtain a copy of the License at 
 *     http://www.ibphoenix.com/main.nfs?a=ibphoenix&page=ibp_idpl.
 *
 *     Software distributed under the License is distributed on 
 *     an "AS IS" basis, WITHOUT WARRANTY OF ANY KIND, either 
 *     express or implied.  See the License for the specific 
 *     language governing rights and limitations under the License.
 *
 *
 *  The Original Code was created by Vladimir Tsvigun for IBPhoenix.
 *
 *  Copyright (c) 2004 Vladimir Tsvigun
 *  All Rights Reserved.
 */

#ifdef _WINDOWS
#include <windows.h>
#else
#include <wchar.h>
#endif
#include <stdio.h>
#include <limits.h>
#include <limits>
#include <vector>
#include "OdbcJdbc.h"
#include "OdbcEnv.h"
#include "OdbcConnection.h"
#include "OdbcStatement.h"
#include "SafeEnvThread.h"
#include "Main.h"
#include "SqlWchar.h"
#include "OdbcError.h"

extern FILE	*logFile;
using namespace OdbcJdbcLibrary;

#ifdef _WINDOWS
size_t _MbsToWcs( wchar_t *wcstr, const char *mbstr, size_t count );
static const MBSTOWCS systemMbsToWcs = _MbsToWcs;
#else
static const MBSTOWCS systemMbsToWcs = mbstowcs;
#endif

// Returns a terminated text of the driver to the application. The full text is
// converted before it is cut: the narrow and wide lengths can differ, and the
// caller must get the required length even on 01004. Lengths are counted in
// bytes or in characters.
template<typename Length>
static SQLRETURN returnWideText(MBSTOWCS convert, OdbcObject *owner, const SQLCHAR *text,
	SQLWCHAR *out, int capacity, Length *length, bool bytes, SQLRETURN rc = SQL_SUCCESS)
{
	if (capacity < 0)
		return owner->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");
	try
	{
		const size_t size = strlen((const char*)text) + 1;
		std::vector<wchar_t> wide(size + 1);
		if (convert(wide.data(), (const char*)text, size) == (size_t)-1)
			return owner->sqlReturn(SQL_ERROR, "22018", "Invalid character conversion");
		const size_t count = wcslen(wide.data());
		const size_t unit = bytes ? sizeof(SQLWCHAR) : 1;
		if (length) *length = (Length)(count * unit);
		if (!out) return rc;
		const size_t slots = capacity / unit;
		if (slots)
		{
			const size_t copy = count < slots ? count : slots - 1;
			for (size_t i = 0; i < copy; ++i)
				out[i] = (SQLWCHAR)wide[i];
			out[copy] = 0;
		}
		if (count >= slots)
			return owner->sqlReturn(SQL_SUCCESS_WITH_INFO, "01004", "String data, right truncated");
		return rc;
	}
	catch (const std::exception&)
	{
		return owner->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
	}
}

// The same for a text that a function of the driver stores in a buffer.
template<typename Length, typename Getter>
static SQLRETURN wideStringResult(OdbcConnection *dbc, OdbcObject *owner,
	SQLWCHAR *out, int capacity, Length *length, bool bytes, Getter get)
{
	if (capacity < 0)
	{
		owner->clearErrors();
		return owner->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");
	}
	Length needed = 0;
	SQLRETURN rc = get(nullptr, 0, &needed);
	if (!SQL_SUCCEEDED(rc)) return rc;
	if (needed < 0 || needed >= (std::numeric_limits<Length>::max)())
		return owner->sqlReturn(SQL_ERROR, "HY090", "String too long");
	try
	{
		std::vector<SQLCHAR> text((size_t)needed + 1);
		rc = get(text.data(), (Length)text.size(), &needed);
		if (!SQL_SUCCEEDED(rc)) return rc;
		return returnWideText(dbc->MbsToWcs, owner, text.data(), out, capacity, length, bytes, rc);
	}
	catch (const std::exception&)
	{
		return owner->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
	}
}

// Two texts that a call on the environment returns once, moving forward.
template<typename Getter>
static SQLRETURN wideEnvStrings(OdbcEnv *env, SQLWCHAR *out1, SQLSMALLINT capacity1, SQLSMALLINT *length1,
	SQLWCHAR *out2, SQLSMALLINT capacity2, SQLSMALLINT *length2, Getter get)
{
	if (capacity1 < 0 || capacity2 < 0)
	{
		env->clearErrors();
		return env->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");
	}
	SQLCHAR text1[1024] = "", text2[1024] = "";
	SQLSMALLINT unused1 = 0, unused2 = 0;
	SQLRETURN rc = get(text1, (SQLSMALLINT)sizeof(text1), &unused1, text2, (SQLSMALLINT)sizeof(text2), &unused2);
	if (!SQL_SUCCEEDED(rc)) return rc;
	rc = returnWideText(systemMbsToWcs, env, text1, out1, capacity1, length1, false, rc);
	if (!SQL_SUCCEEDED(rc)) return rc;
	return returnWideText(systemMbsToWcs, env, text2, out2, capacity2, length2, false, rc);
}

// Shared by SQLColAttributesW and SQLColAttributeW

static SQLRETURN colAttributeW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
							    SQLUSMALLINT fieldIdentifier, SQLPOINTER characterAttribute,
							    SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
#if !defined(_WIN32) || defined(_WIN64)
							    SQLLEN *numericAttribute )
#else
							    SQLPOINTER numericAttribute )
#endif
{
	switch ( fieldIdentifier )
	{
	case SQL_DESC_LABEL:
	case SQL_DESC_BASE_COLUMN_NAME:
	case SQL_COLUMN_NAME:
	case SQL_DESC_NAME:
	case SQL_DESC_TYPE_NAME:
	case SQL_DESC_BASE_TABLE_NAME:
	case SQL_DESC_TABLE_NAME:
	case SQL_DESC_SCHEMA_NAME:
	case SQL_DESC_CATALOG_NAME:

		{
			auto *stmt = (OdbcStatement*)hStmt;
			return wideStringResult(stmt->connection, stmt, (SQLWCHAR*)characterAttribute, bufferLength, stringLength, true,
				[=](SQLCHAR *buf, SQLSMALLINT size, SQLSMALLINT *len) {
					return stmt->sqlColAttribute(columnNumber, fieldIdentifier, buf, size, len, numericAttribute);
				});
		}
	}

	return ((OdbcStatement*) hStmt)->sqlColAttribute( columnNumber, fieldIdentifier,
													characterAttribute, bufferLength,
													stringLength, numericAttribute );
}

///// SQLColAttributesW /////	ODBC 1.0	///// Deprecated

SQLRETURN SQL_API SQLColAttributesW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
								    SQLUSMALLINT fieldIdentifier, SQLPOINTER characterAttribute,
								    SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
								    SQLLEN *numericAttribute ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE("SQLColAttributesW");
	GUARD_HSTMT( hStmt );

	return colAttributeW( hStmt, columnNumber, fieldIdentifier, characterAttribute,
						  bufferLength, stringLength, numericAttribute );
}
END_API( hStmt )

// Connection and metadata calls may receive read-only, unterminated SQLWCHAR spans.
// The underlying converter expects a terminated native wchar_t string.
static SQLRETURN connectionInput(OdbcConnection* dbc, const SQLWCHAR* src, SQLINTEGER length,
								 std::vector<SQLCHAR>& bytes, OdbcObject* owner = nullptr,
								 size_t limit = SHRT_MAX) try
{
	if (!owner) owner = dbc;
	if (length < 0 && length != SQL_NTS)
		return owner->sqlReturn(SQL_ERROR, "HY090", "Invalid string length");
	if (!src) return SQL_SUCCESS;
	size_t count = 0;
	while ((length == SQL_NTS || count < (size_t)length) && src[count])
	{
		if (count >= limit) return owner->sqlReturn(SQL_ERROR, "HY090", "Input text too long");
		++count;
	}
	std::vector<wchar_t> input(src, src + count);
	input.push_back(0);
	const size_t required = dbc->WcsToMbs(nullptr, input.data(), count);
	if (required > limit)
		return owner->sqlReturn(SQL_ERROR, required == (size_t)-1 ? "22018" : "HY090", "Invalid input text");
	bytes.resize(required + 1);
	const size_t written = dbc->WcsToMbs((char*)bytes.data(), input.data(), bytes.size());
	if (written > required)
		return owner->sqlReturn(SQL_ERROR, "22018", "Invalid character conversion");
	bytes[written] = 0;
	return SQL_SUCCESS;
}
catch (const std::exception&)
{
	return (owner ? owner : dbc)->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
}

// A connect call has side effects. Execute once, then measure and copy in
// SQLWCHAR units independently of the caller's output capacity.
template <typename Call>
static SQLRETURN wideConnect(OdbcConnection* dbc, SQLWCHAR* src, SQLSMALLINT length,
	SQLWCHAR* out, SQLSMALLINT capacity, SQLSMALLINT* actual, Call call) try
{
	if (capacity < 0)
		return dbc->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");
	if (!src) return dbc->sqlReturn(SQL_ERROR, "HY009", "Null connection string");
	std::vector<SQLCHAR> input;
	if (connectionInput(dbc, src, length, input) != SQL_SUCCESS) return SQL_ERROR;
	std::vector<SQLCHAR> result(SHRT_MAX);
	std::vector<wchar_t> wide(result.size() + 1);
	const SQLRETURN rc = call(input.data(), result.data());
	if (!SQL_SUCCEEDED(rc) && rc != SQL_NEED_DATA) return rc;
	const size_t count = dbc->MbsToWcs(wide.data(), (const char*)result.data(), result.size());
	if (count >= result.size())
		return dbc->sqlReturn(SQL_ERROR, "22018", "Invalid character conversion");
	if (actual) *actual = (SQLSMALLINT)count;
	if (!out) return rc;
	if (capacity)
	{
		const size_t copied = count < (size_t)capacity ? count : (size_t)capacity - 1;
		for (size_t i = 0; i < copied; ++i) out[i] = (SQLWCHAR)wide[i];
		out[copied] = 0;
	}
	if (count >= (size_t)capacity)
		return dbc->sqlReturn(rc == SQL_NEED_DATA ? SQL_NEED_DATA : SQL_SUCCESS_WITH_INFO,
							  "01004", "String data, right truncated");
	return rc;
}
catch (const std::exception&)
{
	return dbc->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
}

///// SQLConnectW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLConnectW( SQLHDBC hDbc,
						      SQLWCHAR *serverName, SQLSMALLINT nameLength1,
						      SQLWCHAR *userName, SQLSMALLINT nameLength2,
						      SQLWCHAR *authentication, SQLSMALLINT nameLength3 ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLConnectW");
	GUARD_HDBC( hDbc );

	auto* dbc = (OdbcConnection*)hDbc;
	try
	{
		std::vector<SQLCHAR> server, user, secret;
		if (connectionInput(dbc, serverName, nameLength1, server) != SQL_SUCCESS ||
			connectionInput(dbc, userName, nameLength2, user) != SQL_SUCCESS ||
			connectionInput(dbc, authentication, nameLength3, secret) != SQL_SUCCESS)
			return SQL_ERROR;
		return dbc->sqlConnect(serverName ? server.data() : nullptr, SQL_NTS, user.data(), SQL_NTS,
								secret.data(), SQL_NTS);
	}
	catch (const std::exception&)
	{
		return dbc->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
	}
}
END_API( hDbc )

///// SQLDescribeColW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLDescribeColW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
							      SQLWCHAR *columnName, SQLSMALLINT bufferLength,
								  SQLSMALLINT *nameLength, SQLSMALLINT *dataType, 
								  SQLULEN *columnSize, SQLSMALLINT *decimalDigits,
								  SQLSMALLINT *nullable ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLDescribeColW");
	GUARD_HSTMT( hStmt );

	auto *stmt = (OdbcStatement*)hStmt;
	return wideStringResult(stmt->connection, stmt, columnName, bufferLength, nameLength, false,
		[=](SQLCHAR *buf, SQLSMALLINT size, SQLSMALLINT *len) {
			return stmt->sqlDescribeCol(columnNumber, buf, size, len, dataType, columnSize, decimalDigits, nullable);
		});
}
END_API( hStmt )

///// SQLErrorW /////	ODBC 1.0	///// Deprecated

SQLRETURN SQL_API SQLErrorW( SQLHENV hEnv,
							SQLHDBC hDbc, SQLHSTMT hStmt,
							SQLWCHAR *sqlState, SQLINTEGER *nativeErrorCode,
							SQLWCHAR *msgBuffer, SQLSMALLINT msgBufferLength,
							SQLSMALLINT *msgLength ) try
{
	if (!hEnv && !hDbc && !hStmt) return SQL_INVALID_HANDLE;
	TRACE("SQLErrorW");

	SQLHANDLE handle = hStmt ? hStmt : (hDbc ? hDbc : hEnv);
	SQLSMALLINT type = hStmt ? SQL_HANDLE_STMT : (hDbc ? SQL_HANDLE_DBC : SQL_HANDLE_ENV);
	OdbcObject* owner = (OdbcObject*)handle;
	if (!owner->matchesHandleType(type)) return SQL_INVALID_HANDLE;
	GUARD_HTYPE(handle, type);
	if (msgBufferLength < 0) return SQL_ERROR;
	OdbcError* record = owner->errors;
	if (!record) return SQL_NO_DATA;
	SQLRETURN rc = record->wideRecord(sqlState, nativeErrorCode, msgBuffer, msgBufferLength, msgLength);
	if (SQL_SUCCEEDED(rc))
	{
		owner->errors = record->next;
		delete record;
	}
	return rc;
}
END_API( NULL )

static SQLRETURN wideStatement(OdbcStatement* stmt, const SQLWCHAR* text, SQLINTEGER length, bool direct)
{
	stmt->clearErrors();
	if (!text) return stmt->sqlReturn(SQL_ERROR, "HY009", "Invalid use of null pointer");
	if (length <= 0 && length != SQL_NTS)
		return stmt->sqlReturn(SQL_ERROR, "HY090", "Invalid SQL text length");

	// The SQL translator reserves 4096 bytes beyond the encoded statement.
	std::vector<SQLCHAR> bytes;
	if (connectionInput(stmt->connection, text, length, bytes, stmt, INT_MAX - 4097) != SQL_SUCCESS)
		return SQL_ERROR;
	return direct ? stmt->sqlExecDirect(bytes.data(), SQL_NTS) : stmt->sqlPrepare(bytes.data(), SQL_NTS);
}

///// SQLExecDirectW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLExecDirectW( SQLHSTMT hStmt, SQLWCHAR *statementText, SQLINTEGER textLength ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLExecDirectW");
	GUARD_HSTMT( hStmt );

	return wideStatement((OdbcStatement*)hStmt, statementText, textLength, true);
}
END_API( hStmt )

///// SQLGetCursorNameW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLGetCursorNameW( SQLHSTMT hStmt, SQLWCHAR *cursorName,
									SQLSMALLINT bufferLength,  SQLSMALLINT *nameLength ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetCursorNameW");
	GUARD_HSTMT( hStmt );

	auto *stmt = (OdbcStatement*)hStmt;
	return wideStringResult(stmt->connection, stmt, cursorName, bufferLength, nameLength, false,
		[stmt](SQLCHAR *buf, SQLSMALLINT size, SQLSMALLINT *len) {
			return stmt->sqlGetCursorName(buf, size, len);
		});
}
END_API( hStmt )

///// SQLPrepareW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLPrepareW( SQLHSTMT hStmt,
							 SQLWCHAR *statementText, SQLINTEGER textLength ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLPrepareW");
	GUARD_HSTMT( hStmt );

	return wideStatement((OdbcStatement*)hStmt, statementText, textLength, false);
}
END_API( hStmt )

///// SQLSetCursorNameW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLSetCursorNameW( SQLHSTMT hStmt, SQLWCHAR *cursorName,
									SQLSMALLINT nameLength ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetCursorNameW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CursorName;
	if (connectionInput(stmt->connection, cursorName, nameLength, CursorName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlSetCursorName( CursorName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLColumnsW /////

SQLRETURN SQL_API SQLColumnsW( SQLHSTMT hStmt,
							  SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
							  SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
							  SQLWCHAR *tableName, SQLSMALLINT nameLength3,
							  SQLWCHAR *columnName, SQLSMALLINT nameLength4 ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLColumnsW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName, ColumnName;
	if (connectionInput(stmt->connection, catalogName, nameLength1, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, schemaName, nameLength2, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, tableName, nameLength3, TableName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, columnName, nameLength4, ColumnName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlColumns( CatalogName.data(), SQL_NTS,
												SchemaName.data(), SQL_NTS,
												TableName.data(), SQL_NTS,
												ColumnName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLDriverConnectW /////

SQLRETURN SQL_API SQLDriverConnectW( SQLHDBC hDbc, SQLHWND hWnd, SQLWCHAR *szConnStrIn,
								 	SQLSMALLINT cbConnStrIn, SQLWCHAR *szConnStrOut,
									SQLSMALLINT cbConnStrOutMax, SQLSMALLINT *pcbConnStrOut,
									SQLUSMALLINT fDriverCompletion ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLDriverConnectW");
	GUARD_HDBC( hDbc );

	auto* dbc = (OdbcConnection*)hDbc;
	return wideConnect(dbc, szConnStrIn, cbConnStrIn, szConnStrOut, cbConnStrOutMax,
		pcbConnStrOut, [&](SQLCHAR* input, SQLCHAR* result) {
			return dbc->sqlDriverConnect(hWnd, input, SQL_NTS, result, SHRT_MAX, nullptr, fDriverCompletion);
		});
}
END_API( hDbc )

///// SQLGetConnectOptionW /////  Level 1	///// Deprecated

SQLRETURN SQL_API SQLGetConnectOptionW( SQLHDBC hDbc, SQLUSMALLINT option, SQLPOINTER value ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetConnectOptionW");
	GUARD_HDBC( hDbc );

	switch ( option )
	{
	case SQL_ATTR_CURRENT_CATALOG:
	case SQL_ATTR_TRACEFILE:
	case SQL_ATTR_TRANSLATE_LIB:
		{
			auto *dbc = (OdbcConnection*)hDbc;
			return wideStringResult(dbc, dbc, (SQLWCHAR*)value, SQL_MAX_OPTION_STRING_LENGTH, (SQLINTEGER*)NULL, true,
				[dbc, option](SQLCHAR *buf, SQLINTEGER size, SQLINTEGER *len) {
					return dbc->sqlGetConnectAttr(option, buf, size, len);
				});
		}
	}

	return ((OdbcConnection*) hDbc)->sqlGetConnectAttr( option, value, 0, NULL);
}
END_API( hDbc )

///// SQLGetInfoW /////

SQLRETURN SQL_API SQLGetInfoW( SQLHDBC hDbc, SQLUSMALLINT infoType, SQLPOINTER infoValue,
							  SQLSMALLINT bufferLength, SQLSMALLINT *stringLength ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetInfoW");
	GUARD_HDBC( hDbc );

	switch ( infoType )
	{
	case SQL_ACCESSIBLE_PROCEDURES:
	case SQL_ACCESSIBLE_TABLES:
	case SQL_CATALOG_NAME:
	case SQL_CATALOG_NAME_SEPARATOR:
	case SQL_CATALOG_TERM:
	case SQL_COLLATION_SEQ:
	case SQL_COLUMN_ALIAS:
	case SQL_DATA_SOURCE_NAME:
	case SQL_DATA_SOURCE_READ_ONLY:
	case SQL_DATABASE_NAME:
	case SQL_DBMS_NAME:
	case SQL_DBMS_VER:
	case SQL_DESCRIBE_PARAMETER:
	case SQL_DM_VER:
	case SQL_DRIVER_NAME:
	case SQL_DRIVER_ODBC_VER:
	case SQL_DRIVER_VER:
	case SQL_EXPRESSIONS_IN_ORDERBY:
	case SQL_IDENTIFIER_QUOTE_CHAR:
	case SQL_INTEGRITY:
	case SQL_KEYWORDS:
	case SQL_LIKE_ESCAPE_CLAUSE:
	case SQL_MAX_ROW_SIZE_INCLUDES_LONG:
	case SQL_MULT_RESULT_SETS:
	case SQL_MULTIPLE_ACTIVE_TXN:
	case SQL_NEED_LONG_DATA_LEN:
	case SQL_ODBC_VER:
	case SQL_ORDER_BY_COLUMNS_IN_SELECT:
	case SQL_OUTER_JOINS:
	case SQL_PROCEDURE_TERM:
	case SQL_PROCEDURES:
	case SQL_ROW_UPDATES:
	case SQL_SCHEMA_TERM:
	case SQL_SEARCH_PATTERN_ESCAPE:
	case SQL_SERVER_NAME:
	case SQL_SPECIAL_CHARACTERS:
	case SQL_TABLE_TERM:
	case SQL_USER_NAME:
	case SQL_XOPEN_CLI_YEAR:

		{
			auto *dbc = (OdbcConnection*)hDbc;
			return wideStringResult(dbc, dbc, (SQLWCHAR*)infoValue, bufferLength, stringLength, true,
				[dbc, infoType](SQLCHAR *buf, SQLSMALLINT size, SQLSMALLINT *len) {
					return dbc->sqlGetInfo(infoType, buf, size, len);
				});
		}
	}

	return ((OdbcConnection*) hDbc)->sqlGetInfo( infoType, infoValue,
													bufferLength, stringLength );
}
END_API( hDbc )

///// SQLGetTypeInfoW /////

SQLRETURN SQL_API SQLGetTypeInfoW( SQLHSTMT hStmt, SQLSMALLINT dataType ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetTypeInfoW");
	GUARD_HSTMT( hStmt );

	return ((OdbcStatement*) hStmt)->sqlGetTypeInfo( dataType );
}
END_API( hStmt )

// Attribute lengths are byte counts, unlike the character counts for statements.
static SQLRETURN attributeInput(OdbcObject* owner, SQLPOINTER value, SQLINTEGER length,
								std::vector<SQLCHAR>& bytes)
{
	owner->clearErrors();
	if (!value) return owner->sqlReturn(SQL_ERROR, "HY009", "Invalid use of null pointer");
	if (length != SQL_NTS)
	{
		if (length < 0 || length % sizeof(SQLWCHAR))
			return owner->sqlReturn(SQL_ERROR, "HY090", "Invalid wide string byte length");
		length /= sizeof(SQLWCHAR);
	}
	return connectionInput(owner->getConnection(), (SQLWCHAR*)value, length, bytes, owner, INT_MAX - 1);
}

///// SQLSetConnectOptionW /////  Level 1	///// Deprecated

SQLRETURN SQL_API SQLSetConnectOptionW( SQLHDBC hDbc, SQLUSMALLINT option, SQLULEN value ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetConnectOptionW");
	GUARD_HDBC( hDbc );

	switch ( option )
	{
	case SQL_ATTR_CURRENT_CATALOG:
	case SQL_ATTR_TRACEFILE:
	case SQL_ATTR_TRANSLATE_LIB:
		{
			auto* dbc = (OdbcConnection*)hDbc;
			std::vector<SQLCHAR> bytes;
			if (attributeInput(dbc, (SQLPOINTER)value, SQL_NTS, bytes) != SQL_SUCCESS) return SQL_ERROR;
			return dbc->sqlSetConnectAttr(option, bytes.data(), (SQLINTEGER)bytes.size() - 1);
		}
	}

	return ((OdbcConnection*) hDbc)->sqlSetConnectAttr( option, (SQLPOINTER)value, 0 );
}
END_API( hDbc )


///// SQLSpecialColumnsW /////

SQLRETURN SQL_API SQLSpecialColumnsW( SQLHSTMT hStmt, SQLUSMALLINT identifierType,
									 SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
									 SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
									 SQLWCHAR *tableName, SQLSMALLINT nameLength3,
									 SQLUSMALLINT scope, SQLUSMALLINT nullable ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLSpecialColumnsW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName;
	if (connectionInput(stmt->connection, catalogName, nameLength1, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, schemaName, nameLength2, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, tableName, nameLength3, TableName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlSpecialColumns( identifierType,
														CatalogName.data(), SQL_NTS,
														SchemaName.data(), SQL_NTS,
														TableName.data(), SQL_NTS,
														scope, nullable);
}
END_API( hStmt )

///// SQLStatisticsW /////

SQLRETURN SQL_API SQLStatisticsW( SQLHSTMT hStmt,
								 SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
								 SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
								 SQLWCHAR *tableName, SQLSMALLINT nameLength3,
								 SQLUSMALLINT unique, SQLUSMALLINT reserved ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLStatisticsW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName;
	if (connectionInput(stmt->connection, catalogName, nameLength1, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, schemaName, nameLength2, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, tableName, nameLength3, TableName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlStatistics( CatalogName.data(), SQL_NTS,
													SchemaName.data(), SQL_NTS,
													TableName.data(), SQL_NTS,
													unique, reserved );
}
END_API( hStmt )

///// SQLTablesW /////

SQLRETURN SQL_API SQLTablesW( SQLHSTMT hStmt,
							 SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
							 SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
							 SQLWCHAR *tableName, SQLSMALLINT nameLength3,
							 SQLWCHAR *tableType, SQLSMALLINT nameLength4 ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLTablesW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName, TableType;
	if (connectionInput(stmt->connection, catalogName, nameLength1, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, schemaName, nameLength2, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, tableName, nameLength3, TableName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, tableType, nameLength4, TableType, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlTables( CatalogName.data(), SQL_NTS,
												SchemaName.data(), SQL_NTS,
												TableName.data(), SQL_NTS,
												TableType.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLBrowseConnectW /////

SQLRETURN SQL_API SQLBrowseConnectW( SQLHDBC hDbc,
									SQLWCHAR *szConnStrIn, SQLSMALLINT cbConnStrIn,
									SQLWCHAR *szConnStrOut, SQLSMALLINT cbConnStrOutMax,
									SQLSMALLINT *pcbConnStrOut ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLBrowseConnectW");
	GUARD_HDBC( hDbc );

	auto* dbc = (OdbcConnection*)hDbc;
	return wideConnect(dbc, szConnStrIn, cbConnStrIn, szConnStrOut, cbConnStrOutMax,
		pcbConnStrOut, [&](SQLCHAR* input, SQLCHAR* result) {
			return dbc->sqlBrowseConnect(input, SQL_NTS, result, SHRT_MAX, nullptr);
		});
}
END_API( hDbc )

///// SQLDataSourcesW /////

SQLRETURN SQL_API SQLDataSourcesW( SQLHENV hEnv,
								  SQLUSMALLINT direction, SQLWCHAR *serverName,
								  SQLSMALLINT bufferLength1, SQLSMALLINT *nameLength1,
								  SQLWCHAR *description, SQLSMALLINT bufferLength2,
								  SQLSMALLINT *nameLength2 ) try
{
	if (!hEnv) return SQL_INVALID_HANDLE;
	TRACE ("SQLDataSourcesW");
	GUARD_ENV( hEnv );

	auto *env = (OdbcEnv*)hEnv;
	return wideEnvStrings(env, serverName, bufferLength1, nameLength1, description, bufferLength2, nameLength2,
		[env, direction](SQLCHAR *buf1, SQLSMALLINT size1, SQLSMALLINT *len1, SQLCHAR *buf2, SQLSMALLINT size2, SQLSMALLINT *len2) {
			return env->sqlDataSources(direction, buf1, size1, len1, buf2, size2, len2);
		});
}
END_API( hEnv )

///// SQLForeignKeysW /////

SQLRETURN SQL_API SQLForeignKeysW( SQLHSTMT hStmt,
								  SQLWCHAR *szPkCatalogName, SQLSMALLINT cbPkCatalogName,
								  SQLWCHAR *szPkSchemaName, SQLSMALLINT cbPkSchemaName,
								  SQLWCHAR *szPkTableName, SQLSMALLINT cbPkTableName,
								  SQLWCHAR *szFkCatalogName, SQLSMALLINT cbFkCatalogName,
								  SQLWCHAR *szFkSchemaName, SQLSMALLINT cbFkSchemaName,
								  SQLWCHAR *szFkTableName, SQLSMALLINT cbFkTableName ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLForeignKeysW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> PkCatalogName, PkSchemaName, PkTableName, FkCatalogName, FkSchemaName, FkTableName;
	if (connectionInput(stmt->connection, szPkCatalogName, cbPkCatalogName, PkCatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szPkSchemaName, cbPkSchemaName, PkSchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szPkTableName, cbPkTableName, PkTableName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szFkCatalogName, cbFkCatalogName, FkCatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szFkSchemaName, cbFkSchemaName, FkSchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szFkTableName, cbFkTableName, FkTableName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlForeignKeys( PkCatalogName.data(), SQL_NTS,
													PkSchemaName.data(), SQL_NTS,
													PkTableName.data(), SQL_NTS,
													FkCatalogName.data(), SQL_NTS,
													FkSchemaName.data(), SQL_NTS,
													FkTableName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLNativeSqlW /////

SQLRETURN SQL_API SQLNativeSqlW( SQLHDBC hDbc,
								SQLWCHAR *szSqlStrIn, SQLINTEGER cbSqlStrIn,
								SQLWCHAR *szSqlStr, SQLINTEGER cbSqlStrMax,
								SQLINTEGER *pcbSqlStr ) try
{
	TRACE ("SQLNativeSqlW");
	if (!hDbc) return SQL_INVALID_HANDLE;
	GUARD_HDBC( hDbc );
	auto *dbc = static_cast<OdbcConnection*>(hDbc);
	dbc->clearErrors();
	if (!szSqlStrIn)
		return dbc->sqlReturn(SQL_ERROR, "HY009", "Invalid use of null pointer");
	if ((cbSqlStrIn < 0 && cbSqlStrIn != SQL_NTS) || cbSqlStrMax < 0)
		return dbc->sqlReturn(SQL_ERROR, "HY090", "Invalid string or buffer length");

	try
	{
		// Explicit lengths need neither a terminator nor writable caller storage.
		size_t count = 0;
		if (cbSqlStrIn == SQL_NTS)
			while (szSqlStrIn[count]) ++count;
		else
			count = cbSqlStrIn;
		if (count > (INT_MAX - 4097) / 4)
			return dbc->sqlReturn(SQL_ERROR, "HY090", "SQL text too long");

		std::vector<wchar_t> input(szSqlStrIn, szSqlStrIn + count);
		input.push_back(0);
		const size_t capacity = dbc->WcsToMbs(nullptr, input.data(), count);
		if (capacity > INT_MAX - 4097)
			return dbc->sqlReturn(SQL_ERROR, "22018", "Invalid character conversion");
		std::vector<SQLCHAR> bytes(capacity + 1);
		const size_t used = dbc->WcsToMbs((char*)bytes.data(), input.data(), bytes.size());
		if (used > capacity)
			return dbc->sqlReturn(SQL_ERROR, "22018", "Invalid character conversion");

		// Translate once, then measure the full wide result even for a short buffer.
		if (used > (INT_MAX - 4097) / 4)
			return dbc->sqlReturn(SQL_ERROR, "HY090", "SQL text too long");
		std::vector<SQLCHAR> native(nativeSqlCapacity(used) + 1);
		SQLINTEGER length = 0;
		SQLRETURN rc = dbc->sqlNativeSql(bytes.data(), (SQLINTEGER)used, native.data(),
										(SQLINTEGER)native.size(), &length);
		if (rc != SQL_SUCCESS) return rc;
		std::vector<wchar_t> wide(length + 1);
		const size_t converted = dbc->MbsToWcs(wide.data(), (const char*)native.data(), wide.size());
		if (converted >= wide.size())
			return dbc->sqlReturn(SQL_ERROR, "22018", "Invalid character conversion");
		const size_t needed = wcslen(wide.data());
		if (pcbSqlStr) *pcbSqlStr = (SQLINTEGER)needed;
		if (!szSqlStr) return SQL_SUCCESS;
		if (cbSqlStrMax)
		{
			const size_t copied = needed < (size_t)cbSqlStrMax ? needed : cbSqlStrMax - 1;
			for (size_t i = 0; i < copied; ++i)
				szSqlStr[i] = (SQLWCHAR)wide[i];
			szSqlStr[copied] = 0;
		}
		if (needed >= (size_t)cbSqlStrMax)
			return dbc->sqlReturn(SQL_SUCCESS_WITH_INFO, "01004", "String data, right truncated");
		return SQL_SUCCESS;
	}
	catch (const std::exception&)
	{
		return dbc->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
	}
}
END_API( hDbc )

///// SQLPrimaryKeysW /////

SQLRETURN SQL_API SQLPrimaryKeysW( SQLHSTMT hStmt, 
								  SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
								  SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
								  SQLWCHAR *szTableName, SQLSMALLINT cbTableName ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLPrimaryKeysW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName;
	if (connectionInput(stmt->connection, szCatalogName, cbCatalogName, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szSchemaName, cbSchemaName, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szTableName, cbTableName, TableName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlPrimaryKeys( CatalogName.data(), SQL_NTS,
													SchemaName.data(), SQL_NTS,
													TableName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLProcedureColumnsW /////

SQLRETURN SQL_API SQLProcedureColumnsW( SQLHSTMT hStmt,
									   SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
									   SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
									   SQLWCHAR *szProcName, SQLSMALLINT cbProcName,
									   SQLWCHAR *szColumnName, SQLSMALLINT cbColumnName ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLProcedureColumnsW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, ProcName, ColumnName;
	if (connectionInput(stmt->connection, szCatalogName, cbCatalogName, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szSchemaName, cbSchemaName, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szProcName, cbProcName, ProcName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szColumnName, cbColumnName, ColumnName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlProcedureColumns( CatalogName.data(), SQL_NTS,
														 SchemaName.data(), SQL_NTS,
														 ProcName.data(), SQL_NTS,
														 ColumnName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLProceduresW /////

SQLRETURN SQL_API SQLProceduresW( SQLHSTMT hStmt,
								 SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
								 SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
								 SQLWCHAR *szProcName, SQLSMALLINT cbProcName ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLProceduresW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, ProcName;
	if (connectionInput(stmt->connection, szCatalogName, cbCatalogName, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szSchemaName, cbSchemaName, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szProcName, cbProcName, ProcName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlProcedures( CatalogName.data(), SQL_NTS,
												   SchemaName.data(), SQL_NTS,
												   ProcName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLTablePrivilegesW /////

SQLRETURN SQL_API SQLTablePrivilegesW( SQLHSTMT hStmt,
									  SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
									  SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
									  SQLWCHAR *szTableName, SQLSMALLINT cbTableName ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLTablePrivilegesW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName;
	if (connectionInput(stmt->connection, szCatalogName, cbCatalogName, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szSchemaName, cbSchemaName, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szTableName, cbTableName, TableName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlTablePrivileges( CatalogName.data(), SQL_NTS,
														SchemaName.data(), SQL_NTS,
														TableName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLColumnPrivilegesW /////

SQLRETURN SQL_API SQLColumnPrivilegesW( SQLHSTMT hStmt,
									   SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
									   SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
									   SQLWCHAR *szTableName, SQLSMALLINT cbTableName,
									   SQLWCHAR *szColumnName, SQLSMALLINT cbColumnName ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLColumnPrivilegesW");
	GUARD_HSTMT( hStmt );

	auto* stmt = (OdbcStatement*)hStmt;
	stmt->clearErrors();
	std::vector<SQLCHAR> CatalogName, SchemaName, TableName, ColumnName;
	if (connectionInput(stmt->connection, szCatalogName, cbCatalogName, CatalogName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szSchemaName, cbSchemaName, SchemaName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szTableName, cbTableName, TableName, stmt) != SQL_SUCCESS ||
		connectionInput(stmt->connection, szColumnName, cbColumnName, ColumnName, stmt) != SQL_SUCCESS) return SQL_ERROR;

	return ((OdbcStatement*) hStmt)->sqlColumnPrivileges( CatalogName.data(), SQL_NTS,
														 SchemaName.data(), SQL_NTS,
														 TableName.data(), SQL_NTS,
														 ColumnName.data(), SQL_NTS );
}
END_API( hStmt )

///// SQLDriversW /////

SQLRETURN SQL_API SQLDriversW( SQLHENV hEnv, SQLUSMALLINT fDirection,
							  SQLWCHAR *szDriverDesc, SQLSMALLINT cbDriverDescMax,
							  SQLSMALLINT *pcbDriverDesc,
							  SQLWCHAR *szDriverAttributes, SQLSMALLINT cbDrvrAttrMax,
							  SQLSMALLINT *pcbDrvrAttr ) try
{
	if (!hEnv) return SQL_INVALID_HANDLE;
	TRACE ("SQLDriversW");
	GUARD_ENV( hEnv );

	auto *env = (OdbcEnv*)hEnv;
	return wideEnvStrings(env, szDriverDesc, cbDriverDescMax, pcbDriverDesc, szDriverAttributes, cbDrvrAttrMax, pcbDrvrAttr,
		[env, fDirection](SQLCHAR *buf1, SQLSMALLINT size1, SQLSMALLINT *len1, SQLCHAR *buf2, SQLSMALLINT size2, SQLSMALLINT *len2) {
			return env->sqlDrivers(fDirection, buf1, size1, len1, buf2, size2, len2);
		});
}
END_API( hEnv )

///// SQLColAttributeW ///// ODBC 3.0 ///// ISO 92

SQLRETURN SQL_API SQLColAttributeW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
								   SQLUSMALLINT fieldIdentifier, SQLPOINTER characterAttribute,
								   SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
#if !defined(_WIN32) || defined(_WIN64)  // unixODBC declares SQLLEN* on every ABI
								   SQLLEN *numericAttribute )
#else
								   SQLPOINTER numericAttribute )
#endif
try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLColAttributeW");
	GUARD_HSTMT( hStmt );

	return colAttributeW( hStmt, columnNumber, fieldIdentifier, characterAttribute,
						  bufferLength, stringLength, numericAttribute );
}
END_API( hStmt )

///// SQLGetConnectAttrW /////

SQLRETURN SQL_API SQLGetConnectAttrW( SQLHDBC hDbc,
								     SQLINTEGER attribute, SQLPOINTER value,
								     SQLINTEGER bufferLength, SQLINTEGER *stringLength ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetConnectAttrW");
	GUARD_HDBC( hDbc );

	switch ( attribute )
	{
	case SQL_ATTR_CURRENT_CATALOG:
	case SQL_ATTR_TRACEFILE:
	case SQL_ATTR_TRANSLATE_LIB:
		{
			auto *dbc = (OdbcConnection*)hDbc;
			return wideStringResult(dbc, dbc, (SQLWCHAR*)value, bufferLength, stringLength, true,
				[dbc, attribute](SQLCHAR *buf, SQLINTEGER size, SQLINTEGER *len) {
					return dbc->sqlGetConnectAttr(attribute, buf, size, len);
				});
		}
	}

	return ((OdbcConnection*) hDbc)->sqlGetConnectAttr( attribute, value,
														bufferLength, stringLength );
}
END_API( hDbc )

///// SQLGetDescFieldW /////

SQLRETURN SQL_API SQLGetDescFieldW( SQLHDESC hDesc, SQLSMALLINT recNumber,
								   SQLSMALLINT fieldIdentifier, SQLPOINTER value, 
								   SQLINTEGER bufferLength, SQLINTEGER *stringLength ) try
{
	if (!hDesc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDescFieldW");
	GUARD_HDESC( hDesc );

	switch ( fieldIdentifier )
	{
	case SQL_DESC_BASE_COLUMN_NAME:
	case SQL_DESC_BASE_TABLE_NAME:
	case SQL_DESC_CATALOG_NAME:
	case SQL_DESC_LABEL:
	case SQL_DESC_LITERAL_PREFIX:
	case SQL_DESC_LITERAL_SUFFIX:
	case SQL_DESC_LOCAL_TYPE_NAME:
	case SQL_DESC_NAME:
	case SQL_DESC_SCHEMA_NAME:
	case SQL_DESC_TABLE_NAME:
	case SQL_DESC_TYPE_NAME:

		{
			auto *desc = (OdbcDesc*)hDesc;
			return wideStringResult(desc->connection, desc, (SQLWCHAR*)value, bufferLength, stringLength, true,
				[=](SQLCHAR *buf, SQLINTEGER size, SQLINTEGER *len) {
					return desc->sqlGetDescField(recNumber, fieldIdentifier, buf, size, len);
				});
		}
	}

	return ((OdbcDesc*) hDesc)->sqlGetDescField( recNumber, fieldIdentifier,
												value, bufferLength, stringLength );
}
END_API( hDesc )

///// SQLGetDescRecW /////

SQLRETURN SQL_API SQLGetDescRecW( SQLHDESC hDesc,
								 SQLSMALLINT recNumber, SQLWCHAR *name,
								 SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
								 SQLSMALLINT *type, SQLSMALLINT *subType, 
								 SQLLEN     *length, SQLSMALLINT *precision, 
								 SQLSMALLINT *scale, SQLSMALLINT *nullable ) try
{
	if (!hDesc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDescRecW");
	GUARD_HDESC( hDesc );

	auto *desc = (OdbcDesc*)hDesc;
	return wideStringResult(desc->connection, desc, name, bufferLength, stringLength, false,
		[=](SQLCHAR *buf, SQLSMALLINT size, SQLSMALLINT *len) {
			return desc->sqlGetDescRec(recNumber, buf, size, len, type, subType, length, precision, scale, nullable);
		});
}
END_API( hDesc )

///// SQLGetDiagFieldW /////

SQLRETURN SQL_API SQLGetDiagFieldW( SQLSMALLINT handleType, SQLHANDLE handle,
								   SQLSMALLINT recNumber, SQLSMALLINT diagIdentifier,
								   SQLPOINTER diagInfo, SQLSMALLINT bufferLength,
								   SQLSMALLINT *stringLength ) try
{
	if (!handle || !((OdbcObject*)handle)->matchesHandleType(handleType)) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDiagFieldW");
	GUARD_HTYPE( handle, handleType );

	return ((OdbcObject*)handle)->sqlGetDiagField(recNumber, diagIdentifier, diagInfo,
												 bufferLength, stringLength, true);
}
END_API( NULL )

///// SQLGetDiagRecW /////

SQLRETURN SQL_API SQLGetDiagRecW( SQLSMALLINT handleType, SQLHANDLE handle,
								 SQLSMALLINT recNumber, SQLWCHAR *sqlState,
								 SQLINTEGER *nativeError, SQLWCHAR *messageText,
								 SQLSMALLINT bufferLength, SQLSMALLINT *textLength ) try
{
	if (!handle || !((OdbcObject*)handle)->matchesHandleType(handleType)) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDiagRecW");
	GUARD_HTYPE( handle, handleType );

	if (recNumber <= 0 || bufferLength < 0) return SQL_ERROR;
	OdbcError* record = ((OdbcObject*)handle)->diagnosticRecord(recNumber);
	return record ? record->wideRecord(sqlState, nativeError, messageText, bufferLength, textLength)
				  : SQL_NO_DATA;
}
END_API( NULL )

///// SQLGetStmtAttrW /////

SQLRETURN SQL_API SQLGetStmtAttrW( SQLHSTMT hStmt,
								  SQLINTEGER attribute, SQLPOINTER value,
								  SQLINTEGER bufferLength, SQLINTEGER *stringLength ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetStmtAttrW");
	GUARD_HSTMT( hStmt );

	switch ( attribute )
	{
	case SQL_FBGETSTMT_PLAN:
	case SQL_FBGETSTMT_TYPE:
	case SQL_FBGETSTMT_INFO:

		if ( bufferLength <= SQL_LEN_BINARY_ATTR_OFFSET )
			bufferLength = -bufferLength + SQL_LEN_BINARY_ATTR_OFFSET;
		else
		{
			auto *stmt = (OdbcStatement*)hStmt;
			try
			{
				std::vector<SQLCHAR> text(65536);	// more than the server returns
				SQLINTEGER needed = 0;
				const SQLRETURN rc = stmt->sqlGetStmtAttr(attribute, text.data(), (SQLINTEGER)text.size(), &needed);
				if (!SQL_SUCCEEDED(rc)) return rc;
				return returnWideText(stmt->connection->MbsToWcs, stmt, text.data(), (SQLWCHAR*)value,
									  bufferLength, stringLength, true, rc);
			}
			catch (const std::exception&)
			{
				return stmt->sqlReturn(SQL_ERROR, "HY001", "Memory allocation error");
			}
		}
	}

	return ((OdbcStatement*) hStmt)->sqlGetStmtAttr( attribute, value,
													bufferLength, stringLength );
}
END_API( hStmt )

///// SQLSetConnectAttrW /////

SQLRETURN SQL_API SQLSetConnectAttrW( SQLHDBC hDbc, SQLINTEGER attribute,
									 SQLPOINTER value, SQLINTEGER stringLength ) try
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetConnectAttrW");
	GUARD_HDBC( hDbc );

	switch ( attribute )
	{
	case SQL_ATTR_CURRENT_CATALOG:
	case SQL_ATTR_TRACEFILE:
	case SQL_ATTR_TRANSLATE_LIB:

		{
			auto* dbc = (OdbcConnection*)hDbc;
			std::vector<SQLCHAR> bytes;
			if (attributeInput(dbc, value, stringLength, bytes) != SQL_SUCCESS) return SQL_ERROR;
			return dbc->sqlSetConnectAttr(attribute, bytes.data(), (SQLINTEGER)bytes.size() - 1);
		}
	}

	if ( stringLength <= SQL_LEN_BINARY_ATTR_OFFSET )
		stringLength = -stringLength + SQL_LEN_BINARY_ATTR_OFFSET;

	return ((OdbcConnection*) hDbc)->sqlSetConnectAttr( attribute, value, stringLength );
}
END_API( hDbc )

///// SQLSetDescFieldW /////

SQLRETURN SQL_API SQLSetDescFieldW( SQLHDESC hDesc,
								   SQLSMALLINT recNumber, SQLSMALLINT fieldIdentifier,
								   SQLPOINTER value, SQLINTEGER bufferLength ) try
{
	if (!hDesc) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetDescFieldW");
	GUARD_HDESC( hDesc );

	switch ( fieldIdentifier )
	{
	case SQL_DESC_BASE_COLUMN_NAME:
	case SQL_DESC_BASE_TABLE_NAME:
	case SQL_DESC_CATALOG_NAME:
	case SQL_DESC_LABEL:
	case SQL_DESC_LITERAL_PREFIX:
	case SQL_DESC_LITERAL_SUFFIX:
	case SQL_DESC_LOCAL_TYPE_NAME:
	case SQL_DESC_NAME:
	case SQL_DESC_SCHEMA_NAME:
	case SQL_DESC_TABLE_NAME:
	case SQL_DESC_TYPE_NAME:

		{
			auto* desc = (OdbcDesc*)hDesc;
			std::vector<SQLCHAR> bytes;
			if (attributeInput(desc, value, bufferLength, bytes) != SQL_SUCCESS) return SQL_ERROR;
			return desc->sqlSetDescField(recNumber, fieldIdentifier, bytes.data(), (SQLINTEGER)bytes.size() - 1);
		}
	}

	return ((OdbcDesc*) hDesc)->sqlSetDescField( recNumber, fieldIdentifier,
												value, bufferLength );
}
END_API( hDesc )

///// SQLSetStmtAttrW /////

SQLRETURN SQL_API SQLSetStmtAttrW( SQLHSTMT hStmt, SQLINTEGER attribute,
								  SQLPOINTER value, SQLINTEGER stringLength ) try
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetStmtAttrW");
	GUARD_HSTMT( hStmt );

	return ((OdbcStatement*) hStmt)->sqlSetStmtAttr( attribute, value, stringLength );
}
END_API( hStmt )
