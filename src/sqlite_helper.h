#pragma once
// sqlite_helper.h - safe SQLite edits through the system winsqlite3.dll (loaded at run time).
#include <string>
#include <vector>

enum class SqlStatus { Ok, Missing, Locked, Failed };

struct SqlOutcome {
    SqlStatus st = SqlStatus::Ok;
    std::string err;
};

bool SqlLibAvailable();

// Runs stmts in one transaction (statements failing with "no such table/column" are ignored),
// then optionally VACUUM. Makes "<db>.tmp" backup first; restores it on failure;
// removes .tmp / -wal / -shm on success. Locked database => Locked, nothing changed.
SqlOutcome SqlRun(const std::wstring& db, const std::vector<std::string>& stmts, bool vacuum);

// Reads one integer (first column of first row). Used by tests.
SqlOutcome SqlScalar(const std::wstring& db, const std::string& sql, long long& value);
