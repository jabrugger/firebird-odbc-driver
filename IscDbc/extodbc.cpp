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

// ExtOdbc.cpp
//
//////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <string>
#include <stdlib.h>
#ifdef __FreeBSD__
#include <sys/time.h>
#endif
#include <sys/timeb.h>
#include <stdio.h>
#include <string.h>
#include "IscDbc.h"
#include "InfoReader.h"

using namespace Firebird;

namespace IscDbcLibrary {

int getTypeStatement(IscConnection * connection, IStatement* Stmt,const void * buffer, int bufferLength,int *lengthPtr)
{
	CFbDll * GDS = connection->GDS;
    ThrowStatusWrapper status( GDS->_status );

    try
    {
        *lengthPtr = static_cast<int>( Stmt->getType( &status ) );
    } 
    catch( const FbException& )
    {
        return -1;
    }

	return 0;
}

int getInfoCountRecordsStatement(IscConnection * connection, IStatement* Stmt,const void * buffer, int bufferLength,int *lengthPtr)
{
	CFbDll * GDS = connection->GDS;
    ThrowStatusWrapper status( GDS->_status );

    try
    {
        *lengthPtr = static_cast<int>( Stmt->getAffectedRecords( &status ) );
    } 
    catch( const FbException& )
    {
        return -1;
    }

	return 0;
}

int getPlanStatement(IscConnection * connection, IStatement* Stmt,const void * buffer, int bufferLength,int *lengthPtr)
{
    if( !buffer || bufferLength < 1 ) return -1;

	char * plan_buffer = (char*)buffer;

	CFbDll * GDS = connection->GDS;
    ThrowStatusWrapper status( GDS->_status );

    try
    {
        const char* plan = Stmt->getPlan( &status , false/*detailed*/ );

        std::string text = "  \n";
        if( plan ) text += plan;
        text += '\n';

        const int length = (std::min)( (int)text.size(), bufferLength - 1 );
        memcpy( plan_buffer, text.data(), length );
        plan_buffer[length] = 0;
        *lengthPtr = length;
    } 
    catch( const FbException& )
    {
        return -1;
    }

	return 0;
}

int getInfoDatabase(IscConnection * connection, const void * info_buffer, int bufferLength,short *lengthPtr,
						char * db_items, int item_length);

int getPageDatabase(IscConnection * connection, const void * info_buffer, int bufferLength,short *lengthPtr)
{
	static char db_info[] = { isc_info_page_size,isc_info_end };
	int nRet=getInfoDatabase(connection,info_buffer,bufferLength,lengthPtr,db_info,sizeof(db_info));
	return nRet;
}

int getWalDatabase(IscConnection * connection, const void * info_buffer, int bufferLength,short *lengthPtr)
{
	static char db_info[] = { 		
		isc_info_num_wal_buffers,
		isc_info_wal_buffer_size,
		isc_info_wal_grpc_wait_usecs,
		isc_info_wal_ckpt_length,
		isc_info_end
 };
	int nRet=getInfoDatabase(connection,info_buffer,bufferLength,lengthPtr,db_info,sizeof(db_info));
	return nRet;
}

int getInfoDatabase(IscConnection * connection, const void * info_buffer, int bufferLength,short *lengthPtr,char * db_info, int db_info_length)
{
	char buffer[256];

	if ( info_buffer && bufferLength > 0 )
		*(char*)info_buffer = '\0';
	*lengthPtr = 0;

    ThrowStatusWrapper status( connection->GDS->_status );
    try
    {
        connection->getHandleDb()->getInfo( &status, db_info_length, (const unsigned char*)db_info, sizeof(buffer), (unsigned char*)buffer );
    } 
    catch( const FbException& )
    {
        return -1;
    }

	std::string text;
	bool isSet = false;
	auto addSetting = [&](const char* name, int value)
	{
		text += isSet ? ", \n" : "  SET ";
		text += name + std::to_string(value);
		isSet = true;
	};

	for ( InfoReader info( buffer, sizeof(buffer) ); info.next(); )
		switch ( info.item ) 
		{
		case isc_info_page_size:
			text += "PAGE_SIZE " + std::to_string(info.number()) + "\n";
			break;
		case isc_info_num_wal_buffers:
			addSetting("NUM_LOG_BUFFERS = ", info.number());
			break;
		case isc_info_wal_buffer_size:
			addSetting("LOG_BUFFER_SIZE = ", info.number());
			break;
		case isc_info_wal_grpc_wait_usecs:
			addSetting("GROUP_COMMIT_WAIT_TIME = ", info.number());
			break;
		case isc_info_wal_ckpt_length:
			addSetting("CHECK_POINT_LENGTH = ", info.number());
			break;
		}

	*lengthPtr = (short)text.size();
	if ( info_buffer && bufferLength > 0 )
	{
		const int length = (std::min)( (int)text.size(), bufferLength - 1 );
		memcpy( (char*)info_buffer, text.data(), length );
		((char*)info_buffer)[length] = '\0';
	}
	return 0;
}

typedef struct stStatInfo {
	long fetches;
	long marks;
	long reads;
	long writes;
	long current_memory;
	long max_memory;
	long buffers;
	long page_size;
	long elapsed;

public:

	stStatInfo(){ Remove(); }

	void Remove(){ memset(this,0,sizeof(*this));}

} StatInfo;

int getStatInformations(IscConnection * connection, const void * info_buffer, int bufferLength,short *lengthPtr)
{
	struct timeb time_buffer;
#define LARGE_NUMBER 696600000	/* to avoid overflow, get rid of decades) */

	char items[] = 
	{ 
		isc_info_reads, isc_info_writes, isc_info_fetches,
		isc_info_marks,
		isc_info_page_size, isc_info_num_buffers,
		isc_info_current_memory, isc_info_max_memory
	};
	StatInfo * ptStat = (StatInfo *)info_buffer;
	char buffer[256];

	if ( !ptStat || ( bufferLength > 0 && bufferLength < (int)sizeof(StatInfo) ) )
		return -1;

	*lengthPtr = bufferLength;

	ftime(&time_buffer);
	ptStat->elapsed =
		(long)(time_buffer.time - LARGE_NUMBER) * 100 + (time_buffer.millitm / 10);

    ThrowStatusWrapper status( connection->GDS->_status );
    try
    {
        connection->getHandleDb()->getInfo( &status, sizeof(items), (const unsigned char*)items, sizeof(buffer), (unsigned char*)buffer );
    } 
    catch( const FbException& )
    {
        return -1;
    }

	for ( InfoReader info( buffer, sizeof(buffer) ); info.next(); )
		switch ( info.item ) 
		{
		case isc_info_reads:
			ptStat->reads = info.number();
			break;

		case isc_info_writes:
			ptStat->writes = info.number();
			break;

		case isc_info_marks:
			ptStat->marks = info.number();
			break;

		case isc_info_fetches:
			ptStat->fetches = info.number();
			break;

		case isc_info_num_buffers:
			ptStat->buffers = info.number();
			break;

		case isc_info_page_size:
			ptStat->page_size = info.number();
			break;

		case isc_info_current_memory:
			ptStat->current_memory = info.number();
			break;

		case isc_info_max_memory:
			ptStat->max_memory = info.number();
			break;

		case isc_info_error:
			// The first byte is the item that the server could not answer
			if ( info.length && *info.data == isc_info_marks )
				ptStat->marks = 0;
			else if ( info.length && *info.data == isc_info_current_memory )
				ptStat->current_memory = 0;
			else if ( info.length && *info.data == isc_info_max_memory )
				ptStat->max_memory = 0;
			break;
		}

	return 1;
}

signed int getVaxInteger(const unsigned char * ptr, signed short length)
{ // FIREBIRD
	signed int value;
	signed short shift;

	value = shift = 0;

	while (--length >= 0) {
		value += ((signed int) * ptr++) << shift;
		shift += 8;
	}
	return value;
}

}; // end namespace IscDbcLibrary
