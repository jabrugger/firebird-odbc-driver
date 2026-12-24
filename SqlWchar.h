#if !defined(_SQLWCHAR_H_INCLUDED_)
#define _SQLWCHAR_H_INCLUDED_

// SQLWCHAR holds UTF-16 code units on every platform, while wchar_t has four
// bytes outside Windows and the charset converters work on wchar_t. Application
// buffers must only be read and written through these helpers.

#include <string.h>
#include <string>
#include <vector>

inline size_t sqlWcsLen( const SQLWCHAR *text )
{
	size_t length = 0;
	while ( text[length] )
		++length;
	return length;
}

inline bool isHighSurrogate( SQLWCHAR unit )
{
	return ( unit & 0xfc00 ) == 0xd800;
}

// Converts `count` bytes into at most `count` SQLWCHAR units. No terminator is
// added. Returns the number of units, or (size_t)-1 on an invalid sequence.
template<class Converter>
size_t mbsToSqlWchar( Converter convert, SQLWCHAR *dest, const char *src, size_t count )
{
	size_t units = 0;
	while ( units < count && !( src[units] & 0x80 ) )	// ASCII, NUL included
	{
		dest[units] = (SQLWCHAR)src[units];
		++units;
	}

	// The converters stop at a NUL, so each part between them is converted alone
	for ( size_t at = units; at < count; )
	{
		const char *end = (const char*)memchr( src + at, 0, count - at );
		const size_t size = end ? end - ( src + at ) : count - at;
		const std::string input( src + at, size );
		std::vector<wchar_t> wide( size + 1 );
		const size_t converted = size ? convert( wide.data(), input.c_str(), size ) : 0;
		if ( converted == (size_t)-1 )
			return converted;

		for ( size_t i = 0; i < converted && i < size && units < count; ++i )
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

		at += size;
		if ( end )
		{
			if ( units < count )
				dest[units++] = 0;
			++at;
		}
	}
	return units;
}

// Converts `count` SQLWCHAR units, which can contain NUL. Returns false when a
// character does not exist, such as half of a surrogate pair.
template<class Converter>
bool sqlWcharToMbs( Converter convert, const SQLWCHAR *src, size_t count, std::string &dest )
{
	size_t at = 0;
	while ( at < count && src[at] < 0x80 )
		++at;
	dest.assign( src, src + at );

	while ( at < count )
	{
		std::vector<wchar_t> wide;
		while ( at < count && src[at] )
		{
			const SQLWCHAR unit = src[at];
			if ( ( unit & 0xf800 ) == 0xd800 )
			{
				if ( !isHighSurrogate( unit ) || at + 1 == count || ( src[at + 1] & 0xfc00 ) != 0xdc00 )
					return false;
				if ( sizeof(wchar_t) > sizeof(SQLWCHAR) )
				{
					wide.push_back( (wchar_t)( 0x10000 + ( ( unit & 0x3ff ) << 10 ) + ( src[at + 1] & 0x3ff ) ) );
					at += 2;
					continue;
				}
				wide.push_back( src[at++] );
			}
			wide.push_back( src[at++] );
		}
		wide.push_back( 0 );

		if ( wide.size() > 1 )
		{
			const size_t size = convert( NULL, wide.data(), 0 );
			if ( size == (size_t)-1 )
				return false;
			std::vector<char> text( size + 1 );
			const size_t written = convert( text.data(), wide.data(), size + 1 );
			if ( written > size )
				return false;
			dest.append( text.data(), written );
		}

		if ( at < count )
		{
			dest.push_back( 0 );
			++at;
		}
	}
	return true;
}

#endif // !defined(_SQLWCHAR_H_INCLUDED_)
