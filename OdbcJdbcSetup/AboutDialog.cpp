/*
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
 */

// The window has its own Unicode template, so that the names and the translations
// are shown right with any ANSI code page of Windows.

#include <string>
#include <vector>
#include "OdbcJdbcSetup.h"
#include "DsnDialog.h"
#include "../SetupAttributes.h"
#include "AboutDialog.h"

namespace OdbcJdbcSetupLibrary {

extern HINSTANCE m_hInstance;
extern int currentCP;
extern TranslateString translate[];

namespace {

const wchar_t *const productPage = L"https://ideaworks.com.ar/software/firebird-odbc/";

const WORD buttonClass = 0x0080;
const WORD staticClass = 0x0082;

std::wstring wide( const char *utf8 )
{
	wchar_t buffer[512];
	return MultiByteToWideChar( CP_UTF8, 0, utf8, -1, buffer, 512 ) ? buffer : L"";
}

std::wstring text( int id, const char *english )
{
	return wide( currentCP == -1 ? english : translate[currentCP].table[id].string );
}

void addString( std::vector<WORD> &data, const std::wstring &string )
{
	data.insert( data.end(), string.begin(), string.end() );
	data.push_back( 0 );
}

void addDword( std::vector<WORD> &data, DWORD value )
{
	data.push_back( LOWORD( value ) );
	data.push_back( HIWORD( value ) );
}

void addItem( std::vector<WORD> &data, WORD controlClass, const std::wstring &string,
			  WORD id, short x, short y, short cx, short cy, DWORD style )
{
	// Each item starts on a DWORD boundary.
	if ( data.size() % 2 )
		data.push_back( 0 );

	addDword( data, style | WS_CHILD | WS_VISIBLE );
	addDword( data, 0 );	// extended style
	data.push_back( x );
	data.push_back( y );
	data.push_back( cx );
	data.push_back( cy );
	data.push_back( id );
	data.push_back( 0xFFFF );
	data.push_back( controlClass );
	addString( data, string );
	data.push_back( 0 );	// no creation data
	++data[4];				// number of items
}

// Opens a page in the browser, or shows its address if there is no browser.
void openPage( HWND hDlg, const wchar_t *page )
{
	if ( (INT_PTR)ShellExecuteW( hDlg, L"open", page, NULL, NULL, SW_SHOWNORMAL ) <= 32 )
		MessageBoxW( hDlg, page, text( IDS_BUTTON_ABOUT, "About" ).c_str(), MB_ICONINFORMATION | MB_OK );
}

INT_PTR CALLBACK aboutProc( HWND hDlg, UINT message, WPARAM wParam, LPARAM )
{
	if ( message == WM_INITDIALOG )
		return TRUE;

	if ( message != WM_COMMAND )
		return FALSE;

	switch ( LOWORD( wParam ) )
	{
	case IDC_ABOUT_PAGE:
		openPage( hDlg, productPage );
		return TRUE;

	case IDC_ABOUT_CREDITS:
		openPage( hDlg, currentCP >= 0 && translate[currentCP].userLCID == 0x040a
			? L"https://github.com/jabrugger/firebird-odbc-driver/blob/master/CREDITS.es.md"
			: L"https://github.com/jabrugger/firebird-odbc-driver/blob/master/CREDITS.md" );
		return TRUE;

	case IDOK:
	case IDCANCEL:
		EndDialog( hDlg, TRUE );
		return TRUE;
	}

	return FALSE;
}

} // namespace

void showAboutDialog( HWND hDlgParent )
{
	std::vector<WORD> data;

	addDword( data, DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU );
	addDword( data, 0 );	// extended style
	data.push_back( 0 );	// number of items
	data.push_back( 0 );	// x
	data.push_back( 0 );	// y
	data.push_back( 240 );	// cx
	data.push_back( 157 );	// cy
	data.push_back( 0 );	// menu
	data.push_back( 0 );	// class
	addString( data, text( IDS_BUTTON_ABOUT, "About" ) );
	data.push_back( 9 );	// font size
	addString( data, L"Segoe UI" );

	const std::wstring name = wide( DRIVER_FULL_NAME " " ODBC_VERSION_STRING );
	const std::wstring maintainer = text( IDS_ABOUT_MAINTAINER, "Community fork maintained by" )
									+ L" Jorge Andr\u00e9s Brugger.";

	addItem( data, staticClass, name, (WORD)IDC_STATIC, 8, 8, 224, 10, SS_NOPREFIX );
	addItem( data, staticClass, maintainer, (WORD)IDC_STATIC, 8, 24, 224, 18, SS_NOPREFIX );
	addItem( data, staticClass, text( IDS_ABOUT_UNOFFICIAL, "It is not an official Firebird Foundation release." ),
			 (WORD)IDC_STATIC, 8, 44, 224, 18, SS_NOPREFIX );
	addItem( data, buttonClass, productPage, IDC_ABOUT_PAGE, 8, 66, 224, 15, BS_PUSHBUTTON | WS_TABSTOP );
	addItem( data, staticClass, text( IDS_ABOUT_LICENSE, "License: Initial Developer's Public License (IDPL)." ),
			 (WORD)IDC_STATIC, 8, 90, 224, 18, SS_NOPREFIX );
	addItem( data, staticClass, text( IDS_ABOUT_CREDITS, "Authors and contributors are listed in CREDITS.md." ),
			 (WORD)IDC_STATIC, 8, 112, 224, 18, SS_NOPREFIX );
	addItem( data, buttonClass, text( IDS_BUTTON_CREDITS, "Credits" ),
			 IDC_ABOUT_CREDITS, 8, 134, 70, 15, BS_PUSHBUTTON | WS_TABSTOP );
	addItem( data, buttonClass, text( IDS_BUTTON_CLOSE, "Close" ),
			 IDOK, 182, 134, 50, 15, BS_DEFPUSHBUTTON | WS_TABSTOP );

	DialogBoxIndirectParamW( m_hInstance, (LPCDLGTEMPLATEW)data.data(), hDlgParent, aboutProc, 0 );
}

}; // end namespace OdbcJdbcSetupLibrary
