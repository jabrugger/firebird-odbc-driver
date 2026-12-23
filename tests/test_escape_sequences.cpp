// ODBC escape syntax and advertised scalar functions.
// Contract: SQLNativeSql returns executable native SQL; SQLGetInfo advertises
// optional functions, rather than requiring every category to return zero.
// https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlnativesql-function
// https://learn.microsoft.com/en-us/sql/odbc/reference/develop-app/escape-sequences-in-odbc

#include "test_helpers.h"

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

// Translation is checked by executing the returned text with escape scanning
// disabled. Executing it with scanning enabled could hide an untranslated escape.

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

// A representative query for each advertised function below is executed through
// both statement entry paths. Unadvertised optional functions are skipped with
// their capability bit named, not assumed to exist or asserted to be absent.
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
