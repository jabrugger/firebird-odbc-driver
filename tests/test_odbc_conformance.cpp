// tests/test_odbc_conformance.cpp — SQLSTATEs and values that ODBC prescribes
//
// The Driver Manager catches several of these errors before the driver does, so
// they are checked on the driver library itself.

#include "test_helpers.h"

#include <string>

#ifndef _WIN32
#include <dlfcn.h>
#endif

namespace {

template<typename Function>
Function DriverFunction(const char* name) {
    static void* driver = [] {
        const std::string path = FindDriverLibrary();
#ifdef _WIN32
        return path.empty() ? nullptr : (void*)LoadLibraryA(path.c_str());
#else
        return path.empty() ? nullptr : dlopen(path.c_str(), RTLD_NOW | RTLD_NODELETE);
#endif
    }();
    if (!driver)
        return nullptr;
#ifdef _WIN32
    return (Function)GetProcAddress((HMODULE)driver, name);
#else
    return (Function)dlsym(driver, name);
#endif
}

} // namespace

// Calls the driver without the Driver Manager.
class DirectConformanceTest : public ::testing::Test {
protected:
    decltype(&SQLAllocHandle) allocHandle = nullptr;
    decltype(&SQLFreeHandle) freeHandle = nullptr;
    decltype(&SQLDriverConnect) driverConnect = nullptr;
    decltype(&SQLDisconnect) disconnect = nullptr;
    decltype(&SQLGetDiagRec) getDiagRec = nullptr;
    SQLHANDLE env = nullptr, dbc = nullptr, stmt = nullptr;

    void SetUp() override {
        const std::string connection = GetConnectionString();
        allocHandle = DriverFunction<decltype(allocHandle)>("SQLAllocHandle");
        freeHandle = DriverFunction<decltype(freeHandle)>("SQLFreeHandle");
        driverConnect = DriverFunction<decltype(driverConnect)>("SQLDriverConnect");
        disconnect = DriverFunction<decltype(disconnect)>("SQLDisconnect");
        getDiagRec = DriverFunction<decltype(getDiagRec)>("SQLGetDiagRec");
        if (connection.empty() || !allocHandle || !freeHandle || !driverConnect || !disconnect || !getDiagRec)
            GTEST_SKIP() << "no connection string, or the driver library cannot be loaded directly";

        ASSERT_TRUE(SQL_SUCCEEDED(allocHandle(SQL_HANDLE_ENV, nullptr, &env)));
        ASSERT_TRUE(SQL_SUCCEEDED(allocHandle(SQL_HANDLE_DBC, env, &dbc)));
        ASSERT_TRUE(SQL_SUCCEEDED(driverConnect(dbc, nullptr, (SQLCHAR*)connection.c_str(), SQL_NTS,
                                                nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)))
            << State(SQL_HANDLE_DBC, dbc);
        ASSERT_TRUE(SQL_SUCCEEDED(allocHandle(SQL_HANDLE_STMT, dbc, &stmt)));
    }

    void TearDown() override {
        if (stmt) freeHandle(SQL_HANDLE_STMT, stmt);
        if (dbc) {
            disconnect(dbc);
            freeHandle(SQL_HANDLE_DBC, dbc);
        }
        if (env) freeHandle(SQL_HANDLE_ENV, env);
    }

    std::string State(SQLSMALLINT type, SQLHANDLE handle) {
        SQLCHAR state[6] = {}, message[512] = {};
        SQLINTEGER native = 0;
        SQLSMALLINT length = 0;
        getDiagRec(type, handle, 1, state, &native, message, sizeof(message), &length);
        return (char*)state;
    }

    std::string State() { return State(SQL_HANDLE_STMT, stmt); }

    void Prepare(const char* sql) {
        auto prepare = DriverFunction<decltype(&SQLPrepare)>("SQLPrepare");
        ASSERT_EQ(prepare(stmt, (SQLCHAR*)sql, SQL_NTS), SQL_SUCCESS) << State();
    }
};

TEST_F(DirectConformanceTest, UnpreparedStatementIsASequenceError) {
    auto execute = DriverFunction<decltype(&SQLExecute)>("SQLExecute");
    auto numParams = DriverFunction<decltype(&SQLNumParams)>("SQLNumParams");
    auto getTypeInfo = DriverFunction<decltype(&SQLGetTypeInfo)>("SQLGetTypeInfo");
    SQLSMALLINT count = -1;

    EXPECT_EQ(execute(stmt), SQL_ERROR);
    EXPECT_EQ(State(), "HY010");
    EXPECT_EQ(numParams(stmt, &count), SQL_ERROR);
    EXPECT_EQ(State(), "HY010");

    Prepare("SELECT 1 FROM RDB$DATABASE WHERE 1 = CAST(? AS INTEGER)");
    EXPECT_EQ(numParams(stmt, &count), SQL_SUCCESS);
    EXPECT_EQ(count, 1);

    // A catalog function discards the prepared statement.
    ASSERT_EQ(getTypeInfo(stmt, SQL_ALL_TYPES), SQL_SUCCESS);
    EXPECT_EQ(execute(stmt), SQL_ERROR);
    EXPECT_EQ(State(), "HY010");
}

TEST_F(DirectConformanceTest, PreparedStatementRunsAgainAfterClosing) {
    auto execute = DriverFunction<decltype(&SQLExecute)>("SQLExecute");
    auto fetch = DriverFunction<decltype(&SQLFetch)>("SQLFetch");
    auto closeCursor = DriverFunction<decltype(&SQLCloseCursor)>("SQLCloseCursor");
    auto freeStmt = DriverFunction<decltype(&SQLFreeStmt)>("SQLFreeStmt");

    Prepare("SELECT 1 FROM RDB$DATABASE");
    EXPECT_EQ(closeCursor(stmt), SQL_ERROR);
    EXPECT_EQ(State(), "24000");

    for (int i = 0; i < 2; ++i) {
        ASSERT_EQ(execute(stmt), SQL_SUCCESS) << State();
        EXPECT_EQ(fetch(stmt), SQL_SUCCESS);
        EXPECT_EQ(closeCursor(stmt), SQL_SUCCESS);
    }
    EXPECT_EQ(closeCursor(stmt), SQL_ERROR);
    EXPECT_EQ(freeStmt(stmt, SQL_CLOSE), SQL_SUCCESS);
    EXPECT_EQ(freeStmt(stmt, 77), SQL_ERROR);
    EXPECT_EQ(State(), "HY092");
}

TEST_F(DirectConformanceTest, ParameterArgumentsAreChecked) {
    auto bind = DriverFunction<decltype(&SQLBindParameter)>("SQLBindParameter");
    auto describe = DriverFunction<decltype(&SQLDescribeParam)>("SQLDescribeParam");
    SQLINTEGER value = 0;

    EXPECT_EQ(bind(stmt, 0, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &value, 0, nullptr), SQL_ERROR);
    EXPECT_EQ(State(), "07009");
    EXPECT_EQ(bind(stmt, 1, 99, SQL_C_SLONG, SQL_INTEGER, 0, 0, &value, 0, nullptr), SQL_ERROR);
    EXPECT_EQ(State(), "HY105");
    EXPECT_EQ(bind(stmt, 1, SQL_PARAM_INPUT, 999, SQL_INTEGER, 0, 0, &value, 0, nullptr), SQL_ERROR);
    EXPECT_EQ(State(), "HY003");
    EXPECT_EQ(bind(stmt, 1, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_CHAR, 1, 0, &value, -5, nullptr), SQL_ERROR);
    EXPECT_EQ(State(), "HY090");

    Prepare("SELECT 1 FROM RDB$DATABASE WHERE 1 = CAST(? AS INTEGER)");
    SQLSMALLINT type = 0;
    EXPECT_EQ(describe(stmt, 1, &type, nullptr, nullptr, nullptr), SQL_SUCCESS);
    EXPECT_EQ(type, SQL_INTEGER);
    EXPECT_EQ(describe(stmt, 2, &type, nullptr, nullptr, nullptr), SQL_ERROR);
    EXPECT_EQ(State(), "07009");
}

TEST_F(DirectConformanceTest, UnknownTransactionOperationIsRejected) {
    auto endTran = DriverFunction<decltype(&SQLEndTran)>("SQLEndTran");
    EXPECT_EQ(endTran(SQL_HANDLE_DBC, dbc, 7), SQL_ERROR);
    EXPECT_EQ(State(SQL_HANDLE_DBC, dbc), "HY012");
    EXPECT_EQ(endTran(SQL_HANDLE_ENV, env, 7), SQL_ERROR);
    EXPECT_EQ(State(SQL_HANDLE_ENV, env), "HY012");
    EXPECT_EQ(endTran(SQL_HANDLE_DBC, dbc, SQL_COMMIT), SQL_SUCCESS);
}

TEST_F(DirectConformanceTest, InfoAndAttributesHaveTheirFullSize) {
    auto getInfo = DriverFunction<decltype(&SQLGetInfo)>("SQLGetInfo");
    auto getAttr = DriverFunction<decltype(&SQLGetConnectAttr)>("SQLGetConnectAttr");
    SQLHANDLE handle = nullptr;
    EXPECT_EQ(getInfo(dbc, SQL_DRIVER_HDBC, &handle, sizeof(handle), nullptr), SQL_SUCCESS);
    EXPECT_EQ(handle, dbc);
    EXPECT_EQ(getInfo(dbc, SQL_DRIVER_HENV, &handle, sizeof(handle), nullptr), SQL_SUCCESS);
    EXPECT_EQ(handle, env);

    SQLULEN async = ~(SQLULEN)0;
    EXPECT_EQ(getAttr(dbc, SQL_ATTR_ASYNC_ENABLE, &async, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(async, (SQLULEN)SQL_ASYNC_ENABLE_OFF);

    // Items of this driver; the length is optional.
    char text[256] = {};
    EXPECT_EQ(getInfo(dbc, 180, text, sizeof(text), nullptr), SQL_SUCCESS);
    EXPECT_NE(std::string(text).find("PAGE_SIZE"), std::string::npos);
}

class ConformanceTest : public OdbcConnectedTest {
protected:
    SQLLEN Attribute(SQLUSMALLINT column, SQLUSMALLINT field) {
        SQLLEN value = -1;
        EXPECT_TRUE(SQL_SUCCEEDED(SQLColAttribute(hStmt, column, field, nullptr, 0, nullptr, &value)))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        return value;
    }
};

TEST_F(ConformanceTest, OctetLengthIsTheSizeOfTheData) {
    ExecDirect("SELECT CAST(1 AS SMALLINT), CAST(1 AS INTEGER), CAST(1 AS BIGINT), "
               "CAST(1 AS DOUBLE PRECISION), CAST(1 AS NUMERIC(9,2)), CAST('x' AS VARCHAR(10)), "
               "CAST('TODAY' AS DATE), CAST('NOW' AS TIMESTAMP) FROM RDB$DATABASE");
    EXPECT_EQ(Attribute(1, SQL_DESC_OCTET_LENGTH), 2);
    EXPECT_EQ(Attribute(2, SQL_DESC_OCTET_LENGTH), 4);
    EXPECT_EQ(Attribute(3, SQL_DESC_OCTET_LENGTH), 8);
    EXPECT_EQ(Attribute(4, SQL_DESC_OCTET_LENGTH), 8);
    EXPECT_EQ(Attribute(5, SQL_DESC_OCTET_LENGTH), Attribute(5, SQL_DESC_PRECISION) + 2);
    // The most bytes a character takes, in UTF-8 as in UTF-16
    const SQLLEN characterSize = Attribute(6, SQL_DESC_TYPE) == SQL_WVARCHAR ? 4 : 1;
    EXPECT_EQ(Attribute(6, SQL_DESC_LENGTH), 10);
    EXPECT_EQ(Attribute(6, SQL_DESC_OCTET_LENGTH), 10 * characterSize);
    EXPECT_EQ(Attribute(7, SQL_DESC_OCTET_LENGTH), (SQLLEN)sizeof(SQL_DATE_STRUCT));
    EXPECT_EQ(Attribute(8, SQL_DESC_OCTET_LENGTH), (SQLLEN)sizeof(SQL_TIMESTAMP_STRUCT));
}

TEST_F(ConformanceTest, ColumnNumbersAreChecked) {
    ExecDirect("SELECT 1 AS A FROM RDB$DATABASE");
    SQLLEN value = 0;
    SQLSMALLINT type = 0;
    EXPECT_EQ(SQLColAttribute(hStmt, 2, SQL_DESC_TYPE, nullptr, 0, nullptr, &value), SQL_ERROR);
    EXPECT_NE(GetOdbcError(SQL_HANDLE_STMT, hStmt).find("07009"), std::string::npos);
    EXPECT_EQ(SQLDescribeCol(hStmt, 2, nullptr, 0, nullptr, &type, nullptr, nullptr, nullptr), SQL_ERROR);
    EXPECT_NE(GetOdbcError(SQL_HANDLE_STMT, hStmt).find("07009"), std::string::npos);
    EXPECT_EQ(Attribute(1, SQL_DESC_UNNAMED), SQL_NAMED);
}

TEST_F(ConformanceTest, ManyTableTypesAreAllUsed) {
    TempTable table(this, "TYPES_LIST_TEST", "ID INTEGER");
    std::string types;
    for (int i = 0; i < 20; ++i)
        types += "'NOTHING" + std::to_string(i) + "',";
    types += "'TABLE'";
    ASSERT_TRUE(SQL_SUCCEEDED(SQLTables(hStmt, nullptr, 0, nullptr, 0, (SQLCHAR*)"TYPES_LIST_TEST", SQL_NTS,
                                        (SQLCHAR*)types.c_str(), SQL_NTS)));
    EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    ReallocStmt();
}

TEST_F(ConformanceTest, DescriptorFieldsHaveTheirFullSize) {
    ExecDirect("SELECT CAST('x' AS VARCHAR(10)), CAST(1 AS INTEGER) FROM RDB$DATABASE");
    SQLHDESC ird = nullptr, ard = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetStmtAttr(hStmt, SQL_ATTR_IMP_ROW_DESC, &ird, 0, nullptr)));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetStmtAttr(hStmt, SQL_ATTR_APP_ROW_DESC, &ard, 0, nullptr)));

    SQLULEN size = ~(SQLULEN)0;
    EXPECT_TRUE(SQL_SUCCEEDED(SQLGetDescField(ird, 1, SQL_DESC_LENGTH, &size, 0, nullptr)));
    EXPECT_EQ(size, 10u);
    size = ~(SQLULEN)0;
    EXPECT_TRUE(SQL_SUCCEEDED(SQLGetDescField(ard, 0, SQL_DESC_ARRAY_SIZE, &size, 0, nullptr)));
    EXPECT_EQ(size, 1u);
    SQLLEN octets = -1;
    EXPECT_TRUE(SQL_SUCCEEDED(SQLGetDescField(ird, 2, SQL_DESC_OCTET_LENGTH, &octets, 0, nullptr)));
    EXPECT_EQ(octets, 4);

    EXPECT_EQ(SQLSetDescField(ird, 1, SQL_DESC_SCALE, (SQLPOINTER)1, 0), SQL_ERROR);
    EXPECT_NE(GetOdbcError(SQL_HANDLE_DESC, ird).find("HY016"), std::string::npos);
}

TEST_F(ConformanceTest, SetDescRecBindsAColumn) {
    SQLHDESC ard = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetStmtAttr(hStmt, SQL_ATTR_APP_ROW_DESC, &ard, 0, nullptr)));
    SQLINTEGER number = 0;
    SQL_DATE_STRUCT date = {};
    SQLLEN numberLength = 0, dateLength = 0;
    ASSERT_EQ(SQLSetDescRec(ard, 1, SQL_C_SLONG, 0, sizeof(number), 0, 0, &number,
                            &numberLength, &numberLength), SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_DESC, ard);
    ASSERT_EQ(SQLSetDescRec(ard, 2, SQL_DATETIME, SQL_CODE_DATE, sizeof(date), 0, 0, &date,
                            &dateLength, &dateLength), SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_DESC, ard);
    ExecDirect("SELECT CAST(1234 AS INTEGER), CAST('2026-12-24' AS DATE) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(number, 1234);
    EXPECT_EQ(date.year, 2026);
    EXPECT_EQ(date.month, 12);
    EXPECT_EQ(date.day, 24);
}

TEST_F(ConformanceTest, LostDecimalsAreReported) {
    ExecDirect("SELECT CAST(12.50 AS NUMERIC(9,2)), CAST(12.00 AS NUMERIC(9,2)), CAST(12.50 AS NUMERIC(18,2)),"
               " CAST(12.5 AS DOUBLE PRECISION), CAST('12.5' AS VARCHAR(10)),"
               " CAST('2026-12-24 10:00:00' AS TIMESTAMP), CAST('2026-12-24 00:00:00' AS TIMESTAMP),"
               " CAST(12 AS DOUBLE PRECISION)"
               " FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    for (SQLUSMALLINT column = 1; column <= 5; ++column) {
        SQLINTEGER number = 0;
        const SQLRETURN ret = SQLGetData(hStmt, column, SQL_C_SLONG, &number, 0, nullptr);
        EXPECT_EQ(number, column == 4 ? 13 : 12) << column;    // DOUBLE is rounded
        if (column == 2) {
            EXPECT_EQ(ret, SQL_SUCCESS);
        } else {
            EXPECT_EQ(ret, SQL_SUCCESS_WITH_INFO) << column;
            EXPECT_NE(GetOdbcError(SQL_HANDLE_STMT, hStmt).find("01S07"), std::string::npos) << column;
        }
    }
    SQL_DATE_STRUCT date = {};
    EXPECT_EQ(SQLGetData(hStmt, 6, SQL_C_TYPE_DATE, &date, 0, nullptr), SQL_SUCCESS_WITH_INFO);
    EXPECT_EQ(date.day, 24);
    EXPECT_EQ(SQLGetData(hStmt, 7, SQL_C_TYPE_DATE, &date, 0, nullptr), SQL_SUCCESS);
    SQLINTEGER whole = 0;
    EXPECT_EQ(SQLGetData(hStmt, 8, SQL_C_SLONG, &whole, 0, nullptr), SQL_SUCCESS);
    EXPECT_EQ(whole, 12);
}

TEST_F(ConformanceTest, InvalidAttributeValuesAreRejected) {
    const struct { SQLINTEGER attribute; SQLULEN value; const char* state; } cases[] = {
        { SQL_ATTR_ROW_ARRAY_SIZE, 0, "HY024" },
        { SQL_ATTR_PARAMSET_SIZE, 0, "HY024" },
        { SQL_ATTR_CURSOR_TYPE, 77, "HY024" },
        { SQL_ATTR_CONCURRENCY, 77, "HY024" },
        { 31999, 1, "HY092" },
    };
    for (const auto& item : cases) {
        EXPECT_EQ(SQLSetStmtAttr(hStmt, item.attribute, (SQLPOINTER)item.value, SQL_IS_UINTEGER), SQL_ERROR)
            << item.attribute;
        EXPECT_NE(GetOdbcError(SQL_HANDLE_STMT, hStmt).find(item.state), std::string::npos) << item.attribute;
    }
    EXPECT_EQ(SQLSetConnectAttr(hDbc, SQL_ATTR_TXN_ISOLATION, (SQLPOINTER)3, SQL_IS_UINTEGER), SQL_ERROR);

    ExecDirect("SELECT 1 FROM RDB$DATABASE");
    EXPECT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_CURSOR_TYPE, (SQLPOINTER)SQL_CURSOR_STATIC, 0), SQL_ERROR);
    EXPECT_NE(GetOdbcError(SQL_HANDLE_STMT, hStmt).find("24000"), std::string::npos);
    EXPECT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
}

TEST_F(ConformanceTest, DescriptorOfAnotherConnectionIsRejected) {
    SQLHDBC other = SQL_NULL_HDBC;
    SQLHDESC descriptor = SQL_NULL_HDESC;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &other)));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(other, nullptr, (SQLCHAR*)GetConnectionString().c_str(), SQL_NTS,
                                               nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DESC, other, &descriptor)));
    EXPECT_EQ(SQLSetStmtAttr(hStmt, SQL_ATTR_APP_ROW_DESC, descriptor, SQL_IS_POINTER), SQL_ERROR);
    SQLFreeHandle(SQL_HANDLE_DESC, descriptor);
    SQLDisconnect(other);
    SQLFreeHandle(SQL_HANDLE_DBC, other);
}

// A commit that fails while disconnecting must not leave the session open.
TEST_F(ConformanceTest, DisconnectClosesTheSessionWhenTheCommitFails) {
    ExecIgnoreError("DROP TRIGGER CONFORMANCE_COMMIT");
    ExecIgnoreError("DROP EXCEPTION CONFORMANCE_REFUSED");
    ExecDirect("CREATE EXCEPTION CONFORMANCE_REFUSED 'refused'");
    ReallocStmt();
    ExecDirect("CREATE TRIGGER CONFORMANCE_COMMIT ON TRANSACTION COMMIT AS BEGIN "
               "IF (RDB$GET_CONTEXT('USER_SESSION', 'REFUSE') = '1') THEN EXCEPTION CONFORMANCE_REFUSED; END");
    ReallocStmt();

    SQLHDBC other = SQL_NULL_HDBC;
    SQLHSTMT stmt = SQL_NULL_HSTMT;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, hEnv, &other)));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(other, nullptr, (SQLCHAR*)GetConnectionString().c_str(), SQL_NTS,
                                               nullptr, 0, nullptr, SQL_DRIVER_NOPROMPT)));
    SQLINTEGER session = 0;
    SQLAllocHandle(SQL_HANDLE_STMT, other, &stmt);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLExecDirect(stmt, (SQLCHAR*)
        "SELECT CURRENT_CONNECTION, RDB$SET_CONTEXT('USER_SESSION', 'REFUSE', '1') FROM RDB$DATABASE", SQL_NTS)));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLFetch(stmt)));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetData(stmt, 1, SQL_C_SLONG, &session, 0, nullptr)));

    EXPECT_EQ(SQLDisconnect(other), SQL_SUCCESS_WITH_INFO);
    EXPECT_NE(GetOdbcError(SQL_HANDLE_DBC, other).find("01002"), std::string::npos);
    SQLFreeHandle(SQL_HANDLE_DBC, other);

    ExecDirect(("SELECT COUNT(*) FROM MON$ATTACHMENTS WHERE MON$ATTACHMENT_ID = " + std::to_string(session)).c_str());
    SQLINTEGER count = -1;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLFetch(hStmt)));
    SQLGetData(hStmt, 1, SQL_C_SLONG, &count, 0, nullptr);
    EXPECT_EQ(count, 0);
    ReallocStmt();
    ExecDirect("DROP TRIGGER CONFORMANCE_COMMIT");
    ReallocStmt();
    ExecDirect("DROP EXCEPTION CONFORMANCE_REFUSED");
}

TEST_F(ConformanceTest, ShortBufferForDateText) {
    const struct { const char* sql; const char* text; } cases[] = {
        { "SELECT CAST('2026-12-24' AS DATE) FROM RDB$DATABASE", "2026-12-24" },
        { "SELECT CAST('10:20:30' AS TIME) FROM RDB$DATABASE", "10:20:30" },
        { "SELECT CAST('2026-12-24 10:20:30' AS TIMESTAMP) FROM RDB$DATABASE", "2026-12-24 10:20:30" },
    };
    for (const auto& item : cases) {
        const std::string expected = item.text;
        ExecDirect(item.sql);
        ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);

        // No room for the terminator
        char buffer[64];
        memset(buffer, '#', sizeof(buffer));
        SQLLEN length = 0;
        EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, buffer, (SQLLEN)expected.size(), &length), SQL_SUCCESS_WITH_INFO)
            << item.sql;
        EXPECT_NE(GetOdbcError(SQL_HANDLE_STMT, hStmt).find("01004"), std::string::npos) << item.sql;
        EXPECT_EQ(std::string(buffer, strnlen(buffer, sizeof(buffer))), expected.substr(0, expected.size() - 1));
        EXPECT_EQ(length, (SQLLEN)expected.size());
        ReallocStmt();

        ExecDirect(item.sql);
        ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
        EXPECT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, buffer, (SQLLEN)expected.size() + 1, &length), SQL_SUCCESS);
        EXPECT_STREQ(buffer, item.text);
        ReallocStmt();
    }
}

TEST_F(ConformanceTest, PlanAndStatisticsAreReturned) {
    ASSERT_TRUE(SQL_SUCCEEDED(SQLPrepare(hStmt, (SQLCHAR*)"SELECT RDB$RELATION_ID FROM RDB$DATABASE", SQL_NTS)));
    const SQLINTEGER planAttribute = 11999;     // SQL_FBGETSTMT_PLAN
    char plan[256];
    memset(plan, '#', sizeof(plan));
    SQLINTEGER length = 0;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetStmtAttr(hStmt, planAttribute, plan, sizeof(plan), &length)))
        << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_NE(std::string(plan).find("RDB$DATABASE"), std::string::npos) << plan;
    EXPECT_EQ(length, (SQLINTEGER)strlen(plan));

    memset(plan, '#', sizeof(plan));
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetStmtAttr(hStmt, planAttribute, plan, 10, &length)));
    EXPECT_EQ(strnlen(plan, sizeof(plan)), 9u);
    EXPECT_EQ(plan[10], '#');

    char page[64] = {};
    SQLSMALLINT pageLength = 0;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLGetInfo(hDbc, 180, page, sizeof(page), &pageLength)));  // SQL_FBGETPAGEDB
    EXPECT_EQ(std::string(page).rfind("PAGE_SIZE ", 0), 0u) << page;
}
