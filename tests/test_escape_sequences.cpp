// tests/test_escape_sequences.cpp — ODBC escape sequences: {fn}, {d}, {t}, {ts}, {oj} and {call}

#include "test_helpers.h"
#include <cstring>
#include <string>
#include <vector>

class EscapeSequenceTest : public OdbcConnectedTest {
protected:
    void ExpectText(const char* sql, const char* expected) {
        ASSERT_EQ(SQLExecDirect(hStmt, (SQLCHAR*)sql, SQL_NTS), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLCHAR value[256] = {};
        SQLLEN length = SQL_NULL_DATA;
        ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, value, sizeof(value), &length), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        ASSERT_GE(length, 0);
        ASSERT_LT(length, (SQLLEN)sizeof(value));
        EXPECT_EQ(length, (SQLLEN)strlen(expected));
        EXPECT_STREQ((char*)value, expected);
        EXPECT_EQ(value[length], 0);
        EXPECT_EQ(SQLFetch(hStmt), SQL_NO_DATA);
        ASSERT_EQ(SQLCloseCursor(hStmt), SQL_SUCCESS);
    }
};

// ===== SQLNativeSql =====

TEST_F(EscapeSequenceTest, SQLNativeSqlPlainSqlUnchanged) {
    // Plain SQL without escapes should pass through unchanged
    const char* input = "SELECT UPPER('hello') FROM RDB$DATABASE";
    SQLCHAR output[512] = {};
    SQLINTEGER outputLen = 0;

    SQLRETURN ret = SQLNativeSql(hDbc,
        (SQLCHAR*)input, SQL_NTS,
        output, sizeof(output), &outputLen);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLNativeSql failed: " << GetOdbcError(SQL_HANDLE_DBC, hDbc);

    EXPECT_EQ(std::string((char*)output, outputLen), std::string(input));
}

TEST_F(EscapeSequenceTest, SQLNativeSqlBufferLengths) {
    SQLCHAR input[] = "SELECT 1 FROM RDB$DATABASE";
    const SQLINTEGER full = (SQLINTEGER)sizeof(input) - 1;
    SQLCHAR output[64];
    SQLINTEGER length = 0;

    EXPECT_EQ(SQLNativeSql(hDbc, input, SQL_NTS, output, full + 1, &length), SQL_SUCCESS);
    EXPECT_EQ(length, full);
    EXPECT_STREQ((char*)output, (char*)input);

    EXPECT_EQ(SQLNativeSql(hDbc, input, SQL_NTS, output, 7, &length), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_DBC, hDbc), "01004");
    EXPECT_EQ(length, full);
    EXPECT_STREQ((char*)output, "SELECT");
}

// ===== SQLNativeSqlW counts characters =====

class NativeSqlWideTest : public OdbcConnectedTest {
protected:
    void SetUp() override {
        OdbcConnectedTest::SetUp();
    }

    // The guard shows a write past the end of the buffer.
    static constexpr SQLWCHAR guard = 0x2592;

    SQLRETURN Native(std::vector<SQLWCHAR> sql, SQLINTEGER sqlLength, SQLINTEGER size) {
        output.assign(size + 1, guard);
        length = -1;
        const SQLRETURN ret = SQLNativeSqlW(hDbc, sql.data(), sqlLength, output.data(), size, &length);
        EXPECT_EQ(output[size], guard);
        return ret;
    }

    std::vector<SQLWCHAR> output;
    SQLINTEGER length = -1;
};

TEST_F(NativeSqlWideTest, EvenAndOddLengths) {
    for (const char* text : {"SELECT 1 FROM RDB$DATABASE", "SELECT 12 FROM RDB$DATABASE"}) {
        const SQLINTEGER full = (SQLINTEGER)strlen(text);
        for (SQLINTEGER given : {full, (SQLINTEGER)SQL_NTS}) {
            // The smallest buffer that holds all of the text.
            EXPECT_EQ(Native(ToSqlWchar(text), given, full + 1), SQL_SUCCESS);
            EXPECT_EQ(length, full);
            EXPECT_EQ(FromSqlWchar(output.data()), text);
        }
    }
}

TEST_F(NativeSqlWideTest, EscapeIsTranslated) {
    EXPECT_EQ(Native(ToSqlWchar("SELECT {fn UCASE('a')} FROM RDB$DATABASE"), SQL_NTS, 200), SQL_SUCCESS);
    const std::string text = FromSqlWchar(output.data());
    EXPECT_NE(text.find("UPPER('a')"), std::string::npos) << text;
    EXPECT_EQ((size_t)length, text.size());
}

TEST_F(NativeSqlWideTest, TruncationReportsTheFullLength) {
    for (const char* text : {"SELECT 1 FROM RDB$DATABASE", "SELECT 12 FROM RDB$DATABASE"}) {
        EXPECT_EQ(Native(ToSqlWchar(text), SQL_NTS, 7), SQL_SUCCESS_WITH_INFO);
        EXPECT_EQ(GetSqlState(SQL_HANDLE_DBC, hDbc), "01004");
        EXPECT_EQ((size_t)length, strlen(text));
        EXPECT_EQ(FromSqlWchar(output.data()), "SELECT");
    }
}

TEST_F(NativeSqlWideTest, LengthCanBeAskedForWithoutABuffer) {
    std::vector<SQLWCHAR> sql = ToSqlWchar("SELECT 1 FROM RDB$DATABASE");
    EXPECT_EQ(SQLNativeSqlW(hDbc, sql.data(), SQL_NTS, NULL, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(length, 26);
}

TEST_F(NativeSqlWideTest, AccentedLetterIsOneCharacter) {
    std::vector<SQLWCHAR> sql = ToSqlWchar("SELECT '#' FROM RDB$DATABASE");
    sql[8] = 0xE9; // two bytes in UTF-8
    const SQLINTEGER full = (SQLINTEGER)sql.size() - 1;
    EXPECT_EQ(Native(sql, SQL_NTS, full + 1), SQL_SUCCESS);
    EXPECT_EQ(length, full);
    EXPECT_EQ(output[8], 0xE9);
    EXPECT_EQ(output[full - 1], 'E');
}

// ===== Verify native Firebird functions work directly =====

TEST_F(EscapeSequenceTest, NativeUpperFunction) {
    // Use native Firebird UPPER() instead of {fn UCASE()}
    ExecDirect("SELECT UPPER('hello') FROM RDB$DATABASE");

    SQLCHAR val[32] = {};
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_CHAR, val, sizeof(val), &ind);
    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_STREQ((char*)val, "HELLO");
}

TEST_F(EscapeSequenceTest, NativeLowerFunction) {
    ExecDirect("SELECT LOWER('HELLO') FROM RDB$DATABASE");

    SQLCHAR val[32] = {};
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_CHAR, val, sizeof(val), &ind);
    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_STREQ((char*)val, "hello");
}

TEST_F(EscapeSequenceTest, NativeConcatOperator) {
    // Use native Firebird || operator instead of {fn CONCAT()}
    ExecDirect("SELECT 'Hello' || ' ' || 'World' FROM RDB$DATABASE");

    SQLCHAR val[64] = {};
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_CHAR, val, sizeof(val), &ind);
    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_STREQ((char*)val, "Hello World");
}

TEST_F(EscapeSequenceTest, NativeDateLiteral) {
    // Use native Firebird DATE literal instead of {d '...'}
    ExecDirect("SELECT DATE '2025-06-15' FROM RDB$DATABASE");

    SQL_DATE_STRUCT val = {};
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_TYPE_DATE, &val, sizeof(val), &ind);
    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(val.year, 2025);
    EXPECT_EQ(val.month, 6);
    EXPECT_EQ(val.day, 15);
}

TEST_F(EscapeSequenceTest, NativeTimestampLiteral) {
    // Use native Firebird TIMESTAMP literal instead of {ts '...'}
    ExecDirect("SELECT TIMESTAMP '2025-12-31 23:59:59' FROM RDB$DATABASE");

    SQL_TIMESTAMP_STRUCT val = {};
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_TYPE_TIMESTAMP, &val, sizeof(val), &ind);
    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(val.year, 2025);
    EXPECT_EQ(val.month, 12);
    EXPECT_EQ(val.day, 31);
    EXPECT_EQ(val.hour, 23);
    EXPECT_EQ(val.minute, 59);
    EXPECT_EQ(val.second, 59);
}

TEST_F(EscapeSequenceTest, NativeOuterJoin) {
    // Use native Firebird LEFT OUTER JOIN instead of {oj ...}
    ExecIgnoreError("DROP TABLE ODBC_TEST_OJ_A");
    ExecIgnoreError("DROP TABLE ODBC_TEST_OJ_B");
    Commit();
    ReallocStmt();

    ExecDirect("CREATE TABLE ODBC_TEST_OJ_A (ID INTEGER NOT NULL PRIMARY KEY)");
    Commit();
    ReallocStmt();
    ExecDirect("CREATE TABLE ODBC_TEST_OJ_B (ID INTEGER NOT NULL PRIMARY KEY, A_ID INTEGER)");
    Commit();
    ReallocStmt();

    ExecDirect("INSERT INTO ODBC_TEST_OJ_A (ID) VALUES (1)");
    ExecDirect("INSERT INTO ODBC_TEST_OJ_A (ID) VALUES (2)");
    Commit();
    ReallocStmt();

    ExecDirect("INSERT INTO ODBC_TEST_OJ_B (ID, A_ID) VALUES (10, 1)");
    Commit();
    ReallocStmt();

    // Native Firebird JOIN syntax — no escape braces
    ExecDirect("SELECT A.ID, B.ID FROM ODBC_TEST_OJ_A A "
               "LEFT OUTER JOIN ODBC_TEST_OJ_B B ON A.ID = B.A_ID "
               "ORDER BY A.ID");

    SQLINTEGER aId, bId;
    SQLLEN aInd, bInd;
    SQLBindCol(hStmt, 1, SQL_C_SLONG, &aId, 0, &aInd);
    SQLBindCol(hStmt, 2, SQL_C_SLONG, &bId, 0, &bInd);

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(aId, 1);
    EXPECT_EQ(bId, 10);

    ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(aId, 2);
    EXPECT_EQ(bInd, SQL_NULL_DATA);

    SQLCloseCursor(hStmt);
    ExecIgnoreError("DROP TABLE ODBC_TEST_OJ_B");
    ExecIgnoreError("DROP TABLE ODBC_TEST_OJ_A");
    Commit();
}

TEST_F(EscapeSequenceTest, SQLNativeSqlTranslatesToExecutableSql) {
    for (const std::string query : {
            "SELECT {fn UCASE('hello')} FROM RDB$DATABASE",
            "SELECT {fn UCASE('hello')} FROM RDB$DATABASE " }) {
      for (SQLINTEGER inputLength : { (SQLINTEGER)SQL_NTS, (SQLINTEGER)query.size() }) {
        SCOPED_TRACE(query);
        SCOPED_TRACE(inputLength);
        std::vector<SQLCHAR> input(query.begin(), query.end());
        // Explicit-length inputs do not have to be NUL terminated.
        input.push_back(inputLength == SQL_NTS ? 0 : '!');
        const auto original = input;
        SQLCHAR output[512] = {};
        SQLINTEGER outputLength = -1;
        ASSERT_EQ(SQLNativeSql(hDbc, input.data(), inputLength, output,
                              sizeof(output), &outputLength), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_DBC, hDbc);
        EXPECT_EQ(input, original) << "SQLNativeSql must preserve its input";
        ASSERT_GT(outputLength, 0);
        ASSERT_LT(outputLength, (SQLINTEGER)sizeof(output));
        EXPECT_EQ(output[outputLength], 0);
        EXPECT_EQ((size_t)outputLength, strlen((char*)output));
        ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_NOSCAN,
                                (SQLPOINTER)SQL_NOSCAN_ON, 0), SQL_SUCCESS);
        ASSERT_NO_FATAL_FAILURE(ExpectText((char*)output, "HELLO"));
      }
    }
}

TEST_F(EscapeSequenceTest, SQLNativeSqlWReturnsCharacterCount) {
    for (const std::string query : {
            "SELECT {fn UCASE('hello')} FROM RDB$DATABASE",
            "SELECT {fn UCASE('hello')} FROM RDB$DATABASE " }) {
      for (SQLINTEGER inputLength : { (SQLINTEGER)SQL_NTS, (SQLINTEGER)query.size() }) {
        SCOPED_TRACE(query);
        SCOPED_TRACE(inputLength);
        auto input = ToSqlWchar(query.c_str());
        if (inputLength != SQL_NTS) input.back() = '!';
        const auto original = input;
        SQLWCHAR output[512] = {};
        SQLINTEGER outputLength = -1;
        ASSERT_EQ(SQLNativeSqlW(hDbc, input.data(), inputLength, output,
                               (SQLINTEGER)(sizeof(output) / sizeof(output[0])),
                               &outputLength), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_DBC, hDbc);
        EXPECT_EQ(input, original);
        ASSERT_GT(outputLength, 0);
        ASSERT_LT(outputLength, (SQLINTEGER)(sizeof(output) / sizeof(output[0])));
        EXPECT_EQ((size_t)outputLength, SqlWcharLen(output))
            << "SQLNativeSqlW lengths count characters, regardless of input parity";
        const auto native = FromSqlWchar(output); // query and result are ASCII
        ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_NOSCAN,
                                (SQLPOINTER)SQL_NOSCAN_ON, 0), SQL_SUCCESS);
        ASSERT_NO_FATAL_FAILURE(ExpectText(native.c_str(), "HELLO"));
      }
    }
}

TEST_F(EscapeSequenceTest, NativeWideCountsUnicodeUnits) {
    SQLWCHAR sql[] = {'S', 'E', 'L', 'E', 'C', 'T', ' ', 39, 0x00e9, 39, 0};
    SQLWCHAR result[11] = {};
    SQLINTEGER length = -1;
    ASSERT_EQ(SQLNativeSqlW(hDbc, sql, SQL_NTS, nullptr, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(length, 10);
    ASSERT_EQ(SQLNativeSqlW(hDbc, sql, 10, result, 11, &length), SQL_SUCCESS);
    EXPECT_EQ(length, 10);
    EXPECT_EQ(std::memcmp(sql, result, sizeof(sql)), 0);
}

TEST_F(EscapeSequenceTest, NativeWideTruncationReportsFullLength) {
    SQLWCHAR query[] = {'S', 'E', 'L', 'E', 'C', 'T', ' ', '1'};
    SQLWCHAR output[] = {'?', '?', '?', '?', '!'};
    SQLINTEGER length = -1;
    ASSERT_EQ(SQLNativeSqlW(hDbc, query, 8, output, 4, &length), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(length, 8);
    ASSERT_EQ(output[3], 0);
    EXPECT_EQ(FromSqlWchar(output), "SEL");
    EXPECT_EQ(output[4], '!');
    EXPECT_NE(GetOdbcError(SQL_HANDLE_DBC, hDbc).find("01004"), std::string::npos);
}

// Each input is an exact-size allocation, so a read past it is visible to AddressSanitizer.
TEST_F(EscapeSequenceTest, NativeSqlStaysInsideUnterminatedInput) {
    for (const std::string query : {"    ", "CREATE", "CALL", "{", "{ ", "{f", "SELECT {", "SELECT A", "(SELECT 1"}) {
        std::vector<SQLCHAR> input(query.begin(), query.end());
        SQLCHAR output[256] = {};
        SQLINTEGER length = -1;
        SQLNativeSql(hDbc, input.data(), (SQLINTEGER)input.size(), output, sizeof(output), &length);
        EXPECT_EQ(std::string(input.begin(), input.end()), query);
    }
}

TEST_F(EscapeSequenceTest, NativeSqlDoesNotModifyParenthesizedInput) {
    SQLCHAR input[] = "(SELECT 1 FROM RDB$DATABASE) UNION (SELECT 2 FROM RDB$DATABASE)";
    const std::string original((char*)input);
    SQLCHAR output[256] = {};
    SQLINTEGER length = -1;
    ASSERT_EQ(SQLNativeSql(hDbc, input, SQL_NTS, output, sizeof(output), &length), SQL_SUCCESS);
    EXPECT_EQ(std::string((char*)input), original);
    EXPECT_EQ(std::string((char*)output).find('('), std::string::npos);
}

// Every TINYINT grows by 18 bytes; 500 of them exceed any fixed 4096-byte margin. The
// driver only returns the rewritten text when something marks the statement as modified,
// here the quoting of a mixed-case identifier.
TEST_F(EscapeSequenceTest, NativeSqlExpandsManyTinyintColumns) {
    std::string connection = GetConnectionString() + ";AUTOQUOTED=Y";
    SQLHDBC dbc = SQL_NULL_HDBC;
    ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &dbc), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(dbc, nullptr, (SQLCHAR*)connection.c_str(), SQL_NTS,
                                               nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)));
    std::string query = "CREATE TABLE Mixed (", expected = "CREATE TABLE \"Mixed\" (";
    for (int i = 0; i < 500; ++i) {
        const std::string name = (i ? ", C" : "C") + std::to_string(i) + " ";
        query += name + "TINYINT";
        expected += name + "CHAR CHARACTER SET OCTETS";
    }
    query += ")";
    expected += ")";
    std::vector<SQLCHAR> input(query.begin(), query.end());
    std::vector<SQLCHAR> output(expected.size() + 1);
    SQLINTEGER length = -1;
    EXPECT_EQ(SQLNativeSql(dbc, input.data(), (SQLINTEGER)input.size(), output.data(),
                           (SQLINTEGER)output.size(), &length), SQL_SUCCESS)
        << GetOdbcError(SQL_HANDLE_DBC, dbc);
    EXPECT_EQ(length, (SQLINTEGER)expected.size());
    EXPECT_EQ(std::string((char*)output.data()), expected);
    SQLDisconnect(dbc);
    SQLFreeHandle(SQL_HANDLE_DBC, dbc);
}

TEST_F(EscapeSequenceTest, NativeSqlRejectsOversizedProcedureName) {
    std::string query = "{call " + std::string(2000, 'P') + "}";
    SQLCHAR output[4096] = {};
    SQLINTEGER length = -1;
    EXPECT_EQ(SQLNativeSql(hDbc, (SQLCHAR*)query.data(), (SQLINTEGER)query.size(),
                           output, sizeof(output), &length), SQL_ERROR);
}

// Malformed or oddly spaced text that once reached outside the parser's buffers.
TEST_F(EscapeSequenceTest, NativeSqlSurvivesMalformedCallAndSchemaText) {
    const std::string spaces(40, ' ');
    for (const std::string& query : {"{call" + spaces + "p}", "{" + spaces + "call p}",
                                     std::string("{call \"}"), std::string("{call '}")}) {
        SQLCHAR output[512] = {};
        SQLINTEGER length = -1;
        SQLNativeSql(hDbc, (SQLCHAR*)query.data(), (SQLINTEGER)query.size(),
                     output, sizeof(output), &length);
    }
    const std::string connection = GetConnectionString() + ";USESCHEMA=1";
    SQLHDBC dbc = SQL_NULL_HDBC;
    ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &dbc), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(dbc, nullptr, (SQLCHAR*)connection.c_str(), SQL_NTS,
                                               nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)));
    for (const std::string query : {".", ".x", "x\".y", "SELECT 1 FROM RDB$DATABASE"}) {
        SQLCHAR output[512] = {};
        SQLINTEGER length = -1;
        std::vector<SQLCHAR> input(query.begin(), query.end());
        SQLNativeSql(dbc, input.data(), (SQLINTEGER)input.size(), output, sizeof(output), &length);
    }
    SQLDisconnect(dbc);
    SQLFreeHandle(SQL_HANDLE_DBC, dbc);
}

// ===== Every function that SQLGetInfo reports can be used in {fn} =====

struct ReportedFunction {
    SQLUINTEGER bit;
    const char* call;
    const char* result;     // NULL: changes, only has to work
};

class ReportedFunctionsTest : public OdbcConnectedTest {
protected:
    void Check(SQLUSMALLINT info, const std::vector<ReportedFunction>& functions) {
        SQLUINTEGER reported = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(SQLGetInfo(hDbc, info, &reported, sizeof(reported), NULL)));
        SQLUINTEGER known = 0;
        for (const ReportedFunction& f : functions) {
            SCOPED_TRACE(f.call);
            known |= f.bit;
            EXPECT_TRUE(reported & f.bit) << "not reported";
            ReallocStmt();
            const std::string sql = std::string("SELECT ") + f.call + " FROM RDB$DATABASE";
            SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
            if (SQL_SUCCEEDED(ret)) ret = SQLFetch(hStmt);
            char text[128] = {};
            SQLLEN length = 0;
            if (SQL_SUCCEEDED(ret)) ret = SQLGetData(hStmt, 1, SQL_C_CHAR, text, sizeof(text), &length);
            ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            EXPECT_NE(length, SQL_NULL_DATA);
            if (f.result) {
                std::string value = text;
                value.erase(value.find_last_not_of(' ') + 1);
                EXPECT_EQ(value.substr(0, strlen(f.result)), f.result);
            }
        }
        EXPECT_EQ(reported & ~known, 0u) << "a function that has no test here";
    }
};

TEST_F(ReportedFunctionsTest, Numeric) {
    Check(SQL_NUMERIC_FUNCTIONS, {
        {SQL_FN_NUM_ABS, "{fn ABS(-3)}", "3"},
        {SQL_FN_NUM_ACOS, "{fn ACOS(0)}", "1.5707963"},
        {SQL_FN_NUM_ASIN, "{fn ASIN(1)}", "1.5707963"},
        {SQL_FN_NUM_ATAN, "{fn ATAN(1)}", "0.7853981"},
        {SQL_FN_NUM_ATAN2, "{fn ATAN2(1, 1)}", "0.7853981"},
        {SQL_FN_NUM_CEILING, "{fn CEILING(2.1)}", "3"},
        {SQL_FN_NUM_COS, "{fn COS(0)}", "1"},
        {SQL_FN_NUM_COT, "{fn COT(1)}", "0.6420926"},
        {SQL_FN_NUM_FLOOR, "{fn FLOOR(2.9)}", "2"},
        {SQL_FN_NUM_LOG, "{fn LOG(10)}", "2.3025850"},
        {SQL_FN_NUM_LOG10, "{fn LOG10(1000)}", "3"},
        {SQL_FN_NUM_MOD, "{fn MOD(7, 4)}", "3"},
        {SQL_FN_NUM_PI, "{fn PI()}", "3.1415926"},
        {SQL_FN_NUM_RAND, "{fn RAND()}", NULL},
        {SQL_FN_NUM_SIGN, "{fn SIGN(-9)}", "-1"},
        {SQL_FN_NUM_SIN, "{fn SIN(0)}", "0"},
        {SQL_FN_NUM_SQRT, "{fn SQRT(16)}", "4"},
        {SQL_FN_NUM_TAN, "{fn TAN(0)}", "0"},
    });
}

TEST_F(ReportedFunctionsTest, String) {
    Check(SQL_STRING_FUNCTIONS, {
        {SQL_FN_STR_ASCII, "{fn ASCII('A')}", "65"},
        {SQL_FN_STR_CHAR, "{fn CHAR(66)}", "B"},
        {SQL_FN_STR_CONCAT, "{fn CONCAT('ab', 'cd')}", "abcd"},
        {SQL_FN_STR_LCASE, "{fn LCASE('AbC')}", "abc"},
        {SQL_FN_STR_LENGTH, "{fn LENGTH('abcd')}", "4"},
        {SQL_FN_STR_LTRIM, "{fn LTRIM('  x')}", "x"},
        {SQL_FN_STR_RTRIM, "{fn RTRIM('y  ')} || '!'", "y!"},
        {SQL_FN_STR_SUBSTRING, "{fn SUBSTRING('abcdef', 2, 3)}", "bcd"},
        {SQL_FN_STR_UCASE, "{fn UCASE('AbC')}", "ABC"},
    });
}

TEST_F(ReportedFunctionsTest, DateAndTime) {
    Check(SQL_TIMEDATE_FUNCTIONS, {
        {SQL_FN_TD_NOW, "{fn NOW()}", NULL},
        {SQL_FN_TD_CURDATE, "{fn CURDATE()}", NULL},
        {SQL_FN_TD_CURTIME, "{fn CURTIME()}", NULL},
        {SQL_FN_TD_CURRENT_DATE, "{fn CURRENT_DATE()}", NULL},
        {SQL_FN_TD_CURRENT_TIME, "{fn CURRENT_TIME()}", NULL},
        {SQL_FN_TD_CURRENT_TIMESTAMP, "{fn CURRENT_TIMESTAMP()}", NULL},
        {SQL_FN_TD_DAYOFMONTH, "{fn DAYOFMONTH({d '2024-02-29'})}", "29"},
        {SQL_FN_TD_DAYOFWEEK, "{fn DAYOFWEEK({d '2024-02-29'})}", "5"},     // Sunday is 1
        {SQL_FN_TD_DAYOFYEAR, "{fn DAYOFYEAR({d '2024-02-29'})}", "60"},
        {SQL_FN_TD_MONTH, "{fn MONTH({d '2024-02-29'})}", "2"},
        {SQL_FN_TD_YEAR, "{fn YEAR({d '2024-02-29'})}", "2024"},
        {SQL_FN_TD_HOUR, "{fn HOUR({t '13:14:15'})}", "13"},
        {SQL_FN_TD_MINUTE, "{fn MINUTE({t '13:14:15'})}", "14"},
        {SQL_FN_TD_SECOND, "{fn SECOND({t '13:14:15'})}", "15"},
        {SQL_FN_TD_EXTRACT, "{fn EXTRACT(YEAR FROM {d '2024-02-29'})}", "2024"},
    });
}

TEST_F(ReportedFunctionsTest, System) {
    Check(SQL_SYSTEM_FUNCTIONS, {
        {SQL_FN_SYS_USERNAME, "{fn USER()}", NULL},
        {SQL_FN_SYS_DBNAME, "{fn DATABASE()}", NULL},
    });
}

TEST_F(ReportedFunctionsTest, Conversion) {
    Check(SQL_CONVERT_FUNCTIONS, {
        {SQL_FN_CVT_CAST, "CAST('12' AS INTEGER)", "12"},
        {SQL_FN_CVT_CONVERT, "{fn CONVERT('12', SQL_INTEGER)}", "12"},
    });
}

// ===== {d}, {t} and {ts} are values of their type, not text (#390) =====

class LiteralEscapeTest : public OdbcConnectedTest {
protected:
    // The first column of the first row as text, or the error
    std::string Value(const std::string& expression, const char* from = "RDB$DATABASE") {
        ReallocStmt();
        const std::string sql = "SELECT " + expression + " FROM " + from;
        if (!SQL_SUCCEEDED(SQLExecDirect(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS)))
            return GetOdbcError(SQL_HANDLE_STMT, hStmt);
        if (!SQL_SUCCEEDED(SQLFetch(hStmt))) return "(no row)";
        char text[100] = {};
        SQLGetData(hStmt, 1, SQL_C_CHAR, text, sizeof(text), NULL);
        return text;
    }

    std::string Native(const char* sql) {
        SQLCHAR text[300] = {};
        EXPECT_TRUE(SQL_SUCCEEDED(SQLNativeSql(hDbc, (SQLCHAR*)sql, SQL_NTS, text, sizeof(text), NULL)));
        return (char*)text;
    }
};

TEST_F(LiteralEscapeTest, FunctionsOfDateAndTime) {
    EXPECT_EQ(Value("{fn YEAR({d '2026-06-15'})}"), "2026");
    EXPECT_EQ(Value("{fn MONTH({d '2026-06-15'})}"), "6");
    EXPECT_EQ(Value("{fn DAYOFMONTH({d '2026-06-15'})}"), "15");
    EXPECT_EQ(Value("{fn DAYOFWEEK({d '2026-06-15'})}"), "2");
    EXPECT_EQ(Value("{fn DAYOFYEAR({d '2026-02-01'})}"), "32");
    EXPECT_EQ(Value("{fn HOUR({t '13:14:15'})}"), "13");
    EXPECT_EQ(Value("{fn MINUTE({t '13:14:15'})}"), "14");
    EXPECT_EQ(Value("CAST({fn SECOND({t '13:14:15'})} AS INTEGER)"), "15");
    EXPECT_EQ(Value("{fn YEAR({ts '2026-06-15 13:14:15'})}"), "2026");
    EXPECT_EQ(Value("{fn HOUR({ts '2026-06-15 13:14:15.123'})}"), "13");
}

TEST_F(LiteralEscapeTest, TypeOfTheColumn) {
    const struct { const char* literal; SQLSMALLINT type; } cases[] = {
        {"{d '2026-06-15'}", SQL_TYPE_DATE}, {"{t '13:14:15'}", SQL_TYPE_TIME},
        {"{ts '2026-06-15 13:14:15'}", SQL_TYPE_TIMESTAMP}};
    for (const auto& c : cases) {
        SCOPED_TRACE(c.literal);
        Value(c.literal);
        SQLSMALLINT type = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(SQLDescribeCol(hStmt, 1, NULL, 0, NULL, &type, NULL, NULL, NULL)));
        EXPECT_EQ(type, c.type);
    }
    EXPECT_EQ(Value("{d '2026-06-15'} + 1"), "2026-06-16");
}

TEST_F(LiteralEscapeTest, SpellingAndPosition) {
    EXPECT_EQ(Native("SELECT{d'2026-06-15'}FROM T"), "SELECT DATE '2026-06-15'FROM T");
    EXPECT_EQ(Native("SELECT { D  '2026-06-15' } , {t '10:00:00'} FROM T"),
              "SELECT  DATE '2026-06-15'  ,  TIME '10:00:00' FROM T");
    EXPECT_EQ(Native("SELECT {TS '2026-06-15 10:00:00.5'} FROM T"), "SELECT  TIMESTAMP '2026-06-15 10:00:00.5' FROM T");
    // In a string it is text
    EXPECT_EQ(Value("'{d ''2026-06-15''}'"), "{d '2026-06-15'}");
}

// What is no literal of ODBC reaches the server as before, without the brackets.
TEST_F(LiteralEscapeTest, OtherContents) {
    EXPECT_EQ(Native("SELECT {d 'TODAY'} FROM T"), "SELECT  'TODAY' FROM T");
    EXPECT_EQ(Native("SELECT {d ''} FROM T"), "SELECT  '' FROM T");
    EXPECT_EQ(Native("SELECT {t ?} FROM T"), "SELECT  ? FROM T");
}

TEST_F(LiteralEscapeTest, ComparedAndStored) {
    TempTable table(this, "ODBC_TEST_LIT", "ID INTEGER, D DATE, T TIME, TS TIMESTAMP, V VARCHAR(30)");
    ExecDirect("INSERT INTO ODBC_TEST_LIT VALUES (1, {d '2026-06-15'}, {t '13:14:15'}, {ts '2026-06-15 13:14:15'}, {d '2026-06-15'})");
    ReallocStmt();
    ExecDirect("INSERT INTO ODBC_TEST_LIT VALUES (2, {ts '2026-06-15 00:00:00'}, NULL, {d '2026-06-15'}, NULL)");
    Commit();
    const char* T = "ODBC_TEST_LIT";
    EXPECT_EQ(Value("COUNT(*)", (std::string(T) + " WHERE D = {d '2026-06-15'}").c_str()), "2");
    EXPECT_EQ(Value("COUNT(*)", (std::string(T) + " WHERE D = {ts '2026-06-15 00:00:00'}").c_str()), "2");
    EXPECT_EQ(Value("COUNT(*)", (std::string(T) + " WHERE TS = {d '2026-06-15'}").c_str()), "1");
    EXPECT_EQ(Value("COUNT(*)", (std::string(T) + " WHERE TS BETWEEN {d '2026-06-15'} AND {ts '2026-06-15 23:59:59'}").c_str()), "2");
    EXPECT_EQ(Value("COUNT(*)", (std::string(T) + " WHERE T = {t '13:14:15'}").c_str()), "1");
    EXPECT_EQ(Value("COUNT(*)", (std::string(T) + " WHERE V = {d '2026-06-15'}").c_str()), "1");
    EXPECT_EQ(Value("V", (std::string(T) + " WHERE ID = 1").c_str()), "2026-06-15");
}

// ===== {call} of procedures without compiled code (BLR) in the database =====

class CallWithoutBlrTest : public LiteralEscapeTest {};

TEST_F(CallWithoutBlrTest, ExternalProcedure) {
    // From the examples that come with Firebird
    const char* drop = "DROP PROCEDURE ODBC_TEST_EXTERNAL";
    ExecIgnoreError(drop);
    Commit();
    ReallocStmt();
    if (!SQL_SUCCEEDED(SQLExecDirect(hStmt, (SQLCHAR*)"CREATE PROCEDURE ODBC_TEST_EXTERNAL (A INTEGER NOT NULL, B INTEGER NOT NULL) "
            "RETURNS (N INTEGER NOT NULL) EXTERNAL NAME 'udrcpp_example!gen_rows' ENGINE UDR", SQL_NTS)))
        GTEST_SKIP() << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    Commit();
    ReallocStmt();
    EXPECT_EQ(Native("{call ODBC_TEST_EXTERNAL(3, 5)}").find("select * from "), 0u);
    ExecDirect("{call ODBC_TEST_EXTERNAL(3, 5)}");
    for (SQLINTEGER expected = 3; expected <= 5; ++expected) {
        SQLINTEGER value = -1;
        ASSERT_TRUE(SQL_SUCCEEDED(SQLFetch(hStmt))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLGetData(hStmt, 1, SQL_C_SLONG, &value, 0, NULL);
        EXPECT_EQ(value, expected);
    }
    EXPECT_EQ(SQLFetch(hStmt), SQL_NO_DATA);
    ReallocStmt();
    ExecIgnoreError(drop);
    Commit();
}

// Procedures of the system packages, which Firebird 4 and later have
TEST_F(CallWithoutBlrTest, SystemProcedures) {
    std::vector<std::string> names;
    ExecDirect("SELECT TRIM(RDB$PROCEDURE_NAME) FROM RDB$PROCEDURES WHERE RDB$PROCEDURE_BLR IS NULL AND RDB$SYSTEM_FLAG = 1");
    SQLCHAR name[256];
    while (SQL_SUCCEEDED(SQLFetch(hStmt))) {
        SQLGetData(hStmt, 1, SQL_C_CHAR, name, sizeof(name), NULL);
        names.push_back((const char*)name);
    }
    if (names.empty()) GTEST_SKIP() << "This version of Firebird has none";
    for (const auto& procedure : names) {
        const std::string result = Native(("{call " + procedure + "}").c_str());
        EXPECT_NE(result.find(procedure), std::string::npos) << result;
    }
}

struct EscapeFunctionCase {
    const char* name;
    SQLUSMALLINT infoType;
    SQLUINTEGER bit;
    const char* expression;
    const char* expectedExpression;
};

// CTest uses the printed value in its discovered names. Keep those names stable
// and useful instead of exposing addresses from GTest's raw struct formatter.
void PrintTo(const EscapeFunctionCase& sample, std::ostream* out) {
    *out << sample.name;
}

class EscapeFunctionTest : public OdbcConnectedTest,
                           public ::testing::WithParamInterface<EscapeFunctionCase> {
protected:
    void CheckAdvertisedFunction(bool prepare) {
        const auto& sample = GetParam();
        SCOPED_TRACE(sample.expression);
        SQLUINTEGER capabilities = 0;
        ASSERT_EQ(SQLGetInfo(hDbc, sample.infoType, &capabilities,
                            sizeof(capabilities), nullptr), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_DBC, hDbc);
        if ((capabilities & sample.bit) != sample.bit) {
            GTEST_SKIP() << "Optional function not advertised by SQLGetInfo: " << sample.name;
        }
        const std::string suffix = " FROM RDB$DATABASE";
        std::string expected, actual;
        ASSERT_NO_FATAL_FAILURE(ReadScalar("SELECT " + std::string(sample.expectedExpression) + suffix,
                                          false, expected));
        ASSERT_NO_FATAL_FAILURE(ReadScalar("SELECT " + std::string(sample.expression) + suffix,
                                          prepare, actual));
        EXPECT_EQ(actual, expected);
    }

    void ReadScalar(const std::string& query, bool prepare, std::string& result) {
        if (prepare) {
            ASSERT_EQ(SQLPrepare(hStmt, (SQLCHAR*)query.c_str(), SQL_NTS), SQL_SUCCESS)
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            ASSERT_EQ(SQLExecute(hStmt), SQL_SUCCESS)
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        } else {
            ASSERT_EQ(SQLExecDirect(hStmt, (SQLCHAR*)query.c_str(), SQL_NTS), SQL_SUCCESS)
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLCHAR value[1024] = {};
        SQLLEN length = SQL_NULL_DATA;
        ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, value, sizeof(value), &length), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        ASSERT_GE(length, 0);
        ASSERT_LT(length, (SQLLEN)sizeof(value));
        EXPECT_EQ((size_t)length, strlen((char*)value));
        result.assign((char*)value, (size_t)length);
        EXPECT_EQ(SQLFetch(hStmt), SQL_NO_DATA);
        ASSERT_EQ(SQLCloseCursor(hStmt), SQL_SUCCESS);
    }
};

TEST_P(EscapeFunctionTest, ExecDirectMatchesOdbcContract) {
    CheckAdvertisedFunction(false);
}

TEST_P(EscapeFunctionTest, PrepareExecuteMatchesOdbcContract) {
    CheckAdvertisedFunction(true);
}

static const EscapeFunctionCase escapeFunctions[] = {
    {"Abs", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_ABS, "{fn ABS(-7)}", "ABS(-7)"},
    {"Acos", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_ACOS, "{fn ACOS(1)}", "ACOS(1)"},
    {"Asin", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_ASIN, "{fn ASIN(0)}", "ASIN(0)"},
    {"Atan", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_ATAN, "{fn ATAN(0)}", "ATAN(0)"},
    {"Atan2", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_ATAN2, "{fn ATAN2(0, 1)}", "ATAN2(0, 1)"},
    {"Ceiling", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_CEILING, "{fn CEILING(1.2)}", "CEILING(1.2)"},
    {"Cos", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_COS, "{fn COS(0)}", "COS(0)"},
    {"Cot", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_COT, "{fn COT(1)}", "COT(1)"},
    {"Floor", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_FLOOR, "{fn FLOOR(1.8)}", "FLOOR(1.8)"},
    {"Log", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_LOG, "{fn LOG(2)}", "LN(2)"},
    {"Log10", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_LOG10, "{fn LOG10(100)}", "LOG10(100)"},
    {"Mod", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_MOD, "{fn MOD(7, 3)}", "MOD(7, 3)"},
    {"Sign", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_SIGN, "{fn SIGN(-7)}", "SIGN(-7)"},
    {"Sin", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_SIN, "{fn SIN(0)}", "SIN(0)"},
    {"Sqrt", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_SQRT, "{fn SQRT(9)}", "SQRT(9)"},
    {"Tan", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_TAN, "{fn TAN(0)}", "TAN(0)"},
    {"Pi", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_PI, "{fn PI()}", "PI()"},
    {"Rand", SQL_NUMERIC_FUNCTIONS, SQL_FN_NUM_RAND, "CASE WHEN {fn RAND()} >= 0 AND {fn RAND()} < 1 THEN 1 ELSE 0 END", "1"},
    {"Concat", SQL_STRING_FUNCTIONS, SQL_FN_STR_CONCAT, "{fn CONCAT('ab', 'cd')}", "'abcd'"},
    {"Ltrim", SQL_STRING_FUNCTIONS, SQL_FN_STR_LTRIM, "{fn LTRIM('  ab')}", "'ab'"},
    {"Length", SQL_STRING_FUNCTIONS, SQL_FN_STR_LENGTH, "{fn LENGTH('abcd')}", "4"},
    {"LengthTrailingBlanks", SQL_STRING_FUNCTIONS, SQL_FN_STR_LENGTH, "{fn LENGTH('ab  ')}", "2"},
    {"LengthNested", SQL_STRING_FUNCTIONS, SQL_FN_STR_LENGTH, "{fn LENGTH({fn CONCAT('x,y', '  ')})}", "3"},
    {"DayOfYearProduct", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFYEAR, "2 * {fn DAYOFYEAR(DATE '2024-02-29')}", "120"},
    {"LengthEmpty", SQL_STRING_FUNCTIONS, SQL_FN_STR_LENGTH, "{fn LENGTH('')}", "0"},
    {"LengthNull", SQL_STRING_FUNCTIONS, SQL_FN_STR_LENGTH, "CASE WHEN {fn LENGTH(CAST(NULL AS VARCHAR(4)))} IS NULL THEN 1 ELSE 0 END", "1"},
    {"Lcase", SQL_STRING_FUNCTIONS, SQL_FN_STR_LCASE, "{fn LCASE('AbC')}", "'abc'"},
    {"Rtrim", SQL_STRING_FUNCTIONS, SQL_FN_STR_RTRIM, "{fn RTRIM('ab  ')}", "'ab'"},
    {"Substring", SQL_STRING_FUNCTIONS, SQL_FN_STR_SUBSTRING, "{fn SUBSTRING('abcd', 2, 2)}", "'bc'"},
    {"Ucase", SQL_STRING_FUNCTIONS, SQL_FN_STR_UCASE, "{fn UCASE('AbC')}", "'ABC'"},
    {"NestedStringFunctions", SQL_STRING_FUNCTIONS, SQL_FN_STR_UCASE | SQL_FN_STR_CONCAT, "{fn UCASE({fn CONCAT('ab', 'cd')})}", "'ABCD'"},
    {"Ascii", SQL_STRING_FUNCTIONS, SQL_FN_STR_ASCII, "{fn ASCII('A')}", "65"},
    {"Char", SQL_STRING_FUNCTIONS, SQL_FN_STR_CHAR, "{fn CHAR(65)}", "'A'"},
    {"DayOfMonth", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFMONTH, "{fn DAYOFMONTH(CAST('2024-02-29' AS DATE))}", "29"},
    {"DayOfWeek", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFWEEK, "{fn DAYOFWEEK(CAST('2024-03-03' AS DATE))}", "1"},
    {"DayOfYear", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFYEAR, "{fn DAYOFYEAR(CAST('2024-02-29' AS DATE))}", "60"},
    {"DayOfYearFirst", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFYEAR, "{fn DAYOFYEAR(CAST('2024-01-01' AS DATE))}", "1"},
    {"DayOfYearLeapLast", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFYEAR, "{fn DAYOFYEAR(CAST('2024-12-31' AS DATE))}", "366"},
    {"DayOfYearCommonLast", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_DAYOFYEAR, "{fn DAYOFYEAR(CAST('2023-12-31' AS DATE))}", "365"},
    {"Month", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_MONTH, "{fn MONTH(CAST('2024-02-29' AS DATE))}", "2"},
    {"Year", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_YEAR, "{fn YEAR(CAST('2024-02-29' AS DATE))}", "2024"},
    {"Hour", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_HOUR, "{fn HOUR(CAST('12:34:56' AS TIME))}", "12"},
    {"Minute", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_MINUTE, "{fn MINUTE(CAST('12:34:56' AS TIME))}", "34"},
    {"Second", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_SECOND, "{fn SECOND(CAST('12:34:56' AS TIME))}", "EXTRACT(SECOND FROM TIME '12:34:56')"},
    {"Curdate", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_CURDATE, "CASE WHEN {fn CURDATE()} = CURRENT_DATE THEN 1 ELSE 0 END", "1"},
    {"CurrentDate", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_CURRENT_DATE, "CASE WHEN {fn CURRENT_DATE()} = CURRENT_DATE THEN 1 ELSE 0 END", "1"},
    {"Curtime", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_CURTIME, "CASE WHEN ABS(DATEDIFF(SECOND FROM {fn CURTIME()} TO CURRENT_TIME)) <= 2 THEN 1 ELSE 0 END", "1"},
    {"CurrentTime", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_CURRENT_TIME, "CASE WHEN ABS(DATEDIFF(SECOND FROM {fn CURRENT_TIME()} TO CURRENT_TIME)) <= 2 THEN 1 ELSE 0 END", "1"},
    {"Now", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_NOW, "CASE WHEN ABS(DATEDIFF(SECOND FROM {fn NOW()} TO CURRENT_TIMESTAMP)) <= 2 THEN 1 ELSE 0 END", "1"},
    {"CurrentTimestamp", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_CURRENT_TIMESTAMP, "CASE WHEN ABS(DATEDIFF(SECOND FROM {fn CURRENT_TIMESTAMP()} TO CURRENT_TIMESTAMP)) <= 2 THEN 1 ELSE 0 END", "1"},
    {"Extract", SQL_TIMEDATE_FUNCTIONS, SQL_FN_TD_EXTRACT, "{fn EXTRACT(YEAR FROM CAST('2024-02-29' AS DATE))}", "2024"},
    {"User", SQL_SYSTEM_FUNCTIONS, SQL_FN_SYS_USERNAME, "{fn USER()}", "CURRENT_USER"},
    {"Database", SQL_SYSTEM_FUNCTIONS, SQL_FN_SYS_DBNAME, "{fn DATABASE()}", "RDB$GET_CONTEXT('SYSTEM', 'DB_NAME')"},
    {"Cast", SQL_CONVERT_FUNCTIONS, SQL_FN_CVT_CAST, "CAST('42' AS INTEGER)", "42"},
    {"Convert", SQL_CONVERT_FUNCTIONS, SQL_FN_CVT_CONVERT, "{fn CONVERT('42', SQL_INTEGER)}", "42"},
};

INSTANTIATE_TEST_SUITE_P(OdbcContract, EscapeFunctionTest,
    ::testing::ValuesIn(escapeFunctions),
    [](const ::testing::TestParamInfo<EscapeFunctionCase>& info) { return info.param.name; });
