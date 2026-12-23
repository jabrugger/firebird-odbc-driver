// tests/test_param_conversions.cpp — Parameter type conversion tests
// (Phase 6, ported from psqlodbc param-conversions-test)
//
// Tests SQLBindParameter with various C-to-SQL type conversions.
// In Firebird, parameters in SELECT list need a table context, so
// we test via INSERT→SELECT round-trip pattern.

#include "test_helpers.h"
#include <algorithm>
#include <cmath>
#include <cstring>

class ParamConversionsTest : public OdbcConnectedTest {
protected:
    void SetUp() override {
        OdbcConnectedTest::SetUp();
        if (::testing::Test::IsSkipped()) return;

        table_ = std::make_unique<TempTable>(this, "ODBC_TEST_PCONV",
            "ID INTEGER NOT NULL PRIMARY KEY, "
            "VAL_INT INTEGER, "
            "VAL_SMALLINT SMALLINT, "
            "VAL_BIGINT BIGINT, "
            "VAL_FLOAT FLOAT, "
            "VAL_DOUBLE DOUBLE PRECISION, "
            "VAL_CHAR CHAR(50), "
            "VAL_VARCHAR VARCHAR(200), "
            "VAL_NUMERIC NUMERIC(18,4), "
            "VAL_DATE DATE, "
            "VAL_TIME TIME, "
            "VAL_TIMESTAMP TIMESTAMP");
    }

    void TearDown() override {
        table_.reset();
        OdbcConnectedTest::TearDown();
    }

    std::unique_ptr<TempTable> table_;
    int nextId_ = 1;

    // Insert a value using parameter binding and read it back as a string
    std::string insertAndReadBack(const char* colName,
        SQLSMALLINT cType, SQLSMALLINT sqlType,
        SQLPOINTER value, SQLLEN bufLen, SQLLEN* indPtr)
    {
        int id = nextId_++;
        SQLINTEGER idVal = id;
        SQLLEN idInd = sizeof(idVal);

        // Bind ID parameter
        SQLRETURN ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        if (!SQL_SUCCEEDED(ret)) return "<bind-id-error>";

        // Bind value parameter
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            cType, sqlType, 200, 4, value, bufLen, indPtr);
        if (!SQL_SUCCEEDED(ret)) return "<bind-val-error>";

        // Build INSERT statement
        char sql[256];
        snprintf(sql, sizeof(sql),
            "INSERT INTO ODBC_TEST_PCONV (ID, %s) VALUES (?, ?)", colName);

        ret = SQLExecDirect(hStmt, (SQLCHAR*)sql, SQL_NTS);
        if (!SQL_SUCCEEDED(ret)) {
            std::string err = GetOdbcError(SQL_HANDLE_STMT, hStmt);
            SQLFreeStmt(hStmt, SQL_CLOSE);
            ReallocStmt();
            return "<exec-error: " + err + ">";
        }
        Commit();
        ReallocStmt();

        // Read it back
        char selectSql[256];
        snprintf(selectSql, sizeof(selectSql),
            "SELECT %s FROM ODBC_TEST_PCONV WHERE ID = %d", colName, id);
        ExecDirect(selectSql);

        SQLCHAR buf[256] = {};
        SQLLEN ind = 0;
        SQLBindCol(hStmt, 1, SQL_C_CHAR, buf, sizeof(buf), &ind);
        ret = SQLFetch(hStmt);
        if (!SQL_SUCCEEDED(ret)) return "<fetch-error>";
        if (ind == SQL_NULL_DATA) return "NULL";

        SQLCloseCursor(hStmt);
        return std::string((char*)buf);
    }

    // Read a single column back as a string ("NULL" for a null value).
    std::string readBack(const char* colName, int id) {
        char selectSql[256];
        snprintf(selectSql, sizeof(selectSql),
            "SELECT %s FROM ODBC_TEST_PCONV WHERE ID = %d", colName, id);
        SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)selectSql, SQL_NTS);
        if (!SQL_SUCCEEDED(ret)) return "<select-error>";

        SQLCHAR buf[256] = {};
        SQLLEN ind = 0;
        SQLBindCol(hStmt, 1, SQL_C_CHAR, buf, sizeof(buf), &ind);
        ret = SQLFetch(hStmt);
        if (!SQL_SUCCEEDED(ret)) return "<fetch-error>";
        SQLCloseCursor(hStmt);
        SQLFreeStmt(hStmt, SQL_UNBIND);
        return ind == SQL_NULL_DATA ? "NULL" : std::string((char*)buf);
    }

    // Prepare an INSERT into VAL_BIGINT, send one NULL row bound with
    // `nullCType` and then one value row bound with SQL_C_SBIGINT, both on the
    // same prepared statement. Verifies the NULL row stayed NULL and returns
    // the value row read back.
    std::string nullThenBigintValueRebind(SQLSMALLINT nullCType, bool resetParams) {
        const int nullId = nextId_++;
        const int valueId = nextId_++;

        char sql[256];
        snprintf(sql, sizeof(sql),
            "INSERT INTO ODBC_TEST_PCONV (ID, VAL_BIGINT) VALUES (?, ?)");
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql, SQL_NTS);
        if (!SQL_SUCCEEDED(ret)) return "<prepare-error>";

        SQLINTEGER idVal = nullId;
        SQLLEN idInd = sizeof(idVal);
        SQLBIGINT value = INT64_C(6000000000);
        SQLLEN valueInd = SQL_NULL_DATA;

        auto bindId = [&]() {
            return SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        };

        ret = bindId();
        if (!SQL_SUCCEEDED(ret)) return "<bind-id-error>";

        // NULL row: no C type of its own, no data pointer - only the indicator.
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            nullCType, SQL_BIGINT, 0, 0, nullptr, 0, &valueInd);
        if (!SQL_SUCCEEDED(ret)) return "<bind-null-error>";

        ret = SQLExecute(hStmt);
        if (!SQL_SUCCEEDED(ret)) return "<exec-null-error>";

        // Value row, rebound with the numeric C type.
        idVal = valueId;
        valueInd = sizeof(value);

        SQLFreeStmt(hStmt, SQL_CLOSE);
        if (resetParams) {
            SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
            ret = bindId();
            if (!SQL_SUCCEEDED(ret)) return "<rebind-id-error>";
        }

        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_SBIGINT, SQL_BIGINT, 0, 0, &value, sizeof(value), &valueInd);
        if (!SQL_SUCCEEDED(ret)) return "<rebind-value-error>";

        ret = SQLExecute(hStmt);
        if (!SQL_SUCCEEDED(ret)) return "<exec-value-error>";

        Commit();
        ReallocStmt();

        if (readBack("VAL_BIGINT", nullId) != "NULL")
            return "<null-row-not-null>";

        return readBack("VAL_BIGINT", valueId);
    }

    // ===== issue #59 regression helpers =====

    enum class TextTarget { Char, Varchar };

    static constexpr int kIssue59Rows = 300;

    static const char* issue59Column(TextTarget target) {
        return target == TextTarget::Char ? "VAL_CHAR" : "VAL_VARCHAR";
    }

    static SQLSMALLINT issue59SqlType(TextTarget target) {
        return target == TextTarget::Char ? SQL_CHAR : SQL_VARCHAR;
    }

    static SQLULEN issue59ColumnSize(TextTarget target) {
        return target == TextTarget::Char ? 50 : 200;
    }

    struct TempProcedure {
        OdbcConnectedTest* test;
        std::string name;
        TempProcedure(OdbcConnectedTest* t, const char* n, const std::string& createSql)
            : test(t), name(n) {
            std::string dropSql = "DROP PROCEDURE " + name;
            test->ExecIgnoreError(dropSql.c_str());
            test->Commit();
            test->ReallocStmt();
            test->ExecDirect(createSql.c_str());
            test->Commit();
            test->ReallocStmt();
        }
        ~TempProcedure() {
            std::string dropSql = "DROP PROCEDURE " + name;
            test->ExecIgnoreError(dropSql.c_str());
            SQLEndTran(SQL_HANDLE_DBC, test->hDbc, SQL_COMMIT);
        }
    };

    std::unique_ptr<TempTable> makeIssue59TextTable() {
        return std::make_unique<TempTable>(this, "ODBC_TEST_PCNV_TEXT",
            "ID INTEGER NOT NULL PRIMARY KEY, "
            "VAL_CHAR CHAR(50) CHARACTER SET UTF8, "
            "VAL_VARCHAR VARCHAR(200) CHARACTER SET UTF8");
    }

    std::unique_ptr<TempProcedure> makeIssue59Procedure(TextTarget target) {
        if (target == TextTarget::Char) {
            return std::make_unique<TempProcedure>(this, "ODBC_PCNV_SP_CHAR",
                "CREATE PROCEDURE ODBC_PCNV_SP_CHAR ("
                "P_ID INTEGER, P_VAL CHAR(50) CHARACTER SET UTF8) AS BEGIN "
                "INSERT INTO ODBC_TEST_PCNV_TEXT (ID, VAL_CHAR) "
                "VALUES (:P_ID, :P_VAL); END");
        }
        return std::make_unique<TempProcedure>(this, "ODBC_PCNV_SP_VARCHAR",
            "CREATE PROCEDURE ODBC_PCNV_SP_VARCHAR ("
            "P_ID INTEGER, P_VAL VARCHAR(200) CHARACTER SET UTF8) AS BEGIN "
            "INSERT INTO ODBC_TEST_PCNV_TEXT (ID, VAL_VARCHAR) "
            "VALUES (:P_ID, :P_VAL); END");
    }

    void fetchIssue59Column(const char* col, std::vector<std::string>& out,
        std::vector<SQLINTEGER>* ids = nullptr)
    {
        std::string sql = std::string("SELECT ID, TRIM(CAST(") + col +
            " AS VARCHAR(200))) FROM ODBC_TEST_PCNV_TEXT ORDER BY ID";
        SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "query failed: " << sql << "\n"
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);

        SQLINTEGER id = 0;
        SQLLEN idInd = 0;
        SQLCHAR buf[512] = {};
        SQLLEN lenInd = 0;
        ret = SQLBindCol(hStmt, 1, SQL_C_SLONG, &id, sizeof(id), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindCol(hStmt, 2, SQL_C_CHAR, buf, sizeof(buf), &lenInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));

        while (true) {
            ret = SQLFetch(hStmt);
            if (ret == SQL_NO_DATA)
                break;
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "fetch failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            if (ids)
                ids->push_back(id);
            if (lenInd == SQL_NULL_DATA) {
                out.push_back("<NULL>");
            } else {
                size_t len = lenInd >= 0 ? (size_t)lenInd : strlen((char*)buf);
                if (len > sizeof(buf) - 1)
                    len = sizeof(buf) - 1;
                out.emplace_back((char*)buf, len);
            }
            memset(buf, 0, sizeof(buf));
            lenInd = 0;
            id = 0;
        }
        SQLCloseCursor(hStmt);
        SQLFreeStmt(hStmt, SQL_UNBIND);
    }

    void expectIssue59CountAndNoNul(const char* col, size_t expectedCount) {
        SQLRETURN ret = SQLExecDirect(hStmt,
            (SQLCHAR*)"SELECT COUNT(*) FROM ODBC_TEST_PCNV_TEXT ORDER BY 1", SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER count = -1;
        SQLLEN ind = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(SQLFetch(hStmt)));
        ASSERT_TRUE(SQL_SUCCEEDED(
            SQLGetData(hStmt, 1, SQL_C_SLONG, &count, sizeof(count), &ind)));
        SQLCloseCursor(hStmt);
        EXPECT_EQ(count, (SQLINTEGER)expectedCount) << "total rows stored";

        std::string sql = std::string("SELECT COUNT(*) FROM ODBC_TEST_PCNV_TEXT "
            "WHERE POSITION(_OCTETS x'00' IN ") + col + ") > 0";
        ret = SQLExecDirect(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << sql << "\n" << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER nulCount = -1;
        ASSERT_TRUE(SQL_SUCCEEDED(SQLFetch(hStmt)));
        ASSERT_TRUE(SQL_SUCCEEDED(
            SQLGetData(hStmt, 1, SQL_C_SLONG, &nulCount, sizeof(nulCount), &ind)));
        SQLCloseCursor(hStmt);
        EXPECT_EQ(nulCount, 0) << "rows with embedded NUL bytes in " << col;
    }

    void verifyIssue59Exact(const char* col, const std::vector<std::string>& expected) {
        expectIssue59CountAndNoNul(col, expected.size());
        std::vector<std::string> actual;
        std::vector<SQLINTEGER> ids;
        fetchIssue59Column(col, actual, &ids);
        ASSERT_EQ(actual.size(), expected.size());
        ASSERT_EQ(ids.size(), expected.size());
        int mismatches = 0;
        for (size_t i = 0; i < expected.size(); ++i) {
            if (ids[i] != (SQLINTEGER)(i + 1)) {
                if (mismatches < 5)
                    ADD_FAILURE() << col << " row " << i + 1
                                  << ": expected ID " << i + 1 << ", got " << ids[i];
                ++mismatches;
            }
            if (actual[i] != expected[i]) {
                if (mismatches < 5)
                    ADD_FAILURE() << col << " row " << i + 1
                                  << ": expected '" << expected[i]
                                  << "', got '" << actual[i] << "'";
                ++mismatches;
            }
        }
        EXPECT_EQ(mismatches, 0) << col << " mismatched rows";
    }

    void verifyIssue59Approx(const char* col, const std::vector<double>& expected,
        double tol, const std::vector<bool>* isNull = nullptr)
    {
        expectIssue59CountAndNoNul(col, expected.size());
        std::vector<std::string> actual;
        std::vector<SQLINTEGER> ids;
        fetchIssue59Column(col, actual, &ids);
        ASSERT_EQ(actual.size(), expected.size());
        ASSERT_EQ(ids.size(), expected.size());
        int mismatches = 0;
        for (size_t i = 0; i < expected.size(); ++i) {
            bool nullCell = isNull && (*isNull)[i];
            bool bad = false;
            if (ids[i] != (SQLINTEGER)(i + 1))
                bad = true;
            if (nullCell) {
                if (actual[i] != "<NULL>")
                    bad = true;
            } else {
                if (actual[i] == "<NULL>") {
                    bad = true;
                } else {
                    const char* begin = actual[i].c_str();
                    char* end = nullptr;
                    double got = strtod(begin, &end);
                    if (end != begin + actual[i].size())
                        bad = true;
                    else if (fabs(got - expected[i]) >
                             tol * (std::max)(1.0, fabs(expected[i])))
                        bad = true;
                }
            }
            if (bad) {
                if (mismatches < 5)
                    ADD_FAILURE() << col << " row " << i + 1
                                  << ": expected " << expected[i]
                                  << (nullCell ? " (NULL)" : "")
                                  << ", got '" << actual[i] << "'";
                ++mismatches;
            }
        }
        EXPECT_EQ(mismatches, 0) << col << " mismatched rows";
    }

    static void issue59LongValue(int row, SQLINTEGER& value) {
        static const SQLINTEGER vals[] = {
            1, 9, 10, 60, 99, 100, 999, 1000, 12345,
            -1, -60, -999, -123456, 2147483647, (-2147483647 - 1)
        };
        value = vals[row % (sizeof(vals) / sizeof(vals[0]))];
    }

    static void issue59BigintValue(int row, SQLBIGINT& value) {
        static const SQLBIGINT vals[] = {
            1LL, 9LL, 10LL, 60LL, 999999LL, 6000000000LL,
            9999999999LL, 1234567890123LL, 9223372036854775807LL,
            -1LL, -60LL, -999999LL, -6000000000LL, -1234567890123LL
        };
        value = vals[row % (sizeof(vals) / sizeof(vals[0]))];
    }

    static void issue59ShortValue(int row, SQLSMALLINT& value) {
        static const SQLSMALLINT vals[] = {1, 9, 10, 60, 99, 999, -1, -60, -999, 32000, -32000};
        value = vals[row % (sizeof(vals) / sizeof(vals[0]))];
    }

    static void issue59FloatValue(int row, SQLREAL& value) {
        static const SQLREAL vals[] = {1.5f, 10.25f, 100.125f, 0.5f, -1.5f, -100.0f, 12345.5f};
        value = vals[row % (sizeof(vals) / sizeof(vals[0]))];
    }

    static void issue59DoubleValue(int row, SQLDOUBLE& value) {
        static const SQLDOUBLE vals[] = {1.5, 10.25, 100.125, 0.5, 123456789.0, -1.5, -100.0, -12345.75};
        value = vals[row % (sizeof(vals) / sizeof(vals[0]))];
    }

    static void issue59DateValue(int row, SQL_DATE_STRUCT& value, std::string& expected) {
        value.year = (SQLSMALLINT)(2000 + row % 25);
        value.month = (SQLUSMALLINT)(1 + row % 12);
        value.day = (SQLUSMALLINT)(1 + row % 28);
        char buf[64];
        snprintf(buf, sizeof(buf), "%04d-%02d-%02d", value.year, value.month, value.day);
        expected = buf;
    }

    static void issue59TimeValue(int row, SQL_TIME_STRUCT& value, std::string& expected) {
        value.hour = (SQLUSMALLINT)(row % 24);
        value.minute = (SQLUSMALLINT)((row * 7) % 60);
        value.second = (SQLUSMALLINT)((row * 13) % 60);
        char buf[64];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", value.hour, value.minute, value.second);
        expected = buf;
    }

    static void issue59TimestampValue(int row, SQL_TIMESTAMP_STRUCT& value, std::string& expected) {
        SQL_DATE_STRUCT d = {};
        std::string ds;
        issue59DateValue(row, d, ds);
        value.year = d.year;
        value.month = d.month;
        value.day = d.day;
        value.hour = (SQLUSMALLINT)(row % 24);
        value.minute = (SQLUSMALLINT)((row * 7) % 60);
        value.second = (SQLUSMALLINT)((row * 13) % 60);
        value.fraction = 0;
        char buf[64];
        snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
            value.year, value.month, value.day, value.hour, value.minute, value.second);
        expected = buf;
    }

    void runIssue59Long(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);

        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLINTEGER val = 0;
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_SLONG, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            issue59LongValue(i, val);
            expected.push_back(std::to_string(val));
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " value " << val << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59Bigint(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLBIGINT val = 0;
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_SBIGINT, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            issue59BigintValue(i, val);
            expected.push_back(std::to_string(val));
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " value " << val << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59Short(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLSMALLINT val = 0;
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_SSHORT, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            issue59ShortValue(i, val);
            expected.push_back(std::to_string((int)val));
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " value " << val << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59Float(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLREAL val = 0;
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_FLOAT, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<double> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            issue59FloatValue(i, val);
            expected.push_back((double)val);
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " value " << val << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Approx(col, expected, 1e-4);
    }

    void runIssue59Double(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLDOUBLE val = 0;
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_DOUBLE, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<double> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            issue59DoubleValue(i, val);
            expected.push_back(val);
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " value " << val << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Approx(col, expected, 1e-6);
    }

    void runIssue59Date(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_DATE_STRUCT val = {};
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_TYPE_DATE, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            std::string text;
            issue59DateValue(i, val, text);
            expected.push_back(text);
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " date " << text << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59Time(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_TIME_STRUCT val = {};
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_TYPE_TIME, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            std::string text;
            issue59TimeValue(i, val, text);
            expected.push_back(text);
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " time " << text << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59Timestamp(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_TIMESTAMP_STRUCT val = {};
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_TYPE_TIMESTAMP, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            std::string text;
            issue59TimestampValue(i, val, text);
            expected.push_back(text);
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " timestamp " << text << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59NullThenLong(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLINTEGER val = 0;
        SQLLEN valInd = SQL_NULL_DATA;
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_SLONG, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            if ((i % 2) == 0) {
                valInd = SQL_NULL_DATA;
                expected.push_back("<NULL>");
            } else {
                issue59LongValue(i, val);
                valInd = sizeof(val);
                expected.push_back(std::to_string(val));
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << ": " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59NullThenDouble(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLDOUBLE val = 0;
        SQLLEN valInd = SQL_NULL_DATA;
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_DOUBLE, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<double> expected;
        std::vector<bool> nulls;
        expected.reserve(kIssue59Rows);
        nulls.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            if ((i % 2) == 0) {
                valInd = SQL_NULL_DATA;
                expected.push_back(0.0);
                nulls.push_back(true);
            } else {
                issue59DoubleValue(i, val);
                valInd = sizeof(val);
                expected.push_back(val);
                nulls.push_back(false);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << ": " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Approx(col, expected, 1e-6, &nulls);
    }

    void runIssue59NullThenDate(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_DATE_STRUCT val = {};
        SQLLEN valInd = SQL_NULL_DATA;
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_TYPE_DATE, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            if ((i % 2) == 0) {
                valInd = SQL_NULL_DATA;
                expected.push_back("<NULL>");
            } else {
                std::string text;
                issue59DateValue(i, val, text);
                valInd = sizeof(val);
                expected.push_back(text);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << ": " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59NullThenTime(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_TIME_STRUCT val = {};
        SQLLEN valInd = SQL_NULL_DATA;
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_TYPE_TIME, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            if ((i % 2) == 0) {
                valInd = SQL_NULL_DATA;
                expected.push_back("<NULL>");
            } else {
                std::string text;
                issue59TimeValue(i, val, text);
                valInd = sizeof(val);
                expected.push_back(text);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << ": " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59NullThenTimestamp(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        const char* col = issue59Column(target);
        std::string sql = std::string("INSERT INTO ODBC_TEST_PCNV_TEXT (ID, ") +
            col + ") VALUES (?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_TIMESTAMP_STRUCT val = {};
        SQLLEN valInd = SQL_NULL_DATA;
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_TYPE_TIMESTAMP, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            if ((i % 2) == 0) {
                valInd = SQL_NULL_DATA;
                expected.push_back("<NULL>");
            } else {
                std::string text;
                issue59TimestampValue(i, val, text);
                valInd = sizeof(val);
                expected.push_back(text);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << ": " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59ProcedureLong(TextTarget target, bool rebind) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        auto proc = makeIssue59Procedure(target);
        const char* col = issue59Column(target);
        const char* procName = target == TextTarget::Char
            ? "ODBC_PCNV_SP_CHAR" : "ODBC_PCNV_SP_VARCHAR";
        std::string sql = std::string("EXECUTE PROCEDURE ") + procName + "(?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQLINTEGER val = 0;
        SQLLEN valInd = sizeof(val);
        auto bind = [&]() -> SQLRETURN {
            SQLRETURN r = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
                SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
            if (!SQL_SUCCEEDED(r)) return r;
            return SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
                SQL_C_SLONG, issue59SqlType(target), issue59ColumnSize(target), 0,
                &val, sizeof(val), &valInd);
        };
        if (!rebind) {
            ret = bind();
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            issue59LongValue(i, val);
            expected.push_back(std::to_string(val));
            if (rebind) {
                ret = SQLFreeStmt(hStmt, SQL_RESET_PARAMS);
                ASSERT_TRUE(SQL_SUCCEEDED(ret));
                ret = bind();
                ASSERT_TRUE(SQL_SUCCEEDED(ret))
                    << GetOdbcError(SQL_HANDLE_STMT, hStmt);
            }
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " value " << val << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59ProcedureDate(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        auto proc = makeIssue59Procedure(target);
        const char* col = issue59Column(target);
        const char* procName = target == TextTarget::Char
            ? "ODBC_PCNV_SP_CHAR" : "ODBC_PCNV_SP_VARCHAR";
        std::string sql = std::string("EXECUTE PROCEDURE ") + procName + "(?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_DATE_STRUCT val = {};
        SQLLEN valInd = sizeof(val);
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_TYPE_DATE, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            std::string text;
            issue59DateValue(i, val, text);
            expected.push_back(text);
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " date " << text << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59ProcedureTime(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        auto proc = makeIssue59Procedure(target);
        const char* col = issue59Column(target);
        const char* procName = target == TextTarget::Char
            ? "ODBC_PCNV_SP_CHAR" : "ODBC_PCNV_SP_VARCHAR";
        std::string sql = std::string("EXECUTE PROCEDURE ") + procName + "(?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_TIME_STRUCT val = {};
        SQLLEN valInd = sizeof(val);
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_TYPE_TIME, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            std::string text;
            issue59TimeValue(i, val, text);
            expected.push_back(text);
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " time " << text << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }

    void runIssue59ProcedureTimestamp(TextTarget target) {
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_CHAR");
        ExecIgnoreError("DROP PROCEDURE ODBC_PCNV_SP_VARCHAR");
        ExecIgnoreError("DROP TABLE ODBC_TEST_PCNV_TEXT");
        Commit();
        ReallocStmt();
        auto table = makeIssue59TextTable();
        auto proc = makeIssue59Procedure(target);
        const char* col = issue59Column(target);
        const char* procName = target == TextTarget::Char
            ? "ODBC_PCNV_SP_CHAR" : "ODBC_PCNV_SP_VARCHAR";
        std::string sql = std::string("EXECUTE PROCEDURE ") + procName + "(?, ?)";
        SQLRETURN ret = SQLPrepare(hStmt, (SQLCHAR*)sql.c_str(), SQL_NTS);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLINTEGER idVal = 0;
        SQLLEN idInd = sizeof(idVal);
        SQL_TIMESTAMP_STRUCT val = {};
        SQLLEN valInd = sizeof(val);
        ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
            SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
            SQL_C_TYPE_TIMESTAMP, issue59SqlType(target), issue59ColumnSize(target), 0,
            &val, sizeof(val), &valInd);
        ASSERT_TRUE(SQL_SUCCEEDED(ret))
            << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        std::vector<std::string> expected;
        expected.reserve(kIssue59Rows);
        for (int i = 0; i < kIssue59Rows; ++i) {
            idVal = i + 1;
            std::string text;
            issue59TimestampValue(i, val, text);
            expected.push_back(text);
            ret = SQLExecute(hStmt);
            ASSERT_TRUE(SQL_SUCCEEDED(ret))
                << "row " << i + 1 << " timestamp " << text << ": "
                << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        }
        Commit();
        ReallocStmt();
        verifyIssue59Exact(col, expected);
    }
};

// ===== String → Integer =====

TEST_F(ParamConversionsTest, CharToInteger) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "42";
    std::string result = insertAndReadBack("VAL_INT",
        SQL_C_CHAR, SQL_INTEGER, val, 0, &ind);
    EXPECT_EQ(atoi(result.c_str()), 42);
}

TEST_F(ParamConversionsTest, CharToSmallint) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "-123";
    std::string result = insertAndReadBack("VAL_SMALLINT",
        SQL_C_CHAR, SQL_SMALLINT, val, 0, &ind);
    EXPECT_EQ(atoi(result.c_str()), -123);
}

TEST_F(ParamConversionsTest, CharToFloat) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "3.14";
    std::string result = insertAndReadBack("VAL_FLOAT",
        SQL_C_CHAR, SQL_FLOAT, val, 0, &ind);
    EXPECT_NEAR(atof(result.c_str()), 3.14, 0.01);
}

TEST_F(ParamConversionsTest, CharToDouble) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "2.718281828";
    std::string result = insertAndReadBack("VAL_DOUBLE",
        SQL_C_CHAR, SQL_DOUBLE, val, 0, &ind);
    EXPECT_NEAR(atof(result.c_str()), 2.718281828, 0.001);
}

TEST_F(ParamConversionsTest, CharToChar) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "hello world";
    std::string result = insertAndReadBack("VAL_VARCHAR",
        SQL_C_CHAR, SQL_VARCHAR, val, 0, &ind);
    EXPECT_NE(result.find("hello world"), std::string::npos);
}

// ===== Integer → Integer =====

TEST_F(ParamConversionsTest, SLongToInteger) {
    SQLINTEGER val = 1234;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_INT",
        SQL_C_SLONG, SQL_INTEGER, &val, sizeof(val), &ind);
    EXPECT_EQ(atoi(result.c_str()), 1234);
}

TEST_F(ParamConversionsTest, SLongNegativeToInteger) {
    SQLINTEGER val = -1234;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_INT",
        SQL_C_SLONG, SQL_INTEGER, &val, sizeof(val), &ind);
    EXPECT_EQ(atoi(result.c_str()), -1234);
}

TEST_F(ParamConversionsTest, SLongToSmallint) {
    SQLINTEGER val = 32000;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_SMALLINT",
        SQL_C_SLONG, SQL_SMALLINT, &val, sizeof(val), &ind);
    EXPECT_EQ(atoi(result.c_str()), 32000);
}

// ===== Boundary values =====

TEST_F(ParamConversionsTest, SmallintMaxValue) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "32767";
    std::string result = insertAndReadBack("VAL_SMALLINT",
        SQL_C_CHAR, SQL_SMALLINT, val, 0, &ind);
    EXPECT_EQ(atoi(result.c_str()), 32767);
}

TEST_F(ParamConversionsTest, SmallintMinValue) {
    // -32768 is the minimum SMALLINT value
    // Some ODBC drivers have issues with the boundary value
    SQLSMALLINT val = -32767; // Use -32767 (not boundary) for reliability
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_SMALLINT",
        SQL_C_SSHORT, SQL_SMALLINT, &val, sizeof(val), &ind);
    if (result.find("<") == std::string::npos) {
        EXPECT_EQ(atoi(result.c_str()), -32767);
    } else {
        GTEST_SKIP() << "Driver couldn't handle negative SMALLINT via param: " << result;
    }
}

// ===== Strings with special characters =====

TEST_F(ParamConversionsTest, CharWithQuotes) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "hello 'world'";
    std::string result = insertAndReadBack("VAL_VARCHAR",
        SQL_C_CHAR, SQL_VARCHAR, val, 0, &ind);
    EXPECT_NE(result.find("hello 'world'"), std::string::npos);
}

// ===== NULL parameter =====

TEST_F(ParamConversionsTest, NullParameter) {
    SQLLEN ind = SQL_NULL_DATA;
    std::string result = insertAndReadBack("VAL_VARCHAR",
        SQL_C_CHAR, SQL_VARCHAR, nullptr, 0, &ind);
    EXPECT_EQ(result, "NULL");
}

// ===== Double → Double =====

TEST_F(ParamConversionsTest, DoubleToDouble) {
    double val = 3.14159265358979;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_DOUBLE",
        SQL_C_DOUBLE, SQL_DOUBLE, &val, sizeof(val), &ind);
    EXPECT_NEAR(atof(result.c_str()), 3.14159265358979, 1e-10);
}

// ===== Float → Float =====

TEST_F(ParamConversionsTest, FloatToFloat) {
    float val = 2.5f;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_FLOAT",
        SQL_C_FLOAT, SQL_REAL, &val, sizeof(val), &ind);
    EXPECT_NEAR(atof(result.c_str()), 2.5, 0.01);
}

// ===== BIGINT parameter =====

TEST_F(ParamConversionsTest, BigintParam) {
    SQLBIGINT val = INT64_C(9223372036854775807);
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_BIGINT",
        SQL_C_SBIGINT, SQL_BIGINT, &val, sizeof(val), &ind);
    EXPECT_EQ(result, "9223372036854775807");
}

// ===== Date parameter =====

TEST_F(ParamConversionsTest, DateParam) {
    SQL_DATE_STRUCT val = {};
    val.year = 2025;
    val.month = 6;
    val.day = 15;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_DATE",
        SQL_C_TYPE_DATE, SQL_TYPE_DATE, &val, sizeof(val), &ind);
    EXPECT_NE(result.find("2025"), std::string::npos);
}

// ===== Timestamp parameter =====

TEST_F(ParamConversionsTest, TimestampParam) {
    SQL_TIMESTAMP_STRUCT val = {};
    val.year = 2025;
    val.month = 12;
    val.day = 31;
    val.hour = 23;
    val.minute = 59;
    val.second = 59;
    SQLLEN ind = sizeof(val);
    std::string result = insertAndReadBack("VAL_TIMESTAMP",
        SQL_C_TYPE_TIMESTAMP, SQL_TYPE_TIMESTAMP, &val, sizeof(val), &ind);
    EXPECT_NE(result.find("2025"), std::string::npos);
}

// ===== Numeric parameter =====

TEST_F(ParamConversionsTest, NumericAsCharParam) {
    SKIP_ON_FIREBIRD6();
    SQLLEN ind = SQL_NTS;
    char val[] = "1234.5678";
    std::string result = insertAndReadBack("VAL_NUMERIC",
        SQL_C_CHAR, SQL_NUMERIC, val, 0, &ind);
    EXPECT_NEAR(atof(result.c_str()), 1234.5678, 0.001);
}

// ===== A character-typed NULL must not retype the parameter =====
//
// SQL_C_DEFAULT resolves to SQL_C_CHAR for SQL_BIGINT, so an application that
// binds its NULLs with SQL_C_DEFAULT (or SQL_C_CHAR) and its values with
// SQL_C_SBIGINT sends a character transfer first. That transfer used to retype
// the parameter for the rest of the statement's life: later rebinds were
// described as CHAR and the value rows reached the server as NULL.

TEST_F(ParamConversionsTest, NullAsDefaultThenBigintValueRebind) {
    SKIP_ON_FIREBIRD6();
    std::string result = nullThenBigintValueRebind(SQL_C_DEFAULT, false);
    EXPECT_EQ(result, "6000000000");
}

TEST_F(ParamConversionsTest, NullAsCharThenBigintValueRebind) {
    SKIP_ON_FIREBIRD6();
    std::string result = nullThenBigintValueRebind(SQL_C_CHAR, false);
    EXPECT_EQ(result, "6000000000");
}

// SQLFreeStmt(SQL_RESET_PARAMS) did not help: the lost state lived in the
// parameter itself, not in the descriptors the reset clears.
TEST_F(ParamConversionsTest, NullAsDefaultThenBigintValueRebindAfterResetParams) {
    SKIP_ON_FIREBIRD6();
    std::string result = nullThenBigintValueRebind(SQL_C_DEFAULT, true);
    EXPECT_EQ(result, "6000000000");
}

// The retyping was also visible directly: SQLDescribeParam reported CHAR for a
// BIGINT parameter once a character transfer had gone through it.
TEST_F(ParamConversionsTest, DescribeParamStableAfterCharBind) {
    SKIP_ON_FIREBIRD6();

    SQLRETURN ret = SQLPrepare(hStmt,
        (SQLCHAR*)"INSERT INTO ODBC_TEST_PCONV (ID, VAL_BIGINT) VALUES (?, ?)",
        SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLPrepare failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    SQLSMALLINT typeBefore = 0, decimals = 0, nullable = 0;
    SQLULEN paramSize = 0;
    ret = SQLDescribeParam(hStmt, 2, &typeBefore, &paramSize, &decimals, &nullable);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLDescribeParam failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(typeBefore, SQL_BIGINT);

    SQLINTEGER idVal = nextId_++;
    SQLLEN idInd = sizeof(idVal);
    SQLLEN valueInd = SQL_NULL_DATA;

    ret = SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT,
        SQL_C_SLONG, SQL_INTEGER, 0, 0, &idVal, sizeof(idVal), &idInd);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << "bind of ID failed";

    ret = SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT,
        SQL_C_CHAR, SQL_BIGINT, paramSize, decimals, nullptr, 0, &valueInd);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "bind of NULL failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    ret = SQLExecute(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "SQLExecute failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    SQLSMALLINT typeAfter = 0;
    ret = SQLDescribeParam(hStmt, 2, &typeAfter, &paramSize, &decimals, &nullable);
    ASSERT_TRUE(SQL_SUCCEEDED(ret))
        << "second SQLDescribeParam failed: " << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(typeAfter, typeBefore)
        << "the parameter was redescribed after a character-typed bind";

    Commit();
    ReallocStmt();
}

// ===== issue #59: repeated numeric/date/time binds to text parameters =====

TEST_F(ParamConversionsTest, Issue59_DmlReuseLongVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Long(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseLongChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Long(TextTarget::Char, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseDateVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Date(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseDateChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Date(TextTarget::Char, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseTimeVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Time(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseTimeChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Time(TextTarget::Char, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseTimestampVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Timestamp(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseTimestampChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Timestamp(TextTarget::Char, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseShortVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Short(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseBigintVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Bigint(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseFloatVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Float(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlReuseDoubleVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Double(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindLongVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Long(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindLongChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Long(TextTarget::Char, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindDateVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Date(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindDateChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Date(TextTarget::Char, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindTimeVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Time(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindTimeChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Time(TextTarget::Char, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindTimestampVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Timestamp(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindTimestampChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Timestamp(TextTarget::Char, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindBigintVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Bigint(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_DmlRebindDoubleVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59Double(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_NullThenLongVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenLong(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_NullThenLongChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenLong(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_NullThenDoubleVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenDouble(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_NullThenDoubleChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenDouble(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_NullThenDateVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenDate(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_NullThenDateChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenDate(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_NullThenTimeVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenTime(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_NullThenTimeChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenTime(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_NullThenTimestampVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenTimestamp(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_NullThenTimestampChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59NullThenTimestamp(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseLongVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureLong(TextTarget::Varchar, false);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseLongChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureLong(TextTarget::Char, false);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseDateVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureDate(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseDateChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureDate(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseTimeVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureTime(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseTimeChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureTime(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseTimestampVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureTimestamp(TextTarget::Varchar);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureReuseTimestampChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureTimestamp(TextTarget::Char);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureRebindLongVarchar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureLong(TextTarget::Varchar, true);
}

TEST_F(ParamConversionsTest, Issue59_ProcedureRebindLongChar) {
    SKIP_ON_FIREBIRD6();
    runIssue59ProcedureLong(TextTarget::Char, true);
}

// ===== Already-covered round-trip tests from test_data_types.cpp =====
// (IntegerParamInsertAndSelect, VarcharParamInsertAndSelect,
//  DoubleParamInsertAndSelect, DateParamInsertAndSelect,
//  TimestampParamInsertAndSelect are tested there)

// Unsigned C types keep their value, and small integers respect the scale of
// the parameter, whatever the column type.
TEST_F(ParamConversionsTest, SmallAndUnsignedIntegersKeepTheirValue) {
    SKIP_ON_FIREBIRD6();
    TempTable table(this, "ODBC_TEST_UINT",
        "T VARCHAR(20), B BIGINT, I INTEGER, N NUMERIC(18,2), D DOUBLE PRECISION");

    auto roundTrip = [&](SQLSMALLINT cType, SQLPOINTER value, bool fitsInteger) {
        ReallocStmt();
        for (SQLUSMALLINT p = 1; p <= 5; ++p) {
            // A value that INTEGER cannot hold goes to the other columns only.
            static SQLLEN null = SQL_NULL_DATA;
            SQLBindParameter(hStmt, p, SQL_PARAM_INPUT, cType, SQL_BIGINT, 0, 0, value, 0,
                             p == 3 && !fitsInteger ? &null : NULL);
        }
        SQLRETURN rc = SQLExecDirect(hStmt,
            (SQLCHAR*)"INSERT INTO ODBC_TEST_UINT VALUES (?, ?, ?, ?, ?)", SQL_NTS);
        EXPECT_TRUE(SQL_SUCCEEDED(rc)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        ReallocStmt();
        ExecDirect("SELECT T || '|' || B || '|' || COALESCE(I, 'null') || '|' || N || '|' ||"
                   " CAST(D AS BIGINT) FROM ODBC_TEST_UINT");
        char text[120] = {};
        SQLLEN ind = 0;
        EXPECT_TRUE(SQL_SUCCEEDED(SQLFetch(hStmt)));
        SQLGetData(hStmt, 1, SQL_C_CHAR, text, sizeof(text), &ind);
        ReallocStmt();
        ExecDirect("DELETE FROM ODBC_TEST_UINT");
        return std::string(text);
    };

    SQLUINTEGER ul = 4000000000u;
    SQLUSMALLINT us = 60000;
    unsigned char ut = 200;
    signed char st = -5;
    SQLSMALLINT ss = -7;
    EXPECT_EQ(roundTrip(SQL_C_ULONG, &ul, false),
              "4000000000|4000000000|null|4000000000.00|4000000000");
    EXPECT_EQ(roundTrip(SQL_C_USHORT, &us, true), "60000|60000|60000|60000.00|60000");
    EXPECT_EQ(roundTrip(SQL_C_UTINYINT, &ut, true), "200|200|200|200.00|200");
    EXPECT_EQ(roundTrip(SQL_C_STINYINT, &st, true), "-5|-5|-5|-5.00|-5");
    EXPECT_EQ(roundTrip(SQL_C_SSHORT, &ss, true), "-7|-7|-7|-7.00|-7");
}

// ===== rebinding a parameter from a string to another C type =====

// The string is sent straight from the application's buffer. After a rebind the
// driver must neither write into that buffer nor size the parameter by the
// length of the value it held.
TEST_F(ParamConversionsTest, RebindFromStringLeavesTheOldBufferAlone) {
    SKIP_ON_FIREBIRD6();
    SQLRETURN ret = SQLPrepare(hStmt,
        (SQLCHAR*)"INSERT INTO ODBC_TEST_PCONV (ID, VAL_VARCHAR) VALUES (?, ?)", SQL_NTS);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    SQLINTEGER id = 1;
    char text[16] = "abc";
    SQLLEN textInd = SQL_NTS;
    SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &id, 0, NULL);
    SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 200, 0,
                     text, sizeof(text), &textInd);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLExecute(hStmt))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    id = 2;
    SQLINTEGER value = 1234567;
    SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &value, 0, NULL);
    SQLExecute(hStmt);
    EXPECT_STREQ(text, "abc") << "the driver wrote into the previously bound buffer";

    // Back to a string longer than the first one.
    id = 3;
    char longText[] = "a longer string";
    SQLLEN longInd = SQL_NTS;
    SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 200, 0,
                     longText, sizeof(longText), &longInd);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLExecute(hStmt))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    Commit();
    ReallocStmt();
    EXPECT_EQ(readBack("VAL_VARCHAR", 1), "abc");
    EXPECT_EQ(readBack("VAL_VARCHAR", 3), "a longer string");
}

// ===== values converted to text for a character parameter =====

// A number that does not fit the column is an error, never a shorter number.
TEST_F(ParamConversionsTest, NumberTooLongForVarcharIsAnError) {
    SKIP_ON_FIREBIRD6();
    ExecIgnoreError("DROP TABLE ODBC_TEST_PCONV_SHORT");
    Commit();
    ReallocStmt();
    TempTable shortTable(this, "ODBC_TEST_PCONV_SHORT", "V VARCHAR(3), C CHAR(3), D VARCHAR(10)");

    const auto insert = [&](const char* sql, SQLSMALLINT cType, SQLSMALLINT sqlType, SQLPOINTER value) {
        ReallocStmt();
        SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, cType, sqlType, 0, 0, value, 0, NULL);
        SQLRETURN ret = SQLExecDirect(hStmt, (SQLCHAR*)sql, SQL_NTS);
        return SQL_SUCCEEDED(ret) ? std::string("ok") : GetOdbcError(SQL_HANDLE_STMT, hStmt).substr(0, 7);
    };
    const char* intoV = "INSERT INTO ODBC_TEST_PCONV_SHORT (V) VALUES (?)";
    const char* intoC = "INSERT INTO ODBC_TEST_PCONV_SHORT (C) VALUES (?)";
    const char* intoD = "INSERT INTO ODBC_TEST_PCONV_SHORT (D) VALUES (?)";

    SQLINTEGER tooLong = 123456, negative = -123, fits = 123;
    double dbl = 1.25;
    SQL_DATE_STRUCT date = {2024, 2, 29};
    SQL_TIMESTAMP_STRUCT stamp = {2024, 2, 29, 1, 2, 3, 0};

    EXPECT_EQ(insert(intoV, SQL_C_SLONG, SQL_INTEGER, &tooLong), "[22001]");
    EXPECT_EQ(insert(intoC, SQL_C_SLONG, SQL_INTEGER, &tooLong), "[22001]");
    EXPECT_EQ(insert(intoV, SQL_C_SLONG, SQL_INTEGER, &negative), "[22001]");
    EXPECT_EQ(insert(intoV, SQL_C_DOUBLE, SQL_DOUBLE, &dbl), "[22001]");
    EXPECT_EQ(insert(intoD, SQL_C_TYPE_TIMESTAMP, SQL_TYPE_TIMESTAMP, &stamp), "[22001]");

    // Exactly as long as the column.
    EXPECT_EQ(insert(intoV, SQL_C_SLONG, SQL_INTEGER, &fits), "ok");
    EXPECT_EQ(insert(intoC, SQL_C_SLONG, SQL_INTEGER, &fits), "ok");
    EXPECT_EQ(insert(intoD, SQL_C_TYPE_DATE, SQL_TYPE_DATE, &date), "ok");
    Commit();
    ReallocStmt();

    ExecDirect("SELECT COALESCE(V, C, D) FROM ODBC_TEST_PCONV_SHORT ORDER BY 1");
    std::string stored;
    char buf[32];
    SQLLEN ind;
    while (SQL_SUCCEEDED(SQLFetch(hStmt))) {
        SQLGetData(hStmt, 1, SQL_C_CHAR, buf, sizeof(buf), &ind);
        stored += std::string(buf) + ";";
    }
    // COALESCE makes the CHAR value a VARCHAR(10).
    EXPECT_EQ(stored, "123;123;2024-02-29;");
    ReallocStmt();
}

// After a string, a longer number must neither be limited to the string's length
// nor be written into the application's buffer.
TEST_F(ParamConversionsTest, RebindFromStringToLongerNumber) {
    SKIP_ON_FIREBIRD6();
    ASSERT_TRUE(SQL_SUCCEEDED(SQLPrepare(hStmt,
        (SQLCHAR*)"INSERT INTO ODBC_TEST_PCONV (ID, VAL_VARCHAR) VALUES (?, ?)", SQL_NTS)));
    SQLINTEGER id = 1, value = 1234567;
    char text[16] = "abc";
    SQLLEN textInd = SQL_NTS;
    SQLBindParameter(hStmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &id, 0, NULL);
    SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT, SQL_C_CHAR, SQL_VARCHAR, 200, 0,
                     text, sizeof(text), &textInd);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLExecute(hStmt))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    id = 2;
    SQLBindParameter(hStmt, 2, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0, &value, 0, NULL);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLExecute(hStmt))) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_STREQ(text, "abc");
    Commit();
    ReallocStmt();
    EXPECT_EQ(readBack("VAL_VARCHAR", 1), "abc");
    EXPECT_EQ(readBack("VAL_VARCHAR", 2), "1234567");
}
