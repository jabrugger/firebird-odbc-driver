// tests/test_block_cursor.cpp — Block cursor (SQL_ATTR_ROW_ARRAY_SIZE > 1) tests
//
// Covers the IRD header fields an application reads back after a rowset
// fetch: SQL_ATTR_ROWS_FETCHED_PTR and SQL_ATTR_ROW_STATUS_PTR. Statement
// attributes persist until the statement is freed or the attribute is set
// again; in particular SQLPrepare / SQLExecDirect must not discard them.

#include "test_helpers.h"

class BlockCursorTest : public OdbcConnectedTest {
protected:
    static constexpr SQLULEN kArraySize = 4;

    // Six rows, no table and no parameters needed.
    static const char* SixRowsSql() {
        return "SELECT 1 FROM rdb$database UNION ALL SELECT 2 FROM rdb$database"
               " UNION ALL SELECT 3 FROM rdb$database UNION ALL SELECT 4 FROM rdb$database"
               " UNION ALL SELECT 5 FROM rdb$database UNION ALL SELECT 6 FROM rdb$database";
    }

    SQLULEN rowsFetched_ = 777;
    SQLUSMALLINT rowStatus_[kArraySize] = {9, 9, 9, 9};
    SQLINTEGER values_[kArraySize] = {-1, -1, -1, -1};
    SQLLEN indicators_[kArraySize] = {0, 0, 0, 0};

    void SetRowsetAttrs() {
        ASSERT_TRUE(SQL_SUCCEEDED(SQLSetStmtAttr(hStmt, SQL_ATTR_ROW_ARRAY_SIZE,
                                                 (SQLPOINTER)kArraySize, 0)));
        ASSERT_TRUE(SQL_SUCCEEDED(SQLSetStmtAttr(hStmt, SQL_ATTR_ROWS_FETCHED_PTR,
                                                 &rowsFetched_, 0)));
        ASSERT_TRUE(SQL_SUCCEEDED(SQLSetStmtAttr(hStmt, SQL_ATTR_ROW_STATUS_PTR,
                                                 rowStatus_, 0)));
    }

    void BindColumn() {
        ASSERT_TRUE(SQL_SUCCEEDED(SQLBindCol(hStmt, 1, SQL_C_SLONG, values_, 0, indicators_)));
    }

    // Poison every output so an unwritten value is visible.
    void ResetOutputs() {
        rowsFetched_ = 777;
        for (SQLULEN i = 0; i < kArraySize; i++) {
            rowStatus_[i] = 9;
            values_[i] = -1;
        }
    }

    // One SQLFetchScroll, expected to return `expectRows` rows starting at
    // `firstValue`, with the counter and the status array written.
    void FetchScrollExpect(SQLSMALLINT orientation, SQLLEN offset,
                           SQLULEN expectRows, SQLINTEGER firstValue) {
        ResetOutputs();
        SQLRETURN ret = SQLFetchScroll(hStmt, orientation, offset);
        ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        EXPECT_EQ(rowsFetched_, expectRows);
        for (SQLULEN i = 0; i < kArraySize; i++) {
            if (i < expectRows) {
                EXPECT_EQ(rowStatus_[i], SQL_ROW_SUCCESS) << "row status " << i;
                EXPECT_EQ(values_[i], firstValue + (SQLINTEGER)i) << "value " << i;
            } else {
                EXPECT_EQ(rowStatus_[i], SQL_ROW_NOROW) << "row status " << i;
            }
        }
    }
};

// The end of a static cursor whose last rowset holds a single row is reported
// on a separate path, which must write the counter like every other one.
TEST_F(BlockCursorTest, StaticCursorNoDataAfterSingleRowRowset) {
    ASSERT_TRUE(SQL_SUCCEEDED(SQLSetStmtAttr(hStmt, SQL_ATTR_CURSOR_TYPE,
                                             (SQLPOINTER)SQL_CURSOR_STATIC, 0)));
    SetRowsetAttrs();
    ExecDirect("SELECT 1 FROM rdb$database UNION ALL SELECT 2 FROM rdb$database"
               " UNION ALL SELECT 3 FROM rdb$database UNION ALL SELECT 4 FROM rdb$database"
               " UNION ALL SELECT 5 FROM rdb$database");
    BindColumn();

    FetchScrollExpect(SQL_FETCH_NEXT, 0, 4, 1);
    FetchScrollExpect(SQL_FETCH_NEXT, 0, 1, 5);

    ResetOutputs();
    EXPECT_EQ(SQLFetchScroll(hStmt, SQL_FETCH_NEXT, 0), SQL_NO_DATA);
    EXPECT_EQ(rowsFetched_, 0u) << "SQL_NO_DATA must report zero rows fetched";

    // Before the first row is an early return as well.
    FetchScrollExpect(SQL_FETCH_FIRST, 0, 4, 1);
    ResetOutputs();
    EXPECT_EQ(SQLFetchScroll(hStmt, SQL_FETCH_PRIOR, 0), SQL_NO_DATA);
    EXPECT_EQ(rowsFetched_, 0u) << "SQL_NO_DATA must report zero rows fetched";
}
