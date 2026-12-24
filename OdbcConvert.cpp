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
 *  Copyright (c) 2003 Vladimir Tsvigun
 *  All Rights Reserved.
 */

// OdbcConvert.cpp: OdbcConvert class.
//
//////////////////////////////////////////////////////////////////////
#ifndef _WINDOWS
#include <wchar.h>
#endif
#include <memory.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "OdbcJdbc.h"
#include "OdbcEnv.h"
#include "OdbcDesc.h"
#include "OdbcStatement.h"
#include "OdbcConnection.h"
#include "OdbcError.h"
#include "IscDbc/Connection.h"
#include "DescRecord.h"
#include "IscDbc/SQLException.h"

#include "TemplateConvert.h"
#include "SqlWchar.h"
#include <cfloat>
#include <cmath>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#ifndef _WINDOWS
// for Linux
#define HIGH_SURROGATE_START  0xd800
#define HIGH_SURROGATE_END    0xdbff
#define LOW_SURROGATE_START   0xdc00
#define LOW_SURROGATE_END     0xdfff
#define IS_HIGH_SURROGATE(wch) (((wch) >= HIGH_SURROGATE_START) && ((wch) <= HIGH_SURROGATE_END))
#define IS_LOW_SURROGATE(wch)  (((wch) >= LOW_SURROGATE_START) && ((wch) <= LOW_SURROGATE_END))
#define IS_SURROGATE_PAIR(hs, ls) (IS_HIGH_SURROGATE(hs) && IS_LOW_SURROGATE(ls))
#endif

#ifdef _BIG_ENDIAN // Big endian architectures (IBM PowerPC, Sun Sparc, HP PA-RISC, ... )
#define MAKEQUAD(b, a)      ((QUAD)(((int)(a)) | ((UQUAD)((int)(b))) << 32))
#define HI_LONG(l)			((int)(l))
#define LO_LONG(l)          ((int)(((UQUAD)(l) >> 32) & 0xFFFFFFFF))
#else
#define MAKEQUAD(a, b)      ((QUAD)(((unsigned int)(a)) | ((UQUAD)((int)(b))) << 32))
#define LO_LONG(l)          ((int)(l))
#define HI_LONG(l)          ((int)(((UQUAD)(l) >> 32) & 0xFFFFFFFF))
#endif

size_t wcscch(const SQLWCHAR* s, size_t len)
{
  size_t ret = len;
  while (len--)
  {
    // we count the high surrogates as usual,
    // therefore we ignore the low surrogates
    if (IS_LOW_SURROGATE(*s))
      ret--;
    s++;
  }
  return ret;
}

namespace OdbcJdbcLibrary {

unsigned __int64 listScale[19];

static int init();
static int foo = init();

int init()
{
	listScale[0] = 1;

	for (int i = 1; i < sizeof(listScale)/sizeof(listScale[0]); i++)
		listScale[i] = listScale[i-1] * 10;

	return 0;
}

inline void setIndicatorPtr(SQLLEN* ptr, SQLLEN value, DescRecord* rec)
{
	if (!ptr)
		return;

	if (rec->isIndicatorSqlDa)
	{
		*(short*)ptr = (short)value;
	}
	else
	{
		*ptr = value;
	}
}

inline bool checkIndicatorPtr(SQLLEN* ptr, SQLLEN value, DescRecord* rec)
{
	if (!ptr) return false;
	return rec->isIndicatorSqlDa ? *(short*)ptr == (short)value : *ptr == value;
}

// Numeric/date/time converters emit ASCII only (digits, sign, '.', ':', ' ',
// 'e', '*'), identical in every supported charset. A Firebird-side text target
// must receive those bytes, not UTF-16 units; application buffers keep the
// wide variant.
inline ADRESS_FUNCTION selectToStringConv(DescRecord * to,
                                          ADRESS_FUNCTION byteFn,
                                          ADRESS_FUNCTION wideFn)
{
	return to->isIndicatorSqlDa ? byteFn : wideFn;
}

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

OdbcConvert::OdbcConvert(OdbcStatement * parent)
{
	parentStmt = parent;
	bIdentity = false;
	statusReturnData = false;
	tempBindOffsetPtr = 0;
	bindOffsetPtrTo = &tempBindOffsetPtr;
	bindOffsetPtrIndTo = &tempBindOffsetPtr;
	bindOffsetPtrFrom = &tempBindOffsetPtr;
	bindOffsetPtrIndFrom = &tempBindOffsetPtr;
}

void OdbcConvert::setZeroColumn(DescRecord * to, int rowNumber)
{
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	*(int*)pointer = rowNumber + 1;
	if (indicatorTo)
		setIndicatorPtr(indicatorTo, sizeof(int), to);
}

void OdbcConvert::setBindOffsetPtrTo(SQLLEN	*bindOffsetPtr, SQLLEN *bindOffsetPtrInd)
{
	if( bindOffsetPtr )
		bindOffsetPtrTo = bindOffsetPtr;
	else
		bindOffsetPtrTo = &tempBindOffsetPtr;

	if( bindOffsetPtrInd )
		bindOffsetPtrIndTo = bindOffsetPtrInd;
	else
		bindOffsetPtrIndTo = &tempBindOffsetPtr;
}

void OdbcConvert::setBindOffsetPtrFrom(SQLLEN *bindOffsetPtr, SQLLEN *bindOffsetPtrInd)
{
	if( bindOffsetPtr )
		bindOffsetPtrFrom = bindOffsetPtr;
	else
		bindOffsetPtrFrom = &tempBindOffsetPtr;

	if( bindOffsetPtrInd )
		bindOffsetPtrIndFrom = bindOffsetPtrInd;
	else
		bindOffsetPtrIndFrom = &tempBindOffsetPtr;
}

// The converters below read every integer C type as signed (SQL_C_*TINYINT as
// unsigned, except to text) and several ignore the scale of the parameter.
// A parameter whose value they would change goes through SQL_C_SBIGINT.
bool OdbcConvert::isWidenedParam(DescRecord * from, DescRecord * to)
{
	switch ( from->conciseType )
	{
	case SQL_C_TINYINT:
	case SQL_C_UTINYINT:
	case SQL_C_STINYINT:
	case SQL_C_SHORT:
	case SQL_C_SSHORT:
	case SQL_C_USHORT:
	case SQL_C_ULONG:
		return getBigintParamFunction ( from, to ) != NULL;
	}
	return false;
}

ADRESS_FUNCTION OdbcConvert::getBigintParamFunction(DescRecord * from, DescRecord * to)
{
	switch ( to->conciseType )
	{
	case SQL_C_SHORT:
	case SQL_C_SSHORT:
		return &OdbcConvert::convBigintToShort;
	case SQL_C_LONG:
	case SQL_C_SLONG:
		return &OdbcConvert::convBigintToLong;
	case SQL_C_SBIGINT:
		return &OdbcConvert::convBigintToBigint;
	case SQL_C_FLOAT:
		if ( from->scale || to->scale )
			return &OdbcConvert::convBigintToFloatWithScale;
		return &OdbcConvert::convBigintToFloat;
	case SQL_C_DOUBLE:
		if ( from->scale || to->scale )
			return &OdbcConvert::convBigintToDoubleWithScale;
		return &OdbcConvert::convBigintToDouble;
	case SQL_C_CHAR:
	case SQL_C_WCHAR:
		return &OdbcConvert::convBigintToString;
	}
	return NULL;
}

int OdbcConvert::convIntegerParam(DescRecord * from, DescRecord * to)
{
	SQLPOINTER pointer = getAdressBindDataFrom((char*)from->dataPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	QUAD value = 0;

	if ( pointer && !checkIndicatorPtr( indicatorFrom, SQL_NULL_DATA, from ) )
	{
		switch ( from->conciseType )
		{
		case SQL_C_STINYINT:
			value = *(signed char*)pointer;
			break;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
			value = *(unsigned char*)pointer;
			break;
		case SQL_C_USHORT:
			value = *(unsigned short*)pointer;
			break;
		case SQL_C_ULONG:
			value = *(unsigned int*)pointer;
			break;
		default:
			value = *(short*)pointer;
		}
	}

	SQLPOINTER dataPtrSave = from->dataPtr;
	SQLLEN * bindOffsetSave = bindOffsetPtrFrom;

	from->dataPtr = &value;
	bindOffsetPtrFrom = &tempBindOffsetPtr;

	int ret = (this->*getBigintParamFunction ( from, to ))( from, to );

	from->dataPtr = dataPtrSave;
	bindOffsetPtrFrom = bindOffsetSave;
	return ret;
}

ADRESS_FUNCTION OdbcConvert::getAdressFunction(DescRecord * from, DescRecord * to)
{
	bIdentity = false;

	if ( to->isIndicatorSqlDa )
		setHeadSqlVar ( to );

	if ( to->isIndicatorSqlDa && !from->isIndicatorSqlDa && isWidenedParam ( from, to ) )
		return &OdbcConvert::convIntegerParam;

	switch(from->conciseType)
	{
	case SQL_C_BIT:
	case SQL_C_TINYINT:
	case SQL_C_UTINYINT:
	case SQL_C_STINYINT:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			bIdentity = true;
			return &OdbcConvert::convTinyIntToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			bIdentity = true;
			return &OdbcConvert::convTinyIntToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			bIdentity = true;
			return &OdbcConvert::convTinyIntToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			return &OdbcConvert::convTinyIntToLong;
		case SQL_C_FLOAT:
			return &OdbcConvert::convTinyIntToFloat;
		case SQL_C_DOUBLE:
			return &OdbcConvert::convTinyIntToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convTinyIntToBigint;
		case SQL_C_CHAR:
			return &OdbcConvert::convTinyIntToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convTinyIntToString,
				&OdbcConvert::convTinyIntToStringW);
		case SQL_DECIMAL:
		case SQL_C_NUMERIC:
			return &OdbcConvert::convTinyIntToTagNumeric;
		case SQL_C_BINARY:
		case SQL_C_TYPE_DATE:
		case SQL_C_DATE:
		case SQL_C_TYPE_TIMESTAMP:
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIME:
		case SQL_C_TIME:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_SHORT:
	case SQL_C_USHORT:
	case SQL_C_SSHORT:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			return &OdbcConvert::convShortToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convShortToTinyIntWithScale;
			return &OdbcConvert::convShortToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			bIdentity = true;
			if ( from->scale || to->scale )
				return &OdbcConvert::convShortToShortWithScale;
			return &OdbcConvert::convShortToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			if ( from->scale || to->scale )
				return &OdbcConvert::convShortToLongWithScale;
			return &OdbcConvert::convShortToLong;
		case SQL_C_FLOAT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convShortToFloatWithScale;
			return &OdbcConvert::convShortToFloat;
		case SQL_C_DOUBLE:
			if ( from->scale || to->scale )
				return &OdbcConvert::convShortToDoubleWithScale;
			return &OdbcConvert::convShortToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convShortToBigint;
		case SQL_C_CHAR:
			return &OdbcConvert::convShortToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convShortToString,
				&OdbcConvert::convShortToStringW);
		case SQL_DECIMAL:
		case SQL_C_NUMERIC:
			return &OdbcConvert::convShortToTagNumeric;
		case SQL_C_BINARY:
		case SQL_C_TYPE_DATE:
		case SQL_C_DATE:
		case SQL_C_TYPE_TIMESTAMP:
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIME:
		case SQL_C_TIME:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_LONG:
	case SQL_C_ULONG:
	case SQL_C_SLONG:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			return &OdbcConvert::convLongToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convLongToTinyIntWithScale;
			return &OdbcConvert::convLongToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convLongToShortWithScale;
			return &OdbcConvert::convLongToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			bIdentity = true;
			if ( from->scale || to->scale )
				return &OdbcConvert::convLongToLongWithScale;
			return &OdbcConvert::convLongToLong;
		case SQL_C_FLOAT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convLongToFloatWithScale;
			return &OdbcConvert::convLongToFloat;
		case SQL_C_DOUBLE:
			if ( from->scale || to->scale )
				return &OdbcConvert::convLongToDoubleWithScale;
			return &OdbcConvert::convLongToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convLongToBigintWithScale;
			return &OdbcConvert::convLongToBigint;
		case SQL_C_CHAR:
			return &OdbcConvert::convLongToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convLongToString,
				&OdbcConvert::convLongToStringW);
		case SQL_DECIMAL:
		case SQL_C_NUMERIC:
			return &OdbcConvert::convLongToTagNumeric;
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_FLOAT:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			return &OdbcConvert::convFloatToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			return &OdbcConvert::convFloatToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			return &OdbcConvert::convFloatToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			return &OdbcConvert::convFloatToLong;
		case SQL_C_FLOAT:
			bIdentity = true;
			return &OdbcConvert::convFloatToFloat;
		case SQL_C_DOUBLE:
			return &OdbcConvert::convFloatToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convFloatToBigint;
		case SQL_C_CHAR:
			return &OdbcConvert::convFloatToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convFloatToString,
				&OdbcConvert::convFloatToStringW);
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_DOUBLE:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			return &OdbcConvert::convDoubleToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			return &OdbcConvert::convDoubleToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			return &OdbcConvert::convDoubleToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			return &OdbcConvert::convDoubleToLong;
		case SQL_C_FLOAT:
			return &OdbcConvert::convDoubleToFloat;
		case SQL_C_DOUBLE:
			bIdentity = true;
			return &OdbcConvert::convDoubleToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convDoubleToBigint;
		case SQL_C_CHAR:
			return &OdbcConvert::convDoubleToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convDoubleToString,
				&OdbcConvert::convDoubleToStringW);
		case SQL_DECIMAL:
		case SQL_C_NUMERIC:
			return &OdbcConvert::convDoubleToTagNumeric;
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_SBIGINT:
	case SQL_C_UBIGINT:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			return &OdbcConvert::convBigintToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			return &OdbcConvert::convBigintToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			return &OdbcConvert::convBigintToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			return &OdbcConvert::convBigintToLong;
		case SQL_C_FLOAT:
			if ( from->scale || to->scale )
				return &OdbcConvert::convBigintToFloatWithScale;
			return &OdbcConvert::convBigintToFloat;
		case SQL_C_DOUBLE:
			if ( from->scale || to->scale )
				return &OdbcConvert::convBigintToDoubleWithScale;
			return &OdbcConvert::convBigintToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			bIdentity = true;
			return &OdbcConvert::convBigintToBigint;
		case SQL_C_BINARY:
			return &OdbcConvert::convBigintToBinary;
		case SQL_C_CHAR:
			return &OdbcConvert::convBigintToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convBigintToString,
				&OdbcConvert::convBigintToStringW);
		case SQL_DECIMAL:
		case SQL_C_NUMERIC:
			return &OdbcConvert::convBigintToTagNumeric;
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_DECIMAL:
	case SQL_C_NUMERIC:
		switch(to->conciseType)
		{
		case SQL_C_BIT:
			return &OdbcConvert::convNumericToBoolean;
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToTinyInt;
			return &OdbcConvert::convNumericToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToShort;
			return &OdbcConvert::convNumericToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToLong;
			return &OdbcConvert::convNumericToLong;
		case SQL_C_FLOAT:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToFloat;
			return &OdbcConvert::convNumericToFloat;
		case SQL_C_DOUBLE:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToDouble;
			return &OdbcConvert::convNumericToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToBigint;
			return &OdbcConvert::convNumericToBigint;
		case SQL_DECIMAL:
		case SQL_C_NUMERIC:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToBigint;
			bIdentity = true;
			return &OdbcConvert::convNumericToTagNumeric;
		case SQL_C_CHAR:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convTagNumericToString;
			return &OdbcConvert::notYetImplemented;
		case SQL_C_WCHAR:
			if ( to->isIndicatorSqlDa )
				return selectToStringConv(to,
					&OdbcConvert::convTagNumericToString,
					&OdbcConvert::convTagNumericToStringW);
			return &OdbcConvert::notYetImplemented;
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_DATE:
	case SQL_C_TYPE_DATE:
		switch(to->conciseType)
		{
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			return &OdbcConvert::convDateToLong;
		case SQL_C_FLOAT:
			return &OdbcConvert::convDateToFloat;
		case SQL_C_DOUBLE:
			return &OdbcConvert::convDateToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convDateToBigint;
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagDateToDate;
			bIdentity = true;
			return &OdbcConvert::convDateToTagDate;
		case SQL_C_TYPE_TIMESTAMP:
		case SQL_C_TIMESTAMP:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagDateToDateTime;
			return &OdbcConvert::convDateToTagTimestamp;
		case SQL_C_BINARY:
			return &OdbcConvert::convDateToBinary;
		case SQL_C_CHAR:
			return &OdbcConvert::convDateToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convDateToString,
				&OdbcConvert::convDateToStringW);
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_TIME:
	case SQL_C_TYPE_TIME:
		switch(to->conciseType)
		{
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			return &OdbcConvert::convTimeToLong;
		case SQL_C_FLOAT:
			return &OdbcConvert::convTimeToFloat;
		case SQL_C_DOUBLE:
			return &OdbcConvert::convTimeToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convTimeToBigint;
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagTimeToTime;
			bIdentity = true;
			return &OdbcConvert::convTimeToTagTime;
		case SQL_C_TYPE_TIMESTAMP:
		case SQL_C_TIMESTAMP:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagTimeToDateTime;
			return &OdbcConvert::convTimeToTagTimestamp;
		case SQL_C_BINARY:
			return &OdbcConvert::convTimeToBinary;
		case SQL_C_CHAR:
			return &OdbcConvert::convTimeToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convTimeToString,
				&OdbcConvert::convTimeToStringW);
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_TYPE_TIMESTAMP:
	case SQL_C_TIMESTAMP:
		switch(to->conciseType)
		{
		case SQL_C_DOUBLE:
			return &OdbcConvert::convDateTimeToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return &OdbcConvert::convDateTimeToBigint;
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagDateTimeToDate;
			return &OdbcConvert::convDateTimeToTagDate;
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagDateTimeToTime;
			return &OdbcConvert::convDateTimeToTagTime;
		case SQL_C_TYPE_TIMESTAMP:
		case SQL_C_TIMESTAMP:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::transferTagDateTimeToDateTime;
			bIdentity = true;
			return &OdbcConvert::convDateTimeToTagDateTime;
		case SQL_C_BINARY:
			return &OdbcConvert::convDateTimeToBinary;
		case SQL_C_CHAR:
			return &OdbcConvert::convDateTimeToString;
		case SQL_C_WCHAR:
			return selectToStringConv(to,
				&OdbcConvert::convDateTimeToString,
				&OdbcConvert::convDateTimeToStringW);
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_BINARY:
		switch(to->conciseType)
		{
		case SQL_C_TINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_STINYINT:
			if ( to->isIndicatorSqlDa )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryStringToAllowedType;
			}
			return &OdbcConvert::convBlobToTinyInt;
		case SQL_C_SHORT:
		case SQL_C_USHORT:
		case SQL_C_SSHORT:
			if ( to->isIndicatorSqlDa )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryStringToAllowedType;
			}
			return &OdbcConvert::convBlobToShort;
		case SQL_C_LONG:
		case SQL_C_ULONG:
		case SQL_C_SLONG:
			if ( to->isIndicatorSqlDa )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryStringToAllowedType;
			}
			return &OdbcConvert::convBlobToLong;
		case SQL_C_FLOAT:
			if ( to->isIndicatorSqlDa )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryStringToAllowedType;
			}
			return &OdbcConvert::convBlobToFloat;
		case SQL_C_DOUBLE:
			if ( to->isIndicatorSqlDa )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryStringToAllowedType;
			}
			return &OdbcConvert::convBlobToDouble;
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			if ( to->isIndicatorSqlDa )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryStringToAllowedType;
			}
			return &OdbcConvert::convBlobToBigint;
		case SQL_C_BINARY:
			if ( to->isIndicatorSqlDa )
				return &OdbcConvert::convBinaryToBlob;
			else if ( to->isZeroColumn )
				return &OdbcConvert::convLongToLong;
			return &OdbcConvert::convBlobToBlob;
		case SQL_C_CHAR:
		case SQL_C_WCHAR:
			if ( to->isIndicatorSqlDa )
			{
				if ( to->isBlobOrArray )
					return &OdbcConvert::convBinaryToBlob;
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferBinaryToText;
			}
			return to->conciseType == SQL_C_CHAR ? &OdbcConvert::convBlobToString : &OdbcConvert::convBlobToStringW;
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	case SQL_C_CHAR:
		if ( from->type == JDBC_VARCHAR || from->type == JDBC_LONGVARCHAR )
		{
			switch(to->conciseType) // Varying
			{
			case SQL_C_TINYINT:
			case SQL_C_UTINYINT:
			case SQL_C_STINYINT:
				return &OdbcConvert::convVarStringToTinyInt;
			case SQL_C_LONG:
			case SQL_C_ULONG:
			case SQL_C_SLONG:
				return &OdbcConvert::convVarStringToLong;
			case SQL_C_SHORT:
			case SQL_C_USHORT:
			case SQL_C_SSHORT:
				return &OdbcConvert::convVarStringToShort;
			case SQL_C_FLOAT:
				return &OdbcConvert::convVarStringToFloat;
			case SQL_C_DOUBLE:
				return &OdbcConvert::convVarStringToDouble;
			case SQL_C_SBIGINT:
			case SQL_C_UBIGINT:
				return &OdbcConvert::convVarStringToBigint;
			case SQL_C_CHAR:
				if ( from->isIndicatorSqlDa && from->dataBlobPtr )
					return &OdbcConvert::convBlobToString;
				bIdentity = true;
				if ( parentStmt->isResultSetFromSystemCatalog )
					return &OdbcConvert::convVarStringSystemToString;
				else
					return &OdbcConvert::convVarStringToString;
			case SQL_C_WCHAR:
				if ( from->isIndicatorSqlDa && from->dataBlobPtr )
					return &OdbcConvert::convBlobToStringW;
				if ( parentStmt->isResultSetFromSystemCatalog )
					return &OdbcConvert::convVarStringSystemToStringW;
				else
					return &OdbcConvert::convVarStringToStringW;
			case SQL_C_BINARY:
				if ( from->isIndicatorSqlDa && from->dataBlobPtr )
					return &OdbcConvert::convBlobToBlob;
				return &OdbcConvert::convVarStringToBinary;
			default:
				return &OdbcConvert::notYetImplemented;
			}
		}
		else 
		{
			if ( to->isIndicatorSqlDa && to->headSqlVarPtr->isReplaceForParamArray() )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferArrayStringToAllowedType;
			}

			switch(to->conciseType) // Text
			{
			case SQL_C_LONG:
			case SQL_C_ULONG:
			case SQL_C_SLONG:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				return &OdbcConvert::convStringToLong;
			case SQL_C_TINYINT:
			case SQL_C_UTINYINT:
			case SQL_C_STINYINT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToTinyInt;
				}
				return &OdbcConvert::convStringToTinyInt;
			case SQL_C_SHORT:
			case SQL_C_USHORT:
			case SQL_C_SSHORT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				return &OdbcConvert::convStringToShort;
			case SQL_C_FLOAT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				return &OdbcConvert::convStringToFloat;
			case SQL_C_DOUBLE:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				return &OdbcConvert::convStringToDouble;
			case SQL_C_SBIGINT:
			case SQL_C_UBIGINT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				return &OdbcConvert::convStringToBigint;
			case SQL_C_CHAR:
				if ( to->type == SQL_VARCHAR || to->type == SQL_LONGVARCHAR )
				{
					if ( to->isIndicatorSqlDa )
					{
						if ( to->isBlobOrArray )
							return &OdbcConvert::convStringToBlob;
						to->headSqlVarPtr->setTypeText();
						return &OdbcConvert::transferStringToAllowedType;
					}
					return &OdbcConvert::convStringToVarString;
				}
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				bIdentity = true;
				return &OdbcConvert::convStringToString;
			case SQL_C_WCHAR:
				if ( to->type == SQL_VARCHAR || to->type == SQL_LONGVARCHAR )
				{
					if ( to->isIndicatorSqlDa )
					{
						if ( to->isBlobOrArray )
							return &OdbcConvert::convStringToBlob;
						to->headSqlVarPtr->setTypeText();
						return &OdbcConvert::transferStringToAllowedType;
					}
					return &OdbcConvert::convStringToVarString;
				}
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToAllowedType;
				}
				return &OdbcConvert::convStringToStringW;
			case SQL_C_BINARY:
				if ( to->isIndicatorSqlDa )
					return &OdbcConvert::convStringToBlob;
				return &OdbcConvert::convStringToBinary;
			case SQL_C_DATE:
			case SQL_C_TYPE_DATE:
			case SQL_C_TIME:
			case SQL_C_TYPE_TIME:
			case SQL_C_TYPE_TIMESTAMP:
			case SQL_C_TIMESTAMP:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToDateTime;
				}
			default:
				return &OdbcConvert::notYetImplemented;
			}
		}
		break;

	case SQL_C_WCHAR:
		if ( from->type == JDBC_VARCHAR || from->type == JDBC_WVARCHAR || from->type == JDBC_LONGVARCHAR || from->type == JDBC_WLONGVARCHAR )
		{
			switch(to->conciseType) // Varying
			{
			case SQL_C_TINYINT:
			case SQL_C_UTINYINT:
			case SQL_C_STINYINT:
				return &OdbcConvert::convVarStringWToTinyInt;
			case SQL_C_LONG:
			case SQL_C_ULONG:
			case SQL_C_SLONG:
				return &OdbcConvert::convVarStringWToLong;
			case SQL_C_SHORT:
			case SQL_C_USHORT:
			case SQL_C_SSHORT:
				return &OdbcConvert::convVarStringWToShort;
			case SQL_C_FLOAT:
				return &OdbcConvert::convVarStringWToFloat;
			case SQL_C_DOUBLE:
				return &OdbcConvert::convVarStringWToDouble;
			case SQL_C_SBIGINT:
			case SQL_C_UBIGINT:
				return &OdbcConvert::convVarStringWToBigint;
			case SQL_C_CHAR:
				if ( from->isIndicatorSqlDa && from->dataBlobPtr )
					return &OdbcConvert::convBlobToString;
				if ( parentStmt->isResultSetFromSystemCatalog )
					return &OdbcConvert::convVarStringSystemToString;
				else
					return &OdbcConvert::convVarStringToString;
			case SQL_C_WCHAR:
				if ( from->isIndicatorSqlDa && from->dataBlobPtr )
					return &OdbcConvert::convBlobToStringW;
				bIdentity = true;
				if ( parentStmt->isResultSetFromSystemCatalog )
					return &OdbcConvert::convVarStringSystemToStringW;
				else
					return &OdbcConvert::convVarStringToStringW;
			case SQL_C_BINARY:
				if ( from->isIndicatorSqlDa && from->dataBlobPtr )
					return &OdbcConvert::convBlobToBlob;
				return &OdbcConvert::convVarStringToString;
			default:
				return &OdbcConvert::notYetImplemented;
			}
		}
		else 
		{
			if ( to->isIndicatorSqlDa && to->headSqlVarPtr->isReplaceForParamArray() )
			{
				to->headSqlVarPtr->setTypeText();
				return &OdbcConvert::transferArrayStringToAllowedType;
			}

			switch(to->conciseType) // Text
			{
			case SQL_C_LONG:
			case SQL_C_ULONG:
			case SQL_C_SLONG:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToAllowedType;
				}
				return &OdbcConvert::convStringToLong;
			case SQL_C_TINYINT:
			case SQL_C_UTINYINT:
			case SQL_C_STINYINT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringToTinyInt;
				}
				return &OdbcConvert::convStringToTinyInt;
			case SQL_C_SHORT:
			case SQL_C_USHORT:
			case SQL_C_SSHORT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToAllowedType;
				}
				return &OdbcConvert::convStringToShort;
			case SQL_C_FLOAT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToAllowedType;
				}
				return &OdbcConvert::convStringToFloat;
			case SQL_C_DOUBLE:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToAllowedType;
				}
				return &OdbcConvert::convStringToDouble;
			case SQL_C_SBIGINT:
			case SQL_C_UBIGINT:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToAllowedType;
				}
				return &OdbcConvert::convStringToBigint;
			case SQL_C_CHAR:
				if ( to->type == SQL_VARCHAR || to->type == SQL_LONGVARCHAR )
				{
					if ( to->isIndicatorSqlDa )
					{
						if ( to->isBlobOrArray )
							return &OdbcConvert::convStringWToBlob;
						to->headSqlVarPtr->setTypeText();
						return &OdbcConvert::transferStringWToAllowedType;
					}
					return &OdbcConvert::convStringToVarString;
				}
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToAllowedType;
				}
				return &OdbcConvert::convStringToString;
			case SQL_C_WCHAR:
				if ( to->type == SQL_VARCHAR || to->type == SQL_LONGVARCHAR )
				{
					if ( to->isIndicatorSqlDa )
					{
						if ( to->isBlobOrArray )
							return &OdbcConvert::convStringWToBlob;
						to->headSqlVarPtr->setTypeText();
						return &OdbcConvert::transferStringWToAllowedType;
					}
					return &OdbcConvert::convStringToVarString;
				}
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					if ( to->type == JDBC_WVARCHAR || to->type == JDBC_WCHAR )
						return &OdbcConvert::transferStringWToAllowedType;
					return &OdbcConvert::transferStringToAllowedType;
				}
				bIdentity = true;
				return &OdbcConvert::convStringToStringW;
			case SQL_C_BINARY:
				if ( to->isIndicatorSqlDa )
					return &OdbcConvert::convStringWToBlob;
				return &OdbcConvert::convStringToString;
			case SQL_C_DATE:
			case SQL_C_TYPE_DATE:
			case SQL_C_TIME:
			case SQL_C_TYPE_TIME:
			case SQL_C_TYPE_TIMESTAMP:
			case SQL_C_TIMESTAMP:
				if ( to->isIndicatorSqlDa )
				{
					to->headSqlVarPtr->setTypeText();
					return &OdbcConvert::transferStringWToDateTime;
				}
			default:
				return &OdbcConvert::notYetImplemented;
			}
		}
		break;
	case SQL_C_GUID:
		switch(to->conciseType)
		{
		case SQL_C_CHAR:
		case SQL_C_WCHAR:
			if ( to->isIndicatorSqlDa )
			{
				// Input parameter.  Firebird describes BINARY(n) / VARBINARY(n)
				// as (VAR)CHAR(n) CHARACTER SET OCTETS and the driver maps both
				// to SQL_C_CHAR, so raw bytes vs. text is decided from the
				// sqlvar, not from conciseType.  setTypeText() turns a
				// SQL_VARYING slot into SQL_TEXT so the converters write at
				// offset 0 with no length prefix (a no-op for SQL_TEXT; the
				// charset is kept either way).
				const bool octets = to->headSqlVarPtr->isBinary()
					|| to->headSqlVarPtr->isVarBinary();
				to->headSqlVarPtr->setTypeText();
				if ( octets )
					return &OdbcConvert::convGuidToBinary;
				return &OdbcConvert::convGuidToString;
			}
			// Fetching a column described as SQL_GUID into the application
			// buffer.  Unreachable until the column-side SQL_GUID mapping
			// lands (T5-5, #287).
			if ( to->conciseType == SQL_C_WCHAR )
				return &OdbcConvert::convGuidToStringW;
			return &OdbcConvert::convGuidToString;
		default:
			return &OdbcConvert::notYetImplemented;
		}
		break;

	default:
		return &OdbcConvert::notYetImplemented;
	}
	return NULL;
}

inline 
SQLPOINTER OdbcConvert::getAdressBindDataFrom(char * pointer)
{
	return pointer ? (SQLPOINTER)(pointer + *bindOffsetPtrFrom) : NULL;
}

inline
SQLLEN * OdbcConvert::getAdressBindIndFrom(char * pointer)
{
	return pointer ? (SQLLEN *)(pointer + *bindOffsetPtrIndFrom) : NULL; 
}

inline 
SQLPOINTER OdbcConvert::getAdressBindDataTo(char * pointer)
{
	return pointer ? (SQLPOINTER)(pointer + *bindOffsetPtrTo) : NULL;
}

inline
SQLLEN * OdbcConvert::getAdressBindIndTo(char * pointer)
{
	return pointer ? (SQLLEN *)(pointer + *bindOffsetPtrIndTo) : NULL;
}

// Date and time values are 8 bytes that need not be aligned in a message buffer
// or in the application's rows.
static inline QUAD loadQuad( const void * source )
{
	QUAD value;
	memcpy(&value, source, sizeof(value));
	return value;
}

#define ODBCCONVERT_CHECKNULL(pointerTo)					\
	if( checkIndicatorPtr( indicatorFrom, SQL_NULL_DATA, from ) ) \
	{														\
		if ( indicatorTo )									\
			setIndicatorPtr( indicatorTo, SQL_NULL_DATA, to ); \
		if ( pointerTo )									\
			*(char*)pointerTo = 0;                          \
		return SQL_SUCCESS;									\
	}														\
	else if ( indicatorTo && to->isIndicatorSqlDa )			\
		setIndicatorPtr( indicatorTo, 0, to );				\
	if ( !pointerTo )										\
		return SQL_SUCCESS;

#define ODBCCONVERT_CHECKNULLW(pointerTo)					\
	if( checkIndicatorPtr( indicatorFrom, SQL_NULL_DATA, from ) ) \
	{														\
		if ( indicatorTo )									\
			setIndicatorPtr( indicatorTo, SQL_NULL_DATA, to ); \
		if ( pointerTo )									\
			*(SQLWCHAR*)pointerTo = 0;                          \
		return SQL_SUCCESS;									\
	}														\
	else if ( indicatorTo && to->isIndicatorSqlDa )			\
		setIndicatorPtr( indicatorTo, 0, to );				\
	if ( !pointerTo )										\
		return SQL_SUCCESS;

#define ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO)				\
	if ( from->isIndicatorSqlDa )							\
	{														\
		if( checkIndicatorPtr( indicatorFrom, SQL_NULL_DATA, from ) ) \
		{													\
			if ( indicatorTo )								\
				setIndicatorPtr( indicatorTo, SQL_NULL_DATA, to ); \
			if ( pointer )									\
				*(C_TYPE_TO*)pointer = 0;                   \
			return SQL_SUCCESS;								\
		}													\
		else if ( indicatorTo )								\
			setIndicatorPtr( indicatorTo, sizeof(C_TYPE_TO), to ); \
	}														\
	else /* if ( to->isIndicatorSqlDa ) */					\
	{														\
		if( checkIndicatorPtr( indicatorFrom, SQL_NULL_DATA, from ) ) \
		{													\
			if ( indicatorTo )                              \
				setIndicatorPtr( indicatorTo, SQL_NULL_DATA, to ); \
			return SQL_SUCCESS;								\
		}													\
		else if ( indicatorTo )								\
			setIndicatorPtr( indicatorTo, 0, to );			\
	}														\
	if ( !pointer )											\
		return SQL_SUCCESS;

#define ODBCCONVERT_CHECKNULL_SQLDA							\
	if( checkIndicatorPtr( indicatorFrom, SQL_NULL_DATA, from ) ) \
	{														\
		if ( indicatorTo )									\
			setIndicatorPtr( indicatorTo, SQL_NULL_DATA, to );	\
		return SQL_SUCCESS;									\
	}														\
	else if ( indicatorTo )									\
		setIndicatorPtr( indicatorTo, 0, to );				\

#define GET_LEN_FROM_OCTETLENGTHPTR			\
	if ( octetLengthPtr )					\
	{										\
		if ( *octetLengthPtr == SQL_NTS )	\
			len = (int)strlen ( pointerFrom );	\
		else								\
			len = *octetLengthPtr;			\
	}										\
	else									\
		len = (int)strlen(pointerFrom);		\

#define GET_WLEN_FROM_OCTETLENGTHPTR		\
	if ( octetLengthPtr )					\
	{										\
		if ( *octetLengthPtr == SQL_NTS )	\
			len = (int)sqlWcsLen ( pointerFrom );	\
		else								\
			len = *octetLengthPtr / 2;		\
	}										\
	else									\
		len = (int)sqlWcsLen( pointerFrom );	\

// Signedness of an integer buffer. Server buffers are signed; application ones
// follow their C type.
static bool isUnsignedBuffer(const DescRecord* record)
{
	return !record->isIndicatorSqlDa &&
		(record->conciseType == SQL_C_UTINYINT || record->conciseType == SQL_C_USHORT ||
		 record->conciseType == SQL_C_ULONG || record->conciseType == SQL_C_UBIGINT);
}

template<typename Source>
static double numberAsDouble(const DescRecord* from, Source value)
{
	if constexpr (std::is_integral_v<Source> && !std::is_same_v<Source, bool>)
		if (isUnsignedBuffer(from))
			return (double)static_cast<std::make_unsigned_t<Source>>(value);
	return (double)value;
}

// The application is told when a result loses its decimals.
int OdbcConvert::fractionLost(const DescRecord* to)
{
	return to->isIndicatorSqlDa ? SQL_SUCCESS
		: parentStmt->sqlReturn(SQL_SUCCESS_WITH_INFO, "01S07", "Fractional truncation");
}

// Stores a number, failing with 22003 when an integer target cannot hold it.
template<typename Target, typename Source>
int OdbcConvert::storeNumber(DescRecord* from, DescRecord* to, Target* target, Source value)
{
	if constexpr (std::is_integral_v<Target> && !std::is_same_v<Target, bool>)
	{
		using Unsigned = std::make_unsigned_t<Target>;
		const bool toUnsigned = isUnsignedBuffer(to);
		const UQUAD signBit = (UQUAD)1 << (sizeof(Target) * 8 - 1);
		const UQUAD highest = toUnsigned ? signBit - 1 + signBit : signBit - 1;
		bool fits;
		bool exact = true;
		UQUAD bits = 0;

		if constexpr (std::is_floating_point_v<Source>)
		{
			const double whole = std::trunc((double)value);
			const double limit = (double)highest + 1.0;
			exact = whole == (double)value;
			fits = whole < limit && whole >= (toUnsigned ? 0.0 : -(double)signBit);	// NaN fails
			if (fits)
				bits = whole < 0 ? (UQUAD)0 - (UQUAD)(-whole) : (UQUAD)whole;
		}
		else
		{
			bool negative = false;
			if constexpr (std::is_same_v<Source, bool>)
				bits = value;
			else if (isUnsignedBuffer(from))
				bits = static_cast<std::make_unsigned_t<Source>>(value);
			else
			{
				const QUAD number = static_cast<std::make_signed_t<Source>>(value);
				negative = number < 0;
				bits = (UQUAD)number;
			}
			fits = negative ? !toUnsigned && (UQUAD)0 - bits <= signBit : bits <= highest;
		}

		if (!fits)
			return parentStmt->sqlReturn(SQL_ERROR, "22003", "Numeric value out of range");
		*target = (Target)(Unsigned)bits;
		if (!exact)
			return fractionLost(to);
	}
	else if constexpr (std::is_integral_v<Source> && !std::is_same_v<Source, bool>)
		*target = isUnsignedBuffer(from)
			? (Target)static_cast<std::make_unsigned_t<Source>>(value)
			: (Target)static_cast<std::make_signed_t<Source>>(value);
	else
		*target = (Target)value;

	return SQL_SUCCESS;
}

#define ODBCCONVERT_CONV(TYPE_FROM,C_TYPE_FROM,TYPE_TO,C_TYPE_TO)								\
int OdbcConvert::conv##TYPE_FROM##To##TYPE_TO(DescRecord * from, DescRecord * to)				\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	return storeNumber(from, to, (C_TYPE_TO*)pointer,	\
					   *(C_TYPE_FROM*)getAdressBindDataFrom((char*)from->dataPtr));	\
}																								\

#define ODBCCONVERT_BIGINT_CONV( TYPE_TO, C_TYPE_TO )											\
int OdbcConvert::convBigintTo##TYPE_TO(DescRecord * from, DescRecord * to)						\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	QUAD val = loadQuad(getAdressBindDataFrom( (char*)from->dataPtr ));							\
																								\
	bool exact = true;																			\
	if ( to->scale != from->scale )																\
	{																							\
		if ( to->scale > from->scale )															\
		{	\
			const QUAD factor = listScale[to->scale-from->scale];	\
			if ( val > (std::numeric_limits<QUAD>::max)() / factor ||	\
				 val < (std::numeric_limits<QUAD>::min)() / factor )	\
				return parentStmt->sqlReturn(SQL_ERROR, "22003", "Numeric value out of range");	\
			val *= factor;	\
		}	\
		else /* if ( to->scale < from->scale )	*/												\
		{																						\
			const QUAD divisor = listScale[from->scale - to->scale];	\
			const QUAD remainder = val % divisor;	\
			val /= divisor;	\
			exact = !remainder;	\
			if ( to->scale && remainder >= divisor / 2 )	\
				++val;	\
			else if ( to->scale && remainder <= -(divisor / 2) )	\
				--val;	\
		}																						\
	}																							\
																								\
	const int rc = storeNumber(from, to, (C_TYPE_TO*)pointer, val);	\
	return rc == SQL_SUCCESS && !exact ? fractionLost(to) : rc;	\
}																								\

#define ODBCCONVERT_WITH_SCALE_CONV(TYPE_FROM,C_TYPE_FROM,TYPE_TO,C_TYPE_TO)					\
int OdbcConvert::conv##TYPE_FROM##To##TYPE_TO##WithScale(DescRecord * from, DescRecord * to)	\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	double val = numberAsDouble(from, *(C_TYPE_FROM*)getAdressBindDataFrom( (char*)from->dataPtr));			\
																								\
	if ( to->scale )																			\
		val *= (QUAD)listScale[to->scale];														\
																								\
	if ( from->scale )																			\
		val /= (QUAD)listScale[from->scale];													\
																								\
	return storeNumber(from, to, (C_TYPE_TO*)pointer, val);	\
}																								\

// SQL_NUMERIC_STRUCT holds a 128 bit magnitude, least significant byte first.
static std::string numericDigits( const SQL_NUMERIC_STRUCT &number )
{
	SQLCHAR value[SQL_MAX_NUMERIC_LEN];
	memcpy( value, number.val, sizeof(value) );
	std::string digits;
	bool rest = true;
	while ( rest )
	{
		unsigned remainder = 0;
		rest = false;
		for ( int i = SQL_MAX_NUMERIC_LEN - 1; i >= 0; --i )
		{
			remainder = remainder * 256 + value[i];
			value[i] = (SQLCHAR)( remainder / 10 );
			remainder %= 10;
			rest = rest || value[i];
		}
		digits.insert( digits.begin(), (char)( '0' + remainder ) );
	}
	return digits;
}

// The value as an integer with the given scale. False if it does not fit.
static bool numericToQuad( const SQL_NUMERIC_STRUCT &number, int scale, QUAD &value, bool &exact )
{
	const std::string digits = numericDigits( number );
	const int wanted = (int)digits.size() + scale - number.scale;
	const UQUAD limit = (UQUAD)(std::numeric_limits<QUAD>::max)() + ( number.sign ? 0 : 1 );
	UQUAD magnitude = 0;

	if ( digits != "0" )
		for ( int i = 0; i < wanted; ++i )
		{
			const unsigned digit = i < (int)digits.size() ? digits[i] - '0' : 0;
			if ( magnitude > ( limit - digit ) / 10 )
				return false;
			magnitude = magnitude * 10 + digit;
		}

	exact = wanted >= (int)digits.size() ||
			digits.find_first_not_of( '0', wanted > 0 ? wanted : 0 ) == std::string::npos;
	if ( !exact && scale && wanted >= 0 && digits[wanted] >= '5' && ++magnitude > limit )
		return false;

	value = (QUAD)( number.sign ? magnitude : (UQUAD)0 - magnitude );
	return true;
}

#define ODBCCONVERTTAG_NUMERIC_CONV(TYPE_TO,C_TYPE_TO)											\
int OdbcConvert::convTagNumericTo##TYPE_TO(DescRecord * from, DescRecord * to)					\
{																								\
	C_TYPE_TO * pointer = (C_TYPE_TO*)getAdressBindDataTo((char*)to->dataPtr);					\
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	SQL_NUMERIC_STRUCT number;																	\
	memcpy( &number, getAdressBindDataFrom((char*)from->dataPtr), sizeof(number) );				\
																								\
	QUAD val;																					\
	bool exact;																					\
	if ( !numericToQuad( number, to->scale, val, exact ) )										\
		return parentStmt->sqlReturn(SQL_ERROR, "22003", "Numeric value out of range");			\
																								\
	const int rc = storeNumber(from, to, pointer, val);											\
	return rc == SQL_SUCCESS && !exact ? fractionLost(to) : rc;									\
}																								\

#define ODBCCONVERTTAG_NUMERIC_CONV_FLOAT(TYPE_TO,C_TYPE_TO)									\
int OdbcConvert::convTagNumericTo##TYPE_TO(DescRecord * from, DescRecord * to)					\
{																								\
	C_TYPE_TO * pointer = (C_TYPE_TO*)getAdressBindDataTo((char*)to->dataPtr);					\
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	SQL_NUMERIC_STRUCT number;																	\
	memcpy( &number, getAdressBindDataFrom((char*)from->dataPtr), sizeof(number) );				\
																								\
	double val = 0;																				\
	for ( int i = SQL_MAX_NUMERIC_LEN - 1; i >= 0; --i )										\
		val = val * 256 + number.val[i];														\
	if ( number.scale > 0 )																		\
		val /= std::pow( 10.0, number.scale );													\
	else if ( number.scale < 0 )																\
		val *= std::pow( 10.0, -number.scale );													\
																								\
	return storeNumber(from, to, pointer, number.sign ? val : -val);							\
}																								\

#define ODBCCONVERT_CONVTAGNUMERIC(TYPE_FROM,C_TYPE_FROM)										\
int OdbcConvert::conv##TYPE_FROM##ToTagNumeric(DescRecord * from, DescRecord * to)				\
{																								\
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL( pointer );															\
																								\
	C_TYPE_FROM input; \
	memcpy(&input, getAdressBindDataFrom((char*)from->dataPtr), sizeof(input)); \
	SQL_NUMERIC_STRUCT numeric = {}; \
	numeric.precision = (SQLCHAR)from->precision; \
	numeric.scale = (SQLSCHAR)from->scale; \
	numeric.sign = input < 0 ? 0 : 1; \
	UQUAD magnitude = (UQUAD)input; \
	if (input < 0) magnitude = (UQUAD)0 - magnitude; \
	for (size_t i = 0; i < sizeof(magnitude); ++i, magnitude >>= 8) \
		numeric.val[i] = (SQLCHAR)(magnitude & 0xff); \
	memcpy(pointer, &numeric, sizeof(numeric)); \
	if ( indicatorTo )																			\
		setIndicatorPtr( indicatorTo,  sizeof ( tagSQL_NUMERIC_STRUCT ), to );					\
																								\
	return SQL_SUCCESS;																			\
}																								\

#define ODBCCONVERT_CONVROUND(TYPE_FROM,C_TYPE_FROM,TYPE_TO,C_TYPE_TO)							\
int OdbcConvert::conv##TYPE_FROM##To##TYPE_TO(DescRecord * from, DescRecord * to)				\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	C_TYPE_FROM valFrom = *(C_TYPE_FROM*)getAdressBindDataFrom((char*)from->dataPtr);			\
	if ( to->scale )																			\
		valFrom *= (C_TYPE_FROM)(QUAD)listScale[to->scale];										\
	const double value = (double)valFrom;														\
	const double rounded = std::trunc(value < 0 ? value - 0.5 : value + 0.5);					\
																								\
	const int rc = storeNumber(from, to, (C_TYPE_TO*)pointer, rounded);							\
	return rc == SQL_SUCCESS && rounded != value ? fractionLost(to) : rc;						\
}																								\

// Exact integer and scaled-integer conversion. Format independently of
// BufferLength so truncation never changes which digits are most significant.
template<typename Number, typename Character>
int OdbcConvert::integerToText(DescRecord* from, DescRecord* to)
{
	auto* sourceIndicator = getAdressBindIndFrom((char*)from->indicatorPtr);
	auto* indicator = getAdressBindIndTo((char*)to->indicatorPtr);
	if (checkIndicatorPtr(sourceIndicator, SQL_NULL_DATA, from))
	{
		if (!indicator)
			return parentStmt->sqlReturn(SQL_ERROR, "22002", "Indicator variable required");
		setIndicatorPtr(indicator, SQL_NULL_DATA, to);
		return SQL_SUCCESS;
	}
	if (to->length < 0)
		return parentStmt->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");

	Number number;
	memcpy(&number, getAdressBindDataFrom((char*)from->dataPtr), sizeof(number));
	const bool negative = number < 0;
	// Unsigned subtraction also handles the most negative signed integer.
	UQUAD magnitude = (UQUAD)number;
	if (negative) magnitude = (UQUAD)0 - magnitude;
	const int scale = from->scale;
	if (scale > 38 || scale < -38)
		return parentStmt->sqlReturn(SQL_ERROR, "22003", "Numeric scale out of range");

	// At most 20 decimal digits, 38 scale positions, sign and decimal point.
	Character text[64];
	Character* end = text + 64;
	Character* start = end;
	if (magnitude)
		for (int i = scale; i < 0; ++i) *--start = '0';
	for (int digit = 0; ; ++digit)
	{
		if (scale > 0 && digit == scale) *--start = '.';
		*--start = (Character)('0' + magnitude % 10);
		magnitude /= 10;
		if (!magnitude && digit >= scale) break;
	}
	if (negative) *--start = '-';
	const size_t count = end - start;
	const size_t whole = scale > 0 ? count - scale - 1 : count;
	return putNumberText(to, indicator, start, count, whole);
}

// Writes formatted number text. `whole` is the length that must fit for the
// value to keep its magnitude; only digits after it may be truncated.
template<class Character>
int OdbcConvert::putNumberText(DescRecord* to, SQLLEN* indicator, const Character* start, size_t count, size_t whole)
{
	const size_t required = count * sizeof(Character);
	const size_t slots = (size_t)to->length / sizeof(Character);
	const size_t capacity = to->isIndicatorSqlDa ? slots : (slots ? slots - 1 : 0);
	auto* output = (char*)getAdressBindDataTo((char*)to->dataPtr);
	if (to->isIndicatorSqlDa) {
		if (indicator)
			setIndicatorPtr(indicator, 0, to);
	} else {
		setIndicatorPtr(indicator, (SQLLEN)required, to);
	}
	if (!output) return SQL_SUCCESS;
	if (to->isIndicatorSqlDa && to->isBlobOrArray)
	{
		const std::string text(start, start + count);	// digits only
		return setParamText(to, output, text.c_str(), (int)count);
	}
	// A parameter is a whole value: it must fit the column or fail outright. An
	// application buffer may truncate fractional digits instead (01004).
	const size_t mustFit = to->isIndicatorSqlDa ? count : whole;
	if (capacity < mustFit)
		return parentStmt->sqlReturn(SQL_ERROR,
			to->isIndicatorSqlDa ? "22001" : "22003",
			to->isIndicatorSqlDa ? "String data, right truncation" : "Numeric value out of range");

	const size_t copied = count < capacity ? count : capacity;
	memcpy(output, start, copied * sizeof(Character));
	if (to->isIndicatorSqlDa)
		to->headSqlVarPtr->setSqlLen((int)(copied * sizeof(Character)));
	else
		memset(output + copied * sizeof(Character), 0, sizeof(Character));
	if (copied < count)
		return parentStmt->sqlReturn(SQL_SUCCESS_WITH_INFO, "01004", "String data, right truncated");
	return SQL_SUCCESS;
}

template<class Character>
int OdbcConvert::numericToText(DescRecord* from, DescRecord* to)
{
	auto* sourceIndicator = getAdressBindIndFrom((char*)from->indicatorPtr);
	auto* indicator = getAdressBindIndTo((char*)to->indicatorPtr);
	if (checkIndicatorPtr(sourceIndicator, SQL_NULL_DATA, from))
	{
		if (!indicator)
			return parentStmt->sqlReturn(SQL_ERROR, "22002", "Indicator variable required");
		setIndicatorPtr(indicator, SQL_NULL_DATA, to);
		return SQL_SUCCESS;
	}

	SQL_NUMERIC_STRUCT number;
	memcpy(&number, getAdressBindDataFrom((char*)from->dataPtr), sizeof(number));
	std::string digits = numericDigits(number);
	size_t whole = digits.size();
	if (number.scale < 0 && digits != "0")
		whole = digits.append(-number.scale, '0').size();
	else if (number.scale > 0)
	{
		if (digits.size() <= (size_t)number.scale)
			digits.insert(0, number.scale + 1 - digits.size(), '0');
		whole = digits.size() - number.scale;
		digits.insert(whole, 1, '.');
	}
	if (!number.sign && digits.find_first_not_of("0.") != std::string::npos)
	{
		digits.insert(0, 1, '-');
		++whole;
	}
	const std::vector<Character> text(digits.begin(), digits.end());
	return putNumberText(to, indicator, text.data(), text.size(), whole);
}

int OdbcConvert::convTagNumericToString(DescRecord* from, DescRecord* to)
{ return numericToText<SQLCHAR>(from, to); }

int OdbcConvert::convTagNumericToStringW(DescRecord* from, DescRecord* to)
{ return numericToText<SQLWCHAR>(from, to); }

template<class Number, class Character>
int OdbcConvert::floatToText(DescRecord* from, DescRecord* to)
{
	auto* sourceIndicator = getAdressBindIndFrom((char*)from->indicatorPtr);
	auto* indicator = getAdressBindIndTo((char*)to->indicatorPtr);
	if (checkIndicatorPtr(sourceIndicator, SQL_NULL_DATA, from))
	{
		if (!indicator)
			return parentStmt->sqlReturn(SQL_ERROR, "22002", "Indicator variable required");
		setIndicatorPtr(indicator, SQL_NULL_DATA, to);
		return SQL_SUCCESS;
	}
	if (to->length < 0)
		return parentStmt->sqlReturn(SQL_ERROR, "HY090", "Invalid buffer length");

	Number number;
	memcpy(&number, getAdressBindDataFrom((char*)from->dataPtr), sizeof(number));
	char formatted[64];
	int length = 0;
	ConvertFloatToString<char>(number, formatted, sizeof(formatted), &length);

	Character text[64];
	size_t whole = length;
	bool exponent = false;
	for (int i = 0; i < length; ++i)
	{
		text[i] = (Character)formatted[i];
		if (formatted[i] == '.' && whole == (size_t)length) whole = i;
		if (formatted[i] == 'e') exponent = true;
	}
	// Cutting an exponent changes the magnitude, so all of it must fit.
	if (exponent) whole = length;
	return putNumberText(to, indicator, text, (size_t)length, whole);
}

#define ODBCCONVERT_CONV_TO_STRING(TYPE_FROM,C_TYPE_FROM,DEF_SCALE) \
int OdbcConvert::conv##TYPE_FROM##ToString(DescRecord* from, DescRecord* to) \
{ return integerToText<C_TYPE_FROM, SQLCHAR>(from, to); }

#define ODBCCONVERT_CONV_TO_STRINGW(TYPE_FROM,C_TYPE_FROM,DEF_SCALE) \
int OdbcConvert::conv##TYPE_FROM##ToStringW(DescRecord* from, DescRecord* to) \
{ return integerToText<C_TYPE_FROM, SQLWCHAR>(from, to); }

#define ODBCCONVERT_CONV_TO_BINARY(TYPE_FROM,C_TYPE_FROM,DEF_SCALE)								\
int OdbcConvert::conv##TYPE_FROM##ToBinary(DescRecord * from, DescRecord * to)					\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL( pointer );															\
																								\
	int len = to->length;																		\
																								\
	if ( !len && to->dataPtr)																	\
		*(short*)to->dataPtr = '0';																\
	else																						\
	{																							\
		C_TYPE_FROM number = *(C_TYPE_FROM*)getAdressBindDataFrom((char*)from->dataPtr);		\
		short *strbin = (short*)pointer;														\
		int scale = -from->scale;																\
																								\
		if (number == 0)																		\
		{																						\
			len = 1;																			\
			*strbin = '0';																		\
		}																						\
		else if (scale < -DEF_SCALE)															\
		{																						\
			len = 3;																			\
			*strbin++ = '*';																	\
			*strbin++ = '*';																	\
			*strbin++ = '*';																	\
		}																						\
		else																					\
		{																						\
			bool negative = false;																\
																								\
			if (number < 0)																		\
			{																					\
				number = -number;																\
				negative = true;																\
			}																					\
																								\
			char temp [100], *p = temp;															\
			int n;																				\
			for (n = 0; number; number /= 10, --n)												\
			{																					\
				if (scale && scale == n)														\
					*p++ = '.';																	\
				*p++ = '0' + (char) (number % 10);												\
			}																					\
																								\
			if (scale <= n)																		\
			{																					\
				for (; n > scale; --n)															\
					*p++ = '0';																	\
				*p++ = '.';																		\
			}																					\
																								\
			short *q = strbin;																	\
			int l=0;																			\
																								\
			if (negative)																		\
				*q++ = '-',++l;																	\
																								\
			if ( p - temp > len - l )															\
				p = temp + len - l;																\
																								\
			while (p > temp)																	\
				*q++ = *--p;																	\
																								\
			len = q - strbin;																	\
		}																						\
	}																							\
																								\
	if ( to->isIndicatorSqlDa ) {																\
		to->headSqlVarPtr->setSqlLen(len << 1);													\
	} else																						\
	if ( indicatorTo )																			\
		setIndicatorPtr( indicatorTo, len << 1, to );											\
																								\
	return SQL_SUCCESS;																			\
}																								\

#define ODBCCONVERT_BLOB_CONV(TYPE_TO,C_TYPE_TO)												\
int OdbcConvert::convBlob##To##TYPE_TO(DescRecord * from, DescRecord * to)						\
{																								\
	SQLRETURN ret = SQL_SUCCESS;																\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL( pointer );															\
																								\
	char * ptBlob = (char*)getAdressBindDataFrom((char*)from->dataPtr);							\
	Blob *& blob = from->dataBlobPtr;															\
	int dataRemaining = 0;																		\
																								\
	if ( blob )																					\
	{																							\
		bool directOpen = false;																\
		bool fetched = from->currentFetched == parentStmt->getCurrentFetched();					\
																								\
		if ( !fetched || !from->dataOffset )													\
		{																						\
			from->dataOffset = 0;																\
			from->startedReturnSQLData = false;													\
			if ( !fetched || blob->getOffset() )												\
			{																					\
				if ( parentStmt->isStaticCursor() )												\
					blob->attach ( ptBlob, parentStmt->isStaticCursor(), false );				\
				else if ( blob->isArray() || !statusReturnData )								\
					blob->bind ( *parentStmt, ptBlob );											\
				else																			\
				{																				\
					blob->directOpenBlob ( ptBlob );											\
					directOpen = true;															\
				}																				\
			}																					\
			from->currentFetched = parentStmt->getCurrentFetched();								\
		}																						\
																								\
		dataRemaining = blob->length() - from->dataOffset;										\
																								\
		if ( !to->length )																		\
			;																					\
		else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)	\
		{																						\
			from->dataOffset = 0;																\
			ret = SQL_NO_DATA;																	\
		}																						\
		else																					\
		{																						\
			from->startedReturnSQLData = true;													\
			int len = MIN(dataRemaining, MAX(0, (int)sizeof(C_TYPE_TO)));						\
			int lenRead;																		\
																								\
			if ( pointer )																		\
			{																					\
				if ( len > 0 )																	\
				{																				\
					if ( blob->isArray() )														\
						blob->getBinary (from->dataOffset, len, pointer);						\
					else if ( directOpen )														\
						blob->directFetchBlob((char*)pointer, len, lenRead);					\
					else																		\
						blob->getBytes (from->dataOffset, len, pointer);						\
				}																				\
																								\
				if ( len && len < dataRemaining )												\
				{																				\
					OdbcError *error = parentStmt->postError( new OdbcError( 0, "01004", "Data truncated" ) ); \
					ret = SQL_SUCCESS_WITH_INFO;												\
				}																				\
			}																					\
		}																						\
																								\
		if ( directOpen )																		\
			blob->directCloseBlob();															\
	}																							\
																								\
	if ( indicatorTo && !to->isIndicatorSqlDa )													\
		setIndicatorPtr( indicatorTo, sizeof(C_TYPE_TO), to );									\
																								\
	return ret;																					\
}																								\

int OdbcConvert::notYetImplemented(DescRecord * from, DescRecord * to)
{ 
	parentStmt->postError ("07006", "Restricted data type attribute violation");
	return SQL_ERROR; 
}

////////////////////////////////////////////////////////////////////////
// Guid
////////////////////////////////////////////////////////////////////////

// Format a SQLGUID as the 36-char canonical UUID string (8-4-4-4-12 hex,
// upper-case, no NUL counted).  `out` must hold at least GUID_STRING_LEN + 1
// bytes.  Returns snprintf's character count — always GUID_STRING_LEN for a
// well-formed call, or negative on a (practically impossible) encoding error.
// A GUID never formats to any other length, so callers treat
// "result != GUID_STRING_LEN" as a hard error rather than clamping.
static int formatGuidCanonical(char* out, size_t cap, const SQLGUID* g)
{
	return snprintf(out, cap,
		"%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
		(unsigned int) g->Data1, g->Data2, g->Data3,
		g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3],
		g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}

// Write SQLGUID as the 36-char canonical UUID string.
//
// Firebird side (to->isIndicatorSqlDa): the text is staged in
// DescRecord::localDataPtr and sqldata is pointed at it, the idiom
// transferStringToAllowedType uses, instead of being written into the wire
// buffer directly.  That buffer is whatever Firebird described for the slot:
// it may be SQL_VARYING (2-byte length prefix), shorter than 36 bytes
// (CHAR(1), VARCHAR(10)), or a UTF8 / UNICODE_FSS text that the driver maps
// to SQL_C_WCHAR (a CHAR(36) UTF8 slot is 144 bytes).  The dispatch has
// already called setTypeText(); Sqlda::checkAndRebuild() then rebuilds the
// message from the new type and length, and Firebird itself reports the
// truncation when the slot cannot hold 36 chars.
//
// Application side: copy into the bound buffer honoring its size, report
// the full length via the indicator and 01004 when it does not fit.
int OdbcConvert::convGuidToString(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	if ( to->isIndicatorSqlDa )
	{
		ODBCCONVERT_CHECKNULL_SQLDA;
	}
	else
	{
		ODBCCONVERT_CHECKNULL( pointer );
	}

	SQLGUID *g = (SQLGUID*)getAdressBindDataFrom((char*)from->dataPtr);

	char buf[GUID_STRING_LEN + 1];
	if ( formatGuidCanonical(buf, sizeof(buf), g) != GUID_STRING_LEN )
	{
		if ( parentStmt )
			parentStmt->postError( new OdbcError( 0, "HY000", "Internal error formatting GUID" ) );
		return SQL_ERROR;
	}

	if ( to->isIndicatorSqlDa )
	{
		// allocateLocalDataPtr() frees any previous buffer first, so the
		// staging area is always exactly GUID_STRING_LEN + 1 bytes.
		to->allocateLocalDataPtr( GUID_STRING_LEN + 1 );
		memcpy( to->localDataPtr, buf, GUID_STRING_LEN );
		to->headSqlVarPtr->setSqlLen( (short)GUID_STRING_LEN );
		to->headSqlVarPtr->setSqlData( to->localDataPtr );
		return SQL_SUCCESS;
	}

	int outlen = to->length;
	SQLRETURN ret = SQL_SUCCESS;
	int copy = GUID_STRING_LEN;
	if ( outlen <= GUID_STRING_LEN )
	{
		copy = outlen > 0 ? outlen - 1 : 0;
		if ( parentStmt )
			parentStmt->postError( new OdbcError( 0, "01004", "Data truncated" ) );
		ret = SQL_SUCCESS_WITH_INFO;
	}
	if ( copy > 0 )
		memcpy( pointer, buf, copy );
	if ( outlen > 0 )
		pointer[copy] = 0;

	if ( indicatorTo )
		setIndicatorPtr( indicatorTo, GUID_STRING_LEN, to );

	return ret;
}

int OdbcConvert::convGuidToStringW(DescRecord * from, DescRecord * to)
{
	SQLWCHAR *pointer = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	if ( to->isIndicatorSqlDa )
	{
		ODBCCONVERT_CHECKNULL_SQLDA;
	}
	else
	{
		ODBCCONVERT_CHECKNULLW( pointer );
	}

	SQLGUID *g = (SQLGUID*)getAdressBindDataFrom((char*)from->dataPtr);

	char buf[GUID_STRING_LEN + 1];
	if ( formatGuidCanonical(buf, sizeof(buf), g) != GUID_STRING_LEN )
	{
		if ( parentStmt )
			parentStmt->postError( new OdbcError( 0, "HY000", "Internal error formatting GUID" ) );
		return SQL_ERROR;
	}

	// The canonical GUID text is pure ASCII, so widening to SQLWCHAR is a
	// straight code-unit copy and works on every platform (SQLWCHAR is
	// 2-byte UTF-16 on Linux, wchar_t on Windows).
	SQLWCHAR wbuf[GUID_STRING_LEN + 1];
	for ( int i = 0; i < GUID_STRING_LEN; ++i )
		wbuf[i] = (SQLWCHAR)buf[i];
	wbuf[GUID_STRING_LEN] = 0;

	if ( to->isIndicatorSqlDa )
	{
		to->allocateLocalDataPtr( (GUID_STRING_LEN + 1) * sizeof( SQLWCHAR ) );
		memcpy( to->localDataPtr, wbuf, (GUID_STRING_LEN + 1) * sizeof( SQLWCHAR ) );
		to->headSqlVarPtr->setSqlLen( (short)(GUID_STRING_LEN * sizeof( SQLWCHAR )) );
		to->headSqlVarPtr->setSqlData( to->localDataPtr );
		return SQL_SUCCESS;
	}

	int outlen = (int)(to->length / sizeof( SQLWCHAR ));
	SQLRETURN ret = SQL_SUCCESS;
	int copy = GUID_STRING_LEN;
	if ( outlen <= GUID_STRING_LEN )
	{
		copy = outlen > 0 ? outlen - 1 : 0;
		if ( parentStmt )
			parentStmt->postError( new OdbcError( 0, "01004", "Data truncated" ) );
		ret = SQL_SUCCESS_WITH_INFO;
	}
	if ( copy > 0 )
		memcpy( pointer, wbuf, copy * sizeof( SQLWCHAR ) );
	if ( outlen > 0 )
		pointer[copy] = 0;

	if ( indicatorTo )
		setIndicatorPtr( indicatorTo, GUID_STRING_LEN * sizeof( SQLWCHAR ), to );

	return ret;
}

// Write SQLGUID as 16 bytes in canonical UUID byte order (Data1/2/3
// big-endian, Data4 unchanged) into a Firebird (VAR)CHAR(n) CHARACTER SET
// OCTETS parameter, i.e. BINARY(n) / VARBINARY(n).  Input parameters only;
// the dispatch has already called setTypeText(), so the write goes at
// offset 0 of the wire buffer and sqllen reports the 16 bytes.
int OdbcConvert::convGuidToBinary(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLGUID *g = (SQLGUID*)getAdressBindDataFrom((char*)from->dataPtr);

	unsigned char buf[GUID_BINARY_LEN];
	buf[0] = (unsigned char)((g->Data1 >> 24) & 0xFF);
	buf[1] = (unsigned char)((g->Data1 >> 16) & 0xFF);
	buf[2] = (unsigned char)((g->Data1 >>  8) & 0xFF);
	buf[3] = (unsigned char)( g->Data1        & 0xFF);
	buf[4] = (unsigned char)((g->Data2 >>  8) & 0xFF);
	buf[5] = (unsigned char)( g->Data2        & 0xFF);
	buf[6] = (unsigned char)((g->Data3 >>  8) & 0xFF);
	buf[7] = (unsigned char)( g->Data3        & 0xFF);
	memcpy(buf + 8, g->Data4, 8);

	// A slot shorter than 16 bytes cannot hold a GUID, and a truncated GUID
	// is corrupt rather than merely short, so this is a hard error.  ODBC
	// SQLSTATE 22001 "String data, right truncation".
	if ( (int)to->length < GUID_BINARY_LEN )
	{
		if ( parentStmt )
			parentStmt->postError( new OdbcError( 0, "22001",
				"String data, right truncation - GUID requires 16 bytes" ) );
		return SQL_ERROR;
	}

	memcpy( pointer, buf, GUID_BINARY_LEN );
	to->headSqlVarPtr->setSqlLen( GUID_BINARY_LEN );

	return SQL_SUCCESS;
}


////////////////////////////////////////////////////////////////////////
// TinyInt
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(TinyInt,char,Boolean,bool);
ODBCCONVERT_CONV(TinyInt,char,TinyInt,char);
ODBCCONVERT_CONV(TinyInt,unsigned char,Short,short);
ODBCCONVERT_CONV(TinyInt,unsigned char,Long,int);
ODBCCONVERT_CONV(TinyInt,unsigned char,Float,float);
ODBCCONVERT_CONV(TinyInt,unsigned char,Double,double);
ODBCCONVERT_CONV(TinyInt,unsigned char,Bigint,QUAD);
ODBCCONVERT_CONV_TO_STRING(TinyInt,char,3);
ODBCCONVERT_CONV_TO_STRINGW(TinyInt,char,3);
ODBCCONVERT_CONVTAGNUMERIC(TinyInt,unsigned char);

////////////////////////////////////////////////////////////////////////
// Short
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(Short,short,Boolean,bool);
ODBCCONVERT_CONV(Short,short,TinyInt,char);
ODBCCONVERT_CONV(Short,short,Short,short);
ODBCCONVERT_CONV(Short,short,Long,int);
ODBCCONVERT_CONV(Short,short,Float,float);
ODBCCONVERT_CONV(Short,short,Double,double);
ODBCCONVERT_WITH_SCALE_CONV(Short,short,TinyInt,char);
ODBCCONVERT_WITH_SCALE_CONV(Short,short,Short,short);
ODBCCONVERT_WITH_SCALE_CONV(Short,short,Long,int);
ODBCCONVERT_WITH_SCALE_CONV(Short,short,Float,float);
ODBCCONVERT_WITH_SCALE_CONV(Short,short,Double,double);
ODBCCONVERT_WITH_SCALE_CONV(Short,short,Bigint,QUAD);
ODBCCONVERT_CONV(Short,short,Bigint,QUAD);
ODBCCONVERT_CONV_TO_STRING(Short,short,5);
ODBCCONVERT_CONV_TO_STRINGW(Short,short,5);
ODBCCONVERT_CONVTAGNUMERIC(Short,short);

////////////////////////////////////////////////////////////////////////
// Long
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(Long,int,Boolean,bool);
ODBCCONVERT_CONV(Long,int,TinyInt,char);
ODBCCONVERT_CONV(Long,int,Short,short);
ODBCCONVERT_CONV(Long,int,Long,int);
ODBCCONVERT_CONV(Long,int,Float,float);
ODBCCONVERT_CONV(Long,int,Double,double);
ODBCCONVERT_CONV(Long,int,Bigint,QUAD);
ODBCCONVERT_WITH_SCALE_CONV(Long,int,TinyInt,char);
ODBCCONVERT_WITH_SCALE_CONV(Long,int,Short,short);
ODBCCONVERT_WITH_SCALE_CONV(Long,int,Long,int);
ODBCCONVERT_WITH_SCALE_CONV(Long,int,Float,float);
ODBCCONVERT_WITH_SCALE_CONV(Long,int,Double,double);
ODBCCONVERT_WITH_SCALE_CONV(Long,int,Bigint,QUAD);
ODBCCONVERT_CONV_TO_STRING(Long,int,10);
ODBCCONVERT_CONV_TO_STRINGW(Long,int,10);
ODBCCONVERT_CONVTAGNUMERIC(Long,int);

////////////////////////////////////////////////////////////////////////
// Float
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONVROUND(Float,float,TinyInt,char);
ODBCCONVERT_CONVROUND(Float,float,Short,short);
ODBCCONVERT_CONVROUND(Float,float,Long,int);
ODBCCONVERT_CONV(Float,float,Boolean,bool);
ODBCCONVERT_CONV(Float,float,Float,float);
ODBCCONVERT_CONV(Float,float,Double,double);
ODBCCONVERT_CONVROUND(Float,float,Bigint,QUAD);

int OdbcConvert::convFloatToString(DescRecord * from, DescRecord * to)
{ return floatToText<float, SQLCHAR>(from, to); }

int OdbcConvert::convFloatToStringW(DescRecord * from, DescRecord * to)
{ return floatToText<float, SQLWCHAR>(from, to); }

////////////////////////////////////////////////////////////////////////
// Double
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONVROUND(Double,double,TinyInt,char);
ODBCCONVERT_CONVROUND(Double,double,Short,short);
ODBCCONVERT_CONVROUND(Double,double,Long,int);
ODBCCONVERT_CONV(Double,double,Boolean,bool);
ODBCCONVERT_CONV(Double,double,Float,float);
ODBCCONVERT_CONV(Double,double,Double,double);
ODBCCONVERT_CONVROUND(Double,double,Bigint,QUAD);

int OdbcConvert::convDoubleToTagNumeric(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	QUAD *number = (QUAD*)( pointer + 3 );
	*number = (QUAD)(*(double*)getAdressBindDataFrom( (char*)from->dataPtr ) * (QUAD)listScale[from->scale] );

	if ( to->scale != from->scale )
	{
		if ( to->scale > from->scale )
			*number *= listScale[to->scale-from->scale];
		else /* if ( to->scale < from->scale )	*/
		{
			if ( to->scale )
			{
				QUAD round = 5 * listScale[from->scale - to->scale - 1];

				if ( *number > 0 )
					*number += round;
				else if ( *number < 0 )
					*number -= round;
			}
			*number /= listScale[from->scale - to->scale];
		}
	}

	*pointer++ = (char)to->precision;
	*pointer++ = (char)to->scale;

	if ( *number < 0 )
		*number = -*number,
		*pointer++ = 0;
	else
		*pointer++ = 1;

	*++number = 0;

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagSQL_NUMERIC_STRUCT), to);


	return SQL_SUCCESS;
}

int OdbcConvert::convDoubleToString(DescRecord * from, DescRecord * to)
{ return floatToText<double, SQLCHAR>(from, to); }

int OdbcConvert::convDoubleToStringW(DescRecord * from, DescRecord * to)
{ return floatToText<double, SQLWCHAR>(from, to); }

////////////////////////////////////////////////////////////////////////
// Bigint
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_BIGINT_CONV(Boolean,bool);
ODBCCONVERT_BIGINT_CONV(TinyInt,char);
ODBCCONVERT_BIGINT_CONV(Short,short);
ODBCCONVERT_BIGINT_CONV(Long,int);
ODBCCONVERT_BIGINT_CONV(Float,float);
ODBCCONVERT_BIGINT_CONV(Double,double);
ODBCCONVERT_WITH_SCALE_CONV(Bigint,QUAD,Float,float);
ODBCCONVERT_WITH_SCALE_CONV(Bigint,QUAD,Double,double);
ODBCCONVERT_BIGINT_CONV(Bigint,QUAD);
ODBCCONVERT_CONV_TO_BINARY(Bigint,QUAD,18);
ODBCCONVERT_CONV_TO_STRING(Bigint,QUAD,18);
ODBCCONVERT_CONV_TO_STRINGW(Bigint,QUAD,18);
ODBCCONVERT_CONVTAGNUMERIC(Bigint,QUAD);

////////////////////////////////////////////////////////////////////////
// Numeric,Decimal
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(Numeric,QUAD,Boolean,bool);
ODBCCONVERT_CONV(Numeric,QUAD,TinyInt,char);
ODBCCONVERT_CONV(Numeric,QUAD,Short,short);
ODBCCONVERT_CONV(Numeric,QUAD,Long,int);
ODBCCONVERT_CONV(Numeric,QUAD,Float,float);
ODBCCONVERT_CONV(Numeric,QUAD,Double,double);
ODBCCONVERT_CONV(Numeric,QUAD,Bigint,QUAD);

////////////////////////////////////////////////////////////////////////
// TagNumeric
////////////////////////////////////////////////////////////////////////

ODBCCONVERTTAG_NUMERIC_CONV(TinyInt,char);
ODBCCONVERTTAG_NUMERIC_CONV(Short,short);
ODBCCONVERTTAG_NUMERIC_CONV(Long,int);
ODBCCONVERTTAG_NUMERIC_CONV_FLOAT(Float,float);
ODBCCONVERTTAG_NUMERIC_CONV_FLOAT(Double,double);
ODBCCONVERTTAG_NUMERIC_CONV(Bigint,QUAD);
ODBCCONVERT_CONVTAGNUMERIC(Numeric,QUAD);

////////////////////////////////////////////////////////////////////////
#define ODBCCONVERT_TEMP_CONV(TYPE_FROM,TYPE_TO,C_TYPE_TO)										\
int OdbcConvert::conv##TYPE_FROM##To##TYPE_TO(DescRecord * from, DescRecord * to)				\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL( pointer );															\
																								\
	if ( indicatorTo )																			\
		setIndicatorPtr(indicatorTo, 0, to);													\
																								\
	return SQL_SUCCESS;																			\
}																								\
																								\
////////////////////////////////////////////////////////////////////////
// Date
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(Date,int,Long,int);
ODBCCONVERT_CONV(Date,int,Float,float);
ODBCCONVERT_CONV(Date,int,Double,double);
ODBCCONVERT_CONV(Date,int,Bigint,QUAD);

// Store converted text in a character parameter. The converters write it to a
// local buffer first: the parameter's own buffer has no room for a terminating
// NUL, and a value that does not fit has to fail instead of being cut.
int OdbcConvert::setParamText(DescRecord * to, char * pointer, const char * text, int len)
{
	if (to->isBlobOrArray)
	{
		// pointer is the place of the BLOB id, the text goes into a new BLOB
		if (len < 0 || !to->dataBlobPtr || !to->dataBlobPtr->isClob())
			return parentStmt->sqlReturn(SQL_ERROR, "07006", "Restricted data type attribute violation");
		to->dataBlobPtr->writeBlob(pointer, (char*)text, len);
		return SQL_SUCCESS;
	}

	if (len < 0 || (SQLULEN)len > (SQLULEN)to->length)
		return parentStmt->sqlReturn(SQL_ERROR, "22001", "String data, right truncation");

	memcpy(pointer, text, len);
	to->headSqlVarPtr->setSqlLen((short)len);

	return SQL_SUCCESS;
}

int OdbcConvert::convDateToString(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	SQLUSMALLINT mday, month;
	SQLSMALLINT year;
	char* source = (char*)getAdressBindDataFrom((char*)from->dataPtr);

	if (to->isIndicatorSqlDa)
	{
		tagDATE_STRUCT* tagDt = (tagDATE_STRUCT*)source;
		year = tagDt->year;
		month = tagDt->month;
		mday = tagDt->day;
	}
	else
		decode_sql_date(*(int*)source, mday, month, year);

	if ( to->isIndicatorSqlDa )
	{
		char text[64];
		int len = snprintf(text, sizeof(text), "%04d-%02d-%02d",year,month,mday);
		return setParamText(to, pointer, text, len);
	}

	char text[64];
	snprintf(text, sizeof(text), "%04d-%02d-%02d",year,month,mday);
	return putText(to, indicatorTo, pointer, text);
}

// Text in the buffer of the application, always null-terminated.
int OdbcConvert::putText(DescRecord* to, SQLLEN* indicator, char* out, const char* text)
{
	const size_t count = strlen(text);
	const size_t slots = to->length > 0 ? (size_t)to->length : 0;
	const size_t copied = !slots ? 0 : count < slots ? count : slots - 1;
	memcpy(out, text, copied);
	if (slots)
		out[copied] = 0;

	if ( indicator )
		setIndicatorPtr(indicator, (SQLLEN)count, to);

	return copied < count
		? parentStmt->sqlReturn(SQL_SUCCESS_WITH_INFO, "01004", "String data, right truncated")
		: SQL_SUCCESS;
}

int OdbcConvert::putWideText(DescRecord* to, SQLLEN* indicator, SQLWCHAR* out, const char* text)
{
	const size_t count = strlen(text);
	const size_t slots = to->length > 0 ? (size_t)to->length / sizeof(SQLWCHAR) : 0;
	const size_t copied = !slots ? 0 : count < slots ? count : slots - 1;
	for (size_t i = 0; i < copied; ++i)
		out[i] = (SQLWCHAR)(unsigned char)text[i];
	if (slots)
		out[copied] = 0;

	const SQLLEN bytes = (SQLLEN)(count * sizeof(SQLWCHAR));
	if (to->isIndicatorSqlDa)
		to->headSqlVarPtr->setSqlLen((int)bytes);
	else if (indicator)
		setIndicatorPtr(indicator, bytes, to);

	if (copied < count)
		return parentStmt->sqlReturn(SQL_SUCCESS_WITH_INFO, "01004", "String data, right truncated");
	return SQL_SUCCESS;
}

int OdbcConvert::convDateToStringW(DescRecord * from, DescRecord * to)
{
	SQLWCHAR *pointer = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointer );

	SQLUSMALLINT mday, month;
	SQLSMALLINT year;

	decode_sql_date(*(int*)getAdressBindDataFrom((char*)from->dataPtr), mday, month, year);
	char text[64];

	snprintf(text, sizeof(text), "%04d-%02d-%02d",year,month,mday);

	return putWideText(to, indicatorTo, pointer, text);
}

int OdbcConvert::convDateToTagDate(DescRecord * from, DescRecord * to)
{
	tagDATE_STRUCT * tagDt = (tagDATE_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagDt );

	decode_sql_date(*(int*)getAdressBindDataFrom((char*)from->dataPtr), tagDt->day, tagDt->month, tagDt->year);

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagDATE_STRUCT), to);

	return SQL_SUCCESS;
}

int OdbcConvert::convDateToBinary(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	SQLUSMALLINT mday, month;
	SQLSMALLINT year;

	decode_sql_date(*(int*)getAdressBindDataFrom((char*)from->dataPtr), mday, month, year);
	int outlen = to->length;

	if ( outlen == sizeof(tagDATE_STRUCT) ) // tagDate
	{
		tagDATE_STRUCT *pt = (tagDATE_STRUCT*)pointer;
		pt->year = year;
		pt->day = mday;
		pt->month = month;
	}
	else if ( outlen == 4 ) // DOS date
	{
		shortDate *pt = (shortDate*)pointer;
		pt->year = year;
		pt->day = (char)mday;
		pt->month = (char)month;
	}
	else
	{
		tagDATE_STRUCT tagDt;
		tagDt.year = year;
		tagDt.day = mday;
		tagDt.month = month;
		memcpy( pointer, &tagDt, outlen );
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(outlen);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, outlen, to);

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagDateToDate(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagDATE_STRUCT * tagDt = (tagDATE_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);

	*(int*)pointer = encode_sql_date ( tagDt->day, tagDt->month, tagDt->year );

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagDateToDateTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagDATE_STRUCT * tagDt = (tagDATE_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);

	int nday = encode_sql_date ( tagDt->day, tagDt->month, tagDt->year );

	const QUAD stamp = MAKEQUAD( nday, 0 );
	memcpy(pointer, &stamp, sizeof(stamp));	// the address may not be aligned

	return SQL_SUCCESS;
}

// for use App from SqlDa
int OdbcConvert::convDateToTagTimestamp(DescRecord * from, DescRecord * to)
{
	tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagTs );

	decode_sql_date(*(int*)getAdressBindDataFrom((char*)from->dataPtr), tagTs->day, tagTs->month, tagTs->year);
	tagTs->hour = tagTs->minute = tagTs->second = 0;
	tagTs->fraction = 0;

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagTIMESTAMP_STRUCT), to);

	return SQL_SUCCESS;
}

////////////////////////////////////////////////////////////////////////
// Time
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(Time,int,Long,int);
ODBCCONVERT_CONV(Time,int,Float,float);
ODBCCONVERT_CONV(Time,int,Double,double);
ODBCCONVERT_CONV(Time,int,Bigint,QUAD);

int OdbcConvert::convTimeToString(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	SQLUSMALLINT hour, minute, second;
	int nnano = 0;
	char* source = (char*)getAdressBindDataFrom((char*)from->dataPtr);

	if (to->isIndicatorSqlDa)
	{
		tagTIME_STRUCT* tagTm = (tagTIME_STRUCT*)source;
		hour = tagTm->hour;
		minute = tagTm->minute;
		second = tagTm->second;
	}
	else
	{
		int ntime = *(int*)source;
		nnano = ntime % ISC_TIME_SECONDS_PRECISION;
		decode_sql_time(ntime, hour, minute, second);
	}

	if ( to->isIndicatorSqlDa )
	{
		char text[64];
		int len = snprintf(text, sizeof(text), "%02d:%02d:%02d", hour, minute, second);
		return setParamText(to, pointer, text, len);
	}

	char text[64];
	if ( nnano )
		snprintf(text, sizeof(text), "%02d:%02d:%02d.%04d",hour, minute, second, nnano);
	else
		snprintf(text, sizeof(text), "%02d:%02d:%02d",hour, minute, second);
	return putText(to, indicatorTo, pointer, text);
}

int OdbcConvert::convTimeToStringW(DescRecord * from, DescRecord * to)
{
	SQLWCHAR *pointer = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointer );

	SQLUSMALLINT hour, minute, second;
	int ntime = *(int*)getAdressBindDataFrom((char*)from->dataPtr);
	int nnano = ntime % ISC_TIME_SECONDS_PRECISION;

	decode_sql_time(ntime, hour, minute, second);

	char text[64];

	if ( nnano )
		snprintf(text, sizeof(text), "%02d:%02d:%02d.%04d",hour, minute, second, nnano);
	else
		snprintf(text, sizeof(text), "%02d:%02d:%02d",hour, minute, second);

	return putWideText(to, indicatorTo, pointer, text);
}

int OdbcConvert::convTimeToTagTime(DescRecord * from, DescRecord * to)
{
	tagTIME_STRUCT * tagTm = (tagTIME_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagTm );

	decode_sql_time(*(int*)getAdressBindDataFrom((char*)from->dataPtr), tagTm->hour, tagTm->minute, tagTm->second);

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagTIME_STRUCT), to);

	return SQL_SUCCESS;
}

int OdbcConvert::convTimeToBinary(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	SQLUSMALLINT hour, minute, second;
	int ntime = *(int*)getAdressBindDataFrom((char*)from->dataPtr);
	int nnano = ntime % ISC_TIME_SECONDS_PRECISION;

	decode_sql_time(ntime, hour, minute, second);

	int outlen = to->length;

	if ( outlen == sizeof(tagTIME_STRUCT) ) // tagTime
	{
		tagTIME_STRUCT *pt = (tagTIME_STRUCT*)pointer;
		pt->hour = hour;
		pt->minute = minute;
		pt->second = second;
	}
	else if ( outlen == 4 ) // DOS date
	{
		shortTime *pt = (shortTime*)pointer;
		pt->hour = (unsigned char)hour;
		pt->minute = (unsigned char)minute;
		pt->second = (unsigned char)second;
		if ( nnano ) nnano = (10000 + nnano) / 100 - 100;
		pt->hsecond = (unsigned char)nnano;
	}
	else
	{
		tagTIME_STRUCT tagTm;
		tagTm.hour = hour;
		tagTm.minute = minute;
		tagTm.second = second;
		memcpy( pointer, &tagTm, outlen );
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(outlen);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, outlen, to);

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagTimeToTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagTIME_STRUCT * tagTm = (tagTIME_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);

	*(int*)pointer = encode_sql_time ( tagTm->hour, tagTm->minute, tagTm->second );

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagTimeToDateTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagTIME_STRUCT * tagTm = (tagTIME_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);

	int ntime = encode_sql_time ( tagTm->hour, tagTm->minute, tagTm->second );
	int nday = encode_sql_date ( 1, 1, 100 ); // min validate date for server

	const QUAD stamp = MAKEQUAD( nday, ntime );
	memcpy(pointer, &stamp, sizeof(stamp));	// the address may not be aligned

	return SQL_SUCCESS;
}

int OdbcConvert::convTimeToTagTimestamp(DescRecord * from, DescRecord * to)
{
	tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagTs );

	int ntime = *(int*)getAdressBindDataFrom((char*)from->dataPtr);
	decode_sql_time(ntime, tagTs->hour, tagTs->minute, tagTs->second);
	tagTs->day = tagTs->month = tagTs->year = 0;
	tagTs->fraction = (ntime % ISC_TIME_SECONDS_PRECISION) * STD_TIME_SECONDS_PRECISION;

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagTIMESTAMP_STRUCT), to);

	return SQL_SUCCESS;
}


////////////////////////////////////////////////////////////////////////
// DateTime
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_CONV(DateTime,QUAD,Double,double);
ODBCCONVERT_CONV(DateTime,QUAD,Bigint,QUAD);

int OdbcConvert::convDateTimeToString(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	char* source = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	SQLUSMALLINT mday, month;
	SQLSMALLINT year;
	SQLUSMALLINT hour, minute, second;
	int nnano = 0;

	if (to->isIndicatorSqlDa)
	{
		tagTIMESTAMP_STRUCT* tagTs = (tagTIMESTAMP_STRUCT*)source;
		year = tagTs->year;
		month = tagTs->month;
		mday = tagTs->day;
		hour = tagTs->hour;
		minute = tagTs->minute;
		second = tagTs->second;
		nnano = (int)(tagTs->fraction / (1000000000 / ISC_TIME_SECONDS_PRECISION));
	}
	else
	{
		QUAD pointerFrom = loadQuad(source);
		int ndate = LO_LONG(pointerFrom);
		int ntime = HI_LONG(pointerFrom);
		nnano = ntime % ISC_TIME_SECONDS_PRECISION;
		decode_sql_date(ndate, mday, month, year);
		decode_sql_time(ntime, hour, minute, second);
	}
	char text[64];
	int len;
	if ( nnano )
		len = snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d.%04d",year,month,mday,hour, minute, second, nnano);
	else
		len = snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d",year,month,mday,hour, minute, second);

	if ( to->isIndicatorSqlDa )
		return setParamText(to, pointer, text, len);
	return putText(to, indicatorTo, pointer, text);
}

int OdbcConvert::convDateTimeToStringW(DescRecord * from, DescRecord * to)
{
	SQLWCHAR *pointer = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointer );

	QUAD pointerFrom = loadQuad(getAdressBindDataFrom((char*)from->dataPtr));
	int ndate = LO_LONG(pointerFrom);
	int ntime = HI_LONG(pointerFrom);
	int nnano = ntime % ISC_TIME_SECONDS_PRECISION;
	SQLUSMALLINT mday, month;
	SQLSMALLINT year;
	SQLUSMALLINT hour, minute, second;

	decode_sql_date(ndate, mday, month, year);
	decode_sql_time(ntime, hour, minute, second);
	char text[64];

	if ( nnano )
		snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d.%04d",year,month,mday,hour, minute, second, nnano );
	else
		snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d:%02d",year,month,mday,hour, minute, second );

	return putWideText(to, indicatorTo, pointer, text);
}

int OdbcConvert::convDateTimeToTagDate(DescRecord * from, DescRecord * to)
{
	tagDATE_STRUCT * tagDt = (tagDATE_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagDt );

	const QUAD number = loadQuad(getAdressBindDataFrom((char*)from->dataPtr));
	int nday = LO_LONG(number);

	decode_sql_date(nday, tagDt->day, tagDt->month, tagDt->year);

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagDATE_STRUCT), to);

	return HI_LONG(number) ? fractionLost(to) : SQL_SUCCESS;
}

int OdbcConvert::convDateTimeToTagTime(DescRecord * from, DescRecord * to)
{
	tagTIME_STRUCT * tagTm = (tagTIME_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagTm );

	int ntime = HI_LONG ( loadQuad(getAdressBindDataFrom((char*)from->dataPtr)) );

	decode_sql_time(ntime, tagTm->hour, tagTm->minute, tagTm->second);

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagTIME_STRUCT), to);

	return SQL_SUCCESS;
}

int OdbcConvert::convDateTimeToTagDateTime(DescRecord * from, DescRecord * to)
{
	tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( tagTs );

	const QUAD number = loadQuad(getAdressBindDataFrom((char*)from->dataPtr));

	int nday = LO_LONG(number);
	int ntime = HI_LONG(number);

	if ( ntime < 0 ) 
		ntime = 0;

	decode_sql_date(nday, tagTs->day, tagTs->month, tagTs->year);
	decode_sql_time(ntime, tagTs->hour, tagTs->minute, tagTs->second);
	tagTs->fraction = (ntime % ISC_TIME_SECONDS_PRECISION) * STD_TIME_SECONDS_PRECISION;

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagTIMESTAMP_STRUCT), to);

	return SQL_SUCCESS;
}

int OdbcConvert::convDateTimeToBinary(DescRecord * from, DescRecord * to)
{
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	const QUAD number = loadQuad(getAdressBindDataFrom((char*)from->dataPtr));

	int nday = LO_LONG(number);
	int ntime = HI_LONG(number);
	int outlen = to->length;

	if ( outlen == sizeof(tagTIMESTAMP_STRUCT) ) // tagTimestamp
	{
		tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)pointer;
		decode_sql_date(nday, tagTs->day, tagTs->month, tagTs->year);
		decode_sql_time(ntime, tagTs->hour, tagTs->minute, tagTs->second);
		tagTs->fraction = (ntime % ISC_TIME_SECONDS_PRECISION) * STD_TIME_SECONDS_PRECISION;
	}
	else if ( outlen == 8 ) // DOS date/time
	{
		tagTIMESTAMP_STRUCT tagTs;

		decode_sql_date(nday, tagTs.day, tagTs.month, tagTs.year);
		decode_sql_time(ntime, tagTs.hour, tagTs.minute, tagTs.second);
		tagTs.fraction = (ntime % ISC_TIME_SECONDS_PRECISION);

		if ( tagTs.fraction ) 
			tagTs.fraction = (10000 + tagTs.fraction) / 100 - 100;

		shortDate *ptd = (shortDate*)pointer;
		ptd->year = tagTs.year;
		ptd->day = (char)tagTs.day;
		ptd->month = (char)tagTs.month;

		shortTime *ptt = (shortTime*)(pointer + 4);
		ptt->hour = (unsigned char)tagTs.hour;
		ptt->minute = (unsigned char)tagTs.minute;
		ptt->second = (unsigned char)tagTs.second;
		ptt->hsecond = (unsigned char)tagTs.fraction;
	}
	else
	{
		tagTIMESTAMP_STRUCT tagTs;

		decode_sql_date(nday, tagTs.day, tagTs.month, tagTs.year);
		decode_sql_time(ntime, tagTs.hour, tagTs.minute, tagTs.second);
		tagTs.fraction = (ntime % ISC_TIME_SECONDS_PRECISION) * STD_TIME_SECONDS_PRECISION;
		memcpy( pointer, &tagTs, outlen );
	}

	if ( indicatorTo && !to->isIndicatorSqlDa )
		setIndicatorPtr(indicatorTo, sizeof(tagTIMESTAMP_STRUCT), to);

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagDateTimeToDate(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);

	*(int*)pointer = encode_sql_date ( tagTs->day, tagTs->month, tagTs->year );

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagDateTimeToTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	int &ntime = *(int*)getAdressBindDataTo((char*)to->dataPtr);

	ntime = encode_sql_time ( tagTs->hour, tagTs->minute, tagTs->second );
	ntime += tagTs->fraction / STD_TIME_SECONDS_PRECISION;

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferTagDateTimeToDateTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	tagTIMESTAMP_STRUCT * tagTs = (tagTIMESTAMP_STRUCT*)getAdressBindDataFrom((char*)from->dataPtr);
	char* pointer = (char*)getAdressBindDataTo((char*)to->dataPtr);

	int nday = encode_sql_date ( tagTs->day, tagTs->month, tagTs->year );
	int ntime = encode_sql_time ( tagTs->hour, tagTs->minute, tagTs->second );

	ntime += tagTs->fraction / STD_TIME_SECONDS_PRECISION;

	const QUAD stamp = MAKEQUAD( nday, ntime );
	memcpy(pointer, &stamp, sizeof(stamp));	// the address may not be aligned

	return SQL_SUCCESS;
}

////////////////////////////////////////////////////////////////////////
// Blob
////////////////////////////////////////////////////////////////////////

ODBCCONVERT_BLOB_CONV(TinyInt,char);
ODBCCONVERT_BLOB_CONV(Short,short);
ODBCCONVERT_BLOB_CONV(Long,int);
ODBCCONVERT_BLOB_CONV(Float,float);
ODBCCONVERT_BLOB_CONV(Double,double);
ODBCCONVERT_BLOB_CONV(Bigint,QUAD);

int OdbcConvert::convBlobToBlob(DescRecord * from, DescRecord * to)
{
	SQLRETURN ret = SQL_SUCCESS;
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	char * ptBlob = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	Blob *& blob = from->dataBlobPtr;
	int dataRemaining = 0;

	if ( blob )
	{
		bool directOpen = false;
		bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

		if ( !fetched )
		{ // attach new blob
			from->dataOffset = 0;
			from->startedReturnSQLData = false;
			if ( !fetched || blob->getOffset() )
			{
				if ( parentStmt->isStaticCursor() )
					blob->attach ( ptBlob, parentStmt->isStaticCursor(), false );
				else if ( blob->isArray() || !statusReturnData )
					blob->bind ( *parentStmt, ptBlob );
				else
				{
					blob->directOpenBlob ( ptBlob );
					directOpen = true;
				}
			}
			from->currentFetched = parentStmt->getCurrentFetched();
		}

		dataRemaining = blob->length() - from->dataOffset;

		if ( !to->length )
			;
		else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
		{
			from->dataOffset = 0;
			ret = SQL_NO_DATA;
		}
		else
		{
			from->startedReturnSQLData = true;
			int len = MIN(dataRemaining, MAX(0, (int)to->length));
			int lenRead;
			 
			if ( pointer )
			{
				if ( len > 0 ) 
				{
					if ( blob->isArray() )
						blob->getBinary (from->dataOffset, len, pointer);
					else if ( directOpen )
						blob->directFetchBlob((char*)pointer, len, lenRead);
					else 
						blob->getBytes (from->dataOffset, len, pointer);
				}

				if ( !statusReturnData )
					from->dataOffset += len;

				if ( len && len < dataRemaining )
				{
					OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
					ret = SQL_SUCCESS_WITH_INFO;
				}
			}
		}

		if ( directOpen )
			blob->directCloseBlob();
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(dataRemaining);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, dataRemaining, to);

	return ret;
}

int OdbcConvert::convBlobToBinary(DescRecord * from, DescRecord * to)
{
	SQLRETURN ret = SQL_SUCCESS;
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	char * ptBlob = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	Blob *& blob = from->dataBlobPtr;
	int dataRemaining = 0;

	if ( blob )
	{
		bool directOpen = false;
		bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

		if ( !fetched )
		{ // attach new blob
			from->dataOffset = 0;
			from->startedReturnSQLData = false;
			if ( !fetched || blob->getOffset() )
			{
				if ( parentStmt->isStaticCursor() )
					blob->attach ( ptBlob, parentStmt->isStaticCursor(), false );
				else if ( blob->isArray() || !statusReturnData )
					blob->bind ( *parentStmt, ptBlob );
				else
				{
					blob->directOpenBlob ( ptBlob );
					directOpen = true;
				}
			}
			from->currentFetched = parentStmt->getCurrentFetched();
		}

		dataRemaining = blob->length() - from->dataOffset;

		if ( !to->length )
			;
		else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
		{
			from->dataOffset = 0;
			ret = SQL_NO_DATA;
		}
		else if ( pointer )
		{
			from->startedReturnSQLData = true;
			int len = MIN(dataRemaining, MAX(0, (int)to->length-1)>>1);
			int lenRead;
		 
			if ( len > 0 ) 
			{
				if ( directOpen )
					blob->directFetchBlob((char*)pointer, len, lenRead);
				else
					blob->getBinary (from->dataOffset, len, pointer);
			}

			if ( !statusReturnData )
				from->dataOffset += len;

			if ( len && len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
		}

		if ( directOpen )
			blob->directCloseBlob();
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(dataRemaining);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, dataRemaining, to);

	return ret;
}

int OdbcConvert::convBlobToString(DescRecord * from, DescRecord * to)
{
	SQLRETURN ret = SQL_SUCCESS;
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointer );

	char * ptBlob = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	Blob *& blob = from->dataBlobPtr;
	int dataRemaining = 0;

	if ( blob )
	{
		bool directOpen = false;
		bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

		if ( !fetched )
		{ // attach new blob
			from->dataOffset = 0;
			from->startedReturnSQLData = false;
			if ( !fetched || blob->getOffset() )
			{
				if ( parentStmt->isStaticCursor() )
					blob->attach ( ptBlob, parentStmt->isStaticCursor(), false );
				else if ( blob->isArray() || !statusReturnData )
					blob->bind ( *parentStmt, ptBlob );
				else
				{
					blob->directOpenBlob ( ptBlob );
					directOpen = true;
				}
			}
			from->currentFetched = parentStmt->getCurrentFetched();
		}

		int length;

		if ( blob->isArray() )
			length = ((BinaryBlob*)blob)->getLength();
		else
		{
			length = blob->length();
			
			if ( blob->isBlob() )
				length *= 2;
		}

		dataRemaining = length - from->dataOffset;

		if ( !to->length )
			;
		else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
		{
			from->dataOffset = 0;
			ret = SQL_NO_DATA;
		}
		else
		{
			from->startedReturnSQLData = true;
			int len = MIN(dataRemaining, MAX(0, (int)to->length-1));
			int lenRead;
			 
			if ( pointer )
			{
				if ( len > 0 ) 
				{
					if ( !directOpen )
					{
						if ( blob->isBlob() )
							blob->getHexString (from->dataOffset/2, len/2, pointer);
						else
							blob->getBytes (from->dataOffset, len, pointer);
					}
					else
					{
						if ( blob->isBlob() )
							blob->directGetSegmentToHexStr((char*)pointer, len/2, lenRead);
						else
							blob->directFetchBlob((char*)pointer, len, lenRead);
					}
				}
				((char*) (pointer)) [len] = 0;

				if ( !statusReturnData )
					from->dataOffset += len;

				if ( len && len < dataRemaining )
				{
					OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
					ret = SQL_SUCCESS_WITH_INFO;
				}
			}
		}

		if ( directOpen )
			blob->directCloseBlob();
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(dataRemaining);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, dataRemaining, to);

	return ret;
}

int OdbcConvert::convBlobToStringW( DescRecord * from, DescRecord * to )
{
	SQLRETURN ret = SQL_SUCCESS;
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointer );

	char * ptBlob = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	Blob *& blob = from->dataBlobPtr;
	int dataRemaining = 0;

	if ( blob )
	{
		bool directOpen = false;
		bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

		if ( !fetched )
		{ // attach new blob
			from->dataOffset = 0;
			from->startedReturnSQLData = false;
			from->freeLocalDataPtr();
			if ( !fetched || blob->getOffset() )
			{
				if ( parentStmt->isStaticCursor() )
					blob->attach ( ptBlob, parentStmt->isStaticCursor(), false );
				else if ( blob->isArray() || !statusReturnData )
					blob->bind ( *parentStmt, ptBlob );
				else
				{
					blob->directOpenBlob ( ptBlob );
					directOpen = true;
				}
			}
			from->currentFetched = parentStmt->getCurrentFetched();
		}

		int length;

		if (blob->isBlob())
		{
			length = blob->length() * 2;
		}
		else if (!from->isLocalDataPtr)
		{
			// we cannot tell the length of the codepage-converted output
			// in advance. so fetch all and convert in advance

			if ( blob->isArray() )
				length = ((BinaryBlob*)blob)->getLength();
			else
				length = blob->length();

			from->allocateLocalDataPtr((length + 1) * sizeof(SQLWCHAR));
			SQLWCHAR *wcs = (SQLWCHAR*) from->localDataPtr;

			if (length)
			{
				char* tmp = new char[length];

				if (!directOpen)
				{
					blob->getBytes(0, length, tmp);
				}
				else
				{
					int lenRead = 0;
					blob->directFetchBlob(tmp, length, lenRead);
					length = lenRead;
				}

				length = (int)mbsToSqlWchar(from->MbsToWcs, wcs, tmp, length);
				delete[] tmp;
			}
			if ( length < 0 )
				length = 0;
			wcs[length] = 0;
		}
		else
		{
			length = sqlWcsLen(((SQLWCHAR*) from->localDataPtr) + from->dataOffset) + from->dataOffset;
		}

		dataRemaining = length - from->dataOffset;

		if ( !to->length )
			;
		else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
		{
			from->dataOffset = 0;
			ret = SQL_NO_DATA;
		}
		else
		{
			from->startedReturnSQLData = true;
			int len = MIN(dataRemaining, MAX(0, to->length / (int)sizeof(SQLWCHAR) - 1));
			 
			if ( pointer )
			{
				if (blob->isBlob())
				{
					len &= ~1;  // we can only return an even number
					if ( len > 0 ) 
					{
						char *tmp = new char[len];

						if ( !directOpen )
						{
							blob->getHexString (from->dataOffset/2, len/2, tmp);
						}
						else
						{
							int lenRead = 0;
							blob->directGetSegmentToHexStr(tmp, len/2, lenRead);
							len = lenRead;
						}

						mbsToSqlWchar( from->MbsToWcs, (SQLWCHAR *)pointer, tmp, len );

						delete [] tmp;
					}
				}
				else
				{
					memcpy((SQLWCHAR*) pointer, ((SQLWCHAR*) from->localDataPtr) + from->dataOffset, len * sizeof(SQLWCHAR));
				}

				((SQLWCHAR *) (pointer)) [len] = 0;

				if ( !statusReturnData )
					from->dataOffset += len;

				if ( len && len < dataRemaining )
				{
					OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
					ret = SQL_SUCCESS_WITH_INFO;
				}
			}
		}

		if ( directOpen )
			blob->directCloseBlob();
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(dataRemaining * sizeof(SQLWCHAR));
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, dataRemaining * sizeof(SQLWCHAR), to);

	return ret;
}

int OdbcConvert::convBinaryToBlob(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);

	SQLRETURN ret = SQL_SUCCESS;
	int len;

	GET_LEN_FROM_OCTETLENGTHPTR;

	len = MIN( len, (int)MAX(0, (int)to->length));

	Blob *& blob = to->dataBlobPtr;

	if ( len > 0 || !blob->isArray() )
	{
		if ( blob->isArray() )
		{
			blob->clear();
			blob->putLongSegment (len, pointerFrom);
			blob->writeBlob( pointerTo );
		}
		else
		{
			blob->directCreateBlob( pointerTo );
			blob->directWriteBlob( pointerFrom, len );
			blob->directCloseBlob();
		}
	}
	else
		setIndicatorPtr(indicatorTo, SQL_NULL_DATA, to);

	return ret;
}

////////////////////////////////////////////////////////////////////////
// String
////////////////////////////////////////////////////////////////////////

#define OFFSET_STRING  0
#define CALC_LEN_STRING  charColumnLength(from, p)

// A CHAR column has no terminator: the value ends with the column at the latest.
static size_t charColumnLength(DescRecord* record, const char* text)
{
	const int multiple = record->headSqlVarPtr ? record->headSqlVarPtr->getSqlMultiple() : 1;
	return strnlen(text, (size_t)record->length * multiple);
}

#define ODBCCONVERT_CONV_STRING_TO(TYPE_FROM,TYPE_TO,C_TYPE_TO)									\
int OdbcConvert::conv##TYPE_FROM##To##TYPE_TO(DescRecord * from, DescRecord * to)				\
{																								\
	SQLPOINTER pointer = getAdressBindDataTo((char*)to->dataPtr);								\
	SQLLEN *indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);						\
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);				\
																								\
	ODBCCONVERT_CHECKNULL_COMMON(C_TYPE_TO);													\
																								\
	const char *p = (const char*)getAdressBindDataFrom((char*)from->dataPtr + OFFSET_STRING);	\
	/* Data from the server is in the connection charset; only application data can be wide */	\
	if ( from->isIndicatorSqlDa )																\
		return textToNumber(to, (C_TYPE_TO*)pointer, p, CALC_LEN_STRING);						\
																								\
	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);				\
	const SQLLEN octets = octetLengthPtr ? *octetLengthPtr : SQL_NTS;							\
	if ( from->conciseType == SQL_C_WCHAR )														\
	{																							\
		const SQLWCHAR *wide = (const SQLWCHAR*)p;												\
		return textToNumber(to, (C_TYPE_TO*)pointer, wide,										\
					octets == SQL_NTS ? sqlWcsLen(wide) : (size_t)octets / sizeof(SQLWCHAR));	\
	}																							\
	return textToNumber(to, (C_TYPE_TO*)pointer, p,												\
						octets == SQL_NTS ? strlen(p) : (size_t)octets);						\
}																								\

// Parses [spaces][+-]digits[.digits][e[+-]digits][spaces] and stores the value
// in the target type, truncating any fraction an integer cannot hold.
template<class Target, class Unit>
int OdbcConvert::textToNumber(DescRecord* to, Target* target, const Unit* text, size_t length)
{
	auto invalid = [this]() { return parentStmt->sqlReturn(SQL_ERROR, "22018", "Invalid character value for cast specification"); };
	auto outOfRange = [this]() { return parentStmt->sqlReturn(SQL_ERROR, "22003", "Numeric value out of range"); };
	auto isSpace = [](Unit c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == 0; };
	auto isDigit = [](Unit c) { return c >= '0' && c <= '9'; };

	const Unit* p = text;
	const Unit* end = text + length;
	while (p < end && isSpace(*p)) ++p;
	while (end > p && isSpace(end[-1])) --end;

	bool negative = false;
	if (p < end && (*p == '+' || *p == '-'))
		negative = *p++ == '-';

	const UQUAD limit = (std::numeric_limits<UQUAD>::max)();
	UQUAD mantissa = 0;
	int exponent = 0;
	int digits = 0;
	int dropped = 0;
	bool fraction = false;
	for (; p < end; ++p)
	{
		if (isDigit(*p))
		{
			const unsigned int digit = (unsigned int)(*p - '0');
			++digits;
			if (mantissa <= (limit - digit) / 10)
			{
				mantissa = mantissa * 10 + digit;
				if (fraction) --exponent;
			}
			else if (!fraction)
				++exponent, ++dropped;	// beyond the precision of 64 bits
		}
		else if (*p == '.' && !fraction)
			fraction = true;
		else
			break;
	}
	if (!digits)
		return invalid();

	if (p < end && (*p == 'e' || *p == 'E'))
	{
		++p;
		bool negativeExponent = false;
		if (p < end && (*p == '+' || *p == '-'))
			negativeExponent = *p++ == '-';
		if (p >= end || !isDigit(*p))
			return invalid();
		int value = 0;
		for (; p < end && isDigit(*p); ++p)
			if (value < 100000) value = value * 10 + (int)(*p - '0');
		exponent += negativeExponent ? -value : value;
	}
	if (p != end)
		return invalid();

	exponent -= to->scale;

	if constexpr (std::is_floating_point<Target>::value)
	{
		double value = (double)mantissa;
		if (mantissa && exponent > 0)
			value *= std::pow(10.0, exponent);
		else if (mantissa && exponent < 0)
			value /= std::pow(10.0, -exponent);
		if (!(value <= (double)(std::numeric_limits<Target>::max)()))
			return outOfRange();
		*target = (Target)(negative ? -value : value);
	}
	else
	{
		// A dropped integer digit that the scale does not shift out means overflow.
		if (dropped && exponent >= dropped)
			return outOfRange();
		bool exact = true;
		for (; exponent < 0 && mantissa; ++exponent)
		{
			exact = exact && mantissa % 10 == 0;
			mantissa /= 10;
		}
		for (; exponent > 0 && mantissa; --exponent)
		{
			if (mantissa > limit / 10)
				return outOfRange();
			mantissa *= 10;
		}
		const bool isUnsigned = !to->isIndicatorSqlDa &&
			(to->conciseType == SQL_C_UTINYINT || to->conciseType == SQL_C_USHORT ||
			 to->conciseType == SQL_C_ULONG || to->conciseType == SQL_C_UBIGINT);
		const UQUAD signBit = (UQUAD)1 << (sizeof(Target) * 8 - 1);
		const UQUAD highest = isUnsigned ? signBit - 1 + signBit : signBit - 1;
		const UQUAD lowest = isUnsigned ? 0 : signBit;		// magnitude of the minimum
		if (mantissa > (negative ? lowest : highest))
			return outOfRange();
		const UQUAD bits = negative ? (UQUAD)0 - mantissa : mantissa;
		memcpy(target, &bits, sizeof(Target));		// little-endian low bytes
		if (!exact)
			return fractionLost(to);
	}
	return SQL_SUCCESS;
}

ODBCCONVERT_CONV_STRING_TO(String,TinyInt,char);
ODBCCONVERT_CONV_STRING_TO(String,Short,short);
ODBCCONVERT_CONV_STRING_TO(String,Long,int);
ODBCCONVERT_CONV_STRING_TO(String,Float,float);
ODBCCONVERT_CONV_STRING_TO(String,Double,double);
ODBCCONVERT_CONV_STRING_TO(String,Bigint,QUAD);
ODBCCONVERT_CONV_STRING_TO(StringW,TinyInt,char);
ODBCCONVERT_CONV_STRING_TO(StringW,Short,short);
ODBCCONVERT_CONV_STRING_TO(StringW,Long,int);
ODBCCONVERT_CONV_STRING_TO(StringW,Float,float);
ODBCCONVERT_CONV_STRING_TO(StringW,Double,double);
ODBCCONVERT_CONV_STRING_TO(StringW,Bigint,QUAD);

int OdbcConvert::convStringToString(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointerTo );

	bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

	if ( !fetched )
	{ // new row read
		from->dataOffset = 0;
		from->startedReturnSQLData = false;
		from->currentFetched = parentStmt->getCurrentFetched();
	}

	SQLRETURN ret = SQL_SUCCESS;
	int length = from->length;
	// Firebird CHAR stores padding up to its physical byte width. Keep the
	// declared number of characters, including logical trailing spaces.
	const bool unicode = from->type == JDBC_WCHAR && from->headSqlVarPtr;
	if (unicode)
	{
		const int capacity = length * from->headSqlVarPtr->getSqlMultiple();
		int bytes = 0;
		for (int i = 0; i < length && bytes < capacity; ++i)
		{
			++bytes;
			while (bytes < capacity && (pointerFrom[bytes] & 0xc0) == 0x80) ++bytes;
		}
		length = bytes;
	}
	int dataRemaining = MAX(0, length - (int)from->dataOffset);

	if ( !to->length )
		length = dataRemaining;
	else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
	{
		from->dataOffset = 0;
		ret = SQL_NO_DATA;
	}
	else
	{
		from->startedReturnSQLData = true;
		int len = to->length > dataRemaining ? dataRemaining : (to->length > 0 ? (int)to->length - 1 : 0);
		if (unicode && len < dataRemaining)
			while (len > 0 && (pointerFrom[from->dataOffset + len] & 0xc0) == 0x80) --len;
		 
		if ( !pointerTo )
			length = dataRemaining;
		else
		{
			if( len > 0 )
				memcpy ( pointerTo, pointerFrom + from->dataOffset, len );

			pointerTo[ len ] = '\0';

			if ( !statusReturnData )
				from->dataOffset += len;

			if ( len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
				
			length = dataRemaining;
		}
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(length);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, length, to);

	return ret;
}

int OdbcConvert::convStringToStringW(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	SQLWCHAR * pointerFromWcs;
	SQLWCHAR * pointerTo = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointerTo );

	SQLRETURN ret = SQL_SUCCESS;
	int length;
	bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

	if ( !fetched )
	{ // new row read
		from->dataOffset = 0;
		from->startedReturnSQLData = false;
		from->currentFetched = parentStmt->getCurrentFetched();

		if (!to->isLocalDataPtr)
			to->allocateLocalDataPtr((from->getBufferLength() + 1) * sizeof(SQLWCHAR));

		pointerFromWcs = (SQLWCHAR*) to->localDataPtr;

		length = (int)mbsToSqlWchar( from->MbsToWcs, pointerFromWcs, pointerFrom, from->length * from->headSqlVarPtr->getSqlMultiple() );
		if ( length < 0 )
			length = 0;

		// The declared length counts characters; a surrogate pair is one.
		int characters = 0, units = 0;
		while (units < length && characters < from->length)
		{
			const bool pair = units + 1 < length && (pointerFromWcs[units] & 0xfc00) == 0xd800;
			units += pair ? 2 : 1;
			++characters;
		}
		length = units;
		while (characters++ < from->length)
			pointerFromWcs[length++] = (SQLWCHAR)' ';

		pointerFromWcs[length] = 0;
	}
	else
	{
		pointerFromWcs = (SQLWCHAR*) to->localDataPtr;
		length = sqlWcsLen(pointerFromWcs + from->dataOffset) + from->dataOffset;
	}

	int dataRemaining = length - from->dataOffset;

	if ( !to->length )
		;
	else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
	{
		from->dataOffset = 0;
		ret = SQL_NO_DATA;
	}
	else
	{
		from->startedReturnSQLData = true;
		int len = MIN(dataRemaining, MAX(0, (int)(to->length / sizeof( SQLWCHAR )) - 1 ));
		 
		if ( pointerTo )
		{
			memcpy(pointerTo, pointerFromWcs + from->dataOffset, len * sizeof(SQLWCHAR));
			pointerTo[len] = 0;

			from->dataOffset += len;

			if ( len && len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
		}
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(dataRemaining * sizeof( SQLWCHAR ));
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, dataRemaining * sizeof(SQLWCHAR), to);

	return ret;
}

// for use App to SqlDa
int OdbcConvert::convStringToVarString(DescRecord * from, DescRecord * to)
{	
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);

	SQLRETURN ret = SQL_SUCCESS;
	unsigned short &lenVar = *(unsigned short*)pointerTo;
	int len;

	GET_LEN_FROM_OCTETLENGTHPTR;

	lenVar = MIN( len, (int)MAX(0, (int)to->length));

	if( lenVar > 0 )
		memcpy ( pointerTo+2, pointerFrom, lenVar);

	if (lenVar && (int)lenVar > (int)to->length)
	{
		OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
//		if (error)
//			error->setColumnNumber (column, rowNumber);
		ret = SQL_SUCCESS_WITH_INFO;
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(lenVar);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, lenVar, to); /* attention here */

	return ret;
}

// for use App to SqlDa
int OdbcConvert::convStringToBlob(DescRecord * from, DescRecord * to)
{	
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);

	SQLRETURN ret = SQL_SUCCESS;
	int len;

	GET_LEN_FROM_OCTETLENGTHPTR;

	len = MIN( len, (int)MAX(0, (int)to->length));

	if ( len <= 0 && to->dataBlobPtr->isArray() )
		setIndicatorPtr(indicatorTo, SQL_NULL_DATA, to);
	else if ( !to->dataBlobPtr->writeStringHexToBlob(pointerTo, pointerFrom, len) )
		return parentStmt->sqlReturn( SQL_ERROR, "22018", "The text for a binary BLOB must have two hexadecimal digits for each byte" );

	return ret;
}

// for use App to SqlDa
int OdbcConvert::convStringWToBlob(DescRecord * from, DescRecord * to)
{	
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	SQLWCHAR * pointerFrom = (SQLWCHAR*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);

	SQLINTEGER len;
	SQLINTEGER lenMbs;
	SQLRETURN ret = SQL_SUCCESS;

	GET_WLEN_FROM_OCTETLENGTHPTR;

	std::vector<wchar_t> source( pointerFrom, pointerFrom + len );
	source.push_back( 0 );
	lenMbs = (SQLUINTEGER)to->WcsToMbs( NULL, source.data(), 0 );
	lenMbs = MIN( lenMbs, (int)MAX(0, (int)to->length));

	std::vector<char> text( lenMbs + 1 );
	if ( lenMbs > 0 )
		lenMbs = (SQLUINTEGER)to->WcsToMbs( text.data(), source.data(), lenMbs );

	if ( lenMbs <= 0 && to->dataBlobPtr->isArray() )
		setIndicatorPtr(indicatorTo, SQL_NULL_DATA, to);
	else if ( !to->dataBlobPtr->writeStringHexToBlob(pointerTo, text.data(), lenMbs) )
		return parentStmt->sqlReturn( SQL_ERROR, "22018", "The text for a binary BLOB must have two hexadecimal digits for each byte" );

	return ret;
}

// for use App to SqlDa
int OdbcConvert::convStreamHexStringToBlob(DescRecord * from, DescRecord * to)
{	
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	Blob * blob = from->dataBlobPtr;

	if ( !blob->isBlob() )
		blob->writeBlob( pointerTo );
	else if ( !blob->writeStreamHexToBlob( pointerTo ) )
		return parentStmt->sqlReturn( SQL_ERROR, "22018", "The text for a binary BLOB must have two hexadecimal digits for each byte" );

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::convStreamToBlob(DescRecord * from, DescRecord * to)
{	
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	from->dataBlobPtr->writeBlob( pointerTo );

	return SQL_SUCCESS;
}

int OdbcConvert::convStringToBinary(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointerTo );

	bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

	if ( !fetched )
	{ // new row read
		from->dataOffset = 0;
		from->startedReturnSQLData = false;
		from->currentFetched = parentStmt->getCurrentFetched();
	}

	SQLRETURN ret = SQL_SUCCESS;
	int length = from->length;
	int dataRemaining = length - from->dataOffset;

	if ( !to->length )
		length = dataRemaining;
	else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
	{
		from->dataOffset = 0;
		ret = SQL_NO_DATA;
	}
	else
	{
		from->startedReturnSQLData = true;
		int len = MIN(dataRemaining, MAX(0, (int)to->length));
		 
		if ( !pointerTo )
			length = dataRemaining;
		else
		{
			if( len > 0 )
				memcpy ( pointerTo, pointerFrom + from->dataOffset, len );

			if ( !statusReturnData )
				from->dataOffset += len;

			if ( len && len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
				
			length = dataRemaining;
		}
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(length);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, length, to);

	return ret;
}

// for use App to SqlDa
int OdbcConvert::transferStringToTinyInt(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	to->headSqlVarPtr->setSqlLen( 1 );

	char * src = pointerFrom;
	char * org = src;

	if ( !from->data_at_exec )
		to->headSqlVarPtr->setSqlData( pointerFrom );
	else
	{
		if ( !to->isLocalDataPtr )
			to->allocateLocalDataPtr();

		to->headSqlVarPtr->setSqlData( to->localDataPtr );
		org = to->localDataPtr;
	}

	bool minus = false;
	int val = 0;

	if ( *src == '-' )
	{
		src++;
		minus = true;
	}
	
	while ( *src )
	{
		val *= 10;
		val += *src++ - '0';
	}

	if ( minus )
		*org = (char)-val;
	else
		*org = (char)val;

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferStringToDateTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);

	int len = 0;
	convertStringDateTimeToServerStringDateTime ( pointerFrom, len );

	if ( !len )
	{
		GET_LEN_FROM_OCTETLENGTHPTR;
		len = MIN( len, (int)MAX(0, (int)to->length));
	}

	if ( !from->data_at_exec )
	{
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( pointerFrom );
	}
	else
	{
		if ( !to->isLocalDataPtr )
			to->allocateLocalDataPtr();

		memcpy(to->localDataPtr, pointerFrom, len);
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( to->localDataPtr );
	}

	return SQL_SUCCESS;
}

int OdbcConvert::transferStringWToDateTime(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	SQLWCHAR * pointerFrom = (SQLWCHAR*)getAdressBindDataFrom((char*)from->dataPtr);

	int len = 0;

	if ( !to->isLocalDataPtr )
		to->allocateLocalDataPtr();

	GET_WLEN_FROM_OCTETLENGTHPTR

	int n = len;
	char * beg = (char*)pointerFrom + 1;
	short * next = (short*)(beg + 1);
	
	while ( n-- )
		*beg++ = (char)*next++;

	convertStringDateTimeToServerStringDateTime ( (char*&)pointerFrom, len );

	if ( !len )
		return SQL_SUCCESS;

	if ( !from->data_at_exec )
	{
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( (char*)pointerFrom );
	}
	else
	{
		if ( !to->isLocalDataPtr )
			to->allocateLocalDataPtr();

		memcpy(to->localDataPtr, pointerFrom, len);
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( to->localDataPtr );
	}

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferStringToAllowedType(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);

	SQLINTEGER len;
	SQLRETURN ret = SQL_SUCCESS;

	GET_LEN_FROM_OCTETLENGTHPTR;

	if ( !from->data_at_exec )
	{
		if ( len > to->octetLength )
		{
			OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
			ret = SQL_SUCCESS_WITH_INFO;
		}

		len = MIN( len, to->octetLength );
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( pointerFrom );
	}
	else
	{
		if ( !to->isLocalDataPtr )
			to->allocateLocalDataPtr();

		// an execution without data-at-execution leaves the application's buffer here
		to->headSqlVarPtr->setSqlData( to->localDataPtr );

		if ( len + from->dataOffset > to->length )
		{
			OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
			ret = SQL_SUCCESS_WITH_INFO;
		}

		len = MIN( len, MAX( 0, to->octetLength - from->dataOffset) );
		memcpy(to->localDataPtr + from->dataOffset, pointerFrom, len);
		from->dataOffset += len;
		to->headSqlVarPtr->setSqlLen( (short)from->dataOffset );
	}

	return ret;
}

// The bytes of the application for a CHAR or VARCHAR parameter, unchanged. Too many
// are refused, not cut. The server refuses what is not valid in the character set.
int OdbcConvert::transferBinaryToText(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	int len;

	GET_LEN_FROM_OCTETLENGTHPTR;

	const int dataOffset = from->data_at_exec ? (int)from->dataOffset : 0;	// pieces from SQLPutData

	if ( len < 0 || len > (int)to->octetLength - dataOffset )
	{
		parentStmt->postError( new OdbcError( 0, "22001", "String data, right truncation" ) );
		return SQL_ERROR;
	}

	if ( !from->data_at_exec )
	{
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( pointerFrom );
		return SQL_SUCCESS;
	}

	if ( !to->isLocalDataPtr )
		to->allocateLocalDataPtr( MAX( 1, (int)to->octetLength ) );
	to->headSqlVarPtr->setSqlData( to->localDataPtr );

	memcpy( to->localDataPtr + dataOffset, pointerFrom, len );
	from->dataOffset = dataOffset + len;
	to->headSqlVarPtr->setSqlLen( (short)from->dataOffset );

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferStringWToAllowedType(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	SQLWCHAR * pointerFrom = (SQLWCHAR *)getAdressBindDataFrom((char*)from->dataPtr);

	SQLINTEGER len;
	SQLINTEGER cch;
	SQLINTEGER lenMbs;
	SQLRETURN ret = SQL_SUCCESS;

	GET_WLEN_FROM_OCTETLENGTHPTR;
	cch = wcscch(pointerFrom, len);

	if ( !to->isLocalDataPtr )
	{
		to->allocateLocalDataPtr();
		to->headSqlVarPtr->setSqlData( to->localDataPtr );
	}

	if (from->dataOffset == 0)
		to->dataOffset = 0;

	if ( cch + from->dataOffset > to->octetLength )
	{
  		OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
		ret = SQL_SUCCESS_WITH_INFO;
		do
		{
			if (--len <= 0)
			{
				cch = len = 0;
				break;
			}
			if (!IS_LOW_SURROGATE(pointerFrom[len-1]))
				cch--;
		} while (cch + from->dataOffset > to->octetLength);
	}

	if ( len < 0 )
	{
		cch = len = 0;
		lenMbs = 0;
	}
	else
	{
		std::vector<wchar_t> source( pointerFrom, pointerFrom + len );
		source.push_back( 0 );
		SQLUINTEGER spaceLeft = (to->octetLength - from->dataOffset) * to->headSqlVarPtr->getSqlMultiple();
		lenMbs = (SQLUINTEGER)to->WcsToMbs( to->localDataPtr + to->dataOffset, source.data(), spaceLeft);
	}

	if ( from->data_at_exec )
	{
		from->dataOffset += cch;
		to->dataOffset += lenMbs;
		to->headSqlVarPtr->setSqlLen( (short)to->dataOffset );
	}
    else
		to->headSqlVarPtr->setSqlLen( (short)lenMbs );

	return ret;
}

static const int MAX_PARAM_TEXT = 32765;	// the longest VARCHAR of the server

// for use App to SqlDa
int OdbcConvert::transferArrayStringToAllowedType(DescRecord * from, DescRecord * to)
{
	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	char * firstChar;
	int len;

	if ( !from->data_at_exec )
	{
		getFirstElementFromArrayString ( pointerFrom, firstChar, len);
		len = MIN( len, MAX_PARAM_TEXT );
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( firstChar );
	}
	else
	{
		getFirstElementFromArrayString ( pointerFrom, firstChar, len);
		len = MIN( len, MAX_PARAM_TEXT );
		to->allocateLocalDataPtr( len + 1 );
		memcpy(to->localDataPtr, firstChar, len);
		to->headSqlVarPtr->setSqlLen( (short)len );
		to->headSqlVarPtr->setSqlData( to->localDataPtr );
	}

	return SQL_SUCCESS;
}

// for use App to SqlDa
int OdbcConvert::transferBinaryStringToAllowedType(DescRecord * from, DescRecord * to)
{
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);

	ODBCCONVERT_CHECKNULL_SQLDA;

	SQLLEN * octetLengthPtr = getAdressBindIndFrom((char*)from->octetLengthPtr);
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	int len;

	GET_LEN_FROM_OCTETLENGTHPTR;

	len >>= 1;
	len = MIN( len, (int)MAX(0, (int)to->length));

	if ( len )
	{
		if ( !to->isLocalDataPtr )
			to->allocateLocalDataPtr();

		to->headSqlVarPtr->setSqlLen( (short)len );

		char * dst = to->localDataPtr;
		char * src = pointerFrom;
		while ( len-- )
		{
			*dst++ = *src;
			src += 2;
		}

		to->headSqlVarPtr->setSqlData( to->localDataPtr );
	}

	return SQL_SUCCESS;
}

#undef OFFSET_STRING
#undef CALC_LEN_STRING
#define OFFSET_STRING  sizeof(short)
#define CALC_LEN_STRING  *(const unsigned short*)(p - sizeof(short))

ODBCCONVERT_CONV_STRING_TO(VarString,TinyInt,char);
ODBCCONVERT_CONV_STRING_TO(VarString,Short,short);
ODBCCONVERT_CONV_STRING_TO(VarString,Long,int);
ODBCCONVERT_CONV_STRING_TO(VarString,Float,float);
ODBCCONVERT_CONV_STRING_TO(VarString,Double,double);
ODBCCONVERT_CONV_STRING_TO(VarString,Bigint,QUAD);
ODBCCONVERT_CONV_STRING_TO(VarStringW,TinyInt,char);
ODBCCONVERT_CONV_STRING_TO(VarStringW,Short,short);
ODBCCONVERT_CONV_STRING_TO(VarStringW,Long,int);
ODBCCONVERT_CONV_STRING_TO(VarStringW,Float,float);
ODBCCONVERT_CONV_STRING_TO(VarStringW,Double,double);
ODBCCONVERT_CONV_STRING_TO(VarStringW,Bigint,QUAD);

int OdbcConvert::convVarStringToBinary(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointerTo );

	bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

	if ( !fetched )
	{ // new row read
		from->dataOffset = 0;
		from->startedReturnSQLData = false;
		from->currentFetched = parentStmt->getCurrentFetched();
	}

	SQLRETURN ret = SQL_SUCCESS;
	int length = *(unsigned short*)pointerFrom;
	int dataRemaining = length - from->dataOffset;

	if ( !to->length )
		length = dataRemaining;
	else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
	{
		from->dataOffset = 0;
		ret = SQL_NO_DATA;
	}
	else
	{
		from->startedReturnSQLData = true;
		int len = MIN(dataRemaining, MAX(0, (int)to->length));
		 
		if ( !pointerTo )
			length = dataRemaining;
		else
		{
			pointerFrom += sizeof( short );
			if( len > 0 )
				memcpy ( pointerTo, pointerFrom + from->dataOffset, len );

			if ( !statusReturnData )
				from->dataOffset += len;

			if ( len && len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
				
			length = dataRemaining;
		}
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(length);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, length, to);

	return ret;
}

int OdbcConvert::convVarStringToString(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointerTo );

	bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

	if ( !fetched )
	{ // new row read
		from->dataOffset = 0;
		from->startedReturnSQLData = false;
		from->currentFetched = parentStmt->getCurrentFetched();
	}

	SQLRETURN ret = SQL_SUCCESS;
	int length = *(unsigned short*)pointerFrom;
	int dataRemaining = length - from->dataOffset;

	if ( !to->length )
		length = dataRemaining;
	else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
	{
		from->dataOffset = 0;
		ret = SQL_NO_DATA;
	}
	else
	{
		from->startedReturnSQLData = true;
		int len = MIN(dataRemaining, MAX(0, (int)to->length-1));
		 
		if ( !pointerTo )
			length = dataRemaining;
		else
		{
			pointerFrom += sizeof( short );
			if( len > 0 )
				memcpy ( pointerTo, pointerFrom + from->dataOffset, len );

			pointerTo[ len ] = '\0';

			if ( !statusReturnData )
				from->dataOffset += len;

			if ( len && len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
				
			length = dataRemaining;
		}
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(length);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, length, to);

	return ret;
}

int OdbcConvert::convVarStringToStringW(DescRecord * from, DescRecord * to)
{
	short * pointerFromLen = (short*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerFrom = (char*)(pointerFromLen + 1);
	SQLWCHAR * pointerFromWcs;
	SQLWCHAR * pointerTo = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointerTo );

	SQLRETURN ret = SQL_SUCCESS;
	int length;
	bool fetched = from->currentFetched == parentStmt->getCurrentFetched();

	if ( !fetched )
	{ // new row read
		from->dataOffset = 0;
		from->startedReturnSQLData = false;
		from->currentFetched = parentStmt->getCurrentFetched();

		if (!to->isLocalDataPtr)
			to->allocateLocalDataPtr((from->getBufferLength() + 1) * sizeof(SQLWCHAR));

		pointerFromWcs = (SQLWCHAR*) to->localDataPtr;

		length = (int)mbsToSqlWchar( from->MbsToWcs, pointerFromWcs, pointerFrom, *pointerFromLen );
		if ( length < 0 )
			length = 0;
		pointerFromWcs[length] = 0;
	}
	else
	{
		pointerFromWcs = (SQLWCHAR*) to->localDataPtr;
		length = sqlWcsLen(pointerFromWcs + from->dataOffset) + from->dataOffset;
	}

	int dataRemaining = length - from->dataOffset;

	if ( !to->length )
		;
	else if (!dataRemaining && ( from->dataOffset || fetched ) && from->startedReturnSQLData)
	{
		from->dataOffset = 0;
		ret = SQL_NO_DATA;
	}
	else
	{
		from->startedReturnSQLData = true;
		int len = MIN(dataRemaining, MAX(0, (int)(to->length / sizeof( SQLWCHAR )) - 1 ));
		 
		if ( pointerTo )
		{
			memcpy(pointerTo, pointerFromWcs + from->dataOffset, len * sizeof(SQLWCHAR));
			pointerTo[len] = 0;

			from->dataOffset += len;

			if ( len && len < dataRemaining )
			{
				OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
				ret = SQL_SUCCESS_WITH_INFO;
			}
		}
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(dataRemaining * sizeof( SQLWCHAR ));
	} else
		if ( indicatorTo )
			setIndicatorPtr(indicatorTo, dataRemaining * sizeof(SQLWCHAR), to);

	return ret;
}

int OdbcConvert::convVarStringSystemToString(DescRecord * from, DescRecord * to)
{
	char * pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	char * pointerTo = (char*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULL( pointerTo );
	
	SQLRETURN ret = SQL_SUCCESS;
	unsigned short lenVar = *(unsigned short*)pointerFrom;
	int len;

	char * src = pointerFrom + 2,
		 * end = src + lenVar;

	while ( lenVar-- && *(--end) == ' ');
	len = end - src + 1;
	len = MIN(len, MAX(0,(int)to->length-1));

	if( len > 0 )
		memcpy (pointerTo, src, len);

	pointerTo[len] = 0;

	if (len && (int)len > (int)to->length)
	{
		OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
//		if (error)
//			error->setColumnNumber (column, rowNumber);
		ret = SQL_SUCCESS_WITH_INFO;
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(len);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, len, to);


	return ret;
}

int OdbcConvert::convVarStringSystemToStringW(DescRecord * from, DescRecord * to)
{
	char *pointerFrom = (char*)getAdressBindDataFrom((char*)from->dataPtr);
	SQLWCHAR *pointerTo = (SQLWCHAR*)getAdressBindDataTo((char*)to->dataPtr);
	SQLLEN * indicatorTo = getAdressBindIndTo((char*)to->indicatorPtr);
	SQLLEN * indicatorFrom = getAdressBindIndFrom((char*)from->indicatorPtr);

	ODBCCONVERT_CHECKNULLW( pointerTo );
	
	SQLRETURN ret = SQL_SUCCESS;
	unsigned short lenVar = *(unsigned short*)pointerFrom;
	int len;

	char * src = pointerFrom + 2,
		 * end = src + lenVar;

	while ( lenVar-- && *(--end) == ' ');
	len = end - src + 1;
	len = MIN( len, MAX(0,(int)(to->length / sizeof( SQLWCHAR )) - 1 ));

	if( len > 0 )
	{
		const size_t converted = mbsToSqlWchar( mbstowcs, pointerTo, src, len );
		len = converted == (size_t)-1 ? 0 : (int)converted;
	}
	
	pointerTo[len] = 0;
	len *= sizeof( SQLWCHAR );

	if (len && (int)len > (int)to->length)
	{
		OdbcError *error = parentStmt->postError (new OdbcError (0, "01004", "Data truncated"));
//		if (error)
//			error->setColumnNumber (column, rowNumber);
		ret = SQL_SUCCESS_WITH_INFO;
	}

	if ( to->isIndicatorSqlDa ) {
		to->headSqlVarPtr->setSqlLen(len);
	} else
	if ( indicatorTo )
		setIndicatorPtr(indicatorTo, len, to);

	return ret;
}

signed int OdbcConvert::encode_sql_date(SQLUSMALLINT day, SQLUSMALLINT month, SQLSMALLINT year)
{
/**************************************
 *
 *	n d a y
 *
 **************************************
 *
 * Functional description
 *	Convert a calendar date to a numeric day
 *	(the number of days since the base date).
 *
 **************************************/
	signed int	c, ya;

	if (month > 2)
		month -= 3;
	else
	{
		month += 9;
		year -= 1;
	}

	c = year / 100;
	ya = year - 100 * c;

	return (signed int) (((QUAD) 146097 * c) / 4 + 
		(1461 * ya) / 4 + 
		(153 * month + 2) / 5 + 
		day - 678882); //	day + 1721119 - 2400001);
}

void OdbcConvert::decode_sql_date(signed int nday, SQLUSMALLINT &mday, SQLUSMALLINT &month, SQLSMALLINT &year)
{
/**************************************
 *
 *	n d a t e
 *
 **************************************
 *
 * Functional description
 *	Convert a numeric day to [day, month, year].
 *
 * Calenders are divided into 4 year cycles.
 * 3 Non-Leap years, and 1 leap year.
 * Each cycle takes 365*4 + 1 == 1461 days.
 * There is a further cycle of 100 4 year cycles.
 * Every 100 years, the normally expected leap year
 * is not present.  Every 400 years it is.
 * This cycle takes 100 * 1461 - 3 == 146097 days
 * The origin of the constant 2400001 is unknown.
 * The origin of the constant 1721119 is unknown.
 * The difference between 2400001 and 1721119 is the
 * number of days From 0/0/0000 to our base date of
 * 11/xx/1858. (678882)
 * The origin of the constant 153 is unknown.
 *
 * This whole routine has problems with ndates
 * less than -678882 (Approx 2/1/0000).
 *
 **************************************/
	signed int	day;
	signed int	century;

//	nday -= 1721119 - 2400001;
	nday += 678882;

	century = (4 * nday - 1) / 146097;
	nday = 4 * nday - 1 - 146097 * century;
	day = nday / 4;

	nday = (4 * day + 3) / 1461;
	day = 4 * day + 3 - 1461 * nday;
	day = (day + 4) / 4;

	month = (SQLUSMALLINT)((5 * day - 3) / 153);
	day = 5 * day - 3 - 153 * month;
	mday = (SQLUSMALLINT)((day + 5) / 5);

	year = (short)(100 * century + nday);

	if (month < 10)
		month += 3;
	else
	{
		month -= 9;
		year += 1;
	}
}

signed int OdbcConvert::encode_sql_time(SQLUSMALLINT hour, SQLUSMALLINT minute, SQLUSMALLINT second)
{
	return ((hour * 60 + minute) * 60 +
				 second) * ISC_TIME_SECONDS_PRECISION;
}

void OdbcConvert::decode_sql_time(signed int ntime, SQLUSMALLINT &hour, SQLUSMALLINT &minute, SQLUSMALLINT &second)
{
	int minutes;

	minutes = ntime / (ISC_TIME_SECONDS_PRECISION * 60);
	hour = (SQLUSMALLINT)(minutes / 60);
	minute = (SQLUSMALLINT)(minutes % 60);
	second = (SQLUSMALLINT)((ntime / ISC_TIME_SECONDS_PRECISION) % 60);
}

void OdbcConvert::convertStringDateTimeToServerStringDateTime (char *& string, int &len)
{
	char * ptBeg = string;

	if ( !ptBeg || !*ptBeg )
		return;

	while( *ptBeg == ' ' ) ptBeg++;

	int offset, offsetPoint;

	if( *ptBeg != '{' )
	{
		while ( *ptBeg && !ISDIGIT( *ptBeg ) ) ptBeg++;

		if ( !ISDIGIT( *ptBeg ) )
			return;

		char * ptEnd = ptBeg + 1;

		while ( *ptEnd )
		{
			if ( *ptEnd == '.' )
			{
				int l = 5;
				while ( l-- && *++ptEnd );
				break;
			}
			ptEnd++;
		}

		len = ptEnd - ptBeg;
	}
	else
	{
		while( *++ptBeg == ' ' );
		
		if ( UPPER(*ptBeg) == 'D' )
		{
			offsetPoint = 0;
			offset = 6; // for bad variant '99-1-1'
		}
		else if ( UPPER(*ptBeg) == 'T' )
		{
			++ptBeg;
			if ( UPPER(*ptBeg) == 'S' )
			{
				offsetPoint = 19;
				offset = 12; // for bad variant '99-1-1 0:0:0'
			}
			else
			{
				offsetPoint = 8;
				offset = 5; // for bad variant '0:0:0'
			}
		}
		else
			return;

		while( *ptBeg && *ptBeg != '\'' ) ptBeg++;

		if( *ptBeg != '\'' )
			return;

		// ASSERT ( ptBeg == '\'' );
		char * ptEnd = ++ptBeg + offset;

		while( *ptEnd && *ptEnd != '\'' ) ptEnd++;

		if( *ptEnd != '\'' )
			return;

		len = ptEnd - ptBeg;

		if ( offsetPoint )
		{
			ptEnd = ptBeg + offsetPoint;
			if ( len > offsetPoint && *ptEnd == '.' )
			{
				int l = 5;
				while ( l-- && *++ptEnd !='\'' );
				len = ptEnd - ptBeg;
			}
		}
	}

	string = ptBeg;
	// validate string check Server
}

void OdbcConvert::getFirstElementFromArrayString(char * string, char *& firstChar, int &len)
{
	bool delimiter = false;
	char * ptTmp = string;

	firstChar = string;
	len = 0;

	if ( !ptTmp || !*ptTmp )
		return;

	while( *ptTmp == '{' || *ptTmp == ' ' ) 
		ptTmp++;

	if ( *ptTmp == '\'' )
	{
		delimiter = true;
		ptTmp++;
	}

	firstChar = ptTmp;

	bool cont = true;

	while( cont )
	{
		switch ( *ptTmp )
		{
		case '\0':
		case '}':
			cont = false;
			break;
		case ' ':
		case '\r':
		case '\n':
		case '\t':
			if ( !delimiter )
				cont = false;
			break;
		case ',':
			cont = false;
			break;
		case '\'':
			if ( delimiter )
			{
				if ( *(ptTmp+1) == '\'' )
					ptTmp +=2;
				else
					cont = false;
			}
			break;
		}
		ptTmp++;
	}

	len = ptTmp - firstChar - 1;
}

void OdbcConvert::setHeadSqlVar ( DescRecord * to )
{
	switch ( to->conciseType )
	{
	case SQL_C_CHAR:
		if ( to->isIndicatorSqlDa && to->dataBlobPtr )
		{
			if ( to->dataBlobPtr->isArray() )
				to->headSqlVarPtr->setTypeArray();
			else
				to->headSqlVarPtr->setTypeBlob();
		}
		else
			to->headSqlVarPtr->setTypeText();
		break;

	case SQL_C_WCHAR:
		if ( to->isIndicatorSqlDa && to->dataBlobPtr )
		{
			if ( to->dataBlobPtr->isArray() )
				to->headSqlVarPtr->setTypeArray();
			else
				to->headSqlVarPtr->setTypeBlob();
		}
		else
			to->headSqlVarPtr->setTypeText();
		break;

	case SQL_C_TINYINT:
	case SQL_C_STINYINT:
	case SQL_C_UTINYINT:
		to->headSqlVarPtr->setTypeText();
		to->headSqlVarPtr->setSqlLen( 1 );
		break;

	case SQL_C_SHORT:
	case SQL_C_SSHORT:
	case SQL_C_USHORT:
		to->headSqlVarPtr->setTypeShort();
		to->headSqlVarPtr->setSqlScale ( -to->scale );
		break;

	case SQL_C_LONG:
	case SQL_C_SLONG:
	case SQL_C_ULONG:
		to->headSqlVarPtr->setTypeLong();
		to->headSqlVarPtr->setSqlScale ( -to->scale );
		break;

	case SQL_C_FLOAT:
		to->headSqlVarPtr->setTypeFloat();
		break;

	case SQL_C_DOUBLE:
		to->headSqlVarPtr->setTypeDouble();
		to->headSqlVarPtr->setSqlScale ( -to->scale );
		break;

	case SQL_C_SBIGINT:
	case SQL_C_UBIGINT:
		to->headSqlVarPtr->setTypeInt64();
		to->headSqlVarPtr->setSqlScale ( -to->scale );
		break;

	case SQL_C_BIT:
		to->headSqlVarPtr->setTypeBoolean();
		break;

	case SQL_C_BINARY:
		break;

	case SQL_C_DATE:
	case SQL_TYPE_DATE:
		to->headSqlVarPtr->setTypeDate();
		break;

	case SQL_C_TIME:
	case SQL_TYPE_TIME:
		to->headSqlVarPtr->setTypeTime();
		break;

	case SQL_C_TIMESTAMP:
	case SQL_TYPE_TIMESTAMP:
		to->headSqlVarPtr->setTypeTimestamp();
		break;

	case SQL_C_NUMERIC:
	case SQL_DECIMAL:
		break;
	}
}

}; // end namespace OdbcJdbcLibrary
