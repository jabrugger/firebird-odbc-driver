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

#if !defined(_DIALOGTEXT_H_)
#define _DIALOGTEXT_H_

#include <windows.h>
#include <map>
#include <mutex>
#include <string>

// The texts of the dialogs are kept in UTF-8, and the dialogs use the ANSI code
// page of Windows. The English text is used if that code page has no characters
// for the translation. The result stays valid.
inline const char *dialogText( const char *utf8, const char *english )
{
	static std::mutex mutex;
	static std::map<const char*, std::string> texts;

	std::lock_guard<std::mutex> lock( mutex );
	const auto found = texts.find( utf8 );
	if ( found != texts.end() )
		return found->second.c_str();

	std::string &text = texts[utf8];
	wchar_t wide[512];
	char ansi[1024];
	BOOL lossy = FALSE;
	const UINT codePage = GetACP();
	if ( MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, wide, 512 )
		&& WideCharToMultiByte( codePage, 0, wide, -1, ansi, sizeof ( ansi ), NULL,
								codePage == CP_UTF8 ? NULL : &lossy )
		&& !lossy )
		text = ansi;
	else
		text = english;
	return text.c_str();
}

#endif
