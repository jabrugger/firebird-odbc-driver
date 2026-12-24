// Text sent to BLOB columns. For a BLOB of bytes the text is hexadecimal, as the
// driver returns it.
#include "test_helpers.h"
#include <cstring>
#include <string>
#include <vector>

class TextToBinaryBlobTest : public OdbcConnectedTest {
protected:
    void SetUp() override {
        OdbcConnectedTest::SetUp();
        if (::testing::Test::IsSkipped()) return;
        table_ = std::make_unique<TempTable>(this, "ODBC_TEST_HEXBLOB",
            "ID INTEGER, B BLOB SUB_TYPE BINARY, T BLOB SUB_TYPE TEXT");
    }

    void TearDown() override {
        table_.reset();
        OdbcConnectedTest::TearDown();
    }

    std::string Stored(int id, const char* column = "B") {
        ReallocStmt();
        ExecDirect((std::string("SELECT ") + column + " FROM ODBC_TEST_HEXBLOB WHERE ID = " + std::to_string(id)).c_str());
        if (SQLFetch(hStmt) != SQL_SUCCESS) return "<no row>";
        char data[200];
        SQLLEN length = 0;
        SQLRETURN ret = SQLGetData(hStmt, 1, SQL_C_BINARY, data, sizeof(data), &length);
        if (!SQL_SUCCEEDED(ret)) return "<error>";
        return length < 0 ? "<null>" : std::string(data, length);
    }

    std::unique_ptr<TempTable> table_;
};

TEST_F(TextToBinaryBlobTest, HexadecimalIsStoredAsBytes) {
    for (SQLSMALLINT sqlType : {SQL_LONGVARBINARY, SQL_LONGVARCHAR, SQL_VARCHAR, SQL_VARBINARY}) {
        char text[] = "41426a00fF";
        SQLLEN length = SQL_NTS;
        ReallocStmt();
        ASSERT_EQ(SQL_SUCCESS, SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, sqlType, 100, 0,
                                                text, sizeof(text), &length));
        ASSERT_EQ(SQL_SUCCESS, SQLPrepare(hStmt, (SQLCHAR*)"INSERT INTO ODBC_TEST_HEXBLOB (ID, B) VALUES (1, ?)", SQL_NTS));
        // The same buffer serves again: the driver must not write on it.
        for (int i = 0; i < 2; ++i) {
            ASSERT_EQ(SQL_SUCCESS, SQLExecute(hStmt)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            EXPECT_STREQ("41426a00fF", text);
        }
        Commit();
        const std::string expected("ABj\0\xff", 5);
        ReallocStmt();
        ExecDirect("SELECT B FROM ODBC_TEST_HEXBLOB");
        for (int i = 0; i < 2; ++i) {
            ASSERT_EQ(SQL_SUCCESS, SQLFetch(hStmt));
            char data[50];
            ASSERT_EQ(SQL_SUCCESS, SQLGetData(hStmt, 1, SQL_C_BINARY, data, sizeof(data), &length));
            EXPECT_EQ(expected, std::string(data, length)) << "type " << sqlType << " row " << i;
        }
        ReallocStmt();
        ExecDirect("DELETE FROM ODBC_TEST_HEXBLOB");
        Commit();
    }
}

TEST_F(TextToBinaryBlobTest, OtherTextIsAnError) {
    for (const char* value : {"Hello!", "4z", "z4", "414", "\xe9\xe8"}) {
        std::vector<char> text(value, value + strlen(value) + 1);
        SQLLEN length = SQL_NTS;
        ReallocStmt();
        SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_LONGVARBINARY, 100, 0,
                         text.data(), (SQLLEN)text.size(), &length);
        EXPECT_EQ(SQL_ERROR, SQLExecDirect(hStmt, (SQLCHAR*)"INSERT INTO ODBC_TEST_HEXBLOB (ID, B) VALUES (2, ?)", SQL_NTS)) << value;
        EXPECT_EQ("22018", GetSqlState(SQL_HANDLE_STMT, hStmt)) << value;
        EXPECT_STREQ(value, text.data());
    }
    EXPECT_EQ("<no row>", Stored(2));
}

TEST_F(TextToBinaryBlobTest, WideText) {
    SQLWCHAR text[] = {'4', '1', '4', 'B', 0};
    SQLLEN length = SQL_NTS;
    const char* insert = "INSERT INTO ODBC_TEST_HEXBLOB (ID, B) VALUES (3, ?)";
    SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_LONGVARBINARY, 100, 0, text, sizeof(text), &length);
    ASSERT_EQ(SQL_SUCCESS, SQLExecDirect(hStmt, (SQLCHAR*)insert, SQL_NTS)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    text[3] = 'X';
    EXPECT_EQ(SQL_ERROR, SQLExecDirect(hStmt, (SQLCHAR*)insert, SQL_NTS));
    EXPECT_EQ("22018", GetSqlState(SQL_HANDLE_STMT, hStmt));
    Commit();
    EXPECT_EQ("AK", Stored(3));
}

TEST_F(TextToBinaryBlobTest, PiecesMayCutAByte) {
    auto send = [this](std::vector<std::string> pieces) {
        ReallocStmt();
        SQLLEN length = SQL_DATA_AT_EXEC;
        SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_LONGVARBINARY, 100, 0, (SQLPOINTER)1, 0, &length);
        EXPECT_EQ(SQL_NEED_DATA, SQLExecDirect(hStmt, (SQLCHAR*)"INSERT INTO ODBC_TEST_HEXBLOB (ID, B) VALUES (4, ?)", SQL_NTS));
        SQLPOINTER token;
        EXPECT_EQ(SQL_NEED_DATA, SQLParamData(hStmt, &token));
        for (auto& piece : pieces)
            EXPECT_EQ(SQL_SUCCESS, SQLPutData(hStmt, (SQLPOINTER)piece.data(), (SQLLEN)piece.size()));
        return SQLParamData(hStmt, &token);
    };
    ASSERT_EQ(SQL_SUCCESS, send({"414", "2", "4344"})) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    Commit();
    EXPECT_EQ("ABCD", Stored(4));
    EXPECT_EQ(SQL_ERROR, send({"414", "24"}));
    EXPECT_EQ("22018", GetSqlState(SQL_HANDLE_STMT, hStmt));
}

TEST_F(TextToBinaryBlobTest, EmptyTextIsNotNull) {
    const char* columns[] = {"B", "T"};
    for (const char* column : columns) {
        char text[] = "";
        SQLLEN length = 0;
        ReallocStmt();
        SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_LONGVARCHAR, 100, 0, text, sizeof(text), &length);
        const std::string insert = std::string("INSERT INTO ODBC_TEST_HEXBLOB (ID, ") + column + ") VALUES (5, ?)";
        ASSERT_EQ(SQL_SUCCESS, SQLExecDirect(hStmt, (SQLCHAR*)insert.c_str(), SQL_NTS));
        Commit();
        EXPECT_EQ("", Stored(5, column));
        ReallocStmt();
        ExecDirect("DELETE FROM ODBC_TEST_HEXBLOB");
        Commit();
        ReallocStmt();
        SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_BINARY, SQL_LONGVARBINARY, 100, 0, text, sizeof(text), &length);
        ASSERT_EQ(SQL_SUCCESS, SQLExecDirect(hStmt, (SQLCHAR*)insert.c_str(), SQL_NTS));
        Commit();
        EXPECT_EQ("", Stored(5, column));
        ReallocStmt();
        ExecDirect("DELETE FROM ODBC_TEST_HEXBLOB");
        Commit();
    }
}

TEST_F(TextToBinaryBlobTest, TextLongerThanTheColumnSize) {
    std::string text(300, 'x');
    SQLLEN length = SQL_NTS;
    SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_LONGVARCHAR, 100, 0,
                     (SQLPOINTER)text.c_str(), 0, &length);
    ASSERT_EQ(SQL_SUCCESS, SQLExecDirect(hStmt, (SQLCHAR*)"INSERT INTO ODBC_TEST_HEXBLOB (ID, T) VALUES (6, ?)", SQL_NTS));
    Commit();
    ReallocStmt();
    ExecDirect("SELECT CHAR_LENGTH(T) FROM ODBC_TEST_HEXBLOB WHERE ID = 6");
    ASSERT_EQ(SQL_SUCCESS, SQLFetch(hStmt));
    SQLINTEGER stored = 0;
    SQLGetData(hStmt, 1, SQL_C_SLONG, &stored, 0, nullptr);
    EXPECT_EQ(300, stored);
}
