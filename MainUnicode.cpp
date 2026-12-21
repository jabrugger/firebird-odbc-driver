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

#define GETCONNECT_STMT( hStmt ) (((OdbcStatement*)hStmt)->connection)
#define GETCONNECT_DESC( hDesc ) (((OdbcDesc*)hDesc)->connection)
#define GETCONNECT_HNDL( hObjt ) (((OdbcObject*)hObjt)->getConnection())

extern FILE	*logFile;
using namespace OdbcJdbcLibrary;

#ifdef _WINDOWS
extern UINT codePage; // from Main.cpp
#endif

template <typename TypeRealLen = SQLSMALLINT>
class ConvertingString
{
	enum typestring { NONE, WIDECHARS, BYTESCHARS };

	SQLCHAR		*byteString;
	SQLWCHAR	*unicodeString;
	TypeRealLen	*realLength;
	int			lengthString;
	typestring	isWhy;
	bool		returnCountOfBytes;
	OdbcConnection *connection;
	
public:
	void setConnection( OdbcConnection *connect )
	{
		connection = connect;
	}

	ConvertingString() 
	{
		isWhy = NONE;
		returnCountOfBytes = true;
		unicodeString = NULL;
		byteString = NULL;
		realLength = NULL;
		lengthString = 0;
		connection = NULL;
	}

	ConvertingString( int length, SQLWCHAR *wcString, TypeRealLen *pLength = NULL, bool retCountOfBytes = true )
	{
		connection = NULL;
		realLength = pLength;
		returnCountOfBytes = retCountOfBytes;

		if ( wcString )
		{
			isWhy = BYTESCHARS;
			unicodeString = wcString;
			if ( length == SQL_NTS )
				lengthString = 0;
			else if ( retCountOfBytes )
				lengthString = length / sizeof(wchar_t);
			else
				lengthString = length;
		}
		else
			isWhy = NONE;

		Alloc();
	}

	ConvertingString( OdbcConnection *connect, SQLWCHAR *wcString, int length )
	{
		connection = connect;
		realLength = NULL;
		unicodeString = NULL;
		returnCountOfBytes = true;
		isWhy = BYTESCHARS;

		if ( wcString )
			convUnicodeToString( wcString, length );
		else
		{
			byteString = NULL;
			lengthString = 0;
		}
	}

	operator SQLCHAR*()	{ return byteString; }
	int getLength() { return lengthString; }

	~ConvertingString() 
	{
		switch ( isWhy )
		{
		case BYTESCHARS:

			if ( unicodeString )
			{
				size_t len;

				if ( connection )
					len = connection->MbsToWcs( (wchar_t*)unicodeString, (const char*)byteString, lengthString );
				else
				{
#ifdef _WINDOWS
					len = MultiByteToWideChar( codePage, 0, (const char*)byteString, -1,
											  unicodeString, lengthString );
					if ( len > 0 )
						len--;
#else
					len = mbstowcs( (wchar_t*)unicodeString, (const char*)byteString, lengthString );
#endif
				}

				if ( len > 0 )
				{
					*(LPWSTR)(unicodeString + len) = L'\0';

					if ( realLength )
					{
						if ( returnCountOfBytes )
							*realLength = (TypeRealLen)( len * 2 );
						else
							*realLength = (TypeRealLen)len;
					}
				}
			}

			delete[] byteString;
			break;

		case NONE:
			if ( realLength && returnCountOfBytes )
				*realLength *= 2;
			break;
		}
	}

	SQLCHAR * convUnicodeToString( SQLWCHAR *wcString, int length )
	{
		size_t bytesNeeded;
		wchar_t *ptEndWC = NULL;
		wchar_t saveWC;

		if ( length == SQL_NTS )
			length = (int)wcslen( (const wchar_t*)wcString );
		else if ( wcString[length] != L'\0' )
		{
			ptEndWC = (wchar_t*)&wcString[length];
			saveWC = *ptEndWC;
			*ptEndWC = L'\0';
		}

		if ( connection )
			bytesNeeded = connection->WcsToMbs( NULL, (const wchar_t*)wcString, length );
		else
		{
#ifdef _WINDOWS
			bytesNeeded = WideCharToMultiByte( codePage, (DWORD)0, wcString, length, NULL, (int)0, NULL, NULL );
#else
			bytesNeeded = wcstombs( NULL, (const wchar_t*)wcString, length );
#endif
		}

		byteString = new SQLCHAR[ bytesNeeded + 2 ];

		if ( connection )
			bytesNeeded = connection->WcsToMbs( (char *)byteString, (const wchar_t*)wcString, bytesNeeded );
		else
		{
#ifdef _WINDOWS
			bytesNeeded = WideCharToMultiByte( codePage, 0, wcString, length, (LPSTR)byteString, (int)bytesNeeded, NULL, NULL );
#else
			bytesNeeded = wcstombs( (char *)byteString, (const wchar_t*)wcString, bytesNeeded );
#endif
		}

		byteString[ bytesNeeded ] = '\0';
		lengthString = (int)bytesNeeded;

		if ( ptEndWC )
			*ptEndWC = saveWC;

		return byteString;
	}

protected:
	void Alloc()
	{
		switch ( isWhy )
		{
		case BYTESCHARS:
			if ( lengthString )
			{
				byteString = new SQLCHAR[ lengthString + 2 ];
				memset(byteString, 0, lengthString + 2); 
			}
			else
				byteString = NULL;
			break;

		case NONE:
			unicodeString = NULL;
			byteString = NULL;
			lengthString = 0;
			break;
		}
	}
};

///// SQLColAttributesW /////	ODBC 1.0	///// Deprecated

SQLRETURN SQL_API SQLColAttributesW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
								    SQLUSMALLINT fieldIdentifier, SQLPOINTER characterAttribute,
								    SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
								    SQLLEN *numericAttribute )
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE("SQLColAttributesW");
	GUARD_HSTMT( hStmt );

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

		if ( bufferLength > 0 )
		{
			ConvertingString<> CharacterAttribute( bufferLength,
														(SQLWCHAR *)characterAttribute, stringLength );
			CharacterAttribute.setConnection( GETCONNECT_STMT( hStmt ) );

			return ((OdbcStatement*) hStmt)->sqlColAttribute( columnNumber, fieldIdentifier,
											(SQLPOINTER)(SQLCHAR*)CharacterAttribute, CharacterAttribute.getLength(),
											stringLength, numericAttribute );
		}
	}

	return ((OdbcStatement*) hStmt)->sqlColAttribute( columnNumber, fieldIdentifier,
													characterAttribute, bufferLength,
													stringLength, numericAttribute );
}

// Connection and metadata calls may receive read-only, unterminated SQLWCHAR spans.
// The underlying converter expects a terminated native wchar_t string.
static SQLRETURN connectionInput(OdbcConnection* dbc, const SQLWCHAR* src, SQLSMALLINT length,
								 std::vector<SQLCHAR>& bytes, OdbcObject* owner = nullptr) try
{
	if (!owner) owner = dbc;
	if (length < 0 && length != SQL_NTS)
		return owner->sqlReturn(SQL_ERROR, "HY090", "Invalid string length");
	if (!src) return SQL_SUCCESS;
	size_t count = 0;
	while ((length == SQL_NTS || count < (size_t)length) && src[count]) ++count;
	std::vector<wchar_t> input(src, src + count);
	input.push_back(0);
	const size_t required = dbc->WcsToMbs(nullptr, input.data(), count);
	if (required > SHRT_MAX)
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
						      SQLWCHAR *authentication, SQLSMALLINT nameLength3 )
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

///// SQLDescribeColW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLDescribeColW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
							      SQLWCHAR *columnName, SQLSMALLINT bufferLength,
								  SQLSMALLINT *nameLength, SQLSMALLINT *dataType, 
								  SQLULEN *columnSize, SQLSMALLINT *decimalDigits,
								  SQLSMALLINT *nullable )
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLDescribeColW");
	GUARD_HSTMT( hStmt );

	ConvertingString<> ColumnName( bufferLength, columnName, nameLength, false );
	ColumnName.setConnection( GETCONNECT_STMT( hStmt ) );

	return ((OdbcStatement*) hStmt)->sqlDescribeCol( columnNumber,
													ColumnName, ColumnName.getLength(),
													nameLength, dataType, columnSize,
													decimalDigits, nullable );
}

///// SQLErrorW /////	ODBC 1.0	///// Deprecated

SQLRETURN SQL_API SQLErrorW( SQLHENV hEnv,
							SQLHDBC hDbc, SQLHSTMT hStmt,
							SQLWCHAR *sqlState, SQLINTEGER *nativeErrorCode,
							SQLWCHAR *msgBuffer, SQLSMALLINT msgBufferLength,
							SQLSMALLINT *msgLength )
{
	if (!hEnv && !hDbc && !hStmt) return SQL_INVALID_HANDLE;
	TRACE("SQLErrorW");

	ConvertingString<> State( 12, sqlState );
	ConvertingString<> Buffer( msgBufferLength, msgBuffer, msgLength, false );

	if ( hStmt )
	{
		GUARD_HSTMT( hStmt );
		Buffer.setConnection( GETCONNECT_STMT( hStmt ) );
		return ((OdbcStatement*)hStmt)->sqlError( State, nativeErrorCode, Buffer,
												 Buffer.getLength(), msgLength );
	}
	if ( hDbc )
	{
		GUARD_HDBC( hDbc );
		Buffer.setConnection( (OdbcConnection*)hDbc );
		return ((OdbcConnection*)hDbc)->sqlError( State, nativeErrorCode, Buffer,
												 Buffer.getLength(), msgLength );
	}
	if ( hEnv )
		return ((OdbcEnv*)hEnv)->sqlError( State, nativeErrorCode, Buffer,
										  Buffer.getLength(), msgLength );

	return SQL_ERROR;
}

///// SQLExecDirectW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLExecDirectW( SQLHSTMT hStmt, SQLWCHAR *statementText, SQLINTEGER textLength )
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLExecDirectW");
	GUARD_HSTMT( hStmt );

	ConvertingString<> StatementText( GETCONNECT_STMT( hStmt ), statementText, textLength );

	return ((OdbcStatement*) hStmt)->sqlExecDirect( StatementText, StatementText.getLength() );
}

// Convert the full value before truncating. The narrow and wide lengths
// can differ, and the caller must get the required length even on 01004.
template<typename Length, typename Getter>
static SQLRETURN wideStringResult(OdbcConnection *dbc, OdbcObject *owner,
	SQLWCHAR *out, int capacity, Length *length, bool bytes, Getter get)
{
	if (capacity < 0)
		return owner->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");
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
		std::vector<wchar_t> wide(text.size() + 1);
		const size_t converted = dbc->MbsToWcs(wide.data(), (const char*)text.data(), text.size());
		if (converted == (size_t)-1)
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

///// SQLGetCursorNameW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLGetCursorNameW( SQLHSTMT hStmt, SQLWCHAR *cursorName,
									SQLSMALLINT bufferLength,  SQLSMALLINT *nameLength )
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

///// SQLPrepareW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLPrepareW( SQLHSTMT hStmt,
							 SQLWCHAR *statementText, SQLINTEGER textLength )
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLPrepareW");
	GUARD_HSTMT( hStmt );

	ConvertingString<> StatementText( GETCONNECT_STMT( hStmt ), statementText, textLength );
	
	return ((OdbcStatement*) hStmt)->sqlPrepare( StatementText, StatementText.getLength() );
}

///// SQLSetCursorNameW /////	ODBC 1.0	///// ISO 92

SQLRETURN SQL_API SQLSetCursorNameW( SQLHSTMT hStmt, SQLWCHAR *cursorName,
									SQLSMALLINT nameLength )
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

///// SQLColumnsW /////

SQLRETURN SQL_API SQLColumnsW( SQLHSTMT hStmt,
							  SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
							  SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
							  SQLWCHAR *tableName, SQLSMALLINT nameLength3,
							  SQLWCHAR *columnName, SQLSMALLINT nameLength4 )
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

///// SQLDriverConnectW /////

SQLRETURN SQL_API SQLDriverConnectW( SQLHDBC hDbc, SQLHWND hWnd, SQLWCHAR *szConnStrIn,
								 	SQLSMALLINT cbConnStrIn, SQLWCHAR *szConnStrOut,
									SQLSMALLINT cbConnStrOutMax, SQLSMALLINT *pcbConnStrOut,
									SQLUSMALLINT fDriverCompletion )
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

///// SQLGetConnectOptionW /////  Level 1	///// Deprecated

SQLRETURN SQL_API SQLGetConnectOptionW( SQLHDBC hDbc, SQLUSMALLINT option, SQLPOINTER value )
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetConnectOptionW");
	GUARD_HDBC( hDbc );

	int bufferLength;

	switch ( option )
	{
	case SQL_ATTR_CURRENT_CATALOG:
	case SQL_ATTR_TRACEFILE:
	case SQL_ATTR_TRANSLATE_LIB:
		{
			bufferLength = SQL_MAX_OPTION_STRING_LENGTH;

			ConvertingString<> ConnStrOut( bufferLength, (SQLWCHAR *)value );
			ConnStrOut.setConnection( (OdbcConnection*)hDbc );

			return ((OdbcConnection*) hDbc)->sqlGetConnectAttr( option,
													ConnStrOut, ConnStrOut.getLength(), NULL );
		}
	default:
		bufferLength = 0;
	}

	return ((OdbcConnection*) hDbc)->sqlGetConnectAttr( option, value, bufferLength, NULL);
}

///// SQLGetInfoW /////

SQLRETURN SQL_API SQLGetInfoW( SQLHDBC hDbc, SQLUSMALLINT infoType, SQLPOINTER infoValue,
							  SQLSMALLINT bufferLength, SQLSMALLINT *stringLength )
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

///// SQLGetTypeInfoW /////

SQLRETURN SQL_API SQLGetTypeInfoW( SQLHSTMT hStmt, SQLSMALLINT dataType )
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetTypeInfoW");
	GUARD_HSTMT( hStmt );

	return ((OdbcStatement*) hStmt)->sqlGetTypeInfo( dataType );
}

///// SQLSetConnectOptionW /////  Level 1	///// Deprecated

SQLRETURN SQL_API SQLSetConnectOptionW( SQLHDBC hDbc, SQLUSMALLINT option, SQLULEN value )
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
			SQLINTEGER bufferLength = SQL_MAX_OPTION_STRING_LENGTH;

			ConvertingString<> Value( (OdbcConnection*)hDbc, (SQLWCHAR *)value, bufferLength );

			return ((OdbcConnection*) hDbc)->sqlSetConnectAttr( option, 
												(SQLPOINTER)(SQLCHAR*)Value, Value.getLength() );
		}
	}

	return ((OdbcConnection*) hDbc)->sqlSetConnectAttr( option, (SQLPOINTER)value, 0 );
}


///// SQLSpecialColumnsW /////

SQLRETURN SQL_API SQLSpecialColumnsW( SQLHSTMT hStmt, SQLUSMALLINT identifierType,
									 SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
									 SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
									 SQLWCHAR *tableName, SQLSMALLINT nameLength3,
									 SQLUSMALLINT scope, SQLUSMALLINT nullable )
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

///// SQLStatisticsW /////

SQLRETURN SQL_API SQLStatisticsW( SQLHSTMT hStmt,
								 SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
								 SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
								 SQLWCHAR *tableName, SQLSMALLINT nameLength3,
								 SQLUSMALLINT unique, SQLUSMALLINT reserved )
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

///// SQLTablesW /////

SQLRETURN SQL_API SQLTablesW( SQLHSTMT hStmt,
							 SQLWCHAR *catalogName, SQLSMALLINT nameLength1,
							 SQLWCHAR *schemaName, SQLSMALLINT nameLength2,
							 SQLWCHAR *tableName, SQLSMALLINT nameLength3,
							 SQLWCHAR *tableType, SQLSMALLINT nameLength4 )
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

///// SQLBrowseConnectW /////

SQLRETURN SQL_API SQLBrowseConnectW( SQLHDBC hDbc,
									SQLWCHAR *szConnStrIn, SQLSMALLINT cbConnStrIn,
									SQLWCHAR *szConnStrOut, SQLSMALLINT cbConnStrOutMax,
									SQLSMALLINT *pcbConnStrOut )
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

///// SQLDataSourcesW /////

SQLRETURN SQL_API SQLDataSourcesW( SQLHENV hEnv,
								  SQLUSMALLINT direction, SQLWCHAR *serverName,
								  SQLSMALLINT bufferLength1, SQLSMALLINT *nameLength1,
								  SQLWCHAR *description, SQLSMALLINT bufferLength2,
								  SQLSMALLINT *nameLength2 )
{
	if (!hEnv) return SQL_INVALID_HANDLE;
	TRACE ("SQLDataSourcesW");
	GUARD_ENV( hEnv );

	ConvertingString<> ServerName( bufferLength1, serverName, nameLength1 );
	ConvertingString<> Description( bufferLength2, description, nameLength2 );

	return ((OdbcEnv*)hEnv)->sqlDataSources( direction, ServerName,
											ServerName.getLength(), nameLength1, Description,
											Description.getLength(), nameLength2 );
}

///// SQLForeignKeysW /////

SQLRETURN SQL_API SQLForeignKeysW( SQLHSTMT hStmt,
								  SQLWCHAR *szPkCatalogName, SQLSMALLINT cbPkCatalogName,
								  SQLWCHAR *szPkSchemaName, SQLSMALLINT cbPkSchemaName,
								  SQLWCHAR *szPkTableName, SQLSMALLINT cbPkTableName,
								  SQLWCHAR *szFkCatalogName, SQLSMALLINT cbFkCatalogName,
								  SQLWCHAR *szFkSchemaName, SQLSMALLINT cbFkSchemaName,
								  SQLWCHAR *szFkTableName, SQLSMALLINT cbFkTableName )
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

///// SQLNativeSqlW /////

SQLRETURN SQL_API SQLNativeSqlW( SQLHDBC hDbc,
								SQLWCHAR *szSqlStrIn, SQLINTEGER cbSqlStrIn,
								SQLWCHAR *szSqlStr, SQLINTEGER cbSqlStrMax,
								SQLINTEGER *pcbSqlStr )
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
		std::vector<SQLCHAR> native(used + 4097);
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

///// SQLPrimaryKeysW /////

SQLRETURN SQL_API SQLPrimaryKeysW( SQLHSTMT hStmt, 
								  SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
								  SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
								  SQLWCHAR *szTableName, SQLSMALLINT cbTableName )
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

///// SQLProcedureColumnsW /////

SQLRETURN SQL_API SQLProcedureColumnsW( SQLHSTMT hStmt,
									   SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
									   SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
									   SQLWCHAR *szProcName, SQLSMALLINT cbProcName,
									   SQLWCHAR *szColumnName, SQLSMALLINT cbColumnName )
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

///// SQLProceduresW /////

SQLRETURN SQL_API SQLProceduresW( SQLHSTMT hStmt,
								 SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
								 SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
								 SQLWCHAR *szProcName, SQLSMALLINT cbProcName )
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

///// SQLTablePrivilegesW /////

SQLRETURN SQL_API SQLTablePrivilegesW( SQLHSTMT hStmt,
									  SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
									  SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
									  SQLWCHAR *szTableName, SQLSMALLINT cbTableName )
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

///// SQLColumnPrivilegesW /////

SQLRETURN SQL_API SQLColumnPrivilegesW( SQLHSTMT hStmt,
									   SQLWCHAR *szCatalogName, SQLSMALLINT cbCatalogName,
									   SQLWCHAR *szSchemaName, SQLSMALLINT cbSchemaName,
									   SQLWCHAR *szTableName, SQLSMALLINT cbTableName,
									   SQLWCHAR *szColumnName, SQLSMALLINT cbColumnName )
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

///// SQLDriversW /////

SQLRETURN SQL_API SQLDriversW( SQLHENV hEnv, SQLUSMALLINT fDirection,
							  SQLWCHAR *szDriverDesc, SQLSMALLINT cbDriverDescMax,
							  SQLSMALLINT *pcbDriverDesc,
							  SQLWCHAR *szDriverAttributes, SQLSMALLINT cbDrvrAttrMax,
							  SQLSMALLINT *pcbDrvrAttr )
{
	if (!hEnv) return SQL_INVALID_HANDLE;
	TRACE ("SQLDriversW");
	GUARD_ENV( hEnv );

	ConvertingString<> DriverDesc( cbDriverDescMax, szDriverDesc, pcbDriverDesc );
	ConvertingString<> DriverAttributes( cbDrvrAttrMax, szDriverAttributes, pcbDrvrAttr );

	return ((OdbcEnv*) hEnv)->sqlDrivers( fDirection, DriverDesc, DriverDesc.getLength(),
										pcbDriverDesc, DriverAttributes, DriverAttributes.getLength(),
										pcbDrvrAttr );
}

///// SQLColAttributeW ///// ODBC 3.0 ///// ISO 92

SQLRETURN SQL_API SQLColAttributeW( SQLHSTMT hStmt, SQLUSMALLINT columnNumber,
								   SQLUSMALLINT fieldIdentifier, SQLPOINTER characterAttribute,
								   SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
#ifdef _WIN64
								   SQLLEN *numericAttribute )
#else
								   SQLPOINTER numericAttribute )
#endif
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLColAttributeW");
	GUARD_HSTMT( hStmt );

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

		if ( bufferLength > 0 )
		{
			ConvertingString<> CharacterAttribute( bufferLength, 
									(SQLWCHAR *)characterAttribute, stringLength );
			CharacterAttribute.setConnection( GETCONNECT_STMT( hStmt ) );

			return ((OdbcStatement*)hStmt)->sqlColAttribute( columnNumber, fieldIdentifier,
								(SQLPOINTER)(SQLCHAR*)CharacterAttribute, CharacterAttribute.getLength(),
								stringLength, numericAttribute );
		}
	}

	return ((OdbcStatement*)hStmt)->sqlColAttribute( columnNumber, fieldIdentifier,
													characterAttribute, bufferLength,
													stringLength, numericAttribute );
}

///// SQLGetConnectAttrW /////

SQLRETURN SQL_API SQLGetConnectAttrW( SQLHDBC hDbc,
								     SQLINTEGER attribute, SQLPOINTER value,
								     SQLINTEGER bufferLength, SQLINTEGER *stringLength )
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

///// SQLGetDescFieldW /////

SQLRETURN SQL_API SQLGetDescFieldW( SQLHDESC hDesc, SQLSMALLINT recNumber,
								   SQLSMALLINT fieldIdentifier, SQLPOINTER value, 
								   SQLINTEGER bufferLength, SQLINTEGER *stringLength )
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

		if ( bufferLength > 0 || bufferLength == SQL_NTS )
		{
			bool isByte = !( bufferLength % 2 );

			ConvertingString<SQLINTEGER> Value( bufferLength, (SQLWCHAR *)value, stringLength );
			Value.setConnection( GETCONNECT_DESC( hDesc ) );

			return ((OdbcDesc*) hDesc)->sqlGetDescField( recNumber, fieldIdentifier,
											(SQLPOINTER)(SQLCHAR*)Value, Value.getLength(), stringLength );
		}
	}

	return ((OdbcDesc*) hDesc)->sqlGetDescField( recNumber, fieldIdentifier,
												value, bufferLength, stringLength );
}

///// SQLGetDescRecW /////

SQLRETURN SQL_API SQLGetDescRecW( SQLHDESC hDesc,
								 SQLSMALLINT recNumber, SQLWCHAR *name,
								 SQLSMALLINT bufferLength, SQLSMALLINT *stringLength,
								 SQLSMALLINT *type, SQLSMALLINT *subType, 
								 SQLLEN     *length, SQLSMALLINT *precision, 
								 SQLSMALLINT *scale, SQLSMALLINT *nullable )
{
	if (!hDesc) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDescRecW");
	GUARD_HDESC( hDesc );

	ConvertingString<> Name( bufferLength, name, stringLength );
	Name.setConnection( GETCONNECT_DESC( hDesc ) );

	return ((OdbcDesc*) hDesc)->sqlGetDescRec( recNumber, Name, Name.getLength(),
											  stringLength, type, subType, 
											  length, precision, scale, nullable );
}

///// SQLGetDiagFieldW /////

SQLRETURN SQL_API SQLGetDiagFieldW( SQLSMALLINT handleType, SQLHANDLE handle,
								   SQLSMALLINT recNumber, SQLSMALLINT diagIdentifier,
								   SQLPOINTER diagInfo, SQLSMALLINT bufferLength,
								   SQLSMALLINT *stringLength )
{
	if (!handle) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDiagFieldW");
	GUARD_HTYPE( handle, handleType );

	switch ( diagIdentifier )
	{
	case SQL_DIAG_DYNAMIC_FUNCTION:
	case SQL_DIAG_CLASS_ORIGIN:
	case SQL_DIAG_CONNECTION_NAME:
	case SQL_DIAG_MESSAGE_TEXT:
	case SQL_DIAG_SERVER_NAME:
	case SQL_DIAG_SQLSTATE:
	case SQL_DIAG_SUBCLASS_ORIGIN:

		if ( bufferLength > 0 || bufferLength == SQL_NTS )
		{
			ConvertingString<> DiagInfo( bufferLength, (SQLWCHAR *)diagInfo, stringLength );
			DiagInfo.setConnection( GETCONNECT_HNDL( handle ) );

			return ((OdbcObject*) handle)->sqlGetDiagField( recNumber, diagIdentifier,
											(SQLPOINTER)(SQLCHAR*)DiagInfo, DiagInfo.getLength(), stringLength );
		}
	}

	return ((OdbcObject*) handle)->sqlGetDiagField( recNumber, diagIdentifier,
												diagInfo, bufferLength, stringLength );
}

///// SQLGetDiagRecW /////

SQLRETURN SQL_API SQLGetDiagRecW( SQLSMALLINT handleType, SQLHANDLE handle,
								 SQLSMALLINT recNumber, SQLWCHAR *sqlState,
								 SQLINTEGER *nativeError, SQLWCHAR *messageText,
								 SQLSMALLINT bufferLength, SQLSMALLINT *textLength )
{
	if (!handle) return SQL_INVALID_HANDLE;
	TRACE ("SQLGetDiagRecW");
	GUARD_HTYPE( handle, handleType );

	ConvertingString<> State( 12, sqlState );
// MSDN
// DOC: ODBC Spec Incorrectly says SQLGetDiagRecW Takes in Bufferlength as the Number of Bytes
// PSS ID Number: 243526
// Article Last Modified on 8/23/2001

// should be Number of Bytes!!!
// however ODBC.DLL wait Number of Character
	bool isByte = false;
	ConvertingString<> MessageText( bufferLength, messageText, textLength, isByte );
	MessageText.setConnection( GETCONNECT_HNDL( handle ) );

	return ((OdbcObject*) handle)->sqlGetDiagRec( handleType, recNumber, State,
												 nativeError, MessageText,
												 MessageText.getLength(), textLength );
}

///// SQLGetStmtAttrW /////

SQLRETURN SQL_API SQLGetStmtAttrW( SQLHSTMT hStmt,
								  SQLINTEGER attribute, SQLPOINTER value,
								  SQLINTEGER bufferLength, SQLINTEGER *stringLength )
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
		else if ( bufferLength > 0 || bufferLength == SQL_NTS )
		{
			ConvertingString<SQLINTEGER> Value( bufferLength, (SQLWCHAR *)value, stringLength );
			Value.setConnection( GETCONNECT_STMT( hStmt ) );

			return ((OdbcStatement*) hStmt)->sqlGetStmtAttr( attribute,
											(SQLPOINTER)(SQLCHAR*)Value, Value.getLength(), stringLength );
		}
	}

	return ((OdbcStatement*) hStmt)->sqlGetStmtAttr( attribute, value,
													bufferLength, stringLength );
}

///// SQLSetConnectAttrW /////

SQLRETURN SQL_API SQLSetConnectAttrW( SQLHDBC hDbc, SQLINTEGER attribute,
									 SQLPOINTER value, SQLINTEGER stringLength )
{
	if (!hDbc) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetConnectAttrW");
	GUARD_HDBC( hDbc );

	switch ( attribute )
	{
	case SQL_ATTR_CURRENT_CATALOG:
	case SQL_ATTR_TRACEFILE:
	case SQL_ATTR_TRANSLATE_LIB:

		if ( stringLength > 0 || stringLength == SQL_NTS )
		{
			ConvertingString<> Value( (OdbcConnection*)hDbc, (SQLWCHAR *)value, stringLength );

			return ((OdbcConnection*) hDbc)->sqlSetConnectAttr( attribute,
														(SQLPOINTER)(SQLCHAR*)Value, Value.getLength() );
		}
	}

	if ( stringLength <= SQL_LEN_BINARY_ATTR_OFFSET )
		stringLength = -stringLength + SQL_LEN_BINARY_ATTR_OFFSET;

	return ((OdbcConnection*) hDbc)->sqlSetConnectAttr( attribute, value, stringLength );
}

///// SQLSetDescFieldW /////

SQLRETURN SQL_API SQLSetDescFieldW( SQLHDESC hDesc,
								   SQLSMALLINT recNumber, SQLSMALLINT fieldIdentifier,
								   SQLPOINTER value, SQLINTEGER bufferLength )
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

		if ( bufferLength > 0 || bufferLength == SQL_NTS )
		{
			int len;
			
			if ( bufferLength == SQL_NTS )
				len = (int)wcslen( (const wchar_t*)value );
			else
				len = bufferLength / sizeof(wchar_t);

			ConvertingString<> Value( GETCONNECT_DESC( hDesc ), (SQLWCHAR *)value, len );

			return ((OdbcDesc*) hDesc)->sqlSetDescField( recNumber, fieldIdentifier,
													(SQLPOINTER)(SQLCHAR*)Value, Value.getLength() );
		}
	}

	return ((OdbcDesc*) hDesc)->sqlSetDescField( recNumber, fieldIdentifier,
												value, bufferLength );
}

///// SQLSetStmtAttrW /////

SQLRETURN SQL_API SQLSetStmtAttrW( SQLHSTMT hStmt, SQLINTEGER attribute,
								  SQLPOINTER value, SQLINTEGER stringLength )
{
	if (!hStmt) return SQL_INVALID_HANDLE;
	TRACE ("SQLSetStmtAttrW");
	GUARD_HSTMT( hStmt );

	return ((OdbcStatement*) hStmt)->sqlSetStmtAttr( attribute, value, stringLength );
}
