// Open an in-memory database or a serialized image from another process.
// Use the same minimal VFS as the smaller SQLite demo.
#include "sql_vfs.h"

static int populate(sqlite3 *db) {
    if (sqlite3_exec(db,
                     "begin; create table docs(id integer primary key, title text,"
                     "body text, payload blob);",
                     NULL, NULL, NULL))
        return 1;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db, "insert into docs values(?,?,?,?)", -1, &stmt, NULL))
        return 1;
    int failed = 0;
    for (int id = 1; id <= 100; id++) {
        char title[48];
        unsigned char binary[4] = {id, 0, 255, 100 - id};
        const char *body = id % 3 ? "red fox jumps" : "red bird flies";
        snprintf(title, sizeof title, "%s %03d", id % 2 ? "Café" : "Station", id);
        if (sqlite3_bind_int(stmt, 1, id) ||
            sqlite3_bind_text(stmt, 2, title, -1, SQLITE_TRANSIENT) ||
            sqlite3_bind_text(stmt, 3, body, -1, SQLITE_STATIC) ||
            sqlite3_bind_blob(stmt, 4, binary, sizeof binary, SQLITE_TRANSIENT) ||
            sqlite3_step(stmt) != SQLITE_DONE || sqlite3_reset(stmt)) {
            failed = 1;
            break;
        }
    }
    if (sqlite3_finalize(stmt) || failed)
        return 1;
    return sqlite3_exec(
        db,
        "create virtual table search using fts5(title,body,content='docs',content_rowid='id',"
        "prefix='2 3'); insert into search(search) values('rebuild');"
        "create virtual table bounds using rtree(id,xmin,xmax,ymin,ymax);"
        "insert into bounds select id,id%10,id%10+1,id/10,id/10+1 from docs;"
        "savepoint edit; delete from bounds where id=23; rollback to edit; release edit;"
        "insert into search(search,rank) values('integrity-check',1); commit;",
        NULL, NULL, NULL);
}

static int save(sqlite3 *db) {
    sqlite3_int64 length;
    unsigned char *data = sqlite3_serialize(db, "main", &length, 0);
    if (!data)
        return 1;
    FILE *file = fopen("index.db", "wbx");
    int failed = !file || fwrite(data, 1, length, file) != (size_t)length;
    if (file && fclose(file))
        failed = 1;
    sqlite3_free(data);
    return failed;
}

static int load(sqlite3 *db) {
    FILE *file = fopen("index.db", "rb");
    if (!file)
        return 1;
    long n = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    unsigned char *data = n > 0 && n <= 1024 * 1024 ? sqlite3_malloc64(n) : NULL;
    int failed = !data || fseek(file, 0, SEEK_SET) || fread(data, 1, n, file) != (size_t)n;
    if (fclose(file) || failed) {
        sqlite3_free(data);
        return 1;
    }
    return sqlite3_deserialize(db, "main", data, n, n,
                               SQLITE_DESERIALIZE_FREEONCLOSE | SQLITE_DESERIALIZE_READONLY);
}

int main(int argc, char **argv) {
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "read") && strcmp(argv[1], "save")))
        return 1;
    sqlite3 *db = NULL;
    if (sqlite3_open(":memory:", &db) != SQLITE_OK)
        return 2;
    int restore = argc == 2 && !strcmp(argv[1], "read");
    int failed = restore ? load(db) : populate(db);
    if (!failed && argc == 2 && !restore)
        failed = save(db);
    if (!failed)
        failed = sqlite3_exec(
            db,
            "select 'docs',count(*),sum(length(payload)),hex(max(payload)) from docs;"
            "select 'phrase',count(*),sum(rowid) from search where search match 'cafe AND \"red "
            "fox\"';"
            "select 'prefix',rowid,highlight(search,0,'[',']') from search"
            " where search match 'title:sta*' order by rowid limit 1;"
            "select 'region',count(*),sum(id) from bounds where xmin>=3 and xmax<=7 and ymin>=2 "
            "and ymax<=6;"
            "select 'join',json_group_array(id) from (select bounds.id from bounds join search on "
            "search.rowid=bounds.id"
            " where search match 'fox' and xmin>=3 and xmax<=7 and ymin>=2 and ymax<=6 order by 1);"
            "select 'window',id,running from (select id,sum(id) over (order by id rows 3 "
            "preceding) running from docs)"
            " where id in (1,42,100) order by id;"
            "select rtreecheck('bounds'); pragma integrity_check;",
            row, NULL, NULL);
    if (failed)
        fprintf(stderr, "SQLite operation failed (%d): %s\n", failed, sqlite3_errmsg(db));
    return sqlite3_close(db) || failed ? 3 : 0;
}
