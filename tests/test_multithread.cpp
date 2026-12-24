// tests/test_multithread.cpp — Uso del driver desde varios hilos (issue #34)
//
// Pruebas de concurrencia a través del Driver Manager, con std::thread:
//  (a) N hilos, cada uno con su propia conexión: conectar, consultar,
//      preparar/ejecutar con parámetros y desconectar, en bucle.
//  (b) N hilos que comparten una conexión, cada uno con su statement.
//  (c) SQLEndTran sobre el entorno mientras otros hilos ejecutan.
//  (d) Desconectar una conexión mientras otro hilo ejecuta en ella.
//
// Cada prueba tiene un límite de tiempo: si hay un deadlock la prueba falla en
// lugar de colgar la suite. Los hilos toleran errores ODBC; lo que se valida es
// que no haya caídas ni cuelgues.

#include "test_helpers.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace {

// Latch que los hilos trabajadores marcan al terminar. El hilo de la prueba
// espera con plazo; si se agota, se interpreta como deadlock.
class CompletionLatch {
public:
    explicit CompletionLatch(int total) : total_(total) {}

    void signal() {
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (++done_ >= total_)
                ready_ = true;
        }
        cv_.notify_all();
    }

    bool waitFor(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(mu_);
        return cv_.wait_for(lk, timeout, [this] { return ready_; });
    }

private:
    int total_;
    int done_ = 0;
    bool ready_ = false;
    std::mutex mu_;
    std::condition_variable cv_;
};

// Si la prueba terminó dentro del plazo, une los hilos; si no, los desacopla
// para que el proceso pueda terminar (no se pueden matar de forma portable).
void JoinOrDetach(std::vector<std::thread>& threads, bool completed) {
    for (auto& t : threads) {
        if (t.joinable()) {
            if (completed)
                t.join();
            else
                t.detach();
        }
    }
}

// Conecta un entorno + conexión completamente independientes.
bool ConnectStandalone(SQLHENV& env, SQLHDBC& dbc, const std::string& connStr) {
    env = SQL_NULL_HENV;
    dbc = SQL_NULL_HDBC;
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env)))
        return false;
    SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, env, &dbc)))
        return false;
    SQLCHAR out[1024];
    SQLSMALLINT outLen = 0;
    SQLRETURN rc = SQLDriverConnect(dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                    out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT);
    return SQL_SUCCEEDED(rc);
}

// Conecta una conexión adicional sobre un entorno ya existente.
bool ConnectOnEnv(SQLHENV env, SQLHDBC& dbc, const std::string& connStr) {
    dbc = SQL_NULL_HDBC;
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, env, &dbc)))
        return false;
    SQLCHAR out[1024];
    SQLSMALLINT outLen = 0;
    SQLRETURN rc = SQLDriverConnect(dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                    out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT);
    return SQL_SUCCEEDED(rc);
}

// Ejecuta una consulta sencilla y un prepared/execute con parámetro sobre un
// statement recién asignado en la conexión dada. Devuelve false si algo falla
// (los hilos toleran errores ODBC; solo importa que no haya caída ni cuelgue).
bool ExerciseStatement(SQLHDBC dbc) {
    SQLHSTMT stmt = SQL_NULL_HSTMT;
    if (!SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, dbc, &stmt)))
        return false;

    bool ok = SQL_SUCCEEDED(
        SQLExecDirect(stmt, (SQLCHAR*)"SELECT 1 FROM RDB$DATABASE", SQL_NTS));

    if (ok) {
        SQLRETURN rc;
        while ((rc = SQLFetch(stmt)) == SQL_SUCCESS || rc == SQL_SUCCESS_WITH_INFO) {}
        ok = (rc == SQL_NO_DATA);
    }

    if (ok) {
        ok = SQL_SUCCEEDED(
            SQLPrepare(stmt, (SQLCHAR*)"SELECT CAST(? AS INTEGER) FROM RDB$DATABASE", SQL_NTS));
        if (ok) {
            SQLINTEGER val = 42;
            SQLLEN ind = 0;
            SQLBindParameter(stmt, 1, SQL_PARAM_INPUT, SQL_C_SLONG, SQL_INTEGER, 0, 0,
                             &val, 0, &ind);
            ok = SQL_SUCCEEDED(SQLExecute(stmt));
            if (ok) {
                SQLINTEGER outVal = 0;
                SQLLEN outInd = 0;
                SQLBindCol(stmt, 1, SQL_C_SLONG, &outVal, 0, &outInd);
                ok = SQL_SUCCEEDED(SQLFetch(stmt)) && outVal == 42;
            }
        }
    }

    SQLFreeHandle(SQL_HANDLE_STMT, stmt);
    return ok;
}

// Query costosa (bucle PSQL) para que una única llamada a SQLExecDirect
// mantenga la conexión ocupada el tiempo suficiente en las pruebas (c) y (d).
constexpr const char* kBusyQuery =
    "EXECUTE BLOCK RETURNS (N INTEGER) AS "
    "DECLARE VARIABLE i INTEGER = 0; "
    "BEGIN "
    "  WHILE (i < 5000000) DO i = i + 1; "
    "  N = i; "
    "  SUSPEND; "
    "END";

} // namespace

// ---------------------------------------------------------------------------
// (a) N hilos, cada uno con su propia conexión.
// ---------------------------------------------------------------------------
TEST(MultiThreadTest, EachThreadOwnConnection) {
    REQUIRE_FIREBIRD_CONNECTION();
    std::string connStr = GetConnectionString();

    constexpr int kThreads = 8;
    constexpr int kIterations = 8;
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&latch, &connStr, kIterations] {
            for (int it = 0; it < kIterations; ++it) {
                SQLHENV env = SQL_NULL_HENV;
                SQLHDBC dbc = SQL_NULL_HDBC;
                if (ConnectStandalone(env, dbc, connStr)) {
                    ExerciseStatement(dbc);
                    SQLDisconnect(dbc);
                }
                if (dbc != SQL_NULL_HDBC)
                    SQLFreeHandle(SQL_HANDLE_DBC, dbc);
                if (env != SQL_NULL_HENV)
                    SQLFreeHandle(SQL_HANDLE_ENV, env);
            }
            latch.signal();
        });
    }

    bool completed = latch.waitFor(std::chrono::seconds(60));
    JoinOrDetach(threads, completed);
    ASSERT_TRUE(completed) << "Tiempo agotado: posible deadlock con conexiones independientes";
}

// ---------------------------------------------------------------------------
// (b) N hilos comparten una conexión, cada uno con su statement.
// ---------------------------------------------------------------------------
class MultiThreadSharedConnTest : public OdbcConnectedTest {};

TEST_F(MultiThreadSharedConnTest, SharedConnectionSeparateStatements) {
    constexpr int kThreads = 8;
    constexpr int kIterations = 300;
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([this, &latch, kIterations] {
            SQLHSTMT stmt = SQL_NULL_HSTMT;
            if (SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, hDbc, &stmt))) {
                for (int it = 0; it < kIterations; ++it) {
                    if (SQL_SUCCEEDED(SQLExecDirect(stmt, (SQLCHAR*)"SELECT 1 FROM RDB$DATABASE", SQL_NTS))) {
                        SQLRETURN rc;
                        while ((rc = SQLFetch(stmt)) == SQL_SUCCESS || rc == SQL_SUCCESS_WITH_INFO) {}
                    }
                }
                SQLFreeHandle(SQL_HANDLE_STMT, stmt);
            }
            latch.signal();
        });
    }

    bool completed = latch.waitFor(std::chrono::seconds(60));
    JoinOrDetach(threads, completed);
    ASSERT_TRUE(completed) << "Tiempo agotado: posible deadlock compartiendo una conexión";
}

// ---------------------------------------------------------------------------
// (c) SQLEndTran sobre el entorno mientras otros hilos ejecutan.
// ---------------------------------------------------------------------------
TEST(MultiThreadTest, EndTranOnEnvironmentWhileThreadsExecute) {
    REQUIRE_FIREBIRD_CONNECTION();
    std::string connStr = GetConnectionString();

    SQLHENV env = SQL_NULL_HENV;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env)));
    SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);

    constexpr int kThreads = 4;
    std::vector<SQLHDBC> dbcs(kThreads, SQL_NULL_HDBC);
    for (auto& dbc : dbcs) {
        ASSERT_TRUE(ConnectOnEnv(env, dbc, connStr))
            << "No se pudo conectar: " << GetOdbcError(SQL_HANDLE_DBC, dbc);
        // Autocommit apagado: cada ejecución deja una transacción activa, de
        // modo que el SQLEndTran(ENV) realmente hace commit/rollback y compite
        // con las ejecuciones de los workers.
        SQLSetConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT,
                          (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    }

    std::atomic<bool> stop{false};
    std::atomic<int> started{0};
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, i] {
            SQLHDBC dbc = dbcs[i];
            SQLHSTMT stmt = SQL_NULL_HSTMT;
            SQLAllocHandle(SQL_HANDLE_STMT, dbc, &stmt);
            started.fetch_add(1);
            while (!stop.load()) {
                // La query costosa mantiene la conexión ocupada, solapándose
                // con el SQLEndTran(ENV) del hilo principal.
                SQLExecDirect(stmt, (SQLCHAR*)kBusyQuery, SQL_NTS);
            }
            if (stmt != SQL_NULL_HSTMT)
                SQLFreeHandle(SQL_HANDLE_STMT, stmt);
            latch.signal();
        });
    }

    // Esperar a que todos los workers estén ejecutando y luego hacer
    // SQLEndTran sobre el entorno mientras ellos ejecutan en sus conexiones.
    while (started.load() < kThreads)
        std::this_thread::yield();
    for (int i = 0; i < 50; ++i)
        SQLEndTran(SQL_HANDLE_ENV, env, SQL_COMMIT);

    stop = true;
    bool completed = latch.waitFor(std::chrono::seconds(60));
    JoinOrDetach(threads, completed);

    for (auto& dbc : dbcs) {
        if (dbc != SQL_NULL_HDBC) {
            SQLDisconnect(dbc);
            SQLFreeHandle(SQL_HANDLE_DBC, dbc);
        }
    }
    SQLFreeHandle(SQL_HANDLE_ENV, env);

    ASSERT_TRUE(completed) << "Tiempo agotado: posible deadlock con SQLEndTran(ENV)";
}

// ---------------------------------------------------------------------------
// (d) Desconectar una conexión mientras otro hilo ejecuta en ella.
// ---------------------------------------------------------------------------
TEST(MultiThreadTest, DisconnectWhileAnotherThreadExecutes) {
    REQUIRE_FIREBIRD_CONNECTION();
    std::string connStr = GetConnectionString();

    SQLHENV env = SQL_NULL_HENV;
    SQLHDBC dbc = SQL_NULL_HDBC;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_ENV, SQL_NULL_HANDLE, &env)));
    SQLSetEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_DBC, env, &dbc)));
    SQLCHAR out[1024];
    SQLSMALLINT outLen = 0;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLDriverConnect(dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                               out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT)));
    SQLHSTMT stmt = SQL_NULL_HSTMT;
    ASSERT_TRUE(SQL_SUCCEEDED(SQLAllocHandle(SQL_HANDLE_STMT, dbc, &stmt)));

    std::atomic<bool> inCall{false};
    std::atomic<bool> workerDone{false};

    std::thread worker([&] {
        // Una única llamada ODBC costosa. La garantía del driver es por
        // llamada: la desconexión espera a la llamada en curso (bloqueada por
        // el candado de la conexión) sin caer ni colgar. Después de esta
        // llamada el worker no vuelve a tocar la conexión, que es la
        // responsabilidad de la aplicación.
        inCall = true;
        SQLExecDirect(stmt, (SQLCHAR*)kBusyQuery, SQL_NTS);
        inCall = false;
        workerDone = true;
    });

    // Esperar a que el worker esté dentro de la llamada y darle margen para
    // que ya haya tomado el candado de la conexión, luego desconectar.
    while (!inCall.load())
        std::this_thread::yield();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    SQLDisconnect(dbc);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!workerDone.load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();

    if (worker.joinable()) {
        if (workerDone.load())
            worker.join();
        else
            worker.detach();
    }
    EXPECT_TRUE(workerDone.load()) << "El worker no terminó tras la desconexión";

    // La desconexión ya liberó el statement; no lo volvemos a liberar.
    SQLFreeHandle(SQL_HANDLE_DBC, dbc);
    SQLFreeHandle(SQL_HANDLE_ENV, env);
}

// =============================================================================
// Direct-call tests — bypass the Driver Manager.
//
// The Windows Driver Manager serializes calls on a connection handle, which
// masks the driver's own races (see encargo 40). These tests load
// FirebirdODBC.dll directly and call its exported ODBC functions, like
// DirectDriverTest in tests/test_null_handles.cpp, so the races are real.
//
// Each test has a timeout: a deadlock fails instead of hanging the suite. The
// workers tolerate ODBC errors; what is validated is that there is no crash
// and no hang. Without the locking fix these tests crash (use-after-free in
// the disconnect/free/end-tran paths) — see encargos/41-informe.md.
// =============================================================================

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

#ifdef _WIN32
using DrvHandle = HMODULE;
#else
using DrvHandle = void*;
#endif

// Function pointers to the driver's exported ODBC entry points.
struct DirectApi {
    using SQLAllocHandle_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLHANDLE*);
    using SQLFreeHandle_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE);
    using SQLFreeConnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLSetEnvAttr_t = SQLRETURN (SQL_API*)(SQLHENV, SQLINTEGER, SQLPOINTER, SQLINTEGER);
    using SQLDriverConnect_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLHWND, SQLCHAR*, SQLSMALLINT, SQLCHAR*, SQLSMALLINT, SQLSMALLINT*, SQLUSMALLINT);
    using SQLDisconnect_t = SQLRETURN (SQL_API*)(SQLHDBC);
    using SQLExecDirect_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLCHAR*, SQLINTEGER);
    using SQLFetch_t = SQLRETURN (SQL_API*)(SQLHSTMT);
    using SQLFreeStmt_t = SQLRETURN (SQL_API*)(SQLHSTMT, SQLUSMALLINT);
    using SQLEndTran_t = SQLRETURN (SQL_API*)(SQLSMALLINT, SQLHANDLE, SQLSMALLINT);
    using SQLSetConnectAttr_t = SQLRETURN (SQL_API*)(SQLHDBC, SQLINTEGER, SQLPOINTER, SQLINTEGER);

    SQLAllocHandle_t allocHandle = nullptr;
    SQLFreeHandle_t freeHandle = nullptr;
    SQLFreeConnect_t freeConnect = nullptr;
    SQLSetEnvAttr_t setEnvAttr = nullptr;
    SQLDriverConnect_t driverConnect = nullptr;
    SQLDisconnect_t disconnect = nullptr;
    SQLExecDirect_t execDirect = nullptr;
    SQLFetch_t fetch = nullptr;
    SQLFreeStmt_t freeStmt = nullptr;
    SQLEndTran_t endTran = nullptr;
    SQLSetConnectAttr_t setConnectAttr = nullptr;

    std::string skipReason;

    bool ok() const {
        return allocHandle && freeHandle && freeConnect && setEnvAttr && driverConnect &&
               disconnect && execDirect && fetch && freeStmt && endTran &&
               setConnectAttr;
    }

    // Finds the driver DLL next to the test executable, like NullHandleTests.
    static std::string findDriver() {
        if (const char* dll = std::getenv("FIREBIRD_ODBC_TEST_DLL"))
            return dll;
#ifdef _WIN32
        char exePath[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, exePath, MAX_PATH);
        std::string dir(exePath);
        dir.erase(dir.find_last_of("\\/") + 1);
        std::string config = dir.substr(0, dir.size() - 1);
        config = config.substr(config.find_last_of("\\/") + 1);
        for (const std::string& candidate : {
                 dir + "FirebirdODBC.dll",
                 dir + "..\\FirebirdODBC.dll",
                 dir + "..\\..\\" + config + "\\FirebirdODBC.dll" }) {
            if (GetFileAttributesA(candidate.c_str()) != INVALID_FILE_ATTRIBUTES)
                return candidate;
        }
#else
        for (const char* candidate : {
                 "./libOdbcFb.so", "../libOdbcFb.so", "../../libOdbcFb.so",
                 "./OdbcFb.so", "../OdbcFb.so" }) {
            FILE* f = fopen(candidate, "r");
            if (f) { fclose(f); return candidate; }
        }
#endif
        return std::string();
    }

    // Loads the driver and resolves the entry points used by the tests.
    // Returns false (with skipReason set) if the driver cannot be loaded.
    bool Load() {
        const std::string path = findDriver();
        if (path.empty()) {
            skipReason = "Set FIREBIRD_ODBC_TEST_DLL to the built driver path";
            return false;
        }
#ifdef _WIN32
        DrvHandle h = LoadLibraryA(path.c_str());
#else
        DrvHandle h = dlopen(path.c_str(), RTLD_NOW | RTLD_NODELETE);
#endif
        if (!h) {
            skipReason = "Cannot load " + path;
            return false;
        }
#ifdef _WIN32
        auto resolve = [&](const char* name) {
            return reinterpret_cast<FARPROC>(GetProcAddress(h, name));
        };
#else
        auto resolve = [&](const char* name) {
            return dlsym(h, name);
        };
#endif
        allocHandle = reinterpret_cast<SQLAllocHandle_t>(resolve("SQLAllocHandle"));
        freeHandle = reinterpret_cast<SQLFreeHandle_t>(resolve("SQLFreeHandle"));
        freeConnect = reinterpret_cast<SQLFreeConnect_t>(resolve("SQLFreeConnect"));
        setEnvAttr = reinterpret_cast<SQLSetEnvAttr_t>(resolve("SQLSetEnvAttr"));
        driverConnect = reinterpret_cast<SQLDriverConnect_t>(resolve("SQLDriverConnect"));
        disconnect = reinterpret_cast<SQLDisconnect_t>(resolve("SQLDisconnect"));
        execDirect = reinterpret_cast<SQLExecDirect_t>(resolve("SQLExecDirect"));
        fetch = reinterpret_cast<SQLFetch_t>(resolve("SQLFetch"));
        freeStmt = reinterpret_cast<SQLFreeStmt_t>(resolve("SQLFreeStmt"));
        endTran = reinterpret_cast<SQLEndTran_t>(resolve("SQLEndTran"));
        setConnectAttr = reinterpret_cast<SQLSetConnectAttr_t>(resolve("SQLSetConnectAttr"));
        if (!ok()) {
            skipReason = "Missing export in " + path;
            return false;
        }
        return true;
    }

    // Allocates an environment + connection and connects with the configured
    // connection string. Returns false (and cleans up) on failure.
    bool Connect(SQLHENV& env, SQLHDBC& dbc, const std::string& connStr) const {
        env = nullptr;
        dbc = nullptr;
        if (!SQL_SUCCEEDED(allocHandle(SQL_HANDLE_ENV, nullptr, &env)))
            return false;
        setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);
        if (!SQL_SUCCEEDED(allocHandle(SQL_HANDLE_DBC, env, &dbc))) {
            freeHandle(SQL_HANDLE_ENV, env);
            env = nullptr;
            return false;
        }
        SQLCHAR out[1024] = {};
        SQLSMALLINT outLen = 0;
        SQLRETURN rc = driverConnect(dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                     out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT);
        if (!SQL_SUCCEEDED(rc)) {
            freeHandle(SQL_HANDLE_DBC, dbc);
            freeHandle(SQL_HANDLE_ENV, env);
            dbc = nullptr;
            env = nullptr;
            return false;
        }
        return true;
    }
};

} // namespace

// ---------------------------------------------------------------------------
// Direct: disconnect while another thread executes on the same connection.
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, DisconnectWhileAnotherThreadExecutes) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    SQLHENV env = nullptr;
    SQLHDBC dbc = nullptr;
    ASSERT_TRUE(api.Connect(env, dbc, connStr)) << "Direct connect failed";

    SQLHSTMT stmt = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_STMT, dbc, &stmt)));

    std::atomic<bool> inCall{false};
    std::atomic<bool> stop{false};
    std::atomic<bool> done{false};

    std::thread worker([&] {
        while (!stop.load()) {
            inCall = true;
            api.execDirect(stmt, (SQLCHAR*)kBusyQuery, SQL_NTS);
            inCall = false;
        }
        done = true;
    });

    // Wait until the worker is inside a call, then disconnect. On the fixed
    // code SQLDisconnect waits for the in-flight call (connection lock); on
    // the unfixed code it tears the connection down mid-call and crashes.
    while (!inCall.load())
        std::this_thread::yield();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop = true;
    api.disconnect(dbc);

    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!done.load() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    if (worker.joinable()) {
        if (done.load())
            worker.join();
        else
            worker.detach();
    }
    EXPECT_TRUE(done.load()) << "Worker did not finish after disconnect";

    // Disconnect already released the statement; do not free it again.
    api.freeHandle(SQL_HANDLE_DBC, dbc);
    api.freeHandle(SQL_HANDLE_ENV, env);
}

// ---------------------------------------------------------------------------
// Direct: SQLEndTran(ENV) while statements run on other connections.
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, EndTranOnEnvironmentWhileThreadsExecute) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    SQLHENV env = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_ENV, nullptr, &env)));
    api.setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);

    constexpr int kThreads = 4;
    std::vector<SQLHDBC> dbcs(kThreads, nullptr);
    std::vector<SQLHSTMT> stmts(kThreads, nullptr);
    for (int i = 0; i < kThreads; ++i) {
        ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_DBC, env, &dbcs[i])));
        SQLCHAR out[1024] = {};
        SQLSMALLINT outLen = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(api.driverConnect(dbcs[i], nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                                    out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT)));
        api.setConnectAttr(dbcs[i], SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
        ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_STMT, dbcs[i], &stmts[i])));
    }

    std::atomic<bool> stop{false};
    std::atomic<int> started{0};
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, i] {
            SQLHSTMT stmt = stmts[i];
            started.fetch_add(1);
            while (!stop.load()) {
                // The busy query keeps the connection occupied, overlapping
                // with the SQLEndTran(ENV) below.
                api.execDirect(stmt, (SQLCHAR*)kBusyQuery, SQL_NTS);
            }
            latch.signal();
        });
    }

    while (started.load() < kThreads)
        std::this_thread::yield();
    for (int i = 0; i < 50; ++i)
        api.endTran(SQL_HANDLE_ENV, env, SQL_COMMIT);

    stop = true;
    bool completed = latch.waitFor(std::chrono::seconds(60));
    JoinOrDetach(threads, completed);

    for (int i = 0; i < kThreads; ++i) {
        if (stmts[i]) { api.freeHandle(SQL_HANDLE_STMT, stmts[i]); stmts[i] = nullptr; }
        if (dbcs[i]) { api.disconnect(dbcs[i]); api.freeHandle(SQL_HANDLE_DBC, dbcs[i]); dbcs[i] = nullptr; }
    }
    api.freeHandle(SQL_HANDLE_ENV, env);

    ASSERT_TRUE(completed) << "Timeout: possible deadlock with SQLEndTran(ENV)";
}

// ---------------------------------------------------------------------------
// Direct: many alloc/connect/disconnect/free cycles in parallel on one env.
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, ParallelAllocConnectDisconnectFree) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    SQLHENV env = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_ENV, nullptr, &env)));
    api.setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);

    constexpr int kThreads = 8;
    constexpr int kIterations = 30;
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, kIterations] {
            for (int it = 0; it < kIterations; ++it) {
                SQLHDBC dbc = nullptr;
                if (!SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_DBC, env, &dbc)))
                    continue;
                SQLCHAR out[1024] = {};
                SQLSMALLINT outLen = 0;
                SQLRETURN rc = api.driverConnect(dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                                 out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT);
                if (!SQL_SUCCEEDED(rc)) {
                    api.freeHandle(SQL_HANDLE_DBC, dbc);
                    continue;
                }
                if (it & 1) {
                    // Free the still-connected handle (free implicitly
                    // disconnects). SQLFreeConnect on the unfixed code took only
                    // the connection lock and its guard read freed memory after
                    // delete — a use-after-free.
                    api.freeConnect(dbc);
                } else {
                    // Explicit disconnect then free, exercising both paths.
                    api.disconnect(dbc);
                    api.freeHandle(SQL_HANDLE_DBC, dbc);
                }
            }
            latch.signal();
        });
    }

    bool completed = latch.waitFor(std::chrono::seconds(90));
    JoinOrDetach(threads, completed);
    api.freeHandle(SQL_HANDLE_ENV, env);

    ASSERT_TRUE(completed) << "Timeout: possible deadlock allocating/connecting/freeing in parallel";
}

// ---------------------------------------------------------------------------
// Direct: one connection shared by many threads, each with its own statement,
// with cursors open at once and commit/rollback in the middle (Clarion case).
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, SharedConnectionManyThreadsWithCursors) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    SQLHENV env = nullptr;
    SQLHDBC dbc = nullptr;
    ASSERT_TRUE(api.Connect(env, dbc, connStr));
    // Autocommit off: each SELECT starts a transaction, and the commit/rollback
    // below really commits/rolls back while other threads keep cursors open.
    api.setConnectAttr(dbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);

    constexpr int kThreads = 8;
    std::vector<SQLHSTMT> stmts(kThreads, nullptr);
    for (auto& s : stmts)
        ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_STMT, dbc, &s)));

    std::atomic<bool> stop{false};
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, i] {
            SQLHSTMT stmt = stmts[i];
            int it = 0;
            while (!stop.load()) {
                // Open a cursor and keep it open while committing/rolling back
                // (the retaining path), then finish reading and close.
                if (!SQL_SUCCEEDED(api.execDirect(stmt, (SQLCHAR*)"SELECT 1 FROM RDB$DATABASE", SQL_NTS)))
                    continue;
                api.fetch(stmt);
                api.endTran(SQL_HANDLE_DBC, dbc, (it++ & 1) ? SQL_ROLLBACK : SQL_COMMIT);
                SQLRETURN rc;
                while ((rc = api.fetch(stmt)) == SQL_SUCCESS || rc == SQL_SUCCESS_WITH_INFO) {}
                api.freeStmt(stmt, SQL_CLOSE);
            }
            latch.signal();
        });
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    stop = true;
    bool completed = latch.waitFor(std::chrono::seconds(60));
    JoinOrDetach(threads, completed);

    for (auto& s : stmts)
        if (s) api.freeHandle(SQL_HANDLE_STMT, s);
    api.disconnect(dbc);
    api.freeHandle(SQL_HANDLE_DBC, dbc);
    api.freeHandle(SQL_HANDLE_ENV, env);

    ASSERT_TRUE(completed) << "Timeout: possible deadlock sharing a connection across threads";
}

// ---------------------------------------------------------------------------
// Direct: many threads join/leave the shared transaction (SQL_ATTR_HANDLE_DBC_SHARE)
// concurrently. Exercises EnvShare's add/remove/start/commit/rollback under its
// own mutex (the global environmentShare was previously unsynchronized).
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, SharedTransactionConcurrentJoinLeave) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    constexpr SQLINTEGER share = 4000;  // SQL_ATTR_HANDLE_DBC_SHARE

    SQLHENV env = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_ENV, nullptr, &env)));
    api.setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);

    constexpr int kThreads = 6;
    constexpr int kIterations = 25;
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, kIterations] {
            for (int it = 0; it < kIterations; ++it) {
                SQLHDBC dbc = nullptr;
                if (!SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_DBC, env, &dbc)))
                    continue;
                SQLCHAR out[1024] = {};
                SQLSMALLINT outLen = 0;
                if (!SQL_SUCCEEDED(api.driverConnect(dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                                     out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT))) {
                    api.freeHandle(SQL_HANDLE_DBC, dbc);
                    continue;
                }
                // Join and leave the shared transaction; the join/leave mutate
                // the global EnvShare connections[] array concurrently.
                api.setConnectAttr(dbc, share, (SQLPOINTER)1, 0);
                api.setConnectAttr(dbc, share, (SQLPOINTER)0, 0);
                api.disconnect(dbc);
                api.freeHandle(SQL_HANDLE_DBC, dbc);
            }
            latch.signal();
        });
    }

    bool completed = latch.waitFor(std::chrono::seconds(90));
    JoinOrDetach(threads, completed);
    api.freeHandle(SQL_HANDLE_ENV, env);

    ASSERT_TRUE(completed) << "Timeout: possible deadlock joining/leaving the shared transaction";
}

// ---------------------------------------------------------------------------
// Direct: the shared transaction (SQL_ATTR_HANDLE_DBC_SHARE) with an open
// cursor, single thread. Two connections share the DTC transaction; a cursor
// is open on one of them; SQLEndTran is called on the environment and on the
// *other* connection; then the cursor must keep reading and the connection
// must execute again. See encargo 42 / 41-informe pending items 1 and 2.
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, SharedTransactionOpenCursorSingleThread) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    constexpr SQLINTEGER share = 4000;  // SQL_ATTR_HANDLE_DBC_SHARE
    const SQLCHAR* kSelect = (SQLCHAR*)"SELECT RDB$RELATION_ID FROM RDB$RELATIONS";

    SQLHENV env = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_ENV, nullptr, &env)));
    api.setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);

    SQLHDBC dbc1 = nullptr, dbc2 = nullptr;
    for (SQLHDBC* dbc : { &dbc1, &dbc2 }) {
        ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_DBC, env, dbc)));
        SQLCHAR out[1024] = {};
        SQLSMALLINT outLen = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(api.driverConnect(*dbc, nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                                    out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT)));
        api.setConnectAttr(*dbc, SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    }

    // Both connections must join before any statement runs: once the shared
    // transaction has started, a late join is refused.
    ASSERT_TRUE(SQL_SUCCEEDED(api.setConnectAttr(dbc1, share, (SQLPOINTER)1, 0)));
    ASSERT_TRUE(SQL_SUCCEEDED(api.setConnectAttr(dbc2, share, (SQLPOINTER)1, 0)));

    SQLHSTMT stmt = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_STMT, dbc1, &stmt)));

    // Open a cursor on dbc1 and keep it open while the shared transaction is
    // ended on the environment and on the other connection.
    ASSERT_TRUE(SQL_SUCCEEDED(api.execDirect(stmt, (SQLCHAR*)kSelect, SQL_NTS)));
    ASSERT_EQ(api.fetch(stmt), SQL_SUCCESS);

    ASSERT_TRUE(SQL_SUCCEEDED(api.endTran(SQL_HANDLE_ENV, env, SQL_COMMIT)));
    ASSERT_TRUE(SQL_SUCCEEDED(api.endTran(SQL_HANDLE_DBC, dbc2, SQL_COMMIT)));

    // The cursor must still be readable: the shared transaction has to be
    // retained while a cursor is open (like a single connection).
    SQLRETURN rc;
    int rows = 0;
    while ((rc = api.fetch(stmt)) == SQL_SUCCESS || rc == SQL_SUCCESS_WITH_INFO)
        ++rows;
    EXPECT_EQ(rc, SQL_NO_DATA);
    EXPECT_GT(rows, 0);

    // And the statement must be able to execute again.
    ASSERT_TRUE(SQL_SUCCEEDED(api.execDirect(stmt, (SQLCHAR*)kSelect, SQL_NTS)));
    ASSERT_EQ(api.fetch(stmt), SQL_SUCCESS);
    api.freeStmt(stmt, SQL_CLOSE);

    api.freeHandle(SQL_HANDLE_STMT, stmt);
    for (SQLHDBC dbc : { dbc1, dbc2 }) {
        api.setConnectAttr(dbc, share, (SQLPOINTER)0, 0);
        api.disconnect(dbc);
        api.freeHandle(SQL_HANDLE_DBC, dbc);
    }
    api.freeHandle(SQL_HANDLE_ENV, env);
}

// ---------------------------------------------------------------------------
// Direct: several threads share the DTC transaction, each opening cursors,
// while the main thread ends the shared transaction on the environment.
// ---------------------------------------------------------------------------
TEST(DirectMultiThreadTest, SharedTransactionOpenCursorManyThreads) {
    DirectApi api;
    if (!api.Load()) GTEST_SKIP() << api.skipReason;
    const std::string connStr = GetConnectionString();
    if (connStr.empty()) GTEST_SKIP() << "FIREBIRD_ODBC_CONNECTION not set";

    constexpr SQLINTEGER share = 4000;  // SQL_ATTR_HANDLE_DBC_SHARE
    const SQLCHAR* kSelect = (SQLCHAR*)"SELECT RDB$RELATION_ID FROM RDB$RELATIONS";

    SQLHENV env = nullptr;
    ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_ENV, nullptr, &env)));
    api.setEnvAttr(env, SQL_ATTR_ODBC_VERSION, (SQLPOINTER)SQL_OV_ODBC3, 0);

    constexpr int kThreads = 4;
    std::vector<SQLHDBC> dbcs(kThreads, nullptr);
    std::vector<SQLHSTMT> stmts(kThreads, nullptr);
    for (int i = 0; i < kThreads; ++i) {
        ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_DBC, env, &dbcs[i])));
        SQLCHAR out[1024] = {};
        SQLSMALLINT outLen = 0;
        ASSERT_TRUE(SQL_SUCCEEDED(api.driverConnect(dbcs[i], nullptr, (SQLCHAR*)connStr.c_str(), SQL_NTS,
                                                    out, sizeof(out), &outLen, SQL_DRIVER_NOPROMPT)));
        api.setConnectAttr(dbcs[i], SQL_ATTR_AUTOCOMMIT, (SQLPOINTER)SQL_AUTOCOMMIT_OFF, 0);
    }
    for (int i = 0; i < kThreads; ++i) {
        ASSERT_TRUE(SQL_SUCCEEDED(api.setConnectAttr(dbcs[i], share, (SQLPOINTER)1, 0)));
        ASSERT_TRUE(SQL_SUCCEEDED(api.allocHandle(SQL_HANDLE_STMT, dbcs[i], &stmts[i])));
    }

    std::atomic<bool> stop{false};
    std::atomic<int> started{0};
    CompletionLatch latch(kThreads);
    std::vector<std::thread> threads;

    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&, i] {
            SQLHSTMT stmt = stmts[i];
            started.fetch_add(1);
            while (!stop.load()) {
                // Open a cursor and keep it open across the SQLEndTran(ENV)
                // done by the main thread, then finish reading and close.
                if (SQL_SUCCEEDED(api.execDirect(stmt, (SQLCHAR*)kSelect, SQL_NTS))) {
                    api.fetch(stmt);
                    std::this_thread::yield();
                    SQLRETURN rc;
                    while ((rc = api.fetch(stmt)) == SQL_SUCCESS || rc == SQL_SUCCESS_WITH_INFO) {}
                    api.freeStmt(stmt, SQL_CLOSE);
                }
            }
            latch.signal();
        });
    }

    while (started.load() < kThreads)
        std::this_thread::yield();
    for (int i = 0; i < 200; ++i)
        api.endTran(SQL_HANDLE_ENV, env, (i & 1) ? SQL_ROLLBACK : SQL_COMMIT);

    stop = true;
    bool completed = latch.waitFor(std::chrono::seconds(60));
    JoinOrDetach(threads, completed);

    for (int i = 0; i < kThreads; ++i)
        if (stmts[i]) { api.freeHandle(SQL_HANDLE_STMT, stmts[i]); stmts[i] = nullptr; }
    for (int i = 0; i < kThreads; ++i) {
        api.setConnectAttr(dbcs[i], share, (SQLPOINTER)0, 0);
        api.disconnect(dbcs[i]);
        api.freeHandle(SQL_HANDLE_DBC, dbcs[i]);
    }
    api.freeHandle(SQL_HANDLE_ENV, env);

    ASSERT_TRUE(completed) << "Timeout: possible deadlock sharing the DTC transaction across threads";
}
