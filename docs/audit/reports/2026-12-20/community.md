**English** | [Español](community.es.md)

# ODBC tracker and changes proposed by the community

Published after the analysis: [PR #53](https://github.com/jabrugger/firebird-odbc-driver/pull/53), [adoption plan #63](https://github.com/jabrugger/firebird-odbc-driver/issues/63) and the [index of created and updated issues](github.md). Notes in this document saying nothing had been published refer to the initial review phase; no community PR was merged.

Review of 2026-12-20 over checkout `35fae3e`. It complements [the audit](audit.md). The bodies of the fork's 52 open issues were compared with the 22 of the official project, and the code and test patches of 15 focused PRs were reviewed. The architectural PR #283 was assessed by scope, description and status; its full 604-file diff was not audited. No PRs were applied and no issues or comments were published.

## Acceptance criterion

The documented ODBC contract comes first: exact types, widths, lengths, SQLSTATE, states and capabilities. Where an ambiguity remains, the SQL Server ODBC driver serves as an interoperability reference; its extensions and engine particularities do not replace ODBC requirements nor are they imposed on Firebird. Driver Manager behavior must also be told apart from driver behavior.

Tests must check observable results and effects, not only SQL_SUCCESS. A small change can be accepted if its regression reproduces the defect and covers the relevant outputs; if it is partial, it is extended before being considered validated. A real failure stays in the suite instead of changing the expectation to fit the implementation.

## Is there a separate tracker with missing reports?

The [official tracker page](https://www.firebirdsql.org/en/issue-tracker/) links the ODBC driver to the **GitHub Issues of the FirebirdSQL/firebird-odbc-driver repository**. The historical Jira tracker `tracker.firebirdsql.org/browse/ODBC` was not reachable with the web tool during this review, so an exhaustive reconciliation of all its records cannot be guaranteed.

The migration of historical samples was checked: ODBC-183 is at [#172](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/172), ODBC-124 at [#121](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/121), ODBC-135 at [#132](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/132) and ODBC-115 at [#112](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/112). They are closed; they should not be duplicated as new defects without reproducing a regression.

**There are cases in the official tracker with no specific equivalent report in the fork.** A broad match of area does not mean the same scenario is covered. The table below helps decide what to add to the local backlog; it does not mean these are new issues for upstream.

| Open official report | Coverage in the fork / recommended action |
|---|---|
| [#300](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/300), BIGINT stays NULL after a CHAR bind | A specific case is missing. High priority: silent corruption; candidate for adopting #302 with its regressions. |
| [#301](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/301), prepare discards rowset pointers | The specific scenario is missing. Add it with #303. |
| [#306](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/306), offset with column-wise binding | #40 covers other rowset problems, but not this cause. Add a regression and #315. |
| [#307](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/307), KEYSET_SIZE changes ROW_ARRAY_SIZE | #12 mentions the missing getter, but not the setter that changes the capacity. Complete the issue or record the specific defect; #314 addresses it. |
| [#309](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/309), dangling pointer after a batch error | #35 deals with other lifetimes. This specific exception path is missing; add #313 and its dependencies. |
| [#295](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/295), GUID sent as wrong bytes/text | #39 only mentions GUID truncation on output; it does not cover this input binding. Add a case and evaluate #296. |
| [#145 / ODBC148](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/145), ROLLBACK TO rolls back everything | A specific functional report is missing; #32 only mentions skipped tests. The local parser treats any ROLLBACK prefix as a full rollback (`IscConnection.cpp:1452`). Add a transactional reproduction before fixing. |
| [#110 / ODBC113](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/110), RowCount after rollback to savepoint without diagnostic | Related to #10/#41, but the scenario is not described. Keep it as a savepoint/diagnostic regression. |
| [#269](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/269), BLOB with Delphi RequestLive | A specific interoperability scenario is missing. It needs reproduction with Delphi/BDE; generic BLOB tests do not cover it. |
| [#271](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/271), alias for the old driver name | A local request is missing. It is a compatibility/installer decision, separate from security or ODBC compliance. |
| [#316](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/316), descriptors and ABI | Partly covered by #9/#38; deferred filling and some fields are missing. Link #317 and complete the regressions. |
| [#299](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/299), array stride | #24/#40 do not detail the stride when BufferLength is zero. Add the specific case with #308. |
| [#175 / ODBC187](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/175), bulk inserts only the first row | Related to #299, but do not assume the same cause for SQLParamOptions and the prepare/setter/execute order. Test both orders. |
| [#188 / ODBC202](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/188), GetConnectAttr | Covered by #11/#36; the length failure was reproduced in the audit. |
| [#190 / ODBC207](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/190), wide GetData crash | Area covered by #7/#13/#39; it still has to be shown that the historical case keeps failing on its platform. |
| [#200 / ODBC218](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/200), Azure/ADO.NET | No specific local scenario; associating it with any crash is not enough. Reproduce with ADO.NET and a large dataset before adding a confirmed defect. |
| [#197 / ODBC215](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/197), internal imported/exported keys | Specific tasks are missing: both methods are still stubs. SQLForeignKeys uses getCrossReference, which does exist; do not declare the whole ODBC foreign key API absent because of this. |
| [#119 / ODBC122](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/119), short TYPE_NAME | Verify closure or regression before duplicating: in this checkout TYPE_NAME/LOCAL_TYPE_NAME already reserve 52 (`TypesResultSet.cpp:203,215`), not the original 33/34. |
| [#320](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/320), Unicode in driver 2.0.5 | A legacy report about another version; do not assume #7 solves it, nor reproduce it using only Firebird 3. |
| [#246](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/246), update the release | A historical publishing task, not a new defect of the checkout; revalidate against releases before carrying it over. |
| [#287](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/287), vNext plan | A planning document; link it, do not turn it wholesale into a local bug. |
| [#312](https://github.com/FirebirdSQL/firebird-odbc-driver/issues/312), rc2 order | Useful for PR dependencies; not another driver defect. |

There are also fixes described directly in PRs without a specific fork issue: #292 (numeric to VARCHAR conversion on repeated executions) and #319 (LOCKTIMEOUT blocked by a version condition). The latter is not the same contract as QUERY_TIMEOUT in #26: the local code checks `majorFb == 2` before including the lock timeout, although this driver requires Firebird 3+.

## PRs: what to adopt and in what order

The [JSON capture](../../evidence/2026-12-20/data/community.json) keeps every head SHA and the checks queried. The 14 non-draft PRs had 10 successful checks each, including Windows/Linux and Valgrind. That vouches for the author's CI on that revision, **not** for a local validation of its integration or an absence of skips. Those branches were not applied or compiled in this audit.

| PR | Recommendation and evidence |
|---|---|
| [#303](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/303) | **First batch.** Two removals preserve the IRD pointers; four regressions test prepare/execdirect/order/reuse. Fixes finding 9. |
| [#304](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/304) | **First batch.** Getters for eight attributes, with nine test round trips. Independent of the large functional changes. It does not by itself implement those attributes. |
| [#314](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/314) | **First batch.** Separates keyset/rowset and adds HY007; three regressions. Fixes a risk of writing past the application's buffer, finding 6. |
| [#302](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/302) | **First batch.** Describes parameters from the prepare snapshot instead of the sqlvar mutated by conversions. Five regressions cover NULL, rebind, reset and metadata. No specific fork issue; high priority because of silent loss. |
| [#305](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/305) | **After #303.** Extends tests of rowsets, layouts, cursors and catalogs. Includes the offset defect as a pending case; adding the test is not solving it. |
| [#315](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/315) | **After #303/#305.** Fixes per-column displacement plus base offset in both fetch paths and stops using the offset as a counter. Fixes finding 7. |
| [#317](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/317) | **After #314.** Completes IRD/IPD, datetime types, sizes and Linux signatures. Relevant 64-bit and metadata regressions. Does not solve all the SQLCopyDesc, negative index or exception problems of #9/#27: do not close those issues entirely. |
| [#308](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/308) | **Adopt along with its chain, extending coverage.** Fixes zero stride and late choice of executor; a user confirmed the fix on Linux. The size fallback applies only if sizeColumnExtendedFetch is zero: for fixed types ODBC also ignores a non-zero BufferLength. Add sizes deliberately different from sizeof(T) and non-zero byte offsets. |
| [#310](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/310) | **After #308.** Honors SQL_PARAM_IGNORE and statuses. Review the processed counter, ignored rows and mid-batch errors together with #313. |
| [#311](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/311) | **After #310.** Accumulates row count and changes capabilities to NO_BATCH/NO_SELECT instead of promising per-set results it does not expose. Includes INSERT/UPDATE regressions. |
| [#313](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/313) | **Complete the chain #308→#310→#311→#313.** Restores descriptor/converter in catch(...), marks the failed set and rethrows. Server error and reuse regression. Avoid shipping only #308: the dangling pointer of finding 5 would remain. |
| [#292](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/292) | **Second batch, high priority.** Fixes the precision snapshot, wire/text conversion and persistent NULL. Includes tests with a procedure, DML and rebind. Test together with #302 because both touch parameter description/conversion; individual green CI does not replace that trial. |
| [#296](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/296) | **Second batch.** The current head tells OCTETS apart by sqlcharset, handles staging and covers NULL→value. Eight regressions cover CHAR/VARCHAR OCTETS, insufficient/excess size and wrong targets. Review endianness and columns of different charsets. It does not amount to implementing the whole SQL_GUID mapping of the driver. |
| [#319](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/319) | **Useful small fix, but lacking a regression.** Removes three majorFb==2 conditions that prevented applying the lock timeout on FB3+. Before adopting it, add two connections with a lock conflict, measure expiry with tolerance and check NOWAIT/zero timeout without blocking indefinitely. No tests are added in this PR. |
| [#291](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/291) | **Do not adopt as is.** Draft; 4 Linux checks fail, 5 Windows checks pass; there is a CHANGES_REQUESTED. It keeps reading/restoring through wchar_t* and reduces non-ASCII characters to their low byte. The [reviewer expressly points out the pending accesses](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/291#issuecomment-4283667546). Rewrite the codec and cover non-ASCII text, not only ASCII fixtures. |
| [#283](https://github.com/FirebirdSQL/firebird-odbc-driver/pull/283) | **Keep as an architectural reference.** Draft/RFC, not mergeable and with no checks returned for its head. 604 files; removes ODBC escapes, setup UI and DTC. Its own description asks not to merge it. Extract focused improvements while keeping functionality and validation. |

Diffs of stacked PRs include their parents' commits. Do not apply each full diff as if they were independent changes: tests and patches would be duplicated. Respect the chain or select each PR's own commits after checking ancestors. The recommendations depend on the captured head SHAs; revalidate them if they change.

## Validation still needed before adopting

- Run each batch in a separate checkout, with new regressions active and compared against the base: confirm the case fails before and passes after.
- For arrays, cover fixed types with zero, correct and incorrect BufferLength, byte offsets, NULL, ignored rows, mid-batch error and reuse.
- For rowsets, cover both fetch paths, row-wise and column-wise binding, non-zero offsets, a partial last block and sentinels around the buffers.
- For descriptors, check complete fields and widths, independent copy and reads before and after bind/execute; not only SQL_DESC_COUNT.
- For Unicode, use SQLWCHAR with non-ASCII text, explicit lengths without terminator and immutable inputs, plus ASan on Linux. For #319, add a real contention regression.

The local reference suite had already run 222 cases and skipped 166 before the tests were corrected. Later test changes and their results are documented in the main audit; they do not alter the CI evidence of the community branches.

The corrected suite ran 490 cases: 309 passed, 158 skipped and 23 failed. The regressions provide concrete LOG, LENGTH, DAYOFYEAR and DATABASE scenarios that do not appear as specific issues among the 52 fork bodies reviewed; they complete the evidence of wrong capabilities in #25/#42. The upstream search found no clearly titled or specific issue for these same four cases; this does not guarantee they are not mentioned within plan #287 or historical discussions. The SQLNativeSqlW length and the OCTET_LENGTH width complement #7/#9/#38. These concrete scenarios should be recorded or linked to the remediation plan, avoiding another generic "incomplete ODBC" entry. No new issues were published.
