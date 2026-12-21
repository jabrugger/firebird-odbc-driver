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
 *  The Original Code was created by James A. Starkey for IBPhoenix.
 *
 *  Copyright (c) 1999, 2000, 2001 James A. Starkey
 *  All Rights Reserved.
 */

// OdbcObject.cpp: implementation of the OdbcObject class.
//
//////////////////////////////////////////////////////////////////////

#include <stdio.h>
#include <string.h>
#include "OdbcJdbc.h"
#include "OdbcEnv.h"
#include "OdbcConnection.h"
#include "OdbcStatement.h"
#include "OdbcObject.h"
#include "OdbcError.h"
#include "IscDbc/SQLException.h"

namespace OdbcJdbcLibrary {

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

OdbcObject::OdbcObject()
{
	next = NULL; // NOMEY
	errors = NULL;
	infoPosted = false;
	sqlDiagCursorRowCount = 0;			// SQL_DIAG_CURSOR_ROW_COUNT 
	sqlDiagDynamicFunction = NULL;		// SQL_DIAG_DYNAMIC_FUNCTION 
	sqlDiagDynamicFunctionCode = 0;		// SQL_DIAG_DYNAMIC_FUNCTION_CODE
	sqlDiagNumber = 0;					// SQL_DIAG_NUMBER 
	sqlDiagReturnCode = SQL_SUCCESS;	// SQL_DIAG_RETURNCODE
	sqlDiagRowCount = 0;				// SQL_DIAG_ROW_COUNT
}

OdbcObject::~OdbcObject()
{
	clearErrors();
}

SQLRETURN OdbcObject::returnStringInfo(SQLPOINTER ptr, SQLSMALLINT capacity, SQLSMALLINT *length, const char *value)
{
	SQLINTEGER required = 0;
	SQLRETURN result = returnStringInfo(ptr, capacity, &required, value);
	if (length) *length = (SQLSMALLINT)required;
	return result;
}

SQLRETURN OdbcObject::returnStringInfo(SQLPOINTER ptr, SQLINTEGER capacity, SQLINTEGER *length, const char *value)
{
	if (capacity < 0)
		return sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");
	const SQLINTEGER required = (SQLINTEGER)strlen(value);
	if (length) *length = required;
	if (!ptr) return sqlSuccess();
	if (capacity)
	{
		const SQLINTEGER copied = required < capacity ? required : capacity - 1;
		memcpy(ptr, value, copied);
		((char*)ptr)[copied] = 0;
	}
	if (required >= capacity)
		return sqlReturn(SQL_SUCCESS_WITH_INFO, "01004", "String data, right truncated");
	return sqlSuccess();
}

int OdbcObject::sqlReturn(int code, const char * state, const char *text, int nativeCode)
{
	postError (new OdbcError (nativeCode, state, text));
	sqlDiagReturnCode = (SQLRETURN)code;

	return code;
}

int OdbcObject::sqlSuccess()
{
	if (infoPosted)
		return SQL_SUCCESS_WITH_INFO;

	return SQL_SUCCESS;
}

SQLRETURN OdbcObject::allocHandle(int handleType, SQLHANDLE * outputHandle)
{
	*outputHandle = (SQLHANDLE)NULL;

	return sqlReturn (SQL_ERROR, "HY092", "Invalid attribute/option identifier");
}

void OdbcObject::notYetImplemented(const char * msg)
{
}

int OdbcObject::stringLength(const SQLCHAR *string, int givenLength)
{
	if (!string)
		return 0;

	if (givenLength == SQL_NTS)
		return (int)strlen ((char*) string);

	return givenLength;
}

// Return "true" on overflow

bool OdbcObject::setString(const SQLCHAR * string, int stringLength, SQLCHAR * target, int targetSize, SQLSMALLINT * targetLength)
{
	--targetSize;

	if (targetLength)
		*targetLength = stringLength;

	if (target)
		{
		if (stringLength <= targetSize)
			{
			memcpy (target, string, stringLength);
			target [stringLength] = 0;
			return false;
			}

		memcpy (target, string, targetSize);
		target [targetSize] = 0;
		postError (new OdbcError (0, "01004", "String data, right truncated"));
		}

	return true;
}

bool OdbcObject::setString(const char * string, SQLCHAR *target, int targetSize, SQLSMALLINT * targetLength)
{
	return setString ((SQLCHAR*) string, (int)strlen (string), target, targetSize, targetLength);
}

bool OdbcObject::appendString(const char * string, int stringLength, SQLCHAR * target, int targetSize, SQLSMALLINT * targetLength)
{
	--targetSize;
    int length = *targetLength;
	*targetLength += stringLength;
	int l = targetSize - length;

	if (stringLength <= l)
		{
		memcpy (target + length, string, stringLength);
		target [length + stringLength] = 0;
		return false;
		}

	if (l > 0)
		memcpy (target, string, targetSize - length);

	target [targetSize] = 0;

	return true;
}

SQLRETURN OdbcObject::sqlError(UCHAR * stateBuffer, SQLINTEGER * nativeCode, UCHAR * msgBuffer, int msgBufferLength, SWORD * msgLength)
{
	if (msgBufferLength < 0) return SQL_ERROR;
	OdbcError *error = errors;

	if (error)
		{
		errors = error->next;
		SQLRETURN ret = error->sqlGetDiagRec (stateBuffer, nativeCode, msgBuffer, msgBufferLength, msgLength);
		delete error;
		return ret;
		}

	return SQL_NO_DATA_FOUND;
}

OdbcError* OdbcObject::postError(OdbcError * error)
{
	infoPosted = true;
	OdbcError **ptr;

	for (ptr = &errors; *ptr; ptr = &(*ptr)->next)
		;

	error->next = NULL;
	*ptr = error;
	error->connection = getConnection();

	return error;
}

void OdbcObject::operator <<(OdbcObject * obj)
{
	if (!obj || obj == this) return;
	// postError relinks the record, so detach it before transferring it.
	while (obj->errors)
	{
		OdbcError* record = obj->errors;
		obj->errors = record->next;
		postError(record);
	}

	infoPosted = infoPosted || obj->infoPosted;
	sqlDiagCursorRowCount = obj->sqlDiagCursorRowCount;
	sqlDiagDynamicFunction = obj->sqlDiagDynamicFunction;
	sqlDiagDynamicFunctionCode = obj->sqlDiagDynamicFunctionCode;
	sqlDiagNumber = obj->sqlDiagNumber;
	sqlDiagReturnCode = obj->sqlDiagReturnCode;
	sqlDiagRowCount = obj->sqlDiagRowCount;

	obj->clearErrors();
}

void OdbcObject::clearErrors()
{
	for (OdbcError *error; (error = errors);)
		{
		errors = error->next;
		delete error;
		}

	infoPosted = false;
	sqlDiagDynamicFunction = NULL;		// SQL_DIAG_DYNAMIC_FUNCTION 
	sqlDiagDynamicFunctionCode = 0;		// SQL_DIAG_DYNAMIC_FUNCTION_CODE
	sqlDiagNumber = 0;					// SQL_DIAG_NUMBER 
	sqlDiagReturnCode = SQL_SUCCESS;	// SQL_DIAG_RETURNCODE
	sqlDiagRowCount = 0;				// SQL_DIAG_ROW_COUNT
}


OdbcError* OdbcObject::postError(const char * sqlState, const SQLException &exception)
{
	return postError( new OdbcError( exception.getSqlcode(), exception.getFbcode(), sqlState, exception.getText() ) );
}

// Companion overload for std::exception. C++ catch ordering means a call
// site that catches SQLException first will dispatch the SQLException
// overload above and only reach this one for non-SQLException objects, so
// we can use what() directly without any runtime type check.
OdbcError* OdbcObject::postError(const char * sqlState, const std::exception &ex)
{
	return postError( new OdbcError( 0, 0, sqlState, ex.what() ) );
}

OdbcError* OdbcObject::postError(const char * state, JString msg)
{
	return postError (new OdbcError (0, state, msg));
}

bool OdbcObject::matchesHandleType(SQLSMALLINT type)
{
	switch (type)
	{
	case SQL_HANDLE_ENV: return getType() == odbcTypeEnv;
	case SQL_HANDLE_DBC: return getType() == odbcTypeConnection;
	case SQL_HANDLE_STMT: return getType() == odbcTypeStatement;
	case SQL_HANDLE_DESC: return getType() == odbcTypeDescriptor;
	default: return false;
	}
}

OdbcError* OdbcObject::diagnosticRecord(int number)
{
	OdbcError* record = errors;
	while (record && --number > 0) record = record->next;
	return record;
}

SQLRETURN OdbcObject::sqlGetDiagRec(int, int recNumber, SQLCHAR* stateBuffer, SQLINTEGER* nativeCode,
								 SQLCHAR* msgBuffer, int msgBufferLength, SQLSMALLINT* msgLength)
{
	if (recNumber <= 0 || msgBufferLength < 0) return SQL_ERROR;
	OdbcError* error = diagnosticRecord(recNumber);
	return error ? error->sqlGetDiagRec(stateBuffer, nativeCode, msgBuffer, msgBufferLength, msgLength)
				 : SQL_NO_DATA;
}

SQLRETURN OdbcObject::sqlGetDiagField(int recNumber, int diagId, SQLPOINTER ptr, int bufferLength,
								   SQLSMALLINT* stringLength, bool wide) try
{
	switch (diagId)
	{
	case SQL_DIAG_CURSOR_ROW_COUNT:
	case SQL_DIAG_ROW_COUNT:
		if (getType() != odbcTypeStatement) return SQL_ERROR;
		if (ptr) *(SQLLEN*)ptr = diagId == SQL_DIAG_ROW_COUNT ? sqlDiagRowCount : sqlDiagCursorRowCount;
		return SQL_SUCCESS;
	case SQL_DIAG_DYNAMIC_FUNCTION:
		if (getType() != odbcTypeStatement || bufferLength < 0) return SQL_ERROR;
		if (stringLength) *stringLength = 0;
		if (!ptr) return SQL_SUCCESS;
		if (bufferLength < (wide ? (int)sizeof(SQLWCHAR) : 1)) return SQL_SUCCESS_WITH_INFO;
		if (wide) *(SQLWCHAR*)ptr = 0;
		else *(SQLCHAR*)ptr = 0;
		return SQL_SUCCESS;
	case SQL_DIAG_DYNAMIC_FUNCTION_CODE:
		if (getType() != odbcTypeStatement) return SQL_ERROR;
		if (ptr) *(SQLINTEGER*)ptr = sqlDiagDynamicFunctionCode;
		return SQL_SUCCESS;
	case SQL_DIAG_NUMBER:
		if (ptr)
		{
			SQLINTEGER count = 0;
			for (OdbcError* e = errors; e; e = e->next) ++count;
			*(SQLINTEGER*)ptr = count;
		}
		return SQL_SUCCESS;
	case SQL_DIAG_RETURNCODE:
		if (ptr) *(SQLRETURN*)ptr = sqlDiagReturnCode;
		return SQL_SUCCESS;
	case SQL_DIAG_ROW_NUMBER:
	case SQL_DIAG_COLUMN_NUMBER:
		if (getType() != odbcTypeStatement) return SQL_ERROR;
		break;
	}
	if (recNumber <= 0) return SQL_ERROR;
	OdbcError* error = diagnosticRecord(recNumber);
	return error ? error->sqlGetDiagField(diagId, ptr, bufferLength, stringLength, wide) : SQL_NO_DATA;
}
catch (...)
{
	return SQL_ERROR; // Reading diagnostics must never post another record.
}

void OdbcObject::setCursorRowCount(int count)
{
	sqlDiagCursorRowCount = count;
}

}; // end namespace OdbcJdbcLibrary
