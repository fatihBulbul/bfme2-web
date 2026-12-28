-- Anonim hata raporu (tools/error_report.js). Gövde: yalnızca izin verilen alanların JSON'u; IP yoktur.
CREATE TABLE reports (id INTEGER PRIMARY KEY, at INTEGER NOT NULL, kind TEXT NOT NULL, body TEXT NOT NULL);
CREATE TABLE report_days (day TEXT PRIMARY KEY, n INTEGER NOT NULL) WITHOUT ROWID;
