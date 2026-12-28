// Regressions for the blockers of the second triage pass: #12, #16, #23, #27, #39.
#include "test_helpers.h"
#include <string>

class Rc1Blockers2Test : public OdbcConnectedTest {
protected:
    void TearDown() override {
        if (hStmt != SQL_NULL_HSTMT) {
            SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_ROLLBACK);
            SQLFreeStmt(hStmt, SQL_CLOSE);
            SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
            SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
            // A fresh statement releases the metadata the last query holds.
            SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
            SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
            ExecIgnoreError("DROP TRIGGER RC1B_TR");
            ExecIgnoreError("DROP EXCEPTION RC1B_EX");
            ExecIgnoreError("DROP TABLE RC1B_T");
        }
        OdbcConnectedTest::TearDown();
    }

    SQLRETURN Run(const char* sql) {
        SQLFreeStmt(hStmt, SQL_CLOSE);
        SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)sql, SQL_NTS);
        return ret;
    }

    std::string FirstColumn(const char* sql) {
        EXPECT_TRUE(SQL_SUCCEEDED(Run(sql))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        static char text[500000];     // UTF8 array elements take 4 bytes per character
        SQLLEN length = 0;
        text[0] = 0;
        EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, text, sizeof(text), &length), SQL_SUCCESS)
            << GetOdbcError(SQL_HANDLE_STMT, hStmt) << " length " << length;
        SQLFreeStmt(hStmt, SQL_CLOSE);
        return text;
    }

    SQLRETURN InsertText(const char* value) {
        SQLFreeStmt(hStmt, SQL_CLOSE);
        SQLLEN indicator = SQL_NTS;
        SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 100, 0,
                         (SQLPOINTER)value, 0, &indicator);
        SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)"INSERT INTO RC1B_T VALUES (?)", SQL_NTS);
        SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
        return ret;
    }
};

// ===== #16: arrays =====

TEST_F(Rc1Blockers2Test, LargeArrayIsReadWhole) {
    ExecDirect("CREATE TABLE RC1B_T (A CHAR(1000)[100])");
    ASSERT_TRUE(SQL_SUCCEEDED(InsertText("{'a','b'}"))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    const std::string text = FirstColumn("SELECT A FROM RC1B_T");
    EXPECT_GT(text.size(), 100000u);
    EXPECT_EQ(text.substr(0, 4), "{'a ");
}

TEST_F(Rc1Blockers2Test, EmptyFirstElementAndBigintElements) {
    ExecDirect("CREATE TABLE RC1B_T (A VARCHAR(10)[2])");
    ASSERT_TRUE(SQL_SUCCEEDED(InsertText("{'','b'}"))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(FirstColumn("SELECT A FROM RC1B_T"), "{'','b'}");
    ExecDirect("DROP TABLE RC1B_T");
    ExecDirect("CREATE TABLE RC1B_T (A BIGINT[2])");
    ASSERT_TRUE(SQL_SUCCEEDED(InsertText("{5000000000,-5000000000}"))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(FirstColumn("SELECT A FROM RC1B_T"), "{5000000000,-5000000000}");
}

TEST_F(Rc1Blockers2Test, ApostrophesInArrayElementsRoundTrip) {
    ExecDirect("CREATE TABLE RC1B_T (A VARCHAR(10)[2])");
    ASSERT_TRUE(SQL_SUCCEEDED(InsertText("{'O''Brien','b'}"))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(FirstColumn("SELECT A[1] FROM RC1B_T"), "O'Brien");
    EXPECT_EQ(FirstColumn("SELECT A FROM RC1B_T"), "{'O''Brien','b'}");
}

// ===== #12: KEYSET_SIZE =====

TEST_F(Rc1Blockers2Test, KeysetSizeDoesNotChangeRowArraySize) {
    struct { SQLINTEGER value; SQLINTEGER guard[8]; } data = {};
    SQLLEN lengths[9] = {};
    SQLSetStmtAttr(hStmt, SQL_ATTR_KEYSET_SIZE, (SQLPOINTER)5, 0);
    SQLULEN rows = 0;
    ASSERT_EQ(SQLGetStmtAttr(hStmt, SQL_ATTR_ROW_ARRAY_SIZE, &rows, 0, NULL), SQL_SUCCESS);
    EXPECT_EQ(rows, 1u);
    ASSERT_EQ(SQLBindCol(hStmt, 1, SQL_C_SLONG, &data.value, 0, lengths), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(Run("SELECT 1 FROM RDB$DATABASE UNION ALL SELECT 2 FROM RDB$DATABASE")));
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    EXPECT_EQ(data.value, 1);
    EXPECT_EQ(data.guard[0], 0);
    SQLFreeStmt(hStmt, SQL_UNBIND);
}

// ===== #39: numeric range =====

TEST_F(Rc1Blockers2Test, NarrowingResultsReportOutOfRange) {
    ASSERT_TRUE(SQL_SUCCEEDED(Run(
        "SELECT CAST(5000000000 AS BIGINT), CAST(1e10 AS DOUBLE PRECISION), 100000,"
        " CAST(5000000000 AS NUMERIC(18,2)), -1, 40000, CAST(-32768 AS SMALLINT),"
        " CAST(-129 AS SMALLINT) FROM RDB$DATABASE")));
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLINTEGER number = 0;
    SQLSMALLINT shortValue = 0;
    SQLUINTEGER positive = 0;
    SQLUSMALLINT word = 0;
    SQLSCHAR tiny = 0;
    SQLLEN length = 0;
    auto expectOutOfRange = [&](SQLUSMALLINT column, SQLSMALLINT type, void* target) {
        EXPECT_EQ(SQLGetData(hStmt, column, type, target, 0, &length), SQL_ERROR) << column;
        EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "22003") << column;
    };
    expectOutOfRange(1, SQL_C_SLONG, &number);
    expectOutOfRange(2, SQL_C_SLONG, &number);
    expectOutOfRange(3, SQL_C_SSHORT, &shortValue);
    expectOutOfRange(4, SQL_C_SLONG, &number);
    expectOutOfRange(5, SQL_C_ULONG, &positive);
    EXPECT_EQ(SQLGetData(hStmt, 6, SQL_C_USHORT, &word, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(word, 40000);
    EXPECT_EQ(SQLGetData(hStmt, 7, SQL_C_SSHORT, &shortValue, 0, &length), SQL_SUCCESS);
    EXPECT_EQ(shortValue, -32768);
    expectOutOfRange(8, SQL_C_STINYINT, &tiny);
}

TEST_F(Rc1Blockers2Test, NarrowingParametersAreRejected) {
    ExecDirect("CREATE TABLE RC1B_T (ID SMALLINT)");
    SQLINTEGER big = 100000;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &big, 0, NULL), SQL_SUCCESS);
    EXPECT_EQ(Run("INSERT INTO RC1B_T VALUES (?)"), SQL_ERROR);
    SQLUSMALLINT unsignedValue = 40000;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_USHORT, SQL_SMALLINT, 0, 0, &unsignedValue, 0, NULL), SQL_SUCCESS);
    EXPECT_EQ(Run("INSERT INTO RC1B_T VALUES (?)"), SQL_ERROR);
    big = -32768;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &big, 0, NULL), SQL_SUCCESS);
    EXPECT_EQ(Run("INSERT INTO RC1B_T VALUES (?)"), SQL_SUCCESS);
    SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
    EXPECT_EQ(FirstColumn("SELECT COUNT(*) FROM RC1B_T"), "1");
}

TEST_F(Rc1Blockers2Test, TinyintParameterKeepsItsSign) {
    ExecDirect("CREATE TABLE RC1B_T (V DOUBLE PRECISION)");
    SQLSCHAR negative = -1;
    ASSERT_EQ(SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_STINYINT, SQL_DOUBLE, 0, 0, &negative, 0, NULL), SQL_SUCCESS);
    ASSERT_EQ(Run("INSERT INTO RC1B_T VALUES (?)"), SQL_SUCCESS);
    SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
    EXPECT_EQ(FirstColumn("SELECT CAST(V AS INTEGER) FROM RC1B_T"), "-1");
}

// ===== #27: exceptions =====

TEST_F(Rc1Blockers2Test, FailedCommitOnEnablingAutocommitIsReported) {
    ExecDirect("CREATE TABLE RC1B_T (ID INTEGER)");
    ExecDirect("CREATE EXCEPTION RC1B_EX 'commit refused'");
    ExecDirect("CREATE TRIGGER RC1B_TR ON TRANSACTION COMMIT AS BEGIN"
               " IF (EXISTS(SELECT 1 FROM RC1B_T)) THEN EXCEPTION RC1B_EX; END");
    ASSERT_EQ(SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(Run("INSERT INTO RC1B_T VALUES (1)")));
    EXPECT_EQ(SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0), SQL_ERROR);
    EXPECT_EQ(FirstColumn("SELECT COUNT(*) FROM RC1B_T"), "0");
}

// ===== #23: shared connections =====

TEST_F(Rc1Blockers2Test, SharedConnectionCommitsAndRollsBack) {
    const SQLINTEGER share = 4000;      // SQL_ATTR_HANDLE_DBC_SHARE
    ExecDirect("CREATE TABLE RC1B_T (ID INTEGER)");
    ASSERT_EQ(SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0), SQL_SUCCESS);
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)1, 0), SQL_SUCCESS);
    for (int round = 0; round < 2; ++round) {
        ASSERT_TRUE(SQL_SUCCEEDED(Run("INSERT INTO RC1B_T VALUES (1)"))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLFreeStmt(hStmt, SQL_CLOSE);
        EXPECT_EQ(SQLEndTran(SQL_HANDLE_DBC, hDbc, round ? SQL_ROLLBACK : SQL_COMMIT), SQL_SUCCESS);
    }
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)0, 0), SQL_SUCCESS);
    EXPECT_EQ(FirstColumn("SELECT COUNT(*) FROM RC1B_T"), "1");
}

TEST_F(Rc1Blockers2Test, LeavingASharedTransactionRollsItBack) {
    const SQLINTEGER share = 4000;
    ExecDirect("CREATE TABLE RC1B_T (ID INTEGER)");
    ASSERT_EQ(SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0), SQL_SUCCESS);
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)1, 0), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(Run("INSERT INTO RC1B_T VALUES (1)")));
    SQLFreeStmt(hStmt, SQL_CLOSE);
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)0, 0), SQL_SUCCESS);
    EXPECT_EQ(FirstColumn("SELECT COUNT(*) FROM RC1B_T"), "0");
}

TEST_F(Rc1Blockers2Test, SharedConnectionHonoursAutocommit) {
    const SQLINTEGER share = 4000;
    ExecDirect("CREATE TABLE RC1B_T (ID INTEGER)");
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)1, 0), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(Run("INSERT INTO RC1B_T VALUES (1)")));
    SQLFreeStmt(hStmt, SQL_CLOSE);
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)0, 0), SQL_SUCCESS);
    EXPECT_EQ(FirstColumn("SELECT COUNT(*) FROM RC1B_T"), "1");
}

TEST_F(Rc1Blockers2Test, TwoConnectionsShareOneTransaction) {
    const SQLINTEGER share = 4000;
    ExecDirect("CREATE TABLE RC1B_T (ID INTEGER)");
    SQLHDBC other = SQL_NULL_HDBC;
    ASSERT_EQ(SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &other), SQL_SUCCESS);
    const std::string text = GetConnectionString();
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(other, NULL, (SQLCHAR*)text.c_str(), SQL_NTS,
                                               NULL, 0, NULL, SQL_DRIVER_NOPROMPT)));
    for (SQLHDBC dbc : {hDbc, other})
        ASSERT_EQ(SQLSetConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0), SQL_SUCCESS);

    // Too late to join once the transaction runs.
    ASSERT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)1, 0), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(Run("INSERT INTO RC1B_T VALUES (1)")));
    EXPECT_EQ(SQLSetConnectAttr(other, share, (SQLPOINTER)1, 0), SQL_ERROR);
    SQLFreeStmt(hStmt, SQL_CLOSE);
    EXPECT_EQ(SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_ROLLBACK), SQL_SUCCESS);

    // Either member ends the transaction, including by enabling autocommit.
    ASSERT_EQ(SQLSetConnectAttr(other, share, (SQLPOINTER)1, 0), SQL_SUCCESS);
    ASSERT_TRUE(SQL_SUCCEEDED(Run("INSERT INTO RC1B_T VALUES (2)")));
    SQLFreeStmt(hStmt, SQL_CLOSE);
    EXPECT_EQ(SQLSetConnectAttr(other, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0), SQL_SUCCESS);
    EXPECT_EQ(SQLSetConnectAttr(other, share, (SQLPOINTER)0, 0), SQL_SUCCESS);
    EXPECT_EQ(SQLSetConnectAttr(hDbc, share, (SQLPOINTER)0, 0), SQL_SUCCESS);
    EXPECT_EQ(FirstColumn("SELECT COUNT(*) FROM RC1B_T"), "1");

    SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_ROLLBACK);
    EXPECT_EQ(SQLDisconnect(other), SQL_SUCCESS);
    SQLFreeHandle(SQL_HANDLE_DBC, other);
}
