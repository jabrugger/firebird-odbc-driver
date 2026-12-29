// UPDATE and DELETE ... WHERE CURRENT OF change the row of the application, or fail.
#include "test_helpers.h"
#include <string>

class PositionedUpdateTest : public OdbcConnectedTest {
protected:
    void SetUp() override {
        OdbcConnectedTest::SetUp();
        if (::testing::Test::IsSkipped()) return;
        table_ = std::make_unique<TempTable>(this, "ODBC_TEST_POSUPD", "ID INTEGER, V VARCHAR(10)");
        for (int i = 1; i <= 5; ++i)
            ExecDirect(("INSERT INTO ODBC_TEST_POSUPD VALUES (" + std::to_string(i) + ", '')").c_str());
        Commit();
        ReallocStmt();
        SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
        ASSERT_EQ(SQL_SUCCESS, SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &update_));
    }

    void TearDown() override {
        if (update_ != SQL_NULL_HSTMT) SQLFreeHandle(SQL_HANDLE_STMT, update_);
        if (hStmt != SQL_NULL_HSTMT) {
            ReallocStmt();
            SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_ROLLBACK);
            SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
        }
        table_.reset();
        OdbcConnectedTest::TearDown();
    }

    void OpenAndFetch(int fetches, const char* select = "SELECT ID, V FROM ODBC_TEST_POSUPD ORDER BY ID FOR UPDATE") {
        ASSERT_EQ(SQL_SUCCESS, SQLExecDirect(hStmt, (SQLCHAR*)select, SQL_NTS)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        for (int i = 0; i < fetches; ++i)
            ASSERT_EQ(SQL_SUCCESS, SQLFetch(hStmt)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    }

    SQLRETURN UpdateCurrent() {
        SQLCHAR name[64];
        SQLSMALLINT length = 0;
        EXPECT_EQ(SQL_SUCCESS, SQLGetCursorName(hStmt, name, sizeof(name), &length));
        const std::string sql = std::string("UPDATE ODBC_TEST_POSUPD SET V = 'X' WHERE CURRENT OF ") + (char*)name;
        return SQLExecDirect(update_, (SQLCHAR*)sql.c_str(), SQL_NTS);
    }

    std::string Changed() {
        ReallocStmt();
        ExecDirect("SELECT LIST(ID) FROM ODBC_TEST_POSUPD WHERE V = 'X'");
        EXPECT_EQ(SQL_SUCCESS, SQLFetch(hStmt));
        char ids[50] = "";
        SQLLEN length = 0;
        SQLGetData(hStmt, 1, SQL_C_CHAR, ids, sizeof(ids), &length);
        return length == SQL_NULL_DATA ? "" : ids;
    }

    void ExpectRefused() {
        EXPECT_EQ(SQL_ERROR, UpdateCurrent());
        EXPECT_EQ("34000", GetSqlState(SQL_HANDLE_STMT, update_)) << GetOdbcError(SQL_HANDLE_STMT, update_);
        EXPECT_EQ("", Changed());
    }

    std::unique_ptr<TempTable> table_;
    SQLHSTMT update_ = SQL_NULL_HSTMT;
};

TEST_F(PositionedUpdateTest, ForwardOnlyChangesTheCurrentRow) {
    OpenAndFetch(2, "SELECT ID, V FROM ODBC_TEST_POSUPD FOR UPDATE");
    ASSERT_EQ(SQL_SUCCESS, UpdateCurrent()) << GetOdbcError(SQL_HANDLE_STMT, update_);
    EXPECT_EQ("2", Changed());
}

TEST_F(PositionedUpdateTest, NameGivenByTheApplication) {
    for (bool prepared : {false, true}) {
        ReallocStmt();
        const char* select = "SELECT ID, V FROM ODBC_TEST_POSUPD FOR UPDATE";
        if (prepared) ASSERT_EQ(SQL_SUCCESS, SQLPrepare(hStmt, (SQLCHAR*)select, SQL_NTS));
        ASSERT_EQ(SQL_SUCCESS, SQLSetCursorName(hStmt, (SQLCHAR*)"MY_CURSOR", SQL_NTS));
        if (prepared) {
            ASSERT_EQ(SQL_SUCCESS, SQLExecute(hStmt));
            for (int i = 0; i < 3; ++i) ASSERT_EQ(SQL_SUCCESS, SQLFetch(hStmt));
        } else {
            OpenAndFetch(3, select);
        }
        ASSERT_EQ(SQL_SUCCESS, UpdateCurrent()) << GetOdbcError(SQL_HANDLE_STMT, update_);
        EXPECT_EQ("3", Changed());
        ReallocStmt();
        SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_ROLLBACK);
    }
}

// The driver has read all the rows: the cursor of the server is on the last one.
TEST_F(PositionedUpdateTest, StaticCursorIsRefused) {
    for (SQLULEN type : {SQL_CURSOR_STATIC, SQL_CURSOR_KEYSET_DRIVEN, SQL_CURSOR_DYNAMIC}) {
        ReallocStmt();
        SQLSetStmtAttr(hStmt, SQL_ATTR_CURSOR_TYPE, (SQLPOINTER)type, 0);
        SQLSetCursorName(hStmt, (SQLCHAR*)"MY_CURSOR", SQL_NTS);
        OpenAndFetch(2, "SELECT ID, V FROM ODBC_TEST_POSUPD FOR UPDATE");
        ExpectRefused();
    }
}

// The current row of a block is the first one, and the server is on the last one.
TEST_F(PositionedUpdateTest, BlockNeedsItsLastRow) {
    SQLSetStmtAttr(hStmt, SQL_ATTR_ROW_ARRAY_SIZE, (SQLPOINTER)3, 0);
    OpenAndFetch(1, "SELECT ID, V FROM ODBC_TEST_POSUPD FOR UPDATE");
    EXPECT_EQ(SQL_ERROR, UpdateCurrent());
    EXPECT_EQ("HY109", GetSqlState(SQL_HANDLE_STMT, update_)) << GetOdbcError(SQL_HANDLE_STMT, update_);

    ASSERT_EQ(SQL_SUCCESS, SQLSetPos(hStmt, 3, SQL_POSITION, SQL_LOCK_NO_CHANGE));
    EXPECT_EQ(SQL_SUCCESS, UpdateCurrent()) << GetOdbcError(SQL_HANDLE_STMT, update_);
    ReallocStmt();
    ExecDirect("SELECT LIST(ID) FROM ODBC_TEST_POSUPD WHERE V = 'X'");
    ASSERT_EQ(SQL_SUCCESS, SQLFetch(hStmt));
    char ids[50] = "";
    SQLLEN length = 0;
    SQLGetData(hStmt, 1, SQL_C_CHAR, ids, sizeof(ids), &length);
    EXPECT_STREQ("3", ids);
}

TEST_F(PositionedUpdateTest, SqlGetInfoTellsWhichCursorsAllowIt) {
    const SQLUINTEGER positioned = SQL_CA1_POSITIONED_UPDATE | SQL_CA1_POSITIONED_DELETE | SQL_CA1_SELECT_FOR_UPDATE;
    SQLUINTEGER forward = 0, fixed = 0;
    ASSERT_EQ(SQL_SUCCESS, SQLGetInfo(hDbc, SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES1, &forward, sizeof(forward), nullptr));
    ASSERT_EQ(SQL_SUCCESS, SQLGetInfo(hDbc, SQL_STATIC_CURSOR_ATTRIBUTES1, &fixed, sizeof(fixed), nullptr));
    EXPECT_EQ(positioned, forward & positioned);
    EXPECT_EQ(0u, forward & (SQL_CA1_ABSOLUTE | SQL_CA1_RELATIVE));
    EXPECT_EQ(0u, fixed & positioned);
}

// Every scrollable cursor is static, and the driver says so.
TEST_F(PositionedUpdateTest, OtherScrollableCursorsAreStatic) {
    for (SQLULEN type : {SQL_CURSOR_KEYSET_DRIVEN, SQL_CURSOR_DYNAMIC}) {
        ReallocStmt();
        EXPECT_EQ(SQL_SUCCESS_WITH_INFO, SQLSetStmtAttr(hStmt, SQL_ATTR_CURSOR_TYPE, (SQLPOINTER)type, 0));
        EXPECT_EQ("01S02", GetSqlState(SQL_HANDLE_STMT, hStmt));
        SQLULEN actual = 0;
        ASSERT_EQ(SQL_SUCCESS, SQLGetStmtAttr(hStmt, SQL_ATTR_CURSOR_TYPE, &actual, 0, nullptr));
        EXPECT_EQ((SQLULEN)SQL_CURSOR_STATIC, actual);
        OpenAndFetch(1, "SELECT ID, V FROM ODBC_TEST_POSUPD ORDER BY ID");
        EXPECT_EQ(SQL_SUCCESS, SQLFetchScroll(hStmt, SQL_FETCH_LAST, 0));
        SQLINTEGER id = 0;
        EXPECT_EQ(SQL_SUCCESS, SQLGetData(hStmt, 1, SQL_C_SLONG, &id, 0, nullptr));
        EXPECT_EQ(5, id);
    }
}
