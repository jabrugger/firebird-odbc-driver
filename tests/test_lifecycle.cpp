// tests/test_lifecycle.cpp — Connection / environment lifecycle regression tests
//
// Covers the small fixes for issues #23, #33 and #34 that are reproducible
// through the ODBC API:
//   * SQLEndTran on an environment with no connections (envShare == NULL).
//   * Disconnect and free after a connection failure (rollbackPartialConnect).
//   * Operations after SQLDisconnect (double disconnect, SQLEndTran).
//
// The remaining fixes (double free of userEvents/userEventsInterfase, the
// double properties->release() that requires a failure after openDatabase,
// and the removeConnection off-by-one) are not
// deterministically reproducible through the public ODBC API and are covered
// by the code fix and by the sanitizer builds.

#include "test_helpers.h"
#include <cstdlib>
#include <string>

namespace {

// Replace the value of a single connection-string key (case-insensitive). If
// the key isn't present the original string is returned unchanged.
std::string ReplaceConnKey(const std::string &conn,
                           const std::string &key,
                           const std::string &newValue) {
    std::string out;
    size_t pos = 0;
    while (pos < conn.size()) {
        size_t end = conn.find(';', pos);
        if (end == std::string::npos) end = conn.size();
        std::string token = conn.substr(pos, end - pos);
        size_t eq = token.find('=');
        std::string tokKey = (eq != std::string::npos) ? token.substr(0, eq) : token;
        std::string tokKeyLower = tokKey;
        std::string keyLower = key;
        for (auto &c : tokKeyLower) c = (char)tolower((unsigned char)c);
        for (auto &c : keyLower)    c = (char)tolower((unsigned char)c);
        if (tokKeyLower == keyLower)
            out += tokKey + "=" + newValue;
        else
            out += token;
        if (end < conn.size()) out += ';';
        pos = end + 1;
    }
    return out;
}

} // namespace

class LifecycleTest : public ::testing::Test {
protected:
    SQLHENV hEnv = SQL_NULL_HENV;
    SQLHDBC hDbc = SQL_NULL_HDBC;

    void SetUp() override {
        if (GetConnectionString().empty())
            GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";
    }

    void TearDown() override {
        if (hDbc != SQL_NULL_HDBC) {
            SQLDisconnect(hDbc);
            SQLFreeHandle(SQL_HANDLE_DBC, hDbc);
        }
        if (hEnv != SQL_NULL_HENV)
            SQLFreeHandle(SQL_HANDLE_ENV, hEnv);
    }

    void AllocEnv() {
        ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &hEnv)));
        ASSERT_TRUE(SQL_SUCCEEDED(SQLSetEnvAttr(hEnv, SQL_ATTR_ODBC_VERSION,
                                                (SQLPOINTER)SQL_OV_ODBC3, 0)));
    }

    void AllocDbc() {
        ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &hDbc)));
    }

    void Connect() {
        std::string connStr = GetConnectionString();
        SQLCHAR outStr[1024];
        SQLSMALLINT outLen;
        SQLRETURN ret = SQLDriverConnect(hDbc, NULL,
            (SQLCHAR*)connStr.c_str(), SQL_NTS,
            outStr, sizeof(outStr), &outLen,
            SQL_DRIVER_NOPROMPT);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "Connect failed: " << GetOdbcError(SQL_HANDLE_DBC, hDbc);
    }
};

// SQLEndTran on an environment with no connections. Before the fix this
// dereferenced envShare (NULL) and crashed; it must now return success.
TEST_F(LifecycleTest, SQLEndTranOnEnvironmentWithoutConnections) {
    AllocEnv(); // no connection: envShare is NULL

    EXPECT_TRUE(SQL_SUCCEEDED(SQLEndTran(SQL_HANDLE_ENV, hEnv, SQL_COMMIT)));
    EXPECT_TRUE(SQL_SUCCEEDED(SQLEndTran(SQL_HANDLE_ENV, hEnv, SQL_ROLLBACK)));
}

// After the last connection closes, envShare is reset to NULL. SQLEndTran on
// the environment must not crash.
TEST_F(LifecycleTest, SQLEndTranOnEnvironmentAfterDisconnect) {
    AllocEnv();
    AllocDbc();
    Connect();

    ASSERT_EQ(SQLDisconnect(hDbc), SQL_SUCCESS);

    // envShare is now NULL (last connection closed).
    EXPECT_TRUE(SQL_SUCCEEDED(SQLEndTran(SQL_HANDLE_ENV, hEnv, SQL_COMMIT)));
}

// Operations after SQLDisconnect must behave like a closed connection, not
// crash or corrupt memory.
TEST_F(LifecycleTest, OperationsAfterDisconnect) {
    AllocEnv();
    AllocDbc();
    Connect();

    ASSERT_EQ(SQLDisconnect(hDbc), SQL_SUCCESS);

    // A second disconnect returns an error (connection does not exist).
    EXPECT_EQ(SQLDisconnect(hDbc), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_DBC, hDbc), "08003");

    // SQLEndTran on the disconnected connection must not crash; the Driver
    // Manager rejects it with 08003 (connection not open) before the driver.
    SQLRETURN rc = SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_COMMIT);
    EXPECT_EQ(rc, SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_DBC, hDbc), "08003");
}

// Disconnect and free after a connection failure must not crash or double
// free (exercises the rollbackPartialConnect path).
TEST_F(LifecycleTest, DisconnectAndFreeAfterConnectFailure) {
    AllocEnv();
    AllocDbc();

    // Same driver, but a database path that cannot exist.
    std::string bogus = "/nonexistent/path/no-such-database.fdb";
    std::string badConn = ReplaceConnKey(GetConnectionString(), "Database", bogus);
    badConn = ReplaceConnKey(badConn, "Dbname", bogus);

    SQLCHAR outStr[1024] = {};
    SQLSMALLINT outLen = 0;
    SQLRETURN rc = SQLDriverConnect(hDbc, NULL,
        (SQLCHAR*)badConn.c_str(), SQL_NTS,
        outStr, sizeof(outStr), &outLen,
        SQL_DRIVER_NOPROMPT);
    ASSERT_FALSE(SQL_SUCCEEDED(rc))
        << "Connect to a nonexistent database was expected to fail";

    // Cleanup after the failure must be safe.
    SQLDisconnect(hDbc);
    EXPECT_TRUE(SQL_SUCCEEDED(SQLEndTran(SQL_HANDLE_ENV, hEnv, SQL_COMMIT)));
}
