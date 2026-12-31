**English** | [Español](firebird-matrix.es.md)

# Firebird ODBC compatibility matrix

Results of [the CI](https://github.com/jabrugger/firebird-odbc-driver/actions/workflows/build-and-test.yml) with the code of 4.0.0-rc1 and the latest release of each major version of Firebird. The same tests run on every change.

| System | Firebird | Engine | Tests | Passed | Skipped | Failed |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| Windows x64 | [3.0.15](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.15) | embedded | 1316 | 1245 | 71 | 0 |
| Windows x64 | [4.0.8](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.8) | embedded | 1316 | 1278 | 38 | 0 |
| Windows x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embedded | 1316 | 1278 | 38 | 0 |
| Windows x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | TCP | 1316 | 1291 | 25 | 0 |
| Windows x86 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embedded | 1316 | 1278 | 38 | 0 |
| Windows ARM64 | 5.0 branch | embedded | 1316 | 1272 | 44 | 0 |
| Linux x64 | [3.0.15](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.15) | embedded | 1309 | 1253 | 56 | 0 |
| Linux x64 | [3.0.15](https://github.com/FirebirdSQL/firebird/releases/tag/v3.0.15) | TCP | 1309 | 1266 | 43 | 0 |
| Linux x64 | [4.0.8](https://github.com/FirebirdSQL/firebird/releases/tag/v4.0.8) | embedded | 1309 | 1291 | 18 | 0 |
| Linux x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embedded | 1309 | 1291 | 18 | 0 |
| Linux x64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | TCP | 1309 | 1304 | 5 | 0 |
| Linux ARM64 | [5.0.5](https://github.com/FirebirdSQL/firebird/releases/tag/v5.0.5) | embedded | 1309 | 1291 | 18 | 0 |

These are the results with UTF8. The same jobs run almost all tests again on databases with WIN1252, ISO8859_1 and NONE, and 220 of them on one more: 0 failed.

The tests also run on Linux x64 with AddressSanitizer, UndefinedBehaviorSanitizer and Valgrind, and those with several threads with ThreadSanitizer, with no errors.

## Skipped tests

- **Embedded engine** (14): 13 need a server on the network, and one a server that checks passwords. The rows with TCP run them, and skip one that needs the embedded engine.
- **Firebird 3** (38 on Linux, 33 more than the other versions on Windows): they use types or functions that exist since Firebird 4.
- **Windows** (24): most reset a pooled connection as unixODBC does. The driver manager of Windows does not let a program ask for that; other tests check its own pool.
- **Linux** (4): three check paths of Windows, and one depends on how unixODBC works.
- **Windows ARM64** (6 more): five need distributed transactions (MSDTC), which that system in the CI does not offer to the tests, and one an example library that its Firebird build does not include.

## Not covered

- Firebird has no official version for Windows ARM64. The tests use a build of its 5.0 branch.
- macOS (Apple silicon) has its own CI job with Firebird 5.0.5, but its machine is often not available. All its tests passed the last time it ran.
- Firebird 6 is left out until it has a release candidate.
