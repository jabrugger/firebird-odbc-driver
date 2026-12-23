// tests/test_connect_options.cpp — Connection option tests (Phase 6, ported from psqlodbc connect-test)
//
// Tests SQLConnect, SQLDriverConnect, attribute persistence, and transaction behavior.

#include "test_helpers.h"
#include "../SecurityPassword.h"
#include <cctype>
#include <thread>
#include <chrono>

// ===== Raw connection tests (not using the fixture) =====

class ConnectOptionsTest : public ::testing::Test {
protected:
    SQLHENV hEnv = SQL_NULL_HENV;
    SQLHDBC hDbc = SQL_NULL_HDBC;
    SQLHSTMT hStmt = SQL_NULL_HSTMT;

    void SetUp() override {
        if (GetConnectionString().empty()) {
            GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";
        }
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

    void AllocEnvAndDbc() {
        SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &hEnv);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLSetEnvAttr(hEnv, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &hDbc);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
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

// Test basic SQLDriverConnect
TEST_F(ConnectOptionsTest, BasicDriverConnect) {
    AllocEnvAndDbc();
    Connect();
    // If we got here, connection succeeded
}

// Test that autocommit attribute persists across SQLDriverConnect
// (ported from psqlodbc test_setting_attribute_before_connect)
TEST_F(ConnectOptionsTest, AutocommitPersistsAcrossConnect) {
    AllocEnvAndDbc();

    // Disable autocommit BEFORE connecting
    SQLRETURN ret = SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT,
        (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLSetConnectAttr(AUTOCOMMIT_OFF) failed before connect";

    Connect();

    // Verify autocommit is still off after connect
    SQLULEN value = 0;
    ret = SQLGetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLGetConnectAttr failed: " << GetOdbcError(SQL_HANDLE_DBC, hDbc);
    EXPECT_EQ(value, (SQLULEN)SQL_AUTOCOMMIT_OFF)
        << "Autocommit should still be OFF after connect";
}

// Test that transactions work correctly with autocommit off
TEST_F(ConnectOptionsTest, RollbackUndoesInsert) {
    AllocEnvAndDbc();

    // Set autocommit OFF before connecting
    SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT,
        (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    Connect();

    // Create temp table
    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    // Drop if exists
    SQLExecDirect(hStmt, (SQLCHAR*)"DROP TABLE ODBC_TEST_ROLLBACK", SQL_NTS);
    SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_COMMIT);

    ret = SQLExecDirect(hStmt, (SQLCHAR*)"CREATE TABLE ODBC_TEST_ROLLBACK (ID INTEGER, VAL VARCHAR(50))", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "CREATE TABLE failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_COMMIT);

    // Insert a row
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    ret = SQLExecDirect(hStmt,
        (SQLCHAR*)"INSERT INTO ODBC_TEST_ROLLBACK VALUES (10000, 'should not be here')", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    // Rollback
    ret = SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_ROLLBACK);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "Rollback failed: " << GetOdbcError(SQL_HANDLE_DBC, hDbc);

    // Verify row is NOT there
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    ret = SQLExecDirect(hStmt,
        (SQLCHAR*)"SELECT COUNT(*) FROM ODBC_TEST_ROLLBACK WHERE ID = 10000", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    SQLINTEGER count = -1;
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_SLONG, &count, 0, &ind);
    ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(count, 0) << "Row should not exist after rollback";

    // Cleanup
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    SQLExecDirect(hStmt, (SQLCHAR*)"DROP TABLE ODBC_TEST_ROLLBACK", SQL_NTS);
    SQLEndTran(SQL_HANDLE_DBC, hDbc, SQL_COMMIT);
}

// Test that autocommit ON commits every statement automatically
TEST_F(ConnectOptionsTest, AutocommitOnCommitsEveryStatement) {
    AllocEnvAndDbc();
    Connect(); // Default: autocommit ON

    SQLRETURN ret = SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    // Drop if exists
    SQLExecDirect(hStmt, (SQLCHAR*)"DROP TABLE ODBC_TEST_AUTOCOMMIT", SQL_NTS);

    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);

    ret = SQLExecDirect(hStmt, (SQLCHAR*)"CREATE TABLE ODBC_TEST_AUTOCOMMIT (ID INTEGER)", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);

    ret = SQLExecDirect(hStmt, (SQLCHAR*)"INSERT INTO ODBC_TEST_AUTOCOMMIT VALUES (42)", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    // Don't call SQLEndTran — autocommit should have committed already

    // Verify by reading back
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);

    ret = SQLExecDirect(hStmt, (SQLCHAR*)"SELECT ID FROM ODBC_TEST_AUTOCOMMIT", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    SQLINTEGER val = 0;
    SQLLEN ind = 0;
    SQLBindCol(hStmt, 1, SQL_C_SLONG, &val, 0, &ind);
    ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(val, 42);

    // Cleanup
    SQLFreeHandle(SQL_HANDLE_STMT, hStmt);
    SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &hStmt);
    SQLExecDirect(hStmt, (SQLCHAR*)"DROP TABLE ODBC_TEST_AUTOCOMMIT", SQL_NTS);
}

// Test toggling autocommit on and off
TEST_F(ConnectOptionsTest, ToggleAutocommit) {
    AllocEnvAndDbc();
    Connect();

    SQLULEN value = 0;
    SQLRETURN ret;

    // Default should be ON
    ret = SQLGetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(value, (SQLULEN)SQL_AUTOCOMMIT_ON);

    // Turn OFF
    ret = SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT,
        (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    ret = SQLGetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(value, (SQLULEN)SQL_AUTOCOMMIT_OFF);

    // Turn back ON
    ret = SQLSetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT,
        (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    ret = SQLGetConnectAttr(hDbc, SQL_ATTR_AUTOCOMMIT, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(value, (SQLULEN)SQL_AUTOCOMMIT_ON);
}

TEST_F(ConnectOptionsTest, AccessModeAttribute) {
    AllocEnvAndDbc();
    Connect();

    SQLULEN mode = 0;
    SQLRETURN ret = SQLGetConnectAttr(hDbc, SQL_ATTR_ACCESS_MODE, &mode, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    // Default should be read-write
    EXPECT_EQ(mode, (SQLULEN)SQL_MODE_READ_WRITE);
}

// ===== OC-3: SQL_ATTR_CONNECTION_TIMEOUT =====

class ConnectionTimeoutTest : public ::testing::Test {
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

    void AllocHandles() {
        SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &hEnv);
        SQLSetEnvAttr(hEnv, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
        SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &hDbc);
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

TEST_F(ConnectionTimeoutTest, UnsupportedConnectionTimeoutIsRejected) {
    AllocHandles();
    Connect();
    ASSERT_EQ(SQLSetConnectAttr(hDbc, SQL_ATTR_CONNECTION_TIMEOUT, (SQLPOINTER)30, SQL_IS_UINTEGER), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_DBC, hDbc), "HYC00");
    SQLUINTEGER timeout = 999;
    ASSERT_EQ(SQLGetConnectAttr(hDbc, SQL_ATTR_CONNECTION_TIMEOUT, &timeout, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(timeout, 0u);
}

TEST_F(ConnectionTimeoutTest, LoginTimeoutGetterWorks) {
    AllocHandles();

    // Set login timeout
    SQLRETURN ret = SQLSetConnectAttr(hDbc, SQL_ATTR_LOGIN_TIMEOUT,
        (SQLPOINTER)15, SQL_IS_UINTEGER);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLSetConnectAttr(SQL_ATTR_LOGIN_TIMEOUT) failed";

    // Read it back — this previously fell through to HYC00 error
    // Not connected yet, so the Driver Manager answers this itself, and the
    // Windows one writes a full SQLULEN (8 bytes on x64).
    SQLULEN timeout = 0;
    ret = SQLGetConnectAttr(hDbc, SQL_ATTR_LOGIN_TIMEOUT, &timeout, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLGetConnectAttr(SQL_ATTR_LOGIN_TIMEOUT) failed: "
        << GetOdbcError(SQL_HANDLE_DBC, hDbc);
    EXPECT_EQ(timeout, 15u);
}

TEST_F(ConnectionTimeoutTest, ConnectionTimeoutDefaultIsZero) {
    AllocHandles();
    Connect();

    SQLUINTEGER timeout = 999;
    SQLRETURN ret = SQLGetConnectAttr(hDbc, SQL_ATTR_CONNECTION_TIMEOUT, &timeout, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(timeout, 0u) << "Default connection timeout should be 0 (no timeout)";
}

// ===== OC-4: SQL_ATTR_ASYNC_ENABLE =====

class AsyncEnableTest : public OdbcConnectedTest {};

TEST_F(AsyncEnableTest, ConnectionLevelRejectsAsyncOn) {
    // Setting SQL_ASYNC_ENABLE_ON should fail with HYC00
    SQLRETURN ret = SQLSetConnectAttr(hDbc, SQL_ATTR_ASYNC_ENABLE,
        (SQLPOINTER)SQL_ASYNC_ENABLE_ON, SQL_IS_UINTEGER);
    EXPECT_EQ(ret, SQL_ERROR);

    std::string state = GetSqlState(SQL_HANDLE_DBC, hDbc);
    EXPECT_EQ(state, "HYC00") << "Expected HYC00 for unsupported async enable";
}

TEST_F(AsyncEnableTest, ConnectionLevelAcceptsAsyncOff) {
    // Setting SQL_ASYNC_ENABLE_OFF should succeed (it's the default)
    SQLRETURN ret = SQLSetConnectAttr(hDbc, SQL_ATTR_ASYNC_ENABLE,
        (SQLPOINTER)SQL_ASYNC_ENABLE_OFF, SQL_IS_UINTEGER);
    EXPECT_TRUE(SQL_SUCCEEDED(ret));
}

TEST_F(AsyncEnableTest, ConnectionLevelGetReturnsOff) {
    SQLULEN value = 999;
    SQLRETURN ret = SQLGetConnectAttr(hDbc, SQL_ATTR_ASYNC_ENABLE, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(value, (SQLULEN)SQL_ASYNC_ENABLE_OFF);
}

TEST_F(AsyncEnableTest, StatementLevelRejectsAsyncOn) {
    // Setting SQL_ASYNC_ENABLE_ON on statement should fail with HYC00
    SQLRETURN ret = SQLSetStmtAttr(hStmt, SQL_ATTR_ASYNC_ENABLE,
        (SQLPOINTER)SQL_ASYNC_ENABLE_ON, SQL_IS_UINTEGER);
    EXPECT_EQ(ret, SQL_ERROR);

    std::string state = GetSqlState(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(state, "HYC00") << "Expected HYC00 for unsupported async enable";
}

TEST_F(AsyncEnableTest, StatementLevelGetReturnsOff) {
    SQLULEN value = 999;
    SQLRETURN ret = SQLGetStmtAttr(hStmt, SQL_ATTR_ASYNC_ENABLE, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(value, (SQLULEN)SQL_ASYNC_ENABLE_OFF);
}

// ===== SQL_ASYNC_MODE info =====

class AsyncModeTest : public OdbcConnectedTest {};

TEST_F(AsyncModeTest, ReportsAsyncModeNone) {
    SQLUINTEGER asyncMode = 0;
    SQLSMALLINT actualLen = 0;
    SQLRETURN ret = SQLGetInfo(hDbc, SQL_ASYNC_MODE, &asyncMode, sizeof(asyncMode), &actualLen);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLGetInfo(SQL_ASYNC_MODE) failed: " << GetOdbcError(SQL_HANDLE_DBC, hDbc);
    EXPECT_EQ(asyncMode, (SQLUINTEGER)SQL_AM_NONE)
        << "SQL_ASYNC_MODE should be SQL_AM_NONE (0), got " << asyncMode;
}

// ===== SQL_ATTR_QUERY_TIMEOUT and SQLCancel tests =====

class QueryTimeoutTest : public OdbcConnectedTest {};

// Default query timeout should be 0
TEST_F(QueryTimeoutTest, DefaultTimeoutIsZero) {
    SQLULEN timeout = 999;
    SQLRETURN ret = SQLGetStmtAttr(hStmt, SQL_ATTR_QUERY_TIMEOUT, &timeout, 0, nullptr);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(timeout, 0u) << "Default query timeout should be 0";
}

TEST_F(QueryTimeoutTest, UnsupportedTimeoutDoesNotSilentlySucceed) {
    ASSERT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_QUERY_TIMEOUT, (SQLPOINTER)5, 0), SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "HYC00");
    SQLULEN timeout = 999;
    ASSERT_EQ(SQLGetStmtAttr(hStmt, SQL_ATTR_QUERY_TIMEOUT, &timeout, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(timeout, 0u);
}

// SQLCancel succeeds even when nothing is executing
TEST_F(QueryTimeoutTest, CancelWhenIdleSucceeds) {
    SQLRETURN ret = SQLCancel(hStmt);
    EXPECT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLCancel on idle statement should succeed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
}

// An idle cancellation must not poison the next fetch, even across threads.
TEST_F(QueryTimeoutTest, CancelFromAnotherThreadBetweenFetches) {
#ifndef _WIN32
    GTEST_SKIP() << "The unixODBC Driver Manager returns HY010 on the fetch that follows an idle SQLCancel.";
#endif
    ExecDirect("SELECT 1 FROM RDB$DATABASE UNION ALL SELECT 2 FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    SQLRETURN cancelResult = SQL_ERROR;
    std::thread worker([&] { cancelResult = SQLCancel(hStmt); });
    worker.join();
    ASSERT_EQ(cancelResult, SQL_SUCCESS);
    EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(SQLFetch(hStmt), SQL_NO_DATA);
}

TEST_F(QueryTimeoutTest, CancelDuringExecution) {
    SQLCHAR sql[] = "EXECUTE BLOCK AS DECLARE VARIABLE I INTEGER; BEGIN "
                    "I = 0; WHILE (I < 20000000) DO I = I + 1; END";
    ASSERT_TRUE(SQL_SUCCEEDED(SQLPrepare(hStmt, sql, SQL_NTS)));
    SQLRETURN cancelled = SQL_ERROR;
    std::thread worker([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        cancelled = SQLCancel(hStmt);
    });
    const auto rc = SQLExecute(hStmt);
    worker.join();
    EXPECT_EQ(cancelled, SQL_SUCCESS);
    ASSERT_EQ(rc, SQL_ERROR);
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "HY008") << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLExecDirect(hStmt, (SQLCHAR*)"SELECT 1 FROM RDB$DATABASE", SQL_NTS)));
    EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
}

TEST_F(QueryTimeoutTest, ZeroTimeoutDoesNotCancel) {
    SQLRETURN ret = SQLSetStmtAttr(hStmt, SQL_ATTR_QUERY_TIMEOUT, (SQLPOINTER)0, 0);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    ret = SQLExecDirect(hStmt, (SQLCHAR*)"SELECT 1 FROM RDB$DATABASE", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "Simple query with timeout=0 should succeed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    SQLINTEGER val = 0;
    SQLLEN ind = 0;
    SQLGetData(hStmt, 1, SQL_C_SLONG, &val, 0, &ind);
    EXPECT_EQ(val, 1);
}

// ===== Negative SQLDriverConnect tests =====
//
// When SQLDriverConnect fails the driver must populate a well-formed diagnostic
// record. A failed call that returns an empty SQLSTATE, a wild native code or
// a message whose strlen does not match the reported length leaves callers
// with no way to recover or branch on the error.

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

// Earlier versions returned the password encoded in the completed connection
// string. A string saved back then must still connect.
TEST_F(ConnectOptionsTest, EncodedPasswordFromEarlierVersionsConnects) {
    const char* login = std::getenv("FIREBIRD_ODBC_AUTH_CONNECTION");
    if (!login && std::getenv("FIREBIRD_ODBC_EMBEDDED"))
        GTEST_SKIP() << "Embedded login does not validate passwords. Pass --auth-zip.";
    AllocEnvAndDbc();
    const std::string conn = login ? login : GetConnectionString();
    const size_t begin = conn.find("PWD=");
    ASSERT_NE(begin, std::string::npos) << "Expected a PWD field";
    const std::string plain = conn.substr(begin + 4, conn.find(';', begin) - begin - 4);

    char encoded[512] = {};
    classSecurityPassword::CSecurityPassword security;
    ASSERT_TRUE(security.encode(plain.c_str(), encoded, (int)sizeof(encoded)));

    for (const char* key : {"PWD", "Password"}) {
        std::string old = conn;
        old.replace(begin, 4 + plain.size(), std::string(key) + "=" + encoded);
        EXPECT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(hDbc, nullptr, (SQLCHAR*)old.c_str(),
            SQL_NTS, nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)))
            << key << ": " << GetOdbcError(SQL_HANDLE_DBC, hDbc);
        SQLDisconnect(hDbc);
    }
}

// Failed login (wrong password) must produce a well-formed diagnostic record.
TEST_F(ConnectOptionsTest, BadPasswordReturnsValidDiagRec) {
    const char* login = std::getenv("FIREBIRD_ODBC_AUTH_CONNECTION");
    if (!login && std::getenv("FIREBIRD_ODBC_EMBEDDED"))
        GTEST_SKIP() << "Embedded login does not validate passwords. Pass --auth-zip.";
    AllocEnvAndDbc();
    std::string goodConn = login ? login : GetConnectionString();
    std::string badConn = ReplaceConnKey(goodConn, "PWD", "invalid-password-xyz");
    ASSERT_TRUE(badConn != goodConn) << "Expected a PWD field";
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(hDbc, nullptr, (SQLCHAR*)goodConn.c_str(),
        SQL_NTS, nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT))) << GetOdbcError(SQL_HANDLE_DBC, hDbc);
    ASSERT_EQ(SQLDisconnect(hDbc), SQL_SUCCESS);

    SQLCHAR outStr[1024] = {};
    SQLSMALLINT outLen = 0;
    SQLRETURN rc = SQLDriverConnect(hDbc, NULL,
        (SQLCHAR*)badConn.c_str(), SQL_NTS,
        outStr, sizeof(outStr), &outLen,
        SQL_DRIVER_NOPROMPT);
    ASSERT_EQ(rc, SQL_ERROR);
    SQLCHAR sqlState[6] = {};
    SQLINTEGER native = 0;
    SQLCHAR msg[1024] = {};
    SQLSMALLINT msgLen = 0;
    SQLRETURN drc = SQLGetDiagRec(SQL_HANDLE_DBC, hDbc, 1, sqlState, &native,
                                  msg, sizeof(msg), &msgLen);
    ASSERT_EQ(drc, SQL_SUCCESS)
        << "SQLGetDiagRec must return a record after SQLDriverConnect failure";

    EXPECT_STREQ((char*)sqlState, "28000");
    EXPECT_EQ(strlen((char*)sqlState), 5u)
        << "SQLSTATE must be exactly 5 chars, got '"
        << (char*)sqlState << "' (len=" << strlen((char*)sqlState) << ")";

    EXPECT_EQ((size_t)msgLen, strlen((char*)msg))
        << "Reported message length (" << msgLen
        << ") must match strlen of returned message ("
        << strlen((char*)msg) << "); message='" << (char*)msg << "'";

    EXPECT_GT(strlen((char*)msg), 1u)
        << "Message must contain more than a single byte; got '"
        << (char*)msg << "'";
}

// Failed connect to a nonexistent database must also produce a well-formed
// diagnostic record.
TEST_F(ConnectOptionsTest, NonexistentDatabaseReturnsValidDiagRec) {
    AllocEnvAndDbc();

    // Build a connection string with the same Driver but pointing at a path
    // that cannot exist. Try both spellings: Database= and Dbname=.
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
        << "Connect to nonexistent database was expected to fail";

    SQLCHAR sqlState[6] = {};
    SQLINTEGER native = 0;
    SQLCHAR msg[1024] = {};
    SQLSMALLINT msgLen = 0;
    SQLRETURN drc = SQLGetDiagRec(SQL_HANDLE_DBC, hDbc, 1, sqlState, &native,
                                  msg, sizeof(msg), &msgLen);
    ASSERT_EQ(drc, SQL_SUCCESS)
        << "SQLGetDiagRec must return a record after SQLDriverConnect failure";

    EXPECT_EQ(strlen((char*)sqlState), 5u)
        << "SQLSTATE must be exactly 5 chars, got '"
        << (char*)sqlState << "' (len=" << strlen((char*)sqlState) << ")";

    EXPECT_EQ((size_t)msgLen, strlen((char*)msg))
        << "Reported message length (" << msgLen
        << ") must match strlen of returned message ("
        << strlen((char*)msg) << "); message='" << (char*)msg << "'";

    EXPECT_GT(strlen((char*)msg), 1u)
        << "Message must contain more than a single byte; got '"
        << (char*)msg << "'";
}
