// An empty optional connection setting must not prevent login.
#include "test_helpers.h"

// ============================================================================
// ConnSettingsTest: connection option handling
// ============================================================================
class ConnSettingsTest : public ::testing::Test {
protected:
    SQLHENV hEnv = SQL_NULL_HENV;
    SQLHDBC hDbc = SQL_NULL_HDBC;
    SQLHSTMT hStmt = SQL_NULL_HSTMT;
    std::string baseConnStr;

    void SetUp() override {
        baseConnStr = GetConnectionString();
        if (baseConnStr.empty()) {
            GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";
        }

        SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &hEnv);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLSetEnvAttr(hEnv, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &hDbc);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
    }

    void TearDown() override {
        if (hStmt != SQL_NULL_HSTMT) {
            SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
        }
        if (hDbc != SQL_NULL_HDBC) {
            SQLDisconnect(hDbc);
            SQLFreeHandle(SQL_HANDLE_DBC, hDbc);
        }
        if (hEnv != SQL_NULL_HENV) {
            SQLFreeHandle(SQL_HANDLE_ENV, hEnv);
        }
    }

    bool Connect(const std::string& connStr) {
        SQLCHAR outBuf[1024];
        SQLSMALLINT outLen;
        SQLRETURN ret = SQLDriverConnect(hDbc, NULL,
            (SQLCHAR*)connStr.c_str(), SQL_NTS,
            outBuf, sizeof(outBuf), &outLen,
            SQL_DRIVER_NOPROMPT);
        return SQL_SUCCEEDED(ret);
    }
};

TEST_F(ConnSettingsTest, EmptyConnSettingsIsIgnored) {
    // An empty ConnSettings should not cause any issues
    std::string connStr = baseConnStr + ";ConnSettings=";

    ASSERT_TRUE(Connect(connStr))
        << "Connection with empty ConnSettings failed: "
        << GetOdbcError(SQL_HANDLE_DBC, hDbc);
}
