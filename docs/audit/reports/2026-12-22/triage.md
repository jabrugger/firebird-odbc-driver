**English** | [Español](triage.es.md)

# Issue triage, 2026-12-22

Scope: the 40 open issues of the fork, checked against commit 9fb4a6c. #63 is the tracker and stays open.

| Result | Issues |
|---|---|
| Closed with evidence | [#14](https://github.com/jabrugger/firebird-odbc-driver/issues/14), [#43](https://github.com/jabrugger/firebird-odbc-driver/issues/43) |
| Blocks v4.0.0-rc1 (`rc1-blocker`) | [#5](https://github.com/jabrugger/firebird-odbc-driver/issues/5), [#7](https://github.com/jabrugger/firebird-odbc-driver/issues/7), [#12](https://github.com/jabrugger/firebird-odbc-driver/issues/12), [#39](https://github.com/jabrugger/firebird-odbc-driver/issues/39), [#40](https://github.com/jabrugger/firebird-odbc-driver/issues/40) |
| Does not block (`known-limitation`) | [#3](https://github.com/jabrugger/firebird-odbc-driver/issues/3), [#6](https://github.com/jabrugger/firebird-odbc-driver/issues/6), [#17](https://github.com/jabrugger/firebird-odbc-driver/issues/17), [#45](https://github.com/jabrugger/firebird-odbc-driver/issues/45) |
| Not yet verified (`needs-verification`) | [#9](https://github.com/jabrugger/firebird-odbc-driver/issues/9), [#10](https://github.com/jabrugger/firebird-odbc-driver/issues/10), [#11](https://github.com/jabrugger/firebird-odbc-driver/issues/11), [#13](https://github.com/jabrugger/firebird-odbc-driver/issues/13), [#16](https://github.com/jabrugger/firebird-odbc-driver/issues/16), [#18](https://github.com/jabrugger/firebird-odbc-driver/issues/18), [#19](https://github.com/jabrugger/firebird-odbc-driver/issues/19), [#20](https://github.com/jabrugger/firebird-odbc-driver/issues/20), [#22](https://github.com/jabrugger/firebird-odbc-driver/issues/22), [#23](https://github.com/jabrugger/firebird-odbc-driver/issues/23), [#24](https://github.com/jabrugger/firebird-odbc-driver/issues/24), [#25](https://github.com/jabrugger/firebird-odbc-driver/issues/25), [#26](https://github.com/jabrugger/firebird-odbc-driver/issues/26), [#27](https://github.com/jabrugger/firebird-odbc-driver/issues/27), [#28](https://github.com/jabrugger/firebird-odbc-driver/issues/28), [#29](https://github.com/jabrugger/firebird-odbc-driver/issues/29), [#30](https://github.com/jabrugger/firebird-odbc-driver/issues/30), [#31](https://github.com/jabrugger/firebird-odbc-driver/issues/31), [#32](https://github.com/jabrugger/firebird-odbc-driver/issues/32), [#33](https://github.com/jabrugger/firebird-odbc-driver/issues/33), [#34](https://github.com/jabrugger/firebird-odbc-driver/issues/34), [#35](https://github.com/jabrugger/firebird-odbc-driver/issues/35), [#37](https://github.com/jabrugger/firebird-odbc-driver/issues/37), [#38](https://github.com/jabrugger/firebird-odbc-driver/issues/38), [#41](https://github.com/jabrugger/firebird-odbc-driver/issues/41), [#42](https://github.com/jabrugger/firebird-odbc-driver/issues/42), [#51](https://github.com/jabrugger/firebird-odbc-driver/issues/51), [#52](https://github.com/jabrugger/firebird-odbc-driver/issues/52) |

## Blockers

| Issue | What remains |
|---|---|
| #5 | float/double to SQL_C_WCHAR overflows the buffer on Linux and does not report truncation. |
| #7 | Date, time and string conversions write wchar_t into SQLWCHAR buffers on Linux. |
| #12 | An application-owned descriptor is destroyed with the statement and freed twice. |
| #39 | String to numeric conversion accepts invalid text: 12abc becomes 12. |
| #40 | Column-wise binding with a row bind offset overwrites the first row. |

## Method and limits

DeepSeek Flash read every issue against the source. The closed issues, the blockers and the known limitations were then checked by hand, by reading the code; the blockers were not reproduced with a test. The `needs-verification` issues have not been checked by hand: some may be blockers, above all those about buffers and BLOBs (#13, #16, #18, #19) and threads (#33, #34).
