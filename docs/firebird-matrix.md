# Firebird ODBC compatibility matrix

On 2026-12-20 the fork tested the latest stable patch of **each maintained Firebird major version** listed by the [Firebird project](https://www.firebirdsql.org/en/downloads/). The results apply to [source 2162f96](https://github.com/jabrugger/firebird-odbc-driver/commit/2162f96cb5d2d65e04925e800a0b2716e149a54a) on the remediation branch. They do not certify a released driver or the default branch.

| Embedded engine | Windows x64 build | Discovered | Passed | Skipped | Failed |
| --- | --- | ---: | ---: | ---: | ---: |
| [3.0.14](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.14) | 33856 | 497 | 347 | 150 | 0 |
| [4.0.7](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.7) | 3271 | 497 | 354 | 143 | 0 |
| [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 1812 | 497 | 354 | 143 | 0 |

## What changed

The [audit baseline](../AUDIT_2026-12-20.md) on Firebird 3.0.10 had 309 passes, 158 skips and 23 failures with the corrected tests. **All 23 named failures ran and passed on all three engines.** Seven new cases passed. One previously skipped null-handle test and seven UUID and metadata tests now run on every engine. Seven more cases run on Firebird 4 and 5. The baseline did not include Firebird 4 or 5.

- **#1** — Diagnostics now preserve literal percent signs. Before the change the server identifier `MISSING%%TABLE` became `MISSING%TABLE`. The regression failed on the original DLL and passed after the fix on the same 3.0.10 engine.
- **#6 and #7** — Native SQL entry points reject null connection handles. The wide path counts characters, respects explicit input lengths and reports full length and SQLSTATE 01004 on truncation. Other API entry points and Unix Unicode behavior still require review.
- **#9 and #38** — Bound application row descriptors retain the buffer octet length. The getter writes a full SQLLEN. Other descriptor fields and index validation remain open.
- **#54–#57** — Direct and prepared execution now cover LOG as the natural logarithm, LENGTH excluding trailing spaces, one-based DAYOFYEAR and the standard DATABASE() escape. Additional tests exercise nested calls and arithmetic precedence.

Use the [ODBC reference](https://learn.microsoft.com/en-us/sql/odbc/reference/) as the acceptance criterion. Use Microsoft ODBC Driver for SQL Server as a secondary comparison when the specification leaves a choice. No SQL Server comparison was run for this matrix.

## Reproduction and limits

The same Release x64 DLL was built with MSVC 19.52 and Firebird 5.0.2 headers. Each official ZIP was verified against its release digest. Each run used its matching isql and fbclient, a new UTF8 database with 8192-byte pages, and a temporary user DSN. The test queried ENGINE_VERSION via ODBC and compared it with isql. The installed 3.0.10 service was left intact.

Follow the [Windows runner instructions](../tests/README.md#running-the-tests). The table uses one GoogleTest process per engine. The [machine-readable results](../audit/2026-12-20/firebird-matrix-expanded.json) record package and DLL hashes, every case, the 23 prior failures and skip reasons. CTest per case also passed on an earlier build with 492 tests per engine (334 passed and 158 skipped).

## UUID and newer Firebird types

[The first patch](https://github.com/jabrugger/firebird-odbc-driver/pull/64) had 340 passes and 157 skips per engine. Its [original results](../audit/2026-12-20/firebird-matrix.json) preserve that checkpoint. Removing the unconditional Phase 8 skips exposed 4 failed assertions on 3 and 10 on each of 4 and 5. Several were feature requests. A generic 16-byte value need not be a UUID. [SQLGetTypeInfo](https://learn.microsoft.com/en-us/sql/odbc/reference/syntax/sqlgettypeinfo-function) allows an empty result for an unsupported type.

- The tests now check UUID generation, text round trips, binary retrieval and agreement between filtered and unfiltered type metadata. The driver does not advertise SQL_GUID. Requesting SQL_C_GUID for the tested OCTETS column produced SQL_SUCCESS_WITH_INFO with 07006 before the #39 fix. It now returns SQL_ERROR with 07006. This verifies error reporting. Native GUID conversion and the separate input binding problem (#60) remain open.
- Firebird 4 and 5 additionally exercised INT128 beyond BIGINT through a server cast, exact DECFLOAT arithmetic, DECFLOAT retrieval as double, positive and negative time zone offsets, BINARY(16) and VARBINARY with zero bytes. Server expressions verify SQL execution and result transport. They do not exercise native bindings for INT128 or zoned types.
- The inventory from SQLGetTypeInfo still omits INT128, DECFLOAT, TIME WITH TIME ZONE, TIMESTAMP WITH TIME ZONE, BINARY and VARBINARY by those names. The evidence includes the returned names. This metadata gap remains tracked separately.
- The remaining 143 common skips include 64 other null-handle cases. Firebird 3 also skips seven cases that require Firebird 4+. Remote authentication, network behavior, Linux, 32-bit builds and sanitizers were outside this run.

## Next priorities

1. Address connection parsing, catalog SQL construction and remaining handle, Unicode and buffer safety issues (#2, #4, #6, #7, #36).
2. Cover transaction preservation and array error handling (#61, #35, #24) and extend descriptor validation (#9, #38).
3. Restore skipped coverage (#32), including native type mappings and GUID binding (#60). Validate community changes in dependency order with before-and-after evidence.

See the [remediation tracker](https://github.com/jabrugger/firebird-odbc-driver/issues/63) and [community PR review](../AUDIT_COMMUNITY_2026-12-20.md).
