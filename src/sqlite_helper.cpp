#include "sqlite_helper.h"
#include "util.h"

namespace {

constexpr int kOk = 0, kBusy = 5, kLocked = 6, kCantOpen = 14, kRow = 100;
constexpr int kOpenReadWrite = 0x2, kOpenReadOnly = 0x1;

using ExecCb = int (*)(void*, int, char**, char**);

struct Api {
    HMODULE mod = nullptr;
    bool ok = false;
    int (*open_v2)(const char*, void**, int, const char*) = nullptr;
    int (*close)(void*) = nullptr;
    int (*exec)(void*, const char*, ExecCb, void*, char**) = nullptr;
    void (*freemem)(void*) = nullptr;
    int (*busy_timeout)(void*, int) = nullptr;
    int (*prepare_v2)(void*, const char*, int, void**, const char**) = nullptr;
    int (*step)(void*) = nullptr;
    long long (*column_int64)(void*, int) = nullptr;
    int (*finalize)(void*) = nullptr;
};

Api LoadApi() {
    Api a;
    a.mod = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!a.mod) return a;
#define BIND(field, name) a.field = reinterpret_cast<decltype(a.field)>(GetProcAddress(a.mod, name))
    BIND(open_v2, "sqlite3_open_v2");
    BIND(close, "sqlite3_close");
    BIND(exec, "sqlite3_exec");
    BIND(freemem, "sqlite3_free");
    BIND(busy_timeout, "sqlite3_busy_timeout");
    BIND(prepare_v2, "sqlite3_prepare_v2");
    BIND(step, "sqlite3_step");
    BIND(column_int64, "sqlite3_column_int64");
    BIND(finalize, "sqlite3_finalize");
#undef BIND
    a.ok = a.open_v2 && a.close && a.exec && a.freemem && a.busy_timeout && a.prepare_v2 && a.step &&
           a.column_int64 && a.finalize;
    return a;
}

Api& GetApi() {
    static Api a = LoadApi();
    return a;
}

bool IsLockErr(int rc) { return rc == kBusy || rc == kLocked || rc == kCantOpen; }

void DelQuiet(const std::wstring& p) {
    if (PathExistsW(p)) {
        SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(p.c_str());
    }
}

}  // namespace

bool SqlLibAvailable() { return GetApi().ok; }

SqlOutcome SqlRun(const std::wstring& db, const std::vector<std::string>& stmts, bool vacuum) {
    SqlOutcome out;
    if (!IsFileW(db)) { out.st = SqlStatus::Missing; return out; }
    Api& A = GetApi();
    if (!A.ok) { out.st = SqlStatus::Failed; out.err = "winsqlite3.dll unavailable"; return out; }

    const std::wstring bak = db + L".tmp", wal = db + L"-wal", shm = db + L"-shm";
    const std::string u8 = ToUtf8(db);

    // Merge a pending WAL first so the plain file copy below is a complete backup.
    if (FileSizeW(wal) > 0) {
        void* d = nullptr;
        if (A.open_v2(u8.c_str(), &d, kOpenReadWrite, nullptr) == kOk) {
            A.busy_timeout(d, 0);
            A.exec(d, "PRAGMA wal_checkpoint(TRUNCATE)", nullptr, nullptr, nullptr);
        }
        if (d) A.close(d);
    }

    if (!CopyFileW(db.c_str(), bak.c_str(), FALSE)) {
        DWORD e = GetLastError();
        bool lock = e == ERROR_SHARING_VIOLATION || e == ERROR_LOCK_VIOLATION || e == ERROR_ACCESS_DENIED;
        out.st = lock ? SqlStatus::Locked : SqlStatus::Failed;
        out.err = "backup copy failed (" + std::to_string(e) + ")";
        return out;
    }

    void* h = nullptr;
    int rc = A.open_v2(u8.c_str(), &h, kOpenReadWrite, nullptr);
    if (rc != kOk) {
        if (h) A.close(h);
        out.st = IsLockErr(rc) ? SqlStatus::Locked : SqlStatus::Failed;
        out.err = "open failed (" + std::to_string(rc) + ")";
        DelQuiet(bak);
        return out;
    }
    A.busy_timeout(h, 0);

    std::string msg;
    auto run = [&](const char* sql) -> int {
        char* em = nullptr;
        msg.clear();
        int r = A.exec(h, sql, nullptr, nullptr, &em);
        if (em) { msg = em; A.freemem(em); }
        return r;
    };
    auto fail = [&](int r, const char* what) {
        out.st = IsLockErr(r) ? SqlStatus::Locked : SqlStatus::Failed;
        out.err = std::string(what) + ": " + msg + " (" + std::to_string(r) + ")";
    };

    bool opened = false;
    if (!stmts.empty()) {
        rc = run("BEGIN IMMEDIATE");
        if (rc != kOk) fail(rc, "begin");
        else opened = true;
        if (opened) {
            for (const auto& s : stmts) {
                rc = run(s.c_str());
                if (rc == kOk) continue;
                if (rc != kBusy && rc != kLocked && msg.find("no such") != std::string::npos) continue;
                fail(rc, "exec");
                run("ROLLBACK");
                break;
            }
            if (out.st == SqlStatus::Ok) {
                rc = run("COMMIT");
                if (rc != kOk) { fail(rc, "commit"); run("ROLLBACK"); }
            }
        }
    }
    if (out.st == SqlStatus::Ok && vacuum) {
        rc = run("VACUUM");
        if (rc != kOk) fail(rc, "vacuum");
    }
    A.close(h);

    if (out.st == SqlStatus::Ok) {
        DelQuiet(bak);
        DelQuiet(wal);
        DelQuiet(shm);
    } else if (out.st == SqlStatus::Locked) {
        DelQuiet(bak);
    } else {
        // Failed: put the original back.
        if (CopyFileW(bak.c_str(), db.c_str(), FALSE)) {
            DelQuiet(wal);
            DelQuiet(shm);
            DelQuiet(bak);
        } else {
            out.err += " | restore failed, backup kept at .tmp";
        }
    }
    return out;
}

SqlOutcome SqlScalar(const std::wstring& db, const std::string& sql, long long& value) {
    SqlOutcome out;
    value = 0;
    Api& A = GetApi();
    if (!A.ok) { out.st = SqlStatus::Failed; out.err = "winsqlite3.dll unavailable"; return out; }
    if (!IsFileW(db)) { out.st = SqlStatus::Missing; return out; }
    void* h = nullptr;
    int rc = A.open_v2(ToUtf8(db).c_str(), &h, kOpenReadOnly, nullptr);
    if (rc != kOk) {
        if (h) A.close(h);
        out.st = IsLockErr(rc) ? SqlStatus::Locked : SqlStatus::Failed;
        return out;
    }
    void* st = nullptr;
    rc = A.prepare_v2(h, sql.c_str(), -1, &st, nullptr);
    if (rc == kOk && A.step(st) == kRow) value = A.column_int64(st, 0);
    else if (rc != kOk) { out.st = SqlStatus::Failed; out.err = "prepare failed (" + std::to_string(rc) + ")"; }
    if (st) A.finalize(st);
    A.close(h);
    return out;
}
