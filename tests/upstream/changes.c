// Exercise the unmodified SQLite Session extension against a second connection.
#include "sql_vfs.h"

typedef struct {
    int action;
    int calls;
} Conflict;

static int conflict(void *arg, int reason, sqlite3_changeset_iter *iter) {
    Conflict *choice = arg;
    const char *name;
    int columns, op, indirect;
    sqlite3_value *before = NULL, *after = NULL, *current = NULL;
    if (reason != SQLITE_CHANGESET_DATA ||
        sqlite3changeset_op(iter, &name, &columns, &op, &indirect) || strcmp(name, "stock") ||
        columns != 3 || op != SQLITE_UPDATE || indirect || sqlite3changeset_old(iter, 1, &before) ||
        sqlite3changeset_new(iter, 1, &after) || sqlite3changeset_conflict(iter, 1, &current) ||
        !before || !after || !current || sqlite3_value_int(before) != 10 ||
        sqlite3_value_int(after) != 42 || sqlite3_value_int(current) != 777)
        return SQLITE_CHANGESET_ABORT;
    choice->calls++;
    return choice->action;
}

static int inspect(int length, void *data) {
    sqlite3_changeset_iter *iter = NULL;
    if (sqlite3changeset_start(&iter, length, data))
        return 1;
    int rc, inserts = 0, deletes = 0, updates = 0;
    while ((rc = sqlite3changeset_next(iter)) == SQLITE_ROW) {
        const char *table;
        int op, columns, indirect;
        if (sqlite3changeset_op(iter, &table, &columns, &op, &indirect) || strcmp(table, "stock") ||
            columns != 3 || indirect)
            break;
        inserts += op == SQLITE_INSERT;
        updates += op == SQLITE_UPDATE;
        deletes += op == SQLITE_DELETE;
    }
    if (sqlite3changeset_finalize(iter) || rc != SQLITE_DONE || inserts != 1 || updates != 1 ||
        deletes != 1)
        return 1;
    printf("changes|%d|%d|%d\n", inserts, updates, deletes);
    return 0;
}

static int report(sqlite3 *db, const char *step) {
    printf("%s|", step);
    return sqlite3_exec(db,
                        "select group_concat(id||':'||qty||':'||hex(tag),',')"
                        " from (select * from stock order by id)",
                        row, NULL, NULL);
}

static int replicate(sqlite3 *src, sqlite3 *dst, sqlite3_session *session) {
    if (sqlite3session_attach(session, "stock") ||
        sqlite3_exec(src,
                     "begin; update stock set qty=42 where id=1;"
                     "delete from stock where id=2; insert into stock values(4,19,x'00ff');"
                     "savepoint sp; update stock set qty=0; rollback to sp; release sp; commit;",
                     NULL, NULL, NULL) ||
        report(src, "source"))
        return 1;
    void *changes = NULL, *reverse = NULL;
    int n = 0, m = 0;
    Conflict policy = {SQLITE_CHANGESET_ABORT, 0};
    int failed = sqlite3session_changeset(session, &n, &changes) || n <= 0 || inspect(n, changes) ||
                 sqlite3changeset_invert(n, changes, &m, &reverse) || m <= 0 ||
                 sqlite3_exec(dst, "update stock set qty=777 where id=1", NULL, NULL, NULL) ||
                 sqlite3changeset_apply(dst, n, changes, NULL, conflict, &policy) != SQLITE_ABORT ||
                 policy.calls != 1 || !sqlite3_get_autocommit(dst) || report(dst, "aborted");
    policy.action = SQLITE_CHANGESET_REPLACE;
    if (!failed)
        failed = sqlite3changeset_apply(dst, n, changes, NULL, conflict, &policy) ||
                 policy.calls != 2 || report(dst, "replica") ||
                 sqlite3changeset_apply(dst, m, reverse, NULL, conflict, &policy) ||
                 policy.calls != 2 || report(dst, "undone") ||
                 sqlite3_exec(dst, "pragma integrity_check", row, NULL, NULL);
    sqlite3_free(changes);
    sqlite3_free(reverse);
    return failed;
}

int main(void) {
    sqlite3 *src = NULL, *dst = NULL;
    sqlite3_session *session = NULL;
    const char *schema = "create table stock(id integer primary key,qty int,tag blob);"
                         "insert into stock values(1,10,x'00'),(2,20,x'4142'),(3,30,NULL);";
    int failed = sqlite3_open(":memory:", &src) || sqlite3_open(":memory:", &dst) ||
                 sqlite3_exec(src, schema, NULL, NULL, NULL) ||
                 sqlite3_exec(dst, schema, NULL, NULL, NULL) ||
                 sqlite3session_create(src, "main", &session) || replicate(src, dst, session);
    if (session)
        sqlite3session_delete(session);
    int a = sqlite3_close(src);
    int b = sqlite3_close(dst);
    return failed || a || b;
}
