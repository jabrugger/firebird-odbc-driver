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
 *
 *  2002-10-11	Attachment.cpp
 *				Contributed by C. G. Alvarez
 *				Added isc_info_page_size
 *              to openDatabase()
 *
 *
 */

// Attachment.cpp: implementation of the Attachment class.
//
//////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "IscDbc.h"
#include "Attachment.h"
#include "SQLError.h"
#include "Parameters.h"
#include "IscConnection.h"
#include "InfoReader.h"

static char databaseInfoItems [] = { 
	isc_info_db_id,
	isc_info_db_sql_dialect,
	isc_info_base_level,
	isc_info_ods_version,
	isc_info_firebird_version,
	isc_info_version, 
	isc_info_page_size,
	isc_info_user_names,
	isc_info_end 
	};

using namespace Firebird;

namespace IscDbcLibrary {

namespace {

// The client and the engine of Firebird 3 for Windows are built with Visual
// C++ 2010, whose static variables are not safe between threads. Each class
// fills its table of methods when its first object is created, so a second
// thread could call through an incomplete table and end the application.
//
// The first connection to each database is therefore made alone, and uses
// every kind of object once. A database is enough of a key: its name decides
// whether the embedded engine or the network is used.
class FirstUse
{
public:
	FirstUse( CFbDll * client, const char * dbName )
	{
#ifdef _WINDOWS
		if ( client->_clientVersion >= 0x0400 )
			return;

		key = { client->_Handle, dbName };
		if ( isKnown() )
			return;

		alone = std::unique_lock<std::mutex>( aloneMutex );
		if ( isKnown() )
			alone.unlock();
#endif
	}

	void complete( CFbDll * client, IAttachment * database )
	{
#ifdef _WINDOWS
		if ( !alone.owns_lock() || !useEveryObject( client, database ) )
			return;

		// If the library were unloaded, its tables would be filled again.
		HMODULE pinned;
		GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
			(LPCSTR)client->_get_master_interface, &pinned );

		std::lock_guard<std::mutex> guard( knownMutex );
		known.insert( key );
#endif
	}

#ifdef _WINDOWS
private:
	bool isKnown()
	{
		std::lock_guard<std::mutex> guard( knownMutex );
		return known.count( key ) != 0;
	}

	static bool useEveryObject( CFbDll * client, IAttachment * database )
	{
		ThrowStatusWrapper status( client->_status );
		ITransaction * transaction = nullptr;
		IStatement * statement = nullptr;
		IMessageMetadata * input = nullptr;
		IMessageMetadata * output = nullptr;
		IMetadataBuilder * builder = nullptr;
		IMessageMetadata * built = nullptr;
		IResultSet * cursor = nullptr;
		IBlob * blob = nullptr;
		bool done = false;

		try
		{
			transaction = database->startTransaction( &status, 0, nullptr );
			statement = database->prepare( &status, transaction, 0,
				"select cast('x' as blob) from rdb$database", SQL_DIALECT_V6, IStatement::PREPARE_PREFETCH_METADATA );
			input = statement->getInputMetadata( &status );
			output = statement->getOutputMetadata( &status );
			builder = output->getBuilder( &status );
			built = builder->getMetadata( &status );

			std::vector<unsigned char> row( output->getMessageLength( &status ) );
			cursor = statement->openCursor( &status, transaction, input, nullptr, output, 0 );
			if ( cursor->fetchNext( &status, row.data() ) == IStatus::RESULT_OK )
			{
				ISC_QUAD id;
				memcpy( &id, row.data() + output->getOffset( &status, 0 ), sizeof (id) );
				blob = database->openBlob( &status, transaction, &id, 0, nullptr );
				char text [8];
				unsigned length = 0;
				blob->getSegment( &status, sizeof (text), text, &length );
				blob->close( &status );
				blob = nullptr;
			}
			cursor->close( &status );
			cursor = nullptr;
			statement->free( &status );
			statement = nullptr;

			statement = database->prepare( &status, transaction, 0,
				"execute block as begin end", SQL_DIALECT_V6, 0 );
			statement->execute( &status, transaction, nullptr, nullptr, nullptr, nullptr );
			statement->free( &status );
			statement = nullptr;

			transaction->rollback( &status );
			transaction = nullptr;
			done = true;
		}
		catch ( const FbException & )
		{
			// The connection is good. The next one will try again.
		}

		if ( blob ) blob->release();
		if ( cursor ) cursor->release();
		if ( built ) built->release();
		if ( builder ) builder->release();
		if ( output ) output->release();
		if ( input ) input->release();
		if ( statement ) statement->release();
		if ( transaction ) transaction->release();

		return done;
	}

	static std::mutex aloneMutex;
	static std::mutex knownMutex;
	static std::set<std::pair<HMODULE, std::string>> known;

	std::pair<HMODULE, std::string> key;
	std::unique_lock<std::mutex> alone;
#endif
};

#ifdef _WINDOWS
std::mutex FirstUse::aloneMutex;
std::mutex FirstUse::knownMutex;
std::set<std::pair<HMODULE, std::string>> FirstUse::known;
#endif

} // anonymous namespace

//////////////////////////////////////////////////////////////////////
// Construction/Destruction
//////////////////////////////////////////////////////////////////////

Attachment::Attachment()
{
	useCount = 1;
	GDS = NULL;
	databaseHandle = NULL;
	databaseAccess = OPEN_DB;
	transactionHandle = NULL;
	admin = true;
	isRoles = false;
	userType = 8;
	charsetCode = 0; // NONE
	useSchemaIdentifier = 0;
	useLockTimeoutWaitTransactions = 0;
	databaseProductName = "Interbase";
	majorFb = 1;
	minorFb = 0;
	versionFb = 0;
}

Attachment::~Attachment()
{
	if ( GDS && databaseHandle ) {

		ThrowStatusWrapper status( GDS->_status );
		try
		{
			databaseHandle->detach( &status );
			databaseHandle = nullptr;
		}
		catch( ... )
		{
			if( databaseHandle ) databaseHandle->release();
			databaseHandle = nullptr;
		}
	}

	if( GDS )
	{
		delete GDS;
		GDS = NULL;
	}
}

void Attachment::loadClientLiblary( Properties *properties )
{
	const char *clientDefault = NULL;
	const char *client = properties->findValue ("client", NULL);

	if ( !client || !*client )
#if defined (_WINDOWS)
		client = "gds32.dll",
		clientDefault = "fbclient.dll";
#elif defined (__APPLE__)
		client = "libgds.dylib",
		clientDefault = "libfbclient.dylib";
#else
		client = "libgds.so",
		clientDefault = "libfbclient.so";
#endif

	GDS = new CFbDll();
	if ( !GDS->LoadDll (client, clientDefault) )
	{
		delete GDS;
		GDS = NULL;
		JString text;
		text.Format ("Unable to connect to data source: library '%s' failed to load", client);
		throw SQLEXCEPTION( -904, 335544375l, text );
	}
}

void Attachment::createDatabase(const char *dbName, Properties *properties)
{
	if (!GDS)
		loadClientLiblary(properties);

	const char* dialect = properties->findValue("dialect", NULL);
	databaseDialect = dialect && *dialect == '1' ? SQL_DIALECT_V5 : SQL_DIALECT_V6;
	const char* user = properties->findValue("user", NULL);
	const char* password = properties->findValue("password", NULL);
	const char* charset = properties->findValue("charset", NULL);
	if (!charset) charset = properties->findValue("characterset", NULL);

	const char* pagesize = properties->findValue("pagesize", NULL);
	int pageBytes = 0;
	if (pagesize && *pagesize)
	{
		if (strspn(pagesize, "0123456789") != strlen(pagesize))
			throw SQLEXCEPTION(RUNTIME_ERROR, "Invalid database page size");
		const unsigned long parsed = strtoul(pagesize, NULL, 10);
		if (parsed != 4096 && parsed != 8192 && parsed != 16384 && parsed != 32768)
			throw SQLEXCEPTION(RUNTIME_ERROR, "Unsupported database page size");
		pageBytes = (int)parsed;
	}

	// Pass the path and properties separately. No credentials or identifiers
	// are interpolated into SQL, and an existing file must never be replaced.
	ThrowStatusWrapper status(GDS->_status);
	try
	{
		struct ParametersBlock
		{
			IXpbBuilder* value;
			~ParametersBlock() { value->dispose(); }
		} block{GDS->_master->getUtilInterface()->getXpbBuilder(&status, IXpbBuilder::DPB, nullptr, 0)};
		auto* dpb = block.value;
		dpb->insertInt(&status, isc_dpb_overwrite, 0);
		dpb->insertInt(&status, isc_dpb_sql_dialect, databaseDialect);
		if (user && *user) dpb->insertString(&status, isc_dpb_user_name, user);
		if (password && *password) dpb->insertString(&status, isc_dpb_password, password);
		if (pageBytes) dpb->insertInt(&status, isc_dpb_page_size, pageBytes);
		if (charset && *charset)
		{
			dpb->insertString(&status, isc_dpb_set_db_charset, charset);
			dpb->insertString(&status, isc_dpb_lc_ctype, charset);
		}
		databaseHandle = GDS->_prov->createDatabase(&status, dbName,
			dpb->getBufferLength(&status), dpb->getBuffer(&status));
	}
	catch (const FbException& error)
	{
		const ISC_STATUS* v = error.getStatus()->getErrors();
		throw SQLEXCEPTION(GDS->getSqlCode(v), v[1], getIscStatusText(error.getStatus()));
	}
}

void Attachment::openDatabase(const char *dbName, Properties *properties)
{
	if( !GDS )
		loadClientLiblary( properties );

	FirstUse firstUse( GDS, dbName );
	const char *dialect = properties->findValue ("dialect", NULL);

	isRoles = false;
	databaseName = dbName;
	const char emptyStr[] = "";
	std::stringstream dpb_config;

	IUtil* utl = GDS->_master->getUtilInterface();
	ThrowStatusWrapper throw_status( GDS->_status );
	auto dispose = []( IXpbBuilder* builder ) { builder->dispose(); };
	std::unique_ptr<IXpbBuilder, decltype( dispose )> dpb( nullptr, dispose );
	try
	{
		dpb.reset( utl->getXpbBuilder(&throw_status, IXpbBuilder::DPB, NULL, 0) );

		const char *user = properties->findValue ("user", NULL);

		if (user && *user)
		{
			userName = user;
			userAccess = user;
			userType = 8;
			dpb->insertString( &throw_status, isc_dpb_user_name, user );
		}
		else
		{
			dpb->insertString( &throw_status, isc_dpb_user_name, emptyStr );
		}

		const char *password = properties->findValue ("password", NULL);

		if (password && *password)
		{
			dpb->insertString( &throw_status, isc_dpb_password, password );
		}
		else
		{
			dpb->insertString( &throw_status, isc_dpb_password, emptyStr );
		}

		const char *timeout = properties->findValue ("timeout", NULL);

		if (timeout && *timeout)
		{
			connectionTimeout = atoi(timeout);
			dpb->insertInt(&throw_status, isc_dpb_connect_timeout, connectionTimeout);
		}

		const char *role = properties->findValue ("role", NULL);

		if (role && *role)
		{
			userAccess = role;

			char *ch = (char *)(const char *)userAccess;
			while ( (*ch = UPPER ( *ch )) )
				++ch;

			userType = 13;
			isRoles = true;

			dpb->insertString(&throw_status, isc_dpb_sql_role_name, role);
		}

		const char *charset = properties->findValue ("charset", NULL);
		if ( !charset )
			charset = properties->findValue ("characterset", NULL);

		if (charset && *charset)
		{
			dpb->insertString(&throw_status, isc_dpb_lc_ctype, charset);
			charsetCode = findCharsetsCode( charset );
		}

		const char *property = properties->findValue ("databaseAccess", NULL);

		if ( property )
			databaseAccess = (int)(*property - '0');
		else
			databaseAccess = 0;

		//Since I don't know how to implement INT128, DECFLOAT & TIMIZONE just now
		//because there are NO appropriate ODBC SQL types in ODBC spec
		//we'll tempopary use a legacy bindings here.
		const char* enable_compat_bind = properties->findValue("EnableCompatBind", "Y");
		if( *enable_compat_bind == 'Y' )
		{
			const char* bind_cmd = properties->findValue("SetCompatBind", NULL);
			dpb->insertString(&throw_status, isc_dpb_set_bind,
				(bind_cmd && *bind_cmd) ? bind_cmd : "int128 to varchar;decfloat to legacy;time zone to legacy");
		}

		//Wire Compression
		const char* enable_wire_compression = properties->findValue("EnableWireCompression", "N");
		if (*enable_wire_compression == 'Y')
		{
			dpb_config << "WireCompression=true\n";
		}

		//store accumulated dpb config
		dpb->insertString(&throw_status, isc_dpb_config, dpb_config.str().c_str());
	}
	catch( const FbException& error )
	{
		const ISC_STATUS * statusVector = error.getStatus()->getErrors();
		throw SQLEXCEPTION ( GDS->getSqlCode( statusVector ), statusVector [1], getIscStatusText( error.getStatus() ) );
	}

	CheckStatusWrapper check_status( GDS->_status );

	databaseHandle =
		GDS->_prov->attachDatabase( &check_status, dbName, dpb->getBufferLength(&check_status), dpb->getBuffer(&check_status) );

	dpb.reset();

	if ( check_status.getState() & IStatus::STATE_ERRORS )
	{
		const ISC_STATUS * statusVector = check_status.getErrors();

		if ( statusVector [1] == isc_io_error )
		{
			if ( databaseAccess == CREATE_DB )
				createDatabase( dbName, properties );
			else
			{
				JString text;
				
				switch ( statusVector [7] )
				{
				case isc_io_access_err:
					text.Format ("File Database is used by another process");
					break;

				case isc_io_open_err:
					text.Format ("File Database is not found");
					break;

				default:
					text.Format ("Unavailable Database");
					break;
				}

				throw SQLEXCEPTION ( GDS->getSqlCode( statusVector ), statusVector [1], text );
			}
		}
		else
			throw SQLEXCEPTION ( GDS->getSqlCode( statusVector ), statusVector [1], getIscStatusText( &check_status ) );
	}
	else if ( databaseAccess == DROP_DB )
	{
		try
		{
			databaseHandle->dropDatabase( &throw_status );
		}
		catch( const FbException& error )
		{
			const ISC_STATUS * statusVector = error.getStatus()->getErrors();
			throw SQLEXCEPTION ( GDS->getSqlCode( statusVector ), statusVector [1], getIscStatusText( error.getStatus() ) );
		}
		return;
	}

	firstUse.complete( GDS, databaseHandle );

	char result [2048];
	databaseDialect = SQL_DIALECT_V5;

	databaseHandle->getInfo( &check_status, sizeof (databaseInfoItems),
	                         (const unsigned char*)databaseInfoItems, sizeof (result), (unsigned char*)result );

	if( ( check_status.getState() & IStatus::STATE_ERRORS ) == 0 )
	{
		for ( InfoReader info( result, sizeof (result) ); info.next(); )
		{
			const char * const p = info.data;
			const char * const last = p + info.length;

			// Text that starts with its length in one byte
			auto textAt = [last]( const char * from ) -> JString
			{
				if ( from >= last )
					return JString();
				return JString( from + 1, (int)(std::min)( (ptrdiff_t)(unsigned char)*from, last - from - 1 ) );
			};

			switch ( info.item )
			{
			case isc_info_db_id:
				{
					databaseNameFromServer = textAt( p + 1 );
					databaseServerName = textAt( p + 2 + databaseNameFromServer.length() );
				}
				break;

			case isc_info_db_sql_dialect:
				databaseDialect = info.number();
				break;
			
			case isc_info_base_level:
				serverBaseLevel = info.number();
				break;

			case isc_info_user_names:
				if ( userAccess.IsEmpty() )
				{
					userName = textAt( p );
					userAccess = userName;
					userType = 8;
				}
				break;

			case isc_info_firebird_version:
				{
					int level = 0;
					if ( info.length < 2 )
						break;
					const char * start = p + 2;
					const char * beg = start;
					const char * end = beg + (std::min)( (ptrdiff_t)(unsigned char)p [1], last - beg );
					
					while ( beg < end )
					{
						if ( *beg >= '0' && *beg <= '9' )
						{
							switch ( ++level )
							{
							case 1:
								majorFb = atoi(beg);
								while( ++beg < end && *beg != '.' );
								break;
							case 2:
								minorFb = atoi(beg);
								while( ++beg < end && *beg != '.' );
								break;
							default:
								versionFb = atoi(beg);
								while( beg < end && ( *beg >= '0' && *beg <= '9' || *beg == ' ' ) )
									beg++;
								if ( beg < end && *beg == '.' )
									break;
								beg = end;
								break;
							}
						}
						else
							beg++;
					}
					databaseProductName = "Firebird";
				}
				break;

			case isc_info_version:
				{
					JString productName;
					int level = 0;
					int major = 0, minor = 0, version = 0;
					if ( info.length < 2 )
						break;
					const char * start = p + 2;
					const char * beg = start;
					const char * end = beg + (std::min)( (ptrdiff_t)(unsigned char)p [1], last - beg );
					const char * tmp = NULL;
					
					while ( beg < end )
					{
						if ( *beg >= '0' && *beg <= '9' )
						{
							switch ( ++level )
							{
							case 1:
								tmp = beg;
								major = atoi(beg);
								while( ++beg < end && *beg != '.' );
								break;
							case 2:
								minor = atoi(beg);
								while( ++beg < end && *beg != '.' );
								break;
							default: // Firebird (##.##.##.####) and Yaffil(##.##.####)
								version = atoi(beg);
								while( beg < end && ( *beg >= '0' && *beg <= '9' || *beg == ' ' ) )
									beg++;
								if ( beg < end && *beg == '.' )
									break;
								if ( beg < end )
								{
									productName = JString( beg, end - beg );

									const char *endBeg = beg;

									while( endBeg < end && *endBeg != ' ' )
										endBeg++;

									databaseProductName = JString( beg, endBeg - beg );
								}
								beg = end;
								break;
							}
						}
						else
							beg++;
					}
					// Build SQL_DBMS_VER from the FIREBIRD PRODUCT version
					// (majorFb/minorFb/versionFb, captured from isc_info_firebird_version)
					// rather than from the engine / ODS-compat version parsed above.
					//
					// Background: isc_info_version returns a legacy InterBase-style
					// string whose leading digits are the ENGINE implementation
					// version (currently "6.3.x" on every supported Firebird — that
					// number tracks the wire protocol / ODS compatibility level, not
					// the Firebird release), while isc_info_firebird_version (added
					// in FB 2.x) returns the actual Firebird product version string.
					// The ODBC specification defines SQL_DBMS_VER as "the version of
					// the current DBMS product" — so reporting the engine number
					// mis-identifies every Firebird server as 6.x to every ODBC
					// consumer (downstream tools, version-gated tests, etc.).
					//
					// Fall back to the engine numbers only when isc_info_firebird_version
					// was not returned (very old InterBase / pre-2.0 Firebird), which
					// we detect as the defaults set in the Attachment constructor
					// (majorFb=1, minorFb=0, versionFb=0).
					const bool haveFbVersion =
						majorFb > 1 || minorFb > 0 || versionFb > 0;
					serverVersion.Format( "%02d.%02d.%04d %.*s %s",
						haveFbVersion ? majorFb   : major,
						haveFbVersion ? minorFb   : minor,
						haveFbVersion ? versionFb : version,
						tmp ? tmp - start : 0, start, (const char*)productName );
				}
				break;

			case isc_info_page_size:
				pageSize = info.number();
				break;
			}
		}
	}
	
	if ( dialect && *dialect == '1')
		databaseDialect = SQL_DIALECT_V5;
	else
		databaseDialect = SQL_DIALECT_V6;

	const char* property = properties->findValue ("quoted", NULL);

	if ( property && *property == 'Y')
		quotedIdentifier = true;
	else
		quotedIdentifier = false;

	property = properties->findValue ("sensitive", NULL);

	if ( property && *property == 'Y')
		sensitiveIdentifier = true;
	else
		sensitiveIdentifier = false;

	property = properties->findValue ("autoQuoted", NULL);

	if ( property && *property == 'Y')
		autoQuotedIdentifier = true;
	else
		autoQuotedIdentifier = false;

	property = properties->findValue ("useSchema", NULL);

	if ( property )
	{
		switch ( *property )
		{
		case '1': // remove SCHEMA from SQL query
			useSchemaIdentifier = 1;
			break;

		case '2': // use full SCHEMA
			useSchemaIdentifier = 2;
			break;

		default:
		case '0': // set null field SCHEMA
			useSchemaIdentifier = 0;
			break;
		}
	}
	else
		useSchemaIdentifier = 0;

	property = properties->findValue ("useLockTimeout", NULL);

	if (property && *property)
	{
		// The server refuses anything else. 0 is no limit, and so is a negative value.
		const long seconds = strtol( property, NULL, 10 );
		useLockTimeoutWaitTransactions = seconds < 0 ? 0 : seconds > 32767 ? 32767 : (int)seconds;
	}

	property = properties->findValue ("dsn", NULL);

	if (property && *property)
		dsn = property;

	checkAdmin();
}

void Attachment::addRef()
{
	++useCount;
}

int Attachment::release()
{
	if (--useCount == 0)
	{
		delete this;
		return 0;
	}

	return useCount;
}

int Attachment::getDatabaseDialect()
{
	return databaseDialect;
}

void Attachment::checkAdmin()
{
	admin = !strcasecmp( (const char *)userName, "SYSDBA" );

	if ( admin )
	{
		userAccess = "";
		userType = 0;
	}
}

bool Attachment::isAdmin()
{
	return admin;
}

JString& Attachment::getUserAccess()
{
	return userAccess;
}

int Attachment::getUserType()
{
	return userType;
}

}; // end namespace IscDbcLibrary
