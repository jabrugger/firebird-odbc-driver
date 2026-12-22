**English** | [Español](second-pass.es.md)

# Second triage pass, 2026-12-22

Scope: the 32 issues left unverified after the [first pass](triage.md), on 4ee928a, Windows x64, Firebird 5.0.4. No code was changed.

| Result | Issues |
|---|---|
| Block v4.0.0-rc1 (`rc1-blocker`) | [#12](https://github.com/jabrugger/firebird-odbc-driver/issues/12), [#16](https://github.com/jabrugger/firebird-odbc-driver/issues/16), [#23](https://github.com/jabrugger/firebird-odbc-driver/issues/23), [#27](https://github.com/jabrugger/firebird-odbc-driver/issues/27), [#39](https://github.com/jabrugger/firebird-odbc-driver/issues/39) |
| Do not block (`known-limitation`) | [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9), [#11](https://github.com/jabrugger/firebird-odbc-driver/issues/11), [#13](https://github.com/jabrugger/firebird-odbc-driver/issues/13), [#18](https://github.com/jabrugger/firebird-odbc-driver/issues/18), [#19](https://github.com/jabrugger/firebird-odbc-driver/issues/19), [#20](https://github.com/jabrugger/firebird-odbc-driver/issues/20), [#22](https://github.com/jabrugger/firebird-odbc-driver/issues/22), [#24](https://github.com/jabrugger/firebird-odbc-driver/issues/24), [#25](https://github.com/jabrugger/firebird-odbc-driver/issues/25), [#26](https://github.com/jabrugger/firebird-odbc-driver/issues/26), [#30](https://github.com/jabrugger/firebird-odbc-driver/issues/30), [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31), [#32](https://github.com/jabrugger/firebird-odbc-driver/issues/32), [#37](https://github.com/jabrugger/firebird-odbc-driver/issues/37), [#40](https://github.com/jabrugger/firebird-odbc-driver/issues/40), [#41](https://github.com/jabrugger/firebird-odbc-driver/issues/41), [#42](https://github.com/jabrugger/firebird-odbc-driver/issues/42), [#51](https://github.com/jabrugger/firebird-odbc-driver/issues/51) |
| Still unverified (`needs-verification`) | [#7](https://github.com/jabrugger/firebird-odbc-driver/issues/7), [#10](https://github.com/jabrugger/firebird-odbc-driver/issues/10), [#28](https://github.com/jabrugger/firebird-odbc-driver/issues/28), [#29](https://github.com/jabrugger/firebird-odbc-driver/issues/29), [#33](https://github.com/jabrugger/firebird-odbc-driver/issues/33), [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34), [#35](https://github.com/jabrugger/firebird-odbc-driver/issues/35), [#38](https://github.com/jabrugger/firebird-odbc-driver/issues/38), [#52](https://github.com/jabrugger/firebird-odbc-driver/issues/52) |

## Reproduced blockers

| Issue | What happens |
|---|---|
| #12 | `SQL_ATTR_KEYSET_SIZE` changes the row array size; one fetch overwrites application memory. |
| #16 | Reading a `CHAR(1000)[100]` array column terminates the process. |
| #23 | Connection attribute 4000 (shared connection) followed by a statement raises an access violation. |
| #27 | A failed commit when enabling autocommit lets a C++ exception reach the application. |
| #39 | Numeric narrowing returns wrong values with `SQL_SUCCESS` instead of 22003. |

## Method and limits

The blockers were reproduced with temporary tests, not committed: each fix needs its own regression test. Other issues were checked by probing single claims, by reading code, or, for conformance and hardening items, from a DeepSeek Flash review. `known-limitation` means no crash or silent data change was found in what was checked, not that the issue is resolved. The unverified items need Linux, the setup dialog, the services API or MSDTC, or were not probed.
