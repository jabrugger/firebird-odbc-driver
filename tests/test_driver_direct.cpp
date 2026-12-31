// Checks of the driver itself, called without a driver manager. A driver manager changes
// or refuses some of these calls, and hides what the driver would have done.

#include "test_helpers.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
#include <sql.h>
#include <sqlext.h>

// unixODBC uses 16-bit SQLWCHAR even where wchar_t is 32-bit.
template<size_t N>
static constexpr std::array<SQLWCHAR, N> sqlWide(const char16_t (&text)[N]) {
    std::array<SQLWCHAR, N> out{};
    for (size_t i = 0; i < N; ++i) out[i] = text[i];
    return out;
}

class DriverLibraryTest : public ::testing::Test {
protected:
#ifdef _WIN32
    static HMODULE hDriver_;
#else
    static void* hDriver_;
#endif

    // FIREBIRD_ODBC_TEST_DLL names the driver; by default it is looked for in the
    // build layout (tests/<config>/ next to <config>/).
    static void SetUpTestSuite() {
#ifdef _WIN32
        std::string path;
        if (const char* dll = std::getenv("FIREBIRD_ODBC_TEST_DLL")) {
            path = dll;
        } else {
            char exePath[MAX_PATH] = {};
            GetModuleFileNameA(nullptr, exePath, MAX_PATH);
            std::string dir(exePath);
            dir.erase(dir.find_last_of("\\/"));
            const std::string config = dir.substr(dir.find_last_of("\\/") + 1);
            path = dir + "\\..\\..\\" + config + "\\FirebirdODBC.dll";
        }
        hDriver_ = LoadLibraryA(path.c_str());
#else
        const char* paths[] = {
#ifdef __APPLE__
            "./libOdbcFb.dylib",
            "../libOdbcFb.dylib",
            "../../libOdbcFb.dylib",
#endif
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
#endif
        ASSERT_NE(hDriver_, nullptr) << "Could not load the driver library";
    }

    static void TearDownTestSuite() {
#ifdef _WIN32
        if (hDriver_) FreeLibrary(hDriver_);
#endif
        hDriver_ = nullptr;     // elsewhere it stays loaded until the process ends
    }

    template<typename FuncType>
    FuncType getDriverFunc(const char* name) {
#ifdef _WIN32
        auto fn = reinterpret_cast<FuncType>(GetProcAddress(hDriver_, name));
#else
        auto fn = reinterpret_cast<FuncType>(dlsym(hDriver_, name));
#endif
        EXPECT_NE(fn, nullptr) << "Could not find " << name << " in the driver";
        return fn;
    }

    using SQLExecDirect_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLExecute_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFetch_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFreeStmt_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT);
    using SQLGetData_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT, SQLSMALLINT, SQLPOINTER, SQLLEN, SQLLEN*);
    using SQLGetStmtAttr_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLPrepare_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT);
    using SQLDriverConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHWND, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLUSMALLINT);
    using SQLDisconnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLGetConnectAttr_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLINTEGER, SQLPOINTER, SQLINTEGER, SQLINTEGER*);
    using SQLGetInfo_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLUSMALLINT, SQLPOINTER, SQLSMALLINT, SQLSMALLINT*);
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
    using SQLAllocStmt_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHSTMT*);
};

#ifdef _WIN32
HMODULE DriverLibraryTest::hDriver_ = nullptr;
#else
void* DriverLibraryTest::hDriver_ = nullptr;
#endif

class DirectDriverTest : public DriverLibraryTest {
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

TEST_F(DirectDriverTest, EngineDiagnosticUtf8AndRowWidth) {
    REQUIRE_UTF8_CONNECTION();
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
    REQUIRE_UTF8_CONNECTION();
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

TEST_F(StatementTextTest, FixedUtf8ChunksKeepPadding) {
    REQUIRE_UTF8_CONNECTION();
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
    EXPECT_STREQ((char*)out, "caf\xc3\xa9 \xf0\x9f");     // each piece fills the buffer
    EXPECT_EQ(ind, 12);
    ASSERT_EQ(get(stmt, 1, SQL_C_CHAR, out, sizeof(out), &ind), SQL_SUCCESS);
    EXPECT_STREQ((char*)out, "\x8c\x8d  ");
    EXPECT_EQ(ind, 4);
    EXPECT_EQ(get(stmt, 1, SQL_C_CHAR, out, sizeof(out), &ind), SQL_NO_DATA);
}

TEST_F(StatementTextTest, IncompletePairRejectedBeforeExecution) {
    REQUIRE_UTF8_CONNECTION();
    auto query = sqlWide(u"SELECT 42 FROM RDB$DATABASE\U0001f30d");
    for (auto call : {prepare, direct}) {
        EXPECT_EQ(call(stmt, query.data(), static_cast<SQLINTEGER>(query.size() - 1) - 1), SQL_ERROR);
        State("22018");
    }
}
