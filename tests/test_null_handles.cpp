#include <gtest/gtest.h>
#include <cstdlib>
#include <vector>
#include <array>
#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#endif
#include <string>
#include <sql.h>
#include <sqlext.h>

// unixODBC uses 16-bit SQLWCHAR even where wchar_t is 32-bit.
template<size_t N>
static constexpr std::array<SQLWCHAR, N> sqlWide(const char16_t (&text)[N]) {
    std::array<SQLWCHAR, N> out{};
    for (size_t i = 0; i < N; ++i) out[i] = text[i];
    return out;
}

// =============================================================================
// Phase 0 Crash Prevention Tests
//
// These tests verify that the ODBC driver returns SQL_INVALID_HANDLE (or
// SQL_ERROR where appropriate) when called with NULL handles, instead of
// crashing via null pointer dereference.
//
// Issues addressed: C-1 (SQLCopyDesc crash), C-2 (GUARD_* dereference before
// null check), C-3 (no handle validation at entry points)
//
// IMPORTANT: These tests call the driver's exported functions DIRECTLY,
// bypassing the ODBC Driver Manager (DM). The DM itself may crash when
// given NULL handles because it needs a valid handle to determine which
// driver to dispatch to. Our Phase 0 fixes are in the driver's entry
// points (Main.cpp), so we must call them directly to test them.
// =============================================================================

#ifdef _WIN32

// ---------------------------------------------------------------------------
// Driver Direct-Call Infrastructure
//
// We load FirebirdODBC.dll directly and call its exported ODBC functions.
// This bypasses the Windows ODBC Driver Manager which may itself crash
// on NULL handles.
// ---------------------------------------------------------------------------

class NullHandleTests : public ::testing::Test {
protected:
    static HMODULE hDriver_;

    // The driver is loaded directly, bypassing the Driver Manager, which can
    // itself fail on NULL handles. FIREBIRD_ODBC_TEST_DLL names the DLL; without
    // it the build layout is searched (tests/<config>/ next to <config>/).
    static std::string findDriver() {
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

    static void SetUpTestSuite() {
        const std::string path = findDriver();
        if (path.empty()) GTEST_SKIP() << "Set FIREBIRD_ODBC_TEST_DLL to the built driver path";
        hDriver_ = LoadLibraryA(path.c_str());
        ASSERT_NE(hDriver_, nullptr) << "Cannot load " << path;
    }

    static void TearDownTestSuite() {
        if (hDriver_) {
            FreeLibrary(hDriver_);
            hDriver_ = nullptr;
        }
    }

    // Helper to get a function pointer from the driver DLL
    template<typename FuncType>
    FuncType getDriverFunc(const char* name) {
        auto fn = reinterpret_cast<FuncType>(GetProcAddress(hDriver_, name));
        EXPECT_NE(fn, nullptr) << "Could not find " << name << " in driver DLL";
        return fn;
    }

    // Function pointer types for all ODBC functions we test
    using SQLBindCol_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLCancel_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLColAttribute_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLUSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*, SQLLEN*);
    using SQLDescribeCol_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLSMALLINT*, SQLULEN*, SQLSMALLINT*, SQLSMALLINT*);
    using SQLExecDirect_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLExecute_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFetch_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFetchScroll_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT, SQLLEN);
    using SQLFreeStmt_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT);
    using SQLGetCursorName_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLGetStmtAttr_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLGetTypeInfo_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT);
    using SQLMoreResults_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLNumResultCols_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT*);
    using SQLPrepare_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLRowCount_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLLEN*);
    using SQLSetCursorName_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT);
    using SQLSetStmtAttr_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLCloseCursor_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLColumns_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLTables_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLPrimaryKeys_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLForeignKeys_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLStatistics_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLUSMALLINT, SQLUSMALLINT);
    using SQLSpecialColumns_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLUSMALLINT, SQLUSMALLINT);
    using SQLBindParameter_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLSMALLINT, SQLSMALLINT, SQLULEN, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLNumParams_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT*);
    using SQLDescribeParam_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT*, SQLULEN*, SQLSMALLINT*, SQLSMALLINT*);
    using SQLBulkOperations_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT);
    using SQLSetPos_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSETPOSIROW, SQLUSMALLINT, SQLUSMALLINT);
    using SQLPutData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLPOINTER, SQLLEN);
    using SQLParamData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLPOINTER*);
    using SQLConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLDriverConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHWND, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLUSMALLINT);
    using SQLDisconnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLGetConnectAttr_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLSetConnectAttr_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLGetInfo_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLUSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetFunctions_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLUSMALLINT, SQLUSMALLINT*);
    using SQLNativeSql_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLINTEGER, SQLCHAR*, SQLINTEGER, SQLINTEGER*);
    using SQLEndTran_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT);
    using SQLBrowseConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetEnvAttr_t = SQLRETURN (SQL_API*)(SQLHENV, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLSetEnvAttr_t = SQLRETURN (SQL_API*)(SQLHENV, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLCopyDesc_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLHDESC);
    using SQLGetDescField_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLGetDescRec_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLSMALLINT*, SQLSMALLINT*, SQLLEN*, SQLSMALLINT*, SQLSMALLINT*, SQLSMALLINT*);
    using SQLSetDescField_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLINTEGER);
    using SQLSetDescRec_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLSMALLINT, SQLSMALLINT, SQLLEN, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN*, SQLLEN*);
    using SQLFreeHandle_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE);
    using SQLAllocHandle_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLHANDLE*);
    using SQLGetDiagRec_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT, SQLCHAR*, SQLINTEGER*, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetDiagField_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*);
    using SQLAllocConnect_t = SQLRETURN (SQL_API*)(SQLHENV, SQLHDBC*);
    using SQLAllocStmt_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHSTMT*);
    using SQLFreeConnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLFreeEnv_t = SQLRETURN (SQL_API*)(SQLHENV);
};

HMODULE NullHandleTests::hDriver_ = nullptr;

#else
// =============================================================================
// Linux/macOS: Direct-call via dlopen/dlsym
// =============================================================================

#include <dlfcn.h>

class NullHandleTests : public ::testing::Test {
protected:
    static void* hDriver_;

    static void SetUpTestSuite() {
        const char* paths[] = {
            "./libOdbcFb.so",
            "../libOdbcFb.so",
            "../../libOdbcFb.so",
            "./OdbcFb.so",
            "../OdbcFb.so",
        };

        for (auto path : paths) {
            hDriver_ = dlopen(path, RTLD_NOW | RTLD_NODELETE);
            if (hDriver_) break;
        }
        ASSERT_NE(hDriver_, nullptr)
            << "Could not load libOdbcFb.so. "
            << "Ensure the driver is built and in the search path. "
            << "dlerror: " << dlerror();
    }

    static void TearDownTestSuite() {
        // Don't dlclose the driver - it can cause "double free" crashes
        // during process teardown when the driver's global destructors
        // conflict with the test process cleanup. The OS will clean up
        // when the process exits.
        hDriver_ = nullptr;
    }

    template<typename FuncType>
    FuncType getDriverFunc(const char* name) {
        auto fn = reinterpret_cast<FuncType>(dlsym(hDriver_, name));
        EXPECT_NE(fn, nullptr) << "Could not find " << name << " in driver .so: " << dlerror();
        return fn;
    }

    // Same function pointer types as Windows
    using SQLBindCol_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLCancel_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLColAttribute_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLUSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*, SQLLEN*);
    using SQLDescribeCol_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLSMALLINT*, SQLULEN*, SQLSMALLINT*, SQLSMALLINT*);
    using SQLExecDirect_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLExecute_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFetch_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFetchScroll_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT, SQLLEN);
    using SQLFreeStmt_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT);
    using SQLGetCursorName_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLGetStmtAttr_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLGetTypeInfo_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT);
    using SQLMoreResults_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLNumResultCols_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT*);
    using SQLPrepare_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLRowCount_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLLEN*);
    using SQLSetCursorName_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT);
    using SQLSetStmtAttr_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLCloseCursor_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLColumns_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLTables_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLPrimaryKeys_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLForeignKeys_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLStatistics_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLUSMALLINT, SQLUSMALLINT);
    using SQLSpecialColumns_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLUSMALLINT, SQLUSMALLINT);
    using SQLBindParameter_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLSMALLINT, SQLSMALLINT, SQLULEN, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLNumParams_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT*);
    using SQLDescribeParam_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT*, SQLULEN*, SQLSMALLINT*, SQLSMALLINT*);
    using SQLBulkOperations_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSMALLINT);
    using SQLSetPos_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLSETPOSIROW, SQLUSMALLINT, SQLUSMALLINT);
    using SQLPutData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLPOINTER, SQLLEN);
    using SQLParamData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLPOINTER*);
    using SQLConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLDriverConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHWND, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLUSMALLINT);
    using SQLDisconnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLGetConnectAttr_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLSetConnectAttr_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLGetInfo_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLUSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetFunctions_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLUSMALLINT, SQLUSMALLINT*);
    using SQLNativeSql_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLINTEGER, SQLCHAR*, SQLINTEGER, SQLINTEGER*);
    using SQLEndTran_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT);
    using SQLBrowseConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetEnvAttr_t = SQLRETURN (SQL_API*)(SQLHENV, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLSetEnvAttr_t = SQLRETURN (SQL_API*)(SQLHENV, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLCopyDesc_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLHDESC);
    using SQLGetDescField_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLGetDescRec_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLSMALLINT*, SQLSMALLINT*, SQLLEN*, SQLSMALLINT*, SQLSMALLINT*, SQLSMALLINT*);
    using SQLSetDescField_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLINTEGER);
    using SQLSetDescRec_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLSMALLINT, SQLSMALLINT, SQLLEN, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN*, SQLLEN*);
    using SQLFreeHandle_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE);
    using SQLAllocHandle_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLHANDLE*);
    using SQLGetDiagRec_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT, SQLCHAR*, SQLINTEGER*, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*);
    using SQLGetDiagField_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT, SQLSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*);
    using SQLAllocConnect_t = SQLRETURN (SQL_API*)(SQLHENV, SQLHDBC*);
    using SQLAllocStmt_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHSTMT*);
    using SQLFreeConnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLFreeEnv_t = SQLRETURN (SQL_API*)(SQLHENV);
};

void* NullHandleTests::hDriver_ = nullptr;

#endif // _WIN32

// ---------------------------------------------------------------------------
// Statement handle (HSTMT) entry points with NULL
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLBindColNullStmt)
{
    auto fn = getDriverFunc<SQLBindCol_t>("SQLBindCol");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, SQL_C_CHAR, nullptr, 0, nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLCancelNullStmt)
{
    auto fn = getDriverFunc<SQLCancel_t>("SQLCancel");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLColAttributeNullStmt)
{
    auto fn = getDriverFunc<SQLColAttribute_t>("SQLColAttribute");
    if (!fn) return;
    SQLSMALLINT stringLength = 0;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, SQL_DESC_NAME,
                      nullptr, 0, &stringLength, nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLDescribeColNullStmt)
{
    auto fn = getDriverFunc<SQLDescribeCol_t>("SQLDescribeCol");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, nullptr, 0, nullptr,
                      nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLExecDirectNullStmt)
{
    auto fn = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, (SQLCHAR*)"SELECT 1", SQL_NTS);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLExecuteNullStmt)
{
    auto fn = getDriverFunc<SQLExecute_t>("SQLExecute");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFetchNullStmt)
{
    auto fn = getDriverFunc<SQLFetch_t>("SQLFetch");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFetchScrollNullStmt)
{
    auto fn = getDriverFunc<SQLFetchScroll_t>("SQLFetchScroll");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_FETCH_NEXT, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeStmtNullStmt)
{
    auto fn = getDriverFunc<SQLFreeStmt_t>("SQLFreeStmt");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_CLOSE);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetCursorNameNullStmt)
{
    auto fn = getDriverFunc<SQLGetCursorName_t>("SQLGetCursorName");
    if (!fn) return;
    SQLCHAR name[128];
    SQLSMALLINT nameLen;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, name, sizeof(name), &nameLen);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetDataNullStmt)
{
    auto fn = getDriverFunc<SQLGetData_t>("SQLGetData");
    if (!fn) return;
    char buf[32];
    SQLLEN ind;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, SQL_C_CHAR, buf, sizeof(buf), &ind);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetStmtAttrNullStmt)
{
    auto fn = getDriverFunc<SQLGetStmtAttr_t>("SQLGetStmtAttr");
    if (!fn) return;
    SQLINTEGER value;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_ATTR_ROW_NUMBER,
                      &value, sizeof(value), nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetTypeInfoNullStmt)
{
    auto fn = getDriverFunc<SQLGetTypeInfo_t>("SQLGetTypeInfo");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_ALL_TYPES);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLMoreResultsNullStmt)
{
    auto fn = getDriverFunc<SQLMoreResults_t>("SQLMoreResults");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLNumResultColsNullStmt)
{
    auto fn = getDriverFunc<SQLNumResultCols_t>("SQLNumResultCols");
    if (!fn) return;
    SQLSMALLINT cols;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, &cols);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLPrepareNullStmt)
{
    auto fn = getDriverFunc<SQLPrepare_t>("SQLPrepare");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, (SQLCHAR*)"SELECT 1", SQL_NTS);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLRowCountNullStmt)
{
    auto fn = getDriverFunc<SQLRowCount_t>("SQLRowCount");
    if (!fn) return;
    SQLLEN count;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, &count);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetCursorNameNullStmt)
{
    auto fn = getDriverFunc<SQLSetCursorName_t>("SQLSetCursorName");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, (SQLCHAR*)"test", SQL_NTS);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetStmtAttrNullStmt)
{
    auto fn = getDriverFunc<SQLSetStmtAttr_t>("SQLSetStmtAttr");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_ATTR_QUERY_TIMEOUT,
                      (SQLPOINTER)10, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLCloseCursorNullStmt)
{
    auto fn = getDriverFunc<SQLCloseCursor_t>("SQLCloseCursor");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLColumnsNullStmt)
{
    auto fn = getDriverFunc<SQLColumns_t>("SQLColumns");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, nullptr, 0, nullptr, 0,
                      nullptr, 0, nullptr, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLTablesNullStmt)
{
    auto fn = getDriverFunc<SQLTables_t>("SQLTables");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, nullptr, 0, nullptr, 0,
                      nullptr, 0, nullptr, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLPrimaryKeysNullStmt)
{
    auto fn = getDriverFunc<SQLPrimaryKeys_t>("SQLPrimaryKeys");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, nullptr, 0, nullptr, 0,
                      nullptr, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLForeignKeysNullStmt)
{
    auto fn = getDriverFunc<SQLForeignKeys_t>("SQLForeignKeys");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, nullptr, 0, nullptr, 0,
                      nullptr, 0, nullptr, 0, nullptr, 0,
                      nullptr, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLStatisticsNullStmt)
{
    auto fn = getDriverFunc<SQLStatistics_t>("SQLStatistics");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, nullptr, 0, nullptr, 0,
                      nullptr, 0, SQL_INDEX_ALL, SQL_QUICK);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSpecialColumnsNullStmt)
{
    auto fn = getDriverFunc<SQLSpecialColumns_t>("SQLSpecialColumns");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_BEST_ROWID,
                      nullptr, 0, nullptr, 0, nullptr, 0,
                      SQL_SCOPE_SESSION, SQL_NULLABLE);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLBindParameterNullStmt)
{
    auto fn = getDriverFunc<SQLBindParameter_t>("SQLBindParameter");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, SQL_PARAM_INPUT,
                      SQL_C_LONG, SQL_INTEGER, 0, 0,
                      nullptr, 0, nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLNumParamsNullStmt)
{
    auto fn = getDriverFunc<SQLNumParams_t>("SQLNumParams");
    if (!fn) return;
    SQLSMALLINT params;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, &params);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLDescribeParamNullStmt)
{
    auto fn = getDriverFunc<SQLDescribeParam_t>("SQLDescribeParam");
    if (!fn) return;
    SQLSMALLINT type;
    SQLULEN size;
    SQLSMALLINT digits, nullable;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, &type, &size,
                      &digits, &nullable);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLBulkOperationsNullStmt)
{
    auto fn = getDriverFunc<SQLBulkOperations_t>("SQLBulkOperations");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, SQL_ADD);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetPosNullStmt)
{
    auto fn = getDriverFunc<SQLSetPos_t>("SQLSetPos");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, 1, SQL_POSITION, SQL_LOCK_NO_CHANGE);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLPutDataNullStmt)
{
    auto fn = getDriverFunc<SQLPutData_t>("SQLPutData");
    if (!fn) return;
    int data = 42;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, &data, sizeof(data));
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLParamDataNullStmt)
{
    auto fn = getDriverFunc<SQLParamData_t>("SQLParamData");
    if (!fn) return;
    SQLPOINTER value;
    SQLRETURN rc = fn(SQL_NULL_HSTMT, &value);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// Connection handle (HDBC) entry points with NULL
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLConnectNullDbc)
{
    auto fn = getDriverFunc<SQLConnect_t>("SQLConnect");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HDBC, (SQLCHAR*)"test", SQL_NTS,
                      (SQLCHAR*)"user", SQL_NTS,
                      (SQLCHAR*)"pass", SQL_NTS);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLDriverConnectNullDbc)
{
    auto fn = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
    if (!fn) return;
    SQLCHAR outStr[256];
    SQLSMALLINT outLen;
    SQLRETURN rc = fn(SQL_NULL_HDBC, nullptr,
                      (SQLCHAR*)"DSN=test", SQL_NTS,
                      outStr, sizeof(outStr), &outLen,
                      SQL_DRIVER_NOPROMPT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLDisconnectNullDbc)
{
    auto fn = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HDBC);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetConnectAttrNullDbc)
{
    auto fn = getDriverFunc<SQLGetConnectAttr_t>("SQLGetConnectAttr");
    if (!fn) return;
    SQLINTEGER value;
    SQLRETURN rc = fn(SQL_NULL_HDBC, SQL_ATTR_AUTOCOMMIT,
                      &value, sizeof(value), nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetConnectAttrNullDbc)
{
    auto fn = getDriverFunc<SQLSetConnectAttr_t>("SQLSetConnectAttr");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HDBC, SQL_ATTR_AUTOCOMMIT,
                      (SQLPOINTER)SQL_AUTOCOMMIT_ON, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetInfoNullDbc)
{
    auto fn = getDriverFunc<SQLGetInfo_t>("SQLGetInfo");
    if (!fn) return;
    char buf[128];
    SQLSMALLINT len;
    SQLRETURN rc = fn(SQL_NULL_HDBC, SQL_DBMS_NAME, buf,
                      sizeof(buf), &len);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetFunctionsNullDbc)
{
    auto fn = getDriverFunc<SQLGetFunctions_t>("SQLGetFunctions");
    if (!fn) return;
    SQLUSMALLINT supported;
    SQLRETURN rc = fn(SQL_NULL_HDBC, SQL_API_SQLBINDCOL, &supported);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLNativeSqlNullDbc)
{
    auto fn = getDriverFunc<SQLNativeSql_t>("SQLNativeSql");
    ASSERT_NE(fn, nullptr);
    using WideFn = SQLRETURN (SQL_API*)(SQLHDBC, SQLWCHAR*, SQLINTEGER, SQLWCHAR*, SQLINTEGER, SQLINTEGER*);
    auto wide = getDriverFunc<WideFn>("SQLNativeSqlW");
    ASSERT_NE(wide, nullptr);
    SQLWCHAR query[] = {'S', 0};
    EXPECT_EQ(wide(SQL_NULL_HDBC, query, SQL_NTS, nullptr, 0, nullptr), SQL_INVALID_HANDLE);
    SQLCHAR out[128];
    SQLINTEGER outLen;
    SQLRETURN rc = fn(SQL_NULL_HDBC, (SQLCHAR*)"SELECT 1", SQL_NTS,
                      out, sizeof(out), &outLen);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLEndTranNullDbc)
{
    auto fn = getDriverFunc<SQLEndTran_t>("SQLEndTran");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_HANDLE_DBC, SQL_NULL_HDBC, SQL_COMMIT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLBrowseConnectNullDbc)
{
    auto fn = getDriverFunc<SQLBrowseConnect_t>("SQLBrowseConnect");
    if (!fn) return;
    SQLCHAR outStr[256];
    SQLSMALLINT outLen;
    SQLRETURN rc = fn(SQL_NULL_HDBC, (SQLCHAR*)"DSN=test", SQL_NTS,
                      outStr, sizeof(outStr), &outLen);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// Environment handle (HENV) entry points with NULL
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLGetEnvAttrNullEnv)
{
    auto fn = getDriverFunc<SQLGetEnvAttr_t>("SQLGetEnvAttr");
    if (!fn) return;
    SQLINTEGER value;
    SQLRETURN rc = fn(SQL_NULL_HENV, SQL_ATTR_ODBC_VERSION,
                      &value, sizeof(value), nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetEnvAttrNullEnv)
{
    auto fn = getDriverFunc<SQLSetEnvAttr_t>("SQLSetEnvAttr");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HENV, SQL_ATTR_ODBC_VERSION,
                      (SQLPOINTER)SQL_OV_ODBC3, 0);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLEndTranNullEnv)
{
    auto fn = getDriverFunc<SQLEndTran_t>("SQLEndTran");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_HANDLE_ENV, SQL_NULL_HENV, SQL_COMMIT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// Descriptor handle (HDESC) entry points with NULL — Issue C-1
// ---------------------------------------------------------------------------

// Allocate real driver handles. Driver Manager handles cannot be passed to exports.
// Call exports directly so the Driver Manager cannot translate 2.x type codes.
TEST_F(NullHandleTests, InterleavedTypeInfoByOdbcVersion) {
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto release = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
    auto set = getDriverFunc<SQLSetEnvAttr_t>("SQLSetEnvAttr");
    auto connect = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    auto info = getDriverFunc<SQLGetTypeInfo_t>("SQLGetTypeInfo");
    auto fetch = getDriverFunc<SQLFetch_t>("SQLFetch");
    auto get = getDriverFunc<SQLGetData_t>("SQLGetData");
    auto close = getDriverFunc<SQLFreeStmt_t>("SQLFreeStmt");
    ASSERT_TRUE(alloc && release && set && connect && disconnect && info && fetch && get && close);
    const char* cs = std::getenv("FIREBIRD_ODBC_CONNECTION");
    ASSERT_NE(cs, nullptr);
    struct Session {
        SQLFreeHandle_t freeHandle;
        SQLDisconnect_t disconnect;
        SQLHENV env = nullptr;
        SQLHDBC dbc = nullptr;
        SQLHSTMT stmt = nullptr;
        std::vector<SQLSMALLINT> codes;
        ~Session() {
            if (stmt) freeHandle(SQL_HANDLE_STMT, stmt);
            if (dbc) { disconnect(dbc); freeHandle(SQL_HANDLE_DBC, dbc); }
            if (env) freeHandle(SQL_HANDLE_ENV, env);
        }
    } sessions[] = {{release, disconnect}, {release, disconnect}, {release, disconnect}};
    const SQLINTEGER versions[] = {SQL_OV_ODBC2, SQL_OV_ODBC3, SQL_OV_ODBC3_80};
    for (int i = 0; i < 3; ++i) {
        auto& s = sessions[i];
        ASSERT_EQ(alloc(SQL_HANDLE_ENV, nullptr, &s.env), SQL_SUCCESS);
        ASSERT_EQ(set(s.env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)(uintptr_t)versions[i], 0), SQL_SUCCESS);
        ASSERT_EQ(alloc(SQL_HANDLE_DBC, s.env, &s.dbc), SQL_SUCCESS);
        SQLCHAR out[1024] = {};
        ASSERT_TRUE(SQL_SUCCEEDED(connect(s.dbc, nullptr, (SQLCHAR*)cs, SQL_NTS, out,
                                          sizeof(out), nullptr, SQL_DRIVER_NOPROMPT)));
        ASSERT_EQ(alloc(SQL_HANDLE_STMT, s.dbc, &s.stmt), SQL_SUCCESS);
        ASSERT_EQ(info(s.stmt, SQL_ALL_TYPES), SQL_SUCCESS);
    }
    for (int i = 0; i < 3; ++i) {
        auto& s = sessions[i];
        SQLRETURN rc;
        SQLSMALLINT code = 0;
        SQLLEN len = 0;
        while ((rc = fetch(s.stmt)) == SQL_SUCCESS) {
            ASSERT_EQ(get(s.stmt, 2, SQL_C_SSHORT, &code, sizeof(code), &len), SQL_SUCCESS);
            s.codes.push_back(code);
        }
        ASSERT_EQ(rc, SQL_NO_DATA);
        ASSERT_TRUE(std::is_sorted(s.codes.begin(), s.codes.end()));
        for (int k = 0; k < 3; ++k) {
            EXPECT_EQ(std::count(s.codes.begin(), s.codes.end(), SQL_DATE + k), i == 0 ? 1 : 0);
            EXPECT_EQ(std::count(s.codes.begin(), s.codes.end(), SQL_TYPE_DATE + k), i == 0 ? 0 : 1);
        }
        ASSERT_EQ(close(s.stmt, SQL_CLOSE), SQL_SUCCESS);
        for (auto filter : s.codes) {
            ASSERT_EQ(info(s.stmt, filter), SQL_SUCCESS);
            int count = 0;
            while ((rc = fetch(s.stmt)) == SQL_SUCCESS) {
                ASSERT_EQ(get(s.stmt, 2, SQL_C_SSHORT, &code, sizeof(code), &len), SQL_SUCCESS);
                EXPECT_EQ(code, filter);
                ++count;
            }
            ASSERT_EQ(rc, SQL_NO_DATA);
            EXPECT_EQ(count, std::count(s.codes.begin(), s.codes.end(), filter));
            ASSERT_EQ(close(s.stmt, SQL_CLOSE), SQL_SUCCESS);
        }
    }
    EXPECT_EQ(sessions[1].codes, sessions[2].codes);
}

class DirectDriverTest : public NullHandleTests {
protected:
    SQLHENV env = nullptr;
    SQLHDBC dbc = nullptr;
    SQLHDESC desc = nullptr;
    SQLFreeHandle_t release = nullptr;
    SQLCopyDesc_t copy = nullptr;

    void SetUp() override {
        auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
        release = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
        copy = getDriverFunc<SQLCopyDesc_t>("SQLCopyDesc");
        auto set = getDriverFunc<SQLSetEnvAttr_t>("SQLSetEnvAttr");
        ASSERT_TRUE(alloc && release && copy && set);
        ASSERT_EQ(alloc(SQL_HANDLE_ENV, nullptr, &env), SQL_SUCCESS);
        ASSERT_EQ(set(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0), SQL_SUCCESS);
        ASSERT_EQ(alloc(SQL_HANDLE_DBC, env, &dbc), SQL_SUCCESS);
    }

    void TearDown() override {
        if (desc) release(SQL_HANDLE_DESC, desc);
        if (dbc) release(SQL_HANDLE_DBC, dbc);
        if (env) release(SQL_HANDLE_ENV, env);
    }

    void CheckState(const char* expected) {
        auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
        ASSERT_NE(diag, nullptr);
        SQLCHAR state[6] = {}, message[512] = {};
        SQLINTEGER code = 0;
        SQLSMALLINT length = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(diag(SQL_HANDLE_DBC, dbc, 1, state, &code, message,
                                      sizeof(message), &length)));
        EXPECT_STREQ((char*)state, expected);
    }

    void Connect() {
        const char* connection = std::getenv("FIREBIRD_ODBC_CONNECTION");
        ASSERT_NE(connection, nullptr);
        auto connect = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
        ASSERT_NE(connect, nullptr);
        SQLCHAR out[1024] = {};
        SQLSMALLINT length = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(connect(dbc, nullptr, (SQLCHAR*)connection, SQL_NTS,
                                           out, sizeof(out), &length, SQL_DRIVER_NOPROMPT)));
    }
};

TEST_F(DirectDriverTest, SQLCopyDescNullSource) {
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    ASSERT_EQ(alloc(SQL_HANDLE_DESC, dbc, &desc), SQL_SUCCESS);
    EXPECT_EQ(copy(nullptr, desc), SQL_INVALID_HANDLE);
}

TEST_F(DirectDriverTest, SQLCopyDescNullTarget) {
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    ASSERT_EQ(alloc(SQL_HANDLE_DESC, dbc, &desc), SQL_SUCCESS);
    EXPECT_EQ(copy(desc, nullptr), SQL_INVALID_HANDLE);
}

TEST_F(DirectDriverTest, DriverVersionValidation) {
    auto set = getDriverFunc<SQLSetEnvAttr_t>("SQLSetEnvAttr");
    auto get = getDriverFunc<SQLGetEnvAttr_t>("SQLGetEnvAttr");
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    ASSERT_TRUE(set && get && alloc);
    SQLHENV other = nullptr;
    ASSERT_EQ(alloc(SQL_HANDLE_ENV, nullptr, &other), SQL_SUCCESS);
    EXPECT_EQ(set(other, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC2, 0), SQL_SUCCESS);
    EXPECT_EQ(set(other, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)999, 0), SQL_ERROR);
    SQLINTEGER version = 0;
    EXPECT_EQ(get(other, SQL_ATTR_ODBC_VERSION, &version, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(version, SQL_OV_ODBC2);
    release(SQL_HANDLE_ENV, other);
}

class DiagnosticRecordTest : public DirectDriverTest {
protected:
    SQLGetDiagRec_t rec = nullptr;
    decltype(&SQLGetDiagRecW) wide = nullptr;
    SQLGetDiagField_t field = nullptr;
    void SetUp() override {
        ASSERT_NO_FATAL_FAILURE(DirectDriverTest::SetUp());
        auto browse = getDriverFunc<SQLBrowseConnect_t>("SQLBrowseConnect");
        rec = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
        wide = getDriverFunc<decltype(&SQLGetDiagRecW)>("SQLGetDiagRecW");
        field = getDriverFunc<SQLGetDiagField_t>("SQLGetDiagFieldW");
        ASSERT_TRUE(browse && rec && wide && field);
        ASSERT_EQ(browse(dbc, nullptr, 0, nullptr, 0, nullptr), SQL_ERROR);
        CheckState("HY009");
    }
};

TEST_F(DiagnosticRecordTest, WideProbeTruncateAndReread) {
    SQLSMALLINT n = 0, actual = 0;
    SQLWCHAR state[7] = {};
    state[6] = 99;
    ASSERT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, nullptr, 0, &n), SQL_SUCCESS);
    ASSERT_GT(n, 1);
    std::vector<SQLWCHAR> out(n + 2, 99);
    EXPECT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, state, nullptr, out.data(), n, &actual), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(actual, n);
    EXPECT_EQ(out[n - 1], 0);
    EXPECT_EQ(out[n], 99);
    EXPECT_EQ(state[6], 99);
    constexpr auto expected = sqlWide(u"HY009");
    EXPECT_TRUE(std::equal(expected.begin(), expected.end(), state));
    EXPECT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, out.data(), n + 1, &actual), SQL_SUCCESS);
    EXPECT_EQ(actual, n);
    EXPECT_EQ(out[n], 0);
    EXPECT_NE(out[n - 1], 0);
    EXPECT_EQ(out[n + 1], 99);
    CheckState("HY009");
}

TEST_F(DiagnosticRecordTest, MinimalBuffersAndMissingRecord) {
    SQLCHAR out[] = {11, 12};
    SQLWCHAR w[] = {11, 12};
    EXPECT_EQ(rec(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, out, 0, nullptr), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(out[0], 11);
    EXPECT_EQ(rec(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, out, 1, nullptr), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(out[0], 0);
    EXPECT_EQ(out[1], 12);
    EXPECT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, w, 1, nullptr), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(w[0], 0);
    EXPECT_EQ(w[1], 12);
    EXPECT_EQ(rec(SQL_HANDLE_DBC, dbc, 2, nullptr, nullptr, nullptr, 0, nullptr), SQL_NO_DATA);
    EXPECT_EQ(wide(SQL_HANDLE_DBC, dbc, 2, nullptr, nullptr, nullptr, 0, nullptr), SQL_NO_DATA);
}

TEST_F(DiagnosticRecordTest, InvalidRequestsPreserveOriginalRecord) {
    EXPECT_EQ(rec(SQL_HANDLE_DBC, dbc, 0, nullptr, nullptr, nullptr, 0, nullptr), SQL_ERROR);
    EXPECT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, nullptr, -1, nullptr), SQL_ERROR);
    EXPECT_EQ(wide(SQL_HANDLE_STMT, dbc, 1, nullptr, nullptr, nullptr, 0, nullptr), SQL_INVALID_HANDLE);
    EXPECT_EQ(field(SQL_HANDLE_DBC, dbc, 0, SQL_DIAG_SQLSTATE, nullptr, 0, nullptr), SQL_ERROR);
    EXPECT_EQ(field(SQL_HANDLE_DBC, dbc, 1, SQL_DIAG_MESSAGE_TEXT, nullptr, -1, nullptr), SQL_ERROR);
    CheckState("HY009");
}

TEST_F(DiagnosticRecordTest, FieldBytesAndNumericHeaders) {
    SQLINTEGER count = -1;
    SQLSMALLINT bytes = 0, chars = 0;
    EXPECT_EQ(field(SQL_HANDLE_DBC, dbc, 0, SQL_DIAG_NUMBER, nullptr, 0, nullptr), SQL_SUCCESS);
    ASSERT_EQ(field(SQL_HANDLE_DBC, dbc, 0, SQL_DIAG_NUMBER, &count, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(count, 1);
    ASSERT_EQ(field(SQL_HANDLE_DBC, dbc, 1, SQL_DIAG_MESSAGE_TEXT, nullptr, 0, &bytes), SQL_SUCCESS);
    ASSERT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, nullptr, 0, &chars), SQL_SUCCESS);
    EXPECT_EQ(bytes, chars * sizeof(SQLWCHAR));
    SQLWCHAR out[] = {99, 99, 99};
    EXPECT_EQ(field(SQL_HANDLE_DBC, dbc, 1, SQL_DIAG_SQLSTATE, out, 4, &bytes), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(bytes, 10);
    EXPECT_EQ(out[0], 'H');
    EXPECT_EQ(out[1], 0);
    EXPECT_EQ(out[2], 99);
}

TEST_F(DiagnosticRecordTest, LegacyWideErrorConsumesOneRecord) {
    auto legacy = getDriverFunc<decltype(&SQLErrorW)>("SQLErrorW");
    ASSERT_NE(legacy, nullptr);
    SQLWCHAR out[] = {99, 99};
    EXPECT_EQ(legacy(nullptr, dbc, nullptr, nullptr, nullptr, out, 1, nullptr), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(out[0], 0);
    EXPECT_EQ(out[1], 99);
    EXPECT_EQ(wide(SQL_HANDLE_DBC, dbc, 1, nullptr, nullptr, nullptr, 0, nullptr), SQL_NO_DATA);
}

TEST_F(DirectDriverTest, EngineDiagnosticUtf8AndRowWidth) {
    ASSERT_NO_FATAL_FAILURE(Connect());
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto exec = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
    auto wide = getDriverFunc<decltype(&SQLGetDiagRecW)>("SQLGetDiagRecW");
    auto field = getDriverFunc<SQLGetDiagField_t>("SQLGetDiagFieldW");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    ASSERT_TRUE(alloc && exec && wide && field && disconnect);
    SQLHSTMT stmt = nullptr;
    ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);
    SQLCHAR query[] = "SELECT \"caf\xc3\xa9\" FROM RDB$DATABASE";
    EXPECT_EQ(exec(stmt, query, SQL_NTS), SQL_ERROR);
    SQLLEN row = 0;
    EXPECT_EQ(field(SQL_HANDLE_STMT, stmt, 1, SQL_DIAG_ROW_NUMBER, &row, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(row, SQL_NO_ROW_NUMBER);
    SQLWCHAR text[1024] = {};
    SQLSMALLINT chars = 0, bytes = 0;
    EXPECT_EQ(wide(SQL_HANDLE_STMT, stmt, 1, nullptr, nullptr, text, 1024, &chars), SQL_SUCCESS);
    const std::u16string message(text, std::find(text, text + 1024, 0));
    EXPECT_NE(message.find(u"caf\u00e9"), std::u16string::npos);
    EXPECT_EQ(chars, message.size());
    EXPECT_EQ(field(SQL_HANDLE_STMT, stmt, 1, SQL_DIAG_MESSAGE_TEXT, nullptr, 0, &bytes), SQL_SUCCESS);
    EXPECT_EQ(bytes, chars * sizeof(SQLWCHAR));
    EXPECT_EQ(release(SQL_HANDLE_STMT, stmt), SQL_SUCCESS);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

class StatementTextTest : public DirectDriverTest {
protected:
    SQLHSTMT stmt = nullptr;
    decltype(&SQLPrepareW) prepare = nullptr;
    decltype(&SQLExecDirectW) direct = nullptr;
    void SetUp() override {
        ASSERT_NO_FATAL_FAILURE(DirectDriverTest::SetUp());
        ASSERT_NO_FATAL_FAILURE(Connect());
        auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
        prepare = getDriverFunc<decltype(prepare)>("SQLPrepareW");
        direct = getDriverFunc<decltype(direct)>("SQLExecDirectW");
        ASSERT_TRUE(alloc && prepare && direct);
        ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);
    }
    void TearDown() override {
        if (stmt) release(SQL_HANDLE_STMT, stmt);
        auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
        if (disconnect && dbc) disconnect(dbc);
        DirectDriverTest::TearDown();
    }
    void State(const char* expected) {
        auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
        ASSERT_TRUE(diag);
        SQLCHAR state[6] = {};
        ASSERT_EQ(diag(SQL_HANDLE_STMT, stmt, 1, state, nullptr, nullptr, 0, nullptr), SQL_SUCCESS);
        EXPECT_STREQ((char*)state, expected);
    }
};

TEST_F(StatementTextTest, RejectInvalidLengthsAndNullText) {
    auto text = sqlWide(u"SELECT 1 FROM RDB$DATABASE");
    for (auto call : {prepare, direct}) {
        EXPECT_EQ(call(stmt, nullptr, SQL_NTS), SQL_ERROR);
        State("HY009");
        EXPECT_EQ(call(stmt, text.data(), 0), SQL_ERROR);
        State("HY090");
        EXPECT_EQ(call(stmt, text.data(), -2), SQL_ERROR);
        State("HY090");
    }
    auto narrow = getDriverFunc<SQLPrepare_t>("SQLPrepare");
    auto exec = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
    ASSERT_TRUE(narrow && exec);
    for (auto call : {narrow, exec}) {
        EXPECT_EQ(call(stmt, nullptr, SQL_NTS), SQL_ERROR);
        State("HY009");
        EXPECT_EQ(call(stmt, (SQLCHAR*)"SELECT 1 FROM RDB$DATABASE", -2), SQL_ERROR);
        State("HY090");
    }
}

TEST_F(StatementTextTest, ReadOnlyExplicitPrefix) {
    static constexpr auto query = sqlWide(u"SELECT 42 FROM RDB$DATABASE!ignored");
    const SQLINTEGER n = (SQLINTEGER)(std::find(query.begin(), query.end(), '!') - query.begin());
    auto execute = getDriverFunc<SQLExecute_t>("SQLExecute");
    auto fetch = getDriverFunc<SQLFetch_t>("SQLFetch");
    auto get = getDriverFunc<SQLGetData_t>("SQLGetData");
    auto close = getDriverFunc<SQLFreeStmt_t>("SQLFreeStmt");
    ASSERT_TRUE(execute && fetch && get && close);
    for (auto call : {prepare, direct}) {
        ASSERT_EQ(call(stmt, const_cast<SQLWCHAR*>(query.data()), n), SQL_SUCCESS);
        if (call == prepare) ASSERT_EQ(execute(stmt), SQL_SUCCESS);
        ASSERT_EQ(fetch(stmt), SQL_SUCCESS);
        SQLINTEGER result = 0;
        SQLLEN ind = 0;
        ASSERT_EQ(get(stmt, 1, SQL_C_SLONG, &result, sizeof(result), &ind), SQL_SUCCESS);
        EXPECT_EQ(result, 42);
        ASSERT_EQ(close(stmt, SQL_CLOSE), SQL_SUCCESS);
    }
}

TEST_F(StatementTextTest, ExplicitUnicodeRoundTrip) {
    auto query = sqlWide(u"SELECT 'caf\u00e9 \U0001f30d' FROM RDB$DATABASE");
    auto fetch = getDriverFunc<SQLFetch_t>("SQLFetch");
    auto get = getDriverFunc<SQLGetData_t>("SQLGetData");
    ASSERT_TRUE(fetch && get);
    ASSERT_EQ(direct(stmt, query.data(), static_cast<SQLINTEGER>(query.size() - 1)), SQL_SUCCESS);
    ASSERT_EQ(fetch(stmt), SQL_SUCCESS);
    SQLCHAR result[32] = {};
    SQLLEN ind = 0;
    ASSERT_EQ(get(stmt, 1, SQL_C_CHAR, result, sizeof(result), &ind), SQL_SUCCESS);
    EXPECT_STREQ((char*)result, "caf\xc3\xa9 \xf0\x9f\x8c\x8d");
    EXPECT_EQ(ind, 10);
}

TEST_F(StatementTextTest, FixedUtf8ChunksKeepPaddingAndWholeCharacters) {
    auto query = sqlWide(u"SELECT CAST('caf\u00e9 \U0001f30d' AS CHAR(8) CHARACTER SET UTF8) FROM RDB$DATABASE");
    auto fetch = getDriverFunc<SQLFetch_t>("SQLFetch");
    auto get = getDriverFunc<SQLGetData_t>("SQLGetData");
    ASSERT_TRUE(fetch && get);
    ASSERT_EQ(direct(stmt, query.data(), SQL_NTS), SQL_SUCCESS);
    ASSERT_EQ(fetch(stmt), SQL_SUCCESS);
    SQLCHAR out[9] = {};
    SQLLEN ind = 0;
    ASSERT_EQ(get(stmt, 1, SQL_C_CHAR, out, sizeof(out), &ind), SQL_SUCCESS_WITH_INFO);
    State("01004");
    EXPECT_STREQ((char*)out, "caf\xc3\xa9 ");
    EXPECT_EQ(ind, 12);
    ASSERT_EQ(get(stmt, 1, SQL_C_CHAR, out, sizeof(out), &ind), SQL_SUCCESS);
    EXPECT_STREQ((char*)out, "\xf0\x9f\x8c\x8d  ");
    EXPECT_EQ(ind, 6);
    EXPECT_EQ(get(stmt, 1, SQL_C_CHAR, out, sizeof(out), &ind), SQL_NO_DATA);
}

TEST_F(StatementTextTest, IncompletePairRejectedBeforeExecution) {
    auto query = sqlWide(u"SELECT 42 FROM RDB$DATABASE\U0001f30d");
    for (auto call : {prepare, direct}) {
        EXPECT_EQ(call(stmt, query.data(), static_cast<SQLINTEGER>(query.size() - 1) - 1), SQL_ERROR);
        State("22018");
    }
}

TEST_F(DirectDriverTest, WideAttributeRejectsPartialUnit) {
    auto attr = getDriverFunc<decltype(&SQLSetConnectAttrW)>("SQLSetConnectAttrW");
    ASSERT_TRUE(attr);
    auto value = sqlWide(u"abc");
    EXPECT_EQ(attr(dbc, SQL_ATTR_CURRENT_CATALOG, value.data(), 3), SQL_ERROR);
    CheckState("HY090");
}

TEST_F(DirectDriverTest, InvalidConnectionArguments) {
    auto connect = getDriverFunc<SQLConnect_t>("SQLConnect");
    auto driver = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
    auto browse = getDriverFunc<SQLBrowseConnect_t>("SQLBrowseConnect");
    ASSERT_TRUE(connect && driver && browse);
    SQLCHAR text[] = "DSN=test";
    ASSERT_EQ(connect(dbc, text, SQL_NTS, text, -2, nullptr, 0), SQL_ERROR);
    CheckState("HY090");
    ASSERT_EQ(driver(dbc, nullptr, text, SQL_NTS, nullptr, -1, nullptr, SQL_DRIVER_NOPROMPT), SQL_ERROR);
    CheckState("HY090");
    ASSERT_EQ(driver(dbc, nullptr, text, SQL_NTS, nullptr, 0, nullptr, 999), SQL_ERROR);
    CheckState("HY110");
    ASSERT_EQ(browse(dbc, nullptr, 0, nullptr, 0, nullptr), SQL_ERROR);
    CheckState("HY009");
    std::string longDsn = "DSN=" + std::string(SQL_MAX_DSN_LENGTH + 1, 'x');
    ASSERT_EQ(browse(dbc, (SQLCHAR*)longDsn.data(), SQL_NTS, nullptr, 0, nullptr), SQL_ERROR);
    CheckState("IM010");
}

TEST_F(DirectDriverTest, BrowseBoundedInputAndPrompts) {
    auto browse = getDriverFunc<SQLBrowseConnect_t>("SQLBrowseConnect");
    ASSERT_NE(browse, nullptr);
    SQLCHAR bare[] = {'U', 'I', 'D'};
    ASSERT_EQ(browse(dbc, bare, sizeof(bare), nullptr, 0, nullptr), SQL_ERROR);
    CheckState("HY000");
    SQLCHAR broken[] = "ROLE={unclosed";
    ASSERT_EQ(browse(dbc, broken, SQL_NTS, nullptr, 0, nullptr), SQL_ERROR);
    CheckState("HY000");
    SQLCHAR prompt[] = "DRIVER={Example};   ";
    SQLCHAR buffer[128] = {};
    SQLSMALLINT needed = -1;
    ASSERT_EQ(browse(dbc, prompt, SQL_NTS, buffer, sizeof(buffer), &needed), SQL_NEED_DATA);
    EXPECT_STREQ((char*)buffer, "*ROLE=?;*CHARSET=?;UID=?;PWD=?");
    EXPECT_EQ(needed, (SQLSMALLINT)strlen((char*)buffer));
    SQLCHAR empty[] = {'U', 'I', 'D', '='};
    ASSERT_EQ(browse(dbc, empty, sizeof(empty), buffer, 2, &needed), SQL_NEED_DATA);
    EXPECT_EQ(needed, 8);
    EXPECT_EQ(buffer[1], 0);
    CheckState("01004");
}

TEST_F(DirectDriverTest, LongConnectionStringRoundTrip) {
    auto connect = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    const char* env = std::getenv("FIREBIRD_ODBC_CONNECTION");
    ASSERT_TRUE(connect && disconnect && env);
    const std::string marker = "{" + std::string(1300, 'x') + ";end}}name}";
    // The Linux runner supplies Driver=... while the Windows runner uses a DSN.
    // Supply exactly one DRIVER key so this tests length, not key precedence.
    std::string options(env);
    std::string key = options.substr(0, 7);
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return std::toupper(c); });
    if (key == "DRIVER=") {
        const auto end = options.find(';');
        ASSERT_NE(end, std::string::npos);
        options.erase(0, end + 1);
    }
    std::string input = "DRIVER=" + marker + ";" + options;
    std::vector<SQLCHAR> span(input.begin(), input.end());
    SQLCHAR output[4096] = {};
    SQLSMALLINT full = 0;
    ASSERT_TRUE(SQL_SUCCEEDED(connect(dbc, nullptr, span.data(), (SQLSMALLINT)span.size(),
        output, sizeof(output), &full, SQL_DRIVER_NOPROMPT)));
    EXPECT_TRUE(std::string((char*)output).find(marker) != std::string::npos);
    EXPECT_EQ(full, (SQLSMALLINT)strlen((char*)output));
    std::string folded((char*)output);
    std::transform(folded.begin(), folded.end(), folded.begin(), [](unsigned char c) { return std::toupper(c); });
    EXPECT_TRUE(folded.find("PWD=") == std::string::npos && folded.find("PASSWORD=") == std::string::npos);
    ASSERT_EQ(disconnect(dbc), SQL_SUCCESS);
    SQLSMALLINT reported = 0;
    SQLCHAR shortOutput[4] = {0, 0, 0, 99};
    ASSERT_EQ(connect(dbc, nullptr, span.data(), (SQLSMALLINT)span.size(),
        shortOutput, 3, &reported, SQL_DRIVER_NOPROMPT), SQL_SUCCESS_WITH_INFO);
    CheckState("01004");
    EXPECT_EQ(reported, full);
    EXPECT_EQ(shortOutput[2], 0);
    EXPECT_EQ(shortOutput[3], 99);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

TEST_F(DirectDriverTest, WideBrowseCountsCharacters) {
    using BrowseW = SQLRETURN (SQL_API*)(SQLHDBC, SQLWCHAR*, SQLSMALLINT, SQLWCHAR*, SQLSMALLINT, SQLSMALLINT*);
    auto browse = getDriverFunc<BrowseW>("SQLBrowseConnectW");
    ASSERT_NE(browse, nullptr);
    SQLWCHAR input[] = {'U', 'I', 'D', '=', 'a'};
    SQLWCHAR output[4] = {0, 0, 0, 77};
    SQLSMALLINT needed = -1;
    ASSERT_EQ(browse(dbc, input, -2, output, 3, &needed), SQL_ERROR);
    CheckState("HY090");
    ASSERT_EQ(browse(dbc, input, 5, output, 3, &needed), SQL_NEED_DATA);
    CheckState("01004");
    EXPECT_EQ(needed, 8);
    EXPECT_EQ(output[0], 'D');
    EXPECT_EQ(output[1], 'B');
    EXPECT_EQ(output[2], 0);
    EXPECT_EQ(output[3], 77);
}

TEST_F(DirectDriverTest, WideConnectionLengthOnlyAndTruncation) {
    using ConnectW = SQLRETURN (SQL_API*)(SQLHDBC, SQLHWND, SQLWCHAR*, SQLSMALLINT, SQLWCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLUSMALLINT);
    auto connect = getDriverFunc<ConnectW>("SQLDriverConnectW");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    const char* env = std::getenv("FIREBIRD_ODBC_CONNECTION");
    ASSERT_TRUE(connect && disconnect && env);
    std::vector<SQLWCHAR> input(env, env + strlen(env));
    SQLSMALLINT required = 0, reported = 0;
    ASSERT_TRUE(SQL_SUCCEEDED(connect(dbc, nullptr, input.data(), (SQLSMALLINT)input.size(),
        nullptr, 0, &required, SQL_DRIVER_NOPROMPT)));
    EXPECT_GT(required, 3);
    ASSERT_EQ(disconnect(dbc), SQL_SUCCESS);
    SQLWCHAR shortOutput[4] = {0, 0, 0, 88};
    ASSERT_EQ(connect(dbc, nullptr, input.data(), (SQLSMALLINT)input.size(),
        shortOutput, 3, &reported, SQL_DRIVER_NOPROMPT), SQL_SUCCESS_WITH_INFO);
    CheckState("01004");
    EXPECT_EQ(reported, required);
    EXPECT_EQ(shortOutput[2], 0);
    EXPECT_EQ(shortOutput[3], 88);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

TEST_F(DirectDriverTest, BrowseCompletedStringOmitsPassword) {
    auto browse = getDriverFunc<SQLBrowseConnect_t>("SQLBrowseConnect");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    const char* env = std::getenv("FIREBIRD_ODBC_CONNECTION");
    ASSERT_TRUE(browse && disconnect && env);
    SQLCHAR output[2048] = {};
    SQLSMALLINT needed = 0;
    ASSERT_TRUE(SQL_SUCCEEDED(browse(dbc, (SQLCHAR*)env, SQL_NTS, output, sizeof(output), &needed)));
    EXPECT_EQ(needed, (SQLSMALLINT)strlen((char*)output));
    EXPECT_TRUE(strstr((char*)output, "DBNAME=") != nullptr);
    EXPECT_TRUE(strstr((char*)output, "PWD=") == nullptr);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

#ifdef _WIN32
TEST_F(DirectDriverTest, SavedFileOmitsCredentialsAndDoesNotCarryOver) {
    auto connect = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    const char* env = std::getenv("FIREBIRD_ODBC_CONNECTION");
    ASSERT_TRUE(connect && disconnect && env);
    char dir[MAX_PATH] = {};
    DWORD size = GetTempPathA(MAX_PATH, dir);
    ASSERT_TRUE(size && size < MAX_PATH);
    const std::string path = std::string(dir) + "FBOdbc-" + std::to_string(GetCurrentProcessId())
                           + "-" + std::to_string(GetTickCount64()) + ".dsn";
    HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_TEMPORARY, nullptr);
    ASSERT_NE(file, INVALID_HANDLE_VALUE);
    CloseHandle(file);
    struct Cleanup {
        const std::string& path;
        ~Cleanup() { DeleteFileA(path.c_str()); }
    } cleanup{path};
    for (const char* key : {"Password", "PWD"})
        ASSERT_TRUE(WritePrivateProfileStringA("ODBC", key, "old-test-value", path.c_str()));
    std::string input = std::string(env) + ";SAVEDSN={" + path + "};";
    ASSERT_TRUE(SQL_SUCCEEDED(connect(dbc, nullptr, (SQLCHAR*)input.c_str(), SQL_NTS,
                                      nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)));
    ASSERT_EQ(disconnect(dbc), SQL_SUCCESS);
    char field[256] = {};
    ASSERT_GT(GetPrivateProfileStringA("ODBC", "Driver", "", field, sizeof(field), path.c_str()), 0u);
    for (const char* key : {"Password", "PWD"})
        EXPECT_EQ(GetPrivateProfileStringA("ODBC", key, "", field, sizeof(field), path.c_str()), 0u);
    ASSERT_TRUE(WritePrivateProfileStringA("ODBC", "Driver", "unchanged", path.c_str()));
    ASSERT_TRUE(SQL_SUCCEEDED(connect(dbc, nullptr, (SQLCHAR*)env, SQL_NTS,
                                      nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)));
    ASSERT_EQ(disconnect(dbc), SQL_SUCCESS);
    GetPrivateProfileStringA("ODBC", "Driver", "", field, sizeof(field), path.c_str());
    EXPECT_STREQ(field, "unchanged");
}
#endif

#ifdef _WIN32
TEST_F(DirectDriverTest, CreateDatabaseWithQuotedPath) {
    const char* base = std::getenv("FIREBIRD_ODBC_CREATE_TEST");
    if (!base) GTEST_SKIP() << "Requires an isolated creation path supplied by run_isolated_audit.py";
    auto connect = getDriverFunc<SQLDriverConnect_t>("SQLDriverConnect");
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto exec = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
    auto fetch = getDriverFunc<SQLFetch_t>("SQLFetch");
    auto get = getDriverFunc<SQLGetData_t>("SQLGetData");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    ASSERT_TRUE(connect && alloc && exec && fetch && get && disconnect);
    const auto create = [&](const char* pageSize) {
        std::string input = std::string(base) + "PageSize=" + pageSize + ";";
        return connect(dbc, nullptr, (SQLCHAR*)input.c_str(), SQL_NTS, nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT);
    };
    ASSERT_EQ(create("8192bytes"), SQL_ERROR);
    ASSERT_TRUE(SQL_SUCCEEDED(create("8192")));
    SQLHSTMT stmt = nullptr;
    ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);
    SQLCHAR query[] = "SELECT TRIM(RDB$CHARACTER_SET_NAME), MON$PAGE_SIZE, MON$SQL_DIALECT "
                      "FROM RDB$DATABASE CROSS JOIN MON$DATABASE";
    ASSERT_EQ(exec(stmt, query, SQL_NTS), SQL_SUCCESS);
    ASSERT_EQ(fetch(stmt), SQL_SUCCESS);
    SQLCHAR charset[32] = {};
    SQLLEN length = 0;
    SQLINTEGER size = 0, dialect = 0;
    ASSERT_EQ(get(stmt, 1, SQL_C_CHAR, charset, sizeof(charset), &length), SQL_SUCCESS);
    ASSERT_EQ(get(stmt, 2, SQL_C_SLONG, &size, sizeof(size), &length), SQL_SUCCESS);
    ASSERT_EQ(get(stmt, 3, SQL_C_SLONG, &dialect, sizeof(dialect), &length), SQL_SUCCESS);
    EXPECT_STREQ((char*)charset, "UTF8");
    EXPECT_EQ(size, 8192);
    EXPECT_EQ(dialect, 3);
    EXPECT_EQ(release(SQL_HANDLE_STMT, stmt), SQL_SUCCESS);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}
#endif

TEST_F(DirectDriverTest, PutDataStateAndLengthDiagnostics) {
    ASSERT_NO_FATAL_FAILURE(Connect());
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto prepare = getDriverFunc<SQLPrepare_t>("SQLPrepare");
    auto bind = getDriverFunc<SQLBindParameter_t>("SQLBindParameter");
    auto execute = getDriverFunc<SQLExecute_t>("SQLExecute");
    auto param = getDriverFunc<SQLParamData_t>("SQLParamData");
    auto put = getDriverFunc<SQLPutData_t>("SQLPutData");
    auto cancel = getDriverFunc<SQLCancel_t>("SQLCancel");
    auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    ASSERT_TRUE(alloc && prepare && bind && execute && param && put && cancel && diag && disconnect);
    SQLHSTMT stmt = nullptr;
    ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);
    auto state = [&](const char* expected) {
        SQLCHAR code[6] = {}, message[256] = {};
        SQLINTEGER native = 0;
        SQLSMALLINT length = 0;
        ASSERT_EQ(diag(SQL_HANDLE_STMT, stmt, 1, code, &native, message, sizeof(message), &length), SQL_SUCCESS);
        EXPECT_STREQ((char*)code, expected);
    };
    SQLLEN marker = SQL_DATA_AT_EXEC;
    SQLWCHAR chunk[] = {'A'};
    EXPECT_EQ(put(stmt, chunk, sizeof(chunk)), SQL_ERROR);
    state("HY010");
    ASSERT_EQ(prepare(stmt, (SQLCHAR*)"SELECT CAST(? AS VARCHAR(20)) FROM RDB$DATABASE", SQL_NTS), SQL_SUCCESS);
    ASSERT_EQ(bind(stmt, 1, SQL_PARAM_INPUT, SQL_C_WCHAR, SQL_WVARCHAR, 20, 0, &marker, 0, &marker), SQL_SUCCESS);
    ASSERT_EQ(execute(stmt), SQL_NEED_DATA);
    EXPECT_EQ(put(stmt, chunk, sizeof(chunk)), SQL_ERROR);
    state("HY010");
    ASSERT_EQ(param(stmt, nullptr), SQL_NEED_DATA);
    EXPECT_EQ(put(stmt, nullptr, sizeof(chunk)), SQL_ERROR);
    state("HY009");
    EXPECT_EQ(put(stmt, chunk, 1), SQL_ERROR);
    state("HY090");
    EXPECT_EQ(put(stmt, chunk, -10), SQL_ERROR);
    state("HY090");
    ASSERT_EQ(put(stmt, chunk, sizeof(chunk)), SQL_SUCCESS);
    EXPECT_EQ(put(stmt, nullptr, SQL_NULL_DATA), SQL_ERROR);
    state("HY020");
    EXPECT_EQ(marker, SQL_DATA_AT_EXEC);
    ASSERT_EQ(cancel(stmt), SQL_SUCCESS);
    EXPECT_EQ(param(stmt, nullptr), SQL_ERROR);
    state("HY010");
    ASSERT_EQ(execute(stmt), SQL_NEED_DATA);
    SQLPOINTER requested = nullptr;
    ASSERT_EQ(param(stmt, &requested), SQL_NEED_DATA);
    EXPECT_EQ(requested, &marker);
    ASSERT_EQ(put(stmt, chunk, sizeof(chunk)), SQL_SUCCESS);
    ASSERT_EQ(param(stmt, nullptr), SQL_SUCCESS);
    EXPECT_EQ(put(stmt, chunk, sizeof(chunk)), SQL_ERROR);
    state("HY010");
    EXPECT_EQ(release(SQL_HANDLE_STMT, stmt), SQL_SUCCESS);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

class StringHelpersTest : public DirectDriverTest {
protected:
    SQLHSTMT stmt = nullptr;
    SQLDescribeCol_t describeCol = nullptr;
    SQLColAttribute_t colAttribute = nullptr;
    SQLDisconnect_t disconnect = nullptr;
    static const char* const kColumnName;
    static constexpr SQLSMALLINT kColumnLength = 8; // "COL_NAME"

    void SetUp() override {
        ASSERT_NO_FATAL_FAILURE(DirectDriverTest::SetUp());
        ASSERT_NO_FATAL_FAILURE(Connect());
        auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
        auto exec = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
        describeCol = getDriverFunc<SQLDescribeCol_t>("SQLDescribeCol");
        colAttribute = getDriverFunc<SQLColAttribute_t>("SQLColAttribute");
        disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
        ASSERT_TRUE(alloc && exec && describeCol && colAttribute && disconnect);
        ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);
        ASSERT_EQ(exec(stmt, (SQLCHAR*)"SELECT 1 AS COL_NAME FROM RDB$DATABASE", SQL_NTS), SQL_SUCCESS);
    }

    void TearDown() override {
        if (stmt) {
            release(SQL_HANDLE_STMT, stmt);
            stmt = nullptr;
        }
        if (disconnect && dbc) disconnect(dbc);
        DirectDriverTest::TearDown();
    }

    void ExpectState(const char* expected) {
        auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
        ASSERT_NE(diag, nullptr);
        SQLCHAR state[6] = {};
        ASSERT_EQ(diag(SQL_HANDLE_STMT, stmt, 1, state, nullptr, nullptr, 0, nullptr), SQL_SUCCESS);
        EXPECT_STREQ((char*)state, expected);
    }

    void ExpectNoDiagnostic() {
        auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
        ASSERT_NE(diag, nullptr);
        SQLCHAR state[6] = {};
        SQLSMALLINT length = 0;
        EXPECT_EQ(diag(SQL_HANDLE_STMT, stmt, 1, state, nullptr, nullptr, 0, &length), SQL_NO_DATA);
    }

    static void ExpectSentinel(const SQLCHAR* buffer, size_t from, size_t to) {
        for (size_t i = from; i < to; ++i)
            EXPECT_EQ(buffer[i], 0xA5) << "sentinel byte " << i;
    }
};

const char* const StringHelpersTest::kColumnName = "COL_NAME";

TEST_F(StringHelpersTest, DescribeColNullBufferReportsLength) {
    SQLSMALLINT length = -1;
    SQLRETURN ret = describeCol(stmt, 1, nullptr, 0, &length,
                                nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS);
    ExpectNoDiagnostic();
    EXPECT_EQ(length, kColumnLength);
}

TEST_F(StringHelpersTest, DescribeColZeroSizeLeavesBufferIntact) {
    SQLCHAR buffer[4];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = describeCol(stmt, 1, buffer, 0, &length,
                                nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    ExpectSentinel(buffer, 0, sizeof(buffer));
}

TEST_F(StringHelpersTest, DescribeColOneByteBufferIsEmptyAndTruncated) {
    SQLCHAR buffer[4];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = describeCol(stmt, 1, buffer, 1, &length,
                                nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    EXPECT_EQ(buffer[0], 0);
    ExpectSentinel(buffer, 1, sizeof(buffer));
}

TEST_F(StringHelpersTest, DescribeColTruncatesAndKeepsSentinel) {
    SQLCHAR buffer[6];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = describeCol(stmt, 1, buffer, 4, &length,
                                nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    EXPECT_STREQ((char*)buffer, "COL");
    ExpectSentinel(buffer, 4, sizeof(buffer));
}

TEST_F(StringHelpersTest, DescribeColFitsWithoutWarning) {
    SQLCHAR buffer[10];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = describeCol(stmt, 1, buffer, 9, &length,
                                nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS);
    ExpectNoDiagnostic();
    EXPECT_EQ(length, kColumnLength);
    EXPECT_STREQ((char*)buffer, kColumnName);
    ExpectSentinel(buffer, 9, sizeof(buffer));
}

TEST_F(StringHelpersTest, DescribeColNegativeSizeRejected) {
    SQLCHAR buffer[4];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = describeCol(stmt, 1, buffer, -1, &length,
                                nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_ERROR);
    ExpectState("HY090");
    ExpectSentinel(buffer, 0, sizeof(buffer));

    ret = describeCol(stmt, 1, nullptr, -1, &length,
                      nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(ret, SQL_ERROR);
    ExpectState("HY090");
}

TEST_F(StringHelpersTest, ColAttributeNullBufferReportsLength) {
    SQLSMALLINT length = -1;
    SQLRETURN ret = colAttribute(stmt, 1, SQL_DESC_NAME, nullptr, 0,
                                 &length, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS);
    ExpectNoDiagnostic();
    EXPECT_EQ(length, kColumnLength);
}

TEST_F(StringHelpersTest, ColAttributeZeroSizeLeavesBufferIntact) {
    SQLCHAR buffer[4];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = colAttribute(stmt, 1, SQL_DESC_NAME, buffer, 0,
                                 &length, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    ExpectSentinel(buffer, 0, sizeof(buffer));
}

TEST_F(StringHelpersTest, ColAttributeOneByteBufferIsEmptyAndTruncated) {
    SQLCHAR buffer[4];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = colAttribute(stmt, 1, SQL_DESC_NAME, buffer, 1,
                                 &length, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    EXPECT_EQ(buffer[0], 0);
    ExpectSentinel(buffer, 1, sizeof(buffer));
}

TEST_F(StringHelpersTest, ColAttributeTruncatesAndKeepsSentinel) {
    SQLCHAR buffer[6];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = colAttribute(stmt, 1, SQL_DESC_NAME, buffer, 4,
                                 &length, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    EXPECT_STREQ((char*)buffer, "COL");
    ExpectSentinel(buffer, 4, sizeof(buffer));
}

TEST_F(StringHelpersTest, ColAttributeFitsWithoutWarning) {
    SQLCHAR buffer[10];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = colAttribute(stmt, 1, SQL_DESC_NAME, buffer, 9,
                                 &length, nullptr);
    EXPECT_EQ(ret, SQL_SUCCESS);
    ExpectNoDiagnostic();
    EXPECT_EQ(length, kColumnLength);
    EXPECT_STREQ((char*)buffer, kColumnName);
    ExpectSentinel(buffer, 9, sizeof(buffer));
}

TEST_F(StringHelpersTest, ColAttributeNegativeSizeRejected) {
    SQLCHAR buffer[4];
    memset(buffer, 0xA5, sizeof(buffer));
    SQLSMALLINT length = -1;

    SQLRETURN ret = colAttribute(stmt, 1, SQL_DESC_NAME, buffer, -1,
                                 &length, nullptr);
    EXPECT_EQ(ret, SQL_ERROR);
    ExpectState("HY090");
    ExpectSentinel(buffer, 0, sizeof(buffer));

    ret = colAttribute(stmt, 1, SQL_DESC_NAME, nullptr, -1,
                       &length, nullptr);
    EXPECT_EQ(ret, SQL_ERROR);
    ExpectState("HY090");
}

TEST_F(DirectDriverTest, TruncationLengthsAtDriverBoundary) {
    ASSERT_NO_FATAL_FAILURE(Connect());
    for (bool wide : {false, true}) {
        auto info = getDriverFunc<SQLGetInfo_t>(wide ? "SQLGetInfoW" : "SQLGetInfo");
        auto attr = getDriverFunc<SQLGetConnectAttr_t>(wide ? "SQLGetConnectAttrW" : "SQLGetConnectAttr");
        ASSERT_TRUE(info && attr);
        SQLWCHAR buffer[1024] = {};
        const int unit = wide ? sizeof(SQLWCHAR) : 1;
        SQLSMALLINT required = 0;
        ASSERT_EQ(info(dbc, SQL_DBMS_NAME, buffer, sizeof(buffer), &required), SQL_SUCCESS);
        EXPECT_EQ(required, 8 * unit);
        SQLSMALLINT reported = 0;
        EXPECT_EQ(info(dbc, SQL_DBMS_NAME, buffer, 2 * unit, &reported), SQL_SUCCESS_WITH_INFO);
        EXPECT_EQ(reported, required);
        SQLINTEGER full = 0, truncated = 0;
        ASSERT_EQ(attr(dbc, SQL_ATTR_CURRENT_CATALOG, buffer, sizeof(buffer), &full), SQL_SUCCESS);
        ASSERT_GT(full, 2 * unit);
        EXPECT_EQ(attr(dbc, SQL_ATTR_CURRENT_CATALOG, buffer, 2 * unit, &truncated), SQL_SUCCESS_WITH_INFO);
        EXPECT_EQ(truncated, full);
    }
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    ASSERT_NE(disconnect, nullptr);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

TEST_F(NullHandleTests, SQLGetDescFieldNullDesc)
{
    auto fn = getDriverFunc<SQLGetDescField_t>("SQLGetDescField");
    if (!fn) return;
    SQLINTEGER value;
    SQLINTEGER strLen;
    SQLRETURN rc = fn(SQL_NULL_HDESC, 1, SQL_DESC_COUNT,
                      &value, sizeof(value), &strLen);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetDescRecNullDesc)
{
    auto fn = getDriverFunc<SQLGetDescRec_t>("SQLGetDescRec");
    if (!fn) return;
    SQLCHAR name[128];
    SQLSMALLINT nameLen, type, subType, precision, scale, nullable;
    SQLLEN length;
    SQLRETURN rc = fn(SQL_NULL_HDESC, 1, name, sizeof(name),
                      &nameLen, &type, &subType, &length,
                      &precision, &scale, &nullable);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetDescFieldNullDesc)
{
    auto fn = getDriverFunc<SQLSetDescField_t>("SQLSetDescField");
    if (!fn) return;
    SQLINTEGER value = 0;
    SQLRETURN rc = fn(SQL_NULL_HDESC, 1, SQL_DESC_TYPE,
                      &value, sizeof(value));
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLSetDescRecNullDesc)
{
    auto fn = getDriverFunc<SQLSetDescRec_t>("SQLSetDescRec");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HDESC, 1, SQL_INTEGER, 0,
                      4, 0, 0, nullptr, nullptr, nullptr);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// SQLFreeHandle with NULL handles
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLFreeHandleNullEnv)
{
    auto fn = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_HANDLE_ENV, SQL_NULL_HENV);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeHandleNullDbc)
{
    auto fn = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_HANDLE_DBC, SQL_NULL_HDBC);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeHandleNullStmt)
{
    auto fn = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_HANDLE_STMT, SQL_NULL_HSTMT);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeHandleNullDesc)
{
    auto fn = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_HANDLE_DESC, SQL_NULL_HDESC);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeHandleInvalidType)
{
    auto fn = getDriverFunc<SQLFreeHandle_t>("SQLFreeHandle");
    if (!fn) return;
    SQLRETURN rc = fn(999, SQL_NULL_HANDLE);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// SQLAllocHandle with NULL input handles
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLAllocHandleDbc_NullEnv)
{
    auto fn = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    if (!fn) return;
    SQLHANDLE output;
    SQLRETURN rc = fn(SQL_HANDLE_DBC, SQL_NULL_HENV, &output);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLAllocHandleStmt_NullDbc)
{
    auto fn = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    if (!fn) return;
    SQLHANDLE output;
    SQLRETURN rc = fn(SQL_HANDLE_STMT, SQL_NULL_HDBC, &output);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// SQLGetDiagRec / SQLGetDiagField with NULL handles
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLGetDiagRecNullHandle)
{
    auto fn = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
    if (!fn) return;
    SQLCHAR sqlState[6];
    SQLINTEGER nativeError;
    SQLCHAR message[256];
    SQLSMALLINT msgLen;
    SQLRETURN rc = fn(SQL_HANDLE_STMT, SQL_NULL_HSTMT, 1,
                      sqlState, &nativeError, message,
                      sizeof(message), &msgLen);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLGetDiagFieldNullHandle)
{
    auto fn = getDriverFunc<SQLGetDiagField_t>("SQLGetDiagField");
    if (!fn) return;
    SQLINTEGER value;
    SQLSMALLINT strLen;
    SQLRETURN rc = fn(SQL_HANDLE_STMT, SQL_NULL_HSTMT, 0,
                      SQL_DIAG_NUMBER, &value, sizeof(value),
                      &strLen);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// ---------------------------------------------------------------------------
// Deprecated ODBC 1.0 functions with NULL handles
// ---------------------------------------------------------------------------

TEST_F(NullHandleTests, SQLAllocConnectNullEnv)
{
    auto fn = getDriverFunc<SQLAllocConnect_t>("SQLAllocConnect");
    if (!fn) return;
    SQLHDBC hDbc;
    SQLRETURN rc = fn(SQL_NULL_HENV, &hDbc);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLAllocStmtNullDbc)
{
    auto fn = getDriverFunc<SQLAllocStmt_t>("SQLAllocStmt");
    if (!fn) return;
    SQLHSTMT hStmt;
    SQLRETURN rc = fn(SQL_NULL_HDBC, &hStmt);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeConnectNullDbc)
{
    auto fn = getDriverFunc<SQLFreeConnect_t>("SQLFreeConnect");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HDBC);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

TEST_F(NullHandleTests, SQLFreeEnvNullEnv)
{
    auto fn = getDriverFunc<SQLFreeEnv_t>("SQLFreeEnv");
    if (!fn) return;
    SQLRETURN rc = fn(SQL_NULL_HENV);
    EXPECT_EQ(rc, SQL_INVALID_HANDLE);
}

// =============================================================================
// Encargo 39 — NULL output pointers, negative descriptor indices and handles
//
// The Windows Driver Manager intercepts several of these cases, so the driver
// DLL is exercised directly (GetProcAddress), bypassing the DM.
// =============================================================================

// 1. SQLGetDescRec must not dereference NULL output pointers.
TEST_F(DirectDriverTest, GetDescRecNullOutputPointers)
{
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto getRec = getDriverFunc<SQLGetDescRec_t>("SQLGetDescRec");
    auto setField = getDriverFunc<SQLSetDescField_t>("SQLSetDescField");
    ASSERT_TRUE(alloc && getRec && setField);

    // Explicit descriptor with a single record.
    ASSERT_EQ(alloc(SQL_HANDLE_DESC, dbc, &desc), SQL_SUCCESS);
    ASSERT_EQ(setField(desc, 0, SQL_DESC_COUNT, (SQLPOINTER)1, 0), SQL_SUCCESS);

    // Every optional output pointer NULL — must not crash.
    EXPECT_EQ(getRec(desc, 1, nullptr, 0, nullptr, nullptr, nullptr, nullptr,
                     nullptr, nullptr, nullptr), SQL_SUCCESS);
}

// 1b. A truncated name (01004) must still fill the remaining outputs.
TEST_F(DirectDriverTest, GetDescRecTruncationStillFillsOutputs)
{
    ASSERT_NO_FATAL_FAILURE(Connect());
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto execDirect = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
    auto getAttr = getDriverFunc<SQLGetStmtAttr_t>("SQLGetStmtAttr");
    auto getRec = getDriverFunc<SQLGetDescRec_t>("SQLGetDescRec");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    ASSERT_TRUE(alloc && execDirect && getAttr && getRec && disconnect);

    SQLHSTMT stmt = nullptr;
    ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);
    ASSERT_EQ(execDirect(stmt, (SQLCHAR*)"SELECT 1 AS A_REALLY_LONG_COLUMN_NAME FROM RDB$DATABASE",
                         SQL_NTS), SQL_SUCCESS);

    SQLHDESC ird = nullptr;
    ASSERT_EQ(getAttr(stmt, SQL_ATTR_IMP_ROW_DESC, &ird, 0, nullptr), SQL_SUCCESS);

    SQLCHAR name[4] = {};
    SQLSMALLINT nameLen = 0, type = 0, subtype = 0, precision = 0, scale = 0, nullable = 0;
    SQLLEN length = 0;
    // name buffer is too small (01004) but type/subtype/etc. must still be written.
    SQLRETURN rc = getRec(ird, 1, name, sizeof(name), &nameLen,
                          &type, &subtype, &length, &precision, &scale, &nullable);
    EXPECT_EQ(rc, SQL_SUCCESS_WITH_INFO);
    EXPECT_GT(nameLen, 3);
    EXPECT_NE(type, 0);
    EXPECT_GT(length, 0);

    release(SQL_HANDLE_STMT, stmt);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

// 2. Negative descriptor indices return SQL_ERROR with SQLSTATE 07009; header
//    fields keep ignoring RecNumber.
TEST_F(DirectDriverTest, NegativeDescriptorIndexRejected)
{
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto getField = getDriverFunc<SQLGetDescField_t>("SQLGetDescField");
    auto setField = getDriverFunc<SQLSetDescField_t>("SQLSetDescField");
    auto getRec = getDriverFunc<SQLGetDescRec_t>("SQLGetDescRec");
    auto setRec = getDriverFunc<SQLSetDescRec_t>("SQLSetDescRec");
    auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
    ASSERT_TRUE(alloc && getField && setField && getRec && setRec && diag);

    ASSERT_EQ(alloc(SQL_HANDLE_DESC, dbc, &desc), SQL_SUCCESS);
    ASSERT_EQ(setField(desc, 0, SQL_DESC_COUNT, (SQLPOINTER)1, 0), SQL_SUCCESS);

    auto expect07009 = [&]() {
        SQLCHAR state[6] = {};
        SQLINTEGER code = 0;
        SQLSMALLINT len = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(diag(SQL_HANDLE_DESC, desc, 1, state, &code,
                                       nullptr, 0, &len)));
        EXPECT_STREQ((char*)state, "07009");
    };

    SQLSMALLINT type = 0;
    EXPECT_EQ(setField(desc, -1, SQL_DESC_TYPE, (SQLPOINTER)SQL_C_SLONG, 0), SQL_ERROR);
    expect07009();
    EXPECT_EQ(getField(desc, -1, SQL_DESC_TYPE, &type, 0, nullptr), SQL_ERROR);
    expect07009();
    EXPECT_EQ(setRec(desc, -1, SQL_INTEGER, 0, 4, 0, 0, nullptr, nullptr, nullptr), SQL_ERROR);
    expect07009();

    SQLCHAR name[32];
    SQLSMALLINT nameLen;
    EXPECT_EQ(getRec(desc, -1, name, sizeof(name), &nameLen, &type, nullptr,
                     nullptr, nullptr, nullptr, nullptr), SQL_ERROR);
    expect07009();

    // Header fields ignore RecNumber (even a negative one).
    EXPECT_EQ(setField(desc, -1, SQL_DESC_COUNT, (SQLPOINTER)2, 0), SQL_SUCCESS);
    SQLSMALLINT count = 0;
    EXPECT_EQ(getField(desc, -1, SQL_DESC_COUNT, &count, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(count, 2);
}

// 3. SQLCopyDesc with a target that is not a descriptor returns SQL_INVALID_HANDLE.
TEST_F(DirectDriverTest, SQLCopyDescInvalidTarget)
{
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    ASSERT_TRUE(alloc);

    ASSERT_EQ(alloc(SQL_HANDLE_DESC, dbc, &desc), SQL_SUCCESS);
    // Target is a connection handle, not a descriptor.
    EXPECT_EQ(copy(desc, (SQLHDESC)dbc), SQL_INVALID_HANDLE);
}

// 4. NULL output pointers: SQLRowCount / SQLGetFunctions / SQLGetInfo (numeric)
//    return SQL_ERROR with HY009.
TEST_F(DirectDriverTest, NullOutputPointersRejected)
{
    ASSERT_NO_FATAL_FAILURE(Connect());
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto rowCount = getDriverFunc<SQLRowCount_t>("SQLRowCount");
    auto getFunctions = getDriverFunc<SQLGetFunctions_t>("SQLGetFunctions");
    auto getInfo = getDriverFunc<SQLGetInfo_t>("SQLGetInfo");
    auto disconnect = getDriverFunc<SQLDisconnect_t>("SQLDisconnect");
    ASSERT_TRUE(alloc && rowCount && getFunctions && getInfo && disconnect);

    SQLHSTMT stmt = nullptr;
    ASSERT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_SUCCESS);

    EXPECT_EQ(rowCount(stmt, nullptr), SQL_ERROR);
    EXPECT_EQ(getFunctions(dbc, SQL_API_SQLBINDCOL, nullptr), SQL_ERROR);
    EXPECT_EQ(getInfo(dbc, SQL_CATALOG_LOCATION, nullptr, 0, nullptr), SQL_ERROR);

    release(SQL_HANDLE_STMT, stmt);
    EXPECT_EQ(disconnect(dbc), SQL_SUCCESS);
}

// 5. Allocating a statement on an unconnected connection returns 08003 without
//    dereferencing the NULL inner connection. SQL_HANDLE_DESC still succeeds.
TEST_F(DirectDriverTest, AllocStmtOnUnconnectedDbc)
{
    auto alloc = getDriverFunc<SQLAllocHandle_t>("SQLAllocHandle");
    auto allocStmt = getDriverFunc<SQLAllocStmt_t>("SQLAllocStmt");
    auto diag = getDriverFunc<SQLGetDiagRec_t>("SQLGetDiagRec");
    ASSERT_TRUE(alloc && allocStmt && diag);

    auto expect08003 = [&]() {
        SQLCHAR state[6] = {};
        SQLINTEGER code = 0;
        SQLSMALLINT len = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(diag(SQL_HANDLE_DBC, dbc, 1, state, &code,
                                       nullptr, 0, &len)));
        EXPECT_STREQ((char*)state, "08003");
    };

    SQLHSTMT stmt = nullptr;
    EXPECT_EQ(alloc(SQL_HANDLE_STMT, dbc, &stmt), SQL_ERROR);
    expect08003();

    SQLHSTMT stmt2 = nullptr;
    EXPECT_EQ(allocStmt(dbc, &stmt2), SQL_ERROR);
    expect08003();

    // Descriptors don't touch the inner connection: allocation still succeeds.
    EXPECT_EQ(alloc(SQL_HANDLE_DESC, dbc, &desc), SQL_SUCCESS);
}

// The Unicode entry points convert through a buffer of their own, so they need
// the same checks. Only the lengths that leave no room for text are tried here.
class WideStringHelpersTest : public StringHelpersTest {
protected:
    using DescribeColW_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLWCHAR*, SQLSMALLINT, SQLSMALLINT*,
                                                SQLSMALLINT*, SQLULEN*, SQLSMALLINT*, SQLSMALLINT*);
    SQLCHAR buffer[64];
    SQLSMALLINT length = -1;

    void SetUp() override {
        StringHelpersTest::SetUp();
        memset(buffer, 0xA5, sizeof(buffer));
    }

    SQLRETURN Describe(void* target, int size) {
        auto fn = getDriverFunc<DescribeColW_t>("SQLDescribeColW");
        return fn(stmt, 1, (SQLWCHAR*)target, (SQLSMALLINT)size, &length, nullptr, nullptr, nullptr, nullptr);
    }

    SQLRETURN Attribute(const char* function, void* target, int size) {
        auto fn = getDriverFunc<SQLColAttribute_t>(function);
        return fn(stmt, 1, SQL_DESC_NAME, target, (SQLSMALLINT)size, &length, nullptr);
    }
};

TEST_F(WideStringHelpersTest, DescribeColNegativeSizeRejected) {
    for (int size : {-1, SQL_NTS, -5, -32768}) {
        SCOPED_TRACE(size);
        EXPECT_EQ(Describe(buffer, size), SQL_ERROR);
        ExpectState("HY090");
        EXPECT_EQ(Describe(nullptr, size), SQL_ERROR);
        ExpectState("HY090");
    }
    ExpectSentinel(buffer, 0, sizeof(buffer));
}

TEST_F(WideStringHelpersTest, DescribeColZeroSizeLeavesBufferIntact) {
    EXPECT_EQ(Describe(buffer, 0), SQL_SUCCESS_WITH_INFO);
    ExpectState("01004");
    EXPECT_EQ(length, kColumnLength);
    ExpectSentinel(buffer, 0, sizeof(buffer));

    EXPECT_EQ(Describe(nullptr, 0), SQL_SUCCESS);
    EXPECT_EQ(length, kColumnLength);
}

TEST_F(WideStringHelpersTest, ColAttributeNegativeSizeRejected) {
    for (const char* function : {"SQLColAttributeW", "SQLColAttributesW"})
        for (int size : {-1, SQL_NTS, -5, -32768}) {
            SCOPED_TRACE(std::string(function) + " " + std::to_string(size));
            EXPECT_EQ(Attribute(function, buffer, size), SQL_ERROR);
            ExpectState("HY090");
        }
    ExpectSentinel(buffer, 0, sizeof(buffer));
}

// The length is counted in bytes, also when it is only asked for
TEST_F(WideStringHelpersTest, ColAttributeWithoutRoomReportsLengthInBytes) {
    for (const char* function : {"SQLColAttributeW", "SQLColAttributesW"}) {
        for (int size = 0; size < (int)sizeof(SQLWCHAR); ++size) {
            SCOPED_TRACE(std::string(function) + " " + std::to_string(size));
            length = -1;
            EXPECT_EQ(Attribute(function, buffer, size), SQL_SUCCESS_WITH_INFO);
            ExpectState("01004");
            EXPECT_EQ(length, kColumnLength * 2);
        }
        length = -1;
        EXPECT_EQ(Attribute(function, nullptr, 0), SQL_SUCCESS);
        EXPECT_EQ(length, kColumnLength * 2);
    }
    ExpectSentinel(buffer, 0, sizeof(buffer));
}

TEST_F(WideStringHelpersTest, GetInfoWithoutLengthPointer) {
    auto fn = getDriverFunc<SQLGetInfo_t>("SQLGetInfoW");
    ASSERT_NE(fn, nullptr);
    EXPECT_TRUE(SQL_SUCCEEDED(fn(dbc, SQL_DBMS_NAME, nullptr, 0, nullptr)));
}

// Shares the conversion buffer, but reports the length in its own way
TEST_F(WideStringHelpersTest, GetCursorNameWithoutRoomLeavesBufferIntact) {
    using GetCursorNameW_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLWCHAR*, SQLSMALLINT, SQLSMALLINT*);
    auto fn = getDriverFunc<GetCursorNameW_t>("SQLGetCursorNameW");
    ASSERT_NE(fn, nullptr);
    for (int size : {0, SQL_NTS, -5, -32768}) {
        SCOPED_TRACE(size);
        fn(stmt, (SQLWCHAR*)buffer, (SQLSMALLINT)size, &length);
    }
    ExpectSentinel(buffer, 0, sizeof(buffer));
}

// The length of the name is counted in characters here
TEST_F(WideStringHelpersTest, GetDescRecCountsCharacters) {
    auto getAttr = getDriverFunc<SQLGetStmtAttr_t>("SQLGetStmtAttr");
    using GetDescRecW_t = SQLRETURN (SQL_API*)(SQLHDESC, SQLSMALLINT, SQLWCHAR*, SQLSMALLINT, SQLSMALLINT*,
                                               SQLSMALLINT*, SQLSMALLINT*, SQLLEN*, SQLSMALLINT*, SQLSMALLINT*, SQLSMALLINT*);
    auto fn = getDriverFunc<GetDescRecW_t>("SQLGetDescRecW");
    ASSERT_TRUE(getAttr && fn);
    SQLHDESC ird = nullptr;
    ASSERT_EQ(getAttr(stmt, SQL_ATTR_IMP_ROW_DESC, &ird, 0, nullptr), SQL_SUCCESS);
    SQLWCHAR name[kColumnLength + 1] = {};
    EXPECT_EQ(fn(ird, 1, name, kColumnLength + 1, &length, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr), SQL_SUCCESS);
    EXPECT_EQ(length, kColumnLength);
    EXPECT_EQ(name[kColumnLength - 1], 'E');
    EXPECT_EQ(name[kColumnLength], 0);
    EXPECT_EQ(fn(ird, 1, name, kColumnLength, &length, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(length, kColumnLength);
    EXPECT_EQ(name[kColumnLength - 1], 0);
}

// The full length is reported in characters of the wide text, also when it is cut
TEST_F(WideStringHelpersTest, TruncatedNameWithAccents) {
    auto close = getDriverFunc<SQLFreeStmt_t>("SQLFreeStmt");
    auto exec = getDriverFunc<SQLExecDirect_t>("SQLExecDirect");
    ASSERT_TRUE(close && exec);
    ASSERT_EQ(close(stmt, SQL_CLOSE), SQL_SUCCESS);
    ASSERT_EQ(exec(stmt, (SQLCHAR*)"SELECT 1 AS \"A\xC3\x91O\xC3\x91O\" FROM RDB$DATABASE", SQL_NTS), SQL_SUCCESS);
    SQLWCHAR name[8] = {};
    EXPECT_EQ(Describe(name, 8), SQL_SUCCESS);
    if (length != 5) GTEST_SKIP() << "the connection does not use UTF8";
    EXPECT_EQ(name[1], 0xD1);
    EXPECT_EQ(Describe(name, 3), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(length, 5);
    EXPECT_EQ(name[1], 0xD1);
    EXPECT_EQ(name[2], 0);
}
