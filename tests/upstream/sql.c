// SQLITE_OS_OTHER uses a test-only VFS. The database lives entirely in RAM.
// No file, dynamic extension or wall clock services are provided.
#include "sqlite3.h"
#include <stdio.h>
#include <string.h>

static int seed(sqlite3_vfs *v, int n, char *buf) {
    (void)v;
    for (int i = 0; i < n; i++)
        buf[i] = (char)(i + 1);
    return n;
}
static int no_file(sqlite3_vfs *v, sqlite3_filename name, sqlite3_file *f, int flags, int *out) {
    (void)v;
    (void)name;
    (void)flags;
    (void)out;
    f->pMethods = NULL;
    return SQLITE_CANTOPEN;
}
static sqlite3_vfs memory = {.iVersion = 1,
                             .szOsFile = sizeof(sqlite3_file),
                             .mxPathname = 256,
                             .zName = "test-only",
                             .xOpen = no_file,
                             .xRandomness = seed};
int sqlite3_os_init(void) {
    return sqlite3_vfs_register(&memory, 1);
}
int sqlite3_os_end(void) {
    return SQLITE_OK;
}

static int row(void *context, int count, char **values, char **names) {
    (void)context;
    (void)names;
    for (int i = 0; i < count; i++)
        printf("%s%s", i ? "|" : "", values[i] ? values[i] : "NULL");
    putchar('\n');
    return 0;
}

int main(void) {
    sqlite3 *db = NULL;
    if (sqlite3_open(":memory:", &db) != SQLITE_OK)
        return 1;
    char *error = NULL;
    const char *sql = "pragma temp_store=memory;"
                      "create table t(id integer primary key, grp int, name text);"
                      "with recursive n(i) as (values(1) union all select i+1 from n where i<1000)"
                      " insert into t select i, i%5, printf('row-%04d',i) from n;"
                      "create index by_grp on t(grp);"
                      "begin; delete from t where grp=1; rollback;"
                      "select count(*),sum(id),avg(id),min(name),max(name) from t;"
                      "select a.grp, count(*), sum(b.id) from t a join t b on b.id=a.id+1"
                      " group by a.grp order by 1;"
#ifdef IRON_UTC
                      "select datetime(951782400,'unixepoch','localtime'),"
                      " datetime(2147483648,'unixepoch','localtime');"
#endif
                      "select json_extract('{\"name\":\"IronC\"}', '$.name'), sqlite_version();"
                      "pragma integrity_check;";
    if (sqlite3_exec(db, sql, row, NULL, &error) != SQLITE_OK) {
        fprintf(stderr, "%s\n", error);
        sqlite3_free(error);
        sqlite3_close(db);
        return 2;
    }
    return sqlite3_close(db);
}
