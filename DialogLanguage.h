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
 *  The Original Code was created by James A. Starkey for IBPhoenix.
 *  Copyright of the Original Code and of the earlier changes: its authors,
 *  see CREDITS.md.
 *
 *  Contributor(s): Jorge Andrés Brugger (this file, 2026-12-31).
 */

// Which translation of the dialogs belongs to the locale of the user. It needs
// no Windows header, so that it can be tested everywhere.

#if !defined(_DIALOGLANGUAGE_H_)
#define _DIALOGLANGUAGE_H_

// The LCID that the translation files have in their first line. For a language
// without a translation the result is not one of them, and the dialogs are in
// English.
inline int translationLCID( int userLCID )
{
	const int language = userLCID & 0x3ff;	// primary language
	const int locale = userLCID & 0xffff;	// without the sort order

	switch ( language )
	{
	case 0x01:	return 0x0401;	// Arabic
	case 0x04:	// Chinese: only the simplified script is translated
		return locale == 0x0804 || locale == 0x1004 || locale == 0x0004 ? 0x0804 : locale;
	case 0x07:	return 0x0407;	// German
	case 0x0a:	return 0x040a;	// Spanish
	case 0x0c:	return 0x040c;	// French
	case 0x10:	return 0x0410;	// Italian
	case 0x11:	return 0x0411;	// Japanese
	case 0x16:	return 0x0416;	// Portuguese, with the texts of Brazil
	case 0x19:	return 0x0419;	// Russian
	case 0x20:	return 0x0420;	// Urdu
	case 0x21:	return 0x0421;	// Indonesian
	case 0x22:	return 0x0422;	// Ukrainian
	case 0x39:	return 0x0439;	// Hindi
	case 0x45:	return 0x0445;	// Bengali
	}

	return locale;
}

inline bool isRightToLeftLanguage( int lcid )
{
	const int language = lcid & 0x3ff;
	return language == 0x01 || language == 0x20;	// Arabic, Urdu
}

#endif
