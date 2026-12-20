# Firebird ODBC compatibility matrix

On 2026-12-20 the fork tested the latest stable patch of **each maintained Firebird major version** listed by the [Firebird project](https://www.firebirdsql.org/en/downloads/). The results apply to [source 75e433c](https://github.com/jabrugger/firebird-odbc-driver/commit/75e433cf965f188ec90604a2a8f3db694254a745) on the remediation branch. They do not certify a released driver or the default branch.

| Embedded engine | Windows x64 build | Discovered | Passed | Skipped | Failed |
| --- | --- | ---: | ---: | ---: | ---: |
| [3.0.14](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.14) | 33856 | 497 | 340 | 157 | 0 |
| [4.0.7](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.7) | 3271 | 497 | 340 | 157 | 0 |
| [5.0.4](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.4) | 1812 | 497 | 340 | 157 | 0 |

## What changed

The [audit baseline](../AUDIT_2026-12-20.md) on Firebird 3.0.10 had 309 passes, 158 skips and 23 failures with the corrected tests. **All 23 named failures ran and passed on all three engines.** Seven new cases passed and one previously skipped null-handle test ran. The baseline did not include Firebird 4 or 5.

- **#1** — Diagnostics now preserve literal percent signs. Before the change the server identifier `MISSING%%TABLE` became `MISSING%TABLE`. The regression failed on the original DLL and passed after the fix on the same 3.0.10 engine.
- **#6 and #7** — Native SQL entry points reject null connection handles. The wide path counts characters, respects explicit input lengths and reports full length and SQLSTATE 01004 on truncation. Other API entry points and Unix Unicode behavior still require review.
- **#9 and #38** — Bound application row descriptors retain the buffer octet length. The getter writes a full SQLLEN. Other descriptor fields and index validation remain open.
- **#54–#57** — Direct and prepared execution now cover LOG as the natural logarithm, LENGTH excluding trailing spaces, one-based DAYOFYEAR and the standard DATABASE() escape. Additional tests exercise nested calls and arithmetic precedence.

Use the [ODBC reference](https://learn.microsoft.com/en-us/sql/odbc/reference/) as the acceptance criterion. Use Microsoft ODBC Driver for SQL Server as a secondary comparison when the specification leaves a choice. No SQL Server comparison was run for this matrix.

## Reproduction and limits

The same Release x64 DLL was built with MSVC 19.52 and Firebird 5.0.2 headers. Each official ZIP was verified against its release digest. Each run used its matching isql and fbclient, a new UTF8 database with 8192-byte pages, and a temporary user DSN. The test queried ENGINE_VERSION via ODBC and compared it with isql. The installed 3.0.10 service was left intact.

Follow the [Windows runner instructions](../tests/README.md#running-the-tests). The table uses one GoogleTest process per engine. The [machine-readable results](../audit/2026-12-20/firebird-matrix.json) record package and DLL hashes, every case, the 23 prior failures and skip reasons. CTest per case also passed on an earlier build with 492 tests per engine (334 passed and 158 skipped).

The same 157 cases were skipped on all three engines. These include 64 other null-handle cases and 14 GUID and Firebird 4+ cases disabled in the suite even on newer engines. The matrix does not establish INT128, DECFLOAT, time zone or GUID support. Remote authentication, network behavior, Linux, 32-bit builds and sanitizers were outside this run.

## Next priorities

1. Address connection parsing, catalog SQL construction and remaining handle, Unicode and buffer safety issues (#2, #4, #6, #7, #36).
2. Cover transaction preservation and array error handling (#61, #35, #24) and extend descriptor validation (#9, #38).
3. Restore skipped coverage (#32), including version-specific types and GUID binding (#60). Validate community changes in dependency order with before-and-after evidence.

See the [remediation tracker](https://github.com/jabrugger/firebird-odbc-driver/issues/63) and [community PR review](../AUDIT_COMMUNITY_2026-12-20.md).
