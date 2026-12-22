#if !defined(_SQLWCHAR_H_INCLUDED_)
#define _SQLWCHAR_H_INCLUDED_

// SQLWCHAR holds UTF-16 code units on every platform, while wchar_t has four
// bytes outside Windows and the charset converters work on wchar_t. Application
// buffers must only be read and written through these helpers.

#include <string>
#include <vector>

inline size_t sqlWcsLen( const SQLWCHAR *text )
{
	size_t length = 0;
	while ( text[length] )
		++length;
	return length;
}

// Converts `count` bytes into at most `count` SQLWCHAR units. No terminator is
// added. Returns the number of units, or (size_t)-1 on an invalid sequence.
template<class Converter>
size_t mbsToSqlWchar( Converter convert, SQLWCHAR *dest, const char *src, size_t count )
{
	const std::string input( src, count );
	std::vector<wchar_t> wide( count + 1 );
	const size_t converted = convert( wide.data(), input.c_str(), count );
	if ( converted == (size_t)-1 )
		return converted;

	size_t units = 0;
	for ( size_t i = 0; i < converted && i < count && units < count; ++i )
	{
		unsigned int code = (unsigned int)wide[i];
		if ( sizeof(wchar_t) > sizeof(SQLWCHAR) && code > 0xffff )
		{
			if ( units + 2 > count )
				break;
			code -= 0x10000;
			dest[units++] = (SQLWCHAR)( 0xd800 + ( code >> 10 ) );
			dest[units++] = (SQLWCHAR)( 0xdc00 + ( code & 0x3ff ) );
		}
		else
			dest[units++] = (SQLWCHAR)code;
	}
	return units;
}

#endif // !defined(_SQLWCHAR_H_INCLUDED_)
