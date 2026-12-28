// tests/test_connection_reset.cpp - SQL_ATTR_RESET_CONNECTION (ODBC 3.8)
//
// The Driver Manager reserves this attribute: it sets it on a pooled connection
// when the connection moves to a new owner, and an application that sets it
// through the Driver Manager gets HY092. These tests therefore load the driver
// DLL and call its exports directly, which is how the Driver Manager reaches it.

#include "test_helpers.h"

#ifdef _WIN32

#include <cstdlib>
#include <string>

class ConnectionResetDriverTest : public ::testing::Test {
protected:
    HMODULE module_ = nullptr;

    decltype(&SQLAllocHandle) allocHandle = nullptr;
    decltype(&SQLFreeHandle) freeHandle = nullptr;
    decltype(&SQLSetEnvAttr) setEnvAttr = nullptr;
    decltype(&SQLDriverConnect) driverConnect = nullptr;
    decltype(&SQLDisconnect) disconnect = nullptr;
    decltype(&SQLSetConnectAttr) setConnectAttr = nullptr;
    decltype(&SQLGetConnectAttr) getConnectAttr = nullptr;
    decltype(&SQLExecDirect) execDirect = nullptr;
    decltype(&SQLFetch) fetch = nullptr;
    decltype(&SQLGetData) getData = nullptr;
    decltype(&SQLEndTran) endTran = nullptr;
    decltype(&SQLFreeStmt) freeStmt = nullptr;

    SQLHENV env = SQL_NULL_HENV;
    SQLHDBC dbc = SQL_NULL_HDBC;
    SQLHSTMT stmt = SQL_NULL_HSTMT;

    static std::string FindDriver() {
        if (const char* dll = std::getenv("FIREBIRD_ODBC_TEST_DLL"))
            return dll;

        char exePath[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        std::string dir(exePath);
        dir.erase(dir.find_last_of("\\/") + 1);
        std::string config = dir.substr(0, dir.size() - 1);
        config = config.substr(config.find_last_of("\\/") + 1);
        for (const std::string& candidate : {
                 dir + "FirebirdODBC.dll",
                 dir + "..\\FirebirdODBC.dll",
                 dir + "..\\..\\" + config + "\\FirebirdODBC.dll" }) {
            if (GetFileAttributesA(candidate.c_str()) != INVALID_FILE_ATTRIBUTES)
                return candidate;
        }
        return std::string();
    }

    template <typename F>
    bool Load(F& target, const char* name) {
        target = reinterpret_cast<F>(GetProcAddress(module_, name));
        return target != nullptr;
    }

    void SetUp() override {
        const std::string connection = GetConnectionString();
        if (connection.empty())
            GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";
        const std::string path = FindDriver();
        if (path.empty())
            GTEST_SKIP() << "FirebirdODBC.dll not found; set FIREBIRD_ODBC_TEST_DLL";
        module_ = LoadLibraryA(path.c_str());
        ASSERT_NE(module_, nullptr) << "Cannot load " << path;

        ASSERT_TRUE(Load(allocHandle, "SQLAllocHandle") && Load(freeHandle, "SQLFreeHandle") &&
                    Load(setEnvAttr, "SQLSetEnvAttr") && Load(driverConnect, "SQLDriverConnect") &&
                    Load(disconnect, "SQLDisconnect") && Load(setConnectAttr, "SQLSetConnectAttr") &&
                    Load(getConnectAttr, "SQLGetConnectAttr") && Load(execDirect, "SQLExecDirect") &&
                    Load(fetch, "SQLFetch") && Load(getData, "SQLGetData") &&
                    Load(endTran, "SQLEndTran") && Load(freeStmt, "SQLFreeStmt"));

        ASSERT_TRUE(SQL_SUCCEEDED(allocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env)));
        ASSERT_TRUE(SQL_SUCCEEDED(setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0)));
        ASSERT_TRUE(SQL_SUCCEEDED(allocHandle(SQL_HANDLE_DBC, env, &dbc)));
        SQLCHAR out[1024];
        SQLSMALLINT outLength = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(driverConnect(dbc, nullptr, (SQLCHAR*)connection.c_str(), SQL_NTS,
                                               out, sizeof(out), &outLength, SQL_DRIVER_NOPROMPT)));
        ASSERT_TRUE(SQL_SUCCEEDED(allocHandle(SQL_HANDLE_STMT, dbc, &stmt)));
    }

    void TearDown() override {
        if (stmt) freeHandle(SQL_HANDLE_STMT, stmt);
        if (dbc) {
            disconnect(dbc);
            freeHandle(SQL_HANDLE_DBC, dbc);
        }
        if (env) freeHandle(SQL_HANDLE_ENV, env);
        if (module_) FreeLibrary(module_);
    }

    SQLRETURN Reset() {
        return setConnectAttr(dbc, SQL_ATTR_RESET_CONNECTION,
                              (SQLPOINTER)SQL_RESET_CONNECTION_YES, 0);
    }

    SQLRETURN Exec(const char* sql) { return execDirect(stmt, (SQLCHAR*)sql, SQL_NTS); }

    // Runs a query that returns one integer.
    SQLINTEGER Scalar(const char* sql) {
        SQLINTEGER value = -1;
        SQLLEN indicator = 0;
        EXPECT_TRUE(SQL_SUCCEEDED(Exec(sql)));
        EXPECT_TRUE(SQL_SUCCEEDED(fetch(stmt)));
        EXPECT_TRUE(SQL_SUCCEEDED(getData(stmt, 1, SQL_C_SLONG, &value, 0, &indicator)));
        freeStmt(stmt, SQL_CLOSE);
        return value;
    }

    SQLUINTEGER Attr(SQLINTEGER attribute) {
        SQLUINTEGER value = 12345;
        EXPECT_TRUE(SQL_SUCCEEDED(getConnectAttr(dbc, attribute, &value, 0, nullptr)));
        return value;
    }
};

TEST_F(ConnectionResetDriverTest, ResetRestoresAutocommit) {
    ASSERT_TRUE(SQL_SUCCEEDED(setConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT,
                                             (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0)));
    ASSERT_EQ(Attr(SQL_ATTR_AUTOCOMMIT), (SQLUINTEGER)SQL_AUTOCOMMIT_OFF);

    ASSERT_TRUE(SQL_SUCCEEDED(Reset()));
    EXPECT_EQ(Attr(SQL_ATTR_AUTOCOMMIT), (SQLUINTEGER)SQL_AUTOCOMMIT_ON);
}

TEST_F(ConnectionResetDriverTest, ResetRestoresTransactionIsolation) {
    const SQLUINTEGER initial = Attr(SQL_ATTR_TXN_ISOLATION);
    ASSERT_TRUE(SQL_SUCCEEDED(setConnectAttr(dbc, SQL_ATTR_TXN_ISOLATION,
                                             (SQLPOINTER)SQL_TXN_SERIALIZABLE, 0)));
    ASSERT_EQ(Attr(SQL_ATTR_TXN_ISOLATION), (SQLUINTEGER)SQL_TXN_SERIALIZABLE);

    ASSERT_TRUE(SQL_SUCCEEDED(Reset()));
    EXPECT_EQ(Attr(SQL_ATTR_TXN_ISOLATION), initial);
}

TEST_F(ConnectionResetDriverTest, ResetRollsBackPendingTransaction) {
    ASSERT_TRUE(SQL_SUCCEEDED(Exec("CREATE TABLE ODBC_TEST_RESET (ID INTEGER)")));
    ASSERT_TRUE(SQL_SUCCEEDED(endTran(SQL_HANDLE_DBC, dbc, SQL_COMMIT)));

    ASSERT_TRUE(SQL_SUCCEEDED(setConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT,
                                             (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0)));
    ASSERT_TRUE(SQL_SUCCEEDED(Exec("INSERT INTO ODBC_TEST_RESET VALUES (42)")));
    freeStmt(stmt, SQL_CLOSE);

    ASSERT_TRUE(SQL_SUCCEEDED(Reset()));
    EXPECT_EQ(Scalar("SELECT COUNT(*) FROM ODBC_TEST_RESET"), 0)
        << "the uncommitted INSERT should have been rolled back";

    Exec("DROP TABLE ODBC_TEST_RESET");
    endTran(SQL_HANDLE_DBC, dbc, SQL_COMMIT);
}

TEST_F(ConnectionResetDriverTest, ResetClosesOpenCursors) {
    ASSERT_TRUE(SQL_SUCCEEDED(Exec("SELECT 1 FROM RDB$DATABASE")));
    // The cursor is left open.
    ASSERT_TRUE(SQL_SUCCEEDED(Reset()));
    EXPECT_EQ(Scalar("SELECT 2 FROM RDB$DATABASE"), 2);
}

TEST_F(ConnectionResetDriverTest, ConnectionIsUsableAfterReset) {
    ASSERT_TRUE(SQL_SUCCEEDED(Reset()));
    EXPECT_EQ(Scalar("SELECT 1 FROM RDB$DATABASE"), 1);
}

TEST_F(ConnectionResetDriverTest, RejectsValueOtherThanYes) {
    EXPECT_EQ(setConnectAttr(dbc, SQL_ATTR_RESET_CONNECTION,
                             (SQLPOINTER)(uintptr_t)(SQL_RESET_CONNECTION_YES + 1), 0),
              SQL_ERROR);
}

#endif  // _WIN32
