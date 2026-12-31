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
 *
 *
 *  Modified by Jorge Andrés Brugger, 2026-12-31: the texts are Unicode, so that
 *  every language is shown with any ANSI code page; right-to-left languages.
 */

#if !defined(_DIALOGTEXT_H_)
#define _DIALOGTEXT_H_

#include <windows.h>
#include <initializer_list>
#include <map>
#include <mutex>
#include <string>
#include "DialogLanguage.h"

inline std::wstring wideText( const char *text, UINT codePage )
{
	const int length = MultiByteToWideChar( codePage, 0, text, -1, NULL, 0 );
	if ( length <= 1 )
		return std::wstring();

	std::wstring wide( length, L'\0' );
	MultiByteToWideChar( codePage, 0, text, -1, &wide[0], length );
	wide.resize( length - 1 );
	return wide;
}

// Text that comes from the application, from Firebird or from Windows.
inline std::wstring wideAnsi( const char *text )
{
	return wideText( text, CP_ACP );
}

// The texts of the dialogs are kept in UTF-8. The result stays valid.
inline const wchar_t *dialogText( const char *utf8 )
{
	static std::mutex mutex;
	static std::map<const char*, std::wstring> texts;

	std::lock_guard<std::mutex> lock( mutex );
	const auto found = texts.find( utf8 );
	if ( found != texts.end() )
		return found->second.c_str();

	return ( texts[utf8] = wideText( utf8, CP_UTF8 ) ).c_str();
}

// Puts the values where the text has "%s" or "%d", in their order. A translation
// cannot make it read what is not there.
inline std::wstring formatText( const wchar_t *format, std::initializer_list<std::wstring> values )
{
	std::wstring result;
	auto value = values.begin();

	for ( const wchar_t *c = format; *c; ++c )
		if ( c[0] == L'%' && ( c[1] == L's' || c[1] == L'd' ) && value != values.end() )
		{
			result += *value++;
			++c;
		}
		else
			result += *c;

	return result;
}

inline int showMessage( HWND window, const wchar_t *text, const wchar_t *title, UINT flags, bool rightToLeft )
{
	if ( rightToLeft )
		flags |= MB_RTLREADING | MB_RIGHT;

	return MessageBoxW( window, text, title, flags );
}

// In a mirrored dialog, what is not written from right to left keeps its own
// direction: paths, names, numbers and addresses.
inline void keepLeftToRight( HWND control )
{
	if ( !control )
		return;

	const LONG_PTR style = GetWindowLongPtrW( control, GWL_EXSTYLE );
	SetWindowLongPtrW( control, GWL_EXSTYLE, style & ~(LONG_PTR)WS_EX_LAYOUTRTL );
	InvalidateRect( control, NULL, TRUE );
}

#endif
