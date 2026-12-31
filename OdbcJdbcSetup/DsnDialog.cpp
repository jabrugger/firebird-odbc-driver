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
 *  Modified by Jorge Andrés Brugger, 2026-12-31: About button; more languages, Unicode
 *  texts and right-to-left layout.
 */
//
// DsnDialog.cpp : implementation file
//
#include <stdio.h>
#include <string.h>
#include "OdbcJdbcSetup.h"
#include "../IscDbc/Connection.h"
#include "CommonUtil.h"
#include "DsnDialog.h"
#include "../SetupAttributes.h"
#include "ServiceTabCtrl.h"
#include "ServiceClient.h"
#include "AboutDialog.h"

namespace OdbcJdbcSetupLibrary {

extern HINSTANCE m_hInstance;
int currentCP;

TranslateString translate[] = 
{
	#include "res/resource.en"
,
	#include "res/resource.ru"
,
	#include "res/resource.uk"
,
	#include "res/resource.es"
,
	#include "res/resource.it"
,
	#include "res/resource.de"
,
	#include "res/resource.fr"
,
	#include "res/resource.pt"
,
	#include "res/resource.id"
,
	#include "res/resource.zh"
,
	#include "res/resource.ja"
,
	#include "res/resource.hi"
,
	#include "res/resource.bn"
,
	#include "res/resource.ar"
,
	#include "res/resource.ur"
};

void initCodePageTranslate( int userLCID )
{
	int i;
	int count = sizeof ( translate ) / sizeof ( *translate );

	userLCID = translationLCID( userLCID );

	for( currentCP = -1, i = 0; i < count; i++ )
		if ( translate[i].userLCID == userLCID )
		{
			currentCP = i;
			break;
		}
}

using namespace IscDbcLibrary;

BOOL CALLBACK wndprocDsnDialog( HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam);
void ProcessCDError(DWORD dwErrorCode, HWND hWnd);

CDsnDialog::CDsnDialog( HWND hDlgParent, 
					    const char **jdbcDrivers,
						const char **jdbcCharsets,
						const char **useShemasIdentifier )
{
	m_hWndDlg = NULL;
	m_hWndParent = hDlgParent;

	m_database = "";
	m_client = "";
	m_name = "";
	m_description = "";
	m_password = "";
	m_user = "";
	m_driver = "";
	m_role = "";
	m_charset = "";
	m_locktimeout = "";
	m_useschema = "0";
	m_readonly = FALSE;
	m_nowait = FALSE;
	m_dialect3 = TRUE;
	m_quoted = TRUE;
	m_sensitive = FALSE;
	m_autoQuoted = FALSE;
	m_safeThread = FALSE;
	m_setBindCommand = "";
	m_enableCompatMode = TRUE;
	m_enableWireCompression = FALSE;

	drivers = jdbcDrivers;
	charsets = jdbcCharsets;
	useshemas = useShemasIdentifier;
}

void CDsnDialog::SetDisabledDlgItem(HWND hDlg, int ID, BOOL bDisabled)
{
	HWND hWnd = GetDlgItem(hDlg, ID);
	int style = GetWindowLong(hWnd, GWL_STYLE);
	if ( bDisabled )style |= WS_DISABLED;
	else			style &= ~WS_DISABLED;
	SetWindowLong(hWnd, GWL_STYLE, style);
	InvalidateRect(hWnd, NULL, TRUE);
}

void CDsnDialog::UpdateData(HWND hDlg, BOOL bSaveAndValidate)
{
	HWND hWnd;

	if ( bSaveAndValidate )
	{
		GetDlgItemText(hDlg, IDC_DATABASE, m_database.getBuffer(256), 256);
		GetDlgItemText(hDlg, IDC_CLIENT, m_client.getBuffer(256), 256);
		GetDlgItemText(hDlg, IDC_NAME, m_name.getBuffer(256), 256);
		GetDlgItemText(hDlg, IDC_DESCRIPTION, m_description.getBuffer(256), 256);
		GetDlgItemText(hDlg, IDC_PASSWORD, m_password.getBuffer(256), 256);
		GetDlgItemText(hDlg, IDC_USER, m_user.getBuffer(256), 256);
		GetDlgItemText(hDlg, IDC_COMPAT_BINDINGS, m_setBindCommand.getBuffer(256), 256);

		hWnd = GetDlgItem(hDlg, IDC_DRIVER);
		
		int nLen = GetWindowTextLength(hWnd);
		if (nLen > 0)
			GetWindowText(hWnd, m_driver.getBuffer(nLen), nLen+1);
		else
			GetWindowText(hWnd, m_driver.getBuffer(256), 256+1);

		GetDlgItemText(hDlg, IDC_ROLE, m_role.getBuffer(256), 256);

		hWnd = GetDlgItem(hDlg, IDC_CHARSET);
		
		nLen = GetWindowTextLength(hWnd);
		if (nLen > 0)
			GetWindowText(hWnd, m_charset.getBuffer(nLen), nLen+1);
		else
			GetWindowText(hWnd, m_charset.getBuffer(256), 256+1);

		hWnd = GetDlgItem(hDlg, IDC_COMBOBOX_USE_SCHEMA);
		
		intptr_t selectUse = SendMessage( hWnd, CB_GETCURSEL, (WPARAM)0, (LPARAM)0 );

		if ( selectUse == CB_ERR )
			selectUse = 0;

		*m_useschema.getBuffer(1) = selectUse + '0';

        m_readonly = SendDlgItemMessage(hDlg, IDC_CHECK_READ, BM_GETCHECK, 0, 0);
        m_nowait = SendDlgItemMessage(hDlg, IDC_CHECK_NOWAIT, BM_GETCHECK, 0, 0);

		hWnd = GetDlgItem(hDlg, IDC_LOCKTIMEOUT);

		nLen = GetWindowTextLength(hWnd);
		if (nLen > 0)
			GetWindowText(hWnd, m_locktimeout.getBuffer(nLen), nLen+1);
		else
			GetWindowText(hWnd, m_locktimeout.getBuffer(256), 256+1);

        m_dialect3 = IsDlgButtonChecked(hDlg, IDC_DIALECT3);

		m_quoted = SendDlgItemMessage(hDlg, IDC_CHECK_QUOTED, BM_GETCHECK, 0, 0);
		m_sensitive = SendDlgItemMessage(hDlg, IDC_CHECK_SENSITIVE, BM_GETCHECK, 0, 0);
		m_autoQuoted = SendDlgItemMessage(hDlg, IDC_CHECK_AUTOQUOTED, BM_GETCHECK, 0, 0);
		m_safeThread = SendDlgItemMessage(hDlg, IDC_CHECK_SFTHREAD, BM_GETCHECK, 0, 0);
		m_enableCompatMode = SendDlgItemMessage(hDlg, IDC_CHECK_COMPAT_MODE, BM_GETCHECK, 0, 0);
		m_enableWireCompression = SendDlgItemMessage(hDlg, IDC_CHECK_WIRE_COMPRESSION, BM_GETCHECK, 0, 0);
	}
	else
	{
		SetDlgItemText( hDlg, IDC_DATABASE, (const char *)m_database );
		SetDlgItemText( hDlg, IDC_CLIENT, (const char *)m_client );
		SetDlgItemText( hDlg, IDC_NAME, (const char *)m_name );
		SetDlgItemText( hDlg, IDC_DESCRIPTION, (const char *)m_description );
		SetDlgItemText( hDlg, IDC_PASSWORD, (const char *)m_password );
		SetDlgItemText( hDlg, IDC_USER, (const char *)m_user );
		SetDlgItemText( hDlg, IDC_COMPAT_BINDINGS, (const char*)m_setBindCommand );

		hWnd = GetDlgItem(hDlg, IDC_DRIVER);

		if (SendMessage(hWnd, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)(const char *)m_driver) == CB_ERR)
			SetWindowText(hWnd, (const char *)m_driver);

		SetDlgItemText(hDlg, IDC_ROLE, (const char *)m_role);

		hWnd = GetDlgItem(hDlg, IDC_CHARSET);

		if ( m_charset.IsEmpty() )
			SetWindowText( hWnd, (const char *)*charsets);
		else if ( SendMessage( hWnd, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)(const char *)m_charset) == CB_ERR )
			SetWindowText( hWnd, (const char *)m_charset);

		hWnd = GetDlgItem(hDlg, IDC_COMBOBOX_USE_SCHEMA);

		const int selectUse = m_useschema.IsEmpty() ? 0 : *m_useschema.getString() - '0';

		if ( SendMessage( hWnd, CB_SETCURSEL, (WPARAM)selectUse, (LPARAM)0 ) == CB_ERR )
			SendMessage( hWnd, CB_SETCURSEL, (WPARAM)0, (LPARAM)0 );

        CheckDlgButton( hDlg, IDC_CHECK_READ, m_readonly );
        CheckDlgButton( hDlg, IDC_CHECK_NOWAIT, m_nowait );
		SetDlgItemText( hDlg, IDC_LOCKTIMEOUT, (const char *)m_locktimeout );

		if ( !m_nowait )
		{
			EnableWindow( GetDlgItem( hDlg, IDC_LOCKTIMEOUT ), TRUE );
			SetDisabledDlgItem( hDlg, IDC_STATIC_LOCKTIMEOUT, FALSE );
		}
		else
		{
			EnableWindow( GetDlgItem( hDlg, IDC_LOCKTIMEOUT ), FALSE );
			SetDisabledDlgItem( hDlg, IDC_STATIC_LOCKTIMEOUT );
		}

		CheckDlgButton(hDlg, IDC_CHECK_COMPAT_MODE, m_enableCompatMode);
		if ( m_enableCompatMode )
		{
			EnableWindow(GetDlgItem(hDlg, IDC_COMPAT_BINDINGS), TRUE);
			SetDisabledDlgItem(hDlg, IDC_STATIC_COMPAT_BIND_LBL, FALSE);
		}
		else
		{
			EnableWindow(GetDlgItem(hDlg, IDC_COMPAT_BINDINGS), FALSE);
			SetDisabledDlgItem(hDlg, IDC_STATIC_COMPAT_BIND_LBL );
		}

		CheckDlgButton(hDlg, IDC_CHECK_WIRE_COMPRESSION, m_enableWireCompression);

        CheckDlgButton( hDlg, IDC_CHECK_QUOTED, m_quoted );

		CheckRadioButton( hDlg, IDC_DIALECT3, IDC_DIALECT1, m_dialect3 ? IDC_DIALECT3 : IDC_DIALECT1 );
		if ( m_dialect3 )
		{
			SetDisabledDlgItem( hDlg, IDC_CHECK_QUOTED, FALSE );
			if ( m_quoted )
			{
				SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE, FALSE );
				SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED, FALSE );
			}
			else
			{
				SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE );
				SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED );
			}
		}
		else
		{
			SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE );
			SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED );
		}

        CheckDlgButton( hDlg, IDC_CHECK_SENSITIVE, m_sensitive );
        CheckDlgButton( hDlg, IDC_CHECK_AUTOQUOTED, m_autoQuoted );
        CheckDlgButton( hDlg, IDC_CHECK_SFTHREAD, m_safeThread );
	}
}

/////////////////////////////////////////////////////////////////////////////
// CDsnDialog message handlers

BOOL CDsnDialog::IsLocalhost(char * fullPathFileName, int &nSme)
{
	char * ptStr = fullPathFileName;
	if(!ptStr)
		return FALSE;

	int nOk = FALSE;
	nSme = 0;

	while(*ptStr && *ptStr == ' ')ptStr++;
    if(!strncasecmp(ptStr,"localhost",9))
	{
		ptStr += 9;
		while(*ptStr && *ptStr == ' ')ptStr++;
		if( *ptStr == ':' )
		{
			nSme = ptStr - fullPathFileName + 1;
			nOk = TRUE;
		}
	}

	while( *ptStr )
	{
		if ( *ptStr == '/')*ptStr = '\\';
		++ptStr;
	}

	return nOk;
}

void CDsnDialog::CheckRemotehost(char * fullPathFileName)
{
	char * ptCh, * ptStr = fullPathFileName;
	if(!ptStr)
		return;

	ptCh = ptStr;
	while( *ptCh == ' ' ) ++ptCh;

	if ( *(short*)ptCh == 0x5c5c ) // if '\\'
	{	// after "Browse"
		ptCh+=2;
		// name server	
		while( *ptCh && *ptCh != '\\' )
			*ptStr++ = *ptCh++;

		if ( *ptCh )	// "\\server" alone has nothing after the name
			++ptCh;
		*ptStr++ = ':';

		// name disk
		while( *ptCh && *ptCh != '\\' )
			*ptStr++ = *ptCh++;

		//	*ptCh == '\\' alwaus
		*ptStr++ = ':';

		while( *ptCh )
		{
			if ( *ptCh == '\\' )
				*ptStr++ = '/', *ptCh++;
			else
				*ptStr++ = *ptCh++;
		}

		*ptStr = '\0';
	}
	else
	{// find ':' without '\\';   c:\ it's not server
		while( *ptCh && *ptCh != ':') ++ptCh;

		if ( *ptCh == ':' && *(ptCh+1) != '\\')
		{
			char * ptNext;
			memmove(ptStr+2,ptStr,strlen(ptStr)+1);
			*(short*)ptStr = 0x5c5c;
			ptCh += 2;
			*ptCh++ = '\\';
			ptNext = ptCh;

			while( *ptNext )
			{
				if ( *ptNext == '/' ) 
					*ptCh++ = '\\', ++ptNext;
				else if ( *ptNext == ':' )
					++ptNext;
				else
					*ptCh++ = *ptNext++;
			}

			*ptCh = '\0';
		}
	}
}

// GetOpenFileName with a Unicode title; the paths stay in the ANSI code page,
// as the rest of the dialog has them.
static BOOL openFileName( OPENFILENAME &ofn, const wchar_t *title, const wchar_t *filter,
						  const wchar_t *extension )
{
	wchar_t file[1024] = L"";
	MultiByteToWideChar( CP_ACP, 0, ofn.lpstrFile, -1, file, 1024 );

	OPENFILENAMEW wide = { 0 };
	wide.lStructSize = sizeof ( wide );
	wide.lpstrFilter = filter;
	wide.nFilterIndex = 1L;
	wide.lpstrFile = file;
	wide.nMaxFile = 1024;
	wide.lpstrTitle = title;
	wide.Flags = ofn.Flags;
	wide.lpstrDefExt = extension;

	if ( !GetOpenFileNameW( &wide ) )
		return FALSE;

	if ( !WideCharToMultiByte( CP_ACP, 0, file, -1, ofn.lpstrFile, ofn.nMaxFile, NULL, NULL ) )
		*ofn.lpstrFile = '\0';		// too long

	return TRUE;
}

BOOL CDsnDialog::OnFindFile()
{
	int nSme;
	BOOL bLocalhost;
    OPENFILENAME ofn = { 0 };
    char strFullPathFileName[1024];
    char achPathFileName[256];
	const wchar_t * szOpenFilter =	L"Firebird Database Files (*.fdb;*.gdb)\0*.fdb;*.gdb\0"
							L"All files (*.*)\0*.*\0";

	copyPath( strFullPathFileName, m_database );

	if ( (bLocalhost = IsLocalhost(strFullPathFileName,nSme)),bLocalhost )
	{
		memmove(strFullPathFileName,&strFullPathFileName[nSme],strlen(strFullPathFileName) - nSme + 1);
	}
	else
		CheckRemotehost(strFullPathFileName);

    ofn.lStructSize = sizeof(OPENFILENAME);
    ofn.hwndOwner = NULL;
    ofn.hInstance = NULL;
    ofn.lpstrCustomFilter = (LPSTR)NULL;
    ofn.nMaxCustFilter = 0L;
    ofn.nFilterIndex = 1L;              // first filter pair in list
    ofn.lpstrFile = strFullPathFileName; // we need to get the full path to open
    ofn.nMaxFile = sizeof(strFullPathFileName) - PATH_MARGIN;
    ofn.lpstrFileTitle = achPathFileName;    // return final elem of name here
    ofn.nMaxFileTitle = sizeof(achPathFileName);
    ofn.lpstrInitialDir = NULL;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = "*.fdb";
    ofn.nFileOffset = 0;
    ofn.nFileExtension = 0;
    ofn.lCustData = 0;

    if (!openFileName( ofn, _TR( IDS_DLG_TITLE_FINDFILE_DATABASE, "Select Firebird database" ), szOpenFilter, L"*.fdb" ))
	{
		DWORD dwErrorCode = CommDlgExtendedError();

		if (dwErrorCode != FNERR_INVALIDFILENAME)
		{
			ProcessCDError(dwErrorCode, NULL );
			return FALSE;
		}

		strFullPathFileName[0] = '\0';

		if ( !openFileName( ofn, _TR( IDS_DLG_TITLE_FINDFILE_DATABASE, "Select Firebird database" ),
							 szOpenFilter, L"*.fdb" ) )
		{
			ProcessCDError(CommDlgExtendedError(), NULL );
			return FALSE;
		}
	}

	if ( bLocalhost )
	{
		m_database = "localhost:";
		m_database += strFullPathFileName;
	}
	else
	{
		CheckRemotehost(strFullPathFileName);
		m_database = strFullPathFileName;
	}

	return TRUE;
}

BOOL CDsnDialog::OnFindFileClient()
{
    OPENFILENAME ofn = { 0 };
    char strFullPathFileName[1024];
    char achPathFileName[256];
	const wchar_t * szOpenFilter =	L"Firebird Client Files (*.dll)\0*.dll\0"
							L"All files (*.*)\0*.*\0";

	copyPath( strFullPathFileName, m_client );

    ofn.lStructSize = sizeof(OPENFILENAME);
    ofn.hwndOwner = NULL;
    ofn.hInstance = NULL;
    ofn.lpstrCustomFilter = (LPSTR)NULL;
    ofn.nMaxCustFilter = 0L;
    ofn.nFilterIndex = 1L;              // first filter pair in list
    ofn.lpstrFile = strFullPathFileName; // we need to get the full path to open
    ofn.nMaxFile = sizeof(strFullPathFileName) - PATH_MARGIN;
    ofn.lpstrFileTitle = achPathFileName;    // return final elem of name here
    ofn.nMaxFileTitle = sizeof(achPathFileName);
    ofn.lpstrInitialDir = NULL;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST;
    ofn.lpstrDefExt = "*.dll";
    ofn.nFileOffset = 0;
    ofn.nFileExtension = 0;
    ofn.lCustData = 0;

    if (!openFileName( ofn, _TR( IDS_DLG_TITLE_FINDFILE_CLIENT, "Select Firebird client" ), szOpenFilter, L"*.dll" ))
	{
		ProcessCDError(CommDlgExtendedError(), NULL );
		return FALSE;
	}

	m_client = strFullPathFileName;

	return TRUE;
}

BOOL CDsnDialog::OnInitDialog( HWND hDlg )
{
	HWND hWndBox = GetDlgItem( hDlg, IDC_DRIVER );

	m_hWndDlg = hDlg;

	for (const char **driver = drivers; *driver; ++driver)
		SendMessage( hWndBox, CB_ADDSTRING, 0, (LPARAM)*driver );

	hWndBox = GetDlgItem( hDlg, IDC_CHARSET );

	for (const char **charset = charsets; *charset; ++charset)
		SendMessage( hWndBox, CB_ADDSTRING, 0, (LPARAM)*charset );

	hWndBox = GetDlgItem( hDlg, IDC_COMBOBOX_USE_SCHEMA );

	const char **useshema = useshemas;

	SendMessageW( hWndBox, CB_ADDSTRING, 0, (LPARAM)_TR( IDS_USESCHEMA_NULL, *useshema++ ) );
	SendMessageW( hWndBox, CB_ADDSTRING, 1, (LPARAM)_TR( IDS_USESCHEMA_DEL , *useshema++ ) );
	SendMessageW( hWndBox, CB_ADDSTRING, 2, (LPARAM)_TR( IDS_USESCHEMA_FULL, *useshema++ ) );

	return TRUE;
}

#ifdef _WINDOWS

void CDsnDialog::ShowHelp( HWND hDlg )
{
	const bool spanish = currentCP >= 0 && translate[currentCP].userLCID == 0x040a;
	const char *page = spanish
		? "https://github.com/jabrugger/firebird-odbc-driver/blob/master/docs/usage.es.md"
		: "https://github.com/jabrugger/firebird-odbc-driver/blob/master/docs/usage.md";

	// Without a browser, show where the guide is.
	if ( (INT_PTR)ShellExecuteA( hDlg, "open", page, NULL, NULL, SW_SHOWNORMAL ) <= 32 )
		showMessage( hDlg, wideAnsi( page ).c_str(), _TR( IDS_BUTTON_HELP_ODBC, "Help" ),
					 MB_ICONINFORMATION | MB_OK, rightToLeft() );
}

#endif

// The fields and the texts that are not translated.
static void keepDataLeftToRight( HWND hDlg )
{
	const int controls[] = { IDC_NAME, IDC_DESCRIPTION, IDC_DATABASE, IDC_CLIENT, IDC_USER,
							 IDC_PASSWORD, IDC_ROLE, IDC_CHARSET, IDC_LOCKTIMEOUT,
							 IDC_COMPAT_BINDINGS, IDC_STATIC_COMPAT_BIND_LBL };

	for ( int id : controls )
	{
		HWND control = GetDlgItem( hDlg, id );
		keepLeftToRight( control );
		keepLeftToRight( GetWindow( control, GW_CHILD ) );	// the field of a combo box
	}
}

BOOL CALLBACK wndprocDsnDialog( HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam )
{
	CDsnDialog *dsnDialog = (CDsnDialog *)GetWindowLongPtr( hDlg, GW_USERDATA );

	switch ( message )
	{
    case WM_INITDIALOG:

	    SetWindowLongPtr( hDlg, GW_USERDATA, lParam ); 
		if ( !((CDsnDialog*)lParam)->OnInitDialog( hDlg ) )
			return FALSE;
		((CDsnDialog*)lParam)->UpdateData( hDlg, FALSE );
		if ( rightToLeft() )
			keepDataLeftToRight( hDlg );
		return TRUE;

	case WM_COMMAND:
        switch ( LOWORD( wParam ) ) 
		{
        case IDCANCEL:
			EndDialog( hDlg, FALSE );
			return TRUE;

		case IDC_FIND_FILE:
			dsnDialog->UpdateData( hDlg );
			if ( dsnDialog->OnFindFile() )
				dsnDialog->UpdateData( hDlg, FALSE );
			break;

		case IDC_FIND_FILE_CLIENT:
			dsnDialog->UpdateData( hDlg );
			if ( dsnDialog->OnFindFileClient() )
				dsnDialog->UpdateData( hDlg, FALSE );
			break;

        case IDC_BUTTON_SERVICE:
			{
				CServiceTabCtrl dialog( dsnDialog->m_hWndDlg );

				dsnDialog->UpdateData( hDlg );
				dialog.client = dsnDialog->m_client;
				dialog.database = dsnDialog->m_database;
				dialog.user = dsnDialog->m_user;
				dialog.password = dsnDialog->m_password;
				dialog.role = dsnDialog->m_role;

				dialog.DoModal();
			}
			break;

        case IDC_TEST_CONNECTION:
			dsnDialog->UpdateData( hDlg );
			dsnDialog->OnTestConnection( hDlg );
			break;

		case IDC_DIALECT1:
			dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE );
			dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED );
			break;

		case IDC_DIALECT3:
			dsnDialog->UpdateData( hDlg );
			if ( dsnDialog->m_quoted )
			{
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE, FALSE );
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED, FALSE );
			}
			break;

		case IDC_CHECK_QUOTED:
			dsnDialog->UpdateData( hDlg );
			if ( !dsnDialog->m_quoted )
			{
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE );
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED );
			}
			else if ( dsnDialog->m_dialect3 )
			{
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_SENSITIVE, FALSE );
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_CHECK_AUTOQUOTED, FALSE );
			}
			break;

		case IDC_CHECK_NOWAIT:
			dsnDialog->UpdateData( hDlg );
			if ( !dsnDialog->m_nowait )
			{
				EnableWindow( GetDlgItem( hDlg, IDC_LOCKTIMEOUT ), TRUE );
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_STATIC_LOCKTIMEOUT, FALSE );
			}
			else
			{
				EnableWindow( GetDlgItem( hDlg, IDC_LOCKTIMEOUT ), FALSE );
				dsnDialog->SetDisabledDlgItem( hDlg, IDC_STATIC_LOCKTIMEOUT );
			}
			break;

		case IDC_CHECK_COMPAT_MODE:
			dsnDialog->UpdateData(hDlg);
			if (dsnDialog->m_enableCompatMode)
			{
				EnableWindow(GetDlgItem(hDlg, IDC_COMPAT_BINDINGS), TRUE);
				dsnDialog->SetDisabledDlgItem(hDlg, IDC_STATIC_COMPAT_BIND_LBL, FALSE);
			}
			else
			{
				EnableWindow(GetDlgItem(hDlg, IDC_COMPAT_BINDINGS), FALSE);
				dsnDialog->SetDisabledDlgItem(hDlg, IDC_STATIC_COMPAT_BIND_LBL);
			}
			break;

        case IDC_BUTTON_ABOUT:
			showAboutDialog( hDlg );
			break;

        case IDC_HELP_ODBC:
			dsnDialog->ShowHelp( hDlg );
			break;

        case IDOK:
			dsnDialog->UpdateData( hDlg );
			EndDialog( hDlg, TRUE );
            return TRUE;
        }
        break;
	}
    return FALSE ;
}

#ifdef _WINDOWS

void CDsnDialog::removeNameFileDBfromMessage(char * message)
{
	char * pt = message;

	while ( (pt = strstr ( pt, "for file" )) )
	{
		while ( *pt && *pt != '"' ) ++pt;
		if ( *pt && *pt == '"' )
		{
			char * beg = pt++;

			while ( *pt && *pt != '"' ) ++pt;
			if ( *pt && *pt == '"' )
			{
				++pt;
				*beg++ = 'D';
				*beg++ = 'B';
				memmove ( beg, pt, strlen(pt) + 1 );
			}
		}
	}
}

void CDsnDialog::OnTestConnection( HWND hDlg )
{
	wchar_t strHeadDlg[256];

	GetWindowTextW( hDlg, strHeadDlg, 256 );

	auto handle_error = [&](const char* text)
	{
		char buffer[4096 + 512];
		sprintf(buffer, "%.4095s", text);
		removeNameFileDBfromMessage(buffer);
		std::wstring message = std::wstring( _TR(IDS_MESSAGE_02, "Connection failed!") )
							   + L"\n" + wideAnsi( buffer );
		std::wstring title = strHeadDlg;
		UINT flags = MB_ICONERROR | MB_OK;

		if ( rightToLeft() )
		{
			// Firebird's messages are in English, with paths: reading them from
			// right to left moves their punctuation. So the box reads from left to
			// right, and only the translated line and the title are marked.
			message = L"\u200F" + message.insert( message.find( L'\n' ), L"\u200F" );
			title = L"\u202B" + title + L"\u202C";
			flags |= MB_RIGHT;
		}

		MessageBoxW( hDlg, message.c_str(), title.c_str(), flags );
	};

	try
	{
		CServiceClient services;

		UpdateData( hDlg );

		if ( !services.initServices( m_driver ) )
		{
			const std::wstring text = formatText(
				_TR( IDS_ERROR_MESSAGE_01, "Unable to connect to data source: library '%s' failed to load" ),
				{ wideAnsi( m_driver ) } );
			showMessage( hDlg, text.c_str(), strHeadDlg, MB_ICONERROR | MB_OK, rightToLeft() );
			return;
		}

		if ( !services.checkVersion() )
		{
			const std::wstring text = formatText(
				_TR( IDS_ERROR_MESSAGE_03, " Unable to load %s Library : can't find ver. %s " ),
				{ wideAnsi( m_driver ), wideAnsi( DRIVER_VERSION ) } );
			showMessage( hDlg, text.c_str(), _TR( IDS_MESSAGE_02, "Connection failed!" ),
						 MB_ICONINFORMATION | MB_OK, rightToLeft() );
			return;
		}

		if ( !m_user.IsEmpty() )
			services.putParameterValue( SETUP_USER, m_user );
		if ( !m_password.IsEmpty() )
			services.putParameterValue( SETUP_PASSWORD, m_password );
		if ( !m_role.IsEmpty() )
			services.putParameterValue( SETUP_ROLE, m_role );
		if ( !m_charset.IsEmpty() )
			services.putParameterValue( KEY_DSN_CHARSET, m_charset );
		if ( !m_client.IsEmpty() )
			services.putParameterValue( SETUP_CLIENT, m_client );
		
		services.putParameterValue( SETUP_DIALECT, m_dialect3 ? "3" : "1" );
		services.putParameterValue( SETUP_DBNAME, m_database );

		services.putParameterValue( SETUP_ENABLE_COMPAT_BIND, m_enableCompatMode ? "Y" : "N");
		if ( m_enableCompatMode && !m_setBindCommand.IsEmpty() )
			services.putParameterValue( SETUP_SET_COMPAT_BIND, m_setBindCommand );

		services.putParameterValue(SETUP_ENABLE_WIRECOMPRESSION, m_enableWireCompression ? "Y" : "N");

		services.openDatabase();

		showMessage( hDlg, _TR( IDS_MESSAGE_01, "Connection successful!" ), strHeadDlg,
					 MB_ICONINFORMATION | MB_OK, rightToLeft() );
	}
	catch (const SQLException &ex)
	{
		handle_error(ex.getText());
	}
	catch (const std::exception &ex)
	{
		handle_error(ex.what());
	}
}
#endif

void ProcessCDError(DWORD dwErrorCode, HWND hWnd)
{
	LPCTSTR  stringID;

	switch(dwErrorCode)
	{
	case CDERR_DIALOGFAILURE:   stringID="Creation of 'CD' failed on call to DialogBox()";   break;
	case CDERR_STRUCTSIZE:      stringID="Invalid structure size passed to CD";      break;
	case CDERR_INITIALIZATION:  stringID="Failure initializing CD.  Possibly\n\r do to insufficient memory.";  break;
	case CDERR_NOTEMPLATE:      stringID="Failure finding custom template for CD";      break;
	case CDERR_NOHINSTANCE:     stringID="Instance handle not passed to CD";     break;
	case CDERR_LOADSTRFAILURE:  stringID="Failure loading specified string";  break;
	case CDERR_FINDRESFAILURE:  stringID="Failure finding specified resource";  break;
	case CDERR_LOADRESFAILURE:  stringID="Failure loading specified resource";  break;
	case CDERR_LOCKRESFAILURE:  stringID="Failure locking specified resource";  break;
	case CDERR_MEMALLOCFAILURE: stringID="Failure allocating memory for internal CD structure"; break;
	case CDERR_MEMLOCKFAILURE:  stringID="Failure locking memory for internal CD structure";  break;
	case CDERR_NOHOOK:          stringID="No hook function passed to CD but ENABLEHOOK\n\r was passed as a flag";          break;
	case PDERR_SETUPFAILURE:    stringID="Failure setting up resources for CD";    break;
	case PDERR_PARSEFAILURE:    stringID="Failure parsing strings in [devices]\n\rsection of WIN.INI";    break;
	case PDERR_RETDEFFAILURE:   stringID="PD_RETURNDEFAULT flag was set but either the \n\rhDevMode or hDevNames field was nonzero";   break;
	case PDERR_LOADDRVFAILURE:  stringID="Failure loading the printers device driver";  break;
	case PDERR_GETDEVMODEFAIL:  stringID="The printer driver failed to initialize a DEVMODE data structure";  break;
	case PDERR_INITFAILURE:     stringID="Print CD failed during initialization";     break;
	case PDERR_NODEVICES:       stringID="No printer device drivers were found";       break;
	case PDERR_NODEFAULTPRN:    stringID="No default printer was found";    break;
	case PDERR_DNDMMISMATCH:    stringID="Data in DEVMODE contradicts data in DEVNAMES";    break;
	case PDERR_CREATEICFAILURE: stringID="Failure creating an IC"; break;
	case PDERR_PRINTERNOTFOUND: stringID="Printer not found"; break;
	case CFERR_NOFONTS:         stringID="No fonts exist";         break;
	case FNERR_SUBCLASSFAILURE: stringID="Failure subclassing during initialization of CD"; break;
	case FNERR_INVALIDFILENAME: stringID="Invalide filename passed to FileOpen"; break;
	case FNERR_BUFFERTOOSMALL:  stringID="Buffer passed to CD too small to accomodate string";  break;

	case 0:   //User may have hit CANCEL or we got a *very* random error
		return;

	default:
		stringID="Unknown error.";
	}

	showMessage( hWnd, wideAnsi( stringID ).c_str(), _TR( IDS_DLG_TITLE_SETUP, "Firebird ODBC Setup" ),
				 MB_OK, rightToLeft() );
}

intptr_t CDsnDialog::DoModal()
{
	WORD  *p, *pdlgtemplate;
	int   nchar;
	DWORD lStyle;

	pdlgtemplate = p = (PWORD)LocalAlloc( LPTR, 16384 );
	lStyle = DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;

	*p++ = LOWORD (lStyle);
	*p++ = HIWORD (lStyle);
	const DWORD exStyle = rightToLeft() ? WS_EX_LAYOUTRTL : 0;
	*p++ = LOWORD (exStyle);
	*p++ = HIWORD (exStyle);

	WORD *numberOfItems = p++;

	*p++ = 0;          // x
	*p++ = 0;          // y
	*p++ = 330;        // cx
	*p++ = 283;        // cy
	*p++ = 0;          // Menu
	*p++ = 0;          // Class

	// copy the title of the dialog
	nchar = nCopyAnsiToWideChar (p, _TR( IDS_DLG_TITLE_SETUP, "Firebird ODBC Setup" ) );
	p += nchar;

	*p++ = 9;          // FontSize
	nchar = nCopyAnsiToWideChar (p, TEXT("Segoe UI"));
	p += nchar;

	// The order is the one of the Tab key; each label goes before its field.
	int count = 0;
#define ITEM(CONTROL) CONTROL ++count;

	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_DSN, "Data source name (DSN)" ), IDC_STATIC,8,6,150,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_NAME,8,16,150,13,ES_AUTOHSCROLL ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_DESCRIPTION, "Description" ), IDC_STATIC,166,6,156,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_DESCRIPTION,166,16,156,13,ES_AUTOHSCROLL ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_DATABASE, "Database" ), IDC_STATIC,8,34,250,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_DATABASE,8,44,254,13,ES_AUTOHSCROLL ) )
	ITEM( TMP_PUSHBUTTON ( _TR( IDS_BUTTON_FIND_FILE, "Browse" ), IDC_FIND_FILE,267,43,55,15 ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_CLIENT, "Client library (optional)" ), IDC_STATIC,8,62,250,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_CLIENT,8,72,254,13,ES_AUTOHSCROLL ) )
	ITEM( TMP_PUSHBUTTON ( _TR( IDS_BUTTON_FIND_FILE, "Browse" ), IDC_FIND_FILE_CLIENT,267,71,55,15 ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_ACCOUNT, "User" ), IDC_STATIC,8,90,100,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_USER,8,100,100,13,ES_AUTOHSCROLL ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_PASSWORD, "Password" ), IDC_STATIC,115,90,100,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_PASSWORD,115,100,100,13,ES_PASSWORD | ES_AUTOHSCROLL ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_ROLE, "Role" ), IDC_STATIC,222,90,100,9 ) )
	ITEM( TMP_EDITTEXT   ( IDC_ROLE,222,100,100,13,ES_AUTOHSCROLL ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_STATIC_CHARSET, "Character set" ), IDC_STATIC,8,118,100,9 ) )
	ITEM( TMP_COMBOBOX   ( IDC_CHARSET,8,128,100,120,CBS_DROPDOWN | WS_VSCROLL | WS_TABSTOP ) )
	ITEM( TMP_LTEXT      ( _TR( IDS_GROUPBOX_DIALECT, "Dialect" ), IDC_STATIC,115,118,100,9 ) )
	ITEM( TMP_COMTROL    ( 0x0080,"3",IDC_DIALECT3,115,130,26,10, (BS_AUTORADIOBUTTON | WS_VISIBLE | WS_CHILD | WS_TABSTOP | WS_GROUP) ) )
	ITEM( TMP_RADIOCONTROL ( "1",IDC_DIALECT1,"Button",BS_AUTORADIOBUTTON,145,130,26,10 ) )

	ITEM( TMP_GROUPBOX      ( _TR( IDS_GROUPBOX_INIT_TRANSACTION, "Transactions" ), IDC_STATIC,8,148,150,56 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_READ, "Read only" ), IDC_CHECK_READ,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,15,160,138,10 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_NOWAIT, "Do not wait for locks" ), IDC_CHECK_NOWAIT,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,15,173,138,10 ) )
	ITEM( TMP_LTEXT         ( _TR( IDS_STATIC_LOCKTIMEOUT, "Lock timeout, in seconds" ), IDC_STATIC_LOCKTIMEOUT,15,188,108,9 ) )
	ITEM( TMP_EDITTEXT      ( IDC_LOCKTIMEOUT,125,186,27,13,ES_NUMBER | ES_AUTOHSCROLL ) )

	ITEM( TMP_GROUPBOX      ( _TR( IDS_GROUPBOX_OPTIONS, "Options" ), IDC_STATIC,8,207,150,46 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_SFTHREAD, "Safe with threads (recommended)" ), IDC_CHECK_SFTHREAD,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,15,220,138,10 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_WIRE_COMPRESSION, "Compress network traffic" ), IDC_CHECK_WIRE_COMPRESSION,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,15,235,138,10 ) )

	ITEM( TMP_GROUPBOX      ( _TR( IDS_GROUPBOX_EXT_PROPERTY, "Identifiers" ), IDC_STATIC,166,118,156,86 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_QUOTED, "Allow quoted identifiers" ), IDC_CHECK_QUOTED,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,173,131,145,10 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_SENSITIVE, "Case sensitive" ), IDC_CHECK_SENSITIVE,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,173,146,145,10 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_AUTOQUOTED, "Add quotes automatically" ), IDC_CHECK_AUTOQUOTED,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,173,161,145,10 ) )
	ITEM( TMP_COMBOBOX      ( IDC_COMBOBOX_USE_SCHEMA,173,182,142,60,CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP ) )

	ITEM( TMP_GROUPBOX      ( _TR( IDS_CHECK_COMPAT_MODE, "Firebird 4+ types compatibility" ), IDC_STATIC,166,207,156,46 ) )
	ITEM( TMP_BUTTONCONTROL ( _TR( IDS_CHECK_COMPAT_ON, "Enabled" ), IDC_CHECK_COMPAT_MODE,"Button",BS_AUTOCHECKBOX | WS_TABSTOP,173,220,145,10 ) )
	ITEM( TMP_LTEXT         ( "SET BIND:", IDC_STATIC_COMPAT_BIND_LBL,173,236,38,9 ) )
	ITEM( TMP_EDITTEXT      ( IDC_COMPAT_BINDINGS,212,234,103,13,ES_AUTOHSCROLL ) )

	ITEM( TMP_PUSHBUTTON    ( _TR( IDS_BUTTON_TEST_CONNECTION, "Test connection" ), IDC_TEST_CONNECTION,8,261,78,15 ) )
	ITEM( TMP_PUSHBUTTON    ( _TR( IDS_BUTTON_SERVICES, "Services" ), IDC_BUTTON_SERVICE,89,261,38,15 ) )
	ITEM( TMP_PUSHBUTTON    ( _TR( IDS_BUTTON_ABOUT, "About" ), IDC_BUTTON_ABOUT,130,261,50,15 ) )
	ITEM( TMP_DEFPUSHBUTTON ( _TR( IDS_BUTTON_OK, "OK" ), IDOK,183,261,40,15 ) )
	ITEM( TMP_PUSHBUTTON    ( _TR( IDS_BUTTON_CANCEL, "Cancel" ), IDCANCEL,226,261,44,15 ) )
	ITEM( TMP_PUSHBUTTON    ( _TR( IDS_BUTTON_HELP_ODBC, "Help" ), IDC_HELP_ODBC,273,261,49,15 ) )

#undef ITEM
	*numberOfItems = (WORD)count;

	intptr_t nRet = DialogBoxIndirectParamW(m_hInstance, (LPCDLGTEMPLATEW) pdlgtemplate, m_hWndParent, (DLGPROC)wndprocDsnDialog, (LPARAM)this );
	LocalFree (LocalHandle (pdlgtemplate));

	return nRet;
}

}; // end namespace OdbcJdbcSetupLibrary
