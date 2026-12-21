// UUID transport and optional Firebird type metadata. SQL_GUID is optional.
// SQLGetTypeInfo must agree with the driver's own advertised type list.
#include "test_helpers.h"
#include <cstring>

class GuidTest : public OdbcConnectedTest {};

TEST_F(GuidTest, GuidFilterAgreesWithAllTypes) {
    bool advertised = false;
    ASSERT_EQ(SQLGetTypeInfo(hStmt, SQL_ALL_TYPES), SQL_SUCCESS);
    SQLRETURN rc;
    while ((rc = SQLFetch(hStmt)) != SQL_NO_DATA) {
        ASSERT_TRUE(SQL_SUCCEEDED(rc)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
        SQLSMALLINT type = 0;
        ASSERT_EQ(SQLGetData(hStmt, 2, SQL_C_SSHORT, &type, sizeof(type), nullptr), SQL_SUCCESS);
        if (type == SQL_GUID) advertised = true;
    }
    ReallocStmt();
    ASSERT_EQ(SQLGetTypeInfo(hStmt, SQL_GUID), SQL_SUCCESS);
    rc = SQLFetch(hStmt);
    if (!advertised) {
        EXPECT_EQ(rc, SQL_NO_DATA);
        return;
    }
    ASSERT_EQ(rc, SQL_SUCCESS);
    SQLSMALLINT type = 0;
    ASSERT_EQ(SQLGetData(hStmt, 2, SQL_C_SSHORT, &type, sizeof(type), nullptr), SQL_SUCCESS);
    EXPECT_EQ(type, SQL_GUID);
}

// Test: Create table with CHAR(16) CHARACTER SET OCTETS, insert UUID via GEN_UUID()
TEST_F(GuidTest, InsertAndRetrieveUuidBinary) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_UUID_BIN",
        "ID CHAR(16) CHARACTER SET OCTETS NOT NULL, "
        "NAME VARCHAR(50)");

    // Insert using GEN_UUID() explicitly
    ExecDirect("INSERT INTO TEST_UUID_BIN (ID, NAME) VALUES (GEN_UUID(), 'test1')");
    Commit();
    ReallocStmt();

    // Select the raw binary UUID
    ExecDirect("SELECT ID FROM TEST_UUID_BIN");

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    // Retrieve as binary — should be 16 bytes
    unsigned char binaryUuid[16] = {};
    SQLLEN ind = 0;
    ret = SQLGetData(hStmt, 1, SQL_C_BINARY, binaryUuid, sizeof(binaryUuid), &ind);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(ind, 16) << "UUID binary data should be 16 bytes";

    // Verify it's not all zeros (GEN_UUID should produce a random UUID)
    bool allZero = true;
    for (int i = 0; i < 16; i++) {
        if (binaryUuid[i] != 0) { allZero = false; break; }
    }
    EXPECT_FALSE(allZero) << "GEN_UUID should produce a non-zero UUID";
}

// Test: Retrieve UUID as text via UUID_TO_CHAR
TEST_F(GuidTest, UuidToCharReturnsValidFormat) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_UUID_TEXT",
        "ID CHAR(16) CHARACTER SET OCTETS NOT NULL, "
        "NAME VARCHAR(50)");

    ExecDirect("INSERT INTO TEST_UUID_TEXT (ID, NAME) VALUES (GEN_UUID(), 'test_text')");
    Commit();
    ReallocStmt();

    // Retrieve as canonical UUID text via UUID_TO_CHAR
    ExecDirect("SELECT UUID_TO_CHAR(ID) FROM TEST_UUID_TEXT");

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    SQLCHAR uuidText[64] = {};
    SQLLEN ind = 0;
    ret = SQLGetData(hStmt, 1, SQL_C_CHAR, uuidText, sizeof(uuidText), &ind);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    // Should be 36 chars: 8-4-4-4-12
    std::string uuid((char*)uuidText);
    // Trim trailing spaces
    while (!uuid.empty() && uuid.back() == ' ') uuid.pop_back();
    ASSERT_EQ(uuid.length(), 36u) << "UUID text should be 36 chars, got: '" << uuid << "'";
    EXPECT_EQ(uuid[8], '-');
    EXPECT_EQ(uuid[13], '-');
    EXPECT_EQ(uuid[18], '-');
    EXPECT_EQ(uuid[23], '-');
}

// Test: CHAR_TO_UUID roundtrip
TEST_F(GuidTest, CharToUuidRoundtrip) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_UUID_RT",
        "ID CHAR(16) CHARACTER SET OCTETS NOT NULL, "
        "NAME VARCHAR(50)");

    // Insert a known UUID using CHAR_TO_UUID
    ExecDirect("INSERT INTO TEST_UUID_RT (ID, NAME) VALUES "
               "(CHAR_TO_UUID('A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11'), 'roundtrip')");
    Commit();
    ReallocStmt();

    // Read it back as text
    ExecDirect("SELECT UUID_TO_CHAR(ID) FROM TEST_UUID_RT");

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    SQLCHAR uuidText[64] = {};
    SQLLEN ind = 0;
    ret = SQLGetData(hStmt, 1, SQL_C_CHAR, uuidText, sizeof(uuidText), &ind);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    std::string uuid((char*)uuidText);
    while (!uuid.empty() && uuid.back() == ' ') uuid.pop_back();

    // Firebird normalizes to uppercase
    EXPECT_EQ(uuid, "A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11")
        << "UUID roundtrip failed, got: " << uuid;
}

// Test: Multiple UUID inserts produce unique values
TEST_F(GuidTest, GenUuidProducesUniqueValues) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_UUID_UNIQUE",
        "ID CHAR(16) CHARACTER SET OCTETS NOT NULL, "
        "SEQ INTEGER NOT NULL");

    // Insert 5 rows using GEN_UUID() explicitly
    for (int i = 1; i <= 5; i++) {
        char sql[128];
        snprintf(sql, sizeof(sql), "INSERT INTO TEST_UUID_UNIQUE (ID, SEQ) VALUES (GEN_UUID(), %d)", i);
        ExecDirect(sql);
    }
    Commit();
    ReallocStmt();

    // Read all UUIDs
    ExecDirect("SELECT UUID_TO_CHAR(ID) FROM TEST_UUID_UNIQUE ORDER BY SEQ");

    std::vector<std::string> uuids;
    while (true) {
        SQLRETURN ret = SQLFetch(hStmt);
        if (ret == SQL_NO_DATA) break;
        ASSERT_TRUE(SQL_SUCCEEDED(ret));

        SQLCHAR buf[64] = {};
        SQLLEN ind = 0;
        ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, buf, sizeof(buf), &ind), SQL_SUCCESS);
        std::string uuid((char*)buf);
        while (!uuid.empty() && uuid.back() == ' ') uuid.pop_back();
        uuids.push_back(uuid);
    }

    ASSERT_EQ(uuids.size(), 5u);
    // All UUIDs should be unique
    for (size_t i = 0; i < uuids.size(); i++) {
        for (size_t j = i + 1; j < uuids.size(); j++) {
            EXPECT_NE(uuids[i], uuids[j])
                << "UUID " << i << " and " << j << " should be unique";
        }
    }
}

// Test: SQLGUID struct retrieval via SQL_C_GUID (when fetching binary UUID)
TEST_F(GuidTest, RetrieveAsSqlGuidStruct) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_UUID_STRUCT",
        "ID CHAR(16) CHARACTER SET OCTETS NOT NULL");

    // Insert a known UUID
    ExecDirect("INSERT INTO TEST_UUID_STRUCT (ID) VALUES "
               "(CHAR_TO_UUID('A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11'))");
    Commit();
    ReallocStmt();

    ExecDirect("SELECT ID FROM TEST_UUID_STRUCT");

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    SQLGUID guid = {};
    SQLLEN ind = 0;
    ret = SQLGetData(hStmt, 1, SQL_C_GUID, &guid, sizeof(guid), &ind);
    if (ret == SQL_ERROR) {
        EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "07006");
        RecordProperty("GuidConversion", "unsupported 07006");
        return;
    }
    ASSERT_EQ(ret, SQL_SUCCESS) << GetOdbcError(SQL_HANDLE_STMT, hStmt);
    EXPECT_EQ(ind, (SQLLEN)sizeof(SQLGUID));
    EXPECT_EQ(guid.Data1, 0xA0EEBC99u);
    EXPECT_EQ(guid.Data2, 0x9C0B);
    EXPECT_EQ(guid.Data3, 0x4EF8);
    const unsigned char tail[] = {0xBB, 0x6D, 0x6B, 0xB9, 0xBD, 0x38, 0x0A, 0x11};
    EXPECT_EQ(std::memcmp(guid.Data4, tail, sizeof(tail)), 0);
}

// Test: SQLGetTypeInfo for all supported types (coverage test)
TEST_F(GuidTest, TypeInfoCoversAllBaseTypes) {
    REQUIRE_FIREBIRD_CONNECTION();

    // Request all types
    SQLRETURN ret = SQLGetTypeInfo(hStmt, SQL_ALL_TYPES);
    ASSERT_TRUE(SQL_SUCCEEDED(ret)) << GetOdbcError(SQL_HANDLE_STMT, hStmt);

    std::string inventory;
    int count = 0;
    bool hasChar = false, hasVarchar = false, hasInteger = false;
    bool hasBigint = false, hasDouble = false, hasBoolean = false;
    bool hasDate = false, hasTime = false, hasTimestamp = false;

    while ((ret = SQLFetch(hStmt)) != SQL_NO_DATA) {
        ASSERT_TRUE(SQL_SUCCEEDED(ret));
        count++;
        SQLCHAR typeName[128] = {};
        SQLSMALLINT sqlType = 0;
        ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_CHAR, typeName, sizeof(typeName), nullptr), SQL_SUCCESS);
        ASSERT_NE(typeName[0], 0);
        if (!inventory.empty()) inventory += ", ";
        inventory += (char*)typeName;
        ASSERT_EQ(SQLGetData(hStmt, 2, SQL_C_SSHORT, &sqlType, sizeof(sqlType), NULL), SQL_SUCCESS);

        switch (sqlType) {
            case SQL_CHAR: hasChar = true; break;
            case SQL_VARCHAR: hasVarchar = true; break;
            case SQL_INTEGER: hasInteger = true; break;
            case SQL_BIGINT: hasBigint = true; break;
            case SQL_DOUBLE: hasDouble = true; break;
            case SQL_BIT: hasBoolean = true; break;
            case SQL_TYPE_DATE: hasDate = true; break;
            case SQL_TYPE_TIME: hasTime = true; break;
            case SQL_TYPE_TIMESTAMP: hasTimestamp = true; break;
        }
    }

    RecordProperty("TypeNames", inventory);
    EXPECT_GT(count, 10) << "Should report at least 10 supported types";
    EXPECT_TRUE(hasChar) << "SQL_CHAR should be in type list";
    EXPECT_TRUE(hasVarchar) << "SQL_VARCHAR should be in type list";
    EXPECT_TRUE(hasInteger) << "SQL_INTEGER should be in type list";
    EXPECT_TRUE(hasBigint) << "SQL_BIGINT should be in type list";
    EXPECT_TRUE(hasDouble) << "SQL_DOUBLE should be in type list";
    EXPECT_TRUE(hasBoolean) << "SQL_BIT (BOOLEAN) should be in type list";
    EXPECT_TRUE(hasDate) << "SQL_TYPE_DATE should be in type list";
    EXPECT_TRUE(hasTime) << "SQL_TYPE_TIME should be in type list";
    EXPECT_TRUE(hasTimestamp) << "SQL_TYPE_TIMESTAMP should be in type list";
}

// ============================================================
// Firebird 4.0+ specific tests (skip if server version < 4)
// ============================================================

class Fb4PlusTest : public OdbcConnectedTest {
protected:
    void SetUp() override {
        OdbcConnectedTest::SetUp();
        if (HasFatalFailure() || IsSkipped()) return;
        SQLCHAR version[128] = {};
        SQLSMALLINT length = 0;
        ASSERT_EQ(SQLGetInfo(hDbc, SQL_DBMS_VER, version, sizeof(version), &length), SQL_SUCCESS);
        const int major = std::atoi((const char*)version);
        ASSERT_GT(major, 0) << version;
        if (major < 4) GTEST_SKIP() << "Requires Firebird 4.0+ (server is " << version << ")";
    }
};

// Exercise actual engine values independently of SQLGetTypeInfo naming.
// Explicit server casts test SQL execution and transport, not native C bindings.
static void ExpectScalar(SQLHSTMT stmt, const char* sql, const char* expected) {
    ASSERT_EQ(SQLExecDirect(stmt, (SQLCHAR*)sql, SQL_NTS), SQL_SUCCESS)
        << GetOdbcError(SQL_HANDLE_STMT, stmt);
    ASSERT_EQ(SQLFetch(stmt), SQL_SUCCESS);
    SQLCHAR text[128] = {};
    SQLLEN length = -1;
    ASSERT_EQ(SQLGetData(stmt, 1, SQL_C_CHAR, text, sizeof(text), &length), SQL_SUCCESS);
    EXPECT_EQ(length, (SQLLEN)std::strlen(expected));
    EXPECT_STREQ((char*)text, expected);
    EXPECT_EQ(SQLFetch(stmt), SQL_NO_DATA);
}

TEST_F(Fb4PlusTest, Int128BeyondBigintAsText) {
    ExpectScalar(hStmt, "SELECT CAST(CAST('9223372036854775808' AS INT128) AS VARCHAR(40)) FROM RDB$DATABASE",
                 "9223372036854775808");
}

TEST_F(Fb4PlusTest, DecfloatExactArithmetic) {
    ExpectScalar(hStmt, "SELECT IIF(CAST('0.1' AS DECFLOAT(34)) + CAST('0.2' AS DECFLOAT(34)) = 0.3, 1, 0) FROM RDB$DATABASE", "1");
}

TEST_F(Fb4PlusTest, TimeWithZoneOffset) {
    ExpectScalar(hStmt, "SELECT EXTRACT(TIMEZONE_HOUR FROM CAST('12:34:56 +02:00' AS TIME WITH TIME ZONE)) FROM RDB$DATABASE", "2");
}

TEST_F(Fb4PlusTest, TimestampWithZoneOffset) {
    ExpectScalar(hStmt, "SELECT EXTRACT(TIMEZONE_HOUR FROM CAST('2024-02-29 12:34:56 -03:00' AS TIMESTAMP WITH TIME ZONE)) FROM RDB$DATABASE", "-3");
}

TEST_F(Fb4PlusTest, VarbinaryPreservesEmbeddedZero) {
    ExecDirect("SELECT CAST(x'410042' AS VARBINARY(5)) FROM RDB$DATABASE");
    ASSERT_EQ(SQLFetch(hStmt), SQL_SUCCESS);
    unsigned char data[5] = {};
    SQLLEN length = -1;
    ASSERT_EQ(SQLGetData(hStmt, 1, SQL_C_BINARY, data, sizeof(data), &length), SQL_SUCCESS);
    EXPECT_EQ(length, 3);
    EXPECT_EQ(std::memcmp(data, "A\0B", 3), 0);
}

TEST_F(Fb4PlusTest, Binary16PreservesBytes) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_BINARY16",
        "ID BINARY(16) NOT NULL, "
        "NAME VARCHAR(50)");

    ExecDirect("INSERT INTO TEST_BINARY16 (ID, NAME) VALUES (x'000102030405060708090A0B0C0D0E0F', 'binary_test')");
    Commit();
    ReallocStmt();

    ExecDirect("SELECT ID FROM TEST_BINARY16");

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    unsigned char data[16] = {};
    SQLLEN ind = 0;
    ret = SQLGetData(hStmt, 1, SQL_C_BINARY, data, sizeof(data), &ind);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(ind, 16);
    for (int i = 0; i < 16; ++i) EXPECT_EQ(data[i], i);
}

// Test: DECFLOAT column insertion and retrieval on Firebird 4+
TEST_F(Fb4PlusTest, DecfloatInsertAndRetrieve) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_DECFLOAT",
        "VAL DECFLOAT(16)");

    ExecDirect("INSERT INTO TEST_DECFLOAT (VAL) VALUES (3.14159265358979)");
    Commit();
    ReallocStmt();

    ExecDirect("SELECT VAL FROM TEST_DECFLOAT");

    SQLRETURN ret = SQLFetch(hStmt);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));

    double val = 0;
    SQLLEN ind = 0;
    ret = SQLGetData(hStmt, 1, SQL_C_DOUBLE, &val, sizeof(val), &ind);
    ASSERT_TRUE(SQL_SUCCEEDED(ret));
    EXPECT_EQ(ind, (SQLLEN)sizeof(val));
    EXPECT_NEAR(val, 3.14159265358979, 1e-14);
}

// SQLGetData must report a failed conversion as an error, not as a warning.
// Requesting SQL_C_GUID for the OCTETS column is not a supported conversion.
TEST_F(GuidTest, GetDataConversionErrorIsReported) {
    REQUIRE_FIREBIRD_CONNECTION();

    TempTable table(this, "TEST_GETDATA_ERR",
        "ID CHAR(16) CHARACTER SET OCTETS NOT NULL");
    ExecDirect("INSERT INTO TEST_GETDATA_ERR (ID) VALUES "
               "(CHAR_TO_UUID('A0EEBC99-9C0B-4EF8-BB6D-6BB9BD380A11'))");
    Commit();
    ReallocStmt();

    ExecDirect("SELECT ID FROM TEST_GETDATA_ERR");
    ASSERT_TRUE(SQL_SUCCEEDED(SQLFetch(hStmt)));

    SQLGUID guid = {};
    SQLLEN ind = 0;
    SQLRETURN ret = SQLGetData(hStmt, 1, SQL_C_GUID, &guid, sizeof(guid), &ind);
    if (ret == SQL_SUCCESS) return;  // a driver that converts GUIDs has nothing to report
    EXPECT_EQ(ret, SQL_ERROR) << "an unsupported conversion must not be SQL_SUCCESS_WITH_INFO";
    EXPECT_EQ(GetSqlState(SQL_HANDLE_STMT, hStmt), "07006");
}
