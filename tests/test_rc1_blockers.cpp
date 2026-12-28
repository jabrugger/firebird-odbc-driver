// Regressions for the v4.0.0-rc1 blockers: issues #5, #7, #12, #39 and #40.
#include "test_helpers.h"
#include <cstring>
#include <string>
#include <vector>

class Rc1BlockersTest : public OdbcConnectedTest {
protected:
    // Fetches column 1 as SQL_C_WCHAR into a buffer of `units` code units
    // followed by canaries, and checks that nothing past the buffer changed.
    SQLRETURN GetWide(const char* sql, size_t units, std::string& text, SQLLEN& length) {
        const SQLWCHAR canary = 0x7A7A;
        std::vector<SQLWCHAR> buffer(units + 128, canary);
        SQLFreeStmt(hStmt, SQL_CLOSE);
        ExecDirect(sql);
        EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
        SQLRETURN ret = SQLGetData(hStmt, 1, SQL_C_WCHAR, buffer.data(),
                                   (SQLLEN)(units * sizeof(SQLWCHAR)), &length);
        for (size_t i = units; i < buffer.size(); ++i)
            EXPECT_EQ(buffer[i], canary) << sql << ": wrote past the buffer at unit " << i;
        buffer[units] = 0;
        text = SQL_SUCCEEDED(ret) ? FromSqlWchar(buffer.data()) : std::string();
        return ret;
    }

    void ExpectWide(const char* sql, const char* expected) {
        std::string text;
        SQLLEN length = -1;
        const size_t count = strlen(expected);
        EXPECT_EQ(GetWide(sql, count + 1, text, length), SQL_SUCCESS) << sql;
        EXPECT_EQ(text, expected) << sql;
        EXPECT_EQ(length, (SQLLEN)(count * sizeof(SQLWCHAR))) << sql;
    }
};

// ===== #5: floating point to text =====

TEST_F(Rc1BlockersTest, DoubleToWideTextReportsTruncation) {
    const char* sql = "SELECT CAST(1234.5 AS DOUBLE PRECISION) FROM RDB$DATABASE";
    ExpectWide(sql, "1234.5");

    std::string text;
    SQLLEN length = -1;
    EXPECT_EQ(GetWide(sql, 6, text, length), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "01004");
    EXPECT_EQ(text, "1234.");
    EXPECT_EQ(length, (SQLLEN)(6 * sizeof(SQLWCHAR)));

    EXPECT_EQ(GetWide(sql, 3, text, length), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "22003");
}

TEST_F(Rc1BlockersTest, FloatToNarrowTextReportsTruncation) {
    ExecDirect("SELECT CAST(1234.5 AS FLOAT) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLCHAR text[6] = {};
    SQLLEN length = -1;
    EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, text, sizeof(text), &length), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "01004");
    EXPECT_STREQ((char*)text, "1234.");
    EXPECT_EQ(length, 6);
}

// ===== #7: wide text results =====

TEST_F(Rc1BlockersTest, DateTimeToWideText) {
    ExpectWide("SELECT CAST('2024-03-05' AS DATE) FROM RDB$DATABASE", "2024-03-05");
    ExpectWide("SELECT CAST('13:04:05' AS TIME) FROM RDB$DATABASE", "13:04:05");
    ExpectWide("SELECT CAST('2024-03-05 13:04:05' AS TIMESTAMP) FROM RDB$DATABASE",
               "2024-03-05 13:04:05");
}

TEST_F(Rc1BlockersTest, CharacterDataToWideText) {
    ExpectWide("SELECT CAST('abc' AS CHAR(3)) FROM RDB$DATABASE", "abc");
    ExpectWide("SELECT CAST('hello' AS VARCHAR(20)) FROM RDB$DATABASE", "hello");
    ExpectWide("SELECT CAST('blob text' AS BLOB SUB_TYPE TEXT) FROM RDB$DATABASE", "blob text");
    std::string text;
    SQLLEN length = 0;
    EXPECT_EQ(GetWide("SELECT CAST(NULL AS VARCHAR(4)) FROM RDB$DATABASE", 4, text, length), SQL_SUCCESS);
    EXPECT_EQ(length, SQL_NULL_DATA);
}

TEST_F(Rc1BlockersTest, WideParameterRoundTrip) {
    auto in = ToSqlWchar("wide input");
    SQLLEN ind = SQL_NTS;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WVARCHAR, 20, 0,
                               in.data(), 0, &ind), SQL_SUCCESS);
    ExecDirect("SELECT CAST(? AS VARCHAR(20)) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLCHAR text[32] = {};
    ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, text, sizeof(text), &ind), SQL_SUCCESS);
    EXPECT_STREQ((char*)text, "wide input");
}

// ===== #39: text to number =====

TEST_F(Rc1BlockersTest, InvalidTextIsNotConvertedToNumber) {
    // Blank text is zero, as in the driver of 3.x: see NumberFromTextTest
    const char* invalid[] = { "12abc", "abc", "1.2.3", "1-2", "1,5", "--1", "1e", "." };
    for (const char* value : invalid) {
        SQLFreeStmt(hStmt, SQL_CLOSE);
        std::string sql = std::string("SELECT CAST('") + value + "' AS VARCHAR(10)) FROM RDB$DATABASE";
        ExecDirect(sql.c_str());
        ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
        SQLINTEGER number = 77;
        SQLLEN length = 0;
        EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_SLONG, &number, 0, &length), SQL_ERROR) << "'" << value << "'";
        EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "22018") << "'" << value << "'";
        EXPECT_EQ(number, 77) << "'" << value << "'";
    }
}

TEST_F(Rc1BlockersTest, ValidTextStillConverts) {
    ExecDirect("SELECT CAST('  -42 ' AS VARCHAR(12)), CAST('1e3' AS VARCHAR(12)),"
               " CAST('+12.50' AS CHAR(8)), CAST('9223372036854775807' AS VARCHAR(20))"
               " FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLINTEGER number = 0;
    double real = 0;
    SQLBIGINT big = 0;
    SQLLEN length = 0;
    ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_SLONG, &number, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(number, -42);
    ASSERT_EQ(SQLGetData(hStmt, 2, SQL_C_SLONG, &number, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(number, 1000);
    ASSERT_EQ(SQLGetData(hStmt, 3, SQL_C_DOUBLE, &real, 0, &length), SQL_SUCCESS);
    EXPECT_DOUBLE_EQ(real, 12.5);
    ASSERT_EQ(SQLGetData(hStmt, 4, SQL_C_SBIGINT, &big, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(big, 9223372036854775807LL);
}

TEST_F(Rc1BlockersTest, OutOfRangeTextIsRejected) {
    ExecDirect("SELECT CAST('99999999999' AS VARCHAR(20)) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLINTEGER number = 77;
    SQLLEN length = 0;
    EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_SLONG, &number, 0, &length), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "22003");
    EXPECT_EQ(number, 77);
}

TEST_F(Rc1BlockersTest, TextToNumberRangeDependsOnTargetType) {
    ExecDirect("SELECT CAST('40000' AS VARCHAR(30)), CAST('-1' AS VARCHAR(30)),"
               " CAST('18446744073709551616' AS VARCHAR(30)),"
               " CAST('18446744073709551615' AS VARCHAR(30)) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLSMALLINT narrow = 77;
    SQLUSMALLINT positive = 0;
    SQLUINTEGER none = 77;
    SQLUBIGINT big = 77;
    SQLLEN length = 0;
    EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_SSHORT, &narrow, 0, &length), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "22003");
    EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_USHORT, &positive, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(positive, 40000);
    EXPECT_EQ(SQLGetData(hStmt, 2, SQL_C_ULONG, &none, 0, &length), SQL_ERROR);
    EXPECT_EQ(SQLGetData(hStmt, 3, SQL_C_UBIGINT, &big, 0, &length), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "22003");
    EXPECT_EQ(SQLGetData(hStmt, 4, SQL_C_UBIGINT, &big, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(big, 18446744073709551615ULL);
}

TEST_F(Rc1BlockersTest, SupplementaryCharacterInCharColumn) {
    // U+1F600 as UTF-8 octets, returned as a UTF-16 surrogate pair.
    if (ConnectionValue("CHARSET") != "UTF8")
        GTEST_SKIP() << "the character set of the connection has no such character";
    ExecDirect("SELECT CAST(_UTF8 X'F09F9880' AS CHAR(1) CHARACTER SET UTF8) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    SQLWCHAR text[8] = {};
    SQLLEN length = 0;
    ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_WCHAR, text, sizeof(text), &length), SQL_SUCCESS);
    EXPECT_EQ(length, (SQLLEN)(2 * sizeof(SQLWCHAR)));
    EXPECT_EQ(text[0], (SQLWCHAR)0xD83D);
    EXPECT_EQ(text[1], (SQLWCHAR)0xDE00);
    EXPECT_EQ(text[2], 0);
}

TEST_F(Rc1BlockersTest, InvalidTextParameterIsRejected) {
    SQLCHAR text[] = "12abc";
    SQLLEN ind = SQL_NTS;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_INTEGER, 0, 0,
                               text, 0, &ind), SQL_SUCCESS);
    SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)"SELECT CAST(? AS INTEGER) FROM RDB$DATABASE", SQL_NTS);
    // The text reaches the server, which rejects it with its own SQLSTATE.
    EXPECT_EQ(ret, SQL_ERROR);
}

TEST_F(Rc1BlockersTest, TextParameterHonoursExplicitLength) {
    SQLCHAR text[] = "123456";
    SQLLEN ind = 3;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_INTEGER, 0, 0,
                               text, sizeof(text), &ind), SQL_SUCCESS);
    ExecDirect("SELECT CAST(? AS INTEGER) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLINTEGER number = 0;
    ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_SLONG, &number, 0, &ind), SQL_SUCCESS);
    EXPECT_EQ(number, 123);
}

TEST_F(Rc1BlockersTest, WideTextParameterConvertsToNumber) {
    auto text = ToSqlWchar("12345");
    SQLLEN ind = SQL_NTS;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_INTEGER, 0, 0,
                               text.data(), 0, &ind), SQL_SUCCESS);
    ExecDirect("SELECT CAST(? AS INTEGER) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLINTEGER number = 0;
    ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_SLONG, &number, 0, &ind), SQL_SUCCESS);
    EXPECT_EQ(number, 12345);
}

TEST_F(Rc1BlockersTest, FreeingAnAssignedDescriptorRevertsToImplicit) {
    SQLHDESC implicit = SQL_NULL_HDESC, current = SQL_NULL_HDESC, ard = SQL_NULL_HDESC;
    ASSERT_EQ(SQLGetStmtAttr(hStmt, SQL_ATTR_APP_ROW_DESC, &implicit, 0, NULL), SQL_SUCCESS);
    ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_DESC, hDbc, &ard), SQL_SUCCESS);
    ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_APP_ROW_DESC, ard, 0), SQL_SUCCESS);
    SQLINTEGER bound = 77;
    ASSERT_EQ(SQLBindCol(hStmt, 1, SQL_C_SLONG, &bound, 0, NULL), SQL_SUCCESS);
    ASSERT_EQ(SQLFreeHandle(SQL_HANDLE_DESC, ard), SQL_SUCCESS);
    ASSERT_EQ(SQLGetStmtAttr(hStmt, SQL_ATTR_APP_ROW_DESC, &current, 0, NULL), SQL_SUCCESS);
    EXPECT_EQ(current, implicit);
    ExecDirect("SELECT 1 FROM RDB$DATABASE");
    EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    EXPECT_EQ(bound, 77);
}

// ===== #12: application descriptors outlive the statement =====

TEST_F(Rc1BlockersTest, ExplicitDescriptorsSurviveStatementFree) {
    SQLHDESC ard = SQL_NULL_HDESC, apd = SQL_NULL_HDESC;
    ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_DESC, hDbc, &ard), SQL_SUCCESS);
    ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_DESC, hDbc, &apd), SQL_SUCCESS);
    for (int round = 0; round < 3; ++round) {
        SQLHSTMT stmt = SQL_NULL_HSTMT;
        ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &stmt), SQL_SUCCESS);
        ASSERT_EQ(SQLSetStmtAttr(stmt, SQL_ATTR_APP_ROW_DESC, ard, 0), SQL_SUCCESS);
        ASSERT_EQ(SQLSetStmtAttr(stmt, SQL_ATTR_APP_PARAM_DESC, apd, 0), SQL_SUCCESS);
        ASSERT_EQ(SQLFreeHandle(SQL_HANDLE_STMT, stmt), SQL_SUCCESS);
        SQLSMALLINT count = -1;
        ASSERT_EQ(SQLGetDescField(ard, 0, SQL_DESC_COUNT, &count, 0, NULL), SQL_SUCCESS);
        ASSERT_EQ(SQLGetDescField(apd, 0, SQL_DESC_COUNT, &count, 0, NULL), SQL_SUCCESS);
    }
    EXPECT_EQ(SQLFreeHandle(SQL_HANDLE_DESC, ard), SQL_SUCCESS);
    EXPECT_EQ(SQLFreeHandle(SQL_HANDLE_DESC, apd), SQL_SUCCESS);
}

// ===== #40: column-wise binding with a row bind offset =====

TEST_F(Rc1BlockersTest, ColumnWiseBindingAppliesRowBindOffset) {
    struct Block { SQLINTEGER value[3]; SQLLEN length[3]; };
    const SQLPOINTER cursors[] = { (SQLPOINTER)SQL_CURSOR_FORWARD_ONLY, (SQLPOINTER)SQL_CURSOR_STATIC };
    for (SQLPOINTER cursor : cursors) {
        SQLFreeStmt(hStmt, SQL_CLOSE);
        Block blocks[2];
        memset(blocks, 0, sizeof(blocks));
        SQLULEN offset = sizeof(Block), fetched = 0;
        ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_CURSOR_TYPE, cursor, 0), SQL_SUCCESS);
        ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_ROW_ARRAY_SIZE, (SQLPOINTER)3, 0), SQL_SUCCESS);
        ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_ROW_BIND_OFFSET_PTR, &offset, 0), SQL_SUCCESS);
        ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_ROWS_FETCHED_PTR, &fetched, 0), SQL_SUCCESS);
        ASSERT_EQ(SQLBindCol(hStmt, 1, SQL_C_SLONG, blocks[0].value, 0, blocks[0].length), SQL_SUCCESS);
        ExecDirect("SELECT 1 FROM RDB$DATABASE UNION ALL SELECT 2 FROM RDB$DATABASE"
                   " UNION ALL SELECT 3 FROM RDB$DATABASE ORDER BY 1");
        ASSERT_EQ(SQLFetchScroll(hStmt, SQL_FETCH_NEXT, 0), SQL_SUCCESS);
        EXPECT_EQ(fetched, 3u);
        for (int row = 0; row < 3; ++row) {
            EXPECT_EQ(blocks[1].value[row], row + 1);
            EXPECT_EQ(blocks[1].length[row], (SQLLEN)sizeof(SQLINTEGER));
            EXPECT_EQ(blocks[0].value[row], 0);
        }
        SQLFreeStmt(hStmt, SQL_UNBIND);
    }
}
